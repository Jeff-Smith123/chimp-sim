// Static diffuse skylight for the floor and understory. Trace a cosine
// hemisphere through the tree meshes and the heightfield. A sky-facing leaf
// reflects more light than an equally green leaf buried in the lower crown.
// Keep the sun, moving shadows and character lighting separate.
namespace Bounce
{
constexpr int Width=512, Grid=256, Depth=72, Rays=48;
constexpr float Span=38400.f, Step=Span/Grid;

struct FCell
{
    float Wood=0,Leaf=0;
    FVector3f Return=FVector3f::ZeroVector;
    float Transmission=1;
};

struct FVolume
{
    TArray<FCell> Cells;
    TArray<float> Heights;
    float Minimum=FLT_MAX, Maximum=-FLT_MAX;
    int Sources=0;

    int Index(int X,int Y,int Z) const {return (Z*Grid+Y)*Grid+X;}
    int XY(double P) const {return FMath::FloorToInt(P/Step+Grid*.5);}
    int Layer(double P) const {return FMath::FloorToInt((P-Minimum)/Step);}

    void Rasterize(APrimalForest& Forest,const FGroups& Groups)
    {
        for (float Z:Forest.Heights) {Minimum=FMath::Min(Minimum,Z); Maximum=FMath::Max(Maximum,Z);}
        Cells.SetNum(Grid*Grid*Depth);
        Heights.SetNum(Grid*Grid);
        for (int Y=0;Y<Grid;++Y) for (int X=0;X<Grid;++X)
            Heights[Y*Grid+X]=Forest.HeightAt(FVector((X+.5)*Step-Span*.5,(Y+.5)*Step-Span*.5,0));
        for (auto* Group:Groups)
        {
            UStaticMesh* Mesh=Group->GetStaticMesh();
            if (!Mesh) continue;
            const FString Name=Mesh->GetName();
            const bool Leaf=Name.Contains(TEXT("_leaves_")) || Name.StartsWith(TEXT("SM_figleaf_"));
            const bool Wood=Name.Contains(TEXT("_trunk_")) || Name.Contains(TEXT("_branch_")) ||
                Name.StartsWith(TEXT("SM_trunk_")) || Name.StartsWith(TEXT("SM_bough_")) || Name.StartsWith(TEXT("SM_figwood_"));
            if (!Leaf && !Wood) continue;
            if (Mesh->GetBounds().BoxExtent.GetMax()<120.) continue;
            const auto* Data=Mesh->GetMeshDescription(0);
            if (!Data) continue;
            const auto Pos=FStaticMeshConstAttributes(*Data).GetVertexPositions();
            // Coalesce triangle area locally before stamping repeated crowns.
            TMap<FIntVector,float> Areas;
            constexpr float Pitch=Step*.25f;
            for (auto Face:Data->Triangles().GetElementIDs())
            {
                const auto V=Data->GetTriangleVertices(Face);
                const FVector3f A=Pos[V[0]],B=Pos[V[1]],C=Pos[V[2]];
                const FVector3f P=(A+B+C)/(3.f*Pitch);
                const FIntVector Key(FMath::RoundToInt(P.X),FMath::RoundToInt(P.Y),FMath::RoundToInt(P.Z));
                Areas.FindOrAdd(Key)+=((B-A)^(C-A)).Size()*.5f/(Step*Step);
            }
            for (int I=0;I<Group->GetInstanceCount();++I)
            {
                FTransform T;
                if (!Group->GetInstanceTransform(I,T,true)) continue;
                const FVector S=T.GetScale3D().GetAbs();
                const float AreaScale=float(S.X*S.Y+S.Y*S.Z+S.Z*S.X)/3.f;
                ++Sources;
                for (const auto& Pair:Areas)
                {
                    const FVector P=T.TransformPosition(FVector(Pair.Key)*Pitch);
                    const int X=XY(P.X),Y=XY(P.Y),Z=Layer(P.Z);
                    if (uint32(X)>=Grid || uint32(Y)>=Grid || uint32(Z)>=Depth) continue;
                    auto& Cell=Cells[Index(X,Y,Z)];
                    // Projected surface area, including gaps in leaf cards.
                    (Leaf?Cell.Leaf:Cell.Wood)+=Pair.Value*AreaScale*(Leaf?.32f:.5f);
                }
            }
        }
        for (int I=0;I<Grid*Grid;++I)
        {
            float Light=1.f;
            for (int Z=Depth-1;Z>=0;--Z)
            {
                auto& Cell=Cells[Z*Grid*Grid+I];
                const float Area=Cell.Wood+Cell.Leaf;
                if (Area<.0001f) continue;
                Cell.Transmission=FMath::Exp(-Area);
                const FVector3f Albedo=(FVector3f(.18f,.11f,.055f)*Cell.Wood+FVector3f(.12f,.25f,.065f)*Cell.Leaf)/Area;
                Cell.Return=Albedo*((.22f+.78f*Light)*(1.f-Cell.Transmission));
                Light*=Cell.Transmission;
            }
        }
    }

    FVector3f Trace(FVector3f P,FVector3f D) const
    {
        float Power=1;
        FVector3f Color=FVector3f::ZeroVector;
        for (int I=0;I<44 && Power>.01f;++I)
        {
            P+=D;
            const int X=XY(P.X),Y=XY(P.Y),Z=Layer(P.Z);
            if (uint32(X)>=Grid || uint32(Y)>=Grid || uint32(Z)>=Depth) break;
            if (P.Z<Heights[Y*Grid+X]) return Color+Power*FVector3f(.12f,.083f,.041f);
            const auto& Voxel=Cells[Index(X,Y,Z)];
            Color+=Power*Voxel.Return;
            Power*=Voxel.Transmission;
        }
        return Color+Power*FVector3f(.74f,.87f,1.f);
    }

    UTexture2D* Bake(APrimalForest& Forest) const
    {
        TArray<FColor> Map;
        Map.SetNumUninitialized(Width*Width);
        FVector3f Directions[Rays];
        for (int K=0;K<Rays;++K)
        {
            const float T=(K+.5f)/Rays, A=2.39996323f*K;
            Directions[K]=Step*FVector3f(FMath::Sqrt(T)*FMath::Cos(A),FMath::Sqrt(T)*FMath::Sin(A),FMath::Sqrt(1.f-T));
        }
        ParallelFor(Width,[&](int Y)
        {
            for (int X=0;X<Width;++X)
            {
                FVector3f P((X+.5f)*Span/Width-Span*.5f,(Y+.5f)*Span/Width-Span*.5f,0.f);
                const float Ground=Forest.HeightAt(FVector(P));
                P.Z=Ground+65.f;
                FVector3f Radiance=FVector3f::ZeroVector;
                for (const auto& D:Directions) Radiance+=Trace(P,D);
                Radiance/=float(Rays);
                Map[Y*Width+X]=FLinearColor(Radiance.X,Radiance.Y,Radiance.Z,(Ground-Minimum)/(Maximum-Minimum)).ToFColor(false);
            }
        });
        int Low=255,High=0;
        double Mean=0.;
        for (auto C:Map) { Low=FMath::Min(Low,int(C.G)); High=FMath::Max(High,int(C.G)); Mean+=C.G; }
        UE_LOG(LogTemp,Display,TEXT("FOREST skylight casters=%d rays=%d range=%d..%d mean=%.2f height=%.1f..%.1f"),
            Sources,Width*Width*Rays,Low,High,Mean/Map.Num(),Minimum,Maximum);
        if (!Sources || High-Low<15) return nullptr;
        auto* T=Generate<UTexture2D>(TEXT("T_CanopyIrradiance"));
        T->Source.Init(Width,Width,1,1,TSF_BGRA8,reinterpret_cast<const uint8*>(Map.GetData()));
        T->SRGB=false;
        T->CompressionSettings=TC_BC7;
        T->AddressX=T->AddressY=TA_Clamp;
        T->MipGenSettings=TMGS_SimpleAverage;
        T->PostEditChange();
        Save(T);
        return T;
    }
};

static bool Materials(APrimalForest& Forest,const FGroups& Groups)
{
    FVolume Volume;
    Volume.Rasterize(Forest,Groups);
    auto* Light=Volume.Bake(Forest);
    if (!Light) return false;
    TArray<UStaticMeshComponent*> Components;
    Forest.GetComponents(Components);
    TSet<UMaterial*> Used;
    for (auto* Component:Components)
    {
        auto* Original=Component->GetMaterial(0);
        if (!Original || !ForestLight::Receives(Original->GetFName())) continue;
        UMaterial* Parent=Original->GetMaterial();
        if (Used.Contains(Parent)) continue;
        Used.Add(Parent);
        auto* M=Generate<UMaterial>(TEXT("Baked_")+Parent->GetName(),Parent);
        auto* D=M->GetEditorOnlyData();
        if (D->EmissiveColor.Expression || !D->BaseColor.Expression) return false;
        auto* World=Expression<UMaterialExpressionWorldPosition>(M,-1830,4600);
        World->WorldPositionShaderOffset=WPT_ExcludeAllShaderOffsets;
        auto* UV=Expression<UMaterialExpressionCustom>(M,-1550,4600);
        UV->Inputs.Reset();
        UV->Code=TEXT("return Point.xy/38400.+.5;");
        UV->OutputType=CMOT_Float2;
        Pin(UV,TEXT("Point"),World);
        auto* Sample=Expression<UMaterialExpressionTextureSample>(M,-1260,4590);
        Sample->Texture=Light;
        Sample->SamplerType=SAMPLERTYPE_LinearColor;
        Sample->SamplerSource=SSM_Clamp_WorldGroupSettings;
        Sample->Coordinates.Connect(0,UV);
        auto* Strength=Expression<UMaterialExpressionScalarParameter>(M,-1260,4900);
        Strength->ParameterName=TEXT("CanopyEnergy");
        Strength->DefaultValue=0.f;
        auto* Lit=Expression<UMaterialExpressionCustom>(M,-810,4610);
        Lit->Inputs.Reset();
        Lit->OutputType=CMOT_Float3;
        Lit->Description=TEXT("Diffuse sky and first bounce above the soil");
        Lit->Code=FString::Printf(TEXT("float ground=Height*%.5f+(%.5f);float height=smoothstep(180.,1450.,Point.z-ground);")
            TEXT("float3 incoming=lerp(Radiance,float3(.74,.87,1.),height);return max(Reflectance,0.)*incoming*(.45+.55*saturate(Normal.z))*Energy;"),
            Volume.Maximum-Volume.Minimum,Volume.Minimum);
        Pin(Lit,TEXT("Point"),World);
        Pin(Lit,TEXT("Height"),Sample,4);
        Pin(Lit,TEXT("Radiance"),Sample);
        Pin(Lit,TEXT("Normal"),Expression<UMaterialExpressionPixelNormalWS>(M,-1260,5120));
        Pin(Lit,TEXT("Energy"),Strength);
        Pin(Lit,TEXT("Reflectance"),D->BaseColor.Expression,D->BaseColor.OutputIndex);
        D->EmissiveColor.Connect(0,Lit);
        M->PostEditChange();
        Save(M);
    }
    UE_LOG(LogTemp,Display,TEXT("FOREST baked receivers=%d"),Used.Num());
    return !Used.IsEmpty();
}
}

