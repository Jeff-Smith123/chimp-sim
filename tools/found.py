"""Free scanned models for the forest, see CREDITS.md.

The ms_ assets come from Fab. Their licence keeps the files and everything
baked from them out of this public repository, so they are read from a
folder next to the clone. Without that folder the level bakes as before.
"""
from pathlib import Path
import json, os, struct, zipfile
import cv2
import numpy as np
import critters, trees

root=Path(__file__).resolve().parents[1]
source=Path(os.environ.get('FOREST_ASSETS',root.parent/'ForestAssets'))
files={'ms_taro':'taro_*','ms_ginger':'ginger_lily_*','ms_palm':'tropical_palm_*','ms_leather':'leather_fern_*',
       'ms_silver':'silver_lady_fern_*','ms_climber':'climbing_fig_*','ms_ficus':'ficus_microcarpa_*',
       'ms_rotten':'rotten_log_*','ms_termite':'*termite*','ms_mushroom':'*mushroom_set_01*','ms_bracket':'*mushroom_mossy*',
       'bayfig_2':'*fig_tree_2_rescan.glb','bayfig_3':'*fig_tree_2_-*.glb','bayfig_6':'*fig_tree_6.glb'}
leaves=('ms_taro','ms_ginger','ms_palm','ms_leather','ms_silver','ms_climber')
tau=2*np.pi


def glb(raw):
    size,=struct.unpack('<I',raw[12:16])
    return json.loads(raw[20:20+size]),raw[28+size:]


def picture(doc,raw,index=0):
    view=doc['bufferViews'][doc['images'][index]['bufferView']]
    return cv2.imdecode(np.frombuffer(raw,'u1',view['byteLength'],view.get('byteOffset',0)),1)


def read(asset):
    """The meshes of an asset and a reader for its maps."""
    path,=source.glob(files[asset])
    if path.suffix=='.glb':
        doc,raw=glb(path.read_bytes())
        image=lambda _:picture(doc,raw)
    else:
        pack=zipfile.ZipFile(path)
        names=pack.namelist()
        doc=json.loads(pack.read(next(n for n in names if n.endswith('.gltf') and 'nonUE' not in n)))
        raw=pack.read(next(n for n in names if n.endswith('.bin')))
        def image(suffix):
            name=next(n for n in names if n.endswith(suffix+'.png') and 'Billboard' not in n)
            return cv2.imdecode(np.frombuffer(pack.read(name),'u1'),-1)
    return geometry(doc,raw),image


def geometry(doc,raw):
    """Positions in metres, UVs and triangles of the most detailed version of
    each mesh. Animals come in the first pose of their animation."""
    def channel(index):
        a=doc['accessors'][index]
        v=doc['bufferViews'][a['bufferView']]
        kind=np.dtype({5121:'u1',5123:'<u2',5125:'<u4',5126:'<f4'}[a['componentType']])
        n={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4,'MAT4':16}[a['type']]
        return np.ndarray((a['count'],n),kind,raw,v.get('byteOffset',0)+a.get('byteOffset',0),
                          (v.get('byteStride',kind.itemsize*n),kind.itemsize)).copy()
    for move in doc.get('animations',[])[:1]:
        for part in move['channels']:
            doc['nodes'][part['target']['node']][part['target']['path']]=channel(move['samplers'][part['sampler']]['output'])[0]
    frames,meshes={},[]
    def place(index,frame):
        frames[index]=frame=frame@matrix(doc['nodes'][index])
        for child in doc['nodes'][index].get('children',[]): place(child,frame)
    for index in doc['scenes'][doc.get('scene',0)]['nodes']: place(index,np.eye(4))
    for index,frame in frames.items():
        node=doc['nodes'][index]
        if 'mesh' not in node or 'lod' in node.get('extras',{}): continue
        for part in doc['meshes'][node['mesh']]['primitives']:
            a=part['attributes']
            p=channel(a['POSITION'])
            if 'skin' in node:
                skin=doc['skins'][node['skin']]
                rest=channel(skin['inverseBindMatrices']).reshape(-1,4,4).transpose(0,2,1)
                bones=np.array([frames[j] for j in skin['joints']])@rest
                bones=np.einsum('vj,vjab->vab',channel(a['WEIGHTS_0']),bones[channel(a['JOINTS_0'])])
                p=np.einsum('vab,vb->va',bones[:,:3,:3],p)+bones[:,:3,3]
            else: p=p@frame[:3,:3].T+frame[:3,3]
            meshes.append((p,channel(a['TEXCOORD_0']),channel(part['indices']).reshape(-1,3).astype(np.uint32)))
    return meshes


def matrix(node):
    if 'matrix' in node: return np.reshape(node['matrix'],(4,4)).T
    m=np.eye(4)
    x,y,z,w=node.get('rotation',(0,0,0,1))
    m[:3,:3]=np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],[2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],
                       [2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]])*node.get('scale',(1,1,1))
    m[:3,3]=node.get('translation',(0,0,0))
    return m


def save_maps(out,asset,image):
    normal=image('_N') if asset.startswith('ms_') else np.full((64,64,3),(255,128,128),np.uint8)
    half=lambda v:cv2.resize(v,None,fx=.5,fy=.5,interpolation=cv2.INTER_AREA)
    if asset.startswith('bayfig'):
        # The scans have no maps besides colour. Bark is rough. The figs grew
        # in a park, so their grey moves to the damp brown of our trunks.
        color=half(image(''))[:,:,:3].astype(np.float32)
        lit=color[color.sum(2)>30]
        # Little of the scan's own tint stays, which is blue in the shade.
        color-=lit.mean(0)
        grey=color.mean(2,keepdims=True)
        color=grey*.62+(color-grey)*.15+np.float32([62,80,92])
        cv2.imwrite(str(out/(asset+'_diff.png')),color.clip(0,255).astype(np.uint8))
        cv2.imwrite(str(out/(asset+'_orm.png')),np.full((64,64,3),(0,222,255),np.uint8))
        cv2.imwrite(str(out/(asset+'_nor_dx.png')),normal)
        return
    # glTF normals point up the sheet, Unreal's point down.
    normal[:,:,1]=255-normal[:,:,1]
    cv2.imwrite(str(out/(asset+'_nor_dx.png')),half(normal))
    if asset in leaves: cv2.imwrite(str(out/(asset+'_leaf.png')),half(image('_B-O')))
    else:
        cv2.imwrite(str(out/(asset+'_diff.png')),half(image('_B')))
        cv2.imwrite(str(out/(asset+'_orm.png')),half(image('_ORM')))


def shaped(Model,asset,p,uv,f):
    p,uv,f=trees.reduce(p,uv,f,1.)
    a,b,c=p[f].transpose(1,0,2)
    face=np.cross(b-a,c-a)
    f,face=f[np.linalg.norm(face,axis=1)>1e-12],face[np.linalg.norm(face,axis=1)>1e-12]
    _,same=np.unique(np.rint(p*2e4).astype(np.int64),axis=0,return_inverse=True)
    n=np.zeros((same.max()+1,3))
    for k in range(3): np.add.at(n,same.ravel()[f[:,k]],face)
    return trees.model(Model,asset,'leaves' if asset in leaves else 'trunk',p,trees.unit(n[same.ravel()]),uv,f)


def buttress(p,uv,f,soil):
    """Make a scanned stump fit around a trunk of radius 1, in place of its own.

    The soil of the scan goes. Higher up the stems are drawn in until they
    vanish inside the trunk, which hides where the scan was cut off.
    """
    p=p.copy()
    low=p[p[:,1]<np.quantile(p[:,1],.35)]
    plane,*_=np.linalg.lstsq(np.c_[low[:,[0,2]],np.ones(len(low))],low[:,1],rcond=None)
    p[:,1]-=p[:,[0,2]]@plane[:2]+plane[2]
    core=p[(p[:,1]>.9)&(p[:,1]<1.6)]
    p[:,[0,2]]-=np.median(core[:,[0,2]],axis=0)
    p/=np.quantile(np.hypot(*(p[(p[:,1]>.9)&(p[:,1]<1.6)][:,[0,2]].T)),.6)
    f=f[(p[f][:,:,1]>soil).any(1)&(p[f][:,:,1]<2.5).any(1)]
    # What stands out from the trunk shrinks with height, so that each root
    # tapers off along the bark at a height of its own.
    far=np.hypot(p[:,0],p[:,2])
    t=np.clip((p[:,1]-.35)/2.,0,1)
    p[:,[0,2]]*=((np.minimum(far,.78)+np.maximum(far-.78,0)*(1-t)**1.5)/np.maximum(far,1e-6))[:,None]
    return p,uv,f


def swap(models,Model,rng,spawn,water_near):
    """Give patches of the plants that are already there to other species.

    The number of plants stays the same, so the forest gets richer, not
    fuller. One patch of ground holds one species.
    """
    # Old plant: new plant, share of the ground, size.
    plan={'fern_02':[('ms_leather',.30,1.),('ms_silver',.24,.80)],
          'anthurium_botany_01_leaves':[('ms_ginger',.42,.80)],
          'calathea_orbifolia_01_leaves':[('ms_taro',.46,.78)],
          'shrub_01_leaves':[('ms_palm',.40,.82)],
          'dead_tree_trunk_02':[('ms_rotten',.45,2.6)]}
    fresh={new:[shaped(Model,new,*mesh) for mesh in read(new)[0]] for options in plan.values() for new,_,_ in options}
    taken={}
    for index,(kind,mesh,rows) in enumerate(models):
        if kind not in plan: continue
        x,z=rows[:,3],rows[:,11]
        place=.5+.25*(np.sin(.23*x+1.3*np.sin(.19*z)+2.)+np.sin(.21*z-.16*x+1.1*np.sin(.13*x)))
        # The pattern is dense in the middle. Its rank gives even shares.
        pattern=np.sort(.5+.25*(np.sin(rng.uniform(0,tau,4000))+np.sin(rng.uniform(0,tau,4000))))
        rank=np.searchsorted(pattern,place+rng.normal(0,.035,len(x)))/len(pattern)
        # Taro and ginger like wet feet, so more of them stand by the water.
        wet=.35*water_near(x,z)*(kind.startswith(('anth','cala')))
        free=np.hypot(x-spawn[0],z-spawn[2])>4.
        low=0.
        gone=np.zeros(len(x),bool)
        for new,share,size in plan[kind]:
            here=free&(rank>=low)&(rank<low+share+wet)&~gone
            low+=share
            gone|=here
            if here.any(): taken.setdefault((new,size),[]).append(rows[here])
        models[index]=(kind,mesh,rows[~gone])
    models[:]=[m for m in models if len(m[2])]
    for (new,size),rows in taken.items():
        rows=np.vstack(rows)
        axes=rows[:,:12].reshape(-1,3,4)[:,:,:3]
        old=np.linalg.norm(axes,axis=1)
        # Keep each plant's own size within its species, but no dwarfs.
        relative=np.clip(old.mean(1)/np.median(old.mean(1)),.55,1.45)
        if new=='ms_rotten': rows[:,7]+=.05*size
        rows[:,:12].reshape(-1,3,4)[:,:,:3]=axes/old[:,None]*(relative*size)[:,None,None]
        for mesh,part in zip(fresh[new],np.array_split(rng.permutation(len(rows)),len(fresh[new]))):
            models.append((new,mesh,rows[part]))


def dress(Model,add,models,trunks,axes,bores,rng,spawn,floor_at,water,plot):
    """Fig roots around big trunks, climbing figs, shelf fungi, mushrooms and termite mounds."""
    r=rng.uniform
    x,y,z,radius=trunks[:,:4].T
    away=np.hypot(x-spawn[0],z-spawn[2])
    inside=(abs(x-plot[0])<plot[2]+3)&(abs(z-plot[1])<plot[2]+3)
    turn=np.arange(12)*tau/12
    ring=floor_at((x[:,None]+2.4*np.cos(turn)).ravel(),(z[:,None]+2.4*np.sin(turn)).ravel()).reshape(-1,12)
    i,j=(np.array([x,z])/1.5+128).astype(int)
    # A stump that leans with the ground would come out of the upright trunk.
    wet=np.max([water[np.clip(j+k,0,255),np.clip(i+l,0,255)] for k in (-2,0,2) for l in (-2,0,2)],axis=0)
    flat=(np.ptp(ring,axis=1)<.8)&(ring.min(1)>wet+.05)&(np.abs(np.c_[x,z]).max(1)<180)
    # The two trunks beside the start stay as they are: the checks climb them.
    big=np.flatnonzero((radius>.62)&(away>7)&~inside&flat)
    near=big[np.argsort(away[big])][:5]
    chosen=np.unique(np.r_[near,rng.permutation(big)[:70]])
    for asset,some in zip(('bayfig_2','bayfig_3','bayfig_6'),np.array_split(rng.permutation(chosen),3)):
        mesh=stump(Model,asset,.10)
        s=np.array([bores[i](y[i]+1.6*radius[i]) for i in some])
        feet=np.array([axes[i](y[i]+radius[i]) for i in some])
        add(asset,mesh,feet[:,0],ring[some].mean(1)-.05-.05*s-.25*np.ptp(ring[some],axis=1),feet[:,2],r(0,tau,len(some)),s,s,s)
    for index,(kind,mesh,rows) in enumerate(models):
        if kind=='root': models[index]=(kind,mesh,rows[np.hypot(rows[:,3,None]-x[chosen],rows[:,11,None]-z[chosen]).min(1)>.05])
    slim=np.flatnonzero((radius>.24)&(radius<.42)&(away>6)&~inside&flat)
    slim=rng.permutation(slim)[:60]
    s=np.array([bores[i](y[i]+1.6*radius[i]) for i in slim])
    feet=np.array([axes[i](y[i]+radius[i]) for i in slim])
    add('ms_ficus',stump(Model,'ms_ficus',.03),feet[:,0],floor_at(feet[:,0],feet[:,2])-.06,feet[:,2],r(0,tau,len(slim)),s,s*1.3,s)

    def on_bark(tree,height,angle,out):
        """Points on trunks, with the compass angle they face."""
        c=np.array([axes[i](h) for i,h in zip(tree,height)])
        d=np.array([bores[i](h) for i,h in zip(tree,height)])+out
        return c[:,0]+d*np.sin(angle),height,c[:,2]+d*np.cos(angle)
    # Leaves as curved sheets around the trunk, wider and higher than one scan.
    # They start above the roots, which would cut them into loose pieces.
    lift=radius*3.2
    lift[chosen]=radius[chosen]*1.75
    old=np.setdiff1d(np.flatnonzero((radius>.62)&~inside),chosen)
    old=np.unique(np.r_[chosen,old[np.argsort(away[old])][:4],rng.permutation(old)[:56]])
    for variant in range(3):
        tree=np.repeat(old,12)[variant::3]
        up=r(0,1,len(tree))**1.4*7.
        angle=np.repeat(r(0,tau,len(old)),12)[variant::3]+rng.normal(0,.8,len(tree))
        a,b,c=on_bark(tree,y[tree]+lift[tree]+.3+up,angle,.035+.02*variant)
        s=np.array([bores[i](h) for i,h in zip(tree,b)])/.85
        add('ms_climber',sheet(Model,variant),a,b,c,angle,s,s*r(.9,1.3,len(s)),s)
    # Several shelves above each other, as they grow out of one weak spot.
    tree=np.repeat(rng.permutation(np.flatnonzero((radius>.5)&~inside))[:110],4)
    foot=np.repeat(r(.1,1.8,len(tree)//4),4)+lift[tree]
    angle=np.repeat(r(0,tau,len(tree)//4),4)+rng.normal(0,.22,len(tree))
    a,b,c=on_bark(tree,y[tree]+foot+np.tile([0,.21,.40,.66],len(tree)//4),angle,-.045)
    s=r(.42,1.05,len(tree))
    p,uv,f=read('ms_bracket')[0][0]
    # The scan grows towards -Z.
    add('ms_bracket',shaped(Model,'ms_bracket',p*[-1,1,-1],uv,f),a,b,c,angle,s,s,s)
    logs=np.vstack([rows for kind,_,rows in models if kind in ('ms_rotten','dead_tree_trunk_02')])
    logs=logs[rng.permutation(len(logs))[:330]]
    for (p,uv,f),group in zip(read('ms_mushroom')[0],np.array_split(rng.permutation(len(logs)*9),12)):
        m=logs[group//9]
        along=m[:,[0,8]]*(r(-.38,.38,len(m))+rng.normal(0,.03,len(m)))[:,None]
        side=m[:,[2,10]]
        side=side/np.linalg.norm(side,axis=1)[:,None]*(rng.choice([-1,1],len(m))*r(.16,.46,len(m)))[:,None]
        a,c=(m[:,[3,11]]+along+side).T
        s=r(.8,1.7,len(m))
        add('ms_mushroom',shaped(Model,'ms_mushroom',p,uv,f),a,floor_at(a,c)-.006,c,r(0,tau,len(m)),s,s,s)
    # Mounds stand in dry gaps, away from trunks.
    a,c=r(-180,180,(2,6000))
    i,j=((np.array([a,c])+192)/1.5).astype(int)
    gap=np.hypot(a[:,None]-x,c[:,None]-z)-radius
    ok=(gap.min(1)>1.9)&(floor_at(a,c)>water[j,i]+1.)&(np.hypot(a-spawn[0],c-spawn[2])>14)&(abs(floor_at(a+.7,c)-floor_at(a-.7,c))<.3)
    a,c=a[ok][:34],c[ok][:34]
    s=r(.9,1.75,len(a))
    add('ms_termite',shaped(Model,'ms_termite',*read('ms_termite')[0][0]),a,floor_at(a,c)-.07*s,c,r(0,tau,len(a)),s,s*r(.75,1.1,len(a)),s,.5)


def stump(Model,asset,soil):
    meshes,_=read(asset)
    start=np.cumsum([0]+[len(p) for p,_,_ in meshes])
    p,uv=np.vstack([m[0] for m in meshes]),np.vstack([m[1] for m in meshes])
    f=np.vstack([m[2]+k for m,k in zip(meshes,start)])
    if asset.startswith('bayfig'): p=p*.01
    p,uv,f=buttress(p,uv,f,soil)
    used,f=np.unique(f,return_inverse=True)
    return shaped(Model,asset,p[used],uv[used],np.uint32(f.reshape(-1,3)))


def sheet(Model,variant):
    """The climbing fig scan bent around a trunk of radius 0.85, facing +Z."""
    m=Model()
    u,v=np.meshgrid(np.linspace(0,1,9),np.linspace(0,1,4))
    wide,high=((1.9,.95),(1.5,.9),(2.1,1.05))[variant]
    angle=(u-.5)*wide/.85
    # Edges lift off a little, the middle hugs the bark.
    out=.85+.05*(2*v-1)**2
    p=np.stack([out*np.sin(angle),(v-.5)*high,out*np.cos(angle)-.85],2)
    n=np.stack([np.sin(angle),0*u+.25,np.cos(angle)],2)
    m.grid(p,trees.unit(n),np.stack([u,1-v],2),np.array([.92,.92,.92,.10]))
    return m


def plant(Model,add,models,out,trunks,axes,bores,seed,spawn,floor_at,water,bank,plot):
    if not source.is_dir():
        print('No',source,'- leaving out the downloaded models')
        return
    rng=np.random.default_rng(seed+90210)
    for asset in files: save_maps(out,asset,read(asset)[1])
    near=lambda x,z:np.exp(-bank[tuple(np.clip((np.array([z,x])/1.5+128).astype(int),0,255))]/3.)
    dress(Model,add,models,trunks,axes,bores,rng,spawn,floor_at,water,plot)
    swap(models,Model,rng,spawn,near)
    critters.animals(Model,add,models,out,trunks,rng,spawn,floor_at,water)
