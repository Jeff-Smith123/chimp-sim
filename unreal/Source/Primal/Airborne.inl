// Included inside PrimalBake, after ValleyMaterials.inl. Dust, gnats, drips
// and falling leaves. Each kind is one small mesh whose material places every
// particle around the camera, so there is no simulation on the CPU and
// nothing to spawn. The drift is fixed to the world: walking moves the
// viewer through the particles, never the particles with the viewer.
constexpr int DustRows=40, DustColumns=30; // row 37 is drips, 38 and 39 gnats
constexpr float DustCell=10.f;             // spacing in the source mesh, cm
constexpr int DriftLeaves=7;
constexpr float DriftCell=40.f;

UMaterial* AirMaterial(bool Leaf)
{
    auto* M=Asset<UMaterial>(Leaf?TEXT("Materials/M_AirLeaf"):TEXT("Materials/M_Dust"));
    M->TwoSided=true;
    auto* D=M->GetEditorOnlyData();
    auto* Point=Node<UMaterialExpressionWorldPosition>(M,-900,0);
    Point->WorldPositionShaderOffset=WPT_ExcludeAllShaderOffsets;
    auto* Here=Node<UMaterialExpressionWorldPosition>(M,-900,200);
    auto* Eye=Node<UMaterialExpressionCameraPositionWS>(M,-900,400);
    auto* Clock=Node<UMaterialExpressionTime>(M,-900,600);
    auto Code=[&](int Row,const FString& HLSL,ECustomMaterialOutputType Type)
    {
        auto* C=Node<UMaterialExpressionCustom>(M,-400,Row);
        C->Description=TEXT("Airborne");
        C->Code=HLSL;
        C->OutputType=Type;
        C->Inputs.Reset();
        const TCHAR* Keys[]={TEXT("Point"),TEXT("Here"),TEXT("Eye"),TEXT("TimeSec")};
        UMaterialExpression* Nodes[]={Point,Here,Eye,Clock};
        for (int I=0;I<4;++I)
        {
            if (!HLSL.Contains(Keys[I])) continue;
            auto& In=C->Inputs.AddDefaulted_GetRef();
            In.InputName=Keys[I];
            In.Input.Connect(0,Nodes[I]);
        }
        return C;
    };
    // The cell in the source mesh identifies a particle. h holds three
    // random numbers for it, q the position inside its own shape.
    const FString Id=FString::Printf(
        TEXT("const float Cell=%.1f;float2 cell=floor(Point.xy/Cell);float3 q=float3(Point.xy-(cell+.5)*Cell,Point.z);"),
        Leaf?DriftCell:DustCell)+
        TEXT("float3 h=frac(sin(float3(dot(cell,float2(127.1,311.7)),dot(cell,float2(269.5,183.3)),dot(cell,float2(419.2,371.9))))*43758.547);");
    // Repeat the swarm in a box around the viewer.
    const FString Wrap=TEXT("float3 rel=want-Eye.xyz;rel-=Box*floor(rel/Box+.5);");
    if (Leaf)
    {
        M->SetShadingModel(MSM_TwoSidedFoliage);
        D->WorldPositionOffset.Connect(0,Code(500,Id+
            TEXT("const float3 Box=float3(1150.,1150.,1300.);float t=TimeSec;float w=1.25+.7*h.y;float a=t*w+h.x*6.283;")
            TEXT("float yaw=h.z*6.283+t*(.5-h.x)*1.3;float2 way=float2(cos(yaw),sin(yaw));")
            // A flat leaf slips sideways, stalls and tips the other way.
            TEXT("float3 want=h*Box+float3(way*(38.*cos(a)),-t*(62.+34.*h.x)+9.*cos(2.*a));want.xy+=t*float2(9.,5.);")+Wrap+
            TEXT("float tip=.95*sin(a);float c=cos(tip),s=sin(tip);q=float3(q.x*c+q.z*s,q.y,-q.x*s+q.z*c);")
            TEXT("float roll=.4*sin(1.7*a+h.z*5.);q=float3(q.x,q.y*cos(roll)-q.z*sin(roll),q.y*sin(roll)+q.z*cos(roll));")
            TEXT("q=float3(q.x*way.x-q.y*way.y,q.x*way.y+q.y*way.x,q.z)*(.6+.6*h.y);")
            // None appears or vanishes in view: shrink at the ends of the fall.
            TEXT("q*=smoothstep(650.,560.,abs(rel.z))*smoothstep(35.,70.,length(rel));return Eye.xyz+rel+q-Point.xyz;"),CMOT_Float3));
        auto* Color=Code(-200,Id+
            TEXT("float3 tone=lerp(float3(.235,.155,.048),float3(.128,.142,.034),smoothstep(.45,.8,h.x));float rib=1.-smoothstep(.0,.22,abs(q.y));")
            TEXT("return tone*(.8+.3*h.z)*(1.+.35*rib);"),CMOT_Float3);
        D->BaseColor.Connect(0,Color);
        D->SubsurfaceColor.Connect(0,Color);
        // The mesh turns in the shader, so take the normal from the surface
        // on screen, facing the viewer.
        M->bTangentSpaceNormal=false;
        D->Normal.Connect(0,Code(200,TEXT("float3 n=cross(ddx(Here.xyz),ddy(Here.xyz));n/=max(length(n),1e-8);return n*(dot(n,Eye.xyz-Here.xyz)<0.?-1.:1.);"),CMOT_Float3));
        D->Roughness.UseConstant=true;
        D->Roughness.Constant=.58f;
    }
    else
    {
        // Lit by the shadowed sun in the translucency volume: dust shows in
        // a shaft of light and disappears beside it.
        M->BlendMode=BLEND_Translucent;
        M->TranslucencyLightingMode=TLM_VolumetricNonDirectional;
        M->TranslucencyPass=MTP_BeforeDOF;
        const FString Size=TEXT("bool gnat=cell.x>37.5,drip=cell.x>36.5&&!gnat;float size=gnat?.11+.07*h.x:drip?(cell.y<7.5?.12:0.):.035+.115*h.x*h.x;");
        D->WorldPositionOffset.Connect(0,Code(500,Id+Size+
            TEXT("const float3 Box=float3(1300.,1300.,640.);float t=TimeSec;")
            TEXT("float3 want=h*Box+t*float3(5.2,3.1,-1.1)*(.35+h.y)+float3(17.,15.,11.)*sin(t*(.19+.27*h.yzx)+h.zxy*19.);")
            // Three swarms that hover in place, each gnat on its own knot.
            TEXT("if(gnat){float g=floor(cell.y*.1);want=frac(float3(.21,.67,.43)*(g+1.7)*1.618)*Box+float3(24.,24.,31.)*(sin(t*(2.3+3.1*h)+h.yzx*40.)+.45*sin(t*(7.1+4.*h.zxy)+h*23.));}")
            // Water shed by the canopy, drawn out by its own speed.
            TEXT("if(drip) want=h*Box-float3(0,0,520.+60.*h.x)*t;")+Wrap+
            TEXT("float away=length(rel);float3 f=rel/max(away,1.);float3 r=normalize(cross(f,float3(0,0,1))+float3(1e-4,0,0));float3 u=cross(r,f);")
            // Never thinner than a pixel, or it would flicker. Opacity
            // makes up for the larger area.
            TEXT("if(size>0.) size=max(size,away*.0009);return Eye.xyz+rel+(r*q.x+(drip?float3(0,0,26.*q.y):u*q.y))*size-Point.xyz;"),CMOT_Float3));
        D->BaseColor.Connect(0,Code(-200,Id+TEXT("return cell.x>37.5?float3(.018,.015,.012):float3(.93,.86,.72);"),CMOT_Float3));
        D->Opacity.Connect(0,Code(100,Id+Size+
            TEXT("float away=length(Here.xyz-Eye.xyz);float shown=size/max(max(size,away*.0009),1e-5);float disc=1.-smoothstep(.35,1.,length(q.xy));")
            TEXT("return disc*shown*shown*(gnat?.9:drip?.34:.62)*smoothstep(28.,95.,away)*(1.-smoothstep(430.,620.,away));"),CMOT_Float1));
        D->Roughness.UseConstant=true;
        D->Roughness.Constant=1.f;
        D->Specular.UseConstant=true;
        D->Specular.Constant=0.f;
    }
    M->PostEditChange();
    Save(M);
    return M;
}

// One flat shape per cell of a grid. Shape places a point of it, from the
// distance along the shape, 0 to 1, and the side, -1 to 1.
static UStaticMesh* Swarm(const TCHAR* Name,UMaterial* Surface,int Rows,int Columns,double Cell,int Along,int Across,
    TFunctionRef<FVector(double,double)> Shape)
{
    auto* S=Asset<UStaticMesh>(Name);
    S->GetStaticMaterials().Emplace(Surface,TEXT("Surface"),TEXT("Surface"));
    auto& Info=S->AddSourceModel().BuildSettings;
    Info.bGenerateLightmapUVs=false;
    Info.bRecomputeNormals=false;
    Info.bRecomputeTangents=false;
    Info.bRemoveDegenerates=false;
    Info.DistanceFieldResolutionScale=0;
    S->GetNaniteSettings().bEnabled=false;
    auto* Data=S->CreateMeshDescription(0);
    FStaticMeshAttributes(*Data).Register();
    FMeshDescriptionBuilder B;
    B.SetMeshDescription(Data);
    B.SetNumUVLayers(1);
    const FPolygonGroupID Group=B.AppendPolygonGroup(TEXT("Surface"));
    for (int I=0;I<Rows;++I) for (int J=0;J<Columns;++J)
    {
        const FVector Centre((I+.5)*Cell,(J+.5)*Cell,0.);
        TArray<FVertexInstanceID> Ids;
        for (int K=0;K<=Along;++K) for (int N=0;N<=Across;++N)
        {
            const double T=double(K)/Along, Side=2.*N/Across-1.;
            const FVertexInstanceID Id=B.AppendInstance(B.AppendVertex(Centre+Shape(T,Side)));
            B.SetInstanceTangentSpace(Id,FVector::UpVector,FVector::ForwardVector,1);
            B.SetInstanceUV(Id,FVector2D(T,.5+.5*Side));
            B.SetInstanceColor(Id,FVector4f(1,1,1,1));
            Ids.Add(Id);
        }
        for (int K=0;K<Along;++K) for (int N=0;N<Across;++N)
        {
            const int A=K*(Across+1)+N, C=A+Across+1;
            B.AppendTriangle(Ids[A],Ids[C],Ids[A+1],Group);
            B.AppendTriangle(Ids[A+1],Ids[C],Ids[C+1],Group);
        }
    }
    S->CommitMeshDescription(0);
    S->Build(false);
    Save(S);
    return S;
}

static void Airborne(APrimalForest* Forest)
{
    for (const bool Leaf:{false,true})
    {
        // A square for each mote, or a pointed and slightly folded blade.
        auto* S=Leaf?Swarm(TEXT("Environment/SM_AirLeaf"),AirMaterial(true),DriftLeaves,1,DriftCell,12,4,[](double T,double Side)
            {
                const double Half=2.1*FMath::Pow(FMath::Clamp(FMath::Sin(UE_DOUBLE_PI*T),0.,1.),.75)*(1.2-.45*T)+.035;
                return FVector(9.*(T-.5),Half*Side,.35*Half*FMath::Abs(Side)+1.5*T*(1.-T));
            }):
            Swarm(TEXT("Environment/SM_Dust"),AirMaterial(false),DustRows,DustColumns,DustCell,1,1,[](double T,double Side)
            {
                return FVector(2.*T-1.,Side,0.);
            });
        auto* C=NewObject<UStaticMeshComponent>(Forest,Leaf?TEXT("Falling leaves"):TEXT("Dust and gnats"),RF_Transactional);
        C->SetMobility(EComponentMobility::Static);
        C->SetupAttachment(Forest->GetRootComponent());
        C->SetStaticMesh(S);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        // The mesh lies at the world origin, but it is drawn wherever the
        // camera is. Cover the whole valley.
        C->SetBoundsScale(Leaf?250.f:150.f);
        C->SetCastShadow(false);
        C->bAffectDistanceFieldLighting=false;
        C->bAffectDynamicIndirectLighting=false;
        C->bVisibleInRayTracing=false;
        C->bVisibleInReflectionCaptures=false;
        Forest->AddInstanceComponent(C);
        C->RegisterComponent();
    }
}

// Mist drifts in banks with clear air between them, so trunks at different
// distances separate. An even fog flattens them into one pale wall. Peak is
// the extinction per metre in the middle of a bank.
constexpr float MistPeak=.026f;

UMaterial* MistMaterial()
{
    auto* M=Asset<UMaterial>(TEXT("Materials/M_Mist"));
    M->MaterialDomain=MD_Volume;
    M->BlendMode=BLEND_Additive;
    auto* D=M->GetEditorOnlyData();
    auto* Bank=Node<UMaterialExpressionCustom>(M,-400,0);
    Bank->Description=TEXT("Mist banks");
    Bank->OutputType=CMOT_Float3;
    Bank->Code=FString::Printf(TEXT("float3 p=Point.xyz*.01+TimeSec*float3(.11,.07,.01);")
        TEXT("p+=1.3*sin(p.yzx*.43+float3(1.7,4.1,.6));")
        TEXT("float n=sin(p.x*.61+1.3*sin(p.y*.37))*sin(p.y*.53+1.1*sin(p.x*.29))+.45*sin(p.x*1.37+p.z*.9)*sin(p.y*1.21-p.z*.7);")
        TEXT("return (%.4f*smoothstep(.12,.95,n)).xxx;"),MistPeak);
    Bank->Inputs.Reset();
    auto& At=Bank->Inputs.AddDefaulted_GetRef();
    At.InputName=TEXT("Point");
    At.Input.Connect(0,Node<UMaterialExpressionWorldPosition>(M,-800,0));
    auto& When=Bank->Inputs.AddDefaulted_GetRef();
    When.InputName=TEXT("TimeSec");
    When.Input.Connect(0,Node<UMaterialExpressionTime>(M,-800,200));
    // A volume reads its extinction from the subsurface slot.
    D->SubsurfaceColor.Connect(0,Bank);
    D->BaseColor.UseConstant=true;
    D->BaseColor.Constant=FColor(214,240,222);
    M->PostEditChange();
    Save(M);
    return M;
}

static void MistBanks(APrimalForest* Forest)
{
    auto* C=NewObject<UStaticMeshComponent>(Forest,TEXT("Mist banks"),RF_Transactional);
    C->SetMobility(EComponentMobility::Static);
    C->SetupAttachment(Forest->GetRootComponent());
    C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
    C->SetMaterial(0,MistMaterial());
    // The unit cube is a metre wide. Cover the valley around the trail.
    C->SetRelativeLocation(FVector(0,0,300));
    C->SetRelativeScale3D(FVector(240,240,24));
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->SetCastShadow(false);
    C->bAffectDistanceFieldLighting=false;
    C->bAffectDynamicIndirectLighting=false;
    C->bVisibleInRayTracing=false;
    Forest->AddInstanceComponent(C);
    C->RegisterComponent();
}
