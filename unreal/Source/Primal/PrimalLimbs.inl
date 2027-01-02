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
    const double Bark=On && On.Aside<On.Radius+31.*BodyScale?FMath::Max(Soil,On.Top):Soil;
    return NestAt==INDEX_NONE?Bark:NestFloor(P,Bark);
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
    if (LimbUnderfoot==INDEX_NONE || (NestAt!=INDEX_NONE && Valley->NestDone[NestAt]>Valley->NestFloors)) return P;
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
    LeapTree=INDEX_NONE;
    LeapAim=Target;
    LeapLeft=Air;
    JumpWait=0;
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
        if (!Valley->Rooted(I,Tree)) continue;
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
        if (!Valley->Rooted(I,Tree) || (OnwardLimb!=INDEX_NONE && I!=OnwardLimb && I!=LeftLimb && Up<.5)) continue;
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
        if ((LimbGoal==INDEX_NONE || I==LimbGoal) && (Up>0?Beside:Below))
        {
            const double Bark=T.Radius+30.*BodyScale;
            // Around the bark first when the limb is far round to the side.
            Pos=T.Base+FVector(Outward.X*Bark,Outward.Y*Bark,Pos.Z-T.Base.Z);
            PushOff=1;
            for (int J=0;J<2;++J) PushPoint[J]=Holds[J+2].Point;
            // The top right above the middle. Beside it the bark is lower.
            const FVector Place(On.Middle.X,On.Middle.Y,Valley->OnLimb(I,On.Middle).Top);
            if (Up>0) StartHaul(I,Place);
            else LeapTo(I,Place);
            LeftLimb=I;
            OnwardLimb=INDEX_NONE;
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

// Where limbs touch, it walks on along the one that leads where the stick
// points: out on a fork, back to the limb that carries it, or across.
void APrimalPawn::TakeFork(FVector Way)
{
    const auto On=Valley->OnLimb(LimbUnderfoot,Pos);
    auto Leads=[&](const APrimalForest::FPerch& P)
    {
        const double Share=Way|P.Along, Room=Share>0.?P.Length-P.Travel:P.Travel;
        // Too short to be a way.
        return Room<(Share>0.?100.:45.)*BodyScale?-1.:FMath::Abs(Share);
    };
    const double Kept=Leads(On);
    double Best=FMath::Max(-.5,Kept);
    int32 Next=INDEX_NONE;
    double Top=0;
    Valley->LimbsNear(Pos,40.,Around);
    for (int32 I:Around)
    {
        if (I==LimbUnderfoot || (LimbGoal!=INDEX_NONE && I!=LimbGoal)) continue;
        const auto To=Valley->OnLimb(I,Pos);
        // A fork starts inside the limb that carries it, so at its foot a young
        // chimp climbs up on thicker wood than it would step onto elsewhere.
        if (To.Radius<5. || To.Aside>To.Radius*.9+4. || FMath::Abs(To.Top-On.Top)>24.*BodyScale+(On.Travel<To.Radius?To.Radius:0.)) continue;
        // A fork is a side way, taken when the stick means it. The way back
        // onto the limb that leads on to the next tree is easy.
        const double Share=I==LimbGoal?2.:Leads(To)-(Kept<0.?0.:Valley->Rooted(I,Valley->Limbs[I].Tree)?.06:.34);
        if (Share>Best) { Best=Share; Next=I; Top=To.Top; }
    }
    if (Next==INDEX_NONE) return;
    // The body rises or sinks to the new wood over a few steps.
    StepUp+=On.Top-Top;
    LimbUnderfoot=Next;
}

// A push along the limb follows its bends. Returns the wish to walk with.
FVector APrimalPawn::AlongLimb(FVector Wish,double Dt)
{
    if (Wish.IsZero()) { CarryOut=false; return Wish; }
    const double Push=Wish.Size();
    TakeFork(Wish/Push);
    const auto Here=Valley->OnLimb(LimbUnderfoot,Pos);
    const FVector Ahead=Valley->OnLimb(LimbUnderfoot,Here.Middle+Here.Along*30.).Along;
    if (CarryOut)
    {
        // The stick still points at the trunk that the chimp climbed up. Walk
        // out until the camera has come round behind it or the stick rests.
        const double Most=230.*Dt;
        Yaw+=FMath::Clamp(FMath::FindDeltaAngleDegrees(Yaw,Ahead.Rotation().Yaw)*(1.-FMath::Exp(-4.5*Dt)),-Most,Most);
        if (FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw,Ahead.Rotation().Yaw))<12.) CarryOut=false;
        return Ahead*Push;
    }
    // It keeps its balance: nobody steps off a limb by a push to the side.
    // Across the limb it stops and looks that way, ready to leap.
    const double Share=(Wish|Ahead)/Push;
    if (FMath::Abs(Share)>.28) return Ahead*(Share>0.?Push:-Push);
    const FVector Facing=FRotator(0,Heading,0).Vector();
    const double Lies=(Ahead*((Facing|Ahead)<0.?-1.:1.)).Rotation().Yaw;
    const double Goal=Lies+FMath::Clamp(FMath::FindDeltaAngleDegrees(Lies,Wish.Rotation().Yaw),-42.,42.);
    Heading+=FMath::Clamp(FMath::FindDeltaAngleDegrees(Heading,Goal)*(1.-FMath::Exp(-7.*Dt)),-200.*Dt,200.*Dt);
    return FVector::ZeroVector;
}

// After moving: stay on top, or cross to the next limb.
void APrimalPawn::KeepBalance(FVector Wish,double Dt)
{
    const auto On=Valley->OnLimb(LimbUnderfoot,Pos);
    const FVector Side=FVector(Pos.X-On.Middle.X,Pos.Y-On.Middle.Y,0)-FVector::CrossProduct(FVector::UpVector,On.Along).GetSafeNormal2D()*LimbAside;
    const FVector Back=Side*(1.-FMath::Exp(-7.*Dt));
    Pos-=Back;
    const FVector Rest=Side-Back;
    if (Rest.Size2D()>On.Radius*.5) Pos-=Rest.GetSafeNormal2D()*(Rest.Size2D()-On.Radius*.5);
    const FVector Along=On.Along*(Speed|On.Along);
    Speed=Along+(Speed-Along)*FMath::Exp(-12.*Dt);
    const double Left=On.Length-On.Travel;
    const double Pace=FMath::Max(0.,Speed|On.Along);
    if (Wish.IsZero() || (Wish|On.Along)<=0. || Left>(135.+.12*Pace)*BodyScale) return;
    // Near the end. Look for another hold within one bound, straight on or to
    // the side, and rather one that leads further.
    FLeapGoal Goal;
    if (Cooldown<=0 && FindLeap(StickWay,Pace,true,Goal) && Left<(Goal.Pace.Size()*Goal.Air<120.?135.:70.+.12*Pace)*BodyScale) { TakeLeap(Goal); return; }
    if (Left<14.)
    {
        // Nowhere to go. Wait at the end instead of walking into the air.
        const auto End=Valley->OnLimb(LimbUnderfoot,On.Middle-On.Along*(14.-Left));
        Pos.X=End.Middle.X;
        Pos.Y=End.Middle.Y;
        Speed=FVector::ZeroVector;
    }
}
