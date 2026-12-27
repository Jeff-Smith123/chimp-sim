# UE5 African forest: agent brief

## Goal and success test

You are helping me build a forest game in Unreal Engine 5. The target: a still screenshot reads as a nature documentary frame at first glance. The setting is an African forest inspired by Ngogo (Kibale National Park, Uganda) and the Congo Basin.

**First milestone:** one 20 × 20 m patch seen from one camera angle. It holds a fig’s buttress roots, leaf litter, a few saplings and one shaft of light. Do not build a large world until this patch passes.

**Pass test:** place the render beside a real reference photo. A first-time viewer should not spot it as a game straight away.

## Art direction: two biomes

Build these as related but visibly different places. Start with the Ngogo-inspired one.

| Feature | Ngogo-inspired | Congo-inspired |
| --- | --- | --- |
| Terrain | Rolling hills, swampy valley bottoms | Flatter, slow rivers and swamps |
| Light | Broken canopy, patches of sun | Deep shade, humid haze |
| Understory | Shrubs, saplings, tangles in gaps | Marantaceae thickets or open floor |
| Hero plants | Large figs, *Uvariopsis* groves | *Gilbertiodendron* stands, giant buttressed trees |

Kibale is a [medium-altitude moist forest](https://ojs.test.flvc.org/selbyana/article/download/121203/119956/181753) at 1110–1590 m. [*Gilbertiodendron* stands](https://plecevo.eu/article_preview.php?id=111539) differ in structure and species from mixed Congo forest.

**Detail that must be present:** buttress roots, lianas, strangler figs, epiphytes, moss, deadwood, large fallen leaves, fruit under figs, termite activity, animal trails, elephant paths (mainly Congo), mud and wet leaves. Show very little sky.

**Reference:** use real photos and footage, such as Netflix’s *Chimp Empire* for Ngogo at chimp height. Observe only; never extract textures from it.

## Technical setup and assets

- **Engine:** UE 5.8, Nanite, Lumen with hardware ray tracing, Virtual Shadow Maps, PCG for scattering.
- **Vegetation:** Procedural Vegetation Editor for custom plants. Nanite Foliage has been [experimental since 5.7](https://colonized.work/blog/nanite-lumen-unreal-engine-5-explained/), so check its current status and test performance early.
- **Assets:** Quixel Megascans and Megaplants (free on Fab as of December 2026) for litter, soil, deadwood and filler. Expect to make the fig, buttressed trunks, Marantaceae leaves and lianas. Check each asset’s licence.
- **Light:** physical sun and sky, manual exposure, subtle volumetric fog, soft or low-angle light.
- **Materials:** leaf translucency for backlight, realistic (fairly dark, muted) greens, wet surfaces.
- **Camera:** for stills and photo mode, 85–200 mm or macro with real depth of field. The third-person gameplay camera needs its own wider setup, judged in screenshots too, restrained grade, little bloom, vignette, aberration or sharpening.

**Third person:** the character must sit convincingly in the scene, with grounded feet, matching light and plants that react on contact. Profile with the gameplay camera and character from the first patch.

## Tasks, deliverables and rules

**Project facts:**

- Third person (current choice).
- Unreal Engine 5.8. You have complete access to the project.
- Performance: 30 fps first (33.3 ms per frame), then optimise towards 60 fps (16.7 ms).
- Assets: free first. Suggest a cheap paid one only if it is substantially better for the project. Show the free option beside it, with price and reason.

**Ask me first:** target platform and PC specs.

**Then, in order:**

1. Collect reference for the test patch and list what each photo shows.
2. List assets: what to download, what to build, and cost.
3. Set up the project and block out the patch.
4. Add lighting, materials and camera.
5. Compare with reference, fix the biggest difference, and repeat.
6. Check motion: wind, leaf shimmer and pop-in.

**Deliver:** reference list, asset list, side-by-side screenshots at each pass, a short video, and performance figures.

**Rules:**

- Say what you could not do or verify. Do not claim a result you have not rendered.
- Ask before spending money or deleting project files.
- Scale up with PCG only after I approve the test patch.
