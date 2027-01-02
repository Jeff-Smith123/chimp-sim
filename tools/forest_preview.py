"""Render the baked forest with Cycles, without Unreal.

    python tools/forest_preview.py out.jpg X,HEIGHT,Z YAW,PITCH [--fov 70]

Reads unreal/Intermediate/Valley, so run tools/valley.py first. Needs the bpy
package. Position in source metres, height above the soil unless --absolute.
Yaw 0 looks along +Z, 90 along +X. The materials are simple stand-ins for the
ones in ValleyMaterials.inl: judge shapes, layout and light here, not colour.
"""
import argparse
import io
import struct
import zlib
from pathlib import Path

import bpy
import cv2
import numpy as np

root = Path(__file__).resolve().parents[1]
baked = root/'unreal/Intermediate/Valley'
barks = ('bark_platanus', 'eucalyptus_bark', 'chinese_hackberry_bark')
# Plants that Unreal also stops drawing in the distance, in metres.
reach = {'tuft': 24, 'grass': 24, 'shoot': 24, 'litter': 15, 'duff': 15, 'figfall': 40, 'fern_02': 42, 'nettle_plant': 34,
         'periwinkle_plant': 34, 'shrub_sorrel_01': 19, 'calathea_orbifolia_01_leaves': 44,
         'anthurium_botany_01_leaves': 44, 'shrub_01_leaves': 60, 'rock_moss_set_02': 85,
         'ms_taro': 60, 'ms_ginger': 60, 'ms_palm': 75, 'ms_leather': 44, 'ms_silver': 50, 'ms_climber': 70, 'ms_mushroom': 15, 'ms_bracket': 34,
         'ms_butterfly': 45, 'cc0_pieris': 26, 'cc0_frog': 18, 'cc0_spider': 18, 'cc0_web': 22, 'dry_branches_medium_01': 22}


# The picture given with --floor.
painted = []


class Archive:
    def __init__(self, path):
        self.stream = io.BytesIO(zlib.decompress(path.read_bytes()[4:]))

    def number(self):
        return struct.unpack('<I', self.stream.read(4))[0]

    def blob(self):
        return self.stream.read(self.number())

    def array(self, cols, kind='<f4'):
        return np.frombuffer(self.blob(), kind).reshape(-1, cols)


def blender(v):
    """Source X, Y up, Z to Blender's axes. A cyclic swap keeps the winding."""
    return v[..., [2, 0, 1]]


def image(name, linear=False):
    picture = bpy.data.images.load(str(baked/name), check_existing=True)
    if linear: picture.colorspace_settings.name = 'Non-Color'
    return picture


def limbs(folder):
    """Centre lines in world metres: one array of X, Y, Z and radius each."""
    archive = Archive(folder/'scene.bin')
    archive.number()
    for _ in range(4+65*4+2): archive.blob()
    for _ in range(archive.number()):
        for _ in range(6): archive.blob()
        for _ in range(archive.number()): archive.blob()
    archive.blob()
    lines = [archive.array(4) for _ in range(archive.number())]
    archive.blob()
    shape, m = archive.array(1, '<i4')[:, 0], archive.array(12).reshape(-1, 3, 4)
    scale = np.linalg.norm(m[:, :, 0], axis=1)
    return [np.column_stack([lines[s][:, :3]@a[:, :3].T+a[:, 3], lines[s][:, 3]*k]) for s, a, k in zip(shape, m, scale)]


def on_limb(folder, index, along):
    """The view of the game's camera, following a chimp out along a limb."""
    line = limbs(folder)[index]
    at = np.r_[0, np.linalg.norm(np.diff(line[:, :3], axis=0), axis=1).cumsum()]
    point = lambda d: np.array([np.interp(d, at, line[:, k]) for k in range(3)])
    here, ahead = point(along), point(along+4)
    way = np.arctan2(ahead[0]-here[0], ahead[2]-here[2])
    eye = here+np.array([0, 1.75, 0])-1.2*np.array([np.sin(way), 0, np.cos(way)])
    print('Limb', index, 'of length %.1f m, at'%at[-1], here.round(1), flush=True)
    return eye, (way, np.radians(-13))


class Shader:
    """Shorthand for building one material."""

    def __init__(self, name, fog):
        self.material = bpy.data.materials.new(name)
        self.material.use_nodes = True
        self.nodes, self.links = self.material.node_tree.nodes, self.material.node_tree.links
        self.nodes.clear()
        self.fog = fog

    def node(self, kind, inputs=(), **settings):
        node = self.nodes.new('ShaderNode'+kind)
        for key, value in settings.items(): setattr(node, key, value)
        for key, value in dict(inputs).items():
            if isinstance(value, bpy.types.NodeSocket): self.links.new(value, node.inputs[key])
            else: node.inputs[key].default_value = value
        return node

    def math(self, operation, *values, clamp=False):
        return self.node('Math', enumerate(values), operation=operation, use_clamp=clamp).outputs[0]

    def mix(self, factor, a, b, blend='MIX'):
        node = self.node('Mix', data_type='RGBA', blend_type=blend)
        for index, value in ((0, factor), (6, a), (7, b)):
            if isinstance(value, bpy.types.NodeSocket): self.links.new(value, node.inputs[index])
            else: node.inputs[index].default_value = value
        return node.outputs[2]

    def finish(self, surface, solid=None):
        """Air between the camera and everything it sees, but not where a leaf
        is cut out: there the air would count once for every leaf."""
        far, colour = self.fog
        distance = self.node('CameraData').outputs['View Distance']
        thick = self.math('SUBTRACT', 1., self.math('EXPONENT', self.math('MULTIPLY', distance, -1./far)))
        seen = self.math('MULTIPLY', thick, self.node('LightPath').outputs['Is Camera Ray'])
        air = self.node('Emission', {'Color': (*colour, 1), 'Strength': 1.})
        both = self.node('MixShader', {0: seen, 1: surface, 2: air.outputs[0]})
        if solid is not None: both = self.node('MixShader', {0: solid, 1: self.node('BsdfTransparent').outputs[0], 2: both.outputs[0]})
        self.node('OutputMaterial', {0: both.outputs[0]})
        return self.material


def surface(kind, fog):
    """A stand-in for the Unreal material of one kind of mesh."""
    s = Shader(kind, fog)
    tint = s.node('VertexColor', layer_name='Col')
    flat = s.node('NewGeometry').outputs['Normal']
    if (baked/(kind+'_leaf.png')).exists() or kind in ('tuft', 'grass', 'shoot', 'palm', 'creeper', 'litter', 'duff'):
        sheet = kind+'_leaf.png' if (baked/(kind+'_leaf.png')).exists() else 'Botany.png'
        picture = s.node('TexImage', image=image(sheet))
        colour = s.mix(1., picture.outputs[0], tint.outputs[0], 'MULTIPLY')
        dry = kind in ('litter', 'duff')
        colour = s.mix(1., colour, (.62, .42, .28, 1) if dry else (.92, 1., .80, 1), 'MULTIPLY')
        face = s.node('BsdfPrincipled', {'Base Color': colour, 'Roughness': .5, 'Specular IOR Level': .35})
        through = s.node('BsdfTranslucent', {'Color': s.mix(1., colour, (1.5, 1.7, .55, 1), 'MULTIPLY')})
        leaf = s.node('MixShader', {0: .08 if dry else .36, 1: face.outputs[0], 2: through.outputs[0]})
        return s.finish(leaf.outputs[0], s.math('GREATER_THAN', picture.outputs[1], .38))
    if kind in ('figleaf', 'figfall'):
        picture = s.node('TexImage', image=image('Lamina.png'))
        hue = (.055, .115, .022, 1) if kind == 'figleaf' else (.19, .105, .05, 1)
        colour = s.mix(1., tint.outputs[0], hue, 'MULTIPLY')
        colour = s.mix(.35, colour, s.mix(1., colour, picture.outputs[0], 'MULTIPLY'))
        return s.finish(s.node('BsdfPrincipled', {'Base Color': colour, 'Roughness': .5}).outputs[0])
    if kind in ('ground', 'ridge'):
        where = s.node('NewGeometry').outputs['Position']
        if kind == 'ground' and painted:
            # The paint of the floor, drawn from this very place.
            seen = s.node('TexCoord').outputs['Window']
            colour = s.node('TexImage', {0: seen}, image=bpy.data.images.load(str(painted[0]), check_existing=True)).outputs[0]
            return s.finish(s.node('BsdfPrincipled', {'Base Color': colour, 'Roughness': .85, 'Specular IOR Level': .1}).outputs[0])
        near = s.node('VectorMath', {0: where, 1: (.42, .42, .42)}, operation='MULTIPLY').outputs[0]
        floor = s.node('TexImage', {0: near}, image=bpy.data.images.load(
            str(root/'assets/forest/forest_leaves_03_Diffuse.jpg'), check_existing=True))
        colour = s.mix(1., floor.outputs[0], (.55, .5, .42, 1) if kind == 'ground' else (.10, .17, .07, 1), 'MULTIPLY')
        if kind == 'ground':
            upward = s.node('SeparateXYZ', {0: flat}).outputs[2]
            rock = s.node('MapRange', {0: upward, 1: .78, 2: .62}, clamp=True).outputs[0]
            colour = s.mix(rock, colour, (.10, .095, .07, 1))
        return s.finish(s.node('BsdfPrincipled', {'Base Color': colour, 'Roughness': .85}).outputs[0])
    if kind == 'falls':
        noise = s.node('TexNoise', {'Vector': s.node('VectorMath', {0: s.node('UVMap').outputs[0], 1: (9., .9, 1.)}, operation='MULTIPLY').outputs[0], 'Scale': 1.6, 'Detail': 7.})
        solid = s.math('MULTIPLY', s.math('SUBTRACT', s.math('ADD', noise.outputs[0], tint.outputs[1]), .78), 3.4, clamp=True)
        white = s.node('BsdfPrincipled', {'Base Color': (.82, .88, .90, 1), 'Roughness': .35}).outputs[0]
        return s.finish(white, solid)
    if kind == 'river':
        return s.finish(s.node('BsdfPrincipled', {'Base Color': (.035, .035, .02, 1), 'Roughness': .06}).outputs[0])
    if (baked/(kind+'_diff.png')).exists() or (baked/(kind+'_orm.png')).exists():
        sheet = kind+'_diff.png'
        picture = image(sheet) if (baked/sheet).exists() else bpy.data.images.load(
            str(root/f'assets/forest/{kind}/textures/{kind}_diff_2k.jpg'), check_existing=True)
        colour = s.mix(1., s.node('TexImage', image=picture).outputs[0], (.62, .62, .57, 1), 'MULTIPLY')
        relief = s.node('NormalMap', {1: s.node('TexImage', image=image(kind+'_nor_dx.png', True)).outputs[0]}, convention='DIRECTX')
        return s.finish(s.node('BsdfPrincipled', {'Base Color': colour, 'Roughness': .8, 'Normal': relief.outputs[0]}).outputs[0])
    # Everything else is bark. Vertex alpha picks one of the four kinds.
    alpha = s.math('ROUND', s.math('MULTIPLY', tint.outputs[1], 3.))
    colour = relief = None
    for index, name in enumerate(('bark_platanus', 'eucalyptus_bark', 'chinese_hackberry_bark', 'eucalyptus_bark')):
        a = s.node('TexImage', image=image(name+'_bark.png')).outputs[0]
        b = s.node('TexImage', image=image(name+'_nor_dx.png', True)).outputs[0]
        here = s.math('COMPARE', alpha, float(index), .5)
        colour = a if colour is None else s.mix(here, colour, a)
        relief = b if relief is None else s.mix(here, relief, b)
    colour = s.mix(1., s.mix(1., colour, tint.outputs[0], 'MULTIPLY'), (.72, .68, .60, 1), 'MULTIPLY')
    # Moss and small ferns' roots cover whatever faces the sky.
    noise = s.node('TexNoise', {'Vector': s.node('NewGeometry').outputs['Position'], 'Scale': 2.3, 'Detail': 6.})
    upward = s.node('SeparateXYZ', {0: flat}).outputs[2]
    moss = s.node('MapRange', {0: s.math('ADD', upward, s.math('MULTIPLY', noise.outputs[0], 1.1)), 1: 1.0, 2: 1.4}, clamp=True)
    colour = s.mix(s.math('MULTIPLY', moss.outputs[0], .85), colour, (.055, .075, .018, 1))
    bump = s.node('NormalMap', {0: 1.4, 1: relief}, convention='DIRECTX')
    return s.finish(s.node('BsdfPrincipled', {'Base Color': colour, 'Roughness': .8, 'Normal': bump.outputs[0]}).outputs[0])


def make_mesh(name, p, n, c, f, uv, material):
    mesh = bpy.data.meshes.new(name)
    mesh.vertices.add(len(p))
    mesh.vertices.foreach_set('co', blender(p).astype('f').ravel())
    # The archive stores the reverse winding of Blender's.
    f = f[:, ::-1]
    mesh.loops.add(f.size)
    mesh.polygons.add(len(f))
    mesh.loops.foreach_set('vertex_index', f.astype('i').ravel())
    mesh.polygons.foreach_set('loop_start', np.arange(0, f.size, 3, 'i'))
    mesh.update(calc_edges=True)
    if uv is not None:
        # Unreal and the archive measure V downwards.
        flipped = np.column_stack([uv[:, 0], 1-uv[:, 1]]).astype('f')
        mesh.uv_layers.new(name='UVMap').data.foreach_set('uv', flipped[f.ravel()].ravel())
    mesh.color_attributes.new('Col', 'FLOAT_COLOR', 'POINT').data.foreach_set('color', c.astype('f').ravel())
    mesh.normals_split_custom_set_from_vertices(blender(n).astype('f'))
    mesh.materials.append(material)
    return mesh


def scatter(name, mesh, rows):
    """Instances with their full matrices, through geometry nodes."""
    swap = [2, 0, 1]
    m = np.zeros((len(rows), 4, 4), 'f')
    source = rows[:, :12].reshape(-1, 3, 4)
    m[:, :3, :3] = source[:, swap][:, :, swap]
    m[:, :3, 3] = source[:, swap, 3]
    m[:, 3, 3] = 1
    part = bpy.data.objects.new(name+'_part', mesh)
    cloud = bpy.data.meshes.new(name+'_points')
    cloud.vertices.add(len(rows))
    cloud.attributes.new('Placement', 'FLOAT4X4', 'POINT').data.foreach_set('value', m.transpose(0, 2, 1).ravel())
    holder = bpy.data.objects.new(name, cloud)
    bpy.context.collection.objects.link(holder)
    tree = bpy.data.node_groups.new(name, 'GeometryNodeTree')
    tree.interface.new_socket('Geometry', in_out='INPUT', socket_type='NodeSocketGeometry')
    tree.interface.new_socket('Geometry', in_out='OUTPUT', socket_type='NodeSocketGeometry')
    new = lambda kind: tree.nodes.new(kind)
    start, end = new('NodeGroupInput'), new('NodeGroupOutput')
    info, put, turn, read = (new('GeometryNode'+k) for k in ('ObjectInfo', 'InstanceOnPoints', 'SetInstanceTransform', 'InputNamedAttribute'))
    info.inputs['Object'].default_value = part
    read.data_type = 'FLOAT4X4'
    read.inputs['Name'].default_value = 'Placement'
    link = tree.links.new
    link(start.outputs[0], put.inputs['Points'])
    link(info.outputs['Geometry'], put.inputs['Instance'])
    link(put.outputs[0], turn.inputs[0])
    link(next(o for o in read.outputs if o.type == 'MATRIX' and o.enabled), turn.inputs['Transform'])
    link(turn.outputs[0], end.inputs[0])
    holder.modifiers.new('Scatter', 'NODES').node_group = tree


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('out', type=Path)
    parser.add_argument('at')
    parser.add_argument('look')
    parser.add_argument('--fov', type=float, default=70)
    parser.add_argument('--size', default='960x540')
    parser.add_argument('--samples', type=int, default=24)
    parser.add_argument('--radius', type=float, default=170)
    parser.add_argument('--fog', type=float, default=420)
    parser.add_argument('--exposure', type=float, default=.7)
    parser.add_argument('--absolute', action='store_true')
    parser.add_argument('--bare', action='store_true', help='leave out all leaves')
    parser.add_argument('--floor', type=Path, help='from floor_preview.py --flat, same place and size')
    args = parser.parse_args()
    if args.floor: painted.append(args.floor.resolve())
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    archive = Archive(baked/'scene.bin')
    limb = on_limb(baked, int(args.at[4:]), float(args.look)) if args.at.startswith('limb') else None
    archive.number()
    archive.blob()
    heights = archive.array(1)[:, 0]
    heights = heights.reshape(2*[int(round(len(heights)**.5))])
    archive.blob(), archive.blob()
    if limb: (x, up, z), (yaw, pitch) = limb
    else:
        x, up, z = map(float, args.at.split(','))
        yaw, pitch = np.radians(list(map(float, args.look.split(','))))
    if not args.absolute and not limb: 
        cell = 384/(len(heights)-1)
        up += heights[int(round((z+192)/cell)), int(round((x+192)/cell))]
    eye = np.array([x, up, z])
    fog = (args.fog, (.74, .82, .74))
    materials = {}

    def material(kind):
        if kind not in materials: materials[kind] = surface(kind, fog)
        return materials[kind]

    def static(kind):
        p, n, c, f = archive.array(3), archive.array(3), archive.array(4), archive.array(3, '<i4')
        if np.linalg.norm(np.clip(eye, p.min(0), p.max(0))-eye) > args.radius: return
        thing = bpy.data.objects.new(kind, make_mesh(kind, p, n, c, f, None, material(kind)))
        bpy.context.collection.objects.link(thing)
    for _ in range(64): static('ground')
    static('river')
    archive.blob(), archive.blob()
    total = 0
    for index in range(archive.number()):
        kind = archive.blob().decode()
        p, n, c, f, uv = archive.array(3), archive.array(3), archive.array(4), archive.array(3, '<i4'), archive.array(2)
        rows = np.concatenate([archive.array(16) for _ in range(archive.number())])
        if args.bare and (kind.endswith('leaves') or kind in ('tuft', 'grass', 'shoot', 'palm', 'creeper')): continue
        far = min(args.radius, reach.get(kind, 1e9))
        if kind != 'ridge': rows = rows[np.linalg.norm(rows[:, [3, 11]]-eye[[0, 2]], axis=1) < far]
        if not len(rows): continue
        total += len(rows)
        scatter(f'{kind}_{index}', make_mesh(kind, p, n, c, f, uv, material(kind)), rows)
    print('Instances in view:', total, flush=True)
    camera = bpy.data.cameras.new('Camera')
    camera.sensor_width, camera.clip_end = 36, 2000
    camera.lens = 18/np.tan(np.radians(args.fov)/2)
    eye_object = bpy.data.objects.new('Camera', camera)
    bpy.context.collection.objects.link(eye_object)
    ahead = np.array([np.sin(yaw)*np.cos(pitch), np.sin(pitch), np.cos(yaw)*np.cos(pitch)])
    from mathutils import Vector
    eye_object.location = blender(eye)
    eye_object.rotation_euler = Vector(blender(ahead)).to_track_quat('-Z', 'Y').to_euler()
    scene.camera = eye_object
    # The sun of PrimalBakeCommandlet.cpp, FRotator(-32,-75,0).
    a, b = np.radians([-32., -75.])
    beam = np.array([np.cos(a)*np.cos(b), -np.cos(a)*np.sin(b), np.sin(a)])
    lamp = bpy.data.lights.new('Sun', 'SUN')
    lamp.energy, lamp.angle, lamp.color = 5.2, .02, (1, .87, .70)
    sun = bpy.data.objects.new('Sun', lamp)
    sun.rotation_euler = Vector(beam).to_track_quat('-Z', 'Y').to_euler()
    bpy.context.collection.objects.link(sun)
    world = bpy.data.worlds.new('Sky')
    scene.world = world
    world.use_nodes = True
    back = next(n for n in world.node_tree.nodes if n.type == 'BACKGROUND')
    back.inputs[0].default_value = (.60, .74, .86, 1)
    back.inputs[1].default_value = 1.15
    scene.render.engine = 'CYCLES'
    cycles = scene.cycles
    cycles.device, cycles.samples, cycles.use_denoising = 'CPU', args.samples, True
    cycles.denoiser = 'OPENIMAGEDENOISE'
    cycles.max_bounces, cycles.diffuse_bounces, cycles.transmission_bounces = 5, 3, 3
    cycles.transparent_max_bounces = 24
    cycles.use_adaptive_sampling, cycles.adaptive_threshold = True, .04
    cycles.sample_clamp_indirect = 4
    scene.render.resolution_x, scene.render.resolution_y = map(int, args.size.split('x'))
    scene.view_settings.view_transform = 'AgX'
    scene.view_settings.look = 'AgX - Medium High Contrast'
    scene.view_settings.exposure = args.exposure
    scene.render.image_settings.file_format = 'PNG'
    raw = args.out.with_suffix('.png').resolve()
    scene.render.filepath = str(raw)
    bpy.ops.render.render(write_still=True)
    if args.out.suffix != '.png':
        cv2.imwrite(str(args.out), cv2.imread(str(raw)), [cv2.IMWRITE_JPEG_QUALITY, 90])
        raw.unlink()


if __name__ == '__main__':
    main()
