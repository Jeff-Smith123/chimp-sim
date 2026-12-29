// Included by the development review, never linked into Shipping.
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameViewportClient.h"
#include "ConvexVolume.h"
#include "StaticMeshResources.h"
#include "SceneView.h"
#include "RHIStats.h"

namespace ForestAudit
{
static void Inspect(APrimalForest& Forest)
{
    for (const auto* Key:{TEXT("r.Visibility.FrustumCull.Enabled"),TEXT("r.AllowOcclusionQueries"),
        TEXT("r.HZBOcclusion"),TEXT("r.MeshDrawCommands.DynamicInstancing"),TEXT("r.Nanite"),
        TEXT("r.Nanite.Culling.Frustum"),TEXT("r.Nanite.Culling.HZB"),TEXT("r.Nanite.MaxPixelsPerEdge"),
        TEXT("r.AllowStaticLighting"),TEXT("r.DynamicGlobalIlluminationMethod"),TEXT("r.Lumen.DiffuseIndirect.Allow")})
    {
        const auto* Setting=IConsoleManager::Get().FindConsoleVariable(Key);
        UE_LOG(LogTemp,Display,TEXT("FOREST %s=%s"),Key,Setting?*Setting->GetString():TEXT("unavailable"));
    }
    const auto* Local=Forest.GetWorld()->GetFirstLocalPlayerFromController();
    FSceneViewProjectionData Projection;
    FConvexVolume Frustum;
    const bool View=Local && Local->ViewportClient && Local->GetProjectionData(Local->ViewportClient->Viewport,Projection);
    if (View) GetViewFrustumBounds(Frustum,Projection.ComputeViewProjectionMatrix(),true);
    TArray<UStaticMeshComponent*> Parts;
    Forest.GetComponents(Parts);
    TSet<UStaticMesh*> Unique;
    int Hierarchical=0, Batches=0, Instances=0, Ranged=0, Outside=0, Nanite=0, Lod=0, Packed=0;
    FString Rows=TEXT("component,mesh,instances,end_cm,nanite,lods,sections,triangles,vertices,half_uv,material\n");
    for (auto* Part:Parts)
    {
        UStaticMesh* Mesh=Part->GetStaticMesh();
        if (!Mesh || !Mesh->GetRenderData() || Mesh->GetRenderData()->LODResources.IsEmpty()) continue;
        const auto& Levels=Mesh->GetRenderData()->LODResources;
        const auto& First=Levels[0];
        const bool Virtual=Mesh->HasValidNaniteData();
        const bool Half=!First.VertexBuffers.StaticMeshVertexBuffer.GetUseFullPrecisionUVs();
        if (!Unique.Contains(Mesh))
        {
            Unique.Add(Mesh);
            Nanite+=Virtual;
            Packed+=Half;
            Lod+=Levels.Num()>1;
        }
        int Count=1, End=0;
        if (auto* Group=Cast<UInstancedStaticMeshComponent>(Part))
        {
            ++Batches;
            Hierarchical+=Group->IsA<UHierarchicalInstancedStaticMeshComponent>();
            Count=Group->GetInstanceCount();
            int Start=0;
            Group->GetCullDistances(Start,End);
            Instances+=Count;
            if (End>0) Ranged+=Count;
            // A geometric cross-check only. Nanite also culls individual clusters on the GPU.
            if (View) for (int I=0;I<Count;++I)
            {
                FTransform At;
                if (!Group->GetInstanceTransform(I,At,true)) continue;
                const auto Box=Mesh->GetBounds().TransformBy(At);
                Outside+=!Frustum.IntersectBox(Box.Origin,Box.BoxExtent);
            }
        }
        Rows+=FString::Printf(TEXT("%s,%s,%d,%d,%d,%d,%d,%d,%d,%d,%s\n"),*Part->GetName(),*Mesh->GetName(),
            Count,End,int(Virtual),Levels.Num(),First.Sections.Num(),First.GetNumTriangles(),First.GetNumVertices(),
            int(Half),*GetNameSafe(Part->GetMaterial(0)));
    }
    const bool Saved=FFileHelper::SaveStringToFile(Rows,*(FPaths::ProjectSavedDir()/TEXT("ForestMeshes.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    UE_LOG(LogTemp,Display,TEXT("FOREST components=%d batches=%d HISM=%d instances=%d rangeCulled=%d outsideFrustum=%d view=%d"),
        Parts.Num(),Batches,Hierarchical,Instances,Ranged,Outside,int(View));
    UE_LOG(LogTemp,Display,TEXT("FOREST unique=%d nanite=%d classicLODs=%d halfUV=%d sites=%d kinds=%d RHI_draws=%d RHI_primitives=%d"),
        Unique.Num(),Nanite,Lod,Packed,Forest.Nests.Num(),Forest.NestKinds.Num(),GNumDrawCallsRHI[0],GNumPrimitivesDrawnRHI[0]);
    if (Saved && View && Instances && Nanite) UE_LOG(LogTemp,Display,TEXT("FOREST audit complete"));
    FPlatformMisc::RequestExitWithStatus(false,Saved && View && Instances && Nanite?0:1);
}

static void Cycle(APrimalForest& Forest)
{
    TArray<UStaticMeshComponent*> Parts;
    auto Count=[&](){ Forest.GetComponents(Parts); return Parts.Num(); };
    const int Original=Count();
    int High=0, Held=0, Errors=0, Matched=0, Complete=0;
    const int Sites=FMath::Min(16,Forest.Nests.Num());
    for (int I=0;I<Sites;++I)
    {
        Forest.NestSize[I]=I%2?.72:1.;
        for (double Done:{.5,6.7,18.,0.})
        {
            Forest.NestDone[I]=Done;
            Forest.ShowNest(I);
            High=FMath::Max(High,Count()-Original);
            if (Done==0.) Held=Count()-Original;
            int Shown=0,Grown=0,Woven=0;
            for (auto* Part:Parts)
            {
                if (auto* Group=Cast<UInstancedStaticMeshComponent>(Part))
                {
                    const FString Name=GetNameSafe(Group->GetStaticMesh());
                    if (Name.StartsWith(TEXT("SM_NestGrown_"))) Grown+=Group->GetInstanceCount();
                    if (Name.StartsWith(TEXT("SM_Woven_")) && Group->GetInstanceCount())
                    {
                        Woven+=Group->GetInstanceCount();
                        FTransform At;
                        const int Kind=Forest.Nests[I].Kind+(I%2?Forest.NestKinds.Num():0);
                        if (Name!=FString::Printf(TEXT("SM_Woven_%d"),Kind) ||
                            !Group->GetInstanceTransform(0,At,true) || !At.Equals(Forest.Nests[I].Frame,.01)) ++Errors;
                    }
                }
                if (auto* Span=Cast<USplineMeshComponent>(Part);Span && Span->IsVisible())
                {
                    ++Shown;
                    const FVector Centre=Forest.Nests[I].Frame.GetLocation();
                    if (!Span->GetStaticMesh() || !Span->GetComponentLocation().Equals(Centre,.01)) ++Errors;
                    bool Found=false;
                    for (int B=0;B<Forest.NestBranches && !Found;++B)
                    {
                        const auto& Kind=Forest.NestKinds[Forest.Nests[I].Kind];
                        const auto& Twig=Forest.Sprigs[Kind.Sprigs[B]];
                        const auto Path=Forest.Branch(I,B,Forest.Bent(Done-B));
                        for (int K=0;K<3;++K)
                            if (Span->GetStaticMesh()==Twig.Spans[K] &&
                                (Span->GetStartPosition()+Centre).Equals(Path.Knot[K],.01) &&
                                (Span->GetEndPosition()+Centre).Equals(Path.Knot[K+1],.01)) Found=true;
                    }
                    if (!Found) ++Errors;
                    else ++Matched;
                }
            }
            if (Shown!=(Done>0. && Done<Forest.NestSteps?Forest.NestBranches*3:0)) ++Errors;
            if (Grown!=Forest.Nests.Num()-(Done>0.) || Woven!=(Done>=Forest.NestSteps)) ++Errors;
            Complete+=Woven;
        }
    }
    if (Sites<2 || High!=Forest.NestBranches*3+Forest.NestSteps-Forest.NestBranches || Complete!=Sites) ++Errors;
    UE_LOG(LogTemp,Display,TEXT("FOREST matched spans=%d completed batches=%d"),Matched,Complete);
    UE_LOG(LogTemp,Display,TEXT("FOREST sites=%d peakExtra=%d heldAfterReset=%d"),Sites,High,Held);
    UE_LOG(LogTemp,Display,TEXT("FOREST pool failures=%d"),Errors);
    FPlatformMisc::RequestExitWithStatus(false,Errors?1:0);
}
}
