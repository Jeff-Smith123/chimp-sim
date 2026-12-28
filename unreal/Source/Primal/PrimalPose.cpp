#include "PrimalPawn.h"
#include "PrimalForest.h"
#include "PrimalCoat.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"

namespace
{
FQuat Bend(double R) { return FQuat(FVector::RightVector,R); }
FQuat Twist(double R) { return FQuat(FVector::UpVector,-R); }

// Preserve the lateral reference axis through flexion. This keeps the elbow
// and knee rolls coherent while the contact solver reaches around a trunk.
FQuat Aim(FVector From,FVector To)
{
    FVector Side=FVector::RightVector;
    if (FMath::Abs(To.GetSafeNormal()|Side)>.999)
        return FQuat::FindBetweenNormals(From.GetSafeNormal(),To.GetSafeNormal());
    return FRotationMatrix::MakeFromXY(To,Side).ToQuat()*FRotationMatrix::MakeFromXY(From,Side).ToQuat().Inverse();
}
}

#include "PrimalOffGround.inl"

// Advance the holds in surface distance. A hand reaches before the foot
// on its side. During support the target stays on the bark, including on
// a traverse, a direction change or a pause partway through a pull.
void APrimalPawn::ClimbContacts(double Dt)
{
    const bool Trunk=Tree>=0;
    const double Radius=Trunk?Valley->Trees[Tree].Radius:0.;
    const bool FitHands=Western() && Trunk && FingerPads.Num()==10;
    const double HandSpace=FitHands?(ChimpIndex==0?2.75:ChimpIndex==1?1.55:1.83):3.5;
    auto Surface=[&](FVector N,double Z,bool Hand){
        // Navigation follows the original cylinder. The extremities land
        // on the rendered bark, with room for curled fingers and toe pads.
        const double R=Western()?Valley->BarkRadius(Tree,N,Z):Radius;
        return R+(Hand?HandSpace:Western()?1.2:0.)*BodyScale;
    };
    const double Step=ClimbTravel.Size();
    const FVector2D Axis=Step>.001?ClimbTravel/Step:ClimbAxis;
    if (!WasClimbing)
    {
        ClimbPhase=.09;
        ClimbSign=1;
        SupportShift=FVector::ZeroVector;
        ClimbAxis=Step>.001?Axis:FVector2D(1,0);
        for (auto& H:Holds) H=FHold();
    }
    const double Ease=1.-FMath::Exp(-Dt*12.);
    // A reversal retraces the current reach. Advancing an unsigned cycle
    // here would leave the trailing foot locked for a second full stride.
    if (Step>.001)
    {
        if ((ClimbAxis|Axis)*ClimbSign<-.25) ClimbSign=-ClimbSign;
        ClimbAxis+=(Axis*ClimbSign-ClimbAxis)*(1.-FMath::Exp(-Dt*25.));
    }
    ClimbPower+=((Step>.001?1.:0.)-ClimbPower)*Ease;
    const double Down=FMath::Max(0.,-ClimbAxis.X*ClimbSign);
    const double Across=FMath::Abs(ClimbAxis.Y);
    const double Span=BodyScale*(Trunk?FMath::Lerp(ChimpIndex==2?101.:110.,48.,Across):78.);
    ClimbPhase=FMath::Frac(1.+ClimbPhase+ClimbSign*Step/Span);
    for (int I=0;I<4;++I)
    {
        FHold& H=Holds[I];
        const bool Hand=I<2;
        const double Side=I%2?-1.:1.;
        const double T=FMath::Frac(ClimbPhase+1.+(Side<0?.5:0.)-(Hand?0.:.29));
        const double Duty=Hand?.63:.66;
        const double U=FMath::Clamp((T-Duty)/(1.-Duty),0.,1.);
        const double Reach=FMath::Square(FMath::Sin(PI*U))*ClimbPower;
        H.Reach=Reach;
        if (H.Locked && T<Duty && WasClimbing) continue;

        // Predict the middle of the next weight-bearing interval, measured
        // on the bark itself, not the longer arc followed by the pelvis.
        if (H.Locked)
        {
            H.Start=H.Point;
            H.From=H.Rotation;
            H.FromEnd=ClimbSign<0.;
            H.Locked=false;
        }
        const double Lead=Span*((T<Duty || H.FromEnd?0.:1.)+Duty*.5-T);
        const double Lane=Side*(Hand?29.:22.)*BodyScale+Lead*ClimbAxis.Y;
        const double Level=(Hand?162.+3.*Down:45.)*BodyScale+Lead*ClimbAxis.X;
        FVector Target,Normal;
        if (Trunk)
        {
            const auto& Tr=Valley->Trees[Tree];
            const double Arc=FMath::Clamp(Lane/Radius,-1.21,1.21);
            Normal=Outward.RotateAngleAxis(-FMath::RadiansToDegrees(Arc),FVector::UpVector);
            Target=Tr.Base+Normal*Surface(Normal,HoldHeight()+Level,Hand);
            Target.Z=HoldHeight()+Level;
        }
        else
        {
            // On banks, put the support point on the sampled heightfield.
            const FVector Slope=Valley->Gradient(Pos);
            Normal=FVector(-Slope.X,-Slope.Y,1).GetSafeNormal();
            const FVector Along=(FVector::UpVector^GetActorForwardVector()).GetSafeNormal();
            Target=Pos+Along*Lane+(Along^Normal)*Level;
            Target.Z=Valley->HeightAt(Target);
        }
        // Palms face the trunk. The sole turns in as the ankle flexes.
        // Rotate about the length of each wrist so the row of knuckles
        // faces the same patch of bark. The fingers flex independently.
        const FQuat Contact=FQuat(FVector::ForwardVector,Side*(Hand?.14:.32))
            *Bend(Hand?(FitHands?-2.963:Western()?-2.72:-PI*.5):-1.36)
            *Twist(Hand && FitHands?Side*.524:0.);
        auto Orient=[&](FVector Radial,double Height){
            const FVector Away=FitHands?Valley->BarkNormal(Tree,Radial,Height,BodyScale*(Hand?8.:10.)):Radial;
            return FRotationMatrix::MakeFromXZ(-Away,FVector::UpVector).ToQuat()*Contact;
        };
        if (T<Duty || !WasClimbing)
        {
            // A sudden reversal can end a reach back on its original
            // side. Plant where the fingers actually arrived instead of
            // snapping to a fresh prediction based on the new direction.
            if (WasClimbing && Trunk)
            {
                const auto& Tr=Valley->Trees[Tree];
                const FVector N=(H.Point-Tr.Base).GetSafeNormal2D();
                Target=Tr.Base+N*Surface(N,H.Point.Z,Hand)+FVector(0,0,H.Point.Z-Tr.Base.Z);
                Normal=N;
            }
            H.Point=Target;
            H.Rotation=Orient(Normal,Target.Z);
            H.Locked=T<Duty;
            H.Start=Target;
            H.From=H.Rotation;
        }
        else
        {
            const double Blend=FMath::SmoothStep(0.,1.,H.FromEnd?1.-U:U);
            const FVector Next=FMath::Lerp(H.Start,Target,Blend);
            if (Trunk)
            {
                // Follow the circumference, avoiding a chord through the wood.
                const auto& Tr=Valley->Trees[Tree];
                const FVector OldNormal=(H.Point-Tr.Base).GetSafeNormal2D();
                const FVector Delta=FVector::VectorPlaneProject(Next-H.Point,OldNormal);
                H.Point+=Delta.GetClampedToMaxSize(4.8*Step+Dt*BodyScale*95.);
                const FVector N=(H.Point-Tr.Base).GetSafeNormal2D();
                const double Gap=(Hand?16:12)*Reach;
                H.Point=Tr.Base+N*(Surface(N,H.Point.Z,Hand)+Gap*BodyScale)+FVector(0,0,H.Point.Z-Tr.Base.Z);
            }
            else H.Point=Next+Normal*Reach*(Hand?16:12)*BodyScale;
            const FQuat Rotation=Orient(Normal,Target.Z);
            H.Rotation=FQuat::Slerp(H.From,Rotation,Blend)*Bend(Reach*(Hand?.32:.47));
        }
    }
}

// Extra height in cm of the second and third toe joint over the tip's pad.
// Lower is flatter, too low pushes the skin of the thicker joints into the soil.
static constexpr double ToeRest[]={.7,.25};

void APrimalPawn::Animate(double Dt,double Travel)
{
    Clock+=Dt;
    const bool Native=Western();
    double S=Speed.Size(), Motion=FMath::Min(1.,S/180);
    double Response=1-FMath::Exp(-Dt*11);
    auto Blend=[Response](double& A,double B){ A+=(B-A)*Response; };
    bool Swimming=Mode==EPrimalMotion::Swim;
    if (Climbing()!=WasClimbing)
    {
        KeepEnds();
        StartBlend=ClimbBlend;
        ClimbTransition=Climbing() && ClimbBlend>=.999?0.:1.;
    }
    if (Climbing()) ClimbContacts(Dt);
    else ClimbPower=0.;
    WasClimbing=Climbing();
    ClimbTransition=FMath::Max(0.,ClimbTransition-Dt*(Climbing()?(MountLeft>0?1./MountTime:4.6):Airborne()?6.5:3.7));
    ClimbBlend=FMath::Lerp(Climbing()?1.:0.,StartBlend,FMath::SmoothStep(0.,1.,ClimbTransition));
    UpdateOffGround(Dt);
    Blend(SwimBlend,Swimming);
    Blend(AirBlend,Airborne());
    const bool Moving=S>12 && !Climbing() && !Airborne() && !Swimming;
    // Pontzer et al. 2014: quadrupedal stride (cm) = 85 + 0.32 * speed (cm/s).
    // Above the study range, cap reach and let cadence take up more of the speed.
    // Shorter juvenile limbs need a more compact walking arc. Ease back
    // into a longer reaching phase as the gallop takes over.
    const double StepScale=ChimpIndex==2?.89+.11*FMath::SmoothStep(215.,425.,S):1.;
    const double Stride=StepScale*FMath::Min(85+.32*S,200+.16*FMath::Max(0.,S-360));
    const double AdvancePhase=Moving?Travel/(Stride*BodyScale):0;
    // Limit the phase offset change relative to actual foot travel. Even
    // the trailing limbs must keep advancing while the gait changes.
    const double Desired=Moving?FMath::SmoothStep(215.,450.,S):0.;
    const double Rate=Moving?FMath::Min(3.6*Dt,2.5*AdvancePhase):4*Dt;
    Gallop+=FMath::Clamp(Desired-Gallop,-Rate,Rate);
    if (!Moving && !Climbing() && !Swimming && !Airborne()) Gallop=0;
    if (Moving) Phase+=AdvancePhase;
    else if (Climbing()) Phase=ClimbPhase;
    else if (Swimming) Phase+=Dt*FMath::Lerp(.62,.98,SwimDrive);
    else if (!Airborne()) Phase=.47; // Start on the forward hand and trailing foot.
    Phase=FMath::Frac(Phase);
    double Wave=FMath::Sin(Phase*2*PI);
    FVector G=GetActorQuat().UnrotateVector(Valley->Gradient(Pos));
    double C=ClimbBlend, Ground=(1-C)*(1-AirBlend)*(1-SwimBlend);
    // The muzzle leads the pelvis downhill, especially on the shorter
    // animal. Unload the forward lean as the water reaches the shoulders,
    // even before the hands release the riverbed for the first stroke.
    const double Wade=FMath::SmoothStep(19.,62.,(Valley->River(Pos)-Pos.Z)/BodyScale)*Ground;
    const double DownSlope=-FMath::Atan(G.X)*Ground*.66;
    Blend(Lean,DownSlope-.93*Wade*FMath::Max(0.,DownSlope));
    Blend(Roll,FMath::Atan(G.Y)*Ground*.75);
    double Drop=Landing*14+(1-Energy)*4.6;
    const bool OnGround=!Climbing() && !Swimming && !Airborne();
    const double Stance=FMath::SmoothStep(12.,110.,S);
    // As momentum falls, bring the next contact closer before swinging
    // back to the standing tracks. Do not extend the last stride at a stop.
    Blend(Braking,FMath::Clamp((PreviousSpeed-S)/FMath::Max(1.,S*Dt*7.),0.,1.));
    PreviousSpeed=S;
    const double Drive=Ground*Stance;
    const double Run=Gallop*Drive;
    const double Walk=Drive-Run;
    const FVector Forward=GetActorQuat().UnrotateVector(Speed.GetSafeNormal());
    Blend(Bank,-Forward.Y*Drive*(.11+.13*Run));
    const FTransform Actor=GetActorTransform();
    auto Place=[&](FVector Local)
    {
        FVector World=Actor.TransformPosition(Local);
        World.Z=Valley->HeightAt(World)+(Native?-.32:1.2)*BodyScale;
        return World;
    };
    // Hind touchdown starts the walk cycle. Gallop brings each pair
    // together with a trailing and leading contact, still four separate beats.
    const double HandDelay=FMath::Lerp(.45,.49,FMath::SmoothStep(85.,210.,S));
    const double WalkTime[]={HandDelay,HandDelay-.5,0.,.5};
    const double RunTime[]={.62,-.23,.155,.30};
    double Cycle[4],Duty[4],Protraction[4];
    for (int I=0;I<4;++I)
    {
        const double Touchdown=FMath::Lerp(WalkTime[I],RunTime[I],Gallop);
        Cycle[I]=FMath::Frac(1+Phase-Touchdown);
        const double Support=FMath::Lerp(.63,.51,FMath::SmoothStep(70.,215.,S));
        double Track=I<2?75.:72.;
        if (ChimpIndex==2) Track-=6+Gallop*3;
        Duty[I]=FMath::Min(Support,Track/Stride);
        // Smooth protraction and retraction at the girdles, timed to
        // each limb's own stance rather than to the whole body.
        Protraction[I]=FMath::Cos(2*PI*(Cycle[I]-.5*Duty[I]+.25));
    }
    const double ArmPhase=2*PI*(Phase-HandDelay);
    const double LaunchWave=FMath::Cos(2*PI*(Phase-.69));
    const double Gather=FMath::Cos(2*PI*(Phase-.26));
    const double PitchCycle=Run*(.075+(ChimpIndex==2?.095:.14)*FMath::Cos(2*PI*(Phase-.79)));
    const double Breath=FMath::Sin(Clock*2.3+.24*FMath::Sin(Clock*.71));
    const double Resting=Ground*(1-Stance);
    const double Shift=Native?Resting*(.93*FMath::Sin(Clock*1.15)+.54*FMath::Sin(Clock*1.67)):0.;
    // A loaded shoulder sinks slightly before pushing away. The other
    // shoulder advances over it while the pelvis is still catching up.
    const double Load=Walk*FMath::Sin(ArmPhase+.38);
    const double Transfer=Walk*FMath::Sin(2*ArmPhase-.67);
    const double Extension=Native?Ground-.43*Run:0.;
    // Settle the pelvis over bent knees, fading out as the gallop takes over.
    // The smaller rigs already carry more knee flexion at rest.
    const double Crouch=Native?(Resting+Walk)*(ChimpIndex==0?3.1:ChimpIndex==1?2.7:2.2):0.;
    FQuat Tilt=FQuat(FVector::ForwardVector,Roll)*Bend(Lean);
    const double Pull=ClimbPower*FMath::Sin(4*PI*(ClimbPhase-.075));
    const double Brace=ClimbPower*FMath::Sin(2*PI*(ClimbPhase-.065));
    const double Search=ClimbPower*ClimbAxis.Y*ClimbSign;
    const double Descend=ClimbPower*FMath::Max(0.,-ClimbAxis.X*ClimbSign);
    const double BankPitch=Mode==EPrimalMotion::Rock?FMath::Atan(G.Size())-.35:1.174;
    // On a trunk the shoulder of the reaching arm rises and the hips swing
    // under the arm that holds. In water the body rolls into each stroke.
    const double Perched=C*(1.-ClimbPower)*(Tree>=0?1.:0.);
    const double Stroke=SwimBlend*FMath::Sin(2*PI*(Phase-.02));
    const double SideLean=C*(-.23*Brace-.13*Search+.035*Perched*FMath::Sin(Clock*.8)-.19*FreeArm)+Stroke*(.13*SwimDrive+.04)+.31*Shake(.05);
    FQuat Torso=FQuat(FVector::ForwardVector,SideLean)*Tilt*Bend((-BankPitch+.075*Pull+.036*Descend+.10*Perched-.012*Jolt)*C+
        SwimBlend*(FMath::Lerp(-.66,-.20,SwimDrive)+.035*FMath::Sin(4*PI*Phase))+AirBlend*FMath::Clamp(-Lift*.00045,-.26,.35)+PitchCycle);
    double Bob=(.9-1.35*FMath::Cos(2*ArmPhase))*Walk+Run*((ChimpIndex==2?3.8:6.4)*LaunchWave-4.);
    double Sway=Walk*(2.8*FMath::Sin(ArmPhase-.36)+.8*Wave)+Run*1.65*Wave+Shift;
    const int Pelvis=Id.FindChecked(TEXT("hips"));
    // Loaded height is measured from each rig's pelvis and knuckle pivots.
    double Height=Bind[Pelvis].Z+(Native?(ChimpIndex==0?7.5:5.7):1.1)-10*(1-Ground)-Drop+Bob+.37*Breath;
    Height+=(ChimpIndex==2?2.4:3.1)*Extension-Crouch;
    FVector Hips=Tilt.RotateVector(FVector(Bind[Pelvis].X+Run*(2+2*Gather)+.72*Transfer+.38*Shift,Sway,Height));
    const FVector Perch=Mode==EPrimalMotion::Rock?FVector(-22,0,52):FVector(-7,0,61);
    Hips=FMath::Lerp(Hips,Perch+FVector(3.5*Pull-3.*Descend-15.*Perched+.45*Jolt,12.5*Brace+4.*Search+Perched*(2.6*FMath::Sin(Clock*.8)+7.*FreeArm),
        -6.*ClimbAxis.X*Pull+(.62+.5*Perched)*Breath-6.*Perched+Jolt),C);
    // Only the head and the top of the shoulders stay above the water.
    Hips.Z+=SwimBlend*(FMath::Lerp(-46.,-34.,SwimDrive)+1.6*FMath::Sin(4*PI*Phase)+.8*Jolt);
    auto Index=[this](FName N){ return Id.FindChecked(N); };
    const auto& Ref=Valley->Chimp->GetRefSkeleton();
    auto Origin=[&](int I)
    {
        int P=Ref.GetParentIndex(I);
        return Pose[P].TransformPosition(Bind[I]-Bind[P]);
    };
    auto Child=[&](int I,FQuat Q){Pose[I]=FTransform(Q,Origin(I));};
    const double PelvisYaw=.095*Drive*(Protraction[2]-Protraction[3])-.16*C*Brace+.07*Stroke;
    const double ChestYaw=.06*Drive*(Protraction[0]-Protraction[1])+.33*C*Brace-.46*C*FreeArm-.11*Stroke;
    const double ShoulderRoll=Bank-.061*Load-.015*Shift;
    // The Western bind pose already has a pronounced arch. Open the
    // lumbosacral angle and lift the sternum around the loaded arms.
    Pose[Pelvis]=FTransform(Torso*Twist(PelvisYaw)*Bend(.202*Extension-.11*Gather*Run)
        *FQuat(FVector::ForwardVector,.038*Walk*Wave+.011*Shift+.42*Shake(.13)-.31*Shake(.05)),Hips);
    // Keep some of the drop out of the shoulders and neck.
    Child(Index(TEXT("lumbar")),Torso*Bend(.064*Extension-.019*Crouch+.036*C+.055*Gather*Run+.016*Transfer)*Twist(.35*PelvisYaw));
    FQuat Chest=Torso*Bend(-(.105+.075*Pull)*C-.17*Extension+.023*Transfer-.012*Breath*Ground)
        *Twist(ChestYaw+.013*Shift)*FQuat(FVector::ForwardVector,ShoulderRoll);
    Child(Index(TEXT("thorax")),Chest);
    // Lead with the head on turns. Hold a glance briefly instead of
    // sweeping at a constant rate from side to side every stride.
    double Scan=.65*FMath::Sin(Clock*1.13)+.35*FMath::Sin(Clock*2.43+.36);
    double Look=.23*FMath::SmoothStep(.15,.78,FMath::Abs(Scan))*FMath::Sign(Scan)*(1-.83*Motion)*Ground+Bank*1.13;
    const double Nod=.046*Resting*FMath::Sin(Clock*1.62+.2)+.018*Walk*FMath::Sin(2*ArmPhase-.97);
    Look+=C*(.25*Brace-.42*Search);
    // Watch the way down over one shoulder, and look around while resting.
    Look+=C*.40*Descend+Perched*(.72*FMath::SmoothStep(.12,.62,FMath::Abs(Scan))*FMath::Sign(Scan)-.35*FreeArm);
    // Lift the neck and point the muzzle forwards to breathe during the
    // stroke. The juvenile has a shorter neck and a more projecting nose.
    const double SurfaceLook=(SwimBlend+.83*Wade)*(ChimpIndex==2?.26:.13);
    Child(Index(TEXT("neck")),Twist(.42*Look)*Bend(Lean*.56-.85*C+.6*Nod-SurfaceLook-.40*SwimBlend+
        (Native?-.245*Ground+.117*Walk+.14*Run:.28*Ground+.55*Walk+.38*Run)-.32*PitchCycle));
    FQuat Gaze=Twist(Look)*Bend(Lean*.29+C*(-.37+.74*Descend+.026*Pull)+Drop*.0065+Nod-.79*SurfaceLook-.14*SwimBlend+
        (Native?-.08*Ground+.09*Walk+.06*Run:.16*Ground+.24*Walk+.12*Run)-.28*PitchCycle);
    // A pause to listen follows the slow head turn. Keep the waterline
    // and climbing poses independent of this small lateral tilt.
    if (Native)
    {
        const double Listen=Resting*Ground*(1.-Wade)*FMath::SmoothStep(.12,.68,FMath::Abs(Scan));
        Gaze=Gaze*FQuat(FVector::ForwardVector,Listen*(.018+.081*FMath::Sin(.83*Clock+.53)));
    }
    if (ShakePower>0.) Gaze=Gaze*FQuat(FVector::ForwardVector,.85*Shake(0.));
    Child(Index(TEXT("head")),Gaze);
    // Sweep the clavicles independently, giving the arms more reach
    // without lengthening either bone or twisting the whole chest.
    const double SupportLift=(ChimpIndex==0?.058:.03)*Extension;
    const double ShoulderReach=.21*C*ClimbPower*FMath::Cos(2*PI*(ClimbPhase+.05))*ClimbAxis.X;
    Child(Index(TEXT("clavL")),Chest*Twist(Drive*.21*Protraction[0]+ShoulderReach)*FQuat(FVector::ForwardVector,SupportLift));
    Child(Index(TEXT("clavR")),Chest*Twist(-Drive*.21*Protraction[1]+ShoulderReach)*FQuat(FVector::ForwardVector,-SupportLift));
    if (Native && SwimBlend>.001)
    {
        const FVector Rise(0,0,FMath::Min(1.,1.7*SwimBlend)*BreathingLift());
        for (FName N:{FName("hips"),FName("lumbar"),FName("thorax"),FName("neck"),FName("head"),FName("clavL"),FName("clavR")})
            Pose[Index(N)].AddToTranslation(Rise);
    }

    const double SwimOffsets[]={.75,.25,0,.5};
    auto Joint=[&](int I,const TCHAR* Base){ return Index(FName(*(FString(Base)+(I%2?TEXT("R"):TEXT("L"))))); };
    struct FLimb
    {
        int A,B,End;
        FVector Wrist;
        FQuat Grip;
        double ToeRoll;
    };
    FLimb Limbs[4];
    double Compression=0;
    for (int I=0;I<4;++I)
    {
        bool Front=I<2;
        double Side=I%2 ? -1 : 1;
        double T=Cycle[I];
        if (Swimming) T=FMath::Frac(Phase+SwimOffsets[I]);
        double Contact=Duty[I];
        double ToeRoll=0;
        FVector Goal(Front?30.2:-27.8,Side*(Front?31:23.8),1.2);
        FQuat Grip=Tilt;
        if (!Moving)
        {
            Planted[I]=false;
            SwingDelta[I]=FVector::ZeroVector;
            EarlyRelease[I]=0;
        }
        if (Climbing())
        {
            Goal=Actor.InverseTransformPosition(Holds[I].Point);
            Grip=Actor.InverseTransformRotation(Holds[I].Rotation);
        }
        else if (Airborne())
        {
            Goal.Z+=(Front?19:24)+FMath::Clamp(Lift*.035,-15.,12.);
            Goal.X+=Front?14:-9;
        }
        else if (Swimming)
        {
            Goal=SwimStroke(I,T,Origin(Joint(I,Front?TEXT("upper"):TEXT("thigh"))),Grip);
            Goal+=Grip.RotateVector(ContactPoint(I,OnGround));
            // Brush over the riverbed in the shallows instead of through it.
            FVector World=Actor.TransformPosition(Goal);
            World.Z=FMath::Max(World.Z,Valley->HeightAt(World)+3.*BodyScale);
            Goal=Actor.InverseTransformPosition(World);
        }
        else
        {
            // A staggered stance at rest, converging toward the shoulder
            // and hip tracks as the animal steps out.
            double Rest=1-Stance;
            Goal.X=Front?23+Rest*(8+Side*8)+Run*7:-29-Rest*(3+Side*7)+Run*2;
            // Leave a separate outside lane for the swinging hand when
            // the same-side foot overtakes it under the belly.
            Goal.Y=Side*(Front?33-6*Rest:18+1.5*Rest);
            if (Native)
            {
                // Stagger the hands around each rig's own shoulder line.
                // Aim the ball of each foot ahead of its hip socket.
                Goal.X=Front?Bind[Joint(I,TEXT("upper"))].X+9+Rest*(12+Side*7)+Run*3:
                    Bind[Joint(I,TEXT("thigh"))].X+16-Rest*Side*7+Run*2;
                Goal.Y=Side*(Front?32-5*Rest:20+2*Rest);
            }
            // Keep the support tracks below the torso when climbing a bank.
            Goal=Tilt.RotateVector(Goal);
            Goal.X+=FMath::Sin(Lean)*32*Stance;
            Goal.Y-=FMath::Sin(Roll)*46*Stance;
            double LiftArc=0;
            if (Moving)
            {
                double TravelScale=Stride*Stance*(1-.38*Braking);
                // The outside hand can be left behind during a pivot.
                // Start a recovery step while the limb can still support
                // the body, and finish it at the normal next touchdown.
                if (T<LastCycle[I]) EarlyRelease[I]=0;
                LastCycle[I]=T;
                if (Planted[I] && T<Contact && T>.05)
                {
                    FVector Held=Actor.InverseTransformPosition(Anchors[I]);
                    FVector Expected=Goal+Forward*TravelScale*(Contact*.5-T);
                    if (Stance>.8 && (Held-Expected).Size2D()>21)
                        EarlyRelease[I]=T;
                }
                if (EarlyRelease[I]>0) Contact=FMath::Min(Contact,EarlyRelease[I]);
                if (T<Contact)
                {
                    FVector Target=Goal+Forward*TravelScale*(Contact*.5-T);
                    if (!Planted[I]) Anchors[I]=Place(Target);
                    Planted[I]=true;
                    Goal=Actor.InverseTransformPosition(Anchors[I]);
                    // During braking, relax the last plant into the rest pose.
                    if (Stance<1)
                    {
                        Anchors[I]=Place(FMath::Lerp(Target,Goal,Stance));
                        Goal=Actor.InverseTransformPosition(Anchors[I]);
                    }
                }
                else
                {
                    double Swing=(T-Contact)/(1-Contact);
                    // Follow the actual takeoff point on turns and speed
                    // changes. Discard the correction by mid-swing.
                    FVector Takeoff=Goal-Forward*TravelScale*(T-Contact*.5);
                    if (Planted[I])
                    {
                        SwingDelta[I]=Actor.InverseTransformPosition(Anchors[I])-Takeoff;
                        Planted[I]=false;
                    }
                    if (EarlyRelease[I]>0)
                    {
                        FVector Next=Goal+Forward*TravelScale*(1-T+Duty[I]*.5);
                        const FVector LiftFrom=Actor.InverseTransformPosition(Anchors[I]);
                        Goal=FMath::Lerp(Goal,FMath::Lerp(LiftFrom,Next,FMath::SmoothStep(0.,1.,Swing)),Stance);
                    }
                    else
                    {
                        Goal=Takeoff+Forward*TravelScale*FMath::SmoothStep(0.,1.,Swing);
                        Goal+=SwingDelta[I]*(1-FMath::SmoothStep(0.,.55,Swing))*Stance;
                    }
                    // Leave the ground briskly, then reach and decelerate
                    // into contact. Keep both ends tangent to the ground.
                    const double RecoveryArc=Swing+(Front?.118:.074)*FMath::Sin(PI*Swing);
                    LiftArc=FMath::Square(FMath::Sin(PI*RecoveryArc))*Stance;
                    if (Front) Goal.Y+=Side*(5+2*Run)*LiftArc;
                }
            }
            if (!Planted[I])
            {
                Goal=Actor.InverseTransformPosition(Place(Goal));
                Goal.Z+=LiftArc*((Front?6.5:12)+(Front?18:16)*Run);
            }
            // Roll over the knuckles, flex the wrist in recovery and
            // peel the heel away before the toe pad leaves the ground.
            double SupportTime=FMath::Min(T/Contact,1.);
            double RecoveryTime=FMath::Max(0.,(T-Contact)/(1-Contact));
            double RollOff=FMath::SmoothStep(.68,1.,SupportTime)*(1-FMath::SmoothStep(0.,.55,RecoveryTime));
            double Land=(1-FMath::SmoothStep(0.,.35,SupportTime))+FMath::SmoothStep(.68,1.,RecoveryTime);
            if (Front)
            {
                double Rock=Stance*(.21*RollOff-.22*Land);
                Grip=Tilt*Bend(Rock)*Twist(-Side*(Native?.18+.16*LiftArc:1.15))*Bend(.38*LiftArc);
            }
            else
            {
                ToeRoll=Stance*(.39+.27*Run)*RollOff;
                Grip=Tilt*Twist(-Side*(Native?.02:.12))*Bend((Native?.01:.16)+ToeRoll+.32*LiftArc-.12*Land*Stance);
            }
        }


        int A=Joint(I,Front?TEXT("upper"):TEXT("thigh"));
        int B=Joint(I,Front?TEXT("fore"):TEXT("shank"));
        int End=Joint(I,Front?TEXT("hand"):TEXT("foot"));
        // Pivot the heel about the ball of the foot. Rotating the ankle
        // around a midsole marker alone pushes the toes below the ground.
        FVector Pad=ContactPoint(I,OnGround);
        if (ToeRoll>0)
        {
            FVector Ball=Bind[Joint(I,TEXT("toes"))]-Bind[End];
            Pad=Ball+Bend(-ToeRoll).RotateVector(Pad-Ball);
        }
        FVector Wrist=Goal-Grip.RotateVector(Pad);
        BlendEnds(I,Wrist,Grip);
        Limbs[I]={A,B,End,Wrist,Grip,ToeRoll};
        if (OnGround)
        {
            // Lower the whole body once for the most extended supporting
            // limb. Keep a little flexion in reserve on uneven terrain.
            FVector Reach=Origin(A)-Wrist;
            double Reserve=Moving && !Planted[I]?.2:1.5;
            if (!Front) Reserve+=.5*Crouch;
            double MaxLength=(Bind[B]-Bind[A]).Size()+(Bind[End]-Bind[B]).Size()-Reserve;
            double MaxHeight=FMath::Sqrt(FMath::Max(0.,MaxLength*MaxLength-Reach.SizeSquared2D()));
            Compression=FMath::Max(Compression,Reach.Z-MaxHeight);
        }
    }
    // Anticipate touchdown with the approaching limb, then release
    // compression progressively instead of popping up at toe-off.
    double TargetCompression=FMath::Min(15.,Compression);
    BodyCompression=FMath::Max(TargetCompression,BodyCompression-65*Dt);
    FVector Settle(0,0,-BodyCompression);
    if (Climbing())
    {
        // Project the torso into the region all the supporting limbs can
        // reach. In a traverse, lean towards the trailing grip before its
        // elbow straightens. Never stretch bones to make up the distance.
        FVector Correction=SupportShift*FMath::Exp(-Dt*8.);
        // Begin transferring weight as a reaching limb comes down, before
        // its target locks. A short arm at full extension would otherwise
        // gain the entire torso correction on the frame of contact.
        for (int I=0;I<4;++I)
        {
            if (Holds[I].Locked || (I==1 && FreeArm>0.)) continue;
            const auto& L=Limbs[I];
            const FVector ToHold=L.Wrist-Origin(L.A)-Correction;
            const double Arm=(Bind[L.B]-Bind[L.A]).Size()+(Bind[L.End]-Bind[L.B]).Size();
            const double Dist=ToHold.Size();
            const double PlantLoad=1.-FMath::SmoothStep(.015,.65,Holds[I].Reach);
            if (Dist>Arm-2.) Correction+=ToHold*((Dist-Arm+2.)*PlantLoad/Dist);
        }
        for (int Pass=0;Pass<4;++Pass)
        {
            for (int I=0;I<4;++I)
            {
                if (!Holds[I].Locked || (I==1 && FreeArm>0.)) continue;
                const auto& L=Limbs[I];
                FVector ToHold=L.Wrist-Origin(L.A)-Correction;
                const double Arm=(Bind[L.B]-Bind[L.A]).Size()+(Bind[L.End]-Bind[L.B]).Size();
                const double Dist=ToHold.Size();
                if (Dist>Arm-2.) Correction+=ToHold*((Dist-Arm+2.)/Dist);
            }
        }
        SupportShift=Correction.GetClampedToMaxSize(23.);
        Settle=FMath::Lerp(Settle,SupportShift,C);
    }
    else if (C>0.) Settle+=SupportShift*C;
    for (FName N:{FName("hips"),FName("lumbar"),FName("thorax"),FName("neck"),FName("head"),FName("clavL"),FName("clavR")})
        Pose[Index(N)].AddToTranslation(Settle);

    for (int I=0;I<4;++I)
    {
        const auto& Limb=Limbs[I];
        const int A=Limb.A,B=Limb.B,End=Limb.End;
        bool Front=I<2;
        FQuat Grip=Limb.Grip;
        FVector Root=Origin(A), AB=Bind[B]-Bind[A], BC=Bind[End]-Bind[B];
        FVector Ray=Limb.Wrist-Root;
        double Len=FMath::Clamp(Ray.Size(),FMath::Abs(AB.Size()-BC.Size())+.1,AB.Size()+BC.Size()-.1);
        FVector Dir=Ray.GetSafeNormal(UE_SMALL_NUMBER,-FVector::UpVector);
        double Side=I%2 ? -1 : 1;
        // Keep elbows below and outside a high grip, and let the knees
        // splay beside the trunk instead of intersecting the bark.
        FVector Pole=FMath::Lerp(FVector(Front?-1:1,Side*(Front?.18:.14),0),
            Front?FVector(-1.12,Side*.39,-.81):FVector(.18,Side*.84,.94),C);
        // In the water the elbows stay high and wide, and the knees open.
        Pole=FMath::Lerp(Pole,Front?FVector(-.6,Side*.9,-.12):FVector(.8,Side*.75,.1),SwimBlend);
        Pole=(Pole-Dir*(Pole|Dir)).GetSafeNormal(UE_SMALL_NUMBER,FVector::RightVector);
        double Mid=(AB.SizeSquared()-BC.SizeSquared()+Len*Len)/(2*Len);
        FVector Elbow=Root+Dir*Mid+Pole*FMath::Sqrt(FMath::Max(0.,AB.SizeSquared()-Mid*Mid));
        FVector Wrist=Root+Dir*Len;
        Pose[A]=FTransform(Aim(AB,Elbow-Root),Root);
        FQuat Forearm=Aim(BC,Wrist-Elbow);
        if (Front && OnGround) Forearm=FQuat((Elbow-Wrist).GetSafeNormal(),Side*(Native?.08:.48))*Forearm;
        Pose[B]=FTransform(Forearm,Elbow);
        Pose[End]=FTransform(Grip,Wrist);
        if (Front && !Native)
        {
            FQuat Finger=Grip*Bend(.51*C+(OnGround?.14:0));
            Child(Joint(I,TEXT("fingA")),Finger);
            Child(Joint(I,TEXT("fingA2")),Finger*Bend(.42*C));
            Child(Joint(I,TEXT("fingB")),Finger);
            Child(Joint(I,TEXT("fingB2")),Finger*Bend(.42*C));
            Child(Joint(I,TEXT("thumb")),Grip*Bend(-.2*C));
        }
        else if (!Front)
        {
            Child(Joint(I,TEXT("toes")),Grip*Bend(-Limb.ToeRoll));
            // An optional joint at the femoral head preserves the volume
            // lost by linear blending of two widely separated rotations.
            const FName Helper=I==2?TEXT("hipBlendL"):TEXT("hipBlendR");
            if (const int* BlendId=Id.Find(Helper))
                Child(*BlendId,FQuat::Slerp(Pose[Pelvis].GetRotation(),Pose[A].GetRotation(),.5));
        }
    }
    if (Native)
    {
        for (int I=0;I<4;++I)
        {
            int Pad=Joint(I,I<2?TEXT("knuckle"):TEXT("sole"));
            Child(Pad,Pose[Ref.GetParentIndex(Pad)].GetRotation());
        }
        // Short closures with a slightly slower reopening. Keep the two
        // eyes on one target and let them acquire it ahead of the head.
        const double BlinkPhase=FMath::Fmod(Clock,14.72);
        auto Closure=[BlinkPhase](double Start){
            return FMath::SmoothStep(Start,Start+.078,BlinkPhase)*(1.-FMath::SmoothStep(Start+.108,Start+.242,BlinkPhase));
        };
        const double Blink=Closure(2.36)+Closure(6.88)+Closure(10.14)+Closure(10.52);
        // The juvenile has larger globes and a wider palpebral opening.
        // These angles are checked against both lid meshes in western_check.
        const double UpperArc=ChimpIndex==2?1.018:ChimpIndex==1?.942:.926;
        const double LowerArc=ChimpIndex==2?.302:ChimpIndex==1?.278:.249;
        const double Lead=.65*FMath::Sin((Clock+.154)*1.13)+.35*FMath::Sin((Clock+.154)*2.43+.36);
        const double Target=.10*FMath::SmoothStep(.12,.43,FMath::Abs(Lead))*FMath::Sign(Lead);
        const double EyeYaw=(Target-.29*Look)*(1.-.72*Motion)*Ground+.031*C*Brace;
        const double EyePitch=.015*FMath::Sin(Clock*1.4)-Nod*.41+.058*Walk-.044*C;
        const double Relax=(ChimpIndex==2?.031:.068)*Resting*Ground*(.79+.21*FMath::Cos(Clock*1.28));
        const FQuat Fixation=Twist(EyeYaw)*Bend(EyePitch);
        // Facial, twist and digit chains are in parent-first order.
        static const FName Spine1("c_spine1"),Spine3("c_spine3"),Neck2("c_neck2");
        static const FName UpperL("l_eyelidUpr"),UpperR("r_eyelidUpr"),LowerL("l_eyelidLwr"),LowerR("r_eyelidLwr");
        static const FName Jaw("c_jaw");
        static const FName EyeL("l_eye"),EyeR("r_eye"),BrowL("l_brow"),BrowR("r_brow");
        for (int I=Index(TEXT("soleR"))+1;I<Pose.Num();++I)
        {
            FQuat Q=Pose[Ref.GetParentIndex(I)].GetRotation();
            const FName N=Ref.GetBoneName(I);
            if (N==Spine1) Q=FQuat::Slerp(Q,Pose[Index(TEXT("lumbar"))].GetRotation(),.5);
            else if (N==Spine3) Q=FQuat::Slerp(Q,Chest,.5);
            else if (N==Neck2) Q=FQuat::Slerp(Q,Gaze,.5);
            else if (N==Jaw) Q=Q*Bend(Effort*(.10+.05*FMath::Sin(Clock*8.2)));
            else if (N==EyeL || N==EyeR) Q=Q*Fixation;
            else if (N==UpperL || N==UpperR) Q=Q*Bend(UpperArc*Blink+(.31*EyePitch+Relax)*(1.-Blink));
            else if (N==LowerL || N==LowerR) Q=Q*Bend(-LowerArc*Blink+(.16*EyePitch-.27*Relax)*(1.-Blink));
            else if (N==BrowL || N==BrowR) Q=Q*Bend(.027*Blink-.026*FMath::Abs(Lead)*Resting);
            Child(I,Q);
        }
        // Curl the fingertips under the palm on the ground. Open the
        // proximal joints as a hand reaches for a trunk or paddles.
        static const FName Digits[][3]={
            {"l_frontIndexToe1","l_frontIndexToe2","l_frontIndexToe3"},
            {"r_frontIndexToe1","r_frontIndexToe2","r_frontIndexToe3"},
            {"l_frontMidToe1","l_frontMidToe2","l_frontMidToe3"},
            {"r_frontMidToe1","r_frontMidToe2","r_frontMidToe3"},
            {"l_frontRingToe1","l_frontRingToe2","l_frontRingToe3"},
            {"r_frontRingToe1","r_frontRingToe2","r_frontRingToe3"},
            {"l_frontPinkyToe1","l_frontPinkyToe2","l_frontPinkyToe3"},
            {"r_frontPinkyToe1","r_frontPinkyToe2","r_frontPinkyToe3"},
            {"l_frontThumbToe1","l_frontThumbToe2","l_frontThumbToe3"},
            {"r_frontThumbToe1","r_frontThumbToe2","r_frontThumbToe3"}};
        for (int D=0;D<UE_ARRAY_COUNT(Digits);++D)
        {
            const auto& Digit=Digits[D];
            const double Reach=FMath::Max(Holds[D%2].Reach,D%2?FreeArm:0.);
            const int Base=Index(Digit[0]),Middle=Index(Digit[1]),Tip=Index(Digit[2]);
            const FQuat Palm=Pose[Ref.GetParentIndex(Base)].GetRotation();
            const bool Thumb=D>=8;
            const double Curl=(.48+.025*(D/2))*Ground;
            const FVector* Pad=FingerPads.Find(Tip);
            if ((Tree>=0 || (!Climbing() && ClimbTransition>0.)) && C>0. && Pad)
            {
                const double Proximal=Thumb?0.:(-1.03-.12*Reach)*C;
                const double Medial=Thumb?0.:(-2.78-.14*Reach)*C;
                const double Distal=Thumb?0.:(-3.22-.19*Reach)*C+Curl;
                // The socket lies on the skin of the terminal pad. Rotate
                // the entire finger about its base, retaining its joint
                // angles. Keep a soft limit on wrapping around sharp flutes.
                const FVector Arm=Bend(Proximal).RotateVector(Bind[Middle]-Bind[Base])+
                    Bend(Medial).RotateVector(Bind[Tip]-Bind[Middle])+Bend(Distal).RotateVector(*Pad);
                const FVector Root=Origin(Base);
                const double Touch=FMath::SmoothStep(.79,.998,C)*(1.-FMath::SmoothStep(0.,.62,Reach));
                double Flex=0.;
                if (Tree>=0 && Touch>0.)
                {
                    const FVector Centre=Valley->Trees[Tree].Base;
                    const double Length=FMath::Max(5.,FMath::Abs(Arm.Z)*.90);
                    for (int Pass=0;Pass<3;++Pass)
                    {
                        const FVector Pt=Actor.TransformPosition(Root+(Palm*Bend(Flex)).RotateVector(Arm));
                        const FVector Relative=Pt-Centre;
                        const double R=Valley->BarkRadius(Tree,Relative.GetSafeNormal2D(),Pt.Z);
                        const double Free=(Relative.Size2D()-R)/BodyScale-16.*Reach;
                        Flex=FMath::Clamp(Flex+Free/Length,-.28,.31);
                    }
                }
                Child(Base,Palm*Bend(Proximal+Flex*Touch));
                Child(Middle,Palm*Bend(Medial+Flex*Touch));
                Child(Tip,Palm*Bend(Distal+Flex*Touch));
            }
            else if (!Thumb)
            {
                const double Open=FMath::Min(1.,SwimBlend+(.73+.23*Reach)*C);
                Child(Base,Palm*Bend(-1.12*Open));
                Child(Middle,Palm*Bend(-2.32*Open));
                Child(Tip,Palm*Bend(Curl-2.51*Open));
            }
        }
        // Project the tips onto the height field or the bark. Rotate in
        // each digit's own plane so the divergent big toe can grip without
        // rolling the whole foot. Release the tips during swing and jumps.
        if (OnGround || Tree>=0)
        {
            for (const auto& Pad:ToePads)
            {
                const int Tip=Pad.Key,Middle=Ref.GetParentIndex(Tip),Base=Ref.GetParentIndex(Middle);
                const int Parent=Ref.GetParentIndex(Base);
                const int I=Parent==Index(TEXT("toesL")) || Parent==Index(TEXT("footL"))?2:3;
                const FQuat Sole=Pose[Parent].GetRotation();
                const FVector Arm=Bind[Tip]+Pad.Value-Bind[Base];
                const FVector Root=Pose[Base].GetLocation();
                const FVector Axis=FVector::UpVector^Arm.GetSafeNormal2D();
                const double Length=FMath::Max(4.,Arm.Size2D());
                double LiftOff,Touch,Dip=.25,Rest=0.;
                if (Tree>=0)
                {
                    LiftOff=12.*Holds[I].Reach;
                    Touch=FMath::SmoothStep(.79,.998,C)*(1.-FMath::SmoothStep(0.,.58,Holds[I].Reach));
                }
                else
                {
                    const int Ball=Joint(I,TEXT("toes"));
                    const FVector Offset=Bind[Joint(I,TEXT("sole"))]-Bind[Ball];
                    const FVector Centre=Actor.TransformPosition(Pose[Ball].TransformPosition(Offset));
                    LiftOff=FMath::Max(0.,(Centre.Z-Valley->HeightAt(Centre))/BodyScale);
                    // A standing chimp rests every toe on the soil, also where
                    // the ground falls away under the ball of the foot.
                    const double Still=1.-FMath::SmoothStep(4.,38.,Speed.Size2D());
                    Touch=Ground*(1.-FMath::SmoothStep(.15+4.*Still,4.+5.*Still,LiftOff));
                    LiftOff*=1.-Still;
                    Dip+=.45*Still;
                    Rest=Still;
                }
                if (Touch<=0.) continue;
                double Flex=0.;
                for (int Pass=0;Pass<3;++Pass)
                {
                    FVector Pt=Actor.TransformPosition(Root+(Sole*FQuat(Axis,Flex)).RotateVector(Arm));
                    double Gap;
                    if (Tree>=0)
                    {
                        const FVector Relative=Pt-Valley->Trees[Tree].Base;
                        Gap=Relative.Size2D()-Valley->BarkRadius(Tree,Relative.GetSafeNormal2D(),Pt.Z);
                    }
                    else Gap=Pt.Z-Valley->HeightAt(Pt);
                    Flex=FMath::Clamp(Flex+(Gap/BodyScale-LiftOff)/Length,-.25,Dip);
                }
                double Flexes[]={Flex,Flex,Flex};
                if (Rest>0.)
                {
                    // One stiff toe only reaches the soil with its tip and
                    // stays arched behind it. At rest, lay the joints down
                    // one after another, about a toe's radius above the soil.
                    const double Radius=FMath::Max(0.,-Pad.Value.Z);
                    const FVector Arms[]={Bind[Middle]-Bind[Base],Bind[Tip]-Bind[Middle],Pad.Value};
                    const double Above[]={Radius+ToeRest[0],Radius+ToeRest[1],0.};
                    FVector From=Root;
                    double Last=0.;
                    for (int J=0;J<3;++J)
                    {
                        double Lay=Last;
                        const double Reach=FMath::Max(1.,Arms[J].Size2D());
                        for (int Pass=0;Pass<4;++Pass)
                        {
                            const FVector Pt=Actor.TransformPosition(From+(Sole*FQuat(Axis,Lay)).RotateVector(Arms[J]));
                            Lay+=((Pt.Z-Valley->HeightAt(Pt))/BodyScale-Above[J])/Reach;
                            // The joints behind the first only straighten or
                            // curl as far as a real toe does.
                            Lay=J?FMath::Clamp(Lay,Last-.75,Last+.35):FMath::Clamp(Lay,-.25,.85);
                        }
                        From+=(Sole*FQuat(Axis,Lay)).RotateVector(Arms[J]);
                        Flexes[J]=FMath::Lerp(Flex,Lay,Rest);
                        Last=Lay;
                    }
                }
                Child(Base,Sole*FQuat(Axis,Flexes[0]*Touch));
                Child(Middle,Sole*FQuat(Axis,Flexes[1]*Touch));
                Child(Tip,Sole*FQuat(Axis,Flexes[2]*Touch));
            }
        }
    }
    // Convert the solved pose once instead of traversing the skeleton
    // separately for every component-space bone assignment.
    if (Body->BoneSpaceTransforms.Num()!=Pose.Num()) return;
    for (int I=0;I<Pose.Num();++I)
    {
        int Parent=Ref.GetParentIndex(I);
        Body->BoneSpaceTransforms[I]=Parent<0?Pose[I]:Pose[I].GetRelativeTransform(Pose[Parent]);
    }
    Body->MarkRefreshTransformDirty();
}
