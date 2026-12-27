"""Fit the finger skinning in a fist, a reach and an open grip.

The supplied reference pose has the long fingers doubled back under the
palm. A wide extension can squeeze the skin through itself at the middle
joint. Redistribute existing influences offline, preserving the skeleton,
the bind shape and the four-weight limit in the game.
"""
import numpy as np


POSES = ((0.,0.,.57), (-1.03,-2.78,-3.22), (-1.31,-3.06,-3.50),
         (-.72,-2.47,-2.91))


def finger_chains(bones, side):
    ids = {key:i for i,key in enumerate(bones)}
    return np.array([[ids[side+'_front'+name+'Toe'+str(i)] for i in (1,2,3)]
                     for name in ('Index','Mid','Ring','Pinky')])


def candidates(p,n,j,positions,chains,angles):
    """Transform each point and normal by each of its four bones separately."""
    pivot = positions.copy()
    rotation = np.broadcast_to(np.eye(3),(len(pivot),3,3)).copy()
    for k,angle in enumerate(angles):
        indices = chains[:,k]
        c,s = np.cos(angle),np.sin(angle)
        rotation[indices] = [[1.,0.,0.],[0.,c,s],[0.,-s,c]]
        if k:
            parent = chains[:,k-1]
            delta = positions[indices]-positions[parent]
            pivot[indices] = pivot[parent]+np.einsum('ij,ijk->ik',delta,rotation[parent])
    matrix = rotation[j]
    q = np.einsum('nkd,nkdi->nki',p[:,None,:]-positions[j],matrix)+pivot[j]
    m = np.einsum('nd,nkdi->nki',n,matrix)
    return q,m


def areas(points,normals,tri):
    i,j,k = tri.T
    reference = (normals[i]+normals[j]+normals[k])/3.
    vec = np.cross(points[k]-points[i],points[j]-points[i])
    return np.einsum('ij,ij->i',vec,reference)


def blend(w,values):
    return np.einsum('ij,ijk->ik',w,values)


def distribute(p,j,w,t,amount):
    # Short physical edges transfer more weight across the joint. Work
    # with only the bones that actually influence this hand.
    used,local = np.unique(j,return_inverse=True)
    weights = np.zeros((len(p),len(used)))
    np.add.at(weights,(np.arange(len(p))[:,None],local.reshape(j.shape)),w)
    original = weights.copy()
    edges = np.stack((t.ravel(),np.roll(t,1,axis=1).ravel()),axis=1)
    edges = np.unique(np.sort(edges,axis=1),axis=0)
    rows,cols = edges.ravel(),edges[:,::-1].ravel()
    distance = np.linalg.norm(p[edges[:,0]]-p[edges[:,1]],axis=1)
    scale = np.clip(.003/np.maximum(.0002,distance),.4,3.).repeat(2)
    scale /= np.bincount(rows,scale)[rows]
    for _ in range(11):
        out = np.zeros_like(weights)
        np.add.at(out,rows,weights[cols]*scale[:,None])
        weights = .30*weights+.70*out
    weights = original+amount[:,None]*(weights-original)
    ids = np.argsort(-weights,axis=1)[:,:4]
    values = np.take_along_axis(weights,ids,axis=1)
    return used[ids],values/values.sum(1,keepdims=True)


def fit_hand(p,n,j,w,t,amount,positions,chains):
    j,w = distribute(p,j,w,t,amount)
    initial = areas(p,n,t)
    # Ignore zero-area welds and triangles already opposing their shading
    # normals in the original pose. Constrain the surrounding ring too.
    valid = initial>4.e-8
    t,initial = t[valid],initial[valid]
    poses = []
    for angles in POSES:
        target,normal = candidates(p,n,j,positions,chains,angles)
        q,m = blend(w,target),blend(w,normal)
        small = areas(q,m,t)<.54*initial
        near = np.zeros(len(p),bool)
        near[t[small]] = True
        use = near[t].any(1)
        poses.append((target,normal,t[use],initial[use]))
    movable = (w>5.e-5)&(amount[:,None]>.05)
    # Project each constraint onto the weights of the triangle's three
    # corners, then average at shared vertices. The zero-sum projection
    # lets one joint give up influence while another takes it over.
    for _ in range(96):
        update = np.zeros_like(w)
        count = np.zeros(len(p))
        for target,normal,faces,base in poses:
            q,m = blend(w,target),blend(w,normal)
            a,b,c = faces.T
            u,v = q[b]-q[a],q[c]-q[a]
            direction = (m[a]+m[b]+m[c])/3.
            gap = .305*base-np.einsum('ij,ij->i',np.cross(v,u),direction)
            active = gap>1.e-11
            if not active.any():
                continue
            tri = faces[active]
            d1 = np.cross(direction[active],v[active])
            d2 = np.cross(u[active],direction[active])
            grad = np.stack((-d1-d2,d1,d2),axis=1)
            coeff = np.einsum('ijk,ijlk->ijl',grad,target[tri])
            mask = movable[tri]
            mean = (coeff*mask).sum(2,keepdims=True)/np.maximum(1,mask.sum(2,keepdims=True))
            coeff = (coeff-mean)*mask
            scale = gap[active]/((coeff*coeff).sum((1,2))+1.e-18)
            np.add.at(update,tri,np.clip(coeff*scale[:,None,None],-.13,.13))
            np.add.at(count,tri,1.)
        if not count.any():
            break
        w = np.clip(w+.95*update/np.maximum(1.,count[:,None]),0.,1.)
        w /= w.sum(1,keepdims=True)
    return j,w


def flexion(points,normals,joints,weights,triangles,bones):
    j,w = joints.copy(),weights.copy()
    positions = np.array(list(bones.values()))
    for side in ('l','r'):
        chains = finger_chains(bones,side)
        amount = (weights*np.isin(joints,chains)).sum(1)
        faces = triangles[(amount[triangles]>.0001).any(1)]
        ids = np.unique(faces)
        # Share a solution across coincident vertices on texture seams.
        _,key,idx = np.unique(np.rint(points[ids]*1e5).astype(np.int32),
                              axis=0,return_index=True,return_inverse=True)
        idx = idx.ravel()
        keep = ids[key]
        lookup = np.full(len(points),-1)
        lookup[ids] = idx
        new_j,new_w = fit_hand(points[keep],normals[keep],joints[keep],weights[keep],
            lookup[faces],np.clip(amount[keep]*4.,0.,1.),positions,chains)
        j[ids],w[ids] = new_j[idx],new_w[idx]
    return j,w
