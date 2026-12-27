"""Generate landmark-aligned relief, pigmentation, nail and iris textures.

The original body and oral atlases stay intact. All additional surface
information uses the anatomy charts from chimp_sculpt, in millimetres.
Only NumPy is required, including when running inside Blender.
"""
import numpy as np

from chimp_groom import png, ramp, unit
from chimp_sculpt import bell
from chimp_digits import CENTRES, JOINTS


def bytes_rgb(data):
    return np.rint(np.clip(data,0.,1.)*255).astype(np.uint8)


def field(rng, n, dx, dy):
    # Separable cubic interpolation of a seeded, non-repeating value field.
    def indices(width):
        u = np.arange(n,dtype=np.float32)*width/n
        i = u.astype(np.int32)
        return i, ramp(0.,1.,u-i.astype(np.float32))
    a,b = indices(320./dx)
    c,d = indices(416./dy)
    lattice = rng.standard_normal((c[-1]+2,a[-1]+2),dtype=np.float32)
    rows = lattice[:,a]*(1.-b)+lattice[:,a+1]*b
    return (rows[c]*(1.-d[:,None])+rows[c+1]*d[:,None])*1.25


def face(out, who, seed):
    rng = np.random.default_rng(seed)
    n = 2048
    line = (np.arange(n,dtype=np.float32)+.5)/n
    s = (line[None,:]-.5)*320
    h = 144.-line[:,None]*416
    adult = dict(male=1.,female=.87,juvenile=.41)[who]
    broad = field(rng,n,14.,13.)
    mottling = field(rng,n,5.5,5.1)
    islands = field(rng,n,2.,2.5)
    pores = field(rng,n,.54,.63)
    fine = rng.standard_normal((n,n),dtype=np.float32)
    x = abs(s)+.55*mottling+.19*islands
    y = h+.85*broad+.38*mottling+.14*islands+.039*pores
    # Broken lid folds, with the deepest folds following the orbital rim.
    lid = (x-47.)/27.
    lid_curve = np.clip(lid,-1.55,1.85)
    relief = np.zeros_like(broad)
    recess = np.zeros_like(broad)
    def crease(distance, width, weight, depth):
        profile = distance/width
        cut = bell(profile)
        height = depth*weight*(.28*bell((profile-.94)*.69)-cut)
        relief[:] += height
        recess[:] += cut*weight*(.20+.34*depth)
    for i in range(5):
        arc = -19.-7.75*i+(9.-.6*i)*lid_curve**2+2.1*lid_curve
        taper = bell((lid-.105*i)/(.90+.092*i))*ramp(99.,82.,x)
        crease(y-arc-1.31*np.sin(x*.12+i*1.31),1.55+.14*i,taper*adult,.55-i*.076)
    for i in range(4):
        path = -.9-i*5.8+(x-69.)*(.38-i*.19)
        crease(y-path,1.05,bell((x-79.-1.8*i)/14.)*adult,.26)
    crease(y-15.9+lid_curve**2*8.,1.25,bell(lid/.93),.37)
    # Lines above the brow and compressed folds across the nasal bridge.
    for i in range(3):
        crease(y-57.-10.*i+.0025*x*x-1.8*np.sin(.087*x+i*.4),1.35,
               bell(x/(63.-8.*i))*adult,.42-.06*i)
    for i in range(4):
        crease(y+19.+6.1*i-.012*x*x,1.45,bell(x/20.)*adult,.42-.055*i)
    crease(x-42.+.26*(y+72.),1.7,bell((y+71.)/15.),.64)
    crease(x-52.+.29*(y+109.),1.6,bell((y+107.)/33.)*adult,.39)
    # A cross-hatched surface on the projecting muzzle. Break long lines
    # with cracks, interrupted pores, and a narrower vertical grain on lips.
    muzzle = ramp(82.,44.,x)*ramp(-58.,-109.,y)*ramp(-185.,-139.,y)
    corners = bell((x-52.)/18.)*bell((y+132.)/35.)
    for i in range(5):
        crease(x-41.+.51*(y+110.)+7.*i,1.1,corners*.83*adult,.29)
        crease(x-64.-.36*(y+110.)+8.*i,1.3,corners*.61*adult,.26)
    seam = h+166.-.0026*x*x+.23*islands+.28*mottling
    lips = bell(seam/9.)*ramp(67.,46.,x)
    crease(seam,1.56,ramp(68.,52.,x),.54)
    relief += field(rng,n,.94,4.7)*(.031*muzzle+.043*lips)
    relief += .029*islands+.019*pores+.0075*fine
    # Dark freckles, depigmented islands and individual whisker follicles.
    # Stamp in physical space so small features have consistent proportions.
    marks = np.zeros_like(relief)
    for i in range(1470):
        px = rng.uniform(-70.,70.)
        py = rng.uniform(-174.,-82.)
        big = i<120
        size = rng.uniform(1.35,4.) if big else rng.uniform(.28,.95)
        col = int((.5+px/320)*n)
        row = int((144.-py)*n/416.)
        radius = int(2.5*size*n/320)+2
        r, c = slice(row-radius,row+radius+1), slice(col-radius,col+radius+1)
        dx = (s[:,c]-px)/size
        dy = (h[r]-py)/size
        d = dx*dx+dy*dy*rng.uniform(.57,1.5)
        spot = np.exp(-np.maximum(0.,d+.20*pores[r,c]))
        if big:
            marks[r,c] -= spot*rng.uniform(.12,.65)
        else:
            marks[r,c] -= .18*spot
            relief[r,c] -= .086*(spot-.24*np.exp(-d*.33))
    # Store reflectance in a linear mask. Albedo colour and roughness
    # remain separate, so a light travelling over a crease reads its shape.
    mottled = .028*broad+.032*mottling+.026*islands
    pigment = .444+.025*mottling+.017*islands+.016*pores+.012*fine
    pigment += muzzle*(.103+adult*(mottled+.52*marks))+.021*broad
    pigment *= 1.-np.minimum(.65,recess)
    warm = .089+muzzle*(.68+.39*mottled+.25*marks)+.86*lips+.025*islands
    nose = bell((y+69.)/22.)*bell(x/34.)
    eye = bell((x-47.)/29.)*bell(y/19.)
    pigment *= 1.-.19*nose-.27*eye
    rough = .61-.22*lips-.21*nose-.16*eye+.052*mottling+.047*pores+.07*recess
    pigment += (1.-adult)*(.34+.025*mottling)
    warm += (1.-adult)*.53
    color = bytes_rgb(np.stack((pigment,warm,rough),axis=-1))
    png(out/(who+'_pigment.png'),color)
    # Geometric relief uses the actual aspect of the chart, with positive
    # V running down the face. The material rotates this into the body basis.
    v,u = np.gradient(relief,416./n,320./n)
    normals = unit(np.stack((-u,-v,np.ones_like(u)),axis=-1))
    png(out/(who+'_relief.png'),bytes_rgb(normals*.5+.5))


def digits(out):
    """Pigment and relief for the pads, flexion lines and dark keratin.

    One strip per digit from thumb to little finger. The dorsal mask in
    the export prevents the nail bed from wrapping onto the gripping pad.
    """
    rng = np.random.default_rng(81575)
    n = 2048
    line = (np.arange(n,dtype=np.float32)+.5)/n
    x = (line[None,:]-.5)*320.
    y = line[:,None]*416.-220.
    broad = field(rng,n,13.,11.)
    mottling = field(rng,n,4.1,3.4)
    grain = field(rng,n,1.27,1.18)
    pores = field(rng,n,.59,.72)
    lateral = field(rng,n,.72,5.4)
    scratch = field(rng,n,3.,.62)
    height = .046*grain+.017*pores+.024*scratch+.043*mottling
    light = .468+.043*broad+.035*mottling+.024*grain+.016*pores
    rough = .611+.027*mottling+.044*grain+.039*pores
    keratin = np.zeros_like(light)
    for i,center in enumerate(CENTRES):
        s = slice(max(0,int((center+130.)*n/320)),min(n,int((center+190.)*n/320)))
        u = x[:,s]-center
        fine = grain[:,s]
        v = y+.48*mottling[:,s]+.26*fine+.087*pores[:,s]
        def score(delta, width, weight, depth):
            z = delta/width
            ridge = bell((z-1.37)/1.2)
            cleft = bell(z)
            height[:,s] += depth*(.31*ridge-cleft)*weight
            light[:,s] += (.025*ridge-.135*cleft)*weight
            rough[:,s] += .057*cleft*weight
        # Wrinkles collect on both sides of the joint. Break up the
        # compression creases with oblique, branching lines of tension.
        for joint in JOINTS[:3]:
            bend = rng.uniform(-.007,.007)*u*u
            for k in range(-2,3):
                drift = rng.uniform(-.21,.21)*u
                wave = 1.23*np.sin(u*.13+rng.uniform(-3.,3.))
                offset = k*rng.uniform(4.2,6.1)+rng.uniform(-1.56,1.56)
                taper = bell((u+rng.uniform(-7.,7.))/rng.uniform(12.,24.))
                strength = taper*(1.-.18*abs(k))
                score(v-joint-bend-wave-drift-offset,rng.uniform(.63,1.21),
                      strength,rng.uniform(.38,.79))
            for k in range(8):
                a = rng.choice([-1.,1.])*rng.uniform(.34,.91)
                path = v-joint-a*u-rng.uniform(-16.,16.)
                taper = bell((u-rng.uniform(-15.,15.))/10.)
                score(path,rng.uniform(.36,.84),.65*taper,.27)
            light[:,s] += .046*bell((v-joint)/15.)*bell(u/21.)
        for k in range(18):
            along = rng.uniform(-191.,-9.)
            angle = rng.uniform(-1.3,1.3)
            taper = bell((u-rng.uniform(-13.,13.))/rng.uniform(8.,21.))
            score(v-along-u*angle-.008*u*u,.72,.64*taper,.34)
        # Raised, subtly striated nail with a curved cuticle and short,
        # worn free edge. The nail colour stays dark even in direct sun.
        w = rng.uniform(9.2,10.55)
        a = (u+.093*fine+.25*mottling[:,s])/w
        b = (y-141.+1.62*a*a+.13*fine)/rng.uniform(10.,11.2)
        edge = (abs(a)**3.1+abs(b)**3.1)**(1./3.1)
        plate = ramp(1.05,.94,edge)
        rim = bell((edge-1.104)/.094)
        worn = ramp(.63,.92,b+.051*fine)
        nail = .382+.019*lateral[:,s]+.033*fine+.112*worn+.047*bell((b+.74)/.21)
        light[:,s] += (nail-light[:,s])*plate-.133*rim
        rough[:,s] += (.356+.033*fine+.129*worn-rough[:,s])*plate
        height[:,s] += plate*(.46+.019*lateral[:,s]-.13*a*a-height[:,s])-.29*rim
        keratin[:,s] = plate
    png(out/'digits.png',bytes_rgb(np.stack((light,keratin,rough),-1)))
    v,u = np.gradient(height,416./n,320./n)
    relief = unit(np.stack((-u,-v,np.ones_like(u)),axis=-1))
    png(out/'digits_relief.png',bytes_rgb(.5+.5*relief))


def iris(out):
    rng = np.random.default_rng(1901)
    n = 512
    x = ((np.arange(n)+.5)/n-.5)[None,:]*3.71
    y = x.T
    r = np.hypot(x,y)
    angle = np.arctan2(y,x)+.042*np.sin(12.*r+np.arctan2(y,x)*7.)
    fibres = np.zeros((n,n))
    for size, amplitude in ((55,.18),(183,.27),(393,.18),(751,.079)):
        strands = rng.normal(size=size)
        phase = angle*size/(2*np.pi)
        idx = np.floor(phase).astype(int)
        t = ramp(0.,1.,phase-idx)
        fibres += amplitude*(strands[idx%size]*(1.-t)+strands[(idx+1)%size]*t)
    pupil = .435
    collarette = .575+.024*np.sin(angle*13)+fibres*.026
    ring = bell((r-collarette)/.048)
    amber = (.61+.22*ring+.63*fibres+.065*rng.standard_normal(r.shape))
    amber *= ramp(pupil-.01,pupil+.025,r)*ramp(1.,.835,r)
    amber *= .66+.42*bell((r-.72)/.24)
    # R is the radial fibre structure, G the limbus and B the pupil.
    png(out/'iris.png',bytes_rgb(np.stack(
        (amber,ramp(1.14,.89,r),ramp(pupil+.02,pupil-.02,r)),axis=-1)))


if __name__ == '__main__':
    from pathlib import Path
    folder = Path(__file__).resolve().parents[1]/'unreal/Intermediate/Western'
    folder.mkdir(parents=True,exist_ok=True)
    iris(folder)
    digits(folder)
    for variant, seed in [('male',3524),('female',83),('juvenile',762)]:
        face(folder,variant,seed)
        print('Face atlas complete', variant, flush=True)
