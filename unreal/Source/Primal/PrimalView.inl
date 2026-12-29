// Where the follow camera stands. Included by PrimalMotion.cpp.

// How far the view back from a point is open, up to `Full`. Trunks and thick
// limbs close it. Set `Solid` when a trunk does, which the camera may not pass.
double APrimalPawn::OpenView(FVector From,FVector Back,double Full,double Margin,bool& Solid) const
{
    double Open=Full;
    Solid=false;
    const double Flat=Back.Size2D();
    const FVector Way=Back.GetSafeNormal2D();
    for (int I:Nearby)
    {
        const auto& Trunk=Valley->Trees[I];
        const FVector Gap=Trunk.Base-From;
        const double Depth=(Gap.X*Way.X+Gap.Y*Way.Y)/Flat, Side=FMath::Abs(Gap.X*Way.Y-Gap.Y*Way.X), R=Trunk.Radius+Margin;
        // A giant goes on above the part that can be climbed.
        const double Top=Trunk.Base.Z+Trunk.Height+(Trunk.Height>900.?600.:0.);
        if (Depth<=0 || Depth>Full+R || Side>=R || From.Z+Depth*Back.Z>Top) continue;
        const double Hit=FMath::Max(0.,Depth-FMath::Sqrt(R*R-Side*Side)/Flat);
        if (Hit<Open) { Open=Hit; Solid=true; }
    }
    for (int32 I:Overhead)
    {
        const auto& Line=Valley->Lines[I];
        for (int K=0;K+1<Line.Num();++K)
        {
            const FVector A(Line[K].X,Line[K].Y,Line[K].Z), B(Line[K+1].X,Line[K+1].Y,Line[K+1].Z);
            const double R=.5*(Line[K].W+Line[K+1].W);
            // Thin wood may cross the picture.
            if (R<10.) continue;
            // Closest points of the view and this piece of the limb.
            const FVector U=B-A, W=From-A;
            const double Uu=U|U, Bu=Back|U, Bw=Back|W, Uw=U|W, Det=Uu-Bu*Bu;
            double S=Det>1.e-6*Uu?FMath::Clamp((Bu*Uw-Uu*Bw)/Det,0.,Full):0.;
            const double T=FMath::Clamp((Bu*S+Uw)/Uu,0.,1.);
            S=FMath::Clamp((A+U*T-From)|Back,0.,Full);
            const double Off=FVector::Distance(From+Back*S,A+U*T), Reach=R+.4*Margin;
            // The chimp may be touching the first of it.
            if (S<45.*BodyScale || Off>=Reach) continue;
            const double Hit=FMath::Max(0.,S-FMath::Sqrt(Reach*Reach-Off*Off));
            if (Hit<Open) { Open=Hit; Solid=false; }
        }
    }
    return Open;
}

bool APrimalPawn::Aloft() const
{
    return !Valley->Limbs.IsEmpty() && (Climbing() || LimbUnderfoot!=INDEX_NONE || HaulLeft>0 || Leaping || Hanging() || Lowered>.05);
}

// What the camera looks at: a low, off-centre view on the ground.
FVector APrimalPawn::FollowTarget(double Look,double Clearance) const
{
    const FVector Right=FVector::UpVector^FRotator(0,Look,0).Vector();
    const double Shoulder=Climbing()?FMath::Min(Zoom*.09,42.):FMath::Min(Zoom*.138,62.);
    return Pos+(FVector(0,0,Climbing()?108.:80.)+Right*Shoulder*Clearance)*BodyScale;
}

// How steeply it looks up, when it has gone over or under something by `Up`.
double APrimalPawn::FollowSlope(double Up) const
{
    const double Level=44.*Lowered-Pitch;
    return FMath::Clamp(Level-Up,FMath::Min(Level,-70.),FMath::Max(Level,50.));
}

// In the trees there is often wood right behind the chimp. The camera then
// steps round it, over it or under it instead of closing up on the fur, and comes back once the
// view from behind is open again.
void APrimalPawn::StepAround(double Dt,double Turned)
{
    const double Full=Zoom*BodyScale, Want=.8*Full;
    if (!Aloft())
    {
        Orbit*=FMath::Exp(-3.*Dt);
        if (FMath::Abs(Orbit)<.05) Orbit=0;
        OrbitUp*=FMath::Exp(-3.*Dt);
        if (FMath::Abs(OrbitUp)<.05) OrbitUp=0;
        return;
    }
    auto Open=[&](double Turn,double Up,double Margin)
    {
        bool Solid;
        return OpenView(FollowTarget(Yaw+Turn,1.),-FRotator(FollowSlope(Up),Yaw+Turn,0).Vector(),Full,Margin,Solid)>=Want;
    };
    // It turns with the look of the player, so hold it back by that much
    // while something is in the way.
    const double Most=Dt*(PassTree==INDEX_NONE && !Leaping?150.:230.)+FMath::Abs(Turned);
    double Goal=Orbit*FMath::Exp(-1.8*Dt), Over=OrbitUp*FMath::Exp(-1.8*Dt);
    if (!Open(Goal,Over,68.))
    {
        Goal=Orbit;
        Over=OrbitUp;
        if (!Open(Orbit,OrbitUp,54.))
        {
            // The nearest open view to either side, above or below, rather
            // towards the middle.
            double Best=1.e9;
            for (int K=0;K<=20;++K) for (double Side:{-1.,1.}) for (double Raise:{0.,-14.,14.,-28.,28.,-42.,42.})
            {
                const double Turn=Orbit+Side*6.*K, Up=OrbitUp+Raise;
                // Not back through what it has just stepped round.
                const double Cost=6.*K+.25*FMath::Abs(Turn)+(K && Side*Orbit<0.?60.*FMath::Min(1.,FMath::Abs(Orbit)/30.):0.)+FMath::Abs(Raise)+.25*FMath::Abs(Up);
                if (Cost>=Best || FMath::Abs(Turn)>150. || (Raise!=0. && FMath::Abs(Up)>45.) || !Open(Turn,Up,54.)) continue;
                Best=Cost;
                Goal=Turn;
                Over=Up;
            }
            // Only as far as it needs to go.
            double Near=0, Beyond=1;
            for (int K=0;K<6 && Best<1.e9;++K)
            {
                const double Half=.5*(Near+Beyond);
                (Open(FMath::Lerp(Orbit,Goal,Half),FMath::Lerp(OrbitUp,Over,Half),54.)?Beyond:Near)=Half;
            }
            Goal=FMath::Lerp(Orbit,Goal,Beyond);
            Over=FMath::Lerp(OrbitUp,Over,Beyond);
        }
    }
    const double Part=FMath::Min(1.,Most/FMath::Max(1.e-6,FMath::Max(FMath::Abs(Goal-Orbit),FMath::Abs(Over-OrbitUp))));
    Orbit+=(Goal-Orbit)*Part;
    OrbitUp+=(Over-OrbitUp)*Part;
}

// Thick wood slides past beside the lens. It never shows cut open.
FVector APrimalPawn::KeepClear(FVector At,double Dt)
{
    NearCut=FMath::Clamp(.3*Boom,10.,90.);
    LensShift*=FMath::Exp(-4.*Dt);
    FVector Eye=At+LensShift;
    double Room=1.e9;
    for (int Round=0;Round<3;++Round)
    {
        Room=1.e9;
        for (int32 I:Overhead)
        {
            const auto& Line=Valley->Lines[I];
            for (int K=0;K+1<Line.Num();++K)
            {
                const FVector A(Line[K].X,Line[K].Y,Line[K].Z), U=FVector(Line[K+1].X,Line[K+1].Y,Line[K+1].Z)-A;
                // The nearest bark lies towards the thick end.
                const double Long=U.Size(), Along=((Eye-A)|U)/Long, Taper=FMath::Clamp((Line[K+1].W-Line[K].W)/Long,-.9,.9);
                const double Shift=FVector::Distance(Eye,A+U*(Along/Long))*Taper/FMath::Sqrt(1.-Taper*Taper);
                const double T=FMath::Clamp((Along+Shift)/Long,0.,1.), R=FMath::Lerp(double(Line[K].W),double(Line[K+1].W),T);
                if (R<8.) continue;
                const FVector C=A+U*T;
                if (FVector::Distance(Eye,C)<R+16.) Eye=C+(Eye-C).GetSafeNormal()*(R+16.);
                Room=FMath::Min(Room,FVector::Distance(Eye,C)-R);
            }
        }
        for (int I:Nearby)
        {
            const auto& Trunk=Valley->Trees[I];
            const FVector Off=Eye-Trunk.Base;
            const double Gap=Trunk.Radius+16.-Off.Size2D();
            if (Gap>0 && Eye.Z<Trunk.Base.Z+Trunk.Height+(Trunk.Height>900.?600.:0.)) Eye+=Off.GetSafeNormal2D()*Gap;
        }
    }
    LensShift=Eye-At;
    // The corners of the picture are further away than its middle.
    NearCut=FMath::Clamp(Room/1.35,10.,NearCut);
    return Eye;
}

FVector APrimalPawn::FollowPoint(double Dt)
{
    Delay-=Dt;
    if (Delay<0 && Tree>=0) Yaw+=FMath::FindDeltaAngleDegrees(Yaw,Heading)*(1-FMath::Exp(-5*Dt));
    // Below a limb the view comes from below it as well, and follows along.
    Lowered+=((Hanging()?1.:0.)-Lowered)*(1-FMath::Exp(-3.5*Dt));
    if (Lowered<.001) Lowered=0;
    const double Aside=FMath::FindDeltaAngleDegrees(Yaw,Heading);
    if (Delay<0 && Hanging() && Speed.Size()>90 && FMath::Abs(Aside)<75) Yaw+=Aside*(1-FMath::Exp(-1.6*Dt));
    // Along a limb and on a leap it swings round gently to look ahead, as long as
    // the player pushes forward and leaves the camera alone.
    const bool Forward=StickWay.Size2D()>.1 && FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw,StickWay.Rotation().Yaw))<40;
    const bool AlongWood=(LimbUnderfoot!=INDEX_NONE && HaulLeft<=0) || (Leaping && (LeapGoal!=INDEX_NONE || LeapTree!=INDEX_NONE));
    WoodFollow+=((Delay<0 && Forward && AlongWood && Speed.Size2D()>90 && FMath::Abs(Aside)<75?1.:0.)-WoodFollow)*(1-FMath::Exp(-4*Dt));
    if (WoodFollow>.01) Yaw+=FMath::Clamp(Aside*(1-FMath::Exp(-1.5*Dt)),-75*Dt,75*Dt)*WoodFollow;
    const double Turned=FMath::FindDeltaAngleDegrees(LookYaw,Yaw);
    LookYaw=Yaw;
    const double Full=Zoom*BodyScale;
    Overhead.Reset();
    if (Aloft())
        Valley->LimbsNear(Pos,Full,Overhead);
    StepAround(Dt,Turned);
    const double Look=Yaw+Orbit;
    // Ease back towards the chimp when the camera is pushed forward.
    const FVector Goal=FollowTarget(Look,FMath::Clamp(Boom/Full,.25,1.));
    // It does not bob up and down with every swing.
    const double Level=FMath::Lerp(Focus.Z,Goal.Z,1-FMath::Exp(-FMath::Lerp(16.,4.5,Lowered)*Dt));
    Focus=FMath::Lerp(Focus,Goal,1-FMath::Exp(-16*Dt));
    Focus.Z=Level;
    const FVector Back=-FRotator(FollowSlope(OrbitUp),Look,0).Vector();
    bool Solid=false;
    bool Soil=false;
    double Safe=OpenView(Focus,Back,Full,24.,Solid);
    if (Safe<Full) Safe=FMath::Max(Overhead.IsEmpty()?90.:62.,Safe);
    for (int J=1;J<=12;J++)
    {
        const double D=Full*J/12;
        const FVector P=Focus+Back*D;
        if (Valley->HeightAt(P)+22>P.Z) { if (D-23<Safe) { Safe=FMath::Max(90.,D-23); Solid=Soil=true; } break; }
    }
    const double Eased=FMath::Lerp(Boom,Safe,1-FMath::Exp(-(Safe<Boom && (Solid || !Aloft())?9.:5.)*Dt));
    // Up in the trees the view closes at a steady pace, also for a trunk: most of
    // what gets in the way is gone again in a moment. The soil never gives way.
    Boom=!Solid?FMath::Max(Eased,Boom-500.*Dt):Soil || !Aloft()?FMath::Min(Safe,Eased):Safe<Boom?FMath::Max(Safe,Boom-700.*Dt):Eased;
    FVector At=KeepClear(Focus+Back*Boom,Dt);
    At.Z=FMath::Max(At.Z,Valley->HeightAt(At)+23);
    return At;
}
