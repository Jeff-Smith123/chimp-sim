"""Build instanced valley geometry from the playable height grid and Poly Haven maps."""
from pathlib import Path
if __package__:
    from . import boughs, canopy, floor_plants, land, nests, river_grove, kibale
else:
    import boughs, canopy, floor_plants, land, nests, river_grove, kibale
    import trees as scanned, found
import struct, zlib, io, json
import numpy as np
import cv2
from scipy.ndimage import distance_transform_edt,gaussian_filter
from scipy.interpolate import PchipInterpolator,make_interp_spline
from scipy.spatial import cKDTree
root=Path(__file__).resolve().parents[1]
src=root/'assets/forest'
out=root/'unreal/Intermediate/Valley'
out.mkdir(parents=True,exist_ok=True)
stream=io.BytesIO(zlib.decompress((root/'godot/data/forest.bin').read_bytes()[4:]))
def read(): return struct.unpack('<I',stream.read(4))[0]
def block():return stream.read(read())
def arr(cols=1,kind='<f4'):return np.frombuffer(block(),kind).reshape(-1,cols)
seed=read()
spawn=arr(3)[0]
height=arr(257)
water=arr(256)
trees=arr(6)
ground=[(arr(3),arr(3),arr(4),arr(3,'<i4')) for _ in range(64)]
river=[arr(3),arr(3),arr(4),arr(3,'<i4'),arr(2),arr(4)]
for _ in range(read()):
    name=block()
    for j in range(4):block()
    for j in range(read()):block()
flight=block()
assert not stream.read()
# The archive has a trunk every five metres. Keep those that make an open
# canopy, and always the two at the starting bank that the checks climb.
# The archive has the seed, the starting point, the kinds of trees and the soil
# of two places. The land itself comes from land.py.
terrain,soil,water,river,trees,flight=land.shape(height,trees,river,flight,(1616,1617))
height=soil[::3,::3].copy()
every_tree=trees
kept,giant=boughs.thin(every_tree,spawn[[0,2]],(1616,1617))
trees=every_tree[kept]
kibale.fig=int(np.searchsorted(kept,1616))
rng=np.random.default_rng(seed)

# Assemble the foliage masks into one mipmapped atlas. Precompose thousands
# of individual canopy leaves into branching sprays for the tall trees.
def atlas():
    canvas=np.zeros((2048,2048,4),np.uint8)
    tiles=[]
    for name,boxes in [
        ('fern_02',[(21,26,61,245),(77,4,119,198),(180,25,215,232),(128,4,170,130)]),
        ('shrub_02',[(130,79,174,230),(208,90,242,211)]),
        ('island_tree_01_leaves',[(41,4,88,102),(3,160,47,256)]),
        ('shrub_03',[(6,77,81,168),(11,8,69,78)]),
        ('grass_medium_01',[(49,192,136,229),(146,193,210,222)]),
        ('shrub_04',[(57,161,86,237),(109,101,138,163)])]:
        col=cv2.imread(str(next(src.glob(name+'_*iff*.jpg'))))
        alpha=cv2.imread(str(next(src.glob(name+'_*lpha.jpg'))),0)
        # Crop coordinates are expressed on a 256 px reference sheet.
        if col.shape[:2]!=alpha.shape:
            col=cv2.resize(col,alpha.shape[::-1],interpolation=cv2.INTER_AREA)
        for box in boxes:
            l,t,r,b=np.rint(np.array(box)*np.tile(alpha.shape[::-1],2)/256).astype(int)
            tile=np.dstack([col[t:b,l:r],alpha[t:b,l:r]])
            tile=cv2.resize(tile,(504,504))
            if name=='shrub_02':
                # These blades run diagonally across the scan and share
                # a twig with the next leaf. Align their ribs to the UVs.
                y,x=np.mgrid[:504,:504]
                if len(tiles)==4:
                    tile[(y>455)|(x>341),3]=0
                    x=161+.064*y+(x-252)*.63
                    y=y*.902
                else:
                    tile[(y>435)&(x<320),3]=0
                    x=42+.82*y+(x-252)*.59
                tile=cv2.remap(tile,x.astype('f'),y.astype('f'),cv2.INTER_LINEAR)
                tile[:,:,3]=cv2.morphologyEx(tile[:,:,3],cv2.MORPH_OPEN,np.ones((6,6),np.uint8))
            if name=='grass_medium_01':
                # Trim adjacent opaque stems at the right of the grass cards.
                tile[:,425:,3]=0
                tile[:,:,3]=np.uint8(tile[:,:,3]*np.clip((425-np.arange(504))/34,0,1))
            if name.startswith(('shrub','island_tree')):
                # Remove fragments of neighbouring leaves on the source sheet.
                _,labels,stats,_=cv2.connectedComponentsWithStats((tile[:,:,3]>112).astype(np.uint8))
                main=1+stats[1:,cv2.CC_STAT_AREA].argmax()
                tile[labels!=main,3]=0
            tiles.append(tile)
    for j in range(2):
        img=np.zeros((768,768,4),np.uint8)
        def spray(start,end,width,level):
            x,y=start
            u,v=end
            cv2.line(img,(int(x),int(y)),(int(u),int(v)),(35,59,63,255),width,cv2.LINE_AA)
            for i,t in enumerate(np.linspace(.14,1,9)):
                a=x+(u-x)*t
                b=y+(v-y)*t
                angle=np.arctan2(u-x,y-v)+(1 if i%2 else -1)*rng.uniform(.52,1.31)
                if level:
                    m=(1.2-.58*t)*rng.uniform(210,318)
                    spray((a,b),(a+m*np.sin(angle),b-m*np.cos(angle)),4,0)
                else:
                    for ang in (angle,angle+.88):
                        k=int(rng.choice([6,7,12,13]))
                        m=rng.uniform(62,135)
                        p=m*np.array([np.sin(ang),-np.cos(ang)])
                        s=np.array([-p[1],p[0]])*.30
                        matrix=cv2.getAffineTransform(np.float32([[252,503],[252,0],[503,503]]),np.float32([[a,b],[a,b]+p,[a,b]+s]))
                        left,top=np.int32([a-150,b-150])
                        left,top=max(0,left),max(0,top)
                        dst=img[top:top+300,left:left+300]
                        if not dst.size: continue
                        matrix[:,2]-=[left,top]
                        layer=cv2.warpAffine(tiles[k],matrix,dst.shape[1::-1])
                        mask=layer[:,:,3]>100
                        rgb=layer[:,:,:3].astype(float)*[.78,1.,.80]*rng.uniform(.65,1.27)
                        dst[mask,:3]=np.clip(rgb[mask],0,255)
                        dst[mask,3]=255
        for ang in [-.41,.0,.43]:
            spray((384,768),(384+500*np.sin(ang),118+abs(ang)*280),8,1)
        # Break up straight edges on distant branches. Leave the stem intact.
        y,x=np.mgrid[:768,:768]/384.-1
        edge=np.hypot(x,y*.90)+.065*np.sin(x*24+y*16)+.054*np.sin(y*37-x*27)
        rim=np.minimum(1-abs(x),1-abs(y))
        fade=np.clip(np.minimum(1.-edge,rim)*16,0.,1.)
        img[:,:,3]=img[:,:,3]*np.where((abs(x)<.06)&(y>.75),1.,fade)
        tiles.append(cv2.resize(img,(504,504),interpolation=cv2.INTER_AREA))
    for j,tile in enumerate(tiles):
        x,y=j%4*512+4,j//4*512+4
        canvas[y:y+504,x:x+504]=tile
    _,idx=distance_transform_edt(canvas[:,:,3]<60,return_indices=True)
    canvas[:,:,:3]=canvas[idx[0],idx[1],:3]
    cv2.imwrite(str(out/'Botany.png'),canvas)
    # The wide fold is modelled. Keep this relief small enough that the
    # photographed veins catch grazing light without embossing the edges.
    g=canvas[:,:,1].astype('f')/255.
    detail=cv2.GaussianBlur(g,(0,0),1.4)-cv2.GaussianBlur(g,(0,0),9.)
    dy,dx=np.gradient(detail)
    relief=unit(np.stack([-dx*6.,dy*6.,np.ones_like(g)],2))
    cv2.imwrite(str(out/'BotanyNormals.png'),np.uint8((relief[:,:,::-1]*.5+.5)*255))

def unit(a):return a/np.maximum(np.linalg.norm(a,axis=-1,keepdims=True),1e-8)
tau=2*np.pi
up=np.array([0.,1.,0.])
def rad(a):return np.array([np.sin(a),0.,np.cos(a)])
rand=rng.uniform
sample_triangles=land.sample

def floor_at(x,z):
    return sample_triangles(soil,x,z)

def wide_at(x,z):
    """The landscape, also past the edge of the playable square."""
    return sample_triangles(terrain['ground'],x,z,edge=land.half)

def surface_at(x,z):
    """The rendered ground. Differs from floor_at only in the study plot."""
    return floor_at(x,z)+kibale.relief(x,z)

def plot_ground(p,n,c,f,shades,near):
    """Replace the 1.5 m triangles of the study plot by modelled soil.

    Every fine vertex starts on the coarse triangle it replaces and moves by
    kibale.relief, which is zero along the outer border. The tile holding the
    middle of the plot takes all of it. The old vertices stay in place for
    the collision record.
    """
    lo=np.ceil(kibale.origin/1.5-1e-6)*1.5
    hi=np.floor((kibale.origin+kibale.extent)/1.5+1e-6)*1.5
    xz=p[:,[0,2]]
    centre=xz[f].mean(1)
    # Also drops the seam strips of tile_edges that cross the plot.
    f=f[~np.all((centre>lo)&(centre<hi),axis=1)]
    if not np.all((xz.min(0)<=(lo+hi)/2)&(xz.max(0)>(lo+hi)/2)): return p,n,c,f
    count=36
    nx,nz=np.rint((hi-lo)/1.5*count).astype(int)+1
    x,z=np.meshgrid(np.linspace(lo[0],hi[0],nx),np.linspace(lo[1],hi[1],nz))
    e=.021
    rise=kibale.relief(x,z)
    soft=np.stack([sample_triangles(shades[k],x,z) for k in range(5)],-1)
    slope=np.stack([kibale.relief(x-e,z)-kibale.relief(x+e,z),np.zeros_like(x),
                    kibale.relief(x,z-e)-kibale.relief(x,z+e)],-1)/(2*e)
    normal=unit(soft[:,:,:3]+slope)
    d,idx=near.query(np.stack([x.ravel(),z.ravel()],1))
    ao=np.clip(.43+(d-trees[idx,3])*.24,.4,1.).reshape(x.shape)
    # Hollows see less sky.
    ao=np.clip(ao*(1.+9.*np.minimum(rise,0.)),0.,1.)
    tint=np.stack([soft[:,:,3],soft[:,:,4],ao,np.ones_like(ao)],-1)
    fine=np.stack([x,floor_at(x,z)+rise,z],-1)
    a=(np.arange(nz-1)[:,None]*nx+np.arange(nx-1)).ravel()
    cells=np.vstack([np.stack([a,a+1,a+nx],1),np.stack([a+1,a+nx+1,a+nx],1)])
    # A strip below the border hides any gap after simplification.
    ring=np.r_[np.arange(nx),np.arange(1,nz)*nx+nx-1,(nz-1)*nx+np.arange(nx-2,-1,-1),np.arange(nz-2,0,-1)*nx]
    low=np.arange(len(ring))+nx*nz
    b,g=np.roll(ring,-1),np.roll(low,-1)
    skirt=np.vstack([np.stack([ring,b,low],1),np.stack([b,g,low],1)])
    flat=lambda v:v.reshape(-1,v.shape[-1])
    base=len(p)
    return (np.vstack([p,flat(fine),flat(fine)[ring]-[0,.135,0]]),np.vstack([n,flat(normal),flat(normal)[ring]]),
            np.vstack([c,flat(tint),flat(tint)[ring]]),np.vstack([f,cells+base,skirt+base]))

def tiles():
    """The playable square in 64 sheets of 48 m, a point every half metre."""
    line=np.linspace(-192,192,769)
    a=(np.arange(96)[:,None]*97+np.arange(96)).ravel()
    f=np.vstack([np.stack([a,a+1,a+97],1),np.stack([a+1,a+98,a+97],1)])
    for j in range(0,768,96):
        for i in range(0,768,96):
            x,z=np.meshgrid(line[i:i+97],line[j:j+97])
            yield np.stack([x,soil[j:j+97,i:i+97],z],-1).reshape(-1,3),f

def tile_edges(p,n,c,f):
    """Seal the gaps between independently simplified 48 m tiles.

    Duplicate the border below the playable surface. The upper ring uses
    the original grid vertices and UVs. No change to the collision grid.
    """
    borders=[]
    for axis in (0,2):
        for limit in (p[:,axis].min(),p[:,axis].max()):
            edge=np.flatnonzero(p[:,axis]==limit)
            _,unique=np.unique(p[edge,2-axis],return_index=True)
            borders.append(edge[unique])
    edges=np.stack(borders)
    low=np.arange(edges.size).reshape(edges.shape)+len(p)
    a,b=edges[:,:-1],edges[:,1:]
    d,e=low[:,:-1],low[:,1:]
    # Ground is two-sided. Copy interpolated surface normals and shading.
    lip=np.stack([a,d,b,b,d,e],axis=-1).reshape(-1,3)
    idx=edges.ravel()
    return (np.vstack([p,p[idx]-[0,.135,0]]),np.vstack([n,n[idx]]),
            np.vstack([c,c[idx]]),np.vstack([f,lip]))
def limb_curve(p,radii,rows):
    """Turn a few authored control points into a grown, slightly uneven stem.
    Both ends stay where they were, so roots remain attached and buried."""
    at=np.r_[0,np.linalg.norm(np.diff(p,axis=0),axis=1).cumsum()]
    at/=at[-1]
    # Extra rows at both ends round off the cut, so no open tube is visible.
    cap=np.array([0.,.005,.014])
    t=np.r_[cap,np.linspace(.03,.97,rows-6),1.-cap[::-1]]
    path=make_interp_spline(at,p,k=min(3,len(p)-1))(t)
    r=PchipInterpolator(at,radii)(t)
    phase=np.dot(p[0]+p[-1],[7.1,3.7,5.3])
    along=unit(np.gradient(path,t,axis=0))
    side=unit(np.cross(along,np.eye(3)[np.argmin(abs(along[rows//2]))]))
    fade=np.sin(np.pi*t)
    path+=(fade*r*(.31*np.sin(9.4*t+phase)+.14*np.sin(21.*t+2*phase)))[:,None]*side
    path+=(fade*r*.24*np.sin(12.7*t+1.7*phase))[:,None]*np.cross(along,side)
    r[[0,1,2]]*=[.06,.62,.90]
    r[[-1,-2,-3]]*=[.06,.62,.90]
    r=r*(1.+fade*(.075*np.sin(16.*t+phase)+.045*np.sin(37.*t+phase*.6)))
    return path,r
class Model:
    def __init__(self):
        self.p=[];self.n=[];self.color=[];self.uv=[];self.f=[]
    def grid(self,p,n,uv,c):
        i=len(self.p)
        rows,cols=p.shape[:2]
        self.p.extend(p.reshape(-1,3))
        self.n.extend(n.reshape(-1,3))
        self.uv.extend(uv.reshape(-1,2))
        self.color.extend(np.broadcast_to(c,(rows,cols,4)).reshape(-1,4))
        b=(i+np.arange(rows-1)[:,None]*cols+np.arange(cols-1)).ravel()
        self.f.extend(np.stack([b,b+cols,b+1,b+1,b+cols,b+cols+1],1).reshape(-1,3).tolist())
    def tube(self,path,radii,sides=7,col=.75,groove=0,smooth=0):
        p=np.array(path)
        if smooth:p,radii=limb_curve(p,np.array(radii),smooth)
        d=unit(np.gradient(p,axis=0))
        s=unit(np.cross(d[0],np.eye(3)[np.argmin(abs(d[0]))]))
        rot=[]
        for v in d:
            s=unit(s-v*(s@v))
            rot.append([s,np.cross(v,s)])
        theta=np.linspace(0,tau,sides+1)
        n=np.einsum('ij,kjl->kil',np.stack([np.cos(theta),np.sin(theta)],1),np.array(rot))
        length=np.r_[0,np.linalg.norm(np.diff(p,axis=0),axis=1).cumsum()]
        r=np.array(radii)[:,None]*(1+groove*(.44*np.cos(3*theta)+.56*np.cos(7*theta)))
        pts=p[:,None,:]+n*r[:,:,None]
        repeat,along=max(1,round(np.mean(radii)*3)),1/2.4
        if smooth:
            # Match the bark scale along the stem to the scale around it.
            girth=tau*max(.08,np.mean(radii))
            repeat=max(1,round(girth/.8))
            along=repeat/girth
        uv=np.stack(np.meshgrid(theta/tau*repeat, -length*along),2)
        c=np.array([col,col,col,1.])*np.clip((p[:,1]+.45)*.53,.40,1.)[:,None,None]
        self.grid(pts,n,uv,c)
    def frond(self,p,vec,width,bow,tile,segments=3,tint=1.,roll=0.,sway=1.):
        # Tip-to-root UV orientation varies on the original leaf scans.
        t=np.linspace(0,1,segments+1)
        across=unit(np.cross(vec,up))
        if np.linalg.norm(across)<.1: across=rad(rand(0,tau))
        across=across*np.cos(roll)+unit(np.cross(across,vec))*np.sin(roll)
        spine=p+vec*t[:,None]+up*(4*bow*t*(1-t))[:,None]
        pts=spine[:,None,:]+np.array([-.5,.5])[None,:,None]*across*width
        normal=unit(np.cross(across,np.gradient(spine,axis=0)))
        if normal[segments//2,1]<0:normal=-normal
        normals=unit(normal[:,None,:]+up*.55+np.array([-.24,.24])[None,:,None]*across)
        uv=np.stack(np.meshgrid([.012,.988],.988-.976*t),2)
        uv=(uv+[tile%4,tile//4])/4
        c=np.zeros((len(t),1,4))
        c[:,0,:3]=(tint*(.56+.43*t[:,None]))*np.array([rand(.67,1.),1.,rand(.70,1.)])
        c[:,0,3]=np.clip(t*sway,0,1)
        self.grid(pts,normals,uv,c)
    def arrays(self):
        p,n,c,uv,f=map(np.asarray,(self.p,self.n,self.color,self.uv,self.f))
        # Source winding is clockwise relative to the supplied vertex normals.
        a,b,d=p[f].transpose(1,0,2)
        flip=(np.cross(b-a,d-a)*n[f].mean(1)).sum(1)>0
        f[flip]=f[flip,::-1]
        assert np.isfinite(p).all() and np.isfinite(n).all()
        return p,n,c,f,uv

def understory(kind):
    m=Model()
    count={'fern':13,'herb':12,'tuft':5,'grass':8,'litter':11}[kind]
    for i in range(count):
        a=2.4*i+rand(-.35,.35)
        t=i/count
        v=rad(a)
        if kind=='fern':
            m.frond(v*.024-up*.035,v*(.94-.59*t)+up*(.21+.56*t),rand(.175,.285),rand(.12,.31),i%4,5,rand(.64,1),rand(-.6,.6))
        elif kind=='herb':
            m.frond(v*.03-up*.045,v*(.68-.44*t)+up*(.175+.74*t),rand(.15,.27),rand(.075,.20),int(rng.choice([4,5,6,7])),4,rand(.65,1),rand(-.85,.85))
        elif kind=='tuft':
            m.frond(v*rand(0,.17)-up*.044,v*.12+up*rand(.115,.24),.51,.018,10+i%2,1,rand(.63,1),.03)
        elif kind=='grass':
            m.frond(v*.05-up*.03,v*rand(.07,.33)+up*rand(.14,.41),rand(.03,.063),.054,int(rng.choice([4,5])),2,.93,rand(-1.25,1.25))
        elif kind=='litter':
            m.frond(v*rand(0,.46)+up*.014,rad(a*6)*rand(.085,.24)+up*.009,.08,.018,6+i%2,2,.8,.1,0.)
    return m

def ground_line(models):
    """Points where trunks and their roots meet the soil, and which way is out.

    Buttresses reach several metres from the middle of a trunk, so its radius
    says little about where its foot is. Returns some points per metre of the
    real outline.
    """
    gen=np.random.default_rng(seed+6143)
    found=[]
    for kind,mesh,rows in models:
        if kind not in ('trunk','root'): continue
        p,f=np.array(mesh.p),np.array(mesh.f)
        low=f[(p[f][:,:,1].min(1)<1.1)&(p[f][:,:,1].max(1)>-1.1)]
        used,low=np.unique(low,return_inverse=True)
        p,low=p[used],low.reshape(-1,3)
        for part in np.array_split(rows,int(np.ceil(len(rows)*len(p)/4e5))):
            m=part.reshape(-1,4,4)
            w=np.einsum('rij,pj->rpi',m[:,:3,:3],p)+m[:,None,:3,3]
            over=w[:,:,1]-surface_at(w[:,:,0].ravel(),w[:,:,2].ravel()).reshape(w.shape[:2])
            tri,height=w[:,low],over[:,low]
            cuts=(height>0).any(2)&(height<0).any(2)
            tri,height=tri[cuts],height[cuts]
            # The one corner that is alone on its side of the ground.
            up=height>0
            alone=np.where(up.sum(1)==1,up.argmax(1),(~up).argmax(1))
            n=np.arange(len(tri))
            ends=[]
            for other in (1,2):
                k=(alone+other)%3
                t=height[n,alone]/(height[n,alone]-height[n,k])
                ends.append(tri[n,alone]+t[:,None]*(tri[n,k]-tri[n,alone]))
            length=np.linalg.norm(ends[1]-ends[0],axis=1)
            pick=gen.random(len(n))<length*2.5
            out=np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])[:,[0,2]]
            out/=np.maximum(np.linalg.norm(out,axis=1),1e-9)[:,None]
            at=ends[0]+(ends[1]-ends[0])*gen.random((len(n),1))
            found.append(np.c_[at[:,[0,2]],out][pick])
    return np.vstack(found)

def settle(models,add,trees,water):
    """Dead leaves around every plant and trunk that is left, and a few loose
    ones on the open floor. M_ForestFloor paints most of the leaves there."""
    gen=np.random.default_rng(seed+6137)
    spots=[[],[],[]]
    spread={'nettle_plant':0,'fern_02':1,'calathea_orbifolia_01_leaves':1,'anthurium_botany_01_leaves':1,
            'periwinkle_plant':2,'shrub_01_leaves':2,'ms_leather':1,'ms_silver':1,'ms_taro':1,'ms_ginger':1,'ms_palm':2,
            'tree_small_02_trunk':1,'island_tree_01_trunk':2,'jacaranda_tree_trunk':2}
    for kind,_,rows in models:
        if kind in spread: spots[spread[kind]].append(rows[:,[3,11]])
    # The wind leaves some along the foot of the trunks and roots as well.
    foot=ground_line(models)
    spots[1].append(foot[:,:2]+foot[:,2:]*gen.uniform(.02,.26,(len(foot),1)))
    x,z=gen.uniform(-187,187,(2,42000))
    thick=np.sin(.83*x+1.9*np.sin(.61*z))+np.sin(.97*z-.44*x+1.1*np.sin(.37*x))
    plot=(np.abs(x-kibale.origin[0]-kibale.extent/2)<kibale.extent/2)&(np.abs(z-kibale.origin[1]-kibale.extent/2)<kibale.extent/2)
    spots.append([np.stack([x,z],1)[~plot&(gen.random(len(x))<.62+.26*thick)]])
    for (count,reach,variants),found in zip([(30,.20,2),(54,.36,2),(84,.55,2),(26,.50,3)],spots):
        x,z=np.vstack(found).T
        y=surface_at(x,z)
        i,j=np.clip((np.array([x,z])/1.5+128).astype(int),0,255)
        dry=(y>water[j,i]+.03)&(np.abs(x)<190.)&(np.abs(z)<190.)
        x,y,z=x[dry],y[dry],z[dry]
        for part in np.array_split(gen.permutation(len(x)),variants):
            size=gen.uniform(.82,1.2,len(part))
            add('duff',drift(gen,count,reach,variants==2),x[part],y[part],z[part],gen.uniform(0,tau,len(part)),size,size,size,.07)

def lay_leaves(models):
    """Fit every patch of loose leaves to the ground under all of it.

    A patch that took its slope from one 1.5 m triangle hung in the air past
    the next edge. Fit a plane to the rim instead. Where the ground bends too
    much for one plane, make the patch smaller, and leave it out in a fold.
    """
    turn=np.arange(8)*tau/8
    ring=np.stack([np.cos(turn),np.sin(turn)],1)
    for index,(kind,mesh,rows) in enumerate(models):
        if kind not in ('litter','duff'): continue
        rows=rows.copy()
        p=np.vstack(mesh.p) if isinstance(mesh.p,list) else mesh.p
        radius=np.percentile(np.hypot(p[:,0],p[:,2]),90)
        x,y,z=rows[:,3],rows[:,7],rows[:,11]
        # Leaves on logs, roots and stones keep the support they were given.
        ground=np.abs(y-surface_at(x,z))<.04
        size=np.linalg.norm(rows[:,[0,4,8]],axis=1)
        reach=radius*size[:,None]
        rim=surface_at((x[:,None]+ring[:,0]*reach).ravel(),(z[:,None]+ring[:,1]*reach).ravel()).reshape(-1,8)
        dx=(rim*ring[:,0]).mean(1)*2/reach[:,0]
        dz=(rim*ring[:,1]).mean(1)*2/reach[:,0]
        middle=surface_at(x,z)
        height=(rim.mean(1)+middle)/2
        bend=np.maximum(np.abs(rim-height[:,None]-reach*(dx[:,None]*ring[:,0]+dz[:,None]*ring[:,1])).max(1),np.abs(middle-height))
        shrink=np.clip(.022/np.maximum(bend,1e-6),0,1)
        normal=unit(np.stack([-dx,np.ones(len(x)),-dz],1))
        forward=rows[:,[2,6,10]]
        axis=unit(np.cross(normal,forward))
        new=rows.copy()
        for column,vector in ((0,axis),(1,normal),(2,np.cross(axis,normal))):
            new[:,[column,column+4,column+8]]=vector*(np.linalg.norm(rows[:,[column,column+4,column+8]],axis=1)*shrink)[:,None]
        new[:,7]=middle+(height-middle)*shrink
        rows[ground]=new[ground]
        models[index]=(kind,mesh,rows[~ground|(shrink>.5)])

def leaf_fall(local,count,radius):
    """Curled fallen leaves. Small clumps follow the local terrain plane."""
    m=Model()
    r=local.uniform
    for i in range(count):
        angle=r(0,tau)
        start=rad(r(0,tau))*radius*np.sqrt(r())
        t=np.linspace(-.5,.5,4)[:,None,None]
        w=np.array([-.5,0.,.5])[None,:,None]
        size=r(.075,.185)
        tile=int(local.choice([4,5,6,7,8,12,13]))
        p=start+size*(t*rad(angle)+w*r(.34,.66)*rad(angle+np.pi/2))
        p+=up*size*(t*t*r(-.10,.32)+w*w*r(.07,.27)+t*w*r(-.21,.21))
        p[:,:,1]+=.004-p[:,:,1].min()
        n=unit(np.cross(np.gradient(p,axis=0),np.gradient(p,axis=1)))
        uv=np.stack(np.meshgrid(.5+.976*w.ravel(),.50-.976*t.ravel()),2)
        value=r(.39,.99)
        tint=value*np.array([.94,r(.62,.95),r(.42,.80)])
        m.grid(p,n,(uv+[tile%4,tile//4])/4,np.r_[tint,0.])
    return m

def drift(local,count,reach,stem=True):
    """Small dead leaves caught around the foot of a plant or a trunk.

    They lie thickest at the stem, where some lean on it, and hide the line
    where it enters the soil. The innermost are the darkest: little light
    gets under the plant above them. Without a stem they lie loose and flat.
    """
    m=Model()
    r=local.uniform
    for i in range(count):
        out=reach*(r() if stem else np.sqrt(r()))
        size=r(.040,.105)
        angle,bearing=r(0,tau),r(0,tau)
        close=np.exp(-(out/.085)**2) if stem else 0.
        t=np.linspace(-.5,.5,3)[:,None,None]
        w=np.array([-.5,0.,.5])[None,:,None]
        # Tip a leaf up against the stem, or lay it nearly flat further out.
        rise=r(.35,1.15)*close+r(-.16,.16)
        along=-rad(bearing)*np.cos(rise)+up*np.sin(rise) if close>.3 else rad(angle)*np.cos(rise)+up*np.sin(rise)
        across=unit(np.cross(along,up))*np.cos(r(-.3,.3))
        p=rad(bearing)*out+size*(t*along+w*r(.42,.74)*across)
        p=p+up*size*(t*t*r(-.05,.5)+w*w*r(.05,.45)+t*w*r(-.25,.25))
        p[:,:,1]+=r(.001,.010)+.022*close*r()-p[:,:,1].min()
        n=unit(np.cross(np.gradient(p,axis=0),np.gradient(p,axis=1)))
        n=np.where(n[:,:,1:2]<0,-n,n)
        tile=int(local.choice([4,5,6,7,8,12,13]))
        uv=np.stack(np.meshgrid(.5+.976*w.ravel(),.50-.976*t.ravel()),2)
        hue=np.array([[1.,.98,.86],[.88,.80,.72],[.84,.92,1.],[.95,1.18,.72]])[local.choice(4,p=[.34,.36,.22,.08])]
        shade=.34+.66*np.clip(out/.24,0,1) if stem else .92
        m.grid(p,n,(uv+[tile%4,tile//4])/4,np.r_[r(.34,.92)*shade*hue,0.])
    return m

def scan(asset):
    """Unpack the static, single-material Poly Haven glTF primitives.

    Each rock has its own local origin. Deliberately ignore the translations
    used to lay out the six specimens on the catalogue's display grid.
    """
    folder=src/asset
    doc=json.loads((folder/(asset+'.gltf')).read_bytes())
    raw=(folder/(asset+'.bin')).read_bytes()
    def read_channel(index):
        a=doc['accessors'][index]
        v=doc['bufferViews'][a['bufferView']]
        dtype={5123:'<u2',5125:'<u4',5126:'<f4'}[a['componentType']]
        channels={'SCALAR':1,'VEC2':2,'VEC3':3}[a['type']]
        assert v['buffer']==0 and 'byteStride' not in v
        return np.frombuffer(raw,dtype,count=a['count']*channels,
            offset=v.get('byteOffset',0)+a.get('byteOffset',0)).reshape(-1,channels)
    # UE expects tangent normals with DirectX Y. Pack the source occlusion
    # and roughness maps into a single linear texture alongside the albedo.
    base=folder/'textures'
    normal=cv2.imread(str(next(base.glob('*nor_gl*'))))
    normal[:,:,1]=255-normal[:,:,1]
    cv2.imwrite(str(out/(asset+'_nor_dx.png')),normal)
    arm=next(base.glob('*arm*'),None)
    if arm:
        orm=cv2.imread(str(arm))
    else:
        orm=np.full_like(normal,255)
        orm[:,:,1]=cv2.imread(str(next(base.glob('*rough*'))),0)
    foliage=asset in river_grove.PLANTS
    if foliage:
        # Preserve thin stalks through texture filtering. The original
        # linear AO can be baked into the otherwise unlit colour source.
        rgb=cv2.imread(str(next(base.glob('*diff*'))))
        alpha=cv2.imread(str(next(base.glob('*alpha*'))),0)
        rgb=np.uint8(rgb*(.68+.32*orm[:,:,2:3]/255.))
        cv2.imwrite(str(out/(asset+'_leaf.png')),np.dstack([rgb,alpha]))
    else:
        cv2.imwrite(str(out/(asset+'_orm.png')),orm)
    for mesh in doc['meshes']:
        part,=mesh['primitives']
        a=part['attributes']
        m=Model()
        m.p=read_channel(a['POSITION'])
        m.n=read_channel(a['NORMAL'])
        m.uv=read_channel(a['TEXCOORD_0'])
        m.f=read_channel(part['indices']).astype('i').reshape(-1,3)
        m.color=np.ones((len(m.p),4))
        if foliage:
            # Relative height provides root occlusion and pins stems in wind.
            age=np.clip(m.p[:,1]/max(.01,m.p[:,1].max()),0,1)
            m.color[:,:3]=.53+.47*np.sqrt(age[:,None])
            m.color[:,3]=age**1.45*min(1.,m.p[:,1].max()*3.8)
        yield m

def riverbank(add,colony,segments,kd):
    """Build shoreline outcrops, nurse logs and accumulated leaf litter.

    Work from the actual intersections of water and terrain. Parent boulders
    set the scale of the debris around them. Keep the walking route clear.
    """
    gen=np.random.default_rng(seed+3047)
    r=gen.uniform
    def dry(x,z):
        i,j=np.clip(((np.array([x,z])+192)/1.5).astype(int),0,255)
        return floor_at(x,z)>water[j,i]+.01
    def clear(x,z):
        return ((abs(x-spawn[0])>1.24)|(z<spawn[2]-1.78)|(z>spawn[2]+6.)) & (np.hypot(x-spawn[0],z-spawn[2])>1.65)
    # Leave gaps along the shoal, especially at the water entry points.
    line=segments.mean(1)
    x,y,z=line.T
    near=np.hypot(x-spawn[0],z-spawn[2])<34
    live=(r(0,1,len(x))<np.where(near,.49,.092))&clear(x,z)
    parent=line[live]
    size=r(.24,.91,len(parent))
    # A few larger buttresses give the cut bank a distinct silhouette.
    shelf=np.array([[-3.,-10.1,1.31],[.68,-9.85,.98],[2.17,-9.69,.61],
        [6.21,-9.61,.85],[9.19,-10.45,1.24],[10.1,-9.62,.81],
        [11.1,-3.25,.77],[4.6,-3.48,.58],[4.73,1.05,.75],[10.26,2.74,.81]])
    sx,sz,ss=shelf.T
    parent=np.vstack([parent,np.stack([sx,floor_at(sx,sz),sz],1)])
    size=np.r_[size,ss]
    x,_,z=np.repeat(parent,6,axis=0).T
    scale=np.repeat(size,6)
    angle=r(0,tau,len(x))
    reach=scale*r(.65,1.72,len(x))
    reach[::6]=0
    x=x+reach*np.sin(angle)
    z=z+reach*np.cos(angle)
    scale[reach>0]*=r(.095,.52,np.count_nonzero(reach))
    keep=clear(x,z)
    x,z,s=x[keep],z[keep],scale[keep]
    for m,ix in zip(scan('rock_moss_set_01'),np.array_split(gen.permutation(len(x)),6)):
        a,b,c=x[ix],z[ix],s[ix]
        add('rock_moss_set_01',m,a,floor_at(a,b)-.135*c,b,r(0,tau,len(ix)),c,c*r(.76,1.18,len(ix)),c,.43)
    # A log seated along the far shelf, one at the near waterline, and
    # another beneath the gallery. Scans stay outside the starting lane.
    for kind,layout in [
        ('dead_tree_trunk_02',[(3.35,-10.35,.13,1.08),(11.02,-2.46,-.34,.84),
                               (2.04,1.92,-1.23,.92),(-2.8,-9.9,-.36,.92),(13.,6.9,.84,1.13)]),
        ('tree_stump_01',[(4.29,-.79,-.4,.94),(9.72,1.53,2.6,1.14),
                          (2.01,-10.5,0.,1.46),(-.55,-9.6,1.3,1.42),(11.,-2.26,.3,1.03)])]:
        x,z,a,s=np.array(layout).T
        add(kind,next(scan(kind)),x,floor_at(x,z)-.037*s,z,a,s,s,s,.47)
    # Moisture and shelter under the boulders favour broad-leaved plants.
    x,_,z=np.repeat(parent,5,axis=0).T
    x=x+gen.normal(0,.79,len(x))
    z=z+gen.normal(0,.79,len(z))
    keep=dry(x,z)&clear(x,z)
    x,z=x[keep],z[keep]
    colony('herb',x,z,floor_at(x,z),r(.32,1.29,len(x)))
    # Fallen material follows tree density. Higher resolution only in the
    # home grove, where players are within arm's length of the ground.
    for count,radius in [(5,.23),(3,.14),(7,.32)]:
        x,z=r(-24,24,(2,2800))+spawn[[0,2],None]
        d,idx=kd.query(np.stack([x,z],1))
        keep=dry(x,z)&(d>trees[idx,3])&(r(0,1,len(x))<.36+.51*np.exp(-d*.44))
        x,z=x[keep],z[keep]
        s=r(.61,1.21,len(x))
        add('litter',leaf_fall(gen,count,radius),x,floor_at(x,z),z,r(0,tau,len(x)),s,s,s,.06)

def build():
    atlas()
    # Periodic, anisotropic capillary waves, scrolled in two directions.
    ripples=np.random.default_rng(265)
    field=np.zeros((512,512))
    for freq,gain in [(5,1.),(11,.49),(21,.29),(45,.12),(90,.045)]:
        w=gaussian_filter(ripples.normal(size=field.shape),(256/freq,62/freq),mode='wrap')
        field+=w/w.std()*gain
    deriv=[(np.roll(field,-1,axis=j)-np.roll(field,1,axis=j)) for j in (1,0)]
    surf=unit(np.stack([deriv[0],deriv[1]*1.8,np.ones_like(field)],2))
    cv2.imwrite(str(out/'Ripples.png'),np.uint8((surf[:,:,::-1]*.5+.5)*255))
    data=io.BytesIO()
    def integer(x):data.write(struct.pack('<I',x))
    def emit(buf):
        integer(len(buf))
        data.write(buf)
    def array(a,dt='<f4'):emit(np.asarray(a,dtype=dt).tobytes())
    integer(seed)
    for values in [spawn,soil,water,trees]:array(values)
    dz,dx=np.gradient(gaussian_filter(height,.52),1.5)
    norm=unit(np.stack([-dx,np.ones_like(dx),-dz],2))
    dz,dx=np.gradient(gaussian_filter(soil,.8),.5)
    fine=unit(np.stack([-dx,np.ones_like(dx),-dz],2))
    bank=distance_transform_edt(np.pad(water< -100,((0,1),(0,1)),mode='edge'))
    kd=cKDTree(trees[:,[0,2]])
    shades=np.stack([*norm.transpose(2,0,1),np.clip(1.-bank*.63,0,1),np.clip((.92-norm[:,:,1])*3,0,1)])
    for p,f in tiles():
        x,z=np.rint(p[:,[0,2]]/.5+384).astype(int).T
        ao=np.ones(len(p))
        colors=np.stack([np.clip(1.-sample_triangles(bank,p[:,0],p[:,2])*.63,0,1),np.clip((.92-fine[z,x,1])*3,0,1),ao,ao],1)
        p,n,colors,f=plot_ground(*tile_edges(p,fine[z,x],colors,f),shades,kd)
        array(p);array(n);array(colors);array(f,'<i4')
    # Consolidate coincident river corners and smooth their lighting across
    # cells while keeping the water levels used by the swimmer unchanged.
    points=river[0].copy()
    x,z=np.rint(points[:,[0,2]]/1.5+128).astype(int).T
    levels=np.zeros_like(height)
    counts=np.zeros_like(height)
    np.add.at(levels,(z,x),points[:,1])
    np.add.at(counts,(z,x),1.)
    surface=gaussian_filter(levels,.75)/np.maximum(.00001,gaussian_filter(counts,.75))
    level=levels[z,x]/counts[z,x]
    points[:,1]=level+np.clip(surface[z,x]-level,-.061,.061)
    # Extend the *rendered* surface a few metres under the bank. The
    # original 256x256 water cells used for movement are never changed.
    levels[z,x]=points[:,1]
    reach,nearest=distance_transform_edt(counts==0,return_indices=True)
    levels=levels[tuple(nearest)]
    def water_at(x,z):
        return sample_triangles(levels,x,z)
    river[0]=points
    # Trace the waterline against the actual terrain triangles, including
    # slopes inside wet cells that the land-only scatter cannot reach.
    wet_depth=(points[:,1]-height[z,x]).reshape(-1,3)
    shore=(wet_depth.min(1)<0)&(wet_depth.max(1)>0)
    pos=points.reshape(-1,3,3)[shore]
    depth=wet_depth[shore]
    crossed=(depth>0)!=(np.roll(depth,1,axis=1)>0)
    weight=depth[crossed]/(depth[crossed]-np.roll(depth,1,axis=1)[crossed])
    ends=pos[crossed]+(np.roll(pos,1,axis=1)[crossed]-pos[crossed])*weight[:,None]
    segments=ends.reshape(-1,2,3)
    river[5]=river[5].copy()
    river[5][:,2]=wet_depth.ravel()
    river[1]=np.tile(up,(len(points),1))
    for i,a in enumerate(river):array(a,'<i4' if i==3 else '<f4')
    models=[]
    def add(kind,mesh,x,y,z,rotation,sx,sy,sz,conform=0):
        rows=np.zeros((len(x),16))
        co,si=np.cos(rotation),np.sin(rotation)
        rows[:,0]=co*sx;rows[:,2]=si*sz;rows[:,3]=x;rows[:,5]=sy;rows[:,7]=y
        rows[:,8]=-si*sx;rows[:,10]=co*sz;rows[:,11]=z;rows[:,12:]=1
        if conform:
            # Align a full orthonormal basis to the terrain. Sampling just
            # above and below the centre keeps leaves on each triangle.
            e=conform
            normal=unit(np.stack([floor_at(x-e,z)-floor_at(x+e,z),
                np.full(len(x),2*e),floor_at(x,z-e)-floor_at(x,z+e)],1))
            axis=unit(np.cross(normal,np.stack([si,np.zeros(len(x)),co],1)))
            rows[:,[0,4,8]]=axis*np.asarray(sx)[:,None]
            rows[:,[1,5,9]]=normal*np.asarray(sy)[:,None]
            rows[:,[2,6,10]]=np.cross(axis,normal)*np.asarray(sz)[:,None]
        # A shelf and the surrounding ground use different support planes
        # but can share the very same instanced mesh and material.
        if models and models[-1][1] is mesh and models[-1][0]==kind:
            models[-1]=(kind,mesh,np.vstack((models[-1][2],rows)))
        else:
            models.append((kind,mesh,rows))
    scanned.textures(out)
    grove=scanned.Grove(Model)
    for asset in ('fern_02','rock_moss_set_02','dead_tree_trunk_02'): grove.meshes[asset,'scan']=list(scan(asset))
    plant_rng=np.random.default_rng(seed+4409)
    card_rng=np.random.default_rng(seed+5081)
    def lit(kind,x,z):
        """Grass and thin shoots need light. They grow along the river and in
        gaps between the crowns. On the dark forest floor most of them stand
        by a trunk, where the soil is deep."""
        i,j=np.clip((np.array([x,z])/1.5+128).astype(int),0,255)
        river=np.exp(-bank[j,i]/4.6)
        away,tree=kd.query(np.stack([x,z],1))
        gap=np.clip((away-trees[tree,3]-3.2)/2.6,0,1)
        near=np.exp(-(away-trees[tree,3]).clip(0)/1.5)
        low,open_,glade,foot={'shoot':(.08,.62,.20,.42),'tuft':(.13,.85,.26,.36),'grass':(.16,.86,.30,.30)}[kind]
        return card_rng.random(len(x))<low+open_*river+glade*gap+foot*near
    def colony(kind,x,z,y,size):
        # Neighbours are of one species. It changes over some ten metres.
        r=plant_rng.uniform
        field=np.sin(.31*x+1.7*np.sin(.17*z))+np.sin(.27*z-.12*x)+r(-.35,.35,len(x))
        # Scan, where it grows, how many of its variants to use, size, how
        # far it sinks into the soil and its part name in the grove.
        every=np.ones(len(x),bool)
        species={'shrub':[('shrub_01',every,3,.72,.012,'leaves')],
                 'herb':[('calathea_orbifolia_01',field<-.15,3,1.25,.012,'leaves'),
                         ('anthurium_botany_01',field>=-.15,4,1.3,.012,'leaves')],
                 'fern':[('fern_02',every,4,1.45,.02,'scan')],
                 'stone':[('rock_moss_set_02',every,7,1.,.24,'scan')],
                 'log':[('dead_tree_trunk_02',every,1,.8,.05,'scan')]}[kind]
        for asset,here,count,full,sink,part in species:
            spot=np.flatnonzero(here)
            for variant,some in enumerate(np.array_split(plant_rng.permutation(spot),count)):
                s=size[some]*full
                lean=0. if kind in ('stone','log') else r(0,.16,len(s))
                yaw,towards=r(0,tau,(2,len(s)))
                if kind=='log':
                    # A log near a tree lies alongside it. End on, it would
                    # run into the trunk and look sawn off.
                    away,tree=kd.query(np.stack([x[some],z[some]],1))
                    along=np.arctan2(x[some]-trees[tree,0],z[some]-trees[tree,2])+r(-.3,.3,len(s))
                    yaw=np.where(away<trees[tree,3]+2.6*s,along+np.pi*(yaw>np.pi),yaw)
                grove.place(asset,part,variant,x[some],y[some]-sink*s,z[some],yaw,s,lean,towards,stretch=r(.8,1.2,len(s)))
    # Keep tree variation independent of changes to ground scatter.
    tree_rng=np.random.default_rng(seed+22)
    axes,bores,bark={},{},{}
    for small in [True,False]:
        group=np.flatnonzero((every_tree[:,4]<10)==small)
        for idx,part in enumerate(np.array_split(tree_rng.permutation(group),4 if small else 10)):
            # Every tree keeps the shape and turn it had among all of them.
            rot=tree_rng.uniform(0,tau,len(part))
            here=np.isin(part,kept)
            part,rot=part[here],rot[here]
            x,y,z,r,h,top=every_tree[part].T
            size=r/(.23 if small else .72)
            *parts,centre=canopy.tree(Model,small,idx,seed)
            for k,m in zip(['trunk','root','creeper','limb'],parts):
                if m.p: add(k,m,x,y,z,rot,size,h/(5 if small else 20),size)
            rows=next(rows for k,m,rows in models if m is parts[0])
            canopy.crowns(grove,rows,small,idx,centre,5. if small else 20.,seed)
            for i,row in zip(np.searchsorted(kept,part),rows):
                axes[i]=lambda level,m=row[:12].reshape(3,4),c=centre: m[:,:3]@c((level-m[1,3])/m[1,1])+m[:,3]
                bores[i]=lambda level,m=row,r=every_tree[kept[i],3]: r*np.interp((level-m[7])/m[5]*(4. if small else 1.),*canopy.girth)
                bark[i]=canopy.species[small][idx][1]
    shapes,limbs=boughs.grow(Model,lambda kind,mesh,rows:models.append((kind,mesh,rows)),grove,trees,giant[kept],axes,bores,bark,seed,floor_at)
    nesting=nests.plant(Model,shapes,limbs,trees,floor_at,boughs.foliage,seed)
    # Preserve the 1337 valley's understory beneath the new trees.
    if seed==1337:
        rng.bit_generator.state=dict(bit_generator='PCG64',has_uint32=1,uinteger=4162517771,
            state=dict(state=110624105660390999494539560828066633622,inc=57444059933479602987059412884031907751))
    # Coherent patches separated by walkable openings, with river stones
    # on the banks. The player can still reach each original trunk.
    local=np.random.default_rng(seed+705)
    for kind,num,lo,hi in [('fern',36000,.44,1.45),('shrub',20200,.62,1.67),('herb',39000,.36,1.31),
                            ('tuft',155000,.37,1.12),('grass',95000,.45,1.32),('litter',36000,.52,1.1),
                            ('stone',32000,.054,.46),('log',2800,.59,1.15)]:
        x,z=rand(-191,191,(2,num))
        i,j=(x/1.5+128).astype(int),(z/1.5+128).astype(int)
        y=floor_at(x,z)
        d,idx=kd.query(np.stack([x,z],1))
        patch=.48+.23*np.sin(.69*x+1.4*np.sin(.28*z))+.22*np.cos(z*.81+.6*np.sin(x))+.16*np.sin(x*1.57+z*.6)
        probability=.35+.58*patch
        if kind=='stone': probability=.13+.77*(bank[j,i]<1.6)+.23*(norm[j,i,1]<.93)
        if kind=='log':probability=.24
        if kind=='litter':probability=.52
        keep=(y>water[j,i]+(-.22 if kind=='stone' else .015))&(d>trees[idx,3]+.04)&(rng.random(num)<probability)
        if kind in ('log','shrub','herb','fern','stone'):
            keep &= (np.hypot(x-spawn[0],z-spawn[2])>1.9)&(np.hypot(x+67.5,z-87)>1.4)
        x,y,z=x[keep],y[keep],z[keep]
        for variant,subset in enumerate(np.array_split(np.arange(len(x)),3)):
            sizes=rand(lo,hi,len(subset))
            angle=rand(0,tau,len(subset))
            stretch=rand(.77,1.23,len(subset))
            if kind in ('shrub','herb','fern','stone','log'):
                colony(kind,x[subset],z[subset],y[subset],sizes)
            elif kind=='litter':
                m=leaf_fall(local,8,.28)
                add(kind,m,x[subset],y[subset],z[subset],angle,sizes,sizes,sizes,.08)
            else:
                here=lit(kind,x[subset],z[subset])
                add(kind,understory(kind),x[subset][here],(y[subset]-.016*sizes)[here],z[subset][here],angle[here],
                    sizes[here],(sizes*stretch)[here],sizes[here])
    # Drift lines of small stones, reeds and damp foliage break up the bank.
    edge=np.argwhere((bank>0)&(bank<1.65))
    for kind,count,scale in [('stone',9,.34),('tuft',7,.92),('fern',2,.77),('herb',2,.72)]:
        j,i=np.repeat(edge,count,axis=0).T
        x=i*1.5-192+rand(-1.8,1.8,len(i))
        z=j*1.5-192+rand(-1.8,1.8,len(i))
        y=floor_at(x,z)
        wi,wj=np.clip((np.array([x,z])/1.5+128).astype(int),0,255)
        keep=(y>water[wj,wi]-(.31 if kind=='stone' else .01))&(np.hypot(x-spawn[0],z-spawn[2])>1.36)
        keep &= (np.sin(x*.95+z*.42)+np.sin(z*2.3)+rng.normal(size=len(x))>-.42)
        x,y,z=x[keep],y[keep],z[keep]
        sizes=rand(.28,1.61,len(x))*scale
        if kind!='tuft': colony(kind,x,z,y,sizes*1.1)
        else: add(kind,understory(kind),x,y-.05*sizes,z,rand(0,tau,len(x)),sizes,sizes*.81,sizes)
    # Woodland sorrel and new shoots grow in pockets along each light gap.
    for kind,size in [('herb',.34),('grass',.83),('fern',.47)]:
        x,z=rand(-191.,191.,(2,11800))
        x=np.repeat(x,7)+rng.normal(size=len(x)*7)*.65
        z=np.repeat(z,7)+rng.normal(size=len(z)*7)*.65
        y=floor_at(x,z)
        wi,wj=np.clip((np.array([x,z])/1.5+128).astype(int),0,255)
        live=(y>water[wj,wi]) & (np.hypot(x-spawn[0],z-spawn[2])>1.1)
        x,y,z=x[live],y[live],z[live]
        s=rand(.5,1.65,len(x))*size
        turn=rand(0,tau,len(x))
        here=lit('shoot',x,z)
        add('shoot',understory(kind),x[here],(y-.025*s)[here],z[here],turn[here],s[here],s[here],s[here])
    # Build uneven patches of river cobbles and sedges on both sides of the
    # exact shoreline. Do this last so the other vegetation keeps its seed.
    for kind,count in [('stone',5),('grass',5),('fern',1)]:
        left,right=np.repeat(segments,count,axis=0).transpose(1,0,2)
        sample=left+(right-left)*rand(0,1,(len(left),1))
        x,y,z=sample.T
        x=x+rng.normal(0,.32,len(x))
        z=z+rng.normal(0,.32,len(z))
        ground_y=floor_at(x,z)
        above=ground_y-y
        cover=.55+.27*np.sin(x*1.75+.74*z)+.26*np.cos(z*.97+x*.56)
        keep=(rand(0,1,len(x))<cover)&(above<.48)&(above>(-.22 if kind=='stone' else .013))
        x,y,z=x[keep],ground_y[keep],z[keep]
        if kind=='stone': colony(kind,x,z,y,rand(.21,.79,len(x))**2)
        elif kind=='fern': colony(kind,x,z,y,rand(.45,1.48,len(x))*.68)
        else:
            scale=rand(.45,1.48,len(x))*1.1
            add(kind,understory(kind),x,y-scale*.04,z,rand(0,tau,len(x)),scale,scale,scale)

    canopy.midstorey(Model,add,grove,seed,floor_at,bank,spawn,kd,trees,water)
    canopy.backdrop(Model,add,grove,seed,wide_at)
    riverbank(add,colony,segments,kd)
    river_grove.populate(add,scan,seed,spawn,trees,kd,segments,floor_at,water_at,water)
    land.rocks(terrain,scan,add)
    def dry(x,z):
        i,j=np.clip((np.array([x,z])/1.5+128).astype(int),0,255)
        y=floor_at(x,z)
        return np.where(y>water[j,i]+.03,y,-1000.)
    land.greens(terrain,colony,dry)
    one=np.ones(1)
    add('falls',land.veils(Model,terrain),0*one,0*one,0*one,0*one,one,one,one)
    kibale.populate(Model,add,grove,models,seed,spawn,trees,surface_at,out)
    grove.finish(models)
    found.plant(Model,add,models,out,trees,axes,bores,seed,spawn,floor_at,water,bank,(*kibale.origin+kibale.extent/2,kibale.extent/2))
    land.clear(models,terrain)
    settle(models,add,trees,water)
    lay_leaves(models)
    river_grove.shore_map(out,models,water_at,reach,sample_triangles)
    river_grove.land_map(out,wide_at,kibale.macro)
    inside=np.maximum(abs(terrain['x']),abs(terrain['z']))<=192
    gravel=np.clip(1.-np.maximum(0,terrain['channel'])*.42,0,1)
    gravel[inside]=np.clip(1.-sample_triangles(bank,terrain['x'][inside],terrain['z'][inside])*.63,0,1)
    land.paint(terrain,out,gravel)
    land.reliefs(out,root/'assets/forest')
    land.spray(out)
    # Ground contact shadows under stones, plants and wood at 9.4 cm per texel.
    # A narrow part seats the stem, a wide one is the shade of its leaves.
    side=4096
    shade=np.zeros((side,side),np.float32)
    for kind,_,rows in models:
        kind={'rock_moss_set_01':'stone','rock_moss_set_02':'stone',
              'shrub_01_leaves':'shrub','calathea_orbifolia_01_leaves':'herb','anthurium_botany_01_leaves':'herb',
              'nettle_plant':'herb','periwinkle_plant':'herb','ms_taro':'herb','ms_ginger':'herb','ms_palm':'shrub',
              'ms_leather':'fern','ms_silver':'fern','ms_rotten':'log','ms_termite':'stone',
              'rock_face_02':'stone','root_cluster_01':'shrub','fern_02':'fern',
              'dry_branches_medium_01':'litter','dead_tree_trunk_02':'log','tree_stump_01':'shrub'}.get(kind,kind)
        if kind not in ('stone','shrub','fern','herb','log','litter'): continue
        for t in ([-1.,-.55,0.,.55,1.] if kind=='log' else [0.]):
            uv=rows[:,[3,11]]+t*rows[:,[0,8]]
            i,j=np.floor((uv+192.)*(side/384.)).astype(int).T
            s=np.hypot(rows[:,0],rows[:,8])
            mass=s**2*(84. if kind=='stone' else 6.2 if kind=='log' else 1.16 if kind=='litter' else 9.)
            np.add.at(shade,(j.clip(0,side-1),i.clip(0,side-1)),mass)
    ao=.16*gaussian_filter(shade,1.)+.56*gaussian_filter(shade,2.)+.28*gaussian_filter(shade,5.6)
    # Trees shade the soil around them for some metres.
    x,z=np.meshgrid(*2*[(np.arange(1024)+.5)*.375-192])
    d,idx=kd.query(np.stack([x.ravel(),z.ravel()],1))
    dim=cv2.resize(np.clip(.43+(d-trees[idx,3])*.24,.4,1.).reshape(x.shape),(side,side))
    cv2.imwrite(str(out/'Contacts.png'),np.uint8(np.clip(255*np.exp(-1.5*ao),65,255)*dim))
    wanted={kind:[] for row in floor_plants.plan for kind,_,_ in row}
    for kind,m,_ in models:
        if kind in wanted: wanted[kind].append(m.arrays())
    floor_plants.sheet(out,wanted)
    integer(len(models))
    for kind,m,rows in models:
        if not np.isfinite(rows).all():raise ValueError(f'Invalid {kind} transform')
        emit(kind.encode())
        for i,a in enumerate(m.arrays()):array(a,'<i4' if i==3 else '<f4')
        integer(1);array(rows)
    emit(flight)
    # The centre lines and radii of the limbs, for climbing and walking.
    # The forks of each limb follow as limbs of their own.
    whole=sum(shapes,[])
    high=lambda p:p[1]-floor_at(p[0:1],p[2:3])[0]>4.
    side=[(k,line) for k,bough in enumerate(whole) for line in bough.forks]
    for j,(k,line) in enumerate(side): limbs+=[(tree,len(whole)+j,m) for tree,shape,m in limbs if shape==k and high(line[-1,:3]@m[:,:3].T+m[:,3])]
    integer(len(whole)+len(side))
    for bough in whole: array(bough.line)
    for _,line in side: array(line)
    array([tree for tree,_,_ in limbs],'<i4')
    array([shape for _,shape,_ in limbs],'<i4')
    array(np.array([m for _,_,m in limbs]).reshape(-1,12))
    # Living branches on some of the limbs that a chimp bends into a nest.
    nests.write(*nesting,integer,emit,array)
    raw=data.getvalue()
    with (out/'scene.bin').open('wb') as f:
        f.write(struct.pack('<I',len(raw))+zlib.compress(raw,2))
    print(len(trees),'trees,',int(giant.sum()),'giants,',len(limbs),'limbs')
    print(len(models),'prototypes',sum(len(rows) for _,_,rows in models),'instances',len(raw),'bytes')
if __name__=='__main__':build()



