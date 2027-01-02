# River Valley source maps

The following maps come from [Poly Haven](https://polyhaven.com/license) under CC0. This covers the forest maps only. The separate chimp assets retain their own terms.

- [brown_mud_leaves_01](https://polyhaven.com/a/brown_mud_leaves_01)
- [forest_ground_04](https://polyhaven.com/a/forest_ground_04)
- [forest_leaves_03](https://polyhaven.com/a/forest_leaves_03)
- [mossy_rock](https://polyhaven.com/a/mossy_rock)
- [lichen_rock](https://polyhaven.com/a/lichen_rock)
- [moss_wood](https://polyhaven.com/a/moss_wood)
- [bark_brown_02](https://polyhaven.com/a/bark_brown_02)
- [dry_decay_leaves](https://polyhaven.com/a/dry_decay_leaves)
- [river_small_rocks](https://polyhaven.com/a/river_small_rocks)
- [fern_02](https://polyhaven.com/a/fern_02)
- [shrub_02](https://polyhaven.com/a/shrub_02)
- [shrub_03](https://polyhaven.com/a/shrub_03)
- [shrub_04](https://polyhaven.com/a/shrub_04)
- [grass_medium_01](https://polyhaven.com/a/grass_medium_01)
- [island_tree_01](https://polyhaven.com/a/island_tree_01)

The riverbank uses these Poly Haven CC0 scans. The same downloader retrieves each 2K glTF model, its geometry buffer and its material maps.

- [Rock Moss Set 01](https://polyhaven.com/a/rock_moss_set_01)
- [Dead Tree Trunk 02](https://polyhaven.com/a/dead_tree_trunk_02)
- [Tree Stump 01](https://polyhaven.com/a/tree_stump_01)
- [Rock Moss Set 02](https://polyhaven.com/a/rock_moss_set_02)
- [Rock Face 02](https://polyhaven.com/a/rock_face_02)
- [Root Cluster 01](https://polyhaven.com/a/root_cluster_01)
- [Dry Branches Medium 01](https://polyhaven.com/a/dry_branches_medium_01)
- [Fern 02](https://polyhaven.com/a/fern_02)
- [Nettle Plant](https://polyhaven.com/a/nettle_plant)
- [Periwinkle Plant](https://polyhaven.com/a/periwinkle_plant)
- [Shrub Sorrel 01](https://polyhaven.com/a/shrub_sorrel_01)

The trees, young plants and their bark come from these Poly Haven CC0 models and scans. `tools/trees.py` reduces the geometry, which is stored in `assets/trees`.

- [Tree Small 02](https://polyhaven.com/a/tree_small_02)
- [Island Tree 01](https://polyhaven.com/a/island_tree_01)
- [Jacaranda Tree](https://polyhaven.com/a/jacaranda_tree)
- [Pachira Aquatica 01](https://polyhaven.com/a/pachira_aquatica_01)
- [Calathea Orbifolia 01](https://polyhaven.com/a/calathea_orbifolia_01)
- [Anthurium Botany 01](https://polyhaven.com/a/anthurium_botany_01)
- [Shrub 01](https://polyhaven.com/a/shrub_01)
- [Bark Platanus](https://polyhaven.com/a/bark_platanus)
- [Eucalyptus Bark](https://polyhaven.com/a/eucalyptus_bark)
- [Chinese Hackberry Bark](https://polyhaven.com/a/chinese_hackberry_bark)

`tools/valley.py` extracts each mesh in local space, converts the normal maps to DirectX orientation and packs linear roughness and occlusion data for Unreal. Plant cutouts use the separate opacity or alpha map from each asset's download manifest. The plant forms are visual proxies for the forest habitat.

Epic's Electric Dreams project served as a visual and technical reference. No assets from the sample are needed to regenerate or play Primal.

From the project root, run `python tools/forest_assets.py` to download and validate the original maps. The level generator uses the surface photographs and DirectX normals, plus colour and opacity from plant textures. It synthesizes the tree geometry, foliage atlas and animated ripple normals locally. 


## Scanned models from Sketchfab

`tools/found.py` cuts the soil from these fig scans by b_nealie, bends them around our trunks and tones their colour down. They are under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).

- [Moreton Bay Fig Tree 2, rescan](https://sketchfab.com/3d-models/moreton-bay-fig-tree-2-rescan-c8108fd9761c496da981f31a200570ff)
- [Moreton Bay Fig Tree 2, low poly version](https://sketchfab.com/3d-models/moreton-bay-fig-tree-2-low-poly-version-a2eda5acabe443eba929a9a5e28b1b01)
- [Moreton Bay Fig Tree 6](https://sketchfab.com/3d-models/moreton-bay-fig-tree-6-fde4ceab6eb645a2b42fdbf9c638c1a5)

`tools/critters.py` uses these CC0 scans by [ffish.asia and floraZia.com](https://sketchfab.com/ffishAsia-and-floraZia).

- [Schlegel's Green Tree Frog](https://sketchfab.com/3d-models/cc0-schlegels-green-tree-frog-218caec043db49d4b41855ab7e92765d)
- [Small White, Pieris rapae](https://sketchfab.com/3d-models/cc0-small-white-pieris-rapae-e84c4b53815043f4b5c58faf60f93646)
- [Joro Spider, Nephila clavata](https://sketchfab.com/3d-models/cc0-joro-spider-nephila-clavata-77a30e2a1d7d4fc98a30b549ce10e185)

## Fab models, not included here

The taro, ginger, palm, leather fern, silver lady fern, climbing fig, ficus trunk, rotten log, termite mound, mushrooms and patterned butterflies are Megascans from [Fab](https://www.fab.com) under its Standard License. It allows them in the game but not in a public repository, so git ignores the baked files. Without the downloads `tools/found.py` leaves these models out.

## Sound recordings

Every sound in the game is a real recording. `tools/sounds.py` downloads them, cuts out the parts we use, removes rumble and background noise, and evens out how loud they are. Some are layered or made to sound distant. The chimpanzees are wild ones, most from the published supplements of field studies. The licences are [CC0](https://creativecommons.org/publicdomain/zero/1.0/), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) and [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/). The authors don't endorse this game.

- [Trade-offs in the production of animal vocal sequences](https://pmc.ncbi.nlm.nih.gov/articles/PMC5674848/) by Fedurek, Zuberbühler and Semple, CC BY 4.0
- [Re-emergence of the leaf clip gesture during an alpha takeover](https://pmc.ncbi.nlm.nih.gov/articles/PMC6026532/) by Kalan and Boesch, CC BY 4.0
- [Chimpanzee accumulative stone throwing](https://pmc.ncbi.nlm.nih.gov/articles/PMC4770594/) by Kühl and others, CC BY 4.0
- [Uniting against a common enemy](https://pmc.ncbi.nlm.nih.gov/articles/PMC7904213/) by Brooks and others, CC BY 4.0
- [Chimpanzee alarm call production meets key criteria for intentionality](https://pmc.ncbi.nlm.nih.gov/articles/PMC3797826/) by Schel and others, CC BY 4.0
- [Chimpanzee quiet hoo variants differ according to context](https://pmc.ncbi.nlm.nih.gov/articles/PMC5990785/) by Crockford, Gruber and Zuberbühler, CC BY 4.0
- [Social support reduces stress hormone levels in wild chimpanzees](https://pmc.ncbi.nlm.nih.gov/articles/PMC5097121/) by Wittig and others, CC BY 4.0
- [Chimpanzee, Rwanda](https://www.inaturalist.org/observations/325001961) by an iNaturalist user, CC0
- [Red-chested Cuckoo, Uganda](https://www.inaturalist.org/observations/150405619) by Tommy Andriollo, CC BY 4.0
- [Dusky Long-tailed Cuckoo, Uganda](https://www.inaturalist.org/observations/143988714) by Tommy Andriollo, CC BY 4.0
- [Blue-breasted Kingfisher, Uganda](https://www.inaturalist.org/observations/147024246) by Tommy Andriollo, CC BY 4.0
- [Chocolate-backed Kingfisher, Uganda](https://www.inaturalist.org/observations/149298976) by Tommy Andriollo, CC BY 4.0
- [Yellow-throated Tinkerbird, Uganda](https://www.inaturalist.org/observations/142733029) by Tommy Andriollo, CC BY 4.0
- [Narina Trogon, Uganda](https://www.inaturalist.org/observations/147024304) by Tommy Andriollo, CC BY 4.0
- [White-spotted Flufftail, Uganda](https://www.inaturalist.org/observations/141971270) by Tommy Andriollo, CC BY 4.0
- [Rufous Flycatcher-Thrush, Uganda](https://www.inaturalist.org/observations/142733020) by Tommy Andriollo, CC BY 4.0
- [Green Hylia, Uganda](https://www.inaturalist.org/observations/149621172) by Tommy Andriollo, CC BY 4.0
- [White-tailed Ant-Thrush, Uganda](https://www.inaturalist.org/observations/149326230) by Tommy Andriollo, CC BY 4.0
- [Olive-green Camaroptera, Uganda](https://www.inaturalist.org/observations/150319419) by Tommy Andriollo, CC BY 4.0
- [Lesser Honeyguide, Uganda](https://www.inaturalist.org/observations/149629154) by Tommy Andriollo, CC BY 4.0
- [Nahan's Partridge, Uganda](https://www.inaturalist.org/observations/142733018) by Tommy Andriollo, CC BY 4.0
- [Fire-crested Alethe, Uganda](https://www.inaturalist.org/observations/147511970) by Tommy Andriollo, CC BY 4.0
- [Red-tailed Bristlebill, Uganda](https://www.inaturalist.org/observations/142662434) by Tommy Andriollo, CC BY 4.0
- [Klaas's Cuckoo, Uganda](https://www.inaturalist.org/observations/149550349) by Tommy Andriollo, CC BY 4.0
- [Black-and-white-casqued Hornbill, Uganda](https://www.inaturalist.org/observations/248722652) by Elliot Greiner, CC BY 4.0
- [Turaco, Uganda](https://www.inaturalist.org/observations/250258908) by Elliot Greiner, CC BY 4.0
- [Tambourine Dove, Kenya](https://www.inaturalist.org/observations/135877981) by rdodhia, CC BY 4.0
- [Kakamega Forest, Kenya](https://freesound.org/people/LukeIRL/sounds/176105/) by LukeIRL, CC BY 4.0
- [Tsitsikamma cicadas, South Africa](https://freesound.org/people/arablelands87/sounds/798327/) by arablelands87, CC BY 4.0
- [Leaves rustle in the wind](https://freesound.org/people/Cinetony/sounds/575380/) by Cinetony, CC0
- [Rain on Forest Canopy](https://freesound.org/people/Arctura/sounds/34073/) by Arctura, CC BY 3.0
- [Little Dale Beck](https://freesound.org/people/thaighaudio/sounds/840078/) by thaighaudio, CC0
- [Water river stream creek close](https://freesound.org/people/kyles/sounds/637960/) by kyles, CC0
- [Underwater beneath waterfall](https://freesound.org/people/Osiruswaltz/sounds/530167/) by Osiruswaltz, CC0
- [Leaves, medium shuffle](https://freesound.org/people/LizzBitzz/sounds/766067/) by LizzBitzz, CC0
- [Foliage Rustling 001](https://freesound.org/people/duckduckpony/sounds/204030/) by duckduckpony, CC BY 4.0
- [Bush Rubbing Movement](https://freesound.org/people/EminYILDIRIM/sounds/594774/) by EminYILDIRIM, CC0
- [Scuttling in the Bushes](https://freesound.org/people/FairhavenCollection/sounds/874461/) by FairhavenCollection, CC0
- [Shaking tree branches 005](https://freesound.org/people/Simonus18/sounds/733731/) by Simonus18, CC0
- [Snap small branches and sticks](https://freesound.org/people/burbujafilms/sounds/392009/) by burbujafilms, CC0
- [Forest twig snap](https://freesound.org/people/kyles/sounds/452570/) by kyles, CC0
- [Branch break](https://freesound.org/people/kyles/sounds/452109/) by kyles, CC0
- [Dog climbing up a tree](https://freesound.org/people/qubodup/sounds/827322/) by qubodup, CC0
- [Wading in Shallow Water](https://freesound.org/people/ryansitz/sounds/342932/) by ryansitz, CC0
- [Lake swimming](https://freesound.org/people/dawidwmika/sounds/372518/) by dawidwmika, CC0
- [Jump into water](https://freesound.org/people/Nox_Sound/sounds/585744/) by Nox_Sound, CC0
- [Body steps out of the water](https://freesound.org/people/kyles/sounds/637948/) by kyles, CC0

## Interface font

[Alegreya Sans](https://github.com/google/fonts/tree/main/ofl/alegreyasans) by Juan Pablo del Peral, Huerta Tipográfica, under the SIL Open Font License. The licence is next to the font files in unreal/Content/Interface/Fonts.

## Character models and textures

The project owner confirmed public redistribution of the included character models and textures. The Poly Haven CC0 terms above apply only to the listed environment assets.
