"""Fit a shared skin chart to the hands and feet in each supplied bind pose.

The ten finger and ten toe chains are already articulated. They are curled
in the source, so a flat projection onto the back of the hand would also
print the nails on the palm. Unfold each segment around its own joints.
"""
import numpy as np

from chimp_groom import ramp, unit


NAMES = ('Thumb','Index','Mid','Ring','Pinky')
CENTRES = (-120.,-60.,0.,60.,120.)
JOINTS = (0.,66.,115.,157.)


def bell(x):
    return np.exp(-x*x)


def phalanx(p, w, pivots, front, thumb, side, lane):
    a,b,c = pivots
    # Locate the end of the last phalanx from its skinned cap, including
    # the individual flexion and splay of the terminal bones.
    last = p[w[:,2]>.62]
    if front:
        guess = [0.,-1.,0.] if thumb else [0.,1.,.45]
    else:
        guess = [-.24*side,-.39,.91] if thumb else [.07*side,-.74,.67]
    rank = (last-c)@guess
    tip = last[rank>=np.percentile(rank,85)].mean(0)
    forward = unit(tip-c)
    extent = np.max((last-c)@forward)
    assert .021<extent<.079, extent
    tip = c+forward*extent
    segments = np.diff(np.array([a,b,c,tip]),axis=0)
    tangents = unit(segments)
    bisect = unit(tangents[:-1]+tangents[1:])
    planes = np.stack((tangents[0],*bisect,forward))
    # Signed distances to the bisectors keep the chart continuous across
    # the outside of the highly flexed proximal joint.
    distance = np.stack([(p-point)@axis for point,axis in zip((a,b,c,tip),planes)],1)
    denom = np.maximum(distance[:,:-1]-distance[:,1:],.012)
    ratio = np.clip(distance[:,:-1]/denom,-.58,1.38)
    ratios = w/np.maximum(w.sum(1,keepdims=True),1e-8)
    y = (ratios*(JOINTS[:3]+ratio*np.diff(JOINTS))).sum(1)
    longitudinal = (p-c)@forward/extent
    end = ramp(.01,.55,longitudinal)*ramp(.22,.82,w[:,2])
    y += end*(115.+42.*longitudinal-y)
    # The nails face out from the fist, up from the toes, and towards
    # the medial edge of the thumb. Use a separate side mask on the pads.
    if thumb:
        up = [-side,.0,.32] if front else [-.82*side,.9,.15]
    else:
        up = [0.,.45,-1.] if front else [.15*side,.84,.72]
    transverse = unit(np.cross(forward,up))
    back = unit(np.cross(transverse,forward))
    if transverse[0]*side < 0:
        transverse *= -1.
    across = ((p-c)@transverse)*1000.
    high = ((p-c)@back)*1000.
    shell = (w[:,2]>.64)&(longitudinal>.24)&(longitudinal<.88)
    low,hi = np.percentile(across[shell],[2.,98.])
    inner,outer = np.percentile(high[shell],[2.,98.])
    width = max(10.,.5*(hi-low))
    x_tip = (across-(hi+low)*.5)*17./width
    dorsal = ramp(-.08,.61,(high-(inner+outer)*.5)/max(9.,.5*(outer-inner)))
    axis = (ratios*(np.array([a[0],b[0],c[0]])+segments[:,0]*ratio)).sum(1)
    x = side*(p[:,0]-axis)*1000.
    x += end*(x_tip-x)
    # Avoid a perfectly repeated set of wrinkles on opposite limbs.
    y += side*bell((y-65.)/49.)*(1.1*np.sin(.129*x+lane)+.053*x)
    return np.clip(x,-29.,29.),np.clip(y,-36.,157.),dorsal


def extremities(points, joints, weights, bones, chart, who):
    ids = {k:i for i,k in enumerate(bones)}
    idx = np.flatnonzero(points[:,1]<.36)
    p,j,w = points[idx],joints[idx],weights[idx]
    height = np.zeros(len(points))
    masks = np.zeros((len(points),2))
    for front in (True,False):
        for side,letter in ((-1,'l'),(1,'r')):
            prefix = letter+('_front' if front else '_rear')
            mid = bones[prefix+'MidToe1']
            wrist = ('hand' if front else 'foot')+letter.upper()
            root = (w*(j==ids[wrist])).sum(1)
            # Continue onto the metacarpals and the heel. These coordinates
            # apply only well below the head, in the unused facial chart.
            a = side*(p[:,0]-mid[0])*1000.
            b = (mid[1]-p[:,1] if front else p[:,2]-mid[2])*1000.
            x = root*np.clip(a*1.52,-152.,152.)
            y = root*np.clip(b,-211.,12.)
            total = root.copy()
            dorsal = root.copy()
            form = np.zeros(len(p))
            for name,lane in zip(NAMES,CENTRES):
                keys = [prefix+name+'Toe'+str(k) for k in (1,2,3)]
                influence = np.stack([(w*(j==ids[key])).sum(1) for key in keys],1)
                amount = influence.sum(1)
                active = amount>1.e-5
                u,v,d = phalanx(p[active],influence[active],
                    [bones[key] for key in keys],front,name=='Thumb',side,lane)
                factor = amount[active]
                x[active] += factor*(u+lane)
                y[active] += factor*v
                total += amount
                dorsal[active] += d*factor
                knuckle = (2.3*bell((v-3.)/15.)+1.92*bell((v-66.)/13.)+
                            1.27*bell((v-115.)/10.)-.84*bell((v-35.)/15.))
                pad = 1.37*(1.-d)*bell((v-140.)/14.)
                plate = .93*d*bell(u/10.)*bell((v-141.)/11.)
                form[active] += factor*(knuckle+pad+plate)
                if name=='Thumb':
                    continue
                # Taper the extensor tendons into the back of the hand.
                start = bones[keys[0]]
                along = (start[1]-p[:,1] if front else p[:,2]-start[2])*1000.
                line = start[0]+(bones[wrist][0]-start[0])*np.clip(-along/260.,0.,.69)
                relief = bell((p[:,0]-line)/.008)*bell((along+40.)/64.)
                outside = p[:,2]-start[2] if front else p[:,1]-start[1]
                form += 1.54*root*relief*ramp(-.005,.019,outside)
            take = total>1.e-5
            select = idx[take]
            inv = 1./total[take]
            chart[select,0] = np.clip(.5+x[take]*inv/320.,.001,.999)
            chart[select,1] = np.clip((220.+y[take]*inv)/416.,.001,.999)
            masks[select,0] = ramp(.035,.93,total[take])
            masks[select,1] = np.clip(dorsal[take]*inv,0.,1.)
            height[select] = form[take]*.001
    # Retain the underside of each support pad at the original height.
    return height*ramp(.003,.017,points[:,1])*(.77 if who=='juvenile' else 1.),masks
