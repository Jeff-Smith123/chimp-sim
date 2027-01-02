// Included inside PrimalBake. The textures are generated or imported once,
// then referenced by cooked assets. No file access in the shipped runtime.
constexpr const TCHAR* ScanNames[]={
    TEXT("rock_moss_set_01"),TEXT("tree_stump_01"),TEXT("dead_tree_trunk_02"),
    TEXT("rock_moss_set_02"),TEXT("rock_face_02"),TEXT("root_cluster_01"),TEXT("dry_branches_medium_01"),
    TEXT("tree_small_02_trunk"),TEXT("tree_small_02_branch"),TEXT("island_tree_01_trunk"),TEXT("island_tree_01_branch"),
    TEXT("jacaranda_tree_trunk"),TEXT("jacaranda_tree_branch"),TEXT("pachira_aquatica_01_trunk"),
    TEXT("bayfig_2"),TEXT("bayfig_3"),TEXT("bayfig_6"),TEXT("ms_ficus"),TEXT("ms_rotten"),TEXT("ms_termite"),TEXT("ms_mushroom"),TEXT("ms_bracket")
};
constexpr const TCHAR* LeafNames[]={
    TEXT("fern_02"),TEXT("nettle_plant"),TEXT("periwinkle_plant"),TEXT("shrub_sorrel_01"),
    TEXT("tree_small_02_leaves"),TEXT("island_tree_01_leaves"),TEXT("jacaranda_tree_leaves"),TEXT("pachira_aquatica_01_leaves"),
    TEXT("calathea_orbifolia_01_leaves"),TEXT("anthurium_botany_01_leaves"),TEXT("shrub_01_leaves"),
    TEXT("ms_taro"),TEXT("ms_ginger"),TEXT("ms_palm"),TEXT("ms_leather"),TEXT("ms_silver"),TEXT("ms_climber")
};
// Colour in RGB and roughness in alpha, packed by tools/trees.py.
constexpr const TCHAR* BarkNames[]={
    TEXT("bark_platanus"),TEXT("eucalyptus_bark"),TEXT("chinese_hackberry_bark")
};
constexpr const TCHAR* FigNames[]={
    TEXT("figleaf"),TEXT("figfall"),TEXT("figform"),TEXT("figwood"),TEXT("figtwig")
};
// Small animals of tools/critters.py, with the materials in Critters.inl.
constexpr const TCHAR* CritterNames[]={
    TEXT("ms_butterfly"),TEXT("cc0_pieris"),TEXT("cc0_frog"),TEXT("cc0_spider"),TEXT("cc0_web")
};
bool IsCritter(const FString& Name)
{
    for (auto* Critter:CritterNames) if (Name.StartsWith(Critter)) return true;
    return false;
}
// The downloaded models of tools/found.py. Not everybody has the files.
bool IsFound(const FString& Name) { return Name.StartsWith(TEXT("ms_")) || Name.StartsWith(TEXT("bayfig_")); }
bool IsMissing(const FString& Name)
{
    const FString File=FPaths::ProjectDir()/TEXT("Intermediate/Valley")/Name;
    return (IsFound(Name) || IsCritter(Name)) && !FPaths::FileExists(File+TEXT("_leaf.png")) && !FPaths::FileExists(File+TEXT("_diff.png"));
}
bool IsLeafScan(const FString& Name)
{
    for (auto* Plant:LeafNames) if (Name==Plant) return true;
    return false;
}
bool IsSolidScan(const FString& Name)
{
    for (auto* Scan:ScanNames) if (Name==Scan) return true;
    return false;
}

// Meshes from tools/trees.py carry the name of their scan and the part of
// the plant: tree_small_02_leaves or, with an index, tree_small_02_leaves_12.
bool IsTree(const FString& Name)
{
    for (auto* Tree:{TEXT("tree_small_02_"),TEXT("island_tree_01_"),TEXT("jacaranda_tree_")})
        if (Name.StartsWith(Tree)) return true;
    return false;
}
bool IsGroveLeaf(const FString& Name)
{
    for (auto* Plant:LeafNames) if (Name.StartsWith(Plant)) return true;
    return false;
}

// Where the water of the fall meets the pool, from `lip` and `over` in tools/land.py.
const FVector FallFoot(-4030,4910,-930);

// How far off a low plant is drawn, in cm, by the name of its mesh or its
// material. Its material fades it out over the last third of that, so that
// nothing pops up out of the soil ahead of the player.
float PlantReach(const FString& Name)
{
    static const TPair<const TCHAR*,float> Kinds[]={
        {TEXT("Undergrowth"),2400.f},{TEXT("shoot"),2400.f},{TEXT("tuft"),2400.f},{TEXT("grass"),2400.f},
        {TEXT("Litter"),1500.f},{TEXT("litter"),1500.f},{TEXT("duff"),1500.f},
        {TEXT("fern_02"),4200.f},{TEXT("nettle_plant"),3400.f},{TEXT("periwinkle_plant"),3400.f},{TEXT("shrub_sorrel_01"),1900.f},
        {TEXT("calathea_orbifolia_01_leaves"),4400.f},{TEXT("anthurium_botany_01_leaves"),4400.f},{TEXT("shrub_01_leaves"),6000.f},
        {TEXT("ms_taro"),6000.f},{TEXT("ms_ginger"),6000.f},{TEXT("ms_palm"),7500.f},{TEXT("ms_leather"),4400.f},{TEXT("ms_silver"),5000.f},
        {TEXT("ms_climber"),7000.f},{TEXT("ms_mushroom"),1500.f},{TEXT("ms_bracket"),3400.f},
        {TEXT("ms_butterfly"),4500.f},{TEXT("cc0_pieris"),2600.f},{TEXT("cc0_frog"),1800.f},{TEXT("cc0_spider"),1800.f},{TEXT("cc0_web"),2200.f},
        {TEXT("bayfig_2"),18000.f},{TEXT("bayfig_3"),18000.f},{TEXT("bayfig_6"),18000.f}};
    for (const auto& Kind:Kinds) if (Name.Equals(Kind.Key,ESearchCase::CaseSensitive)) return Kind.Value;
    return 0.f;
}

UTexture2D* ValleyTexture(FString Name,bool Normal=false)
{
    const bool LeafScan=IsLeafScan(Name) || IsCritter(Name);
    bool BarkMap=false;
    for (auto* Bark:BarkNames) BarkMap|=Name==Bark;
    const bool Shore=Name==TEXT("Waterline") || Name==TEXT("Land");
    const bool Trail=Name==TEXT("FigFloor") || Name==TEXT("Underfoot");
    const bool Veins=Name==TEXT("Lamina") || Name==TEXT("Peel");
    const bool Atlas=Name==TEXT("Botany") || Name==TEXT("Herbs") || Veins || Trail || Shore || (LeafScan && !Normal);
    FString Suffix=Normal?TEXT("_nor_dx"):TEXT("_Diffuse");
    FString Key=TEXT("Environment/T_")+Name+(Atlas?FString():Suffix);
    // Loading a previous version of a material can also load its obsolete
    // textures. Only reuse maps that were imported during this bake.
    static TMap<FString,TWeakObjectPtr<UTexture2D>> Imported;
    if (auto* Existing=Imported.FindRef(Key).Get()) return Existing;
    FString File=FPaths::ProjectDir()/(Atlas?FString(TEXT("Intermediate/Valley/"))+Name+TEXT(".png"):TEXT("../assets/forest/")+Name+Suffix+TEXT(".jpg"));
    if (Name==TEXT("Ripples") || Name==TEXT("Contacts") || Name==TEXT("Relief") || Name==TEXT("Veil") || Name.EndsWith(TEXT("Normals")) || Name.EndsWith(TEXT("_orm")))
        File=FPaths::ProjectDir()/TEXT("Intermediate/Valley")/(Name+TEXT(".png"));
    if (LeafScan)
        File=FPaths::ProjectDir()/TEXT("Intermediate/Valley")/(Name+(Normal?TEXT("_nor_dx.png"):TEXT("_leaf.png")));
    if (IsSolidScan(Name))
        File=Normal?FPaths::ProjectDir()/TEXT("Intermediate/Valley")/(Name+TEXT("_nor_dx.png")):
            Name.EndsWith(TEXT("_trunk")) || Name.EndsWith(TEXT("_branch")) || IsFound(Name)?FPaths::ProjectDir()/TEXT("Intermediate/Valley")/(Name+TEXT("_diff.png")):
            FPaths::ProjectDir()/TEXT("../assets/forest")/Name/TEXT("textures")/(Name+TEXT("_diff_2k.jpg"));
    if (BarkMap)
        File=FPaths::ProjectDir()/TEXT("Intermediate/Valley")/(Name+(Normal?TEXT("_nor_dx.png"):TEXT("_bark.png")));
    FImage Image;
    if (!FImageUtils::LoadImage(*File,Image)) UE_LOG(LogTemp,Fatal,TEXT("Missing %s"),*File);
    auto* T=Asset<UTexture2D>(Key);
    T->Source.Init(Image);
    T->SRGB=!Normal && !Shore && !Trail && !Veins && Name!=TEXT("Contacts") && Name!=TEXT("Relief") && Name!=TEXT("Veil") && !Name.EndsWith(TEXT("_orm"));
    if (Trail) { T->AddressX=TA_Clamp; T->AddressY=TA_Clamp; }
    T->CompressionSettings=Normal?TC_Normalmap:TC_Default;
    T->CompressionNoAlpha=!Atlas && !BarkMap;
    // Block compression would mix the heights of four unrelated scans.
    if (Name==TEXT("Relief")) { T->CompressionSettings=TC_VectorDisplacementmap; T->CompressionNoAlpha=false; }
    if (Shore)
    {
        // An exact RG byte pair is needed for millimetre water and soil heights.
        T->CompressionSettings=TC_VectorDisplacementmap;
        T->MipGenSettings=TMGS_NoMipmaps;
        T->Filter=TF_Bilinear;
        T->AddressX=TA_Clamp;
        T->AddressY=TA_Clamp;
    }
    if (Name==TEXT("Herbs")) T->AddressX=T->AddressY=TA_Clamp;
    if (LeafScan && !Normal && Name!=TEXT("cc0_web"))
    {
        // Keep the fine leaflets visible in distant crowns as mips average
        // out the tiny gaps between them. Only the mask is rescaled.
        T->bDoScaleMipsForAlphaCoverage=true;
        T->AlphaCoverageThresholds=FVector4(0,0,0,.32);
    }
    // Most materials place these maps in world space. The streamer cannot
    // tell their size on screen and would leave some of them blurred, so the
    // forest keeps every map loaded. That takes about half a gigabyte.
    T->NeverStream=true;
    T->LODGroup=Normal?TEXTUREGROUP_WorldNormalMap:TEXTUREGROUP_World;
    T->PostEditChange();
    Save(T);
    Imported.Add(Key,T);
    return T;
}

// `Young` is for the wood of small trees on the ground. It gives way in front
// of the camera like the leaves do. Large wood stays solid and cheap to draw.
UMaterial* ValleyMaterial(FString Name,UMaterialParameterCollection* Fields,bool Young=false)
{
    // The soil as a landscape with painted layers, or as meshes with colours.
    const bool Terrain=Name==TEXT("Terrain"), Ground=Terrain || Name==TEXT("ForestFloor"), Water=Name==TEXT("River");
    const bool Branches=Name==TEXT("Branches");
    const bool Buttress=Name==TEXT("figwood");
    const bool Twig=Name==TEXT("figtwig");
    const bool CutLeaf=Name==TEXT("figleaf") || Name==TEXT("figfall");
    const bool Bark=Name==TEXT("Bark") || Branches || Buttress, Rock=Name==TEXT("Stone");
    const bool Tree=IsTree(Name), GroveLeaf=IsGroveLeaf(Name);
    const bool LeafScan=IsLeafScan(Name), SolidScan=IsSolidScan(Name);
    const bool Loose=Name==TEXT("Litter");
    const bool Leaves=LeafScan || Name==TEXT("Greenery") || Name==TEXT("Undergrowth") || Loose;
    auto* M=Asset<UMaterial>(TEXT("Materials/M_")+Name+(Young?TEXT("_Young"):TEXT("")));
    M->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes,!Ground && !Water);
    // The commandlet runs without a viewport. Persist the shader usage
    // before saving, since editor auto-detection happens after this bake.
    M->SetUsageByFlag(MATUSAGE_Nanite,Ground || Rock || (Bark && !Branches) || SolidScan || CutLeaf || Twig || GroveLeaf || Name==TEXT("figform"));
    if (CutLeaf || Twig || GroveLeaf || Name==TEXT("Bark")) M->SetUsageByFlag(MATUSAGE_Voxels,true);
    // Branches of these two bend into nests.
    if (Tree && !Young) M->SetUsageByFlag(MATUSAGE_SplineMesh,true);
    // Wood is closed all round. Where the lens cuts into it, its hollow
    // inside stays out of the picture.
    M->TwoSided=Name!=TEXT("Bark");
    auto* D=M->GetEditorOnlyData();
    // Some graph nodes do not export their C++ classes to game modules.
    auto EngineInput=[&](const TCHAR* Path,int X,int Row){
        auto* Type=LoadClass<UMaterialExpression>(nullptr,Path);
        if (!Type) UE_LOG(LogTemp,Fatal,TEXT("Unavailable material input %s"),Path);
        auto* E=NewObject<UMaterialExpression>(M,Type);
        E->MaterialExpressionEditorX=X;
        E->MaterialExpressionEditorY=Row;
        M->GetExpressionCollection().AddExpression(E);
        return E;
    };
    UMaterialExpression* UV=Node<UMaterialExpressionTextureCoordinate>(M,-1800,0);
    UMaterialExpression* Tint=Node<UMaterialExpressionVertexColor>(M,-1800,180);
    auto* Variation=!Ground && !Water?EngineInput(TEXT("/Script/Engine.MaterialExpressionPerInstanceRandom"),-1800,-230):nullptr;
    auto* Point=Node<UMaterialExpressionWorldPosition>(M,-1800,360);
    Point->WorldPositionShaderOffset=WPT_ExcludeAllShaderOffsets;
    auto* Clock=Node<UMaterialExpressionTime>(M,-1800,550);
    int Y=720;
    auto Param=[&](FName Key){
        auto* P=Node<UMaterialExpressionCollectionParameter>(M,-1800,Y);
        Y+=140;
        P->Collection=Fields;
        P->ParameterName=Key;
        P->ParameterId=Fields->GetParameterId(Key);
        return P;
    };
    auto* ActorPos=Param(TEXT("Chimp"));
    // Rings where drops strike standing water. Adds to a slope named r.
    const FString Rings=TEXT("[unroll] for(int k=0;k<2;++k){float size=16.+11.*k;float2 g=Point.xy/size+k*4.3,id=floor(g);")
        TEXT("float3 h=frac(sin(float3(dot(id,float2(127.1,311.7)),dot(id,float2(269.5,183.3)),dot(id,float2(419.2,371.9))))*43758.547);")
        TEXT("float age=frac(TimeSec*(.9+.5*h.x)+h.y);float2 d=(frac(g)-.36-.28*h.yz)*size;float l=length(d);float t=l-age*(6.5+4.*k);")
        TEXT("r+=d/max(l,.1)*sin(t*1.7)*smoothstep(2.3,0.,abs(t))*(1.-age)*(1.-age)*.85;}");
    auto Code=[&](int X,int Row,const TCHAR* HLSL,ECustomMaterialOutputType Type=CMOT_Float3){
        auto* C=Node<UMaterialExpressionCustom>(M,X,Row);
        C->Description=Name;
        C->Code=HLSL;
        C->Inputs.Reset();
        C->OutputType=Type;
        return C;
    };
    auto Input=[](UMaterialExpressionCustom* C,FName Key,UMaterialExpression* E,int Output=0){
        auto& I=C->Inputs.AddDefaulted_GetRef();
        I.InputName=Key;
        I.Input.Connect(Output,E);
    };
    UMaterialExpression *Crag=nullptr, *Trod=nullptr;
    if (Terrain)
    {
        auto Layer=[&](const TCHAR* Key){
            auto* E=EngineInput(TEXT("/Script/Landscape.MaterialExpressionLandscapeLayerSample"),-2200,Y);
            Y+=140;
            FindFProperty<FNameProperty>(E->GetClass(),TEXT("ParameterName"))->SetPropertyValue_InContainer(E,FName(Key));
            return E;
        };
        // The same inputs that the meshes carry in their vertices.
        auto* Metres=Code(-2000,0,TEXT("return Point.xy*.01;"),CMOT_Float2);
        Input(Metres,"Point",Point);
        UV=Metres;
        auto* Share=Code(-2000,180,TEXT("return float3(Gravel,Soil,1.);"));
        Input(Share,"Gravel",Layer(TEXT("Gravel")));
        Input(Share,"Soil",Layer(TEXT("Soil")));
        Tint=Share;
        Crag=Layer(TEXT("Rock"));
        Trod=Layer(TEXT("Trail"));
    }
    int TY=-800;
    auto Map=[&](FString AssetName,UMaterialExpression* Coord,bool Normal=false){
        auto* S=Node<UMaterialExpressionTextureSample>(M,-850,TY);
        TY+=330;
        S->Texture=ValleyTexture(AssetName,Normal);
        S->SamplerType=Normal?SAMPLERTYPE_Normal:!S->Texture->SRGB?SAMPLERTYPE_LinearColor:SAMPLERTYPE_Color;
        S->Coordinates.Connect(0,Coord);
        // A landscape brings samplers of its own for the painted layers.
        if (Terrain) S->SamplerSource=SSM_Wrap_WorldGroupSettings;
        return S;
    };
    auto Coords=[&](const TCHAR* HLSL){
        auto* C=Code(-1300,TY,HLSL,CMOT_Float2);
        Input(C,TEXT("UV"),UV);
        Input(C,TEXT("TimeSec"),Clock);
        return C;
    };
    auto* Color=Code(-370,-330,TEXT("return Tint;"));
    Input(Color,TEXT("Tint"),Tint);
    Input(Color,TEXT("Point"),Point);
    D->BaseColor.Connect(0,Color);
    D->Roughness.UseConstant=true;
    D->Roughness.Constant=.78f;
    UMaterialExpressionTextureSample* Shore=nullptr;
    UMaterialExpressionTextureSample* Floor=nullptr;
    UMaterialExpressionCustom* Wet=nullptr;
    UMaterialExpressionCustom* Pool=nullptr;
    // Undergrowth painted on the floor for a camera high above it.
    UMaterialExpressionCustom* Herbs=nullptr;
    // Light through a leaf. Takes the seated colour at the end.
    UMaterialExpressionCustom* Through=nullptr;
    if (Ground || Water || SolidScan || Rock || (Bark && !Branches))
    {
        // 7 pixels per 150 cm cell. The origin is the centre of pixel
        // 1024, exactly as in river_grove.shore_map.
        auto* BankUV=Code(-1400,-960,TEXT("return (float2(-Point.y,Point.x)*(7./150.)+1024.5)/2048.;"),CMOT_Float2);
        Input(BankUV,"Point",Point);
        Shore=Map(TEXT("Waterline"),BankUV);
        if (Terrain) Shore->SamplerSource=SSM_Clamp_WorldGroupSettings;
        if (!Water)
        {
            Wet=Code(-660,1620,
                *(FString(TEXT("float h=dot(MapRG.xy,float2(6528.,25.5))-3200.;float2 p=Point.xy;")
                TEXT("float edge=sin(p.x*.13+sin(p.y*.09))+sin(p.y*.21-p.x*.04)+.53*sin(p.y*.8+p.x*.63);")
                TEXT("float bank=MapRG.b*(1.-smoothstep(2.,26.,Point.z-h+edge*3.4));"))+
                // Loose litter drains, so rain leaves it damp in patches and
                // not evenly glossy, which looks like tarmac.
                (Ground?TEXT("return max(bank,max(Storm.x*saturate(.70+.10*edge),Pool.z));"):TEXT("return max(bank,.30*Storm.x);"))),CMOT_Float1);
            auto* Storm=Param(TEXT("Storm"));
            Input(Wet,"Storm",Storm);
            if (Ground)
            {
                // Water stands in the low, level parts of the floor in rain,
                // most of all where the trail has been trodden down.
                Pool=Code(-900,1620,*(FString(TEXT("float3 o=0.;[branch] if(Storm.x>.01){float2 p=Point.xy*.01;"))+
                    TEXT("const float3 wide[6]={float3(0.83,0.31,0.4),float3(-0.52,0.94,2.2),float3(1.21,-0.77,4.1),float3(0.29,1.63,5.3),float3(-1.72,0.45,1.1),float3(1.05,1.87,3.6)};const float3 edge[4]={float3(5.3,2.1,0.8),float3(-3.7,6.1,2.9),float3(6.9,-4.8,4.6),float3(-8.7,-3.9,1.7)};")
                    TEXT("float low=.7*Path.r;[unroll] for(int i=0;i<6;++i) low+=sin(dot(p,wide[i].xy)+wide[i].z);[unroll] for(int j=0;j<4;++j) low+=.22*sin(dot(p,edge[j].xy)+edge[j].z);")
                    TEXT("float pool=Storm.x*smoothstep(2.,2.45,low)*smoothstep(.95,.99,N.z);float2 r=0.;")+Rings+
                    TEXT("o=float3(r*Storm.x,pool);}return o;")));
                Input(Pool,"Point",Point);
                Input(Pool,"TimeSec",Clock);
                Input(Pool,"Storm",Storm);
                Input(Pool,"N",Node<UMaterialExpressionVertexNormalWS>(M,-1400,1760));
                Input(Wet,"Pool",Pool);
            }
            Input(Wet,"Point",Point);
            Input(Wet,"MapRG",Shore);
            Input(Color,"Wet",Wet);
        }
    }
    if (SolidScan)
    {
        M->TwoSided=false;
        auto* Maps=Map(Name+TEXT("_orm"),UV);
        Input(Color,"Base",Map(Name,UV));
        Input(Color,"Maps",Maps);
        Input(Color,"Age",Variation);
        // The scanned trees grew in full sun. Forest bark is damp and darker.
        Color->Code=(Tree?FString(TEXT("float3 tone=.62*lerp(float3(.86,.89,.78),float3(1.12,.98,.85),Age);")):FString(TEXT("float3 tone=lerp(float3(.86,.89,.78),float3(1.12,.98,.85),Age);")))+
            TEXT("return Base*lerp(.49,.91,Maps.r)*tone*lerp(1.,.47,Wet);");
        D->Normal.Connect(0,Map(Name,UV,true));
        D->Roughness.UseConstant=false;
        auto* Film=Code(-350,135,TEXT("return lerp(clamp(R,.42,.95),.156+.142*R,Wet);"),CMOT_Float1);
        Input(Film,"R",Maps,2);
        Input(Film,"Wet",Wet);
        D->Roughness.Connect(0,Film);
        D->AmbientOcclusion.Connect(1,Maps);
    }
    if (Ground)
    {
        auto* A=Coords(TEXT("return UV*.39;"));
        auto* B=Coords(TEXT("return float2(UV.x*.47+UV.y*.19,UV.y*.47-UV.x*.19);"));
        auto* C=Coords(TEXT("return UV*.59;"));
        auto* Factor=Code(-1040,1860,
            TEXT("float2 u=Point.xy*.01; float n=sin(u.x*.91+sin(u.y*1.4))+sin(u.y*1.87+sin(u.x*2.4))+sin(dot(u,float2(.27,.51)))*1.3; ")
            TEXT("float f=smoothstep(-2.3,.5,n+.85*(Detail.g-Detail.r)+.33*sin(u.x*6.8+u.y*3.7)); return float3(f,smoothstep(.20,1.,Tint.r+.12*n),Tint.g);"));
        Input(Factor,"Point",Point);
        Input(Factor,"Tint",Tint);
        auto* Mud=Map(TEXT("brown_mud_leaves_01"),A);
        Input(Factor,"Detail",Mud);
        Input(Color,"Mixes",Factor);
        Input(Color,"Mud",Mud);
        auto* Contacts=Map(TEXT("Contacts"),Coords(TEXT("return float2(-UV.y,UV.x)/384.+.5;")));
        Input(Color,"Contacts",Contacts);
        Floor=Contacts;
        auto* Curl=Coords(TEXT("return float2(UV.x*.466-UV.y*.23,UV.y*.466+UV.x*.23);"));
        auto* Dry=Map(TEXT("dry_decay_leaves"),Curl);
        auto* Litter=Map(TEXT("forest_leaves_03"),B);
        auto* Deposit=Code(-710,2180,
            TEXT("float2 p=Point.xy*.01;float valley=sin(dot(p,float2(.79,-.38))+sin(p.x*1.48))+sin(p.y*1.13);")
            TEXT("float rim=1.-smoothstep(.08,.29,Old.g);return smoothstep(.30,1.37,valley+rim*.49+New.r*.84)*.85;"),CMOT_Float1);
        Input(Deposit,"Point",Point);
        Input(Deposit,"Old",Litter);
        Input(Deposit,"New",Dry);
        Input(Color,"Dry",Dry);
        Input(Color,"Deposit",Deposit);
        Input(Color,"Litter",Litter);
        Input(Color,"Stones",Map(TEXT("river_small_rocks"),C));
        Input(Color,"Dirt",Map(TEXT("forest_ground_04"),Coords(TEXT("return UV*.287;"))));
        // Coordinates in the twenty metre plot in tools/kibale.py. The
        // texture's black borders clamp to zero outside the study.
        auto* Plot=Coords(TEXT("return (float2(-UV.y,UV.x)+float2(3.,8.))*.05;"));
        auto* Trail=Map(TEXT("FigFloor"),Plot);
        // Shared, because the floor has as many samplers as are allowed.
        Trail->SamplerSource=SSM_Clamp_WorldGroupSettings;
        UMaterialExpression* Way=Trail;
        if (Terrain)
        {
            auto* Both=Code(-700,TY,TEXT("return float3(max(Fig.r,.88*Trod),Fig.g,Fig.b);"));
            Input(Both,"Fig",Trail);
            Input(Both,"Trod",Trod);
            Way=Both;
        }
        Input(Pool,"Path",Way);
        Input(Color,"Pool",Pool);
        // Single fallen leaves, painted on the floor one by one from the same
        // scans as the loose ones. Four turned grids hold at most one leaf in
        // each cell, so no pattern shows and none is cut off. Returns the
        // colour of the leaves, and how much of the floor below still shows
        // through them and their shade.
        auto* Scans=Node<UMaterialExpressionTextureObject>(M,-1300,2500);
        Scans->Texture=ValleyTexture(TEXT("Botany"));
        Scans->SamplerType=SAMPLERTYPE_Color;
        auto* Leaf=Code(-710,2500,
            TEXT("float3 ray=Point.xyz-Eye.xyz;float away=length(ray);float2 u=Point.xy*.01;")
            TEXT("float thick=sin(u.x*.83+1.9*sin(u.y*.61))+sin(u.y*.97-u.x*.44+1.1*sin(u.x*.37));")
            TEXT("float keep=saturate(.72+.18*thick+.4*(1.-Contacts.r))*(1.-.85*Mixes.y)*(1.-.8*Path.r);")
            TEXT("float fade=smoothstep(2200.,4200.,away);float3 add=0.;float left=1.;")
            TEXT("[branch] if(fade<1.){")
            // About the width of a pixel on the floor, in cm.
            TEXT("float foot=away*.0008/sqrt(max(.12,abs(ray.z)/max(away,1.)));")
            TEXT("const float cell[4]={16.,13.2,10.6,8.8};const float kind[8]={4.,5.,8.,7.,12.,13.,13.,5.};")
            TEXT("[unroll] for(int k=0;k<4;++k){float a=.6+k*1.13;float2 g=float2(Point.x*cos(a)-Point.y*sin(a),Point.x*sin(a)+Point.y*cos(a))/cell[k];float2 id=floor(g);")
            TEXT("float2 q=id+float2(k*17.,0.);float3 h=frac(sin(float3(dot(q,float2(127.1,311.7)),dot(q,float2(269.5,183.3)),dot(q,float2(419.2,371.9))))*43758.547);")
            TEXT("float3 j=frac(h.zxy*7.31+h*3.17);float on=step(j.x,keep);")
            TEXT("float2 d=(g-id-.5-(h.yz-.5)*.16)*cell[k];float size=cell[k]*(.60+.32*j.y);float slim=.38+.30*j.z;")
            TEXT("float2 turn=float2(cos(h.x*6.2832),sin(h.x*6.2832));float t=dot(d,turn)/size;float w=(d.y*turn.x-d.x*turn.y)/(size*slim);")
            // Shade under and beside the leaf, away from the light.
            TEXT("float shade=1.-.55*on*(1.-smoothstep(.62,1.22,2.*length(float2(w*.92-.06,t+.06))));")
            TEXT("float tile=kind[min(int(frac(h.x*5.7+j.y)*8.),7)];float2 at=clamp(float2(.5+w,.5-t),.02,.98);")
            TEXT("float4 blade=Texture2DSampleLevel(Scan,GetMaterialSharedSampler(ScanSampler,View.MaterialTextureBilinearWrapedSampler),(at+float2(fmod(tile,4.),floor(tile*.25)))*.25,clamp(log2(max(foot*512./size,1.)),0.,5.));")
            TEXT("float cover=on*smoothstep(.30,.62,blade.a)*step(max(abs(t),abs(w)),.49);")
            TEXT("float3 hue=j.y>.93?float3(.93,1.16,.70):lerp(float3(1.,.97,.86),float3(.90,.82,.74),j.z);")
            TEXT("float3 c=blade.g*(.36+.74*h.y*h.y)*hue*float3(.96,.65,.39)*(1.+1.5*w*(h.y-.5)+.5*t*(h.z-.5));")
            TEXT("left*=shade*(1.-cover);add=add*shade*(1.-cover)+c*cover;}}")
            // Their mean, for where they are smaller than a pixel.
            TEXT("return lerp(float4(add,left),float4(float3(.0498,.0327,.0168)*keep,1.-.655*keep),fade);"),CMOT_Float4);
        Input(Leaf,"Point",Point);
        Input(Leaf,"Eye",Node<UMaterialExpressionCameraPositionWS>(M,-1300,2660));
        Input(Leaf,"Scan",Scans);
        Input(Leaf,"Contacts",Contacts);
        Input(Leaf,"Mixes",Factor);
        Input(Leaf,"Path",Way);
        Input(Color,"Leaf",Leaf);
        auto* Tops=Node<UMaterialExpressionTextureObject>(M,-1300,2850);
        Tops->Texture=ValleyTexture(TEXT("Herbs"));
        Tops->SamplerType=SAMPLERTYPE_Color;
        Herbs=Code(-710,2850,FloorHerbs,CMOT_Float4);
        Input(Herbs,"Point",Point);
        Input(Herbs,"Eye",Node<UMaterialExpressionCameraPositionWS>(M,-1300,3010));
        Input(Herbs,"Sheet",Tops);
        Input(Herbs,"Contacts",Contacts);
        Input(Herbs,"Mixes",Factor);
        Input(Herbs,"Path",Way);
        Input(Herbs,"Pool",Pool);
        auto* Track=Coords(TEXT("return UV*.47;"));
        auto* Soil=Map(TEXT("red_dirt_mud_01"),Track);
        Input(Color,"Path",Way);
        Input(Color,"Clay",Soil);
        // Crumbs of soil a few millimetres across, for low camera angles.
        auto* Close=Coords(TEXT("return float2(UV.x*2.31-UV.y*.77,UV.y*2.31+UV.x*.77);"));
        Input(Color,"Crumb",Map(TEXT("red_dirt_mud_01"),Close));
        // Occlusion under the figs, sticks and leaves of the seven metre
        // patch around contact_corner in tools/kibale.py. Black outside it.
        Input(Color,"Press",Map(TEXT("Underfoot"),Coords(TEXT("return (float2(-UV.y,UV.x)-float2(1.,-.5))/7.;"))));
        Input(Color,"ActorPos",ActorPos);
        for (FName K:{FName("HandL"),FName("HandR"),FName("FootL"),FName("FootR")}) Input(Color,K,Param(K));
        Color->Code=TEXT("float3 p=Point.xyz-ActorPos.xyz;float shade=lerp(.33,1.,smoothstep(7.,94.,length(p*float3(1,1,.74))));")
            TEXT("float4 pads[4]={HandL,HandR,FootL,FootR}; [unroll] for(int j=0;j<4;j++){float3 d=(Point.xyz-pads[j].xyz)*float3(1,1,1.65);float f=saturate(1.-dot(d,d)*pads[j].w);shade*=1.-.81*f*f;}")
            TEXT("float3 leaves=lerp(Litter*1.18,Dry*float3(.88,1.11,1.08),Deposit);")
            TEXT("float3 base=lerp(Mud*float3(.78,.74,.69),leaves,Mixes.x); base=lerp(base,Dirt*.76,saturate(Mixes.z+.24*Mixes.y));")
            TEXT("base=lerp(base,Stones*float3(.54,.51,.43),Mixes.y*.91);")
            TEXT("base=lerp(base,leaves,Path.b*.78); float3 soil=lerp(dot(Clay,float3(.33,.45,.22)).xxx,Clay,.30)*float3(.31,.27,.23)*lerp(1.,.6,Path.g);")
            TEXT("base=lerp(base,soil,Path.r*(.72+.22*saturate(Clay.g*3.)));")
            TEXT("base*=(1.-saturate(Press.r*(.51+.30*Press.b)))*(1.-.58*Press.g);")
            TEXT("base=lerp(dot(base,float3(.33,.45,.22)).xxx,base,.62)*float3(.60,.57,.53);")
            TEXT("base*=lerp(1.,2.*Crumb.g/(Crumb.g+Clay.g+.02),.62);")
            TEXT("base=base*Leaf.a*lerp(.8,1.,Path.r)+Leaf.rgb*(1.-.6*Pool.z);")
            TEXT("return base*shade*Tint.b*Contacts.r*lerp(1.,.57,Wet)*(1.-.45*Pool.z);");
        auto* Normal=Code(-320,400,
            TEXT("float3 old=float3(B.x*.927-B.y*.375,B.x*.375+B.y*.927,B.z);")
            TEXT("float3 dry=float3(D.x*.897+D.y*.443,D.y*.897-D.x*.443,D.z);")
            TEXT("float3 under=lerp(lerp(A,lerp(old,dry,Deposit),max(W.x,Path.b*.78)),C,W.y);")
            TEXT("float3 n=lerp(under*float3(1,1,.89),Clay*float3(1.05,1.05,1),Path.r);n.xy+=float2(Fine.x*.949+Fine.y*.316,Fine.y*.949-Fine.x*.316)*lerp(.6,1.05,Path.r);n.xy*=lerp(.35,1.,Leaf.a);")
            TEXT("return normalize(lerp(n,float3(Pool.xy,1.),Pool.z));"));
        Input(Normal,"Pool",Pool);
        Input(Normal,"Leaf",Leaf);
        Input(Normal,"Path",Way);
        Input(Normal,"Fine",Map(TEXT("red_dirt_mud_01"),Close,true));
        Input(Normal,"Clay",Map(TEXT("red_dirt_mud_01"),Track,true));
        Input(Normal,"Deposit",Deposit);
        Input(Normal,"D",Map(TEXT("dry_decay_leaves"),Curl,true));
        Input(Normal,"W",Factor);
        Input(Normal,"A",Map(TEXT("brown_mud_leaves_01"),A,true));
        Input(Normal,"B",Map(TEXT("forest_leaves_03"),B,true));
        Input(Normal,"C",Map(TEXT("river_small_rocks"),C,true));
        D->Normal.Connect(0,Normal);
        D->Roughness.UseConstant=false;
        auto* R=Code(-330,100,TEXT("float dry=lerp(.60,.51+.16*W.x+.15*saturate(Soil.r*4.)-.10*W.y,Leaf.a);float mud=smoothstep(.08,.42,Path.g+.35*Path.r-.7*Soil.r);return lerp(lerp(lerp(dry,.66,Path.r),.26+.18*Soil.r,max(Wet,mud*.62)),.055,Pool.z);"),CMOT_Float1);
        Input(R,"Pool",Pool);
        Input(R,"Leaf",Leaf);
        Input(R,"Path",Way);
        Input(R,"Wet",Wet);
        Input(R,"W",Factor);
        Input(R,"Soil",Mud);
        D->Roughness.Connect(0,R);
        // Loose litter hides the sky from itself. With the sheen of a solid
        // sheet, a sun patch seen against the light turns white. Even .20 was
        // too much for dry soil. Wet soil keeps its shine.
        auto* Shine=Code(-330,240,TEXT("return lerp(lerp(.03,.30,saturate(Wet)),.42,Pool.z);"),CMOT_Float1);
        Input(Shine,"Wet",Wet);
        Input(Shine,"Pool",Pool);
        D->Specular.UseConstant=false;
        D->Specular.Connect(0,Shine);
    }
    // Sample a bark along the three world axes. It keeps its real size on any
    // shape, without a seam or a stretched side. Works in centimetres.
    struct FPlanes { UMaterialExpressionTextureSample *X,*Y,*Z; };
    auto Planes=[&](const TCHAR* Layer,float Size,bool Normal){
        FPlanes Out;
        const TCHAR* Axes[]={TEXT("Point.y,-Point.z"),TEXT("Point.x,-Point.z"),TEXT("Point.x,Point.y")};
        UMaterialExpressionTextureSample** Sides[]={&Out.X,&Out.Y,&Out.Z};
        for (int I=0;I<3;++I)
        {
            auto* C=Code(-1490,TY,*FString::Printf(TEXT("return float2(%s)/%.1f+%.2f;"),Axes[I],Size,I*.37f),CMOT_Float2);
            Input(C,"Point",Point);
            *Sides[I]=Map(Layer,C,Normal);
            (*Sides[I])->SamplerSource=SSM_Wrap_WorldGroupSettings;
        }
        return Out;
    };
    auto Sides=[&](UMaterialExpressionCustom* C,const TCHAR* Key,const FPlanes& P,int Output){
        Input(C,*(FString(Key)+TEXT("X")),P.X,Output);
        Input(C,*(FString(Key)+TEXT("Y")),P.Y,Output);
        Input(C,*(FString(Key)+TEXT("Z")),P.Z,Output);
    };
    const TCHAR* Weights=TEXT("float3 w=abs(N);w*=w;w*=w;w/=w.x+w.y+w.z;");
    UMaterialExpression* Albedo=Color;
    if (Terrain)
    {
        // Rock where the landscape is too steep for soil, along the three
        // world axes. Only pixels of that layer pay for it.
        auto Object=[&](const TCHAR* Key,bool Normal){
            auto* T=Node<UMaterialExpressionTextureObject>(M,-1300,TY);
            TY+=330;
            T->Texture=ValleyTexture(Key,Normal);
            T->SamplerType=Normal?SAMPLERTYPE_Normal:!T->Texture->SRGB?SAMPLERTYPE_LinearColor:SAMPLERTYPE_Color;
            return T;
        };
        auto* N=Node<UMaterialExpressionVertexNormalWS>(M,-1800,4400);
        auto* StepX=Node<UMaterialExpressionDDX>(M,-1700,4550);
        auto* StepY=Node<UMaterialExpressionDDY>(M,-1700,4650);
        StepX->Value.Connect(0,Point);
        StepY->Value.Connect(0,Point);
        auto Place=[&](UMaterialExpressionCustom* C){
            Input(C,"Point",Point);
            Input(C,"N",N);
            Input(C,"StepX",StepX);
            Input(C,"StepY",StepY);
        };
        const FString Axes=FString(Weights)+TEXT("float3 q=Point.xyz/270.,x=StepX.xyz/270.,y=StepY.xyz/270.;")
            TEXT("SamplerState smp=GetMaterialSharedSampler(RockSampler,View.MaterialTextureBilinearWrapedSampler);");
        // Colour, and how much of the pixel is rock. Soil stays in the cracks.
        auto* Face=Code(-700,4400,*(TEXT("float4 o=0.;[branch] if(Crag>.02){")+Axes+
            TEXT("float3 c=w.x*Texture2DSampleGrad(Rock,smp,q.yz*float2(1,-1),x.yz*float2(1,-1),y.yz*float2(1,-1)).rgb")
            TEXT("+w.y*Texture2DSampleGrad(Rock,smp,q.xz*float2(1,-1)+.37,x.xz*float2(1,-1),y.xz*float2(1,-1)).rgb")
            TEXT("+w.z*Texture2DSampleGrad(Rock,smp,q.xy+.74,x.xy,y.xy).rgb;")
            // Beds and damp streaks that are larger than the scan.
            TEXT("float3 p=Point.xyz*.01;float bed=sin(p.z*3.3+1.1*sin(p.x*.31)+.8*sin(p.y*.37));float run=sin(p.x*1.9+1.3*sin(p.y*1.3))*sin(p.y*2.3+.4*p.z);")
            TEXT("c*=.80*(1.+.10*bed+.16*run*(1.-N.z));")
            TEXT("o=float4(c,smoothstep(.30,.58,Crag+.55*(c.g-.12)+.06*run));}return o;")),CMOT_Float4);
        Place(Face);
        Input(Face,"Crag",Crag);
        Input(Face,"Rock",Object(TEXT("mossy_rock"),false));
        auto* Both=Code(-250,-500,TEXT("return lerp(Soil,Face.rgb*Contacts.r*lerp(1.,.50,Wet),Face.a);"));
        Input(Both,"Soil",Color);
        Input(Both,"Face",Face);
        Input(Both,"Contacts",Floor);
        Input(Both,"Wet",Wet);
        Albedo=Both;
        auto* Bump=Code(-180,420,*(TEXT("float3 n=Soil;[branch] if(Face.a>.01){")+Axes+
            TEXT("float2 a=UnpackNormalMap(Texture2DSampleGrad(Rock,smp,q.yz*float2(1,-1),x.yz*float2(1,-1),y.yz*float2(1,-1))).xy;")
            TEXT("float2 b=UnpackNormalMap(Texture2DSampleGrad(Rock,smp,q.xz*float2(1,-1)+.37,x.xz*float2(1,-1),y.xz*float2(1,-1))).xy;")
            TEXT("float2 c=UnpackNormalMap(Texture2DSampleGrad(Rock,smp,q.xy+.74,x.xy,y.xy)).xy;")
            TEXT("float3 r=mul(Parameters.TangentToWorld,N+1.5*(w.x*float3(0,a.x,-a.y)+w.y*float3(b.x,0,-b.y)+w.z*float3(c,0)));")
            TEXT("n=lerp(n,normalize(r),Face.a);}return normalize(n);")));
        Place(Bump);
        Input(Bump,"Face",Face);
        Input(Bump,"Soil",D->Normal.Expression);
        Input(Bump,"Rock",Object(TEXT("mossy_rock"),true));
        D->Normal.Connect(0,Bump);
        auto* Gloss=Code(-180,100,TEXT("return lerp(Soil,lerp(.80,.22,Wet),Face.a);"),CMOT_Float1);
        Input(Gloss,"Soil",D->Roughness.Expression);
        Input(Gloss,"Face",Face);
        Input(Gloss,"Wet",Wet);
        D->Roughness.Connect(0,Gloss);
        // Real relief close to the camera: leaves, clods, river stones and the
        // steps of the rock, in cm around the height that the ape walks on.
        auto* Rise=Code(-180,800,
            TEXT("float2 u=Point.xy*.01;float mip=clamp(log2(max(length(Point.xyz-Eye.xyz)*.0045,1.)),0.,9.);")
            TEXT("SamplerState smp=GetMaterialSharedSampler(BumpsSampler,View.MaterialTextureBilinearWrapedSampler);")
            TEXT("float leaf=Texture2DSampleLevel(Bumps,smp,float2(u.x*.47+u.y*.19,u.y*.47-u.x*.19),mip).r;")
            TEXT("float clay=Texture2DSampleLevel(Bumps,smp,u*.47,mip).g;float stone=Texture2DSampleLevel(Bumps,smp,u*.59,mip).b;")
            TEXT("float soil=max(Tint.g,Trod);float h=lerp(lerp((leaf-.55)*2.6,(clay-.5)*1.7,soil),(stone-.55)*5.5,Tint.r);")
            TEXT("[branch] if(Crag>.25){float3 w=abs(N);w*=w;w*=w;w/=w.x+w.y+w.z;float3 q=Point.xyz/270.;")
            TEXT("float r=w.x*Texture2DSampleLevel(Bumps,smp,q.yz*float2(1,-1),mip).a+w.y*Texture2DSampleLevel(Bumps,smp,q.xz*float2(1,-1)+.37,mip).a+w.z*Texture2DSampleLevel(Bumps,smp,q.xy+.74,mip).a;")
            TEXT("h=lerp(h,(r-.5)*17.,smoothstep(.30,.58,Crag));}")
            TEXT("return saturate(h/20.+.5);"),CMOT_Float1);
        Input(Rise,"Point",Point);
        Input(Rise,"Eye",Node<UMaterialExpressionCameraPositionWS>(M,-1300,4900));
        Input(Rise,"Bumps",Object(TEXT("Relief"),false));
        Input(Rise,"Tint",Tint);
        Input(Rise,"Trod",Trod);
        Input(Rise,"Crag",Crag);
        Input(Rise,"N",N);
        D->Displacement.Connect(0,Rise);
        M->bEnableTessellation=true;
        M->DisplacementScaling.Magnitude=20.f;
        M->DisplacementScaling.Center=.5f;
    }
    if (Rock)
    {
        Input(Color,"Base",Map(TEXT("mossy_rock"),UV));
        D->Normal.Connect(0,Map(TEXT("mossy_rock"),UV,true));
        Color->Code=TEXT("return Base*Tint*.82*lerp(1.,.57,Wet);");
        auto* Gloss=Code(-330,120,TEXT("return lerp(.79,.24,Wet);"),CMOT_Float1);
        Input(Gloss,"Wet",Wet);
        D->Roughness.UseConstant=false;
        D->Roughness.Connect(0,Gloss);
    }
    if (Bark)
    {
        D->Specular.UseConstant=true;
        D->Specular.Constant=Branches?.21f:.29f;
        D->Roughness.UseConstant=false;
        // Two slow patterns move lichen and moss over the trunk.
        const FString Drift=TEXT("float3 p=Point.xyz*.01;float a=sin(p.x*.34+p.y*.45+Age*17.)+.47*sin(p.z*1.1+p.x*1.3-p.y*.9);")
            TEXT("float b=sin(p.x*.67-p.y*.42+sin(p.z*.86))+.36*sin(p.z*2.+p.x*3.1+p.y*2.3);");
        // Most rainforest bark is a grey brown. Pale crusts of lichen spread
        // over it and moss gathers where the scan is already green.
        const FString Weathered=TEXT("bark.rgb*=lerp(.42,1.75,smoothstep(.012,.115,bark.g));float3 wood=lerp(dot(bark.rgb,float3(.33,.45,.22)).xxx,bark.rgb,.68)*lerp(float3(1.38,1.33,1.22),float3(.93,.98,.90),smoothstep(-.9,1.2,a+.5*b));")
            TEXT("float l=smoothstep(.083,.19,Lichen.g+.045*b-.05*Age);")
            TEXT("wood=lerp(wood,Lichen*float3(.66,.70,.58),l*.42);")
            TEXT("float moss=smoothstep(.30,.64,Velvet.g*.89+bark.g*.9+.16*a+.091*b);");
        Input(Color,"Age",Variation);
        auto* Rough=Code(-330,120,TEXT(""),CMOT_Float1);
        auto* Relief=Code(-320,420,TEXT(""));
        if (Buttress)
        {
            // Fibrous bark breaks into rough plates in places.
            auto* Facing=Node<UMaterialExpressionVertexNormalWS>(M,-1800,3700);
            const FPlanes Skin=Planes(TEXT("eucalyptus_bark"),150.f,false), Plate=Planes(TEXT("bark_platanus"),140.f,false);
            const FPlanes SkinN=Planes(TEXT("eucalyptus_bark"),150.f,true), PlateN=Planes(TEXT("bark_platanus"),140.f,true);
            const FString Mix=FString(Weights)+Drift+TEXT("float4 skin=SX*w.x+SY*w.y+SZ*w.z,plate=PX*w.x+PY*w.y+PZ*w.z;")
                TEXT("float f=smoothstep(.05,.6,.55*a+.35*b+6.*(plate.g-skin.g)+.35);float4 bark=lerp(skin,plate,f);");
            for (auto* C:{Color,Rough,Relief})
            {
                Input(C,"N",Facing);
                Sides(C,TEXT("S"),Skin,5);
                Sides(C,TEXT("P"),Plate,5);
                if (C==Color) continue;
                Input(C,"Point",Point);
                Input(C,"Age",Variation);
            }
            auto* Across=Code(-1490,2820,TEXT("return float2(Point.x-.58*Point.y,Point.y*.42-Point.z)/79.;"),CMOT_Float2);
            Input(Across,"Point",Point);
            Input(Color,"Lichen",Map(TEXT("lichen_rock"),Across));
            Input(Color,"Velvet",Map(TEXT("moss_wood"),Across));
            Input(Color,"Ridge",Tint,4);
            Color->Code=Mix+Weathered+TEXT("float tip=smoothstep(.38,.93,Ridge+.8*Velvet.g+.24*b+.18*a);moss=max(moss*.7,tip*.84);")
                TEXT("return lerp(wood,Velvet*float3(.38,.50,.29),moss)*Tint*lerp(1.,.52,Wet);");
            Rough->Code=Mix+TEXT("return clamp(bark.a,.45,.95);");
            // The planes give a slope in world space. Turn it back into the
            // frame of the surface, where the engine handles both its sides.
            Sides(Relief,TEXT("A"),SkinN,0);
            Sides(Relief,TEXT("B"),PlateN,0);
            Relief->Code=Mix+TEXT("float2 x=lerp(AX.xy*2.6,BX.xy*1.7,f),y=lerp(AY.xy*2.6,BY.xy*1.7,f),z=lerp(AZ.xy*2.6,BZ.xy*1.7,f);")
                TEXT("return normalize(mul(Parameters.TangentToWorld,N+w.x*float3(0,x.x,-x.y)+w.y*float3(y.x,0,-y.y)+w.z*float3(z.x,z.y,0)));");
        }
        else
        {
            // Vertex alpha names the kind of bark, see species in
            // tools/canopy.py. Every part of one tree shares it. Warp only at
            // a low frequency so that relief and colour stay registered.
            auto* Kind=Code(-1040,2820,TEXT("return saturate(1.-abs(Species*3.-float4(0.,1.,2.,3.)));"),CMOT_Float4);
            Input(Kind,"Species",Tint,4);
            auto* Grain=Coords(TEXT("return UV+.021*sin(UV.yx*3.4+Age*17.)+Age*float2(4.29,7.13);"));
            Input(Grain,"Age",Variation);
            auto Layer=[&](const TCHAR* Key,bool Normal){
                auto* T=Map(Key,Grain,Normal);
                T->SamplerSource=SSM_Wrap_WorldGroupSettings;
                return T;
            };
            const TCHAR* Keys[]={TEXT("A"),TEXT("B"),TEXT("C")};
            for (int I=0;I<3;++I)
            {
                auto* T=Layer(BarkNames[I],false);
                Input(Color,Keys[I],T,5);
                Input(Rough,Keys[I],T,5);
                Input(Relief,Keys[I],Layer(BarkNames[I],true));
            }
            Input(Color,"D",Layer(TEXT("bark_brown_02"),false));
            Input(Relief,"D",Layer(TEXT("bark_brown_02"),true));
            for (auto* C:{Color,Rough,Relief}) Input(C,"Kind",Kind);
            Input(Color,"Lichen",Map(TEXT("lichen_rock"),Coords(TEXT("return UV*1.26;"))));
            Input(Color,"Velvet",Map(TEXT("moss_wood"),Coords(TEXT("return UV*.92;"))));
            Color->Code=Drift+TEXT("float4 bark=A*Kind.x+B*Kind.y+C*Kind.z+float4(D*1.2,1.)*Kind.w;")+Weathered+
                TEXT("float3 result=lerp(wood,Velvet*float3(.36,.47,.31),moss*.8)*Tint;")+
                (Branches?TEXT("return result;"):TEXT("return result*lerp(1.,.52,Wet);"));
            Rough->Code=TEXT("return clamp(A.a*Kind.x+B.a*Kind.y+C.a*Kind.z+.86*Kind.w,.45,.95);");
            Relief->Code=TEXT("float2 n=A.xy*Kind.x*1.1+B.xy*Kind.y*2.1+C.xy*Kind.z*2.4+D.xy*Kind.w*1.4;return normalize(float3(n,.91));");
        }
        D->Roughness.Connect(0,Rough);
        D->Normal.Connect(0,Relief);
    }
    if (Branches)
    {
        M->BlendMode=BLEND_Masked;
        auto* Clip=Code(-350,670,
            TEXT("float3 ray=ActorPos.xyz+float3(0,0,72)-EyePos.xyz;float len=max(1.,length(ray));float3 d=Point.xyz-EyePos.xyz;float z=dot(d,ray/len);")
            TEXT("float r=length(d-ray*z/len);return (len<1150 && z<len-1 && z>0 && r<86+15*z/len)?0.:1.;"),CMOT_Float1);
        Input(Clip,"Point",Point);
        Input(Clip,"ActorPos",ActorPos);
        Input(Clip,"EyePos",Node<UMaterialExpressionCameraPositionWS>(M,-1300,990));
        D->OpacityMask.Connect(0,Clip);
    }
    if (Young)
    {
        M->BlendMode=BLEND_Masked;
        auto* Clip=Code(-350,670,
            TEXT("if(GetShadowReplaceState()) return 1.;")
            TEXT("float2 pixel=floor(Parameters.SvPosition.xy)+View.StateFrameIndexMod8*5.588238;")
            TEXT("float threshold=frac(52.982*frac(dot(pixel,float2(.06711056,.00583715))));")
            TEXT("float3 d=Point.xyz-EyePos.xyz;float3 ray=ActorPos.xyz+float3(0,0,72)-EyePos.xyz;float len=max(1.,length(ray));")
            TEXT("if(len>=1150.) return 1.;")
            TEXT("float z=dot(d,ray/len);float r=length(d-ray*z/len);float width=66.+20.*saturate(z/len);")
            TEXT("float fade=z>0.?(1.-smoothstep(width,width+50.,r))*(1.-smoothstep(len-40.,len+10.,z)):0.;")
            TEXT("fade=max(fade,1.-smoothstep(70.,240.,length(d)));")
            TEXT("return fade>threshold?0.:1.;"),CMOT_Float1);
        Input(Clip,"Point",Point);
        Input(Clip,"ActorPos",ActorPos);
        Input(Clip,"EyePos",Node<UMaterialExpressionCameraPositionWS>(M,-1300,990));
        D->OpacityMask.Connect(0,Clip);
    }
    if (Twig)
    {
        // PVE and the hand-placed lianas have very different UV scales.
        // Sample bark in physical space so the grain spans the continuous
        // forks without a seam or uniform tubular streak.
        auto* Facing=Node<UMaterialExpressionVertexNormalWS>(M,-1800,3700);
        const FPlanes Skin=Planes(TEXT("eucalyptus_bark"),58.f,false), SkinN=Planes(TEXT("eucalyptus_bark"),58.f,true);
        auto* B=Code(-1310,960,TEXT("return float2(Point.y-.36*Point.x,-Point.z-.41*Point.x)/67.;"),CMOT_Float2);
        Input(B,"Point",Point);
        Input(Color,"N",Facing);
        Sides(Color,TEXT("S"),Skin,0);
        Input(Color,"Moss",Map(TEXT("moss_wood"),B));
        Input(Color,"Age",Variation);
        Color->Code=FString(Weights)+TEXT("float3 p=Point.xyz;float v=.5+.27*sin(.048*p.x+.071*p.z+Age*31.)+.2*sin(.083*p.y-.043*p.z);")
            TEXT("float3 bark=SX*w.x+SY*w.y+SZ*w.z;bark=lerp(dot(bark,float3(.33,.45,.22)).xxx,bark,.6)*float3(1.12,1.1,1.02);")
            TEXT("float3 lichen=Moss*float3(.33,.37,.16);float mask=smoothstep(.135,.41,Moss.g+.16*v-.09*Age);")
            TEXT("return lerp(bark,lichen,mask*.68)*(.63+.49*v);");
        auto* Relief=Code(-320,420,*(FString(Weights)+
            TEXT("return normalize(mul(Parameters.TangentToWorld,N+1.9*(w.x*float3(0,AX.x,-AX.y)+w.y*float3(AY.x,0,-AY.y)+w.z*float3(AZ.x,AZ.y,0))));")));
        Input(Relief,"N",Facing);
        Sides(Relief,TEXT("A"),SkinN,0);
        D->Normal.Connect(0,Relief);
        D->Roughness.Constant=.79f;
        D->Specular.UseConstant=true;
        D->Specular.Constant=.21f;
    }
    if (Name==TEXT("figform"))
    {
        // Earth galleries, thin ochre brackets and fruit. Vertex alpha
        // distinguishes rough caps, dry soil and waxy fruit skins.
        Input(Color,"Coord",UV);
        Input(Color,"Finish",Tint,4);
        auto* Peel=Map(TEXT("Peel"),UV);
        Input(Color,"Grain",Peel);
        // StaticMeshBuilder encodes linear mesh colours into sRGB bytes.
        // Decode the colour before applying the mottling. Alpha is linear.
        Color->Code=TEXT("float3 skin=pow(max(.0,(Tint+.055)/1.055),2.4);")
            TEXT("float3 fruit=skin*(.52+.81*Grain.b)*lerp(float3(1,1,1),float3(.52,.27,.23),Grain.g);")
            TEXT("fruit+=Grain.r*float3(.125,.061,.015);")
            TEXT("float ring=.79+.07*sin(41.*Coord.y+6.3*Grain.b+2.4*sin(Coord.x*11.))+.16*sin(17.*Coord.y+3.*Grain.b);")
            TEXT("float3 cap=skin*lerp(1.,ring,1.-smoothstep(.49,.69,Coord.y))*(.49+Grain.b);")
            TEXT("float3 tube=skin*float3(.43,.36,.38)*(.46+Grain.b);")
            TEXT("return Finish>.68?fruit:Finish>.11?cap:tube;");
        auto* Surface=Code(-190,440,TEXT("return lerp(.91,.28+.17*Grain.g+.11*Grain.b,Finish);"),CMOT_Float1);
        Input(Surface,"Finish",Tint,4);
        Input(Surface,"Grain",Peel);
        D->Specular.UseConstant=true;
        D->Specular.Constant=.17f;
        D->Normal.Connect(0,Map(TEXT("PeelNormals"),UV,true));
        D->Roughness.UseConstant=false;
        D->Roughness.Connect(0,Surface);
    }
    if (CutLeaf)
    {
        // Each folded blade carries a separate vein pattern. Colour,
        // surface relief, damp edges and the backlit midrib share the map.
        const bool Alive=Name==TEXT("figleaf");
        auto* Grain=Map(TEXT("Lamina"),UV);
        Input(Color,"Grain",Grain);
        D->Normal.Connect(0,Map(TEXT("LaminaNormals"),UV,true));
        if (Alive)
            Color->Code=TEXT("float3 blade=pow(max(Tint,.0001),1.36)*float3(1.02,1.10,.66)*(.25+1.26*Grain.r);")
                TEXT("blade*=lerp(float3(1,1,1),float3(.96,.46,.24),Grain.b);")
                TEXT("return blade+Grain.g*float3(.043,.055,.013);");
        else
        {
            Input(Color,"Damp",Tint,4);
            Color->Code=TEXT("float3 dead=pow(max(Tint,.0001),1.73)*float3(.98,.9,.83)*(.17+1.19*Grain.r);")
                TEXT("dead*=1.-.62*Grain.b;return (dead+Grain.g*float3(.057,.037,.018))*(1.-Damp*.5);");
        }
        auto* Cuticle=Code(-240,310,Alive?TEXT("return .54-.29*Grain.r+.15*Grain.b;"):
            TEXT("return lerp(.82-.26*Grain.r,.21+.18*Grain.b,Damp);"),CMOT_Float1);
        Input(Cuticle,"Grain",Grain);
        if (!Alive) Input(Cuticle,"Damp",Tint,4);
        D->Roughness.UseConstant=false;
        D->Roughness.Connect(0,Cuticle);
        D->Specular.UseConstant=true;
        D->Specular.Constant=Alive?.28f:.18f;
        if (!Alive)
        {
            // Dry leaves are thin. Against the light they glow a dull amber.
            M->SetShadingModel(MSM_TwoSidedFoliage);
            auto* Light=Code(-100,880,TEXT("return Leaf*float3(.92,.50,.19)*(1.-.45*Veins.g)*(1.-.5*Damp);"));
            Input(Light,"Leaf",Color);
            Input(Light,"Veins",Grain);
            Input(Light,"Damp",Tint,4);
            Through=Light;
            D->SubsurfaceColor.Connect(0,Light);
        }
        else
        {
            M->SetShadingModel(MSM_TwoSidedFoliage);
            auto* Light=Code(-100,880,TEXT("return Leaf*float3(.88,1.02,.38)*(1.-.52*Veins.g);"));
            Input(Light,"Leaf",Color);
            Input(Light,"Veins",Grain);
            Through=Light;
            D->SubsurfaceColor.Connect(0,Light);
            M->MaxWorldPositionOffsetDisplacement=21.f;
            auto* Wind=Code(-420,590,
                TEXT("float3 d=Point.xyz-Actor.xyz;float bend=(1.-smoothstep(12.,72.,length(d.xy)))*(1.-smoothstep(67.,146.,abs(d.z)));")
                TEXT("float sweep=sin(TimeSec*1.43+dot(Point.xyz,float3(.0072,.012,.009)));")
                TEXT("float tremor=.24*sin(TimeSec*3.52+Point.z*.044+Point.y*.031);")
                TEXT("return Tip*(float3(1.64,.89,.72)*(sweep+tremor)+float3(d.xy/max(1.,length(d.xy)),-.49)*bend*18.);"));
            Input(Wind,"Actor",ActorPos);
            Input(Wind,"Point",Point);
            Input(Wind,"TimeSec",Clock);
            Input(Wind,"Tip",Tint,4);
            D->WorldPositionOffset.Connect(0,Wind);
        }
    }
    if (Leaves)
    {
        auto* Atlas=Map(LeafScan?Name:FString(TEXT("Botany")),UV);
        M->BlendMode=BLEND_Masked;
        M->OpacityMaskClipValue=.32f;
        Input(Color,"Blade",Atlas);
        Color->Code=Loose?TEXT("return Blade.g*Tint*float3(.96,.65,.39);"):
            TEXT("float var=.73+.23*sin(dot(Point.xy,float2(.024,.035))+Point.z*.011);return Blade*Tint*float3(1.10,1.24,.62)*var;");
        D->Normal.Connect(0,Map(LeafScan?Name:FString(TEXT("BotanyNormals")),UV,true));
        if (LeafScan)
        {
            Input(Color,"Age",Variation);
            Color->Code=TEXT("float3 hue=lerp(float3(.86,1.12,.66),float3(1.34,1.30,.55),smoothstep(.13,.95,Age));")
                TEXT("return Blade*Tint*lerp(hue,float3(1.06,.87,.91),saturate((Blade.r-Blade.g)*9.));");
            // Whole crowns vary less than single plants on the ground.
            // Even so, seen from above no two neighbours are the same
            // green, and one in fifteen has fresh young leaves. Red ones would
            // turn to cream below, where all plants share their hues.
            if (Tree) Color->Code=FString(TEXT("float3 h=Age<.5?lerp(float3(.58,.84,.62),float3(.95,1.08,.68),Age*2.):lerp(float3(.95,1.08,.68),float3(1.12,1.17,.52),Age*2.-1.);"))+
                // The feathery jacaranda turns to cream in full sun.
                (Name.StartsWith(TEXT("jacaranda"))?TEXT("h*=float3(.72,.84,.46);"):TEXT(""))+
                TEXT("return Blade*Tint*lerp(h,float3(1.02,1.22,.42),smoothstep(.93,.97,Age));");
        }
        // Feather the line of sight instead of carving a cylinder through every
        // spray. Keep the distant canopy mask and its shadow coverage intact.
        auto* Clip=Code(-330,280,*FString::Printf(TEXT("const float Far=%.0f;")
            TEXT("float2 pixel=floor(Parameters.SvPosition.xy)+View.StateFrameIndexMod8*5.588238;")
            TEXT("float threshold=frac(52.982*frac(dot(pixel,float2(.06711056,.00583715))));")
            TEXT("float3 d=Point.xyz-EyePos.xyz;")
            // Each plant has its own distance, and shadows never fade: the
            // cached ones would keep the holes when the player comes closer.
            TEXT("float gone=Far>0.&&!GetShadowReplaceState()?smoothstep(Far*.62,Far*.92,length(d)+(Age-.5)*Far*.14):0.;float seen=gone>threshold?0.:Mask;")
            TEXT("float3 ray=ActorPos.xyz+float3(0,0,72)-EyePos.xyz;float len=max(1.,length(ray));")
            TEXT("float z=dot(d,ray/len);float lift=ActorPos.w;")
            TEXT("if(len>=1150 || z<0 || z>len+65) return seen;")
            TEXT("float r=length(d-ray*z/len);float end=len-7+lift*40;")
            TEXT("float width=48+16*z/len+lift*38;")
            TEXT("float fade=(1.-smoothstep(width,width+44+lift*27,r))*(1.-smoothstep(end-19,end+28,z));")
            // A whole crown right at the lens hides more than a fern does.
            TEXT("fade=max(fade,1.-smoothstep(%s,length(d)));")
            TEXT("return fade>threshold?0.:seen;"),PlantReach(Name),Tree?TEXT("70.,240."):TEXT("30.,116.")),CMOT_Float1);
        Input(Clip,"Age",Variation);
        Input(Clip,"Mask",Atlas,4);
        Input(Clip,"Point",Point);
        Input(Clip,"ActorPos",ActorPos);
        Input(Clip,"EyePos",Node<UMaterialExpressionCameraPositionWS>(M,-1350,920));
        D->OpacityMask.Connect(0,Clip);
        if (!Loose)
        {
            M->SetShadingModel(MSM_TwoSidedFoliage);
            // Leaves pass about as much yellow-green light as they reflect.
            auto* Glow=Code(-390,480,TEXT("return Light*float3(.92,1.06,.33);"));
            Input(Glow,"Light",Color);
            Through=Glow;
            D->SubsurfaceColor.Connect(0,Glow);
            auto* Breeze=Code(-370,650,
                TEXT("float3 d=Point.xyz-ActorPos.xyz;float f=(1.-smoothstep(16.,85.,length(d.xy)))*(1.-smoothstep(72.,162.,abs(d.z)));")
                TEXT("float gust=sin(TimeSec*1.68+Point.x*.006+Point.z*.021)+.34*sin(Point.y*.027+TimeSec*2.61);")
                TEXT("return Tip*(float3(2.25,1.36,.47)*gust+float3(d.xy/max(1.,length(d.xy)),-.54)*f*44);"));
            if (Tree)
                Breeze->Code=TEXT("float3 p=Point.xyz*.01; float wave=sin(TimeSec*1.19+dot(p,float3(.21,.41,.029))); ")
                    TEXT("float flutter=sin(p.y*2.73+TimeSec*2.71+p.x*2.1);return Tip*float3(5.73,3.86,1.87)*(wave+.32*flutter);");
            if (GroveLeaf) M->MaxWorldPositionOffsetDisplacement=Tree?9.6f:48.f;
            Input(Breeze,"ActorPos",ActorPos);
            Input(Breeze,"Point",Point);
            Input(Breeze,"TimeSec",Clock);
            Input(Breeze,"Tip",Tint,4);
            D->WorldPositionOffset.Connect(0,Breeze);
            D->Roughness.Constant=Tree?.56f:.495f;
        }
    }
    if (Water)
    {
        // Keep the actual river bed visible. The volume attenuates red
        // light most quickly, while blackwater still absorbs some blue.
        M->SetShadingModel(MSM_SingleLayerWater);
        M->RefractionMethod=RM_PixelNormalOffset;
        D->Refraction.Connect(0,Code(-330,940,TEXT("return 1.095;"),CMOT_Float1));
        auto* Volume=Node<UMaterialExpressionSingleLayerWaterMaterialOutput>(M,380,600);
        Volume->ScatteringCoefficients.Connect(0,Code(-96,1020,TEXT("return float3(.00030,.00034,.00017);")));
        Volume->AbsorptionCoefficients.Connect(0,Code(-96,1160,TEXT("return float3(.011,.015,.029);")));
        Volume->PhaseG.Connect(0,Code(-96,1300,TEXT("return .18;"),CMOT_Float1));

        // Offset two samples along the flow channel with a half-cycle
        // stagger. Each map resets only while its weight is zero.
        auto* Flow=Node<UMaterialExpressionTextureCoordinate>(M,-1800,-360);
        Flow->CoordinateIndex=1;
        // Low swells move the silhouette at the bank. Keep the amplitude
        // below one centimetre so the contact grid stays representative.
        // WPO also keeps this material on its own UE 5.3 depth pass shader.
        auto* Swell=Code(-480,820,
            TEXT("float2 p=UV-Flow*.21*sin(TimeSec*1.3+dot(UV,float2(.43,.71))); ")
            TEXT("float a=dot(p,float2(.86,1.4))-.92*TimeSec; float b=dot(p,float2(-1.62,.93))+.64*TimeSec;")
            TEXT("return float3(0,0,.48*sin(a)+.27*sin(b+sin(a)));"));
        Input(Swell,"UV",UV);
        Input(Swell,"Flow",Flow);
        Input(Swell,"TimeSec",Clock);
        D->WorldPositionOffset.Connect(0,Swell);
        auto Current=[&](const TCHAR* Offset)
        {
            auto* C=Coords(Offset);
            Input(C,"Flow",Flow);
            Input(C,"Wake",Shore,4);
            return Map(TEXT("Ripples"),C,true);
        };
        auto* A=Current(TEXT("return (UV-Flow*(frac(TimeSec*.23)-.5)*(.69+.26*Wake))*.19;"));
        auto* B=Current(TEXT("return (UV-Flow*(frac(TimeSec*.23+.5)-.5)*(.69+.26*Wake))*.19+.43;"));
        auto* C=Map(TEXT("Ripples"),Coords(TEXT("return UV.yx*.49+TimeSec*float2(-.039,.022);")),true);
        auto* Waves=Code(-540,460,*(FString(
            TEXT("float w=abs(frac(TimeSec*.23)*2.-1.); float2 r=lerp(A.xy,B.xy,w)*(.235+.24*Eddy)+C.yx*(.071+.081*Eddy);")
            TEXT("float4 rings[4]={Wake0,Wake1,Wake2,Wake3}; float spray=0.;")
            TEXT("[unroll] for(int j=0;j<4;j++){float4 q=rings[j];float age=TimeSec-q.z;float2 d=Point.xy-q.xy;")
            TEXT("float l=length(d);float t=l-age*95.;float m=q.w*saturate(age*12.)*saturate(1.-age*.62)*saturate(1.-abs(t+8.)/27.);")
            TEXT("r+=d/max(l,1.)*(m*sin(t*.33)*.163);spray+=m*m;}")
            TEXT("[branch] if(Storm.x>.01){"))+Rings+TEXT("}return float3(r,saturate(spray));")));
        Input(Waves,"Storm",Param(TEXT("Storm")));
        Input(Waves,"TimeSec",Clock);
        Input(Waves,"Point",Point);
        Input(Waves,"A",A);
        Input(Waves,"B",B);
        Input(Waves,"C",C);
        Input(Waves,"Eddy",Shore,4);
        for (const TCHAR* Wake:{TEXT("Wake0"),TEXT("Wake1"),TEXT("Wake2"),TEXT("Wake3")})
            Input(Waves,Wake,Param(Wake));
        auto* N=Code(-250,430,TEXT("return normalize(float3(Waves.xy,1.));"));
        Input(N,"Waves",Waves);
        D->Normal.Connect(0,N);
        auto* Foam=Code(-650,-320,
            TEXT("float gap=max(0.,Bed-Z);float rim=1.-smoothstep(0.,10.+16.*Eddy,gap);")
            TEXT("float noise=abs(B.x-C.y*.51)+.28*abs(C.x);float flecks=smoothstep(.24,.68,noise);")
            // Below the waterfall the pool is white and breaks up further out.
            TEXT("float boil=saturate(1.12-length(Point.xy-Foot.xy)/640.);boil*=boil;float froth=smoothstep(.10,.55,noise+.9*boil-.25);")
            TEXT("return saturate(flecks*((.13+.62*Eddy)*rim+.047*Eddy+Waves.z*.93)+boil*froth*.95);"),CMOT_Float1);
        Input(Foam,"Point",Point);
        Input(Foam,"Foot",Code(-900,-400,*FString::Printf(TEXT("return float3(%.1f,%.1f,%.1f);"),FallFoot.X,FallFoot.Y,FallFoot.Z)));
        Input(Foam,"Bed",EngineInput(TEXT("/Script/Engine.MaterialExpressionSceneDepthWithoutWater"),-1340,1180));
        Input(Foam,"Z",Node<UMaterialExpressionPixelDepth>(M,-1340,1360));
        Input(Foam,"B",A);
        Input(Foam,"C",C);
        Input(Foam,"Eddy",Shore,4);
        Input(Foam,"Waves",Waves);
        Input(Color,"Foam",Foam);
        Color->Code=TEXT("return lerp(float3(.012,.014,.008),float3(.50,.50,.42),sqrt(Foam));");
        auto* Cover=Code(-220,-90,TEXT("return .026+.83*Foam;"),CMOT_Float1);
        Input(Cover,"Foam",Foam);
        D->Opacity.Connect(0,Cover);
        auto* Gloss=Code(-240,150,TEXT("return .108+.093*Eddy+.37*Foam;"),CMOT_Float1);
        Input(Gloss,"Foam",Foam);
        Input(Gloss,"Eddy",Shore,4);
        D->Roughness.UseConstant=false;
        D->Roughness.Connect(0,Gloss);
        D->Specular.UseConstant=true;
        D->Specular.Constant=.28f;
        auto* Bed=Code(-96,1450,TEXT("float f=smoothstep(.013,.089,abs(Waves.x+Waves.y*.72));return float3(.97,1.,.91)*(.94+.16*f);"));
        Input(Bed,"Waves",Waves);
        Volume->ColorScaleBehindWater.Connect(0,Bed);
    }
    if (!Water)
    {
        // Scans, generated plants and the floor come from different sources.
        // Seat every one of them in the same soil, moss and colour range, so
        // that neighbours read as one place.
        const bool Form=Name==TEXT("figform"), Fallen=Name==TEXT("figfall");
        const bool Plant=Leaves || Name==TEXT("figleaf");
        const bool Solid=Bark || Rock || SolidScan || Twig;
        auto* LandUV=Code(-1400,3100,TEXT("return (float2(-Point.y,Point.x)*(7./150.)+1024.5)/2048.;"),CMOT_Float2);
        Input(LandUV,"Point",Point);
        // The two shared samplers keep the bark inside the limit of sixteen.
        auto* Land=Map(TEXT("Land"),LandUV);
        Land->SamplerSource=SSM_Clamp_WorldGroupSettings;
        UMaterialExpressionTextureSample* Duff=nullptr;
        UMaterialExpressionTextureSample* Cushion=nullptr;
        // Metres along the two axes that lie flattest on the surface.
        const TCHAR* Facing=TEXT("float3 q=Point.xyz*.01,m=abs(N)+.10*sin(q*11.+q.yzx*17.);")
            TEXT("float2 p=m.z>.62?q.xy:(m.x>m.y?q.yz:q.xz);");
        // Where the axis changes, the coordinates jump and the smallest mip
        // would draw a line. Take the pixel's own size instead.
        auto Steady=[&](UMaterialExpressionTextureSample* S,float Repeat){
            S->MipValueMode=TMVM_Derivative;
            for (int I=0;I<2;++I)
            {
                UMaterialExpression* Step=I?(UMaterialExpression*)Node<UMaterialExpressionDDY>(M,-1700,TY):Node<UMaterialExpressionDDX>(M,-1700,TY);
                (I?Cast<UMaterialExpressionDDY>(Step)->Value:Cast<UMaterialExpressionDDX>(Step)->Value).Connect(0,Point);
                auto* Size=Code(-1500,TY,*(I?FString::Printf(TEXT("return float2(0.,length(Step)*%.4f);"),Repeat*.01f):
                    FString::Printf(TEXT("return float2(length(Step)*%.4f,0.);"),Repeat*.01f)),CMOT_Float2);
                Input(Size,"Step",Step);
                (I?S->CoordinatesDY:S->CoordinatesDX).Connect(0,Size);
            }
        };
        if (Solid || Fallen)
        {
            // The floor's own leaf litter, laid on along the axis that the
            // surface faces most. A ragged border hides where that changes.
            auto* DuffUV=Code(-1400,3300,*(FString(Facing)+
                TEXT("return float2(p.x*.47+p.y*.19,p.y*.47-p.x*.19);")),CMOT_Float2);
            Input(DuffUV,"Point",Point);
            Input(DuffUV,"N",Node<UMaterialExpressionVertexNormalWS>(M,-1600,3300));
            Duff=Map(TEXT("forest_leaves_03"),DuffUV);
            Steady(Duff,.51f);
            Duff->SamplerSource=SSM_Wrap_WorldGroupSettings;
        }
        if (Solid)
        {
            auto* MossUV=Code(-1400,3500,*(FString(Facing)+TEXT("return p*.83;")),CMOT_Float2);
            Input(MossUV,"Point",Point);
            Input(MossUV,"N",Node<UMaterialExpressionVertexNormalWS>(M,-1600,3500));
            Cushion=Map(TEXT("moss_wood"),MossUV);
            Steady(Cushion,.83f);
            Cushion->SamplerSource=SSM_Wrap_WorldGroupSettings;
        }
        // Where two solid surfaces meet, soil gathers and moss starts. The
        // global distance field finds those creases wherever things stand.
        UMaterialExpression* Open=nullptr;
        if (Solid || Ground) Open=EngineInput(TEXT("/Script/Engine.MaterialExpressionDistanceFieldApproxAO"),-1400,3000);
        // R soil and leaf litter, G moss, B shade at the contact.
        UMaterialExpressionCustom* Cover=nullptr;
        const TCHAR* Height=TEXT("float above=Point.z-(dot(Land.rg,float2(6528.,25.5))-3200.);float2 p=Point.xy*.01;")
            TEXT("float inside=1.-smoothstep(178.,189.,max(abs(p.x),abs(p.y)));")
            TEXT("float rough=sin(p.x*7.1+sin(p.y*5.3))*sin(p.y*6.7+1.3*sin(p.x*4.1))+.45*sin(p.x*23.+p.y*17.);");
        if (Solid)
        {
            // Rain splashes soil highest on trunks. Moss lies on whatever
            // faces the sky and climbs the foot of a trunk on damp ground.
            const float Splash=Bark?24.f:Twig?9.f:SolidScan?13.f:10.f;
            const float Climb=Bark?.62f:0.f;
            const float Growth=Twig?.15f:Bark?.52f:Name==TEXT("dry_branches_medium_01")?.35f:.85f;
            Cover=Code(-560,3100,*(FString(Height)+FString::Printf(
                TEXT("const float Splash=%.2f,Climb=%.2f,Growth=%.2f;"),Splash,Climb,Growth)+
                TEXT("float leaf=saturate(Duff.g*4.)-.4;float dry=1.-Wet;")
                TEXT("float soil=1.-smoothstep(Splash*.18,Splash,above-Splash*(.17*rough+.62*leaf));")
                TEXT("float crease=smoothstep(.22,.72,1.-saturate(Open)+.22*leaf);soil=max(soil,.8*crease*smoothstep(-.45,.25,N.z));")
                TEXT("float damp=smoothstep(.34,.68,Land.b);float tuft=saturate(Cushion.g*5.)-.5;")
                TEXT("float torn=sin(p.x*2.7+1.9*sin(p.y*1.9))*sin(p.y*3.1+1.4*sin(p.x*2.2))+.5*rough;")
                TEXT("float up=smoothstep(.42,.98,.86*N.z+.62*tuft+.17*torn);")
                TEXT("float foot=Climb*damp*(1.-smoothstep(20.,175.,above-34.*rough))*smoothstep(-.32,.22,tuft)*smoothstep(-.15,.55,torn+.9*tuft);")
                TEXT("float moss=Growth*saturate(up*(.16+.84*damp)+foot+.55*crease*smoothstep(-.3,.25,tuft))*(1.-.75*Wet);")
                TEXT("moss*=lerp(.22,1.,smoothstep(-.40,.28,tuft+.12*torn));")
                TEXT("return float3(soil*dry*inside*.93,moss,lerp(1.,lerp(.42,1.,smoothstep(-4.,Splash*.9,above)),inside)*(1.-.3*crease));")));
            Input(Cover,"Open",Open);
            Input(Cover,"Duff",Duff);
            Input(Cover,"Cushion",Cushion);
            Input(Cover,"N",Node<UMaterialExpressionVertexNormalWS>(M,-1400,3700));
            if (Wet) Input(Cover,"Wet",Wet);
            else Cover->Code=TEXT("const float Wet=0.;")+Cover->Code;
        }
        else if (Loose)
            Cover=Code(-560,3100,*(FString(Height)+TEXT("return float3(.20*inside,0.,lerp(1.,lerp(.72,1.,smoothstep(0.,4.,above)),inside));")));
        else if (Fallen)
            Cover=Code(-560,3100,*(FString(Height)+TEXT("return float3(.34*inside,0.,1.);")));
        else if (Plant)
            Cover=Code(-560,3100,*(FString(Height)+
                TEXT("float soil=.72*(1.-smoothstep(1.,12.,above-2.6*rough));")
                TEXT("return float3(soil*inside,0.,lerp(1.,lerp(.46,1.,smoothstep(-2.,38.,above)),inside));")));
        if (Cover)
        {
            Input(Cover,"Point",Point);
            Input(Cover,"Land",Land);
        }
        // Water left by rain. It runs down bark in dark streaks, lies in the
        // hollows of rocks and logs and films the upper side of leaves.
        UMaterialExpressionCustom* Rain=nullptr;
        const bool Film=Fallen || Plant;
        if (Solid || Film)
        {
            Rain=Code(-560,3900,Solid?
                *(FString(Bark?TEXT("const float Stem=1.;"):Twig?TEXT("const float Stem=.8;"):TEXT("const float Stem=0.;"))+
                TEXT("float3 p=Point.xyz*.01;float run=sin(UV.x*6.7+1.4*sin(p.z*.83+p.x)+Age*9.)+.55*sin(UV.x*17.3-1.1*sin(p.z*1.7));")
                TEXT("float wall=Stem*smoothstep(.15,1.15,run);")
                TEXT("float pool=smoothstep(.45,.95,N.z)*smoothstep(-.2,.7,sin(p.x*2.3+sin(p.y*3.1))+.5*sin(p.y*5.7-p.x*4.4));")
                TEXT("return saturate(max(max(wall,pool)*lerp(.38,1.,Land.b),Storm.x*(.34+.50*saturate(N.z)+.22*wall)));")):
                TEXT("float3 p=Point.xyz*.01;float blot=sin(p.x*3.1+1.7*sin(p.y*2.7)+Age*11.)*sin(p.y*3.7+p.z*2.9);")
                TEXT("float beads=sin(p.x*61.+p.z*47.)*sin(p.y*57.-p.z*39.);")
                TEXT("return max(smoothstep(-.45,.6,blot+.5*beads)*(.3+.7*abs(N.z))*lerp(.5,1.,Land.b),Storm.x*(.55+.40*abs(N.z)));"),CMOT_Float1);
            Input(Rain,"Storm",Param(TEXT("Storm")));
            Input(Rain,"Point",Point);
            Input(Rain,"Land",Land);
            Input(Rain,"Age",Variation);
            if (Solid) Input(Rain,"UV",UV);
            Input(Rain,"N",Node<UMaterialExpressionVertexNormalWS>(M,-1400,3900));
        }
        // Pull is the share of a common hue, Flat the loss of contrast
        // around one middle value.
        const float Mid=Plant && !Loose?.078f:.060f;
        const float Pull=Form?.12f:Ground || Loose?.30f:Plant?.48f:Bark?.42f:.52f;
        const float Flat=Form?.10f:Ground || Loose?.16f:Plant?.34f:Bark?.12f:SolidScan || Rock?.14f:.30f;
        FString Shared=FString::Printf(TEXT("const float Mid=%.3f,Pull=%.2f,Flat=%.2f;"),Mid,Pull,Flat);
        Shared+=TEXT("float3 c=max(Albedo,0.);float green=")+FString(Plant?TEXT("saturate(.4+5.*(c.g-c.r)/(c.g+c.r+.001))"):Solid?TEXT("Cover.g"):TEXT("0."))+TEXT(";");
        if (Rain) Shared+=Solid?TEXT("c*=lerp(1.,.58,Rain);"):Fallen || Loose?TEXT("c*=lerp(1.,.62,Rain);"):TEXT("c*=lerp(1.,.88,Rain);");
        // Low leaves live in shade and are deep green. In a sun patch they
        // still have to stay short of white.
        if (Plant && !Loose) Shared+=Tree?TEXT("c*=.9;"):TEXT("c*=.72;");
        // Shoots and sticks are bare young bark, still darker than a leaf.
        if (Twig) Shared+=TEXT("c*=.66;");
        if (Solid) Shared+=TEXT("c=lerp(c,Cushion*float3(.35,.41,.22),Cover.g);");
        if (Duff) Shared+=TEXT("float3 duff=Duff*1.18;duff=lerp(dot(duff,float3(.33,.45,.22)).xxx,duff,.62)*float3(.60,.57,.53);c=lerp(c,duff,Cover.r);");
        else if (Cover) Shared+=TEXT("c=lerp(c,float3(.066,.052,.034),Cover.r);");
        Shared+=TEXT("float L=max(dot(c,float3(.2126,.7152,.0722)),.0015);")
            TEXT("c=lerp(c,L*lerp(float3(1.14,.99,.68),float3(.82,1.11,.44),green),Pull)*clamp(pow(L/Mid,-Flat),.55,1.75);")
            TEXT("c*=lerp(float3(1.09,1.02,.90),float3(.77,.90,.79),Land.b);");
        // Damp humus is darker than the scans, most of all in a sun patch.
        if (Ground) Shared+=TEXT("c*=float3(.60,.57,.52)*(1.-.42*smoothstep(.2,.75,1.-saturate(Open)));");
        if (Herbs) Shared+=TEXT("c=c*Herbs.a+Herbs.rgb;");
        // Dead leaves on top of the floor are a little drier than those in it.
        if (Loose) Shared+=TEXT("c*=float3(.70,.65,.57);");
        Shared+=Cover?TEXT("return c*Cover.b;"):TEXT("return c;");
        auto* Seat=Code(-150,-330,*Shared);
        Input(Seat,"Albedo",Albedo);
        Input(Seat,"Land",Land);
        if (Cover) Input(Seat,"Cover",Cover);
        if (Rain) Input(Seat,"Rain",Rain);
        if (Ground) Input(Seat,"Open",Open);
        if (Herbs)
        {
            Input(Herbs,"Land",Land);
            Input(Seat,"Herbs",Herbs);
        }
        if (Duff) Input(Seat,"Duff",Duff);
        if (Cushion) Input(Seat,"Cushion",Cushion);
        D->BaseColor.Connect(0,Seat);
        if (Through) Through->Inputs[0].Input.Connect(0,Seat);
        if (Rain)
        {
            // Soil and moss are matte, whatever they lie on.
            UMaterialExpression* Old=nullptr;
            if (!D->Roughness.UseConstant) Old=D->Roughness.Expression;
            auto* Matte=Code(-120,60,*((Old?FString():FString::Printf(TEXT("const float Under=%.3f;"),D->Roughness.Constant))+
                TEXT("float dry=Under;")+
                (Solid?TEXT("return lerp(lerp(dry,.33,Rain*.85),.86,max(Cover.r,Cover.g)*.9);"):
                    Fallen || Loose?TEXT("return lerp(lerp(max(dry,.62),.50,Rain),.90,Cover.r);"):TEXT("return lerp(lerp(dry,.35-.13*Storm.x,Rain),.86,Cover.r);"))),CMOT_Float1);
            if (Old) Input(Matte,"Under",Old,D->Roughness.OutputIndex);
            Input(Matte,"Rain",Rain);
            Input(Matte,"Storm",Param(TEXT("Storm")));
            Input(Matte,"Cover",Cover);
            D->Roughness.UseConstant=false;
            D->Roughness.Connect(0,Matte);
            if (Film)
            {
                auto* Gloss=Code(-120,240,Fallen || Loose?TEXT("return lerp(.05,.17,Rain);"):TEXT("return lerp(.20,.30+.16*Storm.x,Rain);"),CMOT_Float1);
                Input(Gloss,"Rain",Rain);
                Input(Gloss,"Storm",Param(TEXT("Storm")));
                D->Specular.UseConstant=false;
                D->Specular.Connect(0,Gloss);
            }
        }
    }
    M->PostEditChange();
    Save(M);
    return M;
}
