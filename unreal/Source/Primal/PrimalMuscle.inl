// Muscles that tighten with the work of each limb, shoulder blades that slide
// under the skin, and soft tissue with weight. Reads the finished pose at the
// end of Animate() and never moves a bone. Included by PrimalPose.cpp.
#include "PrimalMuscle.h"

namespace
{
enum EMuscle { Deltoid,Triceps,Biceps,Extensors,Flexors,Pectoral,Lat,Scapula,Trapezius,Spinal,Glute,Quad,Vastus,Hamstring,Calf,Flank,Belly };

// Measured on the adult male in his bind pose, left side, in centimetres.
// Positions hang from two joints, so they follow the other two skeletons.
struct FMuscleShape
{
    const TCHAR *From,*To,*Frame;
    double Along;
    FVector Offset,Axis;   // a zero axis runs from joint to joint
    double Half,Radius;
    FVector Out;
    double Peak,Edge;      // swelling in cm, and where its side of the body begins
    double Soft,Rate;      // share of the body's shaking it follows, and its own frequency in Hz
    double Firm;           // 0 for a soft swelling, 1 for one with a clear edge
    double Ride;           // cm the belly of the muscle climbs towards the body
};
const FMuscleShape MuscleShapes[]={
    {TEXT("upper"),TEXT("fore"),TEXT("upper"),.23,{-2.5,9.,0.},{0,0,0},29,15,{.05,.93,.30},6.0,17,.16,5.2,0.35,1.},
    {TEXT("upper"),TEXT("fore"),TEXT("upper"),.50,{-14.,3.,0.},{0,0,0},23,11.5,{-.90,.44,0},9.6,19,.18,4.8,0.55,2.},
    {TEXT("upper"),TEXT("fore"),TEXT("upper"),.52,{9.,1.5,0.},{0,0,0},23,10.8,{.97,.22,0},4.8,19,.13,5.6,0.3,1.5},
    {TEXT("fore"),TEXT("hand"),TEXT("fore"),.22,{3.5,5.5,3.5},{0,0,0},17,9.4,{.42,.80,.42},8.0,17,.07,7.,0.55,1.5},
    {TEXT("fore"),TEXT("hand"),TEXT("fore"),.30,{-4.5,1.5,-4.5},{0,0,0},17,9.4,{-.62,.48,-.62},8.2,17,.09,6.6,0.55,1.5},
    {TEXT("thorax"),nullptr,TEXT("thorax"),0,{16.,13.,-17.},{.1,.94,.33},18,13,{.38,.10,-.92},5.8,0,.30,4.4,0.35,0.},
    {TEXT("thorax"),nullptr,TEXT("thorax"),0,{-13.,23.,-9.},{-.88,-.12,-.46},27,16.5,{-.12,.93,.34},6.4,6,.25,4.6,0.45,0.},
    {TEXT("thorax"),nullptr,TEXT("thorax"),0,{-3.,13.5,16.5},{-.95,.26,-.14},30,15.5,{0,.30,.95},3.6,.5,.10,6.5,0.3,0.},
    {TEXT("neck"),nullptr,TEXT("thorax"),0,{-2.,8.,17.},{.95,-.25,0.},19,10.5,{.05,.45,.89},3.6,.5,.15,5.8,0.15,0.},
    {TEXT("lumbar"),nullptr,TEXT("lumbar"),0,{2.,7.,14.},{.96,0.,.26},27,10,{0,.22,.97},2.8,0,.15,5.8,0.3,0.},
    {TEXT("hips"),nullptr,TEXT("hips"),0,{-8.,16.,-2.},{.35,.15,-.92},24,17,{-.72,.64,.26},6.4,2,.32,3.9,0.35,0.},
    {TEXT("thigh"),TEXT("shank"),TEXT("thigh"),.50,{8.5,1.5,6.},{0,0,0},25,12.2,{.78,.28,.55},7.2,7,.19,4.4,0.5,2.},
    {TEXT("thigh"),TEXT("shank"),TEXT("thigh"),.42,{-.5,9.5,2.},{0,0,0},20,10.8,{.10,.98,.12},5.8,9,.17,4.6,0.4,1.5},
    {TEXT("thigh"),TEXT("shank"),TEXT("thigh"),.40,{-9.5,2.,-6.5},{0,0,0},18.5,10.8,{-.80,.30,-.52},7.2,7,.19,4.2,0.45,2.},
    {TEXT("shank"),TEXT("foot"),TEXT("shank"),.40,{-5.5,.5,4.},{0,0,0},17,9.4,{-.76,.24,.60},9.4,7,.10,5.4,0.5,2.},
    {TEXT("lumbar"),nullptr,TEXT("lumbar"),0,{10.,21.,-14.},{.94,0.,.30},20,15,{0,.96,-.28},1.8,4,.28,3.0,0,0.},
    {TEXT("lumbar"),nullptr,TEXT("lumbar"),0,{15.,0.,-24.},{.93,0.,.36},27,20,{-.10,0,-.99},2.2,-1000,.28,2.4,0,0.}
};
static_assert(UE_ARRAY_COUNT(MuscleShapes)==PrimalMuscle::PerSide+1,"One shape for each muscle of one side, then the belly");
}

void APrimalPawn::ResetMuscles()
{
    using namespace PrimalMuscle;
    for (auto& M:Muscles) M=FMuscle();
    for (float& V:MuscleMap) V=0.f;
    MuscleBreath=0;
    if (!Western()) return;
    for (int M=0;M<Count;++M)
    {
        const bool Middle=M==2*PerSide;
        const auto& Shape=MuscleShapes[Middle?int(Belly):M%PerSide];
        const bool Left=M<PerSide;
        const double Side=Left?1.:-1.;
        auto Joint=[&](const TCHAR* Base){
            const int* Found=Id.Find(FName(Base));
            return Found?*Found:Id.FindChecked(FName(*(FString(Base)+(Left?TEXT("L"):TEXT("R")))));
        };
        auto Mirror=[&](FVector V){ if (!Middle) V.Y*=Side; return V; };
        const FVector From=Bind[Joint(Shape.From)], To=Shape.To?Bind[Joint(Shape.To)]:From;
        auto& State=Muscles[M];
        State.Bone=Joint(Shape.Frame);
        State.Centre=FMath::Lerp(From,To,Shape.Along)+Mirror(Shape.Offset);
        State.Axis=(Shape.To?To-From:Mirror(Shape.Axis)).GetSafeNormal();
        State.Out=Mirror(Shape.Out).GetSafeNormal();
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
        const double Hold=ClimbBlend*(1.-Holds[Hand].ArmTurn), Step=ClimbBlend*(1.-Holds[Foot].ArmTurn);
        const double Pull=Hold*(.45+.55*ClimbPower), Drive=Step*(.35+.65*ClimbPower);
        const double Paddle=SwimBlend*(.5+.5*FMath::Sin(2*PI*(Phase-.05*S)));
        const double Kick=SwimBlend*(.5+.5*FMath::Sin(2*PI*(Phase-.53+.05*S)));
        W[Deltoid]=FMath::Max3(Recover+.35*Bear,ClimbBlend*Holds[Hand].ArmTurn+.55*Raised*Pull,.45*Launch+.6*Paddle);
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
