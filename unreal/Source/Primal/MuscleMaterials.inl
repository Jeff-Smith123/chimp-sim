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
    FString Code=FString::Printf(TEXT("const int perSide=%d, start=%d; const float groove=%.4f, firmGroove=%.4f, fade=%.4f, reach2=%.4f;\n"),
        PrimalMuscle::PerSide,Before?PrimalMuscle::Count:0,PrimalMuscle::Groove,PrimalMuscle::FirmGroove,PrimalMuscle::EdgeWidth,PrimalMuscle::Reach*PrimalMuscle::Reach);
    Code+=TEXT(R"(
        float3 move=0., tilt=0.;
        float crown=0.;
        int first=P.y>=0. ? 0 : perSide;
        [loop] for (int i=0;i<=perSide;++i)
        {
            int row=start+(i<perSide ? first+i : 2*perSide);
            float4 centre=Muscles.Load(int3(0,row,0));
            float3 d=P-centre.xyz;
            float side=(i<perSide ? abs(P.y) : 1e6)-centre.w;
            // Most muscles are far away. Pass them by before reading more.
            [branch] if (side<=0. || dot(d,d)>=reach2) continue;
            float4 axis=Muscles.Load(int3(1,row,0));
            float along=dot(d,axis.xyz), len=max(1e-6,dot(axis.xyz,axis.xyz)), fat=axis.w*axis.w;
            float q=dot(d,d)*fat+along*along*(1.-fat/len);
            if (axis.w<=0. || q>=1.) continue;
            float s=saturate(side/fade), mask=s*s*(3.-2.*s);
            float4 push4=Muscles.Load(int3(2,row,0));
            float3 push=push4.xyz;
            float e=1.-q, h=1.-q*q, f=lerp(e*e*(1.-groove*q),h*h*(1.-firmGroove*q*q),push4.w);
            move+=push*(f*mask);
    )");
    if (Shading) Code+=TEXT(R"(
            float slope=lerp(-e*(2.*(1.-groove*q)+groove*e),-2.*q*h*(2.*(1.-firmGroove*q*q)+firmGroove*h),push4.w);
            float3 g=(d*fat+axis.xyz*(along*(1.-fat/len)))*(2.*slope*mask);
            g.y+=(P.y>=0. ? 1. : -1.)*f*6.*s*(1.-s)/fade;
            float4 r=Muscles.Load(int3(3,row,0));
            float scale=max(.1,dot(r,r));
            r/=sqrt(scale);
            g+=2.*cross(r.xyz,cross(r.xyz,g)+r.w*g);
            tilt-=g*(dot(push,N)/scale);
            crown+=length(push)/scale*max(0.,f)*mask;
    )");
    Code+=Shading?TEXT(R"(}
        // Light comes from above, so a flank that leans down goes black long
        // before its shape needs it. Ease steep slopes, those most of all.
        tilt/=1.+.35*length(tilt);
        if (tilt.z<0.) tilt.z/=1.-4.*tilt.z;
        return float4(tilt,crown);)"):TEXT("} return move;");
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

// Under the trees nearly all light falls from above, and black hair shows form
// mainly by its sheen. Hair stretched over a tense muscle shines, and the flank
// that turns away from the sky and the viewer goes dark. Keep this faint: much
// more and the muscles look like pale pads instead of parts of one body.
#define MUSCLE_SHEEN TEXT("clamp((1.+.045*Muscle.w)*exp2(1.15*dot(Muscle.xyz,normalize(float3(0,0,1)+.6*Parameters.CameraVector))),.82,1.38)")

UMaterialExpressionVertexInterpolator* MuscleLight(UMaterial* M)
{
    auto* V=Node<UMaterialExpressionVertexInterpolator>(M,-2300,2050);
    V->Input.Connect(0,MuscleField(M,true));
    return V;
}
