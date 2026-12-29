#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"

namespace ForestNest
{
    // Match the map's original 90 m cutoff. Preload a few metres before the
    // cutoff and give a returning camera a wider margin before releasing.
    constexpr int32 Cull=9000;
    constexpr double Wake=9600., Sleep=10300.;
    constexpr float Period=.25f;
}

void APrimalForest::BeginPlay()
{
    Super::BeginPlay();
    if (Nests.IsEmpty()) return;
    NestInstances.SetNum(Nests.Num());
    NestBatches.SetNumZeroed(3*NestKinds.Num());
    auto Batch=[this](int32 Index,UStaticMesh* Mesh)
    {
        if (!Mesh || NestBatches[Index]) return;
        auto* C=NewObject<UInstancedStaticMeshComponent>(this);
        C->SetMobility(EComponentMobility::Movable);
        C->SetupAttachment(GetRootComponent());
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetCanEverAffectNavigation(false);
        C->SetStaticMesh(Mesh);
        C->SetCullDistances(0,ForestNest::Cull);
        C->InstancingRandomSeed=1117+Index;
        NestBatches[Index]=C;
    };
    for (int32 I=0;I<Nests.Num();++I)
    {
        auto& Site=Nests[I];
        if (!Site.Grown || !NestKinds.IsValidIndex(Site.Kind)) continue;
        UStaticMesh* Mesh=Site.Grown->GetStaticMesh();
        if (!Mesh) continue;
        Batch(Site.Kind,Mesh);
        if (NestBatches[Site.Kind]->GetStaticMesh()!=Mesh) continue;
        SetNestBatch(I,Site.Kind);
        // Only retire the game world's old component after its replacement
        // exists. The level on disk and the editor world keep the originals.
        Site.Grown->DestroyComponent();
        Site.Grown=nullptr;
    }
    for (int32 I=0;I<2*NestKinds.Num();++I)
    {
        const FString Name=FString::Printf(TEXT("/Game/Primal/Efficiency/SM_Woven_%d"),I);
        if (FPackageName::DoesPackageExist(Name))
            Batch(NestKinds.Num()+I,LoadObject<UStaticMesh>(nullptr,*(Name+TEXT(".")+FPackageName::GetShortName(Name))));
    }
    for (auto& Group:NestBatches) if (Group) Group->RegisterComponent();
}

void APrimalForest::SetNestBatch(int32 Site,int32 Batch)
{
    if (!NestInstances.IsValidIndex(Site)) return;
    auto& Record=NestInstances[Site];
    if (Record.Batch==Batch) return;
    if (Record.Id.IsValid()) NestBatches[Record.Batch]->RemoveInstanceById(Record.Id);
    Record=FNestInstance{};
    if (Batch!=INDEX_NONE && NestBatches.IsValidIndex(Batch) && NestBatches[Batch])
    {
        Record.Batch=Batch;
        Record.Id=NestBatches[Batch]->AddInstanceById(Nests[Site].Frame);
    }
}

void APrimalForest::ReleaseNest(int32 Site)
{
    FIntPoint Start;
    if (!NestParts.RemoveAndCopyValue(Site,Start)) return;
    for (int32 I=0;I<3*NestBranches;++I) Bends[Start.X+I]->SetVisibility(false);
    for (int32 I=0;I<NestSteps-NestBranches;++I) Linings[Start.Y+I]->SetVisibility(false);
    FreeNestParts.Add(Start);
    if (NestParts.IsEmpty() && NestShown.IsEmpty()) GetWorldTimerManager().ClearTimer(NestRefresh);
}

void APrimalForest::RefreshNests()
{
    if (NestShown.IsEmpty()) { GetWorldTimerManager().ClearTimer(NestRefresh); return; }
    const auto* Player=GetWorld()->GetFirstPlayerController();
    if (!Player) return;
    FVector Eye;
    FRotator Look;
    Player->GetPlayerViewPoint(Eye,Look);
    // Copy the keys. Completing or abandoning a site can remove it from NestShown.
    TArray<int32,TInlineAllocator<8>> Pending;
    for (const auto& Pair:NestShown) Pending.Add(Pair.Key);
    for (int32 I:Pending)
    {
        const double D2=FVector::DistSquared(Eye,Nests[I].Frame.GetLocation());
        if (NestDone[I]<=0. || D2<FMath::Square(ForestNest::Wake)) ShowNest(I);
        else if (D2>FMath::Square(ForestNest::Sleep)) ReleaseNest(I);
    }
}

void APrimalForest::ShapeSpan(USplineMeshComponent& Span,const FBend& Bend,int32 K,FVector Centre,double Wide,bool Update)
{
    FVector Up;
    double From,To;
    Bend.Span(K,Up,From,To);
    Span.SetSplineUpDir(Up,false);
    Span.SetStartRoll(From,false);
    Span.SetEndRoll(To,false);
    Span.SetStartScale(FVector2D(Bend.Slim[K]*Wide),false);
    Span.SetEndScale(FVector2D(Bend.Slim[K+1]*Wide),false);
    Span.SetStartAndEnd(Bend.Knot[K]-Centre,Bend.Way[K],Bend.Knot[K+1]-Centre,Bend.Way[K+1],Update);
}

