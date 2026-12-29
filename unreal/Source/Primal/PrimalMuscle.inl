// Muscles that tighten with the work of each limb, shoulder blades that slide
// under the skin, and soft tissue with weight. Reads the finished pose at the
// end of Animate() and never moves a bone. Included by PrimalPose.cpp.
#include "PrimalMuscleShapes.h"

void APrimalPawn::ResetMuscles()
{
    using namespace PrimalMuscle;
    for (auto& M:Muscles) M=FMuscle();
    for (float& V:MuscleMap) V=0.f;
    MuscleBreath=0;
    if (!Western()) return;
    for (int M=0;M<Count;++M)
    {
        const auto At=Seat(M,Bind,[this](const FString& Name){ const int* Found=Id.Find(FName(*Name)); return Found?*Found:int(INDEX_NONE); });
        auto& State=Muscles[M];
        State.Bone=At.Bone;
        State.Centre=At.Centre;
        State.Axis=At.Axis;
        State.Out=At.Out;
    }
}

// How hard each muscle works, from the loads and joint angles of the limbs.
void APrimalPawn::MuscleWork(double (&Work)[PrimalMuscle::Count],double (&Slip)[2]) const
{
    using namespace PrimalMuscle;
    auto Joint=[this](int I,const TCHAR* Base){ return Id.FindChecked(FName(*(FString(Base)+(I%2?TEXT("R"):TEXT("L"))))); };
    auto Angle=[](FVector A,FVector B){ return FMath::Acos(FMath::Clamp(A.GetSafeNormal()|B.GetSafeNormal(),-1.,1.)); };
    const double Pace=FMath::Clamp(Speed.Size2D()/520.,0.,1.);
    const double Ground=(1.-ClimbBlend)*(1.-AirBlend)*(1.-SwimBlend);
    const double Launch=AirBlend*FMath::SmoothStep(-60.,220.,Lift);
    const double Land=FMath::Clamp(.09*Dip,0.,1.);
    const int Chest=Id.FindChecked(TEXT("thorax"));
    for (int S=0;S<2;++S)
    {
        double* W=Work+S*PerSide;
        const int Hand=S,Foot=S+2;
        const int Upper=Joint(S,TEXT("upper")),Fore=Joint(S,TEXT("fore")),Wrist=Joint(S,TEXT("hand"));
        const int Thigh=Joint(S,TEXT("thigh")),Shank=Joint(S,TEXT("shank")),Ankle=Joint(S,TEXT("foot"));
        const FVector Arm=Pose[Fore].GetLocation()-Pose[Upper].GetLocation();
        const FVector Leg=Pose[Shank].GetLocation()-Pose[Thigh].GetLocation();
        const double Elbow=Angle(Arm,Pose[Wrist].GetLocation()-Pose[Fore].GetLocation());
        const double Knee=Angle(Leg,Pose[Ankle].GetLocation()-Pose[Shank].GetLocation());
        const double Bent=FMath::SmoothStep(.55,1.9,Elbow), Crouched=FMath::SmoothStep(.7,2.1,Knee);
        // The upper arm in the frame of the chest: forward, and raised.
        const FVector ArmTurn=Pose[Chest].GetRotation().UnrotateVector(Arm.GetSafeNormal())-(Bind[Fore]-Bind[Upper]).GetSafeNormal();
        const FVector Stretch=Pose[Id.FindChecked(TEXT("hips"))].GetRotation().UnrotateVector(Leg.GetSafeNormal())-(Bind[Shank]-Bind[Thigh]).GetSafeNormal();
        const double Forward=FMath::Clamp(1.5*ArmTurn.X,-1.,1.), Raised=FMath::Clamp(.75*ArmTurn.Z,0.,1.);
        const double Behind=FMath::Clamp(-1.4*Stretch.X,0.,1.);
        // A planted limb carries weight, and pushes harder at speed.
        const double Bear=Planted[Hand]?.58+.42*Pace:0., Push=Planted[Foot]?.54+.46*Pace:0.;
        const double Recover=Planted[Hand]?0.:Ground*(.25+.6*Pace), Swinging=Planted[Foot]?0.:Ground*(.2+.6*Pace);
        // On a trunk the arms hang and pull while the legs push.
        const double Hold=ClimbBlend*(1.-Holds[Hand].Reach), Step=ClimbBlend*(1.-Holds[Foot].Reach);
        const double Pull=Hold*(.45+.55*ClimbPower), Drive=Step*(.35+.65*ClimbPower);
        const double Paddle=SwimBlend*(.5+.5*FMath::Sin(2*PI*(Phase-.05*S)));
        const double Kick=SwimBlend*(.5+.5*FMath::Sin(2*PI*(Phase-.53+.05*S)));
        W[Deltoid]=FMath::Max3(Recover+.35*Bear,ClimbBlend*Holds[Hand].Reach+.55*Raised*Pull,.45*Launch+.6*Paddle);
        W[Triceps]=FMath::Max3(Bear*(1.-.5*Bent)+.5*Land,.25*Pull,.75*Paddle);
        W[Biceps]=FMath::Max3(.75*Bent*(Ground*(.45+.55*Pace)+AirBlend),Pull*(.45+.55*Bent),.5*Paddle*Bent);
        W[Extensors]=FMath::Max3(.75*Bear+.3*Recover,.75*Pull,.4*Paddle);
        W[Flexors]=FMath::Max3(.8*Bear,.35*ClimbBlend+.65*Pull,.4*Paddle);
        W[Pectoral]=FMath::Max3(.75*Bear+.4*Land,.85*Pull,.8*Paddle);
        W[Lat]=FMath::Max3(Bear*(.45+.55*FMath::Max(0.,-Forward)),Pull*(.55+.45*Raised),.7*Paddle);
        W[Scapula]=.30+FMath::Max3(.70*Bear+.4*Land,.20*Recover+.5*Raised*Pull,.35*Paddle);
        W[Trapezius]=FMath::Max3(.55*Bear+.35*Recover,.8*Raised*Pull,.35*Paddle);
        W[Spinal]=FMath::Max3(.35*Push+.55*Gallop*Ground*Behind,.55*Drive,.7*Launch);
        W[Glute]=FMath::Max3(Push*(.45+.55*Behind),Drive,FMath::Max(Launch,.7*Kick));
        W[Quad]=FMath::Max3(Push*(.55+.45*Crouched)+.6*Land,Drive*(.5+.5*Crouched),FMath::Max(.9*Launch,.8*Kick)+.35*Swinging);
        W[Vastus]=W[Quad];
        W[Hamstring]=FMath::Max3(Push*(.3+.7*Behind),.6*Drive,FMath::Max(.6*Launch,.5*Kick)+.65*Swinging*Crouched);
        W[Calf]=FMath::Max3(.70*Push+.70*RollOff[Foot]*Ground,.8*Drive,FMath::Max(Launch,.6*Kick));
        W[Flank]=0.;
        Slip[S]=Forward;
    }
    Work[2*PerSide]=0.;
}

void APrimalPawn::UpdateMuscles(double Dt)
{
    using namespace PrimalMuscle;
    if (!Western() || Pose.IsEmpty()) return;
    double Work[Count]={},Slip[2]={};
    MuscleWork(Work,Slip);
    // Males are the most heavily muscled. The belly is about the same.
    const double Build=ChimpIndex==0?1.:ChimpIndex==1?.82:.66;
    const double Belch=ChimpIndex==2?.8:1.;
    const FTransform World=GetActorTransform();
    MuscleBreath=.5+.5*FMath::Sin(Clock*(2.3+2.2*Effort)+.24*FMath::Sin(Clock*.71));
    const double Pant=(.45+.55*Effort)*MuscleBreath;
    for (int M=0;M<Count;++M)
    {
        const int Kind=M==2*PerSide?int(Belly):M%PerSide;
        const auto& Shape=MuscleShapes[Kind];
        auto& State=Muscles[M];
        const bool Tissue=Kind==Flank || Kind==Belly;
        // Muscles tighten in a tenth of a second and let go more slowly.
        const double Goal=FMath::Clamp(Work[M],0.,1.);
        State.Tone+=(Goal-State.Tone)*(1.-FMath::Exp(-Dt*(Goal>State.Tone?17.:9.)));
        const FQuat Turn=World.GetRotation()*Pose[State.Bone].GetRotation();
        const FVector At=World.TransformPosition(Pose[State.Bone].TransformPosition(State.Centre-Bind[State.Bone]));
        // Flesh lags behind the bone it hangs on, then swings back past it.
        if (Dt>0.)
        {
            const FVector Moved=State.Known?(At-State.Last)/(Dt*BodyScale):FVector::ZeroVector;
            if (!State.Known || Moved.Size()>1800.)
            {
                // A reset or a cut in a film, not a movement.
                State.Speed=State.Sway=State.Rate=FVector::ZeroVector;
                State.Known=true;
                State.Fresh=true;
            }
            else if (State.Fresh) { State.Speed=Moved; State.Fresh=false; }
            else
            {
                const FVector Smooth=FMath::Lerp(State.Speed,Moved,1.-FMath::Exp(-Dt*45.));
                const FVector Shaking=((Smooth-State.Speed)/Dt).GetClampedToMaxSize(2600.);
                State.Speed=Smooth;
                // A tense muscle is stiffer than a slack one.
                const double W=2*PI*Shape.Rate*(1.+.35*State.Tone);
                State.Rate+=(Shaking*(-Shape.Soft)-State.Sway*(W*W)-State.Rate*(2*.17*W))*Dt;
                State.Sway+=State.Rate*Dt;
                // Skin and sinew stop it gradually.
                const double Most=Tissue?4.2:1.5, Far=State.Sway.Size()/Most;
                if (Far>.5) State.Rate-=State.Sway*(FMath::Square((Far-.5)*W)*Dt*3.);
                if (Far>1.) State.Sway/=Far;
            }
            State.Last=At;
        }
        const double Rest=Tissue?0.:.12;
        double Swell=Shape.Peak*(Tissue?Pant*Belch:Build*(Rest+(1.-Rest)*State.Tone));
        FVector Centre=State.Centre-State.Axis*(Shape.Ride*State.Tone), Axis=State.Axis;
        if (Kind==Scapula)
        {
            // The blade swings about the shoulder, its top edge moving back as
            // the arm reaches forward, and rises between the ribs and the skin
            // while the chest hangs from it.
            const double Glide=Slip[M/PerSide];
            Centre+=FVector(-6.5*Glide,0,0);
            // Its lower corner swings out to the side under a raised arm.
            Axis=(Axis+FVector(0,(M<PerSide?.45:-.45)*FMath::Max(0.,Glide),0)).GetSafeNormal();
        }
        const FVector Push=(Turn.RotateVector(State.Out)*Swell+State.Sway*(Tissue?Belch:1.))*BodyScale;
        Axis/=Shape.Half;
        const FQuat Q=Turn.GetNormalized();
        const double Root=FMath::Sqrt(BodyScale);
        const double Row[]={Centre.X,Centre.Y,Centre.Z,Shape.Edge, Axis.X,Axis.Y,Axis.Z,1./Shape.Radius,
                            Push.X,Push.Y,Push.Z,Shape.Firm, Q.X*Root,Q.Y*Root,Q.Z*Root,Q.W*Root};
        for (int I=0;I<4*Columns;++I) MuscleMap[M*4*Columns+I]=float(Row[I]);
    }
    ShowMuscles();
}
