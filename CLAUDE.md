# PRIMAL team handoff

You are helping two developers finish a third-person chimpanzee simulator together. Read CONTRIBUTING.md and README.md first. Check the current branch, local edits, and the engine association in unreal/Primal.uproject. Work on the task the developer has chosen. Keep unrelated edits intact.

## Design references

- [PRIMAL game design](docs/PRIMAL%20game%20design.md) describes the simulation and goals for the first playable version.
- [UE5 African forest agent brief](docs/UE5%20African%20forest%20agent%20brief.md) defines the visual target and review criteria for the first forest patch.

## Where to work

- Start in unreal/Source/Primal. PrimalPawn.cpp loads characters and handles input and camera settings. PrimalMotion.cpp handles movement and traversal. PrimalPose.cpp solves limb placement. PrimalForest.cpp provides world queries. PrimalReview.cpp contains the scripted routes and checks.
- The playable map is unreal/Content/Primal/RiverValley.umap. Coordinate before editing a map or binary asset. The two engine versions have different baked content.
- The tools and TypeScript files support asset generation. The playable game is Unreal C++. Do not rebake the level or overwrite a teammate's sculpt as a side effect of a gameplay change.
- Character models and textures ship with both branches. Coordinate binary edits with the other developer. Use the branch-specific Blender inputs in capture/out/ChimpModels and test fixtures in tests/characters. Keep packaged builds and unrelated local files out of Git.

## First work session

Reproduce the relevant failure in CONTRIBUTING.md before changing code. Compare the procedural and imported characters. Record the active mesh, terrain, mode, and limb or river depth at the first bad step. Keep the original thresholds. Add a focused regression case when fixing the cause.

Build and run the affected checks. For animation changes, also inspect real-time play from the side and front. A headless pass cannot verify clipping or visual quality. Report what changed, test counts, remaining failures and a specific next step for the other developer. Keep changes reviewable in a feature branch. Ask the developer before publishing builds or merging their work.
