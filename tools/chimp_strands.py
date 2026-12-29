"""Turn the hair cards of a chimp into single hairs for Unreal's groom system.

    python tools/chimp_strands.py [--dir tests/characters] [--out unreal/Intermediate/Western]
        [--coat coarse]

Reads <name>.bin of tools/western.py and writes <name>_strands.bin. The hairs
follow the cards, so the coat keeps its partings, lengths and grey hairs. A
record holds, in the axes and metres of the other files, five points per hair:
positions, widths, colours (linear) and a random order, best first, so that any
first part of the list is an even, thinner coat.
"""
import argparse
from pathlib import Path
import struct
import zlib

import numpy as np

if __package__:
    from .western_check import read
else:
    from western_check import read

VARIANTS = ('male', 'female', 'juvenile')
POINTS = 5
# For each coat: hairs drawn from an ordinary card (a guard card is one hair
# already), extra hairs where the cards leave the skin bare, how thick the hairs
# are, and how far their tips stand off, in metres.
COATS = {
    'fine': (2., 22000, 1., 0.),
    'fuller': (2.4, 32000, 1.3, .002),
    'coarse': (2.7, 40000, 1.6, .004),
    'shaggy': (3.2, 52000, 2., .007),
}
# Real chimpanzee hair is about .1 mm thick. A screen at arm's length from the
# animal can't show that, and a coat of so few would be bald. In centimetres.
WIDTH, GUARD = .052, .040


def unit(v):
    return v/np.maximum(1e-9, np.linalg.norm(v, axis=-1, keepdims=True))


def in_fold(p):
    """The deep fold between belly and thigh that M_Coat leaves bare."""
    x, y, z = p[:, 2]*100, -p[:, 0]*100, p[:, 1]*100
    away = np.stack((x+28.5, z-70.5), 1)
    along = np.array((6., -3.2))
    away -= along*np.clip(away@along/(along@along), 0, 1)[:, None]
    return (np.linalg.norm(away, axis=1) < 5.) & (abs(y) < 21.5)


def furry(at, skin):
    """0 on the bare skin of face, ears, hands and feet, 1 in the coat."""
    p, bare = skin[0].astype(np.float32), skin[5][:, 4]
    size, near = (p*p).sum(1), np.zeros(len(at), int)
    for start in range(0, len(at), 512):
        near[start:start+512] = (size-2*at[start:start+512].astype(np.float32)@p.T).argmin(1)
    return 1-np.clip(bare[near]/.3, 0, 1)


def undercoat(skin, roots, cards, grey, thin, rng):
    """Short hairs for the flanks and the neck, where the cards are few and the
    painted skin shows between them. They lie the way the cards near them lie."""
    p, n, _, _, f, uv = skin
    bare, blue, green = uv[:, 4], uv[:, 8], uv[:, 7]
    tri = p[f].astype(float)
    area = np.linalg.norm(np.cross(tri[:, 1]-tri[:, 0], tri[:, 2]-tri[:, 0]), axis=1)/2
    # Skin of the face, hands, feet and ears has no coat.
    open_skin = np.maximum(np.maximum(bare, blue), green*2)[f].max(1)
    area *= open_skin < .08
    face = rng.choice(len(f), thin*2, p=area/area.sum())
    b = rng.exponential(size=(len(face), 3))
    b /= b.sum(1, keepdims=True)
    at = (tri[face]*b[:, :, None]).sum(1)
    up = unit((n[f[face]]*b[:, :, None]).sum(1))
    near, gap = np.zeros(len(at), int), np.zeros(len(at))
    some = roots[::4].astype(np.float32)
    for start in range(0, len(at), 512):
        q = at[start:start+512].astype(np.float32)
        d = (q*q).sum(1)[:, None]-2*q@some.T+(some*some).sum(1)
        k = np.argpartition(d, 4, axis=1)[:, :5]
        dist = np.sqrt(np.maximum(0, np.take_along_axis(d, k, 1)))
        near[start:start+512] = k[np.arange(len(q)), dist.argmin(1)]*4
        gap[start:start+512] = dist.max(1)
    # The five nearest of a quarter of the cards lie within this circle: the
    # wider it is, the barer the place.
    wanted = np.clip((gap-.011)/.016, 0, 1)**1.5
    pick = rng.choice(len(at), min(thin, int((wanted > 0).sum())), replace=False, p=wanted/wanted.sum())
    at, up, near = at[pick], up[pick], near[pick]
    c = cards[near]
    along = c[:, 4]-c[:, :2].mean(1)
    along = unit(along-up*(along*up).sum(1, keepdims=True)+rng.normal(size=at.shape)*.002)
    long = np.clip(rng.normal(.030, .007, len(at)), .014, .05)[:, None]
    side = unit(np.cross(along, up))*.004
    ground = at-up*.0006
    middle = ground+along*long*.54+up*long*.15
    tip = ground+along*long+up*long*.17
    made = np.stack((ground-side, ground+side, middle-side*.9, middle+side*.9, tip), 1)
    return made, grey[near]*.6, up


def strands(parts, coat='coarse', seed=71):
    per_card, thin, coarse, loft = COATS[coat]
    p, n, _, _, _, uv = parts['GuardHair']
    rng = np.random.default_rng(seed)
    cards, uv = p.reshape(-1, 5, 3).astype(float), uv.reshape(-1, 5, 2)
    grey = np.floor(uv[:, 0, 0])/15
    tile = np.floor((uv[:, 0, 0] % 1)*4+.001).astype(int)+4*np.floor(uv[:, 0, 1]*4+.001).astype(int)
    outward = unit(n.reshape(-1, 5, 3)[:, 0])
    keep = ~(in_fold(cards[:, :2].mean(1)) & (abs(outward[:, 0]) < .77))
    cards, grey, tile, outward = cards[keep], grey[keep], tile[keep], outward[keep]
    guard = tile >= 14
    more, tint, up = undercoat(parts['fur'], cards[:, :2].mean(1), cards, grey, thin, rng)
    # The few hairs of the face stay fine in every coat. Thick, they look like ink.
    full = furry(cards[:, :2].mean(1), parts['fur'])
    bare = in_fold(more[:, :2].mean(1)) & (abs(up[:, 0]) < .77)
    more, tint, up = more[~bare], tint[~bare], up[~bare]
    cards, grey, outward = np.concatenate((cards, more)), np.concatenate((grey, tint)), np.concatenate((outward, up))
    guard = np.concatenate((guard, np.ones(len(more), bool)))
    full = np.concatenate((full, np.ones(len(more))))
    per_card = 2+(per_card-2)*full[~guard]
    each = per_card.astype(int)+(rng.random(len(per_card)) < per_card % 1)
    pick = np.concatenate((np.flatnonzero(guard), np.repeat(np.flatnonzero(~guard), each)))
    first = np.concatenate((np.ones(guard.sum(), bool), np.concatenate([np.arange(k) == 0 for k in each])))
    c, g, single, up, full = cards[pick], grey[pick], guard[pick], outward[pick], full[pick]
    root, middle, tip = c[:, :2].mean(1), c[:, 2:4].mean(1), c[:, 4]
    half = (c[:, 1]-c[:, 0])/2
    count = len(pick)

    # The parabola through the three heights of the card.
    a = .54
    bend = ((middle-root)/a-(tip-root))/(a-1.)
    rise = (tip-root)-bend
    length = np.where(first, rng.uniform(.88, 1., count), rng.uniform(.5, .97, count))
    # Within a lock, hairs start apart and lean together, as in the atlas.
    start = np.where(single, 0., rng.uniform(-.85, .85, count))
    stray = np.where(single, 0., rng.uniform(-.28, .28, count))
    wave, turn, phase = rng.uniform(.02, .12, count), rng.uniform(3, 9, count), rng.uniform(0, 6.3, count)
    lift = rng.uniform(-.0012, .0022, count)*np.where(single, 0, 1)+loft*full*rng.uniform(.3, 1., count)
    points, widths, colors = [], [], []
    thick = (1+(coarse-1)*full)*np.where(single, GUARD, WIDTH)*rng.uniform(.72, 1.25, count)
    pigment = rng.uniform(.25, 1., count)
    dark, pale = np.array((.0165, .0142, .0131)), np.array((.17, .163, .147))
    dye = dark+(pale-dark)*(g**3)[:, None]
    for s in np.linspace(0, 1, POINTS)**.9:
        t = s*length
        across = start*(1-.62*t**1.5)+stray*t*t+wave*np.sin(t*turn+phase)*np.sqrt(t)
        points.append(root+rise*t[:, None]+bend*(t*t)[:, None]+half*across[:, None]+up*(lift*t)[:, None])
        widths.append(thick*(1.-.78*s**2.2))
        colors.append(dye*(.32+.52*pigment+.30*t)[:, None])
    points, widths, colors = (np.stack(v, 1).astype(np.float32) for v in (points, widths, colors))

    # Shuffled, but every place on the body in turn: sort along a curve through
    # space and deal the hairs out in rounds.
    q = ((root-root.min(0))/np.ptp(root, axis=0).max()*1023).astype(np.uint64)
    code = np.zeros(count, np.uint64)
    for bit in range(10):
        for axis in range(3):
            code |= ((q[:, axis] >> np.uint64(bit)) & np.uint64(1)) << np.uint64(3*bit+axis)
    line = np.argsort(code, kind='stable')
    rounds = 64
    rank = (np.arange(count)*39 % rounds)*count+rng.permutation(count)
    order = line[np.argsort(rank, kind='stable')]
    return points[order], widths[order], colors[order]


def write(path, arrays):
    raw = b''.join(struct.pack('<I', a.nbytes)+a.astype('<f4').tobytes() for a in arrays)
    raw = struct.pack('<I', POINTS)+raw
    path.write_bytes(struct.pack('<I', len(raw))+zlib.compress(raw, 6))


if __name__ == '__main__':
    base = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--dir', type=Path, default=base/'tests/characters')
    parser.add_argument('--out', type=Path, default=base/'unreal/Intermediate/Western')
    parser.add_argument('--coat', choices=COATS, default='coarse')
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    for name in VARIANTS:
        parts = read(args.dir/f'{name}.bin')[2]
        hair = parts['GuardHair']
        made = strands(parts, args.coat)
        p, w, c = made
        assert all(np.isfinite(a).all() for a in made) and w.min() > 0 and c.min() > 0
        # The new hairs must stay within the coat of cards.
        box = hair[0].min(0)-.01, hair[0].max(0)+.01
        assert (p >= box[0]).all() and (p <= box[1]).all(), name
        write(args.out/f'{name}_strands.bin', made)
        run = np.linalg.norm(np.diff(p, axis=1), axis=2).sum(1)*100
        print(f'{name}: {len(p)} hairs, {p.shape[0]*POINTS} points, {np.median(run):.1f} cm long, longest {run.max():.1f}')
