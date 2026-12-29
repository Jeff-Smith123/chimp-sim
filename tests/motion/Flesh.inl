// The muscles, drawn on the skin with its fur by a small software renderer.
// Displace() is the C++ twin of the shader in MuscleMaterials.inl.
struct FFlesh { FVector Push,Tilt; double Crown=0; };
static double Env(const char* K,double D){ return getenv(K)?atof(getenv(K)):D; }
static FFlesh Displace(const float* Map,const FVector& P,const FVector& N,double Scale)
{
    using namespace PrimalMuscle;
    FFlesh Out;
    const int First=P.Y>=0?0:PerSide;
    for (int I=0;I<=PerSide;++I)
    {
        const float* M=Map+(I<PerSide?First+I:2*PerSide)*4*Columns;
        const FVector D=P-FVector(M[0],M[1],M[2]), A(M[4],M[5],M[6]);
        const double Along=D|A, Half2=A|A, Fat=double(M[7])*M[7];
        const double Q=(D|D)*Fat+Along*Along*(1.-Fat/Half2);
        const double Side=(I<PerSide?std::abs(P.Y):1e6)-M[3];
        if (Q>=1. || Side<=0 || (D|D)>=Reach*Reach) continue;
        const double S=FMath::Clamp(Side/EdgeWidth,0.,1.), Mask=S*S*(3-2*S);
        const double E=1-Q, G=1-Q*Q, Firm=M[11];
        const double F=FMath::Lerp(E*E*(1-Groove*Q),G*G*(1-FirmGroove*Q*Q),Firm);
        const double Slope=FMath::Lerp(-E*(2*(1-Groove*Q)+Groove*E),-2*Q*G*(2*(1-FirmGroove*Q*Q)+FirmGroove*G),Firm);
        const FVector Grad=((D*Fat+A*(Along*(1.-Fat/Half2)))*(2*Slope*Mask))
            +FVector(0,P.Y>=0?1:-1,0)*(F*6*S*(1-S)/EdgeWidth);
        const FVector Push(M[8],M[9],M[10]); const FQuat R=FQuat(M[12],M[13],M[14],M[15]).GetNormalized();
        Out.Push+=Push*(F*Mask);
        Out.Crown+=Push.Size()/Scale*std::max(0.,F)*Mask;
        Out.Tilt-=R.RotateVector(Grad)*((Push|N)/Scale);
    }
    Out.Tilt/=1+.35*Out.Tilt.Size();
    if (Out.Tilt.Z<0) Out.Tilt.Z/=1-4*Out.Tilt.Z;
    return Out;
}

struct FCoat { std::vector<FVector> P,N; std::vector<int> J,T; std::vector<float> W,UV; };
struct FWhole { FCoat Skin,Hair; };
static FWhole& Whole(int Which)
{
    static std::map<int,FWhole> All; auto& O=All[Which]; if (O.Skin.P.size()) return O;
    const char* Names[]={"male","female","juvenile"};
    FReader R(Root+"/tests/characters/"+Names[Which]+".bin");
    for (int N=R.Int();N--;){ R.Label(); R.Int(); R.Read<float>(); }
    for (int Q=0,Parts=R.Int();Q<Parts;++Q)
    {
        R.Label(); auto P=R.Read<float>(),N=R.Read<float>(); auto J=R.Read<int>(); auto W=R.Read<float>(); auto T=R.Read<int>(); auto UV=R.Read<float>();
        auto& C=Q==3?O.Hair:O.Skin; const int Base=int(C.P.size()), Stride=int(UV.size()/(P.size()/3));
        for (size_t I=0;I<P.size();I+=3){ C.P.push_back(V(&P[I])*100); C.N.push_back(V(&N[I]).GetSafeNormal()); C.UV.push_back(Q==3?UV[I/3*Stride]:Q); C.UV.push_back(Q==3?UV[I/3*Stride+1]:Q==0?UV[I/3*Stride+4]:1); }
        C.J.insert(C.J.end(),J.begin(),J.end()); C.W.insert(C.W.end(),W.begin(),W.end()); for (int I:T) C.T.push_back(I+Base);
    }
    return O;
}

struct FStudio
{
    int W,H; std::vector<float> Z; std::vector<float> C; FVector Eye,F,R,U; double Focal=0; std::vector<uint8> Atlas;
    FStudio(int w,int h):W(w),H(h)
    {
        std::ifstream In(Root+"/build/motion/groom.raw",std::ios::binary); Atlas.assign((std::istreambuf_iterator<char>(In)),{}); check(Atlas.size()==1024*1024*3);
    }
    void Look(FVector At,FVector To,double Fov)
    {
        Eye=At; F=(To-At).GetSafeNormal(); R=(FVector::UpVector^F).GetSafeNormal(); U=F^R; Focal=W/2/std::tan(Fov*PI/360);
        Z.assign(W*H,1e9f); C.resize(W*H*3);
        for (int y=0;y<H;++y) for (int x=0;x<W;++x){ const float K=.30f-.10f*y/H; C[3*(y*W+x)]=K*.93f; C[3*(y*W+x)+1]=K; C[3*(y*W+x)+2]=K*.95f; }
    }
    // The sun of the game with SUN above 1, and the shadows of the coat on itself.
    std::vector<float> Cast; FVector Low,Sx,Sy,Sun; static constexpr int Span=1024; static constexpr double Cell=.35;
    void Light(const FVector& At)
    {
        static const bool Real=Env("SUN",.7)>1; Sun=Real?FVector(-.22,.82,.53).GetSafeNormal():FVector(-.15,.45,.88).GetSafeNormal();
        Cast.clear(); if (!Real) return;
        Cast.assign(Span*Span,-1e9f); Low=At; Sx=(FVector::UpVector^Sun).GetSafeNormal(); Sy=Sun^Sx;
    }
    void Block(const FVector* P)
    {
        double X[3],Y[3],D[3];
        for (int I=0;I<3;++I){ const FVector V=P[I]-Low; X[I]=Span/2.+(V|Sx)/Cell; Y[I]=Span/2.+(V|Sy)/Cell; D[I]=V|Sun; }
        const double A=(X[1]-X[0])*(Y[2]-Y[0])-(X[2]-X[0])*(Y[1]-Y[0]); if (std::abs(A)<1e-9) return;
        for (int y=std::max(0,int(std::min({Y[0],Y[1],Y[2]})));y<=std::min(Span-1.,std::max({Y[0],Y[1],Y[2]}));++y)
        for (int x=std::max(0,int(std::min({X[0],X[1],X[2]})));x<=std::min(Span-1.,std::max({X[0],X[1],X[2]}));++x)
        {
            const double px=x+.5,py=y+.5,b=((px-X[0])*(Y[2]-Y[0])-(X[2]-X[0])*(py-Y[0]))/A,c=((X[1]-X[0])*(py-Y[0])-(px-X[0])*(Y[1]-Y[0]))/A,a=1-b-c;
            if (a>=0&&b>=0&&c>=0) Cast[y*Span+x]=std::max(Cast[y*Span+x],float(a*D[0]+b*D[1]+c*D[2]));
        }
    }
    double Lit(const FVector& P) const
    {
        if (Cast.empty()) return 1;
        const FVector V=P-Low; const int X=int(Span/2.+(V|Sx)/Cell),Y=int(Span/2.+(V|Sy)/Cell); int N=0;
        for (int y=-2;y<=2;++y) for (int x=-2;x<=2;++x){ const int A=X+x,B=Y+y; N+=A<0||B<0||A>=Span||B>=Span||Cast[B*Span+A]<(V|Sun)+2.; }
        return N/25.;
    }
    // Kind: 0 skin, 1 fur, 2 ground
    void Tri(const FVector* P,const FVector* N,const float* UV,int Kind,const float* Dark=nullptr)
    {
        double X[3],Y[3],D[3];
        for (int I=0;I<3;++I){ const FVector V=P[I]-Eye; D[I]=V|F; if (D[I]<5) return; X[I]=W/2.+Focal*(V|R)/D[I]; Y[I]=H/2.-Focal*(V|U)/D[I]; }
        const double A=(X[1]-X[0])*(Y[2]-Y[0])-(X[2]-X[0])*(Y[1]-Y[0]); if (std::abs(A)<1e-9) return;
        for (int y=std::max(0,int(std::min({Y[0],Y[1],Y[2]})));y<=std::min(H-1.,std::max({Y[0],Y[1],Y[2]}));++y)
        for (int x=std::max(0,int(std::min({X[0],X[1],X[2]})));x<=std::min(W-1.,std::max({X[0],X[1],X[2]}));++x)
        {
            const double px=x+.5,py=y+.5;
            const double b=((px-X[0])*(Y[2]-Y[0])-(X[2]-X[0])*(py-Y[0]))/A, c=((X[1]-X[0])*(py-Y[0])-(px-X[0])*(Y[1]-Y[0]))/A, a=1-b-c;
            if (a<0||b<0||c<0) continue;
            const float z=float(1/(a/D[0]+b/D[1]+c/D[2])); float& Old=Z[y*W+x]; if (z>=Old) continue;
            double Tone=.10,G=0;
            if (Kind==1)
            {
                double u=a*UV[0]+b*UV[2]+c*UV[4],v=a*UV[1]+b*UV[3]+c*UV[5]; G=std::floor(u)/15; u-=std::floor(u);
                const uint8* T=&Atlas[3*(std::min(1023,int(v*1024))*1024+std::min(1023,int(u*1024)))];
                if (T[0]<105) continue;
                Tone=(.032+.16*G*G*G)*(.49+.85*T[1]/255.+.49*T[2]/255.)*1.5;
            }
            else if (Kind==0) Tone=UV[0]>0?.08:.022+.055*(a*UV[1]+b*UV[3]+c*UV[5]);
            Old=z;
            const FVector M=(N[0]*a+N[1]*b+N[2]*c).GetSafeNormal();
            const FVector At=(P[0]*(a/D[0])+P[1]*(b/D[1])+P[2]*(c/D[2]))*z;
            if (Kind==2){ Tone=((int(std::floor(At.X/25))+int(std::floor(At.Y/25)))&1)?.16:.13; }
            if (Dark) Tone*=a*Dark[0]+b*Dark[1]+c*Dark[2];
            // Mostly the light of the shade, as on the trail in the game.
            static const double Lamp=Env("SUN",.7);
            const double L=Lamp*Lit(At)*std::max(0.,(M|Sun)*.92+.08)+(Kind==2?.8:1.)*(.55+.45*M.Z);
            const double Gloss=Kind==2?0:.03*std::pow(std::max(0.,M|(Sun-F).GetSafeNormal()),12);
            float* K=&C[3*(y*W+x)]; for (int I=0;I<3;++I) K[I]=float(Tone*L*(I==0?1.06:I==1?.98:.92)+Gloss);
        }
    }
};

static void Dress(FStudio& S,APrimalPawn* P,const std::string& View,bool Flesh)
{
    const FVector Fwd=FRotator(0,P->Heading,0).Vector(),Right=FVector::UpVector^Fwd; const double K=P->BodyScale;
    const FVector Aim=P->Pos+FVector(0,0,(68+38*P->Upright)*K);
    S.Look(Aim+(View=="front"?Fwd*300+Right*40+FVector(0,0,25):View=="back"?Fwd*-280+Right*60+FVector(0,0,110):View=="chase"?Fwd*-300+Right*-90+FVector(0,0,90):
        View=="top"?Fwd*-60+FVector(0,0,290):View=="three"?Fwd*210+Right*230+FVector(0,0,45):View=="left"?Right*-310+FVector(0,0,30):Right*310+FVector(0,0,30))*K,Aim,40);
    S.Light(P->Pos+FVector(0,0,60*K));
    const int GX=int(P->Pos.X/50),GY=int(P->Pos.Y/50);
    auto At=[&](int X,int Y){ FVector V(X*50.,Y*50.,0); V.Z=P->Valley->HeightAt(V); return V; };
    const FVector Up[]={FVector(0,0,1),FVector(0,0,1),FVector(0,0,1)}; const float None[6]={};
    for (int X=GX-8;X<GX+8;++X) for (int Y=GY-8;Y<GY+8;++Y)
    { const FVector Q[]={At(X,Y),At(X+1,Y),At(X+1,Y+1),At(X,Y),At(X+1,Y+1),At(X,Y+1)}; S.Tri(Q,Up,None,2); S.Tri(Q+3,Up,None,2); }
    for (int I:P->Nearby)
    {
        const auto& T=P->Valley->Trees[I]; if (T.Radius>400) continue;
        { FVector D=P->Pos-S.Eye; D.Z=0; FVector G=T.Base-S.Eye; G.Z=0; const double A=(G|D)/D.Size(); if (A>-T.Radius && A<D.Size()+T.Radius && std::abs((G^D).Z)/D.Size()<T.Radius+60) continue; }
        for (int A=0;A<32;++A)
        {
            auto E=[&](int B,double H,FVector& M){ M=FRotator(0,B*11.25,0).Vector(); return T.Base+M*T.Radius+FVector(0,0,H); };
            FVector M[6]; const FVector Q[]={E(A,-50,M[0]),E(A+1,-50,M[1]),E(A+1,900,M[2]),E(A,-50,M[3]),E(A+1,900,M[4]),E(A,900,M[5])}; const float Bark[]={2,1,2,1,2,1}; S.Tri(Q,M,Bark,0); S.Tri(Q+3,M+3,Bark,0);
        }
    }
    auto& B=Whole(P->ChimpIndex);
    std::vector<FVector> Points[2],Normals[2]; std::vector<float> Tones[2];
    for (int Layer=0;Layer<2;++Layer)
    {
        const FCoat& C=Layer?B.Hair:B.Skin; auto &V=Points[Layer],&N=Normals[Layer]; auto& Dark=Tones[Layer]; V.resize(C.P.size()); N.resize(C.P.size()); Dark.assign(C.P.size(),1.f);
        for (size_t I=0;I<V.size();++I)
        {
            FVector Q,M; for (int J=0;J<4;++J) if (const float W=C.W[4*I+J];W>0){ const int A=C.J[4*I+J]; Q+=P->Pose[A].TransformPosition(C.P[I]-P->Bind[A])*W; M+=P->Pose[A].Q.RotateVector(C.N[I])*W; }
            V[I]=P->ActorPose.TransformPosition(Q); N[I]=P->ActorPose.Q.RotateVector(M).GetSafeNormal();
            if (Flesh){ const auto E=Displace(P->MuscleMap,C.P[I],N[I],K); static const double Ga=Env("GAIN",1),Ti=Env("TILT",1.5); V[I]+=E.Push*Ga; N[I]=(N[I]+E.Tilt*(Ga*Ti)).GetSafeNormal(); const FVector Sky=(FVector(0,0,1)+(S.Eye-V[I]).GetSafeNormal()*.6).GetSafeNormal(); Dark[I]=float(FMath::Clamp((1+.045*E.Crown*Ga)*std::exp2(1.15*Ga*(E.Tilt|Sky)),.82,1.38)); }
        }
        if (!S.Cast.empty() && !Layer) for (size_t I=0;I<C.T.size();I+=3){ const FVector Q[]={V[C.T[I]],V[C.T[I+1]],V[C.T[I+2]]}; S.Block(Q); }
    }
    for (int Layer=0;Layer<2;++Layer)
    {
        const FCoat& C=Layer?B.Hair:B.Skin; const auto &V=Points[Layer],&N=Normals[Layer]; const auto& Dark=Tones[Layer];
        for (size_t I=0;I<C.T.size();I+=3)
        {
            const int* T=&C.T[I]; const FVector Q[]={V[T[0]],V[T[1]],V[T[2]]},M[]={N[T[0]],N[T[1]],N[T[2]]};
            const float UV[]={C.UV[2*T[0]],C.UV[2*T[0]+1],C.UV[2*T[1]],C.UV[2*T[1]+1],C.UV[2*T[2]],C.UV[2*T[2]+1]};
            const float K3[]={Dark[T[0]],Dark[T[1]],Dark[T[2]]}; S.Tri(Q,M,UV,Layer,K3);
        }
    }
}

// Without the muscles on the left, with them on the right. Frames are written
// at twice the size that run.py keeps, which smooths the hair.
static int Flesh(APrimalPawn* P,const std::string& Scene,const std::string& View)
{
    const int W=960,H=880,Every=atoi(getenv("EVERY")?getenv("EVERY"):"2"),From=atoi(getenv("FROM")?getenv("FROM"):"0"),To=atoi(getenv("TO")?getenv("TO"):"100000");
    FStudio S(W,H); std::vector<uint8> Row(2*W*H*3);
    Play(P,Scene,[&](int F){
        if (F%Every || F<From || F>=To) return;
        for (int Side=0;Side<2;++Side)
        {
            Dress(S,P,View,Side);
            for (int y=0;y<H;++y) for (int x=0;x<W;++x) for (int I=0;I<3;++I)
            { const double K=S.C[3*(y*W+x)+I]*1.6; Row[3*(y*2*W+x+Side*W)+I]=uint8(255*FMath::Clamp(std::pow(K/(1+.55*K),1/2.2),0.,1.)); }
        }
        fwrite(Row.data(),1,Row.size(),stdout);
    });
    return 0;
}

// Numbers behind the picture: how far the flesh moves, that the soles, palms
// and face stay where the pose put them, and that nothing jumps.
static int FleshCheck(APrimalPawn* P)
{
    using namespace PrimalMuscle;
    const char* Names[]={"male","female","juvenile"};
    auto& Skin=Whole(P->ChimpIndex).Skin; const FName Still[]={"handL","handR","footL","footR","toesL","toesR","head"};
    std::vector<int> Pads;
    for (size_t I=0;I<Skin.P.size();++I)
    {
        int Best=0; for (int J=1;J<4;++J) if (Skin.W[4*I+J]>Skin.W[4*I+Best]) Best=J;
        int B=Skin.J[4*I+Best]; bool End=false; while (B>=0 && !End){ for (auto& N:Still) End|=P->Id.FindChecked(N)==B; B=P->Valley->Chimp->Ref.Parents[B]; }
        if (End && Skin.P[I].Z<25 || End && Skin.P[I].X>P->Bind[P->Id.FindChecked("head")].X+8) Pads.push_back(int(I));
    }
    int Bad=0;
    for (auto& [Scene,_]:Scenes())
    {
        double Peak=0,Pad=0,Sway=0,Jump=0; int JumpAt=0,JumpM=0,Frames=0; std::vector<double> Lo(Count,1e9),Hi(Count,0); bool Finite=true; FVector Last[Count];
        Play(P,Scene,[&](int F)
        {
            ++Frames;
            for (float V:P->MuscleMap) Finite&=std::isfinite(V);
            // The shader passes by everything beyond Reach.
            for (int M=0;M<Count;++M) { const float* T=&P->MuscleMap[M*16]; Finite&=T[7]*Reach>.999 && FVector(T[4],T[5],T[6]).Size()*Reach>.999; }
            for (int M=0;M<Count;++M)
            {
                const FVector Push=FVector(P->MuscleMap[M*16+8],P->MuscleMap[M*16+9],P->MuscleMap[M*16+10])/P->BodyScale;
                const FVector Local=P->Pose[P->Muscles[M].Bone].Q.UnrotateVector(P->ActorPose.Q.UnrotateVector(Push));
                Sway=std::max(Sway,P->Muscles[M].Sway.Size()); Lo[M]=std::min(Lo[M],Push.Size()); Hi[M]=std::max(Hi[M],Push.Size());
                if (F && (Local-Last[M]).Size()>Jump){ Jump=(Local-Last[M]).Size(); JumpAt=F; JumpM=M; } Last[M]=Local;
            }
            if (F%6) return;
            for (size_t I=0;I<Skin.P.size();I+=11) Peak=std::max(Peak,Displace(P->MuscleMap,Skin.P[I],FVector(0,0,1),P->BodyScale).Push.Size()/P->BodyScale);
            for (int I:Pads) Pad=std::max(Pad,Displace(P->MuscleMap,Skin.P[I],FVector(0,0,1),P->BodyScale).Push.Size()/P->BodyScale);
        });
        // The route through the limbs needs a level with the canopy, see LEVEL.
        if (!Frames && Scene=="canopy") { std::printf("SKIP %-9s %s, not on this level\n",Names[P->ChimpIndex],Scene.c_str()); continue; }
        const bool Pass=Finite && Pad<.05 && Peak>1.5 && Peak<11. && Jump<2.5; Bad+=!Pass;
        std::printf("%s %-9s %-8s skin moves %.1f cm, hands, feet and face %.3f, sway %.1f, quickest %.2f a frame @%d/%d\n",Pass?"PASS":"FAIL",Names[P->ChimpIndex],Scene.c_str(),Peak,Pad,Sway,Jump,JumpAt,JumpM);
        if (getenv("DETAIL")) { for (int M=0;M<Count;++M) std::printf(" %d:%.1f-%.1f",M,Lo[M],Hi[M]); std::printf("\n"); }
    }
    return Bad;
}
