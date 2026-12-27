"""Broadleaf trees and tropical saplings from Poly Haven scans.

The published trees have up to five million triangles. `python tools/trees.py`
reduces each part once and writes a small file to assets/trees, which is in
Git. It needs the meshoptimizer package and the glTF downloads made by
tools/forest_assets.py. The level bake only reads the reduced files.
"""
from pathlib import Path
import json
import numpy as np
root=Path(__file__).resolve().parents[1]
source=root/'assets/forest'
store=root/'assets/trees'
# Share of the original triangles kept in the trunk, branches and leaves.
trees={'tree_small_02':(1.,.55,.19),'island_tree_01':(1.,.20,.29),'jacaranda_tree':(.16,.085,.10)}
saplings={'pachira_aquatica_01':(.5,.9)}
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


def reduce(p,uv,f,share):
    """Simplify without tearing leaves off or moving the texture seams."""
    # Some exports repeat a vertex for every face. Weld what is identical.
    _,first,same=np.unique(np.column_stack([np.rint(p*1e5),np.rint(uv*1e5)]),axis=0,return_index=True,return_inverse=True)
    p,uv,f=p[first],uv[first],np.uint32(same.ravel()[f])
    if share<1.:
        import meshoptimizer
        kept=np.zeros(f.size,np.uint32)
        f=np.ascontiguousarray(f.ravel())
        count=meshoptimizer.simplify(kept,f,np.ascontiguousarray(p,np.float32),target_index_count=int(f.size*share)//3*3,
                                     target_error=.02)
        f=kept[:count].reshape(-1,3)
    used,f=np.unique(f,return_inverse=True)
    return p[used],uv[used],f.reshape(-1,3)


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
        p,uv,f=reduce(p,uv,f,share)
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


if __name__=='__main__':
    for asset,shares in {**trees,**saplings,**herbs}.items(): prepare(asset,shares)
