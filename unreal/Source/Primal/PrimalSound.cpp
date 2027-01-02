#include "PrimalSound.h"
#include "PrimalPawn.h"
#include "PrimalForest.h"
#include "PrimalTroop.h"
#include "AudioDevice.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "ISubmixBufferListener.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"

namespace
{
#include "PrimalCalls.inl"

using EAct=PrimalSocial::EAction;

// Measured with -Hear: the forest at about -25 dB, the loudest calls at -5.
constexpr double Level=1.4;
constexpr double SoundSpeed=34300; // cm in a second

struct FBird
{
    const TCHAR* Name;
    double Volume, Weight; // how loud, and how often compared to the others
    int Most;              // calls in a row from one perch
    double Gap;            // seconds from the end of one to the next
    bool Ground=false;     // in the undergrowth, not in a crown
};
// All of them live in the forests of western Uganda.
const FBird Singers[]={
    {TEXT("Cuckoo"),.75,1.4,7,1.1}, {TEXT("Longtail"),.6,.8,5,2.1}, {TEXT("Kingfisher"),.65,1.1,5,1.2},
    {TEXT("Chocolate"),.6,.7,2,7}, {TEXT("Tinkerbird"),.55,1.3,3,2.5}, {TEXT("Trogon"),.8,.9,2,5},
    {TEXT("Flufftail"),.6,.8,3,3.5,true}, {TEXT("Rufous"),.55,1,4,2.4}, {TEXT("Hylia"),.55,1.2,4,3.2},
    {TEXT("Antthrush"),.5,1.1,5,1.6,true}, {TEXT("Camaroptera"),.5,1,2,3,true}, {TEXT("Honeyguide"),.5,.8,2,4},
    {TEXT("Partridge"),.5,.5,2,6,true}, {TEXT("Alethe"),.5,1,4,2.2,true}, {TEXT("Bristlebill"),.55,.8,3,2.6,true},
    {TEXT("Klaas"),.55,.9,4,2.6}, {TEXT("Hornbill"),.95,.6,2,3}, {TEXT("Turaco"),.95,.6,3,2.2}, {TEXT("Dove"),.7,1.1,2,5}};
}

UPrimalSound::UPrimalSound()
{
    PrimaryComponentTick.bCanEverTick=true;
    // After the animals have moved and the camera stands.
    PrimaryComponentTick.TickGroup=TG_PostUpdateWork;
}

void UPrimalSound::Start(APrimalPawn& Player)
{
    float Hear=0;
    FParse::Value(FCommandLine::Get(),TEXT("Hear="),Hear);
    if ((Player.Review && Hear<=0) || !Player.GetWorld()->GetAudioDeviceRaw()) return;
    auto* Sound=NewObject<UPrimalSound>(&Player,TEXT("Sound"));
    Sound->Host=&Player;
    Sound->Hear=Hear;
    Sound->Dice.Initialize(Hear>0?7:int32(FPlatformTime::Cycles()));
    if (!Sound->Load()) return;
    Player.Ears=Sound;
    Sound->RegisterComponent();
}

bool UPrimalSound::Load()
{
    const double Clock=FPlatformTime::Seconds();
    auto Find=[this](const FString& Name)
    {
        auto* Wave=LoadObject<USoundWave>(nullptr,*FString::Printf(TEXT("/Game/Primal/Sound/%s.%s"),*Name,*Name),nullptr,LOAD_NoWarn|LOAD_Quiet);
        if (Wave) Waves.Add(FName(*Name),Wave);
        return Wave!=nullptr;
    };
    auto Row=[&](const TCHAR* Group)
    {
        int N=0;
        while (Find(FString::Printf(TEXT("%s%d"),Group,N+1))) ++N;
        Counts.Add(Group,N);
    };
    for (const TCHAR* Name:{TEXT("Day"),TEXT("Insects"),TEXT("Wind"),TEXT("Rain"),TEXT("River1"),TEXT("River2"),TEXT("Under"),TEXT("Drips")}) Find(Name);
    if (Waves.IsEmpty())
    {
        UE_LOG(LogTemp,Warning,TEXT("PRIMAL sound: no recordings. Run tools/sounds.py and Build.ps1 Sounds."));
        return false;
    }
    for (const TCHAR* Group:{TEXT("Hoot"),TEXT("Far"),TEXT("Scream"),TEXT("Bark"),TEXT("Hoo"),TEXT("Step"),TEXT("Brush"),TEXT("Shake"),
        TEXT("Twig"),TEXT("Snap"),TEXT("Grab"),TEXT("Land"),TEXT("Wade"),TEXT("Stroke"),TEXT("Splash")}) Row(Group);
    for (const auto& B:Singers) if (!Find(B.Name)) Row(B.Name);

    // Up to Near a sound is as loud as it was recorded. From there it fades by
    // about 60 dB until Gone, and the leaves swallow the treble first.
    const struct { double Near, Gone, Treble; } Limits[Reaches]={{150,3200,3000},{350,19000,2600},{900,15000,3200},{350,5200,2200},{60000,60000,20000}};
    for (const auto& L:Limits)
    {
        auto* Range=NewObject<USoundAttenuation>(this);
        auto& A=Range->Attenuation;
        A.bAttenuate=A.bSpatialize=true;
        A.DistanceAlgorithm=EAttenuationDistanceModel::NaturalSound;
        A.dBAttenuationAtMax=-60;
        A.AttenuationShape=EAttenuationShape::Sphere;
        A.AttenuationShapeExtents=FVector(L.Near,0,0);
        A.FalloffDistance=FMath::Max(1.,L.Gone-L.Near);
        A.bAttenuateWithLPF=true;
        A.LPFRadiusMin=L.Near;
        A.LPFRadiusMax=L.Gone;
        A.LPFFrequencyAtMin=20000;
        A.LPFFrequencyAtMax=L.Treble;
        Ranges.Add(Range);
    }

    // Where the water is, every three metres.
    const auto& Land=*Host->Valley;
    for (int A=0;A<256;A+=2)
        for (int B=0;B<256;B+=2)
            if (Land.Water.IsValidIndex(A+256*B) && Land.Water[A+256*B]>-99999.f)
            {
                FVector P((B-127.5)*150,(127.5-A)*150,0);
                P.Z=Land.River(P);
                if (P.Z>Land.HeightAt(P)+5) Banks.Add(P);
            }
    UE_LOG(LogTemp,Display,TEXT("PRIMAL sound recordings=%d water=%d load=%.0f ms"),Waves.Num(),Banks.Num(),(FPlatformTime::Seconds()-Clock)*1000);
    return true;
}

// One of a row of alike recordings, never the same twice running.
USoundWave* UPrimalSound::Any(const TCHAR* Group)
{
    const int N=Counts.FindRef(Group);
    if (!N) return Waves.FindRef(Group);
    int& Before=Last.FindOrAdd(Group,0);
    int I=Dice.RandRange(1,N);
    if (I==Before) I=I%N+1;
    Before=I;
    return Waves.FindRef(FName(*FString::Printf(TEXT("%s%d"),Group,I)));
}

UAudioComponent* UPrimalSound::Bed(const TCHAR* Name)
{
    auto* Wave=Waves.FindRef(Name).Get();
    if (!Wave) return nullptr;
    auto* C=UGameplayStatics::CreateSound2D(this,Wave,1,1,Dice.FRandRange(0,Wave->Duration*.9f),nullptr,false,false);
    if (!C) return nullptr;
    C->bAutoDestroy=false;
    C->SetVolumeMultiplier(0.001f);
    C->Play(Dice.FRandRange(0,Wave->Duration*.9f));
    return C;
}

UAudioComponent* UPrimalSound::Play(USoundWave* Wave,FVector At,double Volume,double Pitch,EReach Reach,USceneComponent* On)
{
    if (!Wave || Volume<.01) return nullptr;
    if (Hear>0) ++Heard.FindOrAdd(Wave->GetFName());
    Volume*=1-.85*Submerged;
    auto* Range=Ranges[Reach].Get();
    auto* C=On?UGameplayStatics::SpawnSoundAttached(Wave,On,NAME_None,At,FRotator::ZeroRotator,EAttachLocation::KeepWorldPosition,true,Volume,Pitch,0,Range)
        :UGameplayStatics::SpawnSoundAtLocation(this,Wave,At,FRotator::ZeroRotator,Volume,Pitch,0,Range);
    if (C && Submerged>.5)
    {
        C->SetLowPassFilterEnabled(true);
        C->SetLowPassFilterFrequency(600);
    }
    return C;
}

void UPrimalSound::Foley(const TCHAR* Group,FVector At,double Volume,double Pitch)
{
    // Nobody hears the steps of a chimp on the other side of the river.
    if (FVector::DistSquared(At,Ear)>FMath::Square(3200.)) return;
    Play(Any(Group),At,Volume*Dice.FRandRange(.82f,1.1f),Pitch*Dice.FRandRange(.93f,1.07f),Body);
}

void UPrimalSound::TickComponent(float Dt,ELevelTick Type,FActorComponentTickFunction* Function)
{
    Super::TickComponent(Dt,Type,Function);
    auto* Device=GetWorld()->GetAudioDeviceRaw();
    if (!Host || !Host->Valley || !Device) return;
    Dt=FMath::Min(Dt,.1f);
    Now+=Dt;
    Ear=Host->View->GetComponentLocation();
    Submerged+=((Ear.Z<Host->Valley->River(Ear)?1.:0.)-Submerged)*(1-FMath::Exp(-Dt*9.));
    const bool Paused=Host->Menu && Host->UI.Root!=EPrimalPage::Title;
    Loud+=(Level*.01*Host->UI.Volume*(Paused?.4:1)-Loud)*(1-FMath::Exp(-Dt*(Now<4?.9:5.)));
    Device->SetTransientPrimaryVolume(Loud);
    Forest(Dt);
    Water(Dt);
    Birds();
    Seen.SetNum(PrimalSocial::TroopSize);
    const bool Playing=!Host->Menu && !Host->Fly && !Host->Photo;
    if (Playing)
    {
        Watch(*Host,0,Dt);
        if (Host->Troop)
            for (int I=1;I<PrimalSocial::TroopSize;++I)
                if (auto* A=Host->Troop->Members[I].Pawn.Get()) Watch(*A,I,Dt);
    }
    else for (auto& S:Seen) S.Known=false;
    if (!Paused) Voices(Dt);
    // What a sound sets off may add to the list.
    for (int I=0;I<Queue.Num();)
    {
        if (Queue[I].At>Now) { ++I; continue; }
        const auto Do=MoveTemp(Queue[I].Do);
        Queue.RemoveAt(I);
        Do();
    }
    if (Hear>0) Record();
}

void UPrimalSound::EndPlay(const EEndPlayReason::Type Reason)
{
    for (auto* C:{Day.Get(),Insects.Get(),Wind.Get(),Rain.Get(),Under.Get()}) if (C) C->Stop();
    for (auto& C:Streams) if (C) C->Stop();
    if (Fall) Fall->Stop();
    Queue.Empty();
    Super::EndPlay(Reason);
}

// ------------------------------------------------------------- the forest

void UPrimalSound::Forest(double Dt)
{
    if (!Day) { Day=Bed(TEXT("Day")); Insects=Bed(TEXT("Insects")); Wind=Bed(TEXT("Wind")); Under=Bed(TEXT("Under")); }
    const double Storm=Host->Scene.Rain;
    if (Storm>0 && !Rain) Rain=Bed(TEXT("Rain"));
    const bool Dawn=Host->LookIndex==3;
    // Up in the crowns there is more wind and fewer crickets.
    const double High=FMath::Clamp((Ear.Z-Host->Valley->HeightAt(Ear))/1800.,0.,1.);
    // Slow swells of no common length, so that nothing seems to repeat.
    auto Swell=[this](double Seconds,double Depth){ return 1-Depth+Depth*(.5+.5*FMath::Sin(Now*2*PI/Seconds)); };
    const double Air=1-.97*Submerged, Ease=1-FMath::Exp(-Dt*1.5);
    auto Mix=[&](UAudioComponent* C,double Goal)
    {
        if (!C) return;
        // Going under is sudden. Everything else drifts.
        const double Was=C->VolumeMultiplier;
        C->SetVolumeMultiplier(FMath::Max(.001,Was+(Goal*Air-Was)*(Submerged>.02?.3:Ease)));
    };
    Mix(Day,(Dawn?1.15:1)*(1-.6*Storm)*Swell(47,.25)*(1-.25*High));
    Mix(Insects,(Dawn?.4:.75)*(1-.75*Storm)*Swell(71,.45)*(1-.45*High));
    Mix(Wind,(.35+.75*High+.25*Storm)*Swell(29,.4));
    Mix(Rain,Storm*(1.1-.1*High));
    if (Under) Under->SetVolumeMultiplier(FMath::Max(.001,.9*Submerged));
}

void UPrimalSound::Water(double Dt)
{
    if (Streams.IsEmpty())
        for (const TCHAR* Name:{TEXT("River1"),TEXT("River2")})
        {
            auto* C=Play(Waves.FindRef(Name),Ear,.011,1,River);
            if (C) C->bAutoDestroy=false;
            Streams.Add(C);
        }
    if (const FVector Foot=Host->Valley->Falls;!Foot.IsZero())
    {
        // The fall is deeper than the river and carries much further.
        if (!Fall)
        {
            Fall=Play(Waves.FindRef(TEXT("River2")),Foot,.011,.72f,River);
            if (Fall) Fall->bAutoDestroy=false;
        }
        if (Fall) Fall->SetVolumeMultiplier(FMath::Max(.001,2.6*(1-.9*Submerged)*FMath::Min(1.,Now*.4)));
    }
    if (Now>=NextBank && Banks.Num())
    {
        NextBank=Now+.3;
        // The nearest water, and the nearest that is well apart from it, so
        // that the river has a length to the ear as well.
        FVector Found[2];
        double Best[2]={DBL_MAX,DBL_MAX};
        for (const auto& P:Banks) if (const double D=FVector::DistSquared(P,Ear);D<Best[0]) { Best[0]=D; Found[0]=P; }
        for (const auto& P:Banks) if (const double D=FVector::DistSquared(P,Ear);D<Best[1] && FVector::DistSquared2D(P,Found[0])>FMath::Square(1400.)) { Best[1]=D; Found[1]=P; }
        for (int I=0;I<2;++I)
        {
            if (Best[I]==DBL_MAX) continue;
            if (StreamFar[I]>=1e6) StreamAt[I]=Found[I];
            StreamFar[I]=0;
            StreamAt[I]+=(Found[I]-StreamAt[I])*.35;
        }
    }
    for (int I=0;I<Streams.Num();++I)
        if (auto* C=Streams[I].Get())
        {
            C->SetWorldLocation(FMath::VInterpTo(C->GetComponentLocation(),StreamAt[I],Dt,4));
            C->SetVolumeMultiplier(FMath::Max(.001,(I?.75:.95)*(1-.95*Submerged)*FMath::Min(1.,Now*.4)));
        }
}

void UPrimalSound::Birds()
{
    if (Now<NextBird || Now<Hush) return;
    const double Storm=Host->Scene.Rain;
    NextBird=Now+Dice.FRandRange(2.2f,8.5f)*(1+1.8*Storm)*(Host->LookIndex==3?.55:1);
    double Sum=0;
    for (const auto& B:Singers) Sum+=B.Weight;
    double Pick=Dice.FRand()*Sum;
    const FBird* Bird=Singers;
    for (const auto& B:Singers) { Bird=&B; if ((Pick-=B.Weight)<0) break; }
    // A crown within earshot, or a spot near the foot of that tree.
    const auto& Trees=Host->Valley->Trees;
    FVector Perch=FVector::ZeroVector;
    bool Found=false;
    for (int Try=0;Try<60 && !Found && Trees.Num();++Try)
    {
        const auto& T=Trees[Dice.RandRange(0,Trees.Num()-1)];
        const double Away=FVector::Dist2D(T.Base,Ear);
        if (Away<1300 || Away>6500) continue;
        Perch=T.Base+FVector(0,0,Bird->Ground?40:T.Height*Dice.FRandRange(.45f,.85f));
        Found=true;
    }
    if (!Found) return;
    const int Calls=Dice.RandRange(1,Bird->Most);
    // The same animal keeps its voice.
    auto* Wave=Any(Bird->Name);
    if (!Wave) return;
    const double Pitch=Dice.FRandRange(.96f,1.04f);
    for (int I=0;I<Calls;++I)
        Later(I*(Wave->Duration+Bird->Gap*Dice.FRandRange(.85f,1.25f)),[this,Wave,Perch,Pitch,Bird]{ if (Now>=Hush) Play(Wave,Perch,Bird->Volume,Pitch,UPrimalSound::Bird); });
}

// ------------------------------------------------------------- the bodies

void UPrimalSound::Watch(APrimalPawn& A,int I,double Dt)
{
    using EMove=EPrimalMotion;
    auto& S=Seen[I];
    const double Scale=A.BodyScale, Weight=A.ChimpIndex==2?.7:A.ChimpIndex==1?.9:1.;
    const FVector Foot=A.Pos+FVector(0,0,8);
    const double Pace=A.Speed.Size2D();
    const double Depth=A.Valley->River(A.Pos)-A.Pos.Z;
    const bool Wood=A.LimbUnderfoot!=INDEX_NONE;
    const bool Ground=A.Mode==EMove::Idle || A.Mode==EMove::Walk || A.Mode==EMove::Sprint;
    const EMove Was=EMove(S.Mode);
    const bool Flew=Was==EMove::Jump || Was==EMove::Fall;
    // A new start or a place far away isn't a movement.
    const bool Same=S.Known && FVector::DistSquared(A.Pos,S.Place)<FMath::Square(300.);

    if (Same && A.Mode!=Was)
    {
        if (A.Mode==EMove::Swim)
        {
            if (Flew && S.Fall>150) Foley(TEXT("Splash"),Foot,FMath::Clamp(S.Fall/700,.35,1.)*Weight);
            else Foley(TEXT("Wade"),Foot,.6*Weight,.9);
        }
        else if (Was==EMove::Swim && Waves.Contains(TEXT("Drips"))) Play(Waves.FindRef(TEXT("Drips")),Foot,.4*Weight,Dice.FRandRange(.95f,1.1f),Body);
        else if (Flew && Ground)
        {
            const double Hit=FMath::Clamp(S.Fall/750,.15,1.)*Weight;
            if (Wood) { Foley(TEXT("Shake"),Foot,.75*Hit); Foley(TEXT("Grab"),Foot,.8*Hit,.8); if (Hit>.5) Foley(TEXT("Twig"),Foot,.5); }
            else if (Depth>8) Foley(Depth>35?TEXT("Splash"):TEXT("Wade"),Foot,.8*Hit);
            else { Foley(TEXT("Land"),Foot,.9*Hit); if (Hit>.45) Foley(TEXT("Brush"),Foot,.5*Hit); }
            S.LastStep=Now;
        }
        else if (Flew && (A.Climbing() || A.Hanging())) { Foley(TEXT("Grab"),Foot+FVector(0,0,100),.95*Weight); Foley(TEXT("Shake"),Foot+FVector(0,0,120),.6*Weight); }
        else if (A.Mode==EMove::Jump)
        {
            if (Wood || Was==EMove::Swing) Foley(TEXT("Shake"),Foot,.55*Weight);
            else if (A.Climbing() || Was==EMove::Climb) Foley(TEXT("Grab"),Foot,.7*Weight);
            else Foley(TEXT("Brush"),Foot,.55*Weight);
        }
    }

    // Hands and feet, as they take the weight.
    for (int L=0;L<4;++L)
    {
        const bool Down=Ground && A.Planted[L];
        if (Same && Down && !S.Down[L] && Now-S.LastStep>.055)
        {
            S.LastStep=Now;
            const FVector At=A.Anchors[L].IsNearlyZero()?Foot:A.Anchors[L];
            const double Hard=FMath::Clamp(.16+Pace/620,.16,1.)*Weight;
            if (Depth>7) Foley(TEXT("Wade"),At,.75*Hard,Depth>30?.9:1.05);
            else if (Wood)
            {
                Foley(TEXT("Grab"),At,.42*Hard,.78);
                if (Dice.FRand()<.3*Hard) Foley(TEXT("Brush"),At,.4*Hard);
            }
            else
            {
                Foley(TEXT("Step"),At,.95*Hard);
                if (Dice.FRand()<.05*Hard) Foley(TEXT("Twig"),At,.6*Hard);
            }
        }
        S.Down[L]=Down;
        const bool Held=(A.Climbing() || A.Hanging() && L<2) && A.Holds[L].Locked;
        // Single holds stand out. All four of a fast climber would rattle.
        if (Same && Held && !S.Held[L] && A.Mode==Was && Now>S.NextGrab)
        {
            S.NextGrab=Now+Dice.FRandRange(.2f,.34f);
            Foley(TEXT("Grab"),A.Holds[L].Point,(A.Hanging()?.75:L<2?.6:.42)*Weight);
            if (A.Hanging()) Foley(TEXT("Brush"),A.Holds[L].Point,.42*Weight);
            else if (Dice.FRand()<.12) Foley(TEXT("Brush"),A.Holds[L].Point,.3*Weight);
        }
        S.Held[L]=Held;
    }

    // Leaves that the body pushes aside: undergrowth at a run, twigs in the air.
    const bool Sweeps=Ground && Pace>230 && Depth<5 || A.Hanging() && A.HangSpeed.Size()>260;
    if (Same && Sweeps && Now>S.NextLeaves)
    {
        Foley(TEXT("Brush"),Foot+FVector(0,0,45*Scale),FMath::Clamp(Pace/900,.2,.6)*Weight);
        S.NextLeaves=Now+Dice.FRandRange(.7f,2.1f);
    }

    if (A.Mode==EMove::Swim)
    {
        const int Stroke=FMath::FloorToInt(2*A.Phase);
        if (Same && Stroke!=S.Stroke) Foley(TEXT("Stroke"),Foot+FVector(0,0,70*Scale),(.28+.5*A.SwimDrive)*Weight);
        S.Stroke=Stroke;
    }
    // Shaking the water out of the coat.
    if (Same && A.ShakeTime<A.ShakeLength && S.Shake>=A.ShakeLength)
    {
        Foley(TEXT("Brush"),Foot+FVector(0,0,50),.6*Weight,1.3);
        if (Waves.Contains(TEXT("Drips"))) Play(Waves.FindRef(TEXT("Drips")),Foot,.5*Weight,1.15,Body);
    }
    S.Shake=A.ShakeTime;

    // A nest: a branch is bent in and cracks, and at the end leaves are added.
    if (Same && A.NestStep!=S.NestStep && A.NestStep!=INDEX_NONE)
    {
        const FVector At=Foot+FVector(0,0,40);
        Foley(TEXT("Shake"),At,.4*Weight);
        if (A.NestStep<APrimalForest::NestBranches) Later(.55,[this,At,Weight]{ Foley(TEXT("Snap"),At,.45*Weight); });
    }
    S.NestStep=A.NestStep;

    if (A.Airborne()) S.Fall=FMath::Max(0.,-A.Lift);
    S.Mode=int(A.Mode);
    S.Place=A.Pos;
    S.Known=true;
}

// ------------------------------------------------------------- the voices

double UPrimalSound::Sing(int I,const TCHAR* Group,double Volume)
{
    auto* A=I?(Host->Troop?Host->Troop->Members[I].Pawn.Get():nullptr):Host;
    auto* Wave=Any(Group);
    if (!A || !Wave || !Seen.IsValidIndex(I)) return 0;
    auto& S=Seen[I];
    if (auto* Before=S.Song.Get()) Before->FadeOut(.18f,0);
    // A smaller throat has a higher voice.
    const double Pitch=(A->ChimpIndex==2?1.24:A->ChimpIndex==1?1.08:1.)*Dice.FRandRange(.97f,1.03f);
    S.Song=Play(Wave,A->Pos+FVector(0,0,70*A->BodyScale),Volume*(A->ChimpIndex==2?.75:1.),Pitch,Voice,A->GetRootComponent());
    S.Mouth=nullptr;
    for (const auto& M:Mouths()) if (Wave->GetFName()==FName(M.Name)) S.Mouth=&M.Open;
    S.Began=Now;
    if (Volume>.5) Hush=FMath::Max(Hush,Now+Wave->Duration*.6+Dice.FRandRange(1.f,4.f));
    return Wave->Duration/Pitch;
}

// Another community, somewhere beyond what the player can see.
double UPrimalSound::FarGroup(double Volume)
{
    auto* Wave=Any(TEXT("Far"));
    if (!Wave) return 0;
    LastGroup=Now;
    const FVector Way=FRotator(0,Dice.FRandRange(-180.f,180.f),0).Vector();
    Play(Wave,Ear+Way*4000+FVector(0,0,500),Volume,Dice.FRandRange(.95f,1.08f),Far);
    return Wave->Duration;
}

void UPrimalSound::Voices(double Dt)
{
    auto* T=Host->Troop.Get();
    for (int I=0;T && I<PrimalSocial::TroopSize;++I)
    {
        auto& M=T->Members[I];
        auto& S=Seen[I];
        // The mouth follows the recording.
        M.Song=-1;
        if (S.Mouth && S.Song.IsValid() && S.Song->IsPlaying())
        {
            const double Beat=(Now-S.Began)*S.Song->PitchMultiplier*MouthBeats;
            const int K=FMath::FloorToInt(Beat);
            auto Open=[&](int N){ return S.Mouth->IsValidIndex(N)?(*S.Mouth)[N]/99.:0.; };
            M.Song=FMath::Lerp(Open(K),Open(K+1),Beat-K);
        }
        const auto* A=M.Pawn.Get();
        if (!A || Host->Menu || Host->Fly) { S.Voice=M.Voice; S.State=int(M.State); continue; }
        const double Away=FVector::Dist(A->Pos,Ear);
        if (M.Voice>S.Voice+.25)
        {
            if (M.State==EAct::Challenge)
            {
                // A display: barks, or a hoot that ends on a trunk.
                if (Dice.FRand()<.4) Sing(I,TEXT("Hoot"),.85);
                else for (int K=0,N=Dice.RandRange(2,4);K<N;++K) Later(K*Dice.FRandRange(.5f,.8f),[this,I]{ Sing(I,TEXT("Bark"),.85); });
            }
            else if (M.State==EAct::Guard) Sing(I,TEXT("Bark"),.85);
            else if (I==0)
            {
                const double Long=Sing(0,TEXT("Hoot"),.9);
                if (Long>0 && Now-LastGroup>25 && Dice.FRand()<.55)
                    Later(Long+Dice.FRandRange(1.5f,5.f),[this]{ FarGroup(.5); if (Host->Troop) Host->Troop->Notice(TEXT("Far away, another group answers.")); });
            }
            // They join in while the caller builds up, as a party does.
            else if (M.State==EAct::Answer) Later(Dice.FRandRange(1.2f,3.2f)+I*.7+Away/SoundSpeed,[this,I]{ Sing(I,TEXT("Hoot"),.8); });
        }
        S.Voice=M.Voice;
        if (S.State!=int(M.State))
        {
            if ((M.State==EAct::Yield || M.State==EAct::Chase && Dice.FRand()<.3) && Now>S.NextScream && Dice.FRand()<.6)
            {
                S.NextScream=Now+14;
                Sing(I,TEXT("Scream"),.7);
            }
            S.State=int(M.State);
        }
        // Quiet hoos keep a resting or feeding party together.
        if (S.NextMurmur<=0) S.NextMurmur=Now+Dice.FRandRange(8.f,40.f);
        if (I && Now>S.NextMurmur)
        {
            S.NextMurmur=Now+Dice.FRandRange(16.f,55.f);
            const bool Calm=M.State==EAct::Rest || M.State==EAct::Eat || M.State==EAct::Forage || M.State==EAct::Groom || M.State==EAct::Receive || M.State==EAct::Nest;
            if (Calm && Away<2500 && !(S.Song.IsValid() && S.Song->IsPlaying()))
                for (int K=0,N=Dice.RandRange(1,3);K<N;++K) Later(K*Dice.FRandRange(.8f,1.5f),[this,I]{ Sing(I,TEXT("Hoo"),.5); });
        }
    }
    if (Now<NextGroup) return;
    NextGroup=Now+Dice.FRandRange(75.f,190.f);
    const double Long=FarGroup(Dice.FRandRange(.25f,.45f));
    if (Dice.FRand()<.45) Later(Long*.8+Dice.FRandRange(0.f,4.f),[this]{ FarGroup(.3); });
    // Sometimes one of ours calls back.
    if (T && !Host->Menu && !Host->Fly && Dice.FRand()<.4)
    {
        const int I=Dice.RandRange(1,PrimalSocial::TroopSize-1);
        Later(Long*.7+Dice.FRandRange(0.f,3.f),[this,I]
        {
            if (Host->Troop && Host->Troop->Members[I].Available()) Sing(I,TEXT("Hoot"),.8);
        });
    }
}

// --------------------------------------------------------------- the test

void UPrimalSound::Record()
{
    auto* Device=GetWorld()->GetAudioDeviceRaw();
    // Otherwise the mixer may suspend a silent bus and give no samples.
    struct FKeepMixActive final : ISubmixBufferListener
    {
        virtual bool IsRenderingAudio() const override { return true; }
        virtual void OnNewSubmixBuffer(const USoundSubmix*,float*,int32,int32,int32,double) override {}
    };
    static TSharedRef<ISubmixBufferListener,ESPMode::ThreadSafe> Listener=MakeShared<FKeepMixActive,ESPMode::ThreadSafe>();
    static bool Recording=false;
    if (!Recording)
    {
        Recording=true;
        Device->RegisterSubmixBufferListener(Listener,Device->GetMainSubmixObject());
        Device->StartRecording(nullptr,Hear+5);
        return;
    }
    // One call of each kind, so that a short run has heard them all.
    static int Asked=0;
    if (Host->Troop && Now>4+14*Asked && Asked<4)
    {
        ++Asked;
        Host->Troop->Members[0].Voice=Asked%2?1.7:0;
        if (Asked==2) Sing(1,TEXT("Scream"),.7);
        if (Asked==4) { Sing(2,TEXT("Bark"),.85); FarGroup(.5); }
    }
    if (Now<Hear) return;
    float Channels=0,Rate=0;
    const auto& Samples=Device->StopRecording(nullptr,Channels,Rate);
    Device->UnregisterSubmixBufferListener(Listener,Device->GetMainSubmixObject());
    TArray<int16> Pcm;
    Pcm.Reserve(Samples.Num());
    float Peak=0;
    for (float V:Samples) { Peak=FMath::Max(Peak,FMath::Abs(V)); Pcm.Add(int16(FMath::Clamp(V,-1.f,1.f)*32767)); }
    TArray<uint8> File;
    auto Text=[&](const char* V){ File.Append(reinterpret_cast<const uint8*>(V),4); };
    auto Number=[&](uint32 V,int Bytes){ for (int B=0;B<Bytes;++B) File.Add(uint8(V>>(8*B))); };
    const uint32 Size=Pcm.Num()*2, Step=uint32(Channels)*2;
    Text("RIFF"); Number(36+Size,4); Text("WAVE"); Text("fmt "); Number(16,4); Number(1,2); Number(uint32(Channels),2);
    Number(uint32(Rate),4); Number(uint32(Rate)*Step,4); Number(Step,2); Number(16,2); Text("data"); Number(Size,4);
    File.Append(reinterpret_cast<const uint8*>(Pcm.GetData()),Size);
    FFileHelper::SaveArrayToFile(File,*(FPaths::ProjectSavedDir()/TEXT("Heard.wav")));
    FString List;
    for (const auto& Each:Heard) List+=FString::Printf(TEXT(" %s=%d"),*Each.Key.ToString(),Each.Value);
    UE_LOG(LogTemp,Display,TEXT("PRIMAL heard seconds=%.0f channels=%.0f rate=%.0f peak=%.3f:%s"),Now,Channels,Rate,Peak,*List);
    Hear=0;
    FPlatformMisc::RequestExit(false);
}
