"""Check the Primal bake against the gameplay archive and an optional earlier bake."""
import argparse
from collections import Counter, defaultdict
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


def read_bake(path):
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
        return p, f

    assert number() == valley.seed
    for expected in (valley.spawn, valley.height, valley.water, valley.trees):
        assert blob() == expected.tobytes(), 'Gameplay record changed'
    for expected, _, _, _ in valley.ground:
        p, _ = mesh()
        assert np.array_equal(p[:len(expected)], expected), 'Terrain changed'
    river, _ = mesh()
    flow, depth = array(2), array(4)
    assert np.array_equal(flow, valley.river[4])
    assert np.array_equal(river[:, [0,2]], valley.river[0][:, [0,2]])
    assert np.max(abs(depth[:,2] - (river[:,1] - valley.floor_at(river[:,0], river[:,2])))) < .0001
    counts, clusters = Counter(), defaultdict(list)
    tris = Counter()
    variants = number()
    for _ in range(variants):
        name = blob().decode()
        p, f = mesh()
        uv = array(2)
        assert len(uv) == len(p) and np.isfinite(uv).all()
        rows = np.concatenate([array(16) for _ in range(number())])
        assert np.isfinite(rows).all() and len(rows), name
        assert np.min(np.linalg.det(rows[:,:12].reshape(-1,3,4)[:,:,:3])) > 0, name
        counts[name] += len(rows)
        clusters[name].append(rows)
        tris[name] += len(f)
    assert blob() == valley.flight and not stream.read()
    assert counts['trunk'] == len(valley.trees)
    for kind in ('root','limb','crown'):
        for a,b in zip(clusters['trunk'], clusters[kind], strict=True):
            assert np.array_equal(a,b), f'{kind} detached from climbing trunk'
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
        valley.out = valley.root/'tests/valley'
    print('Testing', valley.out)
    river, current = read_bake(valley.out/'scene.bin')
    shore_error(river)
    if args.old:
        old_water, old = read_bake(args.old)
        assert np.array_equal(river, old_water), 'River mesh changed'
        for kind in ('trunk', 'crown','limb','root'):
            assert np.array_equal(current[kind], old[kind]), f'{kind} moved'
        print('Identical river geometry, trunk, crown, limb and root transforms')
