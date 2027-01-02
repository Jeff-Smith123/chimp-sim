#include <map>
// Runs the game's own movement and animation code without Unreal, on the
// real terrain, trunks and rigs. See run.py for the commands.
#include "Unreal.h"
#include <zlib.h>
#define private public
#include "PrimalPawn.h"
#include "PrimalForest.h"
#include "PrimalCoat.h"
#undef private
#include "Extracted.inl"

APrimalPawn::APrimalPawn(){} void APrimalPawn::BeginPlay(){} void APrimalPawn::EndPlay(const EEndPlayReason::Type){} void APrimalPawn::Tick(float){}
void APrimalPawn::CalcCamera(float,FMinimalViewInfo&){} void APrimalPawn::SetupPlayerInputComponent(UInputComponent*){} void APrimalHUD::DrawHUD(){}
void APrimalPawn::ShowMuscles(){} void APrimalPawn::DressMuscles(){}
APrimalForest::APrimalForest(){} void APrimalPawn::ToggleMenu(){ Menu=!Menu; }
// Only the parts of the follow camera that feed back into the controls.
void APrimalPawn::Camera(double Dt)
{
    Time+=Dt;
    if (Fly) { View->At=Valley->Flight[(int(Time*30)*2)%Valley->Flight.Num()]; return; }
    View->At=FollowPoint(Dt);
}

static FVector V(const float* P){ return FVector(P[2],-P[0],P[1]); }
struct FReader
{
    std::vector<uint8> B; size_t C=0;
    explicit FReader(const std::string& Path)
    {
        std::ifstream F(Path,std::ios::binary); std::vector<char> D((std::istreambuf_iterator<char>(F)),{});
        check(D.size()>5); uint32 N; memcpy(&N,D.data(),4); B.resize(N); uLongf L=N;
        check(uncompress(B.data(),&L,(Bytef*)D.data()+4,D.size()-4)==Z_OK);
    }
    int Int(){ int N; memcpy(&N,&B[C],4); C+=4; return N; }
    template<class T> std::vector<T> Read(){ int N=Int(); std::vector<T> O(N/sizeof(T)); memcpy(O.data(),B.data()+C,N); C+=N; return O; }
    std::string Label(){ auto S=Read<char>(); return std::string(S.begin(),S.end()); }
};

// The committed level is older than the canopy. Give it two limbs whose ends
// pass each other.
void APrimalForest::ShowNest(int32) {}

static void GrowPair(APrimalForest* F)
{
    auto& Line=F->Boughs.AddDefaulted_GetRef().Line;
    for (int I=0;I<25;++I)
    {
        const double U=I/24.;
        Line.Add(FVector4(1000*U,30*std::sin(5*U),150*(1-std::exp(-4*U)),34*(1+.7*std::exp(-24*U))*(1-.6*U)));
    }
    // The first tall trunk with twenty clear metres on one side.
    for (int N=0;N<F->Trees.Num();++N) for (int D=0;D<16;++D)
    {
        const auto& T=F->Trees[N];
        const double Angle=D*PI/8;
        const FVector X(std::cos(Angle),std::sin(Angle),0), Y(-X.Y,X.X,0), Base=T.Base+FVector(0,0,900);
        bool Clear=T.Height>1800 && T.Radius>60 && Base.Size2D()<15000;
        for (int K=1;K<8;++K) Clear&=F->HeightAt(Base+X*(K*300))<Base.Z-400;
        for (auto& O:F->Trees)
        {
            const FVector Gap=O.Base-T.Base;
            if (&O!=&T && (Gap|X)>-300 && (Gap|X)<2300 && std::abs(Gap|Y)<O.Radius+170) Clear=false;
        }
        if (!Clear) continue;
        for (int I=0;I<2;++I)
        {
            const double S=I?-1:1;
            FPrimalLimb L; L.Tree=N; L.Bough=0;
            L.Instance=FTransform(FMatrix(X*S,Y*S,FVector(0,0,1),I?Base+X*1900+Y*60+FVector(0,0,20):Base));
            F->Limbs.Add(L);
        }
        return;
    }
    check(false);
}

static APrimalForest* LoadForest(const std::string& Path)
{
    auto* F=new APrimalForest; FReader R(Path);
    F->Seed=R.Int(); F->Spawn=V(R.Read<float>().data())*100;
    for (float H:R.Read<float>()) F->Heights.Add(H*100);
    for (float H:R.Read<float>()) F->Water.Add(H*100);
    auto T=R.Read<float>();
    for (size_t I=0;I<T.size();I+=6){ FPrimalTree P; P.Base=V(&T[I])*100; P.Radius=T[I+3]*100; P.Height=T[I+4]*100; F->Trees.Add(P); }
    auto Skip=[&](int N){ while (N--) { int S=R.Int(); R.C+=S; } };
    Skip(4*64);
    auto Pos=R.Read<float>(); Skip(5);
    F->WaterSurface.Init(-100000.f,257*257);
    for (size_t I=0;I<Pos.size();I+=3)
        F->WaterSurface[128+FMath::RoundToInt(Pos[I]/1.5f)+257*(128+FMath::RoundToInt(Pos[I+2]/1.5f))]=100.f*Pos[I+1];
    F->IndexTrees();
    const int Kinds=R.Int();
    for (int K=0;K<Kinds;++K)
    {
        const std::string Kind=R.Label();
        const bool Trunk=Kind=="trunk", Rock=Kind=="stone" || Kind.rfind("rock_",0)==0 || Kind.rfind("bayfig_",0)==0 || Kind=="ms_termite"; int Profile=-1;
        auto P=R.Read<float>(); Skip(2); auto Index=R.Read<uint32>(); Skip(1);
        TArray<FVector3f> Points; TArray<uint32> Corners; TArray<FTransform> Placed;
        if (Rock){ for (size_t I=0;I<P.size();I+=3) Points.Add(FVector3f(V(&P[I])*100)); for (uint32 I:Index) Corners.Add(I); }
        if (Trunk)
        {
            Profile=F->Boles.AddDefaulted(); auto& B=F->Boles[Profile];
            const int Count=int(P.size()/3); int Col=1; while (Col<Count && P[3*Col+1]==P[1]) ++Col;
            B.Columns=Col;
            for (int I=0;I+Col<=Count;I+=Col)
            {
                if (P[3*I+1]!=P[3*(I+Col-1)+1] || (I && P[3*I+1]<=P[3*(I-Col)+1])) break;
                for (int J=0;J<Col;++J) B.Rings.Add(FVector3f(V(&P[3*(I+J)])*100));
            }
        }
        for (int Cells=R.Int();Cells--;)
        {
            auto Rows=R.Read<float>(); if (!Trunk && !Rock) continue;
            for (size_t I=0;I<Rows.size();I+=16)
            {
                const float* M=&Rows[I]; auto Axis=[M](int A){ const float L[]={M[A],M[4+A],M[8+A]}; return V(L); };
                FTransform X(FMatrix(Axis(2),-Axis(0),Axis(1),Axis(3)*100)); if (Rock) { Placed.Add(X); continue; } TArray<int32> Near; F->Query(X.P,Near);
                for (int N:Near) if (F->Trees[N].Base.Equals(X.P,.02)){ F->Trees[N].Profile=Profile; F->Trees[N].Instance=X; }
            }
        }
        if (Rock) F->AddRocks(Points,Corners,Placed);
    }
    auto Fl=R.Read<float>(); for (size_t I=0;I<Fl.size();I+=3) F->Flight.Add(V(&Fl[I])*100);
    if (R.C<R.B.size())
    {
        // Same frames as Populate() in PrimalBakeCommandlet.cpp.
        for (int N=R.Int();N--;)
        {
            auto Q=R.Read<float>(); auto& Line=F->Boughs.AddDefaulted_GetRef().Line;
            for (size_t I=0;I<Q.size();I+=4) Line.Add(FVector4(Q[I+2]*100,-Q[I]*100,Q[I+1]*100,Q[I+3]*100));
        }
        auto Owner=R.Read<int32>(), Shape=R.Read<int32>(); auto M=R.Read<float>();
        for (size_t I=0;I<Owner.size();++I)
        {
            const float* Q=&M[12*I]; auto Axis=[Q](int A){ const float L[]={Q[A],Q[4+A],Q[8+A]}; return V(L); };
            FPrimalLimb L; L.Tree=Owner[I]; L.Bough=Shape[I]; L.Instance=FTransform(FMatrix(Axis(2),-Axis(0),Axis(1),Axis(3)*100)); F->Limbs.Add(L);
        }
        if (R.C<R.B.size())
        {
            for (int N=R.Int();N--;) { R.Label(); for (int K=R.Int();K--;) { auto& Sprig=F->Sprigs.AddDefaulted_GetRef(); Sprig.Long=R.Read<float>()[0]*100; Skip(3*2*5); } }
            for (int N=R.Int();N--;)
            {
                R.Label(); Skip(5*2*5); auto& Kind=F->NestKinds.AddDefaulted_GetRef();
                for (int I:R.Read<int32>()) Kind.Sprigs.Add(I);
                for (auto* Knots:{&Kind.Open,&Kind.Woven}) { auto Q=R.Read<float>(); for (size_t I=0;I<Q.size();I+=3) Knots->Add(V(&Q[I])*100); }
            }
            auto Kinds2=R.Read<int32>(), On=R.Read<int32>(); auto Rows=R.Read<float>();
            for (size_t I=0;I<On.size();++I)
            {
                const float* Q=&Rows[12*I]; auto Axis=[Q](int A){ const float L[]={Q[A],Q[4+A],Q[8+A]}; return V(L); };
                FPrimalNest S; S.Kind=Kinds2[I]; S.Limb=On[I]; S.Frame=FTransform(FMatrix(Axis(2),-Axis(0),Axis(1),Axis(3)*100)); F->Nests.Add(S);
            }
        }
    }
    else GrowPair(F);
    F->IndexTrees();
    check(R.C==R.B.size());
    return F;
}

// The skin that is drawn: every part except the loose guard hairs.
struct FSkin { std::vector<FVector> P; std::vector<int> J,T,Part; std::vector<float> W; };
static std::map<std::string,std::pair<USkeletalMesh*,FSkin>> Meshes;
static std::string Root;

USkeletalMesh* LoadChimp(const std::string& Name)
{
    auto& Slot=Meshes[Name]; if (Slot.first) return Slot.first;
    auto* M=Slot.first=new USkeletalMesh; auto& S=Slot.second; M->Name="SK_"+Name;
    FReader R(Root+"/tests/characters/"+Name+".bin");
    TArray<FVector> Bind;
    for (int N=R.Int();N--;)
    {
        M->Ref.Names.Add(R.Label()); const int P=R.Int()-1; M->Ref.Parents.Add(P);
        Bind.Add(V(R.Read<float>().data())*100);
        M->Ref.Rest.Add(FTransform(P<0?Bind.Last():Bind.Last()-Bind[P]));
    }
    std::map<int,std::vector<FVector>> Pads;
    for (int I=0;I<Bind.Num();++I) if (M->Ref.Names[I].ToString().EndsWith("Toe3")) Pads[I];
    const int Parts=R.Int();
    for (int Q=0;Q<Parts;++Q)
    {
        R.Label(); auto P=R.Read<float>(); R.Read<float>(); auto J=R.Read<int>(); auto W=R.Read<float>(); auto T=R.Read<int>(); R.Read<float>();
        const int Base=int(S.P.size()), N=int(P.size()/3);
        if (Q==0) for (int I=0;I<N;++I) for (int K=0;K<4;++K)
            if (W[4*I+K]>=.59f && Pads.count(J[4*I+K])) Pads[J[4*I+K]].push_back(V(&P[3*I])*100-Bind[J[4*I+K]]);
        if (Q==3) continue;
        for (int I=0;I<N;++I) S.P.push_back(V(&P[3*I])*100);
        S.J.insert(S.J.end(),J.begin(),J.end()); S.W.insert(S.W.end(),W.begin(),W.end());
        for (int I:T) S.T.push_back(I+Base);
        S.Part.insert(S.Part.end(),T.size()/3,Q);
    }
    // The same pad measurement as PrimalBakeCommandlet.cpp.
    for (auto& [I,Points]:Pads)
    {
        const FString Bone=M->Ref.Names[I].ToString(); const bool Thumb=Bone.Contains("Thumb"); const double Side=Bone.StartsWith("l_")?1:-1;
        const FVector N=Bone.Contains("_rear")?FVector(.10,0,-1).GetSafeNormal():FVector(Thumb?-.79:.83,-.49*Side,Thumb?-.22:.21).GetSafeNormal();
        double Peak=-DBL_MAX; for (auto& P:Points) Peak=std::max(Peak,N|P);
        FVector Sum; int Count=0; for (auto& P:Points) if ((N|P)>Peak-.23){ Sum+=P; ++Count; }
        M->Sockets.Add(new USkeletalMeshSocket{FName(Bone+"_pad"),FName(Bone),Sum/Count});
    }
    return M;
}

#include "Film.inl"
#include "Flesh.inl"
#include "Strands.inl"

int main(int Argc,char** Argv)
{
    Root=Argv[1]; const std::string What=Argv[2];
    if (What=="film" || What=="flesh") LogFile=stderr;
    const char* Level=getenv("LEVEL");
    auto* Forest=LoadForest(Level?Level:Root+"/tests/valley/scene.bin");
    auto Spawn=[&](int Which)
    {
        auto* P=new APrimalPawn; P->Body=new UPoseableMeshComponent; P->View=new UCameraComponent; P->Valley=Forest;
        P->Review=true; check(P->SelectChimp(Which)); P->ResetPlayer(); return P;
    };
    if (What=="film") return Film(Spawn(atoi(Argv[3])),Argv[4],Argv[5]);
    if (What=="flesh") return Flesh(Spawn(atoi(Argv[3])),Argv[4],Argv[5]);
    if (What=="muscles"){ int Bad=0; for (int I=0;I<3;++I) Bad+=FleshCheck(Spawn(I)); std::printf("%d failed\n",Bad); return Bad!=0; }
    if (What=="strands"){ int Bad=0; for (int I=0;I<3;++I) Bad+=StrandCheck(Spawn(I)); std::printf("%d failed\n",Bad); return Bad!=0; }
    if (What=="measure"){ for (int I=0;I<3;++I) Measure(Spawn(I)); return 0; }
    if (What=="landing"){ for (int I=0;I<3;++I) Landing(Spawn(I)); return 0; }
    if (What=="bark"){ for (int I=0;I<3;++I) Bark(Spawn(I)); return 0; }
    if (What=="trace") return Trace(Spawn(atoi(Argv[3])),Argv[4]);
    int Failures=0;
    if (What=="route")
    {
        // The filmed route through the canopy, twenty seconds of it.
        for (int I=0;I<3;++I)
        {
            auto* P=Spawn(I);
            check(P->StartLimbRoute());
            // How close the lens comes and how deep the body sits in the wood.
            int Close=0, Inside=0, Deep=0; double Turn=0, Jolt=0, Worst=0, LastBoom=P->Boom; FVector LastBack=(P->View->At-P->Focus).GetSafeNormal();
            for (int F=0;F<1200;++F)
            {
                const int Was=P->Trips;
                P->StepLimbRoute(); P->Camera(1./60);
                const FVector Back=(P->View->At-P->Focus).GetSafeNormal();
                Turn=std::max(Turn,std::acos(FMath::Clamp(Back|LastBack,-1.,1.))*180/PI); LastBack=Back;
                Jolt=std::max(Jolt,std::abs(P->Boom-LastBoom)); LastBoom=P->Boom;
                Close+=P->Boom<150*P->BodyScale;
                for (int N:P->Nearby) { FVector G=P->View->At-P->Valley->Trees[N].Base; Inside+=G.Size2D()<P->Valley->Trees[N].Radius && G.Z<P->Valley->Trees[N].Height; }
                double In=0; std::string Where;
                P->Valley->LimbsNear(P->Pos,150,P->Around);
                for (const char* Bone:{"hips","lumbar","thorax","neck","head"})
                {
                    if (!P->Id.Contains(Bone)) continue;
                    const FVector At=P->GetActorTransform().TransformPosition(P->Pose[P->Id.FindChecked(Bone)].GetLocation());
                    for (int L:P->Around)
                    {
                        const auto On=P->Valley->OnLimb(L,At);
                        const double In2=On.Radius+9*P->BodyScale-std::hypot(On.Aside,At.Z-On.Top+On.Radius);
                        if (In2>In) { In=In2; Where=Bone; }
                    }
                    for (int N:P->Nearby)
                    {
                        const auto& T=P->Valley->Trees[N]; const FVector G=At-T.Base;
                        const double In2=G.Z<T.Height?T.Radius+7*P->BodyScale-G.Size2D():0;
                        if (In2>In) { In=In2; Where=std::string(Bone)+" in trunk"; }
                    }
                }
                Deep+=In>4; Worst=std::max(Worst,In);
                if (getenv("DETAIL") && (In>4 || P->Boom<150*P->BodyScale) && F%4==0) std::printf("  %d: %s %.0f cm deep, boom %.0f, swerve %.0f, yaw %.0f, haul %.2f, mode %d, limb %d\n",F,Where.c_str(),In,P->Boom,P->Orbit,P->Yaw,P->HaulLeft,int(P->Mode),P->LimbUnderfoot);
                if (P->Trips!=Was || F%120==0) std::printf("PRIMAL route %d: frame %d mode %d tree %d limb %d, %.1f m up\n",I,F,int(P->Mode),P->Tree,P->LimbUnderfoot,(P->Pos.Z-P->Valley->HeightAt(P->Pos))*.01);
            }
            std::printf("PRIMAL route %d: lens close %d frames, in a trunk %d, turns %.1f degrees and moves %.0f cm a frame at most; body in wood %d frames, %.0f cm at most\n",I,Close,Inside,Turn,Jolt,Deep,Worst);
            std::printf("PRIMAL route %d ends in mode %d, %.1f m up, %d limbs\n",I,int(P->Mode),(P->Pos.Z-P->Valley->HeightAt(P->Pos))*.01,P->Trips);
        }
        return 0;
    }
    if (What=="hang")
    {
        // Swings below many limbs: how deep the body sits in the wood, which
        // part of it, and how the camera copes. CHIMP=0..2, or all of them.
        const int Only=getenv("CHIMP")?atoi(getenv("CHIMP")):-1;
        for (int I=0;I<3;++I)
        {
            if (Only>=0 && I!=Only) continue;
            auto* P=Spawn(I);
            const int Tries=60, Count=P->Valley->Limbs.Num();
            int Frames=0, Close=0, Behind=0, Waits=0, Free=0, Deep=0; double Turn=0, Jolt=0, Worst=0; std::map<std::string,int> Parts;
            for (int N=0;N<Tries;++N)
            {
                const int L0=int(double(N)*Count/Tries);
                if (!P->StartSwingRoute(L0)) continue;
                FVector LastBack=(P->View->At-P->Focus).GetSafeNormal(); double LastBoom=P->Boom;
                int First=-1, Bad=0; double Most=0; std::string Told;
                for (int F=0;F<900;++F)
                {
                    P->StepSwingRoute(F<300?F:F+400*(N%2)); P->Camera(1./60);
                    const FVector Back=(P->View->At-P->Focus).GetSafeNormal();
                    const double T=std::acos(FMath::Clamp(Back|LastBack,-1.,1.))*180/PI, J=std::abs(P->Boom-LastBoom);
                    LastBack=Back; LastBoom=P->Boom;
                    if (F<5) continue;
                    ++Frames; Turn=std::max(Turn,T); Jolt=std::max(Jolt,J);
                    Close+=P->Boom<150*P->BodyScale;
                    // Something solid between the lens and the chest.
                    const FVector Chest=P->GetActorTransform().TransformPosition(P->Pose[P->Id.FindChecked("thorax")].GetLocation());
                    const FVector To=Chest-P->View->At; const double Far=To.Size();
                    bool Hidden=false; double In=0; std::string Where;
                    P->Valley->LimbsNear(P->Pos,400,P->Around);
                    for (int K=1;K<16 && !Hidden;++K)
                    {
                        const FVector Q=P->View->At+To*(K/16.); if ((Chest-Q).Size()<45*P->BodyScale) break;
                        for (int L:P->Around) { const auto On=P->Valley->OnLimb(L,Q); if (On.Radius>10 && std::hypot(On.Aside,Q.Z-On.Middle.Z)<On.Radius) Hidden=true; }
                        for (int M:P->Nearby) { const auto& Tr=P->Valley->Trees[M]; const FVector G=Q-Tr.Base; if (G.Z<Tr.Height && G.Size2D()<Tr.Radius) Hidden=true; }
                    }
                    Behind+=Hidden;
                    if (P->Hanging())
                    {
                        Waits+=P->HangWait>.5; Free+=!P->Holds[0].Locked && !P->Holds[1].Locked;
                        for (const char* Bone:{"hips","lumbar","thorax","neck","head"})
                        {
                            if (!P->Id.Contains(Bone)) continue;
                            const FVector At=P->GetActorTransform().TransformPosition(P->Pose[P->Id.FindChecked(Bone)].GetLocation());
                            for (int L:P->Around)
                            {
                                const auto On=P->Valley->OnLimb(L,At);
                                const double D=On.Radius+7*P->BodyScale-std::hypot(On.Aside,At.Z-On.Middle.Z);
                                if (D>In && On.Travel>1 && On.Travel<On.Length-1) { In=D; Where=std::string(Bone)+(L==P->HangOn[0]||L==P->HangOn[1]?"":" in another limb")+(P->HangTurn>0?" turning":P->HangWait>.5?" waiting":""); }
                            }
                        }
                    }
                    if (In>3) { ++Deep; ++Bad; ++Parts[Where]; if (In>Most) { Most=In; Told=Where; First=F; } }
                    Worst=std::max(Worst,In);
                }
                if (getenv("DETAIL") && Bad>20) std::printf("  limb %d: %d frames, %.0f cm at %d, %s\n",L0,Bad,Most,First,Told.c_str());
            }
            std::printf("PRIMAL hang %d: %d frames, body in wood %d, %.0f cm at most, waiting %d, no hand on %d; lens close %d, chimp hidden %d, turns %.1f degrees and moves %.0f cm a frame at most\n",I,Frames,Deep,Worst,Waits,Free,Close,Behind,Turn,Jolt);
            for (const auto& [Name,N]:Parts) std::printf("  %s: %d\n",Name.c_str(),N);
        }
        return 0;
    }
    if (What=="swing")
    {
        // Frame by frame through a swing below the limbs, for one chimp.
        auto* P=Spawn(Argc>3?atoi(Argv[3]):0);
        check(P->StartSwingRoute(getenv("LIMB")?atoi(getenv("LIMB")):INDEX_NONE));
        FVector Last=P->Pos, Was; int Seen=0,SeenMode=0,SharpAt=0; double WorstMiss=0,Sharp=0;
        for (int F=0;F<1200;++F)
        {
            P->StepSwingRoute(F); P->Camera(1./60);
            const FVector Go=(P->Pos-Last)*60; Last=P->Pos;
            double Miss[2]={};
            for (int I=0;I<2;++I)
            {
                const auto& Hand=P->Pose[P->Id.FindChecked(I?"handR":"handL")];
                Miss[I]=(P->ActorPose.TransformPosition(Hand.TransformPosition(P->ContactPoint(I,false)))-P->Holds[I].Point).Size();
            }
            WorstMiss=std::max(WorstMiss,Miss[P->HangHand]*(P->Hanging() && P->HangShift==0)); if (const double J=(Go-Was).Size()*60;J>Sharp&&F>2){Sharp=J;SharpAt=F;} if (getenv("DETAIL")?F%6==0:P->HangHolds!=Seen||int(P->Mode)!=SeenMode||(Go-Was).Size()*60>6000) std::printf("%4d mode %d limb %d/%d at %4.0f/%4.0f hand %d%d%d reach %.2f rope %3.0f off %4.0f v %4.0f |acc| %5.0f miss %4.1f %4.1f shift %4.1f turn %.2f boom %3.0f under %d\n",F,int(P->Mode),P->HangOn[0],P->HangOn[1],P->HangAt[0],P->HangAt[1],P->HangHand,P->Holds[0].Locked,P->Holds[1].Locked,P->HangReach,P->HangRope,(P->HangBob-P->HangPivot).Size2D(),Go.Size(),(Go-Was).Size()*60,Miss[0],Miss[1],P->SupportShift.Size(),P->HangTurn,P->Boom,P->LimbUnderfoot);
            Was=Go; Seen=P->HangHolds; SeenMode=int(P->Mode);
        }
        std::printf("holds %d, worst grip miss %.1f cm, sharpest change %.0f cm/s2 at %d\n",P->HangHolds,WorstMiss,Sharp,SharpAt);
        return 0;
    }
    if (What=="swings")
    {
        for (int I=0;I<3;++I){ auto* P=Spawn(I); P->RunSwingChecks(); Failures+=P->Failures; }
        std::printf("PRIMAL SWING failures=%d\n",Failures);
        return Failures!=0;
    }
    if (What=="walk")
    {
        // One chimp out along one limb, as in RunLimbChecks().
        auto* P=Spawn(Argc>3?atoi(Argv[3]):0); const int I=atoi(getenv("LIMB")); const auto At=P->Valley->LimbAt(I,.4*P->Valley->LimbAt(I,1.e9).Travel);
        P->Pos=FVector(At.Middle.X,At.Middle.Y,At.Top+140.); P->Heading=P->Yaw=At.Along.Rotation().Yaw; P->Mode=EPrimalMotion::Fall;
        for (int F=0;F<600;++F)
        {
            if (P->LimbUnderfoot==I) P->Yaw=P->Valley->OnLimb(I,P->Pos).Along.Rotation().Yaw;
            P->Advance(1./60,F<90?FVector::ZeroVector:FVector::ForwardVector,getenv("RUN")!=nullptr,false); P->Camera(1./60);
            const auto On=P->Valley->OnLimb(std::max(0,P->LimbUnderfoot),P->Pos);
            if (F>80 && F%4==0) std::printf("%d limb %d mode %d at %.0f of %.0f aside %.0f of %.0f top %.0f lift %.0f speed %.0f goal %d/%d/%d step %.0f\n",F,P->LimbUnderfoot,int(P->Mode),On.Travel,On.Length,On.Aside,On.Radius,P->Pos.Z-On.Top,P->Lift,P->Speed.Size2D(),P->LeapGoal,P->LeapTree,P->CatchGoal,P->StepUp);
        }
        return 0;
    }
    if (What=="places")
    {
        // Walk to every nest place like the film does, and say where that does not get there.
        auto* P=Spawn(Argc>3?atoi(Argv[3]):0); int Good=0;
        for (int N=0;N<Forest->Nests.Num();++N)
        {
            const bool On=P->StartNestRoute(N); const FVector From=P->Pos; double Least=1e9; bool Seen=false;
            for (int F=0;F<240 && On;++F)
            {
                P->Advance(1./60,FVector(.6,0,0),false,false); P->Camera(1./60);
                Least=std::min(Least,FVector::Dist2D(P->Pos,Forest->Nests[N].Frame.GetLocation())); Seen|=P->NestNear()==N;
            }
            Good+=Seen; if (!Seen) std::printf("place %d kind %d limb %d: started %d, nearest %.0f, went %.0f, limb %d mode %d at %.0f %.0f %.0f\n",N,Forest->Nests[N].Kind,Forest->Nests[N].Limb,On,Least,(P->Pos-From).Size2D(),P->LimbUnderfoot,int(P->Mode),P->Pos.X,P->Pos.Y,P->Pos.Z);
        }
        std::printf("%d of %d places reached\n",Good,Forest->Nests.Num()); return 0;
    }
    if (What=="nest")
    {
        // One nest from start to end. NEST chooses the place.
        auto* P=Spawn(Argc>3?atoi(Argv[3]):0); const int N=getenv("NEST")?atoi(getenv("NEST")):0; const auto& Site=Forest->Nests[N];
        const auto Seat=Forest->OnLimb(Site.Limb,Site.Frame.GetLocation()), At=Forest->LimbAt(Site.Limb,Seat.Travel-120);
        P->Pos=FVector(At.Middle.X,At.Middle.Y,At.Top+20); P->Mode=EPrimalMotion::Fall; P->Heading=P->Yaw=At.Along.Rotation().Yaw;
        for (int F=0;F<1500;++F)
        {
            P->NestPress=F==60; P->Advance(1./60,FVector::ZeroVector,false,false); P->Camera(1./60);
            // How far each hand goes in a frame, seen from the body. HANDS=1 lists it.
            static FVector Was[2]; static double Went[2]={}; for (int I=0;I<2;++I) { const auto Now=P->Pose[P->Id.FindChecked(I?"handR":"handL")].GetLocation(); Went[I]=(Now-Was[I]).Size(); Was[I]=Now; if (getenv("HANDS") && F>60) std::printf("hand %.1f frame %d %s step %d of %.2f lead %d take %.2f to %.0f %.0f %.0f aid %.2f knee %.0f %.0f %.0f foot %.0f %.0f %.0f\n",Went[I],F,I?"R":"L",P->NestStep,Forest->NestDone[N],P->NestLead,P->NestReach[I],Now.X,Now.Y,Now.Z,P->NestAid,P->Pose[P->Id.FindChecked(I?"shankR":"shankL")].GetLocation().X,P->Pose[P->Id.FindChecked(I?"shankR":"shankL")].GetLocation().Y,P->Pose[P->Id.FindChecked(I?"shankR":"shankL")].GetLocation().Z,P->Pose[P->Id.FindChecked(I?"footR":"footL")].GetLocation().X,P->Pose[P->Id.FindChecked(I?"footR":"footL")].GetLocation().Y,P->Pose[P->Id.FindChecked(I?"footR":"footL")].GetLocation().Z); }
            if (F%10 || getenv("HANDS")) continue;
            double Off[2]={}; for (int I=0;I<2;++I) { const auto Hand=P->Pose[P->Id.FindChecked(I?"handR":"handL")]; Off[I]=(P->GetActorTransform().TransformPosition(Hand.TransformPosition(P->ContactPoint(I,true)*.72))-P->NestHeld[I]).Size(); }
            const auto Sh=P->Pose[P->Id.FindChecked("upperL")].GetLocation(); const auto Bn=[&](const char* A,const char* B){ return (P->Bind[P->Id.FindChecked(A)]-P->Bind[P->Id.FindChecked(B)]).Size(); };
            const auto Tg=P->ActorPose.InverseTransformPosition(P->NestHeld[P->NestLead]); const auto Lead=P->Pose[P->Id.FindChecked(P->NestLead?"upperR":"upperL")].GetLocation(); std::printf("target %.0f %.0f %.0f far %.0f lead %.0f %.0f %.0f slip %.2f over %.0f ",Tg.X,Tg.Y,Tg.Z,(Tg-Lead).Size(),Lead.X,Lead.Y,Lead.Z,P->NestSlip,P->Overreach[P->NestLead]);
            std::printf("shoulder %.0f %.0f %.0f arm %.0f palm %.0f effort %.2f scale %.2f ",Sh.X,Sh.Y,Sh.Z,Bn("upperL","foreL")+Bn("foreL","handL"),P->ContactPoint(0,true).Size(),P->NestEffort,P->BodyScale);
            std::printf("%d nest %d done %.2f sit %.2f step %d take %.2f lead %d aside %.0f reach %.2f off %.0f %.0f z %.0f energy %.2f mode %d gap %.0f\n",F,P->NestAt,Forest->NestDone[N],P->Sit,P->NestStep,P->NestTake[0],P->NestLead,FMath::FindDeltaAngleDegrees(P->Heading,P->NestYaw),P->NestReach[0],Off[0],Off[1],P->Pos.Z-Site.Frame.GetLocation().Z,P->Energy,int(P->Mode),FVector::Dist2D(P->Pos,Site.Frame.GetLocation()));
        }
        return 0;
    }
    if (What=="roams")
    {
        // One chimp's runs through the canopy, event by event.
        auto* P=Spawn(Argc>3?atoi(Argv[3]):0); const int Count=P->Valley->Limbs.Num(), One=getenv("LIMB")?atoi(getenv("LIMB")):-1;
        for (int N=0;N<60;++N)
        {
            if (One>=0 && N!=One) continue;
            int I=int(int64(N)*Count/60); while (!P->Valley->Rooted(I,P->Valley->Limbs[I].Tree)) I=(I+1789)%Count; const auto At=P->Valley->LimbAt(I,.45*P->Valley->LimbAt(I,1.e9).Travel);
            P->ResetPlayer(); P->Pos=FVector(At.Middle.X,At.Middle.Y,At.Top+30.); P->Mode=EPrimalMotion::Fall; const double Way=137.5*N; P->Heading=P->Yaw=Way;
            for (int F=0;F<40;++F) { P->Advance(1./60,FVector::ZeroVector,false,false); P->Camera(1./60); }
            if (P->LimbUnderfoot==INDEX_NONE || P->Airborne()) continue;
            P->RoamStill=P->RoamTries=0; std::string Log; int Last=1; const FVector From=P->Pos; const FVector W=FRotator(0,Way,0).Vector();
            char T[200]; int F=0,On=1; int WasMode=0; static int Use[12]={}; static double Got[12]={}; static int Lens[4]={}; static double Jolt=0;
            for (;F<1200;++F)
            {
                const FVector Q=P->Pos; const double V=P->Speed.Size2D(); const int L=P->LimbUnderfoot;
                static double Boom=0; const double Before=Boom;
                On=P->RoamStep(Way,F);
                // Running on the spot: on which limb, and against which trunk.
                if (getenv("STUCK") && F%120==119 && On==1 && !P->Climbing() && P->Speed.Size2D()>100. && (P->Pos-Q).Size2D()<.2)
                    for (const auto& Trunk:P->Valley->Trees)
                        if (const FVector G=(P->Pos-Trunk.Base)*FVector(1,1,0);G.Size()<Trunk.Radius+92)
                            std::printf("  %d: stuck at %.1f s on limb %d, tree %d of its own %d, gap %.0f to the bark, pushes %.2f into it, speed %.2f, cooldown %.2f, recovery %.2f, pass %.2f, %.0f above its foot of %.0f\n",N,F/60.,P->LimbUnderfoot,int(&Trunk-&P->Valley->Trees[0]),P->LimbUnderfoot>=0?P->Valley->Limbs[P->LimbUnderfoot].Tree:-1,G.Size()-Trunk.Radius,-(FRotator(0,P->Yaw,0).Vector()|G)/G.Size(),-(P->Speed|G)/G.Size()/P->Speed.Size2D(),P->Cooldown,P->Recovery,P->HaulLeft,P->Pos.Z-Trunk.Base.Z,Trunk.Height);
                // The lens inside a trunk, close to the fur or behind a trunk.
                Boom=P->Boom; ++Lens[0]; Lens[2]+=Boom<150*P->BodyScale; if (F>1) Jolt=std::max(Jolt,std::abs(Boom-Before));
                bool Within=false, Behind=false;
                for (const auto& Trunk:P->Valley->Trees)
                {
                    const FVector G=P->View->At-Trunk.Base, U=P->Pos-P->View->At; if (P->Pos.Z>Trunk.Base.Z+Trunk.Height || G.Size2D()>1500) continue;
                    Within|=G.Size2D()<Trunk.Radius+4;
                    const double S=FMath::Clamp(-(G.X*U.X+G.Y*U.Y)/U.SizeSquared2D(),0.,1.); Behind|=FVector(G.X+S*U.X,G.Y+S*U.Y,0).Size()<Trunk.Radius;
                }
                // Thick wood cut open by the near plane, and wood right across the chest.
                bool Cut=false, Hidden=false; const double Near=P->NearCut;
                const FVector Eye=P->View->At, Ahead=(P->Focus-Eye).GetSafeNormal(), Aside=(FVector::UpVector^Ahead).GetSafeNormal(), Up=Ahead^Aside, Chest=P->Pos+FVector(0,0,70*P->BodyScale)-Eye;
                for (int32 K:P->Overhead) for (int J=0;J+1<P->Valley->Lines[K].Num();++J)
                {
                    const auto& A=P->Valley->Lines[K][J]; const auto& B=P->Valley->Lines[K][J+1]; const FVector C0(A.X,A.Y,A.Z), U=FVector(B.X,B.Y,B.Z)-C0; const int Steps=1+int(U.Size()/6.);
                    for (int M=0;M<=Steps;++M)
                    {
                        const double S=double(M)/Steps, R=FMath::Lerp(double(A.W),double(B.W),S); if (R<10) continue;
                        const FVector C=C0+U*S-Eye; const double D=(C|Ahead)-Near, Far=(C|Chest)/Chest.SizeSquared();
                        Cut|=FVector(FMath::Max(0.,FMath::Abs(C|Aside)-.78*Near),FMath::Max(0.,FMath::Abs(C|Up)-.44*Near),0).SizeSquared()<R*R-D*D;
                        Hidden|=Far>0 && Far*Chest.Size()<Chest.Size()-60*P->BodyScale-R && (C-Chest*Far).Size()<.8*R;
                    }
                }
                static int Cuts=0, Dark=0, Rush=0; Cuts+=Cut; Dark+=Hidden; Rush+=F>1 && Before-Boom>12;
                if (Cut && getenv("DETAIL")) std::printf("  %d: frame %d cuts wood open, boom %.0f, near %.0f\n",N,F,Boom,Near);
                if (N==59 && F==1199) std::printf("lens: wood cut open %d frames, chest behind a limb %d, closes up fast %d\n",Cuts,Dark,Rush);
                Lens[1]+=Within; Lens[3]+=Behind; if (Within && getenv("DETAIL")) std::printf("  %d: frame %d in a trunk, boom %.0f, swerve %.0f, pass %.2f\n",N,F,Boom,P->Orbit,P->HaulLeft);
                { const int M=P->HaulLeft>0?9:P->MountLeft>0?10:P->Mode==EPrimalMotion::Climb&&(P->OnwardLimb>=0||P->OnwardLeap)?11:int(P->Mode); ++Use[M]; Got[M]+=((P->Pos-Q)|W)*.01; }
                if (On==0 && Last!=0) { std::snprintf(T,200," [%.1fs %s from %s v%.0f",F/60.,P->Leaping?P->CatchGoal>=0?"hands":P->LeapTree>=0?"trunk":P->LeapGoal==L?"hop":"limb":"FREE",WasMode==5?"climb":WasMode==8?"hang":"limb",V); Log+=T; }
                else if (On==1 && int(P->Mode)!=WasMode && (Last==0 || int(P->Mode)==5)) { std::snprintf(T,200,"%s>%s %.0fm]",Last==0?" ":" [",P->Mode==EPrimalMotion::Climb?"climb":P->Mode==EPrimalMotion::Swing?"hang":"limb",((P->Pos-From)|W)*.01); Log+=T; }
                if (int(P->Mode)!=3 && int(P->Mode)!=4) WasMode=int(P->Mode);
                Last=On; if (On<0) break;
            }
            if (N==59) std::printf("lens: in a trunk %d frames, close %d, behind a trunk %d, moves %.0f cm a frame at most, of %d frames\n",Lens[1],Lens[2],Lens[3],Jolt,Lens[0]);
            if (N==59) { const char* Name[]={"idle","walk","run","jump","fall","climb","rock","swim","swing","haul","mount","round"}; for (int M=0;M<12;++M) if (Use[M]) std::printf("%s %.0f%% of the time, %.1f m each\n",Name[M],Use[M]/720.,Got[M]/60); }
            std::printf("%d: %s after %.1f s, %.1f m%s\n",N,On<0?"DOWN":"up",F/60.,((P->Pos-From)|W)*.01,Log.c_str());
        }
        return 0;
    }
    if (What=="roam") { for (int I=0;I<3;++I) { auto* P=Spawn(I); P->RunRoamChecks(); P->RunRoamChecks(false); } return 0; }
    if (What=="nests") { for (int I=0;I<3;++I) { auto* P=Spawn(I); P->RunNestChecks(); Failures+=P->Failures; } return Failures!=0; }
    if (What=="limbs")
    {
        for (int I=0;I<3;++I){ auto* P=Spawn(I); P->RunLimbChecks(); Failures+=P->Failures; }
        std::printf("PRIMAL LIMB failures=%d\n",Failures);
        return Failures!=0;
    }
    // CHIMP=0..2 checks one of them, so that three runs can go side by side.
    const int Only=getenv("CHIMP")?atoi(getenv("CHIMP")):-1;
    for (int I=0;I<3;++I) if (Only<0 || I==Only) { auto* P=Spawn(I); P->RunChecks(); P->ResetPlayer(); P->RunLimbChecks(); P->ResetPlayer(); P->RunSwingChecks(); P->ResetPlayer(); P->RunRoamChecks(); P->RunRoamChecks(false); P->RunNestChecks(); Failures+=P->Failures; }
    std::printf("PRIMAL REVIEW failures=%d\n",Failures);
    return Failures!=0;
}
