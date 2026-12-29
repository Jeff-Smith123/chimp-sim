// Editor only. Build coarse versions of the procedural cards, keeping every
// individual leaf, its atlas rectangle and the order of the triangles.
struct FCoverPoint
{
    FVector P,N;
    FVector2f UV;
    FVector4f Color;
};

struct FCoverMesh
{
    TArray<FCoverPoint> Points;
    TArray<FIntVector> Faces;
    double Residual=0., Raw=0., Worst=0.;
    int Samples=0;
    void Error(FVector Before,FVector After)
    {
        ++Samples;
        Raw+=Before.SizeSquared();
        Residual+=After.SizeSquared();
        Worst=FMath::Max(Worst,After.Size());
    }

    bool Read(const FMeshDescription& Source)
    {
        const FStaticMeshConstAttributes Data(Source);
        const auto Pos=Data.GetVertexPositions();
        const auto Normal=Data.GetVertexInstanceNormals();
        const auto UV=Data.GetVertexInstanceUVs();
        const auto Colors=Data.GetVertexInstanceColors();
        if (Source.PolygonGroups().Num()!=1 || UV.GetNumChannels()!=1) return false;
        Points.SetNum(Source.Vertices().Num());
        for (auto Face:Source.Triangles().GetElementIDs())
        {
            int Ids[3],I=0;
            for (auto Corner:Source.GetTriangleVertexInstances(Face))
            {
                const FVertexID Id=Source.GetVertexInstanceVertex(Corner);
                if (!Points.IsValidIndex(Id.GetValue())) return false;
                Ids[I++]=Id.GetValue();
                Points[Id.GetValue()]={FVector(Pos[Id]),FVector(Normal[Corner]),UV[Corner],Colors[Corner]};
            }
            Faces.Emplace(Ids[0],Ids[1],Ids[2]);
        }
        return true;
    }

    void Write(UStaticMesh& Mesh,int Level,float Distance)
    {
        auto& Model=Mesh.GetSourceModel(Level);
        Model.BuildSettings=Mesh.GetSourceModel(0).BuildSettings;
        // HISM screen thresholds use the projected diameter. 2.6 is the
        // vertical projection at the follow camera's usual 16:9 field of view.
        Model.ScreenSize.Default=FMath::Min(.95f,2.6f*float(Mesh.GetBounds().SphereRadius)/Distance);
        auto* Target=Mesh.CreateMeshDescription(Level);
        FStaticMeshAttributes(*Target).Register();
        FMeshDescriptionBuilder B;
        B.SetMeshDescription(Target);
        B.SetNumUVLayers(1);
        auto Slot=B.AppendPolygonGroup(Mesh.GetStaticMaterials()[0].ImportedMaterialSlotName);
        for (auto& V:Points) B.AppendVertex(V.P);
        for (auto& Face:Faces)
        {
            FVertexInstanceID Corners[3];
            for (int J=0;J<3;++J)
            {
                const auto& V=Points[Face[J]];
                const auto Id=B.AppendInstance(FVertexID(Face[J]));
                FVector T,Side;
                V.N.FindBestAxisVectors(T,Side);
                B.SetInstanceTangentSpace(Id,V.N,T,1);
                B.SetInstanceColor(Id,V.Color);
                B.SetInstanceUV(Id,FVector2D(V.UV));
                Corners[J]=Id;
            }
            B.AppendTriangle(Corners[0],Corners[1],Corners[2],Slot);
        }
        Mesh.CommitMeshDescription(Level);
    }

    bool Duff(const FCoverMesh& Src,bool Fan)
    {
        // A fallen leaf in tools/valley.py is a curled 3 by 3 grid. Four
        // triangles retain the middle crease. At distance a quad suffices.
        if (Src.Points.Num()%9 || Src.Faces.Num()*9!=Src.Points.Num()*8) return false;
        for (int A=0;A<Src.Points.Num();A+=9)
        {
            const FCoverPoint* V=&Src.Points[A];
            const int B=Points.Num();
            for (int I:{0,2,8,6}) Points.Add(V[I]);
            FVector Delta[9]{};
            for (int I:{1,7}) Delta[I]=V[I].P-(V[I-1].P+V[I+1].P)*.5;
            for (int I:{3,5}) Delta[I]=V[I].P-(V[I-3].P+V[I+3].P)*.5;
            if (Fan)
            {
                Points.Add(V[4]);
                for (int K=0;K<4;++K) Faces.Emplace(B+K,B+(K+1)%4,B+4);
            }
            else
            {
                const FVector Left=V[4].P-(V[0].P+V[8].P)*.5;
                const FVector Right=V[4].P-(V[2].P+V[6].P)*.5;
                if (Left.SizeSquared()<Right.SizeSquared())
                {
                    Delta[4]=Left;
                    Faces.Emplace(B,B+1,B+2); Faces.Emplace(B+2,B+3,B);
                }
                else
                {
                    Delta[4]=Right;
                    Faces.Emplace(B,B+1,B+3); Faces.Emplace(B+1,B+2,B+3);
                }
            }
            // The four corners of a cupped leaf all float above its middle.
            // Fit the mean error over the original nine samples, per leaf.
            FVector Shift=FVector::ZeroVector;
            for (FVector D:Delta) Shift+=D/9.;
            for (int I=B;I<Points.Num();++I) Points[I].P+=Shift;
            for (FVector D:Delta) Error(D,D-Shift);
        }
        return true;
    }

    bool Blades(const FCoverMesh& Src)
    {
        // Two vertices per row. Never join different leaves or discard a tip.
        // Retain one extra row if skipping it would visibly unbend a blade.
        int I=0;
        for (int A=0;A<Src.Points.Num();)
        {
            int End=A;
            while (I+1<Src.Faces.Num() && Src.Faces[I]==FIntVector(End+1,End+2,End) &&
                Src.Faces[I+1]==FIntVector(End+3,End+2,End+1)) { End+=2; I+=2; }
            if (End==A || End+1>=Src.Points.Num()) return false;
            Points.Add(Src.Points[A]); Points.Add(Src.Points[A+1]);
            int Row=A;
            while (Row<End)
            {
                const int B=Points.Num()-2;
                int Step=2;
                if (Row+4<=End)
                {
                    const FVector Delta=Src.Points[Row+2].P-(Src.Points[Row].P+Src.Points[Row+4].P)*.5;
                    if (Delta.Size()<=4.) { Step=4; Error(Delta,Delta); }
                }
                Row+=Step;
                Points.Add(Src.Points[Row]); Points.Add(Src.Points[Row+1]);
                Faces.Emplace(B+1,B+2,B); Faces.Emplace(B+3,B+2,B+1);
            }
            A=End+2;
        }
        return I==Src.Faces.Num() && Faces.Num()<Src.Faces.Num();
    }
};

static void Cover(const FGroups& Groups,bool Virtual)
{
    // The botany sheet is 2048 square. Keep floats on tiled or outlying
    // coordinates whose half-precision error exceeds half a texel.
    constexpr float MaxUV=.5f/2048.f;
    int32 Packed=0,Levels=0;
    int64 Full=0,Middle=0,Far=0;
    double Fit[2]{},Raw[2]{},Worst[2]{};
    int Num[2]{};
    TSet<UMaterial*> Updated;
    for (auto* Group:Groups)
    {
        UStaticMesh* Mesh=Group->GetStaticMesh();
        if (!Mesh) continue;
        const FString Name=Mesh->GetName();
        const bool Duff=Name.StartsWith(TEXT("SM_duff_"));
        const bool Blade=Name.StartsWith(TEXT("SM_grass_")) || Name.StartsWith(TEXT("SM_shoot_")) || Name.StartsWith(TEXT("SM_palm_"));
        if (!Duff && !Blade && !Name.StartsWith(TEXT("SM_litter_")) && !Name.StartsWith(TEXT("SM_tuft_")) &&
            !Name.StartsWith(TEXT("SM_creeper_"))) continue;
        FCoverMesh High,Mid,Low;
        const auto* Source=Mesh->GetMeshDescription(0);
        if (!Source || !High.Read(*Source)) continue;
        if (High.Points.ContainsByPredicate([](const FCoverPoint& V){ return (V.UV-FVector2f(FVector2DHalf(V.UV))).GetAbsMax()>MaxUV; })) continue;
        const bool Fan=Duff && Mid.Duff(High,true) && Low.Duff(High,false);
        const bool Strip=Blade && Mid.Blades(High);
        auto& Settings=Mesh->GetSourceModel(0).BuildSettings;
        Settings.bUseFullPrecisionUVs=false;
        Settings.bUseBackwardsCompatibleF16TruncUVs=false;
        ++Packed;
        const bool Dense=Duff || Name.StartsWith(TEXT("SM_litter_")) || Name.StartsWith(TEXT("SM_shoot_"));
        auto& Nanite=Mesh->GetNaniteSettings();
        Nanite.bEnabled=Virtual && Dense;
        if (Nanite.bEnabled)
        {
            UMaterial* Material=Mesh->GetMaterial(0)->GetMaterial();
            if (!Updated.Contains(Material))
            {
                Material->SetUsageByFlag(MATUSAGE_Nanite,true);
                Material->PostEditChange();
                Save(Material);
                Updated.Add(Material);
            }
            Nanite.PositionPrecision=5;
            Nanite.ShapePreservation=ENaniteShapePreservation::PreserveArea;
            Nanite.FallbackRelativeError=0.f;
        }
        if (Fan || Strip)
        {
            Mesh->SetNumSourceModels(Fan?3:2);
            Mesh->SetAutoComputeLODScreenSize(false);
            Mesh->GetSourceModel(0).ScreenSize.Default=1.f;
            Mid.Write(*Mesh,1,Fan?610.f:Name.StartsWith(TEXT("SM_palm_"))?2550.f:1380.f);
            if (Fan) Low.Write(*Mesh,2,1030.f);
            ++Levels;
            const int64 N=Group->GetInstanceCount();
            Full+=N*High.Faces.Num(); Middle+=N*Mid.Faces.Num(); Far+=N*(Fan?Low:Mid).Faces.Num();
            if (Fan) for (int I=0;I<2;++I)
            {
                auto& L=I?Low:Mid;
                Raw[I]+=L.Raw; Fit[I]+=L.Residual; Num[I]+=L.Samples;
                Worst[I]=FMath::Max(Worst[I],L.Worst);
            }
        }
        Mesh->Build(false);
        Save(Mesh);
    }
    UE_LOG(LogTemp,Display,TEXT("FOREST cover packed=%d LODMeshes=%d weighted triangles=%lld/%lld/%lld"),Packed,Levels,Full,Middle,Far);
    for (int I=0;I<2;++I) if (Num[I])
        UE_LOG(LogTemp,Display,TEXT("FOREST leaf LOD%d original samples=%d rawRMS=%.4f fittedRMS=%.4f maxErrorCm=%.4f"),
            I+1,Num[I],FMath::Sqrt(Raw[I]/Num[I]),FMath::Sqrt(Fit[I]/Num[I]),Worst[I]);
}

