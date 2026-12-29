// Collapse a finished nest into a single instanced mesh. No approximation
// of the spline: use the same knots, roll, boundaries and slice calculation.
static bool Woven(APrimalForest& Forest)
{
    Forest.NestSize.Init(1.,Forest.Nests.Num());
    auto* Span=NewObject<USplineMeshComponent>();
    Span->SetForwardAxis(ESplineMeshAxis::X,false);
    Span->SetBoundaryMin(0.f,false);
    double Worst=0.;
    int Checked=0,Products=0;
    for (int Small=0;Small<2;++Small) for (int Kind=0;Kind<Forest.NestKinds.Num();++Kind)
    {
        int Site=Forest.Nests.IndexOfByPredicate([Kind](const FPrimalNest& S){return S.Kind==Kind;});
        if (Site==INDEX_NONE) return false;
        const auto& Group=Forest.NestKinds[Kind];
        const double Size=Small?.72:1.;
        const FString Name=FString::Printf(TEXT("SM_Woven_%d"),Kind+Small*Forest.NestKinds.Num());
        auto* Result=Generate<UStaticMesh>(Name);
        auto& Settings=Result->AddSourceModel().BuildSettings;
        Settings.bGenerateLightmapUVs=false;
        Settings.bUseFullPrecisionUVs=false;
        Settings.bRecomputeNormals=false;
        Settings.bRecomputeTangents=true;
        Settings.DistanceFieldResolutionScale=0.f;
        auto& Nanite=Result->GetNaniteSettings();
        Nanite.bEnabled=true;
        Nanite.PositionPrecision=5;
        Nanite.ShapePreservation=ENaniteShapePreservation::PreserveArea;
        auto* Target=Result->CreateMeshDescription(0);
        FStaticMeshAttributes(*Target).Register();
        FMeshDescriptionBuilder B;
        B.SetMeshDescription(Target);
        B.SetNumUVLayers(1);
        const FPolygonGroupID Slots[]={B.AppendPolygonGroup(TEXT("Wood")),B.AppendPolygonGroup(TEXT("Leaves"))};
        auto Append=[&](UStaticMesh* Mesh,bool Curved)
        {
            auto* Source=Mesh->GetMeshDescription(0);
            const FStaticMeshConstAttributes Attr(*Source);
            const auto Positions=Attr.GetVertexPositions();
            const auto Normals=Attr.GetVertexInstanceNormals();
            const auto Colors=Attr.GetVertexInstanceColors();
            const auto UVs=Attr.GetVertexInstanceUVs();
            if (Result->GetStaticMaterials().IsEmpty()) Result->GetStaticMaterials()=Mesh->GetStaticMaterials();
            TMap<FVertexID,FVertexID> Added;
            for (auto Tri:Source->Triangles().GetElementIDs())
            {
                const int Index=Source->GetTrianglePolygonGroup(Tri).GetValue();
                if (Index>1 || Result->GetMaterial(Index)!=Mesh->GetMaterial(Index)) return false;
                FVertexInstanceID Corners[3];
                int I=0;
                for (auto Old:Source->GetTriangleVertexInstances(Tri))
                {
                    const auto Id=Source->GetVertexInstanceVertex(Old);
                    FVector P(Positions[Id]),N(Normals[Old]);
                    if (Curved)
                    {
                        const auto Slice=Span->CalcSliceTransform(float(P.X));
                        P=Slice.TransformPosition(FVector(0.,P.Y,P.Z));
                        N=Slice.TransformVectorNoScale(N).GetSafeNormal();
                    }
                    else P*=Size;
                    auto* Found=Added.Find(Id);
                    const FVertexID V=Found?*Found:Added.Add(Id,B.AppendVertex(P));
                    const auto Corner=B.AppendInstance(V);
                    FVector Tangent,Other;
                    N.FindBestAxisVectors(Tangent,Other);
                    B.SetInstanceTangentSpace(Corner,N,Tangent,1.f);
                    B.SetInstanceColor(Corner,Colors[Old]);
                    B.SetInstanceUV(Corner,FVector2D(UVs[Old]));
                    Corners[I++]=Corner;
                }
                B.AppendTriangle(Corners[0],Corners[1],Corners[2],Slots[Index]);
            }
            return true;
        };
        for (int Branch=0;Branch<Forest.NestBranches;++Branch)
        {
            const auto& Sprig=Forest.Sprigs[Group.Sprigs[Branch]];
            const auto Frame=Forest.Nests[Site].Frame;
            Forest.Nests[Site].Frame=FTransform::Identity;
            Forest.NestSize[Site]=Size;
            const auto Local=Forest.Branch(Site,Branch,1.);
            Forest.Nests[Site].Frame=Frame;
            Span->SetBoundaryMax(Sprig.Long/3.f,false);
            for (int K=0;K<3;++K)
            {
                Span->SetStaticMesh(Sprig.Spans[K]);
                Forest.ShapeSpan(*Span,Local,K,FVector::ZeroVector,1.,false);
                if (!Append(Sprig.Spans[K],true)) return false;
                // Check centre and off-axis samples at every actual placed site.
                FVector Probe[5];
                for (int J=0;J<5;++J)
                    Probe[J]=Span->CalcSliceTransform(Sprig.Long*J/12.f).TransformPosition(FVector(0,1,2));
                for (int I=0;I<Forest.Nests.Num();++I) if (Forest.Nests[I].Kind==Kind)
                {
                    Forest.NestSize[I]=Size;
                    const auto& At=Forest.Nests[I].Frame;
                    Forest.ShapeSpan(*Span,Forest.Branch(I,Branch,1.),K,At.GetLocation(),At.GetScale3D().X,false);
                    for (int J=0;J<5;++J)
                    {
                        const auto Direct=Span->CalcSliceTransform(Sprig.Long*J/12.f).TransformPosition(FVector(0,1,2))+At.GetLocation();
                        Worst=FMath::Max(Worst,FVector::Dist(At.TransformPosition(Probe[J]),Direct));
                        ++Checked;
                    }
                }
            }
        }
        for (UStaticMesh* Lining:Group.Lining) if (!Append(Lining,false)) return false;
        if (Worst>.05) { UE_LOG(LogTemp,Error,TEXT("Woven placement differs %.4f cm"),Worst); return false; }
        Result->CommitMeshDescription(0);
        Result->Build(false);
        Save(Result);
        ++Products;
    }
    UE_LOG(LogTemp,Display,TEXT("FOREST woven meshes=%d span samples=%d maxErrorCm=%.6f"),Products,Checked,Worst);
    return Products==2*Forest.NestKinds.Num();
}

