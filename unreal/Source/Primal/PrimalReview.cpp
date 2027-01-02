#include "PrimalPawn.h"
#include "PrimalForest.h"
#include "PrimalHair.h"
#include "GroomComponent.h"
#include "PrimalTroop.h"
#include "Camera/CameraComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UnrealClient.h"
#include "ContentStreaming.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "DynamicRHI.h"
#include "RenderTimer.h"
#include "AudioDevice.h"
#include "ISubmixBufferListener.h"
#include "Engine/World.h"
#include "Engine/SkeletalMesh.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "RenderingThread.h"
#include "EngineUtils.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Components/SkyLightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/ExponentialHeightFogComponent.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

// A picture is only worth judging once every texture has its sharpest level
// and no material shows its grey stand-in. Waits for both.
static void FinishLoading()
{
    // The headless checks have no texture streamer to ask.
    if (!FApp::CanEverRender()) return;
#if WITH_EDITOR
    if (GShaderCompilingManager && GShaderCompilingManager->IsCompiling()) GShaderCompilingManager->FinishAllCompilation();
#endif
    IStreamingManager::Get().StreamAllResources(5.f);
}

void Picture(const FString& Name,bool ShowUI,bool AddSuffix)
{
    if (!FApp::CanEverRender()) return;
    FinishLoading();
    const int32 Waiting=IStreamingManager::Get().GetNumWantingResources();
    const int64 Over=IStreamingManager::Get().GetRenderAssetStreamingManager().GetMemoryOverBudget();
    if (Waiting>0 || Over>0)
        UE_LOG(LogTemp,Warning,TEXT("PRIMAL blurry %s: %d textures still loading, %.0f MiB over budget"),*Name,Waiting,double(Over)/(1024.*1024.));
    FScreenshotRequest::RequestScreenshot(Name,ShowUI,AddSuffix);
}

#if WITH_EDITOR
#include "Rendering/SkeletalMeshModel.h"
#include "Rendering/SkeletalMeshLODModel.h"

// Inspect the actual weighted skin on a held frame. Work from the imported
// body rather than enabling CPU skinning or mesh readback during gameplay.
static void MeasureGripSkin(const APrimalForest& Valley,int Tree,const FTransform& Actor,
    const TArray<FTransform>& Pose,const TArray<FVector>& Bind,int Frame)
{
    const auto& Ref=Valley.Chimp->GetRefSkeleton();
    TArray<int> Region;
    Region.Init(INDEX_NONE,Ref.GetNum());
    const FName Base[]={"handL","handR","footL","footR"};
    for (int I=1;I<Ref.GetNum();++I)
    {
        Region[I]=Region[Ref.GetParentIndex(I)];
        for (int R=0;R<4;++R)
            if (Ref.GetBoneName(I)==Base[R]) Region[I]=R;
    }
    const auto& LOD=Valley.Chimp->GetImportedModel()->LODModels[0];
    TArray<double> Surface[4];
    FName Lowest[4];
    double Low[]={DBL_MAX,DBL_MAX,DBL_MAX,DBL_MAX};
    for (const auto& Section:LOD.Sections)
    {
        if (Section.MaterialIndex!=0) continue;
        for (const auto& V:Section.SoftVertices)
        {
            const int Dominant=Section.BoneMap[V.InfluenceBones[0]];
            const int R=Region[Dominant];
            if (R<0 || V.UVs[2].X<.48f) continue;
            FVector Point=FVector::ZeroVector;
            int Weight=0;
            for (int I=0;I<MAX_TOTAL_INFLUENCES && V.InfluenceWeights[I];++I)
            {
                const int Bone=Section.BoneMap[V.InfluenceBones[I]];
                Point+=V.InfluenceWeights[I]*Pose[Bone].TransformPosition(FVector(V.Position)-Bind[Bone]);
                Weight+=V.InfluenceWeights[I];
            }
            if (!Weight) continue;
            FVector World=Actor.TransformPosition(Point/Weight);
            double Gap=World.Z-Valley.HeightAt(World)-Valley.RockLift(World);
            if (Tree>=0)
            {
                const FVector Radial=World-Valley.Trees[Tree].Base;
                Gap=Radial.Size2D()-Valley.BarkRadius(Tree,Radial.GetSafeNormal2D(),World.Z);
            }
            if (Gap<Low[R]) { Low[R]=Gap; Lowest[R]=Ref.GetBoneName(Dominant); }
            Surface[R].Add(Gap);
        }
    }
    for (int R=0;R<4;++R)
    {
        auto& Gaps=Surface[R];
        if (Gaps.IsEmpty()) continue;
        Gaps.Sort();
        UE_LOG(LogTemp,Display,TEXT("PRIMAL surface sample=%d limb=%s n=%d min=%.3f p01=%.3f p05=%.3f at=%s"),
            Frame,*Base[R].ToString(),Gaps.Num(),Gaps[0],Gaps[Gaps.Num()/100],Gaps[Gaps.Num()/20],*Lowest[R].ToString());
    }
}
#endif

// Getting onto the limbs, staying on them and crossing over, on a sample of
// every limb in the level.
void APrimalPawn::RunLimbChecks()
{
    using M=EPrimalMotion;
    const int Count=Valley->Limbs.Num(), Tries=FMath::Min(Count,120);
    if (!Count) return;
    auto Test=[&](bool Ok,const TCHAR* Name)
    {
        UE_LOG(LogTemp,Display,TEXT("PRIMAL %s %s"),Ok?TEXT("PASS"):TEXT("FAIL"),Name);
        if (!Ok) ++Failures;
    };
    auto Step=[&](FVector Stick){ Advance(1./60,Stick,false,false); Camera(1./60); };
    auto Settle=[&](FVector At,double Turn)
    {
        ResetPlayer();
        Pos=At;
        Heading=Yaw=Turn;
        Mode=M::Fall;
        Cooldown=.4;
        PreviousSpeed=0;
    };
    int Landed=0, Wide=0, Sunk=0, Crossed=0, Ended=0, Fell=0, Stepped=0, Mounted=0, Kept=0, Climbs=0;
    double Worst=0;
    for (int N=0;N<Tries;++N)
    {
        const int I=int(int64(N)*Count/Tries);
        const auto Start=Valley->OnLimb(I,Valley->Limbs[I].Instance.GetLocation());
        auto Point=[&](double Share)
        {
            const auto& Line=Valley->Boughs[Valley->Limbs[I].Bough].Line;
            const auto& Q=Line[FMath::Clamp(int(Share*(Line.Num()-1)),0,Line.Num()-1)];
            return Valley->OnLimb(I,Valley->Limbs[I].Instance.TransformPosition(FVector(Q.X,Q.Y,Q.Z)));
        };
        const auto At=Point(.4);
        const double Out=At.Along.Rotation().Yaw;
        Settle(FVector(At.Middle.X,At.Middle.Y,At.Top+140.),Out);
        for (int K=0;K<90;++K) Step(FVector::ZeroVector);
        // Another one may lie just above it.
        const bool There=LimbUnderfoot!=INDEX_NONE && !Airborne();
        Landed+=There;
        if (!There) continue;
        for (int J=0;J<4;++J)
        {
            const auto Pad=Valley->OnLimb(LimbUnderfoot,Anchors[J]);
            Wide+=Pad.Aside>Pad.Radius*.75+1.;
            if (Pad.Aside>Pad.Radius*.75+1.) UE_LOG(LogTemp,Display,TEXT("PRIMAL limb %d pad %d at %.1f of %.1f, %.0f of %.0f along"),LimbUnderfoot,J,Pad.Aside,Pad.Radius,Pad.Travel,Pad.Length);
            Worst=FMath::Max(Worst,FMath::Abs(Anchors[J].Z-Pad.Top));
        }
        // Outwards until it stands on another limb, waits at the end or falls.
        bool Over=false, Leapt=false;
        int Steady=0;
        for (int K=0;K<60*14 && !Over;++K)
        {
            const auto Here=Valley->OnLimb(FMath::Max(0,LimbUnderfoot),Pos);
            if (LimbUnderfoot==I) Yaw=Here.Along.Rotation().Yaw;
            Step(FVector::ForwardVector);
            if (LimbUnderfoot!=INDEX_NONE && !Airborne())
            {
                const auto Now=Valley->OnLimb(LimbUnderfoot,Pos);
                // A leap may come down beside the middle. It has a third of a
                // second to gather itself.
                ++Steady;
                const bool Bad=FMath::Abs(Pos.Z-Now.Top)>6.+FMath::Abs(StepUp) || (Steady>20 && Now.Aside>Now.Radius*.8);
                if (Bad && Sunk<4) UE_LOG(LogTemp,Display,TEXT("PRIMAL limb %d off the bark: height %.1f aside %.1f radius %.1f along %.0f of %.0f"),
                    LimbUnderfoot,Pos.Z-Now.Top,Now.Aside,Now.Radius,Now.Travel,Now.Length);
                Sunk+=Bad;
                Over=LimbUnderfoot!=I && Steady>30 && (Valley->Limbs[LimbUnderfoot].Tree!=Valley->Limbs[I].Tree || Leapt);
            }
            else if (Airborne()) { Steady=0; Leapt=true; }
            // A trunk or a limb overhead is the next hold as well.
            else { Over=Climbing() || Hanging(); break; }
        }
        if (Over) ++Crossed; else if (LimbUnderfoot!=INDEX_NONE) ++Ended;
        else
        {
            ++Fell;
            const auto Near=Valley->OnLimb(I,Pos);
            UE_LOG(LogTemp,Display,TEXT("PRIMAL limb %d lost: mode %d, %.0f of %.0f along, aside %.0f of %.0f, height %.0f"),
                I,int(Mode),Near.Travel,Near.Length,Near.Aside,Near.Radius,Pos.Z-Near.Top);
        }
        // A push to the side must not lead off the limb.
        Settle(FVector(At.Middle.X,At.Middle.Y,At.Top+40.),Out);
        for (int K=0;K<50;++K) Step(FVector::ZeroVector);
        for (int K=0;K<100;++K) Step(K<60?FVector::RightVector:FVector::ZeroVector);
        Stepped+=LimbUnderfoot!=INDEX_NONE && !Airborne();
        // From the trunk, three metres below and a little round the side.
        if (!Valley->Rooted(I,Valley->Limbs[I].Tree)) continue;
        const auto& T=Valley->Trees[Valley->Limbs[I].Tree];
        const auto Root=Valley->OnLimb(I,T.Base+At.Along*(T.Radius+60.));
        if (Root.Top-T.Base.Z>T.Height-30. || FVector::Dist2D(Valley->Limbs[I].Instance.GetLocation(),T.Base)>T.Radius+40.) continue;
        ++Climbs;
        ResetPlayer();
        Outward=(Root.Middle-T.Base).GetSafeNormal2D().RotateAngleAxis(FMath::RadiansToDegrees((N%2?95.:-35.)*BodyScale/T.Radius),FVector::UpVector);
        Tree=Valley->Limbs[I].Tree;
        Mode=M::Climb;
        Pos=T.Base+Outward*(T.Radius+35.*BodyScale);
        Pos.Z=FMath::Max(Valley->HeightAt(Pos)+20.,Root.Top-300.);
        Heading=Yaw=(-Outward).Rotation().Yaw;
        bool Got=false;
        for (int K=0;K<60*9 && !Got;++K)
        {
            Step(FVector::ForwardVector);
            Got=LimbUnderfoot!=INDEX_NONE && !Airborne() && Valley->Limbs[LimbUnderfoot].Tree==Valley->Limbs[I].Tree;
        }
        Mounted+=Got;
        if (!Got) UE_LOG(LogTemp,Display,TEXT("PRIMAL limb %d not reached: mode %d, %.0f below, %.0f up of %.0f, tree %d"),
            I,int(Mode),Root.Top-Pos.Z,Pos.Z-T.Base.Z,T.Height,Tree);
        for (int K=0;K<70 && Got;++K) { Step(FVector::ForwardVector); Got=!Climbing(); }
        Kept+=Got;
    }
    UE_LOG(LogTemp,Display,TEXT("PRIMAL limbs tried=%d landed=%d wide=%d off=%d pad=%.2f crossed=%d waited=%d fell=%d stepped=%d climbs=%d mounted=%d kept=%d"),
        Tries,Landed,Wide,Sunk,Worst,Crossed,Ended,Fell,Stepped,Climbs,Mounted,Kept);
    Test(Landed>=Tries*.97,TEXT("landing on limbs"));
    Test(!Wide && Worst<4.,TEXT("hands and feet on the bark of a limb"));
    Test(!Sunk && !Fell,TEXT("walking out along limbs"));
    Test(Crossed>=Landed*.8,TEXT("crossing to the next limb"));
    Test(Stepped==Landed,TEXT("a push to the side keeps it on the limb"));
    Test(Mounted>=Climbs*.95 && Kept>=Mounted*.97,TEXT("climbing from a trunk onto its limbs"));
}

// Hang on a trunk near the start, three metres below one of its limbs.
bool APrimalPawn::StartLimbRoute()
{
    int Pick=INDEX_NONE;
    double Nearest=1.e9;
    FVector Foot=FVector::ZeroVector, Away=FVector::ForwardVector;
    for (int I=0;I<Valley->Limbs.Num();++I)
    {
        if (!Valley->Rooted(I,Valley->Limbs[I].Tree)) continue;
        const auto& T=Valley->Trees[Valley->Limbs[I].Tree];
        const auto On=Valley->OnLimb(I,Valley->Limbs[I].Instance.GetLocation());
        const auto Root=Valley->OnLimb(I,T.Base+On.Along*(T.Radius+60.));
        const double Up=Root.Top-T.Base.Z, Far=FVector::Dist2D(T.Base,Valley->Spawn);
        if (Up<600. || Up>1300. || Up>T.Height-100. || Far>Nearest) continue;
        Pick=I;
        Nearest=Far;
        Away=(Root.Middle-T.Base).GetSafeNormal2D();
        Foot=T.Base+FVector(0,0,Up-320.);
    }
    if (Pick==INDEX_NONE) return false;
    ResetPlayer();
    Clock=0;
    Tree=Valley->Limbs[Pick].Tree;
    Outward=Away.RotateAngleAxis(FMath::RadiansToDegrees(35.*BodyScale/Valley->Trees[Tree].Radius),FVector::UpVector);
    Mode=EPrimalMotion::Climb;
    Pos=Foot+Outward*(Valley->Trees[Tree].Radius+35.*BodyScale);
    Heading=Yaw=(-Outward).Rotation().Yaw;
    Bucket=APrimalForest::Cell(Pos);
    Valley->Query(Pos,Nearby);
    Trips=0;
    // Let it take hold before the film starts.
    for (int I=0;I<40;++I) { Advance(1./60,FVector::ZeroVector,false,false); Camera(1./60); }
    return true;
}

// Climb on, then follow each limb to its end and on to the next tree. The view
// turns along the limb gently, the way a player would turn it.
void APrimalPawn::StepLimbRoute()
{
    const int32 Before=LimbUnderfoot;
    if (LimbUnderfoot!=INDEX_NONE)
    {
        // Onwards: out along the first limb, in along the one that it leapt to.
        const FVector Along=Valley->OnLimb(LimbUnderfoot,Pos).Along;
        const bool Inwards=Trips>1 && (Along|FRotator(0,Heading,0).Vector())<0.;
        const double Veer=FMath::FindDeltaAngleDegrees(Yaw,(Inwards?-Along:Along).Rotation().Yaw);
        Yaw+=FMath::Clamp(Veer,-2.2,2.2);
    }
    Advance(1./60,FVector::ForwardVector,false,false);
    if (LimbUnderfoot!=INDEX_NONE && LimbUnderfoot!=Before) ++Trips;
}

// Stand on a limb near the start, a third of the way out.
bool APrimalPawn::StartSwingRoute(int32 Limb)
{
    if (Limb==INDEX_NONE)
    {
        if (!StartLimbRoute()) return false;
        Limb=Valley->LimbUnder(Pos,-1.e9,1.e9).Limb;
        double Nearest=1.e9;
        for (int32 I=0;I<Valley->Limbs.Num();++I)
        {
            if (!Valley->Rooted(I,Tree)) continue;
            const double Far=FMath::Abs(Valley->LimbAt(I,120.).Top-Pos.Z-300.);
            if (Far<Nearest) { Nearest=Far; Limb=I; }
        }
    }
    ResetPlayer();
    const double Length=Valley->LimbAt(Limb,0).Length;
    const auto At=Valley->LimbAt(Limb,.36*Length);
    Pos=FVector(At.Middle.X,At.Middle.Y,At.Top);
    Heading=Yaw=At.Along.Rotation().Yaw;
    LimbUnderfoot=Limb;
    Mode=EPrimalMotion::Idle;
    PreviousSpeed=0;
    PlantAll();
    for (int I=0;I<40;++I) { Advance(1./60,FVector::ZeroVector,false,false); Camera(1./60); }
    Focus=Pos+FVector(0,0,80);
    return true;
}

// Down below it, hand over hand to its end and on to the next ones.
void APrimalPawn::StepSwingRoute(int F)
{
    if (Hanging() && HangTurn<=0)
    {
        const auto On=Valley->LimbAt(HangOn[HangHand],HangAt[HangHand]);
        const FVector Way=On.Along*((On.Along|FRotator(0,Heading,0).Vector())<0.?-1.:1.);
        Yaw+=FMath::Clamp(FMath::FindDeltaAngleDegrees(Yaw,Way.Rotation().Yaw),-1.6,1.6);
    }
    Advance(1./60,F<170?FVector::ZeroVector:FVector::ForwardVector,F>620,false,F==30,false);
}

void APrimalPawn::RunSwingChecks()
{
    using M=EPrimalMotion;
    const int Count=Valley->Limbs.Num(), Tries=FMath::Min(Count,90);
    if (!Count) return;
    auto Test=[&](bool Ok,const TCHAR* Name)
    {
        UE_LOG(LogTemp,Display,TEXT("PRIMAL %s %s"),Ok?TEXT("PASS"):TEXT("FAIL"),Name);
        if (!Ok) ++Failures;
    };
    int Hung=0, Up=0, Stuck=0, Flung=0, Caught=0, Lost=0, Trunks=0, Inside=0, Slipped=0, Frames=0, Again=0, Let=0;
    double Worst=0, Sharpest=0, Gone=0, Took=0;
    for (int N=0;N<Tries;++N)
    {
        const int I=int(int64(N)*Count/Tries);
        if (!StartSwingRoute(I)) continue;
        for (int K=0;K<150;++K) StepSwingRoute(K);
        if (!Hanging()) continue;
        ++Hung;
        // Up on top again, and down a second time.
        Advance(1./60,FVector::ZeroVector,false,false,true);
        for (int K=0;K<90;++K) Advance(1./60,FVector::ZeroVector,false,false);
        Up+=LimbUnderfoot!=INDEX_NONE && !Airborne() && !Hanging();
        Advance(1./60,FVector::ZeroVector,false,false,true);
        for (int K=0;K<90;++K) Advance(1./60,FVector::ZeroVector,false,false);
        Again+=Hanging();
        if (!Hanging()) continue;
        const int Before=HangHolds;
        FVector Last=Pos, Went=FVector::ZeroVector;
        bool Flying=false;
        for (int K=0;K<60*12 || (Flying && K<60*14);++K)
        {
            const bool Hung0=Hanging();
            StepSwingRoute(N%2?300:700);
            const FVector Go=(Pos-Last)*60.;
            Last=Pos;
            Gone+=Go.Size2D()/60.;
            Took+=1./60;
            if (Hanging())
            {
                if (Flying) ++Caught;
                Flying=false;
                ++Frames;
                if (K && Hung0) Sharpest=FMath::Max(Sharpest,(Go-Went).Size()*60.);
                const FName Hand=HangHand?TEXT("handR"):TEXT("handL");
                const double Miss=(GetActorTransform().TransformPosition(Pose[Id.FindChecked(Hand)].TransformPosition(ContactPoint(HangHand,false)))-Holds[HangHand].Point).Size();
                if (HangShift<=0 && FlingLeft<=0) { Worst=FMath::Max(Worst,Miss); Slipped+=Miss>3.; }
                for (int J:Nearby)
                {
                    const auto& T=Valley->Trees[J];
                    Inside+=HangBob.Z<T.Base.Z+T.Height && FVector::Dist2D(HangBob,T.Base)<T.Radius+14.*BodyScale;
                }
            }
            else if (Hung0 && Airborne() && CatchGoal!=INDEX_NONE) { ++Flung; Flying=true; }
            Went=Go;
            // A trunk or the top of a limb in the way is a safe end as well.
            const bool Safe=Mode==M::Climb || (!Airborne() && LimbUnderfoot!=INDEX_NONE);
            if (Safe) { Caught+=Flying; ++Trunks; break; }
            if (!Hanging() && !Airborne()) { ++Lost; break; }
        }
        // At the end of a short fork it climbs up on top instead.
        Stuck+=HangHolds==Before && Hanging();
        if (HangHolds==Before && Hanging()) UE_LOG(LogTemp,Display,TEXT("PRIMAL swing stuck below limb %d: mode %d, now %d at %.0f of %.0f, radius %.0f"),I,int(Mode),HangOn[HangHand],HangAt[HangHand],Valley->LimbAt(HangOn[HangHand],0).Length,Valley->LimbAt(HangOn[HangHand],HangAt[HangHand]).Radius);
        // Letting go drops it off the wood.
        // Not while it pulls itself up or flies on already.
        if (Hanging() && HangTurn<=0 && FlingLeft<=0) { const int Held=HangHolds; Advance(1./60,FVector::ZeroVector,false,true); for (int K=0;K<14;++K) Advance(1./60,FVector::ZeroVector,false,false); Let+=!Hanging() || HangHolds>Held; }
        else ++Let;
    }
    UE_LOG(LogTemp,Display,TEXT("PRIMAL swing: hung %d, pulled up %d, down again %d, stuck %d, flung %d, caught %d, lost %d, up on wood %d, let go %d; inside a trunk %d and slipped %d of %d frames, worst %.1f cm, sharpest %.0f cm/s2, %.0f cm/s on average"),
        Hung,Up,Again,Stuck,Flung,Caught,Lost,Trunks,Let,Inside,Slipped,Frames,Worst,Sharpest,Gone/FMath::Max(1.,Took));
    Test(Hung>=Tries*9/10,TEXT("goes down to hang below a limb"));
    Test(Up>=Hung*97/100 && Again==Hung,TEXT("pulls itself up on the limb again"));
    Test(Stuck*20<=Hung,TEXT("swings along hand over hand"));
    Test(Caught>=Flung*97/100,TEXT("catches the next limb after a fling"));
    Test(Lost*20<=Hung && Let==Hung,TEXT("does not fall while it swings on"));
    Test(Inside==0,TEXT("swings clear of the trunks"));
    Test(Slipped*200<=Frames,TEXT("the bearing hand stays on the bark"));
    Test(Sharpest<14000.,TEXT("swings and catches without a jerk"));
}

int APrimalPawn::RoamStep(double Way,int F,bool Steers)
{
    // Without steering the view goes where the game takes it.
    if (!Steers) Way=Yaw;
    // It keeps the view on the way it wants to go, holds the stick forward and
    // presses the jump key when it gets no further.
    if (RoamTries<2 || Airborne()) Yaw+=FMath::FindDeltaAngleDegrees(Yaw,Way)*(1.-FMath::Exp(-6./60));
    const double Gain=Speed|FRotator(0,Way,0).Vector();
    RoamStill=Gain<90. && !Airborne()?RoamStill+1./60:0.;
    const bool Leap=RoamStill>(Climbing()?2.6:.45) && (LimbUnderfoot!=INDEX_NONE || Climbing());
    // Where a leap leads nowhere, it tries along the limb.
    if (Leap) { RoamStill=0; ++RoamTries; }
    if (Gain>150.) RoamTries=0;
    if (RoamTries>1 && LimbUnderfoot!=INDEX_NONE)
    {
        const FVector Along=Valley->OnLimb(LimbUnderfoot,Pos).Along;
        Yaw+=FMath::FindDeltaAngleDegrees(Yaw,((Along|FRotator(0,Yaw,0).Vector())<0.?-Along:Along).Rotation().Yaw)*.3;
        if (RoamTries>4) { Yaw+=180.; RoamTries=2; }
    }
    Delay=Steers?2.:0.;
    Advance(1./60,FVector::ForwardVector,true,Leap,false,true);
    Camera(1./60);
    if (Climbing() || Hanging() || HaulLeft>0 || (LimbUnderfoot!=INDEX_NONE && !Airborne())) return 1;
    return Airborne()?0:-1;
}

// Stand on one of so many limbs all over the canopy, facing its own way.
bool APrimalPawn::StartRoam(int N,int Tries)
{
    const int Count=Valley->Limbs.Num();
    if (Count<200) return false;
    int I=int(int64(N)*Count/Tries);
    while (!Valley->Rooted(I,Valley->Limbs[I].Tree)) I=(I+1789)%Count;
    const auto At=Valley->LimbAt(I,.45*Valley->LimbAt(I,1.e9).Travel);
    ResetPlayer();
    Pos=FVector(At.Middle.X,At.Middle.Y,At.Top+30.);
    Mode=EPrimalMotion::Fall;
    Heading=Yaw=137.5*N;
    for (int F=0;F<40;++F) { Advance(1./60,FVector::ZeroVector,false,false); Camera(1./60); }
    RoamStill=RoamTries=0;
    return LimbUnderfoot!=INDEX_NONE && !Airborne();
}

// Can a player get through the canopy in any direction without looking for a way?
void APrimalPawn::RunRoamChecks(bool Steers)
{
    const int Count=Valley->Limbs.Num(), Tries=60;
    // It takes a whole canopy.
    if (Count<200) return;
    int Started=0, Fell=0, Leaps=0, Halted=0, Frames=0, Soon=0;
    double Gone=0, Spun=0;
    for (int N=0;N<Tries;++N)
    {
        if (!StartRoam(N,Tries)) continue;
        const double Way=137.5*N;
        ++Started;
        const FVector From=Pos;
        bool Flying=false;
        for (int F=0;F<60*20;++F)
        {
            const double Looked=Yaw;
            const int On=RoamStep(Way,F,Steers);
            Spun+=FMath::Abs(FMath::FindDeltaAngleDegrees(Looked,Yaw));
            ++Frames;
            Halted+=On==1 && Speed.Size2D()<20. && !Climbing() && !Hanging() && HaulLeft<=0;
            Leaps+=On==0 && !Flying;
            Flying=On==0;
            if (On<0) { ++Fell; Soon+=F<60*5; break; }
        }
        Gone+=Steers?(Pos-From)|FRotator(0,Way,0).Vector():(Pos-From).Size2D();
    }
    UE_LOG(LogTemp,Display,TEXT("PRIMAL roam%s: %d players, %d came down to the ground, %d of them in 5 seconds; %.1f m each at %.0f cm/s, %d leaps, standing still %.0f%% of the time, the view turns %.0f degrees a second"),
        Steers?TEXT(""):TEXT(" without steering"),Started,Fell,Soon,Gone/FMath::Max(1,Started)*.01,Gone/FMath::Max(1,Frames)*60.,Leaps,100.*Halted/FMath::Max(1,Frames),Spun*60./FMath::Max(1,Frames));
    const bool Good=Fell==0 && Gone>(Steers?2000.:2800.)*Started && Halted*8<Frames;
    UE_LOG(LogTemp,Display,TEXT("PRIMAL %s gets through the canopy without a fall%s"),Good?TEXT("PASS"):TEXT("FAIL"),Steers?TEXT(""):TEXT(", the view left alone"));
    if (!Good) ++Failures;
}

// On the limb, a few steps from a place for a nest.
bool APrimalPawn::StartNestRoute(int32 Nest)
{
    if (!Valley->Nests.IsValidIndex(Nest)) return false;
    const auto& Site=Valley->Nests[Nest];
    const auto On=Valley->LimbAt(Site.Limb,Valley->OnLimb(Site.Limb,Site.Frame.GetLocation()).Travel-190.);
    ResetPlayer();
    Pos=FVector(On.Middle.X,On.Middle.Y,On.Top+20.);
    Heading=Yaw=On.Along.Rotation().Yaw;
    Mode=EPrimalMotion::Fall;
    for (int F=0;F<30;++F) { Advance(1./60,FVector::ZeroVector,false,false); Camera(1./60); }
    return LimbUnderfoot!=INDEX_NONE;
}

// Builds one nest of every kind, gets up again halfway through another one and
// checks that the hands hold on to the branches that they draw in.
void APrimalPawn::RunNestChecks()
{
    if (Valley->Nests.IsEmpty()) return;
    auto Test=[&](bool Ok,const TCHAR* Name)
    {
        UE_LOG(LogTemp,Display,TEXT("PRIMAL %s %s"),Ok?TEXT("PASS"):TEXT("FAIL"),Name);
        if (!Ok) ++Failures;
    };
    auto Approach=[&](int32 Nest,double Side)
    {
        const auto& Site=Valley->Nests[Nest];
        const auto On=Valley->LimbAt(Site.Limb,Valley->OnLimb(Site.Limb,Site.Frame.GetLocation()).Travel+Side*115.);
        ResetPlayer();
        Pos=FVector(On.Middle.X,On.Middle.Y,On.Top+20.);
        Heading=Yaw=On.Along.Rotation().Yaw;
        Mode=EPrimalMotion::Fall;
        for (int F=0;F<40;++F) Advance(1./60,FVector::ZeroVector,false,false);
        NestPress=true;
    };
    FVector Palms[2]={FVector::ZeroVector,FVector::ZeroVector};
    int Built=0, Tried=0, Gripped=0, Off=0, Longest=0, WorstNest=0, WorstStep=0;
    double Worst=0, Sum=0, Bob=0, Fastest=0;
    for (int32 K=0;K<Valley->NestKinds.Num();++K)
    {
        int32 Nest=0;
        while (Nest<Valley->Nests.Num() && Valley->Nests[Nest].Kind!=K) ++Nest;
        if (Nest==Valley->Nests.Num()) continue;
        const double Before=Valley->NestDone[Nest];
        Valley->NestDone[Nest]=0;
        Approach(Nest,K%2?1.:-1.);
        ++Tried;
        int F=0;
        for (;F<60*40 && Valley->NestDone[Nest]<Valley->NestSteps;++F)
        {
            const double Height=Pos.Z;
            Advance(1./60,FVector::ZeroVector,false,false);
            Bob=FMath::Max(Bob,FMath::Abs(Pos.Z-Height));
            // Seen from the body, no hand ever jumps.
            for (int H=0;H<2;++H)
            {
                const FVector Now=Pose[Id.FindChecked(H?TEXT("handR"):TEXT("handL"))].GetLocation();
                if (NestStep!=INDEX_NONE) Fastest=FMath::Max(Fastest,FVector::Distance(Now,Palms[H]));
                Palms[H]=Now;
            }
            const double U=Valley->NestDone[Nest]-NestStep;
            if (NestStep==INDEX_NONE || NestStep>=Valley->NestBranches || U<.32 || U>.84) continue;
            const int I=NestLead;
            const FTransform Hand=Pose[Id.FindChecked(I?TEXT("handR"):TEXT("handL"))]*GetActorTransform();
            const double Miss=FVector::Distance(Hand.TransformPosition(ContactPoint(I,true)*.72),NestHeld[I])/BodyScale;
            ++Gripped;
            Sum+=Miss;
            Off+=Miss>8.;
            if (Miss>Worst) { Worst=Miss; WorstNest=Nest; WorstStep=NestStep; }
        }
        Longest=FMath::Max(Longest,F);
        Built+=Valley->NestDone[Nest]>=Valley->NestSteps && Mode==EPrimalMotion::Idle;
        Valley->NestDone[Nest]=Before;
    }
    UE_LOG(LogTemp,Display,TEXT("PRIMAL nests: %d of %d built, %.0f seconds at most; the leading hand is %.1f cm off the branch on average, %.0f at worst (place %d, branch %d), more than 8 for %d of %d frames; the body moves %.1f cm a frame at most, a hand %.0f"),
        Built,Tried,Longest/60.,Sum/FMath::Max(1,Gripped),Worst,WorstNest,WorstStep,Off,Gripped,Bob,Fastest);
    Test(Built==Tried && Longest<60*30,TEXT("weaves living branches into a nest"));
    Test(Off*12<Gripped,TEXT("holds on to the branches it draws in"));
    Test(Fastest<24.,TEXT("moves its hands smoothly while it builds"));
    // The leaves turn with the branches and never flip over. This follows
    // the sides of a branch the way that a spline mesh draws them.
    double Twist=0, Flip=0;
    for (int32 Nest=0;Nest<FMath::Min(8,Valley->Nests.Num());++Nest)
        for (int I=0;I<Valley->NestBranches;++I) for (int K=0;K<3;++K)
        {
            FVector Last[7];
            for (int J=0;J<=50;++J)
            {
                FVector Up;
                double From, To;
                const auto Path=Valley->Branch(Nest,I,J/50.);
                Path.Span(K,Up,From,To);
                FVector Along=FVector::ZeroVector, Side=FVector::ZeroVector;
                for (int N=0;N<=6;++N)
                {
                    const FVector Now=Path.Ahead(K,N/6.);
                    const FVector X=FVector::CrossProduct(Up,Now).GetSafeNormal(), Y=FVector::CrossProduct(Now,X);
                    const double Spun=FMath::Lerp(From,To,N/6.);
                    const FVector Turned=X*FMath::Cos(Spun)-Y*FMath::Sin(Spun);
                    if (N) Twist=FMath::Max(Twist,FMath::Acos(FMath::Clamp(FQuat::FindBetweenNormals(Along,Now).RotateVector(Side)|Turned,-1.,1.)));
                    if (J) Flip=FMath::Max(Flip,FMath::Acos(FMath::Clamp(Last[N]|Turned,-1.,1.)));
                    Along=Now;
                    Side=Last[N]=Turned;
                }
            }
        }
    UE_LOG(LogTemp,Display,TEXT("PRIMAL nest branches twist %.0f degrees in a sixth of a span at most, and turn %.0f from one picture to the next"),
        FMath::RadiansToDegrees(Twist),FMath::RadiansToDegrees(Flip));
    Test(Twist<.5 && Flip<.6,TEXT("bends branches without spinning them"));
    // It leaves when the player walks on, and an unfinished branch springs back.
    Valley->NestDone[0]=0;
    Approach(0,-1.);
    // Into the first half of a branch. One that is nearly done gets finished.
    for (int F=0;F<60*8 || (F<60*10 && FMath::Frac(Valley->NestDone[0])>.5);++F) Advance(1./60,FVector::ZeroVector,false,false);
    const double Halfway=Valley->NestDone[0];
    const FVector Seat=Pos;
    for (int F=0;F<70;++F) Advance(1./60,FVector::ForwardVector,false,false);
    Test(Halfway>1. && NestAt==INDEX_NONE && FVector::Dist2D(Pos,Seat)>50. && LimbUnderfoot!=INDEX_NONE && FMath::Abs(Valley->NestDone[0]-int(Halfway))<.01,TEXT("leaves a half-built nest"));
    // And goes on with it later.
    Approach(0,-1.);
    for (int F=0;F<60*6;++F) Advance(1./60,FVector::ZeroVector,false,false);
    Test(Valley->NestDone[0]>Halfway,TEXT("goes on with the nest"));
    Valley->NestDone[0]=0;
}

void APrimalPawn::RunChecks()
{
    using M=EPrimalMotion;
    auto Test=[&](bool Ok,const TCHAR* Name)
    {
        UE_LOG(LogTemp,Display,TEXT("PRIMAL %s %s"),Ok?TEXT("PASS"):TEXT("FAIL"),Name);
        if (!Ok) ++Failures;
    };
    auto ContactWorld=[&](int J)
    {
        const FName Names[]={TEXT("handL"),TEXT("handR"),TEXT("footL"),TEXT("footR")};
        FVector Offset=ContactPoint(J,true);
        FName Support=Names[J];
        if (J>=2)
        {
            Support=J==2?TEXT("toesL"):TEXT("toesR");
            Offset-=Bind[Id.FindChecked(Support)]-Bind[Id.FindChecked(Names[J])];
        }
        FVector Local=Body->GetBoneTransformByName(Support,EBoneSpaces::ComponentSpace).TransformPosition(Offset);
        return GetActorTransform().TransformPosition(Local);
    };
    double Worst=0;
    int Contacts=0;
    auto Step=[&](int N,FVector Input=FVector::ZeroVector,bool Sprint=false,bool Jump=false)
    {
        for (int I=0;I<N;I++)
        {
            Advance(1./60,Input,Sprint,I==0 && Jump);
            Camera(1./60);
            for (int J=0;J<4;J++) if (Planted[J])
            {
                double Miss=FVector::Distance(ContactWorld(J),Anchors[J]);
                if (Miss>Worst && Miss>.5)
                    UE_LOG(LogTemp,Display,TEXT("PRIMAL miss=%.2f S=%.1f phase=%.2f limb=%d mode=%d"),Miss,Speed.Size(),Phase,J,int(Mode));
                Worst=FMath::Max(Worst,Miss);
                Contacts++;
            }
            for (auto& Bone:Pose) if (!Bone.IsValid()) ++Failures;
        }
    };
    const bool HipControls=Id.Contains(TEXT("hipBlendL")) && Id.Contains(TEXT("hipBlendR"));
    Test(Pose.Num()==(Western()?(ChimpIndex==0?162:168):HipControls?33:31) && Valley->Trees.Num()>900,TEXT("locomotion skeleton and forest"));
    if (Western() && Valley->Boles.Num()>0)
    {
        int OffSurface=0;
        for (int I=0;I<Valley->Trees.Num();++I)
        {
            const auto& Tr=Valley->Trees[I];
            if (!Valley->Boles.IsValidIndex(Tr.Profile)) { ++OffSurface; continue; }
            // A mesh vertex as seen from the climbing axis must be its own
            // intersection. Check a different height and direction per tree.
            const auto& B=Valley->Boles[Tr.Profile];
            const int Row=1+I%FMath::Max(1,B.Rings.Num()/B.Columns-5);
            FVector P=Tr.Instance.TransformVector(FVector(B.Rings[Row*B.Columns+(I*7)%(B.Columns-1)]));
            const double Hit=Valley->BarkRadius(I,P.GetSafeNormal2D(),P.Z+Tr.Base.Z);
            if (FMath::Abs(Hit-P.Size2D())>.02)
            {
                if (OffSurface<3)
                    UE_LOG(LogTemp,Display,TEXT("PRIMAL bark miss tree=%d shape=%d row=%d col=%d radius=%.4f hit=%.4f expected=%.4f"),
                        I,Tr.Profile,Row,(I*7)%(B.Columns-1),Tr.Radius,Hit,P.Size2D());
                ++OffSurface;
            }
        }
        UE_LOG(LogTemp,Display,TEXT("PRIMAL bark samples=%d misses=%d"),Valley->Trees.Num(),OffSurface);
        Test(OffSurface==0,TEXT("climbing bark profiles"));
    }
    if (HipControls)
    {
        auto Length=[&](FName A,FName B) { return FVector::Distance(Bind[Id.FindChecked(A)],Bind[Id.FindChecked(B)]); };
        const double Arm=Length("upperL","foreL")+Length("foreL","handL");
        const double Leg=Length("thighL","shankL")+Length("shankL","footL");
        UE_LOG(LogTemp,Display,TEXT("PRIMAL proportions arm=%.2f leg=%.2f index=%.2f"),Arm,Leg,100*Arm/Leg);
        Test(Arm>1.04*Leg && Arm<1.10*Leg && Length("thighL","hipBlendL")<.01 &&
            Length("thighR","hipBlendR")<.01,TEXT("adult limb proportions and hip pivots"));
    }
    ToggleMenu();
    Test(Menu,TEXT("pause menu"));
    ToggleMenu();
    FVector W=FVector::ForwardVector;
    ResetPlayer();
    auto Flexion=[&](const TCHAR* A,const TCHAR* B,const TCHAR* D)
    {
        auto Point=[&](const TCHAR* Name) { return Pose[Id.FindChecked(FName(Name))].GetLocation(); };
        FVector In=Point(B)-Point(A), Out=Point(D)-Point(B);
        return FMath::RadiansToDegrees(FMath::Acos(In.GetSafeNormal()|Out.GetSafeNormal()));
    };
    Step(60);
    UE_LOG(LogTemp,Display,TEXT("PRIMAL idle elbow flexion L=%.1f R=%.1f knee L=%.1f R=%.1f"),
        Flexion(TEXT("upperL"),TEXT("foreL"),TEXT("handL")),Flexion(TEXT("upperR"),TEXT("foreR"),TEXT("handR")),
        Flexion(TEXT("thighL"),TEXT("shankL"),TEXT("footL")),Flexion(TEXT("thighR"),TEXT("shankR"),TEXT("footR")));
    int Loaded=0, Unsupported=0;
    double Flex=0,MaxHipStep=0;
    auto HipZ=[&](){ return Pose[Id.FindChecked(TEXT("hips"))].GetLocation().Z; };
    for (int I=0;I<45;I++)
    {
        double Before=HipZ();
        Step(1,W);
        MaxHipStep=FMath::Max(MaxHipStep,FMath::Abs(HipZ()-Before));
        if (!Planted[0] && !Planted[1] && !Planted[2] && !Planted[3]) ++Unsupported;
        if (Planted[0]) { Flex+=Flexion(TEXT("upperL"),TEXT("foreL"),TEXT("handL")); ++Loaded; }
        if (Planted[1]) { Flex+=Flexion(TEXT("upperR"),TEXT("foreR"),TEXT("handR")); ++Loaded; }
    }
    UE_LOG(LogTemp,Display,TEXT("PRIMAL walk mean elbow flexion=%.1f hand samples=%d unsupported=%d"),Flex/FMath::Max(1,Loaded),Loaded,Unsupported);
    Test(Mode==M::Walk,TEXT("knuckle walk"));
    Test(Loaded>=35 && Unsupported==0 && Flex>20*Loaded && Flex<42*Loaded,TEXT("loaded arm posture and support"));
    Step(290,W);
    Test(Tree>=0 && Climbing(),TEXT("attach"));
    FVector A=Pos;
    Step(44,FVector::RightVector);
    Test(Tree>=0 && FVector::Distance(Pos,A)>55,TEXT("orbit"));
    Step(1,FVector::ZeroVector,false,true);
    Test(Mode==M::Jump,TEXT("push off"));
    Step(150);
    // It may have pushed off to another trunk or limb.
    Test(Mode==M::Idle || (Tree>=0 && Climbing()) || Hanging(),TEXT("land"));
    // Exercise the same trunk in both directions and around its circumference.
    // Measure the solved skinning joints, not just the requested targets.
    ResetPlayer();
    Step(310,W);
    if (Western())
    {
        double Miss=0,Slid=0,PeakSwing=0;
        int Changes[4]={}, Samples=0, MinContacts=4;
        TArray<double> Fingers;
        double Deepest=0.,Farthest=0.;
        const FName Wrists[]={"handL","handR"};
        const FName Ends[]={"handL","handR","footL","footR"};
        auto PadWorld=[&](int I)
        {
            const FVector Pad=ContactPoint(I,false);
            return GetActorTransform().TransformPosition(Pose[Id.FindChecked(Ends[I])].TransformPosition(Pad));
        };
        for (int K=0;K<224;++K)
        {
            FVector Before[4];
            bool Locked[4];
            for (int I=0;I<4;++I) { Before[I]=PadWorld(I); Locked[I]=Holds[I].Locked; }
            Step(1,K<80?W:K<97?FVector::ZeroVector:K<136?FVector::RightVector:
                K<158?-FVector::RightVector:K<192?-W:W);
            int Count=0;
            for (int I=0;I<4;++I)
            {
                const double Delta=FVector::Distance(Before[I],PadWorld(I));
                if (Delta>=16.*BodyScale)
                    UE_LOG(LogTemp,Display,TEXT("PRIMAL swing frame=%d limb=%d wasLocked=%d locked=%d delta=%.3f scale=%.2f reach=%.3f travel=%.3f"),
                        K,I,int(Locked[I]),int(Holds[I].Locked),Delta,BodyScale,Holds[I].Reach,ClimbTravel.Size());
                PeakSwing=FMath::Max(PeakSwing,Delta);
                if (!Holds[I].Locked) continue;
                ++Count;
                if (!Locked[I]) ++Changes[I];
                else Slid=FMath::Max(Slid,Delta);
                const double Error=FVector::Distance(PadWorld(I),Holds[I].Point);
                if (Error>Miss && Error>.5)
                    UE_LOG(LogTemp,Display,TEXT("PRIMAL reach frame=%d limb=%d error=%.2f"),K,I,Error);
                Miss=FMath::Max(Miss,Error);
                ++Samples;
            }
            MinContacts=FMath::Min(MinContacts,Count);
            // Measure the ten terminal pads independently of the wrist
            // markers. The surface under the fingertips can be several
            // centimetres away from the tangent at the heel of the hand.
            if (Tree>=0 && ClimbBlend>.998)
            {
                const auto& Ref=Valley->Chimp->GetRefSkeleton();
                for (const auto& Item:FingerPads)
                {
                    const int Joint=Item.Key;
                    const int Palm=Ref.GetParentIndex(Ref.GetParentIndex(Ref.GetParentIndex(Joint)));
                    const int Which=Palm==Id.FindChecked(Wrists[0])?0:1;
                    if (!Holds[Which].Locked) continue;
                    const FVector P=GetActorTransform().TransformPosition(Pose[Joint].TransformPosition(Item.Value));
                    const FVector Relative=P-Valley->Trees[Tree].Base;
                    const double Gap=Relative.Size2D()-Valley->BarkRadius(Tree,Relative.GetSafeNormal2D(),P.Z);
                    Deepest=FMath::Min(Deepest,Gap);
                    Farthest=FMath::Max(Farthest,Gap);
                    Fingers.Add(FMath::Abs(Gap));
                }
            }
        }
        if (Fingers.Num())
        {
            Fingers.Sort();
            UE_LOG(LogTemp,Display,TEXT("PRIMAL fingers n=%d absMedian=%.3f absP95=%.3f min=%.3f max=%.3f cm"),
                Fingers.Num(),Fingers[Fingers.Num()/2],Fingers[Fingers.Num()*95/100],Deepest,Farthest);
        }
        if (Valley->Boles.Num())
            Test(FingerPads.Num()==10 && Fingers.Num()>1000 && Fingers[Fingers.Num()*95/100]<.25 &&
                Deepest>-.9 && Farthest<1.5,TEXT("fingertips on bark"));
        UE_LOG(LogTemp,Display,TEXT("PRIMAL climb n=%d miss=%.2f slide=%.2f swing=%.2f min=%d changes=%d,%d,%d,%d"),
            Samples,Miss,Slid,PeakSwing,MinContacts,Changes[0],Changes[1],Changes[2],Changes[3]);
        Test(Tree>=0 && MinContacts>=2 && Changes[0]>=4 && Changes[1]>=4 && Changes[2]>=4 && Changes[3]>=4,TEXT("alternating trunk support"));
        Test(Samples>400 && Slid<.5 && Miss<1.,TEXT("fixed climbing holds"));
        Test(PeakSwing<16.*BodyScale,TEXT("continuous reach through reversals"));
        const double BeforeFast=Pos.Z;
        Step(36,W,true);
        Test(Tree>=0 && Pos.Z-BeforeFast>120.*BodyScale,TEXT("fast climb"));
        // Leap onto the trunk. The body has to rise as it closes in, without
        // a jump of any hand or foot from one frame to the next.
        ResetPlayer();
        for (int I=0;I<330 && Tree<0;++I) Step(1,W);
        const double Foot=Pos.Z;
        double Leap=0,Quickest=0;
        for (int I=0;I<24;++I)
        {
            FVector Before[4];
            for (int J=0;J<4;++J) Before[J]=PadWorld(J);
            Step(1);
            Leap=FMath::Max(Leap,Pos.Z-Foot);
            for (int J=0;J<4;++J) Quickest=FMath::Max(Quickest,FVector::Distance(Before[J],PadWorld(J)));
        }
        UE_LOG(LogTemp,Display,TEXT("PRIMAL mount rise=%.1f quickest=%.1f scale=%.2f"),Leap,Quickest,BodyScale);
        Test(Tree>=0 && Leap>22.*BodyScale && Quickest<28.,TEXT("leap onto a trunk"));
        // Rest with one arm free, then climb on from the same holds.
        Step(300);
        const bool Rested=FreeArm>.95 && Holds[1-FreeHand].Locked;
        Step(30,W);
        Test(Tree>=0 && Rested && FreeArm==0.,TEXT("rest on a trunk"));
    }
    ResetPlayer();
    Step(45,W);
    for (int I=0;I<60;I++)
    {
        double Before=HipZ();
        Step(1);
        MaxHipStep=FMath::Max(MaxHipStep,FMath::Abs(HipZ()-Before));
    }
    UE_LOG(LogTemp,Display,TEXT("PRIMAL walk/stop max hip change per frame=%.2f cm"),MaxHipStep);
    Test(Mode==M::Idle && MaxHipStep<4,TEXT("smooth walk start and stop"));
    ResetPlayer();
    Step(40,W,true);
    Test(Mode==M::Sprint && Energy<.95,TEXT("sprint and stamina"));
    Step(1,FVector::ZeroVector,false,true);
    Test(Mode==M::Jump,TEXT("jump"));
    Step(17);
    Test(Mode==M::Fall,TEXT("fall"));

    // Measure a complete walk, gallop and brake on the same patch used
    // by the tracking shot. Compare consecutive world-space contacts.
    ResetPlayer();
    Pos=FVector(8700,6750,0);
    Pos.Z=Valley->HeightAt(Pos);
    Step(60);
    int Flight=0, LongestFlight=0, InAir=0, Hits[4]={};
    double Slip=0,PeakChange=0,PeakBrake=0;
    for (int F=0;F<324;++F)
    {
        const double Before=HipZ();
        FVector Old[4];
        bool Held[4];
        for (int J=0;J<4;++J) { Held[J]=Planted[J]; if (Held[J]) Old[J]=ContactWorld(J); }
        Step(1,(F>=12 && F<264)?W:FVector::ZeroVector,F>=162);
        double Change=FMath::Abs(HipZ()-Before);
        if (Change>4 && Change>PeakChange) UE_LOG(LogTemp,Display,TEXT("PRIMAL gait peak frame=%d delta=%.2f compression=%.2f"),F,Change,BodyCompression);
        if (F>=264) PeakBrake=FMath::Max(PeakBrake,Change);
        PeakChange=FMath::Max(PeakChange,Change);
        if (F>=204 && F<264)
        {
            int Count=0;
            for (int J=0;J<4;++J) if (Planted[J])
            {
                ++Count;
                if (!Held[J]) ++Hits[J];
                else Slip=FMath::Max(Slip,FVector::Distance(Old[J],ContactWorld(J)));
            }
            if (!Count) { ++InAir; ++Flight; } else InAir=0;
            LongestFlight=FMath::Max(LongestFlight,InAir);
        }
    }
    UE_LOG(LogTemp,Display,TEXT("PRIMAL gait hits=%d,%d,%d,%d flight=%d longest=%d slip=%.2f hip=%.2f brake=%.2f"),
        Hits[0],Hits[1],Hits[2],Hits[3],Flight,LongestFlight,Slip,PeakChange,PeakBrake);
    Test(Flight>0 && LongestFlight<5 && Slip<.5 && Hits[0]>=2 && Hits[1]>=2 && Hits[2]>=2 && Hits[3]>=2,TEXT("sprint contact and flight"));
    Test(Mode==M::Idle && PeakChange<5 && PeakBrake<4,TEXT("sprint to rest"));
    ResetPlayer();
    Step(35,W);
    Step(20,FVector::RightVector);
    Step(45);
    Test(Mode==M::Idle && FMath::Abs(Heading)>65,TEXT("turn and stop"));
    ResetPlayer();
    for (int I=0;I<Valley->Water.Num();++I)
    {
        FVector P((I/256+.5)*150-19200,19200-(I%256+.5)*150,0);
        P.Z=Valley->HeightAt(P);
        if (P.Z+110<Valley->River(P) && (P-Valley->Spawn).Size()<5000) { Pos=P; break; }
    }
    Step(40);
    Test(Mode==M::Swim,TEXT("swim"));
    if (Western())
    {
        double Lowest=1.e6;
        auto Breathe=[&](int N,FVector Input)
        {
            for (int I=0;I<N && Mode==M::Swim;++I)
            {
                Step(1,Input);
                const FVector Tip=GetActorTransform().TransformPosition(Pose[Id.FindChecked(TEXT("l_nose"))].GetLocation());
                Lowest=FMath::Min(Lowest,Tip.Z-Valley->River(Tip));
            }
        };
        Breathe(90,FVector::ZeroVector);
        Breathe(30,-W);
        Breathe(30,W);
        UE_LOG(LogTemp,Display,TEXT("PRIMAL swim nostrils=%.2f cm"),Lowest);
        Test(Lowest>1.,TEXT("nostrils above the water"));
    }
    if (Western())
        Test(Moisture[0]>.5f || Moisture[3]>.5f || Moisture[6]>.5f || Moisture[9]>.5f,
            TEXT("limbs get wet in deep water"));
    for (int I=0;I<320 && (Mode==M::Swim || Valley->River(Pos)>Valley->HeightAt(Pos));++I) Step(1,W);
    Test(Mode!=M::Swim && Valley->River(Pos)<=Valley->HeightAt(Pos),TEXT("bank"));
    ResetPlayer();
    if (Western())
        Test(!Moisture.ContainsByPredicate([](float V){return V>.001f;}),TEXT("dry on reset"));
    for (int I=0;I<Valley->Water.Num();++I)
    {
        FVector P((I/256+.5)*150-19200,19200-(I%256+.5)*150,0);
        P.Z=Valley->HeightAt(P);
        FVector G=Valley->Gradient(P);
        if (G.Size()>1.2 && P.Z>Valley->River(P) && P.GetAbs().GetMax()<18800)
        {
            Pos=P;
            Yaw=G.Rotation().Yaw;
            Step(1,W);
            if (Mode==M::Rock) break;
        }
    }
    Test(Mode==M::Rock,TEXT("steep climb"));
    Energy=0;
    Tired=true;
    FVector Slope=Valley->Gradient(Pos);
    Step(1);
    Test(Mode!=M::Rock && (Speed|Slope)<0,TEXT("slide"));
    ResetPlayer();
    Pos.Z+=600;
    Mode=M::Fall;
    Step(50);
    Test(Recovery>0 && Mode==M::Idle,TEXT("landing recovery"));
    ResetPlayer();
    Step(290,W);
    if (Tree>=0) { Pos.Z=Valley->Trees[Tree].Base.Z+Valley->Trees[Tree].Height-1; Step(1,W); }
    // A giant carries its crown there, and the chimp stays below it.
    Test(Tree>=0?Climbing() && Pos.Z<Valley->Trees[Tree].Base.Z+Valley->Trees[Tree].Height:Lift==400,TEXT("treetop"));
    // Full reversals at a walk and at a run, a running jump, and short taps
    // on the stick. The contacts are part of the final check.
    ResetPlayer();
    Pos=FVector(8700,6750,0);
    Pos.Z=Valley->HeightAt(Pos);
    Step(30);
    Step(90,W);
    Step(70,-W);
    Step(70,W,true);
    Step(1,W,true,true);
    Step(60,W,true);
    Step(60,-W,true);
    Step(40);
    for (int I=0;I<4;++I) { Step(9,I%2?W:FVector::RightVector); Step(26); }
    // The last taps leave a stance to settle, for which a second is enough.
    Step(34);
    Test(Planted[0] && Planted[1] && Planted[2] && Planted[3] && Speed.Size()<12,TEXT("all four limbs down after stops"));
    if (Western())
    {
        RestInReview=true;
        Step(620);
        const double Rump=HipZ();
        bool Level=Planted[2] && Planted[3];
        UE_LOG(LogTemp,Display,TEXT("PRIMAL seated pelvis=%.1f scratch=%.2f"),Rump,Scratch);
        Test(Sit>=1. && Level && Rump>14. && Rump<36.,TEXT("sit down to rest"));
        Step(50,W);
        Test(Mode==M::Walk && Sit<=0. && HipZ()>70.,TEXT("walk away from a rest"));
        RestInReview=false;
    }
    ResetPlayer();
    Fly=true;
    Time=24;
    Camera(1./60);
    Test(View->GetComponentLocation().Z>Valley->HeightAt(View->GetComponentLocation()),TEXT("flythrough"));
    UE_LOG(LogTemp,Display,TEXT("PRIMAL contacts=%d maxErrorCm=%.3f"),Contacts,Worst);
    Test(Contacts>100 && Worst<6,TEXT("planted contacts"));
    ResetPlayer();
}

#include "PrimalSpeed.inl"

void APrimalPawn::CaptureReview()
{
    ++Frame;
    if (Frame==1 && FParse::Param(FCommandLine::Get(),TEXT("FrameSequence")))
    {
        // Advance world time (including the wind and water shaders) at
        // film time even if writing a lossless PNG takes several frames.
        FApp::SetFixedDeltaTime(1./60.);
        FApp::SetUseFixedTimeStep(true);
    }
    FString Trials;
    FParse::Value(FCommandLine::Get(),TEXT("SpeedStudy="),Trials);
    // Load well before each picture as well, so that the temporal history
    // settles on the sharp textures. The timed route has to run unaided.
    if (Frame%4==0 && !FParse::Param(FCommandLine::Get(),TEXT("RiverRun")) && !FParse::Param(FCommandLine::Get(),TEXT("LimbRun")) &&
        (Trials.IsEmpty() || FParse::Param(FCommandLine::Get(),TEXT("SpeedPictures")))) FinishLoading();
    const float SunScale=FMath::Exp2(Valley->DaylightStops);
    if (Frame==1)
        for (TActorIterator<ADirectionalLight> It(GetWorld());It;++It)
            UE_LOG(LogTemp,Display,TEXT("PRIMAL light %s shadows=%d"),*It->GetActorRotation().ToString(),int(It->GetLightComponent()->CastShadows));
    if (!Trials.IsEmpty()) { SpeedStudy(Trials); return; }
    const bool FigReel=FParse::Param(FCommandLine::Get(),TEXT("FigReel"));
    if (FigReel || FParse::Param(FCommandLine::Get(),TEXT("TestFig")))
    {
        if (Frame==1)
        {
            FigPortrait();
            const double Offset=FVector::Distance(View->GetComponentLocation(),Valley->Spawn+FVector(-551,-22,113));
            const bool Placed=Photo && !Menu && Offset<.1 && FMath::Abs(View->FieldOfView-23.913f)<.03 &&
                View->PostProcessSettings.DepthOfFieldFocalDistance>800 && View->PostProcessSettings.DepthOfFieldFstop==8.f;
            UE_LOG(LogTemp,Display,TEXT("PRIMAL %s fig view error=%.3f cm lens=%.3f deg focus=%.1f cm"),
                Placed?TEXT("PASS"):TEXT("FAIL"),Offset,View->FieldOfView,View->PostProcessSettings.DepthOfFieldFocalDistance);
            if (!Placed) ++Failures;
        }
        const int F=Frame-61;
        if (FigReel && F>=0)
        {
            // Record the same posed model as play, including breathing,
            // eye movements and wind. A slow dolly stays clear of the bank.
            Advance(1./60,FVector::ZeroVector,false,false);
            Camera(1./60);
            const double Mix=FMath::SmoothStep(-43.,309.,double(F));
            const FVector From=Valley->Spawn+FMath::Lerp(FVector(-551,-22,113),FVector(-485,-61,104),Mix);
            const FVector To=Valley->Spawn+FMath::Lerp(FVector(462,279,121),FVector(438,242,112),Mix);
            PhotoOrbit=(To-From).Rotation();
            PhotoPivot=To;
            PhotoDistance=(PhotoPivot-From).Size();
            PhotoCamera();
            if (F<270)
                Picture(FString::Printf(TEXT("Fig%04d.png"),F),false,false);
        }
        else if (!FigReel && F==0) SavePhoto();
        if (F==(FigReel?271:5))
        {
            TogglePhoto();
            if (Photo || !View->GetComponentLocation().Equals(PhotoOrigin,.01) ||
                View->PostProcessSettings.bOverride_DepthOfFieldFocalDistance!=(Scene.Stop>0)) ++Failures;
            UE_LOG(LogTemp,Display,TEXT("PRIMAL REVIEW failures=%d"),Failures);
            FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
        }
        return;
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("PatchStudy")))
    {
        // Lock the first composition across art passes. All coordinates are
        // offsets in centimetres from the actual start on the river bank.
        // Lens lengths use the horizontal field of a 36 mm sensor.
        struct FPatchShot { FVector At,Aim; double Lens,Stop; };
        static const FPatchShot Shots[]={
            {{-551, -22,113},{462,279,121},85,8},
            {{-551, -22,113},{462,279,121},85,8}, // same frame without the subject
            {{ -30,-146,128},{555,393,167},54,7.1},
            {{ -80, -42, 96},{745, 58,128},48,8},
            {{ 310, 178,116},{433,318, 39},105,9},
            {{ 385,  35,101},{576,407, 99},85,8},
            {{-203, 149,122},{399,188,122},135,5.6},
            {{-207,-185,114},{490,242,178},38,8},
            {{ 110, -40,118},{568,378,454},42,8},
            {{   0,   0,  0},{  0,  0,  0},0,0}, // live chase camera
            {{-533, -50,128},{438,220,112},96,5.6},
            {{ 241, 197,109},{339,253, 39},105,11},
            {{ 397, 277,184},{546,359,144},105,9},
            {{ 321, 164, 83},{340,254, 39},85,11},
            {{ 240, 111, 97},{504,348,194},42,5.6},
            {{-485, -50,117},{438,247,106},85,4.5}
        };
        const bool Angles=FParse::Param(FCommandLine::Get(),TEXT("PatchAngles"));
        const bool Scout=FParse::Param(FCommandLine::Get(),TEXT("PatchScout"));
        const bool Wind=FParse::Param(FCommandLine::Get(),TEXT("PatchWind"));
        const bool Weather=FParse::Param(FCommandLine::Get(),TEXT("PatchWeather"));
        // Try each line of a text file on four views in a single launch.
        static TArray<FString> Looks;
        static const int LookShots[]={0,3,7,9};
        FString LookFile;
        if (Frame==1 && FParse::Value(FCommandLine::Get(),TEXT("LookFile="),LookFile))
        {
            FFileHelper::LoadFileToStringArray(Looks,*LookFile);
            Looks.RemoveAll([](const FString& Line) { return Line.TrimStartAndEnd().IsEmpty(); });
            if (Looks.IsEmpty()) ++Failures;
        }
        const bool Tuning=Looks.Num()>0;
        const int Hold=Tuning?60:Angles?23:Scout?32:Weather?45:Wind?75:84;
        const int Sample=(Frame-1)/Hold;
        const int Shot=Tuning?LookShots[Sample%4]:Angles || Wind || Weather?0:Scout?Sample<16?4:Sample<32?5:0:Sample;
        if (Frame==Hold && !Angles)
        {
            int PlantedCount=0;
            bool Inside=true,HasBark=true;
            for (TActorIterator<AActor> It(GetWorld());It;++It)
            {
                TInlineComponentArray<UInstancedStaticMeshComponent*> Instances;
                It->GetComponents(Instances);
                for (auto* Batch:Instances)
                {
                    if (!Batch->GetStaticMesh()) continue;
                    const FString Key=Batch->GetStaticMesh()->GetName();
                    if (Key!=TEXT("SM_BankFork") && Key!=TEXT("SM_BankStem")) continue;
                    const auto* Mat=Batch->GetMaterial(0);
                    const auto* Leaves=Batch->GetMaterial(1);
                    HasBark &= Mat && Mat->GetName()==TEXT("M_figtwig") && Leaves && Leaves->GetName()==TEXT("M_figleaf");
                    for (int32 Idx=0;Idx<Batch->GetInstanceCount();++Idx)
                    {
                        FTransform World;
                        if (!Batch->GetInstanceTransform(Idx,World,true)) { Inside=false; continue; }
                        const FVector P=World.GetLocation();
                        Inside &= P.X>=-800. && P.X<=1200. && P.Y>=-1700. && P.Y<=300. &&
                            FMath::Abs(Valley->HeightAt(P)-P.Z-6.)<.3;
                        ++PlantedCount;
                    }
                }
            }
            const bool Pass=Inside && HasBark && PlantedCount==16;
            UE_LOG(LogTemp,Display,TEXT("PRIMAL %s PCG margin count=%d inside=%d bark=%d"),Pass?TEXT("PASS"):TEXT("FAIL"),PlantedCount,int(Inside),int(HasBark));
            if (!Pass) ++Failures;
        }
        if (Wind && Frame>Hold && Frame<=Hold+181)
        {
            // The camera and actor stay still. Any change here comes
            // from the foliage, lighting, water or temporal reconstruction.
            if (Frame<Hold+181)
                Picture(FString::Printf(TEXT("Wind%04d.png"),Frame-Hold-1),false,false);
            else
            {
                UE_LOG(LogTemp,Display,TEXT("PRIMAL REVIEW failures=%d"),Failures);
                FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
            }
            return;
        }
        if (Sample>=(Tuning?Looks.Num()*4:Angles?72:Scout || Weather?48:int(UE_ARRAY_COUNT(Shots))))
        {
            UE_LOG(LogTemp,Display,TEXT("PRIMAL REVIEW failures=%d"),Failures);
            FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
            return;
        }
        if (Tuning && (Frame-1)%(Hold*4)==0)
        {
            LookIndex=0;
            FParse::Value(*Looks[Sample/4],TEXT("Look="),LookIndex);
            Scene=FPrimalLook::Preset(LookIndex);
            Scene.Parse(*Looks[Sample/4]);
            ApplyLook();
            UE_LOG(LogTemp,Display,TEXT("PRIMAL look %d %s"),Sample/4,*Looks[Sample/4]);
        }
        if (Weather && (Frame-1)%Hold==0)
        {
            struct FSolar { float Altitude,Azimuth; };
            constexpr FSolar Skies[]={{48,15},{32,-75},{44,-54},{56,15},{38,97},{38,165}};
            constexpr float Densities[]={0.f,.006f,.018f,.041f};
            const FSolar Sun=Skies[Sample/8];
            const bool Diffuse=(Sample%8)>=4;
            const float Density=Densities[Sample%4];
            for (TActorIterator<AExponentialHeightFog> It(GetWorld());It;++It)
            {
                auto* Mist=It->GetComponent();
                Mist->SetFogDensity(Density);
                Mist->SetFogInscatteringColor(FLinearColor(.062f*SunScale,.09f*SunScale,.084f*SunScale));
                Mist->SetStartDistance(970.f);
                Mist->SetVolumetricFogStartDistance(320.f);
                Mist->SetVolumetricFogNearFadeInDistance(415.f);
                Mist->SetVolumetricFogExtinctionScale(.82f);
            }
            for (TActorIterator<ASkyLight> It(GetWorld());It;++It)
                It->GetLightComponent()->SetIntensity(Diffuse?2.48f:3.66f);
            for (TActorIterator<ADirectionalLight> It(GetWorld());It;++It)
            {
                auto* Lamp=CastChecked<UDirectionalLightComponent>(It->GetLightComponent());
                if (Lamp->CastShadows)
                {
                    It->SetActorRotation(FRotator(-Sun.Altitude,Sun.Azimuth,0));
                    Lamp->SetLightSourceAngle(Diffuse?1.36f:.68f);
                    Lamp->SetIntensity((Diffuse?9.4f:12.4f)*SunScale);
                    Lamp->SetVolumetricScatteringIntensity(Diffuse?3.8f:2.14f);
                }
                else Lamp->SetIntensity((Diffuse?1.25f:1.52f)*SunScale);
            }
            UE_LOG(LogTemp,Display,TEXT("PRIMAL weather %d alt %.0f az %.0f density %.3f soft %d"),
                Sample,Sun.Altitude,Sun.Azimuth,Density,int(Diffuse));
        }
        if (Angles && (Frame-1)%Hold==0)
        {
            for (TActorIterator<ADirectionalLight> It(GetWorld());It;++It)
            {
                auto* Lamp=CastChecked<UDirectionalLightComponent>(It->GetLightComponent());
                if (Lamp->CastShadows)
                {
                    It->SetActorRotation(FRotator(-32.-8.*(Sample/12),-165.+30.*(Sample%12),0.));
                    Lamp->SetIntensity(15.1f*SunScale);
                    Lamp->SetVolumetricScatteringIntensity(2.2f);
                }
                else Lamp->SetIntensity(1.76f*SunScale);
            }
        }
        if (Frame==1 || (!Angles && (Frame-1)%Hold==0))
        {
            ResetPlayer();
            Clock=0;
            auto S=Shots[Shot];
            if (Scout)
            {
                // Different elevations and azimuths around the same fallen
                // fruit, colonies of bracket fungi and chimp at the fig.
                const int Row=(Sample%16)/4, Col=Sample%4;
                if (Sample<16)
                {
                    const double A=2.82+.61*Col;
                    S.Aim=Row<2?FVector(414,300,36):FVector(373,276,36);
                    S.At=S.Aim+FVector(126.*FMath::Cos(A),126.*FMath::Sin(A),42.+47.*(Row%2));
                    S.Lens=Row%2?121.:92.;
                    S.Stop=10.;
                }
                else if (Sample<32)
                {
                    S.Aim=Row<2?FVector(547,356,147):FVector(542,359,190);
                    S.At=S.Aim+FVector(-106.-28.*(Row%2),-98.+29.*Col,-15.+36.*(Row%2));
                    S.Lens=Row%2?102.:85.;
                    S.Stop=8.;
                }
                else
                {
                    S.At=FVector(-533.+48.*(Row%2),-136.+86.*Col,Row<=1?107.:143.);
                    S.Aim=FVector(438.,220.+(Row%2)*27.,Row<=1?106.:112.);
                    S.Lens=Row%2?85.:98.;
                    S.Stop=Row%2?4.5:5.6;
                }
            }
            // A look line can also set a camera: AtX, AtY and Up in centimetres
            // above the ground in world space, looking down towards ToX, ToY.
            float AtX=0,AtY=0,Up=0,ToX=0,ToY=0;
            if (Tuning && FParse::Value(*Looks[Sample/4],TEXT("AtX="),AtX))
            {
                FParse::Value(*Looks[Sample/4],TEXT("AtY="),AtY); FParse::Value(*Looks[Sample/4],TEXT("Up="),Up);
                FParse::Value(*Looks[Sample/4],TEXT("ToX="),ToX); FParse::Value(*Looks[Sample/4],TEXT("ToY="),ToY);
                // Four stops along the line between the two points.
                const FVector Step=FVector(ToX-AtX,ToY-AtY,0)*.25*(Sample%4);
                FVector From=FVector(AtX,AtY,0)+Step, To=From+FVector(ToX-AtX,ToY-AtY,0).GetSafeNormal()*250.;
                From.Z=Valley->HeightAt(From)+Up; To.Z=Valley->HeightAt(To);
                S={From-Valley->Spawn,To-Valley->Spawn,24.,16.};
            }
            if (S.Lens>0)
            {
                const bool AtFig=Shot==0 || Shot==6 || Shot==7 || Shot==10 || Shot==15;
                Pos=Valley->Spawn+(AtFig?FVector(405,208,0):FVector(50,-380,0));
                Pos.Z=Valley->HeightAt(Pos);
                Heading=-148.;
                for (bool& Contact:Planted) Contact=false;
            }
            for (int J=0;J<60;++J) Advance(1./60,FVector::ZeroVector,false,false);
            Camera(1.);
            auto& PP=View->PostProcessSettings;
            PP.bOverride_DepthOfFieldFocalDistance=PP.bOverride_DepthOfFieldSensorWidth=PP.bOverride_DepthOfFieldFstop=S.Lens>0;
            if (S.Lens>0)
            {
                const FVector At=Valley->Spawn+S.At;
                const FVector Axis=(S.Aim-S.At).GetSafeNormal();
                const FVector Eyes=GetActorTransform().TransformPosition(
                    (Pose[Id.FindChecked(TEXT("l_eye"))].GetLocation()+Pose[Id.FindChecked(TEXT("r_eye"))].GetLocation())*.5);
                View->SetWorldLocationAndRotation(At,Axis.Rotation());
                View->FieldOfView=FMath::RadiansToDegrees(2.*FMath::Atan(18./S.Lens));
                PP.DepthOfFieldSensorWidth=36.f;
                PP.DepthOfFieldFstop=S.Stop;
                PP.DepthOfFieldFocalDistance=Shot==0 || Shot==6 || Shot==7 || Shot==10 || Shot==15 ? (Eyes-At)|Axis :
                    Shot==1 ? 924. : (S.Aim-S.At).Size();
                UE_LOG(LogTemp,Display,TEXT("PRIMAL patch %d lens=%.0f focus=%.1f height=%.1f"),
                    Shot,S.Lens,PP.DepthOfFieldFocalDistance,At.Z-Valley->HeightAt(At));
            }
        }
        if (Frame%Hold==0)
            Picture(FString::Printf(TEXT("Patch%02d.png"),Sample),false,false);
        return;
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("DiveStudy")))
    {
        // Under water, just up again, and ten seconds later, in the deepest
        // part of the river near the start.
        static FVector Deep;
        if (Frame==1)
        {
            double Most=0;
            for (double X=-5000;X<=5000;X+=100) for (double Y=-5000;Y<=5000;Y+=100)
            {
                FVector P=Valley->Spawn+FVector(X,Y,0);
                P.Z=Valley->HeightAt(P);
                const double Depth=Valley->River(P)-P.Z;
                bool Clear=true;
                for (const auto& T:Valley->Trees) if (FVector::Dist2D(T.Base,P)<350) { Clear=false; break; }
                if (Clear && Depth>Most) { Most=Depth; Deep=P; }
            }
            UE_LOG(LogTemp,Display,TEXT("PRIMAL dive depth %.0f at %s"),Most,*Deep.ToString());
        }
        const double Level=Valley->River(Deep);
        FVector At=Deep;
        At.Z=Frame<=90?FMath::Max(Deep.Z+15.,Level-35.):Level+45.;
        float Turn=0;
        FParse::Value(FCommandLine::Get(),TEXT("DiveYaw="),Turn);
        View->SetWorldLocationAndRotation(At,FRotator(Frame<=90?6.:-4.,Turn,0));
        View->FieldOfView=70;
        WetLens(1./60);
        if (Frame==90) Picture(TEXT("Dive0.png"),false,false);
        if (Frame==120) Picture(TEXT("Dive1.png"),false,false);
        if (Frame==690) Picture(TEXT("Dive2.png"),false,false);
        if (Frame>=720)
        {
            UE_LOG(LogTemp,Display,TEXT("PRIMAL REVIEW failures=%d"),Failures);
            FPlatformMisc::RequestExitWithStatus(false,0);
        }
        return;
    }
    FString Spots;
    if (FParse::Value(FCommandLine::Get(),TEXT("Spots="),Spots,false))
    {
        // Each spot is x/y/height/pitch/yaw/lens, separated by semicolons. With
        // -Dolly=cm the camera moves that far forward from every spot at
        // 1.5 m/s, and saves a picture every half second.
        TArray<FString> List;
        Spots.ParseIntoArray(List,TEXT(";"));
        float Dolly=0;
        FParse::Value(FCommandLine::Get(),TEXT("Dolly="),Dolly);
        constexpr int Wait=60, Every=30;
        const int Moves=Dolly>0?FMath::CeilToInt(Dolly/75.f):0, Span=Wait+Moves*Every;
        const int Which=(Frame-1)/Span, Step=(Frame-1)%Span+1;
        if (Which>=List.Num())
        {
            UE_LOG(LogTemp,Display,TEXT("PRIMAL REVIEW failures=%d"),Failures);
            FPlatformMisc::RequestExitWithStatus(false,0);
            return;
        }
        TArray<FString> F;
        List[Which].ParseIntoArray(F,TEXT("/"));
        if (F.Num()!=6) { UE_LOG(LogTemp,Error,TEXT("PRIMAL spot %d needs six numbers"),Which); FPlatformMisc::RequestExitWithStatus(false,1); return; }
        auto V=[&F](int I){ return FCString::Atod(*F[I]); };
        const FRotator Facing(V(3),V(4),0);
        FVector At(V(0),V(1),0);
        At+=FRotator(0,V(4),0).Vector()*(2.5*FMath::Max(0,Step-Wait));
        At.Z=Valley->HeightAt(At)+V(2);
        View->SetWorldLocationAndRotation(At,Facing);
        View->FieldOfView=V(5);
        if (Step==Wait || (Step>Wait && (Step-Wait)%Every==0))
        {
            const int Shot=(Step-Wait)/Every;
            UE_LOG(LogTemp,Display,TEXT("PRIMAL spot %d shot %d at %s"),Which,Shot,*At.ToString());
            Picture(Moves?FString::Printf(TEXT("Spot%02d_%02d.png"),Which,Shot):FString::Printf(TEXT("Spot%02d.png"),Which),false,false);
        }
        return;
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("GripStudy")))
    {
        constexpr int Hold=30;
        const int Sample=(Frame-1)/Hold, Which=Sample/6, Shot=Sample%6;
        if (Which>=3)
        {
            UE_LOG(LogTemp,Display,TEXT("PRIMAL REVIEW failures=%d"),Failures);
            FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
            return;
        }
        if ((Frame-1)%Hold==0)
        {
            if (Shot==0 && !SelectChimp(Which)) { ++Failures; return; }
            ResetPlayer();
            for (int J=0;J<55;++J) Advance(1./60,FVector::ZeroVector,false,false);
            if (Shot>=2)
            {
                for (int J=0;J<(Shot>=4?419:323);++J) Advance(1./60,FVector::ForwardVector,false,false);
                if (Tree<0) ++Failures;
                for (int J=0;J<26;++J) Advance(1./60,FVector::ZeroVector,false,false);
            }
            Camera(1.);
#if WITH_EDITOR
            if (Shot%2==0 && FParse::Param(FCommandLine::Get(),TEXT("CheckPads")))
                MeasureGripSkin(*Valley,Tree,GetActorTransform(),Pose,Bind,Sample);
#endif
            const int Limb=Shot%2?2:0;
            const FName Effector=Limb?TEXT("footL"):TEXT("handL");
            const FVector Local=Pose[Id.FindChecked(Effector)].TransformPosition(ContactPoint(Limb,!Climbing()));
            const FVector Target=GetActorTransform().TransformPosition(Local)+FVector(0,0,(Climbing()?-3.:8.)*BodyScale);
            const FVector Offset=Climbing()?FVector(-38,116,13):FVector(67,98,26);
            const FVector At=Target+GetActorQuat().RotateVector(Offset)*BodyScale;
            View->SetWorldLocationAndRotation(At,(Target-At).Rotation());
            View->FieldOfView=54;
        }
        if (Frame%Hold==0)
            Picture(FString::Printf(TEXT("Grip%02d.png"),Sample),false,false);
        return;
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("PortraitReel")))
    {
        // Keep the lens independent of head rotation so glances and
        // small motions remain visible. The first blink is in this shot.
        if (Frame==1)
        {
            if (!Western()) { FPlatformMisc::RequestExitWithStatus(false,1); return; }
            ResetPlayer();
            if (FParse::Param(FCommandLine::Get(),TEXT("InShade")))
            {
                Pos=FVector(8700,6750,0);
                Pos.Z=Valley->HeightAt(Pos);
            }
            Clock=0;
        }
        Advance(1./60,FVector::ZeroVector,false,false);
        Camera(1./60);
        const int F=Frame-37;
        const double T=FMath::SmoothStep(-28.,243.,double(F));
        const double Angle=.79-.86*T;
        const double Range=158.-24.*T;
        const FVector Centre=Pos+FVector(ChimpIndex==2?65:54,0,101)*BodyScale;
        const FVector At=Centre+FVector(Range*FMath::Cos(Angle),Range*FMath::Sin(Angle),14.-17.*T)*BodyScale;
        const FVector Eyes=GetActorTransform().TransformPosition(
            (Pose[Id.FindChecked(TEXT("l_eye"))].GetLocation()+Pose[Id.FindChecked(TEXT("r_eye"))].GetLocation())*.5);
        const FVector Aim=FMath::Lerp(Centre,Eyes-FVector(0,0,5*BodyScale),.29);
        View->SetWorldLocationAndRotation(At,(Aim-At).Rotation());
        View->FieldOfView=ChimpIndex==2?47:40;
        auto& PP=View->PostProcessSettings;
        PP.bOverride_DepthOfFieldFocalDistance=PP.bOverride_DepthOfFieldFstop=true;
        PP.bOverride_DepthOfFieldSensorWidth=true;
        PP.DepthOfFieldSensorWidth=36.f;
        PP.DepthOfFieldFstop=ChimpIndex==2?5.6f:4.f;
        PP.DepthOfFieldFocalDistance=FVector::Distance(At,Eyes);
        if (F>=0 && F<216 && (F%12==0 || (F>=103 && F<=121) || !FParse::Param(FCommandLine::Get(),TEXT("SamplePortrait"))))
            Picture(FString::Printf(TEXT("Face%04d.png"),F),false,false);
        if (F==217) FPlatformMisc::RequestExitWithStatus(false,0);
        return;
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("PortraitStudy")))
    {
        constexpr int Hold=34;
        const int Sample=(Frame-1)/Hold, Which=Sample/6, Angle=Sample%6;
        if (Which>=3)
        {
            UE_LOG(LogTemp,Display,TEXT("PRIMAL REVIEW failures=%d"),Failures);
            FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
            return;
        }
        if ((Frame-1)%Hold==0)
        {
            if (Angle==0 && !SelectChimp(Which)) { ++Failures; return; }
            ResetPlayer();
            Clock=0;
            if (Angle<=1 || Angle==4)
            {
                Pos=FVector(8700,6750,0);
                Pos.Z=Valley->HeightAt(Pos);
            }
            for (int J=0;J<60;++J) Advance(1./60,FVector::ZeroVector,false,false);
            Camera(1);
            const auto& Head=Pose[Id.FindChecked(TEXT("head"))];
            const FVector Target=Head.TransformPosition(FVector(19,0,-4));
            const FVector FaceOffsets[]={{118,5,2},{88,83,11},{108,45,8},{65,-103,6}};
            const FVector Aim=Angle<4?Target:Angle==4?FVector(-7,0,85):FVector(12,0,59);
            const FVector Offset=Angle<4?Head.GetRotation().RotateVector(FaceOffsets[Angle]):
                Angle==4?FVector(-211,99,38):FVector(116,305,8);
            auto World=GetActorTransform();
            const FVector At=World.TransformPosition(Aim+Offset);
            View->SetWorldLocationAndRotation(At,(World.TransformPosition(Aim)-At).Rotation());
            View->FieldOfView=Angle<4?(Which==2?44:37):Angle==4?44:52;
            auto& PP=View->PostProcessSettings;
            PP.bOverride_DepthOfFieldFocalDistance=true;
            PP.bOverride_DepthOfFieldFstop=true;
            PP.bOverride_DepthOfFieldSensorWidth=true;
            PP.DepthOfFieldSensorWidth=36.f;
            PP.DepthOfFieldFstop=4.f;
            PP.DepthOfFieldFocalDistance=Angle<4?FVector::Distance(At,World.TransformPosition(
                Pose[Id.FindChecked(Angle==3?TEXT("r_eye"):TEXT("l_eye"))].GetLocation())):0.;
        }
        if (Frame%Hold==0)
            Picture(FString::Printf(TEXT("Portrait%02d.png"),Sample),false,false);
        return;
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("ClimbReel")))
    {
        if (Frame==1)
        {
            ResetPlayer();
            for (int J=0;J<305;++J) Advance(1./60,FVector::ForwardVector,false,false);
        }
        const int F=Frame-21;
        const FVector Stick=F<0?FVector::ZeroVector:F<105?FVector::ForwardVector:F<128?FVector::ZeroVector:
            F<166?FVector::RightVector:F<255?-FVector::ForwardVector:FVector::ZeroVector;
        Advance(1./60,Stick,false,false);
        Camera(1./60);
        const double Angle=FMath::Lerp(1.88,3.97,FMath::SmoothStep(63.,202.,double(F)));
        FVector At=Pos+GetActorQuat().RotateVector(FVector(421*FMath::Cos(Angle),421*FMath::Sin(Angle),105)*BodyScale);
        View->SetWorldLocationAndRotation(At,(Pos+FVector(0,0,104)*BodyScale-At).Rotation());
        View->FieldOfView=58;
        if (F>=0 && F<270 && (F%6==0 || !FParse::Param(FCommandLine::Get(),TEXT("SampleClimb"))))
            Picture(FString::Printf(TEXT("Climb%04d.png"),F),false,false);
        if (F==271)
        {
            if (Tree<0) ++Failures;
            UE_LOG(LogTemp,Display,TEXT("PRIMAL REVIEW failures=%d"),Failures);
            FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
        }
        return;
    }
    // Everything away from the ground in one take, at 30 frames a second:
    // leap, climb, rest, circle, climb down, push off, then the river and the
    // shake on the bank. -OffGround=0, 1 or 2 picks the animal.
    int OffGround=0;
    if (FParse::Value(FCommandLine::Get(),TEXT("OffGround="),OffGround))
    {
        constexpr int Climb=720, Length=1290;
        const int F=Frame-21;
        if (Frame==1)
        {
            if (!SelectChimp(OffGround)) { FPlatformMisc::RequestExitWithStatus(false,1); return; }
            ResetPlayer();
            Clock=0;
            for (int J=0;J<215;++J) Advance(1./60,FVector::ForwardVector,false,false);
        }
        if (F==Climb)
        {
            // Where the river is deep enough to swim a few strokes.
            ResetPlayer();
            Pos+=FVector(-1330,975,0);
            Pos.Z=Valley->HeightAt(Pos);
            Heading=Yaw=FMath::RadiansToDegrees(3.53);
            Bucket=APrimalForest::Cell(Pos);
            Valley->Query(Pos,Nearby);
            Advance(1./60,FVector::ZeroVector,false,false);
        }
        const int G=F-Climb;
        FVector Stick=FVector::ZeroVector;
        if (F>=0 && F<Climb)
            Stick=F<200?FVector::ForwardVector:F<470?FVector::ZeroVector:F<540?FVector::RightVector:
                F<600?-FVector::ForwardVector:FVector::ZeroVector;
        else if (G>=0) Stick=FVector::ForwardVector*(G<20?0.:G<190?1.:G<250?0.:G<410?-1.:0.);
        if (F>=0) Advance(1./60,Stick,false,F==615);
        Camera(1./60);
        // -BackView films the climb from behind, where the player's camera is.
        const bool Behind=FParse::Param(FCommandLine::Get(),TEXT("BackView"));
        // Side view on the trunk, close enough at first to stay inside the
        // undergrowth, then from over the water, beside the swimmer.
        const double Angle=G<0?FMath::DegreesToRadians(Heading+(Behind?168.:FMath::Lerp(105.,140.,FMath::SmoothStep(0.,300.,double(F))))):2.05;
        const double Away=(G<0?FMath::Lerp(290.,430.,FMath::SmoothStep(20.,120.,double(F))):390.)*BodyScale;
        if (F<=0 || G==0) Focus=Pos;
        FVector At=Focus+FVector(Away*FMath::Cos(Angle),Away*FMath::Sin(Angle),(G<0?35.:125.)*BodyScale);
        At.Z=FMath::Max(At.Z,FMath::Max(Valley->HeightAt(At),Valley->River(At))+25.);
        View->SetWorldLocationAndRotation(At,(Focus-At).Rotation());
        View->FieldOfView=55;
        if (F>=0 && F<Length && F%2==0) Picture(FString::Printf(TEXT("OffGround%d_%04d.png"),OffGround,F/2),false,false);
        if (F==Length+1)
        {
            UE_LOG(LogTemp,Display,TEXT("PRIMAL REVIEW failures=%d"),Failures);
            FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
        }
        return;
    }
    // Up a trunk near the start, onto a limb and on from tree to tree, seen by
    // the player's own camera or, with -SideView, from beside the limb.
    // -LimbRoute=0, 1 or 2 picks the animal. With -LimbRun it takes no
    // pictures and stores the frame times. -SwingRoute= goes below a limb and
    // swings along instead.
    // -NestRoute=0, 1 or 2: one of the animals builds a nest and rests in it.
    // -Place= picks the nest.
    int NestRoute=0;
    if (FParse::Value(FCommandLine::Get(),TEXT("NestRoute="),NestRoute))
    {
        constexpr int Length=1680;
        const int F=Frame-21;
        if (Frame==1)
        {
            int Place=NestRoute;
            FParse::Value(FCommandLine::Get(),TEXT("Place="),Place);
            if (!SelectChimp(NestRoute) || !StartNestRoute(Place)) { FPlatformMisc::RequestExitWithStatus(false,1); return; }
        }
        if (F>=0)
        {
            RestInReview=true;
            NestPress=F==70;
            Advance(1./60,F<60 || F>1560?FVector(.6,0,0):FVector::ZeroVector,false,false);
        }
        Camera(1./60);
        if (FParse::Param(FCommandLine::Get(),TEXT("SideView")))
        {
            const FVector Beside=Valley->OnLimb(LimbUnderfoot,Pos).Along.RotateAngleAxis(62.,FVector::UpVector);
            if (F<=0) Focus=Pos+FVector(0,0,45.*BodyScale);
            const FVector At=Focus+Beside*(330.*BodyScale)+FVector(0,0,85.*BodyScale);
            View->SetWorldLocationAndRotation(At,(Focus-At).Rotation());
            View->FieldOfView=52;
        }
        if (F>=0 && F<Length && F%2==0) Picture(FString::Printf(TEXT("Nest%d_%04d.png"),NestRoute,F/2),false,false);
        if (F==Length+1) FPlatformMisc::RequestExitWithStatus(false,0);
        return;
    }
    int LimbRoute=0;
    const bool Swung=FParse::Value(FCommandLine::Get(),TEXT("SwingRoute="),LimbRoute);
    if (Swung || FParse::Value(FCommandLine::Get(),TEXT("LimbRoute="),LimbRoute))
    {
        constexpr int Length=1200;
        const bool Timed=FParse::Param(FCommandLine::Get(),TEXT("LimbRun"));
        // -LimbRoute=0 -Player=34 films one of the players of RunRoamChecks().
        int Runner=INDEX_NONE;
        FParse::Value(FCommandLine::Get(),TEXT("Player="),Runner);
        const int F=Frame-21;
        if (Frame==1)
        {
            if (!SelectChimp(LimbRoute)) { FPlatformMisc::RequestExitWithStatus(false,1); return; }
            if (!(Swung?StartSwingRoute():Runner>=0?StartRoam(Runner,60):StartLimbRoute())) { FPlatformMisc::RequestExitWithStatus(false,1); return; }
            RouteSamples.Reserve(Length+1);
        }
        if (Timed && F>=0 && F<=Length)
            RouteSamples.Add({FPlatformTime::Seconds(),FPlatformTime::ToMilliseconds64(RHIGetGPUFrameCycles()),
                FPlatformTime::ToMilliseconds64(GGameThreadTime),FPlatformTime::ToMilliseconds64(GRenderThreadTime)});
        if (F>=0) { if (Swung) StepSwingRoute(F); else if (Runner>=0) RoamStep(137.5*Runner,F); else StepLimbRoute(); }
        Camera(1./60);
        if (FParse::Param(FCommandLine::Get(),TEXT("SideView")))
        {
            if (F<=0) Focus=Pos;
            const FVector Beside=FRotator(0,Heading+68.,0).Vector();
            const FVector At=Focus+Beside*(460.*BodyScale)+FVector(0,0,95.*BodyScale);
            View->SetWorldLocationAndRotation(At,(Focus-At).Rotation());
            View->FieldOfView=55;
        }
        if (!Timed && F>=0 && F<Length && F%2==0) Picture(FString::Printf(TEXT("%s%d_%04d.png"),Swung?TEXT("Swing"):TEXT("Limb"),LimbRoute,F/2),false,false);
        if (F==Length+1)
        {
            if (Timed)
            {
                FString Text=TEXT("FrameTime,GPUTime,GameThreadTime,RenderThreadTime\n");
                const FString Folder=FPaths::ProjectSavedDir()/TEXT("Profiling/Primal");
                IFileManager::Get().MakeDirectory(*Folder,true);
                for (int I=1;I<RouteSamples.Num();++I)
                {
                    const auto& R=RouteSamples[I];
                    Text+=FString::Printf(TEXT("%.5f,%.4f,%.4f,%.4f\n"),(R.Tick-RouteSamples[I-1].Tick)*1000.,R.Gpu,R.Game,R.Render);
                }
                if (!FFileHelper::SaveStringToFile(Text,*(Folder/(Swung?TEXT("Swing.csv"):TEXT("Limbs.csv"))),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) ++Failures;
            }
            UE_LOG(LogTemp,Display,TEXT("PRIMAL limb route: limbs reached=%d, holds %d, height %.1f m"),Trips,HangHolds,(Pos.Z-Valley->HeightAt(Pos))*.01);
            if (Swung?HangHolds<5:Runner<0 && !Trips) ++Failures;
            UE_LOG(LogTemp,Display,TEXT("PRIMAL REVIEW failures=%d"),Failures);
            FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
        }
        return;
    }
    const bool WaterReel=FParse::Param(FCommandLine::Get(),TEXT("WaterReel"));
    if (WaterReel || FParse::Param(FCommandLine::Get(),TEXT("WaterStudy")))
    {
        // Enter and leave the river under the character's own power. The
        // final two stills hold a single pose on shore to isolate drying.
        constexpr int Length=575;
        const int F=(Frame-1)%Length, Which=(Frame-1)/Length;
        if (Which>=(WaterReel?1:3))
        {
            UE_LOG(LogTemp,Display,TEXT("PRIMAL REVIEW failures=%d"),Failures);
            FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
            return;
        }
        if (F==0)
        {
            if (WaterReel?!Western():!SelectChimp(Which))
            {
                FPlatformMisc::RequestExitWithStatus(false,1);
                return;
            }
            ResetPlayer();
            Clock=0;
            NoseClearance=1.e6;
            PeakWet=CrownWet=0.;
            SwimFrames=0;
        }
        if (F<500)
        {
            const double Input=F<40?0.:F<229?-1.:F<244?0.:F<448?1.:0.;
            Advance(1./60,FVector::ForwardVector*Input,false,false);
            Camera(1./60);
            for (const FName N:{FName("l_nose"),FName("r_nose")})
            {
                const FVector Tip=GetActorTransform().TransformPosition(Pose[Id.FindChecked(N)].GetLocation());
                if (Valley->River(Tip)>Valley->HeightAt(Tip))
                {
                    if (Tip.Z-Valley->River(Tip)<NoseClearance && FParse::Param(FCommandLine::Get(),TEXT("RiverLog")))
                        UE_LOG(LogTemp,Display,TEXT("PRIMAL nostril model=%d frame=%d state=%d swim=%.2f tip=%.2f depth=%.2f difference=%.2f"),
                            ChimpIndex,F,int(Mode),SwimBlend,Tip.Z-Valley->River(Tip),Valley->River(Pos)-Pos.Z,Valley->River(Tip)-Valley->River(Pos));
                    NoseClearance=FMath::Min(NoseClearance,Tip.Z-Valley->River(Tip));
                }
            }
            if (Mode==EPrimalMotion::Swim) ++SwimFrames;
            PeakWet=FMath::Max(PeakWet,double(Moisture[1]));
            CrownWet=FMath::Max(CrownWet,double(Moisture[23]));
        }
        if (F==533)
        {
            const float BankWet=Moisture[1];
            // Fast-forward just the material response in this test.
            for (int I=0;I<360;++I) UpdateCoat(1./8);
            const bool Pass=Mode==EPrimalMotion::Idle && SwimFrames>10 && NoseClearance>0.
                && NoseClearance<200 && PeakWet>.85 && CrownWet<.24 && BankWet>.33f && Moisture[1]<.01f;
            if (!Pass) ++Failures;
            UE_LOG(LogTemp,Display,TEXT("PRIMAL %s river coat model=%d swim=%d nose=%.2f cm peak=%.2f crown=%.2f bank=%.2f dry=%.2f"),
                Pass?TEXT("PASS"):TEXT("FAIL"),ChimpIndex,SwimFrames,NoseClearance,PeakWet,CrownWet,BankWet,Moisture[1]);
        }
        const FVector At=F<465 ? Valley->Spawn+FVector(-525,183,34) :
            Pos+FVector(207,215,84)*BodyScale;
        const FVector Aim=Pos+FVector(F<465?0.:21.,0.,F<465?78.:64.)*BodyScale;
        View->SetWorldLocationAndRotation(At,(Aim-At).Rotation());
        View->FieldOfView=F<465?(ChimpIndex==2?42:55):53;
        if (FParse::Param(FCommandLine::Get(),TEXT("NoCaptures"))) return;
        if (WaterReel && F<464)
            Picture(FString::Printf(TEXT("Swim%04d.png"),F),false,false);
        else if (!WaterReel && ((F>=90 && F<=420 && F%30==0) || F==528 || F==573))
            Picture(FString::Printf(TEXT("Coat%d_%03d.png"),Which,F),false,false);
        return;
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("BankStudy")))
    {
        // World coordinates relative to the spawn, in cm. Hold a range
        // of grazing and top-down angles before testing a live crossing.
        struct FBankCamera { FVector Offset,Aim; float Lens; };
        static const FBankCamera Shots[]={
            {{-495,  15, -52},{-808,-245, -18}, 63},
            {{-554,-374, -69},{-680, 190, -62}, 68},
            {{-515, 185, 252},{-584,-204, -83}, 72},
            {{-410,  42, 162},{-730, 285,-102}, 53},
            {{-514,-126, -37},{-251,-391, -40}, 60},
            {{-156, -82,  31},{  33,-232,  22}, 57},
            {{-198, 245,  62},{ 218,  16, 114}, 67},
            {{ 635, 225, 320},{-752,-165, 116}, 79}
        };
        constexpr int Hold=50;
        const int F=Frame-1-int(UE_ARRAY_COUNT(Shots))*Hold;
        if (F<0)
        {
            if (Frame==1) ResetPlayer();
            const auto& Shot=Shots[(Frame-1)/Hold];
            View->SetWorldLocationAndRotation(Valley->Spawn+Shot.Offset,(Shot.Aim-Shot.Offset).Rotation());
            View->FieldOfView=Shot.Lens;
            if (Frame%Hold==0) Picture(
                FString::Printf(TEXT("Bank%02d.png"),(Frame-1)/Hold),false,false);
            return;
        }
        if (F==0) ResetPlayer();
        Advance(1./60,-FVector::ForwardVector,false,false);
        Camera(1./60);
        const FVector At=Valley->Spawn+FVector(-487,274,64);
        View->SetWorldLocationAndRotation(At,(Pos+FVector(0,0,59)-At).Rotation());
        View->FieldOfView=53;
        if (F>=90 && F<=240 && F%30==0)
            Picture(FString::Printf(TEXT("Wade%03d.png"),F),false,false);
        if (F==246)
        {
            if (WakeCount<2 || Pos.X>Valley->Spawn.X-450) ++Failures;
            UE_LOG(LogTemp,Display,TEXT("PRIMAL crossing travel=%.0f cm wakes=%d"),Valley->Spawn.X-Pos.X,WakeCount);
            UE_LOG(LogTemp,Display,TEXT("PRIMAL REVIEW failures=%d"),Failures);
            FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
        }
        return;
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("RiverRun")))
    {
        // Fixed steps keep this traversal identical on slow and fast GPUs.
        // Skip startup frames in the CSV. Include on-foot and vertical travel.
        if (Frame==1)
        {
            ResetPlayer();
            RouteSamples.Reserve(801);
        }
        // The fixed 1/60 motion step is independent of wall time. Store
        // actual tick timestamps then write once OUTSIDE the measured run.
        // Thread counters are asynchronous and are for orientation only.
        if (Frame<=801)
            RouteSamples.Add({FPlatformTime::Seconds(),FPlatformTime::ToMilliseconds64(RHIGetGPUFrameCycles()),
                FPlatformTime::ToMilliseconds64(GGameThreadTime),FPlatformTime::ToMilliseconds64(GRenderThreadTime)});
        if (Frame==810)
        {
            FString Text=TEXT("FrameTime,GPUTime,GameThreadTime,RenderThreadTime\n");
            const FString Folder=FPaths::ProjectSavedDir()/TEXT("Profiling/Primal");
            IFileManager::Get().MakeDirectory(*Folder,true);
            for (int I=1;I<RouteSamples.Num();++I)
            {
                const auto& R=RouteSamples[I];
                Text+=FString::Printf(TEXT("%.5f,%.4f,%.4f,%.4f\n"),
                    (R.Tick-RouteSamples[I-1].Tick)*1000.,R.Gpu,R.Game,R.Render);
            }
            const bool OK=RouteSamples.Num()==801 &&
                FFileHelper::SaveStringToFile(Text,*(Folder/TEXT("Traversal.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
            UE_LOG(LogTemp,Display,TEXT("PRIMAL %s river samples %d"),OK?TEXT("PASS"):TEXT("FAIL"),RouteSamples.Num()-1);
            if (!OK) ++Failures;
        }
        Advance(1./60,Frame>120?FVector::ForwardVector:FVector::ZeroVector,false,false);
        Camera(1./60);
        if (Frame==460 || Frame==700)
        {
            UE_LOG(LogTemp,Display,TEXT("PRIMAL river traversal frame=%d tree=%d height=%.0f"),Frame,Tree,Pos.Z-Valley->HeightAt(Pos));
            // The route climbs this trunk. Its number changes with the layout.
            const bool OnRouteTrunk=Valley->Trees.IsValidIndex(Tree) &&
                FVector2D::Distance(FVector2D(Valley->Trees[Tree].Base),FVector2D(612.9,-889.9))<20.;
            if (!OnRouteTrunk || FMath::Abs((Pos.Z-Valley->HeightAt(Pos))-(Frame==460?191.:746.))>1.) ++Failures;
        }
        if (Frame>=920)
        {
            UE_LOG(LogTemp,Display,TEXT("PRIMAL REVIEW failures=%d"),Failures);
            FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
        }
        return;
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("ForestStudy")))
    {
        // The same stills under different levels, lighting and quality settings.
        constexpr int FramesPerView=42;
        const int I=(Frame-1)/FramesPerView;
        if (I>=22)
        {
            if (Photo) TogglePhoto();
            const auto& PP=View->PostProcessSettings;
            if (PP.bOverride_DepthOfFieldFocalDistance!=(Scene.Stop>0) || Photo) ++Failures;
            // Each look keeps its own lens and exposure through photo mode,
            // and a full turn through them comes back to the first.
            const int First=LookIndex;
            const float Grain=PP.FilmGrainIntensity, Shutter=PP.MotionBlurAmount, Bright=Scene.Exposure;
            bool Steady=true;
            for (int J=0;J<FPrimalLook::Count;++J)
            {
                SetLook((LookIndex+1)%FPrimalLook::Count);
                const float Bias=PP.AutoExposureBias, Aperture=PP.DepthOfFieldFstop;
                TogglePhoto();
                Steady &= Photo && PP.bOverride_DepthOfFieldFocalDistance;
                TogglePhoto();
                Steady &= !Photo && PP.bOverride_DepthOfFieldFocalDistance==(Scene.Stop>0) &&
                    (Scene.Stop<=0 || PP.DepthOfFieldFstop==Aperture) && FMath::IsNearlyEqual(PP.AutoExposureBias,Bias);
            }
            Steady &= LookIndex==First && PP.FilmGrainIntensity==Grain && PP.MotionBlurAmount==Shutter && Scene.Exposure==Bright;
            UE_LOG(LogTemp,Display,TEXT("PRIMAL %s looks through photo mode"),Steady?TEXT("PASS"):TEXT("FAIL"));
            if (!Steady) ++Failures;
            UE_LOG(LogTemp,Display,TEXT("PRIMAL REVIEW failures=%d"),Failures);
            FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
            return;
        }
        if ((Frame-1)%FramesPerView==0)
        {
            if (Photo)
            {
                const FVector Prior=PhotoOrigin;
                TogglePhoto();
                if (Photo || !Prior.Equals(View->GetComponentLocation(),.01) ||
                    !FMath::IsNearlyEqual(PhotoStartExposure,View->PostProcessSettings.AutoExposureBias)) ++Failures;
            }
            ResetPlayer();
            for (int J=0;J<55;++J) Advance(1./60,FVector::ZeroVector,false,false);
            if (I==4 || I==5 || I==14)
                for (int J=0;J<(I==5?680:355);++J) Advance(1./60,FVector::ForwardVector,false,false);
            if (I==10 || I==11 || I==13)
            {
                Pos=FVector(8700,6750,0);
                Pos.Z=Valley->HeightAt(Pos);
                for (int J=0;J<60;++J) Advance(1./60,FVector::ZeroVector,false,false);
            }
            Camera(1);
            auto Shot=[&](FVector Offset,FVector Aim,float Fov){
                const FVector At=Pos+Offset;
                View->SetWorldLocationAndRotation(At,(Pos+Aim-At).Rotation());
                View->FieldOfView=Fov;
                FollowFocus();
            };
            if (I==1) Shot({310,204,114},{8,0,74},46);
            if (I==2) Shot({-296,54,110},{196,0,410},79);
            if (I==3) Shot({-260,-12,110},{-140,0,2200},90);
            if (I==4) Shot(GetActorQuat().RotateVector({-311,-221,146}),{0,0,65},57);
            if (I==5) Shot(GetActorQuat().RotateVector({-406,93,164}),{0,0,141},78);
            if (I>=6 && I<=8)
            {
                Fly=true;
                Time=I==6?.1:I==7?24.:38.;
                Camera(1./60);
            }
            if (I==9)
            {
                Shot({-1450,2450,5090},{625,-950,3850},65);
                View->PostProcessSettings.AutoExposureBias=Scene.Aerial-Valley->DaylightStops;
            }
            if (I==10) Shot({365,245,97},{10,0,76},42);
            if (I==11) Shot({-275,0,142},{215,80,250},70);
            if (I==19) Shot({-435,370,10},{-695,-210,-41},72);
            if (I==20) Shot({92,313,95},{-127,-158,49},64);
            if (I==21) Shot({109,-267,64},{-55,128,62},60);
            if (I>=12 && I<=18)
            {
                if (I==15) { Fly=true; Time=33; Camera(1./60); }
                TogglePhoto();
                if (I==12) { PhotoOrbit=FRotator(-5,-149,0); PhotoPan=52; PhotoHeight=-13; PhotoLens=33; PhotoDistance=523; }
                if (I==13) { PhotoOrbit=FRotator(-2,-146,0); PhotoPan=55; PhotoHeight=19; PhotoLens=24; PhotoDistance=390; }
                if (I==14) { PhotoOrbit=FRotator(-6,34,0); PhotoPan=5; PhotoHeight=8; PhotoLens=44; PhotoDistance=490; PhotoExposureSteps=1; }
                if (I==15) PhotoLens=58;
                if (I==16) { PhotoLens=80; PhotoTilt=79; PhotoYaw=15; PhotoSharp=true; }
                if (I==17) { PhotoLens=67; PhotoTilt=33; PhotoYaw=-27; PhotoSharp=true; }
                if (I==18) { PhotoOrbit=FRotator(-4,-157,0); PhotoPan=53; PhotoHeight=29; PhotoLens=20; PhotoDistance=365; }
                PhotoCamera();
                if (!Photo || PhotoSharp!=(Fly || I==16 || I==17) ||
                    (!PhotoSharp && View->PostProcessSettings.DepthOfFieldFocalDistance<=0)) ++Failures;
                if (I==16 && View->GetComponentRotation().Pitch<60.) ++Failures;
                if (I==14 && View->PostProcessSettings.AutoExposureBias<PhotoStartExposure+.32f) ++Failures;
            }
        }
        if (I==18 && Frame%FramesPerView==FramesPerView-4 && FParse::Param(FCommandLine::Get(),TEXT("TestPhotoSave"))) SavePhoto();
        if (Frame%FramesPerView==0)
        {
            UE_LOG(LogTemp,Display,TEXT("PRIMAL view %d at %s facing %s fov %.1f tree %d"),I,
                *View->GetComponentLocation().ToString(),*View->GetComponentRotation().ToString(),View->FieldOfView,Tree);
            Picture(FString::Printf(TEXT("Forest%02d.png"),I),false,false);
        }
        return;
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("ValleyReel")))
    {
        // Two shots at the actual player start. Allow the camera and TAA to settle.
        const int F=Frame-31;
        if (Frame==1)
        {
            ResetPlayer();
            for (int I=0;I<60;++I) Advance(1./60,FVector::ZeroVector,false,false);
        }
        Advance(1./60,F>=75 && F<269?FVector::ForwardVector:FVector::ZeroVector,false,false);
        Camera(1./60);
        if (F<145)
        {
            const double T=FMath::SmoothStep(0.,162.,double(F));
            const double Angle=.46+1.03*T;
            FVector At=Pos+FVector(315*FMath::Cos(Angle),315*FMath::Sin(Angle),142-40*T);
            View->SetWorldLocationAndRotation(At,(Pos+FVector(7+24*T,0,68)-At).Rotation());
            View->FieldOfView=53+8*T;
        }
        if (F>=0 && F<300 && (!FParse::Param(FCommandLine::Get(),TEXT("SampleValley")) || F%15==0))
            Picture(FString::Printf(TEXT("Valley%04d.png"),F),false,false);
        if (F>=301) FPlatformMisc::RequestExitWithStatus(false,0);
        return;
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("SunStudy")))
    {
        const bool Backlight=FParse::Param(FCommandLine::Get(),TEXT("Backlight"));
        constexpr int Step=20;
        int Sample=(Frame-1)/Step;
        if (Sample>=(Backlight?60:24)) { FPlatformMisc::RequestExitWithStatus(false,0); return; }
        if (Frame==1)
        {
            ResetPlayer();
            for (int I=0;I<60;++I) Advance(1./60,FVector::ZeroVector,false,false);
            Camera(1);
            if (Backlight)
            {
                for (TActorIterator<ADirectionalLight> It(GetWorld());It;++It)
                {
                    auto* L=CastChecked<UDirectionalLightComponent>(It->GetLightComponent());
                    if (!L->CastShadows) { L->SetIntensity(1.62f*SunScale); continue; }
                    L->SetIntensity(11.5f*SunScale);
                    L->SetLightColor(FLinearColor(1,.805f,.567f));
                    L->SetVolumetricScatteringIntensity(2.2f);
                }
                for (TActorIterator<AExponentialHeightFog> It(GetWorld());It;++It)
                {
                    auto* Fog=It->GetComponent();
                    Fog->SetFogDensity(.105f);
                    Fog->SetVolumetricFogScatteringDistribution(.73f);
                    Fog->SetVolumetricFogDistance(7500);
                }
            }
        }
        if ((Frame-1)%Step==0)
        {
            int Index=Sample/2;
            const double Azimuth[]={-90,-75,-45,-15,10,40,65,90,115,135,165,-115};
            const double Altitude[]={60,51,51,60,60,60,60,51,38,37,43,60};
            for (TActorIterator<ADirectionalLight> It(GetWorld());It;++It)
                if (It->GetLightComponent()->CastShadows)
                    It->SetActorRotation(Backlight?FRotator(-44.-5.*(Index/6),110.+9.*(Index%6),0):FRotator(-Altitude[Index],Azimuth[Index],0));
            if (Sample%2==0) Camera(1);
            else
            {
                FVector At=Pos+FVector(260,175,142);
                View->SetWorldLocationAndRotation(At,(Pos+FVector(0,0,64)-At).Rotation());
                View->FieldOfView=53;
            }
        }
        if (Frame%Step==0) Picture(FString::Printf(TEXT("%s%02d.png"),Backlight?TEXT("Beam"):TEXT("Light"),Sample),false,false);
        return;
    }
    // Only inspect the game's own master bus, never the OS or microphone.
    if ((Frame==1 || Frame==315) && FParse::Param(FCommandLine::Get(),TEXT("CheckMix")) &&
        FParse::Param(FCommandLine::Get(),TEXT("GaitReel")))
    {
        if (FAudioDevice* Device=GetWorld()->GetAudioDeviceRaw())
        {
            // Otherwise the mixer can suspend a silent bus and give zero samples.
            struct FKeepMixActive final : ISubmixBufferListener
            {
                virtual bool IsRenderingAudio() const override { return true; }
                virtual void OnNewSubmixBuffer(const USoundSubmix*,float*,int32,int32,int32,double) override {}
            };
            static TSharedRef<ISubmixBufferListener,ESPMode::ThreadSafe> Listener=MakeShared<FKeepMixActive,ESPMode::ThreadSafe>();
            if (Frame==1)
            {
                Device->RegisterSubmixBufferListener(Listener,Device->GetMainSubmixObject());
                Device->StartRecording(nullptr,6.f);
            }
            else
            {
                float Channels=0,Rate=0,Peak=0;
                const auto& Samples=Device->StopRecording(nullptr,Channels,Rate);
                Device->UnregisterSubmixBufferListener(Listener,Device->GetMainSubmixObject());
                for (float Sample:Samples) Peak=FMath::Max(Peak,FMath::Abs(Sample));
                UE_LOG(LogTemp,Display,TEXT("PRIMAL master mix samples=%d channels=%.0f rate=%.0f peak=%.9f"),
                    Samples.Num(),Channels,Rate,Peak);
            }
        }
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("WesternReview")))
    {
        const int Which=(Frame-1)/60, F=(Frame-1)%60;
        if (F==0 && !GIsEditor && FParse::Param(FCommandLine::Get(),TEXT("TestGraphics")))
        {
            // Exercise the same live changes as the menu, including the return to Balanced.
            if (Which>0) MenuChange(EPrimalItem::Graphics,1);
            const bool Lumen=View->PostProcessSettings.ReflectionMethod==EReflectionMethod::Lumen;
            if (Lumen!=(Graphics!=EPrimalGraphics::Balanced)) ++Failures;
        }
        if (Which>=3)
        {
            UE_LOG(LogTemp,Display,TEXT("PRIMAL REVIEW failures=%d"),Failures);
            FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
            return;
        }
        if (F==0)
        {
            if (!SelectChimp(Which)) { ++Failures; return; }
            RunChecks();
            RunLimbChecks();
            ResetPlayer();
            RunSwingChecks();
            ResetPlayer();
            RunRoamChecks();
            RunRoamChecks(false);
            RunNestChecks();
            ResetPlayer();
            // Movement tests advance time. Keep the comparison photos at
            // the same point between blinks for all three characters.
            Clock=0;
            Pos=FVector(8700,6750,0);
            Pos.Z=Valley->HeightAt(Pos);
            for (int I=0;I<60;++I) Advance(1./60,FVector::ZeroVector,false,false);
            Camera(1./60);
        }
        const FVector Locations[]={FVector(8,328,77),FVector(310,184,100),FVector(-283,182,92),FVector(165,45,119)};
        const int Angle=F/15;
        FVector At=Pos+Locations[Angle]*BodyScale;
        FVector AimAt=Angle==3?Pose[Id.FindChecked(TEXT("head"))].GetLocation()+FVector(18,0,-5):FVector(3,0,66);
        View->SetWorldLocationAndRotation(At,(Pos+AimAt*BodyScale-At).Rotation());
        View->FieldOfView=Angle==3?45:50;
        if (F%15==14) Picture(FString::Printf(TEXT("Western%d_%d.png"),Which,Angle),false,false);
        return;
    }
    // Hold a real climbing pose and the first loaded frame after a drop
    // long enough for the renderer to settle for a skinning review.
    if (FParse::Param(FCommandLine::Get(),TEXT("HipReview")))
    {
        if (Frame==1 || Frame==32)
        {
            ResetPlayer();
            if (Frame==1)
            {
                for (int I=0;I<335;++I) Advance(1./60,FVector::ForwardVector,false,false);
                if (Tree<0 || !Climbing()) { ++Failures; UE_LOG(LogTemp,Error,TEXT("PRIMAL FAIL climbing pose")); }
            }
            else
            {
                Pos.Z+=600;
                Mode=EPrimalMotion::Fall;
                for (int I=0;I<60 && Landing==0;++I) Advance(1./60,FVector::ZeroVector,false,false);
                if (Landing<=.5) { ++Failures; UE_LOG(LogTemp,Error,TEXT("PRIMAL FAIL landing pose")); }
            }
            Camera(1./60);
            const FVector Offset=Frame==1 ? FVector(-295,-198,122) : FVector(-189,259,121);
            const FVector At=Pos+GetActorQuat().RotateVector(Offset);
            View->SetWorldLocationAndRotation(At,(Pos+FVector(0,0,67)-At).Rotation());
            View->FieldOfView=57;
        }
        if (Frame==29 || Frame==60)
            Picture(Frame==29?TEXT("HipClimb.png"):TEXT("HipLanding.png"),false,false);
        if (Frame==63) FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
        return;
    }
    // Optional fixed-step tracking shot across a clear patch of the valley.
    // Capture full cycles, including the change of gait and braking.
    // Ground movement in one take, at 30 frames a second: stand, stroll, walk,
    // canter, stop, turn back, gallop, jump, stop, then sit down to rest.
    // -OnGround=0, 1 or 2 picks the animal; -FrontView films along the path,
    // -PlayView keeps the camera of the game.
    int OnGroundReel=0;
    if (FParse::Value(FCommandLine::Get(),TEXT("OnGround="),OnGroundReel))
    {
        constexpr int Length=1290;
        const int F=Frame-25;
        if (Frame==1)
        {
            if (!SelectChimp(OnGroundReel)) { FPlatformMisc::RequestExitWithStatus(false,1); return; }
            ResetPlayer();
            Pos=FVector(8700,6750,0);
            Pos.Z=Valley->HeightAt(Pos);
            for (int J=0;J<60;++J) Advance(1./60,FVector::ZeroVector,false,false);
            RestInReview=true;
        }
        const bool Out=F>=45 && F<375, Back=F>=435 && F<585;
        // Always stand up for a look round before sitting, for the camera.
        if (F>640) Curious=true;
        const FVector Stick=Out?FVector::ForwardVector*(F<165?.4:F<255?1.:.2):Back?-FVector::ForwardVector:FVector::ZeroVector;
        if (F>=0) Advance(1./60,Stick,(Out && F>=255) || (Back && F>=450),F==525);
        Camera(1./60);
        const bool FrontView=FParse::Param(FCommandLine::Get(),TEXT("FrontView"));
        const bool PlayView=FParse::Param(FCommandLine::Get(),TEXT("PlayView"));
        // Close enough to stay inside the line of trunks beside the path.
        FVector At=Pos+(FrontView?FVector(330,60,70):FVector(20,235,60))*(1.+.3*Upright)*BodyScale;
        FVector Target=Pos+FVector(0,0,50+38*Upright)*BodyScale;
        if (Airborne())
        {
            // Hold the height so that the jump reads against the ground.
            const double Height=Pos.Z-Valley->HeightAt(Pos);
            At.Z-=Height;
            Target.Z-=Height*.2;
        }
        At.Z=FMath::Max(At.Z,Valley->HeightAt(At)+25.);
        if (!PlayView)
        {
            View->SetWorldLocationAndRotation(At,(Target-At).Rotation());
            View->FieldOfView=FrontView?55:72;
        }
        if (F>=0 && F<Length && F%2==0)
            Picture(FString::Printf(TEXT("OnGround%d%s_%04d.png"),OnGroundReel,PlayView?TEXT("Play"):FrontView?TEXT("Front"):TEXT("Side"),F/2),false,false);
        if (F==Length+1)
        {
            UE_LOG(LogTemp,Display,TEXT("PRIMAL REVIEW failures=%d"),Failures);
            FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
        }
        return;
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("GaitReel")))
    {
        if (Frame==1)
        {
            ResetPlayer();
            Pos=FVector(8700,6750,0);
            Pos.Z=Valley->HeightAt(Pos);
            for (int I=0;I<60;++I) Advance(1./60,FVector::ZeroVector,false,false);
        }
        int F=Frame-25;
        Advance(1./60,(F>=12 && F<264)?FVector::ForwardVector:FVector::ZeroVector,F>=162,false);
        Camera(1./60);
        bool Rear=FParse::Param(FCommandLine::Get(),TEXT("RearGait"));
        FVector At=Pos+(Rear?FVector(-319,162,142):FVector(38,353,100))*BodyScale;
        View->SetWorldLocationAndRotation(At,(Pos+FVector(4,0,68)*BodyScale-At).Rotation());
        View->FieldOfView=51;
        if (FParse::Param(FCommandLine::Get(),TEXT("CloseGait")))
        {
            // Stay inside the line of trunks that crosses the side camera.
            const double S=FMath::SmoothStep(126.,189.,double(F));
            At=Pos+FVector(76-138*S,224+18*S,83+9*S)*BodyScale;
            View->SetWorldLocationAndRotation(At,(Pos+FVector(4+9*S,0,66)*BodyScale-At).Rotation());
            View->FieldOfView=68;
        }
        const bool Portrait=FParse::Param(FCommandLine::Get(),TEXT("CoatReel"));
        if (Portrait)
        {
            const double T=FMath::SmoothStep(0.,155.,double(F));
            const FVector Near=FVector(169,84,116);
            const FVector Far=FVector(84,324,92);
            At=Pos+FMath::Lerp(Near,Far,T)*BodyScale;
            FVector Face=Pose[Id.FindChecked(TEXT("head"))].GetLocation()+FVector(9,0,-4);
            FVector Aim=Pos+FMath::Lerp(Face,FVector(4,0,68),T)*BodyScale;
            View->SetWorldLocationAndRotation(At,(Aim-At).Rotation());
            View->FieldOfView=45+6*T;
        }
        // Camera() focused for the play view, not for this one.
        FollowFocus();
        const bool Sample=F==50 || F==55 || F==80 || F==100 || F==190 || F==193 || F==223 || F==225;
        if (F>=0 && F<324 && (Sample || !FParse::Param(FCommandLine::Get(),TEXT("SampleGait"))))
            Picture(FString::Printf(TEXT("%s%04d.png"),Portrait?TEXT("Coat"):Rear?TEXT("Rear"):TEXT("Gait"),F),false,false);
        if (F==325) FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
        return;
    }
    if (Frame==1)
    {
        RunChecks();
        // Allow terrain tilt and the standing pose to settle as in live play.
        for (int I=0;I<60;I++) Advance(1./60,FVector::ZeroVector,false,false);
    }
    if (Frame==2 || Frame==16)
    {
        FVector At=Pos+(Frame==2?FVector(0,315,82):FVector(310,0,84));
        View->SetWorldLocationAndRotation(At,(Pos+FVector(0,0,68)-At).Rotation());
        View->FieldOfView=53;
    }
    if (Frame==15) Picture(TEXT("PrimalSide.png"),false,false);
    if (Frame==29) Picture(TEXT("PrimalFront.png"),false,false);
    if (Frame==30) { View->FieldOfView=78; Camera(1); }
    if (Frame==60)
    {
        FVector At=Pos+FVector(260,175,142);
        View->SetWorldLocationAndRotation(At,(Pos+FVector(0,0,64)-At).Rotation());
        View->FieldOfView=53;
    }
    if (Frame==92)
    {
        FVector At=Pos+FVector(158,46,142);
        View->SetWorldLocationAndRotation(At,(Pos+FVector(55,0,Western()?106:119)-At).Rotation());
        View->FieldOfView=42;
    }
    if (Frame==99) Picture(TEXT("PrimalFace.png"),false,false);
    if (Frame==100) ResetPlayer();
    if (Frame>100 && Frame<=315) { Advance(1./60,FVector::ForwardVector,Frame>188,false); Camera(1./60); }
    if (Frame>=146 && Frame<=180)
    {
        FVector At=Pos+FVector(57,300,118);
        View->SetWorldLocationAndRotation(At,(Pos+FVector(0,0,67)-At).Rotation());
        View->FieldOfView=55;
    }
    if (Frame==171 || Frame==176 || Frame==180)
        Picture(FString::Printf(TEXT("Stride%d.png"),Frame),false,false);
    if (Frame==345) { Fly=true; Time=24; Camera(1./60); }
    if (Frame==385) { ResetPlayer(); ToggleMenu(); UI.PageAge=1; }
    if (Frame==391) Picture(TEXT("PrimalMenu.png"),true,false);
    if (Frame==42 || Frame==91 || Frame==144 || Frame==330 || Frame==380)
        Picture(FString::Printf(TEXT("Primal%d.png"),Frame),false,false);
    if (Frame==400)
    {
        UE_LOG(LogTemp,Display,TEXT("PRIMAL REVIEW failures=%d"),Failures);
        FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
    }
}
