"""The open canopy: which trees stand, and the great limbs that join them.

Real forest at Ngogo has some fifty big crowns per hectare, 25 to 40 m tall,
with a clear space of 10 to 15 m beneath them. Crowns touch, and chimpanzees
cross from one to the next along limbs as thick as their own body. The level
used to have three times as many trunks and no limbs.

`plan` thins the trees and lays one limb from each side of every gap between
two neighbouring giants, so that their ends pass within arm's reach. Metres,
Y up. The same centre lines go into the level as walkable supports.
"""
import numpy as np
from scipy.interpolate import PchipInterpolator, make_interp_spline
from scipy.ndimage import gaussian_filter
from scipy.spatial import Delaunay, cKDTree

if __package__:
    from .canopy import normalize, radial, up, tau
else:
    from canopy import normalize, radial, up, tau

# Gap between giants, and between the slender trees and everything else.
spacing, understorey = 12.5, 4.6
# Tallest gap that two limbs still bridge.
widest = 27.
kinds = 4     # of bark, see species in canopy.py
shapes = 3    # limbs of each kind
reach = 10.   # length of a limb before scaling
girth = .36   # radius of a limb where it leaves the trunk
stations = 25 # points in the centre line that the game gets
sink = .42    # a limb starts this deep inside the trunk
trunk = .62   # radius of the trunk that the foot of a limb is shaped for


def flare(along, most, fade):
    """How much a branch widens towards the wood that carries it."""
    return 1+(most-1)*np.exp(-along/fade)


def tail(path, size, rise, lengths=(.4, .8, 1.2, 1.23, 1.26), widths=(.96, .92, .88, .60, .10)):
    """Let a branch run on past its end. It turns up by `rise`, then goes
    straight and thins out within the first shoot of its foliage, so that no
    log stops in mid-air. Returns the longer branch and where the shoot sits."""
    ahead = normalize(path[-1]-path[-2])
    lift = normalize(up-ahead*ahead[1])
    way = normalize(ahead*np.cos(rise)+lift*np.sin(rise))
    steps = np.diff(np.r_[0., lengths])
    turn = np.array([.3, .65, 1., 1., 1.])[:, None]
    more = path[-1]+np.cumsum(normalize(ahead*(1-turn)+way*turn)*steps[:, None], 0)
    return np.vstack([path, more]), np.r_[size, size[-1]*np.array(widths)], more[2]-.08*way, way


def thin(trees, home, always=()):
    """Indices of the trees to keep, giants first marked in a mask."""
    rng = np.random.default_rng(90210)
    height, radius = trees[:, 4], trees[:, 3]
    tall = (height >= 14.5) & (radius >= .5)
    # The stoutest and tallest claim their space first.
    claim = radius/.7+height/22+rng.uniform(0, .55, len(trees))
    claim[list(always)] += 9
    xz = trees[:, [0, 2]]
    giants = []
    grid = cKDTree(xz)
    free = tall.copy()
    for i in np.argsort(-claim):
        if not free[i]: continue
        giants.append(i)
        free[grid.query_ball_point(xz[i], spacing)] = False
    giant = np.zeros(len(trees), bool)
    giant[giants] = True
    # Slender trees fill the shade below. They keep off the trunks of giants
    # and off each other, and leave whole glades empty.
    keep = giant.copy()
    keep[list(always)] = True
    glade = np.sin(.043*xz[:, 0]+1.2*np.sin(.031*xz[:, 1]))+np.sin(.051*xz[:, 1]-.02*xz[:, 0])
    for i in rng.permutation(len(trees)):
        if keep[i] or radius[i] > .42 or rng.random() > .52-.22*glade[i]: continue
        near = grid.query_ball_point(xz[i], understorey)
        if not keep[near].any(): keep[i] = True
    return np.flatnonzero(keep), giant


def links(trees, giant, rng):
    """Pairs of giants with the height at which their limbs meet."""
    ids, everyone = np.flatnonzero(giant), trees[:, [0, 2]]
    xz = trees[ids][:, [0, 2]]
    mesh = Delaunay(xz)
    pairs = np.unique(np.sort(np.vstack([mesh.simplices[:, [a, b]] for a, b in ((0, 1), (1, 2), (0, 2))]), 1), axis=0)
    gap = np.linalg.norm(xz[pairs[:, 0]]-xz[pairs[:, 1]], axis=1)
    pairs = pairs[np.argsort(gap)]
    used = {i: [] for i in range(len(ids))}
    found = []
    for a, b in pairs:
        gap = np.linalg.norm(xz[a]-xz[b])
        if gap > widest: continue
        A, B = trees[ids[a]], trees[ids[b]]
        low = max(A[1], B[1])+8.5
        high = min(A[1]+A[4], B[1]+B[4])-.6
        if high < low: continue
        # A trunk between them would stand in the way of whoever walks there.
        t = np.clip((everyone-A[[0, 2]])@(B-A)[[0, 2]]/gap**2, 0, 1)
        off = np.linalg.norm(A[[0, 2]]+t[:, None]*(B-A)[[0, 2]]-everyone, axis=1)-trees[:, 3]
        off[[ids[a], ids[b]]] = 9
        if off[trees[:, 1]+trees[:, 4] > low].min(initial=9) < 1.7: continue
        heading = np.arctan2(*(xz[b]-xz[a]))
        best, prefer = None, rng.choice([1., 4.5, 9.], p=[.45, .3, .25])
        for level in rng.uniform(low, high, 14):
            # Keep limbs of one tree apart, most of all those side by side.
            room = 9.
            for tree, way in ((a, heading), (b, heading+np.pi)):
                for other, h in used[tree]:
                    aside = abs((way-other+np.pi) % tau-np.pi)
                    room = min(room, abs(h-level)+3.4*aside)
            # Beyond that, half the limbs stay low, where a chimp gets on.
            score = min(room, 4.2)-.10*abs(level-low-prefer)
            if best is None or score > best[0]: best = (score, room, level)
        if best[1] < 1.9: continue
        used[a].append((heading, best[2]))
        used[b].append((heading+np.pi, best[2]))
        found.append((ids[a], ids[b], best[2]))
    return found


def wander(rng, count, size):
    """A smooth random line that starts and ends at zero."""
    knots = np.linspace(0, 1, count)
    values = rng.normal(0, size, count)
    values[[0, -1]] = 0
    return make_interp_spline(knots, values, k=3)


def bark_tube(m, path, radius, rng, kind, colour=.9, ribs=1., rows=None, sides=30, moss=0., seat=None, blend=1.):
    """A sweep with folds, knots and an uneven outline. `path` may be coarse.
    `seat` moves points onto the wood that carries it, which shapes the first
    `blend` metres into a foot that grows out of that wood."""
    at = np.r_[0, np.linalg.norm(np.diff(path, axis=0), axis=1).cumsum()]
    length = at[-1]
    rows = rows or max(12, int(length*9))
    s = np.r_[0., .004, .012, np.linspace(.025, .975, rows-6), .988, .996, 1.]
    p = make_interp_spline(at/length, path, k=3)(s)
    r = PchipInterpolator(at/length, radius)(s)
    r[-3:] *= [.92, .66, .05]
    ahead = normalize(np.gradient(p, s, axis=0))
    side = normalize(np.cross(ahead[0], up if abs(ahead[0, 1]) < .9 else np.eye(3)[0]))
    frames = []
    for v in ahead:
        side = normalize(side-v*(side@v))
        frames.append((side, np.cross(v, side)))
    frames = np.array(frames)
    a = np.linspace(0, tau, sides+1)
    phase = rng.uniform(0, tau, 6)
    z = (s*length)[:, None]
    twist = a+.16*z+.3*np.sin(.7*z+phase[0])
    # Broad flutes, like tendons under the bark, and small lumps on them.
    shape = .055*np.cos(2*twist+phase[1])+.040*np.cos(3*twist+phase[2]+.5*np.sin(z))
    shape = shape+.022*np.cos(5*twist+phase[3])*np.sin(1.3*z+phase[4])+.012*np.cos(9*twist+2.2*z)
    shape = shape+.030*np.sin(2.3*z+phase[5]+a)*np.sin(5.1*z+phase[1])
    for _ in range(int(length*.7)):
        # Scars where a branch fell, closed by a ring of new wood.
        q, t, w = rng.uniform(.6, length*.93), rng.uniform(0, tau), rng.uniform(.6, 1.25)
        across = np.arccos(np.clip(np.cos(a-t), -1, 1))*np.interp(q/length, s, r)
        d = np.hypot(across, z-q)/(np.interp(q/length, s, r)*.55*w)
        shape = shape+.17*w*np.exp(-d*d*1.5)-.20*w*np.exp(-d*d*7.)
    full = r[:, None]*(1+ribs*shape)
    out = np.cos(a)[None, :, None]*frames[:, None, 0]+np.sin(a)[None, :, None]*frames[:, None, 1]
    if moss:
        # Cushions of moss and matted roots on top, a few centimetres thick,
        # and furrows in the bark below them.
        cell = length/rows, tau*np.mean(r)/sides
        def lumps(size):
            field = gaussian_filter(rng.normal(size=(len(s), sides)), (size/cell[0], size/cell[1]), mode=('nearest', 'wrap'))
            return np.column_stack([field, field[:, 0]])/field.std()
        above = np.clip((out[:, :, 1]-.15)/.6, 0, 1)
        patch = np.clip(.55+.7*lumps(.30), 0, 1)
        full = full+moss*above*patch*(.018+.011*lumps(.045)+.006*lumps(.020))+.0035*lumps(.022)*np.clip(r/.2, 0, 1)[:, None]
    pts = p[:, None]+out*full[:, :, None]
    if seat:
        hold = np.clip(1.35*(1-s*length/blend), 0, 1)[:, None, None]**2
        pts = pts+hold*(seat(pts-(p-p[0])[:, None])+(p-p[0])[:, None]-pts)
    around = np.gradient(pts, axis=1)
    around[:, 0] = around[:, -1] = (pts[:, 1]-pts[:, -2])*.5
    n = normalize(np.cross(around, np.gradient(pts, axis=0)))
    n = np.where((n*out).sum(2, keepdims=True) < 0, -n, n)
    turns = max(1, round(tau*np.mean(r)/1.1))
    uv = np.stack(np.broadcast_arrays(a/tau*turns+phase[0], z/1.35), 2)
    # The folds hold dirt. The underside is damp and dark.
    shade = colour*np.clip(.90+2.2*shape+.10*n[:, :, 1], .45, 1.06)
    # Dark in the crotch where it leaves the wood that carries it.
    if seat: shade = shade*np.clip(.74+.26*z/blend, 0, 1)
    m.grid(pts, n, uv, np.stack([shade, shade*.985, shade*.96, np.full_like(shade, kind/(kinds-1))], 2))
    return p, r


class Bough:
    """One limb shape: its wood, centre line and where foliage grows on."""

    def __init__(self, Model, kind, shape, seed):
        rng = np.random.default_rng(seed+7000+17*kind+shape)
        u = rng.uniform
        self.kind, self.wood, self.tips = kind, Model(), []
        # Leaves the trunk at some 35 degrees, levels off, then sags a little
        # under its own weight before the end turns to the light.
        t = np.r_[0, .02, .04, .06, .08, .11, .15, np.linspace(.2, 1, 17)]
        lift = u(1.0, 1.7)
        rise = lift*(1-np.exp(-4.2*t))-.45*np.sin(np.pi*np.clip((t-.25)/.75, 0, 1))*u(.4, 1.1)+.40*np.clip((t-.75)/.25, 0, 1)**2
        sway, heave = wander(rng, 7, .27), wander(rng, 8, .09)
        path = np.stack([sway(t), rise+heave(t), t*reach], 1)
        # Every fork takes wood with it, so the limb steps down past each.
        forks = np.sort(u(.40, .84, 3)+[-.02, 0, .03])
        size = girth*(1.-.40*t**1.2)
        for f in forks: size = size*(1-.10/(1+np.exp(-(t-f)*60)))
        # It narrows to the first shoot of its foliage, and widens into the
        # trunk, more above and below than sideways.
        size = size*(1-.38*np.clip((t-.84)/.16, 0, 1))*flare(t*reach, 3.2, .30)

        def foot(v):
            x = .9*trunk*np.tanh(v[..., 0]/(.9*trunk))
            return np.stack([x, v[..., 1], np.sqrt(trunk**2-x*x)-trunk], -1)

        path, size, shoot, way = tail(path, size, .42)
        p, r = bark_tube(self.wood, path, size, rng, kind, sides=84, rows=300, moss=1., seat=foot, blend=1.15)
        self.tips.append((shoot, way, r[np.linalg.norm(p-shoot, axis=1).argmin()]))
        # Chimps walk as far as the foliage.
        end = int(np.searchsorted(p[:, 2], reach))+1
        self.path, self.radius = p[:end], r[:end]
        hand = 1 if u() < .5 else -1
        self.forks = []
        for j, f in enumerate(forks):
            i = int(np.searchsorted(self.path[:, 2], f*reach))
            hand = -hand
            root, thick = self.path[i], self.radius[i]*u(.50, .66)
            ahead = normalize(self.path[i+4]-self.path[i-4])
            away = normalize(np.cross(up, ahead))*hand
            long = u(2.1, 3.7)
            start = normalize(ahead*u(.8, 1.2)+away*u(.75, 1.1)+up*u(.25, .6))
            # It starts just under the bark of the limb and its foot follows
            # the bark round.
            bark = self.radius[i]
            q = np.linspace(.85*bark/long, 1, 12)[:, None]

            def saddle(v, near=cKDTree(self.path)):
                _, k = near.query(v)
                side = v-self.path[k]
                line = np.gradient(self.path, axis=0)[k]
                line = normalize(line)
                side = normalize(side-line*(side*line).sum(-1, keepdims=True))
                return self.path[k]+side*.90*self.radius[k][..., None]

            line = root+start*q*long+up*(q**2)*long*u(.10, .34)+away*np.sin(q*np.pi)*u(-.16, .16)
            width = thick*(1-.42*q[:, 0])*(1-.38*np.clip((q[:, 0]-.72)/.28, 0, 1))*flare(q[:, 0]*long-.85*bark, 2.1, .36*bark)
            line, width, shoot, way = tail(line, width, .16, (.2, .4, .6, .625, .65))
            p, r = bark_tube(self.wood, line, width, rng, kind, sides=36, rows=84, moss=.6, seat=saddle, blend=.15+1.5*bark)
            # As far as the wood is thick enough for the hands and feet.
            last = min(np.linalg.norm(p-shoot, axis=1).argmin(), np.flatnonzero(r > .06)[-1])
            some = np.linspace(0, last, 10).astype(int)
            self.forks.append(np.column_stack([p[some], r[some]]))
            self.tips.append((shoot, way, r[np.linalg.norm(p-shoot, axis=1).argmin()]))
        # Seats for ferns and moss gardens: on top, off the middle.
        self.seats = []
        for _ in range(9):
            i = int(np.searchsorted(self.path[:, 2], u(1.3, 8.2)))
            turn = u(.35, 1.15)*(1 if u() < .5 else -1)
            ahead = normalize(self.path[i+2]-self.path[i-2])
            side = normalize(np.cross(up, ahead))
            out = up*np.cos(turn)+side*np.sin(turn)
            self.seats.append((self.path[i]+out*self.radius[i]*.90, out))
        pick = np.linspace(0, len(self.path)-3, stations).astype(int)
        self.line = np.column_stack([self.path[pick], self.radius[pick]])

    def chord(self):
        return self.path[-1]


def matrix(yaw, pitch, scale):
    """Turn +Z to a compass angle and lift it. Up stays as near up as it can."""
    cy, sy, cp, sp = np.cos(yaw), np.sin(yaw), np.cos(pitch), np.sin(pitch)
    ahead = np.array([sy*cp, sp, cy*cp])
    side = np.array([cy, 0, -sy])
    return np.stack([side, np.cross(ahead, side), ahead], 1)*scale


# Foliage on a limb of each kind of bark: scan, radius at its cut, largest size.
foliage = [('tree_small_02', .080, 1.9), ('island_tree_01', .26, .92), ('tree_small_02', .080, 1.9), ('island_tree_01', .26, .92)]


def grow(Model, add, grove, trees, giant, axes, bores, bark, seed, ground):
    """Place the limbs with foliage, ferns and lianas.

    `axes[i](height)` is the middle of trunk i, `bores[i](height)` its radius
    and `bark[i]` its kind of bark.
    Returns the shapes and one row per limb: tree, shape and transform.
    """
    rng = np.random.default_rng(seed+40404)
    u = rng.uniform
    models = [[Bough(Model, k, s, seed) for s in range(shapes)] for k in range(kinds)]
    pitches = []
    placed = {(k, s): [] for k in range(kinds) for s in range(shapes)}

    def limb(tree, target):
        kind = bark[tree]
        shape = int(rng.integers(shapes))
        bough = models[kind][shape]
        x, base, z, r, h, _ = trees[tree]
        # Leave the trunk below the height of the target, by the limb's own rise.
        span = np.hypot(target[0]-x, target[2]-z)
        chord, wide = bough.chord(), span/reach
        bias = u(.75, 1.15)
        for _ in range(3):
            # Its foot fits the trunk at that height.
            root = np.clip(target[1]-chord[1]*wide*bias, base+5.5, base+h*1.02)
            bore = bores[tree](root)
            wide = min(span/reach*1.25, 1.15, bore/trunk)
        middle = axes[tree](root)
        way = radial(np.arctan2(target[0]-middle[0], target[2]-middle[2]))
        # Length and thickness scale apart, so that a long limb on a slim
        # tree stays slim.
        start, long = middle, span/reach
        for _ in range(3):
            start = middle+way*(bore*.96-sink*long)
            ahead = target-start
            far = np.linalg.norm(ahead)
            long = np.sqrt(max(far**2-(wide*np.hypot(*chord[:2]))**2, .1))/chord[2]
        size = np.array([wide, wide, long])
        local = chord*size
        pitch = np.arcsin(ahead[1]/far)-np.arcsin(local[1]/far)
        pitches.append(np.degrees(pitch))
        m = matrix(np.arctan2(ahead[0], ahead[2])-np.arctan2(local[0], local[2]), pitch, size)
        placed[kind, shape].append((tree, np.column_stack([m, start])))

    for a, b, level in links(trees, giant, rng):
        A, B = trees[a], trees[b]
        way = np.arctan2(B[0]-A[0], B[2]-A[2])
        ahead, side = radial(way), radial(way+np.pi/2)
        gap = np.hypot(B[0]-A[0], B[2]-A[2])
        # Neither limb always wins. Their ends pass side by side.
        share = np.clip(gap*u(.42, .58), 4.5, 14.5)
        meet = np.array([A[0], level, A[2]])+ahead*share
        over, apart = u(.5, 1.3), u(.50, .85)*(1 if u() < .5 else -1)
        limb(a, meet+ahead*over+side*apart+up*u(-.2, .2))
        limb(b, meet-ahead*over-side*apart+up*u(-.2, .2))

    print('Pitch of the limbs %.0f, %.0f, %.0f degrees at 5, 50 and 95%%' % tuple(np.percentile(pitches, [5, 50, 95])))
    tips, seats, rows_out = [], [], []
    for (kind, shape), entries in placed.items():
        if not entries: continue
        bough = models[kind][shape]
        m = np.array([e[1] for e in entries])
        rows = np.ones((len(m), 16))
        rows[:, :12] = m.reshape(-1, 12)
        add('bough', bough.wood, rows)
        scale = np.linalg.norm(m[:, :, 0], axis=1)
        for p, d, r in bough.tips:
            tips.append((kind, m[:, :, :3]@p+m[:, :, 3], normalize(m[:, :, :3]@d), r*scale))
        for p, out in bough.seats:
            seats.append(np.column_stack([m[:, :, :3]@p+m[:, :, 3], (m[:, :, :3]@out)/scale[:, None], scale]))
        for (tree, _), t in zip(entries, m): rows_out.append((tree, kind*shapes+shape, t))
    for kind, p, d, r in tips:
        asset, cut, most = foliage[kind]
        n = len(p)
        # A little slimmer than the wood it grows from, so that its cut edge
        # stays inside.
        size = np.clip(r/cut*.97, most*.30, most)*u(.95, 1.02, n)
        tilt = np.arccos(np.clip(d[:, 1], -1, 1))
        grove.tree(asset, *p.T, u(0, tau, n), size, tilt, np.arctan2(d[:, 0], d[:, 2]), crown=True)
    gardens(grove, np.vstack(seats), rng)
    lianas(Model, add, models, rows_out, rng, ground)
    return models, rows_out


def gardens(grove, seats, rng):
    """Ferns and broad leaves rooted in the moss on top of the limbs."""
    u = rng.uniform
    seats = seats[rng.random(len(seats)) < .52]
    which = rng.random(len(seats))
    for low, high, asset, part, variants, a, b in ((0, .68, 'fern_02', 'scan', 4, .55, 1.25),
                                                  (.68, 1, 'anthurium_botany_01', 'leaves', 4, .5, 1.0)):
        some = seats[(which >= low) & (which < high)]
        for v, s in enumerate(np.array_split(some, variants)):
            tilt = np.arccos(np.clip(s[:, 4], -1, 1))*.8
            grove.place(asset, part, v, s[:, 0], s[:, 1], s[:, 2], u(0, tau, len(s)), u(a, b, len(s)), tilt, np.arctan2(s[:, 3], s[:, 5]))


def lianas(Model, add, models, limbs, rng, ground):
    """Woody climbers. Some hang from a limb to the soil, others are slung
    from one limb to the next. A swing can use the same rows later."""
    u = rng.uniform
    lines = []
    for tree, shape, m in limbs:
        line = models[shape//shapes][shape%shapes].line
        size = np.linalg.norm(m[:, 0])
        lines.append((line[:, :3]@m[:, :3].T+m[:, 3], line[:, 3]*size))
    # Hanging ones, ten metres long before scaling. Their feet lie in a loop.
    ropes = [[], [], [], []]
    for p, r in lines:
        if rng.random() > .42: continue
        i = int(rng.integers(7, 19))
        x, y, z = p[i]
        drop = y-ground(np.array([x]), np.array([z]))[0]
        full = rng.random() < .6
        span = drop+.4 if full else u(.35, .75)*drop
        thick = u(.75, 1.6)
        yaw, v = u(0, tau), int(rng.integers(2))+2*(not full)
        turn = matrix(yaw, 0., 1.)*np.array([thick, span/10., thick])
        ropes[v].append(np.column_stack([turn, [x, y-r[i]*.2, z]]))
    for v, rows in enumerate(ropes):
        rope = Model()
        t = np.linspace(0, 1, 15)
        for strand in range(1+v % 2):
            sway = wander(rng, 6, .30)(t), wander(rng, 6, .30)(t)
            turn = 9*t+np.pi*strand
            wide = .045*(v % 2)
            path = np.stack([sway[0]+wide*np.cos(turn), -10*t, sway[1]+wide*np.sin(turn)], 1)
            taper = np.linspace(.034, .026 if v < 2 else .006, 15)*(1 if strand == 0 else .7)
            bark_tube(rope, path, taper, rng, 1, colour=.8, ribs=1.6, sides=9, rows=70)
        flat = np.ones((len(rows), 16))
        flat[:, :12] = np.array(rows).reshape(-1, 12)
        add('liana', rope, flat)
    # Slung ones. Ten metres of span and a sag of three before scaling.
    middle = np.array([p[12] for p, _ in lines])
    near = cKDTree(middle)
    slings = [[], [], []]
    for a, (p, r) in enumerate(lines):
        if rng.random() > .33: continue
        around = [b for b in near.query_ball_point(middle[a], 13.) if limbs[b][0] != limbs[a][0]]
        if not around: continue
        b = around[int(rng.integers(len(around)))]
        start, end = p[int(rng.integers(5, 17))], lines[b][0][int(rng.integers(5, 17))]
        way = end-start
        flat = np.hypot(way[0], way[2])
        if not 4. < flat < 15. or abs(way[1]) > .8*flat: continue
        length = np.linalg.norm(way)
        turn = matrix(np.arctan2(way[0], way[2]), np.arcsin(way[1]/length), 1.)*np.array([u(.8, 1.5), length/10.*u(.5, 1.35), length/10.])
        slings[int(rng.integers(3))].append(np.column_stack([turn, start]))
    for rows in slings:
        rope = Model()
        t = np.linspace(0, 1, 15)
        path = np.stack([wander(rng, 7, .16)(t), -12*t*(1-t)+wander(rng, 7, .12)(t), 10*t], 1)
        bark_tube(rope, path, np.linspace(.036, .026, 15), rng, 1, colour=.8, ribs=1.6, sides=9, rows=70)
        flat = np.ones((len(rows), 16))
        flat[:, :12] = np.array(rows).reshape(-1, 12)
        add('liana', rope, flat)
    print('Lianas:', sum(map(len, ropes)), 'hanging and', sum(map(len, slings)), 'slung')
