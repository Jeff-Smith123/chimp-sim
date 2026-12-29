// Compares speed settings within one run of the game. Included by
// PrimalReview.cpp. Two launches differ by more than most settings do, so
// every trial is measured several times, each time between two stretches of the
// untouched game. Even within a run the speed drifts, for example when somebody
// opens another program.
//
// -PrimalReview -SpeedStudy=C:\path\trials.txt reads one entry per line:
//   place walk 0 0 0           forward, right (cm from the start) and heading
//   place limb                 along the canopy route
//   rounds 4
//   trial stones | reach rock_moss_set_02 0.6 | r.Shadow.NaniteLODBias=1
// The words that act on a kind of plant, tree or stone (a mesh of
// tools/valley.py), in place of a console variable:
//   reach KIND X    scales the distance at which it disappears
//   shadow KIND 0   it casts no shadow
//   traced KIND 0   rays for indirect light pass through it
//   sway KIND CM    the distance at which it stops moving in the wind
//   shown KIND 0    it isn't drawn at all, to see what it costs
//   dense KIND 1    it wears the copy that PrimalBake -DenseOnly made for Nanite
// The untouched nests are the kind "NestGrown". For all nests:
//   nests together 1  draws the untouched ones of each kind in one go
//   nests woven N     the N nearest to the start are finished
// The kind "chimp" is every chimp in the level, for the words shadow, traced
// and shown. "troop" is all of them but the player's, who come along with
// -WithTroop. Only for the chimps:
//   bounds chimp X    scales the box that says where it can be seen
//   hair shown 0      leaves out the long guard hairs
//   hair traced 1     rays meet the guard hairs too, not only the body
//   hair shaded 0     the guard hairs cast no shadow, the body still does
// Results go to Saved/Profiling/Primal/Speed.csv for tools/speed_report.py.
// With -SpeedPictures it saves a settled picture of every trial instead.

namespace PrimalSpeed
{
struct FPlace { bool Limb=false; double Forward=0,Right=0,Heading=0; };
struct FTrial { FString Name; TArray<FString> Edits; };

struct FStudy
{
    TArray<FPlace> Places;
    TArray<FTrial> Trials;
    int Rounds=4;
    FString Rows=TEXT("Place,Round,Slot,Trial,FrameTime,GPUTime,GameThreadTime,RenderThreadTime\n");
    // Undoes the trial that is on, in reverse order.
    TArray<TFunction<void()>> Undo;

    bool Load(const FString& Path)
    {
        TArray<FString> Lines;
        if (!FFileHelper::LoadFileToStringArray(Lines,*Path)) return false;
        Trials.Add(FTrial{FString(TEXT("base")),{}});
        for (FString& Line:Lines)
        {
            Line.TrimStartAndEndInline();
            if (Line.IsEmpty() || Line.StartsWith(TEXT("#"))) continue;
            TArray<FString> Parts, Words;
            Line.ParseIntoArray(Parts,TEXT("|"));
            for (FString& P:Parts) P.TrimStartAndEndInline();
            Parts[0].ParseIntoArrayWS(Words);
            if (Words[0]==TEXT("place") && Words.Num()==2 && Words[1]==TEXT("limb")) Places.Add(FPlace{true});
            else if (Words[0]==TEXT("place") && Words.Num()==5 && Words[1]==TEXT("walk"))
                Places.Add(FPlace{false,FCString::Atod(*Words[2]),FCString::Atod(*Words[3]),FCString::Atod(*Words[4])});
            else if (Words[0]==TEXT("rounds") && Words.Num()==2) Rounds=FMath::Clamp(FCString::Atoi(*Words[1]),1,20);
            else if (Words[0]==TEXT("trial") && Words.Num()==2)
            {
                Parts.RemoveAt(0);
                Trials.Add(FTrial{Words[1],Parts});
            }
            else { UE_LOG(LogTemp,Error,TEXT("PRIMAL speed: can't read \"%s\""),*Line); return false; }
        }
        return Places.Num()>0;
    }

    void Restore()
    {
        for (int I=Undo.Num()-1;I>=0;--I) Undo[I]();
        Undo.Reset();
    }

    // False if a name matches nothing, so that a typo can't pass for a
    // setting without effect.
    bool Apply(const FTrial& Trial,AActor* Forest)
    {
        TArray<UPoseableMeshComponent*> Chimps;
        for (TActorIterator<APrimalPawn> It(Forest->GetWorld());It;++It)
            if (auto* Body=It->FindComponentByClass<UPoseableMeshComponent>()) Chimps.Add(Body);
        for (const FString& Edit:Trial.Edits)
        {
            FString Key,Value;
            if (Edit.Split(TEXT("="),&Key,&Value))
            {
                auto* C=IConsoleManager::Get().FindConsoleVariable(*Key.TrimStartAndEnd());
                if (!C || C->TestFlags(ECVF_ReadOnly)) { UE_LOG(LogTemp,Error,TEXT("PRIMAL speed: %s can't be set"),*Key); return false; }
                const FString Before=C->GetString();
                C->Set(*Value.TrimStartAndEnd(),ECVF_SetByConsole);
                Undo.Add([C,Before]{ C->Set(*Before,ECVF_SetByConsole); });
                UE_LOG(LogTemp,Display,TEXT("PRIMAL speed %s: %s from %s to %s"),*Trial.Name,*Key,*Before,*C->GetString());
                continue;
            }
            TArray<FString> Words;
            Edit.ParseIntoArrayWS(Words);
            if (Words.Num()!=3) { UE_LOG(LogTemp,Error,TEXT("PRIMAL speed: can't read \"%s\""),*Edit); return false; }
            const FString& What=Words[0];
            if (What==TEXT("hair"))
            {
                const bool On=FCString::Atof(*Words[2])>0;
                // Two chimps can share a mesh, and with it the ray tracing switch.
                TSet<FSkeletalMeshRenderData*> Seen;
                // Hiding is up to each animal. Rays belong to the mesh, also to
                // the one that an animal changes to during the trial.
                TArray<TPair<UPoseableMeshComponent*,USkeletalMesh*>> Worn;
                for (auto* Body:Chimps)
                {
                    auto* Pawn=CastChecked<APrimalPawn>(Body->GetOwner());
                    if (Words[1]==TEXT("shown")) Worn.Emplace(Body,Cast<USkeletalMesh>(Body->GetSkinnedAsset()));
                    else for (USkeletalMesh* M:{Pawn->FullMesh.Get(),Pawn->LightMesh.Get()}) if (M) Worn.Emplace(Body,M);
                }
                for (const auto& Pair:Worn)
                {
                    auto* Body=Pair.Key;
                    auto* Mesh=Pair.Value;
                    auto* Data=Mesh?Mesh->GetResourceForRendering():nullptr;
                    // The fourth part of the imported chimps. See Chimp() in the bake.
                    constexpr int Slot=3;
                    int Section=INDEX_NONE;
                    if (Data) Section=Data->LODRenderData[0].RenderSections.IndexOfByPredicate([](const auto& P){ return P.MaterialIndex==Slot; });
                    if (Section==INDEX_NONE) { UE_LOG(LogTemp,Error,TEXT("PRIMAL speed: this chimp has no guard hair")); return false; }
                    if (Words[1]==TEXT("shown"))
                    {
                        Body->ShowMaterialSection(Slot,Section,On,0);
                        Undo.Add([Body,Section]{ Body->ShowMaterialSection(Slot,Section,true,0); });
                    }
                    else if (Words[1]==TEXT("traced") || Words[1]==TEXT("shaded"))
                    {
                        const bool Rays=Words[1]==TEXT("traced");
                        auto Trace=[Chimps,Data,Section,Rays](bool Yes)
                        {
                            FlushRenderingCommands();
                            auto& Part=Data->LODRenderData[0].RenderSections[Section];
                            if (Rays) Part.bVisibleInRayTracing=Yes; else Part.bCastShadow=Yes;
                            for (auto* C:Chimps) C->MarkRenderStateDirty();
                        };
                        if (Seen.Contains(Data)) continue;
                        Seen.Add(Data);
                        const auto& Part=Data->LODRenderData[0].RenderSections[Section];
                        const bool Was=Rays?Part.bVisibleInRayTracing:Part.bCastShadow;
                        Trace(On);
                        Undo.Add([Trace,Was]{ Trace(Was); });
                    }
                    else { UE_LOG(LogTemp,Error,TEXT("PRIMAL speed: can't read \"%s\""),*Edit); return false; }
                }
                continue;
            }
            const float X=FCString::Atof(*Words[2]);
            if (What==TEXT("nests"))
            {
                auto* Valley=CastChecked<APrimalForest>(Forest);
                if (Words[1]==TEXT("together"))
                {
                    Valley->BatchNests(X>0);
                    Undo.Add([Valley]{ Valley->BatchNests(false); });
                    continue;
                }
                if (Words[1]!=TEXT("woven")) { UE_LOG(LogTemp,Error,TEXT("PRIMAL speed: can't read \"%s\""),*Edit); return false; }
                TArray<int32> Order;
                for (int32 I=0;I<Valley->Nests.Num();++I) if (Valley->NestDone[I]<=0.) Order.Add(I);
                Order.Sort([Valley](int32 A,int32 B){
                    return FVector::DistSquared(Valley->Nests[A].Frame.GetLocation(),Valley->Spawn)<FVector::DistSquared(Valley->Nests[B].Frame.GetLocation(),Valley->Spawn);
                });
                for (int32 I=0;I<FMath::Min(Order.Num(),FMath::RoundToInt(X));++I)
                {
                    const int32 Nest=Order[I];
                    Valley->NestDone[Nest]=Valley->NestSteps;
                    Valley->ShowNest(Nest);
                    Undo.Add([Valley,Nest]{ Valley->NestDone[Nest]=0.; Valley->ShowNest(Nest); });
                }
                continue;
            }
            int Found=0;
            const bool Troop=Words[1]==TEXT("troop"), Chimp=Troop || Words[1]==TEXT("chimp");
            TArray<UMeshComponent*> Parts;
            if (!Chimp) Forest->GetComponents(Parts);
            else for (auto* Body:Chimps)
                // The player's chimp has brought the others into the world.
                if (!Troop || Cast<APrimalPawn>(Body->GetOwner()->GetOwner())) Parts.Add(Body);
            for (auto* C:Parts)
            {
                // Components are called after their kind and a number.
                int Cut;
                const FString Name=C->GetName();
                if (!Chimp && (!Name.FindLastChar(TEXT('_'),Cut) || Name.Left(Cut)!=Words[1])) continue;
                ++Found;
                auto* Plants=Cast<UInstancedStaticMeshComponent>(C);
                if (What==TEXT("reach") && Plants)
                {
                    const int Near=Plants->InstanceStartCullDistance, Far=Plants->InstanceEndCullDistance;
                    Plants->SetCullDistances(FMath::RoundToInt(Near*X),FMath::RoundToInt(Far*X));
                    Undo.Add([Plants,Near,Far]{ Plants->SetCullDistances(Near,Far); });
                }
                else if (What==TEXT("dense") && Plants)
                {
                    auto* Was=Plants->GetStaticMesh().Get();
                    const FString Path=TEXT("/Game/Primal/Dense/")+Was->GetName();
                    auto* Copy=LoadObject<UStaticMesh>(nullptr,*(Path+TEXT(".")+Was->GetName()));
                    if (!Copy || !Copy->HasValidNaniteData()) { UE_LOG(LogTemp,Error,TEXT("PRIMAL speed: no %s"),*Path); return false; }
                    if (X<=0) continue;
                    // The component lets go of the original meanwhile.
                    TStrongObjectPtr<UStaticMesh> Kept(Was);
                    auto Wear=[Plants](UStaticMesh* M)
                    {
                        // A registered component that never moves keeps its mesh.
                        Plants->UnregisterComponent();
                        Plants->SetStaticMesh(M);
                        Plants->RegisterComponent();
                        if (auto* Tree=Cast<UHierarchicalInstancedStaticMeshComponent>(Plants)) Tree->BuildTreeIfOutdated(false,true);
                    };
                    Wear(Copy);
                    Undo.Add([Wear,Kept]{ Wear(Kept.Get()); });
                }
                else if (What==TEXT("shadow"))
                {
                    const bool Was=C->CastShadow;
                    C->SetCastShadow(X>0);
                    Undo.Add([C,Was]{ C->SetCastShadow(Was); });
                }
                else if (What==TEXT("traced"))
                {
                    const bool Was=C->bVisibleInRayTracing;
                    C->SetVisibleInRayTracing(X>0);
                    Undo.Add([C,Was]{ C->SetVisibleInRayTracing(Was); });
                }
                else if (What==TEXT("bounds") && Chimp)
                {
                    const float Was=C->BoundsScale;
                    C->SetBoundsScale(X);
                    Undo.Add([C,Was]{ C->SetBoundsScale(Was); });
                }
                else if (What==TEXT("sway") && Plants)
                {
                    const int Was=Plants->WorldPositionOffsetDisableDistance;
                    Plants->SetWorldPositionOffsetDisableDistance(FMath::RoundToInt(X));
                    Undo.Add([Plants,Was]{ Plants->SetWorldPositionOffsetDisableDistance(Was); });
                }
                else if (What==TEXT("shown"))
                {
                    const bool Was=C->GetVisibleFlag();
                    C->SetVisibility(X>0);
                    Undo.Add([C,Was]{ C->SetVisibility(Was); });
                }
                else { UE_LOG(LogTemp,Error,TEXT("PRIMAL speed: can't read \"%s\""),*Edit); return false; }
            }
            if (!Found) { UE_LOG(LogTemp,Error,TEXT("PRIMAL speed: no %s in the forest"),*Words[1]); return false; }
        }
        return true;
    }
};
}

void APrimalPawn::SpeedStudy(const FString& Path)
{
    static PrimalSpeed::FStudy Study;
    const bool Shoot=FParse::Param(FCommandLine::Get(),TEXT("SpeedPictures"));
    auto Quit=[this]{
        UE_LOG(LogTemp,Display,TEXT("PRIMAL REVIEW failures=%d"),Failures);
        FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
    };
    if (Frame==1 && !Study.Load(Path)) { UE_LOG(LogTemp,Error,TEXT("PRIMAL speed: no trials in %s"),*Path); ++Failures; Quit(); return; }
    // The change settles before it is timed: distances and shadows are
    // rebuilt, and the picture of the last frames has faded.
    constexpr int Warm=600, Settle=90, Timed=150;
    if (Failures || Frame<=Warm)
    {
        // Shaders and textures load during the first ten seconds.
        if (Frame==1) ResetPlayer();
        Advance(1./60,FVector::ZeroVector,false,false);
        Camera(1./60);
        return;
    }
    const int Rounds=Shoot?1:Study.Rounds, Span=Settle+(Shoot?30:Timed);
    const int F=(Frame-Warm-1)%Span, Turn=(Frame-Warm-1)/Span;
    // The untouched game, a trial, the untouched game, the next trial, ...
    const int Count=Shoot?Study.Trials.Num():2*Study.Trials.Num()-1;
    if (Turn>=Study.Places.Num()*Rounds*Count)
    {
        Study.Restore();
        Quit();
        return;
    }
    const int Where=Turn/(Rounds*Count), Round=(Turn/Count)%Rounds;
    // Every other round runs backwards, against slow drift such as heat.
    const int Slot=Turn%Count, Step=Round%2?Count-1-Slot:Slot;
    const int Which=Shoot?Step:Step%2?(Step+1)/2:0;
    const auto& Place=Study.Places[Where];
    if (F==0)
    {
        Study.Restore();
        if (!Study.Apply(Study.Trials[Which],Valley)) { ++Failures; Study.Restore(); Quit(); return; }
        RouteSamples.Reset();
        FMath::RandInit(1);
        if (Place.Limb)
        {
            if (!StartLimbRoute()) { ++Failures; Quit(); return; }
            // Up on the limb, not on the way there.
            for (int I=0;I<420;++I) { StepLimbRoute(); Camera(1./60); }
        }
        else
        {
            ResetPlayer();
            Pos+=FVector(Place.Forward,Place.Right,0);
            Pos.Z=Valley->HeightAt(Pos);
            Heading=Yaw=Place.Heading;
            Bucket=APrimalForest::Cell(Pos);
            Valley->Query(Pos,Nearby);
            Advance(1./60,FVector::ZeroVector,false,false);
            Camera(1);
        }
        if (Troop)
        {
            // The same three chimps doing the same things in every trial.
            Troop->Random.Initialize(1);
            Troop->Place();
        }
    }
    const bool Going=F>=Settle && !Shoot;
    if (Place.Limb && Going) StepLimbRoute();
    else Advance(1./60,Going?FVector::ForwardVector:FVector::ZeroVector,false,false);
    if (Troop) Troop->Play(1.f/60);
    Camera(1./60);
    if (Shoot)
    {
        if (F==Span-2) Picture(FString::Printf(TEXT("Speed%d_%s.png"),Where,*Study.Trials[Which].Name),false,false);
        return;
    }
    if (!Going) return;
    // The graphics card is a few frames behind, so its first ones are left out.
    RouteSamples.Add({FPlatformTime::Seconds(),FPlatformTime::ToMilliseconds64(RHIGetGPUFrameCycles()),
        FPlatformTime::ToMilliseconds64(GGameThreadTime),FPlatformTime::ToMilliseconds64(GRenderThreadTime)});
    if (F==Span-1)
    {
        for (int I=6;I<RouteSamples.Num();++I)
        {
            const auto& R=RouteSamples[I];
            Study.Rows+=FString::Printf(TEXT("%d,%d,%d,%s,%.4f,%.4f,%.4f,%.4f\n"),Where,Round,Slot,*Study.Trials[Which].Name,
                (R.Tick-RouteSamples[I-1].Tick)*1000.,R.Gpu,R.Game,R.Render);
        }
        // Written every time, so that a run that is stopped still counts.
        const FString Folder=FPaths::ProjectSavedDir()/TEXT("Profiling/Primal");
        IFileManager::Get().MakeDirectory(*Folder,true);
        if (!FFileHelper::SaveStringToFile(Study.Rows,*(Folder/TEXT("Speed.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) ++Failures;
    }
}
