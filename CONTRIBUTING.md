# Working on PRIMAL together

Use separate folders for the two versions. Choose the branch containing the issue you are fixing. Use main for UE 5.9 and ue5.3 for UE 5.3.2. Open pull requests against that same base. Port individual C++ fixes separately and retest them. Never resave a 5.3 map in 5.9 for use in 5.3.

## Start a change

1. Agree on a GitHub issue, who owns it, and how the other developer can verify it. List any .umap or .uasset files you need. One person edits each binary at a time.
2. From a clean checkout of the intended base, run the following commands. Substitute your own short branch name.

       git pull --ff-only
       git switch -c fix/river-exit

3. Follow README.md to build the editor. Commit source and intentional asset edits by path. Check git diff --cached --stat. Keep private files, logs and packaged builds out of Git.
4. Push your branch with git push -u origin HEAD and open a pull request. Without write access, push to your fork and open a pull request back to the matching branch. Ask your teammate to test it on their PC.

## Edit and test characters

Clone the matching branch into its own folder. Unreal loads the adult male by default. Open Choose your chimp in the menu to inspect the male, female and juvenile. Use -LegacyChimp for SK_Adult or -ProceduralChimp for the built-in mesh.

The Unreal assets live in unreal/Content/Primal/Character. The Blender files, rig data and source maps live in capture/out/ChimpModels. The earlier adult FBX and textures are in assets. Agree on who edits each binary before starting. Save backups outside the checkout.

    .\unreal\Build.ps1 Editor
    .\unreal\Build.ps1 ReviewCharacters
    Select-String 'PRIMAL character|PRIMAL FAIL|PRIMAL REVIEW failures' unreal/Saved/Logs/Primal.log

After installing NumPy, run python tools/western_check.py --dir tests/characters --blink --flex against the committed fixtures. For a new sculpt, use Blender 5.0 and run .\unreal\Build.ps1 Western in a backed-up working copy. This regenerates character assets. Check the new exports in unreal/Intermediate/Western and update tests/characters alongside intentional mesh changes. Then run python tools/chimp_light.py --dir tests/characters (needs meshoptimizer) and .\unreal\Build.ps1 Light, which make the lighter meshes that the other chimps wear from a few metres away. The Studio action then creates Blender preview scenes under build/RiverStudy/Characters. For the earlier adult only, use Node 22.12+ and run npm ci, npm run check:hips and .\unreal\Build.ps1 Character.

## Current baseline and next milestones

The planted hands and feet used to slip up to 17 cm, because the body outran a held limb while slowing down. StepLimb() in PrimalGround.inl now lets such a limb step early instead.

    python3 tests/motion/run.py

runs the same movement and contact checks without Unreal, on Linux, macOS or WSL with a C++20 compiler and zlib, in a few seconds. It also draws plain preview films and lists sliding or jerky limbs; see the notes at the top of the file. The Unreal ReviewCharacters run still decides, and neither shows fur clipping.

1. One developer can investigate the movement or contact failure while the other verifies the build and captures local before-and-after comparisons. Compare changes on the same engine and character.
2. Agree on the first playable goal together. Test the complete route from the riverbank through walking, sprinting, climbing, swimming, returning to land and restarting. Check controls, camera, menus and switching at each character size.
3. Before handing off a build, run the valley test in README.md, Review and ReviewCharacters. Read the actual failure count in the log after each run. Document the engine, mesh and steps for every remaining issue.
4. Close the editor and run .\unreal\Build.ps1 Package. Test build/Unreal/Windows/Primal.exe on the other PC with the entire Windows folder. Check startup, the route, pause and exit. Record frame rate and hardware.
