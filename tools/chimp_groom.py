"""Offline strand atlas and regional grooming. Uses Blender's bundled NumPy."""
import struct
import zlib
import numpy as np


def unit(v):
    return v / np.maximum(1e-9, np.linalg.norm(v, axis=-1, keepdims=True))


def ramp(a, b, value):
    t = np.clip((value-a)/(b-a), 0., 1.)
    return t*t*(3.-2.*t)


def write_pores(path):
    # Periodic micro-normal tile with shallow follicles and fine skin folds.
    rng = np.random.default_rng(128)
    n = 256
    h = np.zeros((n,n))
    for frequency,stretch,strength in [(.035,2.7,.33),(.09,1.3,.25),(.22,1.,.072)]:
        freq = np.fft.fftfreq(n)
        kernel = np.exp(-((freq[None,:]*stretch)**2+freq[:,None]**2)/(2*frequency**2))
        wave = np.fft.ifft2(np.fft.fft2(rng.normal(size=h.shape))*kernel).real
        h += strength*wave/wave.std()
    dy,dx = np.mgrid[-7:8,-7:8]
    for i in range(970):
        px,py = rng.integers(n,size=2)
        r = (dx*dx+dy*dy)/rng.uniform(1.1,4.2)
        h[(py+dy)%n,(px+dx)%n] -= rng.uniform(.33,1.35)*(np.exp(-.58*r)-.25*np.exp(-.15*r))
    slopes = [(np.roll(h,-1,axis=k)-np.roll(h,1,axis=k))*.5 for k in (1,0)]
    tile = unit(np.stack((-slopes[0],-slopes[1],np.ones_like(h)),axis=-1))
    png(path,np.rint((tile*.5+.5)*255).astype(np.uint8))


def write_atlas(path):
    write_pores(path.with_name("pores.png"))
    # Each tile contains a different group of hairs. R is coverage, G is
    # pigment, B is a root-to-tip gradient. Preserve coverage in mipmaps.
    rng = np.random.default_rng(893)
    n = 256
    u = (np.arange(n, dtype=np.float32)[None,:]+.5)/n
    v = u.T
    atlas = np.zeros((4*n, 4*n, 3), np.uint8)
    for i in range(16):
        tile = atlas[i//4*n:i//4*n+n, i%4*n:i%4*n+n]
        alpha = np.zeros((n,n))
        tone = np.zeros_like(alpha)
        count = [26, 19, 11, 5][i//4]
        for strand in range(count):
            length = .96 if strand==0 else rng.uniform(.48,.96)
            t = np.clip((v-rng.uniform(.02,.09))/length,0,1)
            center = rng.uniform(.10,.90)
            center = .5+(center-.5)*(1.-.27*t) + rng.uniform(-.14,.14)*t*t
            center += rng.uniform(.009,.056)*np.sin(t*rng.uniform(3,11)+rng.uniform(0,6))
            radius = rng.uniform(.009,.019)*(1.-.60*t)
            a = (1.-ramp(.35,1.15,abs(u-center)/radius))*ramp(0,.09,t)*(1-ramp(.72,1,t))
            alpha += (1-alpha)*a
            tone = tone*(1-a)+a*rng.uniform(.25,1.)
        if i>=14:
            # Reserved for guard fibres. Keep a solid core through the
            # first few mips so the tip can thin naturally under TSR.
            t = np.clip((v-.036)/.926,0.,1.)
            center = .5+.097*np.sin(8.7*t)+.043*np.sin(19.*t)
            radius = .148-.069*t
            alpha = (1.-ramp(.42,1.16,abs(u-center)/radius))
            alpha *= ramp(.0,.062,t)*(1.-ramp(.74,1.,t))
            if i==14:
                edge = .29+.066*np.sin(t*10.1+1.82)
                extra = (1.-ramp(.038,.108,abs(u-edge)))*ramp(.02,.16,t)*(1.-ramp(.47,.78,t))
                alpha = np.maximum(alpha,extra)
            tone = alpha*(.59+.22*t)
        alpha *= ramp(.02,.11,u)*ramp(.98,.89,u)*ramp(.99,.83,v)
        tile[:,:,0] = np.rint(alpha*255)
        tile[:,:,1] = np.rint(tone*255)
        tile[:,:,2] = np.rint(v*255)
    png(path,atlas)


def png(path, atlas):
    def chunk(tag, data):
        return struct.pack('>I',len(data))+tag+data+struct.pack('>I',zlib.crc32(tag+data))
    rows = b''.join(b'\0'+r.tobytes() for r in atlas)
    path.write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>2I5B',atlas.shape[1],atlas.shape[0],8,2,0,0,0))+
                     chunk(b'IDAT',zlib.compress(rows))+chunk(b'IEND',b''))


def skin(ids, bary, joints, weights):
    """Combine up to twelve influences, keeping the four strongest."""
    mixes = np.zeros((len(ids),int(joints.max())+1),np.float32)
    np.add.at(mixes,(np.arange(len(ids))[:,None,None],joints[ids]),weights[ids]*bary)
    j = np.argpartition(-mixes,3,axis=1)[:,:4]
    w = np.take_along_axis(mixes,j,axis=1)
    return j, w/w.sum(1,keepdims=True)


def coat_normals(points, normals, pivots):
    """Shade across the deep knee fold as a continuous layer of short fur."""
    for side in ('L', 'R'):
        knee = pivots['shank'+side]
        thigh = unit(pivots['thigh'+side]-knee)
        shin = unit(pivots['foot'+side]-knee)
        back, up = unit(thigh+shin), unit(thigh-shin)
        side_axis = np.cross(back, up)
        delta = points-knee
        depth, across = delta@back, delta@side_axis
        falloff = ramp(.070, .018, abs(delta@up))*ramp(.110, .045, abs(across))
        falloff *= ramp(.064, .115, depth)*ramp(.235, .164, depth)
        mask = falloff > 0
        blend = .92*falloff[mask, None]
        smooth = unit(back + 8*across[mask, None]*side_axis)
        normals[mask] = unit(normals[mask]*(1-blend)+smooth*blend)
    return normals


def refine(points, normals, joints, weights, triangles, uv, spacing):
    # Each edge is shared by both incident triangles, including at the
    # transition from the close-up face to the body.
    edges = np.stack((triangles,np.roll(triangles,-1,axis=1)),axis=-1)
    pairs, inv = np.unique(np.sort(edges.reshape(-1,2),axis=1),axis=0,return_inverse=True)
    a,b = pairs.T
    use = np.linalg.norm(points[b]-points[a],axis=1) > np.minimum(spacing[a],spacing[b])
    if not use.any():
        return points,normals,joints,weights,triangles,uv
    ids = pairs[use]
    lookup = np.full(len(pairs),-1)
    lookup[use] = np.arange(len(ids))+len(points)
    split = lookup[inv].reshape(-1,3)
    a,b = ids.T
    edge = points[b]-points[a]
    na,nb = normals[a],normals[b]
    # Don't inflate sharp folds through the lip seam or eyelid.
    curve = .11*ramp(-.4,.45,(na*nb).sum(1,keepdims=True))
    offset = (nb*(edge*nb).sum(1,keepdims=True)-na*(edge*na).sum(1,keepdims=True))*curve
    # Seam edges have separate vertex indices and possibly different normals
    # on each UV island. Share their curved midpoints and influences. Leaving
    # each island to bend on its own opens a seam when the fingers extend.
    weld = np.unique(points,axis=0,return_inverse=True)[1].ravel()
    physical = np.sort(weld[ids],axis=1)
    _,first,key,count = np.unique(physical,axis=0,return_index=True,
                                  return_inverse=True,return_counts=True)
    key = key.ravel()
    shared = np.zeros((len(first),3))
    np.add.at(shared,key,offset)
    mid = (points[a]+points[b])*.5+(shared/count[:,None])[key]
    j,w = skin(ids,.5,joints,weights)
    j,w = j[first[key]],w[first[key]]
    faces = []
    for tri,half in zip(triangles,split):
        count = int((half>=0).sum())
        if count==0:
            faces.append(tri)
            continue
        k = 0 if count==3 else int(np.argmax(half>=0) if count==1 else (np.argmin(half)+1)%3)
        x,y,z = np.roll(tri,-k)
        m,n,o = np.roll(half,-k)
        if count==3: faces.extend(((x,m,o),(m,y,n),(n,z,o),(m,n,o)))
        elif count==2: faces.extend(((x,m,z),(m,y,n),(m,n,z)))
        else: faces.extend(((x,m,z),(m,y,z)))
    return (np.vstack((points,mid)),np.vstack((normals,unit(na+nb))),
            np.vstack((joints,j)),np.vstack((weights,w)),np.asarray(faces),
            np.vstack((uv,(uv[a]+uv[b])*.5)))


def groom(points, normals, triangles, lengths, joints, weights, pivots, juvenile):
    # Actor space is lateral, up, forward in metres. The original mask
    # follows bare skin, including the ear rims, nose, eyelids and palms.
    rng = np.random.default_rng(372+int(abs(pivots['l_eye'][0])*10000))
    tri = points[triangles]
    area = np.linalg.norm(np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]),axis=1)
    root = tri.mean(1)
    head = pivots['head']
    face = ramp(head[2]-.08,head[2]+.12,root[:,2])*ramp(.69,.96,root[:,1])
    shoulder = ramp(.68,1.04,root[:,1])*ramp(-.32,.04,root[:,2])
    beard = ramp(pivots['c_lipLwr'][2]-.14,pivots['c_lipLwr'][2]-.055,root[:,2])*ramp(.91,.84,root[:,1])
    prob = area*ramp(.00055,.0035,lengths[triangles].mean(1))*(.87+1.28*shoulder+2.85*face+9.*beard)
    # Close the thin coat over the chest, belly and the backs of the legs,
    # where the painted skin otherwise shows as a flat, bare patch.
    centre = root.T
    down = ramp(.18,-.55,normals[triangles,1].mean(1))
    chest = down*ramp(.27,.17,abs(centre[0]))*ramp(.47,.60,centre[1])*ramp(head[2]-.06,head[2]-.16,centre[2])
    haunch = ramp(.22,.34,centre[1])*ramp(.92,.76,centre[1])*ramp(.02,-.16,centre[2])
    forearm = ramp(.15,.23,abs(centre[0]))*ramp(.15,.24,centre[1])*ramp(.80,.62,centre[1])*ramp(-.10,.02,centre[2])
    prob *= 1.+2.3*chest+2.9*haunch+1.5*forearm
    ids = triangles[rng.choice(len(tri),51800 if juvenile else 60300,p=prob/prob.sum())]
    # A second pass places narrow flyaway fibres into the outer coat.
    # Sample the skinned surface again so they have distinct follicles.
    x0,y0,z0=root.T
    limb=ramp(.135,.224,abs(x0))*ramp(.193,.34,y0)*ramp(-.05,.16,z0)
    sideburn=face*ramp(.044,.098,abs(x0))*ramp(.045,.166,z0-head[2]+.07)
    mix=area*ramp(.00079,.0038,lengths[triangles].mean(1))
    mix*=.21+4.7*limb+1.19*shoulder+1.7*sideburn+5.6*beard
    guards=triangles[rng.choice(len(tri),13100 if juvenile else 23700,p=mix/mix.sum())]
    count=len(ids)
    ids=np.vstack([ids,guards])
    # Add sparse hairs to the bare muzzle, chin margin and outer brow.
    # Keep a gap at the nostrils and along both eyelid margins.
    ex,ey,ef = pivots['l_eye']
    lip = pivots['c_lipUpr']
    ax = abs(root[:,0])
    h = root[:,1]-ey
    front = normals[triangles,2].mean(1)
    chin_edge = ramp(lip[1]+.004,lip[1]-.027,root[:,1])*ramp(lip[2]-.098,lip[2]-.018,root[:,2])
    upper_lip = ramp(.095,.062,ax)*ramp(.007,.028,ax)*ramp(-.082,-.116,h)*ramp(-.172,-.144,h)
    eyebrow = ramp(.025,.040,h)*ramp(.071,.048,h)*ramp(.113,.067,ax)
    whiskers = area*(.75*chin_edge+.39*upper_lip+.84*eyebrow)
    whiskers *= ramp(ef-.024,ef+.003,root[:,2])*ramp(.12,.64,front)
    extra = triangles[rng.choice(len(tri),1030 if not juvenile else 570,p=whiskers/whiskers.sum())]
    special = np.arange(len(ids)+len(extra))>=len(ids)
    guard = (np.arange(len(special))>=count) & ~special
    ids = np.vstack((ids,extra))
    bary = rng.exponential(size=(len(ids),3,1))
    bary /= bary.sum(1,keepdims=True)
    raw = (lengths[ids]*bary[:,:,0]).sum(1)
    keep = (raw>.0008)|special
    ids,bary,raw,special,guard = ids[keep],bary[keep],raw[keep],special[keep],guard[keep]
    def sample(a): return (a[ids]*bary).sum(1)
    p = sample(points)
    n = unit(sample(normals))
    x,z,f = p.T
    def noise(): return rng.normal(size=len(x))
    eye = pivots['l_eyelidUpr']
    lip = pivots['c_lipLwr']
    skull = ramp(head[2]-.08,head[2]+.06,f)*ramp(.68,.88,z)
    face = skull*ramp(eye[2]-.18,eye[2]-.02,f)
    chin = ramp(lip[2]-.135,lip[2]-.035,f)*ramp(lip[1]+.012,lip[1]-.028,z)*ramp(.56,.77,z)
    crown = skull*ramp(eye[1]+.03,eye[1]+.125,z)
    cheek = face*(1-crown)*(1-chin)
    mantle = ramp(.73,1.07,z)*(1-skull)
    arms = ramp(.155,.28,abs(x))*(1-ramp(.78,1.10,z))
    forearms = arms*ramp(.65,.48,z)*ramp(.20,.36,z)*ramp(.01,.18,f)
    # Coherent locks follow the part, fan over each scapula, run down the
    # humerus and reverse along the outer forearm toward the elbow.
    swirl = np.sin(x*49.+f*36.+1.63*np.sin(z*17.))+np.sin(63.*z+11.*x+17.*f)
    fan = np.exp(-((abs(x)-.237)/.138)**2-((z-1.069)/.159)**2-((f-.024)/.261)**2)
    flow = np.stack((x*(.83+.65*mantle-1.1*arms)+.14*swirl+
                     np.sign(x)*(.81*crown+.39*fan),
                     -.94+.16*mantle+1.10*crown-.48*cheek+2.05*forearms+.12*swirl,
                     -.28-.76*mantle-.83*crown-.54*cheek+.24*arms-.66*forearms+.53*fan),1)
    brows = special & (z>ey)
    flow[brows,0] += np.sign(x[brows])*.89
    flow[brows,1] += 1.8
    flow += rng.normal(size=p.shape)*(.102+.064*face[:,None]+.19*guard[:,None])
    tang = unit(flow-n*(n*flow).sum(1,keepdims=True))
    side = np.cross(tang,n)
    length = np.clip(.008+raw*3.58,.012,.085)*np.clip(1.+.25*noise(),.53,1.63)
    chest = ramp(.27,.17,abs(x))*ramp(.47,.60,z)*ramp(head[2]-.06,head[2]-.16,f)*ramp(.18,-.55,n[:,1])
    # Long, broad locks lie over the thighs and rump and hide the skin.
    rump = ramp(.22,.34,z)*ramp(.92,.76,z)*ramp(.02,-.16,f)
    length *= 1.+.45*chest+.28*forearms+.30*rump
    length *= 1.-.11*mantle-.12*face-.05*crown
    length = length*(1-chin)+chin*np.clip(.022+.007*noise(),.009,.041)
    length[special] = (np.clip(.010+.004*noise(),.005,.018)+.009*chin)[special]
    width = np.clip(.002+.132*length,.0025,.0105)*(1.-.22*face)*rng.uniform(.69,1.23,len(x))
    width *= ramp(.00065,.004,raw)*.70+.30
    width *= 1.+.45*rump
    width[special]=.0021
    width[guard]=rng.uniform(.00074,.00155,guard.sum())
    length[guard]*=rng.uniform(.71,1.24,guard.sum())
    lift = np.clip(.405+.13*noise()+.044*fan+.074*crown+.047*chin,.11,.87)
    lift[special] += .19
    lift[guard]=np.clip(lift[guard]+.21,.19,.96)
    bend = .109*noise()+.047*swirl
    bend[guard]+=rng.normal(0.,.117,guard.sum())
    # Use atlas variants for dense underfur, finer hairlines and flyaways.
    fine = (raw<.0033)|(rng.random(len(x))<.14+.21*face)
    tile = np.where(fine,rng.integers(8,14,len(x)),rng.integers(0,8,len(x)))
    tile[special] = rng.integers(12,15,special.sum())
    tile[guard] = rng.integers(14,16,guard.sum())
    # Whole UV repeats carry the grey fraction without a second texture lookup.
    salt = (rng.random(len(x))<.037)*rng.uniform(.07,.47,len(x))
    # Scattered silvery tips follow the lower cheek towards the jaw. Let
    # the white hairs under the lip grade into them, with a darker root.
    jaw = ramp(.042,.084,abs(x))*ramp(.161,.123,abs(x))*ramp(eye[1]-.052,lip[1],z)
    jaw *= ramp(lip[2]-.19,lip[2]-.063,f)*ramp(lip[1]-.09,lip[1]-.04,z)
    grey = .058+.096*noise()+(.109*mantle+.061*arms+salt+.32*jaw if not juvenile else .018)+chin*.68
    grey[special & ~brows] += .34
    # Most guard hairs are only a little paler than their neighbours. A
    # few markedly lighter fibres break up the silhouette and the arm roll.
    grey[guard]+=rng.uniform(.03,.29 if not juvenile else .115,guard.sum())
    silver=guard & (rng.random(len(x))<(.044 if juvenile else .165+.06*arms))
    grey[silver]+=rng.uniform(.26,.57,silver.sum())
    grey = np.clip(grey,0,1)
    grey = np.rint(grey*15)
    roll = np.clip(.38*noise(),-1.24,1.24)
    # Strong curvature already turns the tip. Leave enough room for its
    # interpolated surface normal to remain on the outside of the ribbon.
    roll[guard] = np.clip(roll[guard],-.90,.90)
    across = side*np.cos(roll[:,None])+n*np.sin(roll[:,None])
    pos,uv,shading = [],[],[]
    for u,t in [(0.,0.),(1.,0.),(.045,.54),(.955,.54),(.5,1.)]:
        center = p+tang*(t*length)[:,None]+side*(t*t*length*bend)[:,None]
        center += n*(length*t*lift*(1.74-.98*t)-.00068)[:,None]
        pos.append(center+across*((2*u-1)*width)[:,None])
        shading.append(unit(n+tang*(.33*t-.14)+side*(bend*.88)[:,None]))
        uv.append(np.stack((grey+(tile%4+u)*.25,(tile//4+t)*.25),1))
    j,w = skin(ids,bary,joints,weights)
    # Match the reflected body winding, so two-sided shading keeps the
    # outward normal on the visible face of the coat.
    tris = np.arange(len(p))[:,None]*5+[0,2,1,2,3,1,2,4,3]
    return (np.stack(pos,1).reshape(-1,3),np.stack(shading,1).reshape(-1,3),
            j.repeat(5,0),w.repeat(5,0),tris,np.stack(uv,1).reshape(-1,2))
