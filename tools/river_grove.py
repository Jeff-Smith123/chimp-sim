"""Riparian habitat for River Valley. Source coordinates are metres, Y up.

The terrain and trunk archive remains the authority for movement. Place
large shapes first, then dress the sheltered pockets around them. Each
family has its own seed so a change to the floor can't reshuffle the trees.
"""
import cv2
import numpy as np
from scipy.ndimage import gaussian_filter


PLANTS = ('fern_02', 'nettle_plant', 'periwinkle_plant', 'shrub_sorrel_01')
TAU = 2 * np.pi


def populate(add, scan, seed, spawn, trees, kd, segments, floor_at, water_at, water):
    rng = np.random.default_rng(seed + 34681)
    rand = rng.uniform
    home = spawn[[0, 2]]

    def open_ground(x, z, width, footprint, tolerance):
        # Test both diagonals against the supporting plane. A point on
        # the lip of a shelf can have a perfectly reasonable local normal
        # but still leave one end of a branch hanging over empty air.
        y = floor_at(x, z)
        f = footprint
        residual = np.maximum(
            abs(floor_at(x+f, z+f) + floor_at(x-f, z-f) - 2*y),
            abs(floor_at(x+f, z-f) + floor_at(x-f, z+f) - 2*y))
        d, i = kd.query(np.column_stack((x, z)))
        ix, iz = np.clip(((np.array([x, z]) + 192) / 1.5).astype(int), 0, 255)
        clear = (d > trees[i, 3] + width) & (residual < tolerance)
        return clear & (y > water[iz, ix] + .035) & (np.maximum(abs(x), abs(z)) < 191.9)

    def lane(x, z, width):
        # Reserve the route from the water entry up to the first climbing
        # tree. Keep miniature ground cover and wrack at its edges.
        return (abs(x-home[0]) > width) | (z < home[1]-2.6) | (z > home[1]+7.4)

    def patches(cx, cz, count, sigma):
        n = count * len(cx)
        return (np.repeat(cx, count) + rng.normal(0, sigma, n),
                np.repeat(cz, count) + rng.normal(0, sigma, n))

    # Each rock face has a cut side. Seat the back in another face or in
    # the high side of the bank. Broken shelves leave a low gravel gap.
    face = next(scan('rock_face_02'))
    face.p = face.p - [.5*(face.p[:, 0].max()+face.p[:, 0].min()), 0, 0]
    shelves = np.array([
        [-3.75,-11.28, .31, 1.48, .86], [-1.39,-11.10, .18, .89, .64],
        [ 1.25,-11.87, .96, .73, .55], [ 6.21,-11.92,-.28, 1.32, .83],
        [ 8.03,-11.23, .57, .94, .66], [10.38,-11.54, .10, 1.70,1.20],
        [11.96,-10.66, .92, 1.07, .81], [12.73,-10.23, .65, .77, .64],
        [17.50,  3.86,2.88, 1.48, .81], [19.51,  5.12,2.04, 2.20,1.37],
        [  .37,  6.65,1.85, 1.31, .72], [-1.25,  7.07,2.85, 1.03, .83],
    ])
    x, z, angle, s, h = shelves.T
    h = h*np.array([.88,.96,.77,.78,.91,.82,.67,.81,1.,.87,.86,.66])
    sy = floor_at(x,z)-.65*h
    add('rock_face_02', face, x, sy, z, angle, s, h, .91*s)

    # Ferns and low plants grow in the crevices on top of broken shelves.
    # Use upward-facing points on the actual scan, including its yaw and
    # nonuniform scale. Roots go just below the supporting surface.
    ledge_rng = np.random.default_rng(seed+586)
    eligible = (face.n[:,1]>.81)&(face.p[:,1]>.96)&(face.p[:,2]>-.44)
    sample = ledge_rng.choice(face.p[eligible], len(x)*20)
    i = np.repeat(np.arange(len(x)),20)
    dx,dy,dz = sample.T
    ca,sa = np.cos(angle[i]),np.sin(angle[i])
    ax = x[i]+s[i]*(dx*ca+.91*dz*sa)
    az = z[i]+s[i]*(.91*dz*ca-dx*sa)
    ay = sy[i]+h[i]*dy
    mask = ay>floor_at(ax,az)+.17
    ledge = np.column_stack((ax[mask],ay[mask],az[mask]))
    ledge_rng.shuffle(ledge)
    ledges = np.split(ledge,(len(ledge)//5,len(ledge)*2//5,len(ledge)*9//20))

    # Vary the boulder sizes within a spur. The largest sit above the
    # stream bed, small shards extend out into the shallow water.
    anchors = np.array([
        [-1.42,-9.33,.98], [1.43,-9.62,.46], [4.68,-9.25,.48],
        [6.20,-9.07,.67], [9.25,-8.91,1.11], [10.13,-8.27,.88],
        [10.90,-7.98,.46], [13.09,-9.52,.83], [14.75,-6.81,.97],
        [12.21,-4.27,.63], [11.69,-4.09,.86], [5.08,-4.42,.54],
        [9.76,-3.68,.42], [3.01,-3.27,.68], [-.72,-3.43,.83],
    ])
    mid = segments.mean(1)
    extent = np.linalg.norm(mid[:, [0, 2]] - home, axis=1)
    # For outlying bends, favour eroded banks and clusters of mature trees.
    # A separate stream keeps the authored bend independent of the valley.
    valley = np.random.default_rng(seed+59231)
    shore = mid[(extent>36) & (np.max(abs(mid[:,[0,2]]),axis=1)<186)]
    dx = floor_at(shore[:,0]+.69,shore[:,2])-floor_at(shore[:,0]-.69,shore[:,2])
    dz = floor_at(shore[:,0],shore[:,2]+.69)-floor_at(shore[:,0],shore[:,2]-.69)
    slope = np.hypot(dx,dz)
    direction = np.stack((dx,dz),axis=1)/np.maximum(slope[:,None],.001)
    remote = shore[:,[0,2]]+direction*valley.uniform(.3,1.68,(len(shore),1))
    colonies = remote[valley.random(len(remote))<.36]
    mature = trees[(trees[:,3]>.45)&(np.linalg.norm(trees[:,[0,2]]-home,axis=1)>35)]
    mature = mature[valley.random(len(mature))<.37]
    rot = valley.uniform(0.,TAU,len(mature))
    outer = mature[:,[0,2]]+np.stack((np.sin(rot),np.cos(rot)),1)*(mature[:,3:4]+.94)
    far = np.vstack((colonies,outer))
    fringe = mid[(extent > 12) & (extent < 40) & (rand(size=len(mid)) < .09)]
    anchors = np.vstack((anchors, np.column_stack((fringe[:, [0, 2]], rand(.38, .97, len(fringe))))))
    x, z, size = anchors.T
    xx, zz = patches(x, z, 18, .70)
    x, z = np.r_[x, xx], np.r_[z, zz]
    size = np.r_[size, np.repeat(size, 18) * rand(.19, .81, len(xx))**2]
    y = floor_at(x, z)
    keep = lane(x, z, .99) & (abs(water_at(x, z)-y) < .91)
    x, y, z, size = x[keep], y[keep], z[keep], size[keep]
    select = valley.random(len(shore))<np.clip(slope*.32,.042,.21)
    shoal = shore[select][:,[0,2]]-direction[select]*valley.uniform(.12,.95,(select.sum(),1))
    pebble = np.repeat(shoal,10,axis=0)+valley.normal(0.,.55,(10*len(shoal),2))
    tile = np.repeat(valley.uniform(.31,.84,len(shoal)),10)
    tile *= np.tile([1.,.52,.34,.22,.26,.14,.13,.15,.096,.17],len(shoal))
    samples = np.array_split(valley.permutation(len(tile)),7)
    for k,(m, idx) in enumerate(zip(scan('rock_moss_set_02'), np.array_split(rng.permutation(len(x)), 7))):
        a, b, s = x[idx], z[idx], size[idx]
        sy = s * rand(.76, 1.31, len(idx))
        base = np.quantile(m.p[:, 1], .22)
        add('rock_moss_set_02', m, a, y[idx]-sy*base, b, rand(0, TAU, len(idx)), s, sy, s, .32)
        selected = samples[k]
        a,b = pebble[selected].T
        s = tile[selected]
        add('rock_moss_set_02', m, a, floor_at(a,b)-s*base, b, valley.uniform(0,TAU,len(a)), s,s,s,.29)

    # A large root fan follows the buttress, with smaller washed-out
    # roots catching on the lip of the opposite bank.
    roots = next(scan('root_cluster_01'))
    x, z, angle, s = np.array([
        [5.01,-3.60,  .25,.63], [3.27, 3.67, .87,.67],
        [9.05, 6.45, -.46,.66], [14.98,4.60, .73,.89],
        [4.66,-10.25, .22,.60], [9.95,-10.26,-.17,.81],
        [-1.97,-10.64,.43,.74], [11.82,-2.95,2.84,.55],
    ]).T
    add('root_cluster_01', roots, x, floor_at(x, z)-.17*s, z, angle, s, s*.83, s, .64)
    spurs = remote[(slope>.33)&(valley.random(len(shore))<.115)]
    a,b = spurs.T
    s = valley.uniform(.37,.71,len(a))
    add('root_cluster_01',roots,a,floor_at(a,b)-.24*s,b,valley.uniform(0,TAU,len(a)),s,s*.77,s,.59)

    # Fallen branches align loosely with the flood line, except for
    # smaller twigs from the surrounding trees caught in the leaf litter.
    rng = np.random.default_rng(seed + 9301)
    rand = rng.uniform
    x, z = patches(*anchors[:, :2].T, 7, 1.2)
    x = np.r_[x, rand(-19, 19, 620) + home[0]]
    z = np.r_[z, rand(-19, 19, 620) + home[1]]
    live = open_ground(x, z, .08, .27, .085)
    x, z = x[live], z[live]
    for m, idx in zip(scan('dry_branches_medium_01'), np.array_split(rng.permutation(len(x)), 3)):
        a, b = x[idx], z[idx]
        s = rand(.31, 1.13, len(idx))**1.5
        s *= np.where(lane(a, b, 1.1), 1., .5)
        y = floor_at(a, b) - s*np.quantile(m.p[:, 1], .21) - .006
        angle = np.where(abs(water_at(a,b)-y) < .6, rng.normal(1.57,.47,len(s)), rand(0,TAU,len(s)))
        add('dry_branches_medium_01', m, a, y, b, angle, s, s, s, .23)
        a,b = (far+valley.normal(0.,1.42,far.shape)).T
        keep = open_ground(a,b,.09,.36,.068)
        a,b = a[keep],b[keep]
        s = valley.uniform(.34,1.15,len(a))
        y = floor_at(a,b)-s*np.quantile(m.p[:,1],.21)-.006
        add('dry_branches_medium_01',m,a,y,b,valley.uniform(0,TAU,len(a)),s,s,s,.29)

    # Shade-tolerant colonies. Vary density, scale and flower frequency
    # by habitat instead of repeating the same mix around every trunk.
    for j, (kind, count, spread, lo, hi, width, variants) in enumerate([
        ('fern_02',          4, .62, .56, 1.79, .84, (0,1,2,3)),
        ('nettle_plant',     7, .28, .82, 2.18, .48, (0,2,4)),
        ('periwinkle_plant', 4, .32, .54, 1.36, .92, (0,1,3)),
        ('shrub_sorrel_01', 14, .17, .85, 2.75, .18, (1,2,3,4,5)),
    ]):
        rng = np.random.default_rng(seed + 10341 + j)
        rand = rng.uniform
        anchors_x, anchors_z = anchors[:, :2].T
        n = [152, 136, 41, 213][j]
        cx = np.r_[anchors_x, rand(-23, 23, n)+home[0]]
        cz = np.r_[anchors_z, rand(-23, 23, n)+home[1]]
        if j == 2:
            # Small accents under the exposed root shelf and near the bend.
            cx, cz = np.r_[cx[::3], 5.87, 11.45, 4.8, 9.68, 10.49], np.r_[cz[::3], -10.6, -2.56, 1.62, .48, -10.24]
        if j == 3:
            cx, cz = np.r_[cx, rand(-5, 5, 65)+home[0]], np.r_[cz, rand(-3, 7, 65)+home[1]]
        x, z = patches(cx, cz, count, spread)
        size = (np.repeat(rand(lo, hi, len(cx)), count) * rand(.58, 1.21, len(x)))
        live = open_ground(x, z, .04, .1, .09) & lane(x, z, width)
        live &= np.hypot(x-home[0], z-home[1]) > width*1.46
        x, z, size = x[live], z[live], size[live]
        groups = dict(zip(variants, np.array_split(rng.permutation(len(x)), len(variants))))
        # Maintain gaps between stands, with the odd flowering colony
        # in a clearing. Keep each outlying site sparse compared to home.
        sites = far[valley.random(len(far))<[.78,.47,.12,.58][j]]
        satellite = np.repeat(sites, min(count,7),axis=0)
        remote_x,remote_z = (satellite+valley.normal(0.,spread,satellite.shape)).T
        live = open_ground(remote_x,remote_z,.08,.15,.086)
        satellites = dict(zip(variants,np.array_split(valley.permutation(np.flatnonzero(live)),len(variants))))
        moss = dict(zip(variants,np.array_split(ledges[j],len(variants))))
        for index, mesh in enumerate(scan(kind)):
            if index not in groups:
                continue
            idx = groups[index]
            a, b, s = x[idx], z[idx], size[idx]
            y = floor_at(a, b) - s * [.012, .002, .005, .001][j]
            add(kind, mesh, a, y, b, rand(0, TAU, len(idx)), s, s*rand(.79, 1.13, len(s)), s, .14)
            idx = satellites[index]
            a,b = remote_x[idx],remote_z[idx]
            s = valley.uniform(lo,hi,len(a))
            y = floor_at(a,b)-s*[.012,.002,.005,.001][j]
            add(kind,mesh,a,y,b,valley.uniform(0,TAU,len(s)),s,s*valley.uniform(.77,1.16,len(s)),s,.14)
            a,y,b = moss[index].T
            s = ledge_rng.uniform(lo*.63,hi*.74,len(a))
            add(kind,mesh,a,y-.016*s,b,ledge_rng.uniform(0,TAU,len(s)),s,s,s)


def shore_map(out, models, water_at, reach, sample):
    """The terrain, rocks and logs sample a common water height in cm.

    R and G store the high and low bytes of millimetres above -32 m.
    Linear filtering each byte and adding them reconstructs the plane.
    B limits wetness to the channel, A breaks up ripples around obstacles.
    """
    dim = 2048
    # Seven intervals per terrain cell, with the outermost grid vertices
    # centred on pixels 128 and 1920. This keeps steep junctions out of
    # the bilinear filter at river vertices, including the map boundary.
    px = 7/1.5
    field = np.empty((dim, dim, 4), np.uint8)
    agitation = np.zeros((dim, dim), np.float32)
    for kind, mesh, rows in models:
        if kind not in ('rock_moss_set_01','rock_moss_set_02','stone','dead_tree_trunk_02','root_cluster_01','trunk'):
            continue
        x, y, z = rows[:, [3,7,11]].T
        size = np.linalg.norm(rows[:, [0,4,8]], axis=1)
        top = .95 if kind == 'trunk' else np.asarray(mesh.p)[:,1].max()
        dh = water_at(x,z) - y
        wet = (dh > -.36) & (dh < top*size+.06) & (sample(reach,x,z) < 1.6)
        for a, b, s in zip(x[wet], z[wet], size[wet]):
            uv = tuple(np.rint(np.array([a, b])*px + dim/2).astype(int))
            cv2.circle(agitation, uv, max(1,round(s*px*.97)), 1., -1)
    wake = gaussian_filter(agitation, 1.4)
    field[:,:,3] = np.uint8(np.clip(wake*1.73,0.,1.)*255)
    coords = (np.arange(dim)-dim/2)/px
    for i in range(0, dim, 64):
        x,z = np.meshgrid(coords, coords[i:i+64])
        level = np.rint((water_at(x,z)+32)*1000).clip(0,65535).astype(np.uint16)
        field[i:i+64,:,2] = level >> 8
        field[i:i+64,:,1] = level & 255
        field[i:i+64,:,0] = (np.clip(1.6 - sample(reach,x,z),0,1)*255).astype(np.uint8)
    cv2.imwrite(str(out/'Waterline.png'), field)


def land_map(out, floor_at, macro):
    """Ground height for every material, so that wood, stone and plants can
    take on the soil they stand in. Same layout and height code as
    shore_map. B is the damp and mossy pattern shared by all surfaces.
    """
    dim, px = 2048, 7/1.5
    field = np.full((dim, dim, 4), 255, np.uint8)
    coords = (np.arange(dim)-dim/2)/px
    for i in range(0, dim, 64):
        x,z = np.meshgrid(coords, coords[i:i+64])
        level = np.rint((floor_at(x.ravel(),z.ravel()).reshape(x.shape)+32)*1000)
        seen = np.maximum(abs(x),abs(z))<193
        if seen.any(): assert level[seen].min()>=0 and level[seen].max()<=65535, 'Terrain outside the height code'
        level = level.clip(0,65535)
        level = level.astype(np.uint16)
        field[i:i+64,:,2] = level >> 8
        field[i:i+64,:,1] = level & 255
        field[i:i+64,:,0] = np.rint(macro(x,z)*255).astype(np.uint8)
    if not cv2.imwrite(str(out/'Land.png'), field):
        raise IOError('Land.png')
