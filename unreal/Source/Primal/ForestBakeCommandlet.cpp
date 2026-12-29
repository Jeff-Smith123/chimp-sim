#include "ForestBakeCommandlet.h"

UForestBakeCommandlet::UForestBakeCommandlet()
{
    IsClient=IsServer=false;
    IsEditor=LogToConsole=true;
}

#if WITH_EDITOR
#include "ForestLight.h"
#include "PrimalForest.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionTextureObject.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialExpressionPixelNormalWS.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "MeshDescriptionBuilder.h"
#include "Misc/FileHelper.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"
#include "UObject/SavePackage.h"

namespace ForestBake
{
static void Save(UObject* Asset)
{
    UPackage* Package=Asset->GetOutermost();
    const FString Filename=FPackageName::LongPackageNameToFilename(Package->GetName(),FPackageName::GetAssetPackageExtension());
    FSavePackageArgs Args;
    Args.TopLevelFlags=RF_Public|RF_Standalone;
    if (!UPackage::SavePackage(Package,Asset,*Filename,Args)) UE_LOG(LogTemp,Fatal,TEXT("Cannot save %s"),*Filename);
}

template<typename T>
static T* Generate(const FString& Name,T* Original=nullptr)
{
    UPackage* Package=CreatePackage(*(TEXT("/Game/Primal/Efficiency/")+Name));
    Package->FullyLoad();
    T* Result=Original?DuplicateObject<T>(Original,Package,*Name):NewObject<T>(Package,*Name,RF_Public|RF_Standalone);
    Result->SetFlags(RF_Public|RF_Standalone);
    FAssetRegistryModule::AssetCreated(Result);
    return Result;
}

using FGroups=TArray<UInstancedStaticMeshComponent*>;
#include "ForestGroundCover.inl"
#include "ForestTrim.inl"
#include "ForestWoven.inl"
#include "ForestLightBake.inl"

static void Measure(const FGroups& Groups)
{
    FString Rows=TEXT("mesh,count,verts,triangles,radius_cm,uvMinX,uvMinY,uvMaxX,uvMaxY,halfMax,halfMean\n");
    TSet<UStaticMesh*> Seen;
    for (auto* Group:Groups)
    {
        UStaticMesh* Mesh=Group->GetStaticMesh();
        if (!Mesh || Seen.Contains(Mesh) || Mesh->GetNaniteSettings().bEnabled) continue;
        Seen.Add(Mesh);
        const FMeshDescription* Data=Mesh->GetMeshDescription(0);
        if (!Data) continue;
        const auto UVs=FStaticMeshConstAttributes(*Data).GetVertexInstanceUVs();
        FBox2f Bounds(ForceInit);
        float Maximum=0.f;
        double Sum=0.;
        for (auto Id:Data->VertexInstances().GetElementIDs())
        {
            const FVector2f UV=UVs[Id];
            Bounds+=UV;
            const float Delta=(UV-FVector2f(FVector2DHalf(UV))).GetAbsMax();
            Maximum=FMath::Max(Maximum,Delta);
            Sum+=Delta;
        }
        Rows+=FString::Printf(TEXT("%s,%d,%d,%d,%.2f,%.6f,%.6f,%.6f,%.6f,%.8f,%.8f\n"),
            *Mesh->GetName(),Group->GetInstanceCount(),Data->Vertices().Num(),Data->Triangles().Num(),
            Mesh->GetBounds().SphereRadius,Bounds.Min.X,Bounds.Min.Y,Bounds.Max.X,Bounds.Max.Y,
            Maximum,Sum/FMath::Max(1,Data->VertexInstances().Num()));
    }
    FFileHelper::SaveStringToFile(Rows,*(FPaths::ProjectSavedDir()/TEXT("ForestSource.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

static bool Run(APrimalForest& Forest,const FString& Params)
{
    FGroups Groups;
    Forest.GetComponents(Groups);
    if (Groups.IsEmpty() || Forest.Nests.IsEmpty() || Forest.Heights.Num()!=257*257) return false;
    UE_LOG(LogTemp,Display,TEXT("FOREST inputs %d groups %d nests %d species, daylight multiplier %.3f"),Groups.Num(),Forest.Nests.Num(),Forest.NestKinds.Num(),FMath::Exp2(Forest.DaylightStops));
    Measure(Groups);
    if (FParse::Param(*Params,TEXT("WriteForestAssets")))
    {
        FString Pass;
        FParse::Value(*Params,TEXT("Pass="),Pass);
        if (Pass==TEXT("Ground") || Pass==TEXT("Virtual") || Pass==TEXT("Bake")) Cover(Groups,Pass!=TEXT("Ground"));
        if (Pass==TEXT("Nests") || Pass==TEXT("Bake"))
            if (!Trim(Forest) || !Woven(Forest)) return false;
        if (Pass==TEXT("Light") || Pass==TEXT("Bake"))
            if (!Bounce::Materials(Forest,Groups)) return false;
        return true;
    }
    TSet<UTexture2D*> Seen;
    for (const auto& Sprig:Forest.Sprigs)
    {
        const auto* Branch=Sprig.Spans[0]->GetMaterial(0)->GetMaterial();
        for (UMaterialExpression* Expr:Branch->GetExpressions())
            if (auto* Sample=Cast<UMaterialExpressionTextureSample>(Expr))
                if (auto* Texture=Cast<UTexture2D>(Sample->Texture);Texture && !Seen.Contains(Texture))
                {
                    Seen.Add(Texture);
                    UE_LOG(LogTemp,Display,TEXT("FOREST branch map %s %d x %d format=%d"),*Texture->GetName(),
                        int(Texture->Source.GetSizeX()),int(Texture->Source.GetSizeY()),int(Texture->Source.GetFormat()));
                }
    }
    return true;
}
}
#endif

int32 UForestBakeCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    auto* Map=LoadPackage(nullptr,TEXT("/Game/Primal/RiverValley"),LOAD_None);
    UWorld* World=Map?UWorld::FindWorldInPackage(Map):nullptr;
    if (World && World->PersistentLevel)
        for (AActor* Actor:World->PersistentLevel->Actors)
            if (auto* Forest=Cast<APrimalForest>(Actor))
            {
                if (!ForestBake::Run(*Forest,Params)) break;
                UE_LOG(LogTemp,Display,TEXT("FOREST bake complete"));
                return 0;
            }
    UE_LOG(LogTemp,Error,TEXT("Could not bake RiverValley."));
#endif
    return 1;
}
