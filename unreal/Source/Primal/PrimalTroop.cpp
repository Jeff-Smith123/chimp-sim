#include "PrimalTroop.h"
#include "PrimalPawn.h"
#include "PrimalForest.h"
#include "PrimalCoat.h"
#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

static TAutoConsoleVariable<int32> TroopDetail(TEXT("primal.TroopDetail"),1,
    TEXT("Meshes of the other chimps. 0: always every hair, 1: lighter ones from a few metres away, 2: always the lighter ones"));

namespace PrimalSocial
{
    // Temperaments are gameplay choices. Neither age nor sex determines rank.
    const FTemper CastList[TroopSize]={
        {TEXT("You"), -1,.5,.5,.5,.5},
        {TEXT("Sela"), 1,.61,.92,.36,.08},
        {TEXT("Pip"),  2,.33,.78,.97,.05},
        {TEXT("Kito"), 0,.90,.34,.57,.83}
    };
    const TCHAR* Activity(EAction State)
    {
        static const TCHAR* const Names[]={
            TEXT("Resting"),TEXT("Exploring"),TEXT("Foraging"),TEXT("Feeding"),
            TEXT("Climbing"),TEXT("Catching up"),TEXT("Answering"),TEXT("Approaching"),
            TEXT("Grooming"),TEXT("Being groomed"),TEXT("Giving chase"),TEXT("Playing"),
            TEXT("Displaying"),TEXT("Backing off"),TEXT("Intervening"),TEXT("Watching"),
            TEXT("On its way"),TEXT("Nesting")};
        static_assert(UE_ARRAY_COUNT(Names)==int(EAction::Count));
        return Names[int(State)];
    }
    const TCHAR* Recollection(EEvent Event)
    {
        static const TCHAR* const Notes[]={
            TEXT("No encounter yet"),TEXT("You groomed them"),TEXT("You shared a fig"),
            TEXT("You played together"),TEXT("You threatened them"),
            TEXT("You stepped in"),TEXT("You walked away"),TEXT("Groomed you")};
        static_assert(UE_ARRAY_COUNT(Notes)==int(EEvent::Count));
        return Notes[int(Event)];
    }

    bool FMember::Available() const
    {
        return State==EAction::Rest || State==EAction::Roam || State==EAction::Forage
            || State==EAction::Watch || State==EAction::Return;
    }

    void FBond::Record(EEvent What,double Delta,double Alarm)
    {
        Last=What;
        Times[int(What)]=FMath::Min(1000000,Times[int(What)]+1);
        Trust=FMath::Clamp(Trust+Delta,-MemoryLimit,MemoryLimit);
        Fear=FMath::Clamp(Fear+Alarm,0.,1.);
    }
}

using namespace PrimalSocial;

FPrimalTroop::FPrimalTroop(APrimalPawn& Player)
    : Host(Player), Forest(*Player.Valley), Random(Forest.Seed+717)
{
    Members[0].Pawn=&Player;
    Members[1].Memory[2].Trust=.74;
    Members[2].Memory[1].Trust=.85;
    Members[1].Memory[0].Trust=.19;
    Members[2].Memory[0].Trust=.12;
    Members[3].Memory[0].Trust=-.08;
    Members[3].Memory[1].Trust=.26;
    Members[3].Memory[2].Trust=-.04;
}

TSharedPtr<FPrimalTroop> FPrimalTroop::Start(APrimalPawn& Player)
{
    const TCHAR* Args=FCommandLine::Get();
    const bool Bench=FParse::Param(Args,TEXT("TroopBench"));
    const bool Alone=FParse::Param(Args,TEXT("Solo"));
    if ((Alone && !Bench) || (Player.Review && !FParse::Param(Args,TEXT("WithTroop"))) || !Player.Western() ||
        FParse::Param(Args,TEXT("InputStudy")) || FParse::Param(Args,TEXT("MenuStudy"))) return nullptr;
    TSharedPtr<FPrimalTroop> T=MakeShareable(new FPrimalTroop(Player));
    T->TreeTest=FParse::Param(Args,TEXT("TroopTrees"));
    T->Testing=T->TreeTest || FParse::Param(Args,TEXT("TroopReview"));
    T->Keys=FParse::Param(Args,TEXT("TroopInput"));
    T->Reel=FParse::Param(Args,TEXT("TroopReel"));
    T->Study=T->Reel || FParse::Value(Args,TEXT("TroopCanopy="),T->Canopy) || FParse::Param(Args,TEXT("TroopStudy"));
    T->Timed=Bench;
    T->Solo=Alone;
    int Seed;
    if (FParse::Value(Args,TEXT("TroopSeed="),Seed)) T->Random.Initialize(Seed);
    T->SaveEnabled=!Player.Review && !T->Testing && !T->Study && !T->Keys && !Bench && !FParse::Param(Args,TEXT("NoTroopSave"));
    T->SavePath=FPaths::ProjectSavedDir()/TEXT("Troop/Relationships.txt");
    if (T->SaveEnabled) T->ReadMemory();
    if (!Alone && !T->Spawn())
    {
        T->Stop();
        UE_LOG(LogTemp,Warning,TEXT("TROOP disabled. All three Western characters are required."));
        if (T->Testing || T->Study || T->Keys || Bench) FPlatformMisc::RequestExitWithStatus(false,1);
        return nullptr;
    }
    return T;
}

bool FPrimalTroop::Ready() const
{
    for (const FMember& M:Members) if (!M.Pawn.IsValid()) return false;
    return true;
}

bool FPrimalTroop::Spawn()
{
    for (int I=1;I<Count;++I)
    {
        auto* New=Host.GetWorld()->SpawnActorDeferred<APrimalPawn>(
            APrimalPawn::StaticClass(),FTransform::Identity,&Host,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if (!New) return false;
        Members[I].Pawn=New;
        New->TroopMember=true;
        New->AutoPossessAI=EAutoPossessAI::Disabled;
        New->Valley=&Forest;
        New->Scene=Host.Scene;
        New->FinishSpawning(FTransform::Identity);
        New->SetActorTickEnabled(false);
        New->View->Deactivate();
        // Extra overlapping local lights would change the player's exposure.
        New->CanopyLight->SetVisibility(false);
        New->SoilLight->SetVisibility(false);
        if (!New->SelectChimp(CastList[I].Mesh)) return false;
        New->FindLight();
        if (FApp::CanEverRender())
        {
            // Runtime-only prop. No map, skeleton, or baked materials are edited.
            auto* Form=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
            auto* Skin=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
            if (Skin && Form)
            {
                auto* Fig=NewObject<UStaticMeshComponent>(New);
                Fig->SetMobility(EComponentMobility::Movable);
                Fig->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Fig->SetupAttachment(New->Body);
                Fig->SetStaticMesh(Form);
                Fig->SetCastShadow(false);
                Fig->SetVisibility(false);
                Fig->SetRelativeScale3D(FVector(.057,.056,.066));
                auto* Flesh=UMaterialInstanceDynamic::Create(Skin,New);
                Flesh->SetVectorParameterValue(TEXT("Color"),FLinearColor(.30f,.045f,.012f,1.f));
                Fig->SetMaterial(0,Flesh);
                Fig->RegisterComponent();
                Members[I].Fig=Fig;
            }
        }
        New->Clock=2.47*I;
        New->SetActorHiddenInGame(Host.Menu);
    }
    MapTrees();
    Place();
    UE_LOG(LogTemp,Display,TEXT("TROOP ready seed=%d player=(%.0f,%.0f,%.0f)"),Random.GetInitialSeed(),At(0).X,At(0).Y,At(0).Z);
    return true;
}

void FPrimalTroop::ShowFig(int I)
{
    auto& M=Members[I];
    auto* Fig=M.Fig.Get();
    if (!Fig) return;
    auto& A=P(I);
    int Number;
    const double U=Bite(I,Number);
    const bool Show=M.State==EAct::Eat && A.Social.Reach>.9 && U>.24 && U<.60;
    if (Show!=Fig->IsVisible()) Fig->SetVisibility(Show);
    if (!Show) return;
    const int Hand=A.Social.Hand;
    const auto& Palm=A.Pose[A.Id.FindChecked(Hand?TEXT("handR"):TEXT("handL"))];
    Fig->SetRelativeLocation(Palm.TransformPosition(A.ContactPoint(Hand,true)+FVector(1.,Hand?3.3:-3.3,1.8)));
}

void FPrimalTroop::Stop()
{
    if (SaveEnabled && Seconds>0.) Dirty=true; // include fear that has faded since the last encounter
    SaveMemory();
    for (int I=1;I<Count;++I)
        if (auto* Animal=Members[I].Pawn.Get()) Animal->Destroy();
}

void FPrimalTroop::Place()
{
    Home=LastPlayer=At(0);
    PlayerMesh=Host.ChimpIndex;
    Host.Social={};
    Set(0,EAct::Rest,0.);
    // Start in the forward arc of the gameplay lens. If a tree or a stream
    // occupies the spot, search neighbouring dry ground before appearing.
    const FVector Offsets[]={{0,0,0},{211,-91,0},{289,84,0},{384,235,0}};
    for (int I=1;I<Count;++I)
    {
        auto& A=P(I);
        auto& M=Members[I];
        A.Pos=Home+Offsets[I].RotateAngleAxis(Host.Heading,FVector::UpVector);
        if (!Safe(A.Pos,57)) A.Pos=Pick(A.Pos,20.,260.,I);
        A.Pos.Z=Forest.HeightAt(A.Pos);
        A.Heading=A.LastHeading=(At(0)-A.Pos).Rotation().Yaw;
        A.Yaw=0;
        A.Speed=A.Outward=FVector::ZeroVector;
        A.LeaveNest();
        A.LimbAside=0;
        A.Tree=A.LimbUnderfoot=A.LeftLimb=A.LimbGoal=A.OnwardLimb=A.LeapFrom=A.LeapGoal=A.CatchGoal=A.LetGoOf=INDEX_NONE;
        A.Leaping=A.CarryOut=A.OnwardLeap=A.NestPress=false;
        A.Lift=A.HaulLeft=A.HangTurn=A.FlingLeft=A.HangBlend=A.StepUp=A.Cooldown=0;
        A.Mode=EPrimalMotion::Idle;
        A.WasGrounded=A.WasClimbing=false;
        A.Sit=A.Upright=A.Still=A.MountLeft=A.ClimbBlend=A.ClimbTransition=A.Boulder=0;
        A.Social={};
        A.Bucket=APrimalForest::Cell(A.Pos);
        Forest.Query(A.Pos,A.Nearby);
        A.SetActorLocationAndRotation(A.Pos,FRotator(0,A.Heading,0));
        A.Advance(PrimalSocial::TickSeconds,FVector::ZeroVector,false,false);
        M.Hunger=I==3?.74:.24;
        M.Company=I==1?.79:.34;
        M.Fatigue=.14;
        M.Voice=M.Cooldown=M.Reply=M.Stay=M.NextWay=0;
        M.Way.Reset();
        Set(I,EAct::Watch,I==1?3.:I==2?1.45:5.6,0);
        Stats.Last[I]=A.Pos;
        UE_LOG(LogTemp,Display,TEXT("TROOP %s offset=(%.0f,%.0f,%.0f)"),CastList[I].Name,(A.Pos-Home).X,(A.Pos-Home).Y,(A.Pos-Home).Z);
    }
}

FVector FPrimalTroop::At(int I) const { return P(I).Pos; }
double FPrimalTroop::Gap(int I,int J) const { return FVector::Dist(At(I),At(J)); }
bool FPrimalTroop::Grounded(int I) const
{
    const auto& A=P(I);
    return (A.Mode==EPrimalMotion::Idle || A.Mode==EPrimalMotion::Walk || A.Mode==EPrimalMotion::Sprint)
        && A.LimbUnderfoot==INDEX_NONE && Forest.River(A.Pos)<A.Pos.Z+4.;
}

void FPrimalTroop::Detail()
{
    if (!Ready()) return;
    // Compared side by side at 3.5 m through the lens of the game. A longer
    // lens, as in photo mode, brings the animal closer.
    constexpr double Far=330., Near=280.;
    const double Zoom=FMath::Tan(FMath::DegreesToRadians(39.))/FMath::Tan(FMath::DegreesToRadians(.5*Host.View->FieldOfView));
    const FVector Eye=Host.View->GetComponentLocation();
    const int Rule=TroopDetail.GetValueOnGameThread();
    for (int I=1;I<Count;++I)
    {
        auto& A=P(I);
        const bool Now=A.LightMesh && A.Body->GetSkinnedAsset()==A.LightMesh.Get();
        // Two limits, so that an animal on the line doesn't switch to and fro.
        const double Away=(FVector::Dist(Eye,A.Pos)-60.*A.BodyScale)/Zoom;
        A.DrawLight(Rule==1?Away>(Now?Near:Far):Rule>1);
    }
}

void FPrimalTroop::Play(float Dt)
{
    if (!Ready() || Host.Photo || Host.Menu || Host.Fly || !Host.Western()) return;
    auto* PC=Cast<APlayerController>(Host.GetController());
    if (!PC) return;
    for (int I=1;I<Count;++I)
    {
        auto& A=P(I);
        if (A.IsHidden()) A.SetActorHiddenInGame(false);
        A.KeepMuscles();
        if (A.LookIndex!=Host.LookIndex || A.Scene.CoatBounce!=Host.Scene.CoatBounce)
        {
            A.LookIndex=Host.LookIndex;
            A.Scene=Host.Scene;
            A.Body->SetCustomPrimitiveDataFloat(PrimalCoat::LightScaleIndex,A.Scene.CoatBounce*FMath::Exp2(Forest.DaylightStops));
        }
    }
    if (PlayerMesh!=Host.ChimpIndex)
    {
        // Switching in place is not a travel or respawn event.
        if (Members[0].State==EAct::Meet || Members[0].State==EAct::Groom || Members[0].State==EAct::Receive)
            BreakPair(0,false);
        PlayerMesh=Host.ChimpIndex;
        Host.Social={};
    }
    // A review starts its route after the troop has come into the world.
    if (FVector::Dist2D(At(0),LastPlayer)>1500. || (Host.Review && Seconds<=0.)) Place();
    LastPlayer=At(0);
    auto Hit=[&](FKey Key){ return PC->WasInputKeyJustPressed(Key); };
    if (Hit(EKeys::B) || Hit(EKeys::Gamepad_RightThumbstick)) Panel=!Panel;
    Focus=Target();
    const bool Modifier=PC->IsInputKeyDown(EKeys::Gamepad_LeftShoulder);
    if (Hit(EKeys::C) || (Modifier && Hit(EKeys::Gamepad_DPad_Up))) Request(ERequest::Call,Focus);
    else if (Hit(EKeys::G) || (Modifier && Hit(EKeys::Gamepad_DPad_Right))) Request(ERequest::Groom,Focus);
    else if (Hit(EKeys::R) || (Modifier && Hit(EKeys::Gamepad_DPad_Down))) Request(ERequest::Share,Focus);
    else if (Hit(EKeys::V) || (Modifier && Hit(EKeys::Gamepad_DPad_Left))) Request(ERequest::Display,Focus);
    Remainder+=FMath::Min(double(Dt),.1);
    while (Remainder>=PrimalSocial::TickSeconds)
    {
        Remainder-=PrimalSocial::TickSeconds;
        Step();
    }
    if (Dirty && Seconds>=SaveAfter) SaveMemory();
}

float FPrimalTroop::Aperture(float Original) const
{
    // Keep both animals readable during a close encounter. Leave the player's
    // depth-of-field settings alone in photo mode and further from the troop.
    return FMath::Lerp(Original,FMath::Max(Original,6.3f),float(GroupFocus));
}

void FPrimalTroop::Notice(const FString& Message)
{
    Toast=Message;
    ToastUntil=Seconds+3.4;
    if (Testing || Study || Keys) UE_LOG(LogTemp,Display,TEXT("TROOP %.1fs %s"),Seconds,*Message);
}

void FPrimalTroop::Remember(int I,int Other,EEvent Event,double Trust,double Alarm)
{
    Members[I].Memory[Other].Record(Event,Trust,Alarm);
    if (!Dirty) SaveAfter=Seconds+1.;
    Dirty=true;
}

void FPrimalTroop::SaveMemory()
{
    if (!Dirty || !SaveEnabled) return;
    FString Data=FString::Printf(TEXT("Troop2 %d\n"),Fruit);
    for (int I=0;I<Count;++I) for (int J=0;J<Count;++J) if (I!=J)
    {
        const auto& B=Members[I].Memory[J];
        Data+=FString::Printf(TEXT("%d %d %.6f %.6f %d"),I,J,B.Trust,B.Fear,int(B.Last));
        for (int N:B.Times) Data+=FString::Printf(TEXT(" %d"),N);
        Data+=TEXT("\n");
    }
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(SavePath),true);
    const FString Temp=SavePath+TEXT(".tmp");
    if (FFileHelper::SaveStringToFile(Data,*Temp,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
        && IFileManager::Get().Move(*SavePath,*Temp,true)) Dirty=false;
    else
    {
        UE_LOG(LogTemp,Warning,TEXT("TROOP could not save relationships"));
        SaveAfter=Seconds+30.;
    }
}

void FPrimalTroop::ReadMemory()
{
    TArray<FString> Lines;
    if (!FFileHelper::LoadFileToStringArray(Lines,*SavePath) || Lines.Num()!=1+Count*(Count-1)
        || !Lines[0].StartsWith(TEXT("Troop2 "))) return;
    FBond Parsed[Count][Count];
    int Row=1;
    for (int I=0;I<Count;++I) for (int J=0;J<Count;++J) if (I!=J)
    {
        TArray<FString> Fields;
        Lines[Row++].ParseIntoArrayWS(Fields);
        if (Fields.Num()!=5+int(EEvent::Count)) return;
        for (const FString& Field:Fields) if (!Field.IsNumeric()) return;
        if (FCString::Atoi(*Fields[0])!=I || FCString::Atoi(*Fields[1])!=J) return;
        auto& B=Parsed[I][J];
        B.Trust=FMath::Clamp(FCString::Atod(*Fields[2]),-1.,1.);
        B.Fear=FMath::Clamp(FCString::Atod(*Fields[3]),0.,1.);
        B.Last=EEvent(FMath::Clamp(FCString::Atoi(*Fields[4]),0,int(EEvent::Count)-1));
        for (int K=0;K<int(EEvent::Count);++K) B.Times[K]=FMath::Clamp(FCString::Atoi(*Fields[K+5]),0,1000000);
    }
    Fruit=FMath::Clamp(FCString::Atoi(*Lines[0].Mid(7)),0,FoodCapacity);
    for (int I=0;I<Count;++I) for (int J=0;J<Count;++J) Members[I].Memory[J]=Parsed[I][J];
}
