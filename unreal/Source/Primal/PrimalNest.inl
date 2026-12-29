// Building a nest. The chimp sits down where living branches grow on a limb,
// draws them in one after the other, tucks each under the last and lays loose
// leafy twigs on top. Included by PrimalMotion.cpp.

// The nest place within reach on this limb.
int32 APrimalPawn::NestNear() const
{
    if (LimbUnderfoot==INDEX_NONE || Airborne() || Climbing() || Hanging()) return INDEX_NONE;
    int32 Best=INDEX_NONE;
    double Near=170.;
    for (int32 I=0;I<Valley->Nests.Num();++I)
    {
        const auto& Site=Valley->Nests[I];
        const FVector At=Site.Frame.GetLocation();
        // Its own limb, or a fork that starts next to it.
        const double Far=FVector::Dist2D(At,Pos);
        if (Far>=Near || FMath::Abs(At.Z-Pos.Z)>70. || (Site.Limb!=LimbUnderfoot && Valley->OnLimb(Site.Limb,Pos).Aside>45.)) continue;
        Near=Far;
        Best=I;
    }
    return Best;
}

// The next place for a nest, for the mark on the screen. It keeps to one place
// until another is clearly nearer.
int32 APrimalPawn::NestAhead(int32 Kept) const
{
    int32 Best=INDEX_NONE;
    double Near=6000.;
    for (int32 I=0;I<Valley->Nests.Num();++I)
    {
        const double Far=(Valley->Nests[I].Frame.GetLocation()-Pos).Size()-(I==Kept?500.:0.);
        if (Far>=Near || Valley->NestDone[I]>=Valley->NestSteps) continue;
        Near=Far;
        Best=I;
    }
    return Best;
}

bool APrimalPawn::NestReady() const
{
    const int32 Near=NestNear();
    return Near!=INDEX_NONE && Valley->NestDone[Near]>=Valley->NestSteps;
}

void APrimalPawn::LeaveNest()
{
    if (NestAt==INDEX_NONE) return;
    // Step down from the floor of the nest.
    StepUp=FMath::Max(0.,Bare(Pos));
    NestLeft=NestAt;
    NestAt=INDEX_NONE;
    StepUp=FMath::Clamp(StepUp-Bare(Pos),0.,25.);
    NestStep=INDEX_NONE;
    NestSettled=false;
    NestLeave=0;
}

// Where a branch is taken hold of, and which hand leads. A hand keeps its grip
// while the branch comes in, so the whole way has to be within reach.
void APrimalPawn::AimBranch(int Step)
{
    NestStep=Step;
    for (int I=0;I<2;++I) NestFrom[I]=Shown[I];
    const FVector Middle=Valley->Nests[NestAt].Frame.GetLocation();
    const double S=BodyScale;
    NestLead=Step%2;
    if (Step>=Valley->NestBranches)
    {
        // The lining goes all round.
        NestYaw=Heading+(Step%2?70.:-70.);
        return;
    }
    // The branch on five stages of its way, at eleven places along it.
    FVector Path[5][11];
    for (int K=0;K<5;++K)
    {
        const auto Now=Valley->Branch(NestAt,Step,.25*K);
        for (int J=0;J<11;++J) Path[K][J]=Now.At(.30+.06*J)-Middle;
    }
    const bool Floor=Step>=Valley->NestFloors;
    const double Along=Valley->OnLimb(Valley->Nests[NestAt].Limb,Pos).Along.Rotation().Yaw;
    double Best=1.e9;
    for (int A=0;A<24;++A)
    {
        const double Way=Along+15.*A;
        // Until there is a floor it sits along the limb.
        if (!Floor && FMath::Abs(FMath::Sin(FMath::DegreesToRadians(15.*A)))>.65) continue;
        const FVector Front=FRotator(0,Way,0).Vector(), Side=FVector::UpVector^Front;
        const double Turned=.10*FMath::Abs(FMath::FindDeltaAngleDegrees(Heading,Way));
        // It moves up along the limb to a branch that grows too far away.
        for (double Shift:{0.,-24.,24.,-48.,48.}) for (int Hand=0;Hand<2;++Hand)
        {
            const FVector Socket=FRotator(0,Along,0).Vector()*Shift+(Front*2.+Side*(Hand?-27.:27.)+FVector(0,0,Floor?74:68))*S;
            // The hand may slip along the branch as it comes in.
            for (int From=0;From<11;++From) for (int To=FMath::Max(0,From-5);To<FMath::Min(11,From+6);++To)
            {
                double Cost=Turned+.35*FMath::Abs(Shift)+1.1*(20-From-To)+1.6*FMath::Abs(From-To);
                for (int K=0;K<5 && Cost<Best;++K)
                {
                    const FVector P=FMath::Lerp(Path[K][From],Path[K][To],.25*K);
                    const double Far=FVector::Distance(P,Socket)/S;
                    Cost+=3.*FMath::Max(0.,Far-94.)+.8*FMath::Max(0.,34.-Far)+1.2*FMath::Max(0.,8.-(P|Front)/S);
                }
                if (Cost>=Best) continue;
                Best=Cost;
                NestYaw=Way;
                NestLead=Hand;
                NestShift=Shift;
                NestTake[Hand]=.30+.06*From;
                NestSlip=.06*(To-From);
            }
        }
    }
    // The other hand holds on a little closer to the foot of the branch.
    NestTake[1-NestLead]=NestTake[NestLead]-.13;
}

void APrimalPawn::NestWork(double Dt,FVector& Stick,bool& Jump,bool& Grab)
{
    const bool Press=NestPress;
    NestPress=false;
    // A branch that was let go halfway springs back.
    if (NestLeft!=INDEX_NONE)
    {
        double& Done=Valley->NestDone[NestLeft];
        const double Whole=int(Done+1.e-6);
        Done=FMath::Max(Whole,Done-2.2*Dt);
        Valley->ShowNest(NestLeft);
        if (Done<=Whole || NestLeft==NestAt) NestLeft=INDEX_NONE;
    }
    const bool Busy=NestAt!=INDEX_NONE && NestSettled && NestStep!=INDEX_NONE;
    if (!Busy)
    {
        NestEffort*=FMath::Exp(-Dt*5.);
        NestTurn*=FMath::Exp(-Dt*5.);
        for (double& R:NestReach) R*=FMath::Exp(-Dt*6.);
    }
    if (NestAt==INDEX_NONE)
    {
        if (!Press) return;
        NestAt=NestNear();
        if (NestAt==INDEX_NONE) return;
        NestSettled=false;
        NestLeave=0;
        Stick=FVector::ZeroVector;
    }
    else
    {
        // It gets up as soon as the player wants to go on.
        NestLeave=Stick.Size()>.35?NestLeave+Dt:0.;
        if (Press || Jump || Grab || NestLeave>.14 || Airborne() || Climbing() || Hanging() || LimbUnderfoot==INDEX_NONE) { LeaveNest(); return; }
        Stick=FVector::ZeroVector;
    }
    const FVector Gap=(Valley->Nests[NestAt].Frame.GetLocation()-Pos)*FVector(1,1,0);
    if (!NestSettled)
    {
        // First to the middle of the place.
        if (Gap.Size()>14.) { Stick=Gap.GetSafeNormal().RotateAngleAxis(-Yaw,FVector::UpVector)*FMath::Clamp(Gap.Size()/70.,.35,.8); return; }
        NestSettled=true;
        if (Valley->NestDone[NestAt]<=0.) Valley->NestSize[NestAt]=ChimpIndex==2?.72:1.;
        NestStep=INDEX_NONE;
        for (double& R:NestReach) R=0;
    }
    Speed*=FMath::Exp(-Dt*10.);
    // The rump goes to the middle. It rests behind the feet.
    const FVector Ahead=FRotator(0,Heading,0).Vector(), Along=Valley->OnLimb(LimbUnderfoot,Pos).Along;
    const FVector Back=Valley->NestDone[NestAt]>=Valley->NestFloors?Ahead:Along*(Ahead|Along);
    // Along the limb, the way AimBranch() counts it.
    const double Near=NestStep==INDEX_NONE || NestStep>=Valley->NestBranches?0.:NestShift*NestEffort;
    Pos+=(Gap+Along*Near+Back*(FMath::SmoothStep(0.,1.,Sit)*30.*BodyScale))*(1.-FMath::Exp(-Dt*7.));
    double& Done=Valley->NestDone[NestAt];
    if (Done>=Valley->NestSteps)
    {
        // A finished nest is the best place for a rest.
        NestStep=INDEX_NONE;
        Energy+=Dt*.09;
        return;
    }
    if (Sit<.6) return;
    const int Step=int(Done+1.e-6);
    if (Step!=NestStep) AimBranch(Step);
    const double Aside=FMath::FindDeltaAngleDegrees(Heading,NestYaw), Most=165.*Dt;
    Heading+=FMath::Clamp(Aside*(1.-FMath::Exp(-Dt*6.)),-Most,Most);
    const bool Branches=Step<Valley->NestBranches;
    double U=Done-Step;
    // It faces a branch before it takes hold of it.
    const double Lasts=(Branches?1.02:.66)*(ChimpIndex==2?.9:1.);
    U+=Dt/Lasts*(U<.26?FMath::Lerp(1.,.12,FMath::SmoothStep(28.,70.,FMath::Abs(Aside))):
        // Nor does it pull before the hand is there.
        Branches && U<.84?FMath::Lerp(1.,.2,FMath::SmoothStep(0.,9.,Overreach[NestLead])):1.);
    const double Hold=FMath::SmoothStep(0.,.28,U)*(1.-FMath::SmoothStep(.84,1.,U));
    NestReach[0]=NestReach[1]=Hold;
    NestAid+=((NestFar<98.*BodyScale?1.:0.)-NestAid)*(1.-FMath::Exp(-Dt*6.));
    NestEffort+=(FMath::SmoothStep(.02,.20,U)*(1.-FMath::SmoothStep(.84,1.,U))-NestEffort)*(1.-FMath::Exp(-Dt*10.));
    const double Across=FMath::Clamp(Aside/40.,-1.,1.);
    NestTurn+=(Across-NestTurn)*(1.-FMath::Exp(-Dt*5.));
    Done=U>=1.?Step+1.:Step+U;
    Valley->ShowNest(NestAt);
}

// The floor of the nest rises as the first branches go down.
double APrimalPawn::NestFloor(FVector P,double Bark) const
{
    const auto& Site=Valley->Nests[NestAt];
    const double Wide=Site.Frame.GetScale3D().X*Valley->NestSize[NestAt], Far=FVector::Dist2D(P,Site.Frame.GetLocation());
    const double Laid=Valley->NestDone[NestAt], Up=FMath::SmoothStep(1.,double(Valley->NestFloors),Laid)*(1.-FMath::SmoothStep(46.*Wide,66.*Wide,Far));
    return Up<=0.?Bark:FMath::Lerp(Bark,FMath::Max(Bark,Site.Frame.GetLocation().Z+6.5*Wide),Up);
}

double APrimalPawn::NestGrip(int I) const { return NestAt==INDEX_NONE || NestStep==INDEX_NONE || NestStep>=Valley->NestBranches?0.:.9*NestReach[I]; }

void APrimalPawn::NestHand(int I,FVector Root,FVector& Pad,FQuat& Grip)
{
    double Take=NestReach[I];
    if (NestAt==INDEX_NONE || NestStep==INDEX_NONE || Take<=0.) return;
    const FTransform Actor=GetActorTransform();
    const double U=Valley->NestDone[NestAt]-NestStep;
    FVector To;
    if (NestStep<Valley->NestBranches) 
    {
        const double Drawn=Valley->Bent(U);
        To=Valley->Branch(NestAt,NestStep,Drawn).At(NestTake[I]+NestSlip*Drawn);
    }
    else
    {
        // Pat the twigs down, one hand after the other.
        const double Beat=FMath::Sin(PI*FMath::Clamp(2.2*U-.55*(I==NestLead?0:1),0.,1.));
        const FVector Flat=FRotator(0,Heading+(I?1.:-1.)*-24.,0).Vector();
        To=Valley->Nests[NestAt].Frame.GetLocation()+Flat*(38.*BodyScale)+FVector(0,0,(17.+20.*(1.-Beat))*BodyScale);
    }
    To=Actor.InverseTransformPosition(To);
    if (I!=NestLead) NestFar=To.X<Root.X?1.e3:FVector::Distance(To,Root);
    // The second hand only helps where it can.
    if (I!=NestLead) Take*=NestAid;
    const FVector Way=(To-Root).GetSafeNormal();
    // The palm comes down over the branch and the fingers close round it. The
    // arm swings up in front, so the hand never turns over on its way.
    const FVector Level=FVector(Way.X,0,Way.Z).GetSafeNormal();
    double Raised=FMath::Atan2(Level.X,-Level.Z);
    if (Raised<-.5*PI) Raised+=2.*PI;
    const FQuat Close=FQuat::FindBetweenNormals(Level,Way)*FQuat(FVector::RightVector,-Raised-.35);
    const FVector Palm=ContactPoint(I,true)*.72;
    const FVector Goal=To+Close.RotateVector(ContactPoint(I,true)-Palm);
    NestHeld[I]=Actor.TransformPosition(To);
    // Blend the wrist and not the palm, which would swing round it.
    const FVector Whole=ContactPoint(I,true);
    FVector There=Goal-Close.RotateVector(Whole)-Root;
    // The second hand goes round in front of the shoulder and never through it.
    if (I!=NestLead) There.X=FMath::Max(There.X,FMath::Sqrt(FMath::Max(0.,FMath::Square(36.*BodyScale)-There.Y*There.Y-There.Z*There.Z)));
    const FVector Wrist=FMath::Lerp(Pad-Grip.RotateVector(Whole),Root+There,Take);
    Grip=FQuat::Slerp(Grip,Close,Take);
    Pad=Wrist+Grip.RotateVector(Whole);
}
