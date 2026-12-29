$root='C:\chimp-sim\build\ClaudeSpeed'
$pat='^(UnrealEditor|UnrealBuildTool|ShaderCompileWorker|Primal)'
$seen=@{}
# Every Unreal, compile or game process except mine.
function Others([int[]]$Mine=@()) {
  @(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -match $pat -and $Mine -notcontains $_.Id })
}
function Compiling { @(Get-CimInstance Win32_Process -Filter "Name='dotnet.exe'" | Where-Object { $_.CommandLine -match 'UnrealBuildTool' -and $_.CommandLine -notmatch 'ClaudeSpeed' }) }
# The game has been opened by hand. Each process is looked at once, so that polling stays cheap.
function GameOpen {
  foreach($p in Get-Process cmd,dotnet,UnrealEditor*,Primal*,powershell -ErrorAction SilentlyContinue){
    if(-not $seen.ContainsKey($p.Id)){ $c="$((Get-CimInstance Win32_Process -Filter "ProcessId=$($p.Id)").CommandLine)"
      $seen[$p.Id]=($c -match 'Play PRIMAL') -or ($c -match 'ClaudeForest' -and $p.ProcessName -match 'dotnet|Unreal') -or ($p.ProcessName -match '^Primal') }
    if($seen[$p.Id]){ return $true } }
  $false }
function WaitTurn { $clear=0; while($clear -lt 2){ if((Others).Count -or (Compiling).Count -or (GameOpen)){$clear=0; Start-Sleep 30}else{$clear++; Start-Sleep 4} } }
# Ends a process I started, together with its children.
function EndMine([int]$Id) { foreach($c in Get-CimInstance Win32_Process -Filter "ParentProcessId=$Id"){ EndMine $c.ProcessId }; Stop-Process -Id $Id -Force -ErrorAction SilentlyContinue }
