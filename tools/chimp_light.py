"""Make the lighter chimps that are drawn from a few metres away.

    python tools/chimp_light.py [--dir unreal/Intermediate/Western]

Reads <name>.bin of tools/western.py and writes <name>_light.bin beside it.
Every bone stays, so both meshes take the same pose. Needs meshoptimizer.
"""
import argparse
import ctypes
from pathlib import Path
import struct
import zlib

import meshoptimizer
from meshoptimizer import _loader
import numpy as np

if __package__:
    from .western_check import read
else:
    from western_check import read

# The Python package forgets to declare this function.
_floats, _ints = ctypes.POINTER(ctypes.c_float), ctypes.POINTER(ctypes.c_uint)
_call = _loader.lib.meshopt_simplifyWithAttributes
_call.argtypes = [_ints, _ints, ctypes.c_size_t, _floats, ctypes.c_size_t, ctypes.c_size_t, _floats, ctypes.c_size_t,
                  _floats, ctypes.c_size_t, ctypes.POINTER(ctypes.c_ubyte), ctypes.c_size_t, ctypes.c_float, ctypes.c_uint, _floats]
_call.restype = ctypes.c_size_t

VARIANTS = ('male', 'female', 'juvenile')
# Share of the guard hair cards that stay, and how much wider those grow to cover
# for the others. With half of them and 1.8 the coat looked coarse and bright
# in the game at 5 m.
KEEP, WIDER = 2/3, 1.3
# Share of the triangles that stay on the body, the face and the eyes.
BODY = .3


def spread(p):
    """Order points along a curve through space, so that every n-th is an even sample."""
    q = ((p-p.min(0))/np.ptp(p, axis=0).max()*1023).astype(np.uint64)
    code = np.zeros(len(p), np.uint64)
    for bit in range(10):
        for axis in range(3):
            code |= ((q[:, axis] >> np.uint64(bit)) & np.uint64(1)) << np.uint64(3*bit+axis)
    return np.argsort(code, kind='stable')


def thin_hair(p, n, bones, weights, f, uv):
    # Five vertices per card: two pairs and a tip.
    cards = p.reshape(-1, 5, 3).copy()
    assert np.array_equal(f.reshape(-1, 9)-5*np.arange(len(cards))[:, None], np.tile(f[:3].reshape(-1), (len(cards), 1)))
    order = spread(cards[:, :2].mean(1))
    keep = np.sort(order[np.floor(np.arange(int(len(order)*KEEP))/KEEP).astype(int)])
    cards = cards[keep]
    for pair in (cards[:, 0:2], cards[:, 2:4]):
        middle = pair.mean(1, keepdims=True)
        pair[:] = middle+(pair-middle)*WIDER
    rows = (keep[:, None]*5+np.arange(5)).reshape(-1)
    faces = (f[:3].reshape(-1)+5*np.arange(len(keep))[:, None]).reshape(-1, 3)
    return cards.reshape(-1, 3), n[rows], bones[rows], weights[rows], faces, uv[rows]


def simplify(p, n, bones, weights, f, uv, lids=()):
    """Fewer triangles between the same vertices, so that all their data still fits.

    The eyelids stay whole: a coarser edge leaves the eye open in a blink."""
    index = np.ascontiguousarray(f.reshape(-1), np.uint32)
    out = np.zeros_like(index)
    # The normals count too, or folds of the face and hands go flat first.
    lock = ((weights*np.isin(bones, lids)).sum(1) > .001).astype(np.uint8)
    count = meshoptimizer.simplify_with_attributes(
        out, index, np.ascontiguousarray(p, np.float32), np.ascontiguousarray(n, np.float32), np.full(3, .02, np.float32),
        vertex_lock=lock, target_index_count=int(len(index)*BODY)//3*3, target_error=.02)
    out = out[:count]
    used, faces = np.unique(out, return_inverse=True)
    return p[used], n[used], bones[used], weights[used], faces.reshape(-1, 3), uv[used]


def write(path, bones, parents, parts):
    out = [struct.pack('<I', len(bones))]

    def block(data):
        out.extend((struct.pack('<I', len(data)), data))

    for (name, place), parent in zip(bones.items(), parents):
        block(name.encode())
        out.append(struct.pack('<I', parent+1))
        block(place.astype('<f4').tobytes())
    out.append(struct.pack('<I', len(parts)))
    for name, arrays in parts.items():
        block(name.encode())
        for a, kind in zip(arrays, ('<f4', '<f4', '<i4', '<f4', '<i4', '<f4')):
            block(np.ascontiguousarray(a, kind).tobytes())
    raw = b''.join(out)
    path.write_bytes(struct.pack('<I', len(raw))+zlib.compress(raw, 6))


def lighten(source, target):
    bones, parents, parts = read(source)
    lids = [i for i, name in enumerate(bones) if 'eyelid' in name]
    light = {name: thin_hair(*mesh) if name == 'GuardHair' else simplify(*mesh, lids) for name, mesh in parts.items()}
    write(target, bones, parents, light)
    # Read it back: the import into Unreal trusts these files.
    again, parents2, stored = read(target)
    assert list(again) == list(bones) and parents2 == parents and list(stored) == list(parts)
    for name, mesh in stored.items():
        p, n, b, w, f, uv = mesh
        assert f.min() >= 0 and f.max() < len(p) and np.isfinite(p).all(), name
        assert np.allclose(w.sum(1), 1., atol=.002) and b.min() >= 0 and b.max() < len(bones), name
        # A single longest hair may go; a limb may not.
        assert (np.linalg.norm(np.ptp(p, axis=0)-np.ptp(parts[name][0], axis=0)) < (.06 if name == 'GuardHair' else .01)), (name, 'changed size')
        print(f'{target.stem} {name}: {len(parts[name][4])} to {len(f)} triangles')


if __name__ == '__main__':
    root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--dir', type=Path, default=root/'unreal/Intermediate/Western')
    parser.add_argument('--out', type=Path)
    args = parser.parse_args()
    for name in VARIANTS:
        lighten(args.dir/f'{name}.bin', (args.out or args.dir)/f'{name}_light.bin')
