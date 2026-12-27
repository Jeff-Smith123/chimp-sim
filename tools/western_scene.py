"""Save editable Blender 5 scenes of the exact neutral meshes shipped to UE.

This is a local review/export tool. It reads the private supplied maps, and
never writes into the source Blender directory. The preview materials use
Blender's Principled BSDF. Unreal is the authority for final lighting.
"""
import sys
from pathlib import Path

import bpy
import numpy as np
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from western_check import read

MAPS = ROOT/'capture/out/ChimpModels/maps'
BAKE = ROOT/'unreal/Intermediate/Western'
OUTPUT = ROOT/'build/RiverStudy/Characters'
OUTPUT.mkdir(parents=True,exist_ok=True)


def space(p):
    return p[..., [0,2,1]]*[-1.,-1.,1.]


def shading(who, part):
    labels = dict(fur='Skin and undercoat',skin='Mouth',eyes='Iris and cornea',GuardHair='Guard hair')
    mat = bpy.data.materials.new(labels[part])
    if mat.node_tree is None:
        mat.use_nodes = True
    tree = mat.node_tree
    bsdf = tree.nodes.get('Principled BSDF')
    bsdf.location = (990,240)
    tree.nodes.get('Material Output').location = (1350,240)
    def node(kind, label, x, y):
        ob = tree.nodes.new('ShaderNode'+kind)
        ob.label = label
        ob.location = (x,y)
        return ob
    def wire(value, pin):
        if isinstance(value,bpy.types.NodeSocket):
            tree.links.new(value,pin)
        else:
            pin.default_value=value
    def mix(a, b, f, x, y, label, op='MIX'):
        m = node('MixRGB',label,x,y)
        m.blend_type = op
        for i,v in enumerate([f,a,b]):
            wire(v,m.inputs[i])
        return m.outputs[0]
    def uv(index):
        coord = node('UVMap',index,-1550,380 if index=='Atlas' else -330)
        coord.uv_map=index
        return coord.outputs[0]
    main = uv('Atlas')
    local = uv('Anatomy') if part in ('fur','eyes') else None
    def sample(path, coords, y, color=False):
        tex = node('TexImage',path.stem,-1300,y)
        tex.image=bpy.data.images.load(str(path),check_existing=True)
        if not color:
            tex.image.colorspace_settings.name='Non-Color'
        wire(coords,tex.inputs['Vector'])
        return tex.outputs['Color']
    def split(a, label, x, y):
        channels=node('SeparateXYZ',label,x,y)
        wire(a,channels.inputs[0])
        return channels.outputs
    def normal(a, chart, amount, y):
        if chart=='Anatomy':
            # Generated relief follows the game's downward V. The Blender
            # charts use upward V. The supplied atlas already uses that sign.
            a=mix(a,(0.,1.,0.,1.),1.,-854,y,'Flip tangent Y','DIFFERENCE')
        nm=node('NormalMap',chart+' normal',-550,y)
        nm.uv_map=chart
        wire(amount,nm.inputs['Strength'])
        wire(a,nm.inputs['Color'])
        return nm.outputs['Normal']
    def math(op,a,b,x,y):
        calc=node('Math',op.capitalize(),x,y)
        calc.operation=op
        wire(a,calc.inputs[0])
        wire(b,calc.inputs[1])
        return calc.outputs[0]
    if part=='GuardHair':
        atlas=split(sample(BAKE/'groom.png',main,100),'Strands',-960,130)
        tint=node('Attribute','Hair silvering',-680,440)
        tint.attribute_name='Silver'
        dye=mix((.020,.016,.014,1),(.205,.169,.134,1),tint.outputs['Fac'],-350,440,'Pigment')
        tip=math('MULTIPLY_ADD',atlas[1],.85,-650,120)
        tip.node.inputs[2].default_value=.53
        value=math('ADD',tip,math('MULTIPLY',atlas[2],.47,-630,-75),-385,80)
        rgb=mix(dye,value,1.,-50,330,'Root to tip','MULTIPLY')
        alpha=math('MULTIPLY',atlas[0],1.37,290,-210)
        alpha.node.use_clamp=True
        wire(alpha,bsdf.inputs['Alpha'])
        rough=.61
        wire(.22,bsdf.inputs['Specular IOR Level'])
        mat.surface_render_method='DITHERED'
        mat.diffuse_color=(.036,.028,.025,1.)
    elif part=='eyes':
        eye=split(sample(BAKE/'iris.png',local,230),'Radial iris',-960,180)
        base=mix((.006,.004,.003,1),(.143,.054,.018,1),eye[0],-500,260,'Amber iris')
        rgb=mix(base,(.001,.001,.001,1),eye[2],-240,270,'Pupil')
        rough=.105
        wire(.66,bsdf.inputs['Coat Weight'])
        wire(.055,bsdf.inputs['Coat Roughness'])
        mat.diffuse_color=(.087,.033,.018,1.)
    else:
        sheet='fur' if part=='fur' else 'eyes'
        def source(suffix):
            return MAPS/('western_chimpanzee_'+who+'_'+sheet+'.p'+suffix+'.png')
        rgb=sample(source('basecolourandmasktexture_RGB'),main,895,True)
        macro=normal(sample(source('normaltexture_RG'),main,545),'Atlas',1.,490)
        rough=sample(source('roughnesspackedtexture_G'),main,180)
        mat.diffuse_color=(.082,.056,.039,1.)
        if part=='fur':
            mask=node('Attribute','Soft tissue and coat',-1050,-855)
            mask.attribute_name='Tissue'
            region=split(mask.outputs['Color'],'Face, coat, cavity',-805,-865)
            skin=math('SUBTRACT',1.,region[1],-519,-795)
            blend=math('MULTIPLY',skin,region[0],-238,-735)
            relief=normal(sample(BAKE/(who+'_relief.png'),local,-160),'Anatomy',1.1,-122)
            pigment=split(sample(BAKE/(who+'_pigment.png'),local,-487),'Dermis',-895,-483)
            dermis=mix((.075,.06,.061,1),(.189,.102,.084,1),pigment[1],-213,-171,'Muzzle')
            intensity=math('MULTIPLY',pigment[0],pigment[0],-656,-486)
            mottling=math('MULTIPLY_ADD',intensity,1.41,-429,-488)
            mottling.node.inputs[2].default_value=.26
            tissue=mix(dermis,mottling,1.,55,-36,'Pigmentation','MULTIPLY')
            rgb=mix(rgb,tissue,blend,321,520,'Face into coat')
            occlusion=sample(source('aotexture'),main,1250)
            rgb=mix(rgb,occlusion,.64,582,605,'Folds','MULTIPLY')
            rough=mix(rough,pigment[2],blend,285,100,'Surface finish')
            macro=mix(macro,relief,blend,327,-210,'Facial relief')
            grip=node('Attribute','Hand and nail mask',-960,-1370)
            grip.attribute_name='Grip'
            extent=math('MULTIPLY',skin,grip.outputs['Fac'],-502,-1280)
            plate=split(sample(BAKE/'digits.png',local,-1140),'Pad, nail, finish',-914,-1110)
            pad=mix((.117,.096,.093,1),(.069,.067,.065,1),plate[1],-248,-1020,'Nails')
            pad=mix(pad,plate[0],1.,43,-931,'Wear and wrinkles','MULTIPLY')
            grooves=normal(sample(BAKE/'digits_relief.png',local,-1540),'Anatomy',1.07,-1530)
            rgb=mix(rgb,pad,extent,839,606,'Finger and toe colour')
            rough=mix(rough,plate[2],extent,835,234,'Keratin finish')
            macro=mix(macro,grooves,extent,831,-125,'Flexion creases')
            bsdf.location=(1140,510)
            tree.nodes.get('Material Output').location=(1490,510)
        wire(macro,bsdf.inputs['Normal'])
    wire(rgb,bsdf.inputs['Base Color'])
    wire(rough,bsdf.inputs['Roughness'])
    return mat


def rig(who, positions, parents, collection):
    arm=bpy.data.armatures.new('Primal | '+who.title())
    obj=bpy.data.objects.new('Pose controls',arm)
    collection.objects.link(obj)
    bpy.context.view_layer.objects.active=obj
    obj.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT')
    links=[]
    points=space(np.asarray(list(positions.values())))
    for i,key in enumerate(positions):
        b=arm.edit_bones.new(key)
        b.head=points[i]
        children=[j for j,parent in enumerate(parents) if parent==i and
                  np.linalg.norm(points[j]-points[i])>.0005]
        b.tail=points[children[0]] if children else points[i]+[0.,0.,.016]
        if parents[i]>=0:
            b.parent=links[parents[i]]
        b.use_connect=False
        links.append(b)
    bpy.ops.object.mode_set(mode='OBJECT')
    assert len(arm.bones)==len(positions)
    arm.display_type='STICK'
    obj.show_in_front=True
    obj.hide_render=True
    obj.select_set(False)
    obj.hide_set(True)
    return obj


def model(who, kind, data, joints, arm, collection):
    p,n,j,w,t,attrs=data
    mesh=bpy.data.meshes.new(who.title()+' | '+kind)
    corner=t.ravel()
    if kind=='fur':
        # Blender stores UVs and split normals on corners. Weld the actual
        # skin for sculpting while keeping all the authored island borders.
        p,first,index=np.unique(p,axis=0,return_index=True,return_inverse=True)
        t=index.ravel()[t]
        j,w=j[first],w[first]
    mesh.from_pydata(space(p).tolist(),[],t.tolist())
    mesh.update()
    mesh.polygons.foreach_set('use_smooth',np.ones(len(t),dtype=bool))
    if kind=='fur':
        mesh.normals_split_custom_set(space(n[corner]).tolist())
    else:
        mesh.normals_split_custom_set_from_vertices(space(n).tolist())
    for i,chart in enumerate(('Atlas','Anatomy')):
        if i and kind not in ('fur','eyes'):
            continue
        uv=mesh.uv_layers.new(name=chart)
        values=attrs[corner,2*i:2*i+2].copy()
        values[:,1]=1.-values[:,1]
        uv.data.foreach_set('uv',values.ravel())
    mesh.uv_layers.active_index=0
    if kind=='fur':
        attrs=attrs[first]
        tissue=mesh.color_attributes.new('Tissue','FLOAT_COLOR','POINT')
        tissue.data.foreach_set('color',attrs[:,4:8].copy().ravel())
        grip=mesh.attributes.new('Grip','FLOAT','POINT')
        tip=np.clip((attrs[:,3]*416.-339.)/10.,0.,1.)
        dorsal=np.clip((attrs[:,9]-.18)/.59,0.,1.)
        grip.data.foreach_set('value',attrs[:,8]*(1.-tip+tip*dorsal))
    if kind=='GuardHair':
        grey=mesh.attributes.new('Silver','FLOAT','POINT')
        grey.data.foreach_set('value',np.square(np.floor(attrs[:,0])/15.).astype(np.float32))
    obj=bpy.data.objects.new(mesh.name,mesh)
    collection.objects.link(obj)
    mesh.materials.append(shading(who,kind))
    groups=[obj.vertex_groups.new(name=k) for k in joints]
    # Keep all four original bone influences even on wisps at the silhouette.
    for k in range(4):
        for i in np.flatnonzero(w[:,k]>0.):
            groups[j[i,k]].add([int(i)],float(w[i,k]),'REPLACE')
    mod=obj.modifiers.new('Primal skeleton','ARMATURE')
    mod.object=arm
    obj.parent=arm
    return obj


def studio(scene, who, points_for_camera):
    collection=bpy.data.collections.new('Preview lights and cameras')
    scene.collection.children.link(collection)
    def place(data, location, target):
        ob=bpy.data.objects.new(data.name,data)
        collection.objects.link(ob)
        ob.location=location
        ob.rotation_euler=(Vector(target)-ob.location).to_track_quat('-Z','Y').to_euler()
        ob.hide_set(True)
        return ob
    for label,pos,size,energy,color in (
            ('Canopy',(-1.65,-2.34,3.27),1.93,197.,(1.,.88,.76)),
            ('Sky',(1.59,-1.72,2.13),1.62,105.,(.72,.84,1.)),
            ('Rim',(-1.14,1.42,2.04),1.25,64.,(.86,.91,1.)),
            ('Eye reflection',(.12,-1.88,1.27),.19,7.4,(.85,.92,1.))):
        light=bpy.data.lights.new(label,'AREA')
        light.color=color
        light.energy=energy
        light.shape='DISK'
        light.size=size
        place(light,pos,(0.,-.045,.75))
    camera=bpy.data.cameras.new('Full body')
    camera.lens=63.
    scene.camera=place(camera,(3.24,-2.96,1.12),(0.,-.03,.63))
    camera=bpy.data.cameras.new('Portrait')
    camera.lens=58.
    scene.camera=place(camera,(.65,-1.92,1.05),(0.,-.61 if who=='juvenile' else -.54,1.))
    camera=bpy.data.cameras.new('Hand detail')
    camera.lens=70.
    anchor=Vector(space(points_for_camera['l_frontMidToe1']))
    place(camera,anchor+Vector((.64,-.57,.17)),anchor)
    camera=bpy.data.cameras.new('Foot detail')
    camera.lens=70.
    anchor=Vector(space(points_for_camera['l_rearMidToe1']))
    place(camera,anchor+Vector((.57,-.58,.32)),anchor)
    scene.world=bpy.data.worlds.new('Diffuse forest light')
    scene.world.color=(.058,.071,.064)
    scene.render.engine='CYCLES'
    scene.cycles.samples=32
    scene.cycles.use_denoising=True
    scene.cycles.transparent_max_bounces=12
    scene.render.resolution_x=1600
    scene.render.resolution_y=1000
    scene.render.resolution_percentage=100
    scene.render.film_transparent=True


def export(who):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.preferences.filepaths.save_version=1
    scene=bpy.context.scene
    scene.name='Primal | '+who.title()
    scene.unit_settings.system='METRIC'
    family=bpy.data.collections.new('Western chimpanzee')
    scene.collection.children.link(family)
    points, parents, parts=read(BAKE/(who+'.bin'))
    arm=rig(who,points,parents,family)
    layers={k:model(who,k,data,points,arm,family) for k,data in parts.items()}
    # Review the sculpt in solid view without opaque rectangular hair cards.
    # Alt-H reveals the cards and rig, and render visibility is unaffected.
    layers['GuardHair'].hide_set(True)
    bpy.context.view_layer.objects.active=layers['fur']
    studio(scene,who,points)
    for area in bpy.context.screen.areas:
        if area.type=='VIEW_3D':
            view=area.spaces.active
            view.overlay.show_overlays=False
            view.region_3d.view_distance=2.22
            view.region_3d.view_location=(0.,-.04,.625)
            view.region_3d.view_rotation=bpy.data.objects['Full body'].rotation_euler.to_quaternion()
            view.shading.color_type='SINGLE'
            view.shading.single_color=(.48,.44,.403)
            view.shading.show_cavity=True
            view.shading.cavity_type='WORLD'
    for texture in bpy.data.images:
        if texture.source=='FILE' and not texture.packed_file:
            texture.pack()
    path=OUTPUT/('Primal_'+who+'.blend')
    bpy.ops.wm.save_as_mainfile(filepath=str(path),compress=True)
    bpy.ops.wm.open_mainfile(filepath=str(path),load_ui=False)
    assert all(im.packed_file for im in bpy.data.images if im.source=='FILE')
    assert len(bpy.data.objects['Pose controls'].data.bones)==len(points)
    for k,(p,n,j,w,t,uv) in parts.items():
        obj=bpy.data.objects[who.title()+' | '+k]
        expected=len(np.unique(p,axis=0)) if k=='fur' else len(p)
        assert len(obj.data.vertices)==expected and len(obj.data.polygons)==len(t)
        assert len(obj.vertex_groups)==len(points) and obj.modifiers[0].object
        if k=='fur':
            assert len(obj.data.uv_layers)==2
            # Round-trip the per-corner coordinates of all islands.
            for layer,offset in (('Atlas',0),('Anatomy',2)):
                got=np.empty((len(t)*3,2),np.float32)
                obj.data.uv_layers[layer].data.foreach_get('uv',got.ravel())
                got[:,1]=1.-got[:,1]
                np.testing.assert_allclose(got,uv[t.ravel(),offset:offset+2],atol=1e-6)
    print('Verified',path,flush=True)


if __name__=='__main__':
    variants=sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else ['male','female','juvenile']
    for name in variants:
        export(name)
