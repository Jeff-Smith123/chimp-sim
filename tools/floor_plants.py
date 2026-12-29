"""Pictures of the low plants from straight above, for the floor to wear.

From a limb the floor is too far away for shoots, grass and leaf litter to be
drawn, and it looked like a bare brown sheet with a few plants on it. The floor
paints these pictures on itself where the camera is well above it. See
FloorHerbs.inl. Only CC0 plants, so that the sheet may go anywhere.

tools/valley.py makes the sheet with the level. Run this file to make only the
sheet, from the level that is there.
"""
import io
import struct
import zlib
from pathlib import Path

import cv2
import numpy as np
from scipy.ndimage import distance_transform_edt, gaussian_filter

side, cell = 4, 512
# Kind of mesh, how many tiles, and how many plants on each. Rows of the sheet
# are the four groups that Herbs picks from: ferns, broad leaves, carpets of
# low herbs, and bushes.
plan = [[('fern_02', 4, 2)], [('calathea_orbifolia_01_leaves', 2, 2), ('anthurium_botany_01_leaves', 2, 2)],
        [('nettle_plant', 2, 26), ('shrub_sorrel_01', 2, 40)], [('shrub_01_leaves', 4, 2)]]


def linear(c): return np.where(c <= .04045, c/12.92, ((c+.055)/1.055)**2.4)


def coded(c): return np.where(c <= .0031308, c*12.92, 1.055*np.maximum(c, 1e-9)**(1/2.4)-.055)


def above(p, n, c, f, uv, leaf, rng, samples=1_600_000):
    """One plant from above as linear colour and cover, at twice the size."""
    size = cell*2
    corner = p[f]
    area = np.linalg.norm(np.cross(corner[:, 1]-corner[:, 0], corner[:, 2]-corner[:, 0]), axis=1)
    middle = (p[:, [0, 2]].max(0)+p[:, [0, 2]].min(0))/2
    # The tips of the longest leaves may touch the edge of the tile.
    reach = np.quantile(np.linalg.norm(p[:, [0, 2]]-middle, axis=1), .985)*1.02
    pick = rng.choice(len(f), samples, p=area/area.sum())
    a, b = rng.random((2, samples))
    over = a+b > 1
    a[over], b[over] = 1-a[over], 1-b[over]
    w = np.stack([1-a-b, a, b], 1)[:, :, None]
    at = (corner[pick]*w).sum(1)
    coord = (uv[f[pick]]*w).sum(1)
    h, wide = leaf.shape[:2]
    texel = leaf[(coord[:, 1]*h).astype(int) % h, (coord[:, 0]*wide).astype(int) % wide]
    seen = texel[:, 3] > .38
    at, texel, pick = at[seen], texel[seen], pick[seen]
    flat = np.cross(corner[:, 1]-corner[:, 0], corner[:, 2]-corner[:, 0])
    up = np.abs(flat[:, 1])/np.maximum(np.linalg.norm(flat, axis=1), 1e-9)
    # Low leaves lie in the shade of the high ones.
    level = (at[:, 1]-p[:, 1].min())/max(np.ptp(p[:, 1]), 1e-6)
    shade = (.30+.70*np.clip(level*1.25, 0, 1))*(.55+.45*up[pick])
    colour = linear(texel[:, :3])*np.clip((c[f[pick, 0], :3]), 0, 1.5)*shade[:, None]
    here = ((at[:, [0, 2]]-middle)/reach*.5+.5)*size
    inside = ((here > 2) & (here < size-2)).all(1)
    at, colour, (i, j) = at[inside], colour[inside], here[inside].astype(int).T
    order = np.argsort(at[:, 1])
    picture = np.zeros((size, size, 3))
    cover = np.zeros((size, size))
    picture[j[order], i[order]] = colour[order]
    cover[j, i] = 1
    # Close the pinholes between the samples.
    near = distance_transform_edt(cover == 0, return_indices=True)
    hole = (near[0] > 0) & (near[0] < 1.5) & (gaussian_filter(cover, 1.) > .45)
    picture[hole] = picture[near[1][0][hole], near[1][1][hole]]
    cover[hole] = 1
    small = lambda x: x.reshape(cell, 2, cell, 2, *x.shape[2:]).mean((1, 3))
    weight = small(cover)
    picture = small(picture*cover[:, :, None])/np.maximum(weight, 1e-6)[:, :, None]
    return picture, weight


def group_of(plants, count, rng):
    """Several plants on one tile, the last ones on top, with a ragged edge."""
    picture, cover = np.zeros((cell, cell, 3), np.float32), np.zeros((cell, cell), np.float32)
    for k in range(count):
        colour, weight = plants[k % len(plants)]
        size = (.86 if count < 4 else 2.1/np.sqrt(count))*rng.uniform(.75, 1.15)
        turn = rng.uniform(0, 2*np.pi)
        far = max(0., .5-.5*size)*(.55 if count < 4 else 1.)*np.sqrt(rng.random())
        way = rng.uniform(0, 2*np.pi)
        co, si = np.cos(turn)*size, np.sin(turn)*size
        middle = cell*(.5+far*np.array([np.cos(way), np.sin(way)]))
        m = np.array([[co, -si, 0], [si, co, 0]])
        m[:, 2] = middle-m[:, :2]@[cell/2, cell/2]
        put = lambda a: cv2.warpAffine(a.astype(np.float32), m, (cell, cell), flags=cv2.INTER_AREA)
        w = put(weight)
        # A soft shadow of the new plant on those below it.
        under = cv2.GaussianBlur(w, (0, 0), cell*.02*size**.5)
        picture = picture*(1-.55*under*(1-w))[:, :, None]*(1-w)[:, :, None]+put(colour*weight[:, :, None])*rng.uniform(.8, 1.2)
        cover = cover+(1-cover)*w
    return picture/np.maximum(cover, 1e-6)[:, :, None], cover


def sheet(out, meshes):
    """`meshes` maps a kind to its variants as (p, n, c, f, uv) arrays."""
    out = Path(out)
    rng = np.random.default_rng(712)
    colour = np.zeros((side*cell, side*cell, 3))
    cover = np.zeros((side*cell, side*cell))
    for row, group in enumerate(plan):
        column = 0
        for kind, tiles, many in group:
            leaf = cv2.imread(str(out/(kind+'_leaf.png')), cv2.IMREAD_UNCHANGED)[:, :, [2, 1, 0, 3]]/255.
            plants = [above(*m, leaf, rng) for m in meshes[kind][:4]]
            for k in range(tiles):
                picture, weight = group_of(plants[k % len(plants):]+plants[:k % len(plants)], many, rng)
                # All tiles get one middle brightness. The floor tints them.
                light = (picture*weight[:, :, None]).sum((0, 1))@[.2126, .7152, .0722]/weight.sum()
                spot = np.s_[row*cell:(row+1)*cell, column*cell:(column+1)*cell]
                colour[spot], cover[spot] = picture*(.10/light), weight
                print(f'{kind} {k}: covers {weight.mean():.2f}', flush=True)
                column += 1
        assert column == side
    # Colour runs on under the clear parts, or the edges would turn dark in
    # the smaller mips.
    near = distance_transform_edt(cover < .25, return_indices=True, return_distances=False)
    colour = colour[tuple(near)]
    image = np.dstack([coded(colour.clip(0, 1))[:, :, ::-1], cover])
    if not cv2.imwrite(str(out/'Herbs.png'), np.uint8(np.rint(image*255).clip(0, 255))): raise IOError('Herbs.png')


def main():
    out = Path(__file__).resolve().parents[1]/'unreal/Intermediate/Valley'
    stream = io.BytesIO(zlib.decompress((out/'scene.bin').read_bytes()[4:]))
    number = lambda: struct.unpack('<I', stream.read(4))[0]
    block = lambda: stream.read(number())
    skip = lambda: stream.seek(number(), 1)
    wanted = {kind: [] for row in plan for kind, _, _ in row}
    number()
    # The start, heights, water and trees, 65 pieces of ground and river, and
    # the water's surface: four blocks each but the last.
    for _ in range(4+65*4+2): skip()
    for _ in range(number()):
        kind = block().decode()
        mesh = [np.frombuffer(block(), t).reshape(-1, k) for t, k in (('<f4', 3), ('<f4', 3), ('<f4', 4), ('<i4', 3), ('<f4', 2))]
        if kind in wanted: wanted[kind].append(mesh)
        for _ in range(number()): skip()
    sheet(out, wanted)


if __name__ == '__main__':
    main()
