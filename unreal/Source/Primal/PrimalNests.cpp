#include "PrimalForest.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

// What a nest looks like while a chimp weaves it. A place that nobody has
// touched is one mesh. The first pull swaps it for three spline meshes for
// every branch, which stand in the same places.
void APrimalForest::ShowNest(int32 Nest)
{
    if (!Nests.IsValidIndex(Nest) || !NestDone.IsValidIndex(Nest)) return;
    const double Done=NestDone[Nest];
    double& Shown=NestShown.FindOrAdd(Nest,0.);
    if (Shown==Done) return;
    const auto& Site=Nests[Nest];
    const auto& Kind=NestKinds[Site.Kind];
    const FVector Centre=Site.Frame.GetLocation();
    const double Wide=Site.Frame.GetScale3D().X;
    const bool Fresh=!NestParts.Contains(Nest);
    if (Fresh)
    {
        NestParts.Add(Nest,FIntPoint(Bends.Num(),Linings.Num()));
        for (int I=0;I<NestBranches*3;++I)
        {
            const auto& Sprig=Sprigs[Kind.Sprigs[I/3]];
            auto* C=NewObject<USplineMeshComponent>(this);
            C->SetMobility(EComponentMobility::Movable);
            C->SetupAttachment(GetRootComponent());
            C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            C->SetStaticMesh(Sprig.Spans[I%3]);
            C->SetForwardAxis(ESplineMeshAxis::X,false);
            // The mesh reaches a little beyond both ends of its span.
            C->SetBoundaryMin(0.f,false);
            C->SetBoundaryMax(Sprig.Long/3.f,false);
            C->RegisterComponent();
            C->SetWorldLocationAndRotation(Centre,FQuat::Identity);
            Bends.Add(C);
        }
        for (UStaticMesh* Part:Kind.Lining)
        {
            auto* C=NewObject<UStaticMeshComponent>(this);
            C->SetMobility(EComponentMobility::Movable);
            C->SetupAttachment(GetRootComponent());
            C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            C->SetStaticMesh(Part);
            C->SetVisibility(false);
            C->RegisterComponent();
            Linings.Add(C);
        }
    }
    const FIntPoint First=NestParts.FindChecked(Nest);
    const bool Touched=Done>0.;
    ShowGrown(Nest,!Touched);
    for (int I=0;I<NestBranches;++I)
    {
        const double Now=Bent(Done-I);
        for (int K=0;K<3;++K) Bends[First.X+3*I+K]->SetVisibility(Touched);
        if (!Fresh && Now==Bent(Shown-I)) continue;
        const FBend Path=Branch(Nest,I,Now);
        for (int K=0;K<3;++K)
        {
            auto* C=Bends[First.X+3*I+K].Get();
            FVector Up;
            double From, To;
            Path.Span(K,Up,From,To);
            C->SetSplineUpDir(Up,false);
            C->SetStartRoll(From,false);
            C->SetEndRoll(To,false);
            C->SetStartScale(FVector2D(Path.Slim[K]*Wide),false);
            C->SetEndScale(FVector2D(Path.Slim[K+1]*Wide),false);
            C->SetStartAndEnd(Path.Knot[K]-Centre,Path.Way[K],Path.Knot[K+1]-Centre,Path.Way[K+1],true);
        }
    }
    for (int I=0;I<Kind.Lining.Num();++I)
    {
        auto* C=Linings[First.Y+I].Get();
        // It falls from the hands into the bowl.
        const double Laid=FMath::Clamp((Done-NestBranches-I-.2)/.45,0.,1.);
        C->SetVisibility(Laid>0.);
        if (Laid<=0.) continue;
        FTransform At=Site.Frame;
        At.SetScale3D(At.GetScale3D()*(NestSize[Nest]*FMath::Lerp(.7,1.,Laid)));
        At.AddToTranslation(FVector(0,0,26.*(1.-Laid)*(1.-Laid)));
        C->SetWorldTransform(At);
    }
    Shown=Done;
}

void APrimalForest::ShowGrown(int32 Nest,bool Show)
{
    auto* One=Nests[Nest].Grown.Get();
    if (!One) return;
    if (NestInBatch.IsEmpty()) { One->SetVisibility(Show); return; }
    int32& Id=NestInBatch[Nest];
    if (Show==(Id!=INDEX_NONE)) return;
    auto* Batch=NestBatches[Nests[Nest].Kind].Get();
    if (Show) Id=Batch->AddInstanceById(Nests[Nest].Frame).Id;
    else
    {
        Batch->RemoveInstanceById(FPrimitiveInstanceId{Id});
        Id=INDEX_NONE;
    }
}

void APrimalForest::BatchNests(bool Together)
{
    if (Nests.IsEmpty() || Together==!NestInBatch.IsEmpty()) return;
    if (!Together)
    {
        for (int32 I=0;I<Nests.Num();++I)
            if (auto* One=Nests[I].Grown.Get())
            {
                One->SetVisibility(NestInBatch[I]!=INDEX_NONE);
                One->RegisterComponent();
            }
        for (auto& Batch:NestBatches) if (Batch) Batch->DestroyComponent();
        NestBatches.Reset();
        NestInBatch.Reset();
        return;
    }
    NestBatches.SetNumZeroed(NestKinds.Num());
    NestInBatch.Init(INDEX_NONE,Nests.Num());
    for (int32 I=0;I<Nests.Num();++I)
    {
        auto* One=Nests[I].Grown.Get();
        if (!One) continue;
        auto& Batch=NestBatches[Nests[I].Kind];
        if (!Batch)
        {
            // The same settings as the single ones have in the level.
            Batch=NewObject<UInstancedStaticMeshComponent>(this);
            Batch->SetMobility(EComponentMobility::Static);
            Batch->SetupAttachment(GetRootComponent());
            Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Batch->SetStaticMesh(One->GetStaticMesh());
            Batch->SetCullDistances(0,9000);
        }
        const bool Shown=One->GetVisibleFlag();
        One->UnregisterComponent();
        if (Shown) ShowGrown(I,true);
    }
    for (auto& Batch:NestBatches) if (Batch) Batch->RegisterComponent();
}
