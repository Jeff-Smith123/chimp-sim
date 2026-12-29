#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InstanceDataTypes.h"
#include "PrimalForest.generated.h"

class USkeletalMesh;
class USplineMeshComponent;
class UInstancedStaticMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UMaterialParameterCollection;
class UMaterialInstanceDynamic;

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

// A straight living branch, cut into three spans that bend like a spline.
USTRUCT()
struct FPrimalSprig
{
    GENERATED_BODY()
    UPROPERTY() float Long=0;
    UPROPERTY() TArray<TObjectPtr<UStaticMesh>> Spans;
};

// A group of living branches that a chimp weaves into a nest: which sprigs,
// and the four knots of each with their tangents, as it grew and in the nest.
USTRUCT()
struct FPrimalNestKind
{
    GENERATED_BODY()
    UPROPERTY() TArray<int32> Sprigs;
    UPROPERTY() TArray<FVector> Open;
    UPROPERTY() TArray<FVector> Woven;
    UPROPERTY() TArray<TObjectPtr<UStaticMesh>> Lining;
};

// One group on a limb.
USTRUCT()
struct FPrimalNest
{
    GENERATED_BODY()
    UPROPERTY() int32 Kind=INDEX_NONE;
    UPROPERTY() int32 Limb=INDEX_NONE;
    UPROPERTY() FTransform Frame=FTransform::Identity;
    // All branches as they grew, in one mesh.
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Grown;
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
    // Places for nests, see PrimalNests.cpp and tools/nests.py.
    UPROPERTY() TArray<FPrimalSprig> Sprigs;
    UPROPERTY() TArray<FPrimalNestKind> NestKinds;
    UPROPERTY() TArray<FPrimalNest> Nests;
    static constexpr int NestFloors=6, NestBranches=14, NestSteps=18;
    // How many of the steps are done: every branch in turn, then the lining.
    TArray<double> NestDone;
    // A young chimp weaves a smaller bowl.
    TArray<double> NestSize;
    struct FBend
    {
        FVector Knot[4], Way[4];
        double Slim[4];
        // Which way the top of the branch faces at each knot.
        FVector Side[4];
        FVector At(double T) const;
        // Which way span K points, U of the way along it.
        FVector Ahead(int K,double U) const;
        // How a spline mesh follows one of the three spans without spinning.
        void Span(int K,FVector& Up,double& From,double& To) const;
    };
    // A branch in the world, from as it grew (0) to woven (1).
    FBend Branch(int32 Nest,int I,double Pulled) const;
    // How far a branch is bent at each moment of its step: first the hand
    // reaches for it, and it lets go at the end.
    static double Bent(double Share) { return FMath::SmoothStep(.28,.86,Share); }
    // Shows a nest as it is now. Without an engine there is nothing to show.
    void ShowNest(int32 Nest);
    float BakedSkylight(float Sky,float Daylight);
    bool UsesBakedSky() const { return !Receivers.IsEmpty(); }
    // The runtime splines and the offline combined mesh use the same deformation.
    static void ShapeSpan(USplineMeshComponent& Span,const FBend& Bend,int32 K,FVector Centre,double Wide,bool Update);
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
    FPerch OnLimb(int32 Limb,FVector P) const;
    // Whether it grows straight out of a trunk. A fork grows out of a limb.
    bool Rooted(int32 Limb,int32 Tree) const;
    // The place that is this far from its start, measured level.
    FPerch LimbAt(int32 Limb,double Travel) const;
    // The highest limb under a point, with its top between two heights.
    FPerch LimbUnder(FVector P,double Lowest,double Highest,double Margin=0) const;
    // Limbs with any part closer than Range, seen from above.
    void LimbsNear(FVector P,double Range,TArray<int32>& Out) const;
    double HeightAt(FVector P) const;
    double River(FVector P) const;
    double BarkRadius(int32 Tree,FVector Outward,double WorldZ) const;
    FVector BarkNormal(int32 Tree,FVector Outward,double WorldZ,double HalfWidth) const;
    FVector Gradient(FVector P) const;
    void IndexTrees();
    // Height of the rocks above the soil, and the rocks that make it.
    double RockLift(FVector P) const;
    void IndexRocks();
    void AddRocks(const TArray<FVector3f>& Points,const TArray<uint32>& Corners,const TArray<FTransform>& Instances);
    void Query(FVector P, TArray<int32>& Out) const;
    static FIntPoint Cell(FVector P);
    // Centre line of every limb in the world, with its radius in W.
    TArray<TArray<FVector4>> Lines;
private:
    virtual void BeginPlay() override;
    bool CheckedIrradiance=false;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Receivers;
    void SetNestBatch(int32 Site,int32 Batch);
    void ReleaseNest(int32 Site);
    void RefreshNests();
    UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> NestBatches;
    struct FNestInstance { int32 Batch=INDEX_NONE; FPrimitiveInstanceId Id; };
    TArray<FNestInstance> NestInstances;
    TArray<FIntPoint> FreeNestParts;
    FTimerHandle NestRefresh;
    UPROPERTY(Transient) TArray<TObjectPtr<USplineMeshComponent>> Bends;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Linings;
    // Where the parts of a nest start in the two lists above, and what they show.
    TMap<int32,FIntPoint> NestParts;
    TMap<int32,double> NestShown;
    TMap<FIntPoint,TArray<int32>> Grid,LimbGrid;
    struct FRockShape { TArray<FVector3f> Points; TArray<uint32> Corners; };
    struct FRock { int32 Shape; FTransform Instance; };
    TArray<FRockShape> RockShapes;
    TArray<FRock> Rocks;
    // Rocks by patch of ground, and the heights of patches used so far.
    TMap<FIntPoint,TArray<int32>> RockGrid;
    mutable TMap<FIntPoint,TArray<float>> RockPatches;
};
