# Working on PRIMAL together

Use separate folders for the two versions. Choose the branch containing the issue you are fixing. Use main for UE 5.9 and ue5.3 for UE 5.3.2. Open pull requests against that same base. Port individual C++ fixes separately and retest them. Never resave a 5.3 map in 5.9 for use in 5.3.

## Start a change

1. Agree on a GitHub issue, who owns it, and how the other developer can verify it. List any .umap or .uasset files you need. One person edits each binary at a time.
2. From a clean checkout of the intended base, run the following commands. Substitute your own short branch name.

       git pull --ff-only
       git switch -c fix/river-exit

3. Follow README.md to build the editor. Commit source and intentional asset edits by path. Check git diff --cached --stat. Keep private files, logs and packaged builds out of Git.
4. Push your branch with git push -u origin HEAD and open a pull request. Without write access, push to your fork and open a pull request back to the matching branch. Ask your teammate to test it on their PC.

## Install characters for local development

The public checkout uses SK_Chimp. If authorized to use a private character pack, extract the matching ZIP outside your checkout. Close Unreal. With Python 3.10 or newer, point the installer at the folder containing characters.json.

    python tools/install_characters.py "C:\PrimalPacks\UE5.9"
    .\unreal\Build.ps1 Editor
    .\unreal\Build.ps1 ReviewCharacters
    Select-String 'PRIMAL character|PRIMAL FAIL|PRIMAL REVIEW failures' unreal/Saved/Logs/Primal.log

The installer checks the engine and file hashes. It refuses to replace local changes. Back up edited assets before updating. The pack contains Unreal assets, Blender inputs, source maps, an earlier FBX and the three binary test inputs. Rerun the installer after clearing Intermediate to restore test inputs. Press P, then 1, 2 or 3 and Enter to inspect the male, female and juvenile. Use -LegacyChimp for SK_Adult or -ProceduralChimp for the built-in mesh.

Check the three exported characters with python tools/western_check.py --blink --flex after installing NumPy. For a new sculpt, use Blender 5.0 and run .\unreal\Build.ps1 Western in a backed-up working copy. This regenerates character assets. The Studio action then creates Blender preview scenes under build/RiverStudy/Characters. For the earlier adult only, use Node 22.12+ and run npm ci, npm run check:hips and .\unreal\Build.ps1 Character.

## Current baseline and next milestones

The procedural gameplay review reported 22 passes and one planted contact failure. The three-character headless review reported 90 passes and three planted contact failures. Worst errors were 9.999 cm for the male, 10.769 cm for the female and 16.855 cm for the juvenile. The limit is below 6 cm. Compare the first missed hold in PrimalPose.cpp with the movement mode and body scale.

1. One developer can investigate the movement or contact failure while the other verifies the build and captures local before-and-after comparisons. Compare changes on the same engine and character.
2. Agree on the first playable goal together. Test the complete route from the riverbank through walking, sprinting, climbing, swimming, returning to land and restarting. Check controls, camera, menus and switching at each character size.
3. Before handing off a build, run the valley test in README.md, Review and ReviewCharacters when available. Read the actual failure count in the log after each run. Document the engine, mesh and steps for every remaining issue.
4. Close the editor and run .\unreal\Build.ps1 Package. Test build/Unreal/Windows/Primal.exe on the other PC with the entire Windows folder. Check startup, the route, pause and exit. Record frame rate and hardware. Use a fresh public checkout without private packs for any public build. Installing the pack includes the characters in cooked builds even if you launch with the procedural chimp.
