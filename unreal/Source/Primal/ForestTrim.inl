// A nest twig wraps U from 0 to .12 around the stem and repeats V along it.
// Carry both species at their original texel density, with five source texels
// of gutter at either side. Only the two narrow bands are read in play.
constexpr int BarkSize=2048, SheetWidth=512, Gutter=5;
static const TCHAR* const BarkNames[]={TEXT("tree_small_02_branch"),TEXT("island_tree_01_branch")};

template<typename T> static T* Expression(UMaterial* Material,int X,int Y)
{
    auto* Node=NewObject<T>(Material);
    Node->MaterialExpressionEditorX=X;
    Node->MaterialExpressionEditorY=Y;
    Material->GetExpressionCollection().AddExpression(Node);
    return Node;
}

static void Pin(UMaterialExpressionCustom* Node,FName Key,UMaterialExpression* Value,int Output=0)
{
    auto& Pin=Node->Inputs.AddDefaulted_GetRef();
    Pin.InputName=Key;
    Pin.Input.Connect(Output,Value);
}

static UTexture2D* Sheet(const FString& Name,TArray<FColor>& Pixels,bool Color)
{
    auto* Result=Generate<UTexture2D>(Name);
    Result->Source.Init(SheetWidth,BarkSize,1,1,TSF_BGRA8,reinterpret_cast<const uint8*>(Pixels.GetData()));
    Result->SRGB=Color;
    Result->CompressionNoAlpha=!Color;
    Result->CompressionSettings=TC_BC7;
    Result->MipGenSettings=TMGS_SimpleAverage;
    Result->PostEditChange();
    Save(Result);
    return Result;
}

static UMaterial* TwigMaterial()
{
    TArray<FColor> Color,Detail;
    Color.SetNumUninitialized(SheetWidth*BarkSize);
    Detail.SetNumUninitialized(SheetWidth*BarkSize);
    for (int Band=0;Band<2;++Band)
    {
        auto Read=[Band](const TCHAR* Suffix,TArray64<uint8>& Bytes)
        {
            const FString Key=FString(TEXT("T_"))+BarkNames[Band]+Suffix;
            auto* Source=LoadObject<UTexture2D>(nullptr,*(TEXT("/Game/Primal/Environment/")+Key+TEXT(".")+Key));
            return Source && Source->Source.GetFormat()==TSF_BGRA8 &&
                Source->Source.GetSizeX()==BarkSize && Source->Source.GetSizeY()==BarkSize &&
                Source->Source.GetMipData(Bytes,0) && Bytes.Num()==BarkSize*BarkSize*4;
        };
        TArray64<uint8> RGB,Normal,ORM;
        if (!Read(TEXT("_Diffuse"),RGB) || !Read(TEXT("_nor_dx"),Normal) || !Read(TEXT("_orm_Diffuse"),ORM))
            return nullptr;
        const auto* A=reinterpret_cast<const FColor*>(RGB.GetData());
        const auto* B=reinterpret_cast<const FColor*>(Normal.GetData());
        const auto* C=reinterpret_cast<const FColor*>(ORM.GetData());
        for (int Y=0;Y<BarkSize;++Y)
            for (int X=0;X<SheetWidth/2;++X)
            {
                const int I=Y*BarkSize+(X+BarkSize-Gutter)%BarkSize;
                const int J=Y*SheetWidth+X+Band*SheetWidth/2;
                Color[J]=FColor(A[I].R,A[I].G,A[I].B,C[I].R);
                Detail[J]=FColor(B[I].R,B[I].G,C[I].G,255);
            }
    }
    auto* Base=LoadObject<UMaterial>(nullptr,TEXT("/Game/Primal/Materials/M_tree_small_02_branch.M_tree_small_02_branch"));
    if (!Base) return nullptr;
    auto* M=Generate<UMaterial>(TEXT("M_TwigTrim"),Base);
    UMaterialExpressionTextureSample *Albedo=nullptr,*Bump=nullptr,*Maps=nullptr;
    for (UMaterialExpression* E:M->GetExpressions())
        if (auto* T=Cast<UMaterialExpressionTextureSample>(E))
        {
            const FString Name=GetNameSafe(T->Texture);
            if (!Name.StartsWith(TEXT("T_tree_small_02_branch"))) continue;
            if (Name.Contains(TEXT("_orm_"))) Maps=T;
            else if (Name.EndsWith(TEXT("_nor_dx"))) Bump=T;
            else Albedo=T;
        }
    if (!Maps || !Bump || !Albedo) return nullptr;
    Albedo->Texture=Sheet(TEXT("T_TwigColorAO"),Color,true);
    Bump->Texture=Sheet(TEXT("T_TwigNormalRoughness"),Detail,false);
    Bump->SamplerType=SAMPLERTYPE_LinearColor;
    // Preserve the existing wetting, colour and contact responses.
    int Replaced=0;
    for (UMaterialExpression* E:M->GetExpressions())
        if (auto* Code=Cast<UMaterialExpressionCustom>(E))
            for (auto& Input:Code->Inputs)
                if (Input.Input.Expression==Maps)
                {
                    if (Input.InputName==TEXT("Maps")) Input.Input.Connect(4,Albedo);
                    else if (Input.InputName==TEXT("R")) Input.Input.Connect(3,Bump);
                    else return nullptr;
                    ++Replaced;
                }
    if (Replaced!=2) return nullptr;
    M->GetExpressionCollection().RemoveExpression(Maps);
    auto* Decode=Expression<UMaterialExpressionCustom>(M,-430,560);
    Decode->Inputs.Reset();
    Decode->OutputType=CMOT_Float3;
    Decode->Description=TEXT("Tangent normal from trim");
    Decode->Code=TEXT("float2 xy=Packed.rg*2.-1.;return float3(xy,sqrt(saturate(1.-dot(xy,xy))));");
    Pin(Decode,TEXT("Packed"),Bump);
    auto* D=M->GetEditorOnlyData();
    D->AmbientOcclusion.Connect(4,Albedo);
    D->Normal.Connect(0,Decode);
    M->PostEditChange();
    Save(M);
    return M;
}

static bool Trim(APrimalForest& Forest)
{
    TSet<UStaticMesh*> Meshes;
    for (auto& Sprig:Forest.Sprigs) for (UStaticMesh* M:Sprig.Spans) Meshes.Add(M);
    for (auto& Kind:Forest.NestKinds) for (UStaticMesh* M:Kind.Lining) Meshes.Add(M);
    for (auto& Nest:Forest.Nests) if (Nest.Grown) Meshes.Add(Nest.Grown->GetStaticMesh());
    TMap<UStaticMesh*,int> Bands;
    // Validate every wood corner before committing any remap.
    for (auto* Mesh:Meshes)
    {
        if (!Mesh || !Mesh->GetMeshDescription(0)) return false;
        const FString Name=GetNameSafe(Mesh->GetMaterial(0));
        if (Name==TEXT("M_TwigTrim")) continue;
        const int Band=Name==FString(TEXT("M_"))+BarkNames[0]?0:Name==FString(TEXT("M_"))+BarkNames[1]?1:-1;
        if (Band<0) { UE_LOG(LogTemp,Error,TEXT("Unsupported branch material %s"),*Name); return false; }
        const auto& Data=*Mesh->GetMeshDescription(0);
        const auto UV=FStaticMeshConstAttributes(Data).GetVertexInstanceUVs();
        for (auto Face:Data.Triangles().GetElementIDs()) if (Data.GetTrianglePolygonGroup(Face).GetValue()==0)
            for (auto Id:Data.GetTriangleVertexInstances(Face))
                if (UV[Id].X<-.0001f || UV[Id].X>.1201f) return false;
        Bands.Add(Mesh,Band);
    }
    // A second pass can regenerate the combined forms from the same trim.
    if (Bands.IsEmpty()) return true;
    auto* Material=TwigMaterial();
    if (!Material) return false;
    int Corners=0;
    double MaxTexelError=0.;
    for (auto& Pair:Bands)
    {
        auto* Mesh=Pair.Key;
        auto& Data=*Mesh->GetMeshDescription(0);
        auto UV=FStaticMeshAttributes(Data).GetVertexInstanceUVs();
        const int Origin=Gutter+Pair.Value*SheetWidth/2;
        TSet<FVertexInstanceID> Done;
        for (auto Face:Data.Triangles().GetElementIDs()) if (Data.GetTrianglePolygonGroup(Face).GetValue()==0)
            for (auto Id:Data.GetTriangleVertexInstances(Face))
            {
                if (Done.Contains(Id)) continue;
                Done.Add(Id);
                FVector2f At=UV[Id];
                const double Old=At.X*BarkSize;
                At.X=float((Origin+Old)/SheetWidth);
                MaxTexelError=FMath::Max(MaxTexelError,FMath::Abs(At.X*SheetWidth-Origin-Old));
                UV[Id]=At;
                ++Corners;
            }
        Mesh->GetStaticMaterials()[0].MaterialInterface=Material;
        Mesh->CommitMeshDescription(0);
        Mesh->Build(false);
        Save(Mesh);
    }
    UE_LOG(LogTemp,Display,TEXT("FOREST trim meshes=%d corners=%d bands=2 sheets=2 width=%d height=%d maxTexelError=%.7f"),Bands.Num(),Corners,SheetWidth,BarkSize,MaxTexelError);
    return MaxTexelError<.001 && Corners>0;
}

