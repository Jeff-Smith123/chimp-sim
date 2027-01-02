#pragma once

#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "PrimalHair.generated.h"

class UGroomComponent;

// The coat of the player's chimp as single hairs.
//
// Unreal grows strands only on a skeletal mesh component, and Body is a
// poseable one. So this one wears a plain copy of the furred skin that is never
// drawn, takes its pose from Body and carries the hairs. The shader that pushes
// skin and cards out over the muscles can't reach strands. Here each muscle is
// a set of morph targets instead, three for every bone it lies on, made by
// Follicles() in the bake. There is no hair physics.
UCLASS()
class UPrimalFollicles : public USkeletalMeshComponent
{
    GENERATED_BODY()
public:
    UPrimalFollicles();
    // False if the bake has no strands for the mesh that Body wears.
    bool Grow(USkinnedMeshComponent* Body);
    bool Ready() const { return Pulls.Num()>0; }
    void Show(bool On);
    // Takes the rows of PrimalMuscle.h, and the pose in the space of the actor.
    void Follow(const float* Rows,const TArray<FTransform>& Pose,const FQuat& World,double Scale);
    // Where the water sites of PrimalCoat.h are in the world, and how wet.
    void Soak(TConstArrayView<FLinearColor> Sites);
    virtual void UpdateFollowerComponent() override;
    UPROPERTY() TObjectPtr<UGroomComponent> Strands;
private:
    struct FPull { int Morph,Muscle,Bone,Axis; };
    TArray<FPull> Pulls;
    TArray<float> Strengths;
    bool Damp=false;
};
