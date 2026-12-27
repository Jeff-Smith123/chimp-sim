"""Run with Blender 5 in background. Bake a neutral, knuckle-supported
reference pose from the private review scenes, preserving the original skin.
"""
import bpy
import io
import numpy as np
import struct
import sys
import zlib
from pathlib import Path

root = Path(__file__).resolve().parents[1]
source = root/'capture/out/ChimpModels'
out = root/'unreal/Intermediate/Western'
out.mkdir(exist_ok=True, parents=True)


sys.path.insert(0,str(root/'tools'))
from chimp_groom import groom, unit, write_atlas
from chimp_sculpt import body, corneas

write_atlas(out/'groom.png')


def integer(i):
    buf.write(struct.pack('<I', i))


def block(data):
    integer(len(data))
    buf.write(data)


def part(label,p,n,j,w,t,uv):
    assert np.isfinite(p).all() and np.isfinite(n).all()
    assert t.min()>=0 and t.max()<len(p) and j.max()<len(bones)
    assert np.allclose(w.sum(1),1,atol=.001)
    block(label.encode())
    for data,dtype in zip((p,n,j,w,t,uv),'ffifif'):
        block(np.asarray(data,dtype=dtype).tobytes())


for who in ('male','female','juvenile'):
    bpy.ops.wm.open_mainfile(filepath=str(source/(who+'.blend')), load_ui=False)
    d = np.load(source/(who+'.npz'))
    s = next(o for o in bpy.context.scene.objects if o.type=='ARMATURE')
    dg = bpy.context.evaluated_depsgraph_get()
    # Convert Blender to the existing actor interchange convention.
    scale = dict(male=1.48,female=1.59,juvenile=2.83)[who]
    origin = dict(male=.212,female=.175,juvenile=.090)[who]
    def convert(p):
        return (np.array(p)[:,[0,2,1]]*[-1,1,-1]-[0,0,origin])*scale

    aliases={'c_hips':'hips','c_spine2':'lumbar','c_chest':'thorax','c_neck1':'neck','c_head':'head'}
    for side,letter in [('l','L'),('r','R')]:
        for original,short in [('clavicle','clav'),('frontLegUpr','upper'),('frontLegLwr','fore'),
                               ('frontFoot','hand'),('rearLegUpr','thigh'),('rearLegLwr','shank'),('rearFoot','foot')]:
            aliases[side+'_'+original]=short+letter
    def name(b):
        key=b.name.removeprefix('def_').removesuffix('_joint')
        return aliases.get(key,key)

    # A small driver chain shares its pivots with the weighted joints.
    # The other joints keep their original parents and follow these drivers.
    bones={}
    positions={name(b):convert([s.matrix_world@b.head])[0] for b in s.pose.bones}
    for k,parent in [('hips',None),('lumbar','hips'),('thorax','lumbar'),('neck','thorax'),('head','neck')]:
        bones[k]=parent
    for side,letter in [('l','L'),('r','R')]:
        for k,parent in [('clav','thorax'),('upper','clav'),('fore','upper'),('hand','fore'),
                         ('thigh','hips'),('shank','thigh'),('foot','shank'),('toes','foot')]:
            bones[k+letter]=parent if parent in ('hips','thorax') else parent+letter
        positions['toes'+letter]=positions[side+'_rearMidToe1']
        for prefix,joint,group in [('front','hand','knuckle'),('rear','foot','sole')]:
            marker=positions[side+'_'+prefix+'MidToe'+('2' if prefix=='front' else '1')].copy()
            marker[1]=0
            positions[group+letter]=marker
            bones[group+letter]=joint+letter
    for b in s.pose.bones:
        k=name(b)
        if k in bones:continue
        parent=name(b.parent) if b.parent else 'hips'
        if '_rear' in k and k.endswith('Toe1') and 'Thumb' not in k:
            parent='toes'+k[0].upper()
        bones[k]=parent
    buf=io.BytesIO()
    integer(len(bones))
    index={k:i for i,k in enumerate(bones)}
    # The driver chain reorders Blender's original joints. Keep the
    # landmark lookup in export order for new skinning influences.
    positions={k:positions[k] for k in bones}
    for k,parent in bones.items():
        assert parent is None or index[parent]<index[k], k
        block(k.encode())
        integer(index[parent]+1 if parent else 0)
        block(positions[k].astype('<f4').tobytes())
    integer(4)
    for k in ('fur','skin','eyes'):
        ob=bpy.data.objects[who.title()+' | '+k.title()]
        evaluated=ob.evaluated_get(dg)
        mesh=evaluated.data
        p=convert([evaluated.matrix_world@v.co for v in mesh.vertices])
        t=d[k+'tris']
        assert len(p)==len(d[k+'vertices']) and len(t)==len(mesh.polygons)
        normal=np.array([v.vector[:] for v in mesh.corner_normals])
        n=np.zeros_like(p)
        np.add.at(n,t.ravel(),normal[:,[0,2,1]]*[-1,1,-1])
        n=unit(n)
        ids=np.array([index[name(s.pose.bones[str(b)])] for b in d['names']])
        w=d[k+'bone_weights']
        j=ids[np.where(w>0,d[k+'bone_indices'],0)]
        uv=d[k+'uvs'][:,0]
        if k=='fur':
            p,n,j,w,t,uv,length = body(p,n,j,w,t,uv,d[k+'uvs'][:,1,0]*scale,positions,who,d[k+'vertices'])
            hair=groom(p,n,t,length,j,w,positions,who=='juvenile')
            part(k,p,n,j,w,t,uv)
        elif k=='eyes':
            part(k,*corneas((p,n,j,w,t,uv),positions,who))
        else:
            part(k,p,n,j,w,t,uv)
    part('GuardHair',*hair)
    raw=buf.getvalue()
    (out/(who+'.bin')).write_bytes(struct.pack('<I',len(raw))+zlib.compress(raw))
    print(who,len(bones), 'joints', {k:positions[k].round(3) for k in ('hips','upperL','handL','knuckleL','footL','soleL','head')})
