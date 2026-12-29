"""Check the Primal bake against the gameplay archive and an optional earlier bake."""
import argparse
from collections import Counter, defaultdict
from scipy.spatial import cKDTree
import io
from pathlib import Path
import struct
import zlib

import cv2
import numpy as np

if __package__:
    from . import valley
else:
    import valley


def check_plot(name, p, n, c, f, uv, rows):
    """Validate the data after serialisation, including mirrored UE winding."""
    assert len(rows)==1, name
    m=rows[0,:12].reshape(3,4)
    world=p@m[:,:3].T+m[:,3]
    xz=world[:,[0,2]]-valley.kibale.origin
    assert np.all((xz>=0.)&(xz<=valley.kibale.extent)), (name,'outside study')
    assert np.allclose(np.linalg.norm(n,axis=1),1.,atol=.0002), (name,'invalid normals')
    assert np.isfinite(c).all() and c.min()>=0. and c.max()<=1.0001, (name,'invalid vertex masks')
    a,b,d=p[f].transpose(1,0,2)
    twice=np.cross(d-a,b-a)
    assert np.min(np.linalg.norm(twice,axis=1))>1.e-10, (name,'degenerate triangles')
    assert np.all((twice*n[f].mean(1)).sum(1)>0.), (name,'inverted')
    a,b,d=uv[f].transpose(1,0,2)
    u,v=b-a,d-a
    assert np.min(abs(u[:,0]*v[:,1]-u[:,1]*v[:,0]))>1.e-10, (name,'collapsed UVs')
    if name in ('figleaf','figfall'):
        tiles=np.floor(uv*4.)
        assert np.all((tiles>=0.)&(tiles<=3.)), 'outside leaf atlas'
        assert np.all(np.ptp(tiles[f],axis=1)==0.), 'leaf spans different atlas tiles'
        if name=='figfall':
            # Every curled blade is placed on the highest part of the
            # matching triangle, measured at every vertex of its own grid.
            clearance=world[:,1]-valley.surface_at(world[:,0],world[:,2])
            low=clearance.reshape(-1,valley.kibale.fall_rows*valley.kibale.fall_cols).min(axis=1)
            assert low.min()>-.0001 and low.max()<.0032, 'floating or buried litter'
            print(len(low),'fallen blades, maximum contact gap %.2f mm'%(low.max()*1000))


def check_land():
    """Materials read the ground height from this map to seat each object."""
    land=cv2.imread(str(valley.out/'Land.png'),cv2.IMREAD_UNCHANGED)
    assert land is not None and land.shape==(2048,2048,4), 'Land'
    i,j=np.random.default_rng(12).integers(140,1908,(2,40000))
    x,z=(i-1024)*1.5/7,(j-1024)*1.5/7
    stored=(land[j,i,2]*256.+land[j,i,1])/1000.-32.
    error=abs(stored-valley.floor_at(x,z)).max()
    assert error<.002, 'Land.png does not match the terrain'
    assert np.ptp(land[:,:,0])>200, 'Land.png has no tint pattern'


def check_plot_maps():
    maps = [('FigFloor',1024),('Lamina',2048),('LaminaNormals',2048),('Peel',512),('PeelNormals',512)]
    if valley.out != valley.root/'tests/valley':
        maps.append(('Underfoot',2048))
        check_land()
    for name,side in maps:
        pixels=cv2.imread(str(valley.out/(name+'.png')),cv2.IMREAD_UNCHANGED)
        assert pixels is not None and pixels.shape[:2]==(side,side), name
        if name.endswith('Normals'):
            # A nearly flat normal map has a narrow blue channel. Test
            # encoded length, positive Z and actual slope across X and Y.
            assert pixels[:,:,0].min()>127
            assert (np.ptp(pixels[:,:,1:3],axis=(0,1))>12).all(), name
            assert np.allclose(np.linalg.norm(pixels.astype(np.float32)/127.5-1,axis=2),1.,atol=.008), name
        else:
            assert (np.ptp(pixels[:,:,:3],axis=(0,1))>8).all(), name
        if name in ('FigFloor','Underfoot'):
            assert not pixels[[0,-1]].any() and not pixels[:,[0,-1]].any(), 'hard edge at plot boundary'


def check_crowns(clusters):
    """Every climbable trunk carries a scanned crown, joined near its top."""
    joints = []
    for asset,(level,_) in valley.scanned.Grove.cuts.items():
        rows = np.concatenate(clusters[asset+'_trunk'])
        foot = valley.scanned.load(asset)['trunk'][0]
        ring = foot[abs(foot[:,1]-level) < .05*max(1.,level)]
        middle = (ring.min(0)+ring.max(0))/2
        joints.append(rows[:,:12].reshape(-1,3,4) @ np.array([middle[0],level,middle[2],1.]))
        parts = [len(np.concatenate(clusters[asset+'_'+k])) for k in ('trunk','branch','leaves')]
        assert len(set(parts)) == 1, (asset,'parts out of step',parts)
    joints = np.concatenate(joints)
    placed = np.concatenate(clusters['trunk'])
    base, tall = placed[:,[3,7,11]], placed[:,5]*np.where(np.isin(np.arange(len(placed)),
        np.arange(sum(map(len,clusters['trunk'][:4])))),5.,20.)
    tree = cKDTree(np.column_stack([joints[:,[0,2]],joints[:,1]]))
    gap, _ = tree.query(np.column_stack([base[:,[0,2]],base[:,1]+tall*1.08]))
    print('Crown joints: furthest %.2f m from the top of its trunk'%gap.max())
    assert (gap < .16*tall+.75).all(), 'Trunk without a crown'


def check_limbs(clusters, lines, tree, shape, frames):
    """The walkable centre lines belong to the limbs that are drawn."""
    drawn = np.concatenate(clusters['bough'])
    assert len(frames)==len(tree)==len(shape)
    # Whole limbs come first, then their forks with the frame of the limb.
    whole = shape < len(clusters['bough'])
    assert whole[:len(drawn)].all() and not whole[len(drawn):].any()
    print((~whole).sum(),'forks of',len(drawn),'limbs')
    gap, _ = cKDTree(drawn[:,[3,7,11]]).query(frames[:,[3,7,11]])
    assert gap.max() < .001, 'Limb without a mesh'
    start = frames[:,[3,7,11]]
    owner = valley.trees[tree]
    aside = np.hypot(*(start-owner[:,:3])[:,[0,2]].T)
    assert (aside < owner[:,3]*1.6+.6).all(), 'Limb not on its trunk'
    ends = np.array([lines[s][-1,:3]@m.reshape(3,4)[:,:3].T+m.reshape(3,4)[:,3] for s,m in zip(shape,frames)])
    clear = ends[:,1]-valley.floor_at(ends[:,0],ends[:,2])
    apart, near = cKDTree(ends).query(ends,k=2)
    print(len(frames),'limbs, ends %.1f to %.1f m up, next end within %.1f m for 95%% of them'%(clear.min(),clear.max(),np.percentile(apart[:,1],95)))
    assert clear.min() > 3., 'Limb in the ground'


def check_nests(number, blob, array, mesh):
    """Living branches of tools/nests.py: whole, and joined from foot to tip."""
    def part():
        p, n, c, f = mesh()
        assert len(array(2)) == len(p)
        return p

    long = []
    for _ in range(number()):
        blob()
        for _ in range(number()):
            long.append(array(1)[0,0])
            for _ in range(3):
                for _ in range(2): part()
    groups = number()
    for _ in range(groups):
        blob()
        for _ in range(5):
            for _ in range(2): part()
        kinds = array(1,'<i4')[:,0]
        grown, woven = array(3).reshape(-1,4,2,3), array(3).reshape(-1,4,2,3)
        assert len(kinds) == len(grown) == len(woven) == 14 and kinds.max() < len(long)
        # A branch turns, but it does not stretch or come off the limb.
        assert np.abs(grown[:,0,0]-woven[:,0,0]).max() < 1e-4, 'A branch leaves its foot'
        t = np.linspace(0,1,17)[:,None]
        def length(k):
            a, u, b, v = (x[:,:,None] for x in (k[:,:-1,0],k[:,:-1,1],k[:,1:,0],k[:,1:,1]))
            curve = (2*t**3-3*t**2+1)*a+(t**3-2*t**2+t)*u+(3*t**2-2*t**3)*b+(t**3-t**2)*v
            return np.linalg.norm(np.diff(curve,axis=2),axis=3).sum((1,2))
        stretch = length(woven)/length(grown)
        print('nest branches keep %.2f to %.2f of their length' % (stretch.min(),stretch.max()))
        assert (np.abs(stretch-1) < .30).all(), 'A branch stretches'
    kind, limb, frame = array(1,'<i4')[:,0], array(1,'<i4')[:,0], array(12)
    assert len(kind) == len(limb) == len(frame) > 40 and set(kind) == set(range(groups))
    apart = cKDTree(frame[:,[3,7,11]]).query(frame[:,[3,7,11]],k=2)[0][:,1].min()
    assert apart > 10, 'Nest places too close together'
    print(len(kind),'places for nests, at least %.0f m apart' % apart)


def read_bake(path, validate_plot=False):
    raw = path.read_bytes()
    data = zlib.decompress(raw[4:])
    assert len(data) == struct.unpack_from('<I', raw)[0]
    stream = io.BytesIO(data)

    def number():
        return struct.unpack('<I', stream.read(4))[0]

    def blob():
        return stream.read(number())

    def array(cols, dtype='<f4'):
        return np.frombuffer(blob(), dtype).reshape(-1, cols)

    def mesh():
        p, n, c, f = array(3), array(3), array(4), array(3,'<i4')
        assert len(p) == len(n) == len(c)
        assert all(np.isfinite(a).all() for a in (p, n, c))
        assert f.min() >= 0 and f.max() < len(p)
        return p, n, c, f

    assert number() == valley.seed
    for expected in (valley.spawn, valley.height, valley.water, valley.trees):
        assert blob() == expected.tobytes(), 'Gameplay record changed'
    sheets = []
    for expected, _, _, _ in valley.ground:
        p, n, _, f = mesh()
        assert np.array_equal(p[:len(expected)], expected), 'Terrain changed'
        a,b,d = p[f].transpose(1,0,2)
        face = np.cross(b-a,d-a)
        flat = abs(face[:,1]) > .02*np.linalg.norm(face,axis=1)
        sheets.append((p[f][flat].mean(1),abs(face[flat,1])/2,np.sign(face[flat,1]),p[f][flat].reshape(-1,3)))
    middle, area, facing, corners = [np.concatenate(v) for v in zip(*sheets)]
    # One closed sheet over the whole map, all facing the same way.
    assert abs(area.sum()-384.**2) < .5, 'Holes or overlaps in the ground'
    assert abs(facing.sum()) == len(facing), 'Inverted ground'
    offset = corners[:,1]-valley.floor_at(corners[:,0],corners[:,2])
    assert abs(offset).max() < .0195, 'Ground too far from the walking surface'
    if validate_plot:
        assert abs(corners[:,1]-valley.surface_at(corners[:,0],corners[:,2])).max() < .0002, 'Relief mismatch'
        print('Ground relief %.1f to %.1f mm over %d triangles'%(offset.min()*1000,offset.max()*1000,len(area)))
    river, *_ = mesh()
    flow, depth = array(2), array(4)
    assert np.array_equal(flow, valley.river[4])
    assert np.array_equal(river[:, [0,2]], valley.river[0][:, [0,2]])
    assert np.max(abs(depth[:,2] - (river[:,1] - valley.floor_at(river[:,0], river[:,2])))) < .0001
    counts, clusters = Counter(), defaultdict(list)
    tris = Counter()
    variants = number()
    for _ in range(variants):
        name = blob().decode()
        p, n, c, f = mesh()
        uv = array(2)
        assert len(uv) == len(p) and np.isfinite(uv).all()
        rows = np.concatenate([array(16) for _ in range(number())])
        assert np.isfinite(rows).all() and len(rows), name
        assert np.min(np.linalg.det(rows[:,:12].reshape(-1,3,4)[:,:,:3])) > 0, name
        if validate_plot and name.startswith('fig'):
            check_plot(name,p,n,c,f,uv,rows)
        counts[name] += len(rows)
        clusters[name].append(rows)
        tris[name] += len(f)
    assert blob() == valley.flight
    if 'bough' in counts: check_limbs(clusters,[array(4) for _ in range(number())],array(1,'<i4')[:,0],array(1,'<i4')[:,0],array(12))
    if 'bough' in counts: check_nests(number,blob,array,mesh)
    assert not stream.read()
    assert counts['trunk'] == len(valley.trees)
    if validate_plot:
        assert all(counts[k]==1 for k in ('figwood','figcord','figtwig','figform','figleaf','figfall'))
        check_plot_maps()
    # The four small trunk prototypes come first and have no limbs of their own.
    modern = 'jacaranda_tree_leaves' in clusters
    for kind in ('root','limb') if modern else ('root','limb','crown'):
        bare = 4 if modern and kind=='limb' else 0
        fig = valley.trees[valley.kibale.fig,[0,2]]
        for a,b in zip(clusters['trunk'][bare:], clusters[kind], strict=True):
            # The fig in the study has buttresses of its own instead.
            if modern and kind=='root':
                a = a[np.hypot(*(a[:,[3,11]]-fig).T) > .01]
                # Scanned fig roots (tools/found.py) replace the buttresses too.
                scans = np.vstack([np.empty((0,2))]+[r[:,[3,11]] for k,v in clusters.items() if k.startswith('bayfig_') for r in v])
                near = (np.hypot(*(a[:,None,[3,11]]-scans).transpose(2,0,1)) < .5).any(1)
                a = a[~near]
            assert np.array_equal(a,b), f'{kind} detached from climbing trunk'
    if modern: check_crowns(clusters)
    mats = {k:np.vstack(v) for k,v in clusters.items()}
    print(path.name, variants, 'meshes,', sum(counts.values()), 'instances,', len(valley.trees), 'climbing trees')
    print(sum(tris.values()),'source triangles shared across all instances')
    print('Near water and forest floor:', {k:v for k,v in counts.items() if '_' in k})
    return river, mats


def shore_error(vertices):
    field = cv2.imread(str(valley.out/'Waterline.png'), cv2.IMREAD_UNCHANGED)
    # Bilinear filtering with a half-texel offset, as in the UE material.
    h = (field[:,:,2].astype(float)*256 + field[:,:,1])*.001 - 32
    sx, sy = vertices[:, [0,2]].T * (7/1.5) + len(h)/2
    ix, iy = np.floor(sx).astype(int), np.floor(sy).astype(int)
    fx, fy = sx-ix, sy-iy
    approx = np.zeros(len(vertices))
    for j, yweight in enumerate((1-fy,fy)):
        for i, xweight in enumerate((1-fx,fx)):
            approx += xweight*yweight*h[(iy+j).clip(0,len(h)-1), (ix+i).clip(0,len(h)-1)]
    delta_cm = abs(approx - vertices[:,1])*100
    near = np.linalg.norm((vertices - valley.spawn)[:,[0,2]], axis=1) < 24
    for mask, name in ((near,'Starting bend'),(np.ones(len(vertices), bool),'Valley')):
        print(name, 'waterline p50/p95/max in cm', np.round(np.percentile(delta_cm[mask], [50,95,100]), 3))
    assert delta_cm.max() < .06, 'Check waterline alignment at grid vertices'


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--old', type=Path)
    args = parser.parse_args()
    if not (valley.out/'scene.bin').exists():
        # The committed sample predates the finer fallen blades and the two
        # newest maps. Test it on its own terms.
        valley.out = valley.root/'tests/valley'
        valley.kibale.fall_rows, valley.kibale.fall_cols = 12, 5
        valley.surface_at = valley.floor_at
        valley.trees, valley.kibale.fig = valley.every_tree, 1616
        print('No local bake. Underfoot.png and Land.png are not tested.')
    print('Testing', valley.out)
    river, current = read_bake(valley.out/'scene.bin',validate_plot=True)
    shore_error(river)
    if args.old:
        old_water, old = read_bake(args.old)
        assert np.array_equal(river, old_water), 'River mesh changed'
        for kind in ('trunk', 'crown','limb','root'):
            assert np.array_equal(current[kind], old[kind]), f'{kind} moved'
        print('Identical river geometry, trunk, crown, limb and root transforms')
