// Included by PrimalBakeCommandlet.cpp in the editor-only PrimalBake namespace.
// UV0 retains the supplied atlas. UV1 follows facial and digit landmarks
// or the corneal projection. UV2 contains skin and dorsal finger masks.
// UV3 carries three nearby animated samples and their weights, unpacked
// per vertex before interpolation. Full precision UVs keep both exact.
FVector2f CoatChart(FVector3f P,const TArray<FVector3f>& Centres)
{
    float Dist[]={FLT_MAX,FLT_MAX,FLT_MAX};
    int Index[]={0,0,0};
    for (int I=0;I<Centres.Num();++I)
    {
        const float D=(P-Centres[I]).SizeSquared();
        if (D>=Dist[2]) continue;
        int Slot=2;
        while (Slot>0 && D<Dist[Slot-1])
        {
            Dist[Slot]=Dist[Slot-1];
            Index[Slot]=Index[Slot-1];
            --Slot;
        }
        Index[Slot]=I;
        Dist[Slot]=D;
    }
    for (float& D:Dist) D=1.f/FMath::Square(D+36.f);
    const float Unit=1023.f/(Dist[0]+Dist[1]+Dist[2]);
    const int A=FMath::RoundToInt(Dist[0]*Unit);
    const int B=FMath::Min(1023-A,FMath::RoundToInt(Dist[1]*Unit));
    // 5 bits per index, 10 per weight. The last weight is implicit.
    return FVector2f(float(Index[0]+32*Index[1]+1024*Index[2])/32768.f,
                     float(A+1024*B)/1048576.f);
}

UMaterialExpressionCustom* CoatSamples(UMaterial* M)
{
    auto* Chart=Node<UMaterialExpressionTextureCoordinate>(M,-2820,-855);
    Chart->CoordinateIndex=3;
    auto* Field=Node<UMaterialExpressionCustom>(M,-2310,-490);
    Field->OutputType=CMOT_Float1;
    Field->Description=TEXT("Water carried by the animated coat");
    Field->Inputs.SetNum(9);
    Field->Inputs[0].InputName=TEXT("Chart");
    Field->Inputs[0].Input.Connect(0,Chart);
    for (int I=0;I<8;++I)
    {
        auto* Vec=Node<UMaterialExpressionVectorParameter>(M,-2820,-662+I*205);
        Vec->ParameterName=FName(*FString::Printf(TEXT("Moisture%d"),I));
        Vec->DefaultValue=FLinearColor::Black;
        Vec->bUseCustomPrimitiveData=true;
        Vec->PrimitiveDataIndex=I*4;
        Field->Inputs[I+1].InputName=Vec->ParameterName;
        Field->Inputs[I+1].Input.Connect(0,Vec);
    }
    Field->Code=TEXT(R"(
        uint2 bits=uint2(round(Chart*float2(32768.,1048576.)));
        uint3 id=min(uint3(bits.x&31u,(bits.x>>5)&31u,bits.x>>10),23u);
        float2 w=float2(bits.y&1023u,bits.y>>10)/1023.;
        float3 groups[8]={Moisture0.rgb,Moisture1.rgb,Moisture2.rgb,Moisture3.rgb,
                          Moisture4.rgb,Moisture5.rgb,Moisture6.rgb,Moisture7.rgb};
        float3 m=float3(groups[id.x/3u][id.x%3u],groups[id.y/3u][id.y%3u],groups[id.z/3u][id.z%3u]);
        return saturate(dot(m,float3(w,1.-w.x-w.y)));
    )");
    return Field;
}

UMaterialExpressionVertexInterpolator* ToPixel(UMaterial* M,UMaterialExpression* Source)
{
    auto* V=Node<UMaterialExpressionVertexInterpolator>(M,-1940,-330);
    V->Input.Connect(0,Source);
    return V;
}

UTexture2D* CharacterDetail(const FString& Name,bool Normal=false)
{
    const FString AssetPath=TEXT("Character/Western/T_")+Name;
    // The iris and the hand maps are shared across all three variants.
    static TMap<FString,TWeakObjectPtr<UTexture2D>> Imported;
    if (auto* Existing=Imported.FindRef(Name).Get()) return Existing;
    FImage Image;
    const FString Source=FPaths::ProjectDir()/TEXT("Intermediate/Western")/(Name+TEXT(".png"));
    if (!FImageUtils::LoadImage(*Source,Image)) UE_LOG(LogTemp,Fatal,TEXT("Missing %s"),*Source);
    auto* T=Asset<UTexture2D>(AssetPath);
    T->Source.Init(Image);
    T->SRGB=false;
    T->CompressionSettings=Normal?TC_Normalmap:TC_Masks;
    T->CompressionNoAlpha=true;
    T->LODGroup=Normal?TEXTUREGROUP_CharacterNormalMap:TEXTUREGROUP_Character;
    T->AddressX=T->AddressY=TA_Clamp;
    T->PostEditChange();
    Save(T);
    Imported.Add(Name,T);
    return T;
}

UMaterialExpressionScalarParameter* LightUnits(UMaterial* M)
{
    auto* Unit=Node<UMaterialExpressionScalarParameter>(M,-1020,1660);
    Unit->ParameterName=TEXT("DaylightScale");
    Unit->bUseCustomPrimitiveData=true;
    Unit->PrimitiveDataIndex=PrimalCoat::LightScaleIndex;
    Unit->DefaultValue=1.f;
    return Unit;
}

UMaterial* WesternSurface(const FString& Variant,bool Eyes)
{
    const FString Surface=Variant+(Eyes?TEXT("_eyes"):TEXT("_fur"));
    auto* M=Asset<UMaterial>(TEXT("Character/Western/M_")+Surface);
    M->SetUsageByFlag(MATUSAGE_SkeletalMesh,true);
    auto* D=M->GetEditorOnlyData();
    auto* UV=Node<UMaterialExpressionTextureCoordinate>(M,-1560,-370);
    auto* Detail=Node<UMaterialExpressionTextureCoordinate>(M,-1560,-535);
    Detail->CoordinateIndex=1;
    int Row=-620;
    auto Sample=[&](UTexture2D* T,EMaterialSamplerType Type,UMaterialExpression* Coordinates){
        auto* N=Node<UMaterialExpressionTextureSample>(M,-1130,Row);
        Row+=282;
        N->Texture=T;
        N->SamplerType=Type;
        N->Coordinates.Connect(0,Coordinates);
        return N;
    };
    auto* Albedo=Sample(ChimpMap(TEXT("ALB"),TC_Default,Surface),SAMPLERTYPE_Color,UV);
    auto* Grain=Sample(ChimpMap(TEXT("RGH"),TC_Masks,Surface),SAMPLERTYPE_Masks,UV);
    auto* Normal=Sample(ChimpMap(TEXT("NRM"),TC_Normalmap,Surface),SAMPLERTYPE_Normal,UV);
    auto Code=[&](int Y,const TCHAR* Label,const TCHAR* Text,ECustomMaterialOutputType Type=CMOT_Float3){
        auto* C=Node<UMaterialExpressionCustom>(M,-510,Y);
        C->Inputs.Reset();
        C->Description=Label;
        C->Code=Text;
        C->OutputType=Type;
        return C;
    };
    auto In=[](UMaterialExpressionCustom* C,FName Key,UMaterialExpression* E,int Output=0){
        auto& I=C->Inputs.AddDefaulted_GetRef();
        I.InputName=Key;
        I.Input.Connect(Output,E);
    };
    if (Eyes)
    {
        auto* Iris=Sample(CharacterDetail(TEXT("iris")),SAMPLERTYPE_Masks,Detail);
        auto* Color=Code(-510,TEXT("Radial iris fibres and limbus"),TEXT(R"(
            float3 iris=float3(.054,.027,.014)*Optic.r;
            float3 globe=lerp(max(Base*.28,float3(.016,.009,.007)),float3(.006,.004,.003),Optic.g);
            return Coord.x>2. ? lerp(globe+iris,.0015,Optic.b) : Base*1.12;
        )"));
        In(Color,"Coord",UV);
        In(Color,"Base",Albedo);
        In(Color,"Optic",Iris);
        D->BaseColor.Connect(0,Color);
        auto* Shine=Code(-130,TEXT("Corneal gloss"),TEXT("return Coord.x>2.? .115 : clamp(.23+.61*Grain.r,.29,.65);"),CMOT_Float1);
        In(Shine,"Coord",UV);
        In(Shine,"Grain",Grain);
        D->Roughness.Connect(0,Shine);
        auto* Dome=Code(125,TEXT("Smooth cornea"),TEXT("return Coord.x>2.? float3(0,0,1) : Oral;"));
        In(Dome,"Coord",UV);
        In(Dome,"Oral",Normal);
        D->Normal.Connect(0,Dome);
        auto* Catch=Code(392,TEXT("Upper sky, two canopy breaks and lower iris"),TEXT(R"(
            float3 v=Parameters.CameraVector;
            float3 high=normalize(v+float3(.01,-.29,.068));
            float3 small=normalize(v+float3(.01,-.095,.024));
            float spots=.94*smoothstep(.992,.9995,dot(R,high))+.38*smoothstep(.997,.9998,dot(R,small));
            float sky=smoothstep(-.04,.72,R.z);
            float3 lower=float3(.012,.007,.003)*Optic.r*(.05+smoothstep(.39,.71,LocalUV.y));
            return max(1.,Daylight)*step(2.,Coord.x)*(lower+float3(.022,.028,.034)*sky*sky+float3(.48,.53,.55)*spots);
        )"));
        In(Catch,"Coord",UV);
        In(Catch,"LocalUV",Detail);
        In(Catch,"Optic",Iris);
        In(Catch,"Daylight",LightUnits(M));
        In(Catch,"R",Node<UMaterialExpressionReflectionVectorWS>(M,-1050,800));
        D->EmissiveColor.Connect(0,Catch);
    }
    else
    {
        auto* Wet=ToPixel(M,CoatSamples(M));
        auto* Pigment=Sample(CharacterDetail(Variant+TEXT("_pigment")),SAMPLERTYPE_Masks,Detail);
        auto* Relief=Sample(CharacterDetail(Variant+TEXT("_relief"),true),SAMPLERTYPE_Normal,Detail);
        auto* AO=Sample(ChimpMap(TEXT("AO"),TC_Masks,Surface),SAMPLERTYPE_Masks,UV);
        auto* Tiling=Node<UMaterialExpressionTextureCoordinate>(M,-1530,1110);
        Tiling->UTiling=Tiling->VTiling=29.f;
        auto* Pores=LoadObject<UTexture2D>(nullptr,TEXT("/Game/Primal/Character/Western/T_Pores.T_Pores"));
        check(Pores);
        auto* Micro=Sample(Pores,SAMPLERTYPE_Normal,Tiling);
        auto* Mask=Node<UMaterialExpressionVertexColor>(M,-1510,260);
        auto* Grip=Node<UMaterialExpressionTextureCoordinate>(M,-1530,1510);
        Grip->CoordinateIndex=2;
        auto* Pad=Sample(CharacterDetail(TEXT("digits")),SAMPLERTYPE_Masks,Detail);
        auto* Lines=Sample(CharacterDetail(TEXT("digits_relief"),true),SAMPLERTYPE_Normal,Detail);
        auto* Hand=Code(1470,TEXT("Finger pads and dorsal nail projection"),TEXT(R"(
            float tip=smoothstep(119.,129.,Chart.y*416.-220.);
            return Mask.x*(1.-.86*Region.g)*lerp(1.,smoothstep(.18,.77,Mask.y),tip);
        )"),CMOT_Float1);
        In(Hand,"Chart",Detail);
        In(Hand,"Mask",Grip);
        In(Hand,"Region",Mask);
        auto* Cover=Code(1750,TEXT("Skin that hair covers"),TEXT(R"(
            float furred=(1.-Region.r)*(1.-Hand)*(1.-saturate(Ear*1.6));
            return max(.98*furred,.9*smoothstep(.07,.96,Region.g));
        )"),CMOT_Float1);
        In(Cover,"Region",Mask);
        In(Cover,"Hand",Hand);
        In(Cover,"Ear",Mask,4);
        auto* Color=Code(-570,TEXT("Melanin, bare skin and short coat"),TEXT(R"(
            float exposed=smoothstep(.016,.117,Base.r);
            // The atlas is reddish under the sparse chest coat. Read it as dark
            // skin and short hair instead of a painted flat patch.
            float3 shaded=lerp(dot(Base,float3(.33,.45,.22)).xxx,Base,.38)*float3(1.86,1.68,1.55)+.007;
            float3 under=lerp(shaded,Base*float3(.88,.88,.94),exposed);
            // The new short inner-arm hair lies over a formerly bare
            // patch on the source atlas. Occlude that skin progressively.
            under=lerp(under,min(under,float3(.019,.016,.014)),smoothstep(.07,.96,Region.g)*.87);
            // Between the hairs of the trunk and limbs lies dense, short
            // underfur as dark as the coat, not the painted skin.
            under=lerp(under,min(under,float3(.0112,.0097,.0089)*(.5+.9*Grain.r)),Cover);
            under*=lerp(1.,Under,Cover);
            float3 dermis=lerp(float3(.083,.074,.071),float3(.183,.124,.092),Pattern.g);
            dermis*=.26+1.41*Pattern.r*Pattern.r;
            float3 variation=clamp(pow(max(.001,Base)/float3(.158,.098,.073),.36),.13,1.28);
            float3 face=dermis*variation*lerp(.29,1.,smoothstep(.002,.039,Base.r));
            float2 xy=float2((Chart.x-.5)*320.,144.-Chart.y*416.);
            float seam=xy.y+166.-.0026*xy.x*xy.x;
            float lip=(1.-smoothstep(4.,12.,abs(seam)))*(1.-smoothstep(44.,66.,abs(xy.x)));
            face=lerp(face,float3(.107,.063,.055)*(.56+.72*Pattern.r),lip*.71);
            face*=1.-.67*lip*(1.-smoothstep(.4,2.4,abs(seam)));
            // An adult's face is close to black. In a sun patch it still has to
            // stay darker than dry leaves.
            face=lerp(dot(face,float3(.33,.45,.22)).xxx,face,.8)*.34;
            float3 skin=lerp(under,face,Region.r*(1.-Region.g*.86));
            float3 pad=lerp(float3(.052,.045,.043),float3(.036,.035,.034),Digits.g);
            float3 tint=clamp(pow(max(.002,Base)/float3(.090,.047,.032),.29),.47,1.49);
            pad*=tint*(.26+2.81*Digits.r*Digits.r);
            skin=lerp(skin,pad,Hand*.82);
            // Take in the thin edge of the mask too, where the pale atlas shows.
            skin*=lerp(1.,SHADE,smoothstep(.02,.4,Hand));
            float water=saturate(Damp*(1.17-.45*Grain.r));
            // Bare skin anywhere else is as dark. Only the brightest gives way.
            skin/=1.+6.*dot(skin,float3(.2126,.7152,.0722));
            return skin*(.32+.68*Cavity.r)*Region.b*(1.-water*lerp(.23,.48,Region.g))*MUSCLE_LIT;
        )"));
        Color->Code.ReplaceInline(TEXT("MUSCLE_LIT"),MUSCLE_SHEEN,ESearchCase::CaseSensitive);
        auto* Muscle=MuscleLight(M);
        In(Color,"Muscle",Muscle);
        // Single hairs are finer than the cards and show more of the skin
        // between them, and the sky in its sheen. The game lowers this on the
        // chimp that wears them.
        auto* Under=Node<UMaterialExpressionScalarParameter>(M,-1020,-760);
        Under->ParameterName=TEXT("Under");
        Under->DefaultValue=1.f;
        In(Color,"Under",Under);
        In(Color,"Cover",Cover);
        // The hands and feet of a grown chimpanzee are nearly as dark as its
        // face. The young one keeps its pale skin and pink ears.
        const bool Young=Variant==TEXT("juvenile");
        Color->Code.ReplaceInline(TEXT("SHADE"),Young?TEXT(".72"):TEXT(".30"),ESearchCase::CaseSensitive);
        In(Color,"Base",Albedo);
        In(Color,"Region",Mask);
        In(Color,"Chart",Detail);
        In(Color,"Pattern",Pigment);
        In(Color,"Cavity",AO);
        In(Color,"Hand",Hand);
        In(Color,"Digits",Pad);
        In(Color,"Damp",Wet);
        In(Color,"Grain",Grain);
        D->BaseColor.Connect(0,Color);
        auto* Roughness=Code(-232,TEXT("Lips, nose and coat roughness"),TEXT(R"(
            float body=clamp(.16+.64*Grain.r,.39,.76);
            body=lerp(body,clamp(Digits.b+.12,.44,.84),Hand*.93);
            float dry=lerp(body,clamp(.84*Pattern.b+.12*Grain.r,.28,.72),Region.r*(1.-Region.g));
            return lerp(dry,.153+.18*dry+.06*Region.g,Damp);
        )"),CMOT_Float1);
        In(Roughness,"Grain",Grain);
        In(Roughness,"Region",Mask);
        In(Roughness,"Pattern",Pigment);
        In(Roughness,"Hand",Hand);
        In(Roughness,"Digits",Pad);
        In(Roughness,"Damp",Wet);
        D->Roughness.Connect(0,Roughness);
        auto* Fine=Code(80,TEXT("Fold normals in the original tangent basis"),TEXT(R"(
            float2 a=ddx(UV),b=ddy(UV),p=ddx(FaceUV)*float2(320.,416.),q=ddy(FaceUV)*float2(320.,416.);
            float handed=sign(a.x*b.y-b.x*a.y);
            float2 u=(p*b.y-q*a.y)*handed, v=(q*a.x-p*b.x)*handed;
            float2 bump=Folds.xy*Region.r*1.22+Creases.xy*Hand*1.07;
            float2 relief=float2(dot(bump,u)/max(length(u),.000001),dot(bump,v)/max(length(v),.000001));
            float bare=1.-Region.g;
            float2 slope=Macro.xy*(1.13-.38*Hand)+bare*(Pores.xy*.38+relief);
            // The slope of the muscles below, turned into the tangent basis.
            float3 under=mul(Parameters.TangentToWorld,Muscle.xyz)*1.5;
            return normalize(float3(slope,max(.34,Macro.z))+under);
        )"));
        In(Fine,"Muscle",Muscle);
        In(Fine,"UV",UV);
        In(Fine,"FaceUV",Detail);
        In(Fine,"Region",Mask);
        In(Fine,"Macro",Normal);
        In(Fine,"Folds",Relief);
        In(Fine,"Pores",Micro);
        In(Fine,"Hand",Hand);
        In(Fine,"Creases",Lines);
        D->Normal.Connect(0,Fine);
        auto* Sheen=Code(330,TEXT("Low sheen beneath the coat"),TEXT("return lerp(.05,.27,saturate(Region.r*(1.-Region.g)+Hand*.1+Ear))*lerp(1.,Under,Cover);"),CMOT_Float1);
        In(Sheen,"Region",Mask);
        In(Sheen,"Hand",Hand);
        In(Sheen,"Ear",Mask,4);
        In(Sheen,"Under",Under);
        In(Sheen,"Cover",Cover);
        D->Specular.UseConstant=false;
        D->Specular.Connect(0,Sheen);
        auto* Contact=Code(570,TEXT("Fold occlusion"),TEXT("return Region.b*(.44+.56*Cavity.r);"),CMOT_Float1);
        In(Contact,"Region",Mask);
        In(Contact,"Cavity",AO);
        D->AmbientOcclusion.Connect(0,Contact);
        // Thin ear rims can transmit sunlight. Keep the coat and torso dense.
        M->SetShadingModel(MSM_Subsurface);
        auto* Scatter=Code(776,TEXT("Thin ear rims and warm cheek scatter"),
            Young?TEXT("return Skin*float3(.22,.074,.039)*(Ear*1.27+Region.r*.18)*(1.-Region.g);"):
                TEXT("return Skin*float3(.15,.070,.043)*(Ear*.62+Region.r*.18)*(1.-Region.g);"));
        In(Scatter,"Skin",Color);
        In(Scatter,"Region",Mask);
        In(Scatter,"Ear",Mask,4);
        D->SubsurfaceColor.Connect(0,Scatter);
        auto* Density=Code(1030,TEXT("Dermal density"),TEXT("return .975-Ear*.425-Region.r*(1.-Region.g)*.088;"),CMOT_Float1);
        In(Density,"Ear",Mask,4);
        In(Density,"Region",Mask);
        D->Opacity.Connect(0,Density);
        D->WorldPositionOffset.Connect(0,MusclePush(M));
    }
    M->PostEditChange();
    Save(M);
    return M;
}
