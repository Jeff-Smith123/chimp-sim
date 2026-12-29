// Below the limbs: hanging from both hands, swinging along hand over hand,
// letting go in the swing and catching the next limb.
// Included by PrimalMotion.cpp.

// Where the hips of the hanging body are, above its position.
static constexpr double HangHips=61.;

// Its head only has room right below thin wood. Else the chimp hangs beside
// the limb with both hands over the same edge. 0 is below, 1 beside.
double APrimalPawn::Bulky(double Radius) const
{
    return FMath::SmoothStep(5.*BodyScale,11.*BodyScale,Radius);
}

double APrimalPawn::ArmReach() const
{
    const double Arm=(Bind[Id.FindChecked(TEXT("foreL"))]-Bind[Id.FindChecked(TEXT("upperL"))]).Size()
        +(Bind[Id.FindChecked(TEXT("handL"))]-Bind[Id.FindChecked(TEXT("foreL"))]).Size();
    return .83*(Arm+15.)*BodyScale;
}

// The point that the body swings below.
FVector APrimalPawn::HangHook(int32 Limb,double Travel,FVector Aside) const
{
    const auto On=Valley->LimbAt(Limb,Travel);
    const double Beside=Bulky(On.Radius);
    if (Beside<=0.) return On.Middle;
    FVector Out(-On.Along.Y,On.Along.X,0);
    if ((Out|Aside)<0.) Out=-Out;
    return On.Middle+(Out*(On.Radius+19.*BodyScale)+FVector(0,0,.84*On.Radius))*Beside;
}

// From that point down to the hips, with a long arm.
double APrimalPawn::HangLength(double Radius) const
{
    const double Trunk=(Bind[Id.FindChecked(TEXT("upperL"))]-Bind[Id.FindChecked(TEXT("hips"))]).Size()*BodyScale;
    const double Reach=ArmReach(), Beside=Bulky(Radius);
    auto Straight=[&](double Spread){ return FMath::Sqrt(FMath::Max(.2*Reach*Reach,Reach*Reach-Spread*Spread)); };
    const double Below=Straight(FMath::Max(0.,.76*Radius-13.*BodyScale))-.64*Radius;
    return FMath::Lerp(Below,Straight(.46*Radius+21.*BodyScale),Beside)+.80*Trunk;
}

// The place of a hand on the wood. Each holds the edge on its own side with
// the fingers hooked over the top. `Over` brings it right on top.
void APrimalPawn::HangHold(int I,double Over)
{
    const auto On=Valley->LimbAt(HangOn[I],HangAt[I]);
    const auto Back=Valley->LimbAt(HangOn[I],On.Travel-12.), Front=Valley->LimbAt(HangOn[I],On.Travel+12.);
    const FVector Along=(Front.Middle-Back.Middle).GetSafeNormal(UE_SMALL_NUMBER,On.Along);
    const FVector Left=FRotator(0,Heading,0).Quaternion().RotateVector(FVector::RightVector)*(I?-1.:1.);
    FVector Out(-On.Along.Y,On.Along.X,0);
    const double Beside=Bulky(On.Radius);
    if ((Out|(Beside>.5?HangAside:Left))<0.) Out=-Out;
    const FVector Up=(FVector::UpVector-Along*Along.Z).GetSafeNormal();
    const double Angle=FMath::Lerp(Beside>.5?1.:.70,1.43,Over);
    const FVector Normal=Out*FMath::Cos(Angle)+Up*FMath::Sin(Angle), Fingers=Up*FMath::Cos(Angle)-Out*FMath::Sin(Angle);
    const double Side=I?-1.:1., Space=ChimpIndex==0?2.75:ChimpIndex==1?1.55:1.83;
    Holds[I].Point=On.Middle+Normal*(On.Radius+Space*BodyScale);
    Holds[I].Rotation=FRotationMatrix::MakeFromXZ(-Normal,Fingers).ToQuat()
        *FQuat(FVector::ForwardVector,Side*.30)*FQuat(FVector::RightVector,-2.963)*FQuat(FVector::UpVector,-Side*.524);
    Holds[I].Reach=0;
}

// Move a hold on by one step, along the same limb or over to another that
// lies ahead. Not up against a trunk, and not on to wood so thick that the
// arms hardly reach round it: there it climbs up on top.
bool APrimalPawn::NextHold(int32& Limb,double& Travel,FVector Way,double Step) const
{
    const auto Here=Valley->LimbAt(Limb,Travel);
    const double Ahead=(Here.Along|Way)<0.?-1.:1.;
    const double Stout=22.*FMath::Max(.7,BodyScale);
    auto Free=[&](const APrimalForest::FPerch& On)
    {
        for (int I:Nearby)
        {
            const auto& T=Valley->Trees[I];
            if (On.Middle.Z-T.Base.Z<T.Height && FVector::Dist2D(On.Middle,T.Base)<T.Radius+46.*BodyScale) return false;
        }
        return On.Radius>=4. && (On.Radius<Stout || On.Radius<Here.Radius-.5);
    };
    const auto On=Valley->LimbAt(Limb,Travel+Ahead*Step);
    if (Travel+Ahead*Step>8. && Travel+Ahead*Step<On.Length-6. && Free(On)) { Travel=On.Travel; return true; }
    TArray<int32> Close;
    Valley->LimbsNear(Here.Middle,1.6*Step,Close);
    double Best=1.e9;
    for (int32 I:Close)
    {
        if (I==Limb) continue;
        const auto To=Valley->OnLimb(I,Here.Middle+Way*(.9*Step));
        const FVector Gap=To.Middle-Here.Middle;
        const double Far=Gap.Size2D();
        if ((Gap|Way)<.4*Far || Far<.35*Step || Far>1.25*Step || Gap.Z>38.*BodyScale || Gap.Z<-88.*BodyScale || !Free(To)) continue;
        // It has to lead on from there.
        const double Room=(To.Along|Way)>0.?To.Length-To.Travel:To.Travel;
        // A limb that crosses is better than none.
        const bool Across=FMath::Abs(To.Along|Way)<.45;
        if (Room<(Across?30.:90.)*BodyScale) continue;
        const double Cost=FMath::Abs(Far-.9*Step)+FMath::Abs(Gap.Z)+(Across?200.:0.);
        if (Cost<Best) { Best=Cost; Limb=I; Travel=To.Travel; }
    }
    return Best<1.e9;
}

// Take the weight on one hand. The speed carries over into the swing.
void APrimalPawn::StartHang(int32 Limb,double Travel,int Hand)
{
    KeepEnds();
    HangShift=1;
    const auto On=Valley->LimbAt(Limb,Travel);
    const FVector Flying(Speed.X,Speed.Y,Airborne()?Lift:0.);
    Mode=EMove::Swing;
    Tree=-1;
    LimbUnderfoot=INDEX_NONE;
    Leaping=CarryOut=false;
    MountLeft=HaulLeft=PushOff=HangTurn=FlingLeft=Lift=JumpWait=0;
    LeapTree=INDEX_NONE;
    HangHand=Hand;
    HangOn[0]=HangOn[1]=Limb;
    HangAt[0]=HangAt[1]=On.Travel;
    HangBob=Pos+FVector(0,0,HangHips*BodyScale);
    if (CatchGoal==INDEX_NONE) HangAside=HangBob-On.Middle;
    HangPivot=HangPrior=HangHook(On.Limb,On.Travel,HangAside);
    HangPass=1;
    const FVector Rope=HangBob-HangPivot;
    HangRope=FMath::Max(30.*BodyScale,Rope.Size());
    const FVector Down=Rope/HangRope;
    HangGive=FMath::Clamp(Flying|Down,-200.,420.);
    HangSpeed=Flying-Down*(Flying|Down);
    HangSpeed.Z=0;
    HangRise=Flying.Z;
    HangFresh=true;
    JoltSpeed-=FMath::Clamp(.16*(Flying|Down),0.,75.);
    for (int I=0;I<2;++I) { Holds[I].Locked=I==Hand; HangFrom=GetActorTransform().TransformPosition(Pose[Id.FindChecked(Hand?TEXT("handL"):TEXT("handR"))].GetLocation()); }
    HangGripFrom=GetActorTransform().GetRotation()*Pose[Id.FindChecked(Hand?TEXT("handL"):TEXT("handR"))].GetRotation();
    HangHold(Hand,0);
    HangReach=0;
    CatchGoal=INDEX_NONE;
    HangDone=false;
    HangWait=HangTight=0;
    ++HangHolds;
}

void APrimalPawn::HangSwing(double Dt,FVector Wish,bool Run,bool Jump,bool Grab)
{
    if (HangTurn>0) { Turnover(Dt); return; }
    if (FlingLeft>0) { Fling(Dt); return; }
    const double S=BodyScale;
    const double Push=Wish.Size();
    // With both hands on the wood, the one in front takes the weight.
    if (Holds[0].Locked && Holds[1].Locked && Push>.1)
    {
        const FVector Lies=Holds[1].Point-Holds[0].Point;
        if (HangOn[0]==HangOn[1] && FMath::Abs(Lies|Wish)>8.*S*Push && HangReach==0. && HangSettled) HangHand=(Lies|Wish)>0.?1:0;
        HangSettled=false;
    }
    const int K=HangHand, Other=1-K;
    const auto Here=Valley->LimbAt(HangOn[K],HangAt[K]);
    const double Share=Wish|Here.Along;
    const bool Going=Push>.1 && FMath::Abs(Share)>.4*Push;
    const FVector Facing=FRotator(0,Heading,0).Vector();
    const FVector Way=Here.Along*(Going?FMath::Sign(Share):(Facing|Here.Along)<0.?-1.:1.);
    int32 Beyond=HangOn[K];
    double Further=HangAt[K];
    const bool Led=Going && NextHold(Beyond,Further,Way,45.*S);
    if (Led || !Going) HangDone=false;
    // A push across the limb leads nowhere from below. It goes up on top.
    const bool Across=Push>.5 && !Going;
    if (!Led) HangWait=HangDone || Across?HangWait+Dt:0.;
    const bool Resting=Holds[0].Locked && Holds[1].Locked && !Led;
    if (Resting) HangSettled=true;

    // The pendulum. While both hands hold on, the weight passes over from
    // the one behind to the one in front.
    FVector Hook=HangHook(Here.Limb,Here.Travel,HangAside);
    if (Resting) Hook=.5*(Hook+HangHook(HangOn[Other],HangAt[Other],HangAside));
    HangPivot=FMath::Lerp(HangPivot,Hook,1.-FMath::Exp(-6.*Dt));
    HangPass=FMath::Min(1.,HangPass+Dt/HangPassTime);
    const double Passed=FMath::SmoothStep(0.,1.,HangPass);
    // It pulls itself up a little to reach far ahead.
    const double Long=HangLength(Here.Radius)-S*(Going?9.*FMath::SmoothStep(.55,1.,HangReach)+26.*FMath::Min(1.,HangWait):0.);
    // The arms brake hard, but only its weight pulls them straight.
    HangGive+=FMath::Clamp(330.*(Long-HangRope)-34.*HangGive,-9000.,1800.)*Dt;
    HangRope+=HangGive*Dt;
    FVector Off(HangBob.X-HangPivot.X,HangBob.Y-HangPivot.Y,0);
    const double Omega=FMath::Sqrt(1800./HangRope);
    const double Steep=FMath::Sqrt(FMath::Max(.2,1.-Off.SizeSquared()/(HangRope*HangRope)));
    const FVector Behind(HangBob.X-HangPrior.X,HangBob.Y-HangPrior.Y,0);
    FVector Pull=FMath::Lerp(Behind,Off,Passed)*(-Omega*Omega*Steep)-HangSpeed*(Led?.15:Going?.4:Push>.1?.35:1.25);
    const double Fastest=(Run && !Tired?520.:400.)*FMath::Sqrt(S)*Push;
    if (Going)
    {
        const double Along=HangSpeed|Way;
        // Where there is no further hold it works up a swing instead.
        if (Along<Fastest && Along>-15. && !HangDone) Pull+=Way*(Run?760.:640.)*S;
        Pull-=(HangSpeed-Way*Along)*2.6;
    }
    // A push to the side builds the swing up, in time with it.
    else if (Push>.1 && (HangSpeed|Wish)>-25.) Pull+=Wish*(430.*S);
    HangSpeed+=Pull*Dt;
    // More speed than the arm can swing out goes into the shoulders.
    const double Widest=.8*HangRope;
    auto Steepness=[&](double Far){ const double C=1.-FMath::Square(FMath::Min(Far/HangRope,.98)); return C*FMath::Sqrt(C); };
    const double Most=Omega*HangRope*FMath::Sqrt(FMath::Max(.01,(Steepness(Off.Size())-Steepness(.94*Widest))/1.5));
    if (HangSpeed.Size()>Most) HangSpeed*=1.-(1.-Most/HangSpeed.Size())*(1.-FMath::Exp(-13.*Dt));
    // Chest and head keep clear of the wood, to the side that is nearer.
    const FVector Upwards=(HangPivot-HangBob).GetSafeNormal();
    Valley->LimbsNear(HangBob+Upwards*(60.*S),75.*S,Around);
    FVector Dodge=FVector::ZeroVector;
    double Deepest=0, Tight=0;
    for (int32 I:Around) for (double High:{26.,50.,78.})
    {
        const FVector Part=HangBob+Upwards*(High*S);
        const auto On=Valley->OnLimb(I,Part);
        if (On.Radius<6.*S || On.Travel<2. || On.Travel>On.Length-2.) continue;
        FVector Side(-On.Along.Y,On.Along.X,0);
        const FVector From=Part-On.Middle;
        const double Beside=From|Side, Deep=On.Radius+(High>70.?13.:17.)*S-FMath::Sqrt(Beside*Beside+FMath::Square(FMath::Min(0.,From.Z)));
        if (I!=HangOn[K] && I!=HangOn[Other]) Tight=FMath::Max(Tight,Deep);
        if (Deep<=Deepest) continue;
        // Straight below or above it goes the way that it already hangs.
        if ((FMath::Abs(Beside)>5.*S?Beside:HangAside|Side)<0.) Side=-Side;
        Deepest=Deep;
        Dodge=Side;
    }
    if (Deepest>0.)
    {
        // Not back against the way it swings.
        Dodge-=Way*FMath::Min(0.,Dodge|Way);
        HangSpeed+=Dodge*((60.*FMath::Min(Deepest,25.*S)-FMath::Min(0.,HangSpeed|Dodge)*9.)*Dt);
    }
    // Squeezed against other wood it soon has enough and climbs up on top.
    HangTight=FMath::Clamp(HangTight+(Tight>15.*S && HangSpeed.Size()<110.*S?Dt:-Dt),0.,.7);
    HangBob.X+=HangSpeed.X*Dt;
    HangBob.Y+=HangSpeed.Y*Dt;
    for (int I:Nearby)
    {
        const auto& T=Valley->Trees[I];
        const FVector Gap(HangBob.X-T.Base.X,HangBob.Y-T.Base.Y,0);
        const double Room=T.Radius+66.*S-Gap.Size();
        if (Room<=0. || HangBob.Z>T.Base.Z+T.Height) continue;
        // It fends itself off with its feet.
        const FVector N=Gap.GetSafeNormal();
        HangSpeed+=N*((75.*Room-FMath::Min(0.,HangSpeed|N)*15.)*Dt);
        if (Room>36.*S) { HangBob+=N*(Room-36.*S); HangSpeed-=N*FMath::Min(0.,HangSpeed|N); }
    }
    Off=FVector(HangBob.X-HangPivot.X,HangBob.Y-HangPivot.Y,0);
    if (HangPass>=1. && Off.Size()>Widest)
    {
        const FVector N=Off.GetSafeNormal();
        HangBob-=N*((Off.Size()-Widest)*(1.-FMath::Exp(-9.*Dt)));
        HangSpeed-=N*(FMath::Max(0.,HangSpeed|N)*(1.-FMath::Exp(-25.*Dt)));
        Off=FVector(HangBob.X-HangPivot.X,HangBob.Y-HangPivot.Y,0);
    }
    auto Height=[&](FVector Hold)
    {
        return Hold.Z-FMath::Sqrt(FMath::Max(.1*HangRope*HangRope,HangRope*HangRope-FVector(HangBob.X-Hold.X,HangBob.Y-Hold.Y,0).SizeSquared()));
    };
    // The arms and the back take the sharp ends off the arc.
    const double Arc=FMath::Lerp(Height(HangPrior),Height(HangPivot),Passed);
    if (HangFresh) HangArc=Arc-HangRise*Dt;
    const double Brace=FMath::Min(9000.,3000.+800.*FMath::Abs(Arc-HangBob.Z));
    HangRise+=FMath::Clamp(324.*(Arc-HangBob.Z)+36.*((Arc-HangArc)/FMath::Max(.001,Dt)-HangRise),-Brace,Brace)*Dt;
    HangBob.Z+=HangRise*Dt;
    HangArc=Arc;
    HangFresh=false;
    Pos=HangBob-FVector(0,0,HangHips*S);
    Speed=HangSpeed;
    Energy+=Dt*(Going?Run?-.05:-.012:.02);

    // Turn under the limb to face the way it goes.
    const FVector Look=Going?Way:Push>.1?Wish:Facing;
    const double Swerve=FMath::FindDeltaAngleDegrees(Heading,Look.Rotation().Yaw);
    Heading+=FMath::Clamp(Swerve*(1.-FMath::Exp(-7.*Dt)),-420.*Dt,420.*Dt);

    // Where the next swing passes on to the other hand.
    const double X=Off|Way, V=HangSpeed|Way;
    const double Reachable=(Run?116.:110.)*S;
    const double Wide=FMath::Sqrt(X*X+FMath::Square(V/Omega));
    const double Pass=FMath::Min(Wide,.5*Reachable);
    bool Onwards=false;
    int32 Next=HangOn[K];
    double Travel=HangAt[K];
    if (Going)
    {
        const double Step=FMath::Clamp(2.*Pass+15.*S,.45*Reachable,1.1*Reachable)*(1.-.35*FMath::Min(1.,HangWait));
        Onwards=NextHold(Next,Travel,Way,Step) || NextHold(Next,Travel,Way,45.*S);
        if (Holds[Other].Locked && Onwards && HangPass>.75 && (X>-.45*Wide || (Valley->LimbAt(HangOn[Other],HangAt[Other]).Middle-HangBob).Size2D()>.62*HangRope))
        {
            Holds[Other].Locked=false;
            HangFrom=Holds[Other].Point;
            HangGripFrom=Holds[Other].Rotation;
            HangReach=0;
        }
    }
    if (!Holds[Other].Locked)
    {
        double Rate=3.4;
        if (Onwards)
        {
            const double Left=(FMath::Asin(FMath::Clamp(Pass/FMath::Max(1.,Wide),-1.,1.))-FMath::Atan2(X*Omega,V))/Omega;
            Rate=FMath::Clamp((1.-HangReach)/FMath::Max(.03,Left-.03),1.1,7.);
        }
        HangReach=FMath::Min(1.,HangReach+Rate*Dt);
        if (!Onwards)
        {
            // Hold on beside the other hand and rest, or wait at the end.
            Next=HangOn[K];
            const double Ahead=(Here.Along|Way)<0.?-1.:1.;
            Travel=HangAt[K]+Ahead*25.*S;
            if (Travel<20. || Travel>Here.Length-5.) Travel=HangAt[K]-Ahead*25.*S;
        }
        HangOn[Other]=Next;
        HangAt[Other]=Travel;
        const FVector Was=Holds[Other].Point;
        HangHold(Other,0);
        // Down past the chest and up to the bark again.
        const double U=FMath::SmoothStep(0.,1.,HangReach);
        const FVector Shoulder=GetActorTransform().TransformPosition(Pose[Id.FindChecked(Other?TEXT("upperR"):TEXT("upperL"))].GetLocation());
        const double Drop=FMath::Clamp((FMath::Min(HangFrom.Z,Holds[Other].Point.Z)-Shoulder.Z)*1.05,0.,95.*S);
        const FVector Goal=Holds[Other].Point;
        const FQuat Grip=Holds[Other].Rotation;
        const FVector Beside=FRotator(0,Heading,0).Quaternion().RotateVector(FVector::RightVector)*(Other?-1.:1.);
        FVector Hand=FMath::Lerp(HangFrom,Goal,U)+(Beside*(9.*S)-FVector(0,0,Drop))*FMath::Square(FMath::Sin(PI*U));
        // No faster than an arm can follow.
        const FVector Go=Hand-Was;
        if (HangReach>.02 && Go.Size()>1000.*Dt && HangReach<1.) Hand=Was+Go.GetClampedToMaxSize(1000.*Dt);
        Holds[Other].Point=Hand;
        Holds[Other].Rotation=FQuat::Slerp(HangGripFrom,Grip,U);
        const auto Ahead=Valley->LimbAt(Next,Travel);
        const FVector Up=HangHook(Ahead.Limb,Ahead.Travel,HangAside)-HangBob;
        const double Longest=HangLength(Ahead.Radius);
        const bool Within=Up.Size()<1.07*Longest && Up.Size2D()<.68*Longest;
        // Where the wood climbs it pulls itself up, and takes a shorter step.
        if (HangReach>=1. && Onwards) HangWait+=1.4*Dt;
        if (Onwards && Within && HangReach>.9 && X>0. && (V<=35.*S || X>=.97*.5*Reachable))
        {
            HangHold(Other,0);
            Holds[Other].Locked=true;
            HangHand=Other;
            HangReach=HangWait=0;
            HangPrior=HangPivot;
            HangPivot=HangHook(Ahead.Limb,Ahead.Travel,HangAside);
            HangPass=0;
            HangPassTime=FMath::Min((Run?.14:.16)+FMath::Abs(Height(HangPivot)-HangBob.Z)/(120.*S),.42);
            HangSpeed*=.97;
            JoltSpeed-=FMath::Min(26.,.055*V);
            ++HangHolds;
        }
        else if (!Onwards && HangReach>=1.) { HangHold(Other,0); Holds[Other].Locked=true; HangReach=0; }
    }
    if (Valley->HeightAt(Pos)>Pos.Z+12.*S) { KeepEnds(); HangShift=1; Mode=EMove::Idle; Pos.Z=Valley->HeightAt(Pos); Cooldown=.4; return; }
    if (Jump) LetGo(Push>.1?Wish.GetSafeNormal():Way,false);
    else if (Grab) StartTurnover(true);
    // Nothing left to reach: up on top, where it can walk on or leap.
    else if ((Going && HangWait>(HangDone?.35:1.1)) || (Across && HangWait>.6) || (Push>.1 && HangTight>.4)) StartTurnover(true);
    // From the last hold over to the trunk that it swings at.
    else if (Going && !Led && V>0. && X>-10.*S && GrabTrunk(Way,Run)) return;
    // At the end of the wood it flings itself across to the next limb.
    else if (Going && !Onwards && !HangDone && Wide>.36*Reachable && V>0. && X*Omega>.6*V) { LetGo(Way,true); HangDone=Hanging(); }
}

// Look for a limb that a fling along `Way` can reach, and set the flight so
// that the hands meet it.
bool APrimalPawn::AimLeap(FVector Way,FVector Thrown)
{
    const double S=FMath::Max(BodyScale,.8);
    const FVector Hips=Pos+FVector(0,0,HangHips*BodyScale);
    TArray<int32> Close;
    Valley->LimbsNear(Hips,760.*S,Close);
    double Best=1.e9;
    FVector Velocity=FVector::ZeroVector, Beside=HangAside;
    for (int32 I:Close)
    {
        if (I==HangOn[0] || I==HangOn[1]) continue;
        for (int J=0;J<7;++J)
        {
            const auto To=Valley->OnLimb(I,Hips+Way*(110.+95.*J)*S);
            if (To.Radius<4. || To.Travel<25. || To.Length-To.Travel<12.) continue;
            const FVector Hook=HangHook(To.Limb,To.Travel,Hips-To.Middle), Flat(Hook.X-Hips.X,Hook.Y-Hips.Y,0);
            const double Far=Flat.Size();
            if (Far<90.*S || Far>520.*S || (Flat|Way)<.65*Far) continue;
            // The hips arrive below and a little behind the hold.
            const double Long=HangLength(To.Radius);
            const FVector Goal=Hook-Flat/Far*(.42*Long)-FVector(0,0,.86*Long);
            const FVector Go=Goal-Hips;
            // The flight that takes the least effort, a little flatter.
            const double Air=FMath::Clamp(.92*FMath::Sqrt(Go.Size()/900.),.24,.80);
            const double Pace=Go.Size2D()/Air, Up=Go.Z/Air+900.*Air;
            // Good timing, on the way up, gives the most height and reach.
            if (Pace>(520.+.35*FMath::Max(0.,Thrown|Flat/Far))*FMath::Sqrt(S) || Up>(600.+.8*FMath::Max(0.,Thrown.Z))*FMath::Sqrt(S) || Up<-150.) continue;
            bool Blocked=false;
            for (int N:Nearby)
            {
                const auto& T=Valley->Trees[N];
                if (Goal.Z>T.Base.Z+T.Height) continue;
                const FVector Gap(T.Base.X-Hips.X,T.Base.Y-Hips.Y,0), Run(Go.X,Go.Y,0);
                const double At=FMath::Clamp((Gap|Run)/FMath::Max(1.,Run.SizeSquared()),0.,1.);
                Blocked|=(Gap-Run*At).Size()<T.Radius+36.*BodyScale;
            }
            if (Blocked) continue;
            const double Room=(To.Along|Way)>0.?To.Length-To.Travel:To.Travel;
            const double Cost=FMath::Abs(Far-330.*S)+.8*FMath::Abs(Go.Z)+260.*(1.-(Flat|Way)/Far)-.35*FMath::Min(Room,400.);
            if (Cost<Best)
            {
                Best=Cost;
                CatchGoal=I;
                CatchAt=To.Travel;
                Beside=Hips-To.Middle;
                CatchLeft=Air;
                Velocity=FVector(Go.X/Air,Go.Y/Air,Up);
            }
        }
    }
    if (Best==1.e9) return false;
    HangAside=Beside;
    Speed=FVector(Velocity.X,Velocity.Y,0);
    Lift=Velocity.Z;
    return true;
}

// Off the wood with the speed of the swing. `Aimed` only if it leads to a limb.
void APrimalPawn::LetGo(FVector Way,bool Aimed)
{
    const FVector Off=HangBob-HangPivot;
    const FVector Thrown(HangSpeed.X,HangSpeed.Y,-(HangSpeed.X*Off.X+HangSpeed.Y*Off.Y)/FMath::Min(-1.,Off.Z));
    if (AimLeap(Way,Thrown))
    {
        // The arms and the kick of the legs throw it forwards first.
        FlingLeft=FlingTime=.16;
        FlingFrom=FVector(HangSpeed.X,HangSpeed.Y,HangRise);
        FlingTo=Speed+FVector(0,0,Lift);
        Speed=HangSpeed;
        return;
    }
    if (Aimed) return;
    else
    {
        Leaping=false;
        Speed=HangSpeed*1.08;
        Lift=Thrown.Z+(Speed.Size()>90.?110.:0.);
        CatchGoal=INDEX_NONE;
    }
    OffTheWood();
}

void APrimalPawn::Fling(double Dt)
{
    FlingLeft=FMath::Max(0.,FlingLeft-Dt);
    const double U=FMath::SmoothStep(0.,1.,1.-FlingLeft/FlingTime);
    const FVector Go=FMath::Lerp(FlingFrom,FlingTo,U);
    HangBob+=Go*Dt;
    Pos=HangBob-FVector(0,0,HangHips*BodyScale);
    Speed=FVector(Go.X,Go.Y,0);
    if (FlingLeft>0) return;
    // Off, on the arc that brings the hands to the wood.
    const auto To=Valley->LimbAt(CatchGoal,CatchAt);
    const FVector Hook=HangHook(To.Limb,To.Travel,HangAside), Flat(Hook.X-HangBob.X,Hook.Y-HangBob.Y,0);
    const double Long=HangLength(To.Radius);
    const FVector Way=Hook-Flat.GetSafeNormal()*(.42*Long)-FVector(0,0,.86*Long)-HangBob;
    CatchLeft=Go.Size2D()>200.?FMath::Clamp(Way.Size2D()/Go.Size2D(),CatchLeft-FlingTime,CatchLeft):CatchLeft-.5*FlingTime;
    CatchLeft=FMath::Max(.12,CatchLeft);
    // Never faster upwards than it was thrown.
    while (CatchLeft<.8 && Way.Z/CatchLeft+900.*CatchLeft>FMath::Max(Go.Z,200.)+40. && 900.*CatchLeft*CatchLeft<Way.Z) CatchLeft+=.02;
    Speed=FVector(Way.X,Way.Y,0)/CatchLeft;
    Lift=Way.Z/CatchLeft+900.*CatchLeft;
    Leaping=true;
    OffTheWood();
}

void APrimalPawn::OffTheWood()
{
    KeepEnds();
    HangShift=1;
    LetGoOf=HangOn[HangHand];
    LeapFrom=LetGoOf;
    LeapGoal=INDEX_NONE;
    Mode=Lift>0?EMove::Jump:EMove::Fall;
    Cooldown=.35;
    HangTurn=FlingLeft=0;
}

bool APrimalPawn::GrabTrunk(FVector Way,bool Run)
{
    double Best=92.*BodyScale;
    int Close=INDEX_NONE;
    for (int I:Nearby)
    {
        const auto& T=Valley->Trees[I];
        const FVector Gap(Pos.X-T.Base.X,Pos.Y-T.Base.Y,0);
        const double Far=Gap.Size();
        if (Pos.Z<T.Base.Z-60. || Pos.Z>T.Base.Z+T.Height-60. || Far<1. || (Way|Gap)>-.6*Far || Far-T.Radius>=Best) continue;
        Best=Far-T.Radius;
        Close=I;
    }
    if (Close==INDEX_NONE) return false;
    KeepEnds();
    HangShift=1;
    Tree=Close;
    Outward=FVector(Pos.X-Valley->Trees[Tree].Base.X,Pos.Y-Valley->Trees[Tree].Base.Y,0).GetSafeNormal();
    LeftLimb=HangOn[HangHand];
    OnwardLimb=INDEX_NONE;
    OnwardLeap=false;
    LimbUnderfoot=INDEX_NONE;
    Leaping=CarryOut=false;
    Lift=0;
    Mount(Run);
    Mode=EMove::Climb;
    Speed=FVector::ZeroVector;
    return true;
}

// In the air: close the hands on the limb that it flew to, or on any limb
// within reach while the grab key is down.
bool APrimalPawn::CatchLimb(bool Reaching)
{
    const FVector Hips=Pos+FVector(0,0,HangHips*BodyScale);
    if (CatchGoal!=INDEX_NONE)
    {
        const auto On=Valley->LimbAt(CatchGoal,CatchAt);
        const double Long=HangLength(On.Radius);
        const FVector Gap=HangHook(On.Limb,On.Travel,HangAside)-Hips;
        if (CatchLeft>.03 && Gap.Size()>.93*Long) return false;
        if (Gap.Size()<1.25*Long && Gap.Z>.2*Long)
        {
            // Catch with the hand on that side.
            const FVector Side=FRotator(0,Heading,0).Quaternion().RotateVector(FVector::RightVector);
            const int Hand=(Gap|Side)>=0.?0:1;
            StartHang(CatchGoal,CatchAt,Hand);
            return true;
        }
        if (CatchLeft<-.15) CatchGoal=INDEX_NONE;
        return false;
    }
    if (!Reaching) return false;
    Valley->LimbsNear(Hips,260.*BodyScale,Around);
    double Best=1.e9;
    int32 Limb=INDEX_NONE;
    double Travel=0;
    for (int32 I:Around)
    {
        if (I==LetGoOf && Cooldown>0) continue;
        const auto On=Valley->OnLimb(I,Hips+Speed*.05);
        const FVector Gap=HangHook(On.Limb,On.Travel,Hips-On.Middle)-Hips;
        const double Long=HangLength(On.Radius);
        if (On.Radius<4. || Gap.Size()>1.04*Long || Gap.Z<.35*Long || On.Travel<20. || Gap.Size()>=Best) continue;
        Best=Gap.Size();
        Limb=I;
        Travel=On.Travel;
    }
    if (Limb==INDEX_NONE) return false;
    StartHang(Limb,Travel,StepCount%2);
    return true;
}

// From the top of a limb round its side to hang below it, or back up.
void APrimalPawn::StartTurnover(bool Up)
{
    const int32 Limb=Up?HangOn[HangHand]:LimbUnderfoot;
    const auto On=Valley->OnLimb(Limb,Pos);
    double Travel=FMath::Clamp(On.Travel,30.,FMath::Max(31.,On.Length-22.));
    // It comes up clear of the trunk.
    for (int J=0;Up && J<12 && Travel<On.Length-32.;++J)
    {
        const auto At=Valley->LimbAt(Limb,Travel);
        bool Blocked=false;
        for (int I:Nearby)
        {
            const auto& T=Valley->Trees[I];
            Blocked|=At.Middle.Z-T.Base.Z<T.Height && FVector::Dist2D(At.Middle,T.Base)<T.Radius+34.*BodyScale;
        }
        if (!Blocked) break;
        Travel+=10.;
    }
    // Not beside a trunk, where there is no room to swing.
    if (!Up)
    {
        const auto At=Valley->LimbAt(Limb,Travel);
        for (int I:Nearby)
        {
            const auto& T=Valley->Trees[I];
            if (At.Middle.Z-T.Base.Z<T.Height && FVector::Dist2D(At.Middle,T.Base)<T.Radius+62.*BodyScale) return;
        }
        Speed=FVector::ZeroVector;
        StartHang(Limb,Travel,0);
    }
    else { KeepEnds(); HangShift=1; HangOn[0]=HangOn[1]=Limb; }
    HangUp=Up;
    const auto At=Valley->LimbAt(Limb,Travel);
    const FVector Side(-At.Along.Y,At.Along.X,0);
    const double Off=(HangBob-At.Middle)|Side;
    // On the side where it already is.
    HangSide=FMath::Abs(Off)>4.?FMath::Sign(Off):StepCount%2?1.:-1.;
    HangAside=Side*HangSide;
    HangTime=Up?.95:.80;
    HangTurn=HangTime;
    const double Ahead=(At.Along|FRotator(0,Heading,0).Vector())<0.?-1.:1.;
    // Both hands hold on in front of the chest, one ahead of the other.
    for (int I=0;I<2;++I)
    {
        HangAt[I]=Travel+Ahead*(I==0?21.:-4.)*BodyScale;
        Holds[I].Locked=true;
        HangHold(I,Up?0.:1.);
    }
    HangPivot=HangPrior=HangHook(At.Limb,At.Travel,HangAside);
    HangPass=1;
    HangSlip=FVector::ZeroVector;
    HangSlip.X=1; // set by the first step of the turn
}

void APrimalPawn::Turnover(double Dt)
{
    const double S=BodyScale;
    const auto At=Valley->LimbAt(HangOn[0],.5*(HangAt[0]+HangAt[1]));
    const FVector Side=FVector(-At.Along.Y,At.Along.X,0)*HangSide;
    const double Long=HangLength(At.Radius), Beside=At.Radius+27.*S, Above=At.Top-At.Middle.Z+HangHips*S;
    auto Path=[&](double U)
    {
        const double Angle=PI*(FMath::SmoothStep(0.,1.,U)-.5);
        const double Far=U<.5?FMath::Lerp(Long,Beside,FMath::SmoothStep(0.,.5,U)):FMath::Lerp(Beside,Above,FMath::SmoothStep(.5,1.,U));
        return At.Middle+(HangHook(At.Limb,At.Travel,Side)-At.Middle)*(1.-FMath::SmoothStep(0.,.5,U))+Side*(FMath::Cos(Angle)*Far)+FVector(0,0,FMath::Sin(Angle)*Far);
    };
    const FVector Before=HangBob;
    if (HangTurn==HangTime)
    {
        HangSlip=HangBob-Path(HangUp?0.:1.);
        // The swing carries on into it.
        HangCarry=(HangSpeed+FVector(0,0,HangRise))*HangTime+HangSlip*2.;
    }
    HangTurn=FMath::Max(0.,HangTurn-Dt);
    const double Done=1.-HangTurn/HangTime, U=HangUp?Done:1.-Done;
    HangBob=Path(U)+(HangSlip+HangCarry*Done)*FMath::Square(1.-Done);
    Pos=HangBob-FVector(0,0,HangHips*S);
    Speed=FVector::ZeroVector;
    const double Over=FMath::SmoothStep(.12,.55,U);
    for (int I=0;I<2;++I) HangHold(I,Over);
    Energy-=Dt*(HangUp?.06:.01);
    if (HangTurn>0) return;
    if (HangUp)
    {
        KeepEnds();
        HangShift=1;
        Mode=EMove::Idle;
        LimbUnderfoot=HangOn[0];
        Pos=FVector(At.Middle.X,At.Middle.Y,At.Top);
        Lift=0;
        Cooldown=.3;
        return;
    }
    // The swing down goes on as a sway below the limb.
    HangSpeed=(HangBob-Before)/FMath::Max(.001,Dt)*.6;
    HangRise=HangSpeed.Z;
    HangFresh=true;
    HangSpeed.Z=0;
    HangSpeed=HangSpeed.GetClampedToMaxSize(120.);
    HangRope=FMath::Max(30.,(HangBob-HangPivot).Size());
    HangGive=0;
    HangHand=0;
}
