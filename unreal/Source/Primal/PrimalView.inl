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
        if (Depth<=0 || Depth>Full+R || Side>=R || From.Z+Depth*Back.Z>Trunk.Base.Z+Trunk.Height) continue;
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
            if (R<15.) continue;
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

// What the camera looks at: a low, off-centre view on the ground.
FVector APrimalPawn::FollowTarget(double Look,double Clearance) const
{
    const FVector Right=FVector::UpVector^FRotator(0,Look,0).Vector();
    const double Shoulder=Climbing()?FMath::Min(Zoom*.09,42.):FMath::Min(Zoom*.138,62.);
    return Pos+(FVector(0,0,Climbing()?108:80)+Right*Shoulder*Clearance)*BodyScale;
}

// In the trees there is often wood right behind the chimp. The camera then
// steps round it instead of closing up on the fur, and comes back once the
// view from behind is open again.
void APrimalPawn::StepAround(double Dt,double Turned)
{
    const double Full=Zoom*BodyScale, Want=.8*Full;
    const bool Aloft=!Valley->Limbs.IsEmpty() && (Climbing() || LimbUnderfoot!=INDEX_NONE || HaulLeft>0 || Leaping);
    if (!Aloft)
    {
        Orbit*=FMath::Exp(-3.*Dt);
        if (FMath::Abs(Orbit)<.05) Orbit=0;
        return;
    }
    auto Open=[&](double Turn,double Margin)
    {
        bool Solid;
        return OpenView(FollowTarget(Yaw+Turn,1.),-FRotator(-Pitch,Yaw+Turn,0).Vector(),Full,Margin,Solid)>=Want;
    };
    // It turns with the look of the player, so hold it back by that much
    // while something is in the way.
    const double Most=Dt*150.+FMath::Abs(Turned);
    double Goal=Orbit*FMath::Exp(-1.8*Dt);
    if (!Open(Goal,68.))
    {
        Goal=Orbit;
        if (!Open(Orbit,54.))
        {
            // The nearest open view to either side, rather towards the middle.
            double Best=1.e9;
            for (int K=1;K<=20;++K) for (double Side:{-1.,1.})
            {
                const double Turn=Orbit+Side*6.*K;
                if (FMath::Abs(Turn)>115. || !Open(Turn,54.)) continue;
                const double Cost=6.*K+.25*FMath::Abs(Turn);
                if (Cost<Best) { Best=Cost; Goal=Turn; }
            }
            // Only as far as it needs to go.
            double Near=Orbit, Beyond=Goal;
            for (int K=0;K<6 && Goal!=Orbit;++K)
            {
                const double Half=.5*(Near+Beyond);
                (Open(Half,54.)?Beyond:Near)=Half;
            }
            Goal=Beyond;
        }
    }
    Orbit+=FMath::Clamp(Goal-Orbit,-Most,Most);
}

FVector APrimalPawn::FollowPoint(double Dt)
{
    Delay-=Dt;
    if (Delay<0 && Tree>=0) Yaw+=FMath::FindDeltaAngleDegrees(Yaw,Heading)*(1-FMath::Exp(-5*Dt));
    const double Turned=FMath::FindDeltaAngleDegrees(LookYaw,Yaw);
    LookYaw=Yaw;
    const double Full=Zoom*BodyScale;
    Overhead.Reset();
    if (!Valley->Limbs.IsEmpty() && (Climbing() || LimbUnderfoot!=INDEX_NONE || HaulLeft>0 || Leaping))
        Valley->LimbsNear(Pos,Full,Overhead);
    StepAround(Dt,Turned);
    const double Look=Yaw+Orbit;
    // Ease back towards the chimp when the camera is pushed forward.
    Focus=FMath::Lerp(Focus,FollowTarget(Look,FMath::Clamp(Boom/Full,.25,1.)),1-FMath::Exp(-16*Dt));
    const FVector Back=-FRotator(-Pitch,Look,0).Vector();
    bool Solid=false;
    double Safe=OpenView(Focus,Back,Full,24.,Solid);
    if (Safe<Full) Safe=FMath::Max(Overhead.IsEmpty()?90.:62.,Safe);
    for (int J=1;J<=12;J++)
    {
        const double D=Full*J/12;
        const FVector P=Focus+Back*D;
        if (Valley->HeightAt(P)+22>P.Z) { if (D-23<Safe) { Safe=FMath::Max(90.,D-23); Solid=true; } break; }
    }
    const double Eased=FMath::Lerp(Boom,Safe,1-FMath::Exp(-(Safe<Boom?9.:5.)*Dt));
    // A limb may slip past the lens. A trunk or the soil may not.
    Boom=Solid?FMath::Min(Safe,Eased):Eased;
    FVector At=Focus+Back*Boom;
    At.Z=FMath::Max(At.Z,Valley->HeightAt(At)+23);
    return At;
}
