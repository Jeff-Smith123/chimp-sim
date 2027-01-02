// Single hairs can't follow the muscles in the shader. They grow on a skin whose
// muscles are morph targets, see Follicles() in the bake and PrimalHair.cpp.
// How far is that skin from the one the shader makes?
#include "PrimalMuscleShapes.h"
static int StrandCheck(APrimalPawn* P)
{
    using namespace PrimalMuscle;
    const char* Names[]={"male","female","juvenile"};
    FReader R(Root+"/tests/characters/"+Names[P->ChimpIndex]+"_light.bin");
    for (int N=R.Int();N--;){ R.Label(); R.Int(); R.Read<float>(); }
    R.Int(); R.Label(); const auto At=R.Read<float>(); R.Read<float>(); const auto J=R.Read<int>(); const auto W=R.Read<float>();
    std::vector<FVector> Skin; for (size_t I=0;I<At.size();I+=3) Skin.push_back(V(&At[I])*100);
    struct FSet { int M,Bone; std::vector<std::pair<int,float>> Moves; };
    std::vector<FSet> Sets;
    for (int M=0;M<Count;++M)
    {
        const auto S=Seat(M,P->Bind,[P](const FString& Name){ const int* Found=P->Id.Find(FName(*Name)); return Found?*Found:int(INDEX_NONE); });
        std::map<int,FSet> Bones;
        for (int I=0;I<int(Skin.size());++I)
            if (const double F=Share(M,S,Skin[I]);F!=0)
                for (int K=4*I;K<4*I+4;++K) if (W[K]>0) Bones[J[K]].Moves.push_back({I,float(F*W[K])});
        for (auto& [Bone,Set]:Bones)
        {
            double Most=0; for (auto& X:Set.Moves) Most=std::max(Most,double(std::abs(X.second)));
            if (Most*MuscleShapes[S.Kind].Peak>=.25) Sets.push_back({M,Bone,Set.Moves});
        }
    }
    int Bad=0;
    for (auto& [Scene,_]:Scenes())
    {
        std::vector<double> Gap; double Peak=0;
        Play(P,Scene,[&](int F)
        {
            if (F%10) return;
            std::vector<FVector> Move(Skin.size()); const FQuat& World=P->ActorPose.Q;
            for (auto& S:Sets)
            {
                const float* X=&P->MuscleMap[S.M*16+8];
                const FVector Local=P->Pose[S.Bone].Q.UnrotateVector(World.UnrotateVector(FVector(X[0],X[1],X[2])))/P->BodyScale;
                for (auto& D:S.Moves) Move[D.first]+=Local*D.second;
            }
            for (int I=0;I<int(Skin.size());I+=3)
            {
                FVector Got; for (int K=4*I;K<4*I+4;++K) if (W[K]>0) Got+=P->Pose[J[K]].Q.RotateVector(Move[I])*W[K];
                const FVector Want=World.UnrotateVector(Displace(P->MuscleMap,Skin[I],FVector(0,0,1),P->BodyScale).Push)/P->BodyScale;
                Peak=std::max(Peak,Want.Size()); Gap.push_back((Got-Want).Size());
            }
        });
        if (Gap.empty() || Peak==0) { std::printf("SKIP %-9s %s, not on this level\n",Names[P->ChimpIndex],Scene.c_str()); continue; }
        std::sort(Gap.begin(),Gap.end());
        const double Usual=Gap[size_t(.95*(Gap.size()-1))], Rare=Gap[size_t(.99*(Gap.size()-1))];
        const bool Pass=Usual<.2 && Rare<.5; Bad+=!Pass;
        std::printf("%s %-9s %-8s skin moves %.1f cm, hairs are off by less than %.2f at 95%% and %.2f at 99%% of it, worst %.1f\n",Pass?"PASS":"FAIL",Names[P->ChimpIndex],Scene.c_str(),Peak,Usual,Rare,Gap.back());
    }
    return Bad;
}
