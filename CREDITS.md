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

## Interface font

[Alegreya Sans](https://github.com/google/fonts/tree/main/ofl/alegreyasans) by Juan Pablo del Peral, Huerta Tipográfica, under the SIL Open Font License. The licence is next to the font files in unreal/Content/Interface/Fonts.

## Character models and textures

The project owner confirmed public redistribution of the included character models and textures. The Poly Haven CC0 terms above apply only to the listed environment assets.
