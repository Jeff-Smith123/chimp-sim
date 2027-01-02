#pragma once

#include "CoreMinimal.h"

class APrimalPawn;
class APrimalForest;
class UStaticMeshComponent;

namespace PrimalSocial
{
    // Slot zero is always the player, even when switching the controlled mesh.
    constexpr int TroopSize=4;
    constexpr double TickSeconds=1./60.; // match the motion review and bound catch-up in play
    constexpr double CallRange=3200.; // centimetres, beyond the normal foraging area
    constexpr double InteractionRange=460.; // a request, not an automatic touch
    constexpr double GroomTime=5.6; // includes sitting, reaching and releasing
    // The others groom each other for longer. Real bouts last minutes, but the
    // player should see them do other things too.
    constexpr double GroomLeast=13., GroomMost=27.;
    constexpr double BiteTime=3.6;  // reach, pick, bring it to the mouth and chew
    constexpr double MemoryLimit=1.; // signed, directional trust
    constexpr int FoodCapacity=2;

    enum class EAction : uint8
    {
        Rest, Roam, Forage, Eat, Climb, Return, Answer, Meet, Groom, Receive,
        Chase, RunAway, Challenge, Yield, Guard, Watch, Travel, Nest, Count
    };
    // What a way through the trees is for. See PrimalTroopTrees.cpp.
    enum class EErrand : uint8 { Follow, Feed, Rest, Nest, Join, Away, Down };
    enum class EHop : uint8 { Fork, Leap, Trunk, Ground };
    // One part of that way: off this limb, or from the soil, and onto the next.
    struct FHop
    {
        EHop Kind=EHop::Fork;
        int32 From=INDEX_NONE, To=INDEX_NONE;
        int Tree=INDEX_NONE;
        double Leave=0, Land=0;
    };
    enum class EEvent : uint8 { None, Groom, Fruit, Play, Threat, Defend, Left, Reciprocate, Count };
    enum class ERequest : uint8 { Call, Groom, Share, Display };

    struct FTemper
    {
        const TCHAR* Name;
        int Mesh;
        double Bold, Social, Curious, Aggressive;
    };
    extern const FTemper CastList[TroopSize];
    const TCHAR* Activity(EAction State);
    const TCHAR* Recollection(EEvent Event);

    struct FBond
    {
        double Trust=0, Fear=0;
        EEvent Last=EEvent::None;
        int Times[int(EEvent::Count)]={};
        void Record(EEvent What,double Delta,double Alarm=0.);
        double Affinity() const { return Trust-Fear*.8; }
    };

    struct FMember
    {
        TWeakObjectPtr<APrimalPawn> Pawn;
        TWeakObjectPtr<UStaticMeshComponent> Fig;
        FBond Memory[TroopSize];
        EAction State=EAction::Rest;
        int Peer=INDEX_NONE, Tree=INDEX_NONE;
        FVector Goal=FVector::ZeroVector, Start=FVector::ZeroVector;
        double Age=0, Limit=0, Hunger=0, Fatigue=0, Company=0, ClimbHeight=0;
        double Cooldown=0, Voice=0, Reply=0, Song=-1 /* how open the mouth is in a call that is heard, 0 to 1 */, LastDistance=0, Blocked=0;
        double Face=0, Side=1, LastTag=0, ContactTime=0;
        bool Descending=false, Giving=false;
        bool Lies=false;  // rests on its back this time
        bool Drowsy=false; // on its way to a place to rest
        double Sprawl=0;  // or sits with the legs out by this much
        // In the trees: the parts of the way that are left, and the place at its end.
        TArray<FHop> Way;
        EErrand Errand=EErrand::Follow;
        int32 Limb=INDEX_NONE;
        double Spot=0, Stay=0, Pause=0, Stuck=0, NextWay=0, Round=0;
        int Passing=0;     // steps past this one on a stout limb, -1 is the player
        double PassLeft=0, PassSide=1;
        double Hold=0;    // waits for one on the trunk
        int Over=0;       // goes round the trunk above (1) or below (-1) the limb it wants
        bool Under=false; // past somebody, below the limb
        FVector Aim=FVector::ZeroVector, Aim2=FVector::ZeroVector;
        // Hops that this animal could not make.
        TSet<FIntPoint> Refused;
        int Visits[int(EAction::Count)]={};
        bool Available() const;
    };
}

// Owned by the player pawn. No map actors, controllers, singleton state or
// asset edits. Both normal play and the instrumented route use the same Step.
struct FPrimalTroop
{
    using EAct=PrimalSocial::EAction;
    using ERequest=PrimalSocial::ERequest;
    using EEvent=PrimalSocial::EEvent;
    using FMember=PrimalSocial::FMember;
    static constexpr int Count=PrimalSocial::TroopSize;
    static TSharedPtr<FPrimalTroop> Start(APrimalPawn& Player);
    void Stop();
    void Play(float Dt);
    // Draws the chimps that are far enough away with their lighter meshes.
    void Detail();
    friend class SPrimalInterface;
    friend class APrimalPawn; // the speed study restarts the troop
    friend class UPrimalSound; // gives them their voices
    bool ReviewTick(float& Dt);
    float Aperture(float Original) const;

private:
    explicit FPrimalTroop(APrimalPawn& Player);
    APrimalPawn& Host;
    APrimalForest& Forest;
    FMember Members[Count];
    FRandomStream Random;
    double Seconds=0, Remainder=0, NextChoice=0, NextCall=0, NextDisplay=0, ToastUntil=0;
    double SaveAfter=0, Gather=0, NextGather=0, NextVisit=25., GroupFocus=0;
    FVector Home=FVector::ZeroVector, LastPlayer=FVector::ZeroVector;
    int Fruit=PrimalSocial::FoodCapacity, Focus=INDEX_NONE, PlayerMesh=INDEX_NONE;
    bool Panel=false, Testing=false, Study=false, Timed=false, Solo=false, SaveEnabled=false, Dirty=false;
    bool Keys=false, Reel=false, TreeTest=false;
    double PausedAt=0, StartZoom=0;
    FString Toast, SavePath;
    APrimalPawn& P(int I) const { return *Members[I].Pawn.Get(); }
    FVector At(int I) const;
    double Gap(int I,int J) const;
    bool Grounded(int I) const;
    bool Ready() const;
    bool Spawn();
    void Place();
    bool Safe(FVector Point,double Radius,int IgnoreTree=INDEX_NONE) const;
    FVector Pick(FVector Center,double Inner,double Outer,int I);
    FVector Steering(int I,FVector Goal,double Speed,bool Sprint) const;
    bool PickTree(int I);
    void Move(int I);
    // Ways through the trees. See PrimalTroopTrees.cpp.
    struct FWay { int32 To; float Leave, Land, Cost; bool Leap; };
    struct FSpot { FVector At; float Travel, Radius, Slope; };
    TArray<TArray<FWay>> Ways;
    TArray<TArray<FSpot>> Spots;
    TMap<int32,TArray<int32>> Roots;
    // How long the player has been up in the trees, or down on the soil.
    FVector LastStick=FVector::ZeroVector;
    int Canopy=INDEX_NONE; // whom -TroopCanopy= films
    double PlayerUp=0, PlayerDown=0;
    void MapTrees();
    bool Perched(int I) const;
    bool Settled(int I) const { return Grounded(I) || Perched(I); }
    bool InTrees(int I) const;
    bool LeftBehind(int I) const; // the player has moved on
    bool FindWay(int I);
    bool PlanWay(int I,TFunctionRef<double(int32,const FSpot&)> Price);
    bool CanLeap(int I,PrimalSocial::FHop& Hop);
    bool SetOff(int I,PrimalSocial::EErrand What,int Other=INDEX_NONE);
    void Arrive(int I);
    void Refuse(int I,const TCHAR* Why);
    FVector OnBark(int I,int32 Goal);
    int Blocked(int I,FVector Way) const;
    void MoveInTrees(int I);
    void ChooseInTrees(int I);
    void PairUp(int Giver,int Receiver);
    void ReviewTrees();
    TArray<int32> StoutLimbs() const;
    double Overlap(int I,int J) const; // cm that two bodies are inside each other
    int32 ByNest(const TArray<int32>& Places) const; // the limb closest to a place for a nest
    void SitOn(int32 Limb);
    void FilmTrees(int Who);
    bool OnTrunk(int I,int Tree,FVector Place) const;
    void Gesture(int I);
    double Bite(int I,int& Number) const; // how far it is with one bite, below 0 before the first
    FVector Middle(int I) const;          // of the body on the ground, also of one that lies down
    bool RoomToLie(int I,FVector Seat,double& Face) const;
    void LieDown(int I); // or walk to a place where it can
    void ShowFig(int I);
    FVector TouchPoint(int I) const;
    void Step();
    void Set(int I,EAct What,double Duration,int Other=INDEX_NONE);
    void Choose(int I);
    void BreakPair(int I,bool Interrupted);
    void Approach(int Giver,int Receiver);
    void SocialStep(int I);
    void Challenge(int I,int Victim);
    int Target() const;
    bool Request(ERequest What,int TargetId);
    void Remember(int I,int Other,EEvent Event,double Trust,double Alarm=0.);
    void ReadMemory();
    void SaveMemory();
    void Notice(const FString& Message);
    void Check(bool Ok,const TCHAR* Label);
    void Review();
    void TestInput();
    void StudyFrame();
    void Sample();
    void InspectSkin(int I);
    int Frame=0, Failures=0;
    struct FMeasures
    {
        double Travel[Count]={}, PeakHeight[Count]={}, MinRatio=100., PeakStep=0, PeakStretch=0;
        double ReachSum=0, ReachWorst=0, MaxAway=0, SkinLow=DBL_MAX, SkinHigh=-DBL_MAX;
        int SkinSamples=0;
        int Lying=0, Bites=0; // frames on the back, and the most bites in a meal
        double Deepest=0; // cm that two bodies are inside each other
        int DeepFrames[2]={}; // on limbs and elsewhere, more than 6 cm
        int Contacts=0, Touching=0, CloseFrames=0, WetFrames=0, Misses=0, Invalid=0;
        int Activities[int(EAct::Count)]={};
        FVector Last[Count]={};
        int Refusals=0, Leaps=0, Falls=0, Plans=0, Lost=0;
        double PlanWorst=0;
    } Stats;
};
