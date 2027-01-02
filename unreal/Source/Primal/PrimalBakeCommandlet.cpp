#include "PrimalBakeCommandlet.h"

UPrimalBakeCommandlet::UPrimalBakeCommandlet()
{
    IsClient = IsServer = false;
    IsEditor = LogToConsole = true;
}

#if WITH_EDITOR
#include "PrimalForest.h"
#include "PrimalCoat.h"
#include "PrimalMuscleShapes.h"
#include "Factories/SoundFactory.h"
#include "HAL/FileManager.h"
#include "Sound/SoundWave.h"
#include "GroomAsset.h"
#include "GroomBindingAsset.h"
#include "HairAttributes.h"
#include "HairDescription.h"
#include "AssetCompilingManager.h"
#include "Animation/MorphTarget.h"
#include "Materials/MaterialExpressionHairAttributes.h"
#include "PCGComponent.h"
#include "PCGGraph.h"
#include "PCGNode.h"
#include "Elements/PCGCreatePoints.h"
#include "Elements/PCGTransformPoints.h"
#include "Elements/PCGStaticMeshSpawner.h"
#include "MeshSelectors/PCGMeshSelectorWeighted.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Engine/PostProcessVolume.h"
#include "PrimalPawn.h"
#include "Materials/MaterialExpressionVertexInterpolator.h"
#include "Materials/MaterialExpressionVertexTangentWS.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionPreSkinnedNormal.h"
#include "Materials/MaterialExpressionPreSkinnedPosition.h"
#include "FileHelpers.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "UObject/SavePackage.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "StaticMeshAttributes.h"
#include "MeshDescriptionBuilder.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/SkinnedAssetCommon.h"
#include "Animation/Skeleton.h"
#include "Rendering/SkeletalMeshModel.h"
#include "Rendering/SkeletalMeshLODImporterData.h"
#include "ImportUtils/SkeletalMeshImportUtils.h"
#include "IMeshBuilderModule.h"
#include "Interfaces/ITargetPlatformManagerModule.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionTransformPosition.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionTextureObject.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionPreSkinnedPosition.h"
#include "Materials/MaterialExpressionPreviousFrameSwitch.h"
#include "Materials/MaterialExpressionReflectionVectorWS.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "ImageCore.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionDDX.h"
#include "Materials/MaterialExpressionDDY.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionSceneTexture.h"
#include "Materials/MaterialExpressionScreenPosition.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionPixelDepth.h"
#include "Materials/MaterialExpressionSingleLayerWaterMaterialOutput.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Landscape.h"
#include "LandscapeInfo.h"
#include "LandscapeLayerInfoObject.h"
#include "LandscapeEditTypes.h"
#include "LandscapeNaniteComponent.h"
#include "LandscapeSubsystem.h"

namespace PrimalBake
{
FVector V(double X,double Y,double Z) { return FVector(Z,-X,Y); }
FVector ReadVec(const float* P) { return V(P[0],P[1],P[2]); }

// Length-prefixed little-endian records from tools/bake.mjs, used only at import.
struct FReader
{
    TArray<uint8> Bytes;
    int32 Cursor = 0;

    explicit FReader(const TCHAR* Name)
    {
        TArray<uint8> File;
        FString Path = FPaths::ProjectDir()/Name;
        if (!FFileHelper::LoadFileToArray(File,*Path) || File.Num()<5)
            UE_LOG(LogTemp,Fatal,TEXT("Missing %s. Run npm run bake."),*Path);
        int32 Size;
        FMemory::Memcpy(&Size,File.GetData(),4);
        check(Size>0 && Size<512*1024*1024);
        Bytes.SetNumUninitialized(Size);
        if (!FCompression::UncompressMemory(NAME_Zlib,Bytes.GetData(),Size,File.GetData()+4,File.Num()-4))
            UE_LOG(LogTemp,Fatal,TEXT("Invalid archive %s"),*Path);
    }
    int32 Int()
    {
        int32 N;
        check(Cursor<=Bytes.Num()-4);
        FMemory::Memcpy(&N,Bytes.GetData()+Cursor,4);
        Cursor+=4;
        return N;
    }
    template<class T> TArray<T> Read()
    {
        int32 N=Int();
        check(N>=0 && N<=Bytes.Num()-Cursor && N%sizeof(T)==0);
        TArray<T> Out;
        Out.SetNumUninitialized(N/sizeof(T));
        FMemory::Memcpy(Out.GetData(),Bytes.GetData()+Cursor,N);
        Cursor+=N;
        return Out;
    }
    FString Label()
    {
        auto S=Read<char>();
        S.Add(0);
        return UTF8_TO_TCHAR(S.GetData());
    }
    void Finish() const { check(Cursor==Bytes.Num()); }
};

template<class T> T* Asset(FString Name)
{
    auto* P=CreatePackage(*(TEXT("/Game/Primal/")+Name));
    P->FullyLoad();
    return NewObject<T>(P,*FPaths::GetCleanFilename(Name),RF_Public|RF_Standalone);
}

void Save(UObject* Obj)
{
    auto* P=Obj->GetOutermost();
    FAssetRegistryModule::AssetCreated(Obj);
    FString Filename=FPackageName::LongPackageNameToFilename(P->GetName(),FPackageName::GetAssetPackageExtension());
    FSavePackageArgs Args;
    Args.TopLevelFlags=RF_Public|RF_Standalone;
    if (!UPackage::SavePackage(P,Obj,*Filename,Args)) UE_LOG(LogTemp,Fatal,TEXT("Save failed %s"),*Filename);
}

template<class T> T* Node(UMaterial* M,int X,int Y)
{
    auto* N=NewObject<T>(M);
    N->MaterialExpressionEditorX=X;
    N->MaterialExpressionEditorY=Y;
    M->GetExpressionCollection().AddExpression(N);
    return N;
}

void AddContactFields(UMaterialParameterCollection* Fields)
{
    for (FName Name:{FName("HandL"),FName("HandR"),FName("FootL"),FName("FootR"),
                     FName("Wake0"),FName("Wake1"),FName("Wake2"),FName("Wake3")})
    {
        if (Fields->GetParameterId(Name).IsValid()) continue;
        auto& Parameter=Fields->VectorParameters.AddDefaulted_GetRef();
        Parameter.ParameterName=Name;
        Parameter.DefaultValue=FLinearColor(0,0,-100000,1);
    }
    // How hard it rains, 0 to 1, in the first channel. Wets every surface.
    if (!Fields->GetParameterId(TEXT("Storm")).IsValid())
    {
        auto& Parameter=Fields->VectorParameters.AddDefaulted_GetRef();
        Parameter.ParameterName=TEXT("Storm");
        Parameter.DefaultValue=FLinearColor(0,0,0,0);
    }
    Fields->PostEditChange();
    Save(Fields);
}

#include "FloorHerbs.inl"
#include "ValleyMaterials.inl"
#include "Terrain.inl"
#include "Airborne.inl"
#include "Critters.inl"
#include "CameraMaterials.inl"

UMaterial* Material(FString Name,float Rough,bool Skin=false,bool Plant=false,bool River=false,UMaterialParameterCollection* Fields=nullptr)
{
    UMaterial* M=Asset<UMaterial>(TEXT("Materials/M_")+Name);
    M->TwoSided=true;
    M->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes,Plant);
    M->SetUsageByFlag(MATUSAGE_SkeletalMesh,Skin);
    auto* D=M->GetEditorOnlyData();
    D->Roughness.UseConstant=true;
    D->Roughness.Constant=Rough;
    auto* Col=Node<UMaterialExpressionVertexColor>(M,-780,-110);
    auto* UV=Node<UMaterialExpressionTextureCoordinate>(M,-780,120);
    auto* T=Node<UMaterialExpressionTime>(M,-780,300);
    auto* C=Node<UMaterialExpressionCustom>(M,-390,0);
    C->Description=Name;
    C->Inputs.Reset();
    auto Connect=[C](FName Key, UMaterialExpression* E)
    {
        auto& I=C->Inputs.AddDefaulted_GetRef();
        I.InputName=Key;
        I.Input.Connect(0,E);
    };
    Connect(TEXT("Tint"),Col);
    Connect(TEXT("Coord"),UV);
    Connect(TEXT("Clock"),T);
    if (Fields)
    {
        auto* Chimp=Node<UMaterialExpressionCollectionParameter>(M,-820,520);
        Chimp->Collection=Fields;
        Chimp->ParameterName=TEXT("Chimp");
        Chimp->ParameterId=Fields->GetParameterId(TEXT("Chimp"));
        Connect(TEXT("ActorPos"),Chimp);
        auto* World=Node<UMaterialExpressionWorldPosition>(M,-820,710);
        World->WorldPositionShaderOffset=WPT_ExcludeAllShaderOffsets;
        Connect(TEXT("Point"),World);
    }
    C->OutputType=CMOT_Float3;
    if (River)
    {
        auto* Flow=Node<UMaterialExpressionTextureCoordinate>(M,-780,490);
        Flow->CoordinateIndex=1;
        Connect(TEXT("Flow"),Flow);
        C->Code=TEXT("float2 p=Coord-Clock*Flow*0.35; float f=sin(p.y*11+sin(4*p.x+Clock)+sin(7*p.x+3*p.y))+sin(19*p.y-7*p.x+Clock); return Tint*(0.7+0.053*f)+0.038*smoothstep(1.91,2.,f);");
        auto* Wave=Node<UMaterialExpressionCustom>(M,-390,430);
        Wave->Inputs=C->Inputs;
        Wave->OutputType=CMOT_Float3;
        Wave->Description=TEXT("Current");
        Wave->Code=TEXT("float2 p=Coord-Clock*Flow*0.25; return float3(0,0,0.7*sin(p.x*5+Clock)*cos(7*p.y));");
        D->WorldPositionOffset.Connect(0,Wave);
    }
    else if (Plant)
    {
        Connect(TEXT("EyePos"),Node<UMaterialExpressionCameraPositionWS>(M,-820,910));
        C->Code=TEXT("float a=sin(Coord.x*96+1.2*sin(Coord.y*5+sin(Coord.x*24))); float b=sin(Coord.x*237+sin(Coord.y*9)); float v=sin(dot(Point.xy,float2(.04,.021))+sin(Point.z*.037)); float moss=smoothstep(.45,1.,v)*saturate(1.-Coord.y*.26); return Tint*lerp(float3(1,1,1),float3(.43,1.07,.49),moss)*(0.88+0.08*a+0.05*b+0.11*v);");
        auto* Wind=Node<UMaterialExpressionCustom>(M,-390,430);
        Wind->Inputs=C->Inputs;
        Wind->OutputType=CMOT_Float3;
        Wind->Description=TEXT("Canopy sway");
        Wind->Code=TEXT("float3 d=Point.xyz-ActorPos.xyz; float h=clamp(Coord.y*100,0.,120.); float f=(1.-smoothstep(22.,105.,length(d.xy)))*(1.-smoothstep(100.,180.,abs(d.z)))*saturate((Tint.g-Tint.r)*20); return float3(1,0.6,0)*min(8.,max(0.,Coord.y*0.6))*sin(Clock*1.5+Coord.y*0.4)+float3(d.xy/max(1.,length(d.xy)),-.9)*h*f*.74;");
        D->WorldPositionOffset.Connect(0,Wind);
        M->BlendMode=BLEND_Masked;
        auto* Cut=Node<UMaterialExpressionCustom>(M,-390,780);
        Cut->Inputs=C->Inputs;
        Cut->OutputType=CMOT_Float1;
        Cut->Description=TEXT("Clear camera sightline");
        Cut->Code=TEXT("float3 ray=ActorPos.xyz+float3(0,0,75)-EyePos.xyz; float len=max(1.,length(ray)); float3 d=Point.xyz-EyePos.xyz; float z=dot(d,ray/len); float r=length(d-ray*z/len); return (len<1000 && z<len-34 && r<35+37*z/len)?0.:1.;");
        D->OpacityMask.Connect(0,Cut);
    }
    else if (Skin)
        C->Code=TEXT("float s=sin(Coord.x*1430+sin(Coord.y*61+sin(Coord.x*104))); return Tint*(1.+0.12*s*saturate(1.-length(fwidth(Coord))*180));");
    else
    {
        for (FName PadName:{FName("HandL"),FName("HandR"),FName("FootL"),FName("FootR")})
        {
            auto* Contact=Node<UMaterialExpressionCollectionParameter>(M,-820,910+135*C->Inputs.Num());
            Contact->Collection=Fields;
            Contact->ParameterName=PadName;
            Contact->ParameterId=Fields->GetParameterId(PadName);
            Connect(PadName,Contact);
        }
        C->Code=TEXT("float2 p=Coord; float n=sin(p.x*9+sin(16*p.y))*cos(17*p.y+sin(12*p.x)); float v=frac(sin(dot(floor(p*110),float2(34.11,12.35)))*437.3); float shade=lerp(.38,1.,smoothstep(10.,100.,length((Point.xyz-ActorPos.xyz)*float3(1,1,.65)))); ")
            TEXT("float4 pads[4]={HandL,HandR,FootL,FootR}; [unroll] for(int j=0;j<4;j++){ float3 d=(Point.xyz-pads[j].xyz)*float3(1,1,1.65); shade*=1.-.81*saturate(1.-dot(d,d)*pads[j].w)*saturate(1.-dot(d,d)*pads[j].w); } ")
            TEXT("float moss=smoothstep(-.5,.65,sin(p.x*1.34+sin(p.y*1.5))+cos(p.y*2.25+sin(p.x*1.4))+n*.55); return Tint*lerp(float3(.79,.71,.48),float3(.34,.68,.22),moss)*shade*(.81+.16*n+.18*v);");
    }
    D->BaseColor.Connect(0,C);
    M->PostEditChange();
    Save(M);
    return M;
}

UStaticMesh* Mesh(FReader& R,FString Name,UMaterial* M,bool Plant=false,bool River=false,bool Solid=false,
                  FPrimalBole* Profile=nullptr,TArray<float>* WaterSurface=nullptr)
{
    auto Pos=R.Read<float>();
    auto Norm=R.Read<float>();
    auto Color=R.Read<float>();
    auto Ind=R.Read<int32>();
    if (Profile)
    {
        // tools/canopy.py starts each trunk with a regular sweep of the
        // bole. Capture its source rings before Nanite builds its clusters.
        const int Count=Pos.Num()/3;
        int Columns=1;
        while (Columns<Count && Pos[3*Columns+1]==Pos[1]) ++Columns;
        check(Columns>3 && Columns<Count);
        Profile->Columns=Columns;
        for (int K=0;K+Columns<=Count;K+=Columns)
        {
            if (Pos[3*K+1]!=Pos[3*(K+Columns-1)+1] || (K && Pos[3*K+1]<=Pos[3*(K-Columns)+1])) break;
            for (int J=0;J<Columns;++J) Profile->Rings.Add(FVector3f(ReadVec(&Pos[3*(K+J)])*100));
        }
        check(Profile->Rings.Num()>=Columns*2);
    }
    TArray<float> Flow, Depth, UV;
    if (Plant) UV=R.Read<float>();
    if (River)
    {
        Flow=R.Read<float>();
        Depth=R.Read<float>();
        // All six vertices of a wet cell follow the terrain diagonal.
        // Use the rendered corners for wading, swimming and wetting hair.
        check(WaterSurface);
        WaterSurface->Init(-100000.f,257*257);
        for (int I=0;I<Pos.Num();I+=3)
        {
            const int X=128+FMath::RoundToInt(Pos[I]/1.5f);
            const int Z=128+FMath::RoundToInt(Pos[I+2]/1.5f);
            check(X>=0 && X<=256 && Z>=0 && Z<=256);
            float& Level=(*WaterSurface)[X+257*Z];
            check(Level<=-99999.f || FMath::Abs(Level-100.f*Pos[I+1])<.01f);
            Level=100.f*Pos[I+1];
        }
    }
    UStaticMesh* S=Asset<UStaticMesh>(TEXT("Environment/SM_")+Name);
    S->GetStaticMaterials().Add(FStaticMaterial(M,TEXT("Surface"),TEXT("Surface")));
    auto& Settings=S->AddSourceModel().BuildSettings;
    // Reserve distance fields for continuous geometry. Only modelled leaf
    // outlines in the test plot take part in Nanite foliage.
    S->GetNaniteSettings().bEnabled=Solid;
    const bool Blades=Name.StartsWith(TEXT("figleaf_")) || Name.StartsWith(TEXT("figfall_"));
    if (Blades)
    {
        auto& Nanite=S->GetNaniteSettings();
        Nanite.ShapePreservation=ENaniteShapePreservation::Voxelize;
        Nanite.PositionPrecision=4;
        Nanite.FallbackRelativeError=.2f;
    }
    if (Name.StartsWith(TEXT("ms_butterfly")) || Name.StartsWith(TEXT("cc0_pieris")))
    {
        // They circle around the place they are drawn for.
        S->SetPositiveBoundsExtension(FVector(170,170,160));
        S->SetNegativeBoundsExtension(FVector(170,170,70));
    }
    const bool GroveLeaf=IsGroveLeaf(Name);
    if (GroveLeaf)
    {
        // Crowns must not thin out with distance. Simplifying separate
        // leaves drops them one by one, voxels keep the volume they fill.
        auto& Nanite=S->GetNaniteSettings();
        Nanite.ShapePreservation=IsTree(Name)?ENaniteShapePreservation::Voxelize:ENaniteShapePreservation::PreserveArea;
        Nanite.FallbackRelativeError=IsTree(Name)?4.f:.5f;
    }
    if (!Solid || Blades || GroveLeaf || (IsTree(Name) && Name.Contains(TEXT("_branch_"))) || Name.StartsWith(TEXT("figform_")) || Name.StartsWith(TEXT("figtwig_")))
        Settings.DistanceFieldResolutionScale=0;
    else if (!Plant)
    {
        // The same quantization grid on every terrain section, including
        // borders shared with the non-Nanite fallback mesh.
        Settings.bGenerateDistanceFieldAsIfTwoSided=true;
        S->GetNaniteSettings().PositionPrecision=4;
        S->GetNaniteSettings().FallbackRelativeError=0.f;
    }
    Settings.bRecomputeNormals=false;
    Settings.bRecomputeTangents=true;
    Settings.bGenerateLightmapUVs=false;
    Settings.bUseFullPrecisionUVs=true;
    auto* MeshData=S->CreateMeshDescription(0);
    FStaticMeshAttributes(*MeshData).Register();
    FMeshDescriptionBuilder B;
    B.SetMeshDescription(MeshData);
    B.SetNumUVLayers(River?2:1);
    auto Group=B.AppendPolygonGroup(TEXT("Surface"));
    for (int32 I=0;I<Pos.Num();I+=3) B.AppendVertex(ReadVec(&Pos[I])*100);
    for (int32 I=0;I<Ind.Num();I+=3)
    {
        FVertexInstanceID Corners[3];
        for (int J=0;J<3;++J)
        {
            int K=Ind[I+2-J];
            auto Id=B.AppendInstance(FVertexID(K));
            Corners[J]=Id;
            FVector P=ReadVec(&Pos[3*K]), N=ReadVec(&Norm[3*K]).GetSafeNormal();
            if (N.IsZero()) N=FVector::UpVector;
            FVector A,H;
            N.FindBestAxisVectors(A,H);
            B.SetInstanceTangentSpace(Id,N,A,1);
            FVector C=FVector(Color[K*4],Color[K*4+1],Color[K*4+2]);

            if (River)
            {
                C=FVector(FMath::Clamp(Depth[K*4+2]*.67,0.,1.));
                B.SetInstanceUV(Id,FVector2D(Flow[K*2+1],-Flow[K*2]),1);
            }
            B.SetInstanceColor(Id,FVector4f(C.X,C.Y,C.Z,Plant?Color[K*4+3]:1.f));
            B.SetInstanceUV(Id,Plant?FVector2D(UV[2*K],UV[2*K+1]):FVector2D(P.X,P.Y));
        }
        B.AppendTriangle(Corners[0],Corners[1],Corners[2],Group);
    }
    S->CommitMeshDescription(0);
    S->Build(false);
    Save(S);
    return S;
}

// Wood and leaves from tools/nests.py as one mesh with two materials.
UStaticMesh* NestMesh(FReader& R,FString Name,UMaterial* Wood,UMaterial* Leaves,bool Whole)
{
    UStaticMesh* S=Asset<UStaticMesh>(TEXT("Environment/SM_")+Name);
    const FName Slots[]={TEXT("Wood"),TEXT("Leaves")};
    S->GetStaticMaterials().Add(FStaticMaterial(Wood,Slots[0],Slots[0]));
    S->GetStaticMaterials().Add(FStaticMaterial(Leaves,Slots[1],Slots[1]));
    auto& Settings=S->AddSourceModel().BuildSettings;
    // Only a mesh that stands still takes part in Nanite.
    auto& Nanite=S->GetNaniteSettings();
    Nanite.bEnabled=Whole;
    Nanite.ShapePreservation=ENaniteShapePreservation::PreserveArea;
    Settings.DistanceFieldResolutionScale=0;
    Settings.bRecomputeNormals=false;
    Settings.bRecomputeTangents=true;
    Settings.bGenerateLightmapUVs=false;
    Settings.bUseFullPrecisionUVs=true;
    auto* MeshData=S->CreateMeshDescription(0);
    FStaticMeshAttributes(*MeshData).Register();
    FMeshDescriptionBuilder B;
    B.SetMeshDescription(MeshData);
    B.SetNumUVLayers(1);
    int32 First=0;
    for (const FName Slot:Slots)
    {
        const auto Pos=R.Read<float>(), Norm=R.Read<float>(), Color=R.Read<float>();
        const auto Ind=R.Read<int32>();
        const auto UV=R.Read<float>();
        const auto Group=B.AppendPolygonGroup(Slot);
        for (int32 I=0;I<Pos.Num();I+=3) B.AppendVertex(ReadVec(&Pos[I])*100);
        for (int32 I=0;I<Ind.Num();I+=3)
        {
            FVertexInstanceID Corners[3];
            for (int J=0;J<3;++J)
            {
                const int K=Ind[I+2-J];
                Corners[J]=B.AppendInstance(FVertexID(First+K));
                FVector N=ReadVec(&Norm[3*K]).GetSafeNormal();
                if (N.IsZero()) N=FVector::UpVector;
                FVector A,H;
                N.FindBestAxisVectors(A,H);
                B.SetInstanceTangentSpace(Corners[J],N,A,1);
                B.SetInstanceColor(Corners[J],FVector4f(Color[K*4],Color[K*4+1],Color[K*4+2],Color[K*4+3]));
                B.SetInstanceUV(Corners[J],FVector2D(UV[2*K],UV[2*K+1]));
            }
            B.AppendTriangle(Corners[0],Corners[1],Corners[2],Group);
        }
        First+=Pos.Num()/3;
    }
    S->CommitMeshDescription(0);
    S->Build(false);
    Save(S);
    return S;
}

UTexture2D* ChimpMap(const TCHAR* Map, TextureCompressionSettings Format, const FString& Surface=TEXT(""))
{
    FString Path=FPaths::ProjectDir()/TEXT("../assets")/FString::Printf(TEXT("chimp_%s.png"),Map);
    if (!Surface.IsEmpty())
    {
        const TCHAR* Suffix=Format==TC_Default?TEXT("basecolourandmasktexture_RGB"):Format==TC_Normalmap?TEXT("normaltexture_RG"):
            FCString::Strcmp(Map,TEXT("AO"))==0?TEXT("aotexture"):TEXT("roughnesspackedtexture_G");
        Path=FPaths::ProjectDir()/TEXT("../capture/out/ChimpModels/maps")/FString::Printf(TEXT("western_chimpanzee_%s.p%s.png"),*Surface,Suffix);
    }
    FImage Image;
    if (!FImageUtils::LoadImage(*Path,Image)) UE_LOG(LogTemp,Fatal,TEXT("Missing texture %s"),*Path);
    auto* T=Asset<UTexture2D>((Surface.IsEmpty()?FString(TEXT("Character/T_Chimp_")):TEXT("Character/Western/T_")+Surface+TEXT("_"))+Map);
    T->bFlipGreenChannel=!Surface.IsEmpty() && Format==TC_Normalmap;
    T->Source.Init(Image);
    T->SRGB=Format==TC_Default;
    T->CompressionSettings=Format;
    T->CompressionNoAlpha=true;
    T->LODGroup=Format==TC_Normalmap?TEXTUREGROUP_CharacterNormalMap:TEXTUREGROUP_Character;
    T->MaxTextureSize=Format==TC_Masks?2048:4096;
    T->PostEditChange();
    Save(T);
    return T;
}

#include "MuscleMaterials.inl"
#include "CharacterMaterials.inl"

UMaterial* ChimpSurface()
{
    auto* M=Asset<UMaterial>(TEXT("Character/M_Chimp"));
    M->SetUsageByFlag(MATUSAGE_SkeletalMesh,true);
    auto* D=M->GetEditorOnlyData();
    auto Sample=[&](const TCHAR* Name,int Y,TextureCompressionSettings Format,EMaterialSamplerType Type){
        auto* N=Node<UMaterialExpressionTextureSample>(M,-940,Y);
        N->Texture=ChimpMap(Name,Format);
        N->SamplerType=Type;
        return N;
    };
    auto* Color=Sample(TEXT("ALB"),-400,TC_Default,SAMPLERTYPE_Color);
    auto* Rough=Sample(TEXT("RGH"),-50,TC_Masks,SAMPLERTYPE_Masks);
    auto* Normal=Sample(TEXT("NRM"),360,TC_Normalmap,SAMPLERTYPE_Normal);
    auto* UV=Node<UMaterialExpressionTextureCoordinate>(M,-910,-610);
    auto Expression=[&](const TCHAR* Name,int Y,const TCHAR* Code,ECustomMaterialOutputType Type)
    {
        auto* C=Node<UMaterialExpressionCustom>(M,-490,Y);
        C->Inputs.Reset();
        auto Input=[C](FName Key,UMaterialExpression* E){
            auto& I=C->Inputs.AddDefaulted_GetRef();
            I.InputName=Key;
            I.Input.Connect(0,E);
        };
        Input(TEXT("Albedo"),Color);
        Input(TEXT("Coord"),UV);
        if (Type==CMOT_Float1) Input(TEXT("Grain"),Rough);
        C->Description=Name;
        C->Code=Code;
        C->OutputType=Type;
        return C;
    };
    D->BaseColor.Connect(0,Expression(TEXT("Coat and facial skin"),-380,
        TEXT("float eye=1.-step(.069,distance(Coord,float2(.070,.075))); float skin=smoothstep(.009,.054,Albedo.r); return Albedo*lerp(lerp(float3(5.9,6.2,6.6),float3(3.1,3.02,2.83),skin),float3(4.9,7.5,6.4),eye);"),CMOT_Float3));
    auto* Shine=Expression(TEXT("Sky reflection in the cornea"),410,
        TEXT("float eye=1.-step(.066,distance(Coord,float2(.070,.075))); float light=smoothstep(.972,.999,dot(R,normalize(float3(.81,-.28,.65)))); return eye*(light*1.55+float3(.049,.061,.078)*smoothstep(.08,.55,R.z)+Albedo*float3(.51,1.55,1.1)) + min(Albedo*.10,.008);"),CMOT_Float3);
    auto& Reflected=Shine->Inputs.AddDefaulted_GetRef();
    Reflected.InputName=TEXT("R");
    Reflected.Input.Connect(0,Node<UMaterialExpressionReflectionVectorWS>(M,-900,700));
    D->EmissiveColor.Connect(0,Shine);
    D->Roughness.Connect(0,Expression(TEXT("Corneal reflection"),20,
        TEXT("return distance(Coord,float2(.079,.078))<.075 ? .14 : clamp(.29+Grain.r*.66,.46,.91);"),CMOT_Float1));
    D->Normal.Connect(0,Normal);
    M->PostEditChange();
    Save(M);
    return M;
}

UMaterial* GuardHair(bool Western=false)
{
    UMaterial* M=Asset<UMaterial>(Western?TEXT("Character/Western/M_Coat"):TEXT("Character/M_GuardHair"));
    M->SetUsageByFlag(MATUSAGE_SkeletalMesh,true);
    M->TwoSided=true;
    M->BlendMode=BLEND_Masked;
    auto* D=M->GetEditorOnlyData();
    auto* UV=Node<UMaterialExpressionTextureCoordinate>(M,-800,0);
    if (Western)
    {
        FImage SkinTile;
        if (!FImageUtils::LoadImage(*(FPaths::ProjectDir()/TEXT("Intermediate/Western/pores.png")),SkinTile))
            UE_LOG(LogTemp,Fatal,TEXT("Missing skin detail"));
        auto* Pores=Asset<UTexture2D>(TEXT("Character/Western/T_Pores"));
        Pores->Source.Init(SkinTile);
        Pores->SRGB=false;
        Pores->CompressionSettings=TC_Normalmap;
        Pores->LODGroup=TEXTUREGROUP_CharacterNormalMap;
        Pores->PostEditChange();
        Save(Pores);
        FImage Image;
        const FString Path=FPaths::ProjectDir()/TEXT("Intermediate/Western/groom.png");
        if (!FImageUtils::LoadImage(*Path,Image)) UE_LOG(LogTemp,Fatal,TEXT("Missing strand atlas %s"),*Path);
        auto* T=Asset<UTexture2D>(TEXT("Character/Western/T_Groom"));
        T->Source.Init(Image);
        T->SRGB=false;
        T->CompressionSettings=TC_Masks;
        T->CompressionNoAlpha=true;
        T->LODGroup=TEXTUREGROUP_Character;
        T->bDoScaleMipsForAlphaCoverage=true;
        T->AlphaCoverageThresholds=FVector4(.37,0,0,0);
        T->PostEditChange();
        Save(T);
        auto* Atlas=Node<UMaterialExpressionTextureSample>(M,-800,-370);
        Atlas->Texture=T;
        Atlas->SamplerType=SAMPLERTYPE_Masks;
        M->DitherOpacityMask=true;
        M->OpacityMaskClipValue=.5f;
        auto* Local=CoatSamples(M);
        auto* Wet=ToPixel(M,Local);
        auto Fiber=[&](int Y,ECustomMaterialOutputType Type,const TCHAR* Code,bool WithMoisture=true)
        {
            auto* C=Node<UMaterialExpressionCustom>(M,-360,Y);
            C->OutputType=Type;
            C->Code=Code;
            C->Inputs.SetNum(2);
            C->Inputs[0].InputName=TEXT("Coord");
            C->Inputs[0].Input.Connect(0,UV);
            C->Inputs[1].InputName=TEXT("Strand");
            C->Inputs[1].Input.Connect(0,Atlas);
            if (WithMoisture)
            {
                auto& Damp=C->Inputs.AddDefaulted_GetRef();
                Damp.InputName=TEXT("Damp");
                Damp.Input.Connect(0,Wet);
            }
            return C;
        };
        auto* Dye=Fiber(-350,CMOT_Float3,
            TEXT("float grey=saturate(floor(Coord.x)/15.); float3 dye=lerp(float3(.0165,.0142,.0131),float3(.17,.163,.147),grey*grey*grey); ")
            TEXT("float w=saturate(Damp*(.75+.54*Strand.g)); ")
            TEXT("return dye*(.32+.52*Strand.g+.30*Strand.b)*(1.-.54*w)*") MUSCLE_SHEEN TEXT(";"));
        // Hairs lie on the muscles, so they catch the light with their slope.
        auto* Muscle=MuscleLight(M);
        auto Light=[Muscle](UMaterialExpressionCustom* C)
        {
            auto& Pin=C->Inputs.AddDefaulted_GetRef();
            Pin.InputName=TEXT("Muscle");
            Pin.Input.Connect(0,Muscle);
        };
        Light(Dye);
        D->BaseColor.Connect(0,Dye);
        auto* Lie=Fiber(1100,CMOT_Float3,
            TEXT("return normalize(float3(0,0,1)+mul(Parameters.TangentToWorld,Muscle.xyz)*1.5);"),false);
        Light(Lie);
        D->Normal.Connect(0,Lie);
        // The locks in the deep fold between belly and thigh turn up to the
        // sky when a grown chimp stands on two legs, and shine as a pale
        // stripe. Leave the dark skin there. The young one has no such fold
        // at this place, only the side of its hip.
        auto* Fold=Node<UMaterialExpressionCustom>(M,-2310,-60);
        Fold->Description=TEXT("Fold between belly and thigh");
        Fold->OutputType=CMOT_Float1;
        Fold->Inputs.SetNum(2);
        Fold->Inputs[0].InputName=TEXT("Rest");
        Fold->Inputs[0].Input.Connect(0,Node<UMaterialExpressionPreSkinnedPosition>(M,-2820,-60));
        Fold->Inputs[1].InputName=TEXT("Facing");
        Fold->Inputs[1].Input.Connect(0,Node<UMaterialExpressionPreSkinnedNormal>(M,-2820,60));
        Fold->Code=TEXT("float2 away=float2(Rest.x+28.5,Rest.z-70.5), along=float2(6.,-3.2); ")
            TEXT("away-=along*saturate(dot(away,along)/dot(along,along)); ")
            TEXT("float outward=Facing.y*(Rest.y<0.?-1.:1.); ")
            TEXT("return (1.-smoothstep(4.,6.,length(away)))*(1.-smoothstep(20.,23.,abs(Rest.y)))*(1.-smoothstep(.72,.82,outward));");
        auto* Cover=Fiber(-80,CMOT_Float1,
            // .37 is the coverage that the smaller mips of the atlas preserve.
            // Sharp is how steep the edge around it is. At 1.37 the loose hair
            // was a see-through haze around the chimp, from 6 it looks spiky.
            TEXT("return saturate((Strand.r-.37)*Sharp+.493)*(1.-Fold);"),false);
        auto& Edge=Cover->Inputs.AddDefaulted_GetRef();
        Edge.InputName=TEXT("Sharp");
        auto* Sharp=Node<UMaterialExpressionScalarParameter>(M,-1220,-250);
        Sharp->ParameterName=TEXT("Sharp");
        Sharp->DefaultValue=4;
        Edge.Input.Connect(0,Sharp);
        auto& Hidden=Cover->Inputs.AddDefaulted_GetRef();
        Hidden.InputName=TEXT("Fold");
        Hidden.Input.Connect(0,ToPixel(M,Fold));
        D->OpacityMask.Connect(0,Cover);
        auto* Rim=Fiber(180,CMOT_Float3,
            TEXT("float3 N=normalize(Parameters.TangentToWorld[2]+Muscle.xyz*1.5); float rim=1.-saturate(abs(dot(N,Parameters.CameraVector))); ")
            TEXT("float sky=saturate(.46+.54*N.z); float grey=floor(Coord.x)/15.; ")
            TEXT("float3 soil=float3(1.,.78,.58)*.0034*saturate(.25-N.z);")
            TEXT("return max(1.,Daylight)*(soil+float3(.94,.969,1.)*(.0006+.009*grey*grey+.0014*sky+.009*rim*rim*sky))*(.31+.72*Strand.g+.46*Strand.b)*(1.-.55*Damp)*") MUSCLE_SHEEN TEXT(";"));
        Light(Rim);
        auto& Scale=Rim->Inputs.AddDefaulted_GetRef();
        Scale.InputName=TEXT("Daylight");
        Scale.Input.Connect(0,LightUnits(M));
        D->EmissiveColor.Connect(0,Rim);
        D->Roughness.Connect(0,Fiber(426,CMOT_Float1,
            TEXT("return lerp(.63-.14*Strand.b-.065*Strand.g,.334-.088*Strand.g,Damp);")));
        // Contract the two edges around each lock and flatten the arch of
        // the wet fibres. Tangents and normals follow the skinned card.
        auto* Shape=Node<UMaterialExpressionTextureCoordinate>(M,-1220,1050);
        Shape->CoordinateIndex=1;
        auto* Clump=Node<UMaterialExpressionCustom>(M,-360,875);
        Clump->Description=TEXT("Water weighs down wet locks");
        Clump->Inputs.Reset();
        auto Hook=[&](FName Label,UMaterialExpression* E)
        {
            auto& Pin=Clump->Inputs.AddDefaulted_GetRef();
            Pin.InputName=Label;
            Pin.Input.Connect(0,E);
        };
        Hook("Weight",Local);
        Hook("WidthLength",Shape);
        Hook("Tangent",Node<UMaterialExpressionVertexTangentWS>(M,-1210,1220));
        Hook("Up",Node<UMaterialExpressionVertexNormalWS>(M,-1210,1330));
        Hook("Muscle",MusclePush(M));
        Clump->OutputType=CMOT_Float3;
        Clump->Code=TEXT("return Muscle-Weight*(Tangent*WidthLength.x*.43+(Up*.14+float3(0,0,.085))*WidthLength.y);");
        D->WorldPositionOffset.Connect(0,Clump);
        D->Specular.UseConstant=true;
        // A broad card reflects like a sheet, not a bundle of thin fibres.
        // Keep its sheen below the pigment, or black fur turns grey in sun.
        D->Specular.Constant=.07f;
        M->PostEditChange();
        Save(M);
        return M;
    }
    auto Hair=[&](int Y,ECustomMaterialOutputType Type,const TCHAR* Code)
    {
        auto* C=Node<UMaterialExpressionCustom>(M,-400,Y);
        C->OutputType=Type;
        C->Code=Code;
        C->Inputs.SetNum(1);
        C->Inputs[0].InputName=TEXT("Coord");
        C->Inputs[0].Input.Connect(0,UV);
        return C;
    };
    D->BaseColor.Connect(0,Hair(-250,CMOT_Float3,TEXT("float t=Coord.y; float f=sin(Coord.x*49+sin(t*5)); return float3(.031,.029,.026)*(.56+.56*t+.21*f);")));
    D->OpacityMask.Connect(0,Hair(80,CMOT_Float1,TEXT("float t=Coord.y; float x=Coord.x; float f=sin(x*49+sin(t*5)); return step(-.46+.84*t,f)*smoothstep(.02,.22,t);")));
    D->Roughness.UseConstant=true;
    D->Roughness.Constant=.68f;
    M->PostEditChange();
    Save(M);
    return M;
}

// The skeleton at the head of a chimp's file. Returns the joints at rest, in cm.
TArray<FVector3f> ReadBones(FReader& R,FSkeletalMeshImportData& Data)
{
    TArray<FVector3f> Bind;
    const int Bones=R.Int();
    for (int I=0;I<Bones;++I)
    {
        SkeletalMeshImportData::FBone Bone{};
        Bone.Name=R.Label();
        Bone.ParentIndex=R.Int()-1;
        auto P=R.Read<float>();
        Bind.Add(FVector3f(ReadVec(P.GetData())*100));
        FVector3f Local=Bind[I];
        if (Bone.ParentIndex>=0)
        {
            Local-=Bind[Bone.ParentIndex];
            Data.RefBonesBinary[Bone.ParentIndex].NumChildren++;
        }
        Bone.BonePos.Transform=FTransform3f(Local);
        Data.RefBonesBinary.Add(Bone);
    }
    return Bind;
}

void BuildMesh(USkeletalMesh* S,const FSkeletalMeshImportData& Data)
{
    FMeshDescription Description;
    if (!Data.GetMeshDescription(S,&S->GetLODInfo(0)->BuildSettings,Description) ||
        !S->CreateMeshDescription(0,MoveTemp(Description)) || !S->CommitMeshDescription(0))
        UE_LOG(LogTemp,Fatal,TEXT("Could not commit skeletal mesh data for %s"),*S->GetName());
    FSkeletalMeshBuildParameters Build(S,GetTargetPlatformManagerRef().GetRunningTargetPlatform(),0,false);
    if (!S->GetResourceForRendering()) S->AllocateResourceForRendering();
    if (!IMeshBuilderModule::GetForRunningPlatform().BuildSkeletalMesh(*S->GetResourceForRendering(),Build))
        UE_LOG(LogTemp,Fatal,TEXT("Unable to build Primal chimp"));
    S->CalculateInvRefMatrices();
}

// Light reads the mesh of tools/chimp_light.py and wears the materials that the
// full one already has.
USkeletalMesh* Chimp(bool Textured=false,const FString& Variant=TEXT(""),UMaterial* Coat=nullptr,bool Light=false)
{
    const bool Western=!Variant.IsEmpty();
    FString Archive=Western?TEXT("Intermediate/Western/")+Variant+(Light?TEXT("_light.bin"):TEXT(".bin")):FString(Textured?TEXT("Intermediate/Character/actor.bin"):TEXT("../godot/data/chimp.bin"));
    FString Base=Western?TEXT("Character/Western/SK_")+Variant+(Light?TEXT("_light"):TEXT("")):FString(Textured?TEXT("Character/SK_Adult"):TEXT("Chimp/SK_Chimp"));
    FReader R(*Archive);
    USkeletalMesh* S=Asset<USkeletalMesh>(Base);
    USkeleton* Rig=Asset<USkeleton>(Base+TEXT("_Skeleton"));
    auto Worn=[&](const TCHAR* Part){
        const FString Name=TEXT("M_")+Variant+Part;
        auto* M=LoadObject<UMaterial>(nullptr,*(TEXT("/Game/Primal/Character/Western/")+Name+TEXT(".")+Name));
        if (!M) UE_LOG(LogTemp,Fatal,TEXT("Import the full chimps first. Missing %s"),*Name);
        return M;
    };
    auto* Fur=Light?Worn(TEXT("_fur")):Western?WesternSurface(Variant,false):Textured?ChimpSurface():Material(TEXT("Coat"),.81f,true);
    auto* Face=Light?Worn(TEXT("_eyes")):Western?WesternSurface(Variant,true):Textured?GuardHair():Material(TEXT("Skin"),.54f,true);
    auto* Eye=Textured?nullptr:Material(TEXT("Eye"),.16f,true);
    FSkeletalMeshImportData Data;
    Data.bHasNormals=true;
    Data.bHasTangents=true;
    Data.bHasVertexColors=true;
    Data.NumTexCoords=Western?4:1;
    const TArray<FVector3f> Bind=ReadBones(R,Data);
    const int Bones=Bind.Num();
    TArray<FVector3f> Samples;
    if (Western)
        for (const auto& Site:PrimalCoat::Sites)
        {
            const int SiteBone=Data.RefBonesBinary.IndexOfByPredicate([&](const auto& B){return B.Name==Site.Joint;});
            check(SiteBone!=INDEX_NONE);
            Samples.Add(Bind[SiteBone]+FVector3f(Site.Offset));
        }
    int Parts=R.Int();
    int TissueVertices=0;
    Data.MaxMaterialIndex=Parts-1;
    const FColor Colors[]={{48,44,38},{41,38,33},{49,45,39},{78,63,54},{134,94,74},{171,98,31},{254,242,222},{19,12,9}};
    for (int I=0;I<Parts;++I)
    {
        auto& Slot=Data.Materials.AddDefaulted_GetRef();
        Slot.MaterialImportName=R.Label();
        Slot.Material=Western ? (I==0?Fur:I==3?Coat:Face) : Textured ? (I==1?Face:Fur) : (I>=5 ? Eye : (I>=3 ? Face : Fur));
        auto Pos=R.Read<float>(), Norm=R.Read<float>();
        if (I==0) TissueVertices=Pos.Num()/3;
        auto BonesAt=R.Read<int32>();
        auto Weight=R.Read<float>();
        auto Tris=R.Read<int32>();
        TArray<float> UV;
        if (Textured) UV=R.Read<float>();
        const int Stride=Western?(I==0?10:I==2?4:2):2;
        if (Textured && UV.Num()!=Stride*(Pos.Num()/3))
            UE_LOG(LogTemp,Fatal,TEXT("Re-export the character. Invalid attributes for %s"),*Slot.MaterialImportName);
        int Offset=Data.Points.Num();
        TArray<FVector2f> SiteMap,Locks;
        for (int J=0;J<Pos.Num()/3;++J)
        {
            Data.Points.Add(FVector3f(ReadVec(&Pos[3*J])*100));
            Data.PointToRawMap.Add(Offset+J);
            for (int K=J*4;K<J*4+4;++K)
                if (Weight[K]>0) Data.Influences.Add({Weight[K],Offset+J,BonesAt[K]});
            if (Western && I==0) SiteMap.Add(CoatChart(Data.Points.Last(),Samples));
            if (Western && I==3 && J%5==4)
            {
                // The groom exporter builds two pairs and a tip per lock.
                const FVector3f* P=&Data.Points[Offset+J-4];
                const auto Centre=(P[0]+P[1])*.5f;
                const FVector2f Chart=CoatChart(Centre,Samples);
                for (int Vtx=0;Vtx<5;++Vtx) SiteMap.Add(Chart);
                const float Root=.5f*(P[1]-P[0]).Size();
                const float Middle=.5f*(P[3]-P[2]).Size();
                const float Length=(P[4]-Centre).Size();
                Locks.Emplace(-Root,0.f);
                Locks.Emplace(Root,0.f);
                Locks.Emplace(-Middle,.54f*Length);
                Locks.Emplace(Middle,.54f*Length);
                Locks.Emplace(0.f,Length);
            }
        }
        for (int J=0;J<Tris.Num();J+=3)
        {
            SkeletalMeshImportData::FTriangle F{};
            F.MatIndex=I;
            F.SmoothingGroups=1;
            for (int K=0;K<3;K++)
            {
                int Index=Tris[J+2-K];
                auto& W=Data.Wedges.AddDefaulted_GetRef();
                W.MatIndex=I;
                W.VertexIndex=Offset+Index;
                W.Color=Textured?FColor::White:Colors[I];
                FVector P=ReadVec(&Pos[Index*3]);
                const int At=Stride*Index;
                W.UVs[0]=Textured?FVector2f(UV[At],UV[At+1]):FVector2f(P.Y+.28*P.X,P.Z);
                if (Western)
                {
                    W.UVs[1]=Stride>=4 ? FVector2f(UV[At+2],UV[At+3]) : FVector2f::ZeroVector;
                    W.UVs[2]=I==0 ? FVector2f(UV[At+8],UV[At+9]) : FVector2f::ZeroVector;
                    W.UVs[3]=I==0 || I==3 ? SiteMap[Index] : FVector2f::ZeroVector;
                    if (I==3) W.UVs[1]=Locks[Index]*(Variant==TEXT("juvenile")?.60f:Variant==TEXT("female")?.92f:1.f);
                    if (I==0) W.Color=FLinearColor(UV[At+4],UV[At+5],UV[At+6],UV[At+7]).ToFColor(false);
                    if (I==2) W.UVs[0].X+=4;
                }
                if (!Textured && I==2 && P.X>.465)
                {
                    double U=FMath::Abs(FMath::Atan2(P.Y,P.X-.465))*.15;
                    double Z=P.Z;
                    auto Oval=[](double A,double B){ return A*A+B*B; };
                    double Socket=Oval((U-.058)/.057,(Z-1.176)/.04);
                    if (FMath::Min3(Socket,Oval(U/.095,(Z-1.092)/.076),Oval(U/.04,(Z-1.164)/.035))<1 && Z<1.199+U*.24)
                        W.Color=Socket<.83 ? FColor(83,57,44) : FColor(134,99,79);
                    if (Oval((U-.016)/.007,(Z-1.121+(U-.016)*.55)/.01)<1 ||
                        (FMath::Abs(Z-1.06-.004*FMath::Square(U/.061))<.003 && U<.063))
                        W.Color=FColor(28,19,16);
                }
                FVector N=ReadVec(&Norm[Index*3]).GetSafeNormal(), A,B;
                if (N.IsZero()) N=FVector::UpVector;
                N.FindBestAxisVectors(A,B);
                F.WedgeIndex[K]=Data.Wedges.Num()-1;
                F.TangentX[K]=FVector3f(A);
                F.TangentY[K]=FVector3f(B);
                F.TangentZ[K]=FVector3f(N);
            }
            Data.Faces.Add(F);
        }
    }
    R.Finish();
    S->PreEditChange(nullptr);
    S->InvalidateDeriveDataCacheGUID();
    S->GetImportedModel()->LODModels.Add(new FSkeletalMeshLODModel);
    SkeletalMeshImportUtils::ProcessImportMeshMaterials(S->GetMaterials(),Data);
    int Depth=0;
    if (!SkeletalMeshImportUtils::ProcessImportMeshSkeleton(nullptr,S->GetRefSkeleton(),Depth,Data))
        UE_LOG(LogTemp,Fatal,TEXT("Invalid Primal rig"));
    SkeletalMeshImportUtils::ProcessImportMeshInfluences(Data,S->GetPathName());
    if (Western)
    {
        // Measure the volar pads from the finished skin. Socket offsets
        // vary with the individual mesh and follow the terminal phalanx.
        // The baked neutral skeleton has identity reference rotations.
        TMap<int,TArray<FVector>> Pads;
        for (int I=0;I<Bones;++I)
        {
            const FString& Name=Data.RefBonesBinary[I].Name;
            if (Name.EndsWith(TEXT("Toe3"))) Pads.Add(I);
        }
        check(Pads.Num()==20);
        for (const auto& W:Data.Influences)
        {
            if (W.VertexIndex>=TissueVertices || W.Weight<.59f) continue;
            if (auto* Set=Pads.Find(W.BoneIndex))
                Set->Add(FVector(Data.Points[W.VertexIndex]-Bind[W.BoneIndex]));
        }
        for (const auto& Pad:Pads)
        {
            const FString& Name=Data.RefBonesBinary[Pad.Key].Name;
            const bool Thumb=Name.Contains(TEXT("Thumb"));
            const double Side=Name.StartsWith(TEXT("l_"))?1.:-1.;
            const FVector N=Name.Contains(TEXT("_rear"))?FVector(.10,0,-1.).GetSafeNormal():
                FVector(Thumb?-.79:.83,-.49*Side,Thumb?-.22:.21).GetSafeNormal();
            double Peak=-DBL_MAX;
            for (const FVector& P:Pad.Value) Peak=FMath::Max(Peak,N|P);
            int Count=0;
            FVector Centre=FVector::ZeroVector;
            for (const FVector& P:Pad.Value)
                if ((N|P)>Peak-.23) { Centre+=P; ++Count; }
            check(Count>0);
            auto* Socket=NewObject<USkeletalMeshSocket>(S);
            Socket->SocketName=FName(*(Name+TEXT("_pad")));
            Socket->BoneName=FName(*Name);
            Socket->RelativeLocation=Centre/Count;
            S->GetMeshOnlySocketList().Add(Socket);
        }
    }
    S->SetHasVertexColors(true);
    S->SetImportedBounds(FBoxSphereBounds(FBox(FVector(-175,-125,-55),FVector(175,125,240))));
    auto& LOD=S->AddLODInfo();
    LOD.ReductionSettings.NumOfTrianglesPercentage=1;
    LOD.ReductionSettings.NumOfVertPercentage=1;
    LOD.BuildSettings.bRecomputeNormals=false;
    LOD.BuildSettings.bRecomputeTangents=Textured;
    LOD.BuildSettings.bUseMikkTSpace=Textured;
    LOD.BuildSettings.bUseFullPrecisionUVs=true;
    LOD.BuildSettings.bUseHighPrecisionSkinWeights=Western;
    LOD.BuildSettings.bRemoveDegenerates=false;
    BuildMesh(S,Data);
    S->SetSkeleton(Rig);
    Rig->MergeAllBonesToBoneTree(S);
    Rig->SetPreviewMesh(S);
    S->PostEditChange();
    Save(Rig);
    Save(S);
    UE_LOG(LogTemp,Display,TEXT("Primal: %d bones, %d triangles"),Bones,Data.Faces.Num());
    return S;
}

#include "StrandBake.inl"

// Cook the PVE modelled stem without editor graph, wind presets or asset
// links. Keep the graph and its linked export intact for further authoring.
static UStaticMesh* BankSapling(UStaticMesh* Source,const TCHAR* Label,UMaterial* Bark,UMaterial* Leaves)
{
    const FMeshDescription* Input=Source->GetMeshDescription(0);
    check(Input && Input->Triangles().Num()>0);
    auto* Result=Asset<UStaticMesh>(FString(TEXT("Environment/"))+Label);
    Result->GetStaticMaterials().Emplace(Bark,TEXT("Wood"),TEXT("Wood"));
    Result->GetStaticMaterials().Emplace(Leaves,TEXT("Leaves"),TEXT("Leaves"));
    auto& Info=Result->AddSourceModel().BuildSettings;
    Info.bGenerateLightmapUVs=false;
    Info.bRecomputeNormals=false;
    Info.bRecomputeTangents=true;
    Info.DistanceFieldResolutionScale=0;
    auto& Nanite=Result->GetNaniteSettings();
    Nanite.bEnabled=true;
    Nanite.ShapePreservation=ENaniteShapePreservation::Voxelize;
    Nanite.PositionPrecision=4;
    auto* Data=Result->CreateMeshDescription(0);
    FStaticMeshAttributes(*Data).Register();
    FMeshDescriptionBuilder B;
    B.SetMeshDescription(Data);
    B.SetNumUVLayers(1);
    const FPolygonGroupID Stem=B.AppendPolygonGroup(TEXT("Wood"));
    const FPolygonGroupID Crown=B.AppendPolygonGroup(TEXT("Leaves"));
    auto Corner=[&](FVertexID Id,FVector N,FVector2D UV,FVector4f Tint)
    {
        FVertexInstanceID I=B.AppendInstance(Id);
        FVector Tangent,Bitangent;
        N.FindBestAxisVectors(Tangent,Bitangent);
        B.SetInstanceTangentSpace(I,N,Tangent,1);
        B.SetInstanceUV(I,UV);
        B.SetInstanceColor(I,Tint);
        return I;
    };
    const FStaticMeshConstAttributes Attributes(*Input);
    const auto Positions=Attributes.GetVertexPositions();
    const auto Normals=Attributes.GetVertexInstanceNormals();
    TMap<FVertexID,FVertexID> Vertices;
    TArray<FVector> Candidates;
    double Height=0.;
    for (auto Id:Input->Vertices().GetElementIDs())
    {
        const FVector P(Positions[Id]);
        checkf(!P.ContainsNaN(),TEXT("Invalid PVE coordinate in %s"),Label);
        Height=FMath::Max(Height,P.Z);
        Vertices.Add(Id,B.AppendVertex(P));
        Candidates.Add(P);
    }
    for (auto Triangle:Input->Triangles().GetElementIDs())
    {
        FVertexInstanceID Out[3];
        int32 J=0;
        for (auto I:Input->GetTriangleVertexInstances(Triangle))
        {
            const auto Id=Input->GetVertexInstanceVertex(I);
            const FVector P(Positions[Id]),N=FVector(Normals[I]).GetSafeNormal(1.e-8,FVector::UpVector);
            const FVector2D Coord((P.X+.33*P.Y)/47.,(-P.Z+.21*P.Y)/47.);
            Out[J++]=Corner(Vertices.FindChecked(Id),N,Coord,FVector4f(1,1,1,1));
        }
        B.AppendTriangle(Out[0],Out[1],Out[2],Stem);
    }
    // Grow leaf clusters from exposed points in the upper crown. Every
    // blade starts on an actual stem vertex and inherits its PCG transform.
    Candidates.Sort([](const FVector& A,const FVector& Other) {
        return A.Z+.73*A.Size2D()>Other.Z+.73*Other.Size2D();
    });
    FRandomStream Stream(864+int32(Height));
    TArray<FVector> Nodes;
    for (FVector P:Candidates)
    {
        if (P.Z<Height*.42 || Nodes.ContainsByPredicate([P](const FVector& Q){
            return FVector::DistSquared(P,Q)<16.*16.;
        })) continue;
        Nodes.Add(P);
        double Angle=FMath::Atan2(P.Y,P.X)+Stream.FRandRange(-.41f,.41f);
        const float Young=Stream.FRand();
        for (int J=0;J<3;++J)
        {
            Angle+=J==1?1.43:J==2?-2.77:0.;
            const FVector Axis(FMath::Cos(Angle),FMath::Sin(Angle),0.);
            const FVector Side(-Axis.Y,Axis.X,0.);
            const double L=Stream.FRandRange(8.f,22.f);
            const double Half=L*Stream.FRandRange(.14f,.24f);
            const double Fall=Stream.FRandRange(-.73f,.39f);
            const double Roll=Stream.FRandRange(-.59f,.59f);
            const int Tile=Stream.RandRange(0,15);
            const float Green=Stream.FRandRange(.62f,1.24f);
            FVertexID Ids[17][7];
            auto LeafCorner=[&](int K,int N)
            {
                const double T=K/16.,S=(N-3)/3.;
                const FVector Normal=(-Axis*(Fall+.26-.52*T)-Side*(Roll+.36*S)+FVector::UpVector).GetSafeNormal();
                const FVector2D UV((Tile%4+.5+.48*S)/4.,(Tile/4+.019+.962*T)/4.);
                const float Light=Green*(.69f+.31f*float(T));
                return Corner(Ids[K][N],Normal,UV,FVector4f((.04f+.037f*Young)*Light,
                    (.09f+.065f*Young)*Light,.035f*Light,float(T)*.61f));
            };
            for (int K=0;K<=16;++K)
            {
                const double T=K/16.;
                // PI is a float on some targets. Sin(PI) may be slightly
                // negative, outside the domain of the fractional power.
                const double Spread=FMath::Clamp(FMath::Sin(UE_DOUBLE_PI*T),0.,1.);
                double Width=Half*FMath::Max(.015,FMath::Pow(Spread,.7))*(1.25-.53*T);
                // Narrow smoothly into the drip tip, as in tools/kibale.py.
                Width*=1.-.58*FMath::SmoothStep(.70,.95,T);
                for (int N=0;N<7;++N)
                {
                    const double S=(N-3)/3.;
                    const double Rise=L*(Fall*T+.26*T*(1.-T))+Width*(Roll*S+.18*S*S);
                    const FVector Blade=P+Axis*(L*T)+Side*(S*Width)+FVector(0,0,Rise);
                    checkf(!Blade.ContainsNaN(),TEXT("Invalid leaf coordinate in %s"),Label);
                    Ids[K][N]=B.AppendVertex(Blade);
                    if (K && N)
                    {
                        B.AppendTriangle(LeafCorner(K-1,N-1),LeafCorner(K-1,N),LeafCorner(K,N-1),Crown);
                        B.AppendTriangle(LeafCorner(K,N-1),LeafCorner(K-1,N),LeafCorner(K,N),Crown);
                    }
                }
            }
        }
        if (Nodes.Num()>=36) break;
    }
    check(!Nodes.IsEmpty());
    UE_LOG(LogTemp,Display,TEXT("Primal: %s stem %d tris, %d leaves"),Label,Input->Triangles().Num(),3*Nodes.Num());
    Result->CommitMeshDescription(0);
    Result->Build(false);
    Save(Result);
    return Result;
}

// Only sixteen fixed planting sites in the starting plot. The PCG graph
// varies scale, rotation and which PVE branch model grows at each point.
// It never samples the wider map or depends on the player position.
static void PlantSaplings(APrimalForest* Forest,UMaterial* Sapwood,UMaterial* Leaves)
{
    auto* Fork=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Primal/Botany/SM_RiverFork.SM_RiverFork"));
    auto* Stem=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Primal/Botany/SM_RiverSapling.SM_RiverSapling"));
    if (!Fork || !Stem)
    {
        UE_LOG(LogTemp,Error,TEXT("Build both PVE saplings with tools/kibale_pve.py before importing the forest."));
        return;
    }
    Fork=BankSapling(Fork,TEXT("SM_BankFork"),Sapwood,Leaves);
    Stem=BankSapling(Stem,TEXT("SM_BankStem"),Sapwood,Leaves);
    auto* Graph=Asset<UPCGGraph>(TEXT("Botany/PCG_FigMargin"));
    // The Create Points settings are reflected, but its class accessor
    // isn't exported by the binary distribution of the PCG plugin.
    auto* Class=LoadClass<UPCGSettings>(nullptr,TEXT("/Script/PCG.PCGCreatePointsSettings"));
    check(Class);
    UPCGSettings* Source=nullptr;
    auto* A=Graph->AddNodeOfType(Class,Source);
    auto* Samples=static_cast<UPCGCreatePointsSettings*>(Source);
    const FVector2D Sites[]={
        {195,-218},{234,-184},{324,489},{394,526},{612,245},{664,218},{839,472},{578,-412},
        {630,-396},{697,-434},{1041,149},{1097,194},{722,705},{754,638},{900,-311},{911,-254}
    };
    // Create Points initializes a point at the world origin in its
    // constructor. Only the sites surveyed on the bank should survive.
    Samples->PointsToCreate.Reset(UE_ARRAY_COUNT(Sites));
    for (auto S:Sites)
    {
        FVector Location=Forest->Spawn+FVector(S.X,S.Y,0.);
        Location.Z=Forest->HeightAt(Location)-6.;
        auto& Point=Samples->PointsToCreate.AddDefaulted_GetRef();
        Point.Transform=FTransform(Location);
        Point.Density=1.f;
        Point.Seed=Forest->Seed+int(S.X)*311+int(S.Y);
    }
    UPCGTransformPointsSettings* Vary=nullptr;
    auto* B=Graph->AddNodeOfType(Vary);
    Vary->RotationMin=FRotator(-11.,-180.,-9.);
    Vary->RotationMax=FRotator(11.,180.,9.);
    Vary->ScaleMin=FVector(.59);
    Vary->ScaleMax=FVector(1.32);
    Vary->bUniformScale=true;
    UPCGStaticMeshSpawnerSettings* Spawner=nullptr;
    auto* C=Graph->AddNodeOfType(Spawner);
    Spawner->SetMeshSelectorType(UPCGMeshSelectorWeighted::StaticClass());
    Spawner->bSynchronousLoad=true;
    auto* Selection=CastChecked<UPCGMeshSelectorWeighted>(Spawner->MeshSelectorParameters);
    Selection->MeshEntries.Reset();
    Selection->MeshEntries.Emplace(TSoftObjectPtr<UStaticMesh>(Fork),3);
    Selection->MeshEntries.Emplace(TSoftObjectPtr<UStaticMesh>(Stem),1);
    A->SetNodePosition(0,180);
    B->SetNodePosition(340,180);
    C->SetNodePosition(660,180);
    check(Graph->AddEdge(A,TEXT("Out"),B,TEXT("In")));
    check(Graph->AddEdge(B,TEXT("Out"),C,TEXT("In")));
    Graph->PostEditChange();
    Save(Graph);
    auto* Scatter=NewObject<UPCGComponent>(Forest,TEXT("Fig margin"),RF_Transactional);
    Scatter->SetGraphLocal(Graph);
    Forest->AddInstanceComponent(Scatter);
    Scatter->RegisterComponent();
}

void ConfigureMist(UExponentialHeightFogComponent* Fog,float SunScale=1.f)
{
    // Let the foreground retain its colour while distant tree layers fade.
    Fog->SetFogDensity(.010f);
    Fog->SetStartDistance(970.f);
    Fog->SetFogInscatteringColor(FLinearColor(.062f*SunScale,.09f*SunScale,.084f*SunScale));
    Fog->SetVolumetricFogStartDistance(320.f);
    Fog->SetVolumetricFogNearFadeInDistance(415.f);
    Fog->SetVolumetricFogExtinctionScale(.82f);
    Fog->SetFogHeightFalloff(.44f);
    Fog->SetVolumetricFogScatteringDistribution(.73f);
    Fog->SetVolumetricFog(true);
    Fog->SetVolumetricFogDistance(7500);
}

void Populate(UWorld* World)
{
    auto* Forest=World->SpawnActor<APrimalForest>();
    Forest->DaylightStops=13.f;
    const float SunScale=FMath::Exp2(Forest->DaylightStops);
    Forest->SetActorLabel(TEXT("River valley"));
    Forest->Chimp=LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/Primal/Chimp/SK_Chimp.SK_Chimp"));
    if (!Forest->Chimp) Forest->Chimp=Chimp();
    FReader R(TEXT("Intermediate/Valley/scene.bin"));
    Forest->Seed=R.Int();
    auto Spawn=R.Read<float>();
    Forest->Spawn=ReadVec(Spawn.GetData())*100;
    Forest->Heights=R.Read<float>();
    Forest->Water=R.Read<float>();
    for (float& H:Forest->Heights) H*=100;
    for (float& H:Forest->Water) H*=100;
    auto Trees=R.Read<float>();
    for (int I=0;I<Trees.Num();I+=6)
    {
        auto& Trunk=Forest->Trees.AddDefaulted_GetRef();
        Trunk.Base=ReadVec(&Trees[I])*100;
        Trunk.Radius=Trees[I+3]*100;
        Trunk.Height=Trees[I+4]*100;
    }
    Forest->Interaction=Asset<UMaterialParameterCollection>(TEXT("Materials/MPC_Forest"));
    auto& Field=Forest->Interaction->VectorParameters.AddDefaulted_GetRef();
    Field.ParameterName=TEXT("Chimp");
    Field.DefaultValue=FLinearColor(0,0,-100000,0);
    AddContactFields(Forest->Interaction);
    // -MeshGround draws the soil with the meshes that stood here before the landscape.
    const bool Meshes=FParse::Param(FCommandLine::Get(),TEXT("MeshGround"));
    auto* Ground=ValleyMaterial(Meshes?TEXT("ForestFloor"):TEXT("Terrain"),Forest->Interaction);
    auto* Falls=FallMaterial();
    auto* Foliage=ValleyMaterial(TEXT("Greenery"),Forest->Interaction);
    auto* Undergrowth=ValleyMaterial(TEXT("Undergrowth"),Forest->Interaction);
    auto* Limbs=ValleyMaterial(TEXT("Branches"),Forest->Interaction);
    auto* Litter=ValleyMaterial(TEXT("Litter"),Forest->Interaction);
    auto* Bark=ValleyMaterial(TEXT("Bark"),Forest->Interaction);
    auto* Stone=ValleyMaterial(TEXT("Stone"),Forest->Interaction);
    auto* Water=ValleyMaterial(TEXT("River"),Forest->Interaction);
    TMap<FString,UMaterial*> Scans;
    for (const TCHAR* Key:ScanNames)
        if (!IsMissing(Key)) Scans.Add(Key,ValleyMaterial(Key,Forest->Interaction));
    for (const TCHAR* Key:LeafNames)
        if (!IsMissing(Key)) Scans.Add(Key,ValleyMaterial(Key,Forest->Interaction));
    for (const TCHAR* Key:CritterNames)
        if (!IsMissing(Key)) Scans.Add(Key,CritterMaterial(Key,Forest->Interaction));
    for (const TCHAR* Key:FigNames)
        Scans.Add(Key,ValleyMaterial(Key,Forest->Interaction));
    TMap<FString,UMaterial*> Slender;
    for (const TCHAR* Key:ScanNames)
        if (IsTree(Key)) Slender.Add(Key,ValleyMaterial(Key,Forest->Interaction,true));
    auto Attach=[Forest](UStaticMeshComponent* C,UStaticMesh* S)
    {
        C->SetMobility(EComponentMobility::Static);
        C->SetupAttachment(Forest->GetRootComponent());
        C->SetStaticMesh(S);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Forest->AddInstanceComponent(C);
        C->RegisterComponent();
    };
    for (int I=0;I<65;++I)
    {
        bool Wet=I==64;
        if (!Wet && !Meshes)
        {
            for (int K=0;K<3;++K) R.Read<float>();
            R.Read<int32>();
            continue;
        }
        FString Label=Wet?TEXT("River"):FString::Printf(TEXT("Ground%02d"),I);
        auto* C=NewObject<UStaticMeshComponent>(Forest,*Label,RF_Transactional);
        C->SetCastShadow(!Wet);
        Attach(C,Mesh(R,Label,Wet?Water:Ground,false,Wet,!Wet,nullptr,Wet?&Forest->WaterSurface:nullptr));
    }
    Forest->IndexTrees();
    if (!Meshes) Terrain(World,Forest,Ground);
    int Count=R.Int(), Total=0;
    for (int I=0;I<Count;++I)
    {
        FString Kind=R.Label();
        FString Label=FString::Printf(TEXT("%s_%02d"),*Kind,I);
        const bool Bough=Kind==TEXT("bough");
        bool Wood=Bough||Kind==TEXT("liana")||Kind==TEXT("trunk")||Kind==TEXT("log")||Kind==TEXT("root")||
            Kind==TEXT("figcord") || Kind==TEXT("figtwig");
        const bool Ridge=Kind==TEXT("ridge");
        const bool Sapling=Kind==TEXT("sapling");
        auto* Surface=Foliage;
        if (Kind==TEXT("figcord")) Surface=Scans.FindChecked(TEXT("figtwig"));
        else if (Wood) Surface=Bark;
        else if (Kind==TEXT("limb") || Sapling) Surface=Limbs;
        else if (Kind==TEXT("stone") || Ridge) Surface=Stone;
        else if (Kind==TEXT("litter") || Kind==TEXT("duff")) Surface=Litter;
        else if (Kind==TEXT("shoot") || Kind==TEXT("tuft") || Kind==TEXT("grass")) Surface=Undergrowth;
        UMaterial* Scan=Scans.FindRef(Kind);
        if (Scan) Surface=Scan;
        const bool Fall=Kind==TEXT("falls");
        if (Fall) Surface=Falls;
        const bool PlantScan=IsLeafScan(Kind);
        const bool Woody=IsTree(Kind), GroveLeaf=IsGroveLeaf(Kind);
        const bool Critter=IsCritter(Kind), Winged=Kind==TEXT("ms_butterfly") || Kind==TEXT("cc0_pieris"), Web=Kind==TEXT("cc0_web");
        const bool Solid=Wood || (Scan && !PlantScan && !Winged && !Web) || Ridge || GroveLeaf;
        const int Profile=Kind==TEXT("trunk")?Forest->Boles.AddDefaulted():INDEX_NONE;
        auto* S=Mesh(R,Label,Surface,true,false,Solid,Profile==INDEX_NONE?nullptr:&Forest->Boles[Profile]);
        auto* C=NewObject<UHierarchicalInstancedStaticMeshComponent>(Forest,*Label,RF_Transactional);
        C->InstancingRandomSeed=Forest->Seed+I*7919;
        bool Tall=Kind==TEXT("trunk") || Kind==TEXT("limb");
        bool Fine=Surface==Undergrowth || Surface==Litter;
        C->SetCastShadow(!Fine && !Ridge && !Web && !Fall);
        const bool Blade=Kind==TEXT("figleaf");
        C->bAffectDistanceFieldLighting=Solid && !Critter && !Blade && !GroveLeaf && !(Woody && Kind.EndsWith(TEXT("_branch"))) && Kind!=TEXT("figfall") &&
            Kind!=TEXT("figform") && Kind!=TEXT("figtwig");
        if (Surface==Foliage || Surface==Undergrowth || PlantScan || Blade)
        {
            // A few cm of wind movement should not redraw the entire
            // shadow atlas. Keep close brush responsive to the player.
            C->SetWorldPositionOffsetDisableDistance(Woody?5600:2400);
            C->ShadowCacheInvalidationBehavior=EShadowCacheInvalidationBehavior::Rigid;
        }
        int Range=Tall?21500:3380;
        if (Scan) Range=8500;
        if (Kind==TEXT("dry_branches_medium_01")) Range=2250;
        if (Kind.StartsWith(TEXT("pachira"))) Range=6200;
        // A crown never outlives the trunk that carries it.
        if (Woody || Bough || Kind==TEXT("trunk")) Range=62000;
        if (Kind==TEXT("liana")) Range=16000;
        if (const float Far=PlantReach(Kind)) Range=FMath::RoundToInt(Far);
        if (Sapling || Kind==TEXT("palm")) Range=6200;
        if (Ridge || Fall) Range=0;
        if (Kind.StartsWith(TEXT("fig"))) Range=Kind==TEXT("figwood")?9800:5300;
        C->SetCullDistances(Range*3/4,Range);
        TArray<FTransform> Instances;
        int Cells=R.Int();
        for (int J=0;J<Cells;++J)
        {
            auto Rows=R.Read<float>();
            for (int K=0;K<Rows.Num();K+=16)
            {
                const float* P=&Rows[K];
                auto Axis=[P](int A){ return V(P[A],P[4+A],P[8+A]); };
                Instances.Add(FTransform(FMatrix(Axis(2),-Axis(0),Axis(1),Axis(3)*100)));
            }
        }
        Total+=Instances.Num();
        if (Profile!=INDEX_NONE)
        {
            TArray<int32> Near;
            for (const auto& Instance:Instances)
            {
                Near.Reset();
                Forest->Query(Instance.GetLocation(),Near);
                const auto* Id=Near.FindByPredicate([&](int32 T){
                    return Forest->Trees[T].Base.Equals(Instance.GetLocation(),.02);
                });
                check(Id);
                auto& Tree=Forest->Trees[*Id];
                check(Tree.Profile==INDEX_NONE);
                Tree.Profile=Profile;
                Tree.Instance=Instance;
            }
        }
        if (auto* Thin=Woody && !GroveLeaf?Slender.FindRef(Kind):nullptr)
        {
            // The camera looks through the wood of young trees on the ground.
            TArray<FTransform> Young;
            const double Full=S->GetBounds().BoxExtent.Z*2;
            for (int J=Instances.Num()-1;J>=0;--J)
            {
                const FVector At=Instances[J].GetLocation();
                if (Instances[J].GetScale3D().Z*Full>900 || At.Z>Forest->HeightAt(At)+80) continue;
                Young.Add(Instances[J]);
                Instances.RemoveAtSwap(J);
            }
            if (!Young.IsEmpty())
            {
                auto* Few=NewObject<UHierarchicalInstancedStaticMeshComponent>(Forest,*(Label+TEXT("_Young")),RF_Transactional);
                Few->InstancingRandomSeed=C->InstancingRandomSeed+1;
                Few->SetCullDistances(Range*3/4,Range);
                Few->bAffectDistanceFieldLighting=C->bAffectDistanceFieldLighting;
                Attach(Few,S);
                Few->SetMaterial(0,Thin);
                Few->AddInstances(Young,false);
                UE_LOG(LogTemp,Display,TEXT("PRIMAL %s: %d young trees"),*Label,Young.Num());
            }
        }
        Attach(C,S);
        if (!Instances.IsEmpty()) C->AddInstances(Instances,false);
    }
    auto Flight=R.Read<float>();
    for (const auto& Tr:Forest->Trees) check(Forest->Boles.IsValidIndex(Tr.Profile));
    for (int I=0;I<Flight.Num();I+=3) Forest->Flight.Add(ReadVec(&Flight[I])*100);
    // The limbs of tools/boughs.py, with the frame of an instance above.
    const int Boughs=R.Int();
    for (int I=0;I<Boughs;++I)
    {
        auto& Line=Forest->Boughs.AddDefaulted_GetRef().Line;
        const auto Points=R.Read<float>();
        for (int K=0;K<Points.Num();K+=4)
        {
            const FVector P(Points[K+2],-Points[K],Points[K+1]);
            Line.Add(FVector4f(FVector3f(P*100),Points[K+3]*100));
        }
    }
    const auto Owners=R.Read<int32>();
    const auto Shapes=R.Read<int32>();
    const auto Frames=R.Read<float>();
    check(Owners.Num()==Shapes.Num() && Frames.Num()==Owners.Num()*12);
    for (int I=0;I<Owners.Num();++I)
    {
        const float* P=&Frames[12*I];
        auto Axis=[P](int A){ return V(P[A],P[4+A],P[8+A]); };
        auto& Limb=Forest->Limbs.AddDefaulted_GetRef();
        Limb.Tree=Owners[I];
        Limb.Bough=Shapes[I];
        Limb.Instance=FTransform(FMatrix(Axis(2),-Axis(0),Axis(1),Axis(3)*100));
        check(Forest->Trees.IsValidIndex(Limb.Tree) && Forest->Boughs.IsValidIndex(Limb.Bough));
    }
    // Living branches for nests, see tools/nests.py.
    for (int Kinds=R.Int(), K=0;K<Kinds;++K)
    {
        const FString Scan=R.Label();
        const int Stock=R.Int();
        for (int I=0;I<Stock;++I)
        {
            const float Long=R.Read<float>()[0]*100;
            const int32 Id=Forest->Sprigs.AddDefaulted();
            Forest->Sprigs[Id].Long=Long;
            for (int J=0;J<3;++J)
                Forest->Sprigs[Id].Spans.Add(NestMesh(R,FString::Printf(TEXT("Sprig_%02d_%d"),Id,J),
                    Scans.FindChecked(Scan+TEXT("_branch")),Scans.FindChecked(Scan+TEXT("_leaves")),false));
        }
    }
    TArray<UStaticMesh*> Groups;
    for (int Kinds=R.Int(), K=0;K<Kinds;++K)
    {
        const FString Scan=R.Label();
        auto* Twigs=Scans.FindChecked(Scan+TEXT("_branch"));
        auto* Blades=Scans.FindChecked(Scan+TEXT("_leaves"));
        Groups.Add(NestMesh(R,FString::Printf(TEXT("NestGrown_%d"),K),Twigs,Blades,true));
        auto& Kind=Forest->NestKinds.AddDefaulted_GetRef();
        for (int J=0;J<4;++J) Kind.Lining.Add(NestMesh(R,FString::Printf(TEXT("NestLining_%d_%d"),K,J),Twigs,Blades,false));
        Kind.Sprigs=R.Read<int32>();
        for (auto* Knots:{&Kind.Open,&Kind.Woven})
        {
            const auto Points=R.Read<float>();
            for (int I=0;I<Points.Num();I+=3) Knots->Add(ReadVec(&Points[I])*100);
        }
        check(Kind.Sprigs.Num()==APrimalForest::NestBranches && Kind.Open.Num()==8*Kind.Sprigs.Num() && Kind.Woven.Num()==Kind.Open.Num());
    }
    const auto NestKind=R.Read<int32>();
    const auto NestLimb=R.Read<int32>();
    const auto NestFrame=R.Read<float>();
    check(NestKind.Num()==NestLimb.Num() && NestFrame.Num()==NestKind.Num()*12);
    for (int I=0;I<NestKind.Num();++I)
    {
        const float* P=&NestFrame[12*I];
        auto Axis=[P](int A){ return V(P[A],P[4+A],P[8+A]); };
        auto& Site=Forest->Nests.AddDefaulted_GetRef();
        Site.Kind=NestKind[I];
        Site.Limb=NestLimb[I];
        Site.Frame=FTransform(FMatrix(Axis(2),-Axis(0),Axis(1),Axis(3)*100));
        check(Groups.IsValidIndex(Site.Kind) && Forest->Limbs.IsValidIndex(Site.Limb));
        auto* C=NewObject<UStaticMeshComponent>(Forest,*FString::Printf(TEXT("NestGrown_%03d"),I),RF_Transactional);
        C->SetCullDistance(9000);
        C->SetRelativeTransform(Site.Frame);
        Attach(C,Groups[Site.Kind]);
        Site.Grown=C;
    }
    UE_LOG(LogTemp,Display,TEXT("PRIMAL %d places for nests of %d kinds"),Forest->Nests.Num(),Forest->NestKinds.Num());
    Forest->IndexTrees();
    R.Finish();
    World->SpawnActor<APlayerStart>(Forest->Spawn+FVector(0,0,100),FRotator::ZeroRotator);
    PlantSaplings(Forest,Scans.FindChecked(TEXT("figtwig")),Scans.FindChecked(TEXT("figleaf")));
    Airborne(Forest);
    MistBanks(Forest);
    Spray(Forest);
    // The bank gets roughly 102 klux incident sunlight above the canopy.
    // Meter the editor viewport as well as the player's actual camera.
    auto* Meter=World->SpawnActor<APostProcessVolume>();
    Meter->bUnbound=true;
    Meter->SetActorLabel(TEXT("Daylight exposure"));
    auto& PP=Meter->Settings;
    PP.bOverride_AutoExposureMethod=true;
    PP.AutoExposureMethod=AEM_Manual;
    PP.bOverride_AutoExposureApplyPhysicalCameraExposure=true;
    PP.AutoExposureApplyPhysicalCameraExposure=false;
    PP.bOverride_AutoExposureBias=true;
    PP.AutoExposureBias=FPrimalLook().Exposure-Forest->DaylightStops;
    World->SpawnActor<ASkyAtmosphere>();
    const FRotator SunAngle(-32,-75,0);
    auto* Sun=World->SpawnActor<ADirectionalLight>(FVector(0,0,3000),SunAngle);
    auto* L=CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
    L->SetMobility(EComponentMobility::Movable);
    Sun->SetActorRotation(SunAngle);
    L->SetIntensity(12.4f*SunScale);
    L->SetLightSourceAngle(.68f);
    L->SetVolumetricScatteringIntensity(2.14f);
    L->SetShadowAmount(1.f);
    L->ContactShadowLengthInWS=true;
    L->ContactShadowLength=9.f;
    L->SetLightColor(FLinearColor(1,.862f,.704f));
    L->SetAtmosphereSunLight(true);
    L->SetDynamicShadowDistanceMovableLight(7200);
    L->SetDynamicShadowCascades(4);
    auto* Sky=World->SpawnActor<ASkyLight>()->GetLightComponent();
    Sky->SetMobility(EComponentMobility::Movable);
    Sky->SetIntensity(3.66f);
    Sky->SetLowerHemisphereColor(FLinearColor(.108f*SunScale,.127f*SunScale,.095f*SunScale));
    const FRotator BounceAngle(-46,-23,0);
    auto* Fill=World->SpawnActor<ADirectionalLight>(FVector(0,0,2950),BounceAngle);
    Fill->SetActorLabel(TEXT("Canopy bounce"));
    auto* Bounce=CastChecked<UDirectionalLightComponent>(Fill->GetLightComponent());
    Bounce->SetMobility(EComponentMobility::Movable);
    Fill->SetActorRotation(BounceAngle);
    Bounce->SetCastShadows(false);
    Bounce->SetAtmosphereSunLight(false);
    // The unshadowed fill represents diffuse light scattered by the canopy.
    // A second direct specular lobe puts white bands on shaded branches.
    Bounce->SetSpecularScale(0.f);
    Bounce->SetIntensity(1.52f*SunScale);
    Bounce->SetLightColor(FLinearColor(.924f,.979f,1.));
    Bounce->SetVolumetricScatteringIntensity(0);
    auto* Fog=World->SpawnActor<AExponentialHeightFog>()->GetComponent();
    Fog->SetMobility(EComponentMobility::Movable);
    ConfigureMist(Fog,SunScale);
    // The numbers above are fallbacks; the shared look has the final word.
    FPrimalLook().Light(World,SunScale);
    UE_LOG(LogTemp,Display,TEXT("Primal: %d plants and %d climbable trees"),Total,Forest->Trees.Num());
}

// The recordings that tools/sounds.py has cut, as /Game/Primal/Sound/*.
int32 Sounds()
{
    const FString Folder=FPaths::ProjectIntermediateDir()/TEXT("Sounds");
    TArray<FString> Files;
    IFileManager::Get().FindFiles(Files,*(Folder/TEXT("*.wav")),true,false);
    for (const FString& File:Files)
    {
        TArray<uint8> Bytes;
        if (!FFileHelper::LoadFileToArray(Bytes,*(Folder/File))) return 1;
        const FString Name=FPaths::GetBaseFilename(File);
        auto* P=CreatePackage(*(TEXT("/Game/Primal/Sound/")+Name));
        P->FullyLoad();
        auto* Maker=NewObject<USoundFactory>();
        Maker->bAutoCreateCue=false;
        Maker->SuppressImportDialogs();
        const uint8* Start=Bytes.GetData();
        auto* Wave=Cast<USoundWave>(Maker->FactoryCreateBinary(USoundWave::StaticClass(),P,*Name,
            RF_Public|RF_Standalone,nullptr,TEXT("wav"),Start,Start+Bytes.Num(),GWarn));
        if (!Wave) { UE_LOG(LogTemp,Error,TEXT("PRIMAL sound failed %s"),*Name); return 1; }
        // The backgrounds go round. They keep their place while they can't be heard.
        for (const TCHAR* Bed:{TEXT("Day"),TEXT("Insects"),TEXT("Wind"),TEXT("Rain"),TEXT("River1"),TEXT("River2"),TEXT("Under")})
            if (Name==Bed)
            {
                Wave->bLooping=true;
                Wave->VirtualizationMode=EVirtualizationMode::PlayWhenSilent;
            }
        Wave->PostEditChange();
        Save(Wave);
    }
    UE_LOG(LogTemp,Display,TEXT("PRIMAL sounds baked=%d"),Files.Num());
    return Files.Num()?0:1;
}

// Update boundary geometry without touching the level or rebuilding every
// tree and material. For edits to the height grid use the full import.
int32 RebuildGround()
{
    auto* Ground=LoadObject<UMaterial>(nullptr,TEXT("/Game/Primal/Materials/M_ForestFloor.M_ForestFloor"));
    if (!Ground) return 1;
    FReader R(TEXT("Intermediate/Valley/scene.bin"));
    R.Int();
    for (int I=0;I<4;++I) R.Read<float>(); // spawn, elevation, water, trunks
    for (int I=0;I<64;++I)
        Mesh(R,FString::Printf(TEXT("Ground%02d"),I),Ground,false,false,true);
    return 0;
}
}
#endif

int32 UPrimalBakeCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    if (FParse::Param(*Params,TEXT("MistOnly")))
    {
        // A lighting pass shouldn't have to regenerate the forest meshes.
        auto* World=UEditorLoadingAndSavingUtils::LoadMap(FPaths::ProjectContentDir()/TEXT("Primal/RiverValley.umap"));
        if (!World) return 1;
        float Stops=0;
        for (TActorIterator<APrimalForest> It(World);It;++It) Stops=It->DaylightStops;
        const FPrimalLook Look;
        Look.Light(World,FMath::Exp2(Stops));
        for (TActorIterator<APostProcessVolume> It(World);It;++It)
            It->Settings.AutoExposureBias=Look.Exposure-Stops;
        World->MarkPackageDirty();
        return UEditorLoadingAndSavingUtils::SaveMap(World,TEXT("/Game/Primal/RiverValley")) ? 0 : 1;
    }
    if (FParse::Param(*Params,TEXT("GroundOnly"))) return PrimalBake::RebuildGround();
    if (FParse::Param(*Params,TEXT("SurfacesOnly")))
    {
        auto* Fields=LoadObject<UMaterialParameterCollection>(nullptr,TEXT("/Game/Primal/Materials/MPC_Forest.MPC_Forest"));
        if (!Fields) return 1;
        PrimalBake::AddContactFields(Fields);
        for (const TCHAR* Key:{TEXT("Terrain"),TEXT("River"),TEXT("Bark"),TEXT("Branches"),
                               TEXT("Greenery"),TEXT("Undergrowth"),TEXT("Stone"),TEXT("Litter")})
            PrimalBake::ValleyMaterial(Key,Fields);
        for (const TCHAR* Key:PrimalBake::ScanNames)
        {
            if (PrimalBake::IsMissing(Key)) continue;
            PrimalBake::ValleyMaterial(Key,Fields);
            if (PrimalBake::IsTree(Key)) PrimalBake::ValleyMaterial(Key,Fields,true);
        }
        for (const TCHAR* Key:PrimalBake::LeafNames) if (!PrimalBake::IsMissing(Key)) PrimalBake::ValleyMaterial(Key,Fields);
        for (const TCHAR* Key:PrimalBake::CritterNames) if (!PrimalBake::IsMissing(Key)) PrimalBake::CritterMaterial(Key,Fields);
        for (const TCHAR* Key:PrimalBake::FigNames) PrimalBake::ValleyMaterial(Key,Fields);
        PrimalBake::AirMaterial(false);
        PrimalBake::AirMaterial(true);
        PrimalBake::MistMaterial();
        PrimalBake::FallMaterial();
        PrimalBake::Spray(nullptr);
        PrimalBake::SwayMaterial();
        PrimalBake::LensMaterial();
        PrimalBake::RainStreaks();
        return 0;
    }
    if (FParse::Param(*Params,TEXT("CameraOnly")))
    {
        PrimalBake::SwayMaterial();
        PrimalBake::LensMaterial();
        PrimalBake::RainStreaks();
        return 0;
    }
    if (FParse::Param(*Params,TEXT("ContactOnly")))
    {
        auto* Fields=LoadObject<UMaterialParameterCollection>(nullptr,TEXT("/Game/Primal/Materials/MPC_Forest.MPC_Forest"));
        if (!Fields) return 1;
        PrimalBake::AddContactFields(Fields);
        PrimalBake::ValleyMaterial(TEXT("Terrain"),Fields);
        return 0;
    }
    if (FParse::Param(*Params,TEXT("PortraitOnly")))
    {
        PrimalBake::GuardHair(true);
        for (const TCHAR* Variant:{TEXT("male"),TEXT("female"),TEXT("juvenile")})
        {
            PrimalBake::WesternSurface(Variant,false);
            PrimalBake::WesternSurface(Variant,true);
        }
        return 0;
    }
    if (FParse::Param(*Params,TEXT("WesternOnly")))
    {
        auto* Coat=PrimalBake::GuardHair(true);
        for (const TCHAR* Variant:{TEXT("male"),TEXT("female"),TEXT("juvenile")})
            if (!PrimalBake::Chimp(true,Variant,Coat)) return 1;
        return 0;
    }
    if (FParse::Param(*Params,TEXT("LightOnly")))
    {
        auto* Coat=LoadObject<UMaterial>(nullptr,TEXT("/Game/Primal/Character/Western/M_Coat.M_Coat"));
        if (!Coat) return 1;
        for (const TCHAR* Variant:{TEXT("male"),TEXT("female"),TEXT("juvenile")})
            if (!PrimalBake::Chimp(true,Variant,Coat,true)) return 1;
        return 0;
    }
    if (FParse::Param(*Params,TEXT("StrandsOnly")))
    {
        auto* Look=PrimalBake::StrandMaterial();
        for (const TCHAR* Variant:{TEXT("male"),TEXT("female"),TEXT("juvenile")})
            if (!PrimalBake::Strands(Variant,Look)) return 1;
        return 0;
    }
    if (FParse::Param(*Params,TEXT("SoundsOnly"))) return PrimalBake::Sounds();
    if (FParse::Param(*Params,TEXT("CharacterOnly")))
        return PrimalBake::Chimp(true) ? 0 : 1;
    auto* World=UEditorLoadingAndSavingUtils::NewBlankMap(false);
    if (!World) return 1;
    PrimalBake::Populate(World);
    PrimalBake::SwayMaterial();
    PrimalBake::LensMaterial();
    PrimalBake::RainStreaks();
    return UEditorLoadingAndSavingUtils::SaveMap(World,TEXT("/Game/Primal/RiverValley")) ? 0 : 1;
#else
    return 1;
#endif
}
