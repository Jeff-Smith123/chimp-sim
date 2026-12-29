#include "PrimalTroop.h"
#include "PrimalPawn.h"
#include "PrimalForest.h"
#include "Camera/CameraComponent.h"

using namespace PrimalSocial;

void FPrimalTroop::Set(int I,EAct What,double Duration,int Other)
{
    auto& M=Members[I];
    M.State=What;
    M.Peer=Other;
    M.Age=M.Blocked=M.LastTag=M.ContactTime=0;
    M.LastDistance=1e6;
    M.Limit=Duration;
    M.Goal=M.Start=At(I);
    M.Face=P(I).Heading;
    M.Tree=INDEX_NONE;
    M.Descending=false;
    M.Giving=M.Drowsy=false;
    ++M.Visits[int(What)];
    if (What==EAct::Rest && I)
    {
        M.Lies=Duration>11. && Random.FRand()<.8 && RoomToLie(I,At(I),M.Face);
        M.Sprawl=FMath::Max(0.,Random.FRand()*1.6-.6);
    }
}

int FPrimalTroop::Target() const
{
    if (Members[0].State==EAct::Meet || Members[0].State==EAct::Groom ||
        Members[0].State==EAct::Receive) return Members[0].Peer;
    const FVector Look=Host.View->GetForwardVector().GetSafeNormal2D();
    double Best=1e6;
    int Choice=INDEX_NONE;
    for (int I=1;I<Count;++I)
    {
        if (Gap(0,I)>InteractionRange || !Settled(I)) continue;
        const FVector Direction=(At(I)-At(0)).GetSafeNormal2D();
        // Camera aim takes precedence but an animal beside the player is easy to select.
        const double Score=Gap(0,I)+235.*(1.-(Look|Direction));
        if (Score<Best) { Best=Score; Choice=I; }
    }
    return Choice;
}

bool FPrimalTroop::Request(ERequest What,int J)
{
    auto& Player=Members[0];
    if (What==ERequest::Call)
    {
        if (Seconds<NextCall) { Notice(TEXT("Give them a moment to answer.")); return false; }
        NextCall=Seconds+6.;
        Player.Voice=1.7;
        TArray<FString> Replies;
        for (int I=1;I<Count;++I)
        {
            auto& M=Members[I];
            const auto& T=CastList[I];
            if (Gap(I,0)>CallRange || !M.Available() || !Settled(I)) continue;
            if (M.Memory[0].Affinity()+.32*T.Social+.16*T.Curious-.18*T.Aggressive<.16)
            {
                Set(I,EAct::Watch,2.7,0);
                continue;
            }
            Set(I,EAct::Answer,12.,0);
            M.Reply=.45+.36*I+Gap(I,0)/2400.;
            Replies.Add(T.Name);
        }
        if (Replies.IsEmpty()) Notice(TEXT("You call. No one answers."));
        else if (Replies.Num()==1) Notice(Replies[0]+TEXT(" answers your call."));
        else if (Replies.Num()==2) Notice(Replies[0]+TEXT(" and ")+Replies[1]+TEXT(" answer."));
        else Notice(TEXT("All three answer your call."));
        return !Replies.IsEmpty();
    }
    if (J<=0 || J>=Count || Gap(0,J)>InteractionRange || !Settled(0) || !Settled(J))
    {
        Notice(Host.Aloft()?TEXT("Move closer along the limbs or call the troop."):TEXT("Move closer on dry ground or call the troop."));
        return false;
    }
    auto& M=Members[J];
    const TCHAR* Name=CastList[J].Name;
    if (What==ERequest::Display)
    {
        if (Seconds<NextDisplay) return false;
        NextDisplay=Seconds+4.;
        if (Player.State==EAct::Groom || Player.State==EAct::Receive || Player.State==EAct::Meet) BreakPair(0,false);
        const int Protected=M.State==EAct::Challenge?M.Peer:INDEX_NONE;
        Challenge(0,J);
        if (Protected>0)
        {
            Remember(Protected,0,EEvent::Defend,.22,-.14);
            Notice(FString::Printf(TEXT("You step in for %s."),CastList[Protected].Name));
        }
        return true;
    }
    if (Host.Speed.Size2D()>24 || !Player.Available())
    {
        Notice(TEXT("Come to a stop first."));
        return false;
    }
    if (!M.Available() && M.State!=EAct::Answer && M.State!=EAct::Yield)
    {
        Notice(FString::Printf(TEXT("%s is busy."),Name));
        return false;
    }
    if (What==ERequest::Share)
    {
        if (Fruit<=0) { Notice(TEXT("Rest near a trunk to gather figs.")); return false; }
        if (Gap(0,J)>190.) { Notice(FString::Printf(TEXT("Move within two steps of %s."),Name)); return false; }
        --Fruit;
        Remember(J,0,EEvent::Fruit,.28,-.36);
        M.Hunger=0;
        Set(J,EAct::Eat,.9+2.*BiteTime,0);
        Set(0,EAct::Watch,1.5,J);
        Notice(FString::Printf(TEXT("%s accepts a fig."),Name));
        return true;
    }
    if (M.Memory[0].Affinity()<-.26)
    {
        Set(J,EAct::Yield,3.4,0);
        M.Goal=At(J)+(At(J)-At(0)).GetSafeNormal2D()*260.;
        Notice(FString::Printf(TEXT("%s keeps away. Try offering food."),Name));
        return false;
    }
    if (Perched(0) || Perched(J))
    {
        // It comes over to this limb. The way there takes a while.
        const bool Same=Host.LimbUnderfoot==P(J).LimbUnderfoot;
        if (Same && Gap(0,J)<240.) PairUp(0,J);
        else
        {
            M.NextWay=0;
            if (!SetOff(J,EErrand::Join,0)) { Notice(FString::Printf(TEXT("%s can't get to this limb."),Name)); return false; }
            M.Giving=true;
        }
        Notice(FString::Printf(TEXT("Stay still while %s settles beside you."),Name));
        return true;
    }
    if (Forest.Gradient(At(0)).Size()>.38)
    {
        Notice(TEXT("Find level ground to sit together."));
        return false;
    }
    Approach(0,J);
    Notice(FString::Printf(TEXT("Stay still while %s settles beside you."),Name));
    return true;
}

void FPrimalTroop::Approach(int Giver,int Receiver)
{
    // The receiver presents its back. For a player invitation only the NPC
    // steps into place. The player's input and heading remain fully live.
    const double Facing=Receiver==0 || Giver==0?Host.Heading:P(Receiver).Heading;
    const double Side=Random.FRand()<.5?-1.:1.;
    for (int I:{Giver,Receiver})
    {
        auto& M=Members[I];
        Set(I,EAct::Meet,11.,I==Giver?Receiver:Giver);
        M.Side=Side;
        M.Giving=I==Giver;
        M.Face=Facing;
    }
}

void FPrimalTroop::BreakPair(int I,bool Interrupted)
{
    auto& M=Members[I];
    const int J=M.Peer;
    if (J<0 || Members[J].Peer!=I) return;
    const bool Player=I==0 || J==0;
    if (Player) NextVisit=Seconds+60.;
    if (Player && Interrupted && Members[0].Giving)
    {
        const int Other=I==0?J:I;
        Remember(Other,0,EEvent::Left,-.07);
        Notice(FString::Printf(TEXT("You leave %s waiting."),CastList[Other].Name));
    }
    for (int K:{I,J})
    {
        Members[K].Cooldown=Interrupted?6.:12.;
        Set(K,EAct::Rest,2.3+K*.8);
    }
}

void FPrimalTroop::Challenge(int I,int Victim)
{
    auto& V=Members[Victim];
    V.Pause=0;
    if (V.State==EAct::Groom || V.State==EAct::Receive || V.State==EAct::Meet ||
        V.State==EAct::Chase || V.State==EAct::RunAway) BreakPair(Victim,false);
    Set(I,EAct::Challenge,3.2,Victim);
    Members[I].Voice=1.1;
    Members[I].Cooldown=24.;
    Remember(Victim,I,EEvent::Threat,-.31,.48);
    if (Perched(Victim))
    {
        // Nobody steps in between on a limb. It leaves for another one.
        V.NextWay=0;
        if (!SetOff(Victim,EErrand::Away,I)) Set(Victim,EAct::Yield,4.2,I);
        V.Cooldown=12.;
        Notice(FString::Printf(TEXT("%s backs away from %s."),CastList[Victim].Name,I?CastList[I].Name:TEXT("you")));
        return;
    }
    int Guard=INDEX_NONE;
    double Best=.36;
    for (int K=1;K<Count;++K)
    {
        if (K==I || K==Victim || !Members[K].Available() || Gap(K,Victim)>780. || !Grounded(K)) continue;
        const auto& M=Members[K];
        const double Support=M.Memory[Victim].Affinity()-.44*M.Memory[I].Trust+.23*CastList[K].Bold;
        if (Support>Best) { Guard=K; Best=Support; }
    }
    const FVector Away=(At(Victim)-At(I)).GetSafeNormal2D();
    Set(Victim,EAct::Yield,4.2,I);
    V.Goal=At(Victim)+Away*(460.-250.*CastList[Victim].Bold);
    V.Cooldown=12.;
    if (Guard>=0)
    {
        Set(Guard,EAct::Guard,4.6,I);
        Members[Guard].Goal=At(Victim)-Away*FMath::Min(130.,.45*Gap(I,Victim));
        Members[Guard].Voice=1.3;
        Remember(Victim,Guard,EEvent::Defend,.11);
        Remember(Guard,I,EEvent::Threat,-.075,.08);
        Notice(FString::Printf(TEXT("%s steps in for %s."),CastList[Guard].Name,CastList[Victim].Name));
    }
    else Notice(FString::Printf(TEXT("%s backs away from %s."),CastList[Victim].Name,I?CastList[I].Name:TEXT("you")));
}

void FPrimalTroop::SocialStep(int I)
{
    // Resolve a pair exactly once. Its other member may have been interrupted
    // by movement or a display since the last decision.
    auto& M=Members[I];
    const int J=M.Peer;
    if (J<0 || I>J || Members[J].Peer!=I) return;
    auto& N=Members[J];
    if (M.State==EAct::Chase || M.State==EAct::RunAway)
    {
        if (M.Age>M.Limit || !Grounded(I) || !Grounded(J))
        {
            if (M.Age>3.)
            {
                Remember(I,J,EEvent::Play,.045);
                Remember(J,I,EEvent::Play,.045);
                M.Company=N.Company=.12;
            }
            BreakPair(I,false);
            return;
        }
        auto& Runner=M.State==EAct::RunAway?M:N;
        const int R=M.State==EAct::RunAway?I:J, Chaser=R==I?J:I;
        if (Runner.Age-Runner.LastTag>1.4 && ((At(R)-Runner.Goal).Size2D()<90. || Gap(R,Chaser)<150.))
        {
            // Change roles at a tag, keeping the original end time.
            Runner.State=EAct::Chase;
            M.LastTag=N.LastTag=Runner.Age;
            Members[Chaser].State=EAct::RunAway;
            Members[Chaser].Goal=Pick(Home,220.,720.,Chaser);
            Members[Chaser].Limit=Runner.Limit;
            if (Gap(R,Chaser)<150.) Members[Chaser].Goal+=
                (At(Chaser)-At(R)).GetSafeNormal2D()*200.;
        }
        return;
    }
    if (M.State!=EAct::Groom && M.State!=EAct::Receive && M.State!=EAct::Meet) return;
    const int G=M.Giving?I:J, R=G==I?J:I;
    if (I==0 && (Host.Speed.Size2D()>28. || !Settled(0) || FVector::Dist2D(At(0),M.Start)>32.))
    {
        BreakPair(I,true);
        return;
    }
    if (M.State==EAct::Meet)
    {
        const FVector Fwd=FRotator(0,M.Face,0).Vector();
        // On a limb there is only room straight behind.
        const bool Aloft=Perched(R);
        const FVector Offset=Fwd*(53.*P(G).BodyScale+23.*P(R).BodyScale+(Aloft?25.:42.)*FMath::Max(0.,P(R).BodyScale-P(G).BodyScale))
            +FVector::CrossProduct(FVector::UpVector,Fwd)*(Aloft?0.:M.Side*22.*P(G).BodyScale);
        // The player turns to or from its partner there, as long as it waits.
        if (Aloft && I==0) Host.Heading+=FMath::Clamp(FMath::FindDeltaAngleDegrees(Host.Heading,M.Face),-2.5,2.5);
        const int Walker=G==0?R:G;
        auto& W=Members[Walker];
        W.Goal=G==0?At(G)+Offset:At(R)-Offset;
        if (Aloft)
        {
            const auto On=Forest.OnLimb(P(R).LimbUnderfoot,W.Goal);
            W.Goal=FVector(On.Middle.X,On.Middle.Y,On.Top);
        }
        const double Error=(W.Goal-At(Walker)).Size2D();
        const bool Facing=FMath::Abs(FMath::FindDeltaAngleDegrees(P(Walker).Heading,M.Face))<15.
            && (!Aloft || FMath::Abs(FMath::FindDeltaAngleDegrees(P(R).Heading,M.Face))<15.);
        // Rather a little too far than in its back.
        const bool Close=FVector::Dist2D(At(G),At(R))<Offset.Size2D()-6.;
        if (Error<(Close?9.5:13.) && Facing && P(Walker).Speed.Size2D()<14. && FMath::Abs(At(I).Z-At(J).Z)<29.)
        {
            const double Side=M.Side;
            const double Lasts=I==0?GroomTime:Random.FRandRange(float(GroomLeast),float(GroomMost));
            Set(G,EAct::Groom,Lasts,R);
            Set(R,EAct::Receive,Lasts,G);
            Members[G].Giving=true;
            M.Side=N.Side=Side;
            if (I==0) Notice(G==0?FString::Printf(TEXT("Grooming %s"),CastList[J].Name):
                FString::Printf(TEXT("%s is grooming you."),CastList[J].Name));
        }
        else if (M.Age>M.Limit || !Settled(I) || !Settled(J) || P(I).LimbUnderfoot!=P(J).LimbUnderfoot)
        {
            BreakPair(I,false);
            if (I==0) Notice(TEXT("No room here. Try a clearer spot."));
        }
        return;
    }
    if (Gap(I,J)>125. || !Settled(I) || !Settled(J))
    {
        BreakPair(I,false);
        return;
    }
    // So can the rest of a long grooming.
    if (I && M.Age>GroomTime && M.Limit>M.Age+1. && (LeftBehind(I) || LeftBehind(J))) M.Limit=N.Limit=M.Age+1.;
    const auto& Actor=P(G);
    if (Actor.Social.Hand>=0 && Actor.Social.Reach>.95)
    {
        const int Pad=Actor.Id.FindChecked(Actor.Social.Hand?TEXT("knuckleR"):TEXT("knuckleL"));
        const FVector Placed=Actor.GetActorTransform().TransformPosition(Actor.Pose[Pad].GetLocation());
        if (FVector::Dist(Placed,TouchPoint(G))<6.) Members[G].ContactTime+=TickSeconds;
    }
    if (M.Age>=M.Limit)
    {
        if (Members[G].ContactTime<1.5)
        {
            if (I==0) Notice(TEXT("Too far apart to groom. Try level ground."));
            BreakPair(I,false);
            return;
        }
        Remember(R,G,EEvent::Groom,.21,-.26);
        Remember(G,R,R==0?EEvent::Reciprocate:EEvent::Groom,.09,-.12);
        M.Company=N.Company=0;
        if (I==0) Notice(FString::Printf(TEXT("%s settles. Your bond grows."),CastList[J].Name));
        BreakPair(I,false);
        // Then often the other one takes its turn.
        if (I && !LeftBehind(I) && Random.FRand()<.45) { if (Perched(R)) PairUp(R,G); else Approach(R,G); }
    }
}

void FPrimalTroop::LieDown(int I)
{
    double Face;
    if (!RoomToLie(I,At(I),Face))
        for (int Trial=0;Trial<8;++Trial)
            if (const FVector Seat=Pick(At(I),120.,520.,I);RoomToLie(I,Seat,Face))
            {
                Set(I,EAct::Roam,10.);
                Members[I].Goal=Seat;
                Members[I].Drowsy=true;
                return;
            }
    Set(I,EAct::Rest,Random.FRandRange(18.f,40.f));
}

void FPrimalTroop::Choose(int I)
{
    auto& M=Members[I];
    const auto& Traits=CastList[I];
    if (InTrees(I)) { ChooseInTrees(I); return; }
    if (!M.Available() || !Grounded(I)) return;
    // After the player into the trees, the boldest and fondest first.
    if (PlayerUp>1.2+1.1*I-.8*M.Memory[0].Affinity() && SetOff(I,EErrand::Follow,0)) return;

    // A calm chimp ranges further from a stranger. A wary one keeps more
    // space and will ignore a summons, while a friend keeps the player close.
    const double Bond=M.Memory[0].Affinity();
    const double Radius=1050.-320.*Bond+180.*(1.-Traits.Social);
    if (FVector::Dist2D(At(I),Home)>Radius && M.State!=EAct::Return)
    {
        Set(I,EAct::Return,15.,0);
        return;
    }
    if (M.Age<M.Limit) return;
    if (Seconds>NextVisit && Bond>.34 && M.Cooldown<=0. && Members[0].Available()
        && Host.Still>7. && Grounded(0) && Gap(I,0)<620. && M.Company>.46)
    {
        // A friendly chimp can return a favour. The player can always move
        // away without being penalised for declining an unsolicited visit.
        NextVisit=Seconds+55.;
        Approach(I,0);
        Notice(FString::Printf(TEXT("%s comes over to groom you."),Traits.Name));
        return;
    }
    // They feed and rest up there on their own as well.
    if (Random.FRand()<(M.Hunger>.67?.30:.08) && SetOff(I,EErrand::Feed))
    {
        M.Stay=Seconds+Random.FRandRange(35.f,80.f);
        return;
    }
    if (M.State==EAct::Roam && M.Drowsy) { Set(I,EAct::Rest,Random.FRandRange(18.f,40.f)); return; }
    if (M.Hunger>.67)
    {
        Set(I,EAct::Forage,9.);
        M.Goal=Pick(Home,140.,640.,I);
        return;
    }
    if (M.Fatigue>.63)
    {
        LieDown(I);
        return;
    }
    // The same partner can be a favourite playmate to one chimp and a
    // potential rival to another. Compare the directed relationships.
    int Friend=INDEX_NONE, Rival=INDEX_NONE;
    double Best=-2., Worst=2.;
    for (int J=1;J<Count;++J)
    {
        auto& N=Members[J];
        if (I==J || !N.Available() || N.Cooldown>0 || !Grounded(J) || Gap(I,J)>760.) continue;
        const double Like=M.Memory[J].Affinity()+N.Memory[I].Trust*.35-.00055*Gap(I,J);
        if (Like>Best) { Friend=J; Best=Like; }
        if (M.Memory[J].Trust<Worst && Gap(I,J)<400.) { Rival=J; Worst=M.Memory[J].Trust; }
    }
    if (M.Cooldown<=0 && Rival>0 && Worst<.18 && Random.FRand()<Traits.Aggressive*.38)
    {
        Challenge(I,Rival);
        return;
    }
    if (M.Cooldown<=0 && Friend>0 && Best>-.25 && M.Company>.38)
    {
        if ((I==2 || Friend==2) && Random.FRand()<Traits.Curious*.82)
        {
            Set(I,EAct::RunAway,7.2,Friend);
            Set(Friend,EAct::Chase,7.2,I);
            M.Goal=Pick(Home,310.,710.,I);
        }
        else Approach(I,Friend);
        return;
    }
    if (Random.FRand()<.15+.26*Traits.Curious && PickTree(I)) return;
    if (Random.FRand()<.34)
    {
        Set(I,EAct::Rest,Random.FRandRange(7.f,20.f));
        return;
    }
    Set(I,EAct::Roam,10.);
    M.Goal=Pick(Home,200.,Radius*.83,I);
}

void FPrimalTroop::Step()
{
    constexpr double Dt=PrimalSocial::TickSeconds;
    Seconds+=Dt;
    const bool Decide=Seconds>=NextChoice;
    if (Decide) NextChoice=Seconds+.20;
    // Above the bushes counts, and so does a leap on the way.
    const bool Aloft=Host.Aloft() && At(0).Z-Forest.HeightAt(At(0))>300.;
    PlayerUp=Aloft?PlayerUp+Dt:0.;
    PlayerDown=Grounded(0)?PlayerDown+Dt:Aloft?0.:PlayerDown;
    if ((Grounded(0) || Aloft) && FVector::Dist2D(At(0),Home)>350.) Home=At(0);
    for (int I=0;I<Count;++I)
    {
        auto& M=Members[I];
        M.Age+=Dt;
        M.Cooldown=FMath::Max(0.,M.Cooldown-Dt);
        M.Voice=FMath::Max(0.,M.Voice-Dt);
        for (auto& Memory:M.Memory) Memory.Fear=FMath::Max(0.,Memory.Fear-Dt*.0035);
        if (!I) continue;
        const bool Quiet=M.State==EAct::Nest || M.State==EAct::Rest || M.State==EAct::Receive || M.State==EAct::Eat;
        M.Hunger=FMath::Min(1.,M.Hunger+Dt*.010);
        M.Company=FMath::Min(1.,M.Company+Dt*(.006+.021*CastList[I].Social));
        M.Fatigue=FMath::Clamp(M.Fatigue+Dt*(Quiet?-.035:.005+.0001*P(I).Speed.Size2D()),0.,1.);
    }
    for (int I=0;I<Count;++I) SocialStep(I);
    if (Members[0].State!=EAct::Meet && Members[0].State!=EAct::Groom && Members[0].State!=EAct::Receive && Members[0].State!=EAct::Rest
        && Members[0].Age>Members[0].Limit) Set(0,EAct::Rest,0.);
    for (int I=1;I<Count;++I)
    {
        auto& M=Members[I];
        if (M.State==EAct::Answer && M.Reply>0. && (M.Reply-=Dt)<=0.) M.Voice=1.2;
        // Up or down to the player who called.
        if (M.State==EAct::Answer && M.Reply<=0. && (PlayerUp>0. || Perched(I))) { M.NextWay=M.Stay=0; if (!SetOff(I,PlayerUp>0.?EErrand::Follow:EErrand::Down,0)) Set(I,EAct::Watch,3.,0); }
        if (M.Age>=M.Limit && !M.Available() && M.State!=EAct::Meet && M.State!=EAct::Groom &&
            M.State!=EAct::Receive && M.State!=EAct::Climb && M.State!=EAct::Travel && M.State!=EAct::Nest && M.State!=EAct::Chase && M.State!=EAct::RunAway)
        {
            // A full belly wants a rest.
            if (M.State==EAct::Eat && Grounded(I) && !LeftBehind(I) && Random.FRand()<.5) LieDown(I);
            else Set(I,EAct::Watch,1.8,M.Peer);
        }
        // A meal can wait when the player moves on.
        if (M.State==EAct::Eat && M.Age>6. && LeftBehind(I)) Set(I,EAct::Watch,0.,0);
        if (Decide) Choose(I);
        Gesture(I);
        Move(I);
    }
    Gesture(0);
    const double Nearest=FMath::Min3(Gap(0,1),Gap(0,2),Gap(0,3));
    const double Wanted=Settled(0)?1.-FMath::SmoothStep(380.,790.,Nearest):0.;
    GroupFocus+=(Wanted-GroupFocus)*(1.-FMath::Exp(-5.*Dt));
    // Figs can be gathered on the ground under trees. A cooldown limits stock.
    if (Fruit<FoodCapacity && Seconds>NextGather && Host.Speed.Size2D()<10. && Grounded(0) && Members[0].Available())
    {
        bool Below=false;
        for (int K:Host.Nearby)
            if ((Forest.Trees[K].Base-At(0)).Size2D()<Forest.Trees[K].Radius+220.) { Below=true; break; }
        Gather=Below?Gather+Dt:0.;
        if (Gather>=3.)
        {
            ++Fruit;
            Gather=0;
            NextGather=Seconds+18.;
            Notice(TEXT("You found a fallen fig."));
            if (!Dirty) SaveAfter=Seconds+1.;
            Dirty=true;
        }
    }
    else Gather=0;
}
