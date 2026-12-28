// Included by PrimalBakeCommandlet.cpp in the editor-only PrimalBake namespace.
// Moves the skin and every hair with the muscles under them. PrimalMuscle.h
// describes the texture that the game fills each frame. The vertices are found
// by their place in the bind pose, so the meshes need no extra data. Without
// the game's texture the default one is empty and nothing moves.
UMaterialExpressionCustom* MuscleField(UMaterial* M,bool Shading,bool Before=false)
{
    static UTexture2D* Blank=nullptr;
    if (!Blank)
    {
        Blank=Asset<UTexture2D>(TEXT("Character/Western/T_Muscles"));
        TArray<FLinearColor> Empty;
        Empty.Init(FLinearColor(0,0,0,0),PrimalMuscle::Columns*PrimalMuscle::Rows);
        Blank->Source.Init(PrimalMuscle::Columns,PrimalMuscle::Rows,1,1,TSF_RGBA32F,reinterpret_cast<const uint8*>(Empty.GetData()));
        Blank->SRGB=false;
        Blank->CompressionSettings=TC_HDR_F32;
        Blank->MipGenSettings=TMGS_NoMipmaps;
        Blank->Filter=TF_Nearest;
        Blank->NeverStream=true;
        Blank->PostEditChange();
        Save(Blank);
    }
    const int Y=Shading?2050:Before?2850:2450;
    auto* Map=Node<UMaterialExpressionTextureObjectParameter>(M,-3300,Y);
    Map->ParameterName=TEXT("Muscles");
    Map->Texture=Blank;
    Map->SamplerType=SAMPLERTYPE_LinearColor;
    auto* Field=Node<UMaterialExpressionCustom>(M,-2700,Y);
    Field->Description=Shading?TEXT("Light on the muscles under the coat"):TEXT("Muscles under the coat");
    Field->OutputType=Shading?CMOT_Float4:CMOT_Float3;
    Field->Inputs.Reset();
    auto Pin=[&](FName Label,UMaterialExpression* E){
        auto& I=Field->Inputs.AddDefaulted_GetRef();
        I.InputName=Label;
        I.Input.Connect(0,E);
    };
    Pin("Muscles",Map);
    Pin("P",Node<UMaterialExpressionPreSkinnedPosition>(M,-3300,Y+130));
    if (Shading) Pin("N",Node<UMaterialExpressionVertexNormalWS>(M,-3300,Y+220));
    // The body is symmetrical, so only one side and the belly can be near.
    FString Code=FString::Printf(TEXT("const int perSide=%d, start=%d; const float groove=%.4f, fade=%.4f;\n"),
        PrimalMuscle::PerSide,Before?PrimalMuscle::Count:0,PrimalMuscle::Groove,PrimalMuscle::EdgeWidth);
    Code+=TEXT(R"(
        float3 move=0., tilt=0.;
        float hollow=0.;
        int first=P.y>=0. ? 0 : perSide;
        [loop] for (int i=0;i<=perSide;++i)
        {
            int row=start+(i<perSide ? first+i : 2*perSide);
            float4 centre=Muscles.Load(int3(0,row,0)), axis=Muscles.Load(int3(1,row,0));
            float3 d=P-centre.xyz;
            float along=dot(d,axis.xyz), len=max(1e-6,dot(axis.xyz,axis.xyz)), fat=axis.w*axis.w;
            float q=dot(d,d)*fat+along*along*(1.-fat/len);
            float side=(i<perSide ? abs(P.y) : 1e6)-centre.w;
            if (axis.w<=0. || q>=1. || side<=0.) continue;
            float s=saturate(side/fade), mask=s*s*(3.-2.*s);
            float e=1.-q*q, f=e*e*(1.-groove*q*q);
            float3 push=Muscles.Load(int3(2,row,0)).xyz;
            move+=push*(f*mask);
    )");
    if (Shading) Code+=TEXT(R"(
            float slope=-2.*q*e*(2.*(1.-groove*q*q)+groove*e);
            float3 g=(d*fat+axis.xyz*(along*(1.-fat/len)))*(2.*slope*mask);
            g.y+=(P.y>=0. ? 1. : -1.)*f*6.*s*(1.-s)/fade;
            float4 r=Muscles.Load(int3(3,row,0));
            g+=2.*cross(r.xyz,cross(r.xyz,g)+r.w*g);
            float scale=max(.1,Muscles.Load(int3(2,row,0)).w);
            tilt-=g*(dot(push,N)/scale);
            hollow+=length(push)/scale*max(0.,-f)*mask;
    )");
    Code+=Shading?TEXT("} return float4(tilt,hollow);"):TEXT("} return move;");
    Field->Code=Code;
    return Field;
}

UMaterialExpression* MusclePush(UMaterial* M)
{
    auto* Frame=Node<UMaterialExpressionPreviousFrameSwitch>(M,-2300,2550);
    Frame->CurrentFrame.Connect(0,MuscleField(M,false));
    Frame->PreviousFrame.Connect(0,MuscleField(M,false,true));
    return Frame;
}

UMaterialExpressionVertexInterpolator* MuscleLight(UMaterial* M)
{
    auto* V=Node<UMaterialExpressionVertexInterpolator>(M,-2300,2050);
    V->Input.Connect(0,MuscleField(M,true));
    return V;
}
