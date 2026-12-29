// Past a trunk without stopping. When a limb goes on behind the trunk that the
// chimp runs up to, it bounds round: the hands and then the feet strike the
// bark, with the belly turned towards it. Where only a leap leads on, it kicks
// off from the bark. Included by PrimalPose.cpp.

// The way past, from 0 to 1: round the trunk at arm's length.
FVector APrimalPawn::PassPoint(double U) const
{
    const auto& T=Valley->Trees[PassTree];
    const FVector A=HaulFrom-T.Base, B=HaulTo-T.Base;
    const double Near=T.Radius+49.*BodyScale;
    const double Far=Near+(A.Size2D()-Near)*FMath::Square(FMath::Max(0.,1.-U/.45))+(B.Size2D()-Near)*FMath::Square(FMath::Max(0.,1.-(1.-U)/.45));
    const FVector Way=FRotator(0,A.Rotation().Yaw+HaulArc*FMath::Lerp(U,FMath::SmoothStep(0.,1.,U),.5),0).Vector();
    return FVector(T.Base.X+Way.X*Far,T.Base.Y+Way.Y*Far,FMath::Lerp(HaulFrom.Z,HaulTo.Z,FMath::SmoothStep(.05,.95,U))+4.*PassHop*U*(1.-U));
}

// Is there room for the body between the other limbs and trunks?
bool APrimalPawn::ClearPass(int32 FromLimb,int32 ToLimb)
{
    const double S=BodyScale;
    for (int K=1;K<12;++K)
    {
        const FVector P=PassPoint(K/12.)+FVector(0,0,58.*S);
        for (int I:Nearby)
        {
            const auto& Trunk=Valley->Trees[I];
            if (I!=PassTree && P.Z<Trunk.Base.Z+Trunk.Height && FVector::Dist2D(P,Trunk.Base)<Trunk.Radius+30.*S) return false;
        }
        for (int32 I:Around)
        {
            if ((I==FromLimb && K<6) || (I==ToLimb && K>6)) continue;
            const auto On=Valley->OnLimb(I,P);
            if (On.Radius>7. && FMath::Square(On.Aside)+FMath::Square(P.Z-On.Middle.Z)<FMath::Square(On.Radius+28.*S)) return false;
        }
    }
    return true;
}

bool APrimalPawn::StartPass(FVector Way)
{
    // The troop picks its own way.
    if (Way.IsZero() || LimbGoal!=INDEX_NONE || Cooldown>0. || Recovery>0.) return false;
    const int32 From=LimbUnderfoot;
    const int Trunk=Valley->Limbs[From].Tree;
    if (!Valley->Trees.IsValidIndex(Trunk) || !Valley->Rooted(From,Trunk)) return false;
    const auto& T=Valley->Trees[Trunk];
    const FVector Gap(Pos.X-T.Base.X,Pos.Y-T.Base.Y,0);
    const double Far=Gap.Size(), S=BodyScale;
    if (Far>T.Radius+92.+.15*Speed.Size2D() || (Way|Gap)>-.5*Far*Way.Size()) return false;
    Way=Way.GetSafeNormal2D();
    HaulFrom=Pos;
    PassTree=Trunk;
    Valley->LimbsNear(T.Base,T.Radius+170.,Around);
    // The shorter free way round, a little higher over a limb in the way.
    auto Free=[&](int32 To)
    {
        const double Turn=FMath::FindDeltaAngleDegrees(Gap.Rotation().Yaw,(HaulTo-T.Base).Rotation().Yaw);
        for (int K=0;K<4;++K)
        {
            HaulArc=K%2?Turn-(Turn>0.?360.:-360.):Turn;
            PassHop=(K<2?22.:70.)*S;
            if (FMath::Abs(HaulArc)<250. && ClearPass(From,To)) return true;
        }
        return false;
    };
    int32 Next=INDEX_NONE;
    double Best=1.e9;
    for (int32 I:Around)
    {
        if (I==From || !Valley->Rooted(I,Trunk)) continue;
        const auto On=Valley->OnLimb(I,T.Base+Valley->OnLimb(I,Pos).Along*(T.Radius+90.*S));
        const double Same=On.Along|Way, Above=On.Top-Pos.Z, Cost=300.*(1.-Same)+FMath::Abs(Above);
        if (Same<.35 || Above>170.*S || Above<-260.*S || On.Length<250. || Cost>=Best) continue;
        HaulTo=FVector(On.Middle.X,On.Middle.Y,Valley->OnLimb(I,On.Middle).Top);
        if (Free(I)) { Best=Cost; Next=I; }
    }
    if (Next!=INDEX_NONE)
    {
        const auto On=Valley->OnLimb(Next,T.Base+Valley->OnLimb(Next,Pos).Along*(T.Radius+90.*S));
        HaulTo=FVector(On.Middle.X,On.Middle.Y,Valley->OnLimb(Next,On.Middle).Top);
        Free(Next);
    }
    else
    {
        // Or a leap from the far side.
        HaulTo=FVector(T.Base.X,T.Base.Y,Pos.Z)+Way*(T.Radius+49.*S);
        FLeapGoal Goal;
        Pos=HaulTo;
        LimbUnderfoot=INDEX_NONE;
        const bool Leads=FindLeap(Way,330.,false,Goal);
        Pos=HaulFrom;
        LimbUnderfoot=From;
        if (!Leads || !Free(INDEX_NONE)) { PassTree=INDEX_NONE; return false; }
        OnwardWay=Way;
    }
    PassLeap=Next==INDEX_NONE;
    PassPace=FMath::Clamp(Speed.Size2D(),330.,470.)*FMath::Max(S,.8);
    HaulLeft=HaulTime=1.;
    // No other trunk catches it on the way.
    Cooldown=9.;
    for (int I=0;I<4;++I)
    {
        HaulRest[I]=Shown[I];
        // The belly faces the bark, so the limbs on that side are the upper ones.
        const bool Hand=I<2, Upper=(HaulArc>0.)==(I%2==0);
        const double Mid=PassTouch(I);
        const FVector Hips=PassPoint(Mid), Along=(PassPoint(Mid+.03)-Hips).GetSafeNormal2D();
        FVector Pad=Hips+Along*((Hand?44.:-16.)*S);
        const FVector N=(Pad-T.Base).GetSafeNormal2D();
        Pad.Z=Hips.Z+(Hand?Upper?84.:50.:Upper?58.:30.)*S;
        const double Bark=Valley->BarkRadius(Trunk,N,Pad.Z)+(Hand?2.5:1.2)*S;
        Holds[I].Point=FVector(T.Base.X+N.X*Bark,T.Base.Y+N.Y*Bark,Pad.Z);
        Holds[I].Rotation=BarkGrip(I,N,Pad.Z,0.);
    }
    LimbUnderfoot=Next;
    LeapFrom=LetGoOf=From;
    Mode=EPrimalMotion::Jump;
    Leaping=CarryOut=false;
    return true;
}

// When a hand or foot is on the bark: the hands first, the upper one ahead.
double APrimalPawn::PassTouch(int I) const
{
    const bool Upper=(HaulArc>0.)==(I%2==0);
    const double Mid=I<2?(Upper?.30:.39):(Upper?.63:.55);
    return PassLeap?Mid*1.25:Mid;
}

void APrimalPawn::Pass(double Dt)
{
    const auto& T=Valley->Trees[PassTree];
    // At an even pace, however the way bends.
    double U=1.-HaulLeft;
    U=FMath::Min(1.,U+Dt*PassPace*.02/FMath::Max(1.,(PassPoint(U+.02)-PassPoint(U)).Size()));
    HaulLeft=1.-U;
    const FVector Next=PassPoint(U);
    Speed=FVector(Next.X-Pos.X,Next.Y-Pos.Y,0)/FMath::Max(Dt,.001);
    Lift=(Next.Z-Pos.Z)/FMath::Max(Dt,.001);
    Pos=Next;
    if (Speed.Size()>1.) Heading+=FMath::FindDeltaAngleDegrees(Heading,Speed.Rotation().Yaw)*(1.-FMath::Exp(-Dt*13.));
    Energy-=Dt*.05;
    if (HaulLeft>0.) return;
    const int Trunk=PassTree;
    PassTree=INDEX_NONE;
    Cooldown=0;
    if (!PassLeap)
    {
        const auto On=Valley->OnLimb(LimbUnderfoot,Pos);
        Speed=On.Along*(((On.Along|Speed)<0.?-1.:1.)*PassPace);
        Lift=0;
        Mode=EPrimalMotion::Walk;
        return;
    }
    // Both feet kick off from the bark.
    Tree=Trunk;
    Outward=(Pos-T.Base).GetSafeNormal2D();
    FLeapGoal Goal;
    if (FindLeap(OnwardWay,PassPace,false,Goal))
    {
        TakeLeap(Goal);
        PushOff=1;
        for (int I=0;I<2;++I) PushPoint[I]=Holds[I+2].Point;
        return;
    }
    Mount(false);
    Mode=EPrimalMotion::Climb;
    Speed=FVector::ZeroVector;
    Lift=0;
}

FVector APrimalPawn::PassLimb(int I,double Dt,FQuat& Grip)
{
    const FTransform& Actor=GetActorTransform();
    const double U=1.-HaulLeft, Mid=PassTouch(I);
    const double Touch=FMath::SmoothStep(Mid-.24,Mid-.10,U)*(1.-FMath::SmoothStep(Mid+.10,Mid+.24,U));
    // The feet push off from the limb first.
    const double Stay=I<2?0.:1.-FMath::SmoothStep(.03,.17,U);
    FVector Goal=AirLimb(I,Dt);
    Goal=FMath::Lerp(Goal,Actor.InverseTransformPosition(HaulRest[I]),Stay);
    Goal=FMath::Lerp(Goal,Actor.InverseTransformPosition(Holds[I].Point),Touch);
    Grip=FQuat::Slerp(Grip,Actor.InverseTransformRotation(Holds[I].Rotation),Touch);
    return AirPad[I]=Goal;
}
