// Animation on the ground and in a jump: where each hand and foot stands,
// how the body answers to speed, turns and landings, and what a chimp does
// when it is left alone. Included by PrimalPose.cpp after Bend() and Twist().

// A repeatable number from 0 to 1, so that a scene plays the same way twice.
double APrimalPawn::Chance(int Seed)
{
    uint32 H=uint32(Seed)*2654435761u;
    H=(H^(H>>15))*2246822519u;
    H^=H>>13;
    return (H&0xffff)/65535.;
}

// The resting track of a pad in the unscaled local frame, before the tilt.
FVector APrimalPawn::RestTrack(int I,double Rest,double Run) const
{
    const bool Front=I<2;
    const double Side=I%2?-1.:1.;
    auto Joint=[&](const TCHAR* L,const TCHAR* R){ return Bind[Id.FindChecked(I%2?R:L)].X; };
    if (Western())
        // Stagger the hands around each rig's own shoulder line.
        // Aim the ball of each foot ahead of its hip socket.
        return Front?FVector(Joint(TEXT("upperL"),TEXT("upperR"))+9+Rest*(12+Side*7)+Run*3,Side*(32-5*Rest),1.2):
            FVector(Joint(TEXT("thighL"),TEXT("thighR"))+16-Rest*Side*7+Run*2,Side*(20+2*Rest),1.2);
    // Leave a separate outside lane for the swinging hand when the
    // same-side foot overtakes it under the belly.
    return Front?FVector(23+Rest*(8+Side*8)+Run*7,Side*(33-6*Rest),1.2):
        FVector(-29-Rest*(3+Side*7)+Run*2,Side*(18+1.5*Rest),1.2);
}

// Follow acceleration, turning and impacts of the whole body, and pick
// what the animal does with a quiet moment.
void APrimalPawn::GroundState(double Dt,bool OnGround)
{
    if (Dt<=0.) return;
    const double Ease=1.-FMath::Exp(-Dt*9.);
    const double Along=Speed|GetActorForwardVector();
    const double Push=OnGround?FMath::Clamp((Along-LastAlong)/Dt/1900.,-1.5,1.):0.;
    Surge+=(Push-Surge)*Ease;
    LastAlong=Along;
    const double Turned=FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(LastHeading,Heading))/Dt;
    TurnRate+=((OnGround?FMath::Clamp(Turned,-4.5,4.5):0.)-TurnRate)*Ease;
    LastHeading=Heading;

    AirPitch+=((Airborne()?FMath::Clamp(-Lift*.00085,-.36,.30):0.)-AirPitch)*(1.-FMath::Exp(-Dt*13.));

    // The limbs catch the body like a damped spring. A harder landing
    // sinks further, and the chimp rises a little too far before it settles.
    if (Airborne()) { AirTime+=Dt; AirLift=Lift; }
    else
    {
        if (AirTime>.05 && OnGround) DipSpeed+=.52*FMath::Clamp(-AirLift,0.,900.);
        AirTime=0.;
    }
    for (int I=0;I<2;++I)
    {
        DipSpeed+=(-150.*Dip-14.*DipSpeed)*Dt*.5;
        Dip=FMath::Clamp(Dip+DipSpeed*Dt*.5,-3.,27.);
    }

    const bool Quiet=OnGround && Speed.Size()<12. && Recovery<=0. && (!Review || RestInReview);
    Still=Quiet?Still+Dt:0.;
    // Sit down only on ground that is fairly level and dry.
    const bool Seat=Western() && FootingSlope(Pos).Size()<.42 && Valley->River(Pos)<Pos.Z;
    const double Patience=ChimpIndex==2?4.5:6.5;
    const bool Nesting=NestAt!=INDEX_NONE && NestSettled;
    if (Nesting && NestStep!=INDEX_NONE) Still=FMath::Min(Still,Patience);
    const double Wanted=((Still>Patience || Social.Sit) && !Social.Stand && Seat) || Nesting?1.:0.;
    Sit=FMath::Clamp(Sit+Dt*(Wanted>0.?Nesting?1.25:.85:-1.9),0.,1.);
    // Now and then rise onto two legs first, for a look over the plants.
    if (Still<=0.) Curious=Chance(StepCount*3+ChimpIndex)<.45;
    const double Tall=Seat && NestAt==INDEX_NONE && !Social.Sit && (Social.Stand || (Curious && Still>.22*Patience && Still<.74*Patience))?1.:0.;
    Upright=FMath::Clamp(Upright+Dt*(Tall>0.?1.5:Quiet?-1.3:-2.6),0.,1.);
    // Once seated, scratch the other arm now and then.
    const double Seated=FMath::Max(0.,Still-Patience-2.4);
    const double Beat=FMath::Fmod(Seated,9.5);
    // An itchy arm, a yawn, then an itchy chest.
    const int Habit=int(Seated/9.5)%3;
    const double Busy=(Social.Idle || !Social.Sit) && Sit>=1.?FMath::SmoothStep(3.,3.7,Beat)*(1.-FMath::SmoothStep(6.1,6.9,Beat)):0.;
    const double Settling=1.-FMath::Exp(-Dt*(Sit<1.?20.:9.));
    Scratch+=((Habit==1?0.:Busy)-Scratch)*Settling;
    if (Scratch<.02) ChestScratch=Habit==2?1.:0.;
    const double Gape=(Social.Idle || !Social.Sit) && Habit==1 && Sit>=1.?FMath::SmoothStep(3.,4.3,Beat)*(1.-FMath::SmoothStep(5.3,6.,Beat)):0.;
    Yawn+=(Gape-Yawn)*Settling;
}

// The body rides at the average height of the rocks under it, and comes up
// and goes down smoothly.
void APrimalPawn::StandOnRocks(double Dt)
{
    if (LimbUnderfoot!=INDEX_NONE) { Boulder=0; return; }
    double Mean=0;
    for (int I=0;I<9;++I)
    {
        const FVector Beside=I?FRotator(0,Heading+45.*I,0).Vector()*(30.*BodyScale):FVector::ZeroVector;
        Mean+=Valley->RockLift(Pos+Beside)/9.;
    }
    if (Airborne()) { Boulder=Mean; return; }
    const double Most=(70.+.55*Speed.Size2D())*Dt;
    Boulder+=FMath::Clamp((Mean-Boulder)*(1.-FMath::Exp(-Dt*10.)),-Most,Most);
}

// Put all four limbs down at rest, without a step.
void APrimalPawn::PlantAll()
{
    for (int I=0;I<4;++I)
    {
        Anchors[I]=Narrow(GetActorTransform().TransformPosition(RestTrack(I,1,0)));
        Anchors[I].Z=Footing(Anchors[I])+(Western()?-.32:1.2)*BodyScale;
        Planted[I]=true;
        PadYaw[I]=Heading;
        Swing[I]=1.;
        Waiting[I]=true;
        Early[I]=false;
        Overreach[I]=RollOff[I]=Touching[I]=0.;
        Shown[I]=Anchors[I];
    }
}

// Each limb is either planted on one point of the soil or on its way to the
// next one. The gait cycle decides when a limb leaves. A limb that the body
// has outrun or turned away from leaves early instead of being dragged.
APrimalPawn::FStep APrimalPawn::StepLimb(int I,double Dt,const FStride& Gait,FVector Track,double Pace,bool Seated)
{
    const FTransform& Actor=GetActorTransform();
    const bool Front=I<2;
    const double T=Gait.Cycle, Sole=(Western()?-.32:1.2)*BodyScale;
    auto Place=[&](FVector Local)
    {
        FVector World=Narrow(Actor.TransformPosition(Local));
        World.Z=Footing(World)+Sole;
        return World;
    };
    // On a limb the pads come together to its width.
    if (LimbUnderfoot!=INDEX_NONE) Track=Actor.InverseTransformPosition(Narrow(Actor.TransformPosition(Track)));
    FStep Out;
    int Lifted=0;
    for (int J=0;J<4;++J) Lifted+=!Planted[J];
    if (T<LastCycle[I] || (Gait.Moving && !Striding)) Waiting[I]=false;
    // Where a planted pad should be by now, relative to the moving body.
    const double Reach=Gait.Travel*(Gait.Duty*.5-FMath::Min(T,Gait.Duty));
    // How far the pad will be out of reach by the end of this frame, from its
    // last two. Reading only the last one would drag it for a frame first.
    const double Strain=Overreach[I]+FMath::Max(0.,Overreach[I]-Reached[I]);
    Reached[I]=Overreach[I];
    // A pad stays as it was set down while the body turns over it.
    const double Twisted=FMath::Abs(FMath::FindDeltaAngleDegrees(PadYaw[I],Heading));
    if (Planted[I])
    {
        const FVector Held=Actor.InverseTransformPosition(Anchors[I]);
        bool Leave=false;
        Early[I]=false;
        if (Gait.Moving)
        {
            if (!Waiting[I] && T>=Gait.Duty)
            {
                // Too late in the cycle for a whole step. Stand through it.
                if (T>.82) Waiting[I]=true;
                else Leave=true;
            }
            // Uneven steps along the path are fine while the limb can reach.
            // A pad to the side of its track would cross under the belly.
            const FVector Stray=Held-Track-Gait.Forward*Reach;
            const double Along=Stray|Gait.Forward;
            const double Beside=(Stray-Gait.Forward*Along).Size2D();
            const bool Lost=Strain>0. || Beside>19. || Twisted>25. || FMath::Abs(Along)>42.;
            if (!Leave && Lost && (Lifted<2 || Strain>2.)) Leave=Early[I]=true;
        }
        else if (!Seated)
        {
            // Settle the stance one limb at a time, or with its diagonal.
            const double Stray=(Held-Track).Size2D();
            const int Diagonal=3-I;
            const bool Free=!Lifted || (Lifted==1 && !Planted[Diagonal]);
            // Off the edge of a limb after a landing beside its middle.
            bool Edge=false;
            if (LimbUnderfoot!=INDEX_NONE) { const auto On=Valley->OnLimb(LimbUnderfoot,Anchors[I]); Edge=On.Aside>.66*On.Radius+.5; }
            if (Overreach[I]>1.5 || (Free && (Stray>(Lifted?5.5:7.5) || Twisted>14. || Edge))) Leave=Early[I]=true;
        }
        // Shuffle the feet forward one at a time while the hips come down.
        else if (!Front && Planted[5-I] && (Held-Track).Size2D()>5.) Leave=Early[I]=true;
        if (Leave)
        {
            Planted[I]=false;
            // An early step late in the cycle joins the regular beat.
            if (Gait.Moving && T>=.42) Early[I]=false;
            Swing[I]=0.;
            LiftFrom[I]=Anchors[I];
            ++StepCount;
            Uneven[I]=FVector2D(Chance(4*StepCount+1)-.5,Chance(4*StepCount+2)-.5);
        }
    }
    if (!Planted[I])
    {
        // Finish with the gait cycle, but never leave a limb hanging when
        // the animal slows down, and never throw it forward in an instant.
        double Rate=1./(Gait.Moving?.21:.27), Due=T;
        if (Gait.Moving && !Early[I] && T>=Gait.Duty*.9 && T>=LastCycle[I] && Gait.Advance>0.)
        {
            Rate=FMath::Max(1./.45*(1.-Gait.Stance),(1.-Swing[I])*Gait.Advance/(Dt*FMath::Max(.001,1.-T+Gait.Advance)));
        }
        else if (Gait.Moving && !Early[I]) Rate=1./.09;
        // A step onto or over a rock takes longer than one on the flat.
        const double Climb=Swing[I]>0.?StepOver[I]+FMath::Abs(StepTo[I]-Valley->RockLift(LiftFrom[I])):0.;
        const double Least=.09+.0035*FMath::Clamp(Climb/BodyScale-6.,0.,40.)*(1.-FMath::SmoothStep(200.,400.,Pace));
        Rate=FMath::Clamp(Rate,.01,1./Least);
        Swing[I]+=Rate*Dt;
        const double Left=FMath::Max(0.,1.-Swing[I])/Rate;
        double Ahead=0.;
        if (Gait.Moving)
        {
            // Where the pad belongs at the moment it lands.
            if (Early[I]) Due=FMath::Min(T+Left*Gait.Advance/FMath::Max(Dt,.0001),Gait.Duty);
            else if (T>=Gait.Duty) Due=0.;
            Ahead=Pace*Left/BodyScale+Gait.Travel*(Gait.Duty*.5-Due);
        }
        const double Loose=Gait.Moving && !Early[I]?1.-.5*Gait.Run:0.;
        // Step round with a turn: land where the body will be, not where it was.
        const double Round=FMath::Clamp(FMath::RadiansToDegrees(TurnRate)*(Left+.08),-40.,40.);
        FVector Next=Place(FRotator(0,Round,0).RotateVector(Track)+Gait.Forward*(Ahead+7.*Loose*Uneven[I].X)+FVector(0,3.4*Loose*Uneven[I].Y,0));
        // On top of a tall rock, tuck a limb in to stand on the rock too when
        // the soil beside it is out of reach.
        if (Boulder>20.*BodyScale)
        {
            const FVector Wide=Actor.InverseTransformPosition(Next);
            for (double In=1.;In>.3;In-=.17)
            {
                const FVector Closer=Place(FVector(Wide.X*In,Wide.Y*FMath::Max(In,.6),Wide.Z));
                Next=Closer;
                if (Footing(Closer)>Pos.Z-24.*BodyScale) break;
            }
        }
        // Steer a limb that is already on its way instead of redirecting it at once.
        if (Swing[I]>Rate*Dt+.0001)
            Next=Place(Actor.InverseTransformPosition(Bound[I]+(Next-Bound[I]).GetClampedToMaxSize((380.*BodyScale+.35*Pace)*Dt)));
        Bound[I]=Next;
        // Lift the pad over any rock between the two places. A target that
        // slides onto a rock while the limb is on its way raises it smoothly.
        const double From=FMath::Max(0.,FMath::Min(Footing(LiftFrom[I]),LiftFrom[I].Z-Sole)-Bare(LiftFrom[I]));
        const double To=Next.Z-Sole-Bare(Next);
        double Over=0.;
        for (double At=.2;At<.9;At+=.15)
        {
            const FVector Between=FMath::Lerp(LiftFrom[I],Next,FMath::SmoothStep(0.,1.,At));
            const double Rock=Footing(Between)-Bare(Between);
            Over=FMath::Max(Over,(Rock-FMath::Lerp(From,To,FMath::SmoothStep(0.,1.,At)))/FMath::Square(FMath::Sin(PI*At)));
        }
        // Not higher than a bent limb can lift it. A hand on its way out of
        // the water is not taking a step yet.
        Over=FMath::Min(Over,FMath::Max(0.,Boulder+46.*BodyScale-(From+To)*.5));
        if (Front && (Wading>0. || SwimBlend>.15)) Over=0.;
        const double Quick=(420.*BodyScale+1.2*Pace)*Dt;
        const bool Leaving=Swing[I]<=Rate*Dt+.0001;
        StepTo[I]=Leaving?To:StepTo[I]+FMath::Clamp(To-StepTo[I],-Quick,Quick);
        StepOver[I]=Leaving?Over:StepOver[I]+FMath::Clamp(Over-StepOver[I],-Quick,Quick);
        // On a steep bank the body may not be close enough yet. Hold the
        // limb over its target for a moment until it can take the weight.
        if (Swing[I]<.999) Late[I]=0.;
        else if ((Overreach[I]>.8 || (Pace<200. && FMath::Abs(To-StepTo[I])>1.)) && Late[I]<.2 && !Seated) { Late[I]+=Dt; Swing[I]=.998; }
        // Still far away, as on the way out of a pool between boulders: step
        // again from where the limb is, instead of stretching it.
        else if (Overreach[I]>4. && !Seated) { Late[I]=0.; Swing[I]=.3; LiftFrom[I]=Shown[I]; }
        if (Swing[I]>=.999 || Dt<=0.)
        {
            Swing[I]=1.;
            Planted[I]=true;
            // Landed before the cycle asked for it: keep that support.
            Waiting[I]=Gait.Moving && T>=Gait.Duty;
            Anchors[I]=Next;
        }
        else
        {
            const double U=Swing[I];
            FVector World=FMath::Lerp(LiftFrom[I],Next,FMath::SmoothStep(0.,1.,U));
            const double Above=FMath::Max(0.,LiftFrom[I].Z-Bare(LiftFrom[I])-From-Sole);
            // Leave the ground briskly, then reach and decelerate
            // into contact. Keep both ends tangent to the ground.
            const double Length=FVector::Dist2D(LiftFrom[I],Next)/BodyScale;
            Out.Arc=FMath::Square(FMath::Sin(PI*(U+(Front?.118:.074)*FMath::Sin(PI*U))))*FMath::Clamp(Length/48.,.32,1.);
            // A stroll barely clears the leaves. A quick step picks its feet up.
            const double Height=((Front?7.5:12.)*FMath::Lerp(.72,1.,FMath::SmoothStep(50.,160.,Pace))+(Front?17:16)*Gait.Run)*(1.+.3*Uneven[I].Y);
            const double Rock=FMath::Lerp(From,StepTo[I],FMath::SmoothStep(0.,1.,U))+StepOver[I]*FMath::Square(FMath::Sin(PI*U));
            World.Z=Bare(World)+Rock+Sole+Above*FMath::Square(1.-U)*(1.+2.*U)+Out.Arc*Height*BodyScale;
            Out.Pad=Actor.InverseTransformPosition(World);
            if (Front) Out.Pad.Y+=(I%2?-1.:1.)*(5.+2.*Gait.Run)*Out.Arc;
        }
    }
    if (Planted[I]) Out.Pad=Actor.InverseTransformPosition(Anchors[I]);
    else PadYaw[I]+=FMath::FindDeltaAngleDegrees(PadYaw[I],Heading+4.*FMath::Clamp(TurnRate,-3.,3.))*FMath::SmoothStep(.1,.9,Swing[I]);
    LastCycle[I]=T;

    // Roll over the knuckles, flex the wrist in recovery and
    // peel the heel away before the toe pad leaves the ground.
    const double Support=!Planted[I]?1.:Gait.Moving && !Waiting[I]?FMath::Min(T/Gait.Duty,1.):.5;
    const double Aloft=Planted[I]?0.:Swing[I];
    const double Ease=1.-FMath::Exp(-Dt*34.);
    RollOff[I]+=(FMath::SmoothStep(.62,1.,Support)*(1.-FMath::SmoothStep(0.,.55,Aloft))-RollOff[I])*Ease;
    const double Land=Planted[I]?1.-FMath::SmoothStep(0.,.35,Support):FMath::SmoothStep(.6,1.,Aloft);
    Touching[I]+=(Land-Touching[I])*Ease;
    return Out;
}

// Push off with the legs, fold them under the belly at the top, then
// reach for the ground with the hands first.
FVector APrimalPawn::AirLimb(int I,double Dt)
{
    const bool Front=I<2;
    const double Fast=FMath::SmoothStep(150.,450.,Speed.Size2D());
    const double Tuck=FMath::SmoothStep(.12,.32,AirTime);
    const double Down=1.-FMath::SmoothStep(-330.,120.,Lift);
    const FVector Track=RestTrack(I,Front?.35:0.,Fast);
    FVector Goal=Track;
    if (Front)
        Goal+=FMath::Lerp(FVector(28+21*Fast,-2.*(I%2?-1.:1.),33+9*Fast),FVector(11+13*Fast,0,3),Down);
    else
    {
        const FVector Drive(-42-17*Fast,0,-4),Fold(15+4*Fast,0,29+4*Fast),Reach(3+9*Fast,0,9);
        Goal+=FMath::Lerp(FMath::Lerp(Drive,Fold,Tuck),Reach,Down);
    }
    // Leave the last pose on the ground without a jump in the limb.
    Goal=FMath::Lerp(AirPad[I],Goal,1.-FMath::Exp(-Dt*(Lift>0.?21.:15.)));
    AirPad[I]=Goal;
    // Reach down for the soil over the last stretch of the fall. It also
    // stops a hand or foot that arrives ahead of the body.
    FVector World=GetActorTransform().TransformPosition(Goal);
    if (LimbUnderfoot!=INDEX_NONE && Lift<0.) World=FMath::Lerp(World,Narrow(World),1.-FMath::SmoothStep(0.,60.,(Pos.Z-Footing(Pos))/BodyScale));
    const double Soil=Footing(World)-.32*BodyScale;
    const double Clear=(Pos.Z-Ride())/BodyScale;
    const double Meet=Lift<0.?1.-FMath::SmoothStep(0.,Front?46.:34.,Clear):0.;
    World.Z=FMath::Max(FMath::Lerp(World.Z,Soil,Meet),Soil);
    return GetActorTransform().InverseTransformPosition(World);
}

// The first frame back on the ground. Keep a pad that has already arrived
// and let the others finish their way down.
void APrimalPawn::TouchDown()
{
    const bool Running=Speed.Size2D()>300.;
    for (int I=0;I<4;++I)
    {
        const double Gap=(Shown[I].Z-Footing(Shown[I]))/BodyScale;
        const bool Near=(Shown[I]-Pos).Size2D()<140.*BodyScale;
        if (!Near) { PlantAll(); return; }
        // A running landing is caught by the hands, the feet swing through.
        // Hands and feet that leave a trunk have to step down first.
        Planted[I]=Gap<2.5 && ClimbBlend<.01 && SwimBlend<.01 && (!Running || I==(LeadSide>0.?1:0));
        Anchors[I]=LiftFrom[I]=Shown[I];
        if (Planted[I]) Anchors[I].Z=Footing(Shown[I])+(Western()?-.32:1.2)*BodyScale;
        Bound[I]=Shown[I];
        StepTo[I]=Footing(Shown[I])-Bare(Shown[I]);
        StepOver[I]=0.;
        Swing[I]=Planted[I]?1.:Running?0.:.2;
        Waiting[I]=false;
        Early[I]=!Running;
        Overreach[I]=0.;
    }
}

// Standing on two legs, the arms hang from the shoulders with loose hands.
void APrimalPawn::HangingHand(int I,double Tall,FVector& Pad,FQuat& Grip)
{
    const bool Left=I==0;
    const double Side=Left?1.:-1.;
    const int A=Id.FindChecked(Left?TEXT("upperL"):TEXT("upperR"));
    const int B=Id.FindChecked(Left?TEXT("foreL"):TEXT("foreR"));
    const int End=Id.FindChecked(Left?TEXT("handL"):TEXT("handR"));
    const int Parent=Body->GetSkinnedAsset()->GetRefSkeleton().GetParentIndex(A);
    const FVector Shoulder=Pose[Parent].TransformPosition(Bind[A]-Bind[Parent]);
    const double Length=(Bind[B]-Bind[A]).Size()+(Bind[End]-Bind[B]).Size();
    const double Swinging=2.*FMath::Sin(Clock*1.3+Side);
    const FVector Wrist=Shoulder+FVector(13.+Swinging,Side*5.,-.955*Length);
    const FQuat Hang=Twist(-Side*.55)*Bend(.32);
    const double Take=FMath::SmoothStep(.12,.9,Tall);
    Grip=FQuat::Slerp(Grip,Hang,Take);
    Pad=FMath::Lerp(Pad,Wrist+Hang.RotateVector(ContactPoint(I,true)),Take);
}

// One hand rests on the knee and the other on the soil, until it is time
// to scratch.
void APrimalPawn::SeatedHand(int I,double Seat,FVector& Pad,FQuat& Grip)
{
    const bool Left=I==0;
    const double Side=Left?1.:-1.;
    auto Bone=[&](const TCHAR* Name)->const FTransform& { return Pose[Id.FindChecked(Name)]; };
    const FVector Offset=ContactPoint(I,true);
    // The legs are solved after the arms. The knee of the last frame is close enough.
    const FVector Knee=Bone(Left?TEXT("shankL"):TEXT("shankR")).GetLocation();
    FQuat Hang=Twist(-Side*-.25)*Bend(-.95);
    FVector Wrist=Knee+FVector(-3,Side*1.,9.5);
    if (!Left && Scratch>0.)
    {
        const FTransform& Arm=Bone(TEXT("foreL"));
        const double Stroke=FMath::Sin(Clock*2*PI*3.6);
        const FVector Along=(Bone(TEXT("handL")).GetLocation()-Arm.GetLocation()).GetSafeNormal();
        const FTransform& Ribs=Bone(TEXT("thorax"));
        const FVector Itch=ChestScratch>.5?Ribs.TransformPosition(FVector(21,-9,-8.+3.*Stroke)):
            Arm.GetLocation()+Along*(9.+3.2*Stroke)+FVector(9,-9,7);
        Wrist=FMath::Lerp(Wrist,Itch,Scratch);
        Hang=FQuat::Slerp(Hang,Twist(-1.05)*Bend(-1.15+.13*Stroke),Scratch);
    }
    if (Social.Lie>0.)
    {
        // On its back: one hand on the belly, the other arm out on the soil.
        const double Down=FMath::SmoothStep(.35,1.,Social.Lie);
        const FTransform& Ribs=Bone(TEXT("thorax"));
        const FVector Shoulder=Bone(Left?TEXT("upperL"):TEXT("upperR")).GetLocation();
        FVector Out(Shoulder.X+16.,Side*62.,0.);
        const FVector Soil=GetActorTransform().TransformPosition(Out);
        Out.Z=(Footing(Soil)-Pos.Z)/BodyScale+6.;
        Wrist=FMath::Lerp(Wrist,Left?Ribs.TransformPosition(FVector(-13.,15.,-21.)):Out,Down);
        Hang=FQuat::Slerp(Hang,Left?Twist(-1.2)*Bend(-1.5):Twist(-.9)*Bend(-1.45),Down);
    }
    const double Take=FMath::SmoothStep(I==0?.25:.50,1.,Seat);
    Grip=FQuat::Slerp(Grip,Hang,Take);
    Pad=FMath::Lerp(Pad,Wrist+Hang.RotateVector(Offset),Take);
}
