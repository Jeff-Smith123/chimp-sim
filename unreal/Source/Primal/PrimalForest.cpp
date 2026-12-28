#include "PrimalForest.h"
#include "Components/SceneComponent.h"

APrimalForest::APrimalForest()
{
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Forest"));
    RootComponent->SetMobility(EComponentMobility::Static);
}

// Source grid is +Z forward, +Y up, in metres. All game-space values are UE centimetres.
static double HeightOnGrid(FVector P,const TArray<float>& Heights)
{
    double U = FMath::Clamp(128-P.Y/150,0.,255.99999);
    double V = FMath::Clamp(128+P.X/150,0.,255.99999);
    int32 I = int(U)+257*int(V);
    U -= int(U);
    V -= int(V);
    if (U+V<=1) return Heights[I]*(1-U-V) + Heights[I+1]*U + Heights[I+257]*V;
    return Heights[I+258]*(U+V-1) + Heights[I+1]*(1-V) + Heights[I+257]*(1-U);
}

double APrimalForest::SoilAt(FVector P) const
{
    return HeightOnGrid(P,Heights);
}

double APrimalForest::HeightAt(FVector P) const
{
    const double Soil=SoilAt(P);
    if (Perched==INDEX_NONE) return Soil;
    const FPerch On=OnLimb(Perched,P);
    return On && On.Aside<On.Radius*1.05?FMath::Max(Soil,On.Top):Soil;
}

APrimalForest::FPerch APrimalForest::OnLimb(int32 Limb,FVector P) const
{
    FPerch Out;
    if (!Lines.IsValidIndex(Limb)) return Out;
    const auto& Line=Lines[Limb];
    double Nearest=1.e12, Travel=0;
    for (int I=0;I+1<Line.Num();++I)
    {
        const FVector A(Line[I].X,Line[I].Y,Line[I].Z), B(Line[I+1].X,Line[I+1].Y,Line[I+1].Z);
        const FVector Way=B-A;
        const double Flat=Way.Size2D();
        if (Flat<.01) continue;
        const double T=FMath::Clamp(((P.X-A.X)*Way.X+(P.Y-A.Y)*Way.Y)/(Flat*Flat),0.,1.);
        const FVector M=A+Way*T;
        const double Aside=FVector::Dist2D(M,P);
        if (Aside<Nearest)
        {
            Nearest=Aside;
            Out.Limb=Limb;
            Out.Middle=M;
            Out.Along=FVector(Way.X/Flat,Way.Y/Flat,0);
            Out.Radius=FMath::Lerp(double(Line[I].W),double(Line[I+1].W),T);
            Out.Aside=Aside;
            Out.Travel=Travel+T*Flat;
            // A vertical line cuts a sloping limb in a longer ellipse.
            const double Edge=FMath::Min(Aside,Out.Radius*.86);
            Out.Top=M.Z+FMath::Sqrt(Out.Radius*Out.Radius-Edge*Edge)*Way.Size()/Flat;
        }
        Travel+=Flat;
    }
    Out.Length=Travel;
    return Out;
}

void APrimalForest::LimbsNear(FVector P,double Range,TArray<int32>& Out) const
{
    Out.Reset();
    const FIntPoint A=Cell(P-FVector(Range,Range,0)), B=Cell(P+FVector(Range,Range,0));
    for (int X=A.X;X<=B.X;++X)
        for (int Y=A.Y;Y<=B.Y;++Y)
            if (auto* List=LimbGrid.Find(FIntPoint(X,Y)))
                for (int32 I:*List) Out.AddUnique(I);
}

APrimalForest::FPerch APrimalForest::LimbUnder(FVector P,double Lowest,double Highest,double Margin) const
{
    FPerch Best;
    if (auto* List=LimbGrid.Find(Cell(P)))
        for (int32 I:*List)
        {
            const FPerch On=OnLimb(I,P);
            if (On && On.Aside<=On.Radius+Margin && On.Top>=Lowest && On.Top<=Highest && (!Best || On.Top>Best.Top)) Best=On;
        }
    return Best;
}

FVector APrimalForest::Narrow(FVector P,double Share) const
{
    if (Perched==INDEX_NONE) return P;
    const FPerch On=OnLimb(Perched,P);
    const double Most=On.Radius*Share;
    if (!On || On.Aside<=Most) return P;
    const FVector In=On.Middle+(P-On.Middle).GetSafeNormal2D()*Most;
    return FVector(In.X,In.Y,P.Z);
}

double APrimalForest::River(FVector P) const
{
    const float CellLevel=Water[FMath::Clamp(int(128-P.Y/150),0,255)+256*FMath::Clamp(int(128+P.X/150),0,255)];
    // The source cells mark the channel boundary. Their individual height
    // samples can jump at a seam, unlike the visible continuous triangles.
    return CellLevel<-99999.f || WaterSurface.Num()!=257*257 ? CellLevel : HeightOnGrid(P,WaterSurface);
}

double APrimalForest::BarkRadius(int32 Tree,FVector Outward,double WorldZ) const
{
    const auto& Tr=Trees[Tree];
    if (!Boles.IsValidIndex(Tr.Profile)) return Tr.Radius;
    const auto& Bole=Boles[Tr.Profile];
    const auto& Points=Bole.Rings;
    const int Stride=Bole.Columns;
    const FVector Scale=Tr.Instance.GetScale3D();
    const double Z=(WorldZ-Tr.Base.Z)/Scale.Z;
    if (!Stride || Points.Num()<2*Stride || Z<Points[0].Z || Z>Points.Last().Z) return Tr.Radius;
    const FVector D=Tr.Instance.InverseTransformVectorNoScale(Outward);
    int Row=0;
    while (Row+2*Stride<Points.Num() && Points[Row+Stride].Z<Z) Row+=Stride;
    const double T=(Z-Points[Row].Z)/(Points[Row+Stride].Z-Points[Row].Z);
    auto Slice=[&](int A,int B){
        return FMath::Lerp(FVector(Points[Row+A]),FVector(Points[Row+Stride+B]),T);
    };
    // Intersect both triangles in the strip. Follow the same diagonal
    // as Model.grid so that sharp flutes do not become a smooth cylinder.
    auto Hit=[&](const FVector& A,const FVector& B){
        const double U=A.X*D.Y-A.Y*D.X, V=B.X*D.Y-B.Y*D.X;
        // A radial ray can coincide with the duplicated first/last
        // column. Roundoff may put the endpoints on opposite sides of
        // this seam, even for a point taken directly from the mesh.
        if (FMath::Abs(U)<1.e-6) return A|D;
        if (FMath::Abs(V)<1.e-6) return B|D;
        if (U*V>0.) return 0.;
        return FMath::Lerp(A,B,U/(U-V))|D;
    };
    FVector A=Slice(0,0);
    for (int K=0;K<Stride-1;++K)
    {
        const FVector M=Slice(K+1,K), B=Slice(K+1,K+1);
        const double Distance=FMath::Max(Hit(A,M),Hit(M,B));
        if (Distance>0.) return Distance*Scale.X;
        A=B;
    }
    return Tr.Radius;
}

FVector APrimalForest::BarkNormal(int32 Tree,FVector Outward,double WorldZ,double HalfWidth) const
{
    // Fit a tangent across the width of the palm or sole. Sharp changes in
    // individual triangle normals should not rotate the entire wrist.
    const double Arc=FMath::RadiansToDegrees(FMath::Min(.38,HalfWidth/Trees[Tree].Radius));
    const FVector L=Outward.RotateAngleAxis(-Arc,FVector::UpVector);
    const FVector R=Outward.RotateAngleAxis( Arc,FVector::UpVector);
    const FVector Across=R*BarkRadius(Tree,R,WorldZ)-L*BarkRadius(Tree,L,WorldZ);
    const double DZ=HalfWidth*1.45;
    const double DR=BarkRadius(Tree,Outward,WorldZ+DZ)-BarkRadius(Tree,Outward,WorldZ-DZ);
    const FVector Up=FVector(0,0,2.*DZ)+Outward*DR;
    const FVector Normal=(Across^Up).GetSafeNormal(UE_SMALL_NUMBER,Outward);
    return FMath::Lerp(Outward,Normal,.90).GetSafeNormal();
}

FVector APrimalForest::Gradient(FVector P) const
{
    FVector X(50,0,0), Y(0,50,0);
    return FVector(HeightAt(P+X)-HeightAt(P-X),HeightAt(P+Y)-HeightAt(P-Y),0)*0.01;
}

FIntPoint APrimalForest::Cell(FVector P)
{
    return FIntPoint(FMath::FloorToInt(P.X/1000),FMath::FloorToInt(P.Y/1000));
}

void APrimalForest::IndexTrees()
{
    Grid.Reset();
    for (int32 I=0; I<Trees.Num(); ++I) Grid.FindOrAdd(Cell(Trees[I].Base)).Add(I);
    LimbGrid.Reset();
    Lines.Reset();
    Lines.SetNum(Limbs.Num());
    for (int32 I=0; I<Limbs.Num(); ++I)
    {
        const auto& L=Limbs[I];
        if (!Boughs.IsValidIndex(L.Bough)) continue;
        const double Size=L.Instance.GetScale3D().X;
        for (const auto& Q:Boughs[L.Bough].Line)
        {
            const FVector W=L.Instance.TransformPosition(FVector(Q.X,Q.Y,Q.Z));
            Lines[I].Add(FVector4(W.X,W.Y,W.Z,Q.W*Size));
            // Up to a metre beside the bark still finds the limb.
            for (int X=-1;X<=1;++X) for (int Y=-1;Y<=1;++Y)
                LimbGrid.FindOrAdd(Cell(W+FVector(X,Y,0)*(100+Q.W*Size))).AddUnique(I);
        }
    }
}

void APrimalForest::Query(FVector P, TArray<int32>& Out) const
{
    Out.Reset();
    FIntPoint C=Cell(P);
    for (int32 I=-1;I<=1;++I)
        for (int32 J=-1;J<=1;++J)
            if (auto* List=Grid.Find(C+FIntPoint(I,J))) Out.Append(*List);
}
