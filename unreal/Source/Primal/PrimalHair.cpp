#include "PrimalHair.h"
#include "PrimalMuscle.h"
#include "GroomAsset.h"
#include "GroomBindingAsset.h"
#include "GroomComponent.h"
#include "Animation/MorphTarget.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkinnedAssetCommon.h"
#include "Misc/PackageName.h"

UPrimalFollicles::UPrimalFollicles()
{
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    // The strands read the skinned triangles, so they must be kept up to date
    // although nobody ever sees them.
    bRenderInMainPass=false;
    bRenderInDepthPass=false;
    SetCastShadow(false);
    bVisibleInRayTracing=false;
    bAffectDynamicIndirectLighting=false;
    bAffectDistanceFieldLighting=false;
    VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    SkinCacheUsage={ESkinCacheUsage::Enabled};
}

bool UPrimalFollicles::Grow(USkinnedMeshComponent* Body)
{
    Pulls.Reset();
    Strengths.Reset();
    Damp=false;
    if (Strands) Strands->SetGroomAsset(nullptr,nullptr);
    // SK_male has its strands next to it in G_male, B_male and SK_male_skin.
    const auto* Worn=Body->GetSkinnedAsset();
    const FString Path=FPackageName::GetLongPackagePath(Worn->GetPackage()->GetName())+TEXT("/");
    const FString Who=Worn->GetName().RightChop(3);
    auto Load=[&Path]<class T>(T*& Out,const FString& Name)
    {
        Out=FPackageName::DoesPackageExist(Path+Name)?LoadObject<T>(nullptr,*(Path+Name+TEXT(".")+Name)):nullptr;
        return Out!=nullptr;
    };
    USkeletalMesh* Skin=nullptr;
    UGroomAsset* Groom=nullptr;
    UGroomBindingAsset* Binding=nullptr;
    const bool Found=Load(Skin,TEXT("SK_")+Who+TEXT("_skin")) && Load(Groom,TEXT("G_")+Who) && Load(Binding,TEXT("B_")+Who)
        && Skin->GetRefSkeleton().GetNum()==Worn->GetRefSkeleton().GetNum();
    UE_LOG(LogTemp,Display,TEXT("PRIMAL strands of %s: %s"),*Worn->GetName(),Found?TEXT("yes"):TEXT("no"));
    if (!Found) { Show(false); return false; }
    SetSkeletalMeshAsset(Skin);
    const auto& Morphs=Skin->GetMorphTargets();
    for (int I=0;I<Morphs.Num();++I)
    {
        // Follicles() calls them muscle_bone_axis.
        TArray<FString> Words;
        Morphs[I]->GetName().ParseIntoArray(Words,TEXT("_"));
        if (Words.Num()!=3) continue;
        const FPull Pull{I,FCString::Atoi(*Words[0]),FCString::Atoi(*Words[1]),FCString::Atoi(*Words[2])};
        if (Pull.Muscle<PrimalMuscle::Count && Pull.Bone<Skin->GetRefSkeleton().GetNum() && Pull.Axis<3) Pulls.Add(Pull);
    }
    Strengths.Init(0.f,Pulls.Num());
    if (!IsRegistered())
    {
        SetupAttachment(Body);
        RegisterComponent();
    }
    SetLeaderPoseComponent(Body,true);
    // Body fills in its bones when it ticks.
    AddTickPrerequisiteComponent(Body);
    if (!Strands)
    {
        Strands=NewObject<UGroomComponent>(GetOwner(),TEXT("Strands"));
        Strands->SetupAttachment(this);
        Strands->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        // The light that only reaches the chimps must reach their hair.
        Strands->SetLightingChannels(false,true,false);
        Strands->bVisibleInRayTracing=false;
        Strands->bAffectDistanceFieldLighting=false;
    }
    Strands->SetGroomAsset(Groom,Binding,false);
    if (!Strands->IsRegistered()) Strands->RegisterComponent();
    Strands->CreateDynamicMaterialInstance(0);
    Show(false);
    return true;
}

void UPrimalFollicles::Show(bool On)
{
    SetComponentTickEnabled(On);
    SetVisibility(On);
    if (Strands) Strands->SetVisibility(On);
}

void UPrimalFollicles::Follow(const float* Rows,const TArray<FTransform>& Pose,const FQuat& World,double Scale)
{
    for (int I=0;I<Pulls.Num();++I)
    {
        // The push of the muscle, turned back to where this bone was at rest.
        const float* Push=Rows+Pulls[I].Muscle*4*PrimalMuscle::Columns+8;
        const FVector Local=Pose[Pulls[I].Bone].GetRotation().UnrotateVector(World.UnrotateVector(FVector(Push[0],Push[1],Push[2])));
        Strengths[I]=float(Local[Pulls[I].Axis]/Scale);
    }
}

void UPrimalFollicles::Soak(TConstArrayView<FLinearColor> Sites)
{
    const bool Now=Sites.ContainsByPredicate([](const FLinearColor& S){ return S.A>0.f; });
    auto* Look=Cast<UMaterialInstanceDynamic>(Strands->GetMaterial(0));
    if (!Look || (!Now && !Damp)) return;
    if (Now!=Damp) Look->SetScalarParameterValue(TEXT("Soaked"),Now?1.f:0.f);
    Damp=Now;
    if (!Now) return;
    for (int I=0;I<Sites.Num();++I) Look->SetVectorParameterValue(FName(TEXT("Site"),I+1),Sites[I]);
}

void UPrimalFollicles::UpdateFollowerComponent()
{
    // Clears the morph targets. It only fills them for another kind of leader.
    Super::UpdateFollowerComponent();
    const auto* Skin=GetSkeletalMeshAsset();
    if (!Skin || MorphTargetWeights.Num()!=Skin->GetMorphTargets().Num()) return;
    for (int I=0;I<Pulls.Num();++I)
    {
        if (FMath::Abs(Strengths[I])<.01f) continue;
        const int Morph=Pulls[I].Morph;
        ActiveMorphTargets.Add(Skin->GetMorphTargets()[Morph].Get(),Morph);
        MorphTargetWeights[Morph]=Strengths[I];
    }
}
