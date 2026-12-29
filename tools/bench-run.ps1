# tools/bench.py's run on Windows (--ssh): one scene's run of the hooked exe in the logged-in user's session
param([string]$dir, [string]$exe, [string]$cache = "", [int]$secs = 20, [int]$loadTimeout = 120, [int]$markTimeout = 90, [string]$wpr = "", [string]$done = "bench done")
$ErrorActionPreference = "Continue"
$own = Split-Path -Parent $PSCommandPath
function Say($text) { Write-Output "bench-run: $text" }
# the run's folder must be under this script's own (bench.py's --remote): nothing else is made or cleared
if (-not $dir.StartsWith($own + "\", [StringComparison]::OrdinalIgnoreCase) -or $dir.Contains("..")) {
  Say "result refused: $dir isn't under $own"; exit 2
}
# a game already running: ours (its exe in this tool's folder, a run left behind) is stopped; anyone else's means
# someone is playing, and nothing runs
foreach ($p in Get-Process | Where-Object { $_.Name -like "gta_sa*" }) {
  $path = $p.Path
  if ($path -and $path.StartsWith($own, [StringComparison]::OrdinalIgnoreCase)) {
    Say "stopping our own game left running (pid $($p.Id), $path)"
    Stop-Process -Id $p.Id -Force
  } else {
    Say "busy: a game we didn't start is running (pid $($p.Id), $path)"
    exit 3
  }
}
# a quiet PC first (the CPU under 15% busy, up to a minute), on mains power
$idle = 100
for ($i = 0; $i -lt 30; $i++) {
  $idle = [double](Get-CimInstance Win32_PerfFormattedData_PerfOS_Processor -Filter "Name='_Total'").PercentProcessorTime
  if ($idle -lt 15) { break }
  Start-Sleep 2
}
Say ("load before {0:F0}%" -f $idle)
$battery = Get-CimInstance Win32_Battery -ErrorAction SilentlyContinue | Select-Object -First 1
if ($battery) { Say ("power {0}" -f $(if ($battery.BatteryStatus -eq 2) { "mains" } else { "battery ($($battery.EstimatedChargeRemaining)%)" })) }
if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { Say "result no exe $exe"; exit 2 }
New-Item -ItemType Directory "$dir\user" -Force | Out-Null
if ($cache -and (Test-Path $cache)) { Copy-Item "$cache\*" "$dir\user\cache" -Recurse -Force -ErrorAction SilentlyContinue }
Remove-Item "$dir\ready", "$dir\frames.txt", "$dir\log.txt" -ErrorAction SilentlyContinue
$task = "benchrun"
# the launcher: the env file's NAME=VALUE lines set, then the exe run from its own folder
$launch = Join-Path $own "launch.vbs"
@'
Set sh = CreateObject("WScript.Shell")
Set fs = CreateObject("Scripting.FileSystemObject")
Set env = sh.Environment("Process")
Set f = fs.OpenTextFile(WScript.Arguments(0), 1)
Do Until f.AtEndOfStream
  l = f.ReadLine
  p = InStr(l, "=")
  If p > 1 Then env(Left(l, p - 1)) = Mid(l, p + 1)
Loop
f.Close
sh.CurrentDirectory = fs.GetParentFolderName(WScript.Arguments(1))
sh.Run """" & WScript.Arguments(1) & """", 1, False
'@ | Set-Content $launch
schtasks /create /tn $task /tr "wscript.exe $launch $dir\env.txt $exe" /sc once /st 23:59 /it /f | Out-Null
$start = Get-Date
schtasks /run /tn $task | Out-Null
$game = $null
$state = ""
$phase = "applied"
$since = Get-Date
$gpu = @{}
$perf = @()
$result = "timeout"
while ($true) {
  Start-Sleep -Milliseconds 1000
  if (-not $game) {
    $game = Get-Process | Where-Object { $_.Path -eq $exe -and $_.StartTime -ge $start.AddSeconds(-2) } | Select-Object -First 1
    # no game 30 s after the task's start: the launcher failed (its error box is closed with it)
    if (-not $game -and ((Get-Date) - $start).TotalSeconds -gt 30) { $result = "the game didn't start"; break }
  } elseif ($game.HasExited) { $result = "the game ended"; break }
  if (Test-Path "$dir\ready") { $state = (Get-Content "$dir\ready" -ErrorAction SilentlyContinue | Select-Object -First 1) }
  if ($phase -eq "applied" -and $state -match "^applied") { $phase = "ready"; $since = Get-Date }
  if ($phase -ne "done" -and $state -match "^ready") {
    $phase = "done"; $since = Get-Date
    # -wpr: Windows' own CPU profile (sampled stacks, context switches) of the measured part, into that .etl
    if ($wpr) { wpr -cancel 2>$null | Out-Null; wpr -start CPU -filemode | Out-Null }
  }
  if ($state.StartsWith($done)) { $result = "ok"; break }  # -done: "shot done" for bench.py shots
  $limit = if ($phase -eq "applied") { $loadTimeout } elseif ($phase -eq "ready") { $markTimeout } else { $secs + $markTimeout }
  if (((Get-Date) - $since).TotalSeconds -gt $limit) { $result = "timeout waiting for $phase"; break }
  if ($phase -eq "done" -and $game) {
    # the game's 3D engines' load by adapter (its LUID), and the CPU's clock against its base (throttling)
    # (WMI's classes: the counters' own names are the system language's)
    try {
      $byLuid = @{}
      foreach ($e in Get-CimInstance Win32_PerfFormattedData_GPUPerformanceCounters_GPUEngine -Filter "Name LIKE 'pid_$($game.Id)_%engtype_3D'" -ErrorAction Stop) {
        if ($e.Name -match "luid_(0x[0-9a-fA-F]+_0x[0-9a-fA-F]+)") { $byLuid[$Matches[1]] += [double]$e.UtilizationPercentage }
      }
      foreach ($k in $byLuid.Keys) { if (-not $gpu.ContainsKey($k)) { $gpu[$k] = @() }; $gpu[$k] += $byLuid[$k] }
      $perf += [double](Get-CimInstance Win32_PerfFormattedData_Counters_ProcessorInformation -Filter "Name='_Total'" -ErrorAction Stop).PercentProcessorPerformance
    } catch {}
  }
}
if ($wpr -and $phase -eq "done") { wpr -stop $wpr | Out-Null; Say "wpr $wpr" }
if ($game -and -not $game.HasExited) { Stop-Process -Id $game.Id -Force -ErrorAction SilentlyContinue }
schtasks /delete /tn $task /f | Out-Null
Get-CimInstance Win32_Process -Filter "Name='wscript.exe'" | Where-Object { $_.CommandLine -like "*$launch*" } |
  ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
if ($cache -and (Test-Path "$dir\user\cache")) {
  New-Item -ItemType Directory $cache -Force | Out-Null
  Copy-Item "$dir\user\cache\*" $cache -Recurse -Force -ErrorAction SilentlyContinue
}
Say "result $result"
Say "state $state"
foreach ($k in $gpu.Keys) { Say ("gpu {0} {1}" -f $k, (($gpu[$k] | ForEach-Object { "{0:F1}" -f $_ }) -join ",")) }
Say ("cpuperf " + (($perf | ForEach-Object { "{0:F0}" -f $_ }) -join ","))
Select-String -Path "$dir\log.txt" -Pattern "scene: (D3D9 adapter|renderer)|renderer: (OpenGL|[0-9])|^renderer: .*GL" -ErrorAction SilentlyContinue | ForEach-Object { Say ("gpuname " + $_.Line) }
