# Timed runs of the ClaudeSpeed copy. Usage: run.ps1 -List 'a|walk0|extra args','b|...' -Set Baseline
param([string[]]$List,[string]$Set='Baseline',[switch]$Smi,[int]$Limit=240,[string]$ResX='1920',[string]$ResY='1080')
$root='C:\chimp-sim\build\ClaudeSpeed'; $eng='G:\Epic Gaming\Epic Games\Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$out="$root\build\$Set"; New-Item -ItemType Directory -Force $out | Out-Null
$pat='^(UnrealEditor|UnrealBuildTool|ShaderCompileWorker|Primal)'
function Busy { @(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -match $pat }) + @(Get-CimInstance Win32_Process -Filter "Name='dotnet.exe'" | Where-Object { $_.CommandLine -match 'UnrealBuildTool' }) }
$count=0
foreach($item in $List){
  $kind,$name,$extra=$item -split '\|',3
  $mode=@{a='-PrimalReview -RiverRun';b='-PrimalReview -LimbRoute=0 -LimbRun';c='-SkipTitle -Uncapped -csvCaptureFrames=700 -ExitAfterCsvProfiling';x=''}[$kind]
  $w=Get-Date; $clear=0
  # Two clear looks in a row, so a session between two of its own runs keeps its turn.
  while($clear -lt 2){ if((Busy).Count){$clear=0; Start-Sleep 30}else{$clear++; if($clear -lt 2){Start-Sleep 4}} }
  if((Get-PSDrive C).Free/1GB -lt 25){ 'STOP: C: below 25 GB'; exit 2 }
  $waited=[int]((Get-Date)-$w).TotalSeconds
  $prof="$root\unreal\Saved\Profiling"; $start=Get-Date
  $argl="`"$root\unreal\Primal.uproject`" -game -HighForest -windowed -ResX=$ResX -ResY=$ResY -NoVSync -unattended -nop4 -nosplash -nosound -NoLiveCoding -NoScreenMessages $mode $extra `"-abslog=$out\$name.log`""
  $pre=(& nvidia-smi '--query-gpu=temperature.gpu,clocks.gr,memory.used' '--format=csv,noheader')
  $p=Start-Process $eng -ArgumentList $argl -PassThru -WindowStyle Normal -RedirectStandardOutput "$out\$name.console"; $null=$p.Handle
  $q=$null; if($Smi){ $q=Start-Process nvidia-smi -ArgumentList '--query-gpu=timestamp,clocks.gr,clocks.mem,temperature.gpu,power.draw,power.limit,memory.used,memory.total,utilization.gpu,clocks_throttle_reasons.active --format=csv -l 1' -PassThru -WindowStyle Hidden -RedirectStandardOutput "$out\$name.smi.csv" }
  $note=''
  while(-not $p.HasExited){ Start-Sleep 2
    $o=@(Get-Process UnrealEditor*,Primal* -ErrorAction SilentlyContinue | Where-Object Id -ne $p.Id)
    if($o.Count){ $note='OVERLAP with another Unreal process'; if(($o|Sort-Object StartTime|Select-Object -First 1).StartTime -lt $p.StartTime.AddSeconds(4)){ Stop-Process -Id $p.Id -Force; $note+=' (stopped mine)'; break } }
    if(((Get-Date)-$start).TotalSeconds -gt $Limit){ Stop-Process -Id $p.Id -Force; $note+=' timed out, ended mine'; break } }
  $p.WaitForExit(15000)|Out-Null; if($q){ Stop-Process -Id $q.Id -Force -ErrorAction SilentlyContinue }
  $files=@(Get-ChildItem $prof -Recurse -File -ErrorAction SilentlyContinue | Where-Object LastWriteTime -gt $start)
  foreach($f in $files){ Move-Item $f.FullName "$out\$name$($f.Extension)" -Force }
  $r=(Select-String "$out\$name.log" -Pattern 'PRIMAL rendering.*' | Select-Object -Last 1).Matches.Value
  "$(Get-Date -f HH:mm:ss) $kind $name exit=$($p.ExitCode) $([int]((Get-Date)-$start).TotalSeconds)s waited=${waited}s before[$pre] files=$($files.Name -join ',') | $r $note"
  $count++; if($count%2 -eq 0){ Start-Sleep 60 } }
'DONE'
