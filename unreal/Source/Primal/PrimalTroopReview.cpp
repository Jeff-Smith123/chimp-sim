#include "PrimalTroop.h"
#include "PrimalPawn.h"
#include "PrimalForest.h"
#include "Camera/CameraComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#if WITH_EDITOR
#include "Rendering/SkeletalMeshModel.h"
#include "Rendering/SkeletalMeshLODModel.h"
#endif

using namespace PrimalSocial;

void FPrimalTroop::InspectSkin(int I)
{
#if WITH_EDITOR
    // Independent of the IK goal. Skin the vertices on the active hand and
    // on the receiver, using the exported body section (excluding hair cards).
    struct FPoint { FVector Position,Normal; };
    TArray<FPoint> Surface,Hand;
    const auto& M=Members[I];
    const FVector Centre=TouchPoint(I);
    for (int Slot:{I,M.Peer})
    {
        const auto& A=P(Slot);
        const auto* Mesh=CastChecked<USkeletalMesh>(A.Body->GetSkinnedAsset());
        const auto& Ref=Mesh->GetRefSkeleton();
        const int Wrist=A.Id.FindChecked(P(I).Social.Hand?TEXT("handR"):TEXT("handL"));
        const auto& LOD=Mesh->GetImportedModel()->LODModels[0];
        const auto Actor=A.GetActorTransform();
        for (const auto& Section:LOD.Sections)
        {
            if (Section.MaterialIndex!=0) continue;
            for (const auto& V:Section.SoftVertices)
            {
                if (Slot==I)
                {
                    int Parent=Section.BoneMap[V.InfluenceBones[0]];
                    while (Parent!=INDEX_NONE && Parent!=Wrist) Parent=Ref.GetParentIndex(Parent);
                    if (Parent!=Wrist) continue;
                }
                FVector Pt=FVector::ZeroVector, N=FVector::ZeroVector;
                int Weight=0;
                for (int K=0;K<MAX_TOTAL_INFLUENCES && V.InfluenceWeights[K];++K)
                {
                    const int Bone=Section.BoneMap[V.InfluenceBones[K]];
                    const auto& Pose=A.Pose[Bone];
                    const int W=V.InfluenceWeights[K];
                    Pt+=W*Pose.TransformPosition(FVector(V.Position)-A.Bind[Bone]);
                    N+=W*Pose.TransformVector(FVector(V.TangentZ.X,V.TangentZ.Y,V.TangentZ.Z));
                    Weight+=W;
                }
                if (!Weight) continue;
                Pt=Actor.TransformPosition(Pt/Weight);
                if (Slot!=I && FVector::DistSquared(Pt,Centre)>FMath::Square(45.)) continue;
                (Slot==I?Hand:Surface).Add({Pt,Actor.TransformVectorNoScale(N.GetSafeNormal())});
            }
        }
    }
    if (Hand.IsEmpty() || Surface.IsEmpty()) { ++Stats.Misses; return; }
    TArray<double> Gaps;
    for (const auto& H:Hand)
    {
        double Best=DBL_MAX, Gap=0.;
        for (const auto& S:Surface)
        {
            const FVector Delta=H.Position-S.Position;
            if (Delta.SizeSquared()>=Best) continue;
            Best=Delta.SizeSquared();
            Gap=(Delta|S.Normal)<0.?-Delta.Size():Delta.Size();
        }
        Gaps.Add(Gap);
    }
    Gaps.Sort();
    ++Stats.SkinSamples;
    Stats.SkinLow=FMath::Min(Stats.SkinLow,Gaps[Gaps.Num()/20]);
    Stats.SkinHigh=FMath::Max(Stats.SkinHigh,Gaps[Gaps.Num()/20]);
    UE_LOG(LogTemp,Display,TEXT("TROOP skin %d->%d hand=%d body=%d p05=%.2f min=%.2f p50=%.2f side=%.0f"),
        I,M.Peer,Gaps.Num(),Surface.Num(),Gaps[Gaps.Num()/20],Gaps[0],Gaps[Gaps.Num()/2],M.Side);
#endif
}

void FPrimalTroop::TestInput()
{
    ++Frame;
    auto* PC=CastChecked<APlayerController>(Host.GetController());
    auto Hit=[&](FKey Key,int AtFrame,int Length=3)
    {
        if (Frame==AtFrame || Frame==AtFrame+Length)
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,Frame==AtFrame?IE_Pressed:IE_Released,
                Frame==AtFrame?1.f:0.f,-1));
    };
    Hit(EKeys::B,12);
    if (Frame==28)
    {
        StartZoom=Host.Zoom;
        Check(Panel && Focus>0,TEXT("B shows nearby troop"));
    }
    Hit(EKeys::C,36);
    if (Frame==58) Check(NextCall>Seconds && Members[1].State==EAct::Answer,TEXT("C summons a friendly adult"));
    Hit(EKeys::F6,64);
    if (Frame==75) PausedAt=Seconds;
    if (Frame==110) Check(Host.Photo && Seconds==PausedAt,TEXT("photo mode holds the whole troop"));
    Hit(EKeys::F6,119);
    Hit(EKeys::P,136);
    if (Frame==145) PausedAt=Seconds;
    if (Frame==166) Check(Host.Menu && Seconds==PausedAt,TEXT("menu freezes the social clock"));
    Hit(EKeys::P,173);
    Hit(EKeys::G,196);
    if (Frame==219) Check(Members[0].State==EAct::Meet || Members[0].State==EAct::Groom,TEXT("G requests grooming after resume"));
    Hit(EKeys::Gamepad_RightThumbstick,238);
    if (Frame==259) Check(!Panel && Host.Gamepad.Active,TEXT("right stick hides notes"));
    Hit(EKeys::Gamepad_LeftShoulder,725,50);
    Hit(EKeys::Gamepad_DPad_Down,731);
    if (Frame==741)
    {
        UE_LOG(LogTemp,Display,TEXT("TROOP handoff fruit=%d zoom=%.1f -> %.1f focus=%d distance=%.1f toast=%s"),
            Fruit,StartZoom,Host.Zoom,Focus,Focus>=0?Gap(0,Focus):0.,*Toast);
        Check(Fruit==1 && Host.Zoom==StartZoom,TEXT("LB + down shares without zooming"));
    }
    if (Frame==724) Check(Host.UI.TroopAlpha<.01,TEXT("nothing shows before LB"));
    if (Frame==732 || Frame==745)
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("TroopPad%d.png"),Frame),true,false);
    if (Frame==745) Check(Host.UI.TroopAlpha>.9,TEXT("holding LB shows its actions"));
    if (Frame==795) Check(Host.UI.TroopAlpha<.1,TEXT("they go when LB is let go"));
    Hit(EKeys::Gamepad_DPad_Left,749);
    if (Frame==765) Check(!Host.Fly && Members[0].State==EAct::Challenge,TEXT("LB + left displays without entering flythrough"));
    if (Frame==800)
    {
        UE_LOG(LogTemp,Display,TEXT("TROOP INPUT failures=%d"),Failures);
        FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
    }
}

bool FPrimalTroop::ReviewTick(float& Dt)
{
    if (Keys) { Dt=1.f/60.f; TestInput(); return false; }
    if (!(Testing || Study || Timed)) return false;
    if (Testing)
    {
        if (Frame++==0) { if (TreeTest) ReviewTrees(); else Review(); }
        return true;
    }
    if (Canopy!=INDEX_NONE) FilmTrees(Canopy); else StudyFrame();
    return true;
}

void FPrimalTroop::Check(bool Ok,const TCHAR* Label)
{
    if (!Ok) ++Failures;
    UE_LOG(LogTemp,Display,TEXT("TROOP %s %s"),Ok?TEXT("PASS"):TEXT("FAIL"),Label);
}

double FPrimalTroop::Overlap(int I,int J) const
{
    // Hips, chest and head as balls. Thighs and arms may touch.
    static const TCHAR* Names[]={TEXT("hips"),TEXT("thorax"),TEXT("head")};
    constexpr double Size[]={15.,19.,10.};
    double Deep=0;
    FVector Balls[2][3];
    for (int K=0;K<2;++K)
    {
        const auto& A=P(K?J:I);
        for (int B=0;B<3;++B) Balls[K][B]=A.GetActorTransform().TransformPosition(A.Pose[A.Id.FindChecked(Names[B])].GetTranslation());
    }
    for (int B=0;B<3;++B) for (int C=0;C<3;++C)
        Deep=FMath::Max(Deep,Size[B]*P(I).BodyScale+Size[C]*P(J).BodyScale-FVector::Dist(Balls[0][B],Balls[1][C]));
    return Deep;
}

void FPrimalTroop::Sample()
{
    bool TooClose=false;
    for (int I=0;I<Count;++I)
    {
        auto& A=P(I);
        const auto& M=Members[I];
        if (I)
        {
            const double Travel=FVector::Dist(A.Pos,Stats.Last[I]);
            Stats.Travel[I]+=Travel;
            Stats.Last[I]=A.Pos;
            Stats.PeakStep=FMath::Max(Stats.PeakStep,Travel);
            if (Stats.MaxAway<=1900. && Gap(I,0)>1900.) UE_LOG(LogTemp,Display,TEXT("TROOP far away at %.0f s: %s state=%d errand=%d mode=%d way=%d, %.1f m up, player %.1f m up, home %.1f m from the player"),Seconds,CastList[I].Name,int(M.State),int(M.Errand),int(A.Mode),M.Way.Num(),.01*(A.Pos.Z-Forest.HeightAt(A.Pos)),.01*(At(0).Z-Forest.HeightAt(At(0))),.01*FVector::Dist2D(Home,At(0)));
            Stats.MaxAway=FMath::Max(Stats.MaxAway,Gap(I,0));
            if (A.Climbing()) Stats.PeakHeight[I]=FMath::Max(Stats.PeakHeight[I],A.Pos.Z-Forest.HeightAt(A.Pos));
            if (A.Mode==EPrimalMotion::Swim) ++Stats.WetFrames;
            ++Stats.Activities[int(M.State)];
            Stats.Lying+=A.Social.Lie>.95;
            int Number;
            if (M.State==EAct::Eat && Bite(I,Number)>=0.) Stats.Bites=FMath::Max(Stats.Bites,Number+1);
        }
        for (int J=0;J<I;++J)
        {
            const double Ratio=Gap(I,J)/(A.BodyScale+P(J).BodyScale);
            Stats.MinRatio=FMath::Min(Stats.MinRatio,Ratio);
            if (const double Deep=Ratio<60.?Overlap(I,J):0.;Deep>6.)
            {
                const bool Limb=A.LimbUnderfoot!=INDEX_NONE && P(J).LimbUnderfoot!=INDEX_NONE;
                if (Stats.DeepFrames[!Limb]++%20==0) UE_LOG(LogTemp,Display,TEXT("TROOP overlap %.0f cm at %.1f s on %s: %s state=%d mode=%d speed=%.0f aside %.0f passing %d with %s state=%d mode=%d speed=%.0f aside %.0f passing %d, %.0f apart, %.0f higher, trees %d and %d, way %d, stuck %.1f, stout %.0f"),Deep,Seconds,Limb?TEXT("a limb"):TEXT("bark or soil"),
                    CastList[I].Name,int(M.State),int(A.Mode),A.Speed.Size2D(),A.LimbAside,M.Passing,CastList[J].Name,int(Members[J].State),int(P(J).Mode),P(J).Speed.Size2D(),P(J).LimbAside,Members[J].Passing,Gap(I,J),A.Pos.Z-P(J).Pos.Z,A.Tree,P(J).Tree,M.Way.Num()?int(M.Way[0].Kind):-1,M.Stuck,Limb?Forest.OnLimb(A.LimbUnderfoot,A.Pos).Radius:0.);
                Stats.Deepest=FMath::Max(Stats.Deepest,Deep);
            }
            if (Ratio<29.)
            {
                TooClose=true;
                // Who stands on whom, and what both are doing.
                if (Stats.CloseFrames<60 || Stats.CloseFrames%120==0)
                    UE_LOG(LogTemp,Display,TEXT("TROOP crowded n=%d %s state=%d peer=%d age=%.2f speed=%.0f mode=%d with %s state=%d peer=%d age=%.2f speed=%.0f mode=%d ratio=%.2f, limbs %d and %d, aside %.0f and %.0f, %.0f higher"),
                        Stats.CloseFrames,CastList[I].Name,int(Members[I].State),Members[I].Peer,Members[I].Age,A.Speed.Size2D(),int(A.Mode),
                        CastList[J].Name,int(Members[J].State),Members[J].Peer,Members[J].Age,P(J).Speed.Size2D(),int(P(J).Mode),Ratio,A.LimbUnderfoot,P(J).LimbUnderfoot,A.LimbAside,P(J).LimbAside,A.Pos.Z-P(J).Pos.Z);
            }
        }
        if (A.Pos.ContainsNaN() || A.Body->BoneSpaceTransforms.Num()!=A.Pose.Num()) ++Stats.Invalid;
        for (const FTransform& Bone:A.Pose)
            if (Bone.ContainsNaN() || !Bone.IsRotationNormalized()) ++Stats.Invalid;
        if (M.State==EAct::Groom && A.Social.Reach>.95 && A.Social.Hand>=0)
        {
            const int SampleFrame=FMath::RoundToInt(M.Age*60.);
            if (SampleFrame==130 || SampleFrame==150 || SampleFrame==213) InspectSkin(I);
            const int K=A.Social.Hand;
            const int Upper=A.Id.FindChecked(K?TEXT("upperR"):TEXT("upperL"));
            const int Fore=A.Id.FindChecked(K?TEXT("foreR"):TEXT("foreL"));
            const int Wrist=A.Id.FindChecked(K?TEXT("handR"):TEXT("handL"));
            const int Pad=A.Id.FindChecked(K?TEXT("knuckleR"):TEXT("knuckleL"));
            const FVector World=A.GetActorTransform().TransformPosition(A.Pose[Pad].GetTranslation());
            const double Error=FVector::Dist(World,TouchPoint(I));
            Stats.ReachSum+=Error;
            Stats.ReachWorst=FMath::Max(Stats.ReachWorst,Error);
            ++Stats.Contacts;
            Stats.Touching+=Error<6.;
            if (Error>=6. && int(Members[I].Age*60.)%40==0) UE_LOG(LogTemp,Display,TEXT("TROOP short of the coat: %.1f cm (%.1f %.1f %.1f), %s grooms %s, limb %d and %d, %.0f apart, %.0f higher, face %.0f and %.0f, along %.0f, slope %.2f, sit %.2f %.2f"),Error,(World-TouchPoint(I)).X,(World-TouchPoint(I)).Y,(World-TouchPoint(I)).Z,CastList[I].Name,CastList[Members[I].Peer].Name,
                A.LimbUnderfoot,P(Members[I].Peer).LimbUnderfoot,FVector::Dist2D(At(I),At(Members[I].Peer)),At(I).Z-At(Members[I].Peer).Z,A.Heading,P(Members[I].Peer).Heading,A.LimbUnderfoot>=0?Forest.OnLimb(A.LimbUnderfoot,A.Pos).Along.Rotation().Yaw:0.,A.LimbUnderfoot>=0?Forest.OnLimb(A.LimbUnderfoot,A.Pos).Along.Z:0.,A.Sit,P(Members[I].Peer).Sit);
            auto Stretch=[&](int B,int C)
            {
                return FMath::Abs((A.Pose[B].GetLocation()-A.Pose[C].GetLocation()).Size()-(A.Bind[B]-A.Bind[C]).Size());
            };
            Stats.PeakStretch=FMath::Max3(Stats.PeakStretch,Stretch(Upper,Fore),Stretch(Fore,Wrist));
        }
    }
    if (TooClose) ++Stats.CloseFrames;
}

void FPrimalTroop::Review()
{
    constexpr double Dt=PrimalSocial::TickSeconds;
    auto Advance=[&](int Frames,FVector Stick=FVector::ZeroVector)
    {
        for (int K=0;K<Frames;++K)
        {
            Host.Advance(Dt,Stick,false,false);
            Step();
            Sample();
        }
    };
    auto Wait=[&](int I,EAct State,int Frames)
    {
        while (Frames-->0 && Members[I].State!=State) Advance(1);
        return Members[I].State==State;
    };
    auto ActorsOk=[&]()
    {
        for (int I=0;I<Count;++I)
        {
            auto& A=P(I);
            if ((I && (A.ChimpIndex!=CastList[I].Mesh || A.GetController() || A.IsActorTickEnabled())) ||
                A.Body->GetSkinnedAsset()->GetRefSkeleton().GetNum()!=A.Pose.Num()) return false;
        }
        return Forest.Chimp==Host.Body->GetSkinnedAsset();
    };
    Check(ActorsOk(),TEXT("three independent meshes and one player"));
    const auto& Sela=Members[1].Memory[0];
    const double StartBond=Sela.Trust;
    Check(Request(ERequest::Call,0) && Members[1].State==EAct::Answer && Members[3].State!=EAct::Answer,
        TEXT("same call, different temperaments"));
    Advance(110);
    Check(Request(ERequest::Groom,1),TEXT("offer grooming"));
    Check(Wait(0,EAct::Groom,670),TEXT("pair reaches a common pose"));
    Advance(375);
    Check(Sela.Trust>StartBond && Sela.Last==EEvent::Groom,TEXT("completed grooming changes trust"));
    UE_LOG(LogTemp,Display,TEXT("TROOP player groom samples=%d within6=%d mean=%.3f max=%.3f"),
        Stats.Contacts,Stats.Touching,Stats.ReachSum/FMath::Max(Stats.Contacts,1),Stats.ReachWorst);
    Check(Stats.Contacts>100 && Stats.Touching>.90*Stats.Contacts,TEXT("solved player knuckles reach the moving shoulder target"));
    const double Close=Gap(0,1);
    const int OldFruit=Fruit;
    Check(Request(ERequest::Share,1) && Fruit==OldFruit-1 && Sela.Last==EEvent::Fruit,TEXT("one fig consumed and remembered"));
    Advance(300);
    if (!Members[1].Available()) Set(1,EAct::Watch,2.,0);
    Check(Request(ERequest::Groom,1),TEXT("second invitation"));
    Advance(30,FVector(-1,0,0));
    Check(Sela.Last==EEvent::Left && Members[0].State!=EAct::Groom,TEXT("walking away cancels and is remembered"));
    Advance(60);
    // Start the threat scenario at the same riverbank mark for every run.
    Host.ResetPlayer();
    Place();
    const double PipTrust=Members[2].Memory[0].Trust;
    Check(Request(ERequest::Display,2) && Members[2].State==EAct::Yield && Members[1].State==EAct::Guard
        && Members[2].Memory[1].Last==EEvent::Defend,TEXT("a friend intervenes in a threat"));
    Advance(340);
    Set(2,EAct::Watch,2.,0);
    Request(ERequest::Call,0);
    Check(Members[2].State!=EAct::Answer && Members[2].Memory[0].Trust<PipTrust,
        TEXT("same call after a threat is refused"));
    UE_LOG(LogTemp,Display,TEXT("TROOP directed bonds Sela %.2f -> %.2f Pip %.2f -> %.2f, groom centres %.1f cm"),
        StartBond,Sela.Trust,PipTrust,Members[2].Memory[0].Trust,Close);

    // Never read or write the player's save during a test.
    SavePath=FPaths::ProjectSavedDir()/TEXT("Troop/ReviewOnly.txt");
    SaveEnabled=true;
    Dirty=true;
    SaveMemory();
    const double Before=Members[2].Memory[0].Trust;
    Members[2].Memory[0]={};
    ReadMemory();
    Check(!Dirty && FMath::Abs(Members[2].Memory[0].Trust-Before)<.0001 &&
        Members[2].Memory[0].Times[int(EEvent::Threat)]==1,TEXT("directed memories survive save and reload"));
    SaveEnabled=false;
    // Present the same quiet player to a friend and then a wary chimp.
    // Only change their opinion. Both are hungry for company.
    Host.ResetPlayer();
    Place();
    Advance(15);
    Host.Still=10.;
    Members[1].Company=.95;
    Members[1].Limit=NextVisit=0.;
    const FBond Positive=Members[1].Memory[0];
    Members[1].Memory[0]=Members[2].Memory[0];
    Choose(1);
    Check(Members[0].State!=EAct::Meet,TEXT("a wary chimp does not approach to groom"));
    Set(1,EAct::Watch,0.,0);
    Members[1].Cooldown=0;
    Members[1].Memory[0]=Positive;
    Choose(1);
    Check(Wait(0,EAct::Receive,670),TEXT("trust unlocks spontaneous return grooming"));
    Advance(352);
    Check(Members[1].Memory[0].Last==EEvent::Reciprocate,TEXT("the favour is returned after actual contact"));
    for (int Choice:{2,1,0})
    {
        Host.SelectChimp(Choice);
        Host.ResetPlayer();
        Place();
        Advance(10);
        Check(ActorsOk(),TEXT("player mesh switch leaves troop intact"));
    }

    // Start a fresh encounter for the hands-off test. No test commands or
    // player movement during the next ten minutes.
    FPrimalTroop Fresh(Host);
    for (int I=0;I<Count;++I)
    {
        auto Pawn=Members[I].Pawn;
        Members[I]=Fresh.Members[I];
        Members[I].Pawn=Pawn;
    }
    Fruit=FoodCapacity;
    Random.Reset();
    Seconds=NextChoice=0;
    Stats=FMeasures();
    Place();
    Advance(36000);
    int Groomed=0, Played=0, Intervened=0;
    for (int I=1;I<Count;++I)
    {
        const auto& M=Members[I];
        for (const auto& B:M.Memory)
        {
            Groomed+=B.Times[int(EEvent::Groom)];
            Played+=B.Times[int(EEvent::Play)];
            Intervened+=B.Times[int(EEvent::Defend)];
        }
        UE_LOG(LogTemp,Display,TEXT("TROOP %s metres=%.1f climbCm=%.1f rest=%d eat=%d climb=%d groom=%d meet=%d play=%d display=%d guard=%d"),
            CastList[I].Name,Stats.Travel[I]*.01,Stats.PeakHeight[I],M.Visits[int(EAct::Rest)],M.Visits[int(EAct::Eat)],
            M.Visits[int(EAct::Climb)],M.Visits[int(EAct::Groom)],M.Visits[int(EAct::Meet)],
            M.Visits[int(EAct::RunAway)],M.Visits[int(EAct::Challenge)],M.Visits[int(EAct::Guard)]);
        Check(Stats.Travel[I]>5000 && M.Visits[int(EAct::Eat)]>1 && M.Visits[int(EAct::Rest)]>1,TEXT("travels, rests and feeds independently"));
    }
    UE_LOG(LogTemp,Display,TEXT("TROOP minutes=10 grooming=%d play=%d interventions=%d minRatio=%.2f crowded=%d peakStep=%.2f swim=%d maxAway=%.1f invalid=%d"),
        Groomed/2,Played/2,Intervened,Stats.MinRatio,Stats.CloseFrames,Stats.PeakStep,Stats.WetFrames,Stats.MaxAway,Stats.Invalid);
    UE_LOG(LogTemp,Display,TEXT("TROOP grooming samples=%d within6=%d mean=%.3f worst=%.3f stretch=%.6f"),
        Stats.Contacts,Stats.Touching,Stats.ReachSum/FMath::Max(1,Stats.Contacts),Stats.ReachWorst,Stats.PeakStretch);
    UE_LOG(LogTemp,Display,TEXT("TROOP minutes lying down %.1f, most bites in a meal %d"),Stats.Lying/3600.,Stats.Bites);
    Check(Stats.Lying>600 && Stats.Bites>2,TEXT("they lie down to rest and take several bites"));
    Check(Groomed>=4 && Played>=2,TEXT("autonomous mutual grooming and play"));
    Check(Stats.Contacts>200 && Stats.Touching>.90*Stats.Contacts && Stats.PeakStretch<.01,TEXT("solved NPC knuckles reach without stretching"));
    Check(Stats.PeakHeight[1]>100. || Stats.PeakHeight[2]>100. || Stats.PeakHeight[3]>100.,TEXT("at least one real trunk ascent"));
    Check(!Stats.WetFrames && !Stats.Invalid && Stats.MaxAway<2000.,TEXT("dry, finite and within the riverbank group"));
    Check(Stats.CloseFrames<36,TEXT("less than one frame in a thousand with crowded centres"));
#if WITH_EDITOR
    UE_LOG(LogTemp,Display,TEXT("TROOP hand skin samples=%d p05 range=%.2f to %.2f cm"),Stats.SkinSamples,Stats.SkinLow,Stats.SkinHigh);
    Check(Stats.SkinSamples>0 && !Stats.Misses && Stats.SkinLow> -2.5 && Stats.SkinHigh<5.,
        TEXT("skinned fingers stay near the coat"));
#endif
    // Use the actual player's movement with the trunk-grab cooldown held so
    // the route stays on the bank. Check reunion after 20 metres of travel.
    Host.ResetPlayer();
    Place();
    const FVector From=At(0);
    const FVector Goal=From+FVector(2370,-280,0);
    for (int K=0;K<950;++K)
    {
        Host.Cooldown=.15;
        Advance(1,Steering(0,Goal,1.,false));
    }
    const double Travel=FVector::Dist2D(At(0),From);
    Advance(1200);
    UE_LOG(LogTemp,Display,TEXT("TROOP travel=%.1f m reunion=%.1f/%.1f/%.1f m"),
        Travel*.01,Gap(0,1)*.01,Gap(0,2)*.01,Gap(0,3)*.01);
    Check(Travel>1800. && FMath::Max3(Gap(0,1),Gap(0,2),Gap(0,3))<1600.,TEXT("troop follows the walking player"));
    UE_LOG(LogTemp,Display,TEXT("TROOP bodies inside each other: %d frames on limbs, %d elsewhere, %.0f cm at most"),Stats.DeepFrames[0],Stats.DeepFrames[1],Stats.Deepest);
    UE_LOG(LogTemp,Display,TEXT("TROOP REVIEW failures=%d"),Failures);
    FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
}

void FPrimalTroop::StudyFrame()
{
    constexpr double Dt=PrimalSocial::TickSeconds;
    ++Frame;
    Host.Menu=false;
    Host.UI.Black=0;
    Host.Advance(Dt,FVector::ZeroVector,false,false);
    if (!Solo)
    {
        for (int I=1;I<Count;++I) { P(I).SetActorHiddenInGame(false); P(I).KeepMuscles(); }
        if (!Timed)
        {
            if (Frame==135) Request(ERequest::Call,0);
            if (Frame==245) Request(ERequest::Groom,1);
            if (Frame==730) Request(ERequest::Share,1);
            if (Frame==1020) Request(ERequest::Display,1);
            Panel=Frame>=100 && Frame<210;
            Focus=Target();
        }
        Step();
    }
    Host.Camera(Dt);
    if (!Timed)
    {
        if (Frame>=340 && Frame<980)
        {
            const FVector Aim=(At(0)+At(1))*.5+FVector(0,0,63.);
            const double Angle=(Frame-340)*.00075;
            FVector From=Aim+FVector(66.,281.,48.).RotateAngleAxis(FMath::RadiansToDegrees(Angle),FVector::UpVector);
            if (Frame>=540 && Frame<720) From=Aim+FVector(145.,-187.,138.);
            if (Frame>=720) From=Aim+FVector(227.,189.,54.);
            Host.View->SetWorldLocationAndRotation(From,(Aim-From).Rotation());
            Host.View->FieldOfView=48.f;
            auto& PP=Host.View->PostProcessSettings;
            PP.DepthOfFieldFocalDistance=(Aim-From).Size();
            PP.DepthOfFieldFstop=6.3f;
        }
        if (Reel)
        {
            if (Frame>=60 && Frame<1130 && Frame%2==0)
                FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("TroopReel%04d.png"),(Frame-60)/2),false,false);
        }
        else for (int N:{90,125,195,305,397,471,586,662,813,868,909,1100})
        {
            if (Frame==N) FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Troop%04d.png"),N),N==125 || N==195,false);
        }
    }
    if (Frame==(Timed?740:1140))
    {
        UE_LOG(LogTemp,Display,TEXT("TROOP study complete frames=%d"),Frame);
        FPlatformMisc::RequestExitWithStatus(false,0);
    }
}
