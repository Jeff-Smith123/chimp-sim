"""Living branches that a chimp can bend and weave into a nest.

Each branch is made straight, with its stem on +Z and its foot at the origin.
The game bends it along a curve of three cubic spans, the way a spline mesh
does, so the leaves stay on and the foot stays on the limb. `open_curve` is how
it grows, `woven` how a group of them lies in a finished nest.

A `Group` is a ready-made set of such branches round one place on one shape of
limb. `plant` puts the groups on limbs all over the forest and returns what the
game needs to bend them.
"""
import numpy as np
from scipy.interpolate import make_interp_spline
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree

if __package__:
    from . import trees
else:
    import trees

tau = 2*np.pi
spans = 3
# Scan with the leaves and twigs, and how much larger they are on the limbs.
kinds = {'tree_small_02': 1.55, 'island_tree_01': 1.45}


def unit(v):
    return v/np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def leaves(asset, most=40):
    """Single leaves of the scan, flat on XZ with the stalk at the origin and
    the tip on +Z: points, UVs and triangles."""
    p, _, uv, f = trees.load(asset)['leaves']
    _, same = np.unique(np.rint(p*2e4).astype(int), axis=0, return_inverse=True)
    g = same.ravel()[f]
    links = coo_matrix((np.ones(2*len(g)), (np.r_[g[:, 0], g[:, 1]], np.r_[g[:, 1], g[:, 2]])), (g.max()+1,)*2)
    label = connected_components(links)[1][g[:, 0]]
    order = np.argsort(label, kind='stable')
    pieces = np.split(f[order], np.flatnonzero(np.diff(label[order]))+1)
    wood = trees.load(asset)['branch'][0]
    found = []
    for q in pieces:
        if not 5 <= len(q) <= 60: continue
        used, t = np.unique(q, return_inverse=True)
        a = p[used]
        middle = a.mean(0)
        axes = np.linalg.svd(a-middle, full_matrices=False)[2]
        size = np.ptp((a-middle)@axes.T, axis=0)
        # A whole leaf is longer than wide and nearly flat.
        if not (.035 < size[0] < .11 and .32 < size[1]/size[0] < .75 and size[2] < .35*size[0]): continue
        found.append((a, uv[used], t.reshape(-1, 3), middle, axes, size))
    near = cKDTree(wood)
    found.sort(key=lambda v: -v[5][0]*(1-abs(v[5][1]/v[5][0]-.5)))
    out = []
    for a, t, f, middle, axes, size in found[:most*3:3]:
        long, wide, flat = axes
        # The end closer to the twig is the stalk.
        ends = middle+long*size[0]*np.array([[-.5], [.5]])
        if near.query(ends)[0].argmin(): long = -long
        q = (a-middle)@np.stack([wide, np.cross(long, wide), long], 1)
        q[:, 2] -= q[:, 2].min()
        q[:, :2] -= q[q[:, 2].argmin(), :2]
        out.append((q, t, f))
    return out


class Branch:
    """One straight branch: wood and leaves as two models."""

    def __init__(self, Model, asset, long, seed, stock):
        rng = np.random.default_rng(seed)
        u = rng.uniform
        self.long, self.wood, self.leaf = long, Model(), Model()
        grow = kinds[asset]
        P, N, U, C, F, count = [], [], [], [], [], 0

        def leaf(at, ahead, face, size, shade):
            nonlocal count
            q, t, f = stock[int(rng.integers(len(stock)))]
            side = unit(np.cross(face, ahead))
            basis = np.stack([side, np.cross(ahead, side), ahead], 1)
            # A leaf droops towards its tip.
            q = q*size
            length = q[:, 2].max()
            q = q-np.outer((q[:, 2]/length)**2*length*.22, [0, 1, 0])
            P.append(at+q@basis.T)
            n = np.cross(P[-1][f[:, 1]]-P[-1][f[:, 0]], P[-1][f[:, 2]]-P[-1][f[:, 0]])
            up = basis[:, 1]
            N.append(np.broadcast_to(unit(up*.9+u(-.2, .2, 3)), q.shape))
            U.append(t)
            # Triangles face the way that the leaf does.
            turned = (n.sum(0)@up) < 0
            F.append((f[:, ::-1] if turned else f)+count)
            C.append(np.broadcast_to([shade, shade, shade, .25], (len(q), 4)))
            count += len(q)

        t = np.linspace(0, 1, 25)
        thick = u(.014, .018)
        bend = np.stack([np.sin(t*9+u(0, 6))*.008, np.sin(t*8+u(0, 6))*.008, t*long], 1)*np.stack([np.minimum(1, t*5)]*2+[t*0+1], 1)
        girth = thick*(1-.80*t**.9)*(1+.45*np.exp(-t*long/.06))
        self.tube(bend, girth, 9)
        twigs = int(round(long/.085))
        turn = u(0, tau)
        for k in range(twigs):
            s = .15+.81*(k+u(-.3, .3))/twigs
            turn += 2.39996+u(-.4, .4)
            root = np.array([np.interp(s, t, bend[:, i]) for i in range(3)])
            out = np.array([np.cos(turn), np.sin(turn), 0])
            size = u(.20, .36)*(1-.45*s)*(.7+.9*min(1, (s-.12)*4))
            ahead = unit(out*u(.7, 1.05)+np.array([0, 0, 1.]))
            curve = unit(ahead+np.array([0, 0, .55]))
            q = np.linspace(0, 1, 7)[:, None]
            line = root+ahead*q*size*.55+curve*q**1.4*size*.5
            self.tube(line, np.interp(s, t, girth)*.42*(1-.7*q[:, 0])+.0008, 5)
            across = unit(np.cross(ahead, out))
            face = unit(np.cross(across, ahead))
            face = face if face@out > 0 or face[2] < 0 else -face
            step = .034*grow/1.5
            many = max(3, int(size*.85/step))
            for j in range(many+1):
                w = .15+.85*j/many
                at = np.array([np.interp(w, q[:, 0], line[:, i]) for i in range(3)])
                way = unit(line[min(6, int(w*6)+1)]-line[max(0, int(w*6)-1)])
                hand = 0 if j == many else 1 if j % 2 else -1
                ahead2 = unit(way*u(.6, .9)+across*hand*u(.7, 1.)+face*u(-.15, .25))
                leaf(at, ahead2, unit(face+u(-.35, .35, 3)), grow*u(.75, 1.15)*(1-.25*w), .55+.45*w*u(.8, 1))
        for j in range(6):
            a = u(0, tau)
            leaf(bend[-1-j//2], unit([np.cos(a)*.7, np.sin(a)*.7, .8]), unit([-np.cos(a), -np.sin(a), .8]), grow*u(.7, 1), 1.)
        self.leaf.p, self.leaf.n, self.leaf.uv, self.leaf.f, self.leaf.color = [np.concatenate(v) for v in (P, N, U, F, C)]

    def tube(self, path, radius, sides):
        ahead = unit(np.gradient(path, axis=0))
        side = unit(np.cross(ahead, [0, 1, 0] if abs(ahead[0, 1]) < .8 else [1, 0, 0]))
        a = np.linspace(0, tau, sides+1)
        out = np.cos(a)[None, :, None]*side[:, None]+np.sin(a)[None, :, None]*np.cross(ahead, side)[:, None]
        z = np.r_[0, np.linalg.norm(np.diff(path, axis=0), axis=1).cumsum()]
        uv = np.stack(np.broadcast_arrays(a/tau*.12, z[:, None]*.9), 2)
        self.wood.grid(path[:, None]+out*np.asarray(radius)[:, None, None], out, uv, np.array([.8, .8, .8, .1]))


def knots(line):
    """Ends and tangents of the spans that follow a fine curve."""
    at = np.r_[0, np.linalg.norm(np.diff(line, axis=0), axis=1).cumsum()]
    s = np.linspace(0, at[-1], spans+1)
    p = np.stack([np.interp(s, at, line[:, i]) for i in range(3)], 1)
    e = at[-1]*.02
    ahead = [np.stack([np.interp(np.clip(s+d, 0, at[-1]), at, line[:, i]) for i in range(3)], 1) for d in (-e, e)]
    return p, unit(ahead[1]-ahead[0])*at[-1]/spans


def bend(points, long, p, m, normals=None, slim=(1, 1), upward=(0, 1, 0)):
    """What a spline mesh does to the straight branch. X and Y scale by `slim`
    from foot to tip."""
    z = np.clip(points[:, 2]/long, -.02, 1.08)*spans
    k = np.clip(z.astype(int), 0, spans-1)
    t = (z-k)[:, None]
    a, b, c, d = p[k], m[k], p[k+1], m[k+1]
    q = np.clip(t, 0, 1)
    at = (2*q**3-3*q**2+1)*a+(q**3-2*q**2+q)*b+(3*q**2-2*q**3)*c+(q**3-q**2)*d
    v = (6*q*q-6*q)*a+(3*q*q-4*q+1)*b+(6*q-6*q*q)*c+(3*q*q-2*q)*d
    at = at+(t-q)*v
    ahead = unit(v)
    x = unit(np.cross(upward, ahead))
    y = np.cross(ahead, x)
    s = np.interp(points[:, 2]/long, [0, 1], slim)[:, None]
    out = at+x*points[:, :1]*s+y*points[:, 1:2]*s
    if normals is None: return out
    return out, x*normals[:, :1]+y*normals[:, 1:2]+ahead*normals[:, 2:]


bowl = .45     # radius of the rim
floors, rims, linings = 6, 8, 16
slims = {'grown': (1.25, 1.25), 'woven': (1., .68), 'lining': (.8, .6)}


def smooth(points, count=80):
    points = np.array(points, float)
    t = np.r_[0, np.linalg.norm(np.diff(points, axis=0), axis=1).cumsum()]
    return make_interp_spline(t, points, k=min(3, len(points)-1))(np.linspace(0, t[-1], count))


def length(line):
    return np.linalg.norm(np.diff(line, axis=0), axis=1).sum()


def ring(r, a, y):
    return np.array([r*np.sin(a), y, r*np.cos(a)])


class Group:
    """Branches round one place on a limb. The origin is on top of the bark,
    Y is up and Z runs along the limb. Metres before the limb is scaled."""

    def __init__(self, Model, wood, line, at, stock, twigs, seed):
        rng = np.random.default_rng(seed)
        u = rng.uniform
        near = wood[abs(wood[:, 2]-at) < 1.3]
        middle = np.stack([np.interp(near[:, 2], line[:, 2], line[:, i]) for i in (0, 1)], 1)
        size = np.interp(at, line[:, 2], line[:, 3])
        # Without the forks.
        near = near[np.linalg.norm(near[:, :2]-middle, axis=1) < 1.35*size]

        def axis(z):
            s = near[abs(near[:, 2]-at-z) < .05]
            return (s.min(0)+s.max(0))/2

        seat = near[abs(near[:, 2]-at) < .1]
        self.origin = np.array([axis(0)[0], seat[:, 1].max(), at])

        def bark(z, turn):
            """Foot of a branch on the limb: distance along it, angle from the top."""
            c = axis(z)
            d = np.array([np.sin(turn), np.cos(turn), 0])
            q = near[abs(near[:, 2]-at-z) < .06]-c
            q[:, 2] = 0
            r = np.linalg.norm(q, axis=1)
            k = (q@d/r).argsort()[-4:]
            return c+d*(r[k].mean()-.03)+[0, 0, at+z-c[2]]-self.origin, d

        plans = []
        for i in range(floors):
            # Across the limb and up the far side.
            s = 1 if i % 2 else -1
            z = np.linspace(-.36, .36, floors)[i]
            root, d = bark(z*1.35, -s*u(.75, 1.05))
            far = np.arctan2(s*bowl, z*1.1)
            on = s*(1 if z < 0 else -1)
            plans.append((root, d, [root, root+d*.10+[0, .06, 0], [-s*.10, .085+.02*(i % 2), z*1.05], [s*.12, .03+.02*(i % 2), z*.95],
                [s*.30, .045, z], ring(bowl*.95, far, .12), ring(bowl*1.03, far+on*.4, .22), ring(bowl*.98, far+on*.95, .27)]))
        for i in range(rims):
            # Round the bowl, over one and under the next.
            end = 1 if i < rims/2 else -1
            root, d = bark(end*(bowl+[.04, .22, .13, .30][i % 4]+u(-.04, .04)), [-1., -.35, .35, 1.][i % 4]+u(-.1, .1))
            a0, way = np.arctan2(root[0], root[2]), 1 if i % 2 else -1
            path = [root, root+d*.10+[0, .05, -end*.02]]
            for k, a in enumerate(a0+way*np.linspace(.35, 3., 7)):
                over = (-1)**(k+i)
                path.append(ring(bowl*(1+.10*over), a, .10+.022*k+.05*(i % 3)+.03*over))
            plans.append((root, d, path))
        self.kind, self.grown, self.woven = [], [], []
        self.wood, self.leaf = Model(), Model()
        for i, (root, d, path) in enumerate(plans):
            c = smooth(path)
            out = unit(root*[1, 0, 1]+d*[.5, 0, 0]+rng.normal(0, .12, 3)*[1, 0, 1])
            f = [.5, 1.15, .8, .3, 1., .65, 1.2][i % 7]*u(.85, 1.1)
            foot = root+d*.16
            g = smooth([root, root+d*.12+[0, .06, 0], foot+out*.16*f+[0, .42, 0], foot+out*.50*f+[0, .86, 0],
                foot+out*1.05*f+[0, 1.10-.38*f-u(0, .35)*f, 0]])
            g = g[0]+(g-g[0])*length(c)/length(g)
            kind = int(rng.integers(len(stock)))
            self.kind.append(kind)
            self.grown.append(knots(g))
            self.woven.append(knots(c))
            for part in ('wood', 'leaf'):
                put(getattr(self, part), getattr(stock[kind], part), stock[kind].long, *self.grown[-1], slims['grown'], beside(self.grown[-1][0]))
        # Loose leafy twigs on top.
        self.lining = [(Model(), Model()) for _ in range(4)]
        for i in range(linings):
            a = i*2.4
            r = .27*np.sqrt((i+.4)/linings)
            m, h = ring(r, a, .075+.004*i+.35*r*r), ring(.2, a+1.4+u(-.4, .4), 0)
            twig = twigs[i % len(twigs)]
            for part, model in zip((twig.wood, twig.leaf), self.lining[i % 4]):
                put(model, part, twig.long, *knots(smooth([m-h+[0, .05, 0], m, m+h+[0, .05, 0]])), slims['lining'])


def beside(p):
    """Normal of the upright plane that a grown branch lies in. The game starts
    from the same one, see APrimalForest::Branch."""
    return unit(np.cross([0, 1, 0], p[3]-p[0]))


def put(model, part, long, p, m, slim, upward=(0, 1, 0)):
    """Add a bent copy of a straight part to a model."""
    q, n, c, f, uv = part.arrays()
    q, n = bend(q, long, p, m, n, slim, upward)
    start = len(model.p)
    model.p.extend(q)
    model.n.extend(n)
    model.color.extend(c)
    model.uv.extend(uv)
    model.f.extend((f+start).tolist())


def pieces(part, long, whole):
    """The three spans of a straight branch, as meshes of their own."""
    p, n, c, f, uv = part.arrays()
    z = p[f, 2].mean(1)
    if whole:
        # A leaf never comes apart.
        links = coo_matrix((np.ones(2*len(f)), (np.r_[f[:, 0], f[:, 1]], np.r_[f[:, 1], f[:, 2]])), (len(p),)*2)
        label = connected_components(links)[1][f[:, 0]]
        z = (np.bincount(label, z)/np.maximum(1, np.bincount(label)))[label]
    span = np.clip((z/long*spans).astype(int), 0, spans-1)
    out = []
    for k in range(spans):
        used, t = np.unique(f[span == k], return_inverse=True)
        out.append((p[used]-[0, 0, long*k/spans], n[used], c[used], t.reshape(-1, 3), uv[used]))
    return out


def places(line, forks):
    """The best place for a nest on a shape of limb: level, clear of the
    trunk and of the forks."""
    z = np.arange(2.3, 8., .05)
    cut = np.array([f[0, 2] for f in forks])
    slope = abs(np.interp(z+.5, line[:, 2], line[:, 1])-np.interp(z-.5, line[:, 2], line[:, 1]))
    side = abs(np.interp(z+.5, line[:, 2], line[:, 0])-np.interp(z-.5, line[:, 2], line[:, 0]))
    ahead = z[:, None]-cut
    crowded = np.where(ahead > 0, .9-ahead, 1.5+1.6*ahead).clip(0).max(1)
    cost = slope+.5*side+1.5*crowded
    best = cost.argmin()
    return z[best], cost[best]


def plant(Model, shapes, limbs, trees, ground, foliage, seed, apart=17., most=90):
    """Groups, and where they grow: one row per site with its group, its limb
    and its frame."""
    rng = np.random.default_rng(seed+60606)
    flat = [(kind, bough) for kind, some in enumerate(shapes) for bough in some]
    lines = [np.asarray(b.line) for _, b in flat]
    spots = [places(line, b.forks) for line, (_, b) in zip(lines, flat)]
    # Two shapes of limb for each scan of leaves.
    chosen = []
    for asset in kinds:
        some = [i for i, (kind, _) in enumerate(flat) if foliage[kind][0] == asset]
        chosen += sorted(some, key=lambda i: spots[i][1])[:2]
    # Everything that a nest could run into: the limbs, by centre line.
    fine, owner = [], []
    for j, (_, shape, m) in enumerate(limbs):
        if shape >= len(flat): continue
        for line in [lines[shape], *flat[shape][1].forks]:
            q = np.linspace(0, len(line)-1, 40)
            fine.append(np.stack([np.interp(q, np.arange(len(line)), line[:, i]) for i in range(3)], 1)@m[:, :3].T+m[:, 3])
            owner.append(np.full(40, j))
    fine, owner = np.concatenate(fine), np.concatenate(owner)
    wood = cKDTree(fine)
    trunks = cKDTree(trees[:, [0, 2]])
    stocks, twigs = {}, {}
    for i, asset in enumerate(kinds):
        single = leaves(asset)
        stocks[asset] = [Branch(Model, asset, 1.75, seed+80*i+j, single) for j in range(4)]
        twigs[asset] = [Branch(Model, asset, .42, seed+80*i+j, single) for j in range(20, 23)]
    groups, found = [], []
    for g, i in enumerate(chosen):
        kind, bough = flat[i]
        asset = foliage[kind][0]
        group = Group(Model, np.asarray(bough.wood.arrays()[0]), lines[i], spots[i][0], stocks[asset], twigs[asset], seed+31*g)
        group.asset = asset
        groups.append(group)
        for j, (_, shape, m) in enumerate(limbs):
            if shape != i: continue
            wide = np.linalg.norm(m[:, 0])
            at = m[:, :3]@group.origin+m[:, 3]
            ahead = unit(m[:, 2])
            near = wood.query_ball_point(at+[0, .7, 0], 1.25)
            if any(owner[k] != j for k in near): continue
            if trunks.query(at[[0, 2]])[0] < 1.9 or abs(ahead[1]) > .13: continue
            if at[1]-ground(at[:1], at[2:3])[0] < 7 or not .8 < wide < 1.16: continue
            found.append((abs(ahead[1])+rng.uniform(0, .1), g, j, np.column_stack([unit(m[:, 0]), unit(m[:, 1]), ahead])*wide, at))
    # Spread out, each kind as often as the others.
    sites, count = [], np.zeros(len(groups))
    found.sort(key=lambda v: v[0])
    while found and len(sites) < most:
        free = [v for v in found if all(np.linalg.norm(v[4]-s[4]) > apart for s in sites)]
        if not free: break
        found = free
        pick = min(free, key=lambda v: (count[v[1]], v[0]))
        sites.append(pick)
        count[pick[1]] += 1
    print('Nest places:', len(sites), 'of', count.astype(int).tolist(), 'on limb shapes', chosen, 'at', [round(spots[i][0], 2) for i in chosen],
        'metres, triangles', [len(g.wood.f)+len(g.leaf.f) for g in groups])
    return stocks, groups, [(g, j, np.column_stack([m, at])) for _, g, j, m, at in sites]


def write(stocks, groups, sites, integer, emit, array):
    """After the limbs in scene.bin. Every mesh is in the frame of a group."""
    def mesh(arrays):
        for i, a in enumerate(arrays): array(a, '<i4' if i == 3 else '<f4')

    integer(len(stocks))
    first = {}
    for asset, some in stocks.items():
        first[asset] = sum(len(stocks[a]) for a in list(stocks)[:list(stocks).index(asset)])
        emit(asset.encode())
        integer(len(some))
        for branch in some:
            array([branch.long])
            for wood, leaf in zip(pieces(branch.wood, branch.long, False), pieces(branch.leaf, branch.long, True)):
                mesh(wood)
                mesh(leaf)
    integer(len(groups))
    for group in groups:
        emit(group.asset.encode())
        for wood, leaf in [(group.wood, group.leaf), *group.lining]:
            mesh(wood.arrays())
            mesh(leaf.arrays())
        array([first[group.asset]+k for k in group.kind], '<i4')
        # Four knots with their tangents for every branch, grown and woven.
        array(np.array([np.stack(k, 1) for k in group.grown]).reshape(-1, 3))
        array(np.array([np.stack(k, 1) for k in group.woven]).reshape(-1, 3))
    array([g for g, _, _ in sites], '<i4')
    array([j for _, j, _ in sites], '<i4')
    array(np.array([m for _, _, m in sites]).reshape(-1, 12))
