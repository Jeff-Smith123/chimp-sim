#include "PrimalTroop.h"
#include "PrimalPawn.h"
#include "PrimalForest.h"

using namespace PrimalSocial;

namespace
{
    constexpr double BodyRadius=48.; // space for planted knuckles in a passing pair
    constexpr double MaxSlope=.60;  // choose a detour before the controller starts a slide
    constexpr double MaxDepth=8.;   // keep juveniles on the near bank while foraging
    constexpr double MaxClimb=235.; // lower trunk, below the branch traversal controls
    FVector Flat(FVector V) { V.Z=0; return V; }
}

bool FPrimalTroop::Safe(FVector Point,double Radius,int IgnoreTree) const
{
    if (FMath::Abs(Point.X)>18800. || FMath::Abs(Point.Y)>18800. ||
        Forest.Gradient(Point).Size()>MaxSlope || Forest.River(Point)>Forest.HeightAt(Point)+MaxDepth) return false;
    TArray<int32> Trees;
    Forest.Query(Point,Trees);
    for (int T:Trees)
        if (T!=IgnoreTree && FVector::DistSquared2D(Point,Forest.Trees[T].Base)<FMath::Square(Forest.Trees[T].Radius+Radius)) return false;
    return true;
}

FVector FPrimalTroop::Pick(FVector Center,double Inner,double Outer,int I)
{
    const double Offset=Random.FRand()*360.;
    for (int Trial=0;Trial<24;++Trial)
    {
        const double Distance=Inner+Random.FRand()*(Outer-Inner);
        FVector Here=Center+FRotator(0,Offset+Trial*137.51,0).Vector()*Distance;
        if (!Safe(Here,70.)) continue;
        bool Free=true;
        for (int J=0;J<Count;++J)
            if (J!=I && FVector::Dist2D(Here,At(J))<140.) Free=false;
        if (!Free) continue;
        Here.Z=Forest.HeightAt(Here);
        return Here;
    }
    return At(I);
}

bool FPrimalTroop::PickTree(int I)
{
    int Best=INDEX_NONE;
    double Cost=880.;
    for (int K:P(I).Nearby)
    {
        const auto& T=Forest.Trees[K];
        const FVector GapTo=At(I)-T.Base;
        double Score=GapTo.Size2D()-T.Radius;
        if (Score>Cost || T.Height<MaxClimb+140. || T.Radius<19. || T.Radius>145.) continue;
        const FVector Root=T.Base+GapTo.GetSafeNormal2D()*(T.Radius+44.);
        if (!Safe(Root,70.,K) || Forest.River(Root)>Forest.HeightAt(Root)-8.) continue;
        for (int J=0;J<Count;++J)
            if (J!=I && (P(J).Tree==K || Members[J].Tree==K || FVector::Dist2D(Root,At(J))<110.)) Score+=2000.;
        if (Score<Cost) { Best=K; Cost=Score; }
    }
    if (Best<0) return false;
    Set(I,EAct::Climb,14.);
    auto& M=Members[I];
    M.Tree=Best;
    M.Goal=Forest.Trees[Best].Base;
    M.ClimbHeight=FMath::Min(MaxClimb,125.+Random.FRand()*130.);
    return true;
}

FVector FPrimalTroop::Steering(int I,FVector Goal,double Pace,bool Sprint) const
{
    const auto& A=P(I);
    const auto& M=Members[I];
    FVector Delta=Flat(Goal-A.Pos);
    const double Dist=Delta.Size();
    const bool Meeting=M.State==EAct::Meet;
    const bool Climb=M.State==EAct::Climb || M.State==EAct::Travel;
    FVector Avoid=FVector::ZeroVector;
    const FVector Here=A.Pos+Flat(A.Speed)*.16;
    // Walk well round a partner on the way to its other side, and come close
    // only for the last step.
    const double Round=FMath::SmoothStep(45.,90.,Dist);
    // Look ahead to the stopping positions. Avoid a pair nose to nose
    // without preventing the last step to a grooming partner's shoulder.
    for (int J=0;J<Count;++J) if (I!=J && FMath::Abs(At(J).Z-A.Pos.Z)<105.)
    {
        const bool Partner=Meeting && J==M.Peer;
        const FVector GapTo=Flat(Here-Middle(J)-P(J).Speed*.13);
        const double Radius=(A.BodyScale+P(J).BodyScale)*(Partner?FMath::Lerp(28.,double(BodyRadius),Round):BodyRadius)+18.*P(J).Social.Lie;
        const double Push=FMath::Clamp((Radius+12.-GapTo.Size())/30.,0.,1.);
        if (Push<=0.) continue;
        const FVector Away=GapTo.GetSafeNormal(UE_SMALL_NUMBER,FVector::RightVector);
        Avoid+=Away*(Push*2.1);
        if ((Away|Delta)<0. && (!Partner || Round>.5))
            Avoid+=FVector::CrossProduct(Away,FVector::UpVector)*Push;
    }

    const FVector Wish=(Delta.GetSafeNormal()+Avoid).GetSafeNormal();
    if (Wish.IsNearlyZero()) return FVector::ZeroVector;
    const double Probe=FMath::Clamp(Dist,50.,Sprint?178.:109.);
    double Best=-1e8;
    FVector Chosen=FVector::ZeroVector;
    // Score the short arc of possible steps against bank depth, grade, the
    // trunk index and current velocity. Stay on the same side of a detour.
    static constexpr double Angles[]={0.,32.,-32.,62.,-62.,94.,-94.,130.,-130.,180.};
    for (double Angle:Angles)
    {
        const FVector Way=Wish.RotateAngleAxis(Angle,FVector::UpVector);
        double Score=(Way|Wish)+.28*(Way|A.Speed.GetSafeNormal2D());
        for (double Fraction:{.45,1.})
        {
            const FVector Spot=Here+Way*(Probe*Fraction);
            const double Slope=Forest.Gradient(Spot).Size();
            if (FMath::Abs(Spot.X)>18800. || FMath::Abs(Spot.Y)>18800. ||
                Slope>MaxSlope || Forest.River(Spot)>Forest.HeightAt(Spot)+MaxDepth) { Score-=6.; break; }
            Score-=.14*Slope;
            for (int K:A.Nearby)
            {
                if (Climb && K==M.Tree) continue;
                const auto& Tree=Forest.Trees[K];
                const double Free=FVector::Dist2D(Spot,Tree.Base)-Tree.Radius;
                if (Free<43.*A.BodyScale) { Score-=4.; break; }
                if (Free<78.) Score-=(78.-Free)*.012;
            }
        }
        if (Score>Best) { Best=Score; Chosen=Way; }
        if (Angle==0 && Score>.95) break;
    }
    if (Best<-2.) return FVector::ZeroVector;
    const double Power=FMath::Max(FMath::Min(Pace,Dist/(Meeting?58.:81.)),FMath::Min(1.,Avoid.Size()));
    return Chosen*Power;
}

void FPrimalTroop::Move(int I)
{
    constexpr double Dt=PrimalSocial::TickSeconds;
    auto& A=P(I);
    auto& M=Members[I];
    // Sits up first.
    if (A.Social.Lie>.15) { A.Cooldown=.18; A.Advance(Dt,FVector::ZeroVector,false,false); ShowFig(I); return; }
    if (M.State==EAct::Travel || InTrees(I)) { MoveInTrees(I); return; }
    A.LimbGoal=INDEX_NONE;
    FVector Stick=FVector::ZeroVector;
    bool Run=false, Walk=false;
    double Pace=.73, StopAt=38.;
    const bool GoingUp=M.State==EAct::Climb;
    if (!GoingUp && !A.Climbing()) A.Cooldown=.18; // do not grab every trunk we pass
    if (A.Climbing())
    {
        const double Height=A.Pos.Z-Forest.HeightAt(A.Pos);
        if (!GoingUp || Height>M.ClimbHeight || M.Age>M.Limit-4.) M.Descending=true;
        Stick.X=M.Descending?-.78:.87;
        if (A.Mode==EPrimalMotion::Rock) Stick.X=-1.;
    }
    else if (GoingUp && (M.Descending || M.Age>M.Limit || A.LimbUnderfoot!=INDEX_NONE))
    {
        Set(I,EAct::Rest,3.2);
    }
    else
    {
        switch (M.State)
        {
        case EAct::Meet:
            Walk=M.Giving || M.Peer==0;
            StopAt=9.;
            Pace=.74;
            if (Walk && (M.Goal-A.Pos).Size2D()<12.)
            {
                // Set the final heading without a forward stride.
                A.Heading+=FMath::Clamp(FMath::FindDeltaAngleDegrees(A.Heading,M.Face),-2.5,2.5);
                Walk=false;
            }
            break;
        case EAct::Roam:
        case EAct::Forage:
            Walk=true;
            Pace=M.State==EAct::Forage?.56:.74;
            break;
        case EAct::Climb:
            Walk=true;
            A.Cooldown=0;
            break;
        case EAct::Answer:
        case EAct::Return:
            Walk=M.State!=EAct::Answer || M.Reply<=0.;
            StopAt=M.State==EAct::Answer?(I==2?134.:158.):340.+105.*I;
            M.Goal=Grounded(0)?At(0):Home;
            Pace=1.;
            Run=(A.Pos-M.Goal).Size2D()>810.;
            break;
        case EAct::Chase:
            Walk=true;
            M.Goal=At(M.Peer);
            StopAt=110.;
            Pace=.79;
            Run=Gap(I,M.Peer)>290.;
            break;
        case EAct::RunAway:
        case EAct::Yield:
            Walk=true;
            Pace=.54;
            Run=(M.Goal-A.Pos).Size2D()>236.;
            break;
        case EAct::Guard:
            Walk=true;
            Pace=.9;
            StopAt=72.;
            break;
        default: break;
        }
        const double Dist=(A.Pos-M.Goal).Size2D();
        if (Walk && Dist>StopAt)
        {
            Stick=Steering(I,M.Goal,Pace,Run);
            if (Dist<M.LastDistance-5.) { M.LastDistance=Dist; M.Blocked=0.; }
            else M.Blocked+=Dt;
            if (M.Blocked>2.6 && M.State!=EAct::Meet && M.State!=EAct::Chase && M.State!=EAct::RunAway)
            {
                Set(I,EAct::Roam,3.2);
                M.Goal=Pick(A.Pos,180.,350.,I);
            }
        }
        else if (Walk && M.State==EAct::Forage)
        {
            Set(I,EAct::Eat,Random.FRandRange(11.f,22.f));
            M.Hunger=0;
        }
        else if (Walk && (M.State==EAct::Roam || M.State==EAct::Answer || M.State==EAct::Return))
        {
            if (M.Drowsy) M.Limit=M.Age; // here it rests, see Choose
            else Set(I,EAct::Watch,Random.FRandRange(2.f,7.f),0);
        }
        if (M.State==EAct::Rest && M.Lies && A.Sit<=0.)
            A.Heading+=FMath::Clamp(FMath::FindDeltaAngleDegrees(A.Heading,M.Face),-2.,2.);
        // A passing chimp gives up a resting place if someone runs into it.
        if (!Walk && !GoingUp && M.Available())
        {
            // After grooming, a seated partner stays within sharing distance.
            // The wider clearance is for passing a moving animal.
            for (int J=0;J<Count;++J) if (I!=J)
            {
                const bool Settled=M.State==EAct::Rest && M.Cooldown>0. && P(J).Speed.Size2D()<12.;
                if (Gap(I,J)>=(A.BodyScale+P(J).BodyScale)*(Settled?30.:BodyRadius)) continue;
                Set(I,EAct::Roam,2.);
                M.Goal=A.Pos+(A.Pos-At(J)).GetSafeNormal2D()*165.;
                break;
            }
        }
    }
    A.Advance(Dt,Stick,Run,false);
    ShowFig(I);
}

FVector FPrimalTroop::TouchPoint(int I) const
{
    const auto& M=Members[I];
    const auto& Other=P(M.Peer);
    const auto& Back=Other.Pose[Other.Id.FindChecked(TEXT("thorax"))];
    // It parts the hair, picks a few times and moves on to the next spot.
    const double Pick=FMath::Sin(M.Age*9.4)*FMath::SmoothStep(-.1,.5,FMath::Sin(M.Age*1.9));
    // Brush up the shoulder. A big reach along the local spine also drives
    // the fingertips through the coat when the partner leans forward.
    const double Clearance=Other.ChimpIndex==0?6.4:Other.ChimpIndex==1?3.9:1.5;
    // After a while it works its way over the back, a few seconds on each spot.
    const double Bouts=FMath::Max(0.,M.Age-3.6)/2.9;
    const int Spot=int(Bouts);
    auto Along=[&](int N){ return N?FVector(-8.+13.*APrimalPawn::Chance(7*N+I)-5.,-M.Side*(4.+11.*APrimalPawn::Chance(11*N+I)),8.):FVector(-11.,-M.Side*10.,8.); };
    const FVector Rest=Other.GetActorTransform().TransformPosition(Back.TransformPosition(
        FMath::Lerp(Along(Spot),Along(Spot+1),FMath::SmoothStep(.80,1.,Bouts-Spot))));
    return Rest-Other.GetActorForwardVector()*Clearance+
        FVector::UpVector*(2.2*FMath::Sin(.83*M.Age)+1.1*Pick)+Other.GetActorRightVector()*(2.2*FMath::Sin(.57*M.Age+.6));
}

double FPrimalTroop::Bite(int I,int& Number) const
{
    const double Bites=(Members[I].Age-.9)/BiteTime;
    Number=FMath::FloorToInt(Bites);
    return Bites<0.?-1.:Bites-Number;
}

FVector FPrimalTroop::Middle(int I) const
{
    const auto& A=P(I);
    return A.Pos-A.GetActorForwardVector()*(42.*A.BodyScale*A.Social.Lie);
}

// Which way can it face with level soil behind it, without a trunk, a rock or
// somebody else?
bool FPrimalTroop::RoomToLie(int I,FVector Seat,double& Face) const
{
    const auto& A=P(I);
    if (!Grounded(I) || Forest.Gradient(Seat).Size()>.24) return false;
    for (double Turn:{0.,40.,-40.,80.,-80.,120.,-120.,170.})
    {
        const FVector Back=-FRotator(0,A.Heading+Turn,0).Vector()*A.BodyScale;
        bool Free=true;
        for (double Far:{0.,35.,70.,95.})
        {
            const FVector Here=Seat+Back*Far;
            Free&=Safe(Here,Far>0.?30.:12.) && Forest.RockLift(Here)<=3. && FMath::Abs(Forest.HeightAt(Here)-Seat.Z)<=.17*Far+3.;
            for (int J=0;J<Count;++J) Free&=J==I || FVector::Dist2D(Here,At(J))>80.;
        }
        if (Free) { Face=A.Heading+Turn; return true; }
    }
    return false;
}

void FPrimalTroop::Gesture(int I)
{
    auto& A=P(I);
    auto& S=A.Social;
    const auto& M=Members[I];
    const double Ease=1.-FMath::Exp(-PrimalSocial::TickSeconds*10.);
    const bool Still=Settled(I) && A.Speed.Size2D()<18.;
    const bool Groom=M.State==EAct::Groom;
    const bool Eating=M.State==EAct::Eat;
    const bool Display=M.State==EAct::Challenge || M.State==EAct::Guard;
    const bool Easy=M.State==EAct::Rest || M.State==EAct::Watch;
    // Now and then it rises for a look over the plants instead of sitting down.
    const bool Rears=I && M.State==EAct::Watch && M.Visits[int(EAct::Watch)]%5==2 && M.Limit>3. && !Perched(I);
    constexpr double Rate=PrimalSocial::TickSeconds;
    const bool Lies=I && Still && M.State==EAct::Rest && M.Lies && A.Sit>=1. && M.Age<M.Limit-1.6;
    S.Lie=FMath::Clamp(S.Lie+(Lies?.62:-1.1)*Rate,0.,1.);
    S.Sprawl+=((I && M.State==EAct::Rest && !Perched(I)?M.Sprawl:0.)-S.Sprawl)*(1.-FMath::Exp(-Rate*2.5));
    S.Sit=(Still && (Groom || M.State==EAct::Receive || Eating || (I && ((M.State==EAct::Rest && M.Age>.6 && (!M.Lies || A.Sit>0. || FMath::Abs(FMath::FindDeltaAngleDegrees(A.Heading,M.Face))<4.)) || (M.State==EAct::Watch && M.Age>1.6 && M.Limit>4.5 && !Rears))))) || S.Lie>.15;
    S.Stand=Still && ((Display && !Perched(I)) || (Rears && M.Age>.7 && M.Age<M.Limit-.8));
    S.Idle=Easy && S.Lie<=0.;
    // It looks at the other one, then away again. A long stare is a threat.
    const double Glance=FMath::Frac((Seconds+2.3*I)/(6.1+.7*I));
    const bool Looking=Still && M.Peer>=0 && M.State!=EAct::Receive && (!I || !Easy || M.Voice>0. || Glance<.38);
    // The eyes stay on the fingers, close to the coat.
    const double Look=Groom?-M.Side*(.10+.10*FMath::Sin(1.1*M.Age)):Looking?FMath::Clamp(FMath::DegreesToRadians(
        FMath::FindDeltaAngleDegrees((At(M.Peer)-A.Pos).Rotation().Yaw,A.Heading)),-.92,.92):0.;
    int Number=0;
    const double U=Eating?Bite(I,Number):-1.;
    // From the knee to the food, to the mouth and back.
    const double Fetch=U<0.?0.:FMath::SmoothStep(0.,.20,U)*(1.-FMath::SmoothStep(.66,.84,U));
    const double ToMouth=U<0.?0.:FMath::SmoothStep(.30,.50,U);
    const bool Up=Perched(I);
    S.Attention+=((Looking?1.:Eating?Fetch:0.)-S.Attention)*Ease;
    S.Yaw+=(Look-S.Yaw)*Ease;
    const double Chew=(U>.52 || (Number>0 && U<.26)?1.:0.)*(.5+.5*FMath::Sin(M.Age*13.));
    const double Signal=M.Song>=0.?M.Song:M.Voice>0.?.5+.5*FMath::Sin(M.Voice*19.):0.;
    S.Mouth+=((Eating?.17*Chew:.41*Signal)-S.Mouth)*Ease;
    double Nod=Still && Eating?Fetch*(1.-ToMouth)*(Up?-.12:.50)+.10*ToMouth*Fetch+.03*Chew:Groom?.30+.09*FMath::Sin(.7*M.Age):M.State==EAct::Receive?.20+.12*FMath::Sin(.31*M.Age):Display?-.19:0.;
    if (M.State==EAct::Yield) Nod=.34;
    S.Nod+=(Nod-.14*Signal-S.Nod)*Ease;
    if (!Still || !S.Sit) { S.Hand=INDEX_NONE; S.Reach=S.Aid=0.; return; }
    const double Take=FMath::SmoothStep(.86,1.65,M.Age)*(1.-FMath::SmoothStep(M.Limit-.75,M.Limit-.08,M.Age));
    S.Hand=Eating?(Number/2+I)%2:M.Side>0.?0:1;
    S.Reach=Take*FMath::SmoothStep(.25,.90,A.Sit);
    S.Aid=Groom?S.Reach*FMath::SmoothStep(1.5,2.4,M.Age):0.;
    if (Groom)
    {
        S.Pad=TouchPoint(I);
        S.Grip=FQuat(FVector::UpVector,-M.Side*.12)*FQuat(FVector::RightVector,-1.05+.07*FMath::Sin(9.4*M.Age));
        // The other hand holds the hair apart beside it.
        S.AidPad=S.Pad+P(M.Peer).GetActorRightVector()*(-M.Side*9.*A.BodyScale)-FVector::UpVector*(8.*A.BodyScale);
        S.AidGrip=FQuat(FVector::UpVector,M.Side*.30)*FQuat(FVector::RightVector,-1.0);
    }
    else if (Eating)
    {
        S.Reach*=Fetch;
        const double Side=S.Hand?-1.:1.;
        auto Vary=[&](int K){ return APrimalPawn::Chance(97*I+13*Number+K+M.Visits[int(EAct::Eat)]*31); };
        const FTransform Actor=A.GetActorTransform();
        const FVector Mouth=A.Pose[A.Id.FindChecked(TEXT("head"))].TransformPosition(FVector(13,Side*6.,-9.));
        // Fruit from the soil in front, or fruit and leaves from the twigs above.
        FVector Food=Up?FVector(38.+12.*Vary(1),Side*(20.+16.*Vary(2)),66.+30.*Vary(3)):FVector(37.+14.*Vary(1),Side*(12.+20.*Vary(2)),0.);
        if (!Up) Food.Z=(Forest.HeightAt(Actor.TransformPosition(Food))-A.Pos.Z)/A.BodyScale+3.;
        S.Pad=Actor.TransformPosition(FMath::Lerp(Food,Mouth,ToMouth));
        S.Grip=FQuat(FVector::UpVector,-.7*Side*ToMouth)*FQuat(FVector::RightVector,FMath::Lerp(Up?-1.9:-.45,-2.1,ToMouth));
    }
    else { S.Hand=INDEX_NONE; S.Reach=0.; }
}
