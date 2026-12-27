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

double APrimalForest::HeightAt(FVector P) const
{
    return HeightOnGrid(P,Heights);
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
}

void APrimalForest::Query(FVector P, TArray<int32>& Out) const
{
    Out.Reset();
    FIntPoint C=Cell(P);
    for (int32 I=-1;I<=1;++I)
        for (int32 J=-1;J<=1;++J)
            if (auto* List=Grid.Find(C+FIntPoint(I,J))) Out.Append(*List);
}
