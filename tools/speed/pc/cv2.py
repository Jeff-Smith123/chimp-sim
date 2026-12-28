import re,os,fnmatch,sys
exec(open('cvars.py').read().split('found={}')[0])
P=['r.RayTracing.AsyncBuild*','r.TSR.AsyncCompute','r.Nanite.AsyncRasterization*','r.Lumen.Reflections.DownsampleFactor*','r.SkinCache*','r.RayTracing.Geometry.SkeletalMeshes*','r.VelocityOutputPass','r.EarlyZPass*','r.TSR.ThinGeometryDetection*','r.RayTracing.DynamicGeometry*','r.D3D12.*RayTracing*Async*','r.RHICmdAsync*','r.Velocity*','r.RayTracing.UseSkinCache*','r.SkeletalMesh*RayTracing*']
for dp,_,fs in os.walk(E+r'\Source\Runtime'):
    for f in fs:
        if not f.endswith(('.cpp','.h','.inl')): continue
        s=open(os.path.join(dp,f),encoding='utf-8',errors='ignore').read()
        if 'onsoleVariable' not in s: continue
        for m in HEAD.finditer(s):
            n=m.group(3)
            if not any(fnmatch.fnmatchcase(n,q) for q in P) or 'Command' in m.group(1): continue
            a=args(s,m.end()); d=a[0]
            if 'Ref' in m.group(1):
                k=re.search(r'\b'+re.escape(d.split('::')[-1])+r'\s*=\s*([^;]+);',s); d=k.group(1) if k else d
            fl=' '.join(re.findall(r'ECVF_\w+',' '.join(a))) or '(none given)'
            print(f"{n} = {d}   [{fl}]  {os.path.relpath(os.path.join(dp,f),E)}:{s.count(chr(10),0,m.start())+1}"); [print('     '+l) for l in text(' '.join(x for x in a[1:] if 'TEXT' in x or x.startswith('\"'))).splitlines() if l.strip()]
