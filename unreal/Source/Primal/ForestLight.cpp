#include "ForestLight.h"
#include "PrimalForest.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "HAL/IConsoleManager.h"

// Without Lumen's moving occlusion the direct skylight is unobstructed.
// Limit its strength and let the canopy transfer supply the diffuse colour.
static TAutoConsoleVariable<float> SkyShare(TEXT("primal.Baked.Sky"),.10f,TEXT("Direct skylight retained in the baked profile."));
static TAutoConsoleVariable<float> BounceShare(TEXT("primal.Baked.Bounce"),.014f,TEXT("Irradiance scale relative to the selected sky."));

float APrimalForest::BakedSkylight(float Sky,float Daylight)
{
    if (!FApp::CanEverRender() || !FParse::Param(FCommandLine::Get(),TEXT("BakedForest"))) return Sky;
    if (!CheckedIrradiance)
    {
        CheckedIrradiance=true;
        TArray<UStaticMeshComponent*> Parts;
        GetComponents(Parts);
        TMap<UMaterialInterface*,UMaterialInstanceDynamic*> Mapped;
        bool Floor=false;
        // Check the full set before making a change. A map without a bake
        // stays on its existing dynamic lighting, including reflections.
        for (auto* Part:Parts)
        {
            UMaterialInterface* Source=Part->GetMaterial(0);
            if (!Source || !ForestLight::Receives(Source->GetFName()) || Mapped.Contains(Source)) continue;
            const FString Name=TEXT("Baked_")+Source->GetName();
            const FString Path=TEXT("/Game/Primal/Efficiency/")+Name;
            auto* Material=FPackageName::DoesPackageExist(Path)?
                LoadObject<UMaterialInterface>(nullptr,*(Path+TEXT(".")+Name)):nullptr;
            if (!Material)
            {
                UE_LOG(LogTemp,Warning,TEXT("FOREST no light bake for %s, keeping Lumen"),*Source->GetName());
                return Sky;
            }
            Mapped.Add(Source,UMaterialInstanceDynamic::Create(Material,this));
            Floor|=Source->GetFName()==TEXT("M_ForestFloor");
        }
        if (!Floor) return Sky;
        int Bound=0;
        for (auto* Part:Parts)
        {
            UMaterialInterface* Source=Part->GetMaterial(0);
            if (auto* Replacement=Mapped.FindRef(Source))
            {
                Part->SetMaterial(0,Replacement);
                ++Bound;
            }
        }
        for (const auto& Pair:Mapped) Receivers.Add(Pair.Value);
        UE_LOG(LogTemp,Display,TEXT("FOREST baked lighting materials=%d components=%d"),Receivers.Num(),Bound);
    }
    // Separate the bounce from direct sun and the moving water. Scale the
    // baked transfer with the selected sky when changing weather.
    float Gain=BounceShare.GetValueOnGameThread();
#if !UE_BUILD_SHIPPING
    FParse::Value(FCommandLine::Get(),TEXT("CanopyGain="),Gain);
#endif
    for (auto& Receiver:Receivers) Receiver->SetScalarParameterValue(TEXT("CanopyEnergy"),Daylight*Sky*Gain);
    return UsesBakedSky()?Sky*SkyShare.GetValueOnGameThread():Sky;
}
