#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PrimalSound.generated.h"

class APrimalPawn;
class UAudioComponent;
class USoundAttenuation;
class USoundWave;

// Everything the player hears. It only watches the game: nothing it does moves
// an animal or draws from the random numbers of the game, so a run without
// sound plays out the same. The recordings come from tools/sounds.py.
//
//  - The forest: one long recording each of birds, insects and wind, mixed by
//    how high the camera is, and single birds that call from real trees.
//  - The river, from the two stretches of water nearest to the camera.
//  - Bodies: each hand and foot as it takes hold, leaves, branches and water.
//  - Voices: the calls of the player and the troop, and of groups far away.
UCLASS()
class UPrimalSound : public UActorComponent
{
    GENERATED_BODY()
public:
    UPrimalSound();
    // Gives the player's pawn its ears, unless this run is silent.
    static void Start(APrimalPawn& Player);
    virtual void TickComponent(float Dt,ELevelTick Type,FActorComponentTickFunction* Function) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    enum EReach { Body, Voice, Bird, River, Far, Reaches };
    // What an animal was doing when it was last looked at.
    struct FSeen
    {
        bool Known=false, Down[4]={}, Held[4]={};
        int Mode=0, Holds=0, NestStep=INDEX_NONE, Stroke=0, State=-1;
        double Fall=0, LastStep=0, NextGrab=0, NextLeaves=0, Voice=0, NextMurmur=0, NextScream=0, Shake=0;
        FVector Place=FVector::ZeroVector;
        // The call it is giving, and when that began.
        TWeakObjectPtr<UAudioComponent> Song;
        const TArray<uint8>* Mouth=nullptr;
        double Began=0;
    };
    struct FLater { double At; TFunction<void()> Do; };

    bool Load();
    USoundWave* Any(const TCHAR* Group);
    UAudioComponent* Bed(const TCHAR* Name);
    UAudioComponent* Play(USoundWave* Wave,FVector At,double Volume,double Pitch,EReach Reach,USceneComponent* On=nullptr);
    void Foley(const TCHAR* Group,FVector At,double Volume,double Pitch=1);
    void Forest(double Dt);
    void Water(double Dt);
    void Birds();
    void Watch(APrimalPawn& A,int I,double Dt);
    void Voices(double Dt);
    // Returns how long the call lasts.
    double Sing(int I,const TCHAR* Group,double Volume);
    double FarGroup(double Volume);
    void Later(double Wait,TFunction<void()> Do) { Queue.Add({Now+Wait,MoveTemp(Do)}); }
    void Record();

    APrimalPawn* Host=nullptr;
    UPROPERTY() TMap<FName,TObjectPtr<USoundWave>> Waves;
    UPROPERTY() TArray<TObjectPtr<USoundAttenuation>> Ranges;
    UPROPERTY() TObjectPtr<UAudioComponent> Day;
    UPROPERTY() TObjectPtr<UAudioComponent> Insects;
    UPROPERTY() TObjectPtr<UAudioComponent> Wind;
    UPROPERTY() TObjectPtr<UAudioComponent> Rain;
    UPROPERTY() TObjectPtr<UAudioComponent> Under;
    UPROPERTY() TArray<TObjectPtr<UAudioComponent>> Streams;
    UPROPERTY() TObjectPtr<UAudioComponent> Fall;
    TMap<FName,int> Counts, Last;
    TArray<FVector> Banks;
    FVector StreamAt[2]={FVector::ZeroVector,FVector::ZeroVector};
    double StreamFar[2]={1e6,1e6};
    TArray<FSeen> Seen;
    TArray<FLater> Queue;
    // Not the game's own dice.
    FRandomStream Dice;
    FVector Ear=FVector::ZeroVector;
    double Now=0, Submerged=0, Loud=0, NextBank=0, NextBird=2, Hush=0, NextGroup=45, LastGroup=-100;
    // -Hear=30 writes what is heard in that many seconds to Saved/Heard.wav.
    float Hear=0;
    TMap<FName,int> Heard;
};
