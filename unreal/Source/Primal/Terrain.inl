// Included by PrimalBakeCommandlet.cpp in the editor-only PrimalBake namespace.
// The soil as an Unreal landscape, and the waterfall. tools/land.py draws both.
// In the editor the landscape can be sculpted and its layers painted by hand.
// The ape walks on APrimalForest::Heights, so a new shape also has to go there:
// change tools/land.py and import again.

// Every layer needs a record that the landscape and the editor's brushes share.
static ALandscape* Terrain(UWorld* World,APrimalForest* Forest,UMaterial* Surface)
{
    constexpr int Side=1009, Section=63, Sections=2;
    const FName Layers[]={TEXT("Litter"),TEXT("Gravel"),TEXT("Soil"),TEXT("Rock"),TEXT("Trail")};
    TArray<uint8> File;
    if (!FFileHelper::LoadFileToArray(File,*(FPaths::ProjectDir()/TEXT("Intermediate/Valley/Landscape.bin"))) || File.Num()!=Side*Side*7)
        UE_LOG(LogTemp,Fatal,TEXT("Landscape.bin is missing or has the wrong size. Run tools/valley.py."));
    TMap<FGuid,TArray<uint16>> Heights;
    TMap<FGuid,TArray<FLandscapeImportLayerInfo>> Paint;
    auto& Height=Heights.Add(FGuid());
    Height.SetNumUninitialized(Side*Side);
    FMemory::Memcpy(Height.GetData(),File.GetData(),Side*Side*2);
    for (int I=0;I<UE_ARRAY_COUNT(Layers);++I)
    {
        auto* Info=Asset<ULandscapeLayerInfoObject>(TEXT("Environment/LI_")+Layers[I].ToString());
        Info->SetLayerName(Layers[I],false);
        Save(Info);
        auto& Layer=Paint.FindOrAdd(FGuid()).Emplace_GetRef(Layers[I]);
        Layer.LayerInfo=Info;
        Layer.LayerData=TArray<uint8>(File.GetData()+Side*Side*(2+I),Side*Side);
    }
    auto* Land=World->SpawnActor<ALandscape>(FVector(-25200,-25200,1500),FRotator::ZeroRotator);
    Land->SetActorLabel(TEXT("Valley landscape"));
    Land->SetActorScale3D(FVector(50,50,25));
    Land->LandscapeMaterial=Surface;
    FindFProperty<FBoolProperty>(Land->GetClass(),TEXT("bEnableNanite"))->SetPropertyValue_InContainer(Land,true);
    Land->Import(FGuid::NewGuid(),0,0,Side-1,Side-1,Sections,Section,Heights,nullptr,Paint,ELandscapeImportAlphamapType::Additive,TArrayView<const FLandscapeLayer>());
    Land->GetLandscapeInfo()->UpdateLayerInfoMap(Land);
    Land->ForceUpdateLayersContent();
    FAssetCompilingManager::Get().FinishAllCompilation();
    // The only way that waits until the mesh is done.
    World->GetSubsystem<ULandscapeSubsystem>()->BuildNanite(UE::Landscape::EBuildFlags::ForceRebuild);
    FAssetCompilingManager::Get().FinishAllCompilation();
    // What is drawn has to be what the ape walks on.
    double Worst=0;
    int Missing=0;
    FRandomStream Dice(5);
    for (int I=0;I<2000;++I)
    {
        const FVector P(Dice.FRandRange(-18900.f,18900.f),Dice.FRandRange(-18900.f,18900.f),0);
        if (const auto Z=Land->GetHeightAtLocation(P)) Worst=FMath::Max(Worst,FMath::Abs(*Z-Forest->HeightAt(P)));
        else ++Missing;
    }
    UE_LOG(LogTemp,Display,TEXT("PRIMAL landscape parts=%d nanite=%d off by %.2f cm at most, unknown=%d"),
        Land->LandscapeComponents.Num(),Land->NaniteComponents.Num(),Worst,Missing);
    return Land;
}

UMaterial* FallMaterial()
{
    auto* M=Asset<UMaterial>(TEXT("Materials/M_Falls"));
    M->TwoSided=true;
    M->BlendMode=BLEND_Masked;
    M->SetShadingModel(MSM_TwoSidedFoliage);
    M->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes,true);
    // The sheets stand still while the water on them moves.
    M->bHasPixelAnimation=true;
    auto* D=M->GetEditorOnlyData();
    auto* UV=Node<UMaterialExpressionTextureCoordinate>(M,-1400,0);
    auto* Clock=Node<UMaterialExpressionTime>(M,-1400,200);
    auto* Tint=Node<UMaterialExpressionVertexColor>(M,-1400,400);
    auto Code=[&](int X,int Row,const TCHAR* HLSL,ECustomMaterialOutputType Type)
    {
        auto* C=Node<UMaterialExpressionCustom>(M,X,Row);
        C->Description=TEXT("Waterfall");
        C->Code=HLSL;
        C->OutputType=Type;
        C->Inputs.Reset();
        return C;
    };
    auto Input=[](UMaterialExpressionCustom* C,FName Key,UMaterialExpression* E,int Output=0)
    {
        auto& I=C->Inputs.AddDefaulted_GetRef();
        I.InputName=Key;
        I.Input.Connect(Output,E);
    };
    // V is the age of the water in seconds. A pattern of V minus the clock
    // falls with the speed of water, and draws out as it gets faster.
    auto Layer=[&](int Row,const TCHAR* HLSL,const TCHAR* Key,bool Normal=false)
    {
        auto* At=Code(-1100,Row,HLSL,CMOT_Float2);
        Input(At,"UV",UV);
        Input(At,"TimeSec",Clock);
        auto* S=Node<UMaterialExpressionTextureSample>(M,-800,Row);
        S->Texture=ValleyTexture(Key,Normal);
        S->SamplerType=Normal?SAMPLERTYPE_Normal:SAMPLERTYPE_LinearColor;
        S->Coordinates.Connect(0,At);
        return S;
    };
    auto* Strands=Layer(-300,TEXT("return float2(UV.x*.83,(UV.y-TimeSec)*.62);"),TEXT("Veil"));
    auto* Clumps=Layer(0,TEXT("return float2(UV.x*.61+.37,(UV.y-TimeSec)*1.45);"),TEXT("Veil"));
    auto* Drops=Layer(300,TEXT("return float2(UV.x*2.3+.11,(UV.y-TimeSec)*2.9);"),TEXT("Veil"));
    auto* Body=Code(-500,0,TEXT("return saturate(.46*A.r+.34*B.g+.30*C.b-.05);"),CMOT_Float1);
    Input(Body,"A",Strands);
    Input(Body,"B",Clumps);
    Input(Body,"C",Drops);
    // Whole at the lip, torn into strands and then into drops further down.
    auto* Mask=Code(-250,500,
        TEXT("float2 pixel=floor(Parameters.SvPosition.xy)+View.StateFrameIndexMod8*5.588238;float dither=frac(52.982*frac(dot(pixel,float2(.06711056,.00583715))));")
        TEXT("float need=lerp(-.25,.43,pow(saturate(Tint.r),.6))+.62*(1.-Amount);return Body-need+.16*(dither-.5)>0.?1.:0.;"),CMOT_Float1);
    Input(Mask,"Tint",Tint);
    Input(Mask,"Amount",Tint,4);
    Input(Mask,"Body",Body);
    D->OpacityMask.Connect(0,Mask);
    // Clear dark water bends over the lip and fills with air on its way.
    auto* Color=Code(-250,-200,
        TEXT("float air=saturate(smoothstep(.0,.16,Tint.r)*.55+.5*Tint.r+.9*(Body-.45));return lerp(float3(.060,.072,.045),float3(.62,.66,.63),air*air*(3.-2.*air));"),CMOT_Float3);
    Input(Color,"Tint",Tint);
    Input(Color,"Body",Body);
    D->BaseColor.Connect(0,Color);
    auto* Glow=Code(-50,-100,TEXT("return White*.55;"),CMOT_Float3);
    Input(Glow,"White",Color);
    D->SubsurfaceColor.Connect(0,Glow);
    auto* Bump=Code(-250,250,TEXT("return normalize(float3(N.xy*1.4,N.z));"),CMOT_Float3);
    Input(Bump,"N",Layer(600,TEXT("return float2(UV.x*1.3,(UV.y-TimeSec)*.9);"),TEXT("Ripples"),true));
    D->Normal.Connect(0,Bump);
    auto* Gloss=Code(-50,120,TEXT("return lerp(.10,.62,smoothstep(.0,.25,Tint.r));"),CMOT_Float1);
    Input(Gloss,"Tint",Tint);
    D->Roughness.UseConstant=false;
    D->Roughness.Connect(0,Gloss);
    M->PostEditChange();
    Save(M);
    return M;
}

// The spray that hangs over the pool, thickest where the water hits it.
static void Spray(APrimalForest* Forest)
{
    auto* M=Asset<UMaterial>(TEXT("Materials/M_Spray"));
    M->MaterialDomain=MD_Volume;
    M->BlendMode=BLEND_Additive;
    auto* D=M->GetEditorOnlyData();
    auto* Cloud=Node<UMaterialExpressionCustom>(M,-400,0);
    Cloud->Description=TEXT("Spray");
    Cloud->OutputType=CMOT_Float3;
    Cloud->Code=FString::Printf(TEXT("float3 d=(Point.xyz-float3(%.1f,%.1f,%.1f))*.01;float3 p=d-TimeSec*float3(.5,-.45,.9);")
        TEXT("float n=.62+.25*sin(p.x*1.3+1.4*sin(p.y*.9))*sin(p.y*1.1+p.z*.8)+.13*sin(p.x*2.9-p.z*2.1+p.y*1.7);")
        TEXT("float away=length(d*float3(1,1,.85));return (.34*n*exp(-.44*away)*smoothstep(10.5,6.,away)).xxx;"),FallFoot.X,FallFoot.Y,FallFoot.Z);
    Cloud->Inputs.Reset();
    auto& At=Cloud->Inputs.AddDefaulted_GetRef();
    At.InputName=TEXT("Point");
    At.Input.Connect(0,Node<UMaterialExpressionWorldPosition>(M,-800,0));
    auto& When=Cloud->Inputs.AddDefaulted_GetRef();
    When.InputName=TEXT("TimeSec");
    When.Input.Connect(0,Node<UMaterialExpressionTime>(M,-800,200));
    D->SubsurfaceColor.Connect(0,Cloud);
    D->BaseColor.UseConstant=true;
    D->BaseColor.Constant=FColor(235,243,240);
    M->PostEditChange();
    Save(M);
    if (!Forest) return;
    auto* C=NewObject<UStaticMeshComponent>(Forest,TEXT("Spray"),RF_Transactional);
    C->SetMobility(EComponentMobility::Static);
    C->SetupAttachment(Forest->GetRootComponent());
    C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
    C->SetMaterial(0,M);
    C->SetRelativeLocation(FallFoot);
    C->SetRelativeScale3D(FVector(21));
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->SetCastShadow(false);
    C->bAffectDistanceFieldLighting=false;
    C->bAffectDynamicIndirectLighting=false;
    C->bVisibleInRayTracing=false;
    Forest->AddInstanceComponent(C);
    C->RegisterComponent();
    Forest->Falls=FallFoot;
}
