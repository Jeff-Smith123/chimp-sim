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
#include "PrimalPass.inl"
#include "PrimalHang.inl"
#include "PrimalGround.inl"
#include "PrimalMuscle.inl"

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
    const double Span=BodyScale*(Trunk?FMath::Lerp((ChimpIndex==2?126.:138.)-22.*Down,48.,Across):78.);
    // The limbs keep their own rhythm while the body speeds up and slows
    // down, so a hand swings fast above a body that hardly moves.
    const double Beat=Trunk?Step/ClimbPace:Step;
    ClimbPhase=FMath::Frac(1.+ClimbPhase+ClimbSign*Beat/Span);
    for (int I=0;I<4;++I)
    {
        FHold& H=Holds[I];
        const bool Hand=I<2;
        const double Side=I%2?-1.:1.;
        const double T=FMath::Frac(ClimbPhase+1.+(Side<0?.5:0.)-(Hand?0.:.54));
        const double Duty=Hand?.63:Trunk?FMath::Lerp(ChimpIndex==2?.56-.06*Down:.56,.66,Across):.66;
        const double U=FMath::Clamp((T-Duty)/(1.-Duty),0.,1.);
        const double Reach=FMath::Square(FMath::Sin(PI*U))*ClimbPower;
        H.Reach=Reach;
        if (Slide>0. && Trunk && WasClimbing && MountLeft<=0.)
        {
            // The grips run down the bark with the body.
            const auto& Tr=Valley->Trees[Tree];
            const FVector N=(H.Point-Tr.Base).GetSafeNormal2D();
            const double Z=H.Point.Z+SlideStep;
            H.Point=Tr.Base+N*Surface(N,Z,Hand);
            H.Point.Z=Z;
        }
        if (H.Locked && T<Duty && WasClimbing) continue;

        // Predict the middle of the next weight-bearing interval, measured
        // on the bark itself, not the longer arc followed by the pelvis.
        if (H.Locked)
        {
            H.Start=H.Point;
            H.From=H.Rotation;
            H.FromEnd=ClimbSign<0.;
            H.Locked=false;
            // No two reaches are quite alike.
            H.Vary=FVector2D(Chance(++HoldCount)-.5,Chance(HoldCount+37)-.5)*(Trunk?(1.-Across)*(1.-.6*Down):0.);
        }
        // A limb that is between holds when the body arrives starts at the end
        // of its last hold. Going straight back down would otherwise lock it
        // at the top of a reach that it never made.
        const double Lead=!WasClimbing && T>=Duty?-.5*Duty*Span:Span*((T<Duty || H.FromEnd?0.:1.)+Duty*.5-T);
        // On a wide trunk the arms reach round to the sides and the fingers
        // point outwards. The female reaches less far.
        const double Hug=Hand && Trunk?FMath::SmoothStep(45.,95.,Radius/BodyScale)*(1.-.8*Across):0.;
        const double Lane=Side*(Hand?25.+(ChimpIndex==1?22.:32.)*Hug:Trunk?18.:22.)*BodyScale+Lead*ClimbAxis.Y+11.*H.Vary.X*BodyScale;
        const double Level=(Hand?146.-12.*Hug+1.*Down:Trunk?FMath::Lerp(18.,40.,Across):45.)*BodyScale+Lead*ClimbAxis.X+(Hand?17.:12.)*H.Vary.Y*BodyScale;
        FVector Target,Normal;
        if (Trunk)
        {
            const auto& Tr=Valley->Trees[Tree];
            const double Arc=FMath::Clamp(Lane/Radius,-1.21,1.21);
            Normal=Outward.RotateAngleAxis(-FMath::RadiansToDegrees(Arc),FVector::UpVector);
            if (Hand) Normal=BesideLimbs(Normal,HoldHeight()+Level);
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
        // Palms face the trunk. The toes point up and a little outwards, and
        // the ankle bends far, as in filmed climbs (DeSilva 2009).
        // Rotate about the length of each wrist so the row of knuckles
        // faces the same patch of bark. The fingers flex independently.
        auto Orient=[&](FVector Radial,double Height){ return BarkGrip(I,Radial,Height,Hug); };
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
                H.Point+=Delta.GetClampedToMaxSize(4.8*Beat+Dt*BodyScale*95.);
                // Turning back halfway must not carry a limb out of reach.
                if (Hand) H.Point.Z-=FMath::Clamp(H.Point.Z-HoldHeight()-197.*BodyScale,0.,BodyScale*Dt*360.);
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

// How a hand or foot lies on the bark of the trunk that it climbs or passes.
FQuat APrimalPawn::BarkGrip(int I,FVector Radial,double Height,double Hug) const
{
    const bool Hand=I<2;
    const int Trunk=Tree>=0?Tree:PassTree;
    const bool FitHands=Western() && Trunk>=0 && FingerPads.Num()==10;
    const double Side=I%2?-1.:1.;
    const FVector Away=FitHands?Valley->BarkNormal(Trunk,Radial,Height,BodyScale*(Hand?8.:10.)):Radial;
    return FRotationMatrix::MakeFromXZ(-Away,FVector::UpVector).ToQuat()
        *FQuat(FVector::ForwardVector,Side*(Hand?.30-.8*Hug:-.30))
        *Bend(Hand?(FitHands?-2.963:Western()?-2.72:-PI*.5):-1.36)
        *Twist(Hand && FitHands?Side*.524:0.);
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
    // Keep the pull of the last hold until the body has left the trunk.
    else if (ClimbBlend<.001) ClimbPower=0.;
    WasClimbing=Climbing();
    ClimbTransition=FMath::Max(0.,ClimbTransition-Dt*(Climbing()?(MountLeft>0?1./MountTime:4.6):Airborne()?6.5:3.7));
    ClimbBlend=FMath::Lerp(Climbing()?1.:0.,StartBlend,FMath::SmoothStep(MountLeft>0.?.35*MountWind:0.,1.,ClimbTransition));
    UpdateOffGround(Dt);
    // Rise out of the water onto the legs more slowly than sinking into it.
    SwimBlend+=((Swimming?1.:0.)-SwimBlend)*(1.-FMath::Exp(-Dt*(Swimming?9.:5.)));
    Blend(AirBlend,Airborne());
    // Below a limb the trunk of the body hangs upright from the arms.
    const bool Swinging=Hanging();
    HangShift=FMath::Max(0.,HangShift-Dt*(Swinging && HangTurn>0.?2.8:6.));
    const double Hung=!Swinging?0.:HangTurn>0.?1.-FMath::SmoothStep(.55,1.,HangUp?1.-HangTurn/HangTime:HangTurn/HangTime):1.;
    HangBlend+=(Hung-HangBlend)*(1.-FMath::Exp(-Dt*(Swinging?13.:9.)));
    if (!Swinging && HangBlend<.002) HangBlend=0.;
    const double W=HangBlend;
    const bool Moving=S>12 && !Climbing() && !Airborne() && !Swimming && !Swinging;
    // Pontzer et al. 2014: quadrupedal stride (cm) = 85 + 0.32 * speed (cm/s).
    // Above the study range, cap reach and let cadence take up more of the speed.
    // Shorter juvenile limbs need a more compact walking arc. Ease back
    // into a longer reaching phase as the gallop takes over.
    const double StepScale=ChimpIndex==2?.89+.11*FMath::SmoothStep(215.,425.,S):1.;
    const double Stride=StepScale*FMath::Min(85+.32*S,200+.16*FMath::Max(0.,S-360));
    const double AdvancePhase=Moving?Travel/(Stride*BodyScale):0;
    // Limit the phase offset change relative to actual foot travel. Even
    // the trailing limbs must keep advancing while the gait changes.
    const double Quick=ChimpIndex==2?.78:1.;
    const double Desired=Moving?FMath::SmoothStep(205.*Quick,335.*Quick,S):0.;
    const double Rate=Moving?FMath::Min(3.6*Dt,2.5*AdvancePhase):4*Dt;
    if (!Airborne()) Gallop+=FMath::Clamp(Desired-Gallop,-Rate,Rate);
    // A running jump comes down on the leading hand of the next bound.
    else if (Lift<0 && S>300) { Phase=.66+LeadSide; Gallop=FMath::Max(Gallop,.8*FMath::SmoothStep(300.,450.,S)); }
    if (!Moving && !Climbing() && !Swimming && !Airborne()) Gallop=0;
    // A canter opens into a gallop as the speed builds, and closes up again.
    if (!Airborne()) Extended+=FMath::Clamp(FMath::SmoothStep(385.*Quick,530.*Quick,S)*Gallop-Extended,-Rate,Rate);
    // Lead with the inside limbs into a turn, or with either on a straight.
    // The two leads are half a walking stride apart, so both start smoothly.
    if (Gallop<=0.)
        LeadSide=(FMath::Abs(TurnRate)>.5?TurnRate>0.:Chance(StepCount/7+31*ChimpIndex)>.5)?.5:0.;
    // Walk a little askew for a while, then swing over to the other side.
    if (!Moving) SlantGoal=Chance(StepCount+5)>.5?1.:-1.;
    else if (StepCount%64==63) SlantGoal=Chance(StepCount)>.5?1.:-1.;
    if (Moving) Phase+=AdvancePhase;
    else if (Climbing()) Phase=ClimbPhase;
    else if (Swimming) Phase+=Dt*FMath::Lerp(.62,.98,SwimDrive);
    else if (!Airborne()) Phase=.75; // Step off with the trailing foot and the opposite hand.
    Phase=FMath::Frac(Phase);
    double Wave=FMath::Sin(Phase*2*PI);
    FVector G=GetActorQuat().UnrotateVector(FootingSlope(Pos));
    double C=ClimbBlend, Ground=(1-C)*(1-AirBlend)*(1-SwimBlend)*(1-W);
    // The muzzle leads the pelvis downhill, especially on the shorter
    // animal. Unload the forward lean as the water reaches the shoulders,
    // even before the hands release the riverbed for the first stroke.
    const double Wade=FMath::SmoothStep(19.,62.,(Valley->River(Pos)-Pos.Z)/BodyScale)*Ground;
    const double DownSlope=-FMath::Atan(G.X)*Ground*.66;
    Blend(Lean,DownSlope-.93*Wade*FMath::Max(0.,DownSlope));
    Blend(Roll,FMath::Atan(G.Y)*Ground*.75);
    const bool OnGround=!Climbing() && !Swimming && !Airborne() && !Swinging;
    GroundState(Dt,OnGround);
    double Drop=Dip+(1-Energy)*4.6;
    // Sitting down starts slowly and ends softly.
    const double Seat=FMath::SmoothStep(0.,1.,Sit);
    // From sitting it rolls back until it lies on its back.
    const double Lying=Seat*FMath::SmoothStep(0.,1.,Social.Lie);
    const double Sprawl=Seat*Social.Sprawl;
    const double Tall=FMath::Max(FMath::SmoothStep(0.,1.,Upright),.78*FMath::SmoothStep(0.,1.,Wading));
    const double Stance=FMath::SmoothStep(12.,110.,S);
    // As momentum falls, bring the next contact closer before swinging
    // back to the standing tracks. Do not extend the last stride at a stop.
    Blend(Braking,FMath::Clamp((PreviousSpeed-S)/FMath::Max(1.,S*Dt*7.),0.,1.));
    PreviousSpeed=S;
    const double Drive=Ground*Stance;
    const double Run=Gallop*Drive;
    const double Walk=Drive-Run;
    // One stride counted from the leading side of a run.
    const double RunPhase=Phase-LeadSide;
    // An unhurried chimp lets its head hang and rolls its hips.
    const double Stroll=Walk*(1.-FMath::SmoothStep(70.,150.,S));
    const double Flow=.42+.58*Extended;
    Slant+=(SlantGoal*Walk*FMath::SmoothStep(60.,150.,S)-Slant)*(1.-FMath::Exp(-Dt*1.6));
    const FVector Forward=GetActorQuat().UnrotateVector(Speed.GetSafeNormal());
    Blend(Bank,-Forward.Y*Drive*(.11+.13*Run));
    const FTransform Actor=GetActorTransform();
    // Hind touchdown starts the walk cycle. Gallop brings each pair
    // together with a trailing and leading contact, still four separate beats.
    // Great apes drift between hand-first and foot-first diagonals.
    const double HandDelay=FMath::Lerp(.45,.49,FMath::SmoothStep(85.,210.,S))+.035*FMath::Sin(Clock*.31)*(1.-FMath::SmoothStep(110.,215.,S));
    const double WalkTime[]={HandDelay,HandDelay-.5,0.,.5};
    // The canter has three beats: a hind foot, the other hind foot together
    // with the opposite hand, then the leading hand.
    double RunTime[]={FMath::Lerp(.505,.62,Extended),FMath::Lerp(-.27,-.23,Extended),FMath::Lerp(.115,.155,Extended),FMath::Lerp(.435,.30,Extended)};
    if (LeadSide>0.)
    {
        const double First[]={RunTime[1]+.5,RunTime[0]-.5,RunTime[3]-.5,RunTime[2]+.5};
        for (int I=0;I<4;++I) RunTime[I]=First[I];
    }
    double Cycle[4],Duty[4],Protraction[4];
    for (int I=0;I<4;++I)
    {
        const double Touchdown=FMath::Lerp(WalkTime[I],RunTime[I],Gallop);
        Cycle[I]=FMath::Frac(1+Phase-Touchdown);
        // Filmed at a stroll of about 55 cm/s, each limb is down for .72 to .78
        // of a stride (Sweetwaters, Kenya: Wikimedia Commons, CC BY 3.0).
        const double Support=FMath::Lerp(.63,.51,FMath::SmoothStep(100.,215.,S))+.12*(1.-FMath::SmoothStep(50.,125.,S));
        double Track=(I<2?75.:72.)+9.*(1.-Gallop);
        if (ChimpIndex==2) Track-=6+Gallop*3;
        Duty[I]=FMath::Min(Support,Track/Stride);
        // Smooth protraction and retraction at the girdles, timed to
        // each limb's own stance rather than to the whole body.
        Protraction[I]=FMath::Cos(2*PI*(Cycle[I]-.5*Duty[I]+.25));
    }
    const double ArmPhase=2*PI*(Phase-HandDelay);
    const double LaunchWave=FMath::Cos(2*PI*(RunPhase-.69))*(.62+.38*Extended);
    const double Gather=FMath::Cos(2*PI*(RunPhase-.26))*Flow;
    const double PitchCycle=Run*(.075+(ChimpIndex==2?.105:.165)*FMath::Cos(2*PI*(RunPhase-.79))*Flow);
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
    const double Crouch=Native?(Resting+Walk)*(ChimpIndex==0?3.1:ChimpIndex==1?2.7:2.2)-3.2*Walk:0.;
    FQuat Tilt=FQuat(FVector::ForwardVector,Roll)*Bend(Lean);
    const double Pull=ClimbPower*FMath::Sin(4*PI*(ClimbPhase-.075));
    const double Brace=ClimbPower*FMath::Sin(2*PI*(ClimbPhase-.065));
    // Highest in the middle of a pull, lowest when the next hand takes hold.
    const double Heave=-ClimbPower*(Tree>=0?FMath::Max(0.,ClimbAxis.X*ClimbSign):0.)*FMath::Cos(4*PI*(ClimbPhase+.01));
    const double Search=ClimbPower*ClimbAxis.Y*ClimbSign;
    const double Descend=ClimbPower*FMath::Max(0.,-ClimbAxis.X*ClimbSign);
    const double BankPitch=Mode==EPrimalMotion::Rock?FMath::Atan(G.Size())-.35:1.24;
    // On a trunk the shoulder of the reaching arm rises and the hips swing
    // under the arm that holds. In water the body rolls into each stroke.
    const double Perched=C*(1.-ClimbPower)*(Tree>=0?1.:0.);
    const double Stroke=SwimBlend*FMath::Sin(2*PI*(Phase-.02));
    const double Loosened=FreeHand?FreeArm:-FreeArm;
    // The line from the hips to the hold, and the shoulder that leads.
    const FVector Rope=GetActorQuat().UnrotateVector(FMath::Lerp(HangPrior,HangPivot,FMath::SmoothStep(0.,1.,HangPass))-HangBob);
    const double HangPitch=W*.80*FMath::Atan2(Rope.X,FMath::Max(20.,Rope.Z)), HangRoll=-W*.85*FMath::Atan2(Rope.Y,FMath::Max(20.,Rope.Z));
    double Leading=0.;
    if (Swinging) Leading=FMath::Clamp((Actor.InverseTransformPosition(Holds[0].Point).X-Actor.InverseTransformPosition(Holds[1].Point).X)/88.,-1.,1.);
    HangTwist+=(Leading-HangTwist)*(1.-FMath::Exp(-Dt*10.));
    const double Bearing=Swinging && !(Holds[0].Locked && Holds[1].Locked)?HangHand?-1.:1.:0.;
    HangDuck+=(Bearing-HangDuck)*(1.-FMath::Exp(-Dt*6.));
    const double SideLean=HangRoll+W*.13*HangDuck+C*(-.23*Brace-.13*Search+.035*Perched*FMath::Sin(Clock*.8)+.13*Loosened)+Stroke*(.10-.06*SwimDrive)+PassRoll+.31*Shake(.05)+.085*Wading*Ground*Stance*FMath::Cos(2*PI*Phase);
    FQuat Torso=FQuat(FVector::ForwardVector,SideLean)*Tilt*Bend((-BankPitch+.075*Pull+.10*Heave+.036*Descend-.08*Perched+.30*Coil-.012*Jolt)*C+
        SwimBlend*(FMath::Lerp(-.66,-.10,SwimDrive)-.10*SwimDrive*FMath::Sin(2*PI*Phase))-1.02*W+HangPitch+AirPitch+PitchCycle-.01*Walk+
        // Rear up out of a start, sit back into a stop and nod into a landing.
        Ground*(-.075*FMath::Max(0.,Surge)+.20*FMath::Min(0.,Surge)+.011*Dip)-1.02*Seat-1.80*Lying-.17*Sprawl-.80*Tall+.36*NestEffort);
    double Bob=(.9-1.6*FMath::Cos(2*ArmPhase))*Walk+Run*((ChimpIndex==2?3.8:6.4)*LaunchWave-4.)
        -Ground*(5.5*FMath::Max(0.,-Surge)+2.2*FMath::Max(0.,Surge));
    double Sway=Walk*(3.9*FMath::Sin(ArmPhase-.36)+.8*Wave)+Run*1.65*Wave+Shift;
    const int Pelvis=Id.FindChecked(TEXT("hips"));
    // Loaded height is measured from each rig's pelvis and knuckle pivots.
    double Height=Bind[Pelvis].Z+(Native?(ChimpIndex==0?7.5:5.7):1.1)-10*(1-Ground)-Drop+Bob+.37*Breath;
    Height+=(ChimpIndex==2?2.4:3.1)*Extension-Crouch;
    FVector Hips=Tilt.RotateVector(FVector(Bind[Pelvis].X+Run*(2+2*Gather)+.72*Transfer+.38*Shift,Sway,Height));
    // Rest the rump on the soil behind the heels.
    const FVector SeatAt(Bind[Pelvis].X-13.+.8*Shift,.5*Shift,(ChimpIndex==0?24.:23.)-7.*Lying+.4*Breath);
    Hips=FMath::Lerp(Hips+FVector(Ground*(3.*Surge)+9.*Tall,0,(ChimpIndex==2?0.:-6.)*Tall-5.*Wading*Ground),Tilt.RotateVector(SeatAt),Seat);
    const FVector Perch=Mode==EPrimalMotion::Rock?FVector(-22,0,52):FVector(-7,0,61);
    Hips=FMath::Lerp(Hips,Perch+FVector(3.5*Pull+5.*Heave-(ChimpIndex==2?13.:6.)*Descend-9.*ClimbPower*(1.-.7*Descend)*(Tree>=0?1.:0.)-14.*Slide-13.*Coil-7.*FMath::Abs(Search)-(ChimpIndex==2?19.:29.)*Perched+.45*Jolt,12.5*Brace+4.*Search+Perched*(2.6*FMath::Sin(Clock*.8)+7.*Loosened),
        (Tree>=0?5.*Heave:-6.*ClimbAxis.X*Pull)+(.62+.5*Perched)*Breath-15.*Perched-Descend*(3.+5.*FMath::Sin(4*PI*(ClimbPhase+.06)))-7.*Slide-10.*Coil+Slide*.8*FMath::Sin(Clock*47.)+Jolt),C);
    Hips=FMath::Lerp(Hips,FVector(0,0,61.+.5*Jolt),W);
    // Bend the legs before they push off from the ground.
    if (MountLeft>0.) Hips.Z-=11.*MountWind*FMath::Square(FMath::Sin(PI*FMath::Clamp((1.-MountLeft/MountTime)/.72,0.,1.)));
    // Only the head and the top of the shoulders stay above the water.
    Hips.Z+=SwimBlend*(FMath::Lerp(-58.,-48.,SwimDrive)+1.6*FMath::Sin(4*PI*Phase)+.8*Jolt);
    auto Index=[this](FName N){ return Id.FindChecked(N); };
    const auto& Ref=Body->GetSkinnedAsset()->GetRefSkeleton();
    auto Origin=[&](int I)
    {
        int P=Ref.GetParentIndex(I);
        return Pose[P].TransformPosition(Bind[I]-Bind[P]);
    };
    auto Child=[&](int I,FQuat Q){Pose[I]=FTransform(Q,Origin(I));};
    // The head and chest lead into a turn and the pelvis follows.
    const double Swerve=Ground*FMath::Clamp(TurnRate,-3.,3.);
    const double PelvisYaw=.045*Swerve+.045*Slant+.12*Drive*(Protraction[2]-Protraction[3])-.16*C*Brace-.16*W*HangTwist+.07*Stroke*(1.-.7*SwimDrive);
    const double ChestYaw=-.115*Swerve+.085*Slant+.085*Drive*(Protraction[0]-Protraction[1])+.33*C*Brace-.28*C*Loosened+.52*W*HangTwist+.30*NestTurn-.11*Stroke*(1.-.7*SwimDrive);
    const double ShoulderRoll=Bank-.088*Load-.015*Shift;
    // The Western bind pose already has a pronounced arch. Open the
    // lumbosacral angle and lift the sternum around the loaded arms.
    Pose[Pelvis]=FTransform(Torso*Twist(PelvisYaw)*Bend(.202*Extension-.11*Gather*Run)
        *FQuat(FVector::ForwardVector,(.058*Walk+.035*Stroll)*Wave+.24*C*Brace+.011*Shift+.42*Shake(.13)-.31*Shake(.05)),Hips);
    // Keep some of the drop out of the shoulders and neck.
    Child(Index(TEXT("lumbar")),Torso*Bend(.064*Extension-.019*Crouch+.036*C+.13*C*Heave+.055*Gather*Run+.016*Transfer)*Twist(.35*PelvisYaw));
    FQuat Chest=Torso*FQuat(FVector::ForwardVector,-.07*C*Brace)*Bend(.27*(Seat-Lying)-(.105+.075*Pull)*C-.17*Extension+.023*Transfer-.012*Breath*Ground)
        *Twist(ChestYaw+.013*Shift)*FQuat(FVector::ForwardVector,ShoulderRoll);
    Child(Index(TEXT("thorax")),Chest);
    // Lead with the head on turns. Hold a glance briefly instead of
    // sweeping at a constant rate from side to side every stride.
    double Scan=.65*FMath::Sin(Clock*1.13)+.35*FMath::Sin(Clock*2.43+.36);
    double Look=(.23+.13*Resting)*FMath::SmoothStep(.15,.78,FMath::Abs(Scan))*FMath::Sign(Scan)*(1-.83*Motion)*Ground*(1.+.7*Seat)+Bank*1.13-.19*Swerve-.03*Slant;
    const double Nod=.046*Resting*FMath::Sin(Clock*1.62+.2)+.018*Walk*FMath::Sin(2*ArmPhase-.97);
    Look+=C*(-.34*Brace-.42*Search);
    Look=FMath::Lerp(Look,.55*NestTurn,FMath::Min(1.,3.*NestEffort));
    // Watch the way down over one shoulder, and look around while resting.
    Look+=C*(.40*Descend+.55*Slide)+Perched*(.72*FMath::SmoothStep(.12,.62,FMath::Abs(Scan))*FMath::Sign(Scan)-.35*Loosened);
    // Lift the neck and point the muzzle forwards to breathe during the
    // stroke. The juvenile has a shorter neck and a more projecting nose.
    const double SurfaceLook=(SwimBlend+.83*Wade*(1.-Wading))*(ChimpIndex==2?.26:.13);
    Look=FMath::Lerp(Look,Social.Yaw,Social.Attention*Ground);
    const FQuat Nape=Twist(.42*Look)*Bend(Lean*.56-.56*Seat-.42*Tall-.85*C-.62*W+.6*Nod+.14*Stroll-.10*Walk-.12*Run-SurfaceLook-(.40+.5*SwimDrive)*SwimBlend+
        (Native?-.245*Ground+.117*Walk+.14*Run:.28*Ground+.55*Walk+.38*Run)-.32*PitchCycle);
    // The head rests on the soil and looks up into the leaves.
    Child(Index(TEXT("neck")),FQuat::Slerp(Nape,Bend(-2.45),Lying));
    FQuat Gaze=Twist(Look)*Bend(Lean*.29-.16*W+.4*HangPitch+C*(-.37+.74*Descend+.026*Pull+.24*Heave)+Drop*.0065+Nod-.27*Yawn+.18*Stroll+.05*Walk+.08*Run-.79*SurfaceLook-(.14+.2*SwimDrive)*SwimBlend+
        (Native?-.08*Ground+.09*Walk+.06*Run:.16*Ground+.24*Walk+.12*Run)-.28*PitchCycle);
    // A pause to listen follows the slow head turn. Keep the waterline
    // and climbing poses independent of this small lateral tilt.
    if (Native)
    {
        const double Listen=Resting*Ground*(1.-Wade)*FMath::SmoothStep(.12,.68,FMath::Abs(Scan));
        Gaze=Gaze*FQuat(FVector::ForwardVector,Listen*(.018+.081*FMath::Sin(.83*Clock+.53)));
    }
    if (ShakePower>0.) Gaze=Gaze*FQuat(FVector::ForwardVector,.85*Shake(0.));
    Child(Index(TEXT("head")),FQuat::Slerp(Gaze*Bend(Social.Nod*Ground),Bend(-1.85)*Twist(.8*Look),Lying));
    // Sweep the clavicles independently, giving the arms more reach
    // without lengthening either bone or twisting the whole chest.
    const double SupportLift=(ChimpIndex==0?.058:.03)*Extension;
    const double ShoulderReach=.21*C*ClimbPower*FMath::Cos(2*PI*(ClimbPhase+.05))*ClimbAxis.X;
    Child(Index(TEXT("clavL")),Chest*Twist(Drive*.21*Protraction[0]+ShoulderReach)*FQuat(FVector::ForwardVector,SupportLift+.34*C*FMath::Min(0.,Loosened)));
    Child(Index(TEXT("clavR")),Chest*Twist(-Drive*.21*Protraction[1]+ShoulderReach)*FQuat(FVector::ForwardVector,-SupportLift+.34*C*FMath::Max(0.,Loosened)));
    if (Native && SwimBlend>.001)
    {
        const FVector Rise(0,0,FMath::Min(1.,1.7*SwimBlend)*BreathingLift());
        for (FName N:{FName("hips"),FName("lumbar"),FName("thorax"),FName("neck"),FName("head"),FName("clavL"),FName("clavR")})
            Pose[Index(N)].AddToTranslation(Rise);
    }

    // Chimpanzees swim a kind of breaststroke. Both arms sweep out together,
    // then both legs kick. The two sides are never quite in step.
    const double SwimOffsets[]={0.,.05,.53,.48};
    auto Joint=[&](int I,const TCHAR* Base){ return Index(FName(*(FString(Base)+(I%2?TEXT("R"):TEXT("L"))))); };
    struct FLimb
    {
        int A,B,End;
        FVector Wrist;
        FQuat Grip;
        double ToeRoll;
    };
    FLimb Limbs[4];
    if (OnGround && !WasGrounded) TouchDown();
    WasGrounded=OnGround;
    // A review or a reset can move the animal without a step.
    for (int I=0;I<4;++I)
        if (OnGround && (Shown[I]-Pos).Size2D()>150.*BodyScale) PlantAll();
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
        if (!OnGround) Planted[I]=false;
        if (Climbing() || (Swinging && Front))
        {
            Goal=Actor.InverseTransformPosition(Holds[I].Point);
            Grip=Actor.InverseTransformRotation(Holds[I].Rotation);
        }
        else if (Swinging)
        {
            HangLimbs(I,Origin(Joint(I,TEXT("thigh"))),Goal,Grip);
            Goal+=Grip.RotateVector(ContactPoint(I,OnGround));
        }
        else if (Airborne())
        {
            // Trailing feet point back, and wrists hang loose until the reach.
            const double Up=FMath::SmoothStep(-150.,300.,Lift);
            Grip=Torso*Bend(Front?.55*Up:.75*Up);
            Goal=PassTree!=INDEX_NONE?PassLimb(I,Dt,Grip):HaulLeft>0.?HaulLimb(I,Grip):AirLimb(I,Dt);
            // Stretch out for the limb that it flies to.
            if (CatchGoal!=INDEX_NONE && Front && CatchLeft<.70)
            {
                const auto To=Valley->LimbAt(CatchGoal,CatchAt);
                const FVector Hold=Actor.InverseTransformPosition(To.Middle)+FVector(0,Side*(.76*To.Radius/BodyScale+3.),.5*To.Radius/BodyScale);
                const FVector Socket=Origin(Joint(I,TEXT("upper")));
                const FVector Stretch=(Hold-Socket).GetClampedToMaxSize(98.);
                const double Take=1.-FMath::SmoothStep(.16,.50,CatchLeft);
                Goal=AirPad[I]=FMath::Lerp(Goal,Socket+Stretch,Take);
                Grip=FQuat::Slerp(Grip,Bend(-2.4),Take);
            }
        }
        else if (Swimming)
        {
            Goal=SwimStroke(I,T,Origin(Joint(I,Front?TEXT("upper"):TEXT("thigh"))),Grip);
            Goal+=Grip.RotateVector(ContactPoint(I,OnGround));
            // Brush over the riverbed in the shallows instead of through it.
            // A limb brushes over a low rock but stops short of a tall one.
            FVector World=Actor.TransformPosition(Goal);
            const FVector Socket=Actor.TransformPosition(Origin(Joint(I,Front?TEXT("upper"):TEXT("thigh"))));
            const double Highest=World.Z+12.*BodyScale;
            auto Blocked=[&](FVector P)
            {
                return Valley->RockLift(P)>1. && Footing(P)+3.*BodyScale>Highest;
            };
            if (Blocked(World))
            {
                double Free=0., Stop=1.;
                for (int Pass=0;Pass<7;++Pass)
                {
                    const double Half=(Free+Stop)*.5;
                    (Blocked(FMath::Lerp(Socket,World,Half))?Stop:Free)=Half;
                }
                const FVector Short=FMath::Lerp(Socket,World,Free);
                World.X=Short.X;
                World.Y=Short.Y;
            }
            const double Bed=Valley->HeightAt(World);
            World.Z=FMath::Max(World.Z,FMath::Max(Bed,FMath::Min(Footing(World),FMath::Max(Bed,Highest)))+3.*BodyScale);
            Goal=Actor.InverseTransformPosition(World);
        }
        else
        {
            // A staggered stance at rest, converging toward the shoulder
            // and hip tracks as the animal steps out. Keep the support
            // tracks below the torso when climbing a bank.
            Goal=Tilt.RotateVector(RestTrack(I,1-Stance,Run));
            if (Front) Goal.X-=(ChimpIndex==2?1.:3.)*Walk;
            Goal.Y+=(Front?3.:-4.5)*Slant;
            // Wild chimps on a road (Gruber and Zuberbuehler 2013, PLOS ONE,
            // video S1) land the hind foot behind the hand and push off with
            // the leg stretched far behind the rump.
            if (!Front) Goal.X-=(ChimpIndex==2?9.:13.)*Walk+4.*Stroll;
            // Pass just inside the hand on the same side.
            Goal.Y+=Side*(Front?1.5:-3.)*FMath::SmoothStep(10.,60.,S)*(1.-Run);
            // Straddle a sharp turn, so that the legs do not cross.
            if (!Front) Goal.Y+=Side*9.*FMath::SmoothStep(1.2,3.2,FMath::Abs(TurnRate))*(1.-Run);
            Goal.X+=FMath::Sin(Lean)*32*Stance;
            Goal.Y-=FMath::Sin(Roll)*46*Stance;
            // Bring both feet well in front of the hips to sit down, so that the
            // knees stand up instead of folding under the rump.
            if (!Front && Western() && Sit>0. && !Moving) Goal.X+=(7.+Side*7.)*(1-Stance)+4.+(17.-Side*5.)*Sprawl;
            const FStride Gait={T,Contact,AdvancePhase,Stride*FMath::Lerp(.55,1.,Stance)*(1-.38*Braking),Stance,Run,Forward,Moving};
            const FStep Step=StepLimb(I,Dt,Gait,Goal,S,Sit>0.);
            Goal=Step.Pad;
            const double LiftArc=Step.Arc;
            if (Front)
            {
                const double Rock=.21*RollOff[I]-.22*Touching[I];
                Grip=Tilt*Bend(Rock)*Twist(-Side*(Native?.18+.16*LiftArc:1.15))*Bend(.38*LiftArc);
                if (Seat>0. || Tall>0.)
                {
                    if (Tall>0.) HangingHand(I,Tall,Goal,Grip);
                    if (Wading>0.) WadingHand(I,Goal,Grip);
                    if (Seat>0.) SeatedHand(I,Seat,Goal,Grip);
                    NestHand(I,Origin(Joint(I,TEXT("upper"))),Goal,Grip);
                    // The hand is off the ground. It steps down from here.
                    Planted[I]=false;
                    Early[I]=true;
                    Swing[I]=.25;
                    LiftFrom[I]=Bound[I]=Actor.TransformPosition(Goal);
                }
            }
            else
            {
                ToeRoll=(.39+.27*Run+.26*Walk)*RollOff[I];
                Grip=Tilt*Twist(-Side*(Native?.02:.12))*Bend((Native?.01:.16)+ToeRoll+.32*LiftArc-.12*Touching[I]);
            }
        }
        // Pivot on the ground beyond what a wrist or ankle can twist.
        if (OnGround && !(Front && (Seat>0. || Tall>0.)))
            Grip=Twist(FMath::DegreesToRadians(FMath::Clamp(FMath::FindDeltaAngleDegrees(Heading,PadYaw[I]),Front?-22.:-30.,Front?22.:30.)))*Grip;
        else PadYaw[I]=Heading;
        if (OnGround && Social.Hand==I && Social.Reach>0.)
        {
            Goal=FMath::Lerp(Goal,Actor.InverseTransformPosition(Social.Pad),Social.Reach);
            Grip=FQuat::Slerp(Grip,Social.Grip,Social.Reach);
            Planted[I]=false;
            Early[I]=true;
            LiftFrom[I]=Bound[I]=Actor.TransformPosition(Goal);
        }
        else if (OnGround && Front && Social.Hand==1-I && Social.Aid>0.)
        {
            Goal=FMath::Lerp(Goal,Actor.InverseTransformPosition(Social.AidPad),Social.Aid);
            Grip=FQuat::Slerp(Grip,Social.AidGrip,Social.Aid);
        }
        Shown[I]=Actor.TransformPosition(Goal);
        if (!Airborne()) AirPad[I]=Goal;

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
        if (OnGround && !(Front && (Seat>0. || Tall>0.)))
        {
            // Lower the whole body once for the most extended supporting
            // limb. Keep a little flexion in reserve on uneven terrain.
            FVector Reach=Origin(A)-Wrist;
            double Reserve=Moving && !Planted[I]?.2:1.5;
            if (!Front) Reserve+=.5*Crouch;
            double MaxLength=(Bind[B]-Bind[A]).Size()+(Bind[End]-Bind[B]).Size()-Reserve;
            double MaxHeight=FMath::Sqrt(FMath::Max(0.,MaxLength*MaxLength-Reach.SizeSquared2D()));
            // A limb takes up weight as it comes down.
            const double Weight=Planted[I]?1.:FMath::SmoothStep(.45,1.,Swing[I]);
            Compression=FMath::Max(Compression,Weight*(Reach.Z-MaxHeight));
        }
    }
    Striding=Moving;
    // Anticipate touchdown with the approaching limb, then release
    // compression progressively instead of popping up at toe-off.
    double TargetCompression=FMath::Min(15.,Compression);
    // The body has weight: it never drops onto a landing in one frame.
    BodyCompression=FMath::Clamp(TargetCompression,BodyCompression-65*Dt,BodyCompression+230*Dt);
    FVector Settle(0,0,-BodyCompression);
    if (Climbing() || Swinging)
    {
        const int Bearers=Swinging?2:4;
        // Project the torso into the region all the supporting limbs can
        // reach. In a traverse, lean towards the trailing grip before its
        // elbow straightens. Never stretch bones to make up the distance.
        FVector Correction=SupportShift*FMath::Exp(-Dt*8.);
        // Begin transferring weight as a reaching limb comes down, before
        // its target locks. A short arm at full extension would otherwise
        // gain the entire torso correction on the frame of contact.
        for (int I=0;I<4;++I)
        {
            if (I>=Bearers || Holds[I].Locked || (I==FreeHand && FreeArm>0.)) continue;
            const auto& L=Limbs[I];
            const FVector ToHold=L.Wrist-Origin(L.A)-Correction;
            const double Arm=(Bind[L.B]-Bind[L.A]).Size()+(Bind[L.End]-Bind[L.B]).Size();
            const double Dist=ToHold.Size();
            const double PlantLoad=1.-FMath::SmoothStep(.015,.65,Holds[I].Reach);
            if (Dist>Arm-2.) Correction+=ToHold*((Dist-Arm+2.)*PlantLoad/Dist);
        }
        for (int Pass=0;Pass<18;++Pass)
        {
            for (int I=0;I<4;++I)
            {
                if (I>=Bearers || !Holds[I].Locked || (I==FreeHand && FreeArm>0.)) continue;
                const auto& L=Limbs[I];
                FVector ToHold=L.Wrist-Origin(L.A)-Correction;
                const double Arm=(Bind[L.B]-Bind[L.A]).Size()+(Bind[L.End]-Bind[L.B]).Size();
                const double Dist=ToHold.Size();
                if (Dist>Arm-2.) Correction+=ToHold*((Dist-Arm+2.)/Dist);
            }
            // Slide along the trunk rather than press the chest into it.
            if (Tree>=0 && !Swinging) Correction.X-=.12*FMath::Max(0.,1.-Pass/12.)*FMath::Max(0.,Correction.X-22.);
        }
        SupportShift=Correction.GetClampedToMaxSize(44.);
        Settle=FMath::Lerp(Settle,SupportShift,Swinging?1.:C);
    }
    else if (C>0. || W>0.) Settle+=SupportShift*FMath::Max(C,W);
    for (FName N:{FName("hips"),FName("lumbar"),FName("thorax"),FName("neck"),FName("head"),FName("clavL"),FName("clavR")})
        Pose[Index(N)].AddToTranslation(Settle);

    // An arm that hangs free goes along with its shoulder.
    if (Climbing() && FreeArm>0.) Limbs[FreeHand].Wrist+=Settle*FMath::SmoothStep(0.,1.,FreeArm);

    for (int I=0;I<4;++I)
    {
        const auto& Limb=Limbs[I];
        const int A=Limb.A,B=Limb.B,End=Limb.End;
        bool Front=I<2;
        FQuat Grip=Limb.Grip;
        FVector Root=Origin(A), AB=Bind[B]-Bind[A], BC=Bind[End]-Bind[B];
        FVector Ray=Limb.Wrist-Root;
        // In a nest the body moves while the feet stand. They stay ahead of
        // the hips and below them, or the knees would fold the other way.
        if (!Front && NestAt!=INDEX_NONE)
        {
            Ray.X=FMath::Lerp(Ray.X,FMath::Max(Ray.X,17.*BodyScale),Seat);
            Ray.Z=FMath::Lerp(Ray.Z,FMath::Min(Ray.Z,-8.*BodyScale),Seat);
        }
        Overreach[I]=Ray.Size()-(AB.Size()+BC.Size()-.1);
        double Len=FMath::Clamp(Ray.Size(),FMath::Abs(AB.Size()-BC.Size())+.1,AB.Size()+BC.Size()-.1);
        FVector Dir=Ray.GetSafeNormal(UE_SMALL_NUMBER,-FVector::UpVector);
        double Side=I%2 ? -1 : 1;
        // Keep elbows below and outside a high grip, and let the knees
        // splay beside the trunk instead of intersecting the bark.
        FVector Pole=FMath::Lerp(FVector(Front?-1:1,Side*(Front?.18:.14),0),
            Front?FMath::Lerp(FVector(-.45,Side*.5,-1.25),FVector(-.3,Side*.8,-.95),FMath::SmoothStep(.6,1.,Dir.Z)):
                FMath::Lerp(FVector(.1,Side*.62,1.),FVector(.55,Side*.8,.2),FMath::SmoothStep(.45,.95,-Dir.Z)),C);
        // The elbow of an arm that hangs free points back.
        if (I==FreeHand && FreeArm>0.) Pole=FMath::Lerp(Pole,FVector(-1.,Side*.7,0),FMath::SmoothStep(0.,.6,FreeArm)*C);
        Pole=FMath::Lerp(Pole,Front?FVector(-.55,Side*1.1,-.35):FVector(1.,Side*.30,.25),W);
        // In the water the elbows stay high and wide, and the knees open.
        Pole=FMath::Lerp(Pole,Front?FVector(-.6,Side*.9,-.12):FVector(.8,Side*.75,.1),SwimBlend);
        // Seated knees point up and out, whichever foot is further ahead,
        // and the elbows hang beside the ribs.
        Pole=FMath::Lerp(Pole,Front?FVector(-.42,Side*.42,-.85):FVector(.7,Side*.2,.85),Seat);
        if (Front) Pole=FMath::Lerp(Pole,I==0?FVector(.1,Side,-.3):FVector(-.5,Side*.3,-.5),Lying);
        Pole=(Pole-Dir*(Pole|Dir)).GetSafeNormal(UE_SMALL_NUMBER,FVector::RightVector);
        double Mid=(AB.SizeSquared()-BC.SizeSquared()+Len*Len)/(2*Len);
        const double Out=FMath::Sqrt(FMath::Max(0.,AB.SizeSquared()-Mid*Mid));
        // They swing over to a new side of the limb, never jump there.
        if (C>.01 && Dt>0.)
        {
            if (!BendWay[I].IsZero()) Pole=FMath::Lerp(BendWay[I],Pole,1.-FMath::Exp(-Dt*15.));
            Pole=(Pole-Dir*(Pole|Dir)).GetSafeNormal(UE_SMALL_NUMBER,FVector::RightVector);
        }
        // Turn an elbow or a knee that would press into the trunk aside.
        for (int Pass=0;Pass<4 && C>.01 && Tree>=0 && Out>1.;++Pass)
        {
            const FVector From=Actor.TransformPosition(Root+Dir*Mid+Pole*Out)-Valley->Trees[Tree].Base;
            const FVector Clear=From.GetSafeNormal2D();
            const double Short=(Valley->BarkRadius(Tree,Clear,From.Z+Valley->Trees[Tree].Base.Z)-From.Size2D())/BodyScale+(Front?6.5:7.5);
            if (Short<=0.) break;
            FVector Away=Actor.InverseTransformVectorNoScale(Clear)+FVector(0,Side*.55,0);
            Away-=Dir*(Away|Dir);
            Pole=(Pole+Away*(1.2*C*Short/Out)).GetSafeNormal(UE_SMALL_NUMBER,Pole);
        }
        if (C>.01 && Dt>0. && !BendWay[I].IsZero())
        {
            // Rather brush the bark for a moment than snap across.
            const FVector Was=(BendWay[I]-Dir*(BendWay[I]|Dir)).GetSafeNormal(UE_SMALL_NUMBER,Pole);
            const double Angle=FMath::Acos(FMath::Clamp(Was|Pole,-1.,1.)), Most=14.*Dt;
            if (Angle>Most) Pole=FQuat(Dir,((Was^Pole)|Dir)<0.?-Most:Most).RotateVector(Was);
        }
        BendWay[I]=C>.01?Pole:FVector::ZeroVector;
        FVector Elbow=Root+Dir*Mid+Pole*Out;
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
            else if (N==Jaw) Q=Q*Bend(-.05+Social.Mouth+.46*Yawn+Effort*(.10+.05*FMath::Sin(Clock*8.2)));
            else if (N==EyeL || N==EyeR) Q=Q*Fixation;
            else if (N==UpperL || N==UpperR) Q=Q*Bend(UpperArc*Blink+(.31*EyePitch+Relax+.55*UpperArc*Yawn)*(1.-Blink));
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
            const double Reach=FMath::Max(Holds[D%2].Reach,D%2==FreeHand?FreeArm:0.);
            const int Base=Index(Digit[0]),Middle=Index(Digit[1]),Tip=Index(Digit[2]);
            const FQuat Palm=Pose[Ref.GetParentIndex(Base)].GetRotation();
            const bool Thumb=D>=8;
            const double Curl=(.48+.025*(D/2))*Ground;
            const FVector* Pad=FingerPads.Find(Tip);
            // A hand that pulls the body up onto a limb hooks on its own.
            const double Hook=HaulLeft>0.?HaulGrip(D%2):Swinging?HangGrip(D%2):FMath::Max(C,NestGrip(D%2));
            if ((Tree>=0 || HaulLeft>0. || Swinging || NestAt!=INDEX_NONE || (!Climbing() && ClimbTransition>0.)) && Hook>0. && Pad)
            {
                // Hook the fingers: the middle joints stand off the bark, bent
                // sharply, and the tips press in.
                const double Proximal=Thumb?0.:(-1.50-.12*Reach)*Hook;
                const double Medial=Thumb?0.:(-2.25-.14*Reach)*Hook;
                const double Distal=Thumb?0.:(-2.20-.19*Reach)*Hook+Curl;
                // The socket lies on the skin of the terminal pad. Rotate
                // the entire finger about its base, retaining its joint
                // angles. Keep a soft limit on wrapping around sharp flutes.
                const FVector Arm=Bend(Proximal).RotateVector(Bind[Middle]-Bind[Base])+
                    Bend(Medial).RotateVector(Bind[Tip]-Bind[Middle])+Bend(Distal).RotateVector(*Pad);
                const FVector Root=Origin(Base);
                const double Touch=FMath::SmoothStep(.79,.998,Hook)*(1.-FMath::SmoothStep(0.,.62,Reach));
                // Spread the fingers a little over the bark.
                const FQuat Fan=Palm*FQuat((Arm^FVector::RightVector).GetSafeNormal(),Thumb?0.:(D%2?-1.:1.)*.085*(D/2-1.5)*Hook);
                double Flex=0.;
                if (Tree>=0 && Touch>0.)
                {
                    const FVector Centre=Valley->Trees[Tree].Base;
                    const double Length=FMath::Max(5.,FMath::Abs(Arm.Z)*.90);
                    for (int Pass=0;Pass<6;++Pass)
                    {
                        const FVector Pt=Actor.TransformPosition(Root+(Fan*Bend(Flex)).RotateVector(Arm));
                        const FVector Relative=Pt-Centre;
                        const double R=Valley->BarkRadius(Tree,Relative.GetSafeNormal2D(),Pt.Z);
                        const double Free=(Relative.Size2D()-R)/BodyScale-16.*Reach;
                        Flex=FMath::Clamp(Flex+Free/Length,-.45,.50);
                    }
                }
                Child(Base,Fan*Bend(Proximal+Flex*Touch));
                Child(Middle,Fan*Bend(Medial+Flex*Touch));
                Child(Tip,Fan*Bend(Distal+Flex*Touch));
            }
            else if (!Thumb)
            {
                const double Open=FMath::Min(1.,.23*(Social.Hand==D%2?Social.Reach:Social.Hand>=0?Social.Aid:0.)+SwimBlend+(.73+.23*Reach)*Hook);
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
                double LiftOff,Touch,Droop=.25,Rest=0.;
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
                    LiftOff=FMath::Max(0.,(Centre.Z-Footing(Centre))/BodyScale);
                    // A standing chimp rests every toe on the soil, also where
                    // the ground falls away under the ball of the foot.
                    const double Settled=1.-FMath::SmoothStep(4.,38.,Speed.Size2D());
                    Touch=Ground*(1.-FMath::SmoothStep(.15+4.*Settled,4.+5.*Settled,LiftOff));
                    LiftOff*=1.-Settled;
                    Droop+=.45*Settled;
                    Rest=Settled;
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
                    else Gap=Pt.Z-Footing(Pt);
                    Flex=FMath::Clamp(Flex+(Gap/BodyScale-LiftOff)/Length,-.25,Droop);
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
                            Lay+=((Pt.Z-Footing(Pt))/BodyScale-Above[J])/Reach;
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
    // The flesh follows the finished pose and moves none of its bones.
    UpdateMuscles(Dt);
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
