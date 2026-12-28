#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PrimalForest.generated.h"

class USkeletalMesh;
class UMaterialParameterCollection;

USTRUCT()
struct FPrimalTree
{
    GENERATED_BODY()
    UPROPERTY() FVector Base=FVector::ZeroVector;
    UPROPERTY() float Radius = 0;
    UPROPERTY() float Height = 0;
    UPROPERTY() int32 Profile = INDEX_NONE;
    UPROPERTY() FTransform Instance = FTransform::Identity;
};

USTRUCT()
struct FPrimalBole
{
    GENERATED_BODY()
    UPROPERTY() int32 Columns = 0;
    UPROPERTY() TArray<FVector3f> Rings;
};

// The middle of one kind of limb, from the trunk outwards. X, Y, Z and radius.
USTRUCT()
struct FPrimalBough
{
    GENERATED_BODY()
    UPROPERTY() TArray<FVector4f> Line;
};

// A limb of a giant tree. It is ground for a chimp that stands on it.
USTRUCT()
struct FPrimalLimb
{
    GENERATED_BODY()
    UPROPERTY() int32 Tree=INDEX_NONE;
    UPROPERTY() int32 Bough=INDEX_NONE;
    UPROPERTY() FTransform Instance=FTransform::Identity;
};

UCLASS()
class APrimalForest : public AActor
{
    GENERATED_BODY()
public:
    APrimalForest();
    UPROPERTY(VisibleAnywhere) int32 Seed;
    UPROPERTY(VisibleAnywhere) FVector Spawn;
    // Old maps used low light intensities. New bakes work in daylight
    // units with matching camera exposure and corneal radiance.
    UPROPERTY(VisibleAnywhere) float DaylightStops=0.f;
    UPROPERTY(EditAnywhere) TObjectPtr<USkeletalMesh> Chimp;
    UPROPERTY(EditAnywhere) TObjectPtr<UMaterialParameterCollection> Interaction;
    UPROPERTY() TArray<float> Heights;
    UPROPERTY() TArray<float> Water;
    UPROPERTY() TArray<float> WaterSurface;
    UPROPERTY() TArray<FPrimalTree> Trees;
    UPROPERTY() TArray<FPrimalBole> Boles;
    UPROPERTY() TArray<FVector> Flight;
    UPROPERTY() TArray<FPrimalBough> Boughs;
    UPROPERTY() TArray<FPrimalLimb> Limbs;
    // The nearest place on the middle of a limb, seen from above.
    struct FPerch
    {
        int32 Limb=INDEX_NONE;
        FVector Middle=FVector::ZeroVector; // on the centre line
        FVector Along=FVector::ForwardVector; // level, away from the trunk
        double Radius=0, Aside=0, Travel=0, Length=0;
        double Top=0; // of the bark straight above or below the point
        explicit operator bool() const { return Limb!=INDEX_NONE; }
    };
    // The limb that the player stands on, or INDEX_NONE for the soil. While
    // it is set, HeightAt and Gradient follow the top of its bark, so that
    // every gait and landing works there as it does on the ground.
    int32 Perched=INDEX_NONE;
    FPerch OnLimb(int32 Limb,FVector P) const;
    // The highest limb under a point, with its top between two heights.
    FPerch LimbUnder(FVector P,double Lowest,double Highest,double Margin=0) const;
    // Limbs with any part closer than Range, seen from above.
    void LimbsNear(FVector P,double Range,TArray<int32>& Out) const;
    // Pulls a point in from the air beside the limb that carries the player.
    FVector Narrow(FVector P,double Share=.62) const;
    double SoilAt(FVector P) const;
    double HeightAt(FVector P) const;
    double River(FVector P) const;
    double BarkRadius(int32 Tree,FVector Outward,double WorldZ) const;
    FVector BarkNormal(int32 Tree,FVector Outward,double WorldZ,double HalfWidth) const;
    FVector Gradient(FVector P) const;
    void IndexTrees();
    void Query(FVector P, TArray<int32>& Out) const;
    static FIntPoint Cell(FVector P);
private:
    TMap<FIntPoint,TArray<int32>> Grid,LimbGrid;
    TArray<TArray<FVector4>> Lines;
};
