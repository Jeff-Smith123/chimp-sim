# One line per run: name | extra arguments | limit in seconds
param([string]$ListFile,[string]$Set,[int]$Smi=0)
. "$PSScriptRoot\common.ps1"
$eng='G:\Epic Gaming\Epic Games\Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$out="$root\build\$Set"; New-Item -ItemType Directory -Force $out | Out-Null; $n=0
foreach($line in Get-Content $ListFile){ if(-not $line.Trim()){continue}
  $name,$extra,$limit=($line -split '\|').Trim(); if(-not $limit){$limit=240}
  while($true){
    $w=Get-Date; WaitTurn; $waited=[int]((Get-Date)-$w).TotalSeconds
    if((Get-PSDrive C).Free/1GB -lt 25){ 'STOP: C: below 25 GB'; exit 2 }
    $start=Get-Date; $note=''; $again=$false
    $a="`"$root\unreal\Primal.uproject`" -game -HighForest -windowed -ResX=1920 -ResY=1080 -NoVSync -unattended -nop4 -nosplash -nosound -NoLiveCoding -NoScreenMessages -PrimalReview $extra `"-abslog=$out\$name.log`""
    $p=Start-Process $eng -ArgumentList $a -PassThru -RedirectStandardOutput "$out\$name.console"; $null=$p.Handle; $next=Get-Date
    if($Smi){ 'time,clock MHz,mem clock,temp C,power W,limit W,used MiB,total MiB,util %,throttle' | Set-Content "$out\$name.smi.csv" -Encoding ascii }
    while(-not $p.HasExited){ Start-Sleep 2
      if(GameOpen){ EndMine $p.Id; $again=$true; "$(Get-Date -f HH:mm:ss) $name stopped: the game was opened"; break }
      if((Others $p.Id | Where-Object ProcessName -match '^UnrealEditor|^UnrealBuild').Count){ $note='OVERLAP with another Unreal process' }
      if($Smi -and (Get-Date) -ge $next){ (& nvidia-smi '--query-gpu=timestamp,clocks.gr,clocks.mem,temperature.gpu,power.draw,power.limit,memory.used,memory.total,utilization.gpu,clocks_event_reasons.active' '--format=csv,noheader,nounits') | Add-Content "$out\$name.smi.csv" -Encoding ascii; $next=(Get-Date).AddSeconds($Smi) }
      if(((Get-Date)-$start).TotalSeconds -gt [int]$limit){ EndMine $p.Id; $note+=' timed out, ended mine'; break } }
    $null=$p.WaitForExit(15000)
    if(-not $again){ break } }
  $files=@(Get-ChildItem "$root\unreal\Saved\Profiling" -Recurse -File -ErrorAction SilentlyContinue | Where-Object LastWriteTime -gt $start)
  foreach($f in $files){ Copy-Item $f.FullName "$out\$name.$($f.Name -replace '^Profile.*\.csv','engine.csv')" -Force }
  $r=(Select-String "$out\$name.log" -Pattern 'PRIMAL rendering.*' | Select-Object -Last 1).Matches.Value
  "$(Get-Date -f HH:mm:ss) $name exit=$($p.ExitCode) $([int]((Get-Date)-$start).TotalSeconds)s waited=${waited}s files=$($files.Name -join ',') | $r $note"
  $n++; if($n%2 -eq 0){ Start-Sleep 60 } }
'DONE'
