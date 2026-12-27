[CmdletBinding()]
param(
    [ValidateSet('Editor','Review','Package','Play')]
    [string]$Action = 'Editor',
    [string]$Engine = $env:UE59_ROOT
)
$ErrorActionPreference = 'Stop'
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
    'Review' {
        & $editor $project -game -PrimalReview -unattended -nop4 -nosplash -nosound -NoLiveCoding -windowed -ResX=1152 -ResY=720 -NoVSync -NoScreenMessages '-ini:Engine:[DevOptions.Shaders]:bAllowAsynchronousShaderCompiling=False'
    }
    'Package' {
        Build-PrimalTarget Primal
        & $automation BuildCookRun "-project=$project" -noP4 -platform=Win64 -clientconfig=Development -nocompileeditor -skipbuildeditor -skipbuild -cook -map=/Game/Primal/RiverValley -stage -pak -archive "-archivedirectory=$archive" -unattended -NoDebugInfo
    }
}
if ($LASTEXITCODE -ne 0) { throw "Unreal $Action failed ($LASTEXITCODE)" }

