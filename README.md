# PRIMAL

This branch uses **Unreal Engine 5.9**. For **Unreal Engine 5.3.2**, open the [ue5.3 branch](https://github.com/Jeff-Smith123/chimp-sim/tree/ue5.3) or [download the 5.3 ZIP](https://github.com/Jeff-Smith123/chimp-sim/archive/refs/heads/ue5.3.zip). Keep each version in its own folder.

Chimpanzee simulator for Windows, Unreal Engine **5.9.0**. Clone the repository into a short path such as C:\Primal. The editable RiverValley level, C++ gameplay code and procedural chimp are included. The adult male, adult female, juvenile and earlier adult are included with their models and textures. No separate installation is needed. Use Choose your chimp on the start screen or in the pause menu.

See [team setup and character editing](CONTRIBUTING.md) and the [Claude handoff](CLAUDE.md) before starting a change.

## Design references

- [PRIMAL game design](docs/PRIMAL%20game%20design.md) describes the simulation and goals for the first playable version.
- [UE5 African forest agent brief](docs/UE5%20African%20forest%20agent%20brief.md) defines the visual target and review criteria for the first forest patch.

## Build and play

Install UE 5.9 and Visual Studio with Game development with C++, MSVC and the Windows SDK. Run these commands from the repository root in PowerShell. For a custom engine installation, set $env:UE59_ROOT to the folder containing Engine first.

    .\unreal\Build.ps1 Editor
    .\unreal\Primal.uproject

Press Play in the editor. Use WASD to move, mouse and wheel to orbit and zoom, Shift to sprint, Space to jump and Esc for the menu, which lists every control. Add -SkipTitle to start in play. Edit gameplay under unreal/Source/Primal. Close the editor before rebuilding. Use the Play action for standalone play or Package for a Windows build.

## Tests

    .\unreal\Build.ps1 Review
    Select-String 'PRIMAL REVIEW failures=' unreal/Saved/Logs/Primal.log

The scripted gameplay test is in unreal/Source/Primal/PrimalReview.cpp. Check for a final failure count of zero. Screenshots go under unreal/Saved/Screenshots.

For the valley geometry, contact, texture and waterline tests, install Python 3 and run

    python -m pip install numpy scipy opencv-python
    python tools/valley_check.py

The test reads tests/valley unless you have generated a newer scene in unreal/Intermediate/Valley. The two binary files in godot/data are shared bake inputs. No Godot installation is needed. To regenerate the valley inputs, run tools/forest_assets.py and then tools/valley.py with Python. See [credits](CREDITS.md).

Run the character export checks and the headless three-character gameplay review from the repository root. See [known results](CONTRIBUTING.md#current-baseline-and-next-milestones) for the current failures.

    python tools/western_check.py --dir tests/characters --blink --flex
    .\unreal\Build.ps1 ReviewCharacters

The menus and the display during play are in unreal/Source/Primal/PrimalMenu.cpp. Run the game with -MenuStudy to check them and save a picture of each page under unreal/Saved/Screenshots. Controller input is in PrimalInput.cpp. Run with -InputStudy to check the menus and movement with simulated key and button presses.

The sounds are in unreal/Content/Primal/Sound. To make them again, run tools/sounds.py (needs ffmpeg, numpy and scipy, and downloads the recordings listed in the credits) and then `.\unreal\Build.ps1 Sounds`. Run the game with -Hear=30 to record what is heard in 30 seconds to unreal/Saved/Heard.wav and log which sounds played.

## Known test result

On UE 5.9.0 the editor target compiled and the valley checks passed. The headless gameplay review with the included SK_Chimp recorded 22 passes and one failure. The planted contacts check measured 6.265 cm maximum error across 2,848 contacts against a limit below 6 cm. See RunChecks in unreal/Source/Primal/PrimalReview.cpp. To reproduce after building, set UE59_ROOT to your engine installation and run in PowerShell

    & "$env:UE59_ROOT\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" (Resolve-Path unreal/Primal.uproject).Path -game -ProceduralChimp -PrimalReview -NoCaptures -nullrhi -unattended -nop4 -nosound -NoLiveCoding
