[CmdletBinding()]
param(
    [ValidateSet('Editor','Review','Import','Contacts','Surfaces','Package','Play')]
    [string]$Action = 'Editor',
    [string]$Engine = $env:UE53_ROOT
)
$ErrorActionPreference = 'Stop'
if (-not $Engine) {
    $manifest = Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'
    if (Test-Path -LiteralPath $manifest) {
        $installs = (Get-Content -Raw -LiteralPath $manifest | ConvertFrom-Json).InstallationList
        $Engine = ($installs | Where-Object AppName -eq 'UE_5.3' | Select-Object -First 1).InstallLocation
    }
}
if (-not $Engine) { throw 'Set UE53_ROOT to the UE_5.3 installation directory.' }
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
    'Review' {
        & $editor $project -game -PrimalReview -unattended -nop4 -nosplash -nosound -NoLiveCoding -windowed -ResX=1152 -ResY=720 -NoVSync -NoScreenMessages '-ini:Engine:[DevOptions.Shaders]:bAllowAsynchronousShaderCompiling=False'
    }
    'Import' {
        & python (Join-Path $PSScriptRoot '..\tools\valley.py')
        if ($LASTEXITCODE -ne 0) { throw 'Forest assembly failed' }
        & $editor $project -run=PrimalBake -nullrhi -AllowCommandletRendering -unattended -nop4 -nosplash -nosound -NoLiveCoding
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
        & $editor $project -run=PrimalBake -SurfacesOnly -nullrhi -unattended -nop4 -nosplash -nosound -NoLiveCoding
    }
    'Package' {
        Build-PrimalTarget Primal
        & $automation BuildCookRun "-project=$project" -noP4 -platform=Win64 -clientconfig=Development -nocompileeditor -skipbuildeditor -skipbuild -cook -map=/Game/Primal/RiverValley -stage -pak -archive "-archivedirectory=$archive" -unattended -NoDebugInfo
    }
}
if ($LASTEXITCODE -ne 0) { throw "Unreal $Action failed ($LASTEXITCODE)" }

