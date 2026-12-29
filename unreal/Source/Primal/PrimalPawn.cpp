#include "PrimalPawn.h"
#include "PrimalTroop.h"
#include "PrimalCoat.h"
#include "PrimalForest.h"
#include "PrimalHair.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/InputComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/Canvas.h"
#include "UnrealClient.h"
#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"
#include "Scalability.h"
#include "DynamicRHI.h"
#include "RHIStats.h"
#include "GameFramework/GameUserSettings.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"
#include "Misc/App.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "RenderingThread.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialInstanceDynamic.h"

void FPrimalLook::Parse(const TCHAR* Text)
{
    const TPair<const TCHAR*,float*> Fields[]={
        {TEXT("SunPitch="),&SunPitch},{TEXT("SunYaw="),&SunYaw},{TEXT("Sun="),&Sun},{TEXT("SunSize="),&SunSize},
        {TEXT("SunG="),&SunG},{TEXT("SunB="),&SunB},{TEXT("Shafts="),&Shafts},{TEXT("Sky="),&Sky},{TEXT("Fill="),&Fill},
        {TEXT("Fog="),&Fog},{TEXT("FogStart="),&FogStart},{TEXT("FogR="),&FogR},{TEXT("FogG="),&FogG},{TEXT("FogB="),&FogB},
        {TEXT("Falloff="),&Falloff},{TEXT("AirStart="),&AirStart},{TEXT("Air="),&Air},{TEXT("Glow="),&Glow},
        {TEXT("Exposure="),&Exposure},{TEXT("Aerial="),&Aerial},{TEXT("Saturation="),&Saturation},{TEXT("Contrast="),&Contrast},{TEXT("Toe="),&Toe},
        {TEXT("Bloom="),&Bloom},{TEXT("Vignette="),&Vignette},{TEXT("Occlusion="),&Occlusion},{TEXT("Sharp="),&Sharp},{TEXT("Highlights="),&Highlights},{TEXT("Coat="),&Coat},{TEXT("CoatBounce="),&CoatBounce},{TEXT("Soil="),&Soil},
        {TEXT("Stop="),&Stop},{TEXT("Blur="),&Blur},{TEXT("Grain="),&Grain},{TEXT("Fringe="),&Fringe},
        {TEXT("Split="),&Split},{TEXT("Halo="),&Halo},{TEXT("Slope="),&Slope},{TEXT("Shoulder="),&Shoulder},
        {TEXT("Sway="),&Sway},{TEXT("Spray="),&Spray},{TEXT("Rain="),&Rain},
        {TEXT("DomeR="),&DomeR},{TEXT("DomeG="),&DomeG},{TEXT("DomeB="),&DomeB},{TEXT("Shadows="),&Shadows},{TEXT("Lift="),&Lift}};
    for (const auto& Field:Fields) FParse::Value(Text,Field.Key,*Field.Value);
}

const TCHAR* FPrimalLook::Name(int Look)
{
    static const TCHAR* Names[Count]={TEXT("Natural"),TEXT("Documentary"),TEXT("Film"),TEXT("Misty dawn"),TEXT("Rain")};
    return Names[FMath::Clamp(Look,0,Count-1)];
}

FPrimalLook FPrimalLook::Preset(int Look)
{
    FPrimalLook L;
    if (Look<=0 || Look>=Count) return L;
    // Documentary: a fast lens held on the animal, with the shutter, grain
    // and glow of a broadcast camera. The light in the forest is unchanged.
    L.Stop=1.8f; L.Blur=.16f; L.Grain=.16f; L.Vignette=.34f; L.Bloom=.42f; L.Halo=.55f; L.Spray=1;
    L.Split=2.6f; L.Contrast=1.09f; L.Saturation=1.02f; L.Shadows=.82f;
    if (Look==1)
    {
        L.Stop=1.2f; L.Vignette=.42f; L.Split=3.4f; L.Contrast=1.13f; L.Saturation=1.08f; L.Exposure=4;
    }
    else if (Look==2)
    {
        // Film: wider open and denser. The deep shade goes dark, but the
        // black coat keeps its shape.
        L.Stop=1.25f; L.Blur=.28f; L.Grain=.32f; L.Vignette=.46f; L.Bloom=.58f; L.Halo=.95f; L.Fringe=.16f;
        L.Split=4.2f; L.Contrast=1.24f; L.Exposure=3.75f; L.Saturation=.86f; L.Toe=.50f; L.Shoulder=.32f; L.Highlights=.62f;
        L.Shadows=.74f; L.Lift=.002f;
    }
    else if (Look==3)
    {
        // Misty dawn: warm sun from the side through thick, dark mist. At this
        // angle it finds the gap in the crowns over the trail, so the beams
        // cross in front of the trunks and one of them reaches the animal.
        // Ten degrees further round, no sun reaches the trail at all.
        L.SunPitch=-30; L.SunYaw=-86; L.Sun=5.4f; L.SunSize=1.2f; L.SunG=.86f; L.SunB=.68f; L.Shafts=8;
        L.Sky=5.6f; L.Fill=.16f; L.DomeR=L.DomeG=.78f; L.DomeB=.84f;
        L.Fog=.040f; L.FogStart=700; L.FogR=.30f; L.FogG=.31f; L.FogB=.31f; L.Falloff=.34f;
        L.AirStart=350; L.Air=1.9f; L.Glow=.25f;
        L.Exposure=4.05f; L.Aerial=1.05f; L.Coat=26; L.Bloom=.50f; L.Halo=.8f; L.Split=1.4f; L.Shadows=.76f; L.Contrast=1.06f;
    }
    else if (Look==4)
    {
        // Rain: light from the whole sky and hardly any from the sun.
        L.SunPitch=-30; L.SunYaw=-122; L.Sun=2.2f; L.SunSize=20; L.SunG=.98f; L.SunB=.98f; L.Shafts=.4f;
        L.Sky=13; L.Fill=.32f; L.DomeR=3.7f; L.DomeG=2.7f; L.DomeB=1.75f;
        L.Fog=.026f; L.FogStart=900; L.FogR=.46f; L.FogG=.53f; L.FogB=.52f; L.Falloff=.36f;
        L.AirStart=300; L.Air=1.1f; L.Glow=.3f; L.Rain=1;
        L.Exposure=4; L.Aerial=1.2f; L.Bloom=.30f; L.Halo=.2f; L.Split=1.6f; L.Saturation=.92f; L.Contrast=1.2f;
    }
    return L;
}

void FPrimalLook::Light(UWorld* World,float Unit) const
{
    for (TActorIterator<ADirectionalLight> It(World);It;++It)
    {
        auto* Lamp=CastChecked<UDirectionalLightComponent>(It->GetLightComponent());
        // The fill has no shadows. Keep it off the animal, whose black coat
        // should only be shaped by the sun, the sky and the canopy opening.
        Lamp->SetLightingChannels(true,!!Lamp->CastShadows,false);
        // Only one directional light can reach translucent dust and water.
        Lamp->SetForwardShadingPriority(Lamp->CastShadows?1:0);
        if (!Lamp->CastShadows) { Lamp->SetIntensity(Fill*Unit); continue; }
        It->SetActorRotation(FRotator(SunPitch,SunYaw,0));
        Lamp->SetIntensity(Sun*Unit);
        Lamp->SetLightSourceAngle(SunSize);
        Lamp->SetLightColor(FLinearColor(1,SunG,SunB));
        Lamp->SetVolumetricScatteringIntensity(Shafts);
    }
    for (TActorIterator<AExponentialHeightFog> It(World);It;++It)
    {
        auto* Mist=It->GetComponent();
        Mist->SetFogDensity(Fog);
        Mist->SetStartDistance(FogStart);
        Mist->SetFogHeightFalloff(Falloff);
        Mist->SetFogInscatteringColor(FLinearColor(FogR,FogG,FogB)*Unit);
        // Air under a canopy is lit through leaves, so sunbeams are not brown.
        Mist->SetVolumetricFogAlbedo(FColor(214,240,222));
        Mist->SetVolumetricFogStartDistance(AirStart);
        Mist->SetVolumetricFogNearFadeInDistance(AirStart*1.3f);
        Mist->SetVolumetricFogExtinctionScale(Air);
        Mist->SetVolumetricFogScatteringDistribution(Glow);
    }
    for (TActorIterator<ASkyLight> It(World);It;++It)
    {
        It->GetLightComponent()->SetIntensity(Sky);
        It->GetLightComponent()->RecaptureSky();
    }
}

APrimalMode::APrimalMode()
{
    DefaultPawnClass=APrimalPawn::StaticClass();
    HUDClass=APrimalHUD::StaticClass();
}

APrimalPawn::APrimalPawn()
{
    PrimaryActorTick.bCanEverTick=true;
    Body=CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("Chimp"));
    RootComponent=Body;
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->SetLightingChannels(false,true,false);
    // A broad opening in the canopy gives dark guard hairs a soft highlight.
    // Keep it aligned to the sky as the animal turns, independent of camera
    // direction. This light only reaches the character.
    CanopyLight=CreateDefaultSubobject<URectLightComponent>(TEXT("CanopyOpening"));
    CanopyLight->SetupAttachment(Body);
    CanopyLight->SetAbsolute(true,true,true);
    CanopyLight->SetMobility(EComponentMobility::Movable);
    CanopyLight->SetCastShadows(false);
    CanopyLight->SetLightingChannels(false,true,false);
    CanopyLight->SetWorldRotation(FVector(-113,152,-234).Rotation());
    CanopyLight->SetSourceWidth(232.f);
    CanopyLight->SetSourceHeight(176.f);
    CanopyLight->SetAttenuationRadius(560.f);
    CanopyLight->SetLightColor(FLinearColor(.76f,.866f,1.));
    CanopyLight->SetIntensityUnits(ELightUnits::Lumens);
    CanopyLight->SetIntensity(Scene.Coat);
    CanopyLight->SetVolumetricScatteringIntensity(0.f);
    CanopyLight->SetIndirectLightingIntensity(0.f);
    SoilLight=CreateDefaultSubobject<UPointLightComponent>(TEXT("SoilBounce"));
    SoilLight->SetupAttachment(Body);
    SoilLight->SetAbsolute(true,true,true);
    SoilLight->SetMobility(EComponentMobility::Movable);
    SoilLight->SetCastShadows(false);
    SoilLight->SetLightingChannels(false,true,false);
    SoilLight->SetAttenuationRadius(420.f);
    SoilLight->SetSourceRadius(70.f);
    SoilLight->SetSpecularScale(.35f);
    SoilLight->SetLightColor(FLinearColor(1.f,.93f,.82f));
    SoilLight->SetIntensityUnits(ELightUnits::Lumens);
    SoilLight->SetVolumetricScatteringIntensity(0.f);
    SoilLight->SetIndirectLightingIntensity(0.f);
    View=CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
    View->SetupAttachment(Body);
    View->SetAbsolute(true,true,true);
    View->FieldOfView=78;
    View->bConstrainAspectRatio=false;
    auto& PP=View->PostProcessSettings;
    // Fix metering while the player crosses the patch. Changing focal
    // length or the depth-of-field aperture must not change exposure.
    PP.bOverride_AutoExposureMethod=true;
    PP.AutoExposureMethod=AEM_Manual;
    PP.bOverride_AutoExposureApplyPhysicalCameraExposure=true;
    PP.AutoExposureApplyPhysicalCameraExposure=false;
    PP.bOverride_AutoExposureBias=true;
    PP.AutoExposureBias=.73f;
    // Keep the hue separation of warm soil, cool shade and the black coat.
    PP.bOverride_ColorSaturation=true;
    PP.ColorSaturation=FVector4(1,1,1,1.02);
    PP.bOverride_ColorSaturationHighlights=true;
    PP.ColorSaturationHighlights=FVector4(1.,1.,1.,.92);
    PP.bOverride_ColorGainShadows=PP.bOverride_ColorGainHighlights=true;
    PP.bOverride_ColorContrast=true;
    PP.ColorContrast=FVector4(1,1,1,.987);
    PP.bOverride_FilmToe=true;
    PP.FilmToe=.42f;
    PP.bOverride_LocalExposureHighlightContrastScale=true;
    PP.LocalExposureHighlightContrastScale=1;
    PP.bOverride_LocalExposureShadowContrastScale=PP.bOverride_ColorOffsetShadows=true;
    PP.bOverride_AmbientOcclusionIntensity=true;
    PP.AmbientOcclusionIntensity=1.04f;
    PP.bOverride_AmbientOcclusionRadiusInWS=true;
    PP.AmbientOcclusionRadiusInWS=true;
    PP.bOverride_AmbientOcclusionRadius=true;
    PP.AmbientOcclusionRadius=57.f;
    PP.bOverride_Sharpen=true;
    PP.Sharpen=.19f;
    PP.bOverride_SceneFringeIntensity=true;
    PP.SceneFringeIntensity=0.f;
    PP.bOverride_VignetteIntensity=true;
    PP.VignetteIntensity=.16f;
    PP.bOverride_BloomIntensity=true;
    PP.BloomIntensity=.09f;
    // The wide lobes carry the glow that a look can tint.
    PP.bOverride_Bloom3Tint=PP.bOverride_Bloom4Tint=PP.bOverride_Bloom5Tint=true;
    PP.bOverride_FilmSlope=PP.bOverride_FilmShoulder=true;
    PP.bOverride_FilmGrainIntensity=true;
    PP.bOverride_ChromaticAberrationStartOffset=true;
    PP.ChromaticAberrationStartOffset=.45f;
    // Measure the shutter against a fixed rate, so that the blur does not
    // grow when the game slows down.
    PP.bOverride_MotionBlurAmount=PP.bOverride_MotionBlurMax=PP.bOverride_MotionBlurTargetFPS=true;
    PP.MotionBlurMax=3.2f;
    PP.MotionBlurTargetFPS=30;
}

void APrimalPawn::BeginPlay()
{
    Super::BeginPlay();
    if (TroopMember) { SetActorTickEnabled(false); return; }
    for (TActorIterator<APrimalForest> It(GetWorld());It;++It) { Valley=*It; break; }
    if (!Valley || !Valley->Chimp || Valley->Heights.Num()!=257*257 || Valley->Water.Num()!=256*256 || Valley->Flight.Num()<4)
    {
        UE_LOG(LogTemp,Error,TEXT("Primal requires the imported RiverValley level."));
        SetActorTickEnabled(false);
        return;
    }
    Valley->IndexTrees();
    Valley->IndexRocks();
    const float SunScale=FMath::Exp2(Valley->DaylightStops);
    const TCHAR* Args=FCommandLine::Get();
    Review=FParse::Param(Args,TEXT("PrimalReview"));
    // Baked by Build.ps1 Camera. Without them the picture is only plainer.
    auto Load=[](const TCHAR* Name)
    {
        return LoadObject<UMaterialInterface>(nullptr,*FString::Printf(TEXT("/Game/Primal/Camera/%s.%s"),Name,Name),nullptr,LOAD_NoWarn|LOAD_Quiet);
    };
    SwayPattern=Load(TEXT("M_Sway"));
    if (auto* Glass=Load(TEXT("M_Lens"))) Lens=UMaterialInstanceDynamic::Create(Glass,this);
    UE_LOG(LogTemp,Display,TEXT("PRIMAL camera materials sway=%d lens=%d"),int(SwayPattern!=nullptr),int(Lens!=nullptr));
    LookIndex=Review?0:1;
    if (!GIsEditor)
        if (auto* Settings=GEngine->GetGameUserSettings())
            if (Settings->GetFrameRateLimit()>0) PlayLimit=FMath::RoundToInt(Settings->GetFrameRateLimit());
    if (!Review) LoadSettings();
    FParse::Value(Args,TEXT("Look="),LookIndex);
    LookIndex=FMath::Clamp(LookIndex,0,FPrimalLook::Count-1);
    Scene=FPrimalLook::Preset(LookIndex);
    Scene.Parse(Args);
    ApplyLook();
    int Choice=FParse::Param(Args,TEXT("JuvenileChimp"))?2:FParse::Param(Args,TEXT("FemaleChimp"))?1:0;
    if (FParse::Param(Args,TEXT("ProceduralChimp"))) SelectChimp(-2);
    else if (FParse::Param(Args,TEXT("LegacyChimp")) || !SelectChimp(Choice)) SelectChimp(-1);
    float SkyFlux=0;
    if (Review && FParse::Value(Args,TEXT("SkyFlux="),SkyFlux))
        CanopyLight->SetIntensity(FMath::Max(0.f,SkyFlux)*SunScale);
    if (FParse::Param(Args,TEXT("CinematicForest"))) Graphics=EPrimalGraphics::Cinematic;
    // Play PRIMAL.bat passes this. What the player saved in the menu comes first,
    // but scripted runs need it to hold.
    else if (int Saved=0; FParse::Param(Args,TEXT("HighForest")) && (Review || FApp::IsUnattended()
        || !GConfig->GetInt(TEXT("Primal.Settings"),TEXT("Graphics"),Saved,GGameUserSettingsIni))) Graphics=EPrimalGraphics::High;
    if (!GIsEditor) ApplyRendering();
    // Keep uncapped rendering opt-in on machines without a configured limit.
    // Leave editor viewports and scripted benchmarks alone.
    if (!GIsEditor && (!Review || FParse::Param(Args,TEXT("PlayLimit"))))
    {
        if (!FParse::Param(Args,TEXT("Uncapped"))) GEngine->SetMaxFPS(PlayLimit);
        else PlayLimit=0;
        UE_LOG(LogTemp,Display,TEXT("PRIMAL gameplay limit %d"),PlayLimit);
    }
    ResetPlayer();
    OpenInterface();
    if (!Review && FParse::Param(Args,TEXT("FigStart"))) FigPortrait();
    else if (!Review && !FParse::Param(Args,TEXT("SkipTitle"))) ShowTitle();
    Troop=FPrimalTroop::Start(*this);
    UE_LOG(LogTemp,Display,TEXT("PRIMAL READY seed=%d bones=%d trunks=%d"),Valley->Seed,Pose.Num(),Valley->Trees.Num());
}

// The average brightness of M_Sway and the size of its tile in cm.
constexpr float SwayMean=.69f, SwayTile=2000.f;

void APrimalPawn::ApplyLook()
{
    const float Unit=FMath::Exp2(Valley->DaylightStops);
    Scene.Light(GetWorld(),Unit);
    const bool Sway=SwayPattern && Scene.Sway>0;
    if (SwayPattern)
        for (TActorIterator<ADirectionalLight> It(GetWorld());It;++It)
        {
            auto* Lamp=It->GetLightComponent();
            if (!Lamp->CastShadows) continue;
            Lamp->SetLightFunctionMaterial(Sway?SwayPattern.Get():nullptr);
            Lamp->SetLightFunctionScale(FVector(SwayTile));
            if (Sway) Lamp->SetIntensity(Scene.Sun*Unit/SwayMean);
        }
    // The sky takes its light from the sun. Keep it out of that correction.
    for (TActorIterator<ASkyAtmosphere> It(GetWorld());It;++It)
        It->GetComponent()->SetSkyLuminanceFactor(FLinearColor(Scene.DomeR,Scene.DomeG,Scene.DomeB)*(Sway?SwayMean:1.f));
    if (Valley->Interaction && Valley->Interaction->GetParameterId(TEXT("Storm")).IsValid())
        UKismetMaterialLibrary::SetVectorParameterValue(this,Valley->Interaction,TEXT("Storm"),FLinearColor(Scene.Rain,0,0,0));
    if (Scene.Rain>0 && !Shower)
        if (auto* Streaks=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Primal/Camera/SM_Rain.SM_Rain"),nullptr,LOAD_NoWarn|LOAD_Quiet))
        {
            Shower=NewObject<UStaticMeshComponent>(this,TEXT("Shower"));
            Shower->SetMobility(EComponentMobility::Movable);
            Shower->SetAbsolute(true,true,true);
            Shower->SetupAttachment(Body);
            Shower->SetStaticMesh(Streaks);
            Shower->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            // The mesh lies at the world origin and is drawn at the camera.
            Shower->SetBoundsScale(150.f);
            Shower->SetCastShadow(false);
            Shower->bAffectDistanceFieldLighting=false;
            Shower->bAffectDynamicIndirectLighting=false;
            Shower->bVisibleInRayTracing=false;
            Shower->RegisterComponent();
            Shower->SetWorldTransform(FTransform::Identity);
        }
    if (Shower) Shower->SetVisibility(Scene.Rain>0);
    CanopyLight->SetIntensity(Scene.Coat*Unit);
    SoilLight->SetIntensity(Scene.Soil*Unit);
    Body->SetCustomPrimitiveDataFloat(PrimalCoat::LightScaleIndex,Scene.CoatBounce*Unit);
    auto& PP=View->PostProcessSettings;
    PP.AutoExposureBias=Scene.Exposure-Valley->DaylightStops;
    PP.ColorSaturation=FVector4(1,1,1,Scene.Saturation);
    PP.ColorContrast=FVector4(1,1,1,Scene.Contrast);
    PP.FilmToe=Scene.Toe;
    PP.LocalExposureHighlightContrastScale=Scene.Highlights;
    PP.LocalExposureShadowContrastScale=Scene.Shadows;
    PP.ColorOffsetShadows=FVector4(.9*Scene.Lift,Scene.Lift,1.25*Scene.Lift,0);
    PP.BloomIntensity=Scene.Bloom;
    PP.VignetteIntensity=Scene.Vignette;
    PP.Sharpen=Scene.Sharp;
    PP.AmbientOcclusionIntensity=Scene.Occlusion;
    // Cool shade against warm sun keeps the hue separation of soil and coat.
    PP.ColorGainShadows=FVector4(1.-.020*Scene.Split,1.+.011*Scene.Split,1.+.038*Scene.Split,1);
    PP.ColorGainHighlights=FVector4(1.+.021*Scene.Split,1.+.009*Scene.Split,1.-.016*Scene.Split,1);
    PP.FilmSlope=Scene.Slope;
    PP.FilmShoulder=Scene.Shoulder;
    PP.FilmGrainIntensity=Scene.Grain;
    PP.SceneFringeIntensity=Scene.Fringe;
    PP.MotionBlurAmount=UI.MotionBlur?Scene.Blur:0;
    const FPostProcessSettings Plain;
    const FLinearColor Amber=FMath::Lerp(FLinearColor::White,FLinearColor(1.42f,.90f,.58f),Scene.Halo);
    PP.Bloom3Tint=Plain.Bloom3Tint*Amber;
    PP.Bloom4Tint=Plain.Bloom4Tint*Amber;
    PP.Bloom5Tint=Plain.Bloom5Tint*Amber;
    FollowFocus();
}

void APrimalPawn::SetLook(int Look)
{
    const float Before=Scene.Exposure;
    LookIndex=Look;
    Scene=FPrimalLook::Preset(LookIndex);
    Scene.Parse(FCommandLine::Get());
    ApplyLook();
    LookShown=2.6;
    if (Photo)
    {
        PhotoStartExposure+=Scene.Exposure-Before;
        PhotoCamera();
    }
}

void APrimalPawn::WetLens(double Dt)
{
    const FVector Eye=View->GetComponentLocation();
    const double Level=Valley->River(Eye);
    LensUnder=Fly?0.:FMath::SmoothStep(-3.,4.,Level-Eye.Z);
    const double Wade=Valley->River(Pos)-Pos.Z;
    LensDrops=FMath::Max(0.,LensDrops-Dt/9.);
    if (LensUnder>.5) LensDrops=1;
    // Wading hard throws spray as far as a camera close behind.
    else if (!Fly && Wade>14 && Speed.Size2D()>170 && Boom<520) LensDrops=FMath::Max(LensDrops,FMath::Min(.42,LensDrops+Dt*.55));
    if (!Fly) LensDrops=FMath::Max(LensDrops,.17*Scene.Rain);
    if (!Lens) return;
    const double Drops=LensUnder>.99?0.:LensDrops*Scene.Spray;
    Lens->SetScalarParameterValue(TEXT("Drops"),Drops);
    Lens->SetScalarParameterValue(TEXT("Under"),LensUnder);
    Lens->SetScalarParameterValue(TEXT("Rise"),View->GetForwardVector().Z);
    // At weight zero the pass is skipped, so a dry lens costs nothing.
    View->AddOrUpdateBlendable(Lens.Get(),Drops>.002 || LensUnder>.002?1.f:0.f);
}

void APrimalPawn::FollowFocus()
{
    if (Photo) return;
    auto& PP=View->PostProcessSettings;
    const bool Soft=Scene.Stop>0;
    PP.bOverride_DepthOfFieldFocalDistance=PP.bOverride_DepthOfFieldFstop=Soft;
    PP.bOverride_DepthOfFieldSensorWidth=PP.bOverride_DepthOfFieldMinFstop=Soft;
    if (!Soft) return;
    const double Depth=FMath::Max(60.,(Focus-View->GetComponentLocation())|View->GetForwardVector());
    // A large sensor: from four metres back, the forest behind the animal is
    // clearly softer than the animal.
    PP.DepthOfFieldSensorWidth=65.f;
    PP.DepthOfFieldMinFstop=1.2f;
    // Stop down as the camera closes in. The forest keeps the same softness
    // and the animal stays sharp from hand to rump.
    PP.DepthOfFieldFstop=Scene.Stop*FMath::Max(1.,400./Depth);
    if (Troop && !Fly) PP.DepthOfFieldFstop=Troop->Aperture(PP.DepthOfFieldFstop);
    // The flythrough is all distance, so leave it sharp.
    PP.DepthOfFieldFocalDistance=Fly?0.f:Depth;
}

const TCHAR* APrimalPawn::GraphicsName() const
{
    if (Graphics==EPrimalGraphics::Cinematic) return TEXT("Cinematic");
    if (Graphics==EPrimalGraphics::High) return TEXT("High");
    return TEXT("Balanced");
}

void APrimalPawn::ApplyRendering()
{
    // Keep detail and texture resolution independent of indirect-light
    // sampling, shadow page density and TSR's internal resolution.
    const bool Cinematic=Graphics==EPrimalGraphics::Cinematic;
    const bool High=Graphics==EPrimalGraphics::High;
    auto Quality=Scalability::GetQualityLevels();
    Quality.AntiAliasingQuality=Cinematic?3:2;
    Quality.GlobalIlluminationQuality=Cinematic?3:2;
    Quality.ShadowQuality=Cinematic?3:2;
    Quality.ReflectionQuality=Cinematic?3:2;
    Quality.ResolutionQuality=Cinematic?100.f:High?88.f:76.f;
    Scalability::SetQualityLevels(Quality);
    // Match the priority of the quality groups so they can reset these
    // values on the next switch. Respect higher-priority console overrides.
    auto Set=[](const TCHAR* Key,float Value)
    {
        if (auto* C=IConsoleManager::Get().FindConsoleVariable(Key))
        {
            C->Set(Value,ECVF_SetByScalability);
            return C->GetFloat();
        }
        return -1.f;
    };
    const float Screen=Set(TEXT("r.ScreenPercentage"),Quality.ResolutionQuality);
    // Leave enough headroom for VSM, Nanite, the acceleration structures
    // and TSR history. Respect console overrides and lower-memory cards.
    FTextureMemoryStats Memory;
    if (GDynamicRHI) RHIGetTextureMemoryStats(Memory);
    const int64 VRAM=Memory.DedicatedVideoMemory/(1024*1024);
    if (VRAM>=5500)
    {
        const int Budget=FMath::Min(Cinematic?3072:High?2560:2048,int(VRAM/4));
        const float Pool=Set(TEXT("r.Streaming.PoolSize"),float(Budget));
        UE_LOG(LogTemp,Display,TEXT("PRIMAL dedicated %lld MiB, texture budget %.0f MiB"),VRAM,Pool);
    }
    // Moving through overlapping crowns is dominated by redrawing shadow
    // pages. Keep the leaf geometry and ease the page density instead.
    const float Bias=Set(TEXT("r.Shadow.Virtual.ResolutionLodBiasDirectional"),Cinematic?-.10f:High?.25f:.55f);
    Set(TEXT("r.Shadow.Virtual.SMRT.RayCountDirectional"),Cinematic?8:4);
    Set(TEXT("r.Shadow.Virtual.SMRT.SamplesPerRayDirectional"),Cinematic?4:High?3:2);
    // Let the card rebuild the animals for its rays while it does other work.
    Set(TEXT("r.RayTracing.AsyncBuild"),1);
    const float Fog=Set(TEXT("r.VolumetricFog.GridPixelSize"),Cinematic?10:High?12:16);
    // The follow camera blurs a distant forest without bright points in it, so
    // the sprites are only worth their time on Cinematic. With fewer rings or
    // no recombine pass, bark gets speckles and plants get a halo.
    Set(TEXT("r.DOF.Gather.RingCount"),4);
    Set(TEXT("r.DOF.Gather.AccumulatorQuality"),Cinematic?1:0);
    Set(TEXT("r.DOF.Gather.PostfilterMethod"),Cinematic?1:2);
    Set(TEXT("r.DOF.Scatter.ForegroundCompositing"),Cinematic?1:0);
    Set(TEXT("r.DOF.Scatter.BackgroundCompositing"),Cinematic?2:0);
    Set(TEXT("r.DOF.Recombine.Quality"),1);
    Set(TEXT("r.DOF.TemporalAAQuality"),Cinematic?1:0);
    // Limit history supersampling separately from the render resolution.
    Set(TEXT("r.TSR.History.ScreenPercentage"),Cinematic?125:100);
    Set(TEXT("r.Lumen.ScreenProbeGather.TwoSidedFoliageBackfaceDiffuse"),1);
    // Reserve reflection rays for smooth surfaces such as water and eyes.
    Set(TEXT("r.Lumen.Reflections.MaxRoughnessToTrace"),.28f);
    Set(TEXT("r.Lumen.Reflections.MaxRoughnessToTraceForFoliage"),.20f);
    View->PostProcessSettings.bOverride_ReflectionMethod=true;
    View->PostProcessSettings.ReflectionMethod=Graphics==EPrimalGraphics::Balanced?EReflectionMethod::ScreenSpace:EReflectionMethod::Lumen;
    UE_LOG(LogTemp,Display,TEXT("PRIMAL rendering %s, TSR %.0f%%, shadow bias %.2f, fog grid %.0f"),
        GraphicsName(),Screen,Bias,Fog);
}

bool APrimalPawn::SelectChimp(int Choice)
{
    const TCHAR* Names[]={TEXT("Western/SK_male"),TEXT("Western/SK_female"),TEXT("Western/SK_juvenile")};
    if (Choice>=int(UE_ARRAY_COUNT(Names))) return false;
    USkeletalMesh* Selected=Valley->Chimp;
    if (Choice>=-1)
    {
        const FString Path=FString(TEXT("/Game/Primal/Character/"))+(Choice<0?TEXT("SK_Adult"):Names[Choice]);
        USkeletalMesh* Mesh=FPackageName::DoesPackageExist(Path)?
            LoadObject<USkeletalMesh>(nullptr,*(Path+TEXT(".")+FPackageName::GetShortName(Path))):nullptr;
        if (!Mesh && Choice>=0) return false;
        if (Mesh) Selected=Mesh;
    }
    if (!TroopMember) Valley->Chimp=Selected;
    ChimpIndex=Choice;
    BodyScale=Choice==2?.60:Choice==1?.92:1.;
    UE_LOG(LogTemp,Display,TEXT("PRIMAL character %s"),*Selected->GetName());
    Body->SetSkinnedAssetAndUpdate(Selected);
    FullMesh=Selected;
    LightMesh=nullptr;
    Body->SetCustomPrimitiveDataFloat(PrimalCoat::LightScaleIndex,Scene.CoatBounce*FMath::Exp2(Valley->DaylightStops));
    SetActorScale3D(FVector(BodyScale));
    Id.Reset();
    Bind.Reset();
    FingerPads.Reset();
    ToePads.Reset();
    BodyCompression=0;
    WasGrounded=false;
    // A character switch changes both the reach and the local space of the holds.
    WasClimbing=false;
    ClimbTransition=0;
    SupportShift=FVector::ZeroVector;
    for (int I=0;I<4;++I)
    {
        Planted[I]=false;
    }
    const auto& Ref=Selected->GetRefSkeleton();
    Pose.Init(FTransform::Identity,Ref.GetNum());
    for (int I=0;I<Ref.GetNum();++I)
    {
        Id.Add(Ref.GetBoneName(I),I);
        int Parent=Ref.GetParentIndex(I);
        Bind.Add(Ref.GetRefBonePose()[I].GetTranslation()+(Parent<0?FVector::ZeroVector:Bind[Parent]));
    }
    CoatBones.Reset();
    if (Western())
    {
        for (const auto& Site:PrimalCoat::Sites)
            CoatBones.Add(Id.FindChecked(Site.Joint));
        for (const USkeletalMeshSocket* Socket:Selected->GetMeshOnlySocketList())
            if (Socket && Socket->SocketName.ToString().EndsWith(TEXT("_pad")))
            {
                auto& Pads=Socket->BoneName.ToString().Contains(TEXT("_rear"))?ToePads:FingerPads;
                Pads.Add(Id.FindChecked(Socket->BoneName),Socket->RelativeLocation);
            }
    }
    ResetCoat();
    ResetMuscles();
    DressMuscles();
    return true;
}

static void LeaveHairOut(USkeletalMesh* Mesh);

void APrimalPawn::FindLight()
{
    const FString Path=FullMesh->GetPackage()->GetName()+TEXT("_light");
    if (FPackageName::DoesPackageExist(Path))
        LightMesh=LoadObject<USkeletalMesh>(nullptr,*(Path+TEXT(".")+FPackageName::GetShortName(Path)));
    // A light mesh of an older export would twist the animal.
    if (LightMesh && LightMesh->GetRefSkeleton().GetNum()!=FullMesh->GetRefSkeleton().GetNum()) LightMesh=nullptr;
    if (FApp::CanEverRender()) LeaveHairOut(LightMesh);
    UE_LOG(LogTemp,Display,TEXT("PRIMAL lighter mesh of %s: %s"),*FullMesh->GetName(),LightMesh?TEXT("yes"):TEXT("no"));
}

void APrimalPawn::DrawLight(bool Light)
{
    USkeletalMesh* Wanted=Light && LightMesh?LightMesh:FullMesh;
    if (!Wanted || Body->GetSkinnedAsset()==Wanted) return;
    // The materials with their muscles, and the wet patches, stay on the
    // component. Only the pose has to be put back.
    TArray<FTransform> Kept=Body->BoneSpaceTransforms;
    Body->SetSkinnedAssetAndUpdate(Wanted);
    if (Kept.Num()==Wanted->GetRefSkeleton().GetNum()) Body->BoneSpaceTransforms=MoveTemp(Kept);
    Body->MarkRefreshTransformDirty();
}

void APrimalPawn::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    Input->BindKey(EKeys::Escape,IE_Pressed,this,&APrimalPawn::ToggleMenu);
    Input->BindKey(EKeys::P,IE_Pressed,this,&APrimalPawn::ToggleMenu);
}

double APrimalPawn::SeenFrom(const UCameraComponent& Eye) const
{
    const double Magnify=FMath::Tan(FMath::DegreesToRadians(39.))/FMath::Tan(FMath::DegreesToRadians(.5*Eye.FieldOfView));
    return (FVector::Dist(Eye.GetComponentLocation(),Pos)-60.*BodyScale)/Magnify;
}

static TAutoConsoleVariable<int32> StrandRule(TEXT("primal.Strands"),1,
    TEXT("Single hairs on the player's chimp. 0: never, 1: with a dry coat close to the camera, 2: always."));
static TAutoConsoleVariable<float> StrandReach(TEXT("primal.StrandReach"),420.f,
    TEXT("How close the camera must be for them, in cm at the lens of play."));

void APrimalPawn::ShowCards(bool On)
{
    // The fourth part of the imported chimps. See Chimp() in the bake.
    constexpr int Slot=3;
    const auto* Mesh=Cast<USkeletalMesh>(Body->GetSkinnedAsset());
    const auto* Data=Mesh?Mesh->GetResourceForRendering():nullptr;
    const int Section=Data?Data->LODRenderData[0].RenderSections.IndexOfByPredicate([](const auto& P){ return P.MaterialIndex==Slot; }):INDEX_NONE;
    if (Section!=INDEX_NONE) Body->ShowMaterialSection(Slot,Section,On,0);
}

void APrimalPawn::ShowStrands()
{
    if (!Follicles || !Follicles->Ready()) return;
    const int Rule=StrandRule.GetValueOnGameThread();
    const bool Now=StrandFrames>0;
    // Two limits, so that they don't switch to and fro on the line. Water only
    // shows on the cards.
    const float Wet=Moisture.Num()?FMath::Max(Moisture):0.f;
    const bool On=Rule>1 || (Rule==1 && Wet<(Now?.12f:.02f)
        && SeenFrom(*View)<StrandReach.GetValueOnGameThread()*(Now?1.12:1.));
    if (!On && !Now) return;
    if (On!=Now) Follicles->Show(On);
    StrandFrames=On?StrandFrames+1:0;
    // The cards stay until the hairs have reached the graphics card.
    if (StrandFrames==12 || !On) ShowCards(!On);
}

void APrimalPawn::FigPortrait()
{
    if (Photo) TogglePhoto();
    Menu=false;
    ResetPlayer();
    Clock=0.;
    Pos=Valley->Spawn+FVector(405,208,0);
    Pos.Z=Valley->HeightAt(Pos);
    Heading=-148.;
    for (bool& Contact:Planted) Contact=false;
    for (int J=0;J<60;++J) Advance(1./60,FVector::ZeroVector,false,false);
    Camera(1.);
    TogglePhoto();
    const FVector At=Valley->Spawn+FVector(-551,-22,113);
    PhotoPivot=Valley->Spawn+FVector(462,279,121);
    PhotoOrbit=(PhotoPivot-At).Rotation();
    PhotoDistance=(PhotoPivot-At).Size();
    PhotoLens=FMath::RadiansToDegrees(2.*FMath::Atan(18./85.));
    PhotoAperture=8.f;
    PhotoCamera();
}

void APrimalPawn::TogglePhoto()
{
    Photo=!Photo;
    auto& PP=View->PostProcessSettings;
    PP.bOverride_DepthOfFieldFocalDistance=Photo;
    PP.bOverride_DepthOfFieldFstop=Photo;
    PP.bOverride_DepthOfFieldSensorWidth=Photo;
    PP.bOverride_DepthOfFieldMinFstop=Photo;
    if (!Photo)
    {
        View->SetWorldLocationAndRotation(PhotoOrigin,PhotoStartRotation);
        View->FieldOfView=PhotoStartFov;
        PP.AutoExposureBias=PhotoStartExposure;
        FollowFocus();
        return;
    }
    PhotoStartExposure=PP.AutoExposureBias;
    PhotoExposureSteps=0;
    PhotoOrigin=View->GetComponentLocation();
    PhotoStartRotation=View->GetComponentRotation();
    PhotoStartFov=View->FieldOfView;
    PhotoPivot=Fly?PhotoOrigin+PhotoStartRotation.Vector()*3500:Focus;
    PhotoOrbit=(PhotoPivot-PhotoOrigin).Rotation();
    PhotoDistance=FVector::Distance(PhotoPivot,PhotoOrigin);
    PhotoLens=Fly?PhotoStartFov:55.;
    PhotoSharp=Fly;
    PhotoAperture=0.f;
    PhotoPan=PhotoHeight=PhotoTilt=PhotoYaw=0;
    PhotoCamera();
}

void APrimalPawn::PhotoCamera()
{
    const FVector Right=FRotator(0,PhotoOrbit.Yaw,0).RotateVector(FVector::RightVector);
    const FVector Target=PhotoPivot+Right*PhotoPan+FVector::UpVector*PhotoHeight;
    const FVector Direction=PhotoOrbit.Vector();
    double Distance=PhotoDistance;
    if (!Fly)
    {
        // Retract along the view ray before passing through a nearby trunk.
        TArray<int32> Candidates;
        Valley->Query(Target,Candidates);
        for (int I:Candidates)
        {
            const auto& T=Valley->Trees[I];
            const FVector D=Target-T.Base;
            const double A=Direction.SizeSquared2D(), B=D.X*Direction.X+D.Y*Direction.Y;
            const double Disc=B*B-A*(D.SizeSquared2D()-FMath::Square(T.Radius+16.));
            if (B<=0 || Disc<=0 || A<.0001) continue;
            const double Hit=(B-FMath::Sqrt(Disc))/A;
            const double Height=D.Z-Direction.Z*Hit;
            if (Hit>72 && Height>=0 && Height<T.Height)
                Distance=FMath::Min(Distance,Hit);
        }
    }
    FVector At=Target-Direction*Distance;
    At.Z=FMath::Max(At.Z,Valley->HeightAt(At)+16.);
    FRotator Aim=(Target-At).Rotation();
    Aim.Pitch=FMath::Clamp(Aim.Pitch+PhotoTilt,-89.,89.);
    Aim.Yaw+=PhotoYaw;
    View->SetWorldLocationAndRotation(At,Aim);
    View->FieldOfView=PhotoLens;
    FVector Local=Pose[Id.FindChecked(TEXT("head"))].GetLocation()+FVector(12,0,1);
    if (Western())
        Local=(Pose[Id.FindChecked(TEXT("l_eye"))].GetLocation()+Pose[Id.FindChecked(TEXT("r_eye"))].GetLocation())*.5;
    const FVector Head=GetActorTransform().TransformPosition(Local);
    auto& PP=View->PostProcessSettings;
    PP.AutoExposureBias=PhotoStartExposure+PhotoExposureSteps/3.f;
    PP.DepthOfFieldSensorWidth=36.f;
    PP.DepthOfFieldMinFstop=1.2f;
    // Stop down long lenses to keep the muzzle and brow in focus together.
    PP.DepthOfFieldFstop=PhotoAperture>0.f?PhotoAperture:PhotoLens<14.?8.f:PhotoLens<19.?5.6f:PhotoLens<32.?4.f:2.8f;
    const double FocusDepth=Fly?Distance:((Head-At)|View->GetForwardVector());
    PP.DepthOfFieldFocalDistance=PhotoSharp?0.f:FMath::Max(30.,FocusDepth);
    WetLens(0);
}

void APrimalPawn::SavePhoto()
{
    if (Photo && !FScreenshotRequest::IsScreenshotRequested())
        FScreenshotRequest::RequestScreenshot(TEXT("PrimalPhoto"),false,true);
}

void APrimalPawn::Tick(float Dt)
{
    Super::Tick(Dt);
    if (Troop) Troop->Detail();
    if (Troop && Troop->ReviewTick(Dt)) return;
    ShowStrands();
    KeepMuscles();
    if (Review)
    {
        CaptureReview();
        // -WithTroop, to film and to time the reviews with the others around.
        // The speed study moves them itself, by the same step every frame.
        static const bool Timing=FCString::Stristr(FCommandLine::Get(),TEXT("SpeedStudy="))!=nullptr;
        if (Troop && !Timing) Troop->Play(Dt);
        return;
    }
    auto* PC=Cast<APlayerController>(Controller);
    if (!PC) return;
    auto Press=[PC](FKey Key){ return PC->WasInputKeyJustPressed(Key); };
    auto Down=[PC](FKey Key){ return PC->IsInputKeyDown(Key); };
    static const bool Script=FParse::Param(FCommandLine::Get(),TEXT("InputStudy"));
    if (Script) InputStudy(PC);
    ReadPad(PC);
    if (Press(EKeys::Gamepad_Special_Right)) ToggleMenu();
    TickInterface(PC,Dt);
    static const bool Study=FParse::Param(FCommandLine::Get(),TEXT("MenuStudy"));
    if (Study) { MenuStudy(Dt); return; }
    if (Menu) { TickMenu(PC,Dt); return; }
    if (Press(EKeys::T) || Press(EKeys::Gamepad_FaceButton_Top) && !Photo || Press(EKeys::Gamepad_RightShoulder) && Photo) { SetLook((LookIndex+1)%FPrimalLook::Count); SaveSettings(); }
    const double Turn=.01*UI.MouseSpeed, Rise=UI.InvertMouse?-Turn:Turn;
    // Pushing the stick up raises the camera, which is what players expect of
    // it here. The mouse keeps its own direction and its own setting.
    // Fine near the centre and quick at the edge, in degrees for this frame.
    const FVector2D Glide=Gamepad.Look*Gamepad.Look.Size()*(.01*UI.StickSpeed*FMath::Min(.1f,Dt))*FVector2D(190,UI.InvertStick?120:-120);
    if (Press(EKeys::F6) || Press(EKeys::Gamepad_Special_Left) || Photo && Press(EKeys::Gamepad_FaceButton_Right)) { TogglePhoto(); return; }
    if (Photo)
    {
        float X,Y;
        PC->GetInputMouseDelta(X,Y);
        const double Scale=PhotoLens/68.;
        if (Down(EKeys::RightMouseButton) || Down(EKeys::Gamepad_LeftShoulder))
        {
            PhotoYaw=FRotator::NormalizeAxis(PhotoYaw+(X*.17*Turn+.5*Glide.X)*Scale);
            PhotoTilt=FMath::Clamp(PhotoTilt+(Y*.17*Rise+.5*Glide.Y)*Scale,-130.,130.);
        }
        else
        {
            PhotoOrbit.Yaw+=(X*.16*Turn+.6*Glide.X)*Scale;
            PhotoOrbit.Pitch=FMath::Clamp(PhotoOrbit.Pitch+(Y*.16*Rise+.6*Glide.Y)*Scale,-84.,85.);
        }
        PhotoExposureSteps=FMath::Clamp(PhotoExposureSteps+int(Press(EKeys::X)||Press(EKeys::Gamepad_DPad_Right))-int(Press(EKeys::Z)||Press(EKeys::Gamepad_DPad_Left)),-9,9);
        if (Press(EKeys::R) || Press(EKeys::Gamepad_RightThumbstick)) { PhotoYaw=PhotoTilt=PhotoPan=PhotoHeight=0; PhotoExposureSteps=0; }
        auto LensAngle=[](double Mm){ return FMath::RadiansToDegrees(2.*FMath::Atan(18./Mm)); };
        const double Scroll=int(Press(EKeys::MouseScrollDown))-int(Press(EKeys::MouseScrollUp))+
            12.*FMath::Min(.06f,Dt)*(int(Down(EKeys::Gamepad_DPad_Down))-int(Down(EKeys::Gamepad_DPad_Up)));
        PhotoLens=FMath::Clamp(PhotoLens+FMath::Min(3.,.066*PhotoLens)*Scroll,LensAngle(200.),94.);
        if (Press(EKeys::One)) PhotoLens=LensAngle(85.);
        if (Press(EKeys::Two)) PhotoLens=LensAngle(135.);
        if (Press(EKeys::Three)) PhotoLens=LensAngle(200.);
        if (Press(EKeys::V) || Press(EKeys::Gamepad_FaceButton_Top))
        {
            const float Current=View->PostProcessSettings.DepthOfFieldFstop;
            PhotoAperture=Current>=11.f?2.8f:Current>=8.f?11.f:Current>=5.6f?8.f:Current>=4.f?5.6f:4.f;
            PhotoSharp=false;
        }
        const double Travel=FMath::Min(.06f,Dt)*Scale*PhotoDistance;
        PhotoDistance=FMath::Clamp(PhotoDistance+Travel*(Down(EKeys::S)-Down(EKeys::W)-Gamepad.Move.Y),70.,Fly?8500.:1100.);
        PhotoHeight=FMath::Clamp(PhotoHeight+.42*Travel*(Down(EKeys::E)-Down(EKeys::Q)+Gamepad.Lift),-180.,Fly?5000.:550.);
        PhotoPan=FMath::Clamp(PhotoPan+.42*Travel*(Down(EKeys::D)-Down(EKeys::A)+Gamepad.Move.X),Fly?-4000.:-400.,Fly?4000.:400.);
        if (Press(EKeys::F) || Press(EKeys::Gamepad_FaceButton_Left)) PhotoSharp=!PhotoSharp;
        PhotoCamera();
        if (Press(EKeys::H) || Press(EKeys::Gamepad_LeftThumbstick)) UI.PhotoPanel=!UI.PhotoPanel;
        if (Press(EKeys::F7) || Press(EKeys::Gamepad_FaceButton_Bottom)) { SavePhoto(); UI.Saved=2; }
        return;
    }
    const bool TroopPad=Troop && !Fly && Down(EKeys::Gamepad_LeftShoulder);
    if (Press(EKeys::F9) || (!TroopPad && Press(EKeys::Gamepad_DPad_Left))) { Fly=!Fly; Time=0; }
    if (Press(EKeys::F11)) PC->ConsoleCommand(TEXT("fullscreen"));
    Dt=FMath::Min(.1f,Dt);
    LookShown-=Dt;
    if (!Fly)
    {
        float X,Y;
        PC->GetInputMouseDelta(X,Y);
        if (X || Y || !Glide.IsZero())
        {
            Yaw+=X*.18*Turn+Glide.X;
            Pitch=FMath::Clamp(Pitch-Y*.15*Rise-Glide.Y,-47.,69.);
            Delay=2;
        }
        if (Press(EKeys::MouseScrollUp)) Zoom=FMath::Max(155.,Zoom-40);
        if (Press(EKeys::MouseScrollDown)) Zoom=FMath::Min(780.,Zoom+40);
        const double Dolly=TroopPad?0.:420.*Dt*(int(Down(EKeys::Gamepad_DPad_Down))-int(Down(EKeys::Gamepad_DPad_Up)));
        if (Dolly!=0) Zoom=FMath::Clamp(Zoom+Dolly,155.,780.);
        // The length of the stick sets the pace. Keys are a full tilt, and
        // Ctrl eases them to a stroll.
        FVector Stick(Down(EKeys::W)-Down(EKeys::S),Down(EKeys::D)-Down(EKeys::A),0);
        if (Down(EKeys::LeftControl) || Down(EKeys::RightControl)) Stick=Stick.GetClampedToMaxSize(1)*.4;
        Stick=(Stick+FVector(Gamepad.Move.Y,Gamepad.Move.X,0)).GetClampedToMaxSize(1);
        const bool Run=Down(EKeys::LeftShift) || Down(EKeys::RightShift) || Down(EKeys::Gamepad_RightTrigger) || Gamepad.Run;
        const bool Leap=Press(EKeys::SpaceBar) || Press(EKeys::Gamepad_FaceButton_Bottom);
        const bool Grab=Press(EKeys::E) || Press(EKeys::Gamepad_FaceButton_Left);
        // Holding the jump key catches the next hold as well.
        const bool Hold=Down(EKeys::E) || Down(EKeys::Gamepad_FaceButton_Left) || Down(EKeys::SpaceBar) || Down(EKeys::Gamepad_FaceButton_Bottom);
        NestPress=Press(EKeys::F) || Press(EKeys::Gamepad_FaceButton_Right);
        int Steps=FMath::Max(1,FMath::CeilToInt(Dt*60));
        for (int I=0;I<Steps;++I)
            Advance(Dt/Steps,Stick,Run,I==0 && Leap,I==0 && Grab,Hold);
    }
    if (Troop) Troop->Play(Dt);
    Camera(Dt);
}

void APrimalPawn::ResetCoat()
{
    Moisture.Init(0.f,CoatBones.Num());
    for (int I=0;I<PrimalCoat::Count/3;++I)
        Body->SetCustomPrimitiveDataVector3(4*I,FVector::ZeroVector);
}

// The rays for soft light and dull reflections meet the body. Its long hairs are
// thinner than those rays can show, and cost more than the rest of the animal.
static void LeaveHairOut(USkeletalMesh* Mesh)
{
    auto* Data=Mesh?Mesh->GetResourceForRendering():nullptr;
    if (!Data) return;
    for (auto& Level:Data->LODRenderData)
        for (auto& Part:Level.RenderSections)
            if (Part.MaterialIndex==3 && (Part.bVisibleInRayTracing || Part.bCastShadow))
            {
                // The body casts the shadow. That of single hairs took .9 ms
                // for four chimps and can't be seen, not even up close.
                FlushRenderingCommands();
                Part.bVisibleInRayTracing=Part.bCastShadow=false;
            }
}

void APrimalPawn::DressMuscles()
{
    if (Western() && FApp::CanEverRender())
    {
        LeaveHairOut(FullMesh);
        Body->MarkRenderStateDirty();
        if (!TroopMember)
        {
            StrandFrames=0;
            ShowCards(true);
            if (!Follicles) Follicles=NewObject<UPrimalFollicles>(this,TEXT("Follicles"));
            Follicles->Grow(Body);
        }
    }
    // An earlier animal's materials would otherwise stay on this one.
    Body->EmptyOverrideMaterials();
    if (!Western() || !FApp::CanEverRender() || FParse::Param(FCommandLine::Get(),TEXT("NoMuscles"))) return;
    if (!MuscleTexture)
    {
        MuscleTexture=UTexture2D::CreateTransient(PrimalMuscle::Columns,PrimalMuscle::Rows,PF_A32B32G32R32F);
        MuscleTexture->SRGB=false;
        MuscleTexture->Filter=TF_Nearest;
        MuscleTexture->NeverStream=true;
        auto& Mip=MuscleTexture->GetPlatformData()->Mips[0];
        FMemory::Memzero(Mip.BulkData.Lock(LOCK_READ_WRITE),Mip.BulkData.GetBulkDataSize());
        Mip.BulkData.Unlock();
        MuscleTexture->UpdateResource();
    }
    for (int I=0;I<Body->GetNumMaterials();++I)
        if (auto* Coat=Body->CreateDynamicMaterialInstance(I))
            Coat->SetTextureParameterValue(TEXT("Muscles"),MuscleTexture);
}

void APrimalPawn::KeepMuscles()
{
    // Once a frame, before anything moves. In a pause both halves become equal.
    constexpr int Half=UE_ARRAY_COUNT(MuscleMap)/2;
    if (!FMemory::Memcmp(MuscleMap+Half,MuscleMap,Half*sizeof(float))) return;
    FMemory::Memcpy(MuscleMap+Half,MuscleMap,Half*sizeof(float));
    ShowMuscles();
}

void APrimalPawn::ShowMuscles()
{
    if (!MuscleTexture || !MuscleTexture->GetResource()) return;
    // The render thread reads its own copy, a few kilobytes.
    struct FUpload { FUpdateTextureRegion2D Region; float Map[UE_ARRAY_COUNT(MuscleMap)]; };
    auto* Upload=new FUpload{FUpdateTextureRegion2D(0,0,0,0,PrimalMuscle::Columns,PrimalMuscle::Rows),{}};
    FMemory::Memcpy(Upload->Map,MuscleMap,sizeof(MuscleMap));
    MuscleTexture->UpdateTextureRegions(0,1,&Upload->Region,PrimalMuscle::Columns*4*sizeof(float),4*sizeof(float),
        reinterpret_cast<uint8*>(Upload->Map),[Upload](uint8*,const FUpdateTextureRegion2D*){ delete Upload; });
    if (StrandFrames>0) Follicles->Follow(MuscleMap,Pose,GetActorQuat(),BodyScale);
}

void APrimalPawn::UpdateCoat(double Dt)
{
    if (CoatBones.IsEmpty()) return;
    const FTransform World=GetActorTransform();
    for (int Group=0;Group<PrimalCoat::Count;Group+=3)
    {
        bool Dirty=false;
        for (int I=Group;I<Group+3;++I)
        {
            const auto& Site=PrimalCoat::Sites[I];
            const FVector Point=World.TransformPosition(Pose[CoatBones[I]].TransformPosition(Site.Offset));
            const double Water=Valley->River(Point);
            const double Gap=(Water-Point.Z)/BodyScale;
            const float Soak=Gap<=-Site.Radius || Water<=Valley->HeightAt(Point) ? 0.f :
                float(FMath::SmoothStep(-Site.Radius,Site.Radius*.46,Gap));
            float& Amount=Moisture[I];
            if (Soak==0.f && Amount==0.f) continue;
            const float Old=Amount;
            // The coat takes up water on contact, then retains it on the
            // body as the limb rises clear. Drying is in simulation time.
            if (Soak>Old) Amount=FMath::Lerp(Old,Soak,float(1.-FMath::Exp(-17.*Dt)));
            else Amount=FMath::Max(Soak,Old-float(Dt*(.027+.034*Old)));
            Dirty|=FMath::RoundToInt(Old*255)!=FMath::RoundToInt(Amount*255);
        }
        if (Dirty)
        {
            const FVector Value(Moisture[Group],Moisture[Group+1],Moisture[Group+2]);
            Body->SetCustomPrimitiveDataVector3(4*(Group/3),Value);
        }
    }
}

void APrimalPawn::WaterTrail()
{
    // Let concentric wavelets expand from their original world-space
    // contact even after the swimmer has moved on. No render target.
    static const FName Names[]={TEXT("Wake0"),TEXT("Wake1"),TEXT("Wake2"),TEXT("Wake3")};
    if (!Valley->Interaction->GetParameterId(Names[0]).IsValid()) return;
    if (LastWake<0)
    {
        for (FName Name:Names)
            UKismetMaterialLibrary::SetVectorParameterValue(this,Valley->Interaction,Name,FLinearColor(0,0,-10,0));
        LastWake=0;
    }
    const float Now=GetWorld()->GetTimeSeconds();
    const double Depth=Valley->River(Pos)-Pos.Z;
    const double Travel=Speed.Size2D();
    if (Fly || Climbing() || Depth<1 || Depth>123 || Travel<18 ||
        Now-LastWake<FMath::Clamp(53./Travel,.20,.40)) return;
    const FVector Side=FVector::CrossProduct(FVector::UpVector,Speed.GetSafeNormal2D());
    const FVector At=Pos+Side*((WakeCount%2?17:-17)*BodyScale);
    const double Amplitude=FMath::Clamp(.27+Travel*.0029,.25,1.)*BodyScale;
    UKismetMaterialLibrary::SetVectorParameterValue(this,Valley->Interaction,Names[WakeCount%4],
        FLinearColor(At.X,At.Y,Now,Amplitude));
    LastWake=Now;
    ++WakeCount;
}

void APrimalPawn::Camera(double Dt)
{
    CanopyLight->SetWorldLocation(Pos+FVector(113,-152,234+85*BodyScale));
    // The ground that faces the viewer lights the side the viewer sees.
    const FVector Near=(View->GetComponentLocation()-Pos).GetSafeNormal2D();
    SoilLight->SetWorldLocation(Pos+Near*165.*BodyScale+FVector(0,0,28));
    // Ease up the exposure in deep shade as the chimp enters the branches.
    // Keep the aerial route at its usual exposure even when started mid-climb.
    const double Shade=Fly || ClimbBlend<.001?0.:ClimbBlend*FMath::SmoothStep(85.,590.,Pos.Z-Valley->HeightAt(Pos));
    // Above the treetops there is no shade to meter for.
    const FVector Eye=View->GetComponentLocation();
    const double Sunlit=Fly?1.:FMath::SmoothStep(2400.,4300.,Eye.Z-Valley->HeightAt(Eye));
    View->PostProcessSettings.AutoExposureBias=FMath::Lerp(Scene.Exposure+.38*Shade,double(Scene.Aerial),Sunlit)-Valley->DaylightStops;
    if (Valley->Interaction)
    {
        WaterTrail();
        NestClear=FMath::Clamp(NestClear+(NestAt==INDEX_NONE?-1.4:1.4)*Dt,0.,1.);
        UKismetMaterialLibrary::SetVectorParameterValue(this,Valley->Interaction,TEXT("Chimp"),
            // Plants bend away from it. The branches of its nest should not.
            FLinearColor(Pos.X,Pos.Y,Pos.Z+75.*FMath::SmoothStep(0.,1.,NestClear),Climbing()?1.f:0.f));
        // Soft local occlusion falls away as a limb leaves the terrain.
        static const FName Pads[]={"HandL","HandR","FootL","FootR"};
        if (Valley->Interaction->GetParameterId(Pads[0]).IsValid())
        {
            const FTransform Actor=GetActorTransform();
            for (int I=0;I<4;++I)
            {
                FVector Offset=ContactPoint(I,true);
                if (I>=2) Offset.X-=5.;
                const FVector Pad=Actor.TransformPosition(Pose[Id.FindChecked(Pads[I])].TransformPosition(Offset));
                float Radius=(I<2?16.f:23.f)*BodyScale;
                UKismetMaterialLibrary::SetVectorParameterValue(this,Valley->Interaction,Pads[I],
                    FLinearColor(Pad.X,Pad.Y,Pad.Z,1.f/(Radius*Radius)));
            }
        }
    }
    Time+=Dt;
    if (Fly)
    {
        auto& Path=Valley->Flight;
        double T=Time*30;
        int I=(int(T)*2)%Path.Num(), J=(I+2)%Path.Num();
        FVector At=FMath::Lerp(Path[I],Path[J],FMath::Frac(T));
        FVector Aim=FMath::Lerp(Path[I+1],Path[J+1],FMath::Frac(T));
        View->SetWorldLocationAndRotation(At,(Aim-At).Rotation());
        View->FieldOfView=83;
        FollowFocus();
        WetLens(Dt);
        return;
    }
    const FVector At=FollowPoint(Dt);
    View->SetWorldLocationAndRotation(At,(Focus-At).Rotation());
    const double Angle=Mode==EPrimalMotion::Sprint?74.:Climbing()?68.:Hanging()?FMath::Lerp(67.,76.,FMath::SmoothStep(150.,420.,Speed.Size())):63.;
    View->FieldOfView+=(Angle-View->FieldOfView)*(1-FMath::Exp(-6*Dt));
    FollowFocus();
    WetLens(Dt);
}

// Among the branches, leave out the twigs that all but touch the lens.
void APrimalPawn::CalcCamera(float Dt,FMinimalViewInfo& Out)
{
    Super::CalcCamera(Dt,Out);
    if (!Overhead.IsEmpty() && !Menu && !Photo && !Fly)
        Out.PerspectiveNearClipPlane=float(NearCut);
}

void APrimalHUD::DrawHUD()
{
    Super::DrawHUD();
    // The menus and the display are drawn by PrimalMenu.cpp. This is only the
    // tint under water for a level without the baked lens.
    auto* P=Cast<APrimalPawn>(GetOwningPawn());
    if (!P || !P->Valley || P->Photo || P->Review || P->Lens) return;
    const FVector At=P->View->GetComponentLocation();
    if (At.Z<P->Valley->River(At)) DrawRect(FLinearColor(.01f,.18f,.16f,.46f),0,0,Canvas->SizeX,Canvas->SizeY);
}
