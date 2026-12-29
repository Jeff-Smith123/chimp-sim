#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "PrimalMenu.h"
#include "PrimalMuscle.h"
#include "PrimalTroopPose.h"
#include "PrimalPawn.generated.h"

class APrimalForest;
class UPoseableMeshComponent;
class UCameraComponent;
class URectLightComponent;

enum class EPrimalGraphics : uint8 { Balanced, High, Cinematic };

UCLASS()
class APrimalMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    APrimalMode();
};

UCLASS()
class APrimalHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};

enum class EPrimalMotion : uint8 { Idle, Walk, Sprint, Jump, Fall, Climb, Rock, Swim, Swing };

// The light, air and exposure of the whole scene. One set of numbers drives
// play, photo mode and the review shots. Any field can be overridden from
// the command line or a -LookFile line, for example "SunYaw=165 Fog=.05".
struct FPrimalLook
{
    // Sun: angles in degrees, strength relative to the baked daylight unit.
    // This angle slips under the canopy and lights the fig and the trail. A
    // wide, weak disc is a hazy morning. Above 6 the sun patches look staged.
    float SunPitch=-32,SunYaw=-75,Sun=3.4f,SunSize=2.4f,SunG=.97f,SunB=.92f,Shafts=1.7f;
    // Sky dome and the unshadowed canopy fill. More fill means flatter form.
    float Sky=8.5f,Fill=.28f;
    // Mist. Start distances in cm. Higher Glow scatters more towards the lens.
    float Fog=.028f,FogStart=700,FogR=.52f,FogG=.60f,FogB=.54f,Falloff=.44f;
    float AirStart=600,Air=1.15f,Glow=.4f;
    // Exposure in stops, metered for the shade under the trees as a wildlife
    // photographer would. The flythrough sees full sun and has its own.
    float Exposure=3.85f,Aerial=.85f;
    float Saturation=.94f,Contrast=1,Toe=.55f,Bloom=.15f,Vignette=0,Occlusion=1.04f,Sharp=0;
    // Contrast kept in areas brighter than their surroundings. A camera's
    // sensor holds detail in a sun patch that a fixed exposure would bleach.
    float Highlights=.55f;
    // Light on the chimp from the canopy opening, in lumens, and the strength
    // of the bounce light built into the coat and eye materials.
    float Coat=32,CoatBounce=.25f;
    // Light coming back up from the bright trail, in lumens. It opens the
    // shaded legs and rump. Much above 5 the thin hair there looks bare.
    float Soil=5;
    // The camera that films it. Stop is the aperture of the follow camera and
    // Blur the share of a 1/30 s frame that its shutter is open. Zero is off.
    float Stop=0,Blur=0,Grain=0,Fringe=0;
    // Split pushes shade towards blue and highlights towards amber. Halo
    // warms the glow around bright leaves, as light spreading in film does.
    float Split=1,Halo=0,Slope=.88f,Shoulder=.26f;
    // Sway moves the sun flecks with the wind overhead. Spray lets the river
    // leave drops on the lens.
    float Sway=1,Spray=0;
    // Rain wets every surface, fills the hollows and falls around the camera.
    float Rain=0;
    // Brightness of the sky dome for each colour. It follows the sun, so a
    // cloudy sky with little sun needs more, and less blue.
    float DomeR=1,DomeG=1,DomeB=1;
    // Below 1, Shadows opens the dark side of the animal without touching the
    // black of deep shade. Lift is the faint veil that film has over black.
    float Shadows=1,Lift=0;
    // Looks the player can switch between. The bake and the review use the first.
    static constexpr int Count=5;
    static const TCHAR* Name(int Look);
    static FPrimalLook Preset(int Look);
    void Parse(const TCHAR* Text);
    // Set every light and the mist in a level. Used by the bake and by play.
    void Light(UWorld* World,float Unit) const;
};

UCLASS()
class APrimalPawn : public APawn
{
    GENERATED_BODY()
public:
    APrimalPawn();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float Dt) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void CalcCamera(float Dt,struct FMinimalViewInfo& Out) override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UPoseableMeshComponent> Body;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> View;
    UPROPERTY(VisibleAnywhere) TObjectPtr<URectLightComponent> CanopyLight;
    UPROPERTY(VisibleAnywhere) TObjectPtr<class UPointLightComponent> SoilLight;
    // What Body wears: every hair, or fewer for a troop member further away.
    UPROPERTY() TObjectPtr<class USkeletalMesh> FullMesh;
    UPROPERTY() TObjectPtr<class USkeletalMesh> LightMesh;
    // The single hairs of the player's chimp.
    UPROPERTY() TObjectPtr<class UPrimalFollicles> Follicles;
    UPROPERTY() TObjectPtr<APrimalForest> Valley;
    UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> Lens;

    EPrimalMotion Mode=EPrimalMotion::Idle;
    bool Climbing() const { return Mode==EPrimalMotion::Climb || Mode==EPrimalMotion::Rock; }
    // Among the limbs, where wood may stand in the view.
    bool Aloft() const;
    bool Hanging() const { return Mode==EPrimalMotion::Swing; }
    bool Airborne() const { return Mode==EPrimalMotion::Jump || Mode==EPrimalMotion::Fall; }
    bool Menu=false, Fly=false, Review=false, Photo=false;
    double Energy=1;
    int ChimpIndex=-1;
    int PlayLimit=60;
    const TCHAR* GraphicsName() const;
    int LookIndex=0;
    double LookShown=0;
    bool Western() const { return ChimpIndex>=0; }
    // State of the menus and the display. See PrimalMenu.cpp.
    FPrimalInterface UI;
    FPrimalPad Gamepad;
    void MenuRows(TArray<FPrimalRow>& Rows) const;
    FString MenuNote(EPrimalItem Item) const;
    // Whether the nest next to the chimp is finished.
    bool NestReady() const;
    FString PhotoSettings() const;
    bool OutOfBreath() const { return Tired; }
private:
    friend struct FPrimalTroop;
    friend class SPrimalInterface;
    FTroopPose Social;
    TSharedPtr<struct FPrimalTroop> Troop;
    bool TroopMember=false;
    bool SelectChimp(int Choice);
    // The same animal with fewer hairs and triangles, for one a few metres
    // away. Does nothing if the bake has none. Same bones, so the pose carries over.
    void DrawLight(bool Light);
    void FindLight();
    // How far this animal looks to be from a camera, in cm at the lens of play.
    double SeenFrom(const UCameraComponent& Eye) const;
    // Single hairs in place of the cards while the camera is close. Only for
    // the player's chimp. See PrimalHair.h.
    void ShowStrands();
    void ShowCards(bool On);
    int StrandFrames=0;
    double BodyScale=1;
    void ToggleMenu();
    void OpenInterface();
    void ShowTitle();
    void ShowPage(EPrimalPage Page);
    void MenuChoose(EPrimalItem Item);
    void MenuChange(EPrimalItem Item,int Step);
    void MenuView(double Dt);
    void MenuStudy(double Dt);
    void PortraitCamera(double Dt);
    void TickInterface(class APlayerController* PC,double Dt);
    void TickMenu(class APlayerController* PC,double Dt);
    EPrimalHint CurrentHint() const;
    // Controller and scripted input. See PrimalInput.cpp.
    void ReadPad(class APlayerController* PC);
    FIntPoint MenuStep(class APlayerController* PC,double Dt);
    void InputStudy(class APlayerController* PC);
    void LoadSettings();
    void SaveSettings() const;
    EPrimalGraphics Graphics=EPrimalGraphics::Balanced;
    void ApplyRendering();
    void ApplyLook();
    void SetLook(int Look);
    void FollowFocus();
    void WetLens(double Dt);
    UPROPERTY() TObjectPtr<class UMaterialInterface> SwayPattern;
    double LensDrops=0, LensUnder=0;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Shower;
    FPrimalLook Scene;
    void ResetPlayer();
    // Grab is a press of the grab key, and Hold whether it is down.
    void Advance(double Dt,FVector Stick,bool Run,bool Jump,bool Grab=false,bool Hold=false);
    void Animate(double Dt,double Travel);
    void ClimbContacts(double Dt);
    // Climbing, swimming and the changes between them. See PrimalOffGround.inl.
    void UpdateOffGround(double Dt);
    void Mount(bool Run);
    void KeepEnds();
    void BlendEnds(int Limb,FVector& Wrist,FQuat& Grip);
    FVector SwimStroke(int Limb,double Cycle,FVector Root,FQuat& Grip) const;
    double HoldHeight() const;
    double BreathingLift() const;
    double Shake(double Lag) const;
    static constexpr double ShakeLength=1.35;
    double MountLeft=0, MountTime=.3, MountRise=0, MountZ=0, MountGap=0, MountWind=0;
    int FreeHand=1;
    double Jolt=0, JoltSpeed=0, Cling=0, FreeArm=0, PushOff=0, Effort=0;
    double Slide=0, SlideStep=0, CoilTime=1, Coil=0, Wading=0, SwimTransition=0, SwimDrive=0, Ashore=0, ShakeTime=ShakeLength, ShakePower=0;
    bool WasSwimming=false, ShakeDue=false;
    FVector MountFeet[2], PushPoint[2];
    void Camera(double Dt);
    // Muscles, shoulder blades and soft tissue. See PrimalMuscle.inl.
    struct FMuscle
    {
        int Bone=0;
        FVector Centre=FVector::ZeroVector, Axis=FVector::ForwardVector, Out=FVector::UpVector;
        double Tone=0;
        FVector Sway=FVector::ZeroVector, Rate=FVector::ZeroVector, Speed=FVector::ZeroVector, Last=FVector::ZeroVector;
        bool Known=false, Fresh=false;
    };
    FMuscle Muscles[PrimalMuscle::Count];
    float MuscleMap[PrimalMuscle::Rows*PrimalMuscle::Columns*4]={};
    double MuscleBreath=0;
    void ResetMuscles();
    void MuscleWork(double (&Work)[PrimalMuscle::Count],double (&Slip)[2]) const;
    void UpdateMuscles(double Dt);
    // Hands the state of the muscles to the coat and skin materials.
    void ShowMuscles();
    void KeepMuscles();
    void DressMuscles();
    UPROPERTY() TObjectPtr<class UTexture2D> MuscleTexture;
    void WaterTrail();
    void ResetCoat();
    void UpdateCoat(double Dt);
    TArray<int32> CoatBones;
    TArray<float> Moisture;
    int32 WakeCount=0;
    float LastWake=-10;
    void TogglePhoto();
    void FigPortrait();
    void PhotoCamera();
    void SavePhoto();
    FVector PhotoPivot, PhotoOrigin;
    FRotator PhotoOrbit, PhotoStartRotation;
    double PhotoDistance=390, PhotoLens=46, PhotoHeight=0, PhotoPan=0, PhotoTilt=0, PhotoYaw=0;
    float PhotoStartFov=68, PhotoStartExposure=0;
    int32 PhotoExposureSteps=0;
    bool PhotoSharp=false;
    float PhotoAperture=0.f;
    void RunChecks();
    void CaptureReview();
    void SpeedStudy(const FString& Path);
    void Release(double Speed);
    // The canopy. LimbUnderfoot is the limb underfoot, or INDEX_NONE on the soil.
    // See PrimalLimbs.inl.
    double Footing(FVector P) const;
    FVector FootingSlope(FVector P) const;
    FVector Narrow(FVector P) const;
    void FindPerch();
    void LeapTo(int32 Goal,FVector Target);
    FVector BesideLimbs(FVector Radial,double Height);
    bool StepOntoLimb(double Up,double& Aside);
    FVector AlongLimb(FVector Wish,double Dt);
    void TakeFork(FVector Way);
    double StepUp=0;
    void KeepBalance(FVector Wish,double Dt);
    void RunLimbChecks();
    bool StartLimbRoute();
    void StepLimbRoute();
    // The one limb that a troop member is on its way to, or NoLimb. Always
    // INDEX_NONE for the player, whose stick decides.
    static constexpr int32 NoLimb=-2;
    int32 LimbGoal=INDEX_NONE;
    // How far beside the top of the limb it keeps, cm. The troop steps aside for
    // each other with it. Always 0 for the player.
    double LimbAside=0;
    int32 LimbUnderfoot=INDEX_NONE, LeftLimb=INDEX_NONE, LeapFrom=INDEX_NONE, LeapGoal=INDEX_NONE;
    // Aimed leaps, see PrimalLeap.inl.
    struct FLeapGoal
    {
        double Cost=1.e9, Air=0, Lift=0, Travel=0;
        int32 Limb=INDEX_NONE;
        int Trunk=INDEX_NONE;
        bool Hands=false;
        FVector Place=FVector::ZeroVector, Pace=FVector::ZeroVector, Aside=FVector::ZeroVector;
    };
    static double FlightTime(FVector Way,double Pace);
    bool ClearFlight(FVector From,FVector Go,double Up,double Air,int32 FromLimb,int32 ToLimb,int ToTrunk);
    bool FindLeap(FVector Way,double Pace,bool Wide,FLeapGoal& Best);
    void TakeLeap(const FLeapGoal& Goal);
    bool LeapFromLimb(FVector Wish);
    bool LeapFromTrunk(FVector Stick);
    int LeapTree=INDEX_NONE;
    // Where the feet come down, and in how many seconds.
    FVector LeapAim=FVector::ZeroVector;
    double LeapLeft=0;
    // How much the camera turns along with the limb or the leap, 0 to 1.
    double WoodFollow=0;
    // On past a trunk: the limb on its other side that leads the same way.
    void LookBeyond(FVector Way);
    FVector RoundTrunk(FVector Stick);
    int32 OnwardLimb=INDEX_NONE;
    double OnwardSide=1;
    bool OnwardLeap=false;
    FVector OnwardWay=FVector::ForwardVector;
    // The jump key was pressed shortly before the landing.
    double JumpWait=0;
    TArray<int32> InTheWay;
    // The push of the stick in the world, before a limb guides it.
    FVector StickWay=FVector::ZeroVector;
    // Building a nest from living branches, see PrimalNest.inl.
    int32 NestNear() const;
    int32 NestAhead(int32 Kept) const;
    bool StartNestRoute(int32 Nest);
    void NestWork(double Dt,FVector& Stick,bool& Jump,bool& Grab);
    void LeaveNest();
    void AimBranch(int Step);
    double NestFloor(FVector P,double Bark) const;
    void NestHand(int I,FVector Root,FVector& Pad,FQuat& Grip);
    double NestGrip(int I) const;
    void RunNestChecks();
    int32 NestAt=INDEX_NONE, NestLeft=INDEX_NONE;
    bool NestPress=false, NestSettled=false;
    int NestStep=INDEX_NONE, NestLead=0;
    double NestReach[2]={}, NestTake[2]={}, NestSlip=0, NestShift=0, NestEffort=0, NestTurn=0, NestLeave=0, NestYaw=0, NestAid=0, NestFar=0, NestClear=0;
    FVector NestFrom[2], NestHeld[2];
    // The pull from a trunk up onto a limb, see Haul().
    void StartHaul(int32 Goal,FVector Target);
    void Haul(double Dt);
    FVector HaulLimb(int I,FQuat& Grip);
    double HaulGrip(int I) const;
    // The bound past a trunk to the limb on its other side, see PrimalPass.inl.
    bool StartPass(FVector Way);
    FVector PassPoint(double U) const;
    bool ClearPass(int32 FromLimb,int32 ToLimb);
    void Pass(double Dt);
    double PassTouch(int I) const;
    FVector PassLimb(int I,double Dt,FQuat& Grip);
    FQuat BarkGrip(int I,FVector Radial,double Height,double Hug) const;
    int PassTree=INDEX_NONE;
    bool PassLeap=false;
    double PassPace=0, PassHop=0, PassRoll=0;
    double HaulLeft=0, HaulTime=1, HaulYaw=0, HaulTurn=0, HaulArc=0, HaulSide=1;
    // Hanging below a limb and swinging along it. See PrimalSwing.inl. The
    // hips are the weight of a pendulum that hangs from HangPivot. HangHand
    // carries them while the other hand reaches for the next hold.
    double Bulky(double Radius) const;
    double ArmReach() const;
    FVector HangHook(int32 Limb,double Travel,FVector Aside) const;
    double HangLength(double Radius) const;
    void HangHold(int I,double Over);
    bool NextHold(int32& Limb,double& Travel,FVector Way,double Step) const;
    void StartHang(int32 Limb,double Travel,int Hand);
    void HangSwing(double Dt,FVector Wish,bool Run,bool Jump,bool Grab);
    void Turnover(double Dt);
    void StartTurnover(bool Up);
    bool AimLeap(FVector Way,FVector Thrown);
    void LetGo(FVector Way,bool Aimed);
    void Fling(double Dt);
    void OffTheWood();
    bool GrabTrunk(FVector Way,bool Run);
    bool CatchLimb(bool Reaching);
    void HangLimbs(int I,FVector Root,FVector& Goal,FQuat& Grip) const;
    double HangGrip(int I) const;
    void RunSwingChecks();
    void RunRoamChecks(bool Steers=true);
    // A player who runs one way through the canopy: 1 while on the wood, 0 in
    // the air and -1 on the ground.
    int RoamStep(double Way,int F,bool Steers=true);
    bool StartRoam(int N,int Tries);
    double RoamStill=0;
    int RoamTries=0;
    bool StartSwingRoute(int32 Limb=INDEX_NONE);
    void StepSwingRoute(int F);
    int32 HangOn[2]={INDEX_NONE,INDEX_NONE}, CatchGoal=INDEX_NONE, LetGoOf=INDEX_NONE;
    double HangAt[2]={}, HangRope=0, HangGive=0, HangReach=0, HangTurn=0, HangTime=1, HangTight=0, HangSide=1, HangBlend=0, HangShift=0, HangTwist=0, HangDuck=0, CatchAt=0, CatchLeft=0;
    int HangHand=0, HangHolds=0;
    bool HangUp=false, HangSettled=false, HangDone=false;
    // Height of the arc below the hold, and how fast the body follows it.
    double HangArc=0, HangRise=0;
    bool HangFresh=true;
    FVector HangPivot=FVector::ZeroVector, HangBob=FVector::ZeroVector, HangSpeed=FVector::ZeroVector, HangFrom=FVector::ZeroVector, HangSlip=FVector::ZeroVector, HangCarry=FVector::ZeroVector, HangPrior=FVector::ZeroVector, HangAside=FVector::RightVector;
    FVector FlingFrom=FVector::ZeroVector, FlingTo=FVector::ZeroVector;
    double FlingLeft=0, FlingTime=.13;
    double HangWait=0, HangPass=1, HangPassTime=.2;
    FQuat HangGripFrom=FQuat::Identity;
    // How freely it can climb on below a limb, from 0 to 1.
    double ClimbRoom=1, ClimbStuck=0, ClimbSide=0;
    FVector HaulFrom, HaulTo, HaulHold[2], HaulRest[4];
    bool Leaping=false, CarryOut=false;
    TArray<int32> Around;
    // The follow camera, see PrimalView.inl. Orbit is how far it has stepped
    // round something behind the chimp and OrbitUp how far over it, in degrees.
    FVector FollowPoint(double Dt);
    FVector FollowTarget(double Look,double Clearance) const;
    double FollowSlope(double Up) const;
    void StepAround(double Dt,double Turned);
    double OpenView(FVector From,FVector Back,double Full,double Margin,bool& Solid) const;
    double Orbit=0, OrbitUp=0, LookYaw=0, Lowered=0;
    TArray<int32> Overhead;
    // The lens keeps out of thick wood. LensShift is how far that has moved it, and
    // nothing nearer than NearCut is drawn.
    FVector KeepClear(FVector At,double Dt);
    FVector LensShift=FVector::ZeroVector;
    double NearCut=10;
    // The soil without its rocks or else the limb, how far rocks raise the
    // body, and what the body stands on.
    double Bare(FVector P) const;
    double Ride() const;
    void StandOnRocks(double Dt);
    double Boulder=0, StepTo[4]={}, StepOver[4]={};
    FVector Pos, Speed, Outward, Focus;
    double Heading=0, Yaw=0, Pitch=18, Zoom=430, Boom=430, Delay=0, Time=0;
    double Lift=0, Cooldown=0, Landing=0, Recovery=0;
    // Holds are in world space, independent of the yaw of the follow camera.
    struct FHold
    {
        FVector Point=FVector::ZeroVector, Start=FVector::ZeroVector;
        FQuat Rotation=FQuat::Identity, From=FQuat::Identity;
        double Reach=0;
        FVector2D Vary=FVector2D::ZeroVector;
        bool Locked=false, FromEnd=false;
    };
    FHold Holds[4];
    TMap<int,FVector> FingerPads,ToePads;
    FVector SupportShift=FVector::ZeroVector;
    FVector2D ClimbTravel=FVector2D::ZeroVector, ClimbAxis=FVector2D::ZeroVector;
    double ClimbPhase=0, ClimbPower=0, ClimbTransition=0, ClimbSign=1, ClimbPace=1, StartBlend=0;
    int HoldCount=0;
    FVector BendWay[4]={FVector::ZeroVector,FVector::ZeroVector,FVector::ZeroVector,FVector::ZeroVector};
    bool WasClimbing=false;
    FTransform PreviousEnds[4];
    bool Tired=false;
    int32 Tree=-1;
    TArray<int32> Nearby;
    FIntPoint Bucket;
    double Phase=0, Clock=0, ClimbBlend=0, SwimBlend=0, AirBlend=0, Lean=0, Roll=0;
    // Component-space offsets from wrist/ankle in the unrotated bind pose.
    FVector ContactPoint(int Limb,bool OnGround) const
    {
        if (Western())
        {
            if (Limb<2 && !OnGround && (Climbing() || Hanging())) return FVector(-1,0,-20);
            const FName Pads[]={"knuckleL","knuckleR","soleL","soleR"};
            const FName Ends[]={"handL","handR","footL","footR"};
            return Bind[Id.FindChecked(Pads[Limb])]-Bind[Id.FindChecked(Ends[Limb])];
        }
        if (OnGround) return Limb<2?FVector(1.2,0,-19):FVector(6.2,0,-9.9);
        return Limb<2?FVector(1.2,0,-18):FVector(6.2,0,-8.8);
    }
    double BodyCompression=0, Gallop=0, Bank=0, PreviousSpeed=0, Braking=0;
    double LastCycle[4]={};
    bool Planted[4]={};
    FVector Anchors[4];
    // PrimalGround.inl. Limbs on the ground and in the air. Shown is where a
    // pad was drawn last, Swing the share of a step that is done, and Waiting
    // a pad that stays down until its next turn in the gait cycle.
    struct FStride { double Cycle,Duty,Advance,Travel,Stance,Run; FVector Forward; bool Moving; };
    struct FStep { FVector Pad=FVector::ZeroVector; double Arc=0; };
    FVector RestTrack(int I,double Rest,double Run) const;
    void GroundState(double Dt,bool OnGround);
    void PlantAll();
    void TouchDown();
    FStep StepLimb(int I,double Dt,const FStride& Gait,FVector Track,double Pace,bool Seated);
    void HangingHand(int I,double Tall,FVector& Pad,FQuat& Grip);
    void WadingHand(int I,FVector& Pad,FQuat& Grip);
    void SeatedHand(int I,double Seat,FVector& Pad,FQuat& Grip);
    FVector AirLimb(int I,double Dt);
    FVector LiftFrom[4], Bound[4], Shown[4], AirPad[4];
    double Swing[4]={}, Overreach[4]={}, Reached[4]={}, RollOff[4]={}, Touching[4]={}, Late[4]={};
    bool Waiting[4]={}, Early[4]={}, WasGrounded=false, Striding=false;
    // Body response: acceleration, turning in rad/s and the give of the limbs.
    double Surge=0, LastAlong=0, TurnRate=0, LastHeading=0, Dip=0, DipSpeed=0, AirTime=0, AirLift=0, AirPitch=0;
    // A quiet moment, in seconds, and the resting behaviours it leads to.
    double Still=0, Sit=0, Scratch=0, ChestScratch=0, Yawn=0, Upright=0;
    bool Curious=false;
    // How far a canter has opened into a gallop, which side leads it, and
    // the slant of the body while walking, which passes one foot inside the
    // hands and the other outside.
    double Extended=0, LeadSide=0, Slant=0, SlantGoal=1;
    // No two steps land quite alike.
    int StepCount=0;
    FVector2D Uneven[4]={};
    // The compass direction in which each hand and foot was set down.
    double PadYaw[4]={};
    static double Chance(int Seed);
    bool RestInReview=false;
    TArray<FVector> Bind;
    TArray<FTransform> Pose;
    TMap<FName,int32> Id;
    int32 Frame=0, Failures=0;
    struct FRouteSample { double Tick,Gpu,Game,Render; };
    TArray<FRouteSample> RouteSamples;
    int Trips=0;
    int32 SwimFrames=0;
    double NoseClearance=0, PeakWet=0, CrownWet=0;
};
