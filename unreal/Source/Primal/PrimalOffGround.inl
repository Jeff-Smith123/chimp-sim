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
    Ease(FreeArm,Hang,Hang>FreeArm?5.:14.);
    if (!Climbing() || (Hang==0. && FreeArm<.004)) FreeArm=0.;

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
    const double Depth=(Valley->River(Pos)-Valley->HeightAt(Pos))/BodyScale;
    const bool Afoot=Western() && !Swimming && !Climbing() && !Airborne();
    const bool Deep=Afoot && S<260. && Depth>(Wading>.5?21.:27.);
    Wading=FMath::Clamp(Wading+Dt*(Deep?2.1:Afoot?-1.7:-5.),0.,1.);

    // Heavy work opens the mouth. Recovery is slower than the onset.
    const double Work=Climbing()?ClimbPower*FMath::Min(1.,ClimbTravel.Size()/FMath::Max(.001,Dt*220.*BodyScale)):.22*SwimDrive;
    Ease(Effort,FMath::Clamp(Work+.8*FMath::SmoothStep(.55,.05,Energy),0.,1.),Work>Effort?2.2:.8);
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
    else if (ClimbTransition>0. || SwimTransition>0.)
    {
        const double Left=FMath::Max(ClimbTransition,SwimTransition);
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
        const bool Grounded=!Climbing() && !Airborne() && Mode!=EPrimalMotion::Swim;
        const FVector Pad=ContactPoint(I,true), Touch=Wrist+Grip.RotateVector(Pad);
        Grip=FQuat::Slerp(Grip,PreviousEnds[I].GetRotation(),Tuck);
        Wrist=Grounded?Touch-Grip.RotateVector(Pad):FMath::Lerp(Wrist,From,Tuck);
    }
    if (I==FreeHand && FreeArm>0.)
    {
        // The free arm hangs from its shoulder and swings a little.
        const double Side=I?-1.:1.;
        const int Clav=Id.FindChecked(I?TEXT("clavR"):TEXT("clavL")), Upper=Id.FindChecked(I?TEXT("upperR"):TEXT("upperL"));
        const int Fore=Id.FindChecked(I?TEXT("foreR"):TEXT("foreL")), Hand=Id.FindChecked(I?TEXT("handR"):TEXT("handL"));
        const double Length=(Bind[Fore]-Bind[Upper]).Size()+(Bind[Hand]-Bind[Fore]).Size();
        const FVector Rest=Pose[Clav].TransformPosition(Bind[Upper]-Bind[Clav])+FVector(3.+4.*FMath::Sin(Clock*1.5),Side*15.,-.93*Length);
        const double Ease=FMath::SmoothStep(0.,1.,FreeArm);
        Wrist=FMath::Lerp(Wrist,Rest,Ease)+FVector(-17.*FMath::Sin(PI*Ease),0,0);
        Grip=FQuat::Slerp(Grip,Twist(-Side*.55)*Bend(.32+.1*FMath::Sin(Clock*1.5-.6)),Ease);
    }
}

// Wild chimpanzees wade on two legs, stooped over bent knees, and hold their
// arms a little out to the sides, clear of the water, for balance.
void APrimalPawn::WadingHand(int I,FVector& Pad,FQuat& Grip)
{
    const bool Left=I==0;
    const double Side=Left?1.:-1.;
    const int A=Id.FindChecked(Left?TEXT("upperL"):TEXT("upperR"));
    const int Parent=Valley->Chimp->GetRefSkeleton().GetParentIndex(A);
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
