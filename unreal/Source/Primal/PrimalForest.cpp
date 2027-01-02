#include "PrimalForest.h"
#include "Components/SceneComponent.h"

APrimalForest::APrimalForest()
{
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Forest"));
    RootComponent->SetMobility(EComponentMobility::Static);
}

// Source grid is +Z forward, +Y up, in metres. All game-space values are UE centimetres.
// The soil has a point every half metre, the water one every metre and a half.
static double HeightOnGrid(FVector P,const TArray<float>& Heights)
{
    const int N=Heights.Num()==257*257?256:768;
    const double Cell=38400./N;
    double U = FMath::Clamp(N/2-P.Y/Cell,0.,N-.00001);
    double V = FMath::Clamp(N/2+P.X/Cell,0.,N-.00001);
    const int32 Row=N+1, I = int(U)+Row*int(V);
    U -= int(U);
    V -= int(V);
    if (U+V<=1) return Heights[I]*(1-U-V) + Heights[I+1]*U + Heights[I+Row]*V;
    return Heights[I+Row+1]*(U+V-1) + Heights[I+1]*(1-V) + Heights[I+Row]*(1-U);
}

double APrimalForest::HeightAt(FVector P) const
{
    return HeightOnGrid(P,Heights);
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

APrimalForest::FPerch APrimalForest::LimbAt(int32 Limb,double Travel) const
{
    if (!Lines.IsValidIndex(Limb)) return FPerch();
    const auto& Line=Lines[Limb];
    double Left=FMath::Max(0.,Travel);
    FVector P=FVector::ZeroVector;
    for (int I=0;I+1<Line.Num();++I)
    {
        const FVector A(Line[I].X,Line[I].Y,Line[I].Z), B(Line[I+1].X,Line[I+1].Y,Line[I+1].Z);
        const double Flat=(B-A).Size2D();
        P=Left<Flat?FVector(FMath::Lerp(A,B,Left/Flat)):B;
        if (Left<Flat) break;
        Left-=Flat;
    }
    return OnLimb(Limb,P);
}

bool APrimalForest::Rooted(int32 Limb,int32 Tree) const
{
    if (!Lines.IsValidIndex(Limb) || Limbs[Limb].Tree!=Tree || Lines[Limb].IsEmpty()) return false;
    const auto& Foot=Lines[Limb][0];
    return FVector::Dist2D(FVector(Foot.X,Foot.Y,Foot.Z),Trees[Tree].Base)<Trees[Tree].Radius+100.;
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
    NestDone.Init(0.,Nests.Num());
    NestSize.Init(1.,Nests.Num());
    LimbGrid.Reset();
    Lines.Reset();
    Lines.SetNum(Limbs.Num());
    for (int32 I=0; I<Limbs.Num(); ++I)
    {
        const auto& L=Limbs[I];
        if (!Boughs.IsValidIndex(L.Bough)) continue;
        const double Size=L.Instance.GetScale3D().Y;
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

// Rocks are kept as heights above the soil in square patches. A patch is
// worked out from the triangles of its rocks when a chimp first comes near.
static constexpr double PatchSize=160.;
static constexpr int PatchCells=32;

void APrimalForest::AddRocks(const TArray<FVector3f>& Points,const TArray<uint32>& Corners,const TArray<FTransform>& Instances)
{
    const int32 Shape=RockShapes.Num();
    RockShapes.Add({Points,Corners});
    double Reach=0;
    for (const FVector3f& P:Points) Reach=FMath::Max(Reach,FVector(P).Size());
    for (const FTransform& Instance:Instances)
    {
        const FVector At=Instance.GetLocation(), Scale=Instance.GetScale3D();
        const double Wide=Reach*FMath::Max3(Scale.X,Scale.Y,Scale.Z);
        const int32 Id=Rocks.Num();
        Rocks.Add({Shape,Instance});
        for (int X=FMath::FloorToInt((At.X-Wide)/PatchSize);X<=FMath::FloorToInt((At.X+Wide)/PatchSize);++X)
            for (int Y=FMath::FloorToInt((At.Y-Wide)/PatchSize);Y<=FMath::FloorToInt((At.Y+Wide)/PatchSize);++Y)
                RockGrid.FindOrAdd(FIntPoint(X,Y)).Add(Id);
    }
}

double APrimalForest::RockLift(FVector P) const
{
    const FIntPoint Id(FMath::FloorToInt(P.X/PatchSize),FMath::FloorToInt(P.Y/PatchSize));
    const TArray<int32>* Near=RockGrid.Find(Id);
    if (!Near) return 0.;
    constexpr int Row=PatchCells+1;
    constexpr double Grain=PatchSize/PatchCells;
    const FVector Corner(Id.X*PatchSize,Id.Y*PatchSize,0);
    TArray<float>* Patch=RockPatches.Find(Id);
    if (!Patch)
    {
        TArray<float> Lift;
        Lift.Init(0.f,Row*Row);
        TArray<FVector> Points;
        for (int32 I:*Near)
        {
            const auto& Shape=RockShapes[Rocks[I].Shape];
            Points.Reset();
            for (const FVector3f& V:Shape.Points) Points.Add((Rocks[I].Instance.TransformPosition(FVector(V))-Corner)*FVector(1./Grain,1./Grain,1.));
            for (int K=0;K+2<Shape.Corners.Num();K+=3)
            {
                const FVector A=Points[Shape.Corners[K]], B=Points[Shape.Corners[K+1]], C=Points[Shape.Corners[K+2]];
                const int X0=FMath::Max(0,FMath::CeilToInt(FMath::Min3(A.X,B.X,C.X))), X1=FMath::Min(PatchCells,FMath::FloorToInt(FMath::Max3(A.X,B.X,C.X)));
                const int Y0=FMath::Max(0,FMath::CeilToInt(FMath::Min3(A.Y,B.Y,C.Y))), Y1=FMath::Min(PatchCells,FMath::FloorToInt(FMath::Max3(A.Y,B.Y,C.Y)));
                const double Area=(B.X-A.X)*(C.Y-A.Y)-(C.X-A.X)*(B.Y-A.Y);
                if (FMath::Abs(Area)<1.e-9) continue;
                for (int Y=Y0;Y<=Y1;++Y) for (int X=X0;X<=X1;++X)
                {
                    const double U=((X-A.X)*(C.Y-A.Y)-(C.X-A.X)*(Y-A.Y))/Area;
                    const double V=((B.X-A.X)*(Y-A.Y)-(X-A.X)*(B.Y-A.Y))/Area;
                    if (U<0. || V<0. || U+V>1.) continue;
                    const double Top=A.Z+U*(B.Z-A.Z)+V*(C.Z-A.Z);
                    float& Most=Lift[X+Row*Y];
                    Most=FMath::Max(Most,float(Top-HeightAt(Corner+FVector(X*Grain,Y*Grain,0))));
                }
            }
        }
        RockPatches.Add(Id,Lift);
        Patch=RockPatches.Find(Id);
    }
    const double U=FMath::Clamp((P.X-Corner.X)/Grain,0.,PatchCells-.0001), V=FMath::Clamp((P.Y-Corner.Y)/Grain,0.,PatchCells-.0001);
    const int X=int(U), Y=int(V);
    const TArray<float>& L=*Patch;
    return FMath::Lerp(FMath::Lerp(double(L[X+Row*Y]),double(L[X+1+Row*Y]),U-X),FMath::Lerp(double(L[X+Row*(Y+1)]),double(L[X+1+Row*(Y+1)]),U-X),V-Y);
}

FVector APrimalForest::FBend::At(double T) const
{
    const double U=FMath::Clamp(T,0.,1.)*3.;
    const int K=FMath::Min(2,int(U));
    return FMath::CubicInterp(Knot[K],Way[K],Knot[K+1],Way[K+1],U-K);
}

APrimalForest::FBend APrimalForest::Branch(int32 Nest,int I,double Pulled) const
{
    const auto& Site=Nests[Nest];
    const auto& Kind=NestKinds[Site.Kind];
    const FVector* Open=&Kind.Open[8*I];
    const FVector* Woven=&Kind.Woven[8*I];
    // Turns one direction into the other, so that the branch keeps its length.
    // It goes by way of upright, which keeps a branch smooth where its parts
    // end up pointing all round the nest.
    auto Turn=[](FVector A,FVector B,double T)
    {
        return FQuat::Slerp(FQuat::Identity,FQuat::FindBetweenNormals(A,B),T).RotateVector(A);
    };
    auto Turned=[&Turn](FVector A,FVector B,double T)
    {
        const FVector From=Turn(A.GetSafeNormal(),FVector::UpVector,T), To=Turn(FVector::UpVector,B.GetSafeNormal(),T);
        return Turn(From,To,T)*FMath::Lerp(A.Size(),B.Size(),T);
    };
    const FVector Beside=FVector::CrossProduct(Open[6]-Open[0],FVector::UpVector).GetSafeNormal();
    const double Size=NestSize[Nest];
    // The foot stays where it grows.
    auto Place=[&](int K){ return Woven[2*K]*(K?Size:1.); };
    FBend Out;
    FVector At=Open[0];
    for (int K=0;K<4;++K)
    {
        // The tip leads and the foot follows.
        const double T=FMath::SmoothStep(0.,1.,FMath::Clamp(1.24*Pulled-.08*(3-K),0.,1.));
        if (K) At+=Turned(Open[2*K]-Open[2*K-2],Place(K)-Place(K-1),T);
        Out.Knot[K]=Site.Frame.TransformPosition(FMath::Lerp(At,Place(K),FMath::SmoothStep(.8,1.,Pulled)));
        Out.Way[K]=Site.Frame.TransformVector(Turned(Open[2*K+1],Woven[2*K+1]*Size,T));
        if (!K)
        {
            const FVector Ahead=Open[1].GetSafeNormal(), Now=Turned(Open[1],Woven[1],T).GetSafeNormal();
            Out.Side[0]=Site.Frame.TransformVectorNoScale(FQuat::FindBetweenNormals(Ahead,Now).RotateVector((Beside-Ahead*(Beside|Ahead)).GetSafeNormal()));
        }
        else
        {
            // From the foot on the branch only bends and does not twist.
            FVector Side=Out.Side[K-1], Last=Out.Way[K-1].GetSafeNormal();
            for (int J=1;J<=8;++J)
            {
                const FVector Ahead=Out.Ahead(K-1,J/8.);
                Side=FQuat::FindBetweenNormals(Last,Ahead).RotateVector(Side);
                Last=Ahead;
            }
            Out.Side[K]=Side;
        }
        Out.Slim[K]=FMath::Lerp(1.25,1.-.107*K,Pulled);
    }
    return Out;
}

FVector APrimalForest::FBend::Ahead(int K,double U) const
{
    return ((Knot[K+1]-Knot[K])*(6*U-6*U*U)+Way[K]*(3*U*U-4*U+1)+Way[K+1]*(3*U*U-2*U)).GetSafeNormal();
}

void APrimalForest::FBend::Span(int K,FVector& Up,double& From,double& To) const
{
    // A spline mesh measures its roll from one direction, which the branch
    // must never point along.
    const FVector A=Ahead(K,0.), C=Ahead(K,1.), Chord=Knot[K+1]-Knot[K];
    double Least=2.;
    for (const FVector& Pick:{Side[K]+Side[K+1],FVector::CrossProduct(Side[K],A)+FVector::CrossProduct(Side[K+1],C),
        FVector::CrossProduct(A,C),FVector::CrossProduct(A,Chord),FVector::CrossProduct(Chord,C)})
    {
        const FVector Axis=Pick.GetSafeNormal();
        if (Axis.IsZero()) continue;
        double Most=0;
        for (int J=0;J<=6;++J) Most=FMath::Max(Most,FMath::Abs(Axis|Ahead(K,J/6.)));
        if (Most<Least) { Least=Most; Up=Axis; }
    }
    auto Roll=[&](int J)
    {
        const FVector Along=Way[J].GetSafeNormal();
        const FVector X=FVector::CrossProduct(Up,Along).GetSafeNormal(), Y=FVector::CrossProduct(Along,X);
        const FVector Want=FVector::CrossProduct(Side[J],Along);
        return FMath::Atan2(-(Want|Y),Want|X);
    };
    From=Roll(K);
    To=From+FMath::UnwindRadians(Roll(K+1)-From);
}
