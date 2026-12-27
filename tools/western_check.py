"""Check the Blender character interchange before the Unreal import."""
import argparse
import io
from pathlib import Path
import struct
import zlib

import numpy as np


def read(path):
    data = path.read_bytes()
    unpacked = zlib.decompress(data[4:])
    assert len(unpacked) == struct.unpack_from("<I", data)[0]
    stream = io.BytesIO(unpacked)

    def number():
        return struct.unpack("<I", stream.read(4))[0]

    def block():
        return stream.read(number())

    bones, parents = {}, []
    for i in range(number()):
        name = block().decode()
        parent = number()-1
        assert -1 <= parent < i and name not in bones
        parents.append(parent)
        bones[name] = np.frombuffer(block(), "<f4").reshape(3)
    parts = {}
    for _ in range(number()):
        name = block().decode()
        mesh = tuple(np.frombuffer(block(), "<"+t).reshape(-1, width)
                     for t, width in zip("ffifi", (3, 3, 4, 4, 3)))
        attrib = np.frombuffer(block(), "<f4").reshape(len(mesh[0]),-1)
        assert attrib.shape[1] in (2,4,8,10)
        parts[name] = (*mesh,attrib)
    assert stream.tell() == len(unpacked)
    return bones, parents, parts


def check(path, reference=None):
    bones, parents, parts = read(path)
    if reference:
        before, tree, _ = read(reference/path.name)
        assert parents == tree and list(before) == list(bones)
        for name, point in before.items():
            np.testing.assert_allclose(bones[name], point, atol=1e-6, err_msg=name)
    print(path.stem, len(bones), 'joints')
    for name, (p, n, j, w, t, uv) in parts.items():
        assert len(p) == len(n) == len(j) == len(w) == len(uv)
        assert all(np.isfinite(a).all() for a in (p, n, w, uv))
        assert t.min() >= 0 and t.max() < len(p)
        assert j.min() >= 0 and j.max() < len(bones)
        assert w.min() >= 0 and w.max() <= 1.00001
        np.testing.assert_allclose(w.sum(axis=1), 1., atol=.001)
        normals = np.linalg.norm(n, axis=1)
        a, b, c = p[t].transpose(1, 0, 2)
        area = np.cross(b-a, c-a)
        assert np.allclose(normals,1.,atol=.001), name
        assert np.min(np.linalg.norm(area,axis=1)) > 1e-11, name
        if uv.shape[1]>=8:
            assert np.all((uv[:,2:]>=0.) & (uv[:,2:]<=1.))
            assert np.ptp(uv[:,4])>.9 and np.ptp(uv[:,5])>.9
        if name=='fur' and uv.shape[1]==10:
            # A texture cut is still one surface. Check in exported float
            # precision and insist that animation preserves the weld.
            points,first,key=np.unique(p,axis=0,return_index=True,return_inverse=True)
            key=key.ravel()
            same=first[key]
            assert np.array_equal(j,j[same]) and np.array_equal(w,w[same])
            assert np.array_equal(uv[:,2:],uv[same,2:])
            faces=key[t]
            edges=np.stack((faces.ravel(),np.roll(faces,1,axis=1).ravel()),axis=1)
            pairs,count=np.unique(np.sort(edges,axis=1),axis=0,return_counts=True)
            assert np.all(count<=2) and np.all(pairs[:,0]!=pairs[:,1])
            border=points[pairs[count==1].ravel()]
            # The supplied mouths and one pair of eyelids have open rims.
            assert np.all((border[:,1]>.78)&(border[:,2]>.45)&(abs(border[:,0])<.11)), 'open seam'
            print(' ',len(p)-len(points),'seam duplicates move together, no open body edges below the face')
            u,v=(uv[:,2]-.5)*320.,uv[:,3]*416.-220.
            assert np.max(uv[:,8]*uv[:,4])<.0001, 'face and digit masks overlap'
            for side in ('l_front','r_front','l_rear','r_rear'):
                for k,finger in enumerate(('Thumb','Index','Mid','Ring','Pinky')):
                    digit=side+finger+'Toe3'
                    weighted=(w*(j==list(bones).index(digit))).sum(1)>.5
                    plate=(abs(u-(k-2)*60.)<10.5)&(abs(v-141.)<11.5)
                    keep=plate&weighted&(uv[:,8]>.95)&(uv[:,9]>.48)
                    assert keep.sum()>=4, (digit,'nail missing',keep.sum())
                    assert np.linalg.norm(n[keep].mean(0))>.52, (digit,'nail wraps around finger')
            print('  20 fitted nails, separate hand and facial regions')
        if name in ('eyes','GuardHair'):
            assert np.all((area*n[t].mean(1)).sum(1)<0.), name
        print(' ', name, len(p), 'vertices', len(t), 'triangles',
              (np.linalg.norm(area, axis=1) < 1e-11).sum(), 'degenerate',
              (normals < .99).sum(), 'short normals')


def eye_depth(points, tris, center, yaw, radius=62):
    """Rasterize an orthographic 62 mm window into one eye, at 2 px/mm."""
    p = points-center
    x,y,z = (p*2000).T
    co,si = np.cos(yaw),np.sin(yaw)
    projected = np.stack((co*x-si*z+radius,radius-y,co*z+si*x),axis=1)
    a,b,c = projected[tris].transpose(1,0,2)
    l,t = np.maximum(np.ceil(np.minimum(np.minimum(a,b),c)[:,:2]),0).astype(int).T
    r,d = np.minimum(np.floor(np.maximum(np.maximum(a,b),c)[:,:2]),2*radius-1).astype(int).T
    keep = np.flatnonzero((l<=r)&(t<=d))
    depth = np.full((2*radius,2*radius),-np.inf)
    if not len(keep):
        return depth
    # Vectorized scan conversion of each triangle's bounding rectangle.
    width,height = (r-l+1)[keep], (d-t+1)[keep]
    area = width*height
    tri = np.repeat(keep,area)
    idx = np.arange(len(tri))-np.repeat(np.cumsum(area)-area,area)
    u = l[tri]+idx%(r[tri]-l[tri]+1)
    v = t[tri]+idx//(r[tri]-l[tri]+1)
    delta1,delta2=b-a,c-a
    ex,ey,ez=delta1[tri].T
    fx,fy,fz=delta2[tri].T
    det=ex*fy-ey*fx
    u0,v0,z0=a[tri].T
    with np.errstate(divide='ignore',invalid='ignore'):
        j=((u-u0)*fy-(v-v0)*fx)/det
        k=(ex*(v-v0)-ey*(u-u0))/det
        inside=(j>=0)&(k>=0)&(j+k<=1)
    np.maximum.at(depth,(v[inside],u[inside]),(z0[inside]+j[inside]*ez[inside]+k[inside]*fz[inside]))
    return depth


def lid_test(data,side,top,bottom,yaw=0.):
    bones,_,parts=data
    p,n,j,w,t,uv = parts['fur']
    e,_,_,_,f,_ = parts['eyes']
    center=e[e[:,0]*(-1 if side=='l' else 1)>0].mean(0)
    center[2]=bones[side+'_eye'][2]
    moved = p.copy()
    for lid,angle in [('Upr',top),('Lwr',-bottom)]:
        name=side+'_eyelid'+lid
        strength = (w*(j==list(bones).index(name))).sum(1)
        _,y,z = (p-bones[name]).T
        moved[:,1] += strength*(y*(np.cos(angle)-1.)-z*np.sin(angle))
        moved[:,2] += strength*(z*(np.cos(angle)-1.)+y*np.sin(angle))
    globe=eye_depth(e,f,center,yaw)
    return globe>eye_depth(moved,t,center,yaw)


def blink_check(path):
    data=read(path)
    # Keep these paired with the full closure in PrimalPose.cpp.
    upper,lower=dict(male=(.926,.249),female=(.942,.278),juvenile=(1.018,.302))[path.stem]
    residual=[]
    for side in ('l','r'):
        for yaw in (0.,-.46,.46):
            opened=lid_test(data,side,0.,0.,yaw).sum()
            closed=lid_test(data,side,upper,lower,yaw).sum()
            assert opened>300, (path.stem,side,yaw,'missing eye')
            # Small gaps are possible at the lateral corner of the socket.
            assert closed/opened<(.002 if yaw==0. else .025), (path.stem,side,yaw,closed,opened)
            residual.append(closed/opened)
    print('  Blink, max visible across both eyes and three angles: %.2f%%'%(max(residual)*100))


def flex_check(path):
    """Guard against pinching at the middle joints as a fist opens."""
    if __package__:
        from .chimp_flexion import POSES, areas, blend, candidates, finger_chains
    else:
        from chimp_flexion import POSES, areas, blend, candidates, finger_chains
    bones,_,parts=read(path)
    p,n,j,w,t,_=parts['fur']
    for side in ('l','r'):
        chains=finger_chains(bones,side)
        influence=(w*np.isin(j,chains)).sum(1)
        faces=t[(influence[t]>.001).any(1)]
        ids,local=np.unique(faces,return_inverse=True)
        base=areas(p,n,faces)
        # Exclude pre-existing inverted or near-zero areas in the bind pose.
        valid=base>4.e-8
        assert valid.sum()>1000, (side,'no long fingers')
        worst=0
        for angles in POSES:
            q,m=candidates(p[ids],n[ids],j[ids],np.array(list(bones.values())),chains,angles)
            posed=areas(blend(w[ids],q),blend(w[ids],m),local.reshape(faces.shape))
            flips=np.count_nonzero(valid & (posed<0.))
            assert flips<.0025*valid.sum(), (path.stem,side,angles,flips)
            worst=max(worst,flips)
        print('  Hand %s, worst signed area reversals %d/%d in %d poses'%
              (side,worst,valid.sum(),len(POSES)))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--dir', type=Path, default=Path('unreal/Intermediate/Western'))
    parser.add_argument('--old', type=Path)
    parser.add_argument('--blink', action='store_true')
    parser.add_argument('--flex', action='store_true')
    args = parser.parse_args()
    for variant in ('male', 'female', 'juvenile'):
        check(args.dir/(variant+'.bin'), args.old)
        if args.blink:
            blink_check(args.dir/(variant+'.bin'))
        if args.flex:
            flex_check(args.dir/(variant+'.bin'))
