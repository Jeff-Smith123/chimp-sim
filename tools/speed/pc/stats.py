"""Per-run statistics. stats.py <folder> <name>..."""
import csv,sys,os,numpy as np
csv.field_size_limit(32*1024*1024)
# Same windows as tools/river_profile.py; the limb route drops its first 100 frames.
WIN={'a':(120,800),'b':(100,1200),'c':(100,600)}
def load(path,keys=None):
    rows=list(csv.reader(open(path,newline='',encoding='utf-8-sig',errors='ignore'))); h=rows[0]; d=[]
    for r in rows[1:]:
        if len(r)<len(h)-1 or r[0]==h[0] or r[0].startswith('['): break
        d.append(r)
    return h,d
def col(h,d,k):
    if k not in h: return None
    i=h.index(k); return np.array([float(r[i] or 0) for r in d])
if __name__=='__main__':
    base=sys.argv[1]; print(f"{'run':10}{'frames':>7}{'mean':>8}{'fps':>7}{'median':>8}{'p95':>8}{'p99':>8}{'max':>8} | {'GPU':>7}{'game':>7}{'render':>7}  first/second half mean")
    for n in sys.argv[2:]:
        p=f'{base}/{n}.csv'
        if not os.path.exists(p): print(n,'no csv'); continue
        h,d=load(p); a,b=WIN[n[0]]; f=col(h,d,'FrameTime')[a:b]; m=len(f)//2
        g=[np.median(v[a:b]) if (v:=col(h,d,k)) is not None else float('nan') for k in('GPUTime','GameThreadTime','RenderThreadTime')]
        print(f"{n:10}{len(f):7}{f.mean():8.2f}{1000/f.mean():7.1f}{np.median(f):8.2f}{np.percentile(f,95):8.2f}{np.percentile(f,99):8.2f}{f.max():8.1f} | {g[0]:7.2f}{g[1]:7.2f}{g[2]:7.2f}  {f[:m].mean():.2f}/{f[m:].mean():.2f}")
