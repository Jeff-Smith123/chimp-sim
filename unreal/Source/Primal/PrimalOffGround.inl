// Movement away from the ground: springing onto a trunk, resting on it,
// pushing off, swimming and shaking the water out of the coat. Lengths are
// centimetres in the unscaled rig unless a comment says otherwise.
// Included by PrimalPose.cpp, after its rotation helpers.

// The top of the leap onto a trunk. Its holds are chosen for the place where
// the body arrives, so the hands reach out ahead of it.
double APrimalPawn::HoldHeight() const
{
    return MountLeft>0.?MountZ+MountRise:Pos.Z;
}

// Weight arrives after the hands and feet do. One damped spring carries the
// jolt of catching a trunk and the plunge into deep water.
void APrimalPawn::UpdateOffGround(double Dt)
{
    const bool Swimming=Mode==EPrimalMotion::Swim;
    const double S=Speed.Size2D();
    auto Ease=[Dt](double& A,double B,double Rate){ A+=(B-A)*(1.-FMath::Exp(-Dt*Rate)); };

    if (Swimming!=WasSwimming)
    {
        KeepEnds();
        SwimTransition=1.;
        if (Swimming) JoltSpeed-=FMath::Min(150.,24.+.22*S);
        WasSwimming=Swimming;
    }
    SwimTransition=FMath::Max(0.,SwimTransition-Dt*(Swimming?2.9:4.));
    Ease(SwimDrive,Swimming?FMath::SmoothStep(20.,150.,S):0.,3.4);

    // Integrate in short steps so that a slow frame cannot blow up.
    const int Steps=FMath::Max(1,FMath::CeilToInt(Dt*120.));
    for (int I=0;I<Steps;++I)
    {
        const double H=Dt/Steps;
        JoltSpeed+=(-170.*Jolt-12.*JoltSpeed)*H;
        Jolt+=JoltSpeed*H;
    }

    // After a while on one spot, let go with one hand and look around. The
    // higher hand keeps hold, so that the chimp hangs from a long arm.
    const bool Motionless=Mode==EPrimalMotion::Climb && MountLeft<=0. && Slide==0. && ClimbTravel.Size()<.001;
    Cling=Motionless?Cling+Dt:0.;
    if (FreeArm==0.) FreeHand=!Holds[0].Locked || (Holds[1].Locked && Holds[0].Point.Z<Holds[1].Point.Z)?0:1;
    const double Hang=Motionless && Western() && Holds[1-FreeHand].Locked?FMath::SmoothStep(.7,1.5,Cling):0.;
    // It sinks slowly, and swings back up at an even pace to climb on.
    FreeArm+=FMath::Clamp(Hang-FreeArm,-Dt/.44,Dt/1.05);
    if (!Climbing() || (Hang==0. && FreeArm<.004)) FreeArm=0.;

    // Past a trunk the belly turns to the bark.
    const double Past=1.-HaulLeft;
    Ease(PassRoll,PassTree==INDEX_NONE?0.:.85*FMath::Sign(HaulArc)*FMath::SmoothStep(.06,.30,Past)*(PassLeap?1.:1.-FMath::SmoothStep(.58,.86,Past)),16.);

    PushOff=Airborne()?FMath::Max(0.,PushOff-Dt/.17):0.;

    // Shake once after a swim, as soon as the animal stands still on land.
    const bool Wet=Moisture.Num()==PrimalCoat::Count && Moisture[16]>.2f;
    if (Swimming) ShakeDue=true;
    const bool Standing=Mode==EPrimalMotion::Idle && S<12. && Valley->River(Pos)-Pos.Z<8.*BodyScale;
    Ashore=Standing?Ashore+Dt:0.;
    if (ShakeDue && Ashore>.45)
    {
        if (Wet) ShakeTime=0.;
        ShakeDue=false;
    }
    if (ShakeTime<ShakeLength) ShakeTime=FMath::Min(ShakeLength,ShakeTime+Dt);
    Ease(ShakePower,ShakeTime<ShakeLength && Standing?FMath::Square(FMath::Sin(PI*ShakeTime/ShakeLength)):0.,16.);

    // Stand up where the water would reach the chest of an animal on all fours.
    const double Depth=(Valley->River(Pos)-Bare(Pos))/BodyScale;
    const bool Afoot=Western() && !Swimming && !Climbing() && !Airborne() && !Hanging();
    const bool Deep=Afoot && S<260. && Depth>(Wading>.5?21.:27.);
    Wading=FMath::Clamp(Wading+Dt*(Deep?2.1:Afoot?-1.7:-5.),0.,1.);

    // Heavy work opens the mouth. Recovery is slower than the onset.
    const double Work=Climbing()?ClimbPower*FMath::Min(1.,ClimbTravel.Size()/FMath::Max(.001,Dt*220.*BodyScale)):.22*SwimDrive;
    Ease(Effort,FMath::Clamp(Work+.8*(1.-FMath::SmoothStep(.05,.55,Energy)),0.,1.),Work>Effort?2.2:.8);
}

void APrimalPawn::KeepEnds()
{
    static const FName Ends[]={"handL","handR","footL","footR"};
    for (int I=0;I<4;++I) PreviousEnds[I]=Pose[Id.FindChecked(Ends[I])];
}

// Roll of the shaken coat. The wave starts at the head and runs to the rump.
double APrimalPawn::Shake(double Lag) const
{
    return ShakePower*FMath::Sin(2.*PI*4.6*(ShakeTime-Lag));
}

// Both arms reach ahead, sweep out and back and slip forward under the chest.
// The legs kick out to the side like a frog's, half a beat later.
// At rest the hands scull in front of the chest and the feet pedal below it.
FVector APrimalPawn::SwimStroke(int I,double T,FVector Root,FQuat& Grip) const
{
    const bool Hand=I<2;
    const double Side=I%2?-1.:1.;
    // Spend less of the cycle on the pull than on the glide and recovery.
    const double Warp=2.*PI*T+.42*FMath::Sin(2.*PI*T);
    const double Along=FMath::Cos(Warp), Sweep=FMath::Sin(Warp);
    const double Power=FMath::Max(0.,Sweep), Beat=2.*PI*(T+(I%2?.5:0.));
    FVector Swim,Tread;
    double SwimBend,TreadBend;
    if (Hand)
    {
        Swim=FVector(27.+44.*Along,Side*(-7.+41.*Power+5.*Along),-27.-13.*Sweep+4.*Along);
        SwimBend=-.72-.78*Along;
        Tread=FVector(35.+9.*FMath::Sin(2.*Beat),Side*(10.+17.*FMath::Cos(Beat)),-36.+6.*FMath::Sin(Beat));
        TreadBend=-1.12;
    }
    else
    {
        Swim=FVector(-31.+30.*Along,Side*(6.+31.*Power),-39.-15.*Along-5.*Sweep);
        SwimBend=.95-.62*Along;
        Tread=FVector(4.+21.*FMath::Cos(Beat),Side*(9.+7.*FMath::Sin(Beat)),-59.+11.*FMath::Sin(Beat));
        TreadBend=.62-.25*FMath::Cos(Beat);
    }
    Grip=FQuat(FVector::ForwardVector,Side*(Hand?.30*Power:.34*Power*SwimDrive))
        *Bend(FMath::Lerp(TreadBend,SwimBend,SwimDrive));
    return Root+FMath::Lerp(Tread,Swim,SwimDrive);
}

// Swimming chimps ride low, with little more than the head and shoulders dry.
// Raise the body only as far as the nostrils need it.
double APrimalPawn::BreathingLift() const
{
    const int Head=Id.FindChecked(TEXT("head"));
    double Rise=0.;
    for (const FName N:{FName("l_nose"),FName("r_nose")})
        if (const int* Nose=Id.Find(N))
        {
            const FVector Tip=GetActorTransform().TransformPosition(Pose[Head].TransformPosition(Bind[*Nose]-Bind[Head]));
            Rise=FMath::Max(Rise,(Valley->River(Tip)-Tip.Z)/BodyScale+6.);
        }
    return FMath::Min(Rise,45.);
}

// Where a hand or foot is while its hold changes hands between two ways of
// moving. Fingers catch the trunk early in a leap. The feet push the ground
// or the bark away first, then follow.
void APrimalPawn::BlendEnds(int I,FVector& Wrist,FQuat& Grip)
{
    const FTransform Actor=GetActorTransform();
    if (PushOff>0. && I>=2)
    {
        const double Stay=FMath::SmoothStep(0.,.75,PushOff);
        const FQuat Sole=Actor.InverseTransformRotation(Holds[I].Rotation);
        const FVector Bark=Actor.InverseTransformPosition(PushPoint[I-2])-Sole.RotateVector(ContactPoint(I,false));
        Wrist=FMath::Lerp(Wrist,Bark,Stay);
        Grip=FQuat::Slerp(Grip,Sole,Stay);
    }
    else if (ClimbTransition>0. || SwimTransition>0. || HangShift>0.)
    {
        const double Left=FMath::Max(HangShift,FMath::Max(ClimbTransition,SwimTransition));
        FVector From=PreviousEnds[I].GetLocation();
        double Tuck=FMath::SmoothStep(0.,1.,Left);
        if (MountLeft>0.)
        {
            // One hand after the other, then one foot after the other. A
            // running leap leaves no time for that, and they nearly pair up.
            const double Done=1.-Left, Second=I%2?1.:0.;
            const double Leave=I<2?.10*Second*MountWind:FMath::Lerp(.22,.46,MountWind)+Second*FMath::Lerp(.06,.12,MountWind);
            const double Land=I<2?FMath::Lerp(.82,.58+.10*Second,MountWind):FMath::Lerp(.92,.88,MountWind)+Second*FMath::Lerp(.08,.12,MountWind);
            if (I>=2) From=Actor.InverseTransformPosition(MountFeet[I-2]);
            Tuck=1.-FMath::SmoothStep(Leave,Land,Done);
        }
        // On the ground each limb steps down from where it was, see TouchDown().
        const bool Grounded=!Climbing() && !Airborne() && Mode!=EPrimalMotion::Swim && !Hanging();
        const FVector Pad=ContactPoint(I,true), Touch=Wrist+Grip.RotateVector(Pad);
        Grip=FQuat::Slerp(Grip,PreviousEnds[I].GetRotation(),Tuck);
        Wrist=Grounded?Touch-Grip.RotateVector(Pad):FMath::Lerp(Wrist,From,Tuck);
        // Reach round a trunk on the way to a hold or away from it, not
        // through it. The fingers are where they were in the last picture.
        if ((Climbing() || Airborne()) && Tuck>0.)
        {
            const int End=Id.FindChecked(I==0?TEXT("handL"):I==1?TEXT("handR"):I==2?TEXT("footL"):TEXT("footR"));
            const auto& Ref=Body->GetSkinnedAsset()->GetRefSkeleton();
            FVector Tips[7]={FVector::ZeroVector};
            int Count=1;
            for (const auto& Item:FingerPads)
            {
                const int Palm=Ref.GetParentIndex(Ref.GetParentIndex(Ref.GetParentIndex(Item.Key)));
                if (Palm==End && Count<7) Tips[Count++]=Pose[End].InverseTransformPosition(Pose[Item.Key].TransformPosition(Item.Value));
            }
            for (int T:Nearby)
            {
                const auto& Trunk=Valley->Trees[T];
                const FVector Hub=Actor.TransformPosition(Wrist)-Trunk.Base;
                if (Hub.Size2D()>Trunk.Radius*1.6+60.) continue;
                const FVector Away=Hub.GetSafeNormal2D();
                double Short=0.;
                for (int N=0;N<Count;++N)
                {
                    const FVector Off=Actor.TransformPosition(Wrist+Grip.RotateVector(Tips[N]))-Trunk.Base;
                    Short=FMath::Max(Short,(Valley->BarkRadius(T,Off.GetSafeNormal2D(),Off.Z+Trunk.Base.Z)-(Off|Away))/BodyScale+(N?.6:4.));
                }
                Wrist+=Actor.InverseTransformVectorNoScale(Away)*(FMath::Min(Short,60.)*FMath::Min(1.,6.*Tuck));
            }
        }
    }
    if (I==FreeHand && FreeArm>0.)
    {
        // The free arm hangs from its shoulder and swings a little.
        const double Side=I?-1.:1.;
        const int Clav=Id.FindChecked(I?TEXT("clavR"):TEXT("clavL")), Upper=Id.FindChecked(I?TEXT("upperR"):TEXT("upperL"));
        const int Fore=Id.FindChecked(I?TEXT("foreR"):TEXT("foreL")), Hand=Id.FindChecked(I?TEXT("handR"):TEXT("handL"));
        const double Length=(Bind[Fore]-Bind[Upper]).Size()+(Bind[Hand]-Bind[Fore]).Size();
        const FVector Rest=Pose[Clav].TransformPosition(Bind[Upper]-Bind[Clav])+FVector(3.+4.*FMath::Sin(Clock*1.5),Side*21.,-.93*Length);
        const double Ease=FMath::SmoothStep(0.,1.,FreeArm);
        Wrist=FMath::Lerp(Wrist,Rest,Ease)+FVector(-9.,Side*26.,0)*FMath::Sin(PI*Ease);
        // More than half a turn lies between the two, so go through the middle.
        // The shortest way would fold the hand back over the forearm.
        const FQuat Loose=Twist(-Side*.55)*Bend(.32+.1*FMath::Sin(Clock*1.5-.6)), Middle=Twist(-Side*.4)*Bend(-1.3);
        Grip=Ease<.5?FQuat::Slerp(Grip,Middle,2.*Ease):FQuat::Slerp(Middle,Loose,2.*Ease-1.);
    }
}

// Wild chimpanzees wade on two legs, stooped over bent knees, and hold their
// arms a little out to the sides, clear of the water, for balance.
void APrimalPawn::WadingHand(int I,FVector& Pad,FQuat& Grip)
{
    const bool Left=I==0;
    const double Side=Left?1.:-1.;
    const int A=Id.FindChecked(Left?TEXT("upperL"):TEXT("upperR"));
    const int Parent=Body->GetSkinnedAsset()->GetRefSkeleton().GetParentIndex(A);
    const FVector Shoulder=Pose[Parent].TransformPosition(Bind[A]-Bind[Parent]);
    // Each arm dips as the weight goes over the leg on its side.
    const double Teeter=FMath::Sin(2*PI*Phase+(Left?0.:PI))*FMath::Min(1.,Speed.Size()/60.)+.4*FMath::Sin(Clock*1.7+2.*Side);
    FVector Wrist=Shoulder+FVector(19.+4.*Teeter,Side*(17.+3.*Teeter),(ChimpIndex==2?-55.:-65.)+6.*Teeter);
    const double Surface=(Valley->River(Pos)-Pos.Z)/BodyScale;
    // Keep the hands dry only as far as the elbows can stay down.
    Wrist.Z=FMath::Max(Wrist.Z,FMath::Min(Surface+4.,Shoulder.Z-(ChimpIndex==2?44.:52.)));
    const FQuat Loose=Twist(-Side*1.05)*Bend(-.35);
    const double Take=FMath::SmoothStep(.15,1.,Wading);
    Grip=FQuat::Slerp(Grip,Loose,Take);
    Pad=FMath::Lerp(Pad,Wrist+Loose.RotateVector(ContactPoint(I,true)),Take);
}

// Take hold of a limb beside the trunk and climb over its edge.
void APrimalPawn::StartHaul(int32 Goal,FVector Target)
{
    const auto& T=Valley->Trees[Tree];
    const auto On=Valley->OnLimb(Goal,Target);
    HaulFrom=Pos;
    HaulTo=Target;
    HaulYaw=Heading;
    HaulTurn=FMath::FindDeltaAngleDegrees(Heading,On.Along.Rotation().Yaw);
    HaulArc=FMath::FindDeltaAngleDegrees((Pos-T.Base).Rotation().Yaw,(Target-T.Base).Rotation().Yaw);
    // Come round on the side where the limb is.
    if (FMath::Abs(HaulTurn)>120. && HaulTurn*HaulArc<0.) HaulTurn+=HaulTurn<0.?360.:-360.;
    HaulTime=HaulLeft=FMath::Lerp(.95,1.20,FMath::SmoothStep(40.,150.,FVector::Dist2D(Pos,Target)))*(ChimpIndex==2?.85:1.);
    // It passes the limb on the side where it hangs.
    const auto Beside=Valley->OnLimb(Goal,Pos);
    const double Off=(Pos-Beside.Middle)|FVector(-Beside.Along.Y,Beside.Along.X,0);
    HaulSide=FMath::Abs(Off)>5.?FMath::Sign(Off):HaulArc>0.?-1.:1.;
    LimbUnderfoot=Goal;
    Tree=-1;
    Mode=EPrimalMotion::Jump;
    Lift=0;
    PushOff=0;
    Speed=FVector::ZeroVector;
    // The first hold is the part of the limb that is nearest to the chest.
    const FTransform End(FRotator(0,HaulYaw+HaulTurn,0).Quaternion(),Target,FVector(BodyScale));
    const auto Near=Valley->OnLimb(Goal,Pos);
    for (int I=0;I<4;++I)
    {
        HaulRest[I]=Narrow(End.TransformPosition(RestTrack(I,1,0)));
        HaulRest[I].Z=Footing(HaulRest[I])-.32*BodyScale;
        if (I>1) continue;
        // The hand on the side of the trunk holds closer to it.
        const FVector Left=FRotator(0,Heading,0).Quaternion().RotateVector(FVector::RightVector);
        const double Along=(I?-1.:1.)*((Left|Near.Along)<0.?-13.:13.)*BodyScale;
        const double Out=FMath::Max(0.,T.Radius+24.*BodyScale-FVector::Dist2D(Near.Middle,T.Base));
        FVector Hold=Near.Middle+Near.Along*(Along+Out);
        Hold+=(Pos-Near.Middle).GetSafeNormal2D()*(.35*Near.Radius);
        Hold.Z=Footing(Hold);
        HaulHold[I]=Hold;
    }
}

// Pull up on both hands, bring the body over the edge and turn outwards.
void APrimalPawn::Haul(double Dt)
{
    if (PassTree!=INDEX_NONE) { Pass(Dt); return; }
    const auto& T=Valley->Trees[Valley->Limbs[LimbUnderfoot].Tree];
    HaulLeft=FMath::Max(0.,HaulLeft-Dt);
    const double Done=1.-HaulLeft/HaulTime;
    const double Over=FMath::SmoothStep(.12,.92,Done), Raise=FMath::SmoothStep(.10,.72,Done);
    const FVector A=HaulFrom-T.Base, B=HaulTo-T.Base;
    // It leans in to pull, so the feet stay a little further out.
    const double Further=20.*BodyScale*FMath::SmoothStep(0.,.12,Done)*(1.-FMath::SmoothStep(.5,.85,Done));
    const double Far=FMath::Lerp(A.Size2D(),B.Size2D(),Over)+Further;
    const FVector Way=FRotator(0,A.Rotation().Yaw+HaulArc*Over,0).Vector();
    Pos=FVector(T.Base.X+Way.X*Far,T.Base.Y+Way.Y*Far,FMath::Lerp(HaulFrom.Z,HaulTo.Z,Raise));
    // The trunk of the body goes round the wood, not through it.
    const auto On=Valley->OnLimb(LimbUnderfoot,Pos);
    const FVector Aside=FVector(-On.Along.Y,On.Along.X,0)*HaulSide;
    const double Middle=On.Top-On.Radius, Keep=On.Radius+18.*BodyScale;
    const double Height=FMath::Clamp(Middle,Pos.Z+32.*BodyScale,Pos.Z+100.*BodyScale)-Middle;
    const double Need=FMath::Sqrt(FMath::Max(0.,Keep*Keep-Height*Height));
    Pos+=Aside*(FMath::Max(0.,Need-((Pos-On.Middle)|Aside))*FMath::SmoothStep(0.,.16,Done));
    Heading=HaulYaw+HaulTurn*FMath::SmoothStep(.18,.92,Done);
    Energy-=Dt*.065;
    if (HaulLeft>0.) return;
    Mode=EPrimalMotion::Idle;
    Pos=HaulTo;
    Leaping=false;
}

// The hands take hold one after the other and later step to where they carry
// the body on the limb. The feet push off the bark and step up last.
FVector APrimalPawn::HaulLimb(int I,FQuat& Grip)
{
    const FTransform& Actor=GetActorTransform();
    const double Done=1.-HaulLeft/HaulTime;
    // The hand on the side of the limb goes first, the foot there last.
    const bool First=(HaulArc>0.)==(I%2==0);
    auto Reach=[&](FVector From,FVector To,double Start,double End,double Arc)
    {
        const double U=FMath::Clamp((Done-Start)/(End-Start),0.,1.);
        return FMath::Lerp(From,To,FMath::SmoothStep(0.,1.,U))+FVector(0,0,Arc*BodyScale*FMath::Square(FMath::Sin(PI*U)));
    };
    const double Side=I%2?-1.:1.;
    const FQuat Rest=Twist(-Side*(I<2?.18:.02));
    const FQuat Bark=Actor.InverseTransformRotation(Holds[I].Rotation);
    FVector World;
    if (I<2)
    {
        const double Start=First?0.:.13;
        World=Reach(Holds[I].Point,HaulHold[I],Start,Start+.26,13.);
        if (Done>.5) World=Reach(HaulHold[I],HaulRest[I],First?.52:.70,First?.76:.94,9.);
        Grip=FQuat::Slerp(Bark,Rest,FMath::SmoothStep(Start,Start+.24,Done));
    }
    else
    {
        const double Start=First?.36:.52;
        World=Reach(Holds[I].Point,HaulRest[I],Start,First?.80:.98,15.);
        Grip=FQuat::Slerp(Bark,Rest,FMath::SmoothStep(Start,Start+.3,Done));
    }
    return AirPad[I]=Actor.InverseTransformPosition(World);
}

// How far the fingers of a hand are hooked during the pull. They open to let
// go of the bark, close over the edge of the limb and open again at the top.
double APrimalPawn::HaulGrip(int I) const
{
    if (PassTree!=INDEX_NONE) return .25;
    const double Done=1.-HaulLeft/HaulTime;
    const bool First=(HaulArc>0.)==(I%2==0);
    const double Start=First?0.:.13, Off=First?.52:.70;
    const double OnBark=1.-FMath::SmoothStep(Start,Start+.09,Done);
    const double OnLimb=FMath::SmoothStep(Start+.13,Start+.26,Done)*(1.-FMath::SmoothStep(Off-.03,Off+.10,Done));
    return FMath::Max(FMath::Max(OnBark,.85*OnLimb),.25);
}
