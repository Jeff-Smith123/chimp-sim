// Included inside PrimalBake, after ValleyMaterials.inl. Butterflies, frogs,
// spiders and their webs from tools/critters.py. Everything moves in the
// vertex shader, from the clock and the place of the instance.
UMaterial* CritterMaterial(const FString& Name,UMaterialParameterCollection* Fields)
{
    const bool Web=Name==TEXT("cc0_web"), Spider=Name==TEXT("cc0_spider"), Frog=Name==TEXT("cc0_frog");
    const bool Wings=!Web && !Spider && !Frog;
    auto* M=Asset<UMaterial>(TEXT("Materials/M_")+Name);
    M->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes,true);
    M->SetUsageByFlag(MATUSAGE_Nanite,Spider || Frog);
    M->TwoSided=Wings || Web;
    if (Spider || Frog) M->MaxWorldPositionOffsetDisplacement=3.f;
    auto* D=M->GetEditorOnlyData();
    auto* Point=Node<UMaterialExpressionWorldPosition>(M,-1500,0);
    Point->WorldPositionShaderOffset=WPT_ExcludeAllShaderOffsets;
    auto* Here=Node<UMaterialExpressionWorldPosition>(M,-1500,150);
    auto* Eye=Node<UMaterialExpressionCameraPositionWS>(M,-1500,300);
    auto* Clock=Node<UMaterialExpressionTime>(M,-1500,450);
    auto* Tint=Node<UMaterialExpressionVertexColor>(M,-1500,600);
    auto* Actor=Node<UMaterialExpressionCollectionParameter>(M,-1500,750);
    Actor->Collection=Fields;
    Actor->ParameterName=TEXT("Chimp");
    Actor->ParameterId=Fields->GetParameterId(TEXT("Chimp"));
    struct FPort { FName Key; UMaterialExpression* From; int Output=0; };
    auto Code=[&](int X,int Row,const FString& HLSL,ECustomMaterialOutputType Type,std::initializer_list<FPort> Inputs)
    {
        auto* C=Node<UMaterialExpressionCustom>(M,X,Row);
        C->Description=Name;
        C->Code=HLSL;
        C->OutputType=Type;
        C->Inputs.Reset();
        for (const auto& Port:Inputs)
        {
            auto& In=C->Inputs.AddDefaulted_GetRef();
            In.InputName=Port.Key;
            In.Input.Connect(Port.Output,Port.From);
        }
        return C;
    };
    auto Frame=[&](int X,int Row,UMaterialExpression* From,bool ToWorld)
    {
        auto* T=Node<UMaterialExpressionTransformPosition>(M,X,Row);
        T->TransformSourceType=ToWorld?TRANSFORMPOSSOURCE_Instance:TRANSFORMPOSSOURCE_World;
        T->TransformType=ToWorld?TRANSFORMPOSSOURCE_World:TRANSFORMPOSSOURCE_Instance;
        T->Input.Connect(0,From);
        return T;
    };
    // In its own frame an animal looks along x, with y across and z up. A web
    // hangs in the plane of y and z, and x points out of it.
    auto* Local=Frame(-1200,0,Point,false);
    auto* Home=Frame(-1000,300,Code(-1200,300,TEXT("return float3(0,0,0);"),CMOT_Float3,{}),true);
    // Every one has its own rhythm. A spider shares the place of its web, and
    // so its sway.
    FString Move=TEXT("float3 q=Local.xyz;float3 h=frac(sin(float3(dot(Home.xyz,float3(.127,.311,.074)),dot(Home.xyz,float3(.269,.183,.246)),dot(Home.xyz,float3(.419,.371,.115))))*437.585);float t=TimeSec+h.x*97.;");
    if (Wings) Move+=
        // Those that drink fly up when the chimp comes near, and settle again.
        TEXT("float close=1.-smoothstep(130.,330.,length(Home.xyz-Actor.xyz));float fly=max(1.-Move,close);")
        TEXT("float3 way[2];[unroll] for(int k=0;k<2;++k){float a=t*(.44+.28*h.y)+k*.06;")
        TEXT("way[k]=float3(cos(a)+.45*cos(2.7*a+h.z*6.),sin(1.3*a+h.y*6.)+.4*sin(3.1*a),.5*sin(1.9*a+h.x*6.)+.3*sin(4.3*a))*float3(95.,95.,62.);}")
        // Bursts of beats, with short glides between.
        TEXT("float beat=sin(t*(39.+9.*h.z)),power=.3+.7*smoothstep(-.6,.1,sin(t*1.7+h.z*6.));")
        TEXT("float rest=lerp(1.42,.2,smoothstep(.1,.95,sin(t*(.5+.5*h.y)))*(.6+.4*sin(t*2.3)));")
        TEXT("float wing=lerp(rest,.32+.88*power*beat,smoothstep(0.,.15,fly));")
        TEXT("float s=q.y<0.?-1.:1.,y=abs(q.y)-.22;if(y>0.){q.y=s*(.22+y*cos(wing));q.z+=y*sin(wing);}")
        TEXT("float2 dir=normalize(lerp(float2(1.,0.),normalize(way[1].xy-way[0].xy+1e-4),smoothstep(0.,.3,fly))+1e-4);")
        TEXT("q.z+=(q.x*.22-1.3*power*beat)*fly;q=float3(q.x*dir.x-q.y*dir.y,q.x*dir.y+q.y*dir.x,q.z);")
        TEXT("return q+way[0]*fly+float3(0.,0.,95.*close*Move);");
    else if (Frog) Move+=
        // The flanks breathe in bouts.
        TEXT("float w=exp(-dot(q.xy,q.xy)/7.)*max(0.,sin(t*.7)+.35);q+=float3(0.,q.y,q.z-2.)*.055*sin(t*8.)*w;return q;");
    else Move+=
        TEXT("q.x+=Move*(1.5*sin(t*1.1)+.5*sin(t*2.9));return q;");
    auto* Moved=Code(-800,0,Move,CMOT_Float3,{{TEXT("Local"),Local},{TEXT("Home"),Home},{TEXT("Actor"),Actor},{TEXT("TimeSec"),Clock},{TEXT("Move"),Tint,4}});
    D->WorldPositionOffset.Connect(0,Code(-300,500,TEXT("return There.xyz-Point.xyz;"),CMOT_Float3,{{TEXT("There"),Frame(-550,0,Moved,true)},{TEXT("Point"),Point}}));
    auto* Skin=Node<UMaterialExpressionTextureSample>(M,-800,-400);
    Skin->Texture=ValleyTexture(Name);
    Skin->SamplerType=SAMPLERTYPE_Color;
    Skin->Coordinates.Connect(0,Node<UMaterialExpressionTextureCoordinate>(M,-1100,-400));
    D->Roughness.UseConstant=true;
    D->Roughness.Constant=Frog?.27f:Spider?.42f:.62f;
    if (Web)
    {
        // Threads show where the sun strikes them and are lost in the shade.
        M->BlendMode=BLEND_Translucent;
        M->TranslucencyLightingMode=TLM_VolumetricNonDirectional;
        M->TranslucencyPass=MTP_BeforeDOF;
        D->BaseColor.Connect(0,Skin);
        auto* Seen=Code(-300,200,TEXT("return Thread*.55*(1.-smoothstep(900.,2100.,length(Here.xyz-Eye.xyz)));"),CMOT_Float1,{{TEXT("Thread"),Skin,4},{TEXT("Here"),Here},{TEXT("Eye"),Eye}});
        D->Opacity.Connect(0,Seen);
    }
    else D->BaseColor.Connect(0,Skin);
    if (Wings)
    {
        M->BlendMode=BLEND_Masked;
        M->OpacityMaskClipValue=.32f;
        D->OpacityMask.Connect(4,Skin);
        M->SetShadingModel(MSM_TwoSidedFoliage);
        D->SubsurfaceColor.Connect(0,Code(-300,-200,TEXT("return Skin.rgb*.45;"),CMOT_Float3,{{TEXT("Skin"),Skin}}));
        // The wings turn in the shader, so take the normal from the surface
        // on screen, facing the viewer.
        M->bTangentSpaceNormal=false;
        D->Normal.Connect(0,Code(-300,0,TEXT("float3 n=cross(ddx(Here.xyz),ddy(Here.xyz));n/=max(length(n),1e-8);return n*(dot(n,Eye.xyz-Here.xyz)<0.?-1.:1.);"),CMOT_Float3,{{TEXT("Here"),Here},{TEXT("Eye"),Eye}}));
    }
    M->PostEditChange();
    Save(M);
    return M;
}
