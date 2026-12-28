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
void APrimalPawn::SetupPlayerInputComponent(UInputComponent*){} void APrimalHUD::DrawHUD(){}
void APrimalPawn::ShowMuscles(){} void APrimalPawn::DressMuscles(){}
APrimalForest::APrimalForest(){} void APrimalPawn::ToggleMenu(){ Menu=!Menu; }
// Only the parts of the follow camera that feed back into the controls.
void APrimalPawn::Camera(double Dt)
{
    Time+=Dt; Delay-=Dt;
    if (Fly) { View->At=Valley->Flight[(int(Time*30)*2)%Valley->Flight.Num()]; return; }
    if (Delay<0 && Tree>=0) Yaw+=FMath::FindDeltaAngleDegrees(Yaw,Heading)*(1-FMath::Exp(-5*Dt));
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
        const bool Trunk=Kind=="trunk", Rock=Kind=="stone" || Kind.rfind("rock_",0)==0; int Profile=-1;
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

int main(int Argc,char** Argv)
{
    Root=Argv[1]; const std::string What=Argv[2];
    if (What=="film" || What=="flesh") LogFile=stderr;
    auto* Forest=LoadForest(Root+"/tests/valley/scene.bin");
    auto Spawn=[&](int Which)
    {
        auto* P=new APrimalPawn; P->Body=new UPoseableMeshComponent; P->View=new UCameraComponent; P->Valley=Forest;
        P->Review=true; check(P->SelectChimp(Which)); P->ResetPlayer(); return P;
    };
    if (What=="film") return Film(Spawn(atoi(Argv[3])),Argv[4],Argv[5]);
    if (What=="flesh") return Flesh(Spawn(atoi(Argv[3])),Argv[4],Argv[5]);
    if (What=="muscles"){ int Bad=0; for (int I=0;I<3;++I) Bad+=FleshCheck(Spawn(I)); std::printf("%d failed\n",Bad); return Bad!=0; }
    if (What=="measure"){ for (int I=0;I<3;++I) Measure(Spawn(I)); return 0; }
    if (What=="trace") return Trace(Spawn(atoi(Argv[3])),Argv[4]);
    int Failures=0;
    for (int I=0;I<3;++I){ auto* P=Spawn(I); P->RunChecks(); Failures+=P->Failures; }
    std::printf("PRIMAL REVIEW failures=%d\n",Failures);
    return Failures!=0;
}
