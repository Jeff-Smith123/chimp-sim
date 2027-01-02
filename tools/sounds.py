"""Make the game's sounds from free recordings.

    python tools/sounds.py                 download, cut and clean everything
    python tools/sounds.py Hoo Twig        only the sounds whose names start so
    python tools/sounds.py --credits       print the credits for CREDITS.md

Writes unreal/Intermediate/Sounds/*.wav, which `Build.ps1 Sounds` imports as
/Game/Primal/Sound, and PrimalCalls.inl, which says how loud a chimp is at every
moment of a call, so that its mouth can follow. The originals are kept in
build/SoundSources (or SOUND_SOURCES). Needs numpy, scipy and ffmpeg.

Only recordings that may be shared with the public are used: CC0 and CC BY.
"""
from pathlib import Path
import os, subprocess, sys, urllib.request
import numpy as np
from scipy import signal
from scipy.io import wavfile
from scipy.ndimage import minimum_filter1d

ROOT = Path(__file__).resolve().parents[1]
KEEP = Path(os.environ.get('SOUND_SOURCES', ROOT/'build/SoundSources'))
OUT = ROOT/'unreal/Intermediate/Sounds'
TABLE = ROOT/'unreal/Source/Primal/PrimalCalls.inl'
RATE = 44100
BED = 32000  # nothing above 16 kHz survives in these backgrounds
BEATS = 15   # mouth values per second of a call

CC0, BY3, BY4 = 'CC0', 'CC BY 3.0', 'CC BY 4.0'
PMC = 'https://pmc-oa-opendata.s3.amazonaws.com/'
NATURE = 'https://static.inaturalist.org/sounds/'
FREE = 'https://cdn.freesound.org/previews/'


def paper(pmc, file, who, title):
    return PMC+pmc+'.1/'+file, title, who, 'https://pmc.ncbi.nlm.nih.gov/articles/'+pmc+'/', BY4


def inat(file, observation, title, who='Tommy Andriollo', licence=BY4):
    return NATURE+file, title, who, f'https://www.inaturalist.org/observations/{observation}', licence


def free(sound, user, who, title, licence=CC0):
    return f'{FREE}{sound//1000}/{sound}_{user}-hq.mp3', title, who, f'https://freesound.org/people/{who}/sounds/{sound}/', licence


STONES = 'Chimpanzee accumulative stone throwing'
# name: address, title, author, page, licence
SOURCES = {
    # Wild chimpanzees, from the sound and film files of open papers.
    'hoots': paper('PMC5674848', '12983_2017_235_MOESM1_ESM.wav', 'Fedurek, Zuberbühler and Semple', 'Trade-offs in the production of animal vocal sequences'),
    'tai': paper('PMC6026532', 'peerj-06-5079-s006.mp4', 'Kalan and Boesch', 'Re-emergence of the leaf clip gesture during an alpha takeover'),
    'stone4': paper('PMC4770594', 'srep22219-s4.avi', 'Kühl and others', STONES),
    'stone5': paper('PMC4770594', 'srep22219-s5.avi', 'Kühl and others', STONES),
    'stone6': paper('PMC4770594', 'srep22219-s6.avi', 'Kühl and others', STONES),
    'stone8': paper('PMC4770594', 'srep22219-s8.avi', 'Kühl and others', STONES),
    'out1': paper('PMC7904213', 'pone.0246869.s001.zip#Playback/examplesstimuli/ChimpVocalizationExample1.wav', 'Brooks and others', 'Uniting against a common enemy'),
    'out2': paper('PMC7904213', 'pone.0246869.s001.zip#Playback/examplesstimuli/ChimpVocalizatoinExample2.wav', 'Brooks and others', 'Uniting against a common enemy'),
    'alarm4': paper('PMC3797826', 'pone.0076674.s004.wav', 'Schel and others', 'Chimpanzee alarm call production meets key criteria for intentionality'),
    'alarm5': paper('PMC3797826', 'pone.0076674.s005.wav', 'Schel and others', 'Chimpanzee alarm call production meets key criteria for intentionality'),
    'alarm6': paper('PMC3797826', 'pone.0076674.s006.wav', 'Schel and others', 'Chimpanzee alarm call production meets key criteria for intentionality'),
    'hoo4': paper('PMC5990785', 'rsos172066supp4.wav', 'Crockford, Gruber and Zuberbühler', 'Chimpanzee quiet hoo variants differ according to context'),
    'hoo5': paper('PMC5990785', 'rsos172066supp5.wav', 'Crockford, Gruber and Zuberbühler', 'Chimpanzee quiet hoo variants differ according to context'),
    'hoo6': paper('PMC5990785', 'rsos172066supp6.wav', 'Crockford, Gruber and Zuberbühler', 'Chimpanzee quiet hoo variants differ according to context'),
    'border': paper('PMC5097121', 'ncomms13361-s4.mov', 'Wittig and others', 'Social support reduces stress hormone levels in wild chimpanzees'),
    'rwanda': inat('1686746.m4a', 325001961, 'Chimpanzee, Rwanda', 'an iNaturalist user', CC0),
    # Birds of the Ugandan forest.
    'cuckoo': inat('609712.wav', 150405619, 'Red-chested Cuckoo, Uganda'),
    'longtail': inat('571335.wav', 143988714, 'Dusky Long-tailed Cuckoo, Uganda'),
    'kingfisher': inat('587064.wav', 147024246, 'Blue-breasted Kingfisher, Uganda'),
    'chocolate': inat('601552.wav', 149298976, 'Chocolate-backed Kingfisher, Uganda'),
    'tinkerbird': inat('566454.wav', 142733029, 'Yellow-throated Tinkerbird, Uganda'),
    'trogon': inat('586993.wav', 147024304, 'Narina Trogon, Uganda'),
    'flufftail': inat('563321.wav', 141971270, 'White-spotted Flufftail, Uganda'),
    'rufous': inat('566453.wav', 142733020, 'Rufous Flycatcher-Thrush, Uganda'),
    'hylia': inat('604032.mp3', 149621172, 'Green Hylia, Uganda'),
    'antthrush': inat('601830.wav', 149326230, 'White-tailed Ant-Thrush, Uganda'),
    'camaroptera': inat('609073.wav', 150319419, 'Olive-green Camaroptera, Uganda'),
    'honeyguide': inat('604092.wav', 149629154, 'Lesser Honeyguide, Uganda'),
    'partridge': inat('566452.wav', 142733018, "Nahan's Partridge, Uganda"),
    'alethe': inat('589650.wav', 147511970, 'Fire-crested Alethe, Uganda'),
    'bristlebill': inat('566447.wav', 142662434, 'Red-tailed Bristlebill, Uganda'),
    'klaas': inat('603538.wav', 149550349, "Klaas's Cuckoo, Uganda"),
    'hornbill': inat('1236258.m4a', 248722652, 'Black-and-white-casqued Hornbill, Uganda', 'Elliot Greiner'),
    'turaco': inat('1243387.m4a', 250258908, 'Turaco, Uganda', 'Elliot Greiner'),
    'dove': inat('538937.wav', 135877981, 'Tambourine Dove, Kenya', 'rdodhia'),
    # The forest itself.
    'kakamega': free(176105, 334810, 'LukeIRL', 'Kakamega Forest, Kenya', BY4),
    'cicadas': free(798327, 10746530, 'arablelands87', 'Tsitsikamma cicadas, South Africa', BY4),
    'leaves': free(575380, 5985747, 'Cinetony', 'Leaves rustle in the wind'),
    'rain': free(34073, 28216, 'Arctura', 'Rain on Forest Canopy', BY3),
    'dales': free(840078, 2205380, 'thaighaudio', 'Little Dale Beck'),
    'creek': free(637960, 612689, 'kyles', 'Water river stream creek close'),
    'under': free(530167, 4574070, 'Osiruswaltz', 'Underwater beneath waterfall'),
    # Leaves, wood and water.
    'shuffle': free(766067, 15688689, 'LizzBitzz', 'Leaves, medium shuffle'),
    'rustle': free(204030, 1653827, 'duckduckpony', 'Foliage Rustling 001', BY4),
    'bushrub': free(594774, 10912485, 'EminYILDIRIM', 'Bush Rubbing Movement'),
    'scuttle': free(874461, 4357738, 'FairhavenCollection', 'Scuttling in the Bushes'),
    'branches': free(733731, 8378872, 'Simonus18', 'Shaking tree branches 005'),
    'snaps': free(392009, 917043, 'burbujafilms', 'Snap small branches and sticks'),
    'twig': free(452570, 612689, 'kyles', 'Forest twig snap'),
    'break': free(452109, 612689, 'kyles', 'Branch break'),
    'bark': free(827322, 71257, 'qubodup', 'Dog climbing up a tree'),
    'wade': free(342932, 5800259, 'ryansitz', 'Wading in Shallow Water'),
    'swim': free(372518, 6941033, 'dawidwmika', 'Lake swimming'),
    'jump': free(585744, 9250976, 'Nox_Sound', 'Jump into water'),
    'stepout': free(637948, 612689, 'kyles', 'Body steps out of the water'),
}

# ---------------------------------------------------------------- reading

def fetch(key):
    url = SOURCES[key][0]
    url, _, member = url.partition('#')
    KEEP.mkdir(parents=True, exist_ok=True)
    path = KEEP/(key+Path(url).suffix if not member else url.rsplit('/', 1)[1])
    if not path.exists():
        part = path.with_suffix('.part')
        # The server of the previews gives out long files slowly. A request
        # that breaks off goes on where it stopped.
        for _ in range(4):
            have = part.stat().st_size if part.exists() else 0
            ask = urllib.request.Request(url, headers={'User-Agent': 'Mozilla/5.0', **({'Range': f'bytes={have}-'} if have else {})})
            try:
                with urllib.request.urlopen(ask, timeout=60) as r, open(part, 'ab' if have and r.status == 206 else 'wb') as f:
                    while block := r.read(1 << 16): f.write(block)
                part.replace(path)
                break
            except OSError as e:
                print(key, e)
        else: raise SystemExit(f'Could not download {url}')
    if member:
        import zipfile
        inner = KEEP/(key+'.wav')
        if not inner.exists(): inner.write_bytes(zipfile.ZipFile(path).read(member))
        return inner
    return path


def load(key, start=0., end=None, rate=RATE, stereo=False):
    cut = ['-ss', str(start)]+(['-t', str(end-start)] if end else [])
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', str(fetch(key)), *cut, '-vn', '-ac', '2' if stereo else '1', '-ar', str(rate), '-f', 'f32le', '-'],
                         capture_output=True, check=True).stdout
    x = np.frombuffer(raw, np.float32).astype(float)
    return x.reshape(-1, 2).T if stereo else x

# --------------------------------------------------------------- cleaning

def band(x, low, high, rate=RATE, order=4):
    high = min(high, .49*rate)
    return signal.sosfiltfilt(signal.butter(order, [low, high], 'band', fs=rate, output='sos'), x)


def clean(x, floor=-24, over=2.2, quiet=20, rate=RATE):
    """Takes the steady background out, so that only the animal stays."""
    F, T, Z = signal.stft(x, rate, nperseg=1024, noverlap=768)
    power = np.abs(Z)**2
    noise = np.percentile(power, quiet, axis=1, keepdims=True)
    noise = signal.convolve(noise, np.ones((5, 1))/5, mode='same')+1e-14
    keep = np.clip(1-over*noise/(power+1e-14), 0, 1)
    # Smooth in time and pitch. Single points that flicker sound like bells.
    keep = signal.convolve(keep, np.ones((3, 5))/15, mode='same')
    keep = np.maximum(keep, 10**(floor/20))
    y = signal.istft(Z*keep, rate, nperseg=1024, noverlap=768)[1]
    return y[:len(x)] if len(y) >= len(x) else np.pad(y, (0, len(x)-len(y)))


def fade(x, head=.008, tail=.06, rate=RATE):
    a, b = min(len(x)//2, int(head*rate)), min(len(x)//2, int(tail*rate))
    x = x.copy()
    x[:a] *= np.sin(np.linspace(0, np.pi/2, a))**2
    x[len(x)-b:] *= np.cos(np.linspace(0, np.pi/2, b))**2
    return x


def loudness(x, rate=RATE):
    """Level in dB of the loudest 0.3 s, for an ear that hears bass poorly."""
    mono = x if x.ndim == 1 else x.mean(0)
    heard = signal.sosfilt(signal.butter(2, 300, 'high', fs=rate, output='sos'), mono)**2
    n = min(len(heard), int(.3*rate))
    sums = np.cumsum(np.concatenate([[0], heard]))
    return 10*np.log10((sums[n:]-sums[:-n]).max()/n+1e-12)


def level(x, target, rate=RATE, top=-1.):
    x = x*10**((target-loudness(x, rate))/20)
    peak = np.abs(x).max()
    limit = 10**(top/20)
    # Round off a few high peaks rather than turn everything down.
    if peak > limit: x = np.where(np.abs(x) > .6*limit, np.sign(x)*(.6+.4*np.tanh((np.abs(x)/limit-.6)/.4))*limit, x)
    return x


def loop(x, rate, seam=3.):
    """Joins the end to the start without a click or a dip."""
    n = int(seam*rate)
    t = np.linspace(0, np.pi/2, n)
    y = x[..., :x.shape[-1]-n].copy()
    y[..., :n] = x[..., :n]*np.sin(t)+x[..., -n:]*np.cos(t)
    return y


def soften(x, rate, ratio=8):
    """Holds single loud cracks in a background down."""
    mono = np.abs(x).max(0) if x.ndim == 2 else np.abs(x)
    short = np.sqrt(signal.fftconvolve(mono**2, np.ones(int(.02*rate))/int(.02*rate), mode='same').clip(1e-12))
    usual = np.percentile(short, 75)
    gain = np.minimum(1, (ratio*.25*usual/short)**.75)
    gain = signal.fftconvolve(gain, np.hanning(int(.03*rate))/np.hanning(int(.03*rate)).sum(), mode='same')
    return x*gain


def events(x, count, length, rate=RATE, apart=None, lead=.012):
    """The clearest separate bursts of a recording, each as its own sound."""
    n = int(.01*rate)
    env = np.sqrt(signal.fftconvolve(x**2, np.ones(n)/n, mode='same').clip(0))
    rise = env-minimum_filter1d(env, int(.08*rate))
    peaks = signal.find_peaks(rise, distance=int((apart or length)*rate), height=np.percentile(rise, 90))[0]
    peaks = [p for p in peaks if p > lead*rate*4 and p+length*rate < len(x)]
    # Neither the loudest nor the faintest.
    order = sorted(peaks, key=lambda p: -rise[p])
    skip = max(0, min(len(order)-count, len(order)//10))
    cuts = []
    for p in sorted(order[skip:skip+count]):
        start = p
        while start > p-int(.06*rate) and env[start] > .12*env[p]: start -= 1
        start = max(0, start-int(lead*rate))
        cuts.append(x[start:start+int(length*rate)])
    return cuts


def distant(x, seed, high=1900, length=2.2):
    """A call from far away: no treble, and the forest rings after it."""
    rng = np.random.default_rng(seed)
    n = int(length*RATE)
    t = np.arange(n)/RATE
    ring = rng.standard_normal(n)*np.exp(-t*6.9/length)*np.minimum(1, t/.03)
    ring = band(ring, 200, 1400)
    ring /= np.sqrt((ring**2).sum())
    x = band(np.concatenate([x, np.zeros(n)]), 180, high, order=2)
    wet = signal.fftconvolve(x, ring)[:len(x)]
    return .55*x+.75*wet


def thud(length, pitch, seed):
    """The weight of a body on soft soil, which no recording here has."""
    t = np.arange(int(length*RATE))/RATE
    wave = np.sin(2*np.pi*(pitch*t+pitch*.05*(1-np.exp(-t/.03))))*np.exp(-t/.045)
    soil = band(np.random.default_rng(seed).standard_normal(len(t)), 60, 420, order=2)*np.exp(-t/.05)
    return wave+.5*soil/np.abs(soil).max()

# ------------------------------------------------------------- the sounds

def call(key, start, end, low=140, high=9000, floor=-26, over=2.4, tail=.15):
    return fade(clean(band(load(key, start, end), low, high), floor, over), .02, tail)


# A chimp close by, each a whole pant-hoot: quiet hoos that build up to screams.
HOOTS = {
    'Hoot1': ('hoots', 0, 12.45, 150, 9000), 'Hoot2': ('out2', .15, 9.35, 150, 9000), 'Hoot3': ('out1', 2.85, 8.15, 150, 9000),
    'Hoot4': ('tai', 12.8, 26.8, 150, 3400), 'Hoot5': ('stone6', 50.1, 59.4, 170, 9000), 'Hoot6': ('stone5', 13.6, 22.4, 170, 6000),
}
FAR = {'Far1': ('hoots', 1.5, 12.45), 'Far2': ('tai', 14.5, 26.8), 'Far3': ('stone4', 46.6, 56.8), 'Far4': ('stone6', 50.1, 59.4),
       'Far5': ('stone8', 17.6, 26.8), 'Far6': ('rwanda', 9.6, 18.4)}
SCREAMS = {'Scream1': ('stone8', 20.25, 21.75), 'Scream2': ('stone8', 25.1, 26.5), 'Scream3': ('rwanda', 13.3, 15.9), 'Scream4': ('border', 92., 96.6)}
BARKS = {'Bark1': ('alarm6', .38, .74), 'Bark2': ('alarm5', .28, .95), 'Bark3': ('alarm4', .36, .8), 'Bark4': ('rwanda', 12.1, 12.7)}
SOFT = {'Hoo1': ('hoo6', .75, 1.05), 'Hoo2': ('hoo4', .12, .8), 'Hoo3': ('hoo4', 2.2, 2.75), 'Hoo4': ('hoo4', 4.65, 5.35), 'Hoo5': ('hoo4', 7.4, 8.15),
        'Hoo6': ('hoo5', .05, .42), 'Hoo7': ('hoo5', .5, .9), 'Hoo8': ('hoo5', 1., 1.37), 'Hoo9': ('hoo6', 0, .3), 'Hoo10': ('hoo6', 1.8, 2.15)}
BIRDS = {
    'Cuckoo1': ('cuckoo', .3, 1.9, 1200, 2700), 'Cuckoo2': ('cuckoo', 4.4, 6., 1200, 2700),
    'Longtail': ('longtail', 7.8, 8.95, 1700, 3100), 'Kingfisher1': ('kingfisher', 2., 3.1, 2100, 3300), 'Kingfisher2': ('kingfisher', 4.3, 5.5, 2100, 3300),
    'Chocolate': ('chocolate', .35, 5.6, 1350, 1950), 'Tinkerbird': ('tinkerbird', .6, 8.1, 1250, 1800), 'Trogon': ('trogon', 3.4, 11.4, 400, 850),
    'Flufftail': ('flufftail', 8.9, 11.5, 850, 1350), 'Rufous': ('rufous', .05, 3.6, 1700, 3100), 'Hylia': ('hylia', 1.15, 3.6, 1900, 8000),
    'Antthrush': ('antthrush', 6.45, 7.5, 2000, 4200), 'Camaroptera': ('camaroptera', 1.1, 5.75, 2000, 6600), 'Honeyguide': ('honeyguide', 8.45, 13.6, 1800, 5400),
    'Partridge': ('partridge', .65, 7.7, 1050, 1700), 'Alethe1': ('alethe', 6.25, 8.75, 1300, 4300), 'Alethe2': ('alethe', 10.95, 13.3, 1300, 4300),
    'Bristlebill': ('bristlebill', 10.4, 13.2, 1200, 2200), 'Klaas': ('klaas', .35, 2.3, 2150, 2900), 'Hornbill': ('hornbill', .3, 8.4, 850, 4800),
    'Turaco': ('turaco', .58, 2.75, 350, 4200), 'Dove': ('dove', .2, 6.4, 330, 620),
}


def beds():
    day = loop(soften(load('kakamega', .5, 74.5, BED, True), BED), BED)
    yield 'Day', signal.sosfiltfilt(signal.butter(2, 220, 'high', fs=BED, output='sos'), day), -25
    insects = loop(load('cicadas', 56, 122, BED, True), BED, 4.)
    yield 'Insects', signal.sosfiltfilt(signal.butter(3, 1500, 'high', fs=BED, output='sos'), insects), -27
    wind = loop(soften(load('leaves', 3, 63, BED, True), BED), BED, 4.)
    yield 'Wind', signal.sosfiltfilt(signal.butter(2, 180, 'high', fs=BED, output='sos'), wind), -27
    yield 'Rain', loop(load('rain', 0, 14.4, BED, True), BED, 2.), -24
    yield 'River1', loop(band(load('dales', 20, 66, BED), 90, 14000, BED, 2), BED, 3.), -24
    yield 'River2', loop(band(load('creek', 4, 46, BED), 110, 14000, BED, 2), BED, 3.), -24
    yield 'Under', loop(load('under', 0, 16, BED), BED, 2.), -24


def several(name, cuts, target, spread=3., head=.004, tail=.12):
    """A row of alike sounds, close to one loudness but not quite."""
    loud = [loudness(c) for c in cuts]
    middle = np.median(loud)
    for i, (c, own) in enumerate(zip(cuts, loud)):
        yield f'{name}{i+1}', fade(c, head, tail), target+float(np.clip(own-middle, -spread, spread))


def foley():
    # A bare foot presses leaves down. It has no heel, so nothing clicks.
    litter = band(load('shuffle', 2, 60), 200, 6500, order=2)
    t = np.arange(int(.34*RATE))/RATE
    press = np.minimum(1, t/.035)*np.exp(-np.maximum(0, t-.05)/.075)
    rng = np.random.default_rng(4)
    steps = []
    for i in range(10):
        # Several handfuls at once are denser and softer than one.
        c = sum(litter[k:k+len(t)] for k in rng.integers(0, len(litter)-len(t), 7))
        steps.append(level(c*press, -24, top=-6)+.13*thud(.34, 74+5*(i % 4), i))
    yield from several('Step', steps, -24, spread=2., head=.01)
    rustle = band(load('rustle'), 300, 13000)
    yield from several('Brush', events(rustle, 5, 1.1, apart=1.6)+[load('bushrub', a, b) for a, b in ((.1, 1.6), (3.9, 5.5), (12.6, 13.9))], -25, tail=.35, head=.05)
    yield from several('Shake', [load('scuttle', a, b) for a, b in ((4., 5.), (5.55, 6.9), (7.6, 8.9))]+
                       [load('branches', a, b) for a, b in ((.3, 1.9), (3.25, 4.1), (5., 6.5), (6.55, 7.7), (9.8, 10.9))], -19, tail=.3)
    yield from several('Twig', events(band(load('snaps'), 250, 14000), 7, .3, apart=.8)+[load('twig', 0, .4)], -24)
    yield from several('Snap', [load('break', .42, .95), load('break', 1.38, 1.8), band(load('snaps', 38.6, 39.5), 150, 14000)], -18)
    yield from several('Grab', [band(c, 90, 5200, order=2) for c in events(clean(load('bark', .7, 5.7), -24, 2.), 7, .28, apart=.3)], -23)
    yield from several('Land', [np.pad(.9*thud(.35, p, i), (0, int(.25*RATE)))[:int(.55*RATE)]+1.6*level(s[:int(.55*RATE)], -20)
                                for i, (p, s) in enumerate(zip((58, 64, 52, 61), events(rustle, 4, .6, apart=1.2)))], -19, tail=.2)
    yield from several('Wade', events(band(load('wade', 0, 26), 120, 12000), 8, .75, apart=.8), -21, tail=.3, head=.02)
    yield from several('Stroke', [band(load('swim', a, a+1.15), 120, 10000) for a in (8.6, 10.9, 18.2, 28.4, 33.2, 36.3)], -23, tail=.45, head=.08)
    yield from several('Splash', [load('jump', a, b) for a, b in ((.0, 3.6), (5.15, 8.4), (9.6, 12.9))], -14, tail=.8)
    yield 'Drips', fade(load('stepout', .4, 4.6), .05, .6), -20


def everything(wanted):
    want = lambda name: not wanted or any(name.startswith(w) for w in wanted)
    if any(want(n) for n in ('Day', 'Insects', 'Wind', 'Rain', 'River1', 'River2', 'Under')):
        for name, x, target in beds(): yield name, x, target, BED
    for name, (key, a, b, low, high) in HOOTS.items():
        if want(name): yield name, call(key, a, b, low, high, tail=.4), -13, RATE
    for i, (name, (key, a, b)) in enumerate(FAR.items()):
        if want(name): yield name, fade(distant(call(key, a, b, 170, 4000, -36, 3.5, .4), i), .05, .5), -16, RATE
    for name, (key, a, b) in SCREAMS.items():
        if want(name): yield name, call(key, a, b, 500, 11000), -12, RATE
    for name, (key, a, b) in BARKS.items():
        if want(name): yield name, call(key, a, b, 130, 9000, over=1.5), -13, RATE
    for name, (key, a, b) in SOFT.items():
        if want(name): yield name, call(key, a, b, 130, 2400, over=1.5), -22, RATE
    for name, (key, a, b, low, high) in BIRDS.items():
        if want(name): yield name, fade(clean(band(load(key, a, b), low, high, order=5), -40, 3.5, 25), .03, .12), -18, RATE
    if any(want(n) for n in ('Step', 'Brush', 'Shake', 'Twig', 'Snap', 'Grab', 'Land', 'Wade', 'Stroke', 'Splash', 'Drips')):
        for name, x, target in foley(): yield name, x, target, RATE


def credits():
    seen = set()
    for url, title, who, page, licence in SOURCES.values():
        if page in seen: continue
        seen.add(page)
        print(f'- [{title}]({page}) by {who}, {licence}')


def main():
    wanted = sys.argv[1:]
    if wanted == ['--credits']: return credits()
    OUT.mkdir(parents=True, exist_ok=True)
    mouths, total = {}, 0
    for name, x, target, rate in everything(wanted):
        y = level(x, target, rate)
        assert np.isfinite(y).all() and np.abs(y).max() <= 1, name
        pcm = np.round(y*32767).astype(np.int16)
        wavfile.write(OUT/f'{name}.wav', rate, pcm.T if pcm.ndim == 2 else pcm)
        total += pcm.nbytes
        if name.rstrip('0123456789') in ('Hoot', 'Scream', 'Bark', 'Hoo'):
            step = RATE//BEATS
            loud = [np.sqrt((y[i:i+step]**2).mean()) for i in range(0, len(y), step)]
            top = np.percentile(loud, 92)
            mouths[name] = [int(round(99*min(1, (v/top)**.6))) if v > .06*top else 0 for v in loud]
        print(f'{name:12} {y.shape[-1]/rate:6.1f} s  {loudness(y, rate):6.1f} dB  peak {20*np.log10(np.abs(y).max()):5.1f}')
    print(f'{total/1e6:.1f} MB')
    if not wanted:
        rows = ',\n'.join('    {TEXT("%s"),{%s}}' % (n, ','.join(map(str, v))) for n, v in mouths.items())
        TABLE.write_text('// Made by tools/sounds.py. How far the mouth is open in each call, 0 to 99,\n'
                         f'// {BEATS} times a second.\nconstexpr double MouthBeats={BEATS};\n'
                         'struct FMouth { const TCHAR* Name; TArray<uint8> Open; };\n'
                         'const TArray<FMouth>& Mouths()\n{\n    static const TArray<FMouth> All={\n'+rows+'\n    };\n    return All;\n}\n')


if __name__ == '__main__': main()
