"""Rest-pose sculpt for the three Blender characters. All distances in metres.

Sculpt on the evaluated surface before distributing hair. The bind pivots
and knuckle/sole markers stay in their original space. X is lateral, Y up,
Z forward. Facial detail uses a separate chart registered to each head.
"""
import numpy as np

from chimp_groom import coat_normals, ramp, refine, unit
from chimp_digits import extremities
from chimp_flexion import flexion


def bell(x):
    return np.exp(-x*x)


def face_chart(points, bones, who):
    # Coordinates in a shared millimetre-scale landmark frame. The original
    # UV layouts differ in rotation, scale and island boundaries.
    eye = bones['l_eye']
    middle = (eye[1]+bones['r_eye'][1])*.5
    eye_sep = abs(eye[0])
    if who == 'female':
        # The eyeball centres sit slightly inside the original joint pivots.
        middle += .0055
        eye_sep -= .005
    x, y, f = points.T
    h = (y-middle)*162./(middle-bones['c_lipUpr'][1])
    a = x*47.5/eye_sep
    # Ease toward a constant width near the mouth. The juvenile has a
    # proportionally large cranium and wider orbital spacing.
    a += (x*1000-a)*ramp(-40.,-136.,h)
    z = (f-eye[2])*1000
    mask = ramp(-74.,2.,z)*ramp(146.,106.,abs(a))*ramp(-265.,-220.,h)
    mask *= ramp(137.,88.,h)
    chart = np.stack((.5+a/320., (144.-h)/416.), 1)
    return a, h, z, mask, np.clip(chart,.001,.999)


def limb_frame(points, bones, start, end):
    """Distance along a limb, radial distance, lateral and anterior position."""
    delta = points.copy()
    delta[:,0] = abs(delta[:,0])
    axis = bones[end+'R']-bones[start+'R']
    delta -= bones[start+'R']
    t = delta@axis/(axis@axis)
    radial = delta-t[:,None]*axis
    front = unit(np.cross(axis, [1.,0.,0.]))
    return t, np.linalg.norm(radial, axis=1), radial[:,0], radial@front


def inner_arm_coat(p, j, w, bones, length, who):
    """Blend short hair around the medial arm. Keep the axilla and wrist bare."""
    # A UV island mask on the source rig ends along the inside of both
    # arms. Follow each limb's axis and its actual skinning weights so
    # this gradient stops at the palm even on the smaller juvenile.
    arm = np.array([k.startswith(('upper','fore')) or '_frontLeg' in k for k in bones])
    weight = (arm[j]*w).sum(axis=1)
    x,y,f = p.T
    dither = .17*np.sin(79.*x+45.*y) + .13*np.cos(61.*f+36.*y)
    under = np.zeros(len(p))
    for a,b in [('upper','fore'), ('fore','hand')]:
        t,r,across,front = limb_frame(p,bones,a,b)
        # Taper across the flexor surface rather than dragging full
        # length locks from the outer elbow over the inside crease.
        medial = np.clip(-across/np.maximum(.025,r),0,1)
        coverage = (.0084-.0043*medial+.0012*np.tanh(front*28.))
        if a=='upper':
            coverage *= ramp(.01,.37,t)*ramp(1.21,.96,t)
        else:
            coverage *= ramp(-.22,.068,t)*ramp(1.03,.75,t)
        under = np.maximum(under,coverage)
    under *= ramp(.10,.89,weight)*(1.+dither)*(.77 if who=='juvenile' else 1.)
    return np.maximum(length,under)


def trunk_and_limbs(p, bones, who):
    x, y, f = p.T
    ax = abs(x)
    thorax = bones['thorax']
    shoulder = bones['upperR']
    hip = bones['thighR']
    length = thorax[2]-hip[2]
    spine = (f-hip[2])/length
    high = ramp(.73,1.06,y)
    upper_back = high*ramp(1.88,1.25,spine)*ramp(-.46,.09,spine)
    back = (y-hip[1])-.35*(f-hip[2])
    # Two sliding shoulder blades and the valley along the spine. The
    # ridges taper into the neck rather than forming a hump in profile.
    scapula = bell((ax-.142-.067*(spine-1.))/.087)*bell((spine-1.07)/.435)
    trap = bell((ax-.076)/.09)*bell((spine-1.25)/.50)
    lumbar = bell((ax-.069)/.048)*bell((spine-.24)/.55)
    d = upper_back*(.026*scapula+.010*trap+.007*lumbar-.008*bell(x/.042))
    # Rib cage, waist, and flank, with a rounded transition into the hip.
    flank = ramp(.125,.19,ax)*ramp(.306,.235,ax)*ramp(.46,.67,y)
    d += flank*bell((back-.08)/.19)*(.014*bell((spine-.72)/.48)-.008*bell((spine-.04)/.26))
    # Deltoid, triceps, and the long extensor mass leading into the wrist.
    t, r, side, front = limb_frame(p,bones,'upper','fore')
    arm = ramp(.226,.146,r)*ramp(.114,.208,ax)*ramp(-.48,-.14,t)*ramp(1.15,.94,t)
    d += arm*(.023*bell((t-.088)/.28)*ramp(-.07,.06,side)
              +.013*bell((t-.46)/.33)*ramp(.02,-.093,front)
              +.009*bell((t-.53)/.26)*ramp(.00,.09,front)
              -.006*bell((t-.89)/.14))
    t, r, side, front = limb_frame(p,bones,'fore','hand')
    fore = ramp(.173,.105,r)*ramp(.105,.18,ax)*ramp(-.15,.095,t)*ramp(1.07,.90,t)
    d += fore*(.014*bell((t-.31)/.32)*(.52+.58*ramp(-.05,.06,side))
               -.004*bell((t-.85)/.15)+.004*bell((front-.043)/.026)*bell((t-.61)/.31))
    # Haunches and the lateral sweep of the quadriceps. Leave the inside
    # of the knee clear when the thigh and calf approach in a climbing pose.
    t, r, side, front = limb_frame(p,bones,'thigh','shank')
    haunch = ramp(.257,.155,r)*ramp(-.65,-.13,t)*ramp(1.21,.91,t)
    d += haunch*(.020*bell((t-.14)/.49)*ramp(.023,-.096,front)
                 +.012*bell((t-.56)/.33)*ramp(-.01,.085,side)
                 +.008*bell((t-.47)/.27)*ramp(.01,.08,front))
    t, r, side, front = limb_frame(p,bones,'shank','foot')
    calf = ramp(.158,.091,r)*ramp(-.08,.18,t)*ramp(.98,.75,t)
    d += calf*(.011*bell((t-.37)/.26)*ramp(.067,-.022,front)-.004*bell((t-.82)/.16))
    # Ankle and wrist relief fades before the contact patches.
    d *= ramp(.113,.217,y)
    return d*dict(male=1.,female=.76,juvenile=.43)[who]


def facial_forms(p, bones, who):
    a, h, z, face, chart = face_chart(p,bones,who)
    x = abs(a)
    adult = dict(male=1.,female=.84,juvenile=.36)[who]
    # The supraorbital torus rises laterally, then turns down at the temple.
    ridge = 35. + 5.*bell((x-53.)/29.) - .008*(x-46.)**2
    brow = bell((h-ridge)/16.)*ramp(106.,74.,x)*ramp(14.,37.,z)
    glabella = bell(x/22.)*bell((h-20.)/20.)*ramp(8.,34.,z)
    temple = bell((x-94.)/25.)*bell((h-39.)/36.)
    cheek = bell((x-79.)/23.)*bell((h+48.)/29.)
    under = bell((x-49.)/25.)*bell((h+33.)/12.)
    # Nose wings and alar crease. Preserve the rim and interior of the nares.
    wing = bell((x-30.)/14.)*bell((h+68.)/12.)*ramp(38.,59.,z)
    ala = bell((x-42.+.3*(h+72.))/5.)*bell((h+72.)/16.)
    fold = bell((x-54.+.31*(h+110.))/7.)*bell((h+110.)/40.)
    pad = bell((x-31.)/24.)*bell((h+118.)/30.)
    philtrum = bell(x/6.)*bell((h+106.)/27.)
    # Paired lip rolls with a recessed seam, continuous into the corners.
    seam = h+166.-.0026*x*x
    lips = (2.1*bell((seam-8.)/6.)+2.9*bell((seam+6.)/5.)
            -1.2*bell(seam/2.8))*ramp(72.,44.,x)*ramp(18.,41.,z)
    relief = (adult*(8.8*brow+3.2*glabella-2.5*temple+3.1*cheek-1.3*under)
              +1.9*wing-1.05*ala-1.57*fold+1.9*pad-.96*philtrum+lips)
    d = relief*.001*face
    # A small asymmetry across the brows and the cheek soft tissues.
    d += .0011*adult*face*np.sign(a)*(.9*cheek-brow)
    x0, y, f = p.T
    ear = bones['l_ear']
    pinna = ramp(.112,.154,abs(x0))*bell((y-ear[1])/.097)*bell((f-ear[2])/.086)
    # Round the ear helix while retaining the existing concha.
    d += .0022*pinna*bell((abs(x0)-abs(ear[0])-.033)/.018)
    return d, chart, face, pinna


def smooth_change(p, n, t, q):
    """Rotate authored shading normals by the sculpt, shared across UV cuts."""
    _, seam = np.unique(np.rint(p*100000).astype(np.int32),axis=0,return_inverse=True)
    seam = seam.reshape(-1)
    def surface(v):
        a,b,c = v[t].transpose(1,0,2)
        tri = np.cross(c-a,b-a)
        total = np.zeros((seam.max()+1,3))
        for corner in t.T:
            np.add.at(total,seam[corner],tri)
        return unit(total)[seam]
    return unit(n + surface(q)-surface(p))


def safe_displacement(points, triangles, delta, seam):
    """Limit local compression on either side of a tight joint crease.

    Compare the two oriented areas before updating the normals. Restrict
    the whole shared vertex, including UV duplicates, not individual faces.
    """
    def area(v, tris):
        a,b,c = v[tris].transpose(1,0,2)
        return np.cross(b-a,c-a)
    original = area(points,triangles)
    minimum = (original*original).sum(1)*.19
    strength = np.ones(seam.max()+1)
    displaced = points+delta
    for _ in range(16):
        changed = area(displaced,triangles)
        failed = (changed*original).sum(1)<minimum
        if not np.any(failed):
            return displaced
        strength[np.unique(seam[triangles[failed]])] *= .59
        displaced = points+strength[seam,None]*delta
    raise ValueError("Sculpt crosses a crease in the source mesh")


def eyelids(points, joints, weights, bones):
    """Give the female's unweighted lower lids a narrow, tapered influence."""
    j,w = joints.copy(),weights.copy()
    names = list(bones)
    for key,side in [('l',-1),('r',1)]:
        lower = names.index(key+'_eyelidLwr')
        upper = names.index(key+'_eyelidUpr')
        if np.any(w[j==lower]>.01):
            continue
        x,y,z = (points-bones[key+'_eye']).T
        lateral = abs(x+.005*side)
        band = ramp(-.020,-.008,y)*ramp(.003,-.003,y)
        band *= ramp(.010,.020,z)*ramp(.025,.009,lateral)
        band *= 1.-ramp(.0,.08,(w*(j==upper)).sum(1))
        selected = band>.002
        order = np.argsort(-w[selected],axis=1)[:,:3]
        old = np.take_along_axis(w[selected],order,axis=1)
        strength = .65*band[selected,None]
        j[selected,:3] = np.take_along_axis(j[selected],order,axis=1)
        j[selected,3] = lower
        w[selected,:3] = old*((1.-strength)/old.sum(1,keepdims=True))
        w[selected,3:] = strength
    return j,w


def body(points, normals, joints, weights, triangles, uv, lengths, bones, who, source):
    # The bind positions identify vertices duplicated only for texture
    # coordinates. Evaluation in Blender can round their poses differently.
    _,first,key = np.unique(source,axis=0,return_index=True,return_inverse=True)
    same = first[key.ravel()]
    assert np.max(np.linalg.norm(points-points[same],axis=1))<.00001
    points,joints,weights = points[same],joints[same],weights[same]
    data = (points,normals,joints,weights,triangles,np.column_stack((uv,lengths)))
    for level in range(2):
        p = data[0]
        x,y,f = p.T
        head = (f>bones['head'][2]-.055)&(y>bones['head'][1]-.30)
        face = (f>bones['l_eye'][2]-.058)&head
        distal = (y<.284)
        spacing = np.where(face,.0044,np.where(head,.011,np.where(distal,.0105,.032)))
        if level:
            spacing = np.where(head,spacing,np.where(distal,np.where(y<.158,.0073,.013),.063))
        data = refine(*data,spacing)
    p,n,j,w,t,values = data
    face_form, chart, mask, pinna = facial_forms(p,bones,who)
    pads,hand = extremities(p,j,w,bones,chart,who)
    shape = trunk_and_limbs(p,bones,who)+face_form+pads
    # Displace coincident seam vertices along a single direction. Broad
    # deformations use smoothed normals to avoid ridges in bent areas.
    _, seam = np.unique(np.rint(p*100000).astype(np.int32),axis=0,return_inverse=True)
    seam = seam.reshape(-1)
    dirs = np.zeros((seam.max()+1,3))
    np.add.at(dirs,seam,n)
    q = safe_displacement(p,t,unit(dirs)[seam]*shape[:,None],seam)
    n = coat_normals(q,smooth_change(p,n,t,q),bones)
    j,w = eyelids(q,j,w,bones)
    j,w = flexion(q,n,j,w,t,bones)
    # The fine hair on the back of the hand thins out over the knuckles.
    # Limit long locks falling across the fingers when the hand is open.
    length = values[:,2]*(1.-.54*hand[:,0]*ramp(.242,.110,q[:,1]))
    length = inner_arm_coat(q,j,w,bones,length,who)
    # RGB and alpha are linear masks, not visible colour.
    coat = ramp(.0009,.006,length)
    x,y,f = p.T
    cavity = ramp(.93,.66,y)*ramp(.13,.022,abs(x))*ramp(.48,.22,f)*ramp(-.60,-.36,f)
    masks = np.stack((mask,coat,1.-.46*cavity,pinna),1)
    return q,n,j,w,t,np.column_stack((values[:,:2],chart,masks,hand)),length


def corneas(data, bones, who):
    # Fit each eyeball in the original head, including the female's
    # off-centre eye pivots. Build a shallow convex cornea over the iris.
    for _ in range(2):
        data = refine(*data, np.full(len(data[0]),.0021))
    p,n,j,w,t,uv = data
    chart = np.zeros((len(p),2))
    for side in (-1,1):
        inside = p[:,0]*side>0
        pos = p[inside]
        sphere = np.linalg.lstsq(np.c_[2*pos,np.ones(len(pos))],(pos*pos).sum(1),rcond=None)[0]
        center = sphere[:3]
        radius = np.sqrt(sphere[3]+(center@center))
        normal = unit(pos-center)
        # Preserve the original eyelid contact. Blend to a modest bulge
        # only at the forward pole, with a continuous surface normal.
        # The adult lid openings lie below the globe's equator. Register the
        # optical pole to the exposed iris instead of the centre of the mesh.
        pitch = dict(male=.196,female=.203,juvenile=.055)[who]
        optical = np.array([0.,-np.sin(pitch),np.cos(pitch)])
        upright = np.array([0.,np.cos(pitch),np.sin(pitch)])
        t0 = ramp(.67,1.,normal@optical)
        q = unit(pos-center)*radius
        q += (t0*radius*.032)[:,None]*optical
        p[inside] = q+center
        n[inside] = unit(normal-.104*t0[:,None]*optical)
        chart[inside] = .5+np.stack((q[:,0],-q@upright),1)/(2.13*radius)
    return p,n,j,w,t,np.column_stack((uv,chart))
