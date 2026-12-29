#include "PrimalPawn.h"
#include "PrimalForest.h"

using EMove = EPrimalMotion;

#include "PrimalLimbs.inl"
#include "PrimalSwing.inl"
#include "PrimalLeap.inl"
#include "PrimalNest.inl"
#include "PrimalView.inl"

void APrimalPawn::ResetPlayer()
{
    Pos=Valley->Spawn;
    Focus=Pos+FVector(0,0,80*BodyScale);
    Heading=Yaw=Time=Phase=Lift=Cooldown=Recovery=Landing=BodyCompression=Gallop=Bank=PreviousSpeed=Braking=0;
    // High enough to see the low-hung head over the shoulders while walking.
    Pitch=24;
    Boom=Zoom=389;
    Energy=1;
    ClimbAxis=ClimbTravel=FVector2D::ZeroVector;
    WasClimbing=false;
    Boulder=0;
    ClimbPhase=ClimbPower=ClimbTransition=0; HoldCount=0;
    Wading=Coil=Slide=MountLeft=Jolt=JoltSpeed=Cling=FreeArm=PushOff=Effort=0;
    SwimTransition=SwimDrive=Ashore=ShakePower=0;
    ShakeTime=ShakeLength;
    WasSwimming=ShakeDue=false;
    Fly=Tired=false;
    LimbUnderfoot=LeftLimb=INDEX_NONE;
    HaulLeft=Orbit=OrbitUp=LookYaw=Lowered=PassRoll=0;
    PassTree=INDEX_NONE;
    HangTurn=FlingLeft=HangBlend=HangShift=HangTwist=HangDuck=HangReach=0;
    CatchGoal=LetGoOf=LeapFrom=LeapGoal=INDEX_NONE;
    HangHolds=0;
    ClimbRoom=1;
    ClimbStuck=ClimbSide=0;
    JumpWait=StepUp=0;
    LeapTree=OnwardLimb=INDEX_NONE;
    OnwardLeap=false;
    Leaping=CarryOut=false;
    NestAt=NestLeft=NestStep=INDEX_NONE;
    NestPress=NestSettled=false;
    NestEffort=NestTurn=NestReach[0]=NestReach[1]=0;
    Speed=Outward=FVector::ZeroVector;
    Tree=-1;
    Mode=EMove::Idle;
    Bucket=APrimalForest::Cell(Pos);
    Valley->Query(Pos,Nearby);
    ClimbBlend=SwimBlend=AirBlend=Roll=Lean=0;
    LastWake=-10;
    WakeCount=0;
    ResetCoat();
    for (bool& P:Planted) P=false;
    WasGrounded=false;
    Surge=LastAlong=TurnRate=LastHeading=Dip=DipSpeed=AirTime=AirLift=AirPitch=Still=Sit=Scratch=ChestScratch=Yawn=Upright=Extended=LeadSide=Slant=0;
    SlantGoal=1;
    Curious=false;
    StepCount=0;
    Advance(1./60,FVector::ZeroVector,false,false);
    Camera(1);
}

// Spring from the ground, or out of a jump, onto the trunk just chosen. A
// running start carries the body further up.
void APrimalPawn::Mount(bool Run)
{
    const auto& T=Valley->Trees[Tree];
    const double Pace=FMath::SmoothStep(165.,520.,Speed.Size2D());
    MountTime=MountLeft=FMath::Lerp(.44,.36,Pace);
    // From a walk it first takes hold with both hands and bends its legs.
    MountWind=1-Pace;
    MountRise=FMath::Clamp((35.+(Run?46.:20.)*Pace)*BodyScale+.09*FMath::Max(0.,Lift),0.,FMath::Max(0.,T.Base.Z+T.Height-Pos.Z-20.));
    MountZ=Pos.Z;
    MountGap=(Pos-T.Base).Size2D();
    const FTransform Actor=GetActorTransform();
    MountFeet[0]=Actor.TransformPosition(Pose[Id.FindChecked(TEXT("footL"))].GetLocation());
    MountFeet[1]=Actor.TransformPosition(Pose[Id.FindChecked(TEXT("footR"))].GetLocation());
    // Without a run-up it hangs back from its hands with bent legs, and then
    // springs. Wild chimpanzees filmed at Gombe do this in half a second.
    CoilTime=Pace<.35?.08:1;
    JoltSpeed=0;
}

void APrimalPawn::Release(double Up)
{
    // Both feet drive off the bark before they leave it.
    if (Mode==EMove::Climb)
    {
        PushOff=1;
        for (int I=0;I<2;++I) PushPoint[I]=Holds[I+2].Point;
    }
    MountLeft=0;
    Mode=EMove::Jump;
    Tree=-1;
    Cooldown=.43;
    Lift=Up;
    Speed=Outward*260;
}

void APrimalPawn::Advance(double Dt,FVector Stick,bool Run,bool Jump,bool Grab,bool Hold)
{
    const FVector Start=Pos;
    if (Bucket!=APrimalForest::Cell(Pos))
    {
        Bucket=APrimalForest::Cell(Pos);
        Valley->Query(Pos,Nearby);
    }
    auto Blend=[Dt](double Rate){return 1-FMath::Exp(-Dt*Rate);};
    auto Turn=[&](FVector Dir,double Rate)
    {
        Heading+=FMath::FindDeltaAngleDegrees(Heading,Dir.Rotation().Yaw)*Blend(Rate);
    };
    Stick=Stick.GetClampedToMaxSize(1);
    NestWork(Dt,Stick,Jump,Grab);
    FVector Wish=Stick.RotateAngleAxis(Yaw,FVector::UpVector);
    StepUp=LimbUnderfoot==INDEX_NONE || Airborne()?0.:StepUp*FMath::Exp(-9.*Dt);
    if (HaulLeft<=0) FindPerch();
    if (Airborne() && HaulLeft<=0 && !Valley->Limbs.IsEmpty())
    {
        CatchLeft-=Dt;
        // The hands save a leap that comes down short.
        const bool Short=Leaping && LeapGoal!=INDEX_NONE && Lift<0 && Pos.Z<LeapAim.Z-14.*BodyScale;
        if (CatchLimb(Short || Grab || (Hold && !(Leaping && (LeapGoal!=INDEX_NONE || LeapTree!=INDEX_NONE))))) Jump=Grab=false;
    }
    else if (Grab && LimbUnderfoot!=INDEX_NONE && !Airborne()) { StartTurnover(false); Jump=Grab=false; }
    // A little early still counts.
    JumpWait=Jump && Leaping?.28:FMath::Max(0.,JumpWait-Dt);
    if (JumpWait>0 && LimbUnderfoot!=INDEX_NONE && !Airborne()) { Jump=true; JumpWait=0; }
    StickWay=Wish;
    if (LimbUnderfoot!=INDEX_NONE && !Airborne() && !Hanging())
    {
        if (Jump) Jump=!LeapFromLimb(Wish);
        else if (!StartPass(Wish)) Wish=AlongLimb(Wish,Dt);
    }
    const FVector G=FootingSlope(Pos);
    const FVector Hill=G.GetSafeNormal();
    const double Slope=G.Size();
    StandOnRocks(Dt);
    const double H=Ride(), Level=Valley->River(Pos);
    // Use the height of the selected animal. A juvenile is already under
    // water by the time an adult can no longer wade. A small hysteresis
    // keeps the animation stable along shallow banks.
    const double FloatDepth=(ChimpIndex==2?69.:76.)*BodyScale;
    const double WadeLimit=FloatDepth+8.*BodyScale;
    const double StandDepth=FloatDepth-2.*BodyScale;
    ClimbTravel=FVector2D::ZeroVector;
    Recovery=FMath::Max(0.,Recovery-Dt);
    Landing=FMath::Max(0.,Landing-3.1*Dt);
    Cooldown=FMath::Max(0.,Cooldown-Dt);
    if (Recovery>0 && !Climbing()) Jump=false;
    if (!Airborne() && Mode!=EMove::Climb && !Hanging())
    {
        if (Level-H>(Mode==EMove::Swim?StandDepth:WadeLimit)) Mode=EMove::Swim;
        else if (Mode==EMove::Swim) { Mode=EMove::Idle; Pos.Z=H; Lift=0; }
    }
    if (!Climbing() && !Hanging() && Mode!=EMove::Swim && !Jump && Cooldown<=0 && (!Wish.IsZero() || (Airborne() && !Valley->Limbs.IsEmpty())))
    {
        double Best=1.e9;
        for (int I:Nearby)
        {
            auto& T=Valley->Trees[I];
            FVector Gap=Pos-T.Base;
            if (Gap.Z < -60 || Gap.Z>T.Height-10) continue;
            Gap.Z=0;
            double D=Gap.Size();
            // Out of the air it takes hold of any trunk that it flies into.
            const bool Into=I==LeapTree || (Airborne() && Pos.Z-Valley->HeightAt(Pos)>250. && D<T.Radius+66.*BodyScale && (Speed|Gap)<0.);
            if (D<1 || D>T.Radius+92 || D>=Best || (!Into && (Wish|Gap)>-.5*D)) continue;
            Tree=I;
            Outward=Gap/D;
            Best=D;
        }
        if (Tree>=0) { LeftLimb=LimbUnderfoot; OnwardLimb=INDEX_NONE; OnwardLeap=false; if (LeftLimb!=INDEX_NONE) LookBeyond(StickWay); LimbUnderfoot=INDEX_NONE; Leaping=CarryOut=false; Mount(Run); Mode=EMove::Climb; Speed=FVector::ZeroVector; Lift=0; }
    }
    if (Mode==EMove::Rock && (Slope<.84 || Tired)) { Mode=EMove::Idle; Cooldown=.35; }
    if (!Airborne() && !Hanging() && Mode!=EMove::Swim && Tree<0 && Slope>1.19 &&
        (Wish|Hill)>.55 && Cooldown<=0 && !Tired) Mode=EMove::Rock;
    // Around a limb overhead, or off the bark and onto one.
    double Edgeways=0;
    ClimbRoom=1;
    if (Mode==EMove::Climb && (OnwardLimb!=INDEX_NONE || OnwardLeap)) Stick=RoundTrunk(Stick);
    if (Mode==EMove::Climb) StepOntoLimb(Run && Stick.X<-.5?0.:Stick.X,Edgeways);
    // Where limbs stand all round the trunk it squeezes up between them.
    ClimbStuck=ClimbRoom<.5?FMath::Min(ClimbStuck+Dt,2.):FMath::Max(0.,ClimbStuck-.5*Dt);
    if (ClimbStuck>1.4) { ClimbRoom=1; Edgeways=0; }
    if (Mode==EMove::Climb)
    {
        const auto& T=Valley->Trees[Tree];
        double R=T.Radius+35*BodyScale;
        const bool Fast=Run && !Tired;
        const bool Mounting=MountLeft>0;
        // The body hangs almost still while the next arm reaches up. Then
        // the pull of that arm and the push of the other leg heave it up.
        // Going down, the body drops below one planted hand until that arm is
        // straight, then is caught by the other (Hockings et al. 2007, video S1).
        const double Pulse=1+(Stick.X<0?.62:.72*(1-.8*FMath::Abs(Stick.Y)))*ClimbPower*FMath::Sin(4*PI*(ClimbPhase-(Stick.X<0?.02:.0)));
        ClimbPace=Pulse;
        CoilTime+=Dt;
        Coil=FMath::SmoothStep(.10,.30,CoilTime)*(1-FMath::SmoothStep(.46,.68,CoilTime));
        const double Spring=1-.72*Coil+.55*FMath::SmoothStep(.46,.60,CoilTime)*(1-FMath::SmoothStep(.70,1.,CoilTime));
        const double Step=Mounting?0:Dt*BodyScale*(Tired?.58:1)*Spring;
        // Going down in a hurry, a chimp lets itself slide like a firefighter
        // on a pole, and brakes with its hands and feet on the bark.
        const bool Drop=Fast && !Mounting && Stick.X<-.5 && FMath::Abs(Stick.Y)<.4 && Pos.Z-Valley->HeightAt(Pos)>45*BodyScale;
        Slide+=((Drop?1.:0.)-Slide)*Blend(Drop?5:9);
        if (!Drop && Slide<.01) Slide=0;
        double Up=Stick.X*(Fast?220:144)*Step*Pulse*(Stick.X>0?ClimbRoom:1.), Across=(Edgeways!=0?-Edgeways*FMath::Abs(Stick.X):Stick.Y)*(Fast?150:132)*Step;
        Outward=Outward.RotateAngleAxis(-FMath::RadiansToDegrees(Across/R),FVector::UpVector);
        double Gap=FMath::Lerp((Start-T.Base).Size2D(),R,Blend(16)), Rise=Start.Z+Up;
        if (Mounting)
        {
            MountLeft=FMath::Max(0.,MountLeft-Dt);
            const double Leap=1-MountLeft/MountTime;
            Gap=FMath::Lerp(MountGap,R,FMath::SmoothStep(0.,1-.3*MountWind,Leap));
            const double Push=FMath::Clamp((Leap-.5*MountWind)/(1-.5*MountWind),0.,1.);
            Rise=MountZ+MountRise*FMath::Lerp(1-FMath::Square(1-Push),Push*Push,MountWind);
            if (MountLeft<=0) JoltSpeed-=(85+.8*MountRise/BodyScale)*(1-.8*MountWind);
        }
        if (Drop) Rise=Start.Z-FMath::Lerp(170.,390.,Slide)*Dt*BodyScale;
        Pos=T.Base+Outward*Gap;
        // Rocks at the foot of the trunk count, as they do on the ground.
        double Floor=Ride();
        Pos.Z=FMath::Max(Rise,Floor);
        Turn(-Outward,24);
        SlideStep=Drop?Pos.Z-Start.Z:0;
        ClimbTravel=Mounting || Drop?FVector2D::ZeroVector:FVector2D(Pos.Z-Start.Z,Across*T.Radius/R);
        Energy-=Dt*(Stick.IsZero()?.015:Fast?.1:.065);
        if (Jump)
        {
            // High up with nothing to leap to, it springs further up the bark.
            const bool High=!Valley->Limbs.IsEmpty() && Pos.Z-Valley->HeightAt(Pos)>380.;
            if (!LeapFromTrunk(Stick)) { if (!High) Release(320); else if (!Mounting) Mount(Run); }
        }
        else if (Pos.Z>=T.Base.Z+T.Height)
        {
            // It stays on a giant, below the crown.
            if (T.Height>900. && !Valley->Limbs.IsEmpty()) Pos.Z=T.Base.Z+T.Height-1.;
            else { Release(400); Speed=Outward*180; }
        }
        else if (Up<0 && Pos.Z<=Floor+5) { Tree=-1; Cooldown=.3; Mode=EMove::Idle; Pos.Z=Floor; }
    }
    else if (HaulLeft>0) Haul(Dt);
    else if (Hanging()) HangSwing(Dt,Wish,Run,Jump,Grab);
    else if (Mode==EMove::Rock)
    {
        Outward=-Hill;
        if (Jump) Release(320);
        else
        {
            Pos+=(Hill*Stick.X/FMath::Sqrt(1+G.SizeSquared())+(FVector::UpVector^Hill)*Stick.Y)*160*Dt;
            Pos.Z=Valley->HeightAt(Pos);
            Heading=Hill.Rotation().Yaw;
            Speed=FVector::ZeroVector;
            ClimbTravel=FVector2D(Stick.X*160*Dt,Stick.Y*160*Dt);
            Energy-=Dt*(Stick.IsZero()?.05:.22);
        }
    }
    else
    {
        if (Mode==EMove::Swim)
        {
            // Glide between strokes. Each arm pulls once in a cycle.
            Speed=FMath::Lerp(Speed,Wish*(250*(1+.24*FMath::Sin(4*PI*(Phase-.02)))),Blend(2.4));
            // Sample under the chest as well as the pelvis. On the rising
            // side of a wave or sloped section of river the face reaches
            // higher water before the root of the skeleton does.
            const FVector Forward=FRotator(0,Heading,0).Vector();
            const double Front=Valley->River(Pos+Forward*(51.*BodyScale));
            const double Surface=Level+FMath::Clamp(Front-Level,0.,16.*BodyScale);
            Pos.Z=FMath::Lerp(Pos.Z,Surface-FloatDepth,Blend(11));
            Energy-=Dt*.03;
        }
        else if (Airborne() || Jump)
        {
            if (!Airborne()) Lift=450;
            // A leap to a limb is aimed already. If it brushes past something on
            // the way, it still comes down where it was going.
            if (Leaping && LeapGoal!=INDEX_NONE)
            {
                if (LeapLeft>.06) Speed=(FVector(LeapAim.X-Pos.X,LeapAim.Y-Pos.Y,0)/LeapLeft).GetClampedToMaxSize(1.25*Speed.Size2D()+20.);
                LeapLeft-=Dt;
            }
            if (!Leaping) Speed=(Speed+Wish*600*Dt).GetClampedToMaxSize(FMath::Max(400.,Speed.Size()));
            Lift-=1800*Dt;
            Pos.Z+=Lift*Dt;
            Mode=Lift>0?EMove::Jump:EMove::Fall;
        }
        else
        {
            bool Sprint=Run && !Tired && !Stick.IsZero() && Recovery<=0;
            // Turn the body first. A chimp slows into a sharp turn and swings
            // its shoulders round before it picks up speed again.
            const double Aside=Wish.IsZero()?0.:FMath::FindDeltaAngleDegrees(Heading,Wish.Rotation().Yaw);
            const double Facing=FMath::Lerp(.22,1.,FMath::SmoothStep(-.15,.85,FMath::Cos(FMath::DegreesToRadians(Aside))));
            // The length of the stick sets the pace: from a stroll to a
            // brisk walk, or from an easy canter to a flat-out gallop.
            const double Tilt=Stick.Size(), Fastest=ChimpIndex==2?455.:585.;
            const double Pace=Sprint?FMath::Lerp(.58*Fastest,Fastest,FMath::SmoothStep(.15,1.,Tilt)):(LimbUnderfoot!=INDEX_NONE && LimbGoal==INDEX_NONE?205.:165.)*Tilt;
            FVector Goal=Wish.GetSafeNormal()*Pace*Facing*(1-.72*FMath::SmoothStep(.57,1.17,Slope)*FMath::Max(0.,Wish|Hill));
            double Rate=Goal.Size()<Speed.Size()?8:(Sprint?3.8:5.5);
            if (Recovery>0) Rate*=.3;
            if (Slope>1.19) { Goal-=Hill*FMath::Max(0.,Goal|Hill); Rate*=.25; }
            // Build up through the canter instead of leaping to top speed.
            const FVector Gain=(Goal-Speed)*Blend(Rate);
            Speed+=Goal.Size()>Speed.Size()?Gain.GetClampedToMaxSize(690.*Dt):Gain;
            if (Slope>1.19) Speed=(Speed-Hill*1200*FMath::Sin(FMath::Atan(Slope))*Dt).GetClampedToMaxSize(1000);
            // In the canopy it can keep running for much longer.
            Energy+=Dt*(Sprint?LimbUnderfoot==INDEX_NONE?-.16:-.05:.13);
            Mode=Speed.Size()>12?(Sprint?EMove::Sprint:EMove::Walk):EMove::Idle;
        }
        Pos+=Speed*Dt;
        if (LimbUnderfoot!=INDEX_NONE && !Airborne()) KeepBalance(Wish,Dt);
        for (int I:Nearby)
        {
            auto& T=Valley->Trees[I];
            FVector Gap=Pos-T.Base;
            if (Gap.Z>T.Height) continue;
            Gap.Z=0;
            double D=Gap.Size(), R=T.Radius+32*BodyScale;
            if (D<R) Pos+=Gap.GetSafeNormal()*(R-D);
        }
        if (Airborne() || Mode==EMove::Swim) { if (Speed.Size()>12) Turn(Speed,Mode==EMove::Swim?3.6:12); }
        else if (!Wish.IsZero() || Speed.Size()>12)
        {
            const double Away=FMath::FindDeltaAngleDegrees(Heading,(Wish.IsZero()?Speed:Wish).Rotation().Yaw);
            const double Most=Dt*FMath::Lerp(205.,235.,FMath::SmoothStep(165.,500.,Speed.Size()));
            // Turn on the spot over the hind feet, with the hands stepping round.
            const double Swivel=Western()?16.*BodyScale*(1.-FMath::SmoothStep(90.,330.,Speed.Size())):0.;
            Pos-=FRotator(0,Heading,0).Vector()*Swivel;
            Heading+=FMath::Clamp(Away*Blend(9),-Most,Most);
            Pos+=FRotator(0,Heading,0).Vector()*Swivel;
        }
        double Floor=Ride(), Water=Valley->River(Pos);
        if (!Airborne()) { Leaping=false; LeapTree=INDEX_NONE; }
        if (Mode!=EMove::Swim)
        {
            if (Water-Floor>WadeLimit && Pos.Z<Water) { Mode=EMove::Swim; Speed*=.4; Lift=0; }
            else if (Airborne())
            {
                if (Pos.Z<=Floor && Lift<=0)
                {
                    Pos.Z=Floor;
                    Landing=FMath::Clamp(-Lift/1100,0.,1.);
                    if (LimbUnderfoot!=INDEX_NONE)
                    {
                        // The speed goes on along the limb, whichever way the
                        // stick or else the flight points.
                        const auto On=Valley->OnLimb(LimbUnderfoot,Pos);
                        const double Pace=Speed.Size2D(), Meant=Wish|On.Along, Flown=(Speed|On.Along)/FMath::Max(1.,Pace);
                        const bool Going=FMath::Abs(Meant)>.12;
                        const double Kept=Going?FMath::Max(.6,FMath::Abs(Flown))*FMath::Min(1.,Wish.Size()):.3*FMath::Abs(Flown);
                        Speed=On.Along*(Pace*Kept*(1.-.3*Landing)*((Going?Meant:Flown)<0.?-1.:1.));
                        if (Lift<-900) Recovery=.25*FMath::Clamp((-Lift-900)/500,0.,1.);
                    }
                    else if (Lift < -500)
                    {
                        double Impact=FMath::Clamp((-Lift-500)/800,0.,1.);
                        Recovery=.2+.4*Impact;
                        Speed*=.85-.5*Impact;
                    }
                    Lift=0;
                    Mode=EMove::Idle;
                }
            }
            else if (Pos.Z-Floor>31.+FMath::Abs(StepUp)) Mode=EMove::Fall;
            else Pos.Z=Floor+StepUp;
        }
        // Limit the initial dip on steep entries and after switching from
        // a larger character in deep water.
        if (Mode==EMove::Swim)
            Pos.Z=FMath::Max3(Pos.Z,Floor,Water-WadeLimit);
    }
    Pos.X=FMath::Clamp(Pos.X,-19000.,19000.);
    Pos.Y=FMath::Clamp(Pos.Y,-19000.,19000.);
    Energy=FMath::Clamp(Energy,0.,1.);
    if (Energy<=0) Tired=true;
    else if (Energy>=.15) Tired=false;
    SetActorLocationAndRotation(Pos,FRotator(0,Heading,0));
    Animate(Dt,(Pos-Start).Size2D());
    UpdateCoat(Dt);
}
