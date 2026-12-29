#include "PrimalForest.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"

// Find the rocks, fig roots and termite mounds of the level, so that hands and feet can stand on them. The
// level only stores them as pictures: they have no collision.
void APrimalForest::IndexRocks()
{
    RockShapes.Reset();
    Rocks.Reset();
    RockGrid.Reset();
    RockPatches.Reset();
    TArray<UInstancedStaticMeshComponent*> Parts;
    GetComponents(Parts);
    for (const auto* Part:Parts)
    {
        const FString Kind=Part->GetName();
        if (!Kind.StartsWith(TEXT("rock_")) && !Kind.StartsWith(TEXT("stone_")) &&
            !Kind.StartsWith(TEXT("bayfig_")) && !Kind.StartsWith(TEXT("ms_termite"))) continue;
        const UStaticMesh* Mesh=Part->GetStaticMesh();
        const FStaticMeshRenderData* Data=Mesh?Mesh->GetRenderData():nullptr;
        if (!Data || Data->LODResources.Num()==0) continue;
        const FStaticMeshLODResources& Lod=Data->LODResources[0];
        const FPositionVertexBuffer& Buffer=Lod.VertexBuffers.PositionVertexBuffer;
        const FIndexArrayView Index=Lod.IndexBuffer.GetArrayView();
        // A packaged game may drop these after sending them to the graphics card.
        if (!Buffer.GetVertexData() || !Buffer.GetNumVertices() || !Index.Num()) continue;
        TArray<FVector3f> Points;
        TArray<uint32> Corners;
        for (uint32 I=0;I<Buffer.GetNumVertices();++I) Points.Add(Buffer.VertexPosition(I));
        for (int32 I=0;I<Index.Num();++I) Corners.Add(Index[I]);
        TArray<FTransform> Instances;
        for (int32 I=0;I<Part->GetInstanceCount();++I)
        {
            FTransform At;
            if (Part->GetInstanceTransform(I,At,true)) Instances.Add(At);
        }
        AddRocks(Points,Corners,Instances);
    }
    UE_LOG(LogTemp,Display,TEXT("PRIMAL rocks shapes=%d placed=%d"),RockShapes.Num(),Rocks.Num());
}
