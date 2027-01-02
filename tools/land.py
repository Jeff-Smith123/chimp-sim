"""The shape of the land: a river valley with a waterfall, bluffs, hills and a marsh.

The first valley was cut by a flow algorithm on a 1.5 m grid. Its channels ran
dead straight, turned at 45 degrees and stopped in mid-forest. This draws the
courses by hand, grows hills between them, lets rain wear gullies into the
slopes and then cuts the channels. Two places keep their old soil, because the
checks and the study of the starting bank depend on it: the bank itself and a
level spot in the south-west.

`shape` returns everything valley.py used to read from the archive. Metres, X
east, Y up, Z south. The land has a point every half metre over 504 m: an
Unreal landscape of 8 x 8 components with 2 x 2 sections of 63 quads. The
middle 384 m are playable and the rim carries the view.
"""
from pathlib import Path
import numpy as np
try: from numba import njit
except ImportError: njit = None
from scipy.interpolate import PchipInterpolator, make_interp_spline
from scipy.ndimage import distance_transform_edt, gaussian_filter, label, map_coordinates, zoom
from scipy.spatial import cKDTree

washed = Path(__file__).resolve().parents[1]/'godot/data/washed.npz'
step, count = .5, 1009            # of the landscape
half = step*(count-1)/2           # 252 m
inner = 120                       # the playable square starts at this point
fine = 769                        # and has this many points
water_step = 1.5

# X, Z, water level, half width and depth in the middle. A river enters at the
# first row. Levels only ever fall.
fall_lip, fall_foot = np.array([-53., -43.]), np.array([-48., -39.])
courses = {
    'upper': [(-262,-150, 7.6,4.2,.7),(-215,-128, 6.4,4.4,.8),(-176,-146, 5.2,4.2,.8),(-140,-122, 4.0,4.4,.7),(-121,-84, 3.0,4.6,.9),
              (-94,-66, 2.1,4.4,.7),(-76,-66, 1.6,4.0,.6),(-62,-52, 1.25,3.7,.5),(-53,-43, 1.1,3.9,.35)],
    'lower': [(-50,-40.5,-9.30,8.2,2.3),(-43,-35,-9.36,9.2,2.7),(-32,-26,-9.62,5.6,.9),(-18,-17,-9.98,6.6,.9),(-4,-13.5,-10.45,8.6,1.1),
              (10,-12.5,-10.78,8.8,1.15),(26,-7,-11.05,6.4,1.1),(42,4,-11.25,5.4,.9),(54,22,-11.5,5.6,1.3),(49,42,-11.85,5.8,.9),
              (58,62,-12.15,6.4,1.4),(82,70,-12.4,7.0,1.3),(101,58,-12.55,7.4,1.4),(122,62,-12.7,8.2,1.5),(137,84,-12.8,9.0,1.6),
              (130,108,-12.9,8.4,1.5),(146,128,-13.1,7.6,1.3),(176,130,-13.5,7.0,1.1),(206,146,-14.2,7.,1.),(262,150,-16.,7.,1.)],
    'north': [(92,-262, 9.,2.2,.4),(84,-214, 6.6,2.3,.4),(101,-178, 4.1,2.4,.45),(88,-146, 1.0,2.6,.5),(97,-116,-2.0,2.7,.5),
              (83,-88,-4.6,2.8,.6),(66,-66,-6.7,2.9,.55),(72,-43,-8.3,3.0,.6),(60,-24,-9.8,3.1,.6),(45,-10,-10.9,3.2,.7),(40,2,-11.2,3.4,.8)],
    'south': [(-262,196, 3.0,2.3,.45),(-208,172, .6,2.4,.45),(-166,181,-1.5,2.4,.45),(-128,160,-3.6,2.5,.5),(-98,172,-5.2,2.6,.5),
              (-62,150,-7.2,2.7,.55),(-30,157,-8.8,2.8,.55),(2,136,-10.3,2.9,.6),(34,142,-11.4,3.2,.6),(64,122,-12.2,3.6,.7),
              (96,112,-12.7,4.6,.8),(124,101,-12.85,6.,1.1)],
}
# A break in the rock that the river falls over. Lower ground lies to its right.
bluff = np.array([(-300,150),(-160,128),(-128,104),(-119,62),(-104,26),(-83,2),(-66,-19),(-56,-34),(-45,-50),(-33,-68),(-12,-86),(18,-101),(52,-112),(50,-150),(36,-300)], float)
# It is a cliff from the third point to the third last. Past those the ground slopes.
# X, Z, height and radius of single hills. They join into spurs between the rivers.
hills = [(-128,40,13,46),(-92,-14,7,30),(-152,-34,11,44),(-20,-112,11,42),(30,-150,15,52),(-52,-150,13,50),(150,-78,20,58),(134,-150,15,52),
         (-46,62,11,30),(-16,104,9,34),(8,74,5,24),(-150,122,12,46),(-104,206,15,50),(30,196,15,52),(84,14,8,22),(88,-20,7,26),(140,8,13,42),(190,40,13,46),
         (90,178,12,44),(190,190,14,54),(-196,-196,13,60),(-210,70,14,54),(208,-200,16,64),(-60,-222,14,54),(20,-230,15,50)]
# Bare knobs of rock above the trees, for the view.
knobs = [(-58,52,9.5,10.5),(136,-62,8.5,11.5)]
# Trodden lines that link the places worth seeing.
trails = [[(10,2),(2,18),(-14,27),(-32,20),(-45,2),(-46,-16),(-40,-24)],
          [(-32,20),(-44,34),(-52,44),(-58,52)],
          [(2,18),(14,36),(28,52),(40,74),(60,86),(84,92),(104,86)],
          [(40,74),(22,96),(-6,120),(-38,118),(-66,104),(-68,88)],
          [(-45,2),(-62,-4),(-78,-22),(-82,-44),(-74,-56)],
          [(-58,52),(-66,70),(-68,88)],
          [(-20,-34),(0,-44),(26,-52),(50,-50),(66,-36),(92,-44),(118,-54),(136,-62)]]
marsh = np.array([104., 90.])     # the wide wet flat where the rivers meet
quiet = [(7.7472,-1.70322,17.,36.),(-67.5,87.,9.,24.)]

seed = 4711


def curve(points, gap=.5):
    """An even run of points along a smooth line through the given ones."""
    p = np.array(points, float)
    s = np.r_[0, np.linalg.norm(np.diff(p[:,:2],axis=0),axis=1).cumsum()]
    t = np.linspace(0, s[-1], max(2,int(s[-1]/gap)))
    line = make_interp_spline(s, p[:,:2], k=min(3,len(p)-1))(t)
    return np.c_[line, *[PchipInterpolator(s, p[:,k])(t) for k in range(2,p.shape[1])]]


def noise(rng, size, wave, octaves=4, gain=.5, points=None):
    """Smooth noise with a spread of about one. `wave` is in metres."""
    total = 0.
    for k in range(octaves):
        cells = int(np.ceil(2*half*2**k/wave))+4
        total = total+gain**k*zoom(rng.normal(size=(cells,cells)), (size+8)/cells, order=3, mode='grid-wrap', grid_mode=True)[4:size+4,4:size+4]
    return total/total.std()


def smooth(a, b, x):
    t = np.clip((x-a)/(b-a),0,1)
    return t*t*(3-2*t)


def rain(h, hard, drops, start, steps=90):
    """Let single drops run down the slopes and carry soil along.

    `hard` is 0 for loose soil and 1 for rock, where nothing is taken away.
    """
    n = h.shape[0]
    for k in range(drops):
        x, y = start[k,0], start[k,1]
        dx = dy = 0.
        pace, flow, load = 1., 1., 0.
        for _ in range(steps):
            i, j = int(x), int(y)
            if i < 2 or j < 2 or i > n-4 or j > n-4: break
            u, v = x-i, y-j
            a, b, c, d = h[j,i], h[j,i+1], h[j+1,i], h[j+1,i+1]
            gx = (b-a)*(1-v)+(d-c)*v
            gy = (c-a)*(1-u)+(d-b)*u
            old = a*(1-u)*(1-v)+b*u*(1-v)+c*(1-u)*v+d*u*v
            dx, dy = dx*.35-gx*.65, dy*.35-gy*.65
            length = (dx*dx+dy*dy)**.5
            if length < 1e-7: break
            dx /= length; dy /= length
            x += dx; y += dy
            i2, j2 = int(x), int(y)
            if i2 < 2 or j2 < 2 or i2 > n-4 or j2 > n-4: break
            p, q = x-i2, y-j2
            new = h[j2,i2]*(1-p)*(1-q)+h[j2,i2+1]*p*(1-q)+h[j2+1,i2]*(1-p)*q+h[j2+1,i2+1]*p*q
            fall = new-old
            room = max(-fall, .004)*pace*flow*5.
            if load > room or fall > 0:
                drop = min(fall, load) if fall > 0 else (load-room)*.25
                load -= drop
                h[j,i] += drop*(1-u)*(1-v); h[j,i+1] += drop*u*(1-v)
                h[j+1,i] += drop*(1-u)*v;   h[j+1,i+1] += drop*u*v
            else:
                take = min((room-load)*.22*(1-hard[j,i]), -fall)
                # Spread over a small disc, or the rills become cracks.
                for jj in range(-2,3):
                    for ii in range(-2,3):
                        w = (1-(ii*ii+jj*jj)/9.)/15.0
                        if w > 0: h[j+jj,i+ii] -= take*w
                load += take
            pace = max(.05, pace*pace-fall*3.)**.5
            pace = min(pace, 3.)
            flow *= .982
    return h


def old_soil(height, x, z):
    """The first valley, smoothed between its points."""
    return map_coordinates(height, [z/1.5+128, x/1.5+128], order=1, mode='nearest')


def near(line, grid):
    d, i = cKDTree(line[:,:2]).query(grid, distance_upper_bound=600., workers=-1)
    return d, i


def relief(height, levels):
    """The soil, the water level and the surface classes of the landscape."""
    rng = np.random.default_rng(seed)
    axis = np.linspace(-half, half, count)
    x, z = np.meshgrid(axis, axis)
    flat = np.stack([x.ravel(), z.ravel()], 1)
    runs = {k: curve(v) for k,v in courses.items()}
    dist, hit = {}, {}
    for k,line in runs.items():
        d, i = near(line, flat)
        dist[k], hit[k] = d.reshape(x.shape), i.reshape(x.shape)
    # Distance to the bluff, positive on the low side. Its edge is ragged.
    edge = curve(np.c_[bluff, np.zeros(len(bluff))], 1.)
    d, i = near(edge, flat)
    way = np.gradient(edge[:,:2], axis=0)[i]
    side = np.sign((flat-edge[i,:2])[:,0]*-way[:,1]+(flat-edge[i,:2])[:,1]*way[:,0]).reshape(x.shape)
    cliff = d.reshape(x.shape)*side
    long = np.r_[0,np.linalg.norm(np.diff(bluff,axis=0),axis=1).cumsum()]
    along = ((i/len(edge)*long[-1]-long[2])/(long[-3]-long[2])).reshape(x.shape)
    falls = np.hypot(x+50, z+41)
    ragged = (2.3*noise(rng,count,19.,3)+.9*noise(rng,count,6.,2))*smooth(5,19,falls)
    cliff = cliff+ragged
    # General level of the ground, from the rivers on either side of the bluff.
    def level_of(names):
        weight, total = 1e-9, 0.
        for k in names:
            w = 1/(dist[k]+12)**2.4
            total, weight = total+w*runs[k][hit[k],2], weight+w
        return gaussian_filter(total/weight, 14)
    low, high = level_of(('lower','north','south')), level_of(('upper',))
    high = np.maximum(high, low)
    strength = smooth(0,.13,along)*(1-smooth(.86,1.,along))
    gentle = smooth(-46,46,-cliff)
    crag = smooth(-2.6,2.0,-cliff)
    rise = crag*strength+gentle*(1-strength)
    ground = low+(high-low)*rise
    # Valley sides climb away from the water, steeper where it is narrow.
    water_far = np.minimum.reduce([np.maximum(0,dist[k]-np.interp(np.arange(len(runs[k])),np.arange(len(runs[k])),runs[k][:,3])[hit[k]]) for k in runs])
    wet = np.exp(-((x-marsh[0])**2/42**2+(z-marsh[1])**2/30**2)**1.5)
    valley = smooth(4,46,water_far)
    ground += .75+valley*2.6*(1-.9*wet)
    for a,b,h,r in hills:
        ground += h*np.exp(-((x-a)**2+(z-b)**2)/(1.15*r*r))*valley*(1-wet)
    spurs = 1-np.abs(noise(rng,count,92.,3,.42))/1.5
    ground += (valley*(1-wet))*(3.4*spurs+1.5*noise(rng,count,38.,3)+.35*noise(rng,count,11.,2))
    ground += .10*noise(rng,count,9.,3)
    # Outside, the land climbs to ridges that close the view.
    rim = np.maximum(abs(x),abs(z))
    ground += smooth(184,252,rim)*(7+4*noise(rng,count,120.,2))*smooth(8,40,water_far)
    hard = np.clip(smooth(7.,2.5,abs(cliff+1))*strength,0,1)
    for a,b,h,r in knobs:
        d = np.hypot(x-a,(z-b)*1.12)+1.5*noise(rng,count,11.,3)
        top = smooth(r*1.05,r*.42,d)
        ground += h*(.62*top+.38*smooth(r*.58,r*.30,d))+2.*smooth(r*2.6,r,d)
        hard = np.maximum(hard, smooth(r*1.5,r*.9,d))
    # Rain on loose soil. The rock keeps its edges.
    soil = ground.copy()
    drops = 260000
    start = rng.uniform(4,count-5,(drops,2))
    # Compiled, this takes seconds, and hours without. What the rain took away
    # is kept, so that only a change of the land itself needs numba.
    if njit:
        gone = njit(rain)(soil, hard, drops, start)-ground
        np.savez_compressed(washed, gone=np.rint(gone*1000).clip(-32000,32000).astype('<i2'))
    worn = ground+np.load(washed)['gone']/1000
    worn = np.clip(worn, ground-3.2, ground+1.4)
    ground = np.where(hard>.6, ground, gaussian_filter(worn,.9))
    # Ledges on the faces: harder beds stand out.
    beds = ground+.55*noise(rng,count,17.,2)
    ledge = (np.mod(beds,1.9)/1.9)
    ground += hard*.52*(smooth(.30,.72,ledge)-ledge)*1.9
    # Where chimps, pigs and elephants walk, the ground is level across.
    trod = np.zeros_like(x)
    for line in trails:
        p = curve(np.c_[np.array(line,float),np.zeros(len(line))],.5)[:,:2]
        # A path winds a little and never runs straight.
        t = np.arange(len(p))*.5
        bend = (1.1*np.sin(t/7.3+p[0,0])+.7*np.sin(t/3.7+p[0,1]))*np.sin(np.pi*np.linspace(0,1,len(p)))**.4
        d = np.gradient(p,axis=0); d /= np.linalg.norm(d,axis=1)[:,None]
        p = p+bend[:,None]*np.c_[-d[:,1],d[:,0]]
        run = map_coordinates(ground,[(p[:,1]+half)/step,(p[:,0]+half)/step],order=1)
        run = gaussian_filter(run,9,mode='nearest')
        away, at = near(p,flat)
        away, at = away.reshape(x.shape), at.reshape(x.shape)
        hold = smooth(2.9,.5,away)*(1-hard*.75)
        ground += (run[at]-ground-.07)*hold*.85
        trod = np.maximum(trod, smooth(1.25,.35,away+.25*noise(rng,count,3.,2)))
    # Cut the channels. Outer banks are steep and inner ones run out flat.
    level = np.full_like(x, np.nan)
    channel = np.full_like(x, 99.)
    flow = np.zeros(x.shape+(2,))
    best = np.full_like(x, 1e9)
    wobble = .9*noise(rng,count,13.,3)
    pools = noise(rng,count,15.,2)
    for k,line in runs.items():
        i, d = hit[k], dist[k]
        tangent = np.gradient(line[:,:2],axis=0)
        tangent /= np.linalg.norm(tangent,axis=1)[:,None]
        bend = gaussian_filter(np.gradient(np.unwrap(np.arctan2(tangent[:,1],tangent[:,0]))),8)/.5
        off = flat.reshape(x.shape+(2,))-line[i,:2]
        across = off[:,:,0]*-tangent[i,1]+off[:,:,1]*tangent[i,0]
        outer = np.clip(-np.sign(across)*bend[i]*14,-1,1)*smooth(0,4,d)
        width = line[i,3]*(1+.10*wobble)+.6*outer
        depth = line[i,4]*(1+.28*pools*smooth(0,3,width-d))
        u = d/np.maximum(.5,width)
        bed = line[i,2]-depth*np.clip(1-np.abs(u)**(2.4+1.4*outer),0,1)
        # Rise of the bank in metres per metre beyond the edge of the water.
        slope = .52+.42*outer
        out = np.maximum(0,d-width)
        bank = line[i,2]+out*slope*smooth(-.2,1.1,out+.25)+.045*out**2*(.4+.6*(outer>0))
        cut = np.where(d<width, bed, bank)
        mouth = np.ones_like(d)
        if k == 'lower': mouth = smooth(-.5,1.,cliff)          # not above the falls
        if k == 'upper': mouth = smooth(.4,-.7,cliff)
        carve = np.minimum(ground,cut)
        # A channel also needs a floor where the ground lies lower.
        levee = np.where(d<width+2.5, np.maximum(carve,np.minimum(cut,line[i,2]+.45)), carve)
        ground = ground+(levee-ground)*mouth
        rank = d/np.maximum(.5,width)+(mouth<.5)*1e6
        take = rank<best
        best = np.where(take,rank,best)
        level = np.where(take,line[i,2],level)
        channel = np.where(take,d-width,channel)
        flow[take] = tangent[i][take]
    # Islands and shallow pools between the sedges of the marsh.
    bog = noise(rng,count,13.,3)
    ground += wet*smooth(1.,9.,channel)*(np.maximum(-.75,.34*bog-.28)+.0)
    # Where the land keeps its old soil, old and new meet over some metres.
    keep = np.zeros_like(x)
    for a,b,r0,r1 in quiet:
        keep = np.maximum(keep, smooth(r1,r0,np.hypot(x-a,z-b)))
    ground = ground+(old_soil(height,x,z)-ground)*keep
    home = smooth(quiet[0][3],quiet[0][2],np.hypot(x-quiet[0][0],z-quiet[0][1]))
    # Levels of joining rivers differ by a few centimetres.
    even = gaussian_filter(level,5)
    level = np.where((abs(even-level)<.5)&(falls>25),even,level)
    level = level+(levels(x,z)-level)*home
    return dict(x=x,z=z,ground=ground,level=level,channel=channel,flow=flow,hard=hard,trod=trod*(1-hard),wet=wet,cliff=cliff,strength=strength,home=home)


def sample(grid, x, z, edge=192.):
    """Height on the triangles of a square grid, as in PrimalForest.cpp."""
    n = len(grid)-1
    u, v = np.clip((np.array([x,z],float)+edge)*n/(2*edge),0,n-1e-5)
    i, j = u.astype(int), v.astype(int)
    u, v = u-i, v-j
    return np.where(u+v<=1,grid[j,i]*(1-u-v)+grid[j,i+1]*u+grid[j+1,i]*v,
                    grid[j+1,i+1]*(u+v-1)+grid[j,i+1]*(1-v)+grid[j+1,i]*(1-u))


def at(field, x, z):
    """A smooth field of the whole landscape at some places."""
    x, z = np.broadcast_arrays(np.asarray(x,float),np.asarray(z,float))
    return map_coordinates(field,[(z.ravel()+half)/step,(x.ravel()+half)/step],order=1,mode='nearest').reshape(x.shape)


def river(land):
    """Water level of every 1.5 m cell, and the triangles of its surface.

    The river is still where it falls: no cell joins the two levels, so
    nobody swims up a waterfall. That water is a mesh of its own.
    """
    ring = slice(inner,inner+fine)
    ground, level, channel = (land[k][ring,ring] for k in ('ground','level','channel'))
    deep = np.where((channel<9)|(land['home'][ring,ring]>.05),level-ground,-1.)
    cells = np.stack([deep[a:fine-1+a,b:fine-1+b] for a in (0,1) for b in (0,1)]).max(0)
    wet = cells.reshape(256,3,256,3).max((1,3))>.0
    grid = level[::3,::3]
    corners = np.stack([grid[:-1,:-1],grid[:-1,1:],grid[1:,:-1],grid[1:,1:]])
    wet &= np.ptp(corners,axis=0)<.45
    # Puddles that no river reaches are left out.
    parts, number = label(wet, np.ones((3,3)))
    size = np.bincount(parts.ravel())
    wet &= size[parts]>60
    water = np.where(wet,corners.mean(0),-1000.).astype('<f4')
    j, i = np.nonzero(wet)
    ii = i[:,None]+[0,0,1,1,0,1]
    jj = j[:,None]+[0,1,0,0,1,1]
    points = np.stack([ii*1.5-192,grid[jj,ii],jj*1.5-192],-1).reshape(-1,3)
    way = land['flow'][ring,ring][::3,::3][jj,ii].reshape(-1,2)
    faces = np.arange(len(points)).reshape(-1,3)[:,[0,2,1]]
    colour = np.zeros((len(points),4))
    return water, [points.astype('<f4'),np.tile([0,1,0],(len(points),1)).astype('<f4'),colour.astype('<f4'),faces.astype('<i4'),way.astype('<f4'),colour.astype('<f4')]


def settle(land, height, trees, fixed):
    """Stand every tree on the new ground. Those in water, on rock or on a path
    move to open soil, so that their number and the shape of each one stay."""
    rng = np.random.default_rng(seed+5)
    trees = trees.copy()
    sink = trees[:,1]-old_soil(height,trees[:,0],trees[:,2])
    slope = np.hypot(*np.gradient(gaussian_filter(land['ground'],2),step))
    falls = np.hypot(land['x']+44,land['z']+35)
    open_ = np.ones_like(slope)
    open_ *= smooth(1.2,3.2,land['channel'])*(1-smooth(.15,.5,land['hard']))*(1-smooth(.75,1.05,slope))
    open_ *= 1-.9*smooth(.1,.5,gaussian_filter(land['trod'],3))
    open_ *= 1-.8*land['wet']
    open_ *= smooth(13,21,falls)
    for a,b,h,r in knobs: open_ *= smooth(r*.9,r*1.6,np.hypot(land['x']-a,land['z']-b))
    keep = np.zeros(len(trees),bool)
    keep[list(fixed)] = True
    for a,b,r0,r1 in quiet: keep |= np.hypot(trees[:,0]-a,trees[:,2]-b)<r0
    stays = keep | (rng.random(len(trees))<at(open_,trees[:,0],trees[:,2])) & (at(open_,trees[:,0],trees[:,2])>.05)
    # Gaps in the new forest are mostly where the old channels ran.
    spots = rng.uniform(-191,191,(60000,2))
    spots = spots[rng.random(len(spots))<at(open_,*spots.T)**2]
    for a,b,r0,r1 in quiet: spots = spots[np.hypot(spots[:,0]-a,spots[:,1]-b)>r0]
    placed = trees[stays][:,[0,2]]
    for gap in (4.2,3.4,2.7,2.,1.3):
        d,_ = cKDTree(placed).query(spots)
        for s in spots[d>gap]:
            if stays.all(): break
            if np.min(np.hypot(*(placed[-400:]-s).T))<gap: continue
            k = np.flatnonzero(~stays)[0]
            trees[k,[0,2]] = s
            stays[k] = True
            placed = np.vstack([placed,s])
    assert stays.all(), 'No room for the trees'
    ring = slice(inner,inner+fine)
    trees[:,1] = sample(land['ground'][ring,ring],trees[:,0],trees[:,2])+sink
    return trees.astype('<f4')


def shape(height, trees, old_river, flight, fixed):
    """Everything the archive used to say about the land, and the landscape."""
    old = np.full((257,257),np.nan)
    p = old_river[0]
    old[np.rint(p[:,2]/1.5+128).astype(int),np.rint(p[:,0]/1.5+128).astype(int)] = p[:,1]
    i = distance_transform_edt(np.isnan(old),return_distances=False,return_indices=True)
    old = old[tuple(i)]
    land = relief(height,lambda x,z:old_soil(old,x,z))
    ring = np.maximum(abs(land['x']),abs(land['z']))<193
    land['ground'] = np.where(ring,np.minimum(land['ground'],33.),land['ground'])
    land['ground'] = np.round(land['ground']*128/step)/128*step   # steps of a landscape
    ring = slice(inner,inner+fine)
    soil = land['ground'][ring,ring].astype('<f4')
    water, surface = river(land)
    # The path of the free camera stays clear of the new hills.
    path = np.frombuffer(flight,'<f4').reshape(-1,2,3).copy()
    lift = sample(soil,path[:,0,0],path[:,0,2])-old_soil(height,path[:,0,0],path[:,0,2])
    from scipy.ndimage import maximum_filter1d
    lift = gaussian_filter(maximum_filter1d(lift,181),50)
    path[:,:,1] += lift[:,None]
    return land, soil, water, surface, settle(land,height,trees,fixed), path.astype('<f4').tobytes()


lip, over = np.array([-51.4,-42.2]), np.array([.765,.644])   # edge and direction of the fall


def rocks(land, scan, add):
    """Scanned rock where the landscape is rock: the faces of the bluff and the
    knobs, and blocks that broke off and lie below them and along the rivers.

    The landscape carries the rock in between, in the same colours.
    """
    rng = np.random.default_rng(seed+77)
    r = rng.uniform
    ground = gaussian_filter(land['ground'],1.)
    gz, gx = np.gradient(gaussian_filter(land['ground'],2.5),step)
    steep = np.hypot(gx,gz)
    inside = np.maximum(abs(land['x']),abs(land['z']))<190
    def scatter(weight, tries, gap, lift=0.):
        """Places with a minimum gap in space, more where the weight is high."""
        j, i = rng.integers(0,count,(2,tries))
        keep = rng.random(tries)<(weight*inside)[j,i]
        x, z = -half+step*(i[keep]+r(-.5,.5,keep.sum())), -half+step*(j[keep]+r(-.5,.5,keep.sum()))
        y = at(land['ground'],x,z)
        tree, out = cKDTree(np.stack([x,y,z],1)), []
        free = np.ones(len(x),bool)
        for k in range(len(x)):
            if not free[k]: continue
            out.append(k)
            free[tree.query_ball_point([x[k],y[k],z[k]],gap)] = False
        return x[out],y[out],z[out]
    fall = np.hypot(land['x']-lip[0],land['z']-lip[1])
    # Faces look down the slope. The cut back of each scan is in the hill.
    face = next(scan('rock_face_02'))
    face.p = face.p-[.5*(face.p[:,0].max()+face.p[:,0].min()),0,0]
    cover = smooth(.45,.8,land['hard'])*smooth(.85,1.5,steep)
    x,y,z = scatter(cover,900000,2.05)
    # The water needs the lip and most of the face below it to itself.
    off = np.stack([x,z],1)-lip
    aside = abs(off@np.array([-over[1],over[0]]))
    free = (aside>4.6)|(abs(off@over)>6)|((y<-4.5)&(aside>1.6))
    x,y,z = x[free],y[free],z[free]
    out = np.arctan2(-at(gx,x,z),-at(gz,x,z))+rng.normal(0,.30,len(x))
    s = r(1.35,2.5,len(x))
    wide = s*r(.95,1.25,len(x))
    middle = np.stack([wide*0,s*1.15,-.45*s],1)
    co,si = np.cos(out),np.sin(out)
    reach = .30*s
    a = x+si*(reach-middle[:,2]); c = z+co*(reach-middle[:,2])
    add('rock_face_02',face,a,y-middle[:,1],c,out,wide,s,s)
    faces = len(x)
    # Blocks: big ones below the faces and around the pool, smaller ones in the
    # quick water and on the outer banks.
    blocks = list(scan('rock_moss_set_01'))
    below = smooth(9.,1.,land['cliff'])*(land['cliff']>.5)*land['strength']*(1-.45*land['hard'])
    pool = smooth(20,13,fall)*smooth(-3.5,-.5,land['channel'])*smooth(4.,0.,land['channel'])*(land['cliff']>1)
    feet = np.zeros_like(steep)
    for p,q,h,w in knobs: feet = np.maximum(feet,smooth(w*1.9,w*1.1,np.hypot(land['x']-p,land['z']-q)))
    quick = (land['channel']>-3)*(land['channel']<1.2)
    wild = gaussian_filter(rng.normal(size=steep.shape),22); wild = smooth(.35,1.5,wild/wild.std())
    for weight,gap,lo,hi,sink in [(np.maximum(.55*below,.9*pool),2.6,.9,2.3,.25),(np.maximum(below,pool),1.05,.28,.95,.22),
                             (.6*feet,2.3,.6,1.9,.3),(quick*wild*.8,1.5,.3,1.15,.3),(quick*wild*.5,3.2,.8,1.7,.36)]:
        weight = weight*(1-land['home'])*(1-land['trod'])
        x,y,z = scatter(weight,260000,gap)
        s = lo+(hi-lo)*r(0,1,len(x))**2
        for m,ix in zip(blocks,np.array_split(rng.permutation(len(x)),6)):
            q = s[ix]
            add('rock_moss_set_01',m,x[ix],y[ix]-sink*q,z[ix],r(0,2*np.pi,len(ix)),q,q*r(.72,1.1,len(ix)),q*r(.85,1.2,len(ix)),.43)
        faces += len(x)
    print('Rocks on the bluff, the knobs and the rivers:',faces)


def greens(land, colony, dry):
    """Ferns and herbs where the new land is damp or steep: in the spray of the
    fall, under the bluff and on slopes that would show too much bare soil."""
    rng = np.random.default_rng(seed+57)
    steep = np.hypot(*np.gradient(gaussian_filter(land['ground'],1.5),step))
    fall = np.hypot(land['x']-lip[0]-3*over[0],land['z']-lip[1]-3*over[1])
    spray = smooth(21,10,fall)
    foot = smooth(9,2,land['cliff'])*(land['cliff']>0)*land['strength']
    bank = smooth(3.5,.8,land['channel'])*smooth(.35,.8,steep)
    slope = smooth(.38,.62,steep)*(1-.6*smooth(1.,1.4,steep))
    clumps = gaussian_filter(rng.normal(size=steep.shape),5); clumps = smooth(-.3,.9,clumps/clumps.std())
    share = np.maximum.reduce([spray,.75*foot,.7*bank,.55*slope])*(.25+.75*clumps)
    share *= (1-land['home'])*(1-smooth(.1,.4,land['trod']))*(land['channel']>.25)
    for kind, tries, lo, hi in (('fern',150000,.55,1.55),('herb',75000,.5,1.35),('shrub',22000,.7,1.6)):
        x, z = rng.uniform(-191,191,(2,tries))
        some = rng.random(tries)<at(share,x,z)*.55
        x, z = x[some],z[some]
        y = dry(x,z)
        colony(kind,x[y>-999],z[y>-999],y[y>-999],rng.uniform(lo,hi,(y>-999).sum())**1.3)


def veils(Model, land):
    """The water of the fall, as sheets that part on their way down.

    V is the time in seconds since the water left the lip, so a pattern that
    runs along V at the speed of the clock falls as water does and draws out on
    its way. The red of a vertex is how far down it is, alpha how much water
    there is, so the edges fray.
    """
    rng = np.random.default_rng(seed+9)
    r = rng.uniform
    m = Model()
    across = np.array([-over[1],over[0]])
    bottom = -9.45
    n = 44
    sheets = [(o,w,1.) for o,w in ((-1.9,2.3),(.2,3.0),(2.1,2.0))]
    sheets += [(r(-3.0,3.0),r(.35,1.1),r(.5,1.)) for _ in range(16)]
    sheets += [(o,r(.18,.4),.55) for o in (-4.4,-3.8,3.7,4.3,5.0)]
    for offset,width,body in sheets:
        t = np.linspace(0,1,n)
        start = -2.2
        speed = r(1.5,2.3)
        top = float(at(land['level'],*(lip-over*1.5)))-.04
        fall = np.where(t<.16,0.,((t-.16)/.84))
        seconds = fall*np.sqrt((top-bottom)*2/9.81)
        ahead = np.where(t<.16,start+(t/.16)*-start,.25+speed*seconds)
        y = top-.5*9.81*seconds**2
        # Ledges kick the thin strands outwards.
        for _ in range(2):
            at_, kick = r(.35,.8),r(0,.55)
            ahead = ahead+kick*smooth(0,.25,fall-at_)
        age = seconds+np.minimum(0,ahead)/speed
        cols = 7
        u = np.linspace(-.5,.5,cols)
        spread = width*(1+.22*fall+.16*np.sin(3*fall+offset))
        sway = .16*np.sin(4.5*fall+offset*3)*fall
        side = offset*(1+.10*fall)+sway
        place = side[:,None]+u[None]*spread[:,None]
        bulge = .22*width*(1-4*u[None]**2)*np.minimum(1,fall[:,None]*3+.1)
        xz = lip+over*(ahead[:,None,None]+bulge[:,:,None])+across*place[:,:,None]
        p = np.stack([xz[:,:,0],np.broadcast_to(y[:,None],place.shape),xz[:,:,1]],-1)
        du, dv = np.gradient(p,axis=1),np.gradient(p,axis=0)
        normal = np.cross(dv,du); normal /= np.maximum(1e-9,np.linalg.norm(normal,axis=2))[:,:,None]
        out = np.r_[over[0],.4,over[1]]
        normal = np.where((normal@out)[:,:,None]<0,-normal,normal)
        uv = np.stack([place/1.7+offset,np.broadcast_to(age[:,None],place.shape)],-1)
        c = np.ones(place.shape+(4,))
        c[:,:,0] = fall[:,None]
        c[:,:,1] = r()
        c[:,:,3] = body*(1-abs(2*u[None])**3)*smooth(0,.10,t)[:,None]
        m.grid(p,normal,uv,c)
    return m


def clear(models, land, keep_out=('fern_02','nettle_plant','periwinkle_plant','shrub_sorrel_01','tuft','grass','shoot','litter','duff','calathea_orbifolia_01_leaves',
        'anthurium_botany_01_leaves','shrub_01_leaves','sapling','palm','log','rock_moss_set_02','stone','dry_branches_medium_01')):
    """Take ground plants off bare rock, trodden paths and the lip of the fall."""
    rng = np.random.default_rng(seed+31)
    steep = np.hypot(*np.gradient(gaussian_filter(land['ground'],1.5),step))
    bare = np.maximum(smooth(.35,.75,land['hard'])*smooth(.7,1.15,steep),smooth(.35,.75,land['trod']))
    bare = np.maximum(bare,smooth(1.3,1.9,steep))*(1-land['home'])
    gone = 0
    for k,(kind,mesh,rows) in enumerate(models):
        if kind not in keep_out: continue
        p = at(bare,rows[:,3],rows[:,11])
        leaf = .55 if kind in ('litter','duff') else 1.
        stay = rng.random(len(rows))>p*leaf
        stay |= abs(rows[:,7]-at(land['ground'],rows[:,3],rows[:,11]))>1.   # on trees
        gone += (~stay).sum()
        models[k] = (kind,mesh,rows[stay])
    models[:] = [m for m in models if len(m[2])]
    print('Cleared from rock and paths:',gone)


layers = ('Litter','Gravel','Soil','Rock','Trail')


def paint(land, out, gravel):
    """The heights and the painted layers for Unreal's landscape, see Terrain.inl.

    Unreal's X is our Z and its Y our minus X, which also puts the diagonals of
    its squares where `sample` has them. Each layer covers part of what the ones
    before it in `over` left, and leaf litter takes the rest.
    """
    gz, gx = np.gradient(gaussian_filter(land['ground'],1.5),step)
    steep = np.hypot(gx,gz)
    rock = np.maximum(smooth(.35,.75,land['hard'])*smooth(.55,1.05,steep),smooth(1.1,1.7,steep))
    # The water has washed the rock bare around the fall.
    fall = np.hypot(land['x']-lip[0]-2*over[0],land['z']-lip[1]-2*over[1])
    rock = np.maximum(rock,.9*smooth(11,6,fall)*smooth(2.5,.5,land['channel']))*(1-land['home'])
    up = 1/np.sqrt(1+steep**2)
    soil = np.maximum(np.clip((.92-up)*3,0,1),.55*land['wet'])
    left, weight = np.ones_like(rock), {}
    for name, share in (('Rock',rock),('Trail',land['trod']),('Gravel',gravel),('Soil',soil)):
        weight[name] = np.rint(255*left*np.clip(share,0,1))
        left = left-weight[name]/255
    weight['Litter'] = 255-sum(weight.values())
    assert weight['Litter'].min()>=0
    code = np.rint((land['ground']*100-1500)/25*128)+32768
    assert 0<=code.min() and code.max()<=65535
    turn = lambda a: np.ascontiguousarray(a.T[::-1])
    with (out/'Landscape.bin').open('wb') as f:
        f.write(turn(code).astype('<u2').tobytes())
        for name in layers: f.write(turn(weight[name]).astype('u1').tobytes())


def reliefs(out, maps):
    """Heights of the ground scans, worked out from their normal maps, for the
    displacement of the landscape: leaves, clay and river stones, and rock."""
    import cv2
    side = 1024
    fx, fy = np.meshgrid(np.fft.fftfreq(side),np.fft.fftfreq(side))
    sheet = []
    for name in ('forest_leaves_03','red_dirt_mud_01','river_small_rocks','mossy_rock'):
        n = cv2.resize(cv2.imread(str(maps/f'{name}_nor_dx.jpg')),(side,side),interpolation=cv2.INTER_AREA)[:,:,::-1]/127.5-1
        sx, sy = (-n[:,:,k]/np.maximum(.2,n[:,:,2]) for k in (0,1))
        wave = (2*np.pi)**2*(fx**2+fy**2); wave[0,0] = 1
        h = np.fft.fft2(sx)*-2j*np.pi*fx+np.fft.fft2(sy)*-2j*np.pi*fy
        # Waves wider than a third of the scan are errors of the scan.
        h = np.fft.ifft2(h/wave*(np.hypot(fx,fy)*side>2.5)).real
        lo, hi = np.percentile(h,(.5,99.5))
        sheet.append(np.uint8(np.clip((h-lo)/(hi-lo),0,1)*255))
    cv2.imwrite(str(out/'Relief.png'),np.stack([sheet[2],sheet[1],sheet[0],sheet[3]],2))


def spray(out):
    """Strands, clumps and drops of falling water. Repeats both ways."""
    import cv2
    rng = np.random.default_rng(seed+15)
    sheet = []
    for wide, long in ((3.2,40),(9,14),(1.3,3.)):
        field = sum(g*(lambda w:w/w.std())(gaussian_filter(rng.normal(size=(512,512)),(long*k,wide*k),mode='wrap')) for k,g in ((1,1.),(2.3,.7)))
        rank = field.ravel().argsort().argsort().reshape(field.shape)/field.size
        sheet.append(np.uint8(rank*255))
    cv2.imwrite(str(out/'Veil.png'),np.stack(sheet[::-1],2))
