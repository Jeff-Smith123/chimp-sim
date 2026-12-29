#include "PrimalForest.h"
#include "Components/SplineMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "ForestNests.inl"

// What a nest looks like while a chimp weaves it. A place that nobody has
// touched is one mesh. The first pull swaps it for three spline meshes for
// every branch, which stand in the same places.
void APrimalForest::ShowNest(int32 Nest)
{
    if (!Nests.IsValidIndex(Nest) || !NestDone.IsValidIndex(Nest)) return;
    const double Done=NestDone[Nest];
    const auto& Site=Nests[Nest];
    const auto& Kind=NestKinds[Site.Kind];
    const int32 Woven=Site.Kind+(NestSize[Nest]<.9?2:1)*NestKinds.Num();
    const bool Complete=Done>=NestSteps && NestBatches.IsValidIndex(Woven) && NestBatches[Woven];
    if (Site.Grown) Site.Grown->SetVisibility(Done<=0.);
    if (Done<=0. || Complete)
    {
        NestShown.Remove(Nest);
        ReleaseNest(Nest);
        SetNestBatch(Nest,Complete?Woven:Site.Grown?INDEX_NONE:Site.Kind);
        return;
    }
    const bool Fresh=!NestParts.Contains(Nest);
    double& Shown=NestShown.FindOrAdd(Nest,0.);
    if (!Fresh && Shown==Done) return;
    const FVector Centre=Site.Frame.GetLocation();
    const double Wide=Site.Frame.GetScale3D().X;
    if (Fresh)
    {
        check(Kind.Lining.Num()==NestSteps-NestBranches);
        SetNestBatch(Nest,INDEX_NONE);
        const bool Allocate=FreeNestParts.IsEmpty();
        const FIntPoint Slot=Allocate?FIntPoint(Bends.Num(),Linings.Num()):FreeNestParts.Pop(EAllowShrinking::No);
        NestParts.Add(Nest,Slot);
        for (int I=0;I<NestBranches*3;++I)
        {
            const auto& Sprig=Sprigs[Kind.Sprigs[I/3]];
            auto* C=Allocate?NewObject<USplineMeshComponent>(this):Bends[Slot.X+I].Get();
            if (Allocate)
            {
                C->SetMobility(EComponentMobility::Movable);
                C->SetupAttachment(GetRootComponent());
                C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                C->SetCanEverAffectNavigation(false);
                C->SetCullDistance(ForestNest::Cull);
                C->SetForwardAxis(ESplineMeshAxis::X,false);
                C->SetBoundaryMin(0.f,false);
                Bends.Add(C);
            }
            C->SetStaticMesh(Sprig.Spans[I%3]);
            // The mesh reaches a little beyond both ends of its span.
            C->SetBoundaryMax(Sprig.Long/3.f,false);
            if (Allocate) C->RegisterComponent();
            C->SetWorldLocationAndRotation(Centre,FQuat::Identity);
            C->SetVisibility(true);
        }
        for (int32 I=0;I<Kind.Lining.Num();++I)
        {
            auto* C=Allocate?NewObject<UStaticMeshComponent>(this):Linings[Slot.Y+I].Get();
            if (Allocate)
            {
                C->SetMobility(EComponentMobility::Movable);
                C->SetupAttachment(GetRootComponent());
                C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                C->SetCanEverAffectNavigation(false);
                C->SetCullDistance(ForestNest::Cull);
                Linings.Add(C);
            }
            C->SetStaticMesh(Kind.Lining[I]);
            C->SetVisibility(false);
            if (Allocate) C->RegisterComponent();
        }
        if (!NestRefresh.IsValid())
            GetWorldTimerManager().SetTimer(NestRefresh,this,&APrimalForest::RefreshNests,ForestNest::Period,true);
    }
    const FIntPoint First=NestParts.FindChecked(Nest);
    for (int I=0;I<NestBranches;++I)
    {
        const double Now=Bent(Done-I);
        if (!Fresh && Now==Bent(Shown-I)) continue;
        const FBend Path=Branch(Nest,I,Now);
        for (int K=0;K<3;++K)
        {
            auto* C=Bends[First.X+3*I+K].Get();
            ShapeSpan(*C,Path,K,Centre,Wide,true);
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
