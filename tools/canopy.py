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

def sprays(tiles,out):
    """Build 16 different leaf sprays, from sparse compound twigs to dense flattish fans."""
    rnd=np.random.default_rng(4295)
    r=rnd.uniform
    canvas=np.zeros((2048,2048,4),np.uint8)
    normal=np.zeros((2048,2048,3),np.uint8)
    normal[:]=[255,128,128]
    # One lighting direction per blade. Roll the surface away from its vein
    # and down towards the tip, independently of the bend of the whole twig.
    tilt=np.random.default_rng(8163)
    v,u=np.mgrid[0:504,0:504].astype(np.float32)
    across=np.tanh((u-252.)*.027)*.27
    along=(v-252.)*.00087
    for idx in range(16):
        img=np.zeros((800,800,4),np.uint8)
        normals=np.zeros((800,800,3),np.uint8)
        normals[:]=[255,128,128]
        kind=idx//4
        leaf=[6,4,12,7][kind]
        def line(p,q,w):
            cv2.line(img,tuple(np.int32(p)),tuple(np.int32(q)),(31,49,56,255),w,cv2.LINE_AA)
            cv2.line(normals,tuple(np.int32(p)),tuple(np.int32(q)),(255,128,128),w)
        def vec(a):
            return np.array([np.sin(a),-np.cos(a)])
        def blade(base,a,length):
            length*=[.76,.93,.72,.78][kind]
            v=vec(a)*length
            side=vec(a+1.571)*length*r(.185,.324)
            source=np.float32([[252,489],[252,0],[503,489]])
            matrix=cv2.getAffineTransform(source,np.float32([base,base+v,base+side]))
            x,y=np.int32(np.minimum(base,base+v)-.35*length).clip(0,800)
            box=int(length*1.75)+5
            dst=img[y:y+box,x:x+box]
            if not dst.size:return
            matrix[:,2]-=[x,y]
            m=cv2.warpAffine(tiles[leaf],matrix,dst.shape[1::-1])
            mask=m[:,:,3]>105
            # Bring different plant scans into the same colour space.
            tone=([.96,1.21,1.04],[.71,1.00,.79],[.68,.88,.67],[.95,1.21,1.02])[kind]
            dst[mask,:3]=np.minimum(255,m[mask,:3]*tone*r(.62,1.21))
            dst[mask,3]=255
            norm=normals[y:y+box,x:x+box]
            # Evaluate the curved normal only for pixels inside this blade.
            dy,dx=np.nonzero(mask)
            ix,iy=np.int32(cv2.invertAffineTransform(matrix) @ np.array([dx,dy,np.ones_like(dx)])).clip(0,503)
            fold=across[iy,ix]+tilt.uniform(-.41,.41)
            dip=along[iy,ix]+tilt.uniform(-.38,.28)
            xy=fold[:,None]*vec(a+np.pi/2)-dip[:,None]*vec(a)
            norm[mask]=np.uint8(127.5+127.5*normalize(np.column_stack((xy,np.ones(len(dx)))))[:,::-1])
        def twig(start,angle,size):
            end=start+vec(angle)*size
            line(start,end,3)
            for i in range(7):
                t=.17+.116*i
                a=angle+(-1)**i*r(.48,1.32)
                p=start+(end-start)*t
                length=r(.25,.48)*size
                tip=p+vec(a)*length
                line(p,tip,2)
                for k in range(3):
                    blade(p+(tip-p)*(.38+k*.3),a+(-1)**k*r(.28,1.17),r(41,92)*[1.,.84,1.18,.91][kind])
                blade(tip,a,r(51,88))
            blade(end,angle,r(48,86))
        start=np.array([400.,796.])
        lean=r(-.33,.33)
        for stem in range(2 if idx%4==0 else 3):
            a=lean*.32+(stem-1)*r(.28,.50)
            if idx%4==0: a=(stem-.5)*.59
            base=start
            for j in range(7):
                t=j/7
                near=base+vec(a+r(-.17,.17))*r(58,81)
                line(base,near,int(8-6*t))
                b=base+(near-base)*r(.58,1.)
                reach=r(130,255)*(.92+.21*np.sin(t*3.15))
                twig(b,a+(-1)**(j+stem)*r(.46,1.24),reach)
                base=near
            twig(base,a,r(123,196))
        y,x=np.mgrid[:800,:800]
        edge=np.minimum(np.minimum(x,799-x),y)
        # Breathing space between neighbouring UV tiles, even at low mips.
        img[:,:,3]=img[:,:,3]*np.clip((edge-14+11*np.sin(x*.06+y*.091))*0.1,0,1)
        i,j=idx%4*512+5,idx//4*512+5
        canvas[j:j+502,i:i+502]=cv2.resize(img,(502,502),interpolation=cv2.INTER_AREA)
        normal[j:j+502,i:i+502]=cv2.resize(normals,(502,502),interpolation=cv2.INTER_AREA)
    _,ids=distance_transform_edt(canvas[:,:,3]<80,return_indices=True)
    canvas[:,:,:3]=canvas[ids[0],ids[1],:3]
    cv2.imwrite(str(out/'Canopy.png'),canvas)
    cv2.imwrite(str(out/'CanopyNormals.png'),normal)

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
    tex=np.stack([np.broadcast_to(t*length/2.4,n.shape[:2]),-pts[:,:,1]/2.4+.13*u],2)
    shade=np.clip(.75+pts[:,:,1]*.37,.38,1.)*colour
    m.grid(pts,n,tex,shade[:,:,None]*[1,1,1,1])

def fan(m,base,direction,width,bow,tile,roll,tint,steps=2):
    # Bent fronds are attached to twig ends. A shared outward normal field
    # softens the flat facets of intersecting sprays within each branch.
    t=np.linspace(0.,1.,steps+1)[:,None]
    across=normalize(np.cross(direction,up))
    across=across*np.cos(roll)+normalize(np.cross(across,direction))*np.sin(roll)
    spine=base+t*direction+up*(4*bow*t*(1.-t))
    # Keep the base on the twig. Fold opposite sides by different amounts
    # and avoid the planar outline of the original four-corner sprays.
    side=np.array([-.5,0.,.5]) if steps>1 else np.array([-.5,.5])
    pts=spine[:,None,:]+side[None,:,None]*across*width*(.72+.33*np.sin(t*np.pi)+.09*t)[:,:,None]
    fold=(side**2*.72+side*.39*np.sin(tile*2.1))*width
    pts-=up*fold[None,:,None]*t[:,None]
    normal=normalize((pts-base)*.50+up*width*(.83-.54*t[:,None])+up*.14)
    uv=np.stack(np.meshgrid(.5+.978*side,.989-.978*t[:,0]),2)
    uv=(uv+[tile%4,tile//4])/4
    c=np.zeros((len(t),1,4))
    c[:,0,:3]=tint*(.46+.54*t)
    c[:,0,3]=t[:,0]
    m.grid(pts,normal,uv,c)

def bole(mesh,h,base,centre,colour,idx,small):
    """Vary girth, twist the fluting and break the straight silhouette.
    Keep ridges shallow where a climbing chimp rests against the trunk.
    """
    count=14 if small else 32
    y=np.array([-.95,0,.21,.46,.82,1.4,2.2,3.1,4.55,6.6,8.2,10.,12.7,15.,17.3,19.2,20.65,21.7,22.8,23.9,25.84])
    f=np.interp(y,[-1,0,1,2.5,6,11,16,19,21.5,23.65,25.84],
                   [1.4,1.19,1.07,1.,.989,.98,.965,.938,.72,.42,.06])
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
    u,v=np.broadcast_arrays(a/tau*(1 if small else 2)+idx*.271, -t*h/44.+idx*.137)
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
    # Old broken limbs, small lateral shoots, tufts of fern on decaying bark.
    rnd=np.random.default_rng(476+idx)
    r=rnd.uniform
    for j in range(4+idx%3):
        angle=r(0,tau)
        v=radial(angle)
        y=r(3.,16.8)
        joint=centre(y)+v*radius*.76
        length=r(.24,.82)
        p=joint+v*length+up*length*r(.16,.91)
        q=p+v*length*.18+up*length*.24
        m.tube([joint,p,q,q+v*.02],radius*np.array([.35,.199,.135,.01]),8,.64,.14)
        if j%2:
            for i in range(16):
                t=i/16
                dr=radial(i*2.38)*r(.32,.93)*(1-.56*t)
                plants.frond(p,dr+up*(t-.5),r(.14,.27),.29,i%4,4,r(.52,1.),r(-.74,.74))
        if j!=0 or idx%3==1:continue
        # A subordinate crown below the primary forks.
        mid=q+v*1.46+up*r(.51,1.12)
        end=mid+radial(angle+.42)*1.05+up*.27
        m.tube([p,mid,end],[.106,.061,.014],6,.71)
        for k in range(7):
            start=mid if k<4 else end
            dr=radial(angle+r(-1.86,1.86))
            tip=start+dr*r(.7,1.43)+up*r(.07,1.1)
            m.tube([start,tip],[.039,.008],4,.8)
            for n in range(5):
                plants.frond(tip,radial(2.4*n)+up*r(-.29,.58),r(.58,.99),.23,14+n%2,2,r(.51,.93),r(-1.25,1.25))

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
        for k,n in enumerate((4,6,8,9)):
            a=angle+(-1)**k*r(.68,1.37)
            dr=radial(a)
            mid=path[n]+dr*r(.53,1.04)+up*r(.2,1.1)
            end=mid+radial(a+.6)*r(.81,1.32)+up*r(-.28,.75)
            wood.tube([path[n],mid,end],np.array([.32,.16,.025])*radius,6,.69)
            for leaf in range(6):
                tip=end if leaf<4 else mid
                arm=radial(a+leaf*2.4)*r(.69,1.7)+up*r(-.61,.67)
                brush.frond(tip,arm,r(.85,1.45),.19,14+leaf%2,3,r(.69,1.09),r(-1.24,1.24))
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
            detail.tube([start,curve,end,end-up*1.62],[.072,.056,.045,.008],10,.73,.06,smooth=16)
        for n in range(7,25,3):
            direction=radial(theta[n]+(-1)**n*r(.51,1.34))
            arm=direction*r(.16,.39)+up*r(-.29,.24)
            brush.frond(path[n],arm,r(.12,.23),.064,6+n%3,2,r(.6,1.),r(-.64,.64))


def tree(Model,small,idx,seed):
    """A full-sized tree has a 20 m clear bole. Scale all parts as one
    instance so they stay aligned on the 3,156 original climbable trunks.
    """
    rnd=np.random.default_rng(seed+idx+100*small)
    r=rnd.uniform
    wood,leaves,detail,plants=Model(),Model(),Model(),Model()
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
    for j in range(n):
        a=tau*j/n+r(-.25,.25)
        length=r(1.65,4.25)*base
        if not small and style!=1:
            buttress(detail,a,base,r(1.8,5.25),length,rnd,colour)
        else:
            v=radial(a)
            detail.tube([up*base*1.8+v*base*.65,v*base+up*base*.43,
                         v*length*.78,v*length-up*.74],base*np.array([.22,.38,.156,.014]),14,colour,.08,smooth=20)
    # Leave irregular skylights between overlapping crowns. Scale the
    # scaffold with the twigs so the sprays stay attached to the boughs.
    spread=(2.04 if small else 5.04)*[1.24,.93,1.09,.85][style]
    limb_count=(5 if small else 8)+(idx%3)
    palette=np.array([[.67,.84,.89],[.97,.86,.65],[.69,.79,.77],[.91,1.,.91]])[style]
    wind=radial(r(0,tau))*spread*r(.04,.24)
    slender=idx in (2,5,9)
    hooks=[]
    boughs=Model()
    for j in range(limb_count):
        k=j/(limb_count-1)
        a=j*2.4+r(-.31,.31)
        v=radial(a)
        side=radial(a+1.57)
        p=centre((.77+.45*k+r(-.05,.036))*h)
        w=spread*r(.69,1.14)*(1.-k**2*.66)
        top=h*(1.345+.071*k+r(-.057,.049)-(.075 if style==0 else 0.))
        if slender: top-=h*.27*(1.-k)**2
        if small: top-=h*.197*(1.-k)
        dst=p+wind+v*w+up*(top-p[1])
        hinge=p+(dst-p)*.34-v*(w*.18)+side*w*r(-.17,.16)
        elbow=p+(dst-p)*.68+up*r(-.13,.13)*spread+side*w*r(-.2,.2)
        tip=dst+v*spread*.072+up*spread*.067
        branch_width=base*r(.24,.51)*(1.-.45*k)
        boughs.tube([p,hinge,elbow,dst,tip],branch_width*np.array([1,.84,.54,.21,.036]),7,colour)
        hooks.append(elbow)
        for b in range(3 if small else 5):
            q=[hinge,elbow,tip,elbow,dst][b]
            angle=a+(-1)**b*r(.4,1.8)
            if b==2:angle=a
            size=spread*r(.21,.46)
            offset=radial(angle)*size+up*size*r(.03,.68)
            middle=q+offset*.52+up*size*r(-.29,.18)
            end=q+offset
            boughs.tube([q,middle,end],branch_width*np.array([.36,.19,.026]),5,colour*.83)
            if (idx==6 and j%3!=0) or (j==0 and b<2 and style==2):continue
            # Asymmetric subcrowns with open patches around the forks.
            for d in range(5 if small else 8):
                origin=middle if d in (0,2) else end
                dr=radial(angle+d*2.4+r(-.28,.28))
                size=spread*r(.255,.427)
                drop=-.88 if d in (0,6) else r(-.52,.89)
                direction=dr*size+up*size*drop
                fan(leaves,origin,direction,size*r(.94,1.19),size*r(.14,.32),
                    style*4+int(rnd.integers(4)),r(-1.21,1.21),
                    palette*r(.61,1.11)*(.83+.17*k)*(.76 if drop<-.45 else 1.),
                    1 if small or d%2 else 2)
                if not small and d in (0,2,4):
                    # Smaller terminal branchlets feather the crown boundary.
                    fan(leaves,origin+direction*.63+up*.24,direction*.52+up*.49,
                        size*.64,size*.071,style*4+(j+d)%4,.76-d*.4,palette*.9,1)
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
                    dr=radial(ang+(-1)**i*r(.45,1.55))
                    plants.frond(p,dr*r(.21,.51)+up*r(-.31,.35),r(.13,.32),.085,
                                 int(rnd.choice([6,7,8,12])),2,r(.52,1.11),r(-1.4,1.4))
            first=len(detail.uv)
            detail.tube(path,np.linspace(.032,.009,len(path)),6,.63)
            # Match the scale of the trunk grain on a narrow cross-section.
            for coord in detail.uv[first:]:
                coord[0]=.26+.19*j+.085*coord[0]
        lower_forks(boughs,plants,centre,idx,base,seed)
        fig_roots(detail,plants,centre,idx,base,seed)
    return wood,leaves,detail,plants,boughs

def midstorey(Model,add,seed,ground,bank,spawn,kd,trees,water):
    """Shade saplings interspersed with pinnate palms in damp hollows."""
    rnd=np.random.default_rng(seed+510)
    r=rnd.uniform
    for variant in range(5):
        palm=variant<2
        wood,green=Model(),Model()
        h=r(1.45,2.76) if palm else r(2.51,5.1)
        drift=radial(r(0,tau))*h*r(.06,.37)
        t=np.linspace(0,1,8)
        stem=(h*t-.42)[:,None]*up+t[:,None]**1.36*drift
        width=.084 if palm else .055
        wood.tube(stem,width*(1.13-.72*t)*(1.-.8*t**5),8,.66,.08,smooth=20)
        if palm:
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
        else:
            for i in range(9):
                angle=i*2.399+r(-.23,.23)
                origin=stem[3+i%5]
                v=radial(angle)
                tip=origin+(v+up*r(.14,.76))*r(.67,1.68)
                bend=origin+(tip-origin)*.48+up*r(-.12,.32)
                wood.tube([origin,bend,tip],[.034,.021,.004],5,.69,smooth=11)
                # Individual leaves on small branches are visible from below
                # and at arm's length when passing through the midstorey.
                for j in range(5):
                    az=angle+j*2.4
                    start=bend if j<2 else tip
                    arm=radial(az)*r(.46,.89)+up*r(-.22,.41)
                    wood.tube([start,start+arm],[.014,.003],3,.65)
                    for k in range(9):
                        p=start+arm*(.09+.113*k)
                        dr=radial(az+(-1)**k*r(.43,1.31))
                        green.frond(p,dr*r(.23,.47)+up*r(-.2,.16),r(.105,.236),
                                    r(.047,.12),[6,7,12][variant-2],2,r(.63,1.08),r(-.86,.86))
        x,z=r(-191,191,(2,3100))
        a,b=(x/1.5+128).astype(int),(z/1.5+128).astype(int)
        y=ground(x,z)
        d,idx=kd.query(np.stack((x,z),1))
        prob=(.08+.51*(bank[b,a]<3.4)) if palm else .27
        live=(d>trees[idx,3]+1.29)&(y>water[b,a]+.13)&(r(0,1,len(x))<prob)
        live&=(np.hypot(x-spawn[0],z-spawn[2])>5.7)&(np.hypot(x+67.5,z-87)>4.3)
        x,y,z=x[live],y[live],z[live]
        scale=r(.54,1.29,len(x))
        height_scale=scale*r(.91,1.53,len(x))
        angle=r(0,tau,len(x))
        add('sapling',wood,x,y,z,angle,scale,height_scale,scale)
        add('palm' if palm else 'sapleaf',green,x,y,z,angle,scale,height_scale,scale)

def backdrop(Model,add,seed,ground):
    """Low detail crowns and gently rolling ridges past the playable boundary."""
    rnd=np.random.default_rng(seed+999)
    r=rnd.uniform
    for i in range(3):
        m=Model()
        for j in range(36):
            a=j*2.4
            level=j/36
            v=radial(a)
            p=up*(4+level*15)+v*(5.-level*3.)
            fan(m,p,v*r(4.,7.)+up*r(-1.,5.),r(6.,9.),1.46,
                int(rnd.integers(16)),r(-1.4,1.4),np.array([.64,.73,.71])*r(.34,.67),1)
        x,z=r(-401,401,(2,1550))
        d=np.maximum(abs(x),abs(z))
        keep=(d>196)&(d<397)
        x,z,d=x[keep],z[keep],d[keep]
        y=ground(x,z)-4+np.minimum(1.,(d-196)/80.)*(6+11*np.sin(x*.026)*np.cos(z*.031))
        s=r(.92,1.50,len(x))
        add('distant',m,x,y,z,r(0,tau,len(x)),s,s*r(.87,1.19,len(x)),s)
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


