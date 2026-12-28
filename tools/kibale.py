"""The riverbank fig study. Local metres use the valley's X, up, Z convention.

One 20 m square at the starting bank. Keep the regional random streams,
heightfield and all of the existing climbable geometry independent of it.
"""
import numpy as np
from scipy.ndimage import gaussian_filter,gaussian_filter1d,map_coordinates
from scipy.interpolate import PchipInterpolator
from scipy.spatial import cKDTree
import cv2
if __package__:
    from .canopy import on_bark
else:
    from canopy import on_bark

up = np.array([0., 1., 0.])
tau = np.pi * 2
origin = np.array([-3., -8.])  # metres, shared with M_ForestFloor
extent = 20.
entry = np.array([7.7472, -1.70322])  # X and Z of the spawn point, where the trail starts
fig = 1616
fall_rows,fall_cols = 23,9
leaf_rows,leaf_cols = 17,7
contact_corner = np.array([1., -.5])  # 7 m patch in M_ForestFloor / M_figfall
contact_span = 7.


def unit(x):
    return x / np.maximum(np.linalg.norm(x, axis=-1, keepdims=True), 1.e-10)


def radial(a):
    return np.array([np.sin(a), 0., np.cos(a)])


def track(d):
    """Signed bend of the game trail measured to the right of the spawn."""
    return 1.92*np.exp(-((d-4.18)/2.07)**2) + .57*np.exp(-((d-8.14)/3.15)**2) + .17*np.sin(d*1.7)


def macro(x, z):
    """Damp, mossy ground against drier ground, in patches of a few metres.
    Plants follow it and every material is tinted by it (Land.png)."""
    a=np.sin(x*.83+1.7*np.sin(z*.47+.6))+np.sin(z*.91+1.3*np.sin(x*.39))+.5*np.sin(x*1.9-z*1.6+.8)
    return np.clip(.5+.24*a,0.,1.)


def ramp(a, b, x):
    t=np.clip((x-a)/(b-a),0.,1.)
    return t*t*(3.-2.*t)


grain=None
def relief(x, z):
    """Clods, hollows and a worn trail in the study plot, in metres. Zero
    outside it. Within 19 mm of the walking surface, which stays as it was,
    and mostly above it, so that hands and feet press into the soil."""
    global grain
    if grain is None:
        n=1024
        rng=np.random.default_rng(7741)
        def noise(radius):
            field=gaussian_filter(rng.normal(size=(n,n)),radius*n/extent)
            return field/field.std()
        broad,clods,crumbs,prints,gaps=[noise(k) for k in (.21,.088,.041,.062,.33)]
        # Clods rise steeply out of flatter ground, unlike a sum of waves.
        grain=np.float32(.0052*broad+.0046*np.maximum(clods,-.35)+.0017*crumbs-.0012)
        u=(np.arange(n)+.5)*extent/n
        gx,gz=np.meshgrid(u+origin[0]-entry[0],u+origin[1]-entry[1])
        away=abs(-gx-track(gz))-width(gz)+.10*broad+.045*clods
        reach=ramp(-1.9,.4,gz)*ramp(12.4,8.6,gz)
        on=ramp(.34,-.30,away)*reach
        # Trodden soil is smoother and sits lower. Feet push up a low,
        # broken rim beside it and leave shallow dents along the middle.
        dents=np.minimum(prints+.7,0.)
        grain=grain*(1.-.55*on)+on*(-.0065+.0042*dents)
        grain=grain+.0036*np.exp(-((away-.24)/.2)**2)*reach*ramp(-.7,1.,gaps)
        inner=np.minimum(u,extent-u)
        fade=ramp(.55,2.1,inner)
        grain=np.clip(grain+.0085,-.008,.019)*np.outer(fade,fade)
    at=np.stack(np.broadcast_arrays(z,x)).astype(float)
    rows=(at.reshape(2,-1)-origin[::-1,None])*len(grain)/extent-.5
    return map_coordinates(grain,rows,order=1,mode='constant',cval=0.).reshape(at.shape[1:])


def width(d):
    return .58 + .18*np.cos(.71*d+.84) + .09*np.cos(d*2.35-.73)


def venation(out):
    """Sixteen leaf vein networks. The same relief drives the normal,
    waxy cuticle and chlorophyll loss, including ragged decaying margins."""
    rng=np.random.default_rng(5311)
    n=512
    u=(np.arange(n)+.5)/n
    y,x=np.meshgrid(u,2*u-1,indexing='ij')
    atlas=np.zeros((4*n,4*n,3),np.uint8)
    normals=np.zeros_like(atlas)
    for index in range(16):
        def noise(k):
            field=gaussian_filter(rng.normal(size=x.shape),k)
            return field/max(field.std(),1.e-9)
        blotch=noise(9.)
        speck=noise(1.67)
        grain=noise(.41)
        rib=.009*np.sin(y*14.+index)*np.sin(np.pi*y)
        radius=np.abs(x-rib)
        central=np.exp(-(radius/(.039-.032*y))**2)
        distance=y+np.sign(x)*rng.uniform(-.023,.023)-radius*.19-radius**3*.058
        distance=distance*rng.uniform(7.,13.)+.041*blotch+.19*np.sin(8*y+index)
        veins=np.exp(-(np.sin(np.pi*distance)/.115)**2)*(1.-.65*radius)
        fine=np.exp(-(np.sin(np.pi*(distance*2.93+1.53*radius+.064*speck))/.18)**2)
        wrinkle=(.084*blotch+.029*speck+.007*grain)
        height=central*.96+.31*veins+.047*fine+wrinkle+.021*grain
        gy,gx=np.gradient(height)
        # Heights are authored in the local UV orientation of each folded
        # blade. The narrow central ridge stays rounded down the leaf.
        normal=unit(np.stack([-1.42*gx,-.94*gy,np.ones_like(x)],2))
        rim=np.clip((radius-.76+wrinkle*1.13)*3.2,0,1)
        spotting=np.clip((blotch+.48*speck+.27*grain-1.91)*2.7,0,1)
        holes=np.clip(.9*spotting+.46*rim+.42*np.maximum(0,rim*blotch),0,1)
        ribs=np.clip(.81*central+.44*veins+.17*fine,0,1)
        pigment=np.clip(.5+.074*speck+.049*grain+.11*blotch-.27*holes,0,1)
        a,b=divmod(index,4)
        at=np.s_[a*n:(a+1)*n,b*n:(b+1)*n]
        atlas[at]=np.rint(np.stack([holes,ribs,pigment],2)*255).astype(np.uint8)
        normals[at]=np.rint((.5+.5*normal[:,:,::-1])*255).astype(np.uint8)
    for key,a in [('Lamina',atlas),('LaminaNormals',normals)]:
        if not cv2.imwrite(str(out/(key+'.png')),a):
            raise IOError(key)


def peel(out):
    """A tileable fruit surface. The red, green and blue channels carry
    freckles, bruising and pore height. All three use the same speck pattern."""
    rng=np.random.default_rng(341)
    size=512
    def noise(k):
        x=gaussian_filter(rng.normal(size=(size,size)),k,mode='wrap')
        return x/x.std()
    fleck=noise(1.2)
    grain=noise(2.7)
    coarse=noise(19.)
    pattern=.74*grain+.37*fleck+.27*coarse
    pits=np.clip((pattern-1.48)*3.7,0,1)
    stipple=np.clip((fleck+.31*grain-1.62)*3.1,0,1)
    bruise=np.clip((.75*noise(43.)+.24*coarse+.12*grain-.51)*1.72,0,1)
    bump=.078*grain+.027*fleck-.17*pits+.03*stipple+.13*coarse
    gy,gx=[np.roll(bump,1,axis=k)-np.roll(bump,-1,axis=k) for k in (0,1)]
    n=unit(np.stack((1.39*gx,1.52*gy,np.ones_like(gx)),2))
    pigment=np.clip(.5+.085*coarse+.044*grain+.037*fleck-.13*pits,0,1)
    layers=np.stack([pigment,bruise,.57*pits+.43*stipple],2)
    for key,a in [('Peel',layers),('PeelNormals',.5+.5*n[:,:,::-1])]:
        if not cv2.imwrite(str(out/(key+'.png')),np.rint(a*255).astype(np.uint8)):
            raise IOError(key)


def trail_map(out, spawn, rng):
    # Sample the exact plant exclusion field, with disturbances in metres.
    # Red is exposed mineral soil, green is damp soil, blue is leaf drift.
    n = 1024
    scale = extent / n
    u = (np.arange(n)+.5)*scale
    x,z = np.meshgrid(u+origin[0]-spawn[0], u+origin[1]-spawn[2])
    def noise(radius):
        field = gaussian_filter(rng.normal(size=x.shape), radius/scale)
        return field/field.std()
    cloud = noise(.22)
    grains = noise(.024)
    scatter = noise(.067)
    margin = np.clip(np.minimum(u,extent-u)*1.4-.16,0,1)
    fade = np.outer(margin,margin) * np.clip((z+.88)*1.26,0,1) * np.clip((12.7-z)*.43,0,1)
    dist = abs(-x-track(z)) - width(z)
    edge = dist + .082*cloud + .067*scatter + .033*grains
    bare = np.clip(.63-1.9*edge,0,1)
    damp = np.clip(.29+.16*cloud-.12*scatter+.056*grains-.17*z/5,0,1)
    drift = np.exp(-((edge-.41)/.55)**2)*np.clip(.61+.21*cloud+.14*scatter,0,1)
    data = np.stack([drift,damp*bare,bare],axis=2)*fade[:,:,None]
    assert np.all(data[[0,-1]] == 0) and np.all(data[:,[0,-1]] == 0)
    if not cv2.imwrite(str(out/'FigFloor.png'),np.rint(255*data).astype(np.uint8)):
        raise IOError('Failed to write ground masks')


def open_trail(models, spawn):
    # Thin just the movable ground scatter. Retain all trunks, roots, crowns
    # and large deadwood so that the original routes and grips stay valid.
    soft = {'fern_02_scan','grass','shoot','tuft','litter','sapling','palm',
            'shrub_01_leaves','calathea_orbifolia_01_leaves','anthurium_botany_01_leaves',
            'fern_02','nettle_plant','shrub_sorrel_01','periwinkle_plant','dry_branches_medium_01'}
    removed=0
    rng=np.random.default_rng(2203)
    for i,(name,mesh,rows) in enumerate(models):
        # One kind of plant to a patch, following the damp ground, with bare
        # leaf litter between. Unrelated scatter fades out towards the edge.
        x,z=rows[:,3],rows[:,11]
        m=macro(x,z)
        share={'fern_02_scan':.02+.94*ramp(.56,.74,m),'fern_02':.02+.95*ramp(.54,.72,m),'nettle_plant':.02+.8*ramp(.62,.82,m),
               'shrub_sorrel_01':.05+.9*ramp(.36,.56,m),'shoot':.02+.42*ramp(.40,.6,m),'periwinkle_plant':ramp(.36,.56,m),
               'calathea_orbifolia_01_leaves':.02+.62*ramp(.40,.24,m),'anthurium_botany_01_leaves':.02+.5*ramp(.44,.28,m),
               'shrub_01_leaves':.5*ramp(.40,.24,m),'tuft':.05,'grass':.05,'rock_moss_set_02_scan':.10,
               'rock_moss_set_02':.42,'litter':.4,'dry_branches_medium_01':.5}.get(name)
        if share is not None:
            deep=np.minimum(np.minimum(x-origin[0],origin[0]+extent-x),np.minimum(z-origin[1],origin[1]+extent-z))
            drop=rng.random(len(x))>1.-ramp(0.,2.4,deep)*(1.-share)
            removed+=drop.sum()
            rows=rows[~drop]
            models[i]=(name,mesh,rows)
        if name=='rock_moss_set_01':
            # A small cluster of automatic bank rocks intrudes into the
            # worn corridor. Keep the grouping on either side of it.
            side,d=spawn[0]-rows[:,3],rows[:,11]-spawn[2]
            border=(side>2.04)&(side<3.44)&(d>1.62)&(d<3.8)
            removed+=border.sum()
            models[i]=(name,mesh,rows[~border])
            continue
        if name not in soft:
            continue
        x,z = rows[:,3],rows[:,11]
        d,side = z-spawn[2],spawn[0]-x
        reach = np.hypot(rows[:,0],rows[:,8])
        limit = .7 if name in ('palm','sapling') else .12 if name in ('shoot','tuft','grass','litter') else .44
        edge = abs(side-track(d)) - width(d)
        worn = edge < np.minimum(1.22,limit*reach)+.11*np.sin(d*13+side*11)
        front = (d<3.85) & (abs(side-(.9+.30*d))<.72+.51*reach)
        # Let some short plants grow through in the foreground.
        if name in ('shoot','tuft','grass','litter'):
            front &= reach>1.21
        clear = (d>-.73) & (d<11.68) & (worn | front) & (abs(side)<5.)
        # The broken fruit lies on a second narrow footpath at the
        # buttress. Avoid planting a rosette through its centre.
        if name not in ('grass','litter','tuft'):
            clear |= np.hypot(d-3.45,side-2.62)<.57+np.minimum(.47,.27*reach)
        removed+=clear.sum()
        models[i]=(name,mesh,rows[~clear])
    return removed


def refold(a, t, s, u, v):
    """Resample a blade's coarse rows and columns without overshoot."""
    return PchipInterpolator(s[0],PchipInterpolator(t[:,0],a)(u),axis=1)(v)


def blade(m, base, vec, width, bow, roll, colour, rng, sway=.91, n=8, fall=False):
    """Closed outline, curled margin, folded midrib and a tapered drip tip.
    Each vertex carries distance from the petiole for the wind material.
    """
    unit_d = unit(vec)
    flat = unit(np.cross(vec,up))
    side = flat*np.cos(roll)+np.cross(unit_d,flat)*np.sin(roll)
    normal = unit(np.cross(side,unit_d))
    t = np.linspace(0,1,n+1)[:,None]
    s = np.array([-1.,-.53,0.,.53,1.])[None,:]
    span = width*.5*np.maximum(.021, np.sin(np.pi*t)**.68*(1.21-.43*t))
    if n>=7:
        span[-2] *= .56
    if fall and rng.random()<.42:
        span[-3] *= rng.uniform(.44,.8)
    ragged = rng.normal(0,.036 if fall else .034,(n+1,5))
    w = s*span*(1.+ragged)
    if fall and abs(base[0]*7.3)%1<.24:
        # The blade sometimes tears first along the side veins. Bite one edge
        # into the outer half of the fold while preserving its winding.
        j=1+int(abs(base[0]*18.+base[2]*27.))%(n-1)
        i=4 if base[0]%1>.5 else 0
        w[j,i]=w[j,1 if i==0 else 3]*1.12
    bend = (.18*s*s+.14*s*np.sin(6*t)+.087*abs(s))*span
    bend += (s*s*span)*rng.uniform(.042,.27)*np.sin(13*t+rng.uniform(0,6))
    bend += w*(t-.25)*rng.uniform(-.44,.44)
    if fall:
        # Dry leaves cup and roll up lengthwise. Some are nearly closed.
        cup=rng.uniform(-.26,1.13) if rng.random()<.62 else rng.uniform(1.1,2.5)
        bend += width*(.22*s*s+.17*t**4+.07*np.sin(np.pi*t))*cup
        w *= 1.-.16*max(0.,cup-.8)*s*s
    spine=base+t*vec+4*t*(1-t)*(up*bow+flat*width*rng.uniform(-.14,.14))
    p=spine[:,None,:]+w[:,:,None]*side+bend[:,:,None]*normal
    if fall:
        # Resample the width and curl separately. Interpolating positions
        # directly introduces reversals near the narrow tips and torn edges.
        u=np.linspace(0.,1.,fall_rows)
        v=np.linspace(-1.,1.,fall_cols)
        fold=lambda a:refold(a,t,s,u,v)
        w,bend=fold(w),fold(bend)
        spine=PchipInterpolator(t[:,0],spine)(u)
        t,s=u[:,None],v[None,:]
        seed=np.dot(base,[193.,225.,46.])
        # Small uneven bites between the lateral ribs, with curled edges.
        teeth=np.sin(t*24.+.74*s+seed)+.56*np.cos(t*17.-seed)
        w*=1.-np.maximum(teeth,0.)*.06*s**8
        bend+=width*(.016*np.sin(31.*t+seed+2*s)+.014*teeth*s*s)*np.sin(np.pi*t)
        p=spine[:,None,:]+w[:,:,None]*side+bend[:,:,None]*normal
    else:
        # A living blade is nearly flat. It has a shallow fold, a drooping
        # tip and a continuous margin that narrows into the drip tip. The tiny epiphyte pinnae need fewer points.
        u,v=np.linspace(0.,1.,leaf_rows if n>=7 else 10),np.linspace(-1.,1.,leaf_cols if n>=7 else 5)
        ragged,bend=refold(ragged,t,s,u,v)*.6,refold(bend,t,s,u,v)*.42
        spine=PchipInterpolator(t[:,0],spine)(u)
        reach=np.linalg.norm(vec)
        spine-=(4*u*(1-u)*(bow-min(bow,.075*reach))+.11*reach*u**2.4)[:,None]*up
        t,s=u[:,None],v[None,:]
        drip=np.clip((t-.70)/.25,0.,1.)
        span=width*.5*np.maximum(.021,np.sin(np.pi*t)**.68*(1.21-.43*t)*(1.-.58*drip*drip*(3.-2.*drip)))
        w=s*span*(1.+ragged)
        p=spine[:,None,:]+w[:,:,None]*side+bend[:,:,None]*normal
    normals=unit(np.cross(np.gradient(p,axis=1),np.gradient(p,axis=0)))
    # Stable atlas choice, independent of how many other plants are built.
    tile=int(abs(np.dot(base,[93.717,41.235,22.549])+width*182.))%16
    uv=(np.stack(np.broadcast_arrays(.5+.48*s,.019+.962*t),2)+[tile%4,tile//4])/4
    c=np.zeros(p.shape[:2]+(4,))
    c[:,:,:3]=np.array(colour)*((.81+.19*t)*(.955-.063*s*s))[:,:,None]
    c[:,:,3]=t*sway if not fall else (tile%5)*.19+.064
    m.grid(p,normals,uv,np.clip(c,0,1))
    return p


def fig_surface(models, tree):
    """A position sampler on the placed bole, including its rotation and lean."""
    for kind,mesh,rows in models:
        if kind!='trunk':
            continue
        index=np.where(abs(rows[:,3]-tree[0])+abs(rows[:,11]-tree[2])<.0001)[0]
        if not index.size:
            continue
        transform=rows[index[0],:12].reshape(3,4)[:,:3]
        turn=np.arctan2(transform[0,2],transform[0,0])
        pts=np.array(mesh.p[:21*33]).reshape(21,33,3)
        return lambda y,a:on_bark(pts,y/transform[1,1],a-turn)@transform.T
    raise ValueError('Missing anchor tree in source valley')


def flanges(wood, details, base, surface, ground, rng):
    """Thin, fluted buttress walls merging into sinuous surface roots."""
    r=rng.uniform
    for k,(angle,length,rise,lean) in enumerate([
        (1.78,2.99,3.18,-.43),(2.35,2.39,2.32,.45),(3.13,3.16,3.87,.44),
        (4.21,2.54,2.17,-.26),(5.32,2.98,2.81,.29),(.63,2.33,1.88,-.26)]):
        direction,side=radial(angle),radial(angle+tau/4)
        t=np.linspace(0,1,47)[:,None]
        s=np.linspace(-1,1,39)[None,:]
        # Two weathered faces meet at a rounded, wandering ridge. Sweep the
        # cross section all the way under the measured ground on both sides.
        ridge=rise*(1-t)**3.15+.34*(1-t)+.095*np.sin(t*12.5+k*.64)*(1-t)
        ridge+=.087*np.sin(5*t+k)*np.sin(t*np.pi)
        h=ridge*(1.-np.abs(s)**1.54)-.29*np.abs(s)**3-.092*t**7
        # The toe roots carry on from here. Bury the thin end of the wall.
        h-=.34*np.clip((t-.76)/.24,0.,1.)**2
        h+=.062*np.sin(7*s+5*t+k)*np.sin(t*tau)*(1.-abs(s))
        breadth=(.123+.213*(1-t)**2+.12*t**2)*(.76+.18*np.sin(t*14+k))
        wave=lean*np.sin(np.pi*t)*t+.052*np.sin(t*10.+k*4.3)
        offset=wave+breadth*s*(.54+.89*abs(s)**3)
        offset+=.02*np.sin(t*18.+k+h*3.1+s*8.)+.042*np.sin(2*h+t*6+k)
        offset+=.009*np.cos(15*h+13*t+3*s+k)*s
        dist=.48+t*(length-.48)+.22*s*s*(1.-t)
        p=dist[:,:,None]*direction+offset[:,:,None]*side
        floor=ground(base[0]+p[:,:,0],base[2]+p[:,:,2])-base[1]
        p[:,:,1]=h+floor
        normals=unit(np.cross(np.gradient(p,axis=1),np.gradient(p,axis=0)))
        if np.mean(normals[:,19,1])<0: normals=-normals
        # Keep physical UV density near the sloped top and on the vertical
        # surfaces. The arc across both faces follows the growth direction.
        u=dist*.54+.049*np.sin(h*2.61+t*4.4)
        v=-h*.51+.07*t-.14*s
        uv=np.stack([u,v],2)
        c=np.empty(p.shape[:2]+(4,))
        c[:,:,:3]=np.clip((.73+.1*np.cos(8*t+7*s+k))*(.57+.45*np.clip(h*2.7,0,1)),.24,1)[:,:,None]*[1.,.99,.98]
        c[:,:,3]=np.clip(1.-abs(s)*2.6+.25*np.sin(4*t+k),0,1)
        wood.grid(p,normals,uv,c)
        # Roots emerge from the toe and divide. Embed their ends under the
        # actual triangles to avoid hovering between the large terrain cells.
        for branch in (-1,1):
            t=np.linspace(0,1,19)
            root_start=p[-13,19]
            q=root_start+(direction+side*branch*r(.37,.92))*t[:,None]*r(.82,1.6)
            q+=side*(.073*np.sin(11*t))[:,None]
            level=ground(base[0]+q[:,0],base[2]+q[:,2])-base[1]
            # Ease over the creases between terrain triangles. The first
            # part swells out of the buttress instead of ending in a cut.
            q[:,1]=gaussian_filter1d(level,1.7,mode='nearest')+.026-.23*t**2+.024*np.sin(9*t)
            q[0]-=.16*direction+.11*up
            start=len(wood.color)
            wood.tube(q,.098*(1.-t)**1.1*np.clip(.45+t*4.,0.,1.)+.008,22,.74,.09,smooth=60)
            wood.color[start:]=np.asarray(wood.color[start:])*[1.,1.,1.,.27]
        # Fused aerial roots follow the same irregular bark samples down.
        heights=np.linspace(r(5.2,7.3),.14,63)
        a=angle+.18*np.sin(.79*heights+.4*k)+.06*np.sin(2.*heights)
        vine=np.stack([surface(y,b) for y,b in zip(heights,a)])
        t=np.linspace(0,1,len(a))
        vine += np.stack([radial(b) for b in a])*(.056+.138*t**4)[:,None]
        start=len(wood.color)
        wood.tube(vine,.061+.073*t**2+.014*np.sin(14*t+k),19,r(.63,.91),.12)
        wood.color[start:]=np.asarray(wood.color[start:])*[1.,.99,.94,.19]
        for j in (-1,1):
            pos=vine+side*(.079*j+.048*np.sin(heights*3))[:,None]+direction*.033
            details.tube(pos,np.linspace(.013,.032,len(a)),7,.78,.09)


def climb(details, foliage, accents, surface, rng):
    r=rng.uniform
    # Long hanging liana anchored twice. Lateral sine waves break the even
    # curve of its own weight. Smaller strands hang free of the trunk.
    for i,(low,x,y,a,b,slack) in enumerate([
        (1.63,5.1,6.18,1.52,2.9,.89),(.77,3.91,5.32,2.06,2.25,1.21),
        (2.97,4.71,5.6,2.71,3.58,.67),(1.18,2.37,4.36,3.68,3.59,.82)]):
        t=np.linspace(0,1,75)[:,None]
        first,last=surface(x,a),surface(y,b)
        centre=first+(last-first)*t
        swing=np.sin(t*np.pi)
        centre+=swing*(slack*radial((a+b)*.5)+.124*np.sin(t*11+i)*radial(a+np.pi*.5))
        centre[:,1]+=(low-(x+y)/2)*swing[:,0]
        centre+=.037*swing*np.sin(t*20+i)*radial(b)
        thick=r(.013,.029)
        details.tube(centre,(1.+.16*np.sin(17*t[:,0]))*thick,9,.86,.09)
        # A much finer stem twines around the woody support.
        phase = t*10*np.pi
        mate=centre+thick*1.2*(np.cos(phase)*radial(a)+np.sin(phase)*radial(a+np.pi/2))*swing
        details.tube(mate,np.full(len(t),.0049),6,.71)
        for j in range(5,69,3):
            if rng.random()>.61:
                continue
            axis=radial(r(0,tau))
            blade(foliage,mate[j],axis*r(.11,.24)+up*r(-.093,.1),r(.068,.144),.026,r(-.92,.91),
                  np.array([.097,.181,.047])*r(.7,1.3),rng,.53,7)
    for i in range(10):
        # Ferns and epiphytes rooted in a shaded crevice.
        a=r(1.63,3.91)
        origin=surface(r(.87,5.81),a)
        for j in range(rng.integers(6,14)):
            v=radial(a+r(-1.09,1.09))
            length=r(.19,.57)
            blade(foliage,origin,v*length+up*r(-.22,.22),length*r(.126,.27),r(.061,.195),r(-.72,.73),
                  np.array([.107,.198,.052])*r(.63,1.36),rng,.83,11)
    # Earth tubes fork along the surface of the host tree. Not floating
    # straight cylinders between endpoints that may have different radii.
    for k in range(4):
        heights=np.linspace(-.04,r(1.08,2.72),88)
        phase=r(0,tau)
        a=2.66+(-1)**k*.024*k+.034*np.sin(8*heights+phase)+.029*np.sin(3*heights+k)
        a+=.006*np.sin(33*heights+phase)+(.37 if k>1 else 0.)*np.maximum(heights-.64,0.)
        points=np.stack([surface(h,b) for h,b in zip(heights,a)])
        radii=(.012+.013*rng.random(len(a)))*np.linspace(1.,.66,len(a))
        start=len(accents.p)
        accents.tube(points,radii,7,.89,.17)
        accents.color[start:]=np.asarray(accents.color[start:])*[.185,.128,.088,.013]
    # Shelf fungi with pale rims and ochre rings on a damp scar.
    for j in range(16):
        a=r(1.84,2.17) if j<10 else r(3.26,3.44)
        at=surface(r(.42,1.57) if j<10 else r(1.68,2.37),a)-.014*radial(a)
        size=r(.049,.153)
        t=np.linspace(-1.43,1.43,39)[None,:]
        s=np.array([.036,.24,.55,.73,.85,.95,1.,.98,.74,.39,.06])[:,None]
        distance=size*s*(1.+.078*np.sin(6*t)+.053*np.cos(9*t+j)+.021*np.sin(29*t+3.*j))
        p=at+distance[:,:,None]*(np.cos(t)[:,:,None]*radial(a)+np.sin(t)[:,:,None]*radial(a+tau/4))
        p[:,:,1]+=size*(np.array([.17,.19,.17,.15,.126,.096,.064,-.012,-.05,-.09,-.11])[:,None]+.051*np.sin(7*t+j)*s)
        normals=unit(np.cross(np.gradient(p,axis=1),np.gradient(p,axis=0)))
        if normals[1,19,1]<0: normals=-normals
        col=np.array([[.092,.05,.031],[.23,.102,.042],[.13,.064,.032],[.29,.14,.061],
                      [.18,.086,.041],[.43,.26,.14],[.59,.481,.288],[.42,.29,.166],
                      [.29,.196,.115],[.159,.102,.061],[.077,.045,.03]])
        uv=np.stack(np.broadcast_arrays((t+1.43)/2.86,np.linspace(0,1,len(s))[:,None]),2)
        accents.grid(p,normals,uv,np.c_[col*r(.61,1.15),np.full(len(s),.29)][:,None,:])


def bark_garden(details, foliage, surface, rng):
    """Stagger short growth along moist furrows, with creeping, rooted
    stems and a few gaps. Avoid even spacing around the whole trunk."""
    r=rng.uniform
    for i in range(7):
        a=r(1.82,3.63)
        lower=r(.17,1.46)
        height=r(.56,2.16)
        t=np.linspace(0.,1.,58)
        angles=a+.215*np.sin(t*5.36+i*2.8)+r(-.54,.54)*t
        path=np.stack([surface(y,b)+radial(b)*.007 for y,b in zip(lower+height*t,angles)])
        details.tube(path,.0037+.0036*(1.-t),6,.52,.08)
        for j in range(2,56,3):
            if r(0,1)<.23:continue
            angle=angles[j]
            normal=radial(angle)
            tangent=radial(angle+np.pi*.5)
            side=(-1)**j
            scale=r(.038,.144)*(1.-.21*t[j])
            start=path[j]
            petiole=start+scale*(normal*.23+tangent*side*.14+up*.21)
            details.tube([start,petiole], [.0023,.0016],5,.65)
            direction=scale*(normal*r(.2,.51)+side*tangent*r(.53,.84)-up*r(.47,1.02))
            green=np.array([.055,.128,.027])*r(.72,1.41)
            blade(foliage,petiole,direction,scale*r(.53,.78),.008,side*r(.62,.93),green,rng,.29,8)
    # Distinct tilting, comb-like epiphytic fronds on the lit side. A pair
    # of pinnae shares each real rachis node. Keep tips and stems connected.
    for a,h in [(2.33,1.71),(2.85,2.49),(2.19,.85),(3.12,1.06),(2.59,3.53),(3.4,2.28)]:
        origin=surface(h,a)-radial(a)*.01
        for j in range(5):
            angle=a+r(-1.24,1.24)
            out=radial(angle)
            side=radial(angle+np.pi*.5)
            length=r(.157,.47)
            t=np.linspace(0.,1.,16)[:,None]
            tilt=r(.24,1.41)
            spine=origin+length*(t*out+(tilt*t-.98*t*t)*up+side*.12*np.sin(3.*t))
            details.tube(spine,np.linspace(.0028,.0008,len(t)),5,.52)
            for k in range(3,15):
                for sign in (-1,1):
                    size=length*(.034+.131*np.sin(np.pi*k/15.)) * r(.85,1.1)
                    vector=size*(side*sign+.32*out+up*(.54-k/16.))
                    blade(foliage,spine[k],vector,size*r(.21,.33),.004,sign*.37,
                          np.array([.085,.164,.024])*r(.71,1.34),rng,.24,5)


def saplings(grove, rng, ground, spawn):
    """Scanned young trees around the study. Three stand back as a screen,
    the rest are seedlings that have found a little light."""
    r=rng.uniform
    # Asset, variant, metres ahead of the entry, metres to the left, height.
    for asset,variant,d,side,h in [
        ('pachira_aquatica_01',3,3.35,.62,1.95),('pachira_aquatica_01',2,6.72,2.42,2.25),
        ('pachira_aquatica_01',0,4.3,4.95,1.35),('pachira_aquatica_01',3,4.86,-2.35,2.55),
        ('pachira_aquatica_01',2,7.6,4.9,1.55),('pachira_aquatica_01',3,8.45,-3.3,2.05),
        ('pachira_aquatica_01',2,9.6,-5.2,1.75),('pachira_aquatica_01',0,1.6,-3.6,1.2),
        ('tree_small_02',0,11.2,-4.7,4.6),('tree_small_02',0,9.4,6.3,3.7),('island_tree_01',0,5.6,-7.4,5.4),
        ('jacaranda_tree',0,13.4,2.2,5.6),('tree_small_02',0,14.2,-8.4,6.8),('island_tree_01',0,12.6,8.3,6.2),
        ('jacaranda_tree',0,-6.4,5.8,4.9),('tree_small_02',0,-4.2,-6.6,4.2)]:
        x,z=spawn[0]-side,spawn[2]+d
        y=float(ground(x,z))
        yaw=r(0,tau)
        if asset=='pachira_aquatica_01':
            scale=h/grove.height[asset][variant]
            grove.plant(asset,variant,x,y-.02*scale,z,yaw,scale,r(0,.09),r(0,tau))
        else:
            scale=h/grove.height[asset]
            sink={'island_tree_01':.13}.get(asset,.03)
            grove.tree(asset,x,y-sink*scale,z,yaw,scale,r(0,.06),r(0,tau))


def undergrowth(grove, rng, ground, spawn):
    """Drifts of one kind of plant, tall in the middle and fading into the
    leaf litter. The floor between them stays open."""
    r=rng.uniform
    kinds=['calathea_orbifolia_01','anthurium_botany_01','shrub_01','anthurium_botany_01','calathea_orbifolia_01',
           'shrub_01','anthurium_botany_01','calathea_orbifolia_01','anthurium_botany_01','calathea_orbifolia_01',
           'anthurium_botany_01','shrub_01']
    for asset,(d0,side0,spread,tall) in zip(kinds,[
        (-3.7,-2.1,.92,.46),(-3.3,2.3,.86,.42),(.8,-2.8,1.15,.71),(3.7,-1.5,.88,.62),
        (5.7,-2.9,1.32,.66),(7.7,1.9,.79,.49),(9.8,2.5,1.28,.82),(10.6,-1.1,1.17,.62),
        (8.5,6.7,1.37,.78),(2.9,7.1,1.22,.56),(-.8,5.4,1.06,.55),(4.5,-6.4,1.41,.93)]):
        heights=np.array(grove.height[asset])
        taken=[]
        for _ in range(int(24*spread)):
            offset=rng.normal(0,.50*spread,2)
            far=np.hypot(*offset)/spread
            d,side=d0+offset[0],side0+offset[1]
            h=max(.11,tall*np.exp(-1.2*far*far)*r(.72,1.08))
            # The young ones look unlike a small copy of the old ones.
            variant=int(np.argmin(abs(np.log(h/heights)-.45)+r(0,.35,len(heights))))
            scale=h/heights[variant]
            reach=.62*h if asset=='shrub_01' else .78*h
            if d>-.5 and abs(side-track(d))<width(d)+.10+.45*reach:continue
            if np.hypot(side-4.35,d-5.87)<1.15:continue
            if any(np.hypot(d-a,side-b)<.62*(reach+c) for a,b,c in taken):continue
            taken.append((d,side,reach))
            x,z=spawn[0]-side,spawn[2]+d
            y=float(ground(x,z))
            if y-spawn[1]<-.42:continue
            towards=np.arctan2(-offset[1],offset[0])
            grove.plant(asset,variant,x,y-.018*scale,z,r(0,tau),scale,.05+.20*far,towards)


def drifts(models, spawn, wood, ground, rng):
    """Places where solid things meet the soil. Leaves collect there and
    cover the seam. Local X and Z, from the actual vertices."""
    found=[]
    solid=('trunk','root','root_cluster_01','dead_tree_trunk_02','tree_stump_01','rock_face_02','rock_moss_set_01','log')
    parts=[(m.p,rows) for kind,m,rows in models if kind in solid]+[(wood.p,None)]
    for points,rows in parts:
        points=np.asarray(points)
        if rows is None: placed=[points+spawn]
        else:
            size=np.linalg.norm(points[:,[0,2]],axis=1).max()
            away=np.abs(rows[:,[3,11]]-spawn[[0,2]]).max(1)
            near=rows[away<11.+min(6.,size*np.hypot(rows[:,0],rows[:,8]).max())]
            placed=[points@row[:12].reshape(3,4)[:,:3].T+row[[3,7,11]] for row in near]
        for p in placed:
            inside=np.all((p[:,[0,2]]>origin+.7)&(p[:,[0,2]]<origin+extent-.7),axis=1)
            p=p[inside]
            if not len(p):continue
            p=p[abs(p[:,1]-ground(p[:,0],p[:,2]))<.055]
            if not len(p):continue
            cells=np.unique(np.floor(p[:,[0,2]]/.21),axis=0)
            n=min(130,int(1+1.5*len(cells)))
            pick=p[rng.integers(len(p),size=n)][:,[0,2]]+rng.normal(0,.052,(n,2))
            found.append(pick-spawn[[0,2]])
    return np.vstack(found)


def fruit(m, centre, size, rng, height):
    # Pear-shaped receptacle, darker ostiole and narrowing neck, irregular
    # pigmentation as fallen figs ripen. Dimensions are in metres.
    a=rng.uniform(0,tau)
    side=radial(a)
    axis=unit(up*rng.uniform(-.52,.84)+side)
    along=radial(a+np.pi/2)
    third=np.cross(axis,along)
    u=np.linspace(0,tau,57)[None,:]
    t=np.array([-.86,-.97,-1.,-.98,-.94,-.79,-.56,-.36,-.14,.07,.21,.41,.56,.73,.86,1.,1.07,1.22,1.27])[:,None]
    radius=np.array([.009,.073,.107,.21,.346,.628,.854,.933,1.,1.,.968,.90,.817,.67,.54,.363,.28,.152,.023])[:,None]
    q=radius*(1.+.031*np.cos(5*u)+.023*np.sin(3*u+t)+.016*np.sin(11*u+2.4*t))
    p=centre+size*(t[:,:,None]*axis+q[:,:,None]*(np.cos(u)[:,:,None]*along+np.sin(u)[:,:,None]*third))
    # Sink the lowest point slightly into the measured soil at this
    # orientation. A radius offset alone floats oblique and shrivelled fruit.
    p[:,:,1]-=np.min(p[:,:,1]-height(p[:,:,0],p[:,:,2]))+size*.093
    normals=unit(np.cross(np.gradient(p,axis=1),np.gradient(p,axis=0)))
    normals[:,0]=normals[:,-1]=unit(normals[:,0]+normals[:,-1])
    uv=np.stack(np.broadcast_arrays(u/tau,t*.402+.441),2)
    col=np.array([[.21,.031,.009],[.275,.065,.014],[.122,.007,.021],[.139,.079,.016],[.21,.098,.019],
                  [.070,.012,.019],[.129,.153,.028]])[rng.integers(7)]
    value=np.clip(.53+.52*normals[:,:,1],.11,1.)
    c=col*value[:,:,None]*(1.+rng.normal(0,.068,p.shape))
    c[:3]*=.115
    c[3]*=1.4
    c[-3:]=[.068,.043,.012]
    c[:,0]=c[:,-1]=.5*(c[:,0]+c[:,-1])
    m.grid(p,normals,uv,np.dstack([np.clip(c,0,1),np.full(p.shape[:2],.9)]))
    gap=p[:,:,1]-height(p[:,:,0],p[:,:,2])
    # Average the underside, so a seam or an unusually long stem cannot
    # move the centre of the impression to the wrong side of the fruit.
    sole=p[gap<size*.10].mean(axis=0)
    return (sole[0],sole[2],size)


def impressions(out,base,litter,points,sticks,height):
    """Near-field occlusion measured in the study, independent of plant
    tint and of the heightfield resolution. Red also reaches the upper,
    visible leaf surface. Green is for debris shading the ground only.
    """
    n=2048
    scale=n/contact_span
    offset=base[[0,2]]-contact_corner
    rgb=np.zeros((n,n,3),np.float32)
    debris=np.zeros((n,n),np.uint8)
    points=np.asarray(points)
    shadow=rgb[:,:,2]
    for x,z,size in points:
        u,v=([x,z]+offset)*scale-.5
        r=scale*size
        i,j=round(u),round(v)
        b=int(np.ceil(4.3*r))
        assert b<=min(i,j) and max(i,j)<n-b
        yy,xx=np.mgrid[j-b:j+b+1,i-b:i+b+1]
        d2=((xx-u)**2+(yy-v)**2)/r**2
        # Tight core and a broad penumbra from light under the canopy.
        alpha=.91*np.exp(-1.17*d2)+.29*np.exp(-.30*d2)
        area=shadow[j-b:j+b+1,i-b:i+b+1]
        area+=np.minimum(.965,alpha)*(1.-area)
    def screen(p):
        return np.rint((p[..., [0,2]]+offset)*scale-.5).astype(np.int32)
    for path,radii in sticks:
        xy=screen(path)
        for a,b,r in zip(xy,xy[1:],radii):
            cv2.line(debris,a,b,213,max(1,round(r*scale*1.92)))
    blades=np.asarray(litter.p).reshape(-1,fall_rows,fall_cols,3)
    distances,idx=cKDTree(points[:,:2]).query(blades[:,:,:,[0,2]].reshape(-1,2))
    influence=(distances/points[idx,2]).reshape(blades.shape[:3])
    # Dry leaves flatten below a fig. Avoid pinching the fold into a
    # sharp crease where the fruit and the leaf occupy the same space.
    h=height(blades[:,:,:,0],blades[:,:,:,2])
    lift=blades[:,:,:,1]-h
    amt=np.clip((influence-.62)/1.26,0.,1.)
    lift=.00044+(lift-.00044)*(amt*amt*(3.-2.*amt))
    blades[:,:,:,1]=h+lift
    litter.p=list(blades.reshape(-1,3))
    normals=unit(np.cross(np.gradient(blades,axis=2),np.gradient(blades,axis=1)))
    litter.n=list(normals.reshape(-1,3))
    for p,gap in zip(screen(blades),lift):
        if np.any(p.max(axis=(0,1))<0) or np.any(p.min(axis=(0,1))>=n):continue
        outline=np.vstack([p[:,0],p[::-1,-1]])
        cv2.fillPoly(debris,[outline],int(240*np.exp(-gap.mean()*28.)))
    body=debris.astype('f')/255.
    rgb[:,:,1]=.53*cv2.GaussianBlur(body,(0,0),1.17)+.41*cv2.GaussianBlur(body,(0,0),4.8)
    grain=np.random.default_rng(628).normal(size=(n,n)).astype('f')
    rgb[:,:,0]=np.clip(.5+.112*grain+.46*cv2.GaussianBlur(grain,(0,0),1.42),0.,1.)
    edge=np.clip(np.minimum(np.arange(n),np.arange(n)[::-1])/48,0.,1.)
    rgb*=np.outer(edge,edge)[:,:,None]
    if not cv2.imwrite(str(out/'Underfoot.png'),np.rint(255*rgb).astype(np.uint8)):
        raise IOError('Missing contact masks')
    print('Kibale detail:',len(points),'fruit impressions and',len(blades),'leaf contacts')


def floor_detail(litter, wood, forms, base, ground, rng, out, edges):
    r=rng.uniform
    # Taper the fan of a fallen leaf into a fine petiole and press the low
    # points onto the actual terrain triangle. Some windrows overlap.
    def height(x,z):
        return ground(base[0]+x,base[2]+z)-base[1]
    tones=np.array([[.216,.104,.046],[.38,.21,.066],[.12,.061,.03],[.302,.16,.043],
                    [.141,.114,.055],[.081,.056,.037],[.19,.129,.083],[.103,.082,.055]])
    mean=tones.mean(axis=0)
    for i in range(5200+len(edges)):
        d=r(.19,10.76)
        side=track(d)+(-1)**i*(width(d)+r(-.26,.9)+.21*np.sin(d*2.7))
        if i>=1430:
            # A closed carpet over the patch. Fewer leaves survive on the
            # trodden line, where they break up and work into the mud.
            d,side=r(-5.4,12.6),r(-7.6,9.4)
            if abs(side-track(d))<width(d)*.8 and rng.random()<.55:continue
        if i>=5200: d,side=edges[i-5200,1],-edges[i-5200,0]
        elif i%3==0:
            d=r(.44,9.71)
            side=r(-3.4,6.48)
        if i%5==0 and i<1430:
            d=rng.normal(4.38,.94)
            side=rng.normal(3.19,1.04)
        if i<5200 and np.hypot(side-4.35,d-5.87)<.96:continue
        q=np.array([-side,height(-side,d),d])
        axis=radial(r(0,tau))
        # Many small leaves, few large ones, as under a real fig.
        size=float(np.clip(np.exp(rng.normal(np.log(.078),.44)),.032,.21))
        colour=tones[rng.integers(len(tones))]*r(.55,.86)
        if i>=1430:
            # The carpet is one mass of similar, half-rotted leaves. Only a
            # few recent ones on top are large or bright.
            size=float(np.clip(np.exp(rng.normal(np.log(.062),.36)),.028,.13))
            colour=(.68*mean+.32*colour)*r(.42,.78)
        n=len(litter.p)
        p=blade(litter,q,axis*size,size*r(.32,.61),r(-.009,.012),r(-.34,.34),colour,rng,0.,11,True)
        terrain=height(p[:,:,0],p[:,:,2])
        p[:,:,1]+=np.max(terrain-p[:,:,1]) + r(.0006,.0031)
        litter.p[n:]=p.reshape(-1,3)
        if i%5==0:
            a=p[0,fall_cols//2]
            wood.tube([a,a-axis*.044+up*.006,a-axis*.059-up*.014],[.0019,.0014,.0009],4,.93)
    # Finer debris around the edge. Branches have a taper and one broken fork.
    sticks=[]
    for i in range(310):
        d=r(.49,10.7)
        side=track(d)+(-1)**i*(width(d)+r(-.24,1.94))
        if i>=77: d,side=r(-5.2,12.4),r(-7.3,9.2)
        t=np.linspace(0,1,10)
        axis=radial(r(0,tau))
        q=np.array([-side,0,d])+t[:,None]*axis*r(.18,.91)
        q+=np.sin(t*6.6)[:,None]*radial(i)*.028
        # Mostly twigs. A stick as thick as a thumb is rare, and all of them
        # are crooked and broken, not turned on a lathe.
        radius=(r(.0022,.0062) if i%11 else r(.007,.012))*(1.12-t)*(1+.16*np.sin(t*23+i))
        q+=rng.normal(0,.0065,q.shape)*np.sin(np.pi*t)[:,None]
        q[:,1]=height(q[:,0],q[:,2])+radius*.42+.013*np.sin(t*7+i)
        wood.tube(q,radius,7,r(.57,.97),.14)
        sticks.append((q,radius))
        wood.tube([q[3],q[4]+radial(i)*.049+up*.016,q[5]+radial(i)*.115+up*.029],
                  radius[[4,6,9]],6,.63)
    occupied,points=[],[]
    for d,side,n in [(3.39,2.53,14),(4.39,3.16,12),(3.71,2.93,7),(4.93,2.79,8),(3.14,3.48,4),
                     (5.84,2.11,5),(4.15,4.87,13),(6.13,3.18,9),(3.37,1.75,4)]:
        for _ in range(n):
            x,z=rng.normal([-side,d],.135 if d==3.39 else .236)
            radius=r(.014,.030)
            if any(np.hypot(xx-x,zz-z)<size+radius for xx,zz,size in occupied):continue
            occupied.append((x,z,radius))
            points.append(fruit(forms,np.array([x,height(x,z),z]),radius,rng,height))
    impressions(out,base,litter,points,sticks,height)


def populate(Model, add, grove, models, seed, spawn, trees, floor_at, out):
    """Build a single study beside tree 1616. Append meshes after every old
    prototype so that their instancing seeds and asset names remain stable.
    """
    assert np.allclose(spawn[[0,2]],entry,atol=.001), "Spawn moved"
    base=trees[fig,:3].astype(float)
    assert np.linalg.norm(base-spawn-[-4.35,.47,5.87])<.032, 'Check the starting bank'
    trail_map(out, spawn, np.random.default_rng(seed+308))
    venation(out)
    peel(out)
    removed=open_trail(models, spawn)
    scatter=[(asset+'_'+part,None,np.vstack(rows)) for (asset,part,_),rows in grove.rows.items()]
    removed+=open_trail(scatter, spawn)
    for key,(_,_,rows) in zip(list(grove.rows),scatter): grove.rows[key]=[rows]
    wood,cord,canopy,litter,forms,shoots=[Model() for _ in range(6)]
    bark=fig_surface(models,base)
    # This tree gets its own buttresses below. The roots of its prototype
    # would run straight through them.
    for i,(kind,mesh,rows) in enumerate(models):
        if kind=='root': models[i]=(kind,mesh,rows[np.hypot(rows[:,3]-base[0],rows[:,11]-base[2])>.01])
    flanges(wood,cord,base,bark,floor_at,np.random.default_rng(seed+149))
    climb(cord,canopy,forms,bark,np.random.default_rng(seed+318))
    bark_garden(cord,canopy,bark,np.random.default_rng(seed+709))
    # Put attachments and the forest floor in a common local frame.
    for mesh in (wood,cord,canopy,forms):
        mesh.p=list(np.asarray(mesh.p)+base-spawn)
    saplings(grove,np.random.default_rng(seed+475),floor_at,spawn)
    undergrowth(grove,np.random.default_rng(seed+961),floor_at,spawn)
    floor_detail(litter,shoots,forms,spawn,floor_at,np.random.default_rng(seed+207),out,
                 drifts(models,spawn,wood,floor_at,np.random.default_rng(seed+1187)))
    for kind,m in [('figwood',wood),('figcord',cord),('figleaf',canopy),('figfall',litter),
                   ('figform',forms),('figtwig',shoots)]:
        pts=np.array(m.p)+spawn
        assert np.all((pts[:,[0,2]]>=origin) & (pts[:,[0,2]]<=origin+extent)),kind
        add(kind,m,*[np.array([c]) for c in spawn],0.,1.,1.,1.)
    print('Kibale study:',removed,'understory instances cleared and',
          sum(len(m.f) for m in (wood,cord,canopy,litter,forms,shoots)),'new source triangles')
