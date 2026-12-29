// The troop in the trees. A map of the limbs says where a chimp can walk over,
// leap or climb to the next one. Each finds its own way over that map and then
// goes it with the movement of the player: the same stick, jump and grab.
#include "PrimalTroop.h"
#include "PrimalPawn.h"
#include "PrimalForest.h"
#include "Camera/CameraComponent.h"
#include "DynamicRHI.h"
#include "RenderTimer.h"

using namespace PrimalSocial;

void Picture(const FString& Name,bool ShowUI,bool AddSuffix); // PrimalReview.cpp

namespace
{
    // Speeds for weighing one way against another, in cm/s, not how fast they go.
    constexpr double WalkPace=135., ClimbPace=105., SoilPace=150.;
    constexpr double SpotStep=50.;     // places along a limb that the map knows
    constexpr double LongestLeap=340.; // of an adult from a stand, see FindLeap()
    constexpr double Elbow=150.;       // room between two that don't belong together
    constexpr double LongestWay=75.;   // seconds. Further than that it doesn't look
    constexpr double Stout=20.;        // a limb with room for two side by side, cm
    constexpr double Thinnest=6.5;     // a limb worth sitting on, cm
    constexpr int32 NoWay=-3;          // marks a tree that can't be reached on foot
    double Arc(double Degrees,double Radius) { return FMath::DegreesToRadians(Degrees)*Radius; }
}

void FPrimalTroop::MapTrees()
{
    const int32 Total=Forest.Limbs.Num();
    const double Began=FPlatformTime::Seconds();
    Ways.SetNum(Total);
    Spots.SetNum(Total);
    for (int32 L=0;L<Total;++L)
    {
        const double Length=Forest.LimbAt(L,0).Length;
        for (double Travel=30.;Travel<Length-32.;Travel+=SpotStep)
        {
            const auto On=Forest.LimbAt(L,Travel);
            const auto Next=Forest.LimbAt(L,Travel+25.);
            Spots[L].Add({FVector(On.Middle.X,On.Middle.Y,On.Top),float(Travel),float(On.Radius),float(FMath::Abs(Next.Middle.Z-On.Middle.Z)/25.)});
        }
        const int K=Forest.Limbs[L].Tree;
        if (!Forest.Trees.IsValidIndex(K) || !Forest.Rooted(L,K)) continue;
        // Only one that the hands reach from the bark below the crown.
        const auto& T=Forest.Trees[K];
        const auto On=Forest.OnLimb(L,T.Base+Forest.LimbAt(L,60.).Along*(T.Radius+60.));
        if (On.Top-T.Base.Z<T.Height-30. && FVector::Dist2D(Forest.LimbAt(L,0).Middle,T.Base)<T.Radius+40.) Roots.FindOrAdd(K).Add(L);
    }
    TArray<int32> Close;
    int Forks=0, Leaps=0;
    for (int32 L=0;L<Total;++L)
    {
        if (Spots[L].IsEmpty()) continue;
        const auto& Middle=Spots[L][Spots[L].Num()/2];
        const auto* Same=Roots.Find(Forest.Limbs[L].Tree);
        const float First=Same && Same->Contains(L)?75.f:0.f; // clear of the trunk
        Forest.LimbsNear(Middle.At,.5*Spots[L].Last().Travel+LongestLeap,Close);
        for (int32 Other:Close)
        {
            if (Other==L) continue;
            FWay Fork{Other,0,0,1.e9f,false}, Leap{Other,0,0,1.e9f,true};
            for (const FSpot& S:Spots[L])
            {
                if (S.Radius<4.5f || S.Travel<First) continue;
                const auto To=Forest.OnLimb(Other,S.At);
                const double Rise=To.Top-S.At.Z;
                if (To.Radius<4.5 || To.Aside>LongestLeap) continue;
                const float Early=.001f*S.Travel;
                if (To.Aside<To.Radius*.8+2. && FMath::Abs(Rise)<15. && .3f+Early<Fork.Cost) Fork={Other,S.Travel,float(To.Travel),.3f+Early,false};
                // Not onto the very tip.
                if (To.Aside<45. || To.Travel<20. || To.Length-To.Travel<35. || Rise>150. || Rise<-280.) continue;
                const float Cost=1.2+.004*To.Aside+(Rise>0.?.012*Rise:-.003*Rise)+(Rise>75.?1.5:0.)+Early;
                if (Cost<Leap.Cost) Leap={Other,S.Travel,float(To.Travel),Cost,true};
            }
            if (Fork.Cost<1.e8f) { Ways[L].Add(Fork); ++Forks; }
            else if (Leap.Cost<1.e8f) { Ways[L].Add(Leap); ++Leaps; }
        }
    }
    UE_LOG(LogTemp,Display,TEXT("TROOP map: %d limbs, %d places to walk over, %d leaps, %d trees to climb, %.0f ms"),
        Total,Forks,Leaps,Roots.Num(),(FPlatformTime::Seconds()-Began)*1000.);
}

bool FPrimalTroop::Perched(int I) const
{
    const auto& A=P(I);
    return A.LimbUnderfoot!=INDEX_NONE && !A.Airborne() && !A.Hanging() && !A.Climbing() && A.HaulLeft<=0.;
}

bool FPrimalTroop::InTrees(int I) const
{
    const auto& A=P(I);
    return A.LimbUnderfoot!=INDEX_NONE || A.HaulLeft>0. || A.Hanging()
        || ((A.Airborne() || A.Mode==EPrimalMotion::Climb) && Members[I].State!=EAct::Climb && A.Pos.Z-Forest.HeightAt(A.Pos)>150.);
}

// The leap as this animal would make it from there, before it goes there.
bool FPrimalTroop::CanLeap(int I,FHop& Hop)
{
    auto& A=P(I);
    const FVector Pos=A.Pos;
    const int32 Under=A.LimbUnderfoot, Goal=A.LimbGoal, Tree=A.Tree;
    const TArray<int32> Nearby=A.Nearby;
    const auto From=Forest.LimbAt(Hop.From,Hop.Leave), To=Forest.LimbAt(Hop.To,Hop.Land);
    A.Pos=FVector(From.Middle.X,From.Middle.Y,From.Top);
    A.LimbUnderfoot=Hop.From;
    A.LimbGoal=Hop.To;
    A.Tree=INDEX_NONE;
    Forest.Query(A.Pos,A.Nearby);
    APrimalPawn::FLeapGoal Leap;
    const bool Ok=A.FindLeap(To.Middle-A.Pos,0.,true,Leap);
    if (Ok) Hop.Land=Leap.Hands?Leap.Travel:Forest.OnLimb(Hop.To,Leap.Place).Travel;
    A.Pos=Pos;
    A.LimbUnderfoot=Under;
    A.LimbGoal=Goal;
    A.Tree=Tree;
    A.Nearby=Nearby;
    return Ok;
}

// The quickest way to the place with the lowest price, both in seconds. The
// price of the soil is that of limb INDEX_NONE.
bool FPrimalTroop::PlanWay(int I,TFunctionRef<double(int32,const FSpot&)> Price)
{
    struct FNode { double Cost=1.e9, Enter=0; FHop Hop; bool Done=false; };
    struct FOpen { double Cost; int32 Limb; bool operator<(const FOpen& O) const { return Cost<O.Cost; } };
    auto& A=P(I);
    auto& M=Members[I];
    TMap<int32,FNode> Nodes;
    TArray<FOpen> Open;
    auto Reach=[&](double Cost,const FHop& Hop)
    {
        if (Cost>LongestWay || M.Refused.Contains(FIntPoint(Hop.From,Hop.To))) return;
        auto& N=Nodes.FindOrAdd(Hop.To);
        if (N.Done || N.Cost<=Cost) return;
        N.Cost=Cost;
        N.Enter=Hop.Land;
        N.Hop=Hop;
        Open.HeapPush({Cost,Hop.To});
    };
    auto Climb=[&](int K,double Cost,double Height,int32 From)
    {
        const auto& T=Forest.Trees[K];
        if (const auto* All=Roots.Find(K)) for (int32 L:*All)
        {
            if (L==From) continue;
            const FSpot& First=Spots[L][0];
            // The first metre of a limb is where the chimp comes up.
            double Taken=0;
            for (int J=0;J<Count;++J) if (J!=I && P(J).LimbUnderfoot==L && Forest.OnLimb(L,At(J)).Travel<74.*A.BodyScale+55.*(A.BodyScale+P(J).BodyScale)) Taken=25.;
            Reach(Cost+Taken+1.5+FMath::Abs(First.At.Z-Height)/ClimbPace,{EHop::Trunk,From,L,K,0,FMath::Min(74.*A.BodyScale,double(Spots[L].Last().Travel))});
        }
    };
    if (Perched(I))
    {
        auto& N=Nodes.FindOrAdd(A.LimbUnderfoot);
        N.Cost=0;
        N.Enter=Forest.OnLimb(A.LimbUnderfoot,A.Pos).Travel;
        Open.HeapPush({0.,A.LimbUnderfoot});
    }
    else if (A.Mode==EPrimalMotion::Climb) Climb(A.Tree,0.,A.Pos.Z,INDEX_NONE);
    else if (Grounded(I))
    {
        for (const auto& Tree:Roots)
        {
            const auto& T=Forest.Trees[Tree.Key];
            const double Far=FVector::Dist2D(T.Base,A.Pos)-T.Radius;
            if (Far>2600. || M.Refused.Contains(FIntPoint(NoWay,Tree.Key))) continue;
            const FVector Foot=T.Base+(A.Pos-T.Base).GetSafeNormal2D()*(T.Radius+44.);
            if (!Safe(Foot,30.,Tree.Key)) continue;
            Climb(Tree.Key,FMath::Max(0.,Far)/SoilPace,Forest.HeightAt(Foot),INDEX_NONE);
        }
    }
    else return false;

    double Best=1.e8, Spot=0;
    int32 Last=INDEX_NONE;
    FHop Descent;
    bool Down=false;
    while (Open.Num())
    {
        FOpen Next;
        Open.HeapPop(Next);
        if (Next.Cost>=Best) break;
        FNode& Found=Nodes.FindChecked(Next.Limb);
        if (Found.Done) continue;
        Found.Done=true;
        const FNode N=Found; // the map grows below
        const int32 L=Next.Limb;
        // Somebody who sits in the way.
        auto Past=[&](double To)
        {
            double Cost=0;
            for (int J=0;J<Count;++J)
            {
                if (J==I || P(J).LimbUnderfoot!=L) continue;
                const double There=Forest.OnLimb(L,At(J)).Travel;
                if ((There-N.Enter)*(There-To)>=0.) continue;
                // It passes on a stout limb and below a thin one.
                const auto On=Forest.LimbAt(L,There);
                const bool Room=On.Radius>=Stout || (There>60. && On.Length-There>60.);
                Cost+=Room && !(M.Errand==EErrand::Join && J==M.Peer)?9.:45.;
            }
            return Cost;
        };
        for (const FSpot& S:Spots[L])
        {
            const double Cost=N.Cost+FMath::Abs(S.Travel-N.Enter)/WalkPace+Past(S.Travel)+Price(L,S);
            if (Cost<Best) { Best=Cost; Last=L; Spot=S.Travel; Down=false; }
        }
        for (const FWay& W:Ways[L]) Reach(N.Cost+FMath::Abs(W.Leave-N.Enter)/WalkPace+W.Cost+Past(W.Leave),{W.Leap?EHop::Leap:EHop::Fork,L,W.To,INDEX_NONE,W.Leave,W.Land});
        const int K=Forest.Limbs[L].Tree;
        const auto* All=Roots.Find(K);
        if (!All || !All->Contains(L)) continue;
        const double Inwards=N.Cost+N.Enter/WalkPace+Past(0.);
        Climb(K,Inwards,Spots[L][0].At.Z,L);
        const auto& T=Forest.Trees[K];
        const FVector Foot=T.Base+(Spots[L][0].At-T.Base).GetSafeNormal2D()*(T.Radius+44.);
        if (!Safe(Foot,30.,K)) continue;
        const double Cost=Inwards+(Spots[L][0].At.Z-Foot.Z)/ClimbPace+Price(INDEX_NONE,{Foot,0,0,0});
        if (Cost<Best) { Best=Cost; Last=L; Down=true; Descent={EHop::Ground,L,INDEX_NONE,K,0,0}; }
    }
    if (Last==INDEX_NONE) return false;
    M.Way.Reset();
    M.Limb=Down?INDEX_NONE:Last;
    M.Spot=Spot;
    if (Down) M.Way.Add(Descent);
    for (int32 L=Last;Nodes[L].Hop.To!=INDEX_NONE;L=Nodes[L].Hop.From)
    {
        M.Way.Insert(Nodes[L].Hop,0);
        if (Nodes[L].Hop.From==INDEX_NONE) break;
    }
    return true;
}

bool FPrimalTroop::FindWay(int I)
{
    auto& M=Members[I];
    const double Began=FPlatformTime::Seconds();
    M.Aim=At(0);
    M.NextWay=Seconds+1.5;
    const int Peer=M.Peer;
    const double Bond=M.Memory[0].Affinity();
    auto Price=[&](int32 L,const FSpot& S)
    {
        if ((L==INDEX_NONE)!=(M.Errand==EErrand::Down)) return 1.e9;
        if (L==INDEX_NONE) return FVector::Dist2D(S.At,Home)/SoilPace;
        if (S.Travel<95.) return 1.e9; // the trunk is in the way
        double Cost=5.*S.Slope+(S.Radius<Thinnest?6.:0.);
        for (int J=0;J<Count;++J)
        {
            if (J==I) continue;
            const auto& N=Members[J];
            const bool Going=N.State==EAct::Travel && N.Limb!=INDEX_NONE;
            const auto There=Going?Forest.LimbAt(N.Limb,N.Spot):APrimalForest::FPerch();
            const FVector Theirs=Going?FVector(There.Middle.X,There.Middle.Y,There.Top):At(J);
            if (!(M.Errand==EErrand::Join && J==Peer) && FVector::Dist(Theirs,S.At)<Elbow) Cost+=40.;
        }
        const double Far=FVector::Dist(S.At,At(0));
        if (Far>1400. && (M.Errand==EErrand::Feed || M.Errand==EErrand::Rest)) return 1.e9;
        switch (M.Errand)
        {
        // A friend sits closer than a stranger.
        case EErrand::Follow: return Cost+.016*FMath::Abs(Far-(230.+75.*I-90.*Bond))+.05*FMath::Max(0.,Far-700.);
        case EErrand::Away: return Cost+.03*FMath::Max(0.,750.-Far);
        // Figs and young leaves grow further out.
        case EErrand::Feed: return Cost+(S.Travel<150.?5.:0.)+.012*FMath::Max(0.,Far-650.)+7.*Random.FRand();
        case EErrand::Rest: return Cost+(S.Radius<9.?3.:0.)+.012*FMath::Max(0.,Far-650.)+4.*Random.FRand();
        case EErrand::Nest:
            for (int32 K=0;K<Forest.Nests.Num();++K)
                if (Forest.Nests[K].Limb==L && FVector::Dist2D(Forest.Nests[K].Frame.GetLocation(),S.At)<60. && Far>300. && Far<1600.)
                {
                    bool Taken=false;
                    for (int J=0;J<Count;++J) Taken|=J!=I && (P(J).NestAt==K || FVector::Dist(At(J),S.At)<130. || (Members[J].Errand==EErrand::Nest && (Members[J].State==EAct::Travel || Members[J].State==EAct::Nest)));
                    if (!Taken) return Cost+.01*Far;
                }
            return 1.e9;
        case EErrand::Join:
            if (Peer<0 || P(Peer).LimbUnderfoot!=L) return 1.e9;
            {
                const double Apart=FMath::Abs(Forest.OnLimb(L,At(Peer)).Travel-S.Travel);
                return Apart<70. || Apart>220.?1.e9:Cost+.02*Apart+25.*S.Slope;
            }
        default: return 1.e9;
        }
    };
    bool Ok=false;
    for (int Trial=0;Trial<8 && !Ok;++Trial)
    {
        if (!PlanWay(I,Price)) break;
        Ok=true;
        for (FHop& Hop:M.Way)
            if (Hop.Kind==EHop::Leap && !CanLeap(I,Hop)) { M.Refused.Add(FIntPoint(Hop.From,Hop.To)); Ok=false; }
    }
    if (!Ok) M.Way.Reset();
    ++Stats.Plans;
    Stats.PlanWorst=FMath::Max(Stats.PlanWorst,(FPlatformTime::Seconds()-Began)*1000.);
    return Ok;
}

bool FPrimalTroop::SetOff(int I,EErrand What,int Other)
{
    auto& M=Members[I];
    const EErrand Before=M.Errand;
    const int Peer=M.Peer;
    if (Seconds<M.NextWay) return false;
    M.Errand=What;
    M.Peer=Other;
    if (!FindWay(I)) { M.Errand=Before; M.Peer=Peer; M.NextWay=Seconds+4.; return false; }
    const TArray<FHop> Way=M.Way;
    Set(I,EAct::Travel,90.,Other);
    M.Way=Way;
    return true;
}

// It could not do the next part of the way. Remember that and look for another.
void FPrimalTroop::Refuse(int I,const TCHAR* Why)
{
    auto& M=Members[I];
    if (M.Way.Num())
    {
        const FHop& Hop=M.Way[0];
        const auto& A=P(I);
        if (Testing) UE_LOG(LogTemp,Display,TEXT("TROOP refuses %s, %s: kind=%d from=%d to=%d mode=%d tree=%d radius=%.0f, %.0f up, limb %.0f above, stick %.2f %.2f round %.0f pause %.1f left %d room %.2f"),CastList[I].Name,Why,int(Hop.Kind),Hop.From,Hop.To,
            int(A.Mode),A.Tree,A.Tree>=0?Forest.Trees[A.Tree].Radius:0.,A.Pos.Z-Forest.HeightAt(A.Pos),Hop.To>=0?Forest.OnLimb(Hop.To,A.Pos).Top-A.Pos.Z:0.,LastStick.X,LastStick.Y,M.Round,M.Pause,A.LeftLimb,A.ClimbRoom);
        // On the soil it is the way to the tree that fails, not the limb.
        if (Hop.Kind==EHop::Trunk && Grounded(I)) M.Refused.Add(FIntPoint(NoWay,Hop.Tree));
        else if (Hop.Kind!=EHop::Ground) M.Refused.Add(FIntPoint(Hop.From,Hop.To));
    }
    ++Stats.Refusals;
    M.Stuck=M.Over=0;
    M.Way.Reset();
    M.Limb=INDEX_NONE; // look for another way, also on the last limb
}

void FPrimalTroop::Arrive(int I)
{
    auto& M=Members[I];
    const int Peer=M.Peer;
    switch (M.Errand)
    {
    case EErrand::Feed: M.Hunger=0; Set(I,EAct::Eat,Random.FRandRange(12.f,26.f)); break;
    case EErrand::Rest: Set(I,EAct::Rest,Random.FRandRange(9.f,18.f)); break;
    case EErrand::Nest:
        for (int J=0;J<Count;++J) if (J!=I && Gap(I,J)<90.) { Set(I,EAct::Watch,2.5,J); return; } // somebody got there first
        Set(I,EAct::Nest,75.);
        P(I).NestPress=true;
        break;
    case EErrand::Join:
        if (Peer>=0 && Perched(Peer) && P(Peer).LimbUnderfoot==P(I).LimbUnderfoot && Members[Peer].Available()) PairUp(Peer==0 && M.Giving?0:I,Peer==0 && M.Giving?I:Peer);
        else Set(I,EAct::Watch,2.5,Peer);
        break;
    default: Set(I,EAct::Watch,Random.FRandRange(3.f,7.f),0);
    }
}

// Two on one limb can't change places. The one that is groomed looks away.
void FPrimalTroop::PairUp(int Giver,int Receiver)
{
    const FVector Along=Forest.OnLimb(P(Receiver).LimbUnderfoot,At(Receiver)).Along;
    const double Side=Random.FRand()<.5?-1.:1., Face=(((At(Receiver)-At(Giver))|Along)<0.?-Along:Along).Rotation().Yaw;
    for (int I:{Giver,Receiver})
    {
        auto& M=Members[I];
        Set(I,EAct::Meet,11.,I==Giver?Receiver:Giver);
        M.Side=Side;
        M.Giving=I==Giver;
        M.Face=Face;
    }
}

// Who is right there, or 0 with nobody in the way and -1 for the player.
int FPrimalTroop::Blocked(int I,FVector Way) const
{
    const auto& A=P(I);
    for (int J=0;J<Count;++J)
    {
        // Up to its partner, but not through it to a place on the other side.
        bool Partner=Members[I].Peer==J && (Members[I].State==EAct::Meet || Members[I].Errand==EErrand::Join);
        if (Partner && Members[I].State==EAct::Travel && A.LimbUnderfoot==Members[I].Limb && P(J).LimbUnderfoot==Members[I].Limb)
        {
            const double Mine=Forest.OnLimb(A.LimbUnderfoot,A.Pos).Travel, Theirs=Forest.OnLimb(A.LimbUnderfoot,At(J)).Travel;
            Partner=(Members[I].Spot-Theirs)*(Mine-Theirs)>0.;
        }
        if (J==I || Partner || P(J).Hanging() || P(J).Climbing()) continue;
        // Two that have stepped to either side have room.
        const int Me=I?I:-1, They=J?J:-1;
        if (A.LimbUnderfoot==P(J).LimbUnderfoot && Perched(I) && (Members[I].Passing==They || Members[J].Passing==Me))
        {
            const auto On=Forest.OnLimb(A.LimbUnderfoot,A.Pos);
            const FVector Across=FVector::CrossProduct(FVector::UpVector,On.Along).GetSafeNormal2D();
            const auto Theirs=Forest.OnLimb(A.LimbUnderfoot,At(J));
            if (FMath::Abs(((A.Pos-On.Middle)|Across)-((At(J)-Theirs.Middle)|Across))>(J?1.1:.6)*On.Radius) continue;
        }
        const FVector To=At(J)-A.Pos;
        if (FMath::Abs(To.Z)<90. && To.Size()<70.*(A.BodyScale+P(J).BodyScale) && (To|Way)>.5*To.Size()) return J?J:-1;
    }
    return 0;
}

// Is another one on the bark of this tree, close to a place on it?
bool FPrimalTroop::OnTrunk(int I,int Tree,FVector Place) const
{
    for (int J=0;J<Count;++J)
        if (J!=I && P(J).Mode==EPrimalMotion::Climb && P(J).Tree==Tree && FVector::Dist(At(J),Place)<118.*(P(I).BodyScale+P(J).BodyScale)) return true;
    return false;
}

// Up, down or round the trunk to a limb, or down to the soil, and round the
// other limbs that grow out of it. X is up and Y round the trunk, as a player
// holds the stick.
FVector FPrimalTroop::OnBark(int I,int32 Goal)
{
    auto& A=P(I);
    auto& M=Members[I];
    const auto& T=Forest.Trees[A.Tree];
    const double S=A.BodyScale, Here=A.Outward.Rotation().Yaw;
    auto Root=[&](int32 L){ const auto On=Forest.OnLimb(L,A.Pos); return Forest.OnLimb(L,T.Base+On.Along*(T.Radius+74.*S)); };
    auto Yaw=[&](const APrimalForest::FPerch& On){ return (On.Middle-T.Base).Rotation().Yaw; };
    // In a pocket between limbs it squeezes past one of them.
    const double Slack=FMath::Clamp(20.*(M.Stuck-2.),0.,30.);
    double Rise=-1., Round=0; // round is a way to go in cm, positive with the yaw
    if (Goal>=0)
    {
        const auto On=Root(Goal);
        const double Above=On.Top-A.Pos.Z, Off=Arc(FMath::FindDeltaAngleDegrees(Yaw(On),Here),T.Radius);
        // Far round the trunk it goes round first, below the limbs that grow at
        // the height of its own, or above them when it comes from up there.
        if (M.Over==0) M.Over=Above<0.?1:-1;
        const double Aim=FMath::Abs(Off)>FMath::Max(150.*S,On.Radius+84.*S)-8.*S?Above-(M.Over>0?-60.:135.)*S:Above;
        Rise=Aim>34.*S?1.:Aim<-22.*S?-1.:Aim==Above?.12:0.;
        // Up along the side of the limb, near enough to take hold of it.
        const double Beside=On.Radius+52.*S;
        const double Side=Off<0.?-1.:1.;
        if (FMath::Abs(Off)<Beside) Round=Side*(Beside-FMath::Abs(Off));
        else if (FMath::Abs(Off)>Beside+20.*S) Round=-Side*(FMath::Abs(Off)-Beside-10.*S);
    }
    // Where on the bark is there room to go on? Limbs in the way ahead close a
    // part of it, and limbs at the side stop it from going there. Between two
    // that stand close it squeezes through where the gap is widest.
    struct FWood { double Off, Half; };
    TArray<FWood,TInlineAllocator<16>> Ahead;
    double Least=-PI*T.Radius, Most=PI*T.Radius, Near=1.e9, Stop=1.;
    auto Pass=[&](double Off,double Half,double Low,double High)
    {
        if (High>-12.*S && Low<118.*S)
        {
            if (Off>0.) Most=FMath::Min(Most,FMath::Max(0.,Off-Half+10.*S)); else Least=FMath::Max(Least,FMath::Min(0.,Off+Half-10.*S));
            return;
        }
        const double Gap=Rise>0.?Low-118.*S:-12.*S-High;
        if (Gap<0. || Gap>190.*S) return;
        Ahead.Add({Off,Half});
        if (FMath::Abs(Off)<Half) Near=FMath::Min(Near,Gap);
    };
    if (const auto* All=Roots.Find(A.Tree)) for (int32 L:*All)
    {
        if (L==Goal) continue;
        const auto On=Root(L);
        Pass(Arc(FMath::FindDeltaAngleDegrees(Here,Yaw(On)),T.Radius),On.Radius+(44.-Slack)*S,On.Middle.Z-On.Radius-A.Pos.Z,On.Top-A.Pos.Z);
    }
    // They pass each other side by side on the bark.
    for (int J=0;J<Count;++J)
    {
        const auto& B=P(J);
        if (J==I || B.Mode!=EPrimalMotion::Climb || B.Tree!=A.Tree) continue;
        const double Z=B.Pos.Z-A.Pos.Z;
        if (FMath::Abs(Z)<110.*S && J>I) continue; // one of the two makes room
        const double Off=Arc(FMath::FindDeltaAngleDegrees(Here,B.Outward.Rotation().Yaw),T.Radius);
        // Not into the one ahead, but round it or after it. It backs away from the player.
        if (Z*Rise>0. && FMath::Abs(Off)<30.*(S+B.BodyScale) && (J==0 || M.Stuck<5.)) Stop=FMath::Min(Stop,FMath::Clamp((FMath::Abs(Z)-84.*(S+B.BodyScale))/40.,J?0.:-.8,1.));
        Pass(Off,34.*(S+B.BodyScale),Z,Z+110.*B.BodyScale);
    }
    if (Ahead.Num())
    {
        double Best=1.e9, Way=0;
        for (int K=0;K<=48;++K)
        {
            const double D=FMath::Lerp(Least,Most,K/48.);
            double Cost=.25*FMath::Abs(D)+.4*FMath::Abs(D-Round)+(D*M.Round<0.?12.:0.);
            for (const FWood& W:Ahead) Cost+=2.*FMath::Max(0.,W.Half-FMath::Abs(D-W.Off));
            if (Cost<Best) { Best=Cost; Way=D; }
        }
        Round=FMath::Abs(Way)<(Most-Least)/48.+4.?0.:Way;
        // Down it waits above the limb until it is past the side of it.
        if (Rise<0. && Round!=0.) Rise*=FMath::Clamp(Near/(70.*S),0.,1.);
        M.Round=FMath::Sign(Round);
    }
    else M.Round=0;
    Round=FMath::Clamp(Round,Least,Most);
    const double Turn=FMath::Abs(Round)>5.?FMath::Sign(Round)*FMath::Min(1.,FMath::Abs(Round)/30.):0.;
    if (Turn!=0.) A.ClimbSide=FMath::Sign(Turn);
    if (A.LeftLimb==Goal) A.LeftLimb=INDEX_NONE;
    return FVector(Rise*Stop*.95,-Turn*.9,0);
}

void FPrimalTroop::MoveInTrees(int I)
{
    constexpr double Dt=PrimalSocial::TickSeconds;
    auto& A=P(I);
    auto& M=Members[I];
    FVector Stick=FVector::ZeroVector;
    bool Run=false, Grab=false;
    const bool Going=M.State==EAct::Travel;
    A.Yaw=0;
    A.CarryOut=A.OnwardLeap=false;
    A.OnwardLimb=INDEX_NONE;
    if (Perched(I)) while (M.Way.Num() && M.Way[0].To==A.LimbUnderfoot) { M.Way.RemoveAt(0); M.Stuck=0; }
    // Knocked off the way, or the player has moved on.
    const bool Firm=Perched(I) || Grounded(I) || (A.Mode==EPrimalMotion::Climb && A.MountLeft<=0.);
    if (Going && Firm)
    {
        if (M.Errand!=EErrand::Down && PlayerDown>3.+2.5*I && (Seconds>M.Stay || FVector::Dist2D(A.Pos,At(0))>1200.)) { M.Errand=EErrand::Down; M.Way.Reset(); M.Limb=INDEX_NONE; M.NextWay=0; }
        const bool Lost=M.Way.IsEmpty()?A.LimbUnderfoot!=M.Limb || M.Limb==INDEX_NONE:
            Perched(I)?M.Way[0].From!=A.LimbUnderfoot:
            A.Climbing()?M.Way[0].Tree!=A.Tree:M.Way[0].From!=INDEX_NONE;
        const bool Moved=M.Errand==EErrand::Follow && FVector::Dist(M.Aim,At(0))>380. && !A.Climbing();
        if (Grounded(I) && M.Errand==EErrand::Down) { Set(I,EAct::Watch,1.5,0); }
        else if ((Lost || Moved) && Seconds>=M.NextWay)
        {
            Stats.Lost+=Lost;
            const double Before=M.Stuck;
            if (!FindWay(I))
            {
                // Down on the soil there is always a way on.
                if (A.Climbing()) { M.Errand=EErrand::Down; M.Limb=INDEX_NONE; M.Way={{EHop::Ground,INDEX_NONE,INDEX_NONE,A.Tree,0,0}}; }
                else { Set(I,EAct::Watch,3.,0); M.NextWay=Seconds+4.; }
            }
            else M.Stuck=Before;
        }
        else if (M.Age>M.Limit && !A.Climbing()) Set(I,EAct::Watch,2.,0);
    }
    const FHop* Hop=M.State==EAct::Travel && M.Way.Num()?&M.Way[0]:nullptr;
    // Nothing else takes hold of a limb or a trunk on its own.
    A.LimbGoal=A.LimbUnderfoot!=INDEX_NONE?A.LimbUnderfoot:APrimalPawn::NoLimb;
    if (A.Airborne() || A.HaulLeft>0.)
    {
        A.LimbGoal=INDEX_NONE;
        // It walks on where it comes down.
        if (Hop && Hop->To!=INDEX_NONE)
        {
            const auto On=Forest.OnLimb(Hop->To,A.Pos);
            const double Left=(M.Way.Num()>1?M.Way[1].Leave:M.Spot)-Hop->Land;
            if (FMath::Abs(Left)>60.) Stick=On.Along*(Left>0.?.7:-.7);
        }
    }
    else if (A.Hanging())
    {
        A.LimbGoal=INDEX_NONE;
        M.Pause+=Dt;
        const auto On=Forest.LimbAt(A.HangOn[A.HangHand],A.HangAt[A.HangHand]);
        bool Clear=!M.Under || M.Pause>7.;
        if (M.Under && !Clear)
        {
            // Hand over hand past the one above, and up again behind it.
            const double To=Hop?Hop->Leave:M.Spot;
            Stick=On.Along*(To<On.Travel?-1.:1.);
            Clear=FMath::Abs(To-On.Travel)<35.;
            bool Free=true;
            for (int J=0;J<Count;++J) Free&=J==I || FVector::Dist2D(At(J),A.Pos)>75.*(A.BodyScale+P(J).BodyScale);
            Clear=(Clear || M.Pause>1.6) && Free;
        }
        Grab=Clear && M.Pause>.35 && A.HangTurn<=0. && A.FlingLeft<=0.;
        if (Grab) { M.Pause=0; M.Under=false; Stick=FVector::ZeroVector; }
    }
    else if (A.Climbing())
    {
        const int32 Goal=Hop && Hop->Kind==EHop::Trunk?Hop->To:APrimalPawn::NoLimb;
        A.LimbGoal=Goal;
        Stick=LastStick=OnBark(I,Goal);
        // Not up onto a place where somebody is.
        if (Goal>=0) for (int J=0;J<Count;++J)
        {
            if (J==I || P(J).LimbUnderfoot!=Goal || Forest.OnLimb(Goal,At(J)).Travel>74.*A.BodyScale+55.*(A.BodyScale+P(J).BodyScale)) continue;
            A.LimbGoal=APrimalPawn::NoLimb;
            if (FMath::Abs(At(J).Z-A.Pos.Z)<120.) Stick=FVector::ZeroVector;
            if (J && M.Stuck>2.5 && Members[J].Available()) SetOff(J,EErrand::Rest);
        }
        // A long way down it slides, as a chimp does in a hurry.
        Run=!Hop || Hop->Kind==EHop::Ground?false:M.Errand==EErrand::Follow && FVector::Dist(A.Pos,At(0))>900.;
        // Progress is a new height, or a new side of the trunk.
        if (FVector::Dist(A.Pos,M.Aim2)>90.) { M.Aim2=A.Pos; M.Stuck=0; }
        if (M.Stuck<3. && M.Stuck+Dt>=3.) M.Over=-M.Over;
        M.Stuck+=Dt;
        if (M.Stuck>6. && Hop) Refuse(I,TEXT("no way on the bark"));
    }
    else if (Perched(I))
    {
        M.Over=0;
        A.Cooldown=FMath::Max(A.Cooldown,.1);
        const auto On=Forest.OnLimb(A.LimbUnderfoot,A.Pos);
        double To=On.Travel, Pace=.8;
        bool Stop=true;
        if (Hop)
        {
            To=Hop->Leave;
            Stop=Hop->Kind==EHop::Leap;
            const double Far=FMath::Abs(To-On.Travel);
            if (Hop->Kind==EHop::Fork && Far<30.)
            {
                // Over onto the other limb and on the way that it leads.
                A.LimbGoal=Hop->To;
                const double Next=M.Way.Num()>1?M.Way[1].Leave:M.Spot;
                const FVector Along=Forest.LimbAt(Hop->To,Hop->Land).Along*(Next<Hop->Land?-1.:1.);
                Stick=Along*.6;
                M.Stuck+=Dt;
                if (M.Stuck>1.6) Refuse(I,TEXT("no fork"));
            }
            else if (Hop->Kind==EHop::Trunk || Hop->Kind==EHop::Ground)
            {
                const auto& T=Forest.Trees[Hop->Tree];
                const double Bark=FVector::Dist2D(T.Base,A.Pos)-T.Radius;
                Stick=On.Along*(Bark<110.?-1.:-.8);
                const bool Wait=M.Hold<8. && Bark<170. && OnTrunk(I,Hop->Tree,A.Pos);
                M.Hold=Wait?M.Hold+Dt:FMath::Max(0.,M.Hold-Dt);
                if (Wait) { Stick=FVector::ZeroVector; M.Stuck-=Dt; }
                if (Bark<125. && !Wait) A.Cooldown=0;
                if (A.Speed.Size2D()<15. && M.Pause<=0.) M.Stuck+=Dt;
                if (M.Stuck>3.)
                {
                    if (Testing) UE_LOG(LogTemp,Display,TEXT("TROOP no hold on the trunk: %.0f away, along %.2f, travel %.0f, top %.0f of %.0f"),Bark,On.Along|(A.Pos-T.Base).GetSafeNormal2D(),On.Travel,A.Pos.Z-T.Base.Z,T.Height);
                    Refuse(I,TEXT("no hold"));
                }
            }
            else if (Hop->Kind==EHop::Leap && Far<14.)
            {
                // It stops, looks across and springs.
                const auto Goal=Forest.LimbAt(Hop->To,Hop->Land);
                const FVector Way=Goal.Middle-A.Pos;
                const double Aside=FMath::FindDeltaAngleDegrees(A.Heading,Way.Rotation().Yaw);
                A.Heading+=FMath::Clamp(Aside*.12,-3.5,3.5);
                M.Stuck+=Dt;
                APrimalPawn::FLeapGoal Leap;
                A.LimbGoal=Hop->To;
                if (M.Stuck>.18+.0012*Way.Size() && FMath::Abs(Aside)<50. && !Blocked(I,Way.GetSafeNormal()) && A.FindLeap(Way,0.,true,Leap))
                {
                    A.TakeLeap(Leap);
                    ++Stats.Leaps;
                }
                else if (M.Stuck>3.) Refuse(I,TEXT("no leap"));
                else A.LimbGoal=A.LimbUnderfoot;
                To=On.Travel;
            }
        }
        else if (Going && A.LimbUnderfoot==M.Limb)
        {
            To=M.Spot;
            if (FMath::Abs(To-On.Travel)<12.) { Arrive(I); To=On.Travel; }
        }
        else if (M.State==EAct::Meet)
        {
            const bool Walker=M.Giving || M.Peer==0;
            if (Walker) To=Forest.OnLimb(A.LimbUnderfoot,M.Goal).Travel;
            Pace=.5;
            if (FMath::Abs(To-On.Travel)<9.)
            {
                To=On.Travel;
                A.Heading+=FMath::Clamp(FMath::FindDeltaAngleDegrees(A.Heading,M.Face),-2.5,2.5);
            }
        }
        const double Left=To-On.Travel;
        if (Stick.IsZero() && !A.Airborne() && FMath::Abs(Left)>8.)
        {
            const double Far=FMath::Abs(Left);
            // A stout limb with a long way to go is good for a run.
            Run=Going && M.Errand==EErrand::Follow && On.Radius>9. && Far>220. && FVector::Dist(A.Pos,At(0))>800.;
            Stick=On.Along*(FMath::Sign(Left)*(Stop?FMath::Clamp(Far/75.,.24,Pace):Pace));
        }
        // Past somebody along the side of the limb, while that one makes room.
        double Aside=0;
        auto Near=[&](int J) { return Perched(J) && P(J).LimbUnderfoot==A.LimbUnderfoot && FMath::Abs(Forest.OnLimb(A.LimbUnderfoot,At(J)).Travel-On.Travel)<190.; };
        M.PassLeft-=Dt;
        if (M.Passing)
        {
            const int J=FMath::Max(0,M.Passing);
            // Not back to the middle while the two are still side by side.
            const bool Beside=Near(J) && FMath::Abs(Forest.OnLimb(A.LimbUnderfoot,At(J)).Travel-On.Travel)<45.*(A.BodyScale+P(J).BodyScale);
            if ((M.PassLeft<=0. && !Beside) || !Near(J)) M.Passing=0;
            else Aside=.8*M.PassSide*On.Radius;
        }
        else for (int J=1;J<Count;++J)
            if (J!=I && Members[J].Passing && Near(J)) Aside=-Members[J].PassSide*.7*On.Radius;
        A.LimbAside+=FMath::Clamp(Aside-A.LimbAside,-45.*Dt,45.*Dt);
        const int Who=Stick.Size()>.1?Blocked(I,Stick.GetSafeNormal()):0;
        if (Who)
        {
            // It waits a moment, for the one coming towards it a little longer.
            Stick=FVector::ZeroVector;
            M.Pause+=Dt;
            const bool Coming=Who>I && Members[Who].State==EAct::Travel;
            if (M.Pause>(Coming?1.5:.7) && On.Radius>=Stout && M.PassLeft<=0.)
            {
                M.Passing=Who;
                M.PassLeft=7.;
                M.PassSide=Who>0 && P(Who).LimbAside!=0.?-FMath::Sign(P(Who).LimbAside):Random.FRand()<.5?-1.:1.;
            }
            if (M.Pause>(Coming?3.:.7) && On.Radius<Stout && On.Travel>60. && On.Length-On.Travel>60.) { Grab=M.Under=true; M.Pause=0; }
            else if (M.Pause>(Coming?5.:3.))
            {
                // One that only sits there makes room, and then nobody is in the way.
                M.Pause=0;
                if (Who<0 || !Members[Who].Available() || !SetOff(Who,PlayerDown>3.?EErrand::Down:EErrand::Rest))
                {
                    // Busy, or on its way too: this one waits and tries again later.
                    Set(I,EAct::Watch,Random.FRandRange(3.f,6.f),FMath::Max(0,Who));
                    M.NextWay=Seconds+4.;
                }
            }
        }
        else M.Pause=FMath::Max(0.,M.Pause-.3*Dt);
        if (M.State==EAct::Nest)
        {
            const bool Leave=M.Age>M.Limit || FVector::Dist(A.Pos,At(0))>2000. || (M.Age>4. && A.NestAt==INDEX_NONE);
            if (Leave && Testing) UE_LOG(LogTemp,Display,TEXT("TROOP %s leaves the nest: age %.1f, at %d, done %.1f, settled %d, sit %.2f, player %.0f away"),CastList[I].Name,M.Age,A.NestAt,A.NestAt>=0?Forest.NestDone[A.NestAt]:-1.,A.NestSettled,A.Sit,FVector::Dist(A.Pos,At(0)));
            if (Leave) { A.NestPress=A.NestAt!=INDEX_NONE; M.Fatigue=0; Set(I,EAct::Rest,2.); }
        }
    }
    else if (Hop && Hop->From==INDEX_NONE && Hop->Kind==EHop::Trunk)
    {
        // Over the soil to the foot of the tree.
        const auto& T=Forest.Trees[Hop->Tree];
        M.Tree=Hop->Tree;
        const double Far=FVector::Dist2D(A.Pos,T.Base)-T.Radius;
        Run=Far>700.;
        Stick=Steering(I,T.Base,.9,Run);
        // One after the other.
        const bool Wait=M.Hold<8. && Far<230. && OnTrunk(I,Hop->Tree,A.Pos);
        M.Hold=Wait?M.Hold+Dt:FMath::Max(0.,M.Hold-Dt);
        if (Wait) { Stick=FVector::ZeroVector; M.Blocked=0; }
        A.Cooldown=Far<100. && !Wait?0.:FMath::Max(A.Cooldown,.18);
        if (Far<M.LastDistance-5.) { M.LastDistance=Far; M.Blocked=0; }
        else M.Blocked+=Dt;
        if (M.Blocked>4. && Testing) UE_LOG(LogTemp,Display,TEXT("TROOP no way to the foot: %.0f away, radius %.0f, stick %.2f, slope %.2f, cooldown %.2f"),Far,T.Radius,Stick.Size(),Forest.Gradient(A.Pos).Size(),A.Cooldown);
        if (M.Blocked>4.) { M.LastDistance=1.e6; M.Blocked=0; Refuse(I,TEXT("no way to the foot")); }
    }
    const bool High=InTrees(I);
    A.Advance(Dt,Stick,Run,false,Grab,A.Airborne());
    if (High && Grounded(I) && !(M.State==EAct::Travel && M.Errand==EErrand::Down))
    {
        ++Stats.Falls;
        if (Testing) UE_LOG(LogTemp,Display,TEXT("TROOP %s came down: state=%d errand=%d"),CastList[I].Name,int(M.State),int(M.Errand));
    }
    ShowFig(I);
}

bool FPrimalTroop::LeftBehind(int I) const
{
    if (!Perched(I)) return PlayerUp<=0. && Gap(I,0)>950.;
    return PlayerUp>0.?FVector::Dist(At(I),At(0))>720.+60.*I:PlayerDown>3.+2.5*I && Seconds>Members[I].Stay;
}

void FPrimalTroop::ChooseInTrees(int I)
{
    auto& M=Members[I];
    const auto& Traits=CastList[I];
    if (!M.Available() || !Perched(I)) return;
    // The player has gone down, and after a while they come after.
    if (PlayerUp<=0. && PlayerDown>3.+2.5*I && (Seconds>M.Stay || FVector::Dist2D(At(I),At(0))>1200.)) { SetOff(I,EErrand::Down); return; }
    if (PlayerUp>0. && FVector::Dist(At(I),At(0))>720.+60.*I && SetOff(I,EErrand::Follow,0)) return;
    if (M.Age<M.Limit) return;
    // The forest has few places for a nest.
    bool Near=false;
    for (const auto& Site:Forest.Nests) Near|=FVector::Dist(Site.Frame.GetLocation(),At(0))<1600.;
    if (Near && Random.FRand()<(M.Fatigue>.7?.6:.2) && SetOff(I,EErrand::Nest)) return;
    if (M.Hunger>.55 && SetOff(I,EErrand::Feed)) return;
    if (M.Cooldown<=0. && M.Company>.38)
    {
        int Friend=INDEX_NONE;
        double Best=-.25;
        for (int J=1;J<Count;++J)
        {
            const auto& N=Members[J];
            if (I==J || !N.Available() || N.Cooldown>0. || !Perched(J) || Gap(I,J)>1100. || P(J).FootingSlope(At(J)).Size()>.38) continue; // too steep to sit
            // There has to be room behind it.
            bool Room=true;
            for (int K=0;K<Count;++K) Room&=K==I || K==J || Gap(J,K)>170.;
            const double Like=M.Memory[J].Affinity()+N.Memory[I].Trust*.35-.0004*Gap(I,J);
            if (Room && Like>Best) { Friend=J; Best=Like; }
        }
        if (Friend>0 && SetOff(I,EErrand::Join,Friend))
        {
            // The other one has seen it coming and stays.
            Set(Friend,EAct::Rest,14.);
            return;
        }
    }
    if (Random.FRand()<.25+.35*Traits.Curious && SetOff(I,Random.FRand()<.5?EErrand::Feed:EErrand::Rest)) return;
    Set(I,Random.FRand()<.6?EAct::Rest:EAct::Watch,Random.FRandRange(6.f,14.f),0);
}

int32 FPrimalTroop::ByNest(const TArray<int32>& Places) const
{
    double Least=1.e9;
    int32 Best=Places[0];
    for (int32 L:Places) for (const auto& Site:Forest.Nests)
    {
        const double Far=FVector::Dist(Forest.LimbAt(L,.45*Forest.LimbAt(L,0).Length).Middle,Site.Frame.GetLocation());
        if (Far>500. && Far<Least) { Least=Far; Best=L; }
    }
    return Best;
}

TArray<int32> FPrimalTroop::StoutLimbs() const
{
    TArray<int32> Places;
    for (const auto& Tree:Roots) for (int32 L:Tree.Value)
        if (Forest.LimbAt(L,0).Length>350. && Forest.LimbAt(L,150.).Radius>8. && Safe(Forest.LimbAt(L,200.).Middle,60.)) Places.Add(L);
    return Places;
}

// The player on a limb and the troop on the soil below.
void FPrimalTroop::SitOn(int32 Limb)
{
    Host.ResetPlayer();
    const auto On=Forest.LimbAt(Limb,.45*Forest.LimbAt(Limb,0).Length);
    Host.Pos=FVector(On.Middle.X,On.Middle.Y,On.Top);
    Host.LimbUnderfoot=Limb;
    Host.Heading=Host.Yaw=On.Along.Rotation().Yaw;
    Host.Bucket=APrimalForest::Cell(Host.Pos);
    Forest.Query(Host.Pos,Host.Nearby);
    if (!Solo) Place();
    PlayerUp=PlayerDown=0;
}

// -TroopCanopy=1, 2 or 3 films one of them, 0 what the player sees. -Place=0
// to 9 picks the limb, -From= and -For= the seconds, -Down lets the player go
// down at -From, -Roam lets it run through the canopy. -Until= waits for a
// state of the filmed one, such as 17 for the nest, or 99 for lying down.
// -Away= and -Side= set the camera.
void FPrimalTroop::FilmTrees(int Who)
{
    constexpr double Dt=PrimalSocial::TickSeconds;
    static FVector Middle, Aside;
    static double Since=0;
    double From=0, For=20, Far=430, Side=0;
    int Place=0, Until=INDEX_NONE;
    const TCHAR* Args=FCommandLine::Get();
    FParse::Value(Args,TEXT("From="),From);
    FParse::Value(Args,TEXT("For="),For);
    FParse::Value(Args,TEXT("Away="),Far);
    const bool Fixed=FParse::Value(Args,TEXT("Side="),Side);
    FParse::Value(Args,TEXT("Place="),Place);
    FParse::Value(Args,TEXT("Until="),Until);
    const bool Roam=FParse::Param(Args,TEXT("Roam"));
    static int Moves=0;
    static TArray<double> Took[4]; // -TroopBench: frame, graphics card, game thread and troop, ms
    static double Last=0;
    double Troop=0;
    auto Go=[&]()
    {
        // The rhythm of the test: eight seconds of travel and eight of rest.
        if (Roam && Seconds>8. && Moves++%960<480) Host.RoamStep(137.5*Place,Moves,true);
        else { Host.Cooldown=.2; Host.Advance(Dt,FVector::ZeroVector,false,false); }
        LastPlayer=At(0);
        const double Start=FPlatformTime::Seconds();
        if (Solo) Seconds+=Dt; else Step(); // the same path either way
        Troop=(FPlatformTime::Seconds()-Start)*1000.;
    };
    ++Frame;
    Host.Menu=false;
    Host.UI.Black=0;
    if (Frame==1)
    {
        if (Solo) MapTrees();
        const auto Places=StoutLimbs();
        // -Ground leaves the player at the start of the game.
        if (!FParse::Param(Args,TEXT("Ground"))) SitOn(Until==int(EAct::Nest)?ByNest(Places):Places[Place*Places.Num()/10]);
        for (int F=0;F<From*60;++F) Go();
        for (int F=0;Until>=0 && F<60*900 && (Until==99?P(Who).Social.Lie<.05:int(Members[Who].State)!=Until);++F) Go();
        UE_LOG(LogTemp,Display,TEXT("TROOP film begins at %.0f s, %s state=%d"),Seconds,CastList[Who].Name,int(Members[Who].State));
        if (FParse::Param(Args,TEXT("Down"))) { const FVector Foot=Pick(At(0),100.,500.,0); Host.ResetPlayer(); Host.Pos=LastPlayer=Foot; }
        Middle=At(Who)+FVector(0,0,45);
    }
    const int F=Frame-61; // a second for the light to settle
    if (F>=0) Go();
    if (!Solo) for (int I=1;I<Count;++I) { P(I).SetActorHiddenInGame(false); P(I).KeepMuscles(); }
    Host.Camera(Dt);
    if (Who)
    {
        const auto& A=P(Who);
        Middle+=(At(Who)+FVector(0,0,45.*A.BodyScale)-Middle)*(1.-FMath::Exp(-Dt*14.));
        // From a side without wood in the way, for as long as it stays so.
        auto Wood=[&](FVector Way)
        {
            double Cost=0;
            for (double D=60.;D<=Far;D+=20.)
            {
                const FVector Q=Middle+Way*D;
                for (const auto& Tree:Roots) { const auto& T=Forest.Trees[Tree.Key]; if (FVector::Dist2D(T.Base,Q)<T.Radius+22.) Cost+=10.; }
                TArray<int32> Near;
                Forest.LimbsNear(Q,40.,Near);
                for (int32 L:Near) { const auto On=Forest.OnLimb(L,Q); if (FVector::Dist(On.Middle,Q)<On.Radius+18.) Cost+=2.; }
                if (Q.Z<Forest.HeightAt(Q)+30.) Cost+=5.;
            }
            return Cost;
        };
        Since+=Dt;
        if (Fixed) Aside=FRotator(12,Side,0).Vector();
        else if (Frame==1 || (Since>2.5 && Wood(Aside)>4.))
        {
            double Best=1.e9;
            const FVector Front=A.Climbing()?A.Outward:FRotator(0,A.Heading+90.,0).Vector();
            for (int K=0;K<24;++K) for (double Lift:{8.,-14.,28.})
            {
                const FVector Way=FRotator(Lift,15.*K,0).Vector();
                const double Cost=Wood(Way)+3.*(1.-FMath::Abs(Way|Front))+.02*FMath::Abs(Lift-8.);
                if (Cost<Best) { Best=Cost; Aside=Way; }
            }
            Since=0;
        }
        Host.View->SetWorldLocationAndRotation(Middle+Aside*Far,(-Aside).Rotation());
        Host.View->FieldOfView=52.f;
    }
    const double Now=FPlatformTime::Seconds();
    if (Timed && F>=0)
    {
        const double Values[]={(Now-Last)*1000.,FPlatformTime::ToMilliseconds64(RHIGetGPUFrameCycles()),FPlatformTime::ToMilliseconds64(GGameThreadTime),Troop};
        for (int K=0;K<4;++K) Took[K].Add(Values[K]);
    }
    Last=Now;
    if (!Timed && F>=0 && F<For*60 && F%2==0)
    {
        Picture(FString::Printf(TEXT("Canopy%d_%04d.png"),Who,F/2),false,false);
        if (F%60==0) for (int I=1;I<Count;++I) UE_LOG(LogTemp,Display,TEXT("TROOP film %d s: %s state=%d errand=%d mode=%d way=%d, %.1f m up"),F/60,CastList[I].Name,int(Members[I].State),int(Members[I].Errand),int(P(I).Mode),Members[I].Way.Num(),.01*(At(I).Z-Forest.HeightAt(At(I))));
    }
    if (Timed && F==int(For*60)+1)
    {
        for (auto& T:Took) T.Sort();
        auto Part=[&](int K,double Share) { return Took[K][int(Share*(Took[K].Num()-1))]; };
        UE_LOG(LogTemp,Display,TEXT("TROOP bench%s: %d frames, median %.2f ms (%.1f fps), 95%% %.2f, 99%% %.2f; graphics card %.2f; game thread %.2f, 99%% %.2f; troop %.3f, 99%% %.2f, worst %.2f"),
            Solo?TEXT(" alone"):TEXT(""),Took[0].Num(),Part(0,.5),1000./Part(0,.5),Part(0,.95),Part(0,.99),Part(1,.5),Part(2,.5),Part(2,.99),Part(3,.5),Part(3,.99),Part(3,1.));
    }
    if (F==int(For*60)+1) FPlatformMisc::RequestExitWithStatus(false,0);
}

// A player up in the trees and the troop on the soil below: do they come up,
// keep up, come down again and live up there without falling or getting stuck?
void FPrimalTroop::ReviewTrees()
{
    constexpr double Dt=PrimalSocial::TickSeconds;
    struct FCount { int Frames=0, Standing=0, Bark=0, Air=0, Hang=0, Off=0, Swim=0, Jumps=0; double Worst=0; } N;
    FVector Last[Count];
    int Was[Count]={};
    for (int I=0;I<Count;++I) Last[I]=At(I);
    auto Look=[&]()
    {
        Step();
        Sample();
        for (int I=1;I<Count;++I)
        {
            const auto& A=P(I);
            const double Moved=FVector::Dist(A.Pos,Last[I]);
            if (Moved>18. && N.Jumps<12) UE_LOG(LogTemp,Display,TEXT("TROOP jump of %.0f cm (%.0f %.0f %.0f) after mode %d, %s state=%d mode=%d limb=%d hop=%d"),
                Moved,(A.Pos-Last[I]).X,(A.Pos-Last[I]).Y,(A.Pos-Last[I]).Z,Was[I],CastList[I].Name,int(Members[I].State),int(A.Mode),A.LimbUnderfoot,Members[I].Way.Num()?int(Members[I].Way[0].Kind):-1);
            if (Moved>N.Worst) N.Worst=Moved;
            N.Jumps+=Moved>18.;
            Last[I]=A.Pos;
            Was[I]=int(A.Mode)+(A.HaulLeft>0.?100:0);
            if (Members[I].State!=EAct::Travel) continue;
            ++N.Frames;
            N.Bark+=A.Climbing();
            N.Air+=A.Airborne();
            N.Hang+=A.Hanging();
            N.Standing+=Settled(I) && A.Speed.Size2D()<12.;
            if (!Perched(I)) continue;
            const auto On=Forest.OnLimb(A.LimbUnderfoot,A.Pos);
            N.Off+=FMath::Abs(A.Pos.Z-On.Top)>8.+FMath::Abs(A.StepUp) || On.Aside>On.Radius;
        }
    };
    auto Sit=[&](int32 Limb)
    {
        SitOn(Limb);
        for (int I=0;I<Count;++I) Last[I]=At(I);
    };
    // -Part=1, 2 or 3 runs only that part.
    int Part=0;
    FParse::Value(FCommandLine::Get(),TEXT("Part="),Part);
    int Trials=10, Came=0, Missed=0, Back=0, Stayed=0;
    FParse::Value(FCommandLine::Get(),TEXT("Trials="),Trials);
    double Took=0;
    const TArray<int32> Places=StoutLimbs();
    for (int Trial=0;Part<2 && Trial<Trials && Places.Num();++Trial)
    {
        Sit(Places[int(int64(Trial)*Places.Num()/Trials)]);
        double When[Count]={};
        for (int F=0;F<60*75;++F)
        {
            Host.Advance(Dt,FVector::ZeroVector,false,false);
            Look();
            bool All=true;
            for (int I=1;I<Count;++I)
            {
                if (When[I]==0. && Perched(I) && Gap(0,I)<800.) When[I]=F*Dt;
                All&=When[I]>0.;
            }
            if (All) break;
        }
        for (int I=1;I<Count;++I)
        {
            if (When[I]>0.) { ++Came; Took+=When[I]; continue; }
            ++Missed;
            const auto& M=Members[I];
            UE_LOG(LogTemp,Display,TEXT("TROOP trees trial %d: %s is %.1f m away after 75 s, %.1f m up of the player's %.1f, state=%d errand=%d way=%d mode=%d"),
                Trial,CastList[I].Name,.01*Gap(0,I),.01*(At(I).Z-Forest.HeightAt(At(I))),.01*(At(0).Z-Forest.HeightAt(At(0))),int(M.State),int(M.Errand),M.Way.Num(),int(P(I).Mode));
        }
        // The player goes down.
        const FVector Foot=Pick(At(0),100.,500.,0);
        Host.ResetPlayer();
        Host.Pos=Foot;
        LastPlayer=Foot;
        bool Was0[Count]={};
        for (int F=0;F<60*60;++F)
        {
            Host.Cooldown=.2;
            Host.Advance(Dt,FVector::ZeroVector,false,false);
            Look();
            for (int I=1;I<Count;++I) Was0[I]|=Grounded(I);
        }
        for (int I=1;I<Count;++I)
        {
            const bool Is=Was0[I];
            (Is?Back:Stayed)++;
            if (!Is) UE_LOG(LogTemp,Display,TEXT("TROOP trees trial %d: %s stays up, state=%d errand=%d way=%d mode=%d age %.0f of %.0f, stay %.0f, down %.0f, next %.0f"),Trial,CastList[I].Name,
                int(Members[I].State),int(Members[I].Errand),Members[I].Way.Num(),int(P(I).Mode),Members[I].Age,Members[I].Limit,Members[I].Stay-Seconds,PlayerDown,Members[I].NextWay-Seconds);
        }
    }
    if (Part<2)
    {
    UE_LOG(LogTemp,Display,TEXT("TROOP trees: %d of %d came up in %.1f s on average, %d of %d back down within 60 s; %d leaps, %d fell, %d refused, %d lost, %d plans, the slowest %.1f ms"),
        Came,Came+Missed,Took/FMath::Max(1,Came),Back,Back+Stayed,Stats.Leaps,Stats.Falls,Stats.Refusals,Stats.Lost,Stats.Plans,Stats.PlanWorst);
    UE_LOG(LogTemp,Display,TEXT("TROOP trees on the way: standing %.0f%%, on bark %.0f%%, in the air %.0f%%, hanging %.0f%%, off the wood %d of %d frames, %d frames over 18 cm, worst %.1f"),
        100.*N.Standing/FMath::Max(1,N.Frames),100.*N.Bark/FMath::Max(1,N.Frames),100.*N.Air/FMath::Max(1,N.Frames),100.*N.Hang/FMath::Max(1,N.Frames),N.Off,N.Frames,N.Jumps,N.Worst);
    Check(Came>=.9*(Came+Missed),TEXT("they come up to a player in the trees"));
    Check(Back>=.8*(Back+Stayed),TEXT("they come down again after the player"));
    Check(Stats.Falls*50<=Stats.Leaps+50,TEXT("they do not fall"));
    Check(N.Off*200<N.Frames && !Stats.WetFrames && !Stats.Invalid,TEXT("they stay on the wood"));
    }

    // Along with a player who runs through the canopy.
    double Apart=0;
    int Moments=0, Behind=0;
    for (int Trial=0;Part%2==0 && Trial<6 && Places.Num();++Trial)
    {
        Sit(Places[int(int64(Trial)*Places.Num()/6)]);
        for (int F=0;F<60*20;++F) { Host.Advance(Dt,FVector::ZeroVector,false,false); Look(); }
        Host.RoamStill=Host.RoamTries=0;
        for (int F=0;F<60*50;++F)
        {
            // Eight seconds of travel and eight of rest.
            if (F%960<480) Host.RoamStep(137.5*Trial,F,true); else Host.Advance(Dt,FVector::ZeroVector,false,false);
            LastPlayer=At(0);
            Look();
            if (F%60==0 && F>1200) for (int I=1;I<Count;++I) { ++Moments; Apart+=Gap(0,I); Behind+=Gap(0,I)>2500.; }
        }
    }
    if (Moments) UE_LOG(LogTemp,Display,TEXT("TROOP trees behind a running player: %.1f m on average, more than 25 m away %.0f%% of the time, %d fell"),.01*Apart/FMath::Max(1,Moments),100.*Behind/FMath::Max(1,Moments),Stats.Falls);
    if (Moments) Check(Behind*6<Moments,TEXT("they keep up with a player in the canopy"));

    // Ten minutes up there with nothing going on.
    if (Places.Num() && Part%3==0)
    {
        // Close to a place for a nest, or -Where= percent of the way through the list.
        int Where=0;
        const bool Told=FParse::Value(FCommandLine::Get(),TEXT("Where="),Where);
        Sit(Told?Places[Where*Places.Num()/100]:ByNest(Places));
        double Longest=0, Since[Count]={};
        int Shared=0; // frames with somebody else in the nest
        FVector Stood[Count];
        for (int I=0;I<Count;++I) Stood[I]=At(I);
        for (auto& M:Members) for (int& V:M.Visits) V=0;
        const int Before=Members[1].Memory[2].Times[int(EEvent::Groom)]+Members[2].Memory[1].Times[int(EEvent::Groom)]+Members[1].Memory[3].Times[int(EEvent::Groom)]+Members[3].Memory[1].Times[int(EEvent::Groom)]+Members[2].Memory[3].Times[int(EEvent::Groom)];
        double Finished=0;
        Stats.Contacts=Stats.Touching=Stats.CloseFrames=0;
        Stats.MinRatio=100.;
        int High=0, All=0;
        for (int F=0;F<36000;++F)
        {
            Host.Advance(Dt,FVector::ZeroVector,false,false);
            Look();
            for (int I=1;I<Count;++I)
            {
                ++All;
                High+=InTrees(I);
                // Wants to go and doesn't get anywhere.
                const EAct Now=Members[I].State;
                if (Now==EAct::Nest) for (int J=0;J<Count;++J) Shared+=J!=I && Gap(I,J)<60.;
                Since[I]+=Now==EAct::Travel?Dt:0.;
                if (FVector::Dist(At(I),Stood[I])>100. || Now==EAct::Eat || Now==EAct::Rest || Now==EAct::Groom || Now==EAct::Receive || Now==EAct::Nest) { Since[I]=0; Stood[I]=At(I); }
                Longest=FMath::Max(Longest,Since[I]);
                if (Now==EAct::Travel && int(Since[I]*60.+.5)==60*25)
                {
                    const auto& M=Members[I];
                    UE_LOG(LogTemp,Display,TEXT("TROOP 25 s without getting on at %.0f s: %s state=%d errand=%d way=%d mode=%d age %.0f, next %.0f, stout %.0f, kind=%d leave %.0f, spot %.0f, pause %.1f hold %.1f, passing %d %.1f"),Seconds,CastList[I].Name,int(M.State),int(M.Errand),M.Way.Num(),int(P(I).Mode),M.Age,M.NextWay-Seconds,P(I).LimbUnderfoot>=0?Forest.OnLimb(P(I).LimbUnderfoot,At(I)).Radius:0.,M.Way.Num()?int(M.Way[0].Kind):-1,M.Way.Num()?M.Way[0].Leave:0.,M.Spot,M.Pause,M.Hold,M.Passing,M.PassLeft);
                    for (int J=0;J<Count;++J) if (Perched(J)) UE_LOG(LogTemp,Display,TEXT("TROOP   %s on limb %d at %.0f of %.0f, state=%d"),J?CastList[J].Name:TEXT("You"),P(J).LimbUnderfoot,Forest.OnLimb(P(J).LimbUnderfoot,At(J)).Travel,Forest.OnLimb(P(J).LimbUnderfoot,At(J)).Length,int(Members[J].State));
                }
            }
        }
        for (double Done:Forest.NestDone) Finished+=Done>=Forest.NestSteps;
        const int Groomed=Members[1].Memory[2].Times[int(EEvent::Groom)]+Members[2].Memory[1].Times[int(EEvent::Groom)]+Members[1].Memory[3].Times[int(EEvent::Groom)]+Members[3].Memory[1].Times[int(EEvent::Groom)]+Members[2].Memory[3].Times[int(EEvent::Groom)]-Before;
        for (int I=1;I<Count;++I)
        {
            const auto& V=Members[I].Visits;
            UE_LOG(LogTemp,Display,TEXT("TROOP trees %s: travel=%d eat=%d rest=%d meet=%d groom=%d nest=%d"),CastList[I].Name,V[int(EAct::Travel)],V[int(EAct::Eat)],V[int(EAct::Rest)],V[int(EAct::Meet)],V[int(EAct::Groom)]+V[int(EAct::Receive)],V[int(EAct::Nest)]);
        }
        UE_LOG(LogTemp,Display,TEXT("TROOP trees ten minutes: %.0f%% in the trees, groomings=%d nests=%.0f, hand on the coat %d of %d frames, closest %.1f, crowded %d frames, longest without getting on %.0f s"),
            100.*High/All,Groomed,Finished,Stats.Touching,Stats.Contacts,Stats.MinRatio,Stats.CloseFrames,Longest);
        UE_LOG(LogTemp,Display,TEXT("TROOP trees frames with two in a nest: %d"),Shared);
        Check(Shared<120,TEXT("one nest, one chimp"));
        Check(Longest<60.,TEXT("nobody is stuck behind another"));
        Check(High>.8*All && Groomed>=2 && (Told || Finished>=1.),TEXT("they rest, groom and nest in the trees"));
        Check(Stats.Touching>.85*Stats.Contacts,TEXT("the grooming hand reaches the coat on a limb"));
    }
    UE_LOG(LogTemp,Display,TEXT("TROOP bodies inside each other: %d frames on limbs, %d elsewhere, %.0f cm at most"),Stats.DeepFrames[0],Stats.DeepFrames[1],Stats.Deepest);
    UE_LOG(LogTemp,Display,TEXT("TROOP REVIEW failures=%d"),Failures);
    FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
}
