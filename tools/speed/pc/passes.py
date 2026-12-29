"""Mean per GPU pass and the counters of an engine CSV. passes.py <csv> <first> <last>"""
import csv,sys,re,numpy as np
csv.field_size_limit(2**31-1)
rows=list(csv.reader(open(sys.argv[1],encoding='utf-8-sig',errors='ignore'))); h=rows[0]; d=[r for r in rows[1:] if len(r)>=len(h)-1 and r[0]!=h[0] and not r[0].startswith('[')]
a,b=int(sys.argv[2]),min(int(sys.argv[3]),len(d)); print(f'{sys.argv[1]}: {len(d)} frames captured, using {a} to {b}')
def col(i):
    o=[]
    for r in d[a:b]:
        try: o.append(float(r[i]))
        except (ValueError,IndexError): pass
    return np.array(o) if o else None
V={n:col(i) for i,n in enumerate(h) if n and n!='EVENTS'}; V={k:v for k,v in V.items() if v is not None}
for k in('FrameTime','GPUTime','GameThreadTime','RenderThreadTime','RHIThreadTime'):
    if k in V: print(f'  {k}: mean {V[k].mean():.2f} median {np.median(V[k]):.2f} p95 {np.percentile(V[k],95):.2f}')
g=sorted(((v.mean(),k) for k,v in V.items() if k.startswith('GPU')),reverse=True)
print('GPU passes over 0.1 ms (mean):'); [print(f'  {m:6.2f}  {k}') for m,k in g if m>.1 and k!='GPUTime']
print('Counters (mean, max):')
for k,v in sorted(V.items()):
    if re.search(r'^(VSM|DrawCall|RHI/|RayTracing|Nanite|GPUMem)|Virtual|Nanite|Ray ?tracing|instances|primitives|draw',k,re.I) and v.max()!=0: print(f'  {v.mean():14.2f} {v.max():14.2f}  {k}')
