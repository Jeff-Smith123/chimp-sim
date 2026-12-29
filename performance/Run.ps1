[CmdletBinding()]
param(
    [ValidateSet('Editor','Review','Characters','Bench','Pictures','Package','Audit','Bake','Inspect','Ground','Virtual','Nests','Light','Pool','Play')]
    [string]$Action='Editor',
    [ValidatePattern('^[a-zA-Z0-9_-]+$')][string]$Label=$Action,
    [ValidatePattern('^[a-zA-Z0-9_-]+$')][string]$Study='route',
    [string]$Engine=$env:UE59_ROOT,
    [switch]$NoBuild, [switch]$Packaged, [switch]$Baked,
    [ValidateRange(-1,1)][double]$Gain=-1
)
$ErrorActionPreference='Stop'
$root=[System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\build\Perf59'))
$project=Join-Path $root 'unreal\Primal.uproject'
if (!(Test-Path (Join-Path $root 'snapshot.json'))) {throw 'Run workspace.py snapshot first.'}
if (!$Engine) { $Engine='G:\Epic Gaming\Epic Games\Games\UE_5.9' }
if (!$NoBuild -and !$Packaged) {
    & python (Join-Path $PSScriptRoot 'workspace.py') sync
    if ($LASTEXITCODE) {throw 'Could not sync the performance module.'}
    $build=if ($Action -eq 'Package') {'Package'} else {'Editor'}
    & (Join-Path $root 'unreal\Build.ps1') $build -Engine $Engine
    if ($LASTEXITCODE) {throw "Build failed ($LASTEXITCODE)"}
}
if ($Action -in 'Editor','Package') {return}
$exe=Join-Path $Engine 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$saved=Join-Path $root 'unreal\Saved'
$options=@(('"{0}"' -f $project),'-game')
if ($Packaged) {
    $exe=Join-Path $root 'build\Unreal\Windows\Primal.exe'
    $saved=Join-Path $root 'build\Unreal\Windows\Primal\Saved'
    $options=@()
}
if ($Baked) {$options+='-BakedForest'}
if ($Gain -ge 0) {$options+='-CanopyGain='+$Gain.ToString([cultureinfo]::InvariantCulture)}
if ($Action -eq 'Play') {
    Start-Process -FilePath $exe -ArgumentList ($options+@('-NoLiveCoding','-NoSplash','-HighForest','-windowed','-ResX=1920','-ResY=1080','-NoScreenMessages'))
    return
}
$log=Join-Path $root "$Label.log"
$options+=@('-unattended','-nop4','-nosplash','-nosound','-NoLiveCoding','-NoScreenMessages','-NoTroopSave','-Uncapped','-NoVSync','-RenderOffscreen','-windowed','-ResX=1920','-ResY=1080','-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False',('-abslog="{0}"' -f $log))
$expected='PRIMAL REVIEW failures=0'
switch ($Action) {
    'Characters' {$options+=@('-PrimalReview','-WesternReview','-NoCaptures','-nullrhi')}
    'Review' {$options+=@('-PrimalReview','-NoCaptures','-nullrhi')}
    {$_ -in 'Bench','Pictures'} {
        $studyFile=Join-Path $PSScriptRoot "$Study.txt"
        if (!(Test-Path -LiteralPath $studyFile)) {throw 'Missing benchmark file.'}
        $options+=@('-PrimalReview','-HighForest','-Look=1',('-SpeedStudy="{0}"' -f $studyFile))
        if ($Action -eq 'Pictures') {$options+=@('-SpeedPictures','-FrameSequence')}
    }
    'Audit' {$options+=@('-PrimalReview','-ForestAudit','-HighForest','-Look=1'); $expected='FOREST audit complete'}
    'Pool' {$options+=@('-PrimalReview','-ForestPoolTest','-nullrhi'); $expected='FOREST pool failures=0'}
    {$_ -in 'Bake','Inspect','Ground','Virtual','Nests','Light'} {
        if ($Packaged) {throw 'Requires an editor.'}
        $options=@($options | Where-Object {$_ -ne '-game'})+@('-run=ForestBake','-nullrhi')
        if ($Action -ne 'Inspect') { $options+=@('-WriteForestAssets',"-Pass=$Action") }
        $expected='FOREST bake complete'
    }
}
$started=Get-Date
$result=Start-Process -FilePath $exe -ArgumentList $options -WindowStyle Hidden -Wait -PassThru
if ($result.ExitCode -ne 0 -or !(Select-String -LiteralPath $log -Pattern $expected -Quiet)) {
    throw "$Label failed (exit $($result.ExitCode)). Check $log for $expected."
}
if ($Baked -and !(Select-String -LiteralPath $log -Pattern 'FOREST baked lighting materials=[1-9]' -Quiet)) {
    throw "Baked lighting did not activate. See $log"
}
if ($Action -eq 'Bench') {
    $csv=Get-Item (Join-Path $saved 'Profiling\Primal\Speed.csv')
    if ($csv.LastWriteTime -lt $started) {throw 'Stale benchmark.'}
    Copy-Item -LiteralPath $csv.FullName -Destination (Join-Path $root "$Label.csv")
}
if ($Action -eq 'Audit') {
    Copy-Item -LiteralPath (Join-Path $saved 'ForestMeshes.csv') -Destination (Join-Path $root "$Label.csv")
}
if ($Action -eq 'Pictures') {
    $dest=New-Item -ItemType Directory -Force -Path (Join-Path $root $Label)
    $shots=Get-ChildItem (Join-Path $saved 'Screenshots') -Recurse -File -Filter 'Speed*.png' | Where-Object {$_.LastWriteTime -ge $started}
    if (!$shots) {throw 'No new captures.'}
    $shots | Copy-Item -Destination $dest.FullName
}
Select-String -LiteralPath $log -Pattern 'Display: FOREST |PRIMAL (FAIL|READY|REVIEW failures=)' | ForEach-Object {$_.Line -replace '^.*Display: ',''}

