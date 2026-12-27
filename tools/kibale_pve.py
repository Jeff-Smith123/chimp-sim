"""Run in the UE 5.9 editor with -ExecutePythonScript, not desktop Python.

Author one small snag in a PCG-backed Procedural Vegetation Editor graph.
No prefab geometry, sample tree or third-party plugin content is required.
"""
import time
import traceback
import unreal as ue

folder = '/Game/Primal/Botany'
fork = '-FigFork' in ue.SystemLibrary.get_command_line()
species = 'RiverFork' if fork else 'RiverSapling'
name = 'PV_'+species
destination = 'SM_'+species
pve = ue.get_editor_subsystem(ue.ProceduralVegetationEditorSubsystem)
assets = ue.EditorAssetLibrary
work = {}
started = time.monotonic()


def log(text):
    ue.log('PRIMAL BOTANY ' + str(text))


def pins(node, kind):
    return [pin.get_editor_property('properties').get_editor_property('label')
            for pin in node.get_editor_property(kind + '_pins')]


def build():
    if assets.does_asset_exist(folder + '/' + destination):
        log('Existing sapling preserved. Open the graph to author another variant.')
        return
    if assets.does_asset_exist(folder + '/' + name):
        graph = pve.get_graph(ue.load_asset(folder + '/' + name))
    else:
        graph = pve.create_graph(name, folder)
        if not graph:
            raise RuntimeError('Failed to create PVE graph')
        nodes = []
        for i,(kind,label) in enumerate([('ProceduralVegetationGrower','GapShoot'),
                                          ('ProceduralVegetationMesher','Cambium'),
                                          ('Export','SaplingMesh')]):
            node = pve.add_node(graph,kind,node_name=label,node_title=label,position_x=i*390,position_y=0).node
            log(f'{label} input {pins(node,"input")} output {pins(node,"output")}')
            nodes.append(node)
        grow,wood,finish = nodes
        settings = grow.get_settings()
        params = settings.get_editor_property('grower_params')
        params.set_editor_property('growth_cycles',19 if fork else 7)
        params.set_editor_property('random_seed',1616)
        stem = params.get_editor_property('trunk_growth')
        stem.set_editor_property('plant_target_length',3.42)
        stem.set_editor_property('segment_length',.154)
        stem.set_editor_property('branch_scale',.73)
        stem.set_editor_property('incremental_radius',.0029)
        if fork:
            stem.set_editor_property('branch_target_length',.88)
            stem.set_editor_property('max_generation',4)
            split = params.get_editor_property('bifurcation')
            split.set_editor_property('enable_bifurcation',True)
            split.set_editor_property('split_angle',48.)
            split.set_editor_property('split_threshold',.43)
            params.set_editor_property('bifurcation',split)
            drift = params.get_editor_property('directional')
            drift.set_editor_property('apical_random_angle',9.)
            drift.set_editor_property('axillary_random_angle',14.)
            params.set_editor_property('directional',drift)
        params.set_editor_property('trunk_growth',stem)
        settings.set_editor_property('grower_params',params)
        out = finish.get_settings()
        target = out.get_editor_property('export_settings')
        target.set_editor_property('mesh_name',destination)
        target.set_editor_property('content_browser_folder',ue.DirectoryPath(path=folder))
        target.set_editor_property('export_mesh_type',ue.PVExportMeshType.STATIC_MESH)
        target.set_editor_property('create_nanite_foliage',True)
        target.set_editor_property('nanite_shape_preservation',ue.NaniteShapePreservation.VOXELIZE)
        out.set_editor_property('export_settings',target)
        for a,b in zip(nodes,nodes[1:]):
            result = graph.add_edge(a,pins(a,'output')[0],b,pins(b,'input')[0])
            if not result:
                raise RuntimeError(f'Could not wire {a} to {b}')
    work.update(graph=graph,task=pve.execute_graph(graph),phase='growth')
    ue.EditorPythonScripting.set_keep_python_script_alive(True)
    work['tick'] = ue.register_slate_post_tick_callback(update)


def end():
    ue.unregister_slate_post_tick_callback(work['tick'])
    ue.EditorPythonScripting.set_keep_python_script_alive(False)


def update(dt):
    try:
        result = work['task']
        graph = work['graph']
        if not result.is_complete:
            if time.monotonic()-started>260:
                (pve.cancel_execution if work['phase']=='growth' else pve.cancel_export)(graph)
                raise RuntimeError('Time limit for one sapling exceeded')
            return
        if result.error:
            raise RuntimeError(result.error)
        value = result.value
        if work['phase']=='growth':
            for m in value.messages:
                log(m.message)
            if not value.succeeded:
                raise RuntimeError('PCG evaluation failed')
            log('PCG growth complete')
            work.update(task=pve.export(graph,save=True),phase='meshing')
            return
        for node in value.nodes:
            log(f'Output {node.status} {node.message} {list(node.created_assets)}')
        if not value.succeeded:
            raise RuntimeError('PVE mesh export failed')
        mesh=ue.load_asset(value.nodes[0].created_assets[0])
        if not isinstance(mesh,ue.StaticMesh):
            raise RuntimeError('Expected a static sapling')
        mesh.set_material(0,ue.load_asset('/Game/Primal/Materials/M_Bark'))
        if not assets.save_loaded_asset(mesh,False) or not assets.save_loaded_asset(graph.get_outer(),False):
            raise RuntimeError('PVE assets failed to save')
        box=mesh.get_bounding_box()
        log(f'PASS {mesh.get_path_name()} {box.min} {box.max}')
        end()
    except Exception:
        ue.log_error('PRIMAL BOTANY ' + traceback.format_exc())
        end()


build()
