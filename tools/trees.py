"""Broadleaf trees and tropical saplings from Poly Haven scans.

The published trees have up to five million triangles. `python tools/trees.py`
reduces each part once and writes a small file to assets/trees, which is in
Git. It needs the meshoptimizer package and the glTF downloads made by
tools/forest_assets.py. The level bake only reads the reduced files.
"""
from pathlib import Path
import json
import cv2
import numpy as np
root=Path(__file__).resolve().parents[1]
source=root/'assets/forest'
store=root/'assets/trees'
# Share of the original triangles kept in the trunk, branches and leaves.
trees={'tree_small_02':(1.,.55,.19),'island_tree_01':(1.,.20,.29),'jacaranda_tree':(.16,.14,.10)}
saplings={'pachira_aquatica_01':(.5,.9)}
barks=('bark_platanus','eucalyptus_bark','chinese_hackberry_bark')
herbs={'calathea_orbifolia_01':1.,'anthurium_botany_01':.55,'shrub_01':.05}


def unit(v):
    return v/np.maximum(np.linalg.norm(v,axis=-1,keepdims=True),1e-9)


def primitives(asset):
    """Every glTF primitive as (node, material, positions, UVs, triangles)."""
    folder=source/asset
    doc=json.loads((folder/(asset+'.gltf')).read_bytes())
    raw=(folder/(asset+'.bin')).read_bytes()
    def channel(index):
        a=doc['accessors'][index]
        v=doc['bufferViews'][a['bufferView']]
        kind={5121:'u1',5123:'<u2',5125:'<u4',5126:'<f4'}[a['componentType']]
        n={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4}[a['type']]
        assert v['buffer']==0 and 'byteStride' not in v
        return np.frombuffer(raw,kind,a['count']*n,v.get('byteOffset',0)+a.get('byteOffset',0)).reshape(-1,n)
    for node in doc['nodes']:
        if 'mesh' not in node: continue
        for part in doc['meshes'][node['mesh']]['primitives']:
            material=doc['materials'][part['material']]
            colour=material['pbrMetallicRoughness']['baseColorTexture']
            uv=channel(part['attributes']['TEXCOORD_%d'%colour.get('texCoord',0)]).astype(float)
            # Branch bark is tiled by the material. Put that into the UVs.
            tile=colour.get('extensions',{}).get('KHR_texture_transform',{})
            uv=uv*tile.get('scale',[1,1])+tile.get('offset',[0,0])
            yield (node['name'],material['name'],channel(part['attributes']['POSITION']),np.float32(uv),
                   channel(part['indices']).reshape(-1,3).astype(np.uint32))


def reduce(p,uv,f,share,bark=False):
    """Simplify without tearing leaves off or collapsing thin twigs."""
    # Some exports repeat a vertex for every face. Weld what is identical.
    # The seam along a twig would otherwise pin its vertices in pairs, and
    # the whole tube flattens into a line. Bark is therefore welded by its
    # position alone and gets its texture coordinates back afterwards.
    key=np.rint(p*1e5)
    if not bark: key=np.column_stack([key,np.rint(uv*1e5)])
    _,first,same=np.unique(key,axis=0,return_index=True,return_inverse=True)
    same=same.ravel()
    points,f=p[first],np.uint32(same[f])
    if share<1.:
        import meshoptimizer
        kept=np.zeros(f.size,np.uint32)
        f=np.ascontiguousarray(f.ravel())
        count=meshoptimizer.simplify(kept,f,np.ascontiguousarray(points,np.float32),target_index_count=int(f.size*share)//3*3,
                                     target_error=.02)
        f=kept[:count].reshape(-1,3)
    if bark:
        # Up to four coordinates meet at a seam. Take the set for each
        # triangle that covers the least of the texture.
        order=np.argsort(same,kind='stable')
        start=np.searchsorted(same[order],np.arange(len(first)))
        total=np.bincount(same)
        choice=uv[order[start[:,None]+np.minimum(np.arange(4),total[:,None]-1)]]
        combos=np.stack(np.meshgrid(*[np.arange(4)]*3,indexing='ij'),-1).reshape(-1,3)
        best=[]
        for part in np.array_split(f,max(1,len(f)//20000)):
            a,b,c=[choice[part[:,k]][:,combos[:,k]] for k in range(3)]
            size=np.linalg.norm(a-b,axis=2)+np.linalg.norm(b-c,axis=2)+np.linalg.norm(c-a,axis=2)
            pick=size.argmin(1)
            rows=np.arange(len(part))
            best.append(np.stack([v[rows,pick] for v in (a,b,c)],1))
        uv=np.concatenate(best).reshape(-1,2)
        points=points[f.ravel()]
        _,first,same=np.unique(np.column_stack([np.rint(points*1e5),np.rint(uv*1e5)]),axis=0,return_index=True,return_inverse=True)
        return points[first],uv[first],same.reshape(-1,3)
    uv=uv[first]
    used,f=np.unique(f,return_inverse=True)
    return points[used],uv[used],f.reshape(-1,3)


def pack(values):
    low,high=values.min(0),values.max(0)
    span=np.maximum(high-low,1e-9)
    return np.uint16(np.rint((values-low)/span*65535)),np.float32([low,span])


def prepare(asset,shares):
    parts={}
    for node,material,p,uv,f in primitives(asset):
        name=material.removeprefix(asset).strip('_')
        role='leaves' if 'leaves' in name else 'branch' if 'branch' in name else 'trunk'
        if isinstance(shares,float): share,role=shares,'leaves'
        elif len(shares)==2: share=shares[role=='leaves']
        else: share=shares[('trunk','branch','leaves').index(role)]
        # Saplings and herbs lie side by side. Letters tell them apart.
        label=role+(node.rsplit('_',1)[1] if asset not in trees else '')
        p,uv,f=reduce(p,uv,f,share,role!='leaves')
        parts[label+'_p'],parts[label+'_pr']=pack(p)
        parts[label+'_uv'],parts[label+'_uvr']=pack(uv)
        parts[label+'_f']=np.uint32(f)
        print(asset,label,len(f),'triangles')
    store.mkdir(exist_ok=True)
    np.savez_compressed(store/(asset+'.npz'),**parts)


def load(asset):
    """{part: (positions, normals, UVs, triangles)} in metres, Y up."""
    data=np.load(store/(asset+'.npz'))
    out={}
    for key in data.files:
        if not key.endswith('_f'): continue
        name=key[:-2]
        p,uv=[data[name+k]/65535.*data[name+k+'r'][1]+data[name+k+'r'][0] for k in ('_p','_uv')]
        f=data[key].astype(int)
        a,b,c=p[f].transpose(1,0,2)
        face=np.cross(b-a,c-a)
        # Share normals across texture seams, but not between leaves.
        _,same=np.unique(np.rint(p*2e4).astype(np.int64),axis=0,return_inverse=True)
        n=np.zeros((same.max()+1,3))
        for k in range(3): np.add.at(n,same.ravel()[f[:,k]],face)
        solid=np.linalg.norm(face,axis=1)>1e-12
        out[name]=(p,unit(n[same.ravel()]),uv,f[solid])
    return out


def textures(out):
    """Pack the maps of every tree, sapling and bark for the import."""
    def read(path): return cv2.imread(str(source/path))
    for asset in (*trees,*saplings,*herbs):
        folder=source/asset
        for path in sorted(folder.glob('*diff_2k.jpg')):
            prefix=path.name.removesuffix('diff_2k.jpg')
            part={'':'trunk','trunk_':'trunk','bark_':'trunk','branch_':'branch','branches_':'branch','leaves_':'leaves'}[prefix]
            if (folder/(prefix+'alpha_2k.jpg')).exists(): part='leaves'
            name=f'{asset}_{part}'
            colour,arm=[read(f'{asset}/{prefix}{k}_2k.jpg') for k in ('diff','arm')]
            cv2.imwrite(str(out/(name+'_nor_dx.png')),read(f'{asset}/{prefix}nor_dx_2k.jpg'))
            if part!='leaves':
                cv2.imwrite(str(out/(name+'_diff.png')),colour)
                cv2.imwrite(str(out/(name+'_orm.png')),arm)
                continue
            alpha=read(f'{asset}/{prefix}alpha_2k.jpg')[:,:,0]
            # Spread the leaf colour past its outline. Otherwise distant
            # mips mix in the background and draw a pale rim.
            solid=np.float32(alpha>128)
            fill,weight=np.float32(colour)*solid[:,:,None],solid
            result=np.where(solid[:,:,None]>0,colour,0).astype(np.float32)
            known=solid>0
            for k in range(1,9):
                blur=[cv2.resize(cv2.resize(v,None,fx=.5**k,fy=.5**k,interpolation=cv2.INTER_AREA),alpha.shape[::-1],
                                 interpolation=cv2.INTER_LINEAR) for v in (fill,weight)]
                near=~known&(blur[1]>.02)
                result[near]=blur[0][near]/blur[1][near,None]
                known|=near
            result*=.68+.32*arm[:,:,2:3]/255.
            cv2.imwrite(str(out/(name+'_leaf.png')),np.dstack([np.uint8(result.clip(0,255)),alpha]))
    for asset in barks:
        # Colour with the shade of its own cracks. Alpha holds roughness.
        colour,arm=[read(f'{asset}/{k}_2k.jpg') for k in ('diff','arm')]
        shade=.62+.38*arm[:,:,2:3]/255.
        cv2.imwrite(str(out/(asset+'_bark.png')),np.dstack([np.uint8(colour*shade),arm[:,:,1]]))
        cv2.imwrite(str(out/(asset+'_nor_dx.png')),read(f'{asset}/nor_dx_2k.jpg'))


def model(Model,asset,part,p,n,uv,f):
    """One mesh for the level. Colour carries shade, alpha the sway."""
    m=Model()
    m.p,m.n,m.uv,m.f=p,n,uv,f
    m.color=np.ones((len(p),4))
    if not part.startswith('leaves'): return m
    if asset in trees:
        # Light falls off inside a crown, and its lower side is the darkest.
        # The outward normal keeps thousands of small leaves from glinting
        # at random, so that a crown reads as one soft volume.
        low,high=np.percentile(p,[4,96],axis=0)
        middle,half=(low+high)/2,(high-low)/2
        out=(p-middle)/half
        depth=np.linalg.norm(out,axis=1)
        m.color[:,:3]=np.clip(.40+.44*depth+.16*out[:,1],.34,1.)[:,None]
        m.color[:,3]={'jacaranda_tree':.85}.get(asset,.38)
        n=np.where((n[:,1]<-.2)[:,None],-n,n)
        m.n=unit(.62*n+.62*unit(out/half+np.array([0,.25,0])))
    else:
        age=np.clip(p[:,1]/p[:,1].max(),0,1)
        m.color[:,:3]=.50+.50*np.sqrt(age[:,None])
        m.color[:,3]=age**1.4*min(1.,p[:,1].max()*1.6)
    return m


class Grove:
    """Collects scanned trees and plants, then adds one entry per mesh."""
    # Height of the cut and radius of the trunk there, in metres.
    cuts={'tree_small_02':(1.25,.080),'island_tree_01':(.62,.26),'jacaranda_tree':(1.05,.66)}

    def __init__(self,Model):
        self.meshes,self.rows={},{}
        self.height,self.foot={},{}
        for asset in trees:
            parts=load(asset)
            if asset=='jacaranda_tree': parts['trunk']=(self.leader(parts['trunk'][0]),*parts['trunk'][1:])
            for part,mesh in parts.items():
                self.meshes[asset,part]=[model(Model,asset,part,*mesh)]
            p,n,uv,f=parts['trunk']
            y,_=self.cuts[asset]
            ring=p[abs(p[:,1]-y)<.05*max(1.,y)]
            self.foot[asset]=np.array([*(ring.min(0)+ring.max(0))/2])*[1,0,1]+[0,y,0]
            self.height[asset]=parts['leaves'][0][:,1].max()
            f=f[(p[f][:,:,1]>y).any(1)]
            used,f=np.unique(f,return_inverse=True)
            self.meshes[asset,'cut']=[model(Model,asset,'trunk',p[used],n[used],uv[used],f.reshape(-1,3))]
        for asset in ('pachira_aquatica_01','calathea_orbifolia_01','anthurium_botany_01'):
            parts=load(asset)
            for key in ('trunk','leaves'):
                found=sorted(k for k in parts if k.startswith(key))
                if not found: continue
                centre=[self.stem(parts,k[len(key):]) for k in found]
                self.meshes[asset,key]=[model(Model,asset,key,p-c,n,uv,f) for c,(p,n,uv,f) in zip(centre,[parts[k] for k in found])]
            self.height[asset]=[m.p[:,1].max() for m in self.meshes[asset,'leaves']]
        self.meshes['shrub_01','leaves']=[shrub(Model,k) for k in range(3)]
        self.height['shrub_01']=[m.p[:,1].max() for m in self.meshes['shrub_01','leaves']]

    @staticmethod
    def leader(p):
        """The trunk of the jacaranda scan stops at a flat, flared top with a
        thinner branch standing on it. Draw that top in until it closes inside
        the branch."""
        axis=np.stack([np.interp(p[:,1],[9.2,9.7,10.2],[1.40,1.47,1.50]),p[:,1],np.interp(p[:,1],[9.2,9.7,10.2],[1.79,1.84,1.89])],1)
        out=p-axis
        far=np.linalg.norm(out,axis=1)
        t=np.clip((p[:,1]-9.3)/.8,0,1)
        # Wide at the bottom, a few centimetres at the top.
        most=.19-.15*t*t*(3-2*t)
        near=(p[:,1]>9.3)&(far<.6)
        q=p.copy()
        q[near]=(axis+out*np.minimum(1,most/np.maximum(far,1e-6))[:,None])[near]
        return q

    @staticmethod
    def stem(parts,letter):
        """Middle of the stalks where they enter the ground."""
        p=np.vstack([v[0] for k,v in parts.items() if k in ('trunk'+letter,'leaves'+letter)])
        low=p[p[:,1]<p[:,1].min()+.03]
        return np.array([*(low.min(0)+low.max(0))/2])*[1,0,1]

    def place(self,asset,part,variant,x,y,z,yaw,scale,tilt=0.,towards=0.,pivot=(0,0,0),stretch=1.):
        """Uniform instances at a point of the mesh, leaning towards a compass
        angle. Returns nothing: the rows are added in one go at the end."""
        x,y,z,yaw,scale,tilt,towards,stretch=np.broadcast_arrays(*[np.atleast_1d(np.asarray(v,float))
                                                      for v in (x,y,z,yaw,scale,tilt,towards,stretch)])
        co,si,o=np.cos(yaw),np.sin(yaw),np.zeros(len(x))
        turn=np.stack([co,o,si,o,o+1,o,-si,o,co],1).reshape(-1,3,3)
        # Rotate about the horizontal axis across the leaning direction.
        ax=np.stack([np.cos(towards),o,-np.sin(towards)],1)
        c,s=np.cos(tilt)[:,None,None],np.sin(tilt)[:,None,None]
        cross=np.zeros((len(x),3,3))
        cross[:,0,1],cross[:,0,2],cross[:,1,0]=-ax[:,2],ax[:,1],ax[:,2]
        cross[:,1,2],cross[:,2,0],cross[:,2,1]=-ax[:,0],-ax[:,1],ax[:,0]
        lean=c*np.eye(3)+s*cross+(1-c)*ax[:,:,None]*ax[:,None,:]
        basis=lean@turn*(scale[:,None]*np.stack([o+1,stretch,o+1],1))[:,None,:]
        rows=np.ones((len(x),16))
        rows[:,:12]=np.concatenate([basis,(np.stack([x,y,z],1)-basis@np.asarray(pivot,float))[:,:,None]],2).reshape(-1,12)
        self.rows.setdefault((asset,part,variant),[]).append(rows)

    def tree(self,asset,x,y,z,yaw,scale,tilt=0.,towards=0.,crown=False,stretch=1.):
        """A whole tree, or its crown on top of something else."""
        pivot=self.foot[asset] if crown else (0,0,0)
        for part in ('cut' if crown else 'trunk','branch','leaves'):
            self.place(asset,part,0,x,y,z,yaw,scale,tilt,towards,pivot,stretch)

    def plant(self,asset,variant,x,y,z,yaw,scale,tilt=0.,towards=0.,stretch=1.):
        for part in ('trunk','leaves'):
            if (asset,part) in self.meshes: self.place(asset,part,variant,x,y,z,yaw,scale,tilt,towards,stretch=stretch)

    def finish(self,models):
        for (asset,part,variant),rows in self.rows.items():
            rows=np.vstack(rows)
            label=asset if part=='scan' else asset+'_'+('trunk' if part=='cut' else part)
            if len(rows): models.append((label,self.meshes[asset,part][variant],rows))
        count=sum(len(r) for (_,part,_),v in self.rows.items() if part=='leaves' for r in v)
        print('Grove:',len(self.rows),'scanned meshes,',count,'trees and plants')


def shrub(Model,seed):
    """A bush of the separate sprigs that the scan lays out in a row."""
    p,n,uv,f=load('shrub_01')['leavesa']
    order=np.argsort(p[f][:,:,0].mean(1))
    x=p[f][:,:,0].mean(1)[order]
    pieces=np.split(f[order],np.flatnonzero(np.diff(x)>.028)+1)
    pieces=[q for q in pieces if len(q)>60]
    rng=np.random.default_rng(seed+61)
    r=rng.uniform
    P,N,U,F,count=[],[],[],[],0
    for k in range(17):
        q=pieces[int(rng.integers(len(pieces)))]
        used,g=np.unique(q,return_inverse=True)
        a=p[used]
        a=a-[(a[:,0].min()+a[:,0].max())/2,a[:,1].min(),(a[:,2].min()+a[:,2].max())/2]
        share=k/17
        yaw,angle=r(0,2*np.pi),2.39996*k
        co,si=np.cos(yaw),np.sin(yaw)
        turn=np.array([[co,0,si],[0,1,0],[-si,0,co]])
        out=np.array([np.sin(angle),0,np.cos(angle)])
        lean=np.arctan(.16+1.15*share)*r(.8,1.15)
        across=np.array([np.cos(angle),0,-np.sin(angle)])
        K=np.array([[0,-across[2],across[1]],[across[2],0,-across[0]],[-across[1],across[0],0]])
        tip=np.eye(3)+np.sin(lean)*K+(1-np.cos(lean))*K@K
        size=r(1.5,2.4)*(1.-.32*share)
        P.append(a@(tip@turn).T*size+out*(.03+.13*share)-np.array([0,.02,0]))
        N.append(n[used]@(tip@turn).T)
        U.append(uv[used]); F.append(g.reshape(-1,3)+count); count+=len(used)
    return model(Model,'shrub_01','leaves',*map(np.concatenate,(P,N,U,F)))


if __name__=='__main__':
    import sys
    every={**trees,**saplings,**herbs}
    for asset in sys.argv[1:] or every: prepare(asset,every[asset])
