"""Living branches that a chimp can bend and weave into a nest.

Each branch is made straight, with its stem on +Z and its foot at the origin.
The game bends it along a curve of three cubic spans, the way a spline mesh
does, so the leaves stay on and the foot stays on the limb. `open_curve` is how
it grows, `woven` how a group of them lies in a finished nest.
"""
import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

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
    from scipy.spatial import cKDTree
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

        t = np.linspace(0, 1, 26)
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
