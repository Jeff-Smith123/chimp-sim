// Included inside PrimalBake, after Airborne.inl. Materials that belong to
// the camera and the sun, not to a surface in the forest. The pawn loads them
// by name, so they need no change to the level.

struct FPin { const TCHAR* Name; UMaterialExpression* From; };

UMaterialExpressionCustom* Shade(UMaterial* M,FIntPoint At,const TCHAR* Label,ECustomMaterialOutputType Type,const FString& HLSL,
    std::initializer_list<FPin> Pins)
{
    auto* C=Node<UMaterialExpressionCustom>(M,At.X,At.Y);
    C->Description=Label;
    C->Code=HLSL;
    C->OutputType=Type;
    C->Inputs.Reset();
    for (const FPin& Pin:Pins)
    {
        auto& In=C->Inputs.AddDefaulted_GetRef();
        In.InputName=Pin.Name;
        In.Input.Connect(0,Pin.From);
    }
    return C;
}

// Leaves far overhead move in the wind and the sun flecks on the ground swell
// and shrink with them. Redrawing the shadow of every leaf would cost several
// milliseconds a frame, so this dims and opens the sun through a pattern of
// swaying gaps instead. It repeats every 20 m, by whole waves, so no edge can
// show. The mean is .69; SwayMean in PrimalPawn.cpp makes up for it.
UMaterial* SwayMaterial()
{
    auto* M=Asset<UMaterial>(TEXT("Camera/M_Sway"));
    M->MaterialDomain=MD_LightFunction;
    M->GetEditorOnlyData()->EmissiveColor.Connect(0,Shade(M,{-400,0},TEXT("Swaying gaps"),CMOT_Float1,
        TEXT("float2 p=UV*6.2831853;float t=TimeSec;float gust=.55+.45*sin(t*.31)*sin(t*.13+1.3);")
        // Waves in many directions add up to irregular gaps. Each one rocks
        // back and forth and never drifts, as a branch does.
        TEXT("const float3 big[6]={float3(3,4,.3),float3(-5,1,2.1),float3(4,-3,4.4),float3(1,5,5.6),float3(-2,-5,1.2),float3(6,2,3.3)};")
        TEXT("const float3 small[8]={float3(13,5,.9),float3(-11,9,2.6),float3(4,-15,4.9),float3(16,-3,1.4),float3(-7,-14,3.7),float3(9,12,5.8),float3(-17,-4,.2),float3(12,-10,2.9)};")
        TEXT("float crown=0.,twig=0.;[unroll] for(int i=0;i<6;++i) crown+=sin(dot(p,big[i].xy)+big[i].z+(.36+.48*gust)*sin(t*(1.05+.13*i)+big[i].z*2.));")
        TEXT("[unroll] for(int j=0;j<8;++j) twig+=sin(dot(p,small[j].xy)+small[j].z+(.72+1.*gust)*sin(t*(1.7+.21*j)+small[j].z*3.));")
        TEXT("return .28+.72*smoothstep(-.72,.56,.17*crown+(.06+.066*gust)*twig);"),
        {{TEXT("UV"),Node<UMaterialExpressionTextureCoordinate>(M,-800,0)},{TEXT("TimeSec"),Node<UMaterialExpressionTime>(M,-800,200)}}));
    M->PostEditChange();
    Save(M);
    return M;
}

// Water on the front of the lens, and the view when the lens is under water.
// Works on the finished picture: Drops and Under are 0 to 1, Rise is the
// sine of the camera pitch. The pawn leaves the pass out when both are zero.
UMaterial* LensMaterial()
{
    auto* M=Asset<UMaterial>(TEXT("Camera/M_Lens"));
    M->MaterialDomain=MD_PostProcess;
    M->BlendableLocation=BL_SceneColorAfterTonemapping;
    auto Scalar=[&](const TCHAR* Name,int Row)
    {
        auto* P=Node<UMaterialExpressionScalarParameter>(M,-1600,Row);
        P->ParameterName=Name;
        P->DefaultValue=0.f;
        return P;
    };
    auto* Drops=Scalar(TEXT("Drops"),0);
    auto* Under=Scalar(TEXT("Under"),120);
    auto* Rise=Scalar(TEXT("Rise"),240);
    auto* Clock=Node<UMaterialExpressionTime>(M,-1600,360);
    auto* Screen=Node<UMaterialExpressionScreenPosition>(M,-1600,480);
    // xy is where to look in the picture, z how much of a drop covers here.
    auto* Bend=Shade(M,{-1200,0},TEXT("Drops"),CMOT_Float3,
        TEXT("float wide=View.ViewSizeAndInvSize.x*View.ViewSizeAndInvSize.w;float2 at=V.xy*float2(wide,1.);float2 shift=0.;float cover=0.;")
        TEXT("[unroll] for(int k=0;k<3;++k){float cell=k==0?.19:k==1?.105:.052;")
        TEXT("float2 g=at/cell+float2(k*3.7,k*5.1);float2 id=floor(g);")
        TEXT("float3 h=frac(sin(float3(dot(id,float2(127.1,311.7)),dot(id,float2(269.5,183.3)),dot(id,float2(419.2,371.9))))*43758.547);")
        TEXT("float left=smoothstep(h.z,h.z+.25,Drops*(k==0?.55:k==1?.62:.75));float size=(.09+.19*h.y*h.y)*left;")
        // The largest run down the glass as they drain. The rest dry in place.
        TEXT("float2 mid=float2(.3+.4*h.x,k==0?.28+.4*(1.-left):.3+.4*frac(h.x*7.3+h.y*3.1));")
        TEXT("float2 d=(frac(g)-mid)/max(size,1e-3);d.y*=k==0?.8:.93;d+=.13*sin(d.yx*1.7+h.xy*6.3);")
        TEXT("float r=length(d);float body=smoothstep(1.,.78,r)*step(.004,size);")
        // A drop is a tiny wide lens: it shows the scene upside down.
        TEXT("shift=lerp(shift,-d*size*cell*(4.+5.*r*r),body);cover=max(cover,body*(.9-.25*h.x));}")
        TEXT("float2 wave=float2(sin(V.y*23.+TimeSec*1.7)+.5*sin(V.y*51.-TimeSec*2.9),sin(V.x*19.+TimeSec*1.3)+.4*sin(V.x*43.-TimeSec*2.2))*.0024*Under;")
        TEXT("return float3(clamp(V.xy+shift/float2(wide,1.)+wave,.002,.998),cover);"),
        {{TEXT("V"),Screen},{TEXT("TimeSec"),Clock},{TEXT("Drops"),Drops},{TEXT("Under"),Under}});
    // Four taps on a small ring keep a drop and murky water out of focus.
    UMaterialExpression* Taps[4];
    for (int I=0;I<4;++I)
    {
        auto* Ring=Shade(M,{-800,I*180},TEXT("Ring"),CMOT_Float2,
            FString::Printf(TEXT("return clamp(Bend.xy+float2(%s,%s)*(.0055*Bend.z+.0024*Under),.002,.998);"),
                I%2?TEXT(".45"):TEXT("-.45"),I/2?TEXT(".8"):TEXT("-.8")),
            {{TEXT("Bend"),Bend},{TEXT("Under"),Under}});
        auto* Tap=Node<UMaterialExpressionSceneTexture>(M,-500,I*180);
        Tap->SceneTextureId=PPI_PostProcessInput0;
        Tap->bFiltered=true;
        Tap->Coordinates.Connect(0,Ring);
        Taps[I]=Tap;
    }
    auto* Far=Node<UMaterialExpressionSceneTexture>(M,-500,760);
    Far->SceneTextureId=PPI_SceneDepth;
    M->GetEditorOnlyData()->EmissiveColor.Connect(0,Shade(M,{-150,0},TEXT("Lens"),CMOT_Float3,
        TEXT("float3 c=(A.rgb+B.rgb+C.rgb+D.rgb)*.25;")
        // Light bends away at the rim of a drop and gathers near its foot.
        TEXT("float z=Bend.z;c=c*(1.-.7*z*(1.-z))+.03*z;")
        // River water is stained by leaves: red goes last, blue goes first.
        TEXT("float3 through=exp(-min(Far.r,4000.)*.01*float3(.60,.56,.98));float up=saturate(.42+(.5-V.y)*.9+Rise);")
        TEXT("float3 murk=lerp(float3(.115,.112,.066),float3(.45,.46,.32),up*up);")
        TEXT("return lerp(c,lerp(murk,c*float3(.93,.95,.78),through),Under);"),
        {{TEXT("A"),Taps[0]},{TEXT("B"),Taps[1]},{TEXT("C"),Taps[2]},{TEXT("D"),Taps[3]},{TEXT("Bend"),Bend},
         {TEXT("Far"),Far},{TEXT("V"),Screen},{TEXT("Rise"),Rise},{TEXT("Under"),Under}}));
    M->PostEditChange();
    Save(M);
    return M;
}

// A shower around the viewer, drawn like the dust in Airborne.inl: the shader
// places every streak, and walking moves the viewer through them.
UStaticMesh* RainStreaks()
{
    constexpr int Side=64;
    constexpr double Cell=10.;
    auto* M=Asset<UMaterial>(TEXT("Camera/M_Rain"));
    M->TwoSided=true;
    M->BlendMode=BLEND_Translucent;
    M->TranslucencyLightingMode=TLM_VolumetricNonDirectional;
    M->TranslucencyPass=MTP_BeforeDOF;
    M->bEnableResponsiveAA=true;
    auto* Point=Node<UMaterialExpressionWorldPosition>(M,-900,0);
    Point->WorldPositionShaderOffset=WPT_ExcludeAllShaderOffsets;
    auto* Here=Node<UMaterialExpressionWorldPosition>(M,-900,200);
    auto* Eye=Node<UMaterialExpressionCameraPositionWS>(M,-900,400);
    auto* Clock=Node<UMaterialExpressionTime>(M,-900,600);
    const FString Id=TEXT("float2 cell=floor(Point.xy/10.);float2 q=(Point.xy-(cell+.5)*10.);")
        TEXT("float3 h=frac(sin(float3(dot(cell,float2(127.1,311.7)),dot(cell,float2(269.5,183.3)),dot(cell,float2(419.2,371.9))))*43758.547);");
    auto* D=M->GetEditorOnlyData();
    D->WorldPositionOffset.Connect(0,Shade(M,{-400,500},TEXT("Rain"),CMOT_Float3,Id+
        // Eight metres a second, leaning with the wind, and as long as the
        // distance a drop falls while the shutter is open.
        TEXT("const float3 Box=float3(1500.,1500.,900.);float3 fall=float3(.10+.04*h.x,.06+.04*h.y,-1.);")
        TEXT("float3 want=h*Box+fall*(760.+160.*h.z)*TimeSec;float3 rel=want-Eye.xyz;rel-=Box*floor(rel/Box+.5);")
        TEXT("float away=length(rel);float3 a=normalize(fall);float3 r=normalize(cross(a,rel/max(away,1.))+float3(1e-4,0,0));")
        TEXT("float wide=max(.07+.06*h.x,away*.0008);return Eye.xyz+rel+r*q.x*wide+a*q.y*(6.5+3.*h.y)-Point.xyz;"),
        {{TEXT("Point"),Point},{TEXT("Eye"),Eye},{TEXT("TimeSec"),Clock}}));
    D->BaseColor.UseConstant=true;
    D->BaseColor.Constant=FColor(206,214,216);
    D->Opacity.Connect(0,Shade(M,{-400,100},TEXT("Rain"),CMOT_Float1,Id+
        TEXT("float away=length(Here.xyz-Eye.xyz);float real=.07+.06*h.x;float shown=real/max(real,away*.0008);")
        TEXT("return .66*shown*(1.-abs(q.x))*smoothstep(1.,.35,abs(q.y))*smoothstep(45.,130.,away)*(1.-smoothstep(520.,740.,away));"),
        {{TEXT("Point"),Point},{TEXT("Here"),Here},{TEXT("Eye"),Eye}}));
    D->Roughness.UseConstant=true;
    D->Roughness.Constant=1.f;
    D->Specular.UseConstant=true;
    D->Specular.Constant=0.f;
    M->PostEditChange();
    Save(M);
    return Swarm(TEXT("Camera/SM_Rain"),M,Side,Side,Cell,1,1,[](double T,double Edge) { return FVector(Edge,2.*T-1.,0.); });
}
