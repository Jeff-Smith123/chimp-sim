"""Offline branching, canopy and root geometry for the River Valley importer.
Axes in metres, Y up. Keep the climbable bole tied to the game's trunk radius.
"""
import cv2
import numpy as np
from scipy.ndimage import distance_transform_edt

up=np.array([0.,1.,0.])
tau=2*np.pi

def radial(a):
    return np.array([np.sin(a),0.,np.cos(a)])

def normalize(v):
    return v/np.maximum(1e-8,np.linalg.norm(v,axis=-1,keepdims=True))

def buttress(m,angle,r,height,length,rnd,colour):
    # A thin fluted wall extending from the bole, with a rounded ridge and
    # asymmetric sinuous foot. The buried skirt covers sloping ground.
    t=np.array([0.,.09,.24,.42,.63,.82,1.])[:,None]
    v=radial(angle)
    side=radial(angle+1.571)
    arch=(1.-t)**rnd.uniform(1.9,3.9)
    h=height*arch+r*.32*(1-t)-t**5*1.04
    offset=(t*.37*np.sin(4.6*t+rnd.uniform(0,5))+t*t*rnd.uniform(-.51,.51))*r
    centre=v*(r*.73+t*length)+side*offset
    slope=normalize(np.gradient(centre,axis=0))
    cross=np.cross(up,slope)
    u=np.array([-1,-.71,-.49,-.29,0,.29,.49,.71,1])
    f=np.array([0,.41,.76,.955,1.,.955,.76,.41,0.])
    w=r*(.17+.29*arch)*(1.-.87*t)
    pts=centre[:,None,:]+(w*u)[:,:,None]*cross[:,None,:]+up*((h+.85)*f-.85)[:,:,None]
    n=normalize(np.cross(np.gradient(pts,axis=0),np.gradient(pts,axis=1)))
    if n[2,4,1]<0:n=-n
    tex=np.stack([np.broadcast_to(t*length/1.5,n.shape[:2]),-pts[:,:,1]/1.5+.13*u],2)
    shade=np.clip(.75+pts[:,:,1]*.37,.38,1.)*colour
    m.grid(pts,n,tex,shade[:,:,None]*[1,1,1,1])

def runner(m,path,top,wide,colour,phase):
    """A root lying on the soil: a low, uneven back whose flanks go under.
    `path` is its line on the ground, `top` the height of its back."""
    ahead=normalize(np.gradient(path,axis=0))
    across=normalize(np.cross(up,ahead))
    t=np.linspace(0,1,len(path))[:,None]
    u=np.linspace(-1,1,15)[None,:]
    # A broad back, never round or folded: two or three strands show as low
    # swellings a few centimetres high, whatever the height of the root.
    top,wide=top[:,None],wide[:,None]
    strands=.62*np.cos(u*5.6+2.3*t+phase)+.38*np.cos(u*9.7+phase*2.-4.*t)
    back=np.maximum(top,0)*(1.-u*u)**1.25+np.minimum(top,0)
    y=back+.085*wide*strands*(1.-u**4)-(.16+.5*wide)*abs(u)**5
    spread=wide*(u+.09*np.sin(5*t+phase+u*1.6))
    pts=path[:,None,:]+spread[:,:,None]*across[:,None,:]+up*y[:,:,None]
    n=normalize(np.cross(np.gradient(pts,axis=0),np.gradient(pts,axis=1)))
    if n[1,7,1]<0:n=-n
    along=np.r_[0,np.cumsum(np.linalg.norm(np.diff(path,axis=0),axis=1))][:,None]
    # Measured over the back, so that the bark keeps its size on the flanks.
    over=np.hypot(np.diff(spread,axis=1),np.diff(y,axis=1)).cumsum(1)
    over=np.hstack([np.zeros((len(path),1)),over])
    tex=np.stack([(over-over[:,7:8])/1.5+.41*phase,np.broadcast_to(along/1.5,spread.shape)],2)
    # Damp soil has stained the flanks. The back is worn paler.
    shade=np.clip(.45+.47*(1.-u*u)+.10*strands,.33,1.)*colour
    m.grid(pts,n,tex,shade[:,:,None]*[1,.99,.97,1])

def surface_roots(m,angles,lengths,base,colour,rng):
    """Roots of a tree without buttresses. Each flares out of the bole, winds
    over the soil, forks and sinks. A root meets the bole as a fold in it."""
    r=rng.uniform
    for angle,length in zip(angles,lengths):
        phase=r(0,tau)
        t=np.linspace(0,1,21)
        length=length*r(.95,1.5)
        v,s=radial(angle),radial(angle+tau/4)
        sway=base*(r(-1.,1.)*t**1.6+.30*t*np.sin(6.5*t+phase))
        path=v*(base*.60+t*length)[:,None]+s*sway[:,None]
        # Low and wide at the bole. A tall narrow flare reads as a sheet of
        # card, and belongs to the trees with buttresses.
        flare=(1-t)**2.6
        top=base*(r(.42,.78)*flare+.19*(1-t)**.6+.04*np.sin(11*t+phase)*t*(1-t)*4)-.72*t**5
        wide=base*(.38*flare+.17*(1-t)**.8+.05)
        runner(m,path,top,wide,colour,phase)
        for j in range(int(rng.integers(1,3))):
            k=int(rng.integers(5,12))
            turn=(-1)**j*r(.45,.95)
            w=v*np.cos(turn)+s*np.sin(turn)
            q=np.linspace(0,1,15)
            reach=length*r(.35,.7)
            # Leaves along its parent, from inside it.
            arm=path[k-1]+(v*(1-q)[:,None]**2*.5+w)*(q*reach)[:,None]+s*(base*.12*np.sin(7*q+phase)*q)[:,None]
            low=(top[k-1]*.86)*(1-q)**1.3+base*.10*(1-q)**.5*np.minimum(1,q*5)-.60*q**4
            runner(m,arm,low,wide[k-1]*(.12+.68*(1-q)),colour,phase+1.7*j+1.)

# Thickness of a trunk along its twenty clear metres and into the crown.
girth=([-1,0,1,2.5,6,11,16,19,21.5,23.65,25.84],
       [1.4,1.19,1.07,1.,.989,.98,.965,.938,.72,.42,.06])

def bole(mesh,h,base,centre,colour,idx,small):
    """Vary girth, twist the fluting and break the straight silhouette.
    Keep ridges shallow where a climbing chimp rests against the trunk.
    """
    count=14 if small else 32
    y=np.array([-.95,0,.21,.46,.82,1.4,2.2,3.1,4.55,6.6,8.2,10.,12.7,15.,17.3,19.2,20.65,21.7,22.8,23.9,25.84])
    f=np.interp(y,*girth)
    a=np.linspace(0,tau,count+1)[None,:]
    t=y[:,None]
    phase=a+.037*t+.076*np.sin(.76*t+idx)
    ribs=np.cos(phase*(4+idx%3)+idx)+.47*np.sin(phase*10+t*.15)+.24*np.sin(a*14)
    radius=base*(f[:,None]+(.036+.057*np.exp(-np.maximum(t,0)*1.28))*ribs+
                 .026*np.sin(3*a+.59*t+idx)+.014*np.sin(11*a+1.7*t))
    # Several broad swellings, almost hidden beneath the smaller branches.
    for k in range(5):
        height=(idx*2.81+k*7.38)%17+1.66
        bulge=np.exp(-((t-height)/1.16)**2-12*(1.-np.cos(a-k*2.18-idx)))
        radius+=base*.135*bulge
    radius=np.maximum(radius,base*.056)
    axis=np.array([centre(v*h/20.) for v in y])[:,None,:]
    pts=axis+np.stack([np.sin(a)*radius,np.zeros_like(radius),np.cos(a)*radius],2)
    across=np.gradient(pts,axis=1)
    across[:,0]=across[:,-1]=(pts[:,1]-pts[:,-2])*.5
    normals=normalize(np.cross(across,np.gradient(pts,axis=0)))
    # The scans cover 1.5 to 1.8 metres of real bark.
    u,v=np.broadcast_arrays(a/tau*(1 if small else 3)+idx*.271, -t*h/20.*(.72 if small else .64)+idx*.137)
    uv=np.stack([u+.027*np.sin(3*phase)+.019*np.sin(t*1.15+2*a),v+.033*ribs],2)
    shade=colour*np.clip(.81+t*.34,.29,1.)*(.915+.072*ribs+.041*np.sin(t*1.59+idx))
    mesh.grid(pts,normals,uv,shade[:,:,None]*[1.,.98,1.,1.])
    return pts


def on_bark(rings,height,angle):
    """Intersect a radial line with the two triangles of a bark cell."""
    levels=rings[:,0,1]
    row=np.searchsorted(levels,height)-1
    f=(height-levels[row])/(levels[row+1]-levels[row])
    count=rings.shape[1]-1
    col=int((angle%tau)*count/tau)
    a,b=rings[row,col:col+2]
    c,d=rings[row+1,col:col+2]
    # Opposite columns have unequal radii. Obtain the centre from the
    # cardinal samples whose transverse offsets are exactly zero.
    center=(1.-f)*rings[row]+f*rings[row+1]
    origin=np.array([center[0,0],height,center[count//4,2]])
    vertices=[a+(c-a)*f,b+(c-b)*f,b+(d-b)*f]
    normal=radial(angle+np.pi/2.)
    for left,right in zip(vertices,vertices[1:]):
        u,v=(left-origin)@normal,(right-origin)@normal
        if abs(u)<1.e-10: return left
        if abs(v)<1.e-10: return right
        if u*v<0.: return left+(right-left)*(u/(u-v))
    raise ValueError('Missing trunk surface under climbing vine')

def galleries(m,plants,centre,idx,radius):
    # Healed knots where the tree dropped a limb, and tufts of fern.
    rnd=np.random.default_rng(476+idx)
    r=rnd.uniform
    for j in range(5+idx%3):
        angle=r(0,tau)
        v=radial(angle)
        y=r(3.,16.8)
        joint=centre(y)+v*radius*.62
        if j%2==0:
            girth=radius*r(.17,.31)
            m.tube([joint,joint+v*radius*.33,joint+v*(radius*.36+girth*.55),joint+v*(radius*.36+girth*.62)],
                   girth*np.array([1.7,1.08,.62,.05]),14,.70,.05)
            continue
        p=joint+v*radius*.36
        for i in range(16):
            t=i/16
            dr=radial(angle+r(-1.5,1.5))*r(.32,.93)*(1-.56*t)
            plants.frond(p,dr+up*(t-.5),r(.14,.27),.29,i%4,4,r(.52,1.),r(-.74,.74))

def lower_forks(wood,brush,centre,idx,base,seed):
    """Low asymmetrical forks and lianas break up the long gaps between
    climbable boles. Keep the load-bearing core and its radius unchanged.
    """
    rng=np.random.default_rng(seed+26130+idx)
    r=rng.uniform
    # Different species carry their first fork at quite different heights.
    # A few straight emergents keep long sightlines beneath the big crowns.
    starts=((6.5,), (4.3,9.2), (9.7,), (), (6.1,10.8),
            (6.2,), (4.8,8.8), (6.9,), (), (5.6,8.2))
    forks=[]
    for j,y in enumerate(starts[idx]):
        angle=(idx*1.82+j*2.42+r(-.36,.36))%tau
        v,s=radial(angle),radial(angle+np.pi/2)
        start=centre(y)+v*base*.41
        length=r(2.73,4.56)
        rise=r(1.3,3.95)
        curl=r(-1.1,1.1)
        t=np.linspace(0,1,10)[:,None]
        path=start+v*length*(t**1.17)+s*(curl*t+.23*np.sin(t*7))
        path+=up*(rise*t+.47*np.sin(t*5.4)+.08*np.sin(t*14))
        radius=base*r(.31,.49)
        wood.tube(path,radius*(.08+.97*(1-t[:,0])**1.3),9,.79,.15)
        # The scanned foliage at the end takes over from the bare fork.
        ahead=normalize(path[-1]-path[-3])
        forks.append((path[-2],ahead,radius))
        if (idx+j)%3==0:
            continue
        # Cable between the inner fork and a second point on the bole.
        # Vary sag and length. A trailing shoot still attaches to the cable.
        t=np.linspace(0,1,21)[:,None]
        p=path[7]
        q=centre(y+2.8)+v*base*.83
        sag=min(y*.82,r(2.35,5.85))
        curve=p*(1-t)+q*t-up*(4*t*(1-t)*sag)+s*.23*np.sin(t*7.)
        wood.tube(curve,np.linspace(.039,.021,len(t)),6,.57,.08,smooth=36)
        for n in (3,5,7,9):
            a=curve[n]
            reach=r(.61,1.88)
            drop=a-up*t*reach+s*.083*np.sin(t*9.)+v*.055*np.sin(t*14.)
            wood.tube(drop[::4],np.linspace(.017,.003,6),4,.62,smooth=18)
            for i in range(1,20,2):
                arm=(radial(angle+(-1)**(i//2)*1.2+i*1.64)*r(.11,.25)-up*r(.11,.28))*(1-i*.027)
                brush.frond(drop[i],arm,r(.09,.18),.042,6+i%3,2,r(.75,1.19),r(-.68,.68))
    return forks


def fig_roots(detail,brush,centre,idx,base,seed):
    """Interlaced aerial roots in a sector of selected older trees.
    Draw a fluted rib along the trunk, branch out, then dive underground.
    """
    rng=np.random.default_rng(seed+81873+idx)
    r=rng.uniform
    if idx in (0,3,7,8):
        return
    # The opening climb uses the south face of tree 1617. Leave the
    # approach open, with the thicker roots on the opposite side.
    bearing=np.pi if idx==5 else r(0,tau)
    count=3 if idx in (2,5) else 6
    for j in range(count):
        angle=bearing+r(-.77,.77)
        drift=r(-.54,1.12)
        length=r(1.12,2.37)
        h=r(4.1,11.3)
        phase=r(0,tau)
        t=np.linspace(0,1,29)
        y=(1-t)**1.52*h-.72*t**14
        theta=angle+drift*(1-t)+.16*np.sin(t*9.+phase)+t**4*r(-.48,.48)
        radius=r(.056,.136)*(.68+.45*t+.12*np.sin(t*15+phase))
        reach=base*(.84+.196*np.sin(np.minimum(t*9,1.57)))+length*t**8
        reach+=.073*np.sin(t*18+phase)+.22*np.exp(-((t-.59)/.13)**2)
        path=np.array([centre(z)+radial(a)*w for z,a,w in zip(y,theta,reach)])
        detail.tube(path,radius,12,r(.69,1.),.09,smooth=96)
        if j%2:
            start=path[17]
            end=path[22]+radial(angle+1.26)*.65
            curve=.5*(start+end)+radial(angle)*.21
            # Leave the older root along its own direction, from inside it.
            detail.tube([path[13],start,curve,end,end-up*1.62],[.012,.050,.056,.045,.008],12,.73,.06,smooth=26)
        for n in range(7,25,3):
            for k in range(3):
                direction=radial(theta[n]+(-1)**(n+k)*r(.31,1.34))
                arm=direction*r(.08,.17)+up*r(-.13,.10)
                brush.frond(path[n]+up*r(-.09,.09),arm,r(.045,.085),.026,6+(n+k)%3,3,r(.6,1.),r(-.64,.64))


# Scanned crown and kind of bark for each trunk prototype. Barks: 0 rough
# plates, 1 fibrous with lichen, 2 smooth and grey, 3 deep furrows.
species={False:[('jacaranda_tree',2),('tree_small_02',0),('jacaranda_tree',1),('island_tree_01',2),('jacaranda_tree',0),
                ('tree_small_02',2),('jacaranda_tree',3),('jacaranda_tree',1),('island_tree_01',2),('tree_small_02',1)],
         True:[('tree_small_02',1),('island_tree_01',2),('tree_small_02',0),('jacaranda_tree',1)]}

def tree(Model,small,idx,seed):
    """A full-sized tree has a 20 m clear bole. Scale all parts as one
    instance so they stay aligned on the 3,156 original climbable trunks.
    """
    rnd=np.random.default_rng(seed+idx+100*small)
    r=rnd.uniform
    wood,detail,plants=Model(),Model(),Model()
    h,base=(5.,.23) if small else (20.,.72)
    style=idx%4
    colour=r(.65,1)
    bend=radial(r(0,tau))
    trunk_twist=radial(r(0,tau))
    def centre(y):
        k=max(y,0)/h
        return up*y+base*(bend*(.08*np.sin(k*6)+max(0,k-.89)**2*11)+trunk_twist*.052*np.sin(k*9))
    rings=bole(wood,h,base,centre,colour,idx,small)
    n=int(rnd.integers(4,8))
    bearings,lengths=[],[]
    for j in range(n):
        a=tau*j/n+r(-.25,.25)
        length=r(1.65,4.25)*base
        if not small and style!=1:
            buttress(detail,a,base,r(1.8,5.25),length,rnd,colour)
        else:
            bearings.append(a)
            lengths.append(length)
    if bearings: surface_roots(detail,bearings,lengths,base,colour,np.random.default_rng(seed+9051+idx+100*small))
    # The crown itself is a scan, see crowns(). Lianas start among its forks.
    spread=(2.04 if small else 5.04)*[1.24,.93,1.09,.85][style]
    limb_count=(5 if small else 8)+(idx%3)
    boughs=Model()
    forks=[]
    hooks=[centre((1.09+.13*r(0,1))*h)+radial(j*2.4+r(-.31,.31))*spread*r(.16,.46) for j in range(limb_count)]
    if not small:
        galleries(boughs,plants,centre,idx,base)
        # Catenaries grow between two real branch crotches. A few loose
        # ends and attached ferns break up the vertical lines in the shade.
        for j in range(2+idx%3):
            start=hooks[j]
            end=hooks[(j+3)%len(hooks)]
            swing=radial(r(0,tau))
            t=np.linspace(0.,1.,23)[:,None]
            path=(1.-t)*start+t*end-up*4*t*(1.-t)*r(4.,15.)+swing*.225*np.sin(t*10)
            path[:,1]=np.maximum(path[:,1],1.)
            boughs.tube(path,np.linspace(.046,.022,len(path)),4,.62)
            if j%2:
                path=start+t*(swing*.83-up*r(9.,17.))+swing*.23*np.sin(t*12)
                boughs.tube(path,np.linspace(.062,.009,len(path)),4,.59)
            for z in range(8,19,3):
                plants.frond(path[z],radial(a+z)*.35-up*.29,.24,.05,7,2,.77,.39)
        for j in range(4+idx%5):
            a=r(0,tau)
            y=r(2.1,17.)
            p=centre(y)+radial(a)*base*.94
            for k in range(14):
                t=k/14
                vec=radial(a+r(-1.55,1.55))*r(.31,.86)*(1.-.62*t)+up*(1.29*t-.61)
                plants.frond(p,vec,r(.13,.26),r(.18,.41),k%4,4,r(.69,1.14),r(-.72,.72))
        for j in range(1+idx%3):
            a=r(0,tau)
            y=r(5.,18.)
            path=[]
            # Thin vines hug the bark rather than winding around a constant
            # radius. Keep the first tree's approach clear of thick coils.
            for i,t in enumerate(np.linspace(0,1,136)):
                ang=(1.04+.31*j+t*3.36 if idx==5 else a+t*5.1)+.27*np.sin(t*17)
                p=on_bark(rings,t*y,ang)-radial(ang)*(.018-.013*t)
                path.append(p)
                if i%3==0 and (i//3)%4:
                    for k in range(3):
                        dr=radial(ang+(-1)**(i+k)*r(.30,1.55))
                        plants.frond(p,dr*r(.08,.20)+up*r(-.13,.13),r(.045,.105),.031,
                                     int(rnd.choice([6,7,8,12])),3,r(.52,1.11),r(-1.4,1.4))
            first=len(detail.uv)
            detail.tube(path,np.linspace(.032,.009,len(path)),6,.63)
            # Match the scale of the trunk grain on a narrow cross-section.
            for coord in detail.uv[first:]:
                coord[0]=.26+.19*j+.085*coord[0]
        forks=lower_forks(boughs,plants,centre,idx,base,seed)
        fig_roots(detail,plants,centre,idx,base,seed)
    # Vertex alpha picks the kind of bark, the same on every part of a tree.
    for m in (wood,detail,boughs):
        if m.p: m.color=np.column_stack([np.asarray(m.color)[:,:3],np.full(len(m.p),species[small][idx][1]/3.)])
    return wood,detail,plants,boughs,forks,centre

climb_view=(4.6,3.2) # world X and Z, metres

def crowns(grove,rows,small,idx,centre,forks,h,seed):
    """Seat a scanned crown on each trunk where the two are equally thick."""
    asset=species[small][idx][0]
    cut=grove.cuts[asset][1]
    r=np.random.default_rng(seed+7717+idx+100*small).uniform
    n=len(rows)
    girthwise,upward=np.hypot(rows[:,0],rows[:,8]),rows[:,5]
    radius=girthwise*(.23 if small else .72)
    if small: scale={'tree_small_02':1.75,'island_tree_01':1.15,'jacaranda_tree':.36}[asset]*(radius/.22)**.6
    else: scale={'tree_small_02':3.1,'island_tree_01':2.5,'jacaranda_tree':.66}[asset]*(radius/.70)**.72
    scale=scale*r(.72,1.16,n)
    # A crown is never thicker than the trunk below it. That puts every joint
    # above the clear bole.
    scale=np.minimum(scale,.92*radius/cut)
    level=np.interp(-scale*cut/radius,-np.array(girth[1][3:]),girth[0][3:])
    # Start inside the trunk, so that the joint shows no edge.
    level=np.minimum(level,24.6)-.35
    axis=np.array([centre(y*h/20.) for y in level])
    yaw=np.arctan2(rows[:,2],rows[:,0])
    x=rows[:,3]+rows[:,0]*axis[:,0]+rows[:,2]*axis[:,2]
    z=rows[:,11]+rows[:,8]*axis[:,0]+rows[:,10]*axis[:,2]
    y=rows[:,7]+upward*axis[:,1]
    # Flat umbrellas, tall domes and everything between, from one scan.
    grove.tree(asset,x,y,z,r(0,tau,n),scale,r(0,.07,n),r(0,tau,n),crown=True,stretch=r(.74,1.32,n))
    for joint,ahead,width in forks:
        # A leafy bough grows out of the end of each low fork.
        x=rows[:,3]+rows[:,0]*joint[0]+rows[:,2]*joint[2]
        z=rows[:,11]+rows[:,8]*joint[0]+rows[:,10]*joint[2]
        y=rows[:,7]+upward*joint[1]
        towards=np.arctan2(ahead[0],ahead[2])+yaw
        tilt=np.arccos(np.clip(ahead[1],-1,1))*r(.62,.85,n)
        kind='island_tree_01' if asset=='island_tree_01' else 'tree_small_02'
        size=np.clip(width*girthwise*.42/grove.cuts[kind][1],.55,1.35) if kind=='tree_small_02' else np.clip(girthwise,.6,1.2)*.8
        # The opening climb looks along the south face of the first tree from
        # here. Boughs of its neighbours stay short of the camera.
        size=size*np.where(np.hypot(x-climb_view[0],z-climb_view[1])<6.5,.42,1.)
        grove.tree(kind,x,y,z,r(0,tau,n),size*r(.85,1.15,n),tilt,towards,crown=True)

def midstorey(Model,add,grove,seed,ground,bank,spawn,kd,trees,water):
    """Shade saplings interspersed with pinnate palms in damp hollows."""
    rnd=np.random.default_rng(seed+510)
    r=rnd.uniform
    def sites(count,gap,above):
        x,z=r(-191,191,(2,count))
        a,b=(x/1.5+128).astype(int),(z/1.5+128).astype(int)
        y=ground(x,z)
        d,idx=kd.query(np.stack((x,z),1))
        live=(d>trees[idx,3]+gap)&(y>water[b,a]+above)
        live&=(np.hypot(x-spawn[0],z-spawn[2])>5.7)&(np.hypot(x+67.5,z-87)>4.3)
        return x[live],y[live],z[live],bank[b,a][live]
    for variant in range(2):
        wood,green=Model(),Model()
        h=r(1.45,2.76)
        drift=radial(r(0,tau))*h*r(.06,.37)
        t=np.linspace(0,1,8)
        stem=(h*t-.42)[:,None]*up+t[:,None]**1.36*drift
        wood.tube(stem,.084*(1.13-.72*t)*(1.-.8*t**5),8,.66,.08,smooth=20)
        for i in range(11):
            a=i*2.4
            v=radial(a)
            side=radial(a+1.57)
            frac=i/11
            length=r(1.51,2.64)
            def point(t):
                return stem[-1]+length*(v*t*(1.-.56*frac)+up*t*(1.34+frac*.36-t*(1.65-frac*1.24)))
            wood.tube([point(t) for t in np.linspace(0,1,7)],np.linspace(.024,.002,7),4,.76)
            for j in range(1,32):
                t=.105+j*.027
                across=side*((-1)**j)
                blade=length*(.125+.112*np.sin(np.pi*t))*(1.-.36*t)*r(.76,1.16)
                vec=(across*(1.-.7*t)+v*(.37+.79*t)+up*r(-.86,-.31))*blade
                green.frond(point(t),vec,.095*(1.-.42*t),.08,5,2,r(.63,1.),r(-.35,.35))
        x,y,z,bed=sites(3100,1.29,.13)
        live=r(0,1,len(x))<.08+.51*(bed<3.4)
        x,y,z=x[live],y[live],z[live]
        scale=r(.54,1.29,len(x))
        height_scale=scale*r(.91,1.53,len(x))
        angle=r(0,tau,len(x))
        add('sapling',wood,x,y,z,angle,scale,height_scale,scale)
        add('palm',green,x,y,z,angle,scale,height_scale,scale)
    # Whole scanned trees make up the storey below the canopy. Few of them
    # are half grown. Stands of one species leave open floor between them.
    for asset,count,lo,hi,sink,lean in [('tree_small_02',3400,.62,2.1,.03,.10),('island_tree_01',2100,.75,2.3,.13,.07),
                                        ('jacaranda_tree',1500,.17,.52,.05,.05)]:
        x,y,z,bed=sites(count,1.6,.3)
        phase={'tree_small_02':0.,'island_tree_01':2.1,'jacaranda_tree':4.2}[asset]
        stand=np.sin(.051*x+phase+1.3*np.sin(.037*z))+np.sin(.047*z-.021*x+1.7*phase)
        live=r(0,1,len(x))<.07+.30*np.clip(stand,0,2)
        # The first twenty metres are planted by hand in kibale.py.
        live&=np.maximum(abs(x-spawn[0]),abs(z-spawn[2]-2.))>13.5
        x,y,z=x[live],y[live],z[live]
        scale=lo+(hi-lo)*r(0,1,len(x))**1.7
        grove.tree(asset,x,y-sink*scale,z,r(0,tau,len(x)),scale,r(0,lean,len(x)),r(0,tau,len(x)),stretch=r(.92,1.16,len(x)))

def backdrop(Model,add,grove,seed,ground):
    """The same scanned trees and gently rolling ridges past the boundary."""
    rnd=np.random.default_rng(seed+999)
    r=rnd.uniform
    for asset,count,lo,hi in [('jacaranda_tree',2900,.95,1.55),('tree_small_02',1300,3.,5.)]:
        x,z=r(-401,401,(2,count))
        d=np.maximum(abs(x),abs(z))
        keep=(d>198)&(d<397)
        x,z,d=x[keep],z[keep],d[keep]
        y=ground(x,z)-1.5+np.minimum(1.,(d-196)/80.)*(6+11*np.sin(x*.026)*np.cos(z*.031))
        grove.tree(asset,x,y,z,r(0,tau,len(x)),r(lo,hi,len(x)),stretch=r(.9,1.2,len(x)))
    # Layer ridges in the mist. No geometry intrudes into playable space.
    a,d=np.meshgrid(np.linspace(0,tau,257),np.linspace(191.5,895,66))
    x=np.sin(a)*d/np.maximum(abs(np.sin(a)),abs(np.cos(a)))
    z=np.cos(a)*d/np.maximum(abs(np.sin(a)),abs(np.cos(a)))
    h=np.clip((d-192)/236,0.,1.)*(36+12*np.sin(.024*x+.015*z)+
      14*np.cos(.031*z-.019*x)+np.sin(x*.14+z*.17)*3)+(d-192)*.055
    h+=ground(x,z)-np.maximum(0,1.-(d-192)/21)*2.6
    p=np.stack([x,h,z],2)
    normal=normalize(np.cross(np.gradient(p,axis=0),np.gradient(p,axis=1)))
    if normal[0,0,1]<0:normal=-normal
    m=Model()
    shade=r(.08,.19,a.shape)
    m.grid(p,normal,np.stack([x,z],2)*.029,shade[:,:,None]*[.38,.93,.57,1])
    zero=np.zeros(1)
    one=np.ones(1)
    add('ridge',m,zero,zero,zero,zero,one,one,one)


