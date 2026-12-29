. "$PSScriptRoot\common.ps1"
$env:UE59_ROOT='G:\Epic Gaming\Epic Games\Games\UE_5.9'; $log="$root\build\compile.log"
while($true){
  WaitTurn; $s=Get-Date; $stopped=$false
  $p=Start-Process powershell -ArgumentList "-NoProfile -ExecutionPolicy Bypass -File `"$root\unreal\Build.ps1`" Editor" -PassThru -WindowStyle Hidden -RedirectStandardOutput $log -RedirectStandardError "$log.err"; $null=$p.Handle
  while(-not $p.HasExited){ Start-Sleep 2; if(GameOpen){ EndMine $p.Id; $stopped=$true; "$(Get-Date -f HH:mm:ss) the game was opened, stopped my compile"; break } }
  if(-not $stopped){ break } }
"exit $($p.ExitCode) in $([int]((Get-Date)-$s).TotalSeconds)s, Compile lines $((Select-String $log -Pattern '\] Compile').Count), other copies named $((Select-String $log -Pattern 'Claude(Canopy|Forest|Motion|Muscle)').Count)"
Get-Item "$root\unreal\Binaries\Win64\UnrealEditor-Primal.dll" | ForEach-Object { "$($_.Length) $($_.LastWriteTime)" }
foreach($o in 'ClaudeCanopy','ClaudeForest','ClaudeMotion','ClaudeMuscle'){ Get-ChildItem "C:\chimp-sim\build\$o\unreal\Binaries","C:\chimp-sim\build\$o\unreal\Intermediate\Build" -Recurse -File -ErrorAction SilentlyContinue | Where-Object LastWriteTime -gt $s | Select-Object -First 3 | ForEach-Object { "WRITTEN OUTSIDE: $($_.FullName)" } }
Select-String $log -Pattern 'error|warning C' | Select-Object -First 30 | ForEach-Object Line; Get-Content $log -Tail 4; Get-Content "$log.err" -ErrorAction SilentlyContinue | Select-Object -First 5
