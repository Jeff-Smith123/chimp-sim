// A plain software renderer: the skinned body over a chequered terrain (25 cm
// squares, so a sliding foot is obvious). Raw RGB frames go to stdout.
struct FScreen
{
    int W=640,H=400; std::vector<float> Z; std::vector<uint8> C;
    FVector Eye,F,R,U; double Focal=0;
    void Look(FVector At,FVector To,double Fov)
    {
        Eye=At; F=(To-At).GetSafeNormal(); R=(FVector::UpVector^F).GetSafeNormal(); U=F^R; Focal=W/2/std::tan(Fov*PI/360);
        Z.assign(W*H,1e9f); C.assign(W*H*3,200);
    }
    void Tri(const FVector* P,const FVector& Col,bool Ground)
    {
        double X[3],Y[3],D[3];
        for (int I=0;I<3;++I){ const FVector V=P[I]-Eye; D[I]=V|F; if (D[I]<5) return; X[I]=W/2.+Focal*(V|R)/D[I]; Y[I]=H/2.-Focal*(V|U)/D[I]; }
        const double A=(X[1]-X[0])*(Y[2]-Y[0])-(X[2]-X[0])*(Y[1]-Y[0]); if (std::abs(A)<1e-9) return;
        const FVector N=((P[1]-P[0])^(P[2]-P[0])).GetSafeNormal(); const FVector Sun=FVector(-.35,.5,.8).GetSafeNormal();
        const double L=Ground?.95:.35+.65*std::abs(N|Sun);
        for (int y=std::max(0,int(std::min({Y[0],Y[1],Y[2]})));y<=std::min(H-1.,std::max({Y[0],Y[1],Y[2]}));++y)
        for (int x=std::max(0,int(std::min({X[0],X[1],X[2]})));x<=std::min(W-1.,std::max({X[0],X[1],X[2]}));++x)
        {
            const double px=x+.5,py=y+.5;
            const double b=((px-X[0])*(Y[2]-Y[0])-(X[2]-X[0])*(py-Y[0]))/A, c=((X[1]-X[0])*(py-Y[0])-(px-X[0])*(Y[1]-Y[0]))/A, a=1-b-c;
            if (a<0||b<0||c<0) continue;
            const double q=a/D[0]+b/D[1]+c/D[2]; const float z=float(1/q); float& Old=Z[y*W+x]; if (z>=Old) continue; Old=z;
            FVector K=Col;
            if (Ground){ const FVector G=(P[0]*(a/D[0])+P[1]*(b/D[1])+P[2]*(c/D[2]))*(1/q); if ((int(std::floor(G.X/25))+int(std::floor(G.Y/25)))&1) K=K*.78; }
            for (int I=0;I<3;++I) C[3*(y*W+x)+I]=uint8(FMath::Clamp((I==0?K.X:I==1?K.Y:K.Z)*L,0.,255.));
        }
    }
};

static bool OneTree=false;
static void Draw(FScreen& S,APrimalPawn* P,const std::string& View)
{
    const FVector Fwd=FRotator(0,P->Heading,0).Vector(),Right=FVector::UpVector^Fwd;
    const double K=P->BodyScale; const FVector Aim=P->Pos+FVector(0,0,(52+38*P->Upright+(P->Hanging()?52:P->Climbing()?28:0))*K);
    // A fixed compass direction shows turns. The others follow the animal.
    S.Look(Aim+(View=="front"?Fwd*330+FVector(0,0,35):View=="back"?Fwd*-330+FVector(0,0,60):
        View=="under"?Right*330+Fwd*70+FVector(0,0,10):View=="play"?Fwd*-390+FVector(0,0,182):View=="fixed"?FVector(-60,340,70):View=="out"?FVector(P->Outward.X,P->Outward.Y,0).RotateAngleAxis(55,FVector::UpVector)*420+FVector(0,0,130):View=="feet"?Right*190+FVector(0,0,-20):Right*340+FVector(0,0,15))*K,
        View=="feet"?Aim-FVector(0,0,30*K):Aim,P->Climbing()?56:46);
    // Close to the hands, from outside the animal's left.
    if (View=="hands")
    {
        const FVector Mid=P->ActorPose.TransformPosition((P->Pose[P->Id.FindChecked("handL")].GetLocation()+P->Pose[P->Id.FindChecked("handR")].GetLocation())*.5);
        S.Look(Mid+(Right*150-Fwd*20+FVector(0,0,50))*K,Mid,46);
    }
    // What the player sees, with everything that gets in the way.
    if (View=="lens") S.Look(P->View->At,P->Focus,64);
    const int GX=int(P->Pos.X/50),GY=int(P->Pos.Y/50);
    auto At=[&](int X,int Y){ FVector V(X*50.,Y*50.,0); V.Z=P->Valley->HeightAt(V); return V; };
    for (int X=GX-16;X<GX+16;++X) for (int Y=GY-16;Y<GY+16;++Y)
    { const FVector Q[]={At(X,Y),At(X+1,Y),At(X+1,Y+1),At(X,Y),At(X+1,Y+1),At(X,Y+1)}; S.Tri(Q,FVector(168,160,140),true); S.Tri(Q+3,FVector(168,160,140),true); }
    for (int I:P->Nearby)
    {
        const auto& T=P->Valley->Trees[I]; if (T.Radius>400 || (OneTree && I!=P->Tree)) continue;
        // Leave out trunks between the camera and the animal.
        if (View!="lens" && !OneTree) { FVector D=P->Pos-S.Eye; D.Z=0; FVector G=T.Base-S.Eye; G.Z=0; const double A=(G|D)/D.Size(); if (A>-T.Radius && A<D.Size()+T.Radius && std::abs((G^D).Z)/D.Size()<T.Radius+130) continue; }
        const double Tall=FMath::Max(900.,P->Pos.Z-T.Base.Z+400.);
        for (int A=0;A<16;++A)
        {
            auto E=[&](int B,double H){ return T.Base+FRotator(0,B*22.5,0).Vector()*T.Radius+FVector(0,0,H); };
            const FVector Q[]={E(A,-50),E(A+1,-50),E(A+1,Tall),E(A,-50),E(A+1,Tall),E(A,Tall)}; S.Tri(Q,FVector(120,105,90),false); S.Tri(Q+3,FVector(120,105,90),false);
        }
    }
    TArray<int32> Close; if (P->Valley->Limbs.Num()) P->Valley->LimbsNear(P->Pos,600,Close);
    for (int32 I:Close)
    {
        const auto& L=P->Valley->Limbs[I]; const auto& Line=P->Valley->Boughs[L.Bough].Line;
        for (int N=0;N+1<Line.Num();++N) for (int A=0;A<12;++A)
        {
            auto E=[&](int M,int B){ const auto& Q=Line[M]; const auto& R=Line[M+1<Line.Num()?M+1:M]; const auto& O=Line[M?M-1:0];
                const FVector D=FVector(R.X-O.X,R.Y-O.Y,R.Z-O.Z).GetSafeNormal(), U=(FVector::UpVector^D).GetSafeNormal();
                return L.Instance.TransformPosition(FVector(Q.X,Q.Y,Q.Z)+(U*std::cos(B*PI/6)+(D^U)*std::sin(B*PI/6))*Q.W); };
            const FVector Q[]={E(N,A),E(N,A+1),E(N+1,A+1),E(N,A),E(N+1,A+1),E(N+1,A)}; S.Tri(Q,FVector(135,115,85),false); S.Tri(Q+3,FVector(135,115,85),false);
        }
    }
    // The living branches of nests, with a leaf here and there.
    for (int32 N=0;N<P->Valley->Nests.Num();++N)
    {
        const FVector Centre=P->Valley->Nests[N].Frame.GetLocation(); if (FVector::Distance(Centre,P->Pos)>700) continue;
        const double Laid=P->Valley->NestDone[N];
        for (int B=0;B<P->Valley->NestBranches;++B)
        {
            const auto Path=P->Valley->Branch(N,B,APrimalForest::Bent(Laid-B)); FVector Old=Path.At(0);
            const FVector Tone=B==P->NestStep && P->NestAt==N?FVector(190,120,50):FVector(120,95,65);
            for (int M=1;M<=24;++M)
            {
                const FVector Now=Path.At(M/24.), Along=(Now-Old).GetSafeNormal(), U=(Along^FVector(.3,.5,.81)).GetSafeNormal(), W=Along^U;
                for (int A=0;A<5;++A)
                {
                    auto E=[&](const FVector& Hub,int C){ return Hub+(U*std::cos(C*2*PI/5)+W*std::sin(C*2*PI/5))*(2.2-.06*M); };
                    const FVector Q[]={E(Old,A),E(Old,A+1),E(Now,A+1),E(Old,A),E(Now,A+1),E(Now,A)}; S.Tri(Q,Tone,false); S.Tri(Q+3,Tone,false);
                }
                if (M>5) for (int A=0;A<2;++A)
                {
                    const FVector Side=U*std::cos(M*2.4+A*PI)+W*std::sin(M*2.4+A*PI), Tip=Now+Side*15.+Along*5., Wide=(Side^Along)*3.5;
                    const FVector Q[]={Now,Now+Side*7.+Wide,Tip,Now,Tip,Now+Side*7.-Wide}; S.Tri(Q,FVector(95,150,70),false); S.Tri(Q+3,FVector(95,150,70),false);
                }
                Old=Now;
            }
        }
    }
    const char* Names[]={"male","female","juvenile"}; const auto& Skin=Meshes[Names[P->ChimpIndex]].second;
    std::vector<FVector> V(Skin.P.size());
    for (size_t I=0;I<V.size();++I)
    {
        FVector Q; for (int J=0;J<4;++J) if (const float W=Skin.W[4*I+J];W>0){ const int B=Skin.J[4*I+J]; Q+=P->Pose[B].TransformPosition(Skin.P[I]-P->Bind[B])*W; }
        V[I]=P->ActorPose.TransformPosition(Q);
    }
    for (size_t I=0;I<Skin.T.size();I+=3)
    { const FVector Q[]={V[Skin.T[I]],V[Skin.T[I+1]],V[Skin.T[I+2]]}; const int Part=Skin.Part[I/3]; S.Tri(Q,Part==0?FVector(92,78,70):FVector(190,150,120),false); }
}

struct FBeat { int N; FVector Stick; bool Run,Jump; };
static const std::map<std::string,std::vector<FBeat>>& Scenes()
{
    const FVector O(0,0,0),W(1,0,0),D(0,1,0);
    static const std::map<std::string,std::vector<FBeat>> All={
        {"look",{{30,W,0,0},{420,O,0,0},{60,W,0,0}}}, {"idle",{{1500,O,0,0},{60,W,0,0},{60,O,0,0}}}, {"walk",{{40,O,0,0},{200,W,0,0},{100,O,0,0}}},
        {"travel",{{20,O,0,0},{360,W*.55,0,0}}}, {"stroll",{{20,O,0,0},{300,W*.4,0,0},{60,O,0,0}}}, {"canter",{{20,O,0,0},{40,W,0,0},{220,W*.2,1,0},{60,O,0,0}}},
        {"paces",{{20,O,0,0},{150,W*.4,0,0},{120,W,0,0},{120,W*.2,1,0},{150,W,1,0},{80,W*.2,1,0},{100,W,0,0},{100,W*.35,0,0},{60,O,0,0}}},
        {"steps",{{40,O,0,0},{12,W,0,0},{50,O,0,0},{25,W,0,0},{50,O,0,0},{8,D,0,0},{60,O,0,0}}},
        {"sprint",{{20,O,0,0},{60,W,0,0},{160,W,1,0},{100,O,0,0}}},
        {"about",{{20,O,0,0},{60,W,0,0},{50,O,0,0},{130,W*-1,0,0},{40,O,0,0}}},
        {"turn",{{20,O,0,0},{90,W,0,0},{90,D,0,0},{90,W*-1,0,0},{60,O,0,0}}},
        {"runturn",{{20,O,0,0},{90,W,1,0},{60,D,1,0},{60,W*-1,1,0},{60,O,0,0}}},
        {"jump",{{40,O,0,0},{1,O,0,1},{90,O,0,0},{70,W,1,0},{1,W,1,1},{90,W,1,0},{60,O,0,0}}},
        {"climb",{{200,W,0,0},{120,O,0,0},{70,D,0,0},{60,W*-1,0,0},{120,O,0,0}}}, {"leap",{{200,W,0,0},{270,O,0,0},{70,D,0,0},{60,W*-1,0,0},{15,O,0,0},{1,O,0,1},{104,O,0,0}}}, {"rest",{{90,W,0,0},{240,O,0,0},{60,W,0,0}}}, {"trunk",{{200,W,0,0},{90,O,0,0},{70,D,0,0},{110,W*-1,0,0},{60,W,1,0}}}, {"swim",{{40,O,0,0},{165,W*-1,0,0},{70,O,0,0},{155,W,0,0},{120,O,0,0}}},
        {"canopy",{{1200,W,0,0}}}, {"swing",{{1200,W,0,0}}}, {"roam",{{900,W,1,0}}}, {"nest",{{1500,O,0,0}}}, {"drop",{{160,O,0,0}}}, {"haul",{{220,W,0,0},{60,O,0,0}}}, {"haulfar",{{220,W,0,0},{60,O,0,0}}}};
    return All;
}
// Returns after each simulated frame of a scene, at 60 per second.
static void Play(APrimalPawn* P,const std::string& Scene,const std::function<void(int)>& Each)
{
    P->RestInReview=true; P->ResetPlayer(); P->Clock=0;
    if (Scene=="canopy")
    {
        // Only on a level with the canopy, see LEVEL.
        if (P->Valley->Limbs.Num()<9 || !P->StartLimbRoute()) return;
        for (int I=0;I<1200;++I) { P->StepLimbRoute(); P->Camera(1./60); Each(I); }
        return;
    }
    if (Scene=="nest")
    {
        const int N=getenv("NEST")?atoi(getenv("NEST")):0; if (N>=P->Valley->Nests.Num()) return;
        const auto& Site=P->Valley->Nests[N];
        const auto Seat=P->Valley->OnLimb(Site.Limb,Site.Frame.GetLocation()), At=P->Valley->LimbAt(Site.Limb,Seat.Travel-120);
        P->Pos=FVector(At.Middle.X,At.Middle.Y,At.Top+20); P->Mode=EPrimalMotion::Fall; P->Heading=P->Yaw=At.Along.Rotation().Yaw;
        for (int F=0;F<1500;++F) { P->NestPress=F==40; P->Advance(1./60,F>1420?FVector::ForwardVector:FVector::ZeroVector,false,false); P->Camera(1./60); Each(F); }
        return;
    }
    if (Scene=="roam")
    {
        // A player who runs one way through the canopy, START and WAY from RunRoamChecks().
        const int N=getenv("N")?atoi(getenv("N")):2, Count=P->Valley->Limbs.Num(); if (Count<200) return;
        int I=int(int64(N)*Count/60); while (!P->Valley->Rooted(I,P->Valley->Limbs[I].Tree)) I=(I+1789)%Count;
        const auto At=P->Valley->LimbAt(I,.45*P->Valley->LimbAt(I,1.e9).Travel);
        P->Pos=FVector(At.Middle.X,At.Middle.Y,At.Top+30.); P->Mode=EPrimalMotion::Fall; P->Heading=P->Yaw=137.5*N;
        for (int F=0;F<40;++F) { P->Advance(1./60,FVector::ZeroVector,false,false); P->Camera(1./60); }
        P->Focus=P->Pos+FVector(0,0,80);
        for (int F=0;F<1200;++F) { P->RoamStep(137.5*N,F); Each(F); }
        return;
    }
    if (Scene=="swing")
    {
        const char* Start=getenv("LIMB");
        if (P->Valley->Limbs.Num()<9 || !P->StartSwingRoute(Start?atoi(Start):INDEX_NONE)) return;
        for (int I=0;I<1200;++I) { P->StepSwingRoute(I); P->Camera(1./60); Each(I); }
        return;
    }
    // From the start of the game, 215 steps ahead stands a trunk, and the river lies behind.
    if (Scene=="climb" || Scene=="leap") for (int I=0;I<215;++I) P->Advance(1./60,FVector(1,0,0),false,false);
    else if (Scene!="swim")
    {
        P->Pos=FVector(8700,6750,0); P->Pos.Z=P->Valley->HeightAt(P->Pos); for (bool& B:P->Planted) B=false;
        for (int I=0;I<30;++I) P->Advance(1./60,FVector(),false,false);
    }
    if ((OneTree=Scene=="trunk" || Scene=="rest"))
    {
        // Up the tree whose trunk is nearest to RADIUS cm.
        const double Want=getenv("RADIUS")?atof(getenv("RADIUS")):40.; int Best=0;
        for (int I=0;I<P->Valley->Trees.Num();++I) if (P->Valley->Trees[I].Height>900. && std::abs(P->Valley->Trees[I].Radius-Want)<std::abs(P->Valley->Trees[Best].Radius-Want)) Best=I;
        const auto& T=P->Valley->Trees[Best]; P->Outward=FVector(1,0,0); P->Tree=Best; P->Mode=EPrimalMotion::Climb;
        P->Pos=T.Base+P->Outward*(T.Radius+35.*P->BodyScale); P->Pos.Z+=150.; P->Heading=P->Yaw=180;
        for (int I=0;I<20;++I) P->Advance(1./60,FVector(),false,false);
    }
    if (Scene=="drop"){ P->Pos.Z+=350; P->Mode=EPrimalMotion::Fall; }
    if (Scene.substr(0,4)=="haul")
    {
        // On a trunk below its limb, a little or far round to the side.
        P->Pos=P->Valley->Limbs[0].Instance.GetLocation(); const auto& T=P->Valley->Trees[P->Valley->Limbs[0].Tree];
        const auto On=P->Valley->OnLimb(0,P->Pos); const auto Out=P->Valley->OnLimb(0,T.Base+On.Along*(T.Radius+60.));
        P->Outward=(Out.Middle-T.Base).GetSafeNormal2D().RotateAngleAxis(FMath::RadiansToDegrees((Scene=="haul"?-35.:95.)*P->BodyScale/T.Radius),FVector::UpVector);
        P->Tree=P->Valley->Limbs[0].Tree; P->Mode=EPrimalMotion::Climb; P->LimbUnderfoot=INDEX_NONE;
        P->Pos=T.Base+P->Outward*(T.Radius+35.*P->BodyScale); P->Pos.Z=Out.Top-100.; P->Heading=P->Yaw=(-P->Outward).Rotation().Yaw;
    }
    int F=0;
    for (auto& B:Scenes().at(Scene)) for (int I=0;I<B.N;++I)
    { P->Curious|=Scene=="look"; P->Advance(1./60,B.Stick,B.Run,B.Jump&&I==0); P->Camera(1./60); Each(F++); }
}
static int Film(APrimalPawn* P,const std::string& Scene,const std::string& View)
{
    FScreen S;
    Play(P,Scene,[&](int F){ if (F%2) return; Draw(S,P,View); fwrite(S.C.data(),1,S.C.size(),stdout); });
    return 0;
}

// How far pads slide on the soil, how deep they sink, and the largest sudden
// change in their path (cm per frame squared, at the adult's scale).
static void Measure(APrimalPawn* P)
{
    const char* Names[]={"male","female","juvenile"}; const FName Ends[]={"handL","handR","toesL","toesR","head","hips"};
    for (auto& [Scene,_]:Scenes())
    {
        FVector Old[6],Older[6]; double Slide=0,Worst=0,Sink=0,Pop=0,Body=0; int PopAt=0,PopLimb=0,SlideAt=0,BodyAt=0,N=0;
        Play(P,Scene,[&](int F)
        {
            for (int I=0;I<6;++I)
            {
                FVector Off; if (I<2) Off=P->ContactPoint(I,true); else if (I<4) Off=P->ContactPoint(I,true)-(P->Bind[P->Id.FindChecked(Ends[I])]-P->Bind[P->Id.FindChecked(I==2?"footL":"footR")]);
                const FVector Local=P->Pose[P->Id.FindChecked(Ends[I])].TransformPosition(Off), At=P->ActorPose.TransformPosition(Local);
                const FVector Seen=I<4?At:Local; // body points relative to the animal
                if (F>1)
                {
                    const double Jerk=(Seen-Old[I]*2+Older[I]).Size()/(I<4?P->BodyScale:1);
                    if (I<4 && Jerk>Pop){ Pop=Jerk; PopAt=F; PopLimb=I; }
                    if (I>=4 && Jerk>Body){ Body=Jerk; BodyAt=F; }
                    const double Gap=At.Z-P->Valley->HeightAt(At);
                    if (I<4 && Gap<.8*P->BodyScale){ const double D=(At-Old[I]).Size2D(); Slide+=D; if (D>Worst){ Worst=D; SlideAt=F; } Sink=std::min(Sink,Gap); ++N; }
                }
                Older[I]=Old[I]; Old[I]=Seen;
            }
        });
        std::printf("%-9s %-8s slide=%6.1f worst=%5.2f@%-4d sink=%5.2f limbpop=%5.1f@%d/%d bodypop=%4.1f@%d\n",Names[P->ChimpIndex],Scene.c_str(),Slide,Worst,SlideAt,Sink,Pop,PopAt,PopLimb,Body,BodyAt);
    }
}

// How deep knees and elbows go into the bark on a climb, and the sharpest
// change in the path of any joint relative to the animal (cm per frame squared).
static void Bark(APrimalPawn* P)
{
    const FName Joints[]={"foreL","foreR","shankL","shankR","hips","thorax","head"}; const char* Sizes[]={"30","40","60","90","140"};
    for (const char* Size:Sizes)
    {
        setenv("RADIUS",Size,1); double Deep[7],Sharp[7]={}; int At[7]={}; for (double& D:Deep) D=1e9; FVector Old[7],Older[7];
        Play(P,"trunk",[&](int F)
        {
            for (int I=0;I<7;++I)
            {
                const FVector Local=P->Pose[P->Id.FindChecked(Joints[I])].GetLocation(), World=P->ActorPose.TransformPosition(Local);
                if (P->Tree>=0) { const FVector Off=World-P->Valley->Trees[P->Tree].Base; Deep[I]=std::min(Deep[I],Off.Size2D()-P->Valley->BarkRadius(P->Tree,Off.GetSafeNormal2D(),World.Z)); }
                const double Jerk=(Local-Old[I]*2+Older[I]).Size(); if (F>1 && Jerk>Sharp[I]) { Sharp[I]=Jerk; At[I]=F; }
                Older[I]=Old[I]; Old[I]=Local;
            }
        });
        std::printf("chimp %d trunk %s:",P->ChimpIndex,Size); for (int I=0;I<7;++I) std::printf(" %s %.1f/%.1f@%d",(const char*[]){"foreL","foreR","shankL","shankR","hips","thorax","head"}[I],Deep[I],Sharp[I],At[I]); std::printf("\n");
    }
}

// How deep finger joints and wrists go into any trunk nearby on a leap from tree to tree.
static void Landing(APrimalPawn* P)
{
    Play(P,"leap",[&](int F)
    {
        if (F<600) return;
        double Deep=99; std::string Which;
        for (auto& [Name,Bone]:P->Id)
        {
            const std::string N=Name; if (N.find("Toe")==N.npos && N.find("hand")==N.npos && N.find("foot")==N.npos && N.find("fore")==N.npos && N.find("shank")==N.npos && N!="head") continue;
            const FVector World=P->ActorPose.TransformPosition(P->Pose[Bone].GetLocation());
            for (int T:P->Nearby)
            {
                const FVector Off=World-P->Valley->Trees[T].Base; if (Off.Size2D()>400) continue;
                const double Room=Off.Size2D()-P->Valley->BarkRadius(T,Off.GetSafeNormal2D(),World.Z);
                if (Room<Deep) { Deep=Room; Which=N; }
            }
        }
        if (Deep<0) std::printf("chimp %d frame %d %s %.1f cm in the bark, mode %d tree %d change %.2f\n",P->ChimpIndex,F,Which.c_str(),-Deep,int(P->Mode),P->Tree,P->ClimbTransition);
    });
}

static int Trace(APrimalPawn* P,const std::string& Scene)
{
    Play(P,Scene,[&](int F){
        std::printf("%4d %s S=%5.1f ph=%.2f g=%.2f hipz=%5.1f comp=%4.1f dip=%4.1f surge=%5.2f |",F,(const char*[]){"idle","walk","run","jump","fall","climb","rock","swim","swing"}[int(P->Mode)],P->Speed.Size(),P->Phase,P->Gallop,P->Pose[P->Id.FindChecked("hips")].P.Z,P->BodyCompression,P->Dip,P->Surge);
        for (int I=0;I<4;++I){ const FVector L=P->ActorPose.InverseTransformPosition(P->Shown[I]); std::printf(" %c%c U=%.2f T=%.2f x=%5.1f o=%5.1f",P->Planted[I]?'P':'-',P->Waiting[I]?'w':P->Early[I]?'e':' ',P->Swing[I],P->LastCycle[I],L.X,P->Overreach[I]); }
        std::printf("\n"); });
    return 0;
}
