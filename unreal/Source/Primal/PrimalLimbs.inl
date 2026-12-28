// Limbs as ground: getting onto one, keeping balance on it and crossing to
// the next. Included by PrimalMotion.cpp. Without limbs in the level, or on
// the soil, none of this changes anything.

// What the hands and feet stand on: the bark of the limb under the chimp, or
// else the soil and its rocks. The camera, river and coat keep asking for the
// soil. A pad reaches up a rock only as far as a bent limb allows. Tall rocks
// are climbed as the body comes up.
double APrimalPawn::Footing(FVector P) const
{
    return LimbUnderfoot==INDEX_NONE?Valley->HeightAt(P)+FMath::Min(Valley->RockLift(P),Boulder+34.*BodyScale):Bare(P);
}

double APrimalPawn::Bare(FVector P) const
{
    const double Soil=Valley->HeightAt(P);
    if (LimbUnderfoot==INDEX_NONE) return Soil;
    const auto On=Valley->OnLimb(LimbUnderfoot,P);
    return On && On.Aside<On.Radius+31.*BodyScale?FMath::Max(Soil,On.Top):Soil;
}

double APrimalPawn::Ride() const { return Bare(Pos)+(LimbUnderfoot==INDEX_NONE?Boulder:0.); }

// Only the slope along the limb. Its round sides are not a hillside.
FVector APrimalPawn::FootingSlope(FVector P) const
{
    if (LimbUnderfoot==INDEX_NONE) return Valley->Gradient(P);
    const auto On=Valley->OnLimb(LimbUnderfoot,P);
    const auto Back=Valley->OnLimb(LimbUnderfoot,On.Middle-On.Along*35.), Front=Valley->OnLimb(LimbUnderfoot,On.Middle+On.Along*35.);
    const double Flat=FMath::Max(1.,Front.Travel-Back.Travel);
    return On.Along*FMath::Clamp((Front.Middle.Z-Back.Middle.Z)/Flat,-1.1,1.1);
}

// Brings a hand or foot in from the air beside the limb.
FVector APrimalPawn::Narrow(FVector P) const
{
    if (LimbUnderfoot==INDEX_NONE) return P;
    const auto On=Valley->OnLimb(LimbUnderfoot,P);
    const double Most=On.Radius*.6;
    if (!On || On.Aside<=Most) return P;
    const FVector In=On.Middle+(P-On.Middle).GetSafeNormal2D()*Most;
    return FVector(In.X,In.Y,P.Z);
}

// Which limb, if any, carries the chimp or would catch it.
void APrimalPawn::FindPerch()
{
    if (Valley->Limbs.IsEmpty() || Climbing() || Hanging() || Mode==EMove::Swim) { LimbUnderfoot=INDEX_NONE; return; }
    if (Airborne())
    {
        if (Leaping)
        {
            // The limb it jumped for comes before any other in between.
            const auto On=Valley->OnLimb(LeapGoal,Pos);
            if (On && On.Aside<=On.Radius+30.*BodyScale) { LimbUnderfoot=On.Top<=Pos.Z+15.*BodyScale?LeapGoal:INDEX_NONE; return; }
        }
        // Only one that the feet have not passed yet.
        LimbUnderfoot=Valley->LimbUnder(Pos,-1.e9,Pos.Z+2.,14.*BodyScale).Limb;
        // Nor the one that it has just left.
        if ((Leaping || Cooldown>0) && LimbUnderfoot==LeapFrom) LimbUnderfoot=INDEX_NONE;
        return;
    }
    if (LimbUnderfoot!=INDEX_NONE)
    {
        const auto On=Valley->OnLimb(LimbUnderfoot,Pos);
        if (On && On.Aside<=On.Radius+30.*BodyScale) return;
    }
    LimbUnderfoot=Valley->LimbUnder(Pos,Pos.Z-28.,Pos.Z+28.,8.*BodyScale).Limb;
}

// Jump so that the feet come down on a point.
void APrimalPawn::LeapTo(int32 Goal,FVector Target)
{
    LeapFrom=LimbUnderfoot;
    LeapGoal=Goal;
    const FVector Way=Target-Pos;
    const double Air=FMath::Max(.30+Way.Size2D()/950.,FMath::Sqrt(FMath::Max(0.,Way.Z+22.)/450.));
    Mode=EMove::Jump;
    Tree=-1;
    LimbUnderfoot=INDEX_NONE;
    MountLeft=0;
    Lift=Way.Z/Air+900.*Air;
    Speed=FVector(Way.X,Way.Y,0)/Air;
    Leaping=true;
    EdgeTime=0;
}

// A hand must not reach for bark that a limb grows out of, or for bark above
// it while the shoulders are still below: the arm would go through the wood.
// Such a hold moves round the trunk to the side where the body passes.
FVector APrimalPawn::BesideLimbs(FVector Radial,double Height)
{
    if (Valley->Limbs.IsEmpty()) return Radial;
    const auto& T=Valley->Trees[Tree];
    Valley->LimbsNear(Pos,150.,Around);
    for (int32 I:Around)
    {
        if (Valley->Limbs[I].Tree!=Tree) continue;
        auto On=Valley->OnLimb(I,Pos);
        On=Valley->OnLimb(I,T.Base+On.Along*(T.Radius+20.*BodyScale));
        const double Room=On.Radius+15.*BodyScale;
        const double Under=On.Middle.Z-Height;
        if (Under>Room || Pos.Z+75.*BodyScale>On.Middle.Z+On.Radius) continue;
        const double Side=(On.Middle-T.Base).Rotation().Yaw;
        const double Hold=FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(Side,Radial.Rotation().Yaw))*T.Radius;
        const double Chest=FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(Side,Outward.Rotation().Yaw))*T.Radius;
        const double Way=ClimbSide!=0.?ClimbSide:Chest<0.?-1.:1.;
        const double Need=FMath::Sqrt(FMath::Max(0.,Room*Room-FMath::Square(FMath::Max(0.,Under))));
        if (Hold*Way>=Need || (Hold*Way<-Need && Chest*Way<0.)) continue;
        Radial=FRotator(0,Side+FMath::RadiansToDegrees(FMath::Min(Need/T.Radius,2.))*Way,0).Vector();
    }
    return Radial;
}

// While climbing up, or down onto one, change over to a limb of this trunk.
// Returns true when the chimp has left the bark. `Aside` is a sideways push
// around the trunk, in the units of the stick, that keeps the body clear of
// a limb overhead. Going up it hauls itself over the edge, see Haul().
bool APrimalPawn::StepOntoLimb(double Up,double& Aside)
{
    Aside=0;
    if (Valley->Limbs.IsEmpty() || MountLeft>0 || Up==0) return false;
    const auto& T=Valley->Trees[Tree];
    Valley->LimbsNear(Pos,150.,Around);
    bool Passing=false;
    for (int32 I:Around)
    {
        if (Valley->Limbs[I].Tree!=Tree) continue;
        // A place on top, clear of the trunk.
        auto On=Valley->OnLimb(I,Pos);
        On=Valley->OnLimb(I,T.Base+On.Along*(T.Radius+74.*BodyScale));
        const FVector Out=(On.Middle-T.Base).GetSafeNormal2D();
        const double Turn=FMath::UnwindDegrees(Out.Rotation().Yaw-Outward.Rotation().Yaw);
        const double Arc=FMath::DegreesToRadians(FMath::Abs(Turn))*T.Radius;
        const double Above=On.Top-Pos.Z;
        const double Room=On.Radius+44.*BodyScale;
        const bool Beside=Arc<FMath::Max(150.*BodyScale,Room+40.*BodyScale) && Above<62.*BodyScale && Above>-55.*BodyScale;
        if (I==LeftLimb) { Passing|=Beside; if (Beside) continue; }
        const bool Below=Up<0 && Arc<On.Radius+30.*BodyScale && Above<0. && Above>-30.*BodyScale;
        if (Up>0?Beside:Below)
        {
            const double Bark=T.Radius+30.*BodyScale;
            // Around the bark first when the limb is far round to the side.
            Pos=T.Base+FVector(Outward.X*Bark,Outward.Y*Bark,Pos.Z-T.Base.Z);
            PushOff=1;
            for (int J=0;J<2;++J) PushPoint[J]=Holds[J+2].Point;
            const FVector Place(On.Middle.X,On.Middle.Y,On.Top);
            if (Up>0) StartHaul(I,Place);
            else LeapTo(I,Place);
            LeftLimb=I;
            Cooldown=.5+HaulLeft;
            CarryOut=true;
            return true;
        }
        if (Up>0 && Arc<Room && Above>=62.*BodyScale && Above<62.*BodyScale+2.*On.Radius+175.*BodyScale)
        {
            // Keep to one side, also where a second limb is close by.
            if (ClimbSide==0.) ClimbSide=Turn>0.?-1.:1.;
            Aside=ClimbSide;
            // Not up into it before the body is past its side.
            if (Arc<On.Radius+26.*BodyScale)
                ClimbRoom=FMath::Min(ClimbRoom,FMath::Clamp((Above-2.*On.Radius-112.*BodyScale)/(24.*BodyScale),0.,1.));
        }
    }
    if (Aside==0.) ClimbSide=0;
    if (!Passing) LeftLimb=INDEX_NONE;
    return false;
}

// A push along the limb follows its bends. Returns the wish to walk with.
FVector APrimalPawn::AlongLimb(FVector Wish,double Dt)
{
    const auto Here=Valley->OnLimb(LimbUnderfoot,Pos);
    const FVector Ahead=Valley->OnLimb(LimbUnderfoot,Here.Middle+Here.Along*30.).Along;
    if (Wish.IsZero()) { CarryOut=false; EdgeTime=0; return Wish; }
    const double Push=Wish.Size();
    if (CarryOut)
    {
        // The stick still points at the trunk that the chimp climbed up. Walk
        // out until the camera has come round behind it or the stick rests.
        const double Most=230.*Dt;
        Yaw+=FMath::Clamp(FMath::FindDeltaAngleDegrees(Yaw,Ahead.Rotation().Yaw)*(1.-FMath::Exp(-4.5*Dt)),-Most,Most);
        if (FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw,Ahead.Rotation().Yaw))<12.) CarryOut=false;
        return Ahead*Push;
    }
    const double Share=(Wish|Ahead)/Push;
    // A short push to the side is a slip of the thumb. A longer one means it.
    EdgeTime=FMath::Abs(Share)<.5?EdgeTime+Dt:0.;
    if (EdgeTime>.38) return Wish;
    return FMath::Abs(Share)<.5?FVector::ZeroVector:Ahead*(Share>0.?Push:-Push);
}

// After moving: stay on top, cross to the next limb, or step off the side.
void APrimalPawn::KeepBalance(FVector Wish,double Dt)
{
    const auto On=Valley->OnLimb(LimbUnderfoot,Pos);
    const FVector Side=FVector(Pos.X-On.Middle.X,Pos.Y-On.Middle.Y,0);
    if (EdgeTime>.38)
    {
        if (On.Aside<On.Radius*.8) return;
        Mode=EMove::Fall;
        Lift=0;
        LeapFrom=LimbUnderfoot;
        LimbUnderfoot=INDEX_NONE;
        EdgeTime=0;
        Cooldown=.5;
        return;
    }
    const FVector Back=Side*(1.-FMath::Exp(-7.*Dt));
    Pos-=Back;
    const FVector Rest=Side-Back;
    if (Rest.Size2D()>On.Radius*.5) Pos-=Rest.GetSafeNormal2D()*(Rest.Size2D()-On.Radius*.5);
    const FVector Along=On.Along*(Speed|On.Along);
    Speed=Along+(Speed-Along)*FMath::Exp(-12.*Dt);
    const double Left=On.Length-On.Travel;
    if (Wish.IsZero() || (Wish|On.Along)<=0. || Left>135.*BodyScale) return;
    // Near the end. Look for another limb within one bound, straight on or
    // to the side, and rather one that leads further.
    const FVector Way=Wish.GetSafeNormal2D();
    // The young one leaps nearly as far as the adults.
    const double Spring=FMath::Max(BodyScale,.88);
    double Best=1.e9;
    int32 Next=INDEX_NONE;
    FVector Target=FVector::ZeroVector;
    Valley->LimbsNear(Pos,330.*Spring,Around);
    for (int32 I:Around)
    {
        if (I==LimbUnderfoot) continue;
        for (int K=0;K<4;++K)
        {
            const auto To=Valley->OnLimb(I,Pos+Way*(40.+75.*K)*Spring);
            const FVector Gap(To.Middle.X-Pos.X,To.Middle.Y-Pos.Y,To.Top-Pos.Z);
            const double Flat=Gap.Size2D();
            if (To.Radius<4.5 || Flat<25. || Flat>300.*Spring || Gap.Z>85.*Spring || Gap.Z<-190.*Spring) continue;
            if ((Gap|Way)<.2*Flat || To.Length-To.Travel<30.) continue;
            const double Cost=Flat+1.2*FMath::Abs(Gap.Z)-90.*(Valley->Limbs[I].Tree!=Valley->Limbs[LimbUnderfoot].Tree);
            if (Cost<Best) { Best=Cost; Next=I; Target=FVector(To.Middle.X,To.Middle.Y,To.Top); }
        }
    }
    if (Best<1.e9 && Left<(Best<120.?135.:70.)*BodyScale) { LeapTo(Next,Target); Cooldown=.6; return; }
    if (Left<14.)
    {
        // Nowhere to go. Wait at the end instead of walking into the air.
        const auto End=Valley->OnLimb(LimbUnderfoot,On.Middle-On.Along*(14.-Left));
        Pos.X=End.Middle.X;
        Pos.Y=End.Middle.Y;
        Speed=FVector::ZeroVector;
    }
}
