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
    double HeightAt(FVector P) const;
    double River(FVector P) const;
    double BarkRadius(int32 Tree,FVector Outward,double WorldZ) const;
    FVector BarkNormal(int32 Tree,FVector Outward,double WorldZ,double HalfWidth) const;
    FVector Gradient(FVector P) const;
    void IndexTrees();
    void Query(FVector P, TArray<int32>& Out) const;
    static FIntPoint Cell(FVector P);
private:
    TMap<FIntPoint,TArray<int32>> Grid;
};
