// Leaps through the canopy: one key leaps to the hold that the stick or the
// view points at, on top of a limb, below it by the hands or on a trunk.
// Included by PrimalMotion.cpp.

// A flight from the feet to a point: seconds in the air. Faster is flatter.
double APrimalPawn::FlightTime(FVector Way,double Pace)
{
    const double Quick=FMath::Clamp(Pace/500.,0.,1.);
    const double Flat=.30-.06*Quick+Way.Size2D()/(950.+150.*Quick);
    const double Rise=Way.Z>-22.?FMath::Sqrt((Way.Z+22.)/450.):0.;
    // Even a drop starts with a spring.
    const double Drop=Way.Z<0.?(120.+FMath::Sqrt(14400.-3600.*Way.Z))/1800.:0.;
    return FMath::Max3(Flat,Rise,Drop);
}

// Is there room for the body on the way? The wood at both ends does not count.
bool APrimalPawn::ClearFlight(FVector From,FVector Go,double Up,double Air,int32 FromLimb,int32 ToLimb,int ToTrunk)
{
    const double S=BodyScale;
    for (int K=1;K<8;++K)
    {
        const double T=Air*K/8.;
        const FVector P=From+FVector(Go.X,Go.Y,0)*(K/8.)+FVector(0,0,Up*T-900.*T*T+58.*S);
        for (int I:Nearby)
        {
            if (I==ToTrunk || (I==Tree && K<4)) continue;
            const auto& Trunk=Valley->Trees[I];
            if (P.Z<Trunk.Base.Z+Trunk.Height && FVector::Dist2D(P,Trunk.Base)<Trunk.Radius+30.*S) return false;
        }
        for (int32 I:InTheWay)
        {
            if ((I==FromLimb && K<5) || (I==ToLimb && K>2)) continue;
            const auto On=Valley->OnLimb(I,P);
            if (On.Radius>7. && FMath::Square(On.Aside)+FMath::Square(P.Z-On.Middle.Z)<FMath::Square(On.Radius+30.*S)) return false;
        }
    }
    return true;
}

// The best hold in a direction. `Wide` also takes one far off to the side, for
// the end of a limb where there is nothing else.
bool APrimalPawn::FindLeap(FVector Way,double Pace,bool Wide,FLeapGoal& Best)
{
    const double S=BodyScale, Spring=FMath::Max(S,.88), Quick=FMath::Clamp(Pace/500.,0.,1.);
    const double Reach=(340.+270.*Quick)*Spring, Least=Wide?.2:.64;
    Way=Way.GetSafeNormal2D();
    const int32 Own=LimbUnderfoot;
    const FVector Hips=Pos+FVector(0,0,HangHips*S);
    Valley->LimbsNear(Pos,Reach+130.,InTheWay);
    Best=FLeapGoal();
    for (int32 I:InTheWay)
    {
        if (I==Own || (LimbGoal!=INDEX_NONE && I!=LimbGoal)) continue;
        for (int K=0;K<7;++K)
        {
            const auto To=Valley->OnLimb(I,Pos+Way*(50.+.16*Reach*K));
            const FVector Gap(To.Middle.X-Pos.X,To.Middle.Y-Pos.Y,To.Top-Pos.Z);
            const double Flat=Gap.Size2D(), Straight=(Gap|Way)/FMath::Max(1.,Flat);
            if (To.Radius<4.5 || Flat<(Wide?25.:70.) || Straight<Least || Gap.Z<-420.*Spring) continue;
            if (Flat>Reach+.3*FMath::Clamp(-Gap.Z,0.,400.) || To.Length-To.Travel<30.) continue;
            const double Leads=To.Along|Way, Room=Leads>0.?To.Length-To.Travel:To.Travel;
            double Cost=3.2*FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Straight,-1.,1.)))+.25*FMath::Abs(Flat-.55*Reach)
                +(Gap.Z>0.?1.1*Gap.Z:-.5*Gap.Z)+80.*(1.-FMath::Abs(Leads))+90.*FMath::Max(0.,1.-Room/260.);
            // One that has just been left leads back.
            if (I==LeapFrom) Cost+=90.;
            if (Own!=INDEX_NONE && Valley->Limbs[I].Tree==Valley->Limbs[Own].Tree) Cost+=40.;
            if (Gap.Z<=88.*Spring)
            {
                if (Cost>=Best.Cost) continue;
                const double Air=FlightTime(Gap,Pace), Up=Gap.Z/Air+900.*Air;
                if (!ClearFlight(Pos,Gap,Up,Air,Own,I,INDEX_NONE)) continue;
                Best=FLeapGoal();
                Best.Cost=Cost;
                Best.Limb=I;
                Best.Place=FVector(To.Middle.X,To.Middle.Y,To.Top);
                Best.Air=Air;
                Best.Lift=Up;
                Best.Pace=FVector(Gap.X,Gap.Y,0)/Air;
                continue;
            }
            // Too high to land on. The hands may reach it.
            const FVector Hook=HangHook(To.Limb,To.Travel,Hips-To.Middle), Over(Hook.X-Hips.X,Hook.Y-Hips.Y,0);
            const double Long=HangLength(To.Radius), Far=Over.Size();
            Cost+=60.-.5*Gap.Z;
            if (Cost>=Best.Cost || Far<60.*S || To.Travel<25.) continue;
            const FVector Go=Hook-Over/Far*(.42*Long)-FVector(0,0,.86*Long)-Hips;
            const double Air=FMath::Clamp(.92*FMath::Sqrt(Go.Size()/900.),.26,.85), Up=Go.Z/Air+900.*Air;
            if (Up>660.*Spring || Go.Size2D()/Air>(560.+200.*Quick)*Spring || !ClearFlight(Pos,Go,Up,Air,Own,I,INDEX_NONE)) continue;
            Best=FLeapGoal();
            Best.Cost=Cost;
            Best.Limb=I;
            Best.Hands=true;
            Best.Travel=To.Travel;
            Best.Aside=Hips-To.Middle;
            Best.Air=Air;
            Best.Lift=Up;
            Best.Pace=FVector(Go.X,Go.Y,0)/Air;
        }
    }
    for (int I:Nearby)
    {
        if (I==Tree || LimbGoal!=INDEX_NONE) continue;
        const auto& T=Valley->Trees[I];
        FVector Gap(T.Base.X-Pos.X,T.Base.Y-Pos.Y,0);
        const double Far=Gap.Size(), Flat=Far-T.Radius-42.*S, Straight=(Gap|Way)/FMath::Max(1.,Far);
        if (Flat<60. || Flat>Reach || Straight<FMath::Max(Least,.55) || Pos.Z<T.Base.Z+20. || Pos.Z>T.Base.Z+T.Height-120.) continue;
        const double Cost=3.2*FMath::RadiansToDegrees(FMath::Acos(FMath::Min(1.,Straight)))+.25*FMath::Abs(Flat-.55*Reach)+95.;
        if (Cost>=Best.Cost) continue;
        Gap*=Flat/Far;
        const double Air=FlightTime(Gap+FVector(0,0,20),Pace), Up=20./Air+900.*Air;
        if (!ClearFlight(Pos,Gap,Up,Air,Own,INDEX_NONE,I)) continue;
        Best=FLeapGoal();
        Best.Cost=Cost;
        Best.Trunk=I;
        Best.Air=Air;
        Best.Lift=Up;
        Best.Pace=Gap/Air;
    }
    return Best.Cost<1.e8;
}

void APrimalPawn::TakeLeap(const FLeapGoal& Goal)
{
    if (Mode==EMove::Climb)
    {
        // Both feet drive off the bark before they leave it.
        PushOff=1;
        for (int I=0;I<2;++I) PushPoint[I]=Holds[I+2].Point;
    }
    LeapFrom=LetGoOf=LimbUnderfoot;
    LeapGoal=Goal.Hands?INDEX_NONE:Goal.Limb;
    LeapTree=Goal.Trunk;
    LeapAim=Goal.Place;
    LeapLeft=Goal.Air;
    CatchGoal=INDEX_NONE;
    if (Goal.Hands)
    {
        CatchGoal=Goal.Limb;
        CatchAt=Goal.Travel;
        CatchLeft=Goal.Air;
        HangAside=Goal.Aside;
    }
    Mode=EMove::Jump;
    Tree=-1;
    LimbUnderfoot=INDEX_NONE;
    MountLeft=0;
    Lift=Goal.Lift;
    Speed=Goal.Pace;
    Leaping=true;
    CarryOut=false;
    JumpWait=0;
    Cooldown=.35;
}

// The jump key on a limb. Returns false for a free jump.
bool APrimalPawn::LeapFromLimb(FVector Wish)
{
    const FVector Way=Wish.IsZero()?FRotator(0,Yaw,0).Vector():Wish.GetSafeNormal2D();
    const auto On=Valley->OnLimb(LimbUnderfoot,Pos);
    const double Along=Way|On.Along, Pace=FMath::Max(0.,Speed|Way);
    FLeapGoal Goal;
    if (FindLeap(Way,Pace,false,Goal)) { TakeLeap(Goal); return true; }
    // Nothing else there: a bound along its own limb.
    const double Far=(150.+.28*Pace)*FMath::Max(BodyScale,.88), Room=Along>0.?On.Length-On.Travel:On.Travel;
    if (FMath::Abs(Along)>.45 && Room>Far+40.)
    {
        const auto To=Valley->LimbAt(LimbUnderfoot,On.Travel+(Along>0.?Far:-Far));
        LeapTo(LimbUnderfoot,FVector(To.Middle.X,To.Middle.Y,To.Top));
        return true;
    }
    if (FMath::Abs(Along)>.45 && FindLeap(Way,Pace,true,Goal)) { TakeLeap(Goal); return true; }
    // Close to the ground it may jump down. High up, where there is nothing to
    // take hold of, it only hops: letting go is for hanging below the limb.
    if (Pos.Z-Valley->HeightAt(Pos+Way*200.)>380.)
    {
        LeapTo(LimbUnderfoot,FVector(On.Middle.X,On.Middle.Y,On.Top));
        return true;
    }
    LeapFrom=LetGoOf=LimbUnderfoot;
    LimbUnderfoot=INDEX_NONE;
    Speed+=Way*FMath::Max(0.,260.-(Speed|Way));
    Cooldown=.5;
    return false;
}

// The jump key on a trunk: to where the stick points, or the view when it
// looks away from the bark.
bool APrimalPawn::LeapFromTrunk(FVector Stick)
{
    const FVector Look=FRotator(0,Yaw,0).Vector();
    const bool Away=(Look|Outward)>-.35;
    FVector Way=Stick.RotateAngleAxis(Yaw,FVector::UpVector);
    const bool Into=Way.Size()>.3 && (Way|Outward)<-.35*Way.Size();
    if (Way.Size()<.3 || Into) Way=Away?Look:Outward;
    FLeapGoal Goal;
    if (Into && !Away)
    {
        // Pushing on past the trunk: the best hold to either side of it.
        FLeapGoal Each;
        for (double Turn:{-55.,55.,-80.,80.})
            if (FindLeap(Look.RotateAngleAxis(Turn,FVector::UpVector),220.,false,Each) && Each.Cost+FMath::Abs(Turn)<Goal.Cost) { Goal=Each; Goal.Cost+=FMath::Abs(Turn); }
    }
    if (Goal.Cost>1.e8 && !FindLeap(Way,220.,false,Goal)) return false;
    TakeLeap(Goal);
    return true;
}

// Running along a limb into its trunk, a player wants to get to the other
// side. Look for the limb there that leads on, and the shorter free way round.
void APrimalPawn::LookBeyond(FVector Way)
{
    const auto& T=Valley->Trees[Tree];
    Way=Way.GetSafeNormal2D();
    TArray<int32> Close;
    Valley->LimbsNear(T.Base,T.Radius+120.,Close);
    double Best=1.e9;
    for (int32 I:Close)
    {
        if (!Valley->Rooted(I,Tree) || I==LimbUnderfoot) continue;
        auto On=Valley->OnLimb(I,Pos);
        On=Valley->OnLimb(I,T.Base+On.Along*(T.Radius+74.*BodyScale));
        const double Same=On.Along|Way, Above=On.Top-Pos.Z;
        if (Same<.35 || Above>330. || Above<-260. || On.Length<250.) continue;
        const double Cost=300.*(1.-Same)+(Above>0.?1.:.8)*FMath::Abs(Above);
        if (Cost<Best) { Best=Cost; OnwardLimb=I; }
    }
    if (OnwardLimb==INDEX_NONE)
    {
        // Or a leap from the far side of the trunk.
        const FVector Here=Pos;
        const int32 Limb=LimbUnderfoot;
        LimbUnderfoot=INDEX_NONE;
        Pos=FVector(T.Base.X,T.Base.Y,Pos.Z)+Way*(T.Radius+35.*BodyScale);
        FLeapGoal Goal;
        OnwardLeap=FindLeap(Way,220.,false,Goal);
        Pos=Here;
        LimbUnderfoot=Limb;
        OnwardWay=Way;
        if (!OnwardLeap) return;
    }
    // Not through another limb on the way round.
    const FVector Side=OnwardLeap?Way:Valley->OnLimb(OnwardLimb,T.Base+Way*(T.Radius+74.*BodyScale)).Middle-T.Base;
    const double Turn=FMath::FindDeltaAngleDegrees(Outward.Rotation().Yaw,Side.Rotation().Yaw);
    double Price[2]={FMath::Abs(Turn),360.-FMath::Abs(Turn)};
    for (int32 I:Close)
    {
        if (!Valley->Rooted(I,Tree) || I==OnwardLimb || I==LimbUnderfoot) continue;
        const auto On=Valley->OnLimb(I,T.Base+Valley->OnLimb(I,Pos).Along*(T.Radius+40.*BodyScale));
        if (On.Top<Pos.Z-10. || On.Middle.Z-On.Radius>Pos.Z+130.*BodyScale) continue;
        const double At=FMath::FindDeltaAngleDegrees(Outward.Rotation().Yaw,(On.Middle-T.Base).Rotation().Yaw);
        const bool Between=Turn>0.?At>0. && At<Turn:At<0. && At>Turn;
        Price[Between?0:1]+=200.;
    }
    OnwardSide=(Turn>0.?1.:-1.)*(Price[0]<=Price[1]?1.:-1.);
}

// The way round the trunk while the stick still points on. Any other push
// gives the climb back to the player.
FVector APrimalPawn::RoundTrunk(FVector Stick)
{
    if (Stick.X<.3 || FMath::Abs(Stick.Y)>.6) { if (Stick.Size()>.1) { OnwardLimb=INDEX_NONE; OnwardLeap=false; } return Stick; }
    if (MountLeft>0) return Stick;
    const auto& T=Valley->Trees[Tree];
    if (OnwardLeap)
    {
        const double Left=FMath::FindDeltaAngleDegrees(Outward.Rotation().Yaw,OnwardWay.Rotation().Yaw);
        if (FMath::Abs(Left)<70.) OnwardSide=Left>0.?1.:-1.;
        if (FMath::Abs(Left)>14.) return FVector(.05,-OnwardSide,0);
        FLeapGoal Goal;
        OnwardLeap=false;
        if (FindLeap(OnwardWay,220.,false,Goal)) TakeLeap(Goal);
        return Stick;
    }
    auto On=Valley->OnLimb(OnwardLimb,Pos);
    On=Valley->OnLimb(OnwardLimb,T.Base+On.Along*(T.Radius+74.*BodyScale));
    const double Turn=FMath::FindDeltaAngleDegrees(Outward.Rotation().Yaw,(On.Middle-T.Base).Rotation().Yaw);
    const double Arc=FMath::DegreesToRadians(FMath::Abs(Turn))*T.Radius, Above=On.Top-Pos.Z;
    // Once it is close it takes the short way.
    if (FMath::Abs(Turn)<70.) OnwardSide=Turn>0.?1.:-1.;
    const double Side=Arc>.5*On.Radius?-OnwardSide:0.;
    const double Up=FMath::Clamp((Above-12.*BodyScale)/(40.*BodyScale),-1.,1.);
    return FVector(FMath::Abs(Up)<.05?.05:Up,Side,0).GetClampedToMaxSize(1.);
}
