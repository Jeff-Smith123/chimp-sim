"""List name, default and help of the console variables that match the brief."""
import re,os,sys,fnmatch,collections
E=r'G:\Epic Gaming\Epic Games\Games\UE_5.9\Engine'
PAT=['r.Shadow.Virtual.*WPO*','r.Shadow.Virtual.*Invalidat*','r.Shadow.Virtual.*Cache*','r.Shadow.Virtual.NonNanite*','r.Shadow.Virtual.*Culling*',
'r.RayTracing.Culling*','r.RayTracing.*Instances*','r.RayTracing.Nanite*','r.Lumen.*AsyncCompute','r.Lumen.ScreenProbeGather.DownsampleFactor','r.Lumen.ScreenProbeGather.*Integration*',
'r.Nanite.MaxPixelsPerEdge','r.Nanite.ProgrammableRaster*','r.Nanite.Foliage*','r.Nanite.Voxel*','foliage.*','r.InstanceCulling.*','r.VolumetricFog.*']
EXTRA=['r.Lumen.ScreenProbeGather.IntegrateDownsampleFactor','r.RayTracing.Geometry.*WPO*','r.RayTracing.Geometry.Nanite*','r.Nanite.VSMInvalidateOnLODDelta','r.Nanite.Streaming.AsyncCompute','r.Nanite.Streaming.StreamingPoolSize','r.Shadow.Virtual.Nanite*','r.Shadow.Virtual.Clipmap.*','r.Shadow.Virtual.MaxPhysicalPages','r.Shadow.Virtual.ResolutionLodBias*']
BRIEF=list(PAT); PAT=PAT+EXTRA
STR=r'(?:TEXT\s*\(\s*(?:"(?:[^"\\]|\\.)*"\s*)+\)|"(?:[^"\\]|\\.)*")'
HEAD=re.compile(r'(FAutoConsoleVariableRef|FAutoConsoleVariableDeprecated|TAutoConsoleVariable\s*<\s*[\w:]+\s*>|FAutoConsoleCommand\w*|RegisterConsoleVariable(?:Ref)?)\s*(\w*)\s*[\(\{]\s*(?:TEXT\s*\(\s*)?"([^"]+)"\s*\)?\s*,',re.S)
def args(s,i):
    out=[];cur='';d=0;q=False
    while i<len(s):
        c=s[i]
        if q:
            cur+=c
            if c=='\\': cur+=s[i+1]; i+=1
            elif c=='"': q=False
        elif c=='"': q=True; cur+=c
        elif s.startswith('//',i):
            i=s.find('\n',i); continue
        elif c in '({[<' and not (c=='<' and s[i-1]==' '): d+=1; cur+=c
        elif c in ')}]' or (c=='>' and s[i-1]!='-' and d>0 and s[i-1]!=' '):
            if d==0: break
            d-=1; cur+=c
        elif c==',' and d==0: out.append(cur.strip()); cur=''
        else: cur+=c
        i+=1
    out.append(cur.strip()); return out
def text(a):
    t=''.join(re.findall(r'"((?:[^"\\]|\\.)*)"',a)); return t.replace('\\n','\n').replace('\\"','"').replace('\\t',' ').replace('\\r','')
found={}
for base in ('Source\\Runtime','Plugins\\Experimental','Plugins\\Runtime','Source\\Developer'):
    for dp,_,fs in os.walk(os.path.join(E,base)):
        for f in fs:
            if not f.endswith(('.cpp','.h','.inl')): continue
            p=os.path.join(dp,f)
            try: s=open(p,encoding='utf-8',errors='ignore').read()
            except OSError: continue
            if 'r.' not in s and 'foliage.' not in s: continue
            if 'onsoleVariable' not in s: continue
            for m in HEAD.finditer(s):
                n=m.group(3)
                if not any(fnmatch.fnmatchcase(n,q) for q in PAT): continue
                a=args(s,m.end()); kind=m.group(1)
                if 'Command' in kind or 'Deprecated' in kind: continue
                dflt=a[0]
                if 'Ref' in kind or re.fullmatch(r'[A-Za-z_][\w:.]*',dflt) and dflt not in('true','false'):
                    v=dflt.split('::')[-1].split('.')[-1]
                    k=re.search(r'(?:int32|float|bool|FString|uint32|int|double|auto|[\w:<>]+)\s+(?:[\w:]+::)?'+re.escape(v)+r'\s*(?:=\s*([^;]+)|\{([^}]*)\}|\(([^)]*)\))\s*;',s)
                    dflt=next((x for x in k.groups() if x is not None),'?').strip() if k else f'(set in code: {dflt})'
                h=text(' '.join(a[1:4])) if len(a)>1 else ''
                if n not in found or len(h)>len(found[n][1]): found[n]=(dflt,h,os.path.relpath(p,E))
print(len(found),file=sys.stderr)
ini=open(E+r'\Config\BaseScalability.ini',encoding='utf-8-sig',errors='ignore').read()
o=['UE 5.9 console variables: name, default in the code, help text.','Scalability groups, device profiles and the project config can override a default.','']
for q in PAT:
    if q==EXTRA[0]: o+=['','','######## Not asked for, but closely related']
    names=sorted(n for n in found if fnmatch.fnmatchcase(n,q)); o+=['','='*8+f' {q}  ({len(names)})']
    for n in names:
        d,h,p=found[n]; o+=['',f'{n} = {d}',*('    '+l for l in h.strip().splitlines() if l.strip())]
o+=['','','######## BaseScalability.ini blocks']
for g in('ShadowQuality@2','GlobalIlluminationQuality@2','FoliageQuality@3','EffectsQuality@3'):
    m=re.search(r'^\['+re.escape(g)+r'\][^\n]*\n(.*?)(?=^\[)',ini,re.S|re.M); o+=['',f'[{g}]',m.group(1).strip()]
open(sys.argv[1],'w',encoding='utf-8').write('\n'.join(o)+'\n')
