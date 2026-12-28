"""Butterflies, frogs and spiders in webs, see CREDITS.md.

The meshes stand still here. The materials in Critters.inl move them, so they
cost no time on the CPU. A frame in this file has X across the animal, Y up
and Z ahead. Vertex alpha tells the material what may move.
"""
import zipfile
import cv2
import numpy as np
from scipy.ndimage import distance_transform_edt
from scipy.spatial import cKDTree
import found

tau=2*np.pi
# Wingspans in cm of the butterflies on the two scanned sheets, by the pixel
# in the middle of the thorax. A little larger than life, to be seen.
sheets={'butterflies_umomcd0la*':[(2677,135,1082,1023,3218),(280,140,1047,1047,807),(2736,1388,935,1269,3207),
                                (221,1513,1243,885,848),(236,2756,1259,1170,869),(2589,2954,1221,1029,3206)],
        'butterflies_umomcddla*':[(434,145,908,614,890),(2785,162,659,501,3120),(2571,915,1046,880,3108),(426,1019,996,691,921),
                                (2474,1968,1303,893,3118),(459,1989,1029,782,979),(2410,3072,1315,880,3070),(370,3076,1306,877,1016)]}
pixel=.0095/100 # metres
hinge=.0022    # half the width of a body, also in Critters.inl


def butterflies(Model,out):
    """One mesh for each butterfly: a strip for the body and two wings."""
    meshes,atlas=[],[]
    for row,(name,boxes) in enumerate(sheets.items()):
        path,=found.source.glob(name)
        pack=zipfile.ZipFile(path)
        def image(end): return cv2.imdecode(np.frombuffer(pack.read(next(n for n in pack.namelist() if n.endswith(end))),'u1'),1)
        color,mask=image('BaseColor.jpg'),image('Opacity.jpg')[:,:,:1]
        # Bleed the colour outward, or distant wings get a pale rim.
        solid=mask>200
        near=color*solid
        for size in (161,41,9):
            weight=cv2.blur(solid.astype(np.float32),(size,size))[:,:,None]
            blur=cv2.blur((color*solid).astype(np.float32),(size,size))/np.maximum(weight,1e-6)
            near=np.where(~solid&(weight>.004),blur,near)
        near=near.astype(np.uint8)
        atlas.append(cv2.resize(np.dstack([near,mask]),(2048,2048),interpolation=cv2.INTER_AREA))
        for x,y,w,h,middle in boxes:
            half=max(middle-x,x+w-middle)*pixel
            span=np.array([-1,-.72,-.45,-.2,.2,.45,.72,1])*half
            span[3:5]=-hinge,hinge
            for sit in (0.,1.):
                m=Model()
                u,v=np.meshgrid(span,np.linspace(0,1,5))
                p=np.stack([u,0*u,(.5-v)*h*pixel],2)
                # The sheet shows them from above: right of the picture is +X
                # turned over, because X points left when Z is ahead.
                uv=np.stack([((middle-u/pixel)/4096+row)/2,(y+v*h)/4096],2)
                m.grid(p,np.broadcast_to((0.,1.,0.),p.shape),uv,np.array([1.,1.,1.,sit]))
                meshes.append((sit,m))
    cv2.imwrite(str(out/'ms_butterfly_leaf.png'),np.hstack(atlas))
    return meshes


def animal(Model,out,asset,pattern,triangles,shape):
    """A scanned animal in its rest pose, as a closed coloured mesh."""
    path,=found.source.glob(pattern)
    raw=path.read_bytes()
    if path.suffix=='.zip':
        pack=zipfile.ZipFile(path)
        raw=pack.read(next(n for n in pack.namelist() if n.endswith('.glb')))
    doc,raw=found.glb(raw)
    # Some files hold small helper shapes besides the animal.
    meshes=[m for m in found.geometry(doc,raw) if len(m[2])>100]
    start=np.cumsum([0]+[len(m[0]) for m in meshes])
    p,uv=np.vstack([m[0] for m in meshes]),np.vstack([m[1] for m in meshes])
    f=np.vstack([m[2]+k for m,k in zip(meshes,start)]).astype(np.uint32)
    color=cv2.resize(found.picture(doc,raw,-1),(1024,1024),interpolation=cv2.INTER_AREA)
    cv2.imwrite(str(out/(asset+'_leaf.png')),np.dstack([color,np.full((1024,1024),255,np.uint8)]))
    return found.shaped(Model,asset,shape(p),uv,f,min(1.,triangles/len(f)))


def web(Model,out):
    """An orb web one metre across, with the threads that hold it."""
    n=1024
    image=np.zeros((n*2,n*2),np.uint8)
    rng=np.random.default_rng(5)
    hub=np.array([n,n*.86])
    spokes=np.sort((np.arange(26)+rng.uniform(-.3,.3,26))/26*tau)
    reach=n*(.56+.05*np.cos(2*spokes+1)+rng.uniform(-.012,.012,26))
    ends=hub+np.c_[np.cos(spokes),np.sin(spokes)]*reach[:,None]
    line=lambda a,b,v:cv2.line(image,tuple(int(k*8) for k in a),tuple(int(k*8) for k in b),int(v),1,cv2.LINE_AA,3)
    for end in ends: line(hub,end,190)
    for turn in np.arange(.13,.97,.021):
        ring=hub+(ends-hub)*turn+rng.normal(0,1.2,(26,2))
        for k in range(26):
            # Threads sag between the spokes, and some are torn.
            a,b=ring[k],ring[(k+1)%26]
            if rng.random()<.03: continue
            c=(a+b)/2+(hub-(a+b)/2)*.035
            line(a,c,150); line(c,b,150)
    frame=[(6,n*.35),(n*2-6,n*.28),(n*2-6,n*1.5),(8,n*1.62)]
    for corner in frame:
        order=np.argsort(np.hypot(*(ends-corner).T))[:4]
        knot=ends[order].mean(0)*.55+np.array(corner)*.45
        line(corner,knot,235)
        for k in order: line(knot,ends[k],205)
    for k in range(26): line(ends[k],ends[(k+1)%26],190)
    cv2.imwrite(str(out/'cc0_web_leaf.png'),np.dstack([np.full((n*2,n*2,3),(150,205,225),np.uint8),image]))
    m=Model()
    u,v=np.meshgrid(np.linspace(-.5,.5,7),np.linspace(.5,-.5,7))
    c=np.ones(u.shape+(4,))
    c[:,:,3]=(1-4*u*u)*(1-4*v*v)
    m.grid(np.stack([u,v,0*u],2),np.broadcast_to((0.,0.,1.),u.shape+(3,)),np.stack([u+.5,.5-v],2),c)
    return m


def posts(models,trunks,high=1.35):
    """What a web can hang from: x, y, z, radius and whether it is a stem.
    The points lie at a height above the foot of a tree or tall shrub."""
    spots=[np.c_[trunks[:,0],trunks[:,1]+high,trunks[:,2:4],np.ones(len(trunks))]]
    for kind,mesh,rows in models:
        stem=kind.endswith('_trunk') and not kind.startswith('dead')
        if not stem and kind not in ('ms_palm','ms_ginger','shrub_01_leaves'): continue
        p=np.asarray(mesh.p)
        rows=rows[np.linalg.norm(rows[:,[1,5,9]],axis=1)*p[:,1].max()>high+.2]
        for row in rows:
            at=p@row[:12].reshape(3,4)[:,:3].T
            band=at[abs(at[:,1]-high)<.25][:,[0,2]]
            wide=np.ptp(band,axis=0).max() if len(band)>5 else 9
            if stem and wide>.5: continue
            c=band.mean(0) if stem else (0,0)
            spots.append([[row[3]+c[0],row[7]+high,row[11]+c[1],.03 if stem else .12,stem]])
    return np.vstack(spots)


def animals(Model,add,models,out,trunks,rng,spawn,floor_at,water):
    r=rng.uniform
    # The river, continued under the land at the height of its nearest cell.
    river=water[tuple(distance_transform_edt(water<-100,return_indices=True)[1])]
    def level(x,z): return river[tuple(np.clip((np.array([z,x])/1.5+128).astype(int),0,255))]
    def clear(x,z): return (np.hypot(x[:,None]-trunks[:,0],z[:,None]-trunks[:,2])-trunks[:,3]).min(1)
    away=lambda x,z:np.hypot(x-spawn[0],z-spawn[2])
    # Most fly near the river and the start, where they are seen.
    kinds=butterflies(Model,out)
    rocks=[(np.asarray(mesh.p),rows[np.linalg.norm(rows[:,[1,5,9]],axis=1)>.1]) for kind,mesh,rows in models if kind.startswith('rock_moss')]
    placed=lambda p,row:p@row[:12].reshape(3,4)[:,:3].T+row[[3,7,11]]
    def stones(x,z):
        """The surface points of all rocks around a spot."""
        return np.vstack([np.empty((0,3))]+[placed(p,row) for p,rows in rocks for row in rows[np.hypot(rows[:,3]-x,rows[:,11]-z)<1.6]])
    x,z=r(-150,150,(2,5000))
    x[:700],z[:700]=spawn[0]+r(-28,28,700),spawn[2]+r(-28,28,700)
    ground=floor_at(x,z)
    over=ground-level(x,z)
    ok=np.flatnonzero((clear(x,z)>2.1)&(away(x,z)>2.5)&(over>-.6)&((over<2.2)|(r(0,1,len(x))<.25)))
    ok=ok[:420]
    x,z=x[ok],z[ok]
    y=np.maximum(ground[ok],np.where(over[ok]<0,level(x,z),-99))+r(.7,2.3,len(x))
    flying=[m for sit,m in kinds if not sit]
    for m,some in zip(flying,np.array_split(rng.permutation(len(x)),len(flying))):
        s=r(.85,1.15,len(some))
        add('ms_butterfly',m,x[some],y[some],z[some],r(0,tau,len(some)),s,s,s)
    # Others drink together on the damp soil of the bank.
    a,c=r(-160,160,(2,60000))
    a[:9000],c[:9000]=spawn[0]+r(-22,22,9000),spawn[2]+r(-22,22,9000)
    over=floor_at(a,c)-level(a,c)
    slope=abs(floor_at(a+.4,c)-floor_at(a-.4,c))+abs(floor_at(a,c+.4)-floor_at(a,c-.4))
    ok=np.flatnonzero((over>.05)&(over<.4)&(slope<.55)&(clear(a,c)>1.)&(away(a,c)>3))
    groups=[]
    for i in ok:
        if len(groups)<34 and all(np.hypot(a[i]-a[j],c[i]-c[j])>7 for j in groups): groups.append(i)
    # Low plants give way, so that the groups can be seen.
    bare=cKDTree(np.c_[a,c][groups])
    low=found.leaves+('fern_02','nettle_plant','periwinkle_plant','shrub_sorrel_01','shrub_01_leaves','calathea_orbifolia_01_leaves','anthurium_botany_01_leaves')
    for index,(kind,mesh,rows) in enumerate(models):
        if kind in low: models[index]=(kind,mesh,rows[bare.query(rows[:,[3,11]])[0]>1.])
    count=rng.integers(12,28,len(groups))
    rest=[]
    for i,many in zip(groups,count):
        rock=stones(a[i],c[i])
        for u,v in zip(a[i]+rng.normal(0,.22,many),c[i]+rng.normal(0,.22,many)):
            # On the soil, or on the rock that covers it unless that is steep.
            over=rock[np.hypot(rock[:,0]-u,rock[:,2]-v)<.05][:,1]
            soil=floor_at(np.array([u]),np.array([v]))[0]
            top=max(soil,over.max(initial=soil))
            steep=((over>top-.15)&(over<top-.045)).any()
            if top>level(u,v)+.02 and not steep: rest.append((u,top,v))
    a,high,c=np.array(rest).T
    sitting=[m for sit,m in kinds if sit]
    for m,some in zip(sitting,np.array_split(rng.permutation(len(a)),len(sitting))):
        s=r(.85,1.1,len(some))
        add('ms_butterfly',m,a[some],high[some]+.012,c[some],r(0,tau,len(some)),s,s,s,.1)
    print('Butterflies:',len(x),'flying,',len(a),'drinking in',len(groups),'groups')

    def small_white(p): return np.c_[p[:,2],p[:,1],-p[:,0]]*1.3
    white=animal(Model,out,'cc0_pieris','cc0-small-white*',1500,small_white)
    white.color=np.c_[np.ones((len(white.p),3)),np.zeros(len(white.p))]
    some=rng.permutation(len(x))[:70]
    turn=r(0,tau,70)
    add('cc0_pieris',white,x[some]+.5*np.sin(turn),y[some]+.15,z[some]+.5*np.cos(turn),turn,*np.ones((3,70)))

    # Frogs sit on the highest spot of wet rocks.
    def seated(p):
        p=np.c_[p[:,2],p[:,1],-p[:,0]]*1.25
        return p-[0,np.quantile(p[:,1],.01),0]
    frog=animal(Model,out,'cc0_frog','cc0-schlegels*',3000,seated)
    spots=[]
    for p,rows in rocks:
        size=np.linalg.norm(rows[:,[1,5,9]],axis=1)
        for row in rows[(size>.22)&(abs(rows[:,7]-level(rows[:,3],rows[:,11]))<.6)]:
            at=placed(p,row)
            top=at[np.argmax(at[:,1])]
            around=at[(np.hypot(at[:,0]-top[0],at[:,2]-top[2])<.06)&(at[:,1]>top[1]-.12)]
            if len(around)>5 and np.ptp(around[:,1])<.035 and .08<top[1]-level(*top[[0,2]])<.7 and top[1]>floor_at(top[None,0],top[None,2])[0]+.05: spots.append(top)
    spots=np.array(spots)
    spots=spots[np.argsort(away(spots[:,0],spots[:,2])*r(.2,1.,len(spots)))]
    def buried(top):
        at=stones(top[0],top[2])
        return (at[np.hypot(at[:,0]-top[0],at[:,2]-top[2])<.09][:,1]>top[1]+.01).any()
    chosen=[]
    for p in spots:
        if len(chosen)<90 and all(np.hypot(p[0]-q[0],p[2]-q[2])>2.5 for q in chosen) and not buried(p): chosen.append(p)
    p=np.array(chosen)
    s=r(.8,1.15,len(p))
    print('Frogs:',len(p))
    add('cc0_frog',frog,p[:,0],p[:,1]-.004,p[:,2],r(0,tau,len(p)),s,s,s)

    # Webs hang between a stem and another stem or a tall shrub.
    p=posts(models,trunks)
    i,j=np.triu_indices(len(p),1)
    gap=np.hypot(p[i,0]-p[j,0],p[i,2]-p[j,2])-p[i,3]-p[j,3]
    ok=(gap>.8)&(gap<1.9)&(abs(p[i,1]-p[j,1])<.5)&(p[i,4]+p[j,4]>0)
    i,j,gap=i[ok],j[ok],gap[ok]
    way=(p[j]-p[i])[:,[0,2]]
    way/=np.linalg.norm(way,axis=1)[:,None]
    x,z=(p[i][:,[0,2]]+way*(p[i,3]+gap/2)[:,None]).T
    # Young trees also grow high up on limbs, out of sight.
    low=p[i,1]<floor_at(x,z)+3
    order=np.argsort(away(x,z)*r(.3,1.,len(x)))
    chosen=[]
    for k in order[low[order]]:
        if len(chosen)<60 and all(np.hypot(x[k]-x[q],z[k]-z[q])>4 for q in chosen): chosen.append(k)
    x,z,gap,way=x[chosen],z[chosen],gap[chosen]+.06,way[chosen]
    y=(p[i,1]+p[j,1])[chosen]/2+r(-.1,.25,len(x))
    yaw=np.arctan2(-way[:,1],way[:,0])
    high=np.minimum(gap,1.25)
    add('cc0_web',web(Model,out),x,y,z,yaw,gap,high,gap)
    # She waits head down in the middle, her back to the open side.
    def waiting(p): return (np.c_[p[:,2],p[:,0],p[:,1]]*.024+[0,.07,.045])
    spider=animal(Model,out,'cc0_spider','cc0___joro*',5000,waiting)
    spider.color=np.ones((len(spider.p),4))
    one=np.ones(len(x))
    add('cc0_spider',spider,x,y,z,yaw,one,one,one)
    print('Webs:',len(x))
