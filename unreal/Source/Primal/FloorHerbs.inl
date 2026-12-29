// Included by PrimalBakeCommandlet.cpp in the editor-only PrimalBake namespace.
// Undergrowth painted on the forest floor, for a camera high above it. Up on a
// limb the shoots, grass and leaf litter are too far away to be drawn, and the
// floor between the larger plants was one even brown. The pictures come from
// tools/floor_plants.py. From the ground nothing of this shows.
//
// Returns the colour to add, and how much of the floor still shows through.
// tools/floor_preview.py runs this text in a browser, so keep to what HLSL and
// GLSL share: no implicit float3 from a float, and no functions.
const TCHAR* FloorHerbs=TEXT(R"(
    float3 ray=Point.xyz-Eye.xyz;
    float up=-ray.z, away=length(ray);
    float seen=smoothstep(330.,900.,up)*smoothstep(.07,.20,up/max(away,1.));
    float3 add=float3(0.,0.,0.);
    float left=1.;
    [branch] if (seen>0.)
    {
        float2 u=Point.xy*.01;
        // Patches of about 3, 8 and 23 metres. They never repeat.
        float3 patches=float3(0.,0.,0.);
        const float3 wide=float3(3.1,8.3,23.);
        [unroll] for (int k=0;k<3;++k)
        {
            float2 q=u/wide[k]+float2(17.3,-9.1)*float(k+1), i=floor(q), t=q-i;
            t=t*t*(3.-2.*t);
            const float2 a=float2(127.1,311.7);
            float4 h=frac(sin(float4(dot(i,a),dot(i+float2(1.,0.),a),dot(i+float2(0.,1.),a),dot(i+float2(1.,1.),a)))*43758.547);
            patches[k]=lerp(lerp(h.x,h.y,t.x),lerp(h.z,h.w,t.x),t.y);
        }
        float thick=dot(patches,float3(.28,.42,.30))+.20*(Land.b-.5)+.16*(1.-Contacts.r);
        // Trodden soil, river stones, puddles and steep banks stay open.
        float room=(1.-.92*saturate(Path.r*1.6))*(1.-saturate(Mixes.y*1.2))*(1.-.8*saturate(Mixes.z*1.4))*(1.-Pool.z);
        // Between the thickets lie drifts of leaves, dark humus and moss.
        float drift=lerp(.66,1.34,smoothstep(.25,.75,patches.y*.6+patches.x*.4));
        float moss=.55*room*smoothstep(.40,.72,thick+.18*(Land.b-.5));
        add=float3(.030,.043,.013)*moss;
        left=drift*(1.-moss);
        // The width of a pixel on the floor, in cm.
        float foot=away*.0008/sqrt(max(.12,up/max(away,1.)));
        const float4 cell=float4(171.,138.,109.,84.);
        [unroll] for (int j=0;j<4;++j)
        {
            float wide1=cell[j], a=.35+float(j)*1.13;
            float2 g=float2(Point.x*cos(a)-Point.y*sin(a),Point.x*sin(a)+Point.y*cos(a))/wide1, id=floor(g);
            float2 q=id+float2(float(j)*31.,7.);
            float3 h=frac(sin(float3(dot(q,float2(127.1,311.7)),dot(q,float2(269.5,183.3)),dot(q,float2(419.2,371.9))))*43758.547);
            float3 r=frac(h.zxy*7.31+h*3.17);
            // Each plant comes up at a height of its own, so none of them
            // blinks and they don't all arrive together while the ape climbs.
            float grown=smoothstep(r.x*.6,r.x*.6+.4,seen);
            float on=grown*step(r.y,room*smoothstep(.36,.60,thick)*.93+.10*room);
            // Neighbours are mostly of one kind: ferns, broad leaves, low
            // herbs or bushes.
            float row=floor(clamp(frac(patches.y*2.3+patches.z*1.7)*4.+(r.z-.5)*2.2,0.,3.99));
            // Broad leaves are small plants, bushes and herbs fill their place.
            float size=wide1*(row==1.?.52+.22*h.x:.80+.20*h.x);
            float2 d=(g-id-.5-(h.yz-.5)*(1.-size/wide1))*wide1/size;
            float turn=h.x*37.7;
            float2 at=float2(d.x*cos(turn)-d.y*sin(turn),d.x*sin(turn)+d.y*cos(turn));
            float column=floor(frac(h.y*9.7)*3.999);
            float mip=clamp(log2(max(foot*512./size,1.)),0.,5.);
            float4 leaf=Texture2DSampleLevel(Sheet,GetMaterialSharedSampler(SheetSampler,View.MaterialTextureBilinearWrapedSampler),(clamp(at+.5,.02,.98)+float2(column,row))*.25,mip);
            float inside=step(max(abs(at.x),abs(at.y)),.49);
            float cover=on*inside*lerp(smoothstep(.22,.60,leaf.a),leaf.a,saturate(mip*.45));
            // The plant shades the floor and the lower plants beside it.
            float shade=1.-.62*on*(1.-smoothstep(.50,1.12,2.*length(d+float2(.07,.05))));
            float3 tint=lerp(float3(.74,.84,.70),float3(1.16,1.02,.80),r.x)*(.48+.62*h.z);
            add=add*shade*(1.-cover)+leaf.rgb*tint*cover;
            left*=shade*(1.-cover);
        }
        add*=seen;
        left=lerp(1.,left,seen);
    }
    return float4(add,left);
)");
