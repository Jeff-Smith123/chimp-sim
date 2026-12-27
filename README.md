# PRIMAL

Chimpanzee simulator for Windows, Unreal Engine **5.9.0**. Clone the repository into a short path such as C:\Primal. The editable RiverValley level, C++ gameplay code and procedural chimp are included. Private imported characters and their texture sources are omitted.

## Build and play

Install UE 5.9 and Visual Studio with Game development with C++, MSVC and the Windows SDK. Run these commands from the repository root in PowerShell. For a custom engine installation, set $env:UE59_ROOT to the folder containing Engine first.

    .\unreal\Build.ps1 Editor
    .\unreal\Primal.uproject

Press Play in the editor. Use WASD to move, mouse and wheel to orbit and zoom, Shift to sprint, Space to jump and P for controls. Edit gameplay under unreal/Source/Primal. Close the editor before rebuilding. Use the Play action for standalone play or Package for a Windows build.

## Tests

    .\unreal\Build.ps1 Review
    Select-String 'PRIMAL REVIEW failures=' unreal/Saved/Logs/Primal.log

The scripted gameplay test is in unreal/Source/Primal/PrimalReview.cpp. Check for a final failure count of zero. Screenshots go under unreal/Saved/Screenshots.

For the valley geometry, contact, texture and waterline tests, install Python 3 and run

    python -m pip install numpy scipy opencv-python
    python tools/valley_check.py

The test reads tests/valley unless you have generated a newer scene in unreal/Intermediate/Valley. The two binary files in godot/data are shared bake inputs. No Godot installation is needed. To regenerate the valley inputs, run tools/forest_assets.py and then tools/valley.py with Python. See [credits](CREDITS.md).

The optional western_check.py test needs separately supplied private character exports (male.bin, female.bin and juvenile.bin). Run python tools/western_check.py --dir PATH --blink --flex with those files. The standard gameplay and valley tests use the included data.
