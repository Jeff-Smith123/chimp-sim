# PRIMAL for Unreal Engine 5.3.2

This branch contains the last saved UE 5.3 project before the UE 5.9 migration. For a separate working copy run

    git clone --branch ue5.3 --single-branch https://github.com/Jeff-Smith123/chimp-sim.git Primal53

Keep this copy separate from [UE 5.9](https://github.com/Jeff-Smith123/chimp-sim/tree/main) to avoid upgrading the map or sharing generated files.

Chimpanzee simulator for Windows, Unreal Engine **5.3.2**. Clone the repository into a short path such as C:\Primal. The editable RiverValley level, C++ gameplay code and procedural chimp are included. The adult male, adult female, juvenile and earlier adult are included with their models and textures. No separate installation is needed. Press P, choose 1, 2 or 3, then press Enter.

See [team setup and character editing](CONTRIBUTING.md) and the [Claude handoff](CLAUDE.md) before starting a change.

## Design references

- [PRIMAL game design](docs/PRIMAL%20game%20design.md) describes the simulation and goals for the first playable version.
- [UE5 African forest agent brief](docs/UE5%20African%20forest%20agent%20brief.md) defines the visual target and review criteria for the first forest patch.

## Build and play

Install UE 5.3 and Visual Studio with Game development with C++, MSVC and the Windows SDK. Run these commands from the repository root in PowerShell. For a custom engine installation, set $env:UE53_ROOT to the folder containing Engine first.

    .\unreal\Build.ps1 Editor
    .\unreal\Primal.uproject

Press Play in the editor. Use WASD to move, mouse and wheel to orbit and zoom, Shift to sprint, Space to jump and P for controls. Edit gameplay under unreal/Source/Primal. Close the editor before rebuilding. Use the Play action for standalone play or Package for a Windows build.

## Tests

    .\unreal\Build.ps1 Review
    Select-String 'PRIMAL REVIEW failures=' unreal/Saved/Logs/Primal.log

The scripted gameplay test is in unreal/Source/Primal/PrimalReview.cpp. Check for a final failure count of zero. Screenshots go under unreal/Saved/Screenshots.

For the valley geometry and waterline tests, install Python 3 and run

    python -m pip install numpy scipy opencv-python
    python tools/valley_check.py

The test reads tests/valley unless you have generated a newer scene in unreal/Intermediate/Valley. The two binary files in godot/data are shared bake inputs. No Godot installation is needed. To regenerate the valley inputs, run tools/forest_assets.py and then tools/valley.py with Python. See [credits](CREDITS.md).

Run the character export checks and the headless three-character gameplay review from the repository root. See [known results](CONTRIBUTING.md#current-baseline-and-next-milestones) for the current failures.

    python tools/western_check.py --dir tests/characters --blink --flex
    .\unreal\Build.ps1 ReviewCharacters

## Verification

The 5.3.2 editor target compiled on Windows. The valley checks and all 23 headless gameplay checks passed with SK_Chimp. To repeat the headless run after building, set UE53_ROOT to your engine installation and run in PowerShell

    & "$env:UE53_ROOT\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" (Resolve-Path unreal/Primal.uproject).Path -game -ProceduralChimp -PrimalReview -NoCaptures -nullrhi -unattended -nop4 -nosound -NoLiveCoding
