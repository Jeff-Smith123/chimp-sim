// Included by PrimalBakeCommandlet.cpp in the editor-only PrimalBake namespace.
// The coat of a chimp as single hairs: the hidden skin they grow on, the hairs
// of tools/chimp_strands.py, their material and the binding between them.
// PrimalHair.h says how the game uses them.

// The furred skin of the lighter mesh. Its muscles are morph targets.
USkeletalMesh* Follicles(const FString& Variant)
{
    const FString Western=TEXT("/Game/Primal/Character/Western/");
    auto* Full=LoadObject<USkeletalMesh>(nullptr,*(Western+TEXT("SK_")+Variant));
    if (!Full) UE_LOG(LogTemp,Fatal,TEXT("Import the full chimps first. Missing SK_%s"),*Variant);
    FReader R(*(TEXT("Intermediate/Western/")+Variant+TEXT("_light.bin")));
    FSkeletalMeshImportData Data;
    Data.bHasNormals=Data.bHasTangents=true;
    Data.NumTexCoords=1;
    const TArray<FVector3f> Bind=ReadBones(R,Data);
    R.Int();
    auto& Slot=Data.Materials.AddDefaulted_GetRef();
    // No material: this skin is never drawn, and the fur isn't made for morphs.
    Slot.MaterialImportName=R.Label();
    const auto Pos=R.Read<float>(), Norm=R.Read<float>();
    const auto Joints=R.Read<int32>();
    const auto Weight=R.Read<float>();
    const auto Tris=R.Read<int32>();
    const int Points=Pos.Num()/3;
    for (int I=0;I<Points;++I)
    {
        Data.Points.Add(FVector3f(ReadVec(&Pos[3*I])*100));
        Data.PointToRawMap.Add(I);
        for (int K=4*I;K<4*I+4;++K)
            if (Weight[K]>0) Data.Influences.Add({Weight[K],I,Joints[K]});
    }
    for (int I=0;I<Tris.Num();I+=3)
    {
        SkeletalMeshImportData::FTriangle F{};
        F.SmoothingGroups=1;
        for (int K=0;K<3;++K)
        {
            const int Index=Tris[I+2-K];
            auto& W=Data.Wedges.AddDefaulted_GetRef();
            W.VertexIndex=Index;
            W.Color=FColor::White;
            FVector N=ReadVec(&Norm[3*Index]).GetSafeNormal(), A, B;
            if (N.IsZero()) N=FVector::UpVector;
            N.FindBestAxisVectors(A,B);
            F.WedgeIndex[K]=Data.Wedges.Num()-1;
            F.TangentX[K]=FVector3f(A);
            F.TangentY[K]=FVector3f(B);
            F.TangentZ[K]=FVector3f(N);
        }
        Data.Faces.Add(F);
    }
    // A morph moves a point before the bones do. One set for each bone that a
    // muscle lies on keeps its push straight where the skin hangs on several.
    TArray<FVector> Rest;
    for (const FVector3f& P:Bind) Rest.Add(FVector(P));
    for (int M=0;M<PrimalMuscle::Count;++M)
    {
        const auto Seat=PrimalMuscle::Seat(M,Rest,[&](const FString& Name){
            return Data.RefBonesBinary.IndexOfByPredicate([&](const auto& B){ return B.Name==Name; }); });
        TMap<int,TArray<TPair<int,float>>> Shares;
        for (int I=0;I<Points;++I)
        {
            const double Share=PrimalMuscle::Share(M,Seat,FVector(Data.Points[I]));
            if (Share==0.) continue;
            for (int K=4*I;K<4*I+4;++K)
                if (Weight[K]>0) Shares.FindOrAdd(Joints[K]).Emplace(I,float(Share*Weight[K]));
        }
        for (const auto& Bone:Shares)
        {
            float Most=0;
            for (const auto& S:Bone.Value) Most=FMath::Max(Most,FMath::Abs(S.Value));
            // Less than a quarter of a centimetre, even at full tension.
            if (Most*PrimalMuscle::MuscleShapes[Seat.Kind].Peak<.25) continue;
            for (int Axis=0;Axis<3;++Axis)
            {
                Data.MorphTargetNames.Add(FString::Printf(TEXT("%d_%d_%d"),M,Bone.Key,Axis));
                auto& Moved=Data.MorphTargets.AddDefaulted_GetRef().Points;
                auto& Which=Data.MorphTargetModifiedPoints.AddDefaulted_GetRef();
                for (const auto& S:Bone.Value)
                {
                    Which.Add(S.Key);
                    Moved.Add(Data.Points[S.Key]);
                    Moved.Last()[Axis]+=S.Value;
                }
            }
        }
    }
    USkeletalMesh* S=Asset<USkeletalMesh>(TEXT("Character/Western/SK_")+Variant+TEXT("_skin"));
    S->PreEditChange(nullptr);
    S->InvalidateDeriveDataCacheGUID();
    S->GetImportedModel()->LODModels.Add(new FSkeletalMeshLODModel);
    SkeletalMeshImportUtils::ProcessImportMeshMaterials(S->GetMaterials(),Data);
    int Depth=0;
    if (!SkeletalMeshImportUtils::ProcessImportMeshSkeleton(nullptr,S->GetRefSkeleton(),Depth,Data))
        UE_LOG(LogTemp,Fatal,TEXT("Invalid Primal rig"));
    SkeletalMeshImportUtils::ProcessImportMeshInfluences(Data,S->GetPathName());
    S->SetImportedBounds(FBoxSphereBounds(FBox(FVector(-175,-125,-55),FVector(175,125,240))));
    auto& LOD=S->AddLODInfo();
    LOD.ReductionSettings.NumOfTrianglesPercentage=1;
    LOD.ReductionSettings.NumOfVertPercentage=1;
    LOD.BuildSettings.bRecomputeNormals=false;
    LOD.BuildSettings.bRecomputeTangents=false;
    LOD.BuildSettings.bUseHighPrecisionSkinWeights=true;
    LOD.BuildSettings.bRemoveDegenerates=false;
    // The game scales these by up to ten.
    LOD.BuildSettings.MorphThresholdPosition=.002f;
    LOD.SkinCacheUsage=ESkinCacheUsage::Enabled;
    BuildMesh(S,Data);
    S->SetSkeleton(Full->GetSkeleton());
    S->PostEditChange();
    FAssetCompilingManager::Get().FinishAllCompilation();
    int Filled=0;
    for (const UMorphTarget* Morph:S->GetMorphTargets()) Filled+=Morph && Morph->HasDataForLOD(0);
    UE_LOG(LogTemp,Display,TEXT("Primal: %s has %d points, and %d of %d morph targets are filled"),*S->GetName(),Points,Filled,Data.MorphTargetNames.Num());
    if (Filled!=Data.MorphTargetNames.Num()) return nullptr;
    Save(S);
    return S;
}

UMaterial* StrandMaterial()
{
    auto* M=Asset<UMaterial>(TEXT("Character/Western/M_Strands"));
    M->SetUsageByFlag(MATUSAGE_HairStrands,true);
    M->SetShadingModel(MSM_Hair);
    auto* D=M->GetEditorOnlyData();
    auto Knob=[M](const TCHAR* Name,float Value,int Y)
    {
        auto* P=Node<UMaterialExpressionScalarParameter>(M,-700,Y);
        P->ParameterName=Name;
        P->DefaultValue=Value;
        return P;
    };
    // The dye comes with the hairs. See tools/chimp_strands.py. The engine packs
    // its square root (GroomBuilder.cpp) and hands that out as it is.
    auto* Dye=Node<UMaterialExpressionCustom>(M,-360,0);
    Dye->Description=TEXT("Dye of each hair");
    Dye->OutputType=CMOT_Float3;
    Dye->Code=TEXT("float3 dye=Strand*Strand, dark=min(dye,float3(.0188,.0162,.0149)); return (dark+(dye-dark)*Grey)*Tint;");
    Dye->Inputs.SetNum(3);
    Dye->Inputs[0].InputName=TEXT("Strand");
    constexpr int BaseColor=7;
    Dye->Inputs[0].Input.Connect(BaseColor,Node<UMaterialExpressionHairAttributes>(M,-700,-200));
    Dye->Inputs[1].InputName=TEXT("Tint");
    Dye->Inputs[1].Input.Connect(0,Knob(TEXT("Tint"),.5f,0));
    Dye->Inputs[2].InputName=TEXT("Grey");
    Dye->Inputs[2].Input.Connect(0,Knob(TEXT("Grey"),.3f,-110));
    // The cards read the water from their vertices. Hairs have none, so each
    // finds the animated sites around it, with the falloff of CoatChart().
    auto* Water=Node<UMaterialExpressionCustom>(M,-1000,130);
    Water->Description=TEXT("Water carried by the hairs");
    Water->OutputType=CMOT_Float1;
    Water->Inputs.SetNum(2+PrimalCoat::Count);
    Water->Inputs[0].InputName=TEXT("Soaked");
    Water->Inputs[0].Input.Connect(0,Knob(TEXT("Soaked"),0.f,520));
    Water->Inputs[1].InputName=TEXT("Point");
    Water->Inputs[1].Input.Connect(0,Node<UMaterialExpressionWorldPosition>(M,-1400,130));
    FString Sites;
    for (int I=0;I<PrimalCoat::Count;++I)
    {
        auto* Site=Node<UMaterialExpressionVectorParameter>(M,-1400,300+I*205);
        // FName(TEXT("Site"),I+1) in PrimalHair.cpp.
        Site->ParameterName=FName(TEXT("Site"),I+1);
        Site->DefaultValue=FLinearColor(0,0,0,0);
        auto& Pin=Water->Inputs[2+I];
        Pin.InputName=FName(*FString::Printf(TEXT("S%d"),I));
        constexpr int RGBA=5;
        Pin.Input.Connect(RGBA,Site);
        Sites+=FString::Printf(TEXT("%sS%d"),I?TEXT(","):TEXT(""),I);
    }
    Water->Code=FString::Printf(TEXT("[branch] if (Soaked<.5) return 0.; float4 sites[%d]={%s}; float sum=0., all=0.; ")
        TEXT("for (int i=0;i<%d;++i) { float3 d=Point.xyz-sites[i].xyz; float w=dot(d,d)+36.; w=1e4/(w*w); sum+=w*sites[i].w; all+=w; } ")
        TEXT("return saturate(sum/all);"),PrimalCoat::Count,*Sites,PrimalCoat::Count);
    auto Damp=[&](int Y,const TCHAR* Code,UMaterialExpression* Dry,ECustomMaterialOutputType Type)
    {
        auto* C=Node<UMaterialExpressionCustom>(M,-160,Y);
        C->OutputType=Type;
        C->Code=Code;
        C->Inputs.SetNum(2);
        C->Inputs[0].InputName=TEXT("Dry");
        C->Inputs[0].Input.Connect(0,Dry);
        C->Inputs[1].InputName=TEXT("Damp");
        C->Inputs[1].Input.Connect(0,Water);
        return C;
    };
    // Wet fur is darker and shines in streaks.
    // The streaks come from the lower roughness. More Shine than this turned
    // the wet back silver, lighter than the dry one.
    D->BaseColor.Connect(0,Damp(0,TEXT("return Dry*(1.-.54*Damp);"),Dye,CMOT_Float3));
    D->Roughness.Connect(0,Damp(130,TEXT("return lerp(Dry,.3,Damp);"),Knob(TEXT("Rough"),.6f,130),CMOT_Float1));
    D->Specular.Connect(0,Damp(260,TEXT("return lerp(Dry,.08,Damp);"),Knob(TEXT("Shine"),.1f,260),CMOT_Float1));
    // For hair this pin is the light that shines through from behind. It made
    // cheeks and beard white.
    D->ClearCoat.Connect(0,Knob(TEXT("Through"),0.f,390));
    M->PostEditChange();
    Save(M);
    return M;
}

bool Strands(const FString& Variant,UMaterial* Look)
{
    USkeletalMesh* Skin=Follicles(Variant);
    if (!Skin) return false;
    FReader R(*(TEXT("Intermediate/Western/")+Variant+TEXT("_strands.bin")));
    const int Each=R.Int();
    const auto Pos=R.Read<float>(), Width=R.Read<float>(), Colour=R.Read<float>();
    R.Finish();
    const int Points=Width.Num(), Hairs=Points/Each;
    check(Pos.Num()==3*Points && Colour.Num()==3*Points && Hairs*Each==Points);
    FHairDescription Hair;
    Hair.InitializeVertices(Points);
    Hair.InitializeStrands(Hairs);
    Hair.VertexAttributes().RegisterAttribute<float>(HairAttribute::Vertex::Width);
    Hair.VertexAttributes().RegisterAttribute<FVector3f>(HairAttribute::Vertex::Color);
    auto At=Hair.VertexAttributes().GetAttributesRef<FVector3f>(HairAttribute::Vertex::Position);
    auto Thick=Hair.VertexAttributes().GetAttributesRef<float>(HairAttribute::Vertex::Width);
    auto Dye=Hair.VertexAttributes().GetAttributesRef<FVector3f>(HairAttribute::Vertex::Color);
    for (int I=0;I<Points;++I)
    {
        const FVertexID Id(I);
        At[Id]=FVector3f(ReadVec(&Pos[3*I])*100);
        Thick[Id]=Width[I];
        Dye[Id]=FVector3f(Colour[3*I],Colour[3*I+1],Colour[3*I+2]);
    }
    auto Length=Hair.StrandAttributes().GetAttributesRef<int>(HairAttribute::Strand::VertexCount);
    for (int I=0;I<Hairs;++I) Length[FStrandID(I)]=Each;

    auto* Groom=Asset<UGroomAsset>(TEXT("Character/Western/G_")+Variant);
    Groom->SetNumGroup(1);
    auto& Guides=Groom->GetHairGroupsInterpolation()[0].InterpolationSettings;
    Guides.GuideType=EGroomGuideType::Generated;
    Guides.HairToGuideDensity=.01f;
    Guides.InterpolationQuality=EHairInterpolationQuality::Low;
    auto& Levels=Groom->GetHairGroupsLOD()[0].LODs;
    Levels.Reset();
    // One level on the skin, without physics. Auto thins it with the distance.
    auto& Level=Levels.AddDefaulted_GetRef();
    Level.GeometryType=EGroomGeometryType::Strands;
    Level.BindingType=EGroomBindingType::Skinning;
    Level.Simulation=EGroomOverrideType::Disable;
    Level.GlobalInterpolation=EGroomOverrideType::Disable;
    auto* Mode=FindFProperty<FProperty>(UGroomAsset::StaticClass(),UGroomAsset::GetLODModeMemberName());
    check(Mode);
    *Mode->ContainerPtrToValuePtr<EGroomLODMode>(Groom)=EGroomLODMode::Auto;
    Groom->GetHairGroupsPhysics()[0].SolverSettings.EnableSimulation=false;
    Groom->SetEnableGlobalInterpolation(false);
    Groom->SetEnableSimulationCache(false);
    Groom->GetHairGroupsRendering()[0].MaterialSlotName=TEXT("Coat");
    auto& Slot=Groom->GetHairGroupsMaterials().AddDefaulted_GetRef();
    Slot.Material=Look;
    Slot.SlotName=TEXT("Coat");
    Groom->CommitHairDescription(MoveTemp(Hair),EHairDescriptionType::Source);
    if (!Groom->CacheDerivedDatas())
    {
        UE_LOG(LogTemp,Error,TEXT("Could not build the strands of %s"),*Variant);
        return false;
    }
    Save(Groom);

    auto* Binding=Asset<UGroomBindingAsset>(TEXT("Character/Western/B_")+Variant);
    Binding->SetGroomBindingType(EGroomBindingMeshType::SkeletalMesh);
    Binding->SetGroom(Groom);
    Binding->SetTargetSkeletalMesh(Skin);
    Binding->SetNumInterpolationPoints(100);
    Binding->SetMatchingSection(0);
    Binding->Build();
    FAssetCompilingManager::Get().FinishAllCompilation();
    if (!Binding->IsValid())
    {
        UE_LOG(LogTemp,Error,TEXT("Could not bind the strands of %s"),*Variant);
        return false;
    }
    Save(Binding);
    UE_LOG(LogTemp,Display,TEXT("Primal: %s has %d strands of %d points"),*Variant,Hairs,Each);
    return true;
}
