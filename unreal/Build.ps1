[CmdletBinding()]
param(
    [ValidateSet('Editor','Review','ReviewCharacters','Import','Character','Western','Light','Strands','Studio','Portrait','Camera','Contacts','Surfaces','Sounds','Package','Play')]
    [string]$Action = 'Editor',
    [string]$Engine = $env:UE59_ROOT,
    # For Strands only. See COATS in tools/chimp_strands.py.
    [string]$Coat = 'shaggy'
)
$ErrorActionPreference = 'Stop'
$blender = Join-Path $env:ProgramFiles 'Blender Foundation\Blender 5.0\blender.exe'
if ($Action -eq 'Studio') {
    & $blender -b -t 6 --factory-startup --python-exit-code 1 -P (Join-Path $PSScriptRoot '..\tools\western_scene.py')
    if ($LASTEXITCODE -ne 0) { throw 'Blender preview export failed' }
    return
}
if (-not $Engine) {
    $manifest = Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'
    if (Test-Path -LiteralPath $manifest) {
        $installs = (Get-Content -Raw -LiteralPath $manifest | ConvertFrom-Json).InstallationList
        $Engine = ($installs | Where-Object AppName -eq 'UE_5.9' | Select-Object -First 1).InstallLocation
    }
}
if (-not $Engine) {
    $installed = Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\EpicGames\Unreal Engine\5.9' -ErrorAction SilentlyContinue
    $roots = @($installed.InstalledDirectory, (Join-Path $env:ProgramFiles 'Epic Games\UE_5.9'))
    $Engine = $roots | Where-Object { $_ -and (Test-Path -LiteralPath (Join-Path $_ 'Engine\Build\Build.version')) } | Select-Object -First 1
}
if (-not $Engine) {
    # An engine that was moved or added by hand is only listed for the user.
    $builds = Get-Item -LiteralPath 'HKCU:\Software\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue
    foreach ($name in @($builds.Property)) {
        if (-not $name) { continue }
        $root = $builds.GetValue($name)
        $file = Join-Path $root 'Engine\Build\Build.version'
        if (-not (Test-Path -LiteralPath $file)) { continue }
        $found = Get-Content -Raw -LiteralPath $file | ConvertFrom-Json
        if ($found.MajorVersion -eq 5 -and $found.MinorVersion -eq 9) { $Engine = $root; break }
    }
}
if (-not $Engine) { throw 'Set UE59_ROOT to the UE_5.9 installation directory.' }
$version = Get-Content -Raw -LiteralPath (Join-Path $Engine 'Engine\Build\Build.version') | ConvertFrom-Json
if ($version.MajorVersion -ne 5 -or $version.MinorVersion -ne 9) { throw 'This project targets Unreal Engine 5.9.' }
$project = Join-Path $PSScriptRoot 'Primal.uproject'
$tool = Join-Path $Engine 'Engine\Build\BatchFiles\Build.bat'
$automation = Join-Path $Engine 'Engine\Build\BatchFiles\RunUAT.bat'
$editor = Join-Path $Engine 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$archive = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\build\Unreal'))

function Build-PrimalTarget([string]$Target) {
    & $tool $Target Win64 Development "-Project=$project" -WaitMutex -MaxParallelActions=4 -NoHotReloadFromIDE
    if ($LASTEXITCODE -ne 0) { throw "Failed to build $Target" }
}
Build-PrimalTarget PrimalEditor
switch ($Action) {
    'Editor' { return }
    'Play' { & $editor $project -game -nosplash }
    'ReviewCharacters' {
        & $editor $project -game -PrimalReview -WesternReview -NoCaptures -nullrhi -unattended -nop4 -nosplash -nosound -NoLiveCoding
        $log = Join-Path $PSScriptRoot 'Saved/Logs/Primal.log'
        if ($LASTEXITCODE -ne 0 -or !(Select-String -LiteralPath $log -Pattern 'PRIMAL REVIEW failures=0$' -Quiet)) {
            throw 'Character review failed. Check unreal/Saved/Logs/Primal.log for PRIMAL FAIL.'
        }
    }
    'Review' {
        & $editor $project -game -PrimalReview -unattended -nop4 -nosplash -nosound -NoLiveCoding -windowed -ResX=1152 -ResY=720 -NoVSync -NoScreenMessages '-ini:Engine:[DevOptions.Shaders]:bAllowAsynchronousShaderCompiling=False'
    }
    'Import' {
        & python (Join-Path $PSScriptRoot '..\tools\valley.py')
        if ($LASTEXITCODE -ne 0) { throw 'Forest assembly failed' }
        # The landscape is put together on the graphics card, so no -nullrhi here.
        & $editor $project -run=PrimalBake -AllowCommandletRendering -unattended -nop4 -nosplash -nosound -NoLiveCoding
    }
    'Contacts' {
        if (-not (Test-Path -LiteralPath (Join-Path $PSScriptRoot 'Intermediate\Valley\Contacts.png'))) {
            & python (Join-Path $PSScriptRoot '..\tools\valley.py')
            if ($LASTEXITCODE -ne 0) { throw 'Forest contact map generation failed' }
        }
        & $editor $project -run=PrimalBake -ContactOnly -nullrhi -unattended -nop4 -nosplash -nosound -NoLiveCoding
    }
    'Surfaces' {
        if (-not (Test-Path -LiteralPath (Join-Path $PSScriptRoot 'Intermediate\Valley\Waterline.png'))) {
            & python (Join-Path $PSScriptRoot '..\tools\valley.py')
            if ($LASTEXITCODE -ne 0) { throw 'Forest texture generation failed' }
        }
        if (-not (Test-Path -LiteralPath (Join-Path $PSScriptRoot 'Intermediate\Valley\Herbs.png'))) {
            & python (Join-Path $PSScriptRoot '..\tools\floor_plants.py')
            if ($LASTEXITCODE -ne 0) { throw 'Floor plant pictures failed' }
        }
        & $editor $project -run=PrimalBake -SurfacesOnly -nullrhi -unattended -nop4 -nosplash -nosound -NoLiveCoding
    }
    'Western' {
        & python (Join-Path $PSScriptRoot '..\tools\chimp_skin.py')
        if ($LASTEXITCODE -ne 0) { throw 'Chimp surface generation failed' }
        & $blender -b -t 6 --factory-startup --python-exit-code 1 -P (Join-Path $PSScriptRoot '..\tools\western.py')
        if ($LASTEXITCODE -ne 0) { throw 'Western chimp export failed' }
        & python (Join-Path $PSScriptRoot '..\tools\western_check.py') --dir (Join-Path $PSScriptRoot 'Intermediate\Western') --blink --flex
        if ($LASTEXITCODE -ne 0) { throw 'Western mesh validation failed' }
        & $editor $project -run=PrimalBake -WesternOnly -nullrhi -unattended -nop4 -nosplash -nosound -NoLiveCoding
    }
    'Light' {
        # The chimps for a few metres away. After a new sculpt, make them again
        # with tools\chimp_light.py --dir tests\characters.
        $western = Join-Path $PSScriptRoot 'Intermediate\Western'
        New-Item -ItemType Directory -Force -Path $western | Out-Null
        Copy-Item -Path (Join-Path $PSScriptRoot '..\tests\characters\*_light.bin') -Destination $western -Force
        & $editor $project -run=PrimalBake -LightOnly -nullrhi -unattended -nop4 -nosplash -nosound -NoLiveCoding
    }
    'Strands' {
        # The coat of the player's chimp as single hairs.
        # Needs the full and the lighter chimps from Western and Light.
        $characters = Join-Path $PSScriptRoot '..\tests\characters'
        $western = Join-Path $PSScriptRoot 'Intermediate\Western'
        New-Item -ItemType Directory -Force -Path $western | Out-Null
        Copy-Item -Path (Join-Path $characters '*_light.bin') -Destination $western -Force
        & python (Join-Path $PSScriptRoot '..\tools\chimp_strands.py') --dir $characters --out $western --coat $Coat
        if ($LASTEXITCODE -ne 0) { throw 'Hair strand generation failed' }
        & $editor $project -run=PrimalBake -StrandsOnly -nullrhi -unattended -nop4 -nosplash -nosound -NoLiveCoding
    }
    'Sounds' {
        # The recordings. tools\sounds.py also needs ffmpeg and scipy, so cuts that
        # were made elsewhere can be put in Intermediate\Sounds by hand.
        if (-not (Test-Path -Path (Join-Path $PSScriptRoot 'Intermediate\Sounds\*.wav'))) {
            & python (Join-Path $PSScriptRoot '..\tools\sounds.py')
            if ($LASTEXITCODE -ne 0) { throw 'Cutting the sounds failed' }
        }
        & $editor $project -run=PrimalBake -SoundsOnly -nullrhi -unattended -nop4 -nosplash -nosound -NoLiveCoding
    }
    'Portrait' {
        & $editor $project -run=PrimalBake -PortraitOnly -nullrhi -unattended -nop4 -nosplash -nosound -NoLiveCoding
    }
    'Camera' {
        & $editor $project -run=PrimalBake -CameraOnly -nullrhi -unattended -nop4 -nosplash -nosound -NoLiveCoding
    }
    'Character' {
        Push-Location (Join-Path $PSScriptRoot '..')
        try {
            node tools/character.mjs
            if ($LASTEXITCODE -ne 0) { throw 'Character retarget failed' }
        } finally { Pop-Location }
        & $editor $project -run=PrimalBake -CharacterOnly -nullrhi -unattended -nop4 -nosplash -nosound -NoLiveCoding
    }
    'Package' {
        Build-PrimalTarget Primal
        & $automation BuildCookRun "-project=$project" -noP4 -platform=Win64 -clientconfig=Development -nocompileeditor -skipbuildeditor -skipbuild -cook -map=/Game/Primal/RiverValley -stage -pak -archive "-archivedirectory=$archive" -unattended -NoDebugInfo
    }
}
if ($LASTEXITCODE -ne 0) { throw "Unreal $Action failed ($LASTEXITCODE)" }
