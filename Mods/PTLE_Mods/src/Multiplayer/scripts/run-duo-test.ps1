# Two-player (or more) test : runs copies of the game in autotest mode, in the
# background, joined to the same room of a relay server. Each one shows every other
# player as an Evil Harry. Uses the Multiplayer build already in the game folder
# (install a Debug build first : the autotests are Debug only).
#
#   powershell -ExecutionPolicy Bypass -File run-duo-test.ps1 [-Server 127.0.0.1:27777] [-Players 2] [-TimeoutSec 480]
#       [-PlayerEnv 'PTLE_MP_PITTEST=4|PTLE_MP_PITTEST=5']   (more settings for each game, in order, between | : NAME=value;NAME=value)
#       [-Prefix hs67-]   (instances hs67-a, hs67-b... instead of a, b... With a prefix, other
#                          games may be running : several duos at once, each in its own room.)
#
# Results : %LOCALAPPDATA%\PTLE Multiplayer\logs\a\, logs\b\... (log + screenshots), or
# logs\<prefix>a\...

param(
	[string] $Server = '127.0.0.1:27777',
	[ValidateRange(2, 8)] [int] $Players = 2,
	[int] $TimeoutSec = 480,
	[string] $PlayerEnv = '',
	[string] $Prefix = ''
)

$ErrorActionPreference = 'Stop'

$gameDir = 'C:\Program Files (x86)\Aspyr\PITFALL The Lost Expedition\Game'
$gameExe = Join-Path $gameDir 'PITFALL The Lost Expedition.exe'
$logDir  = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'PTLE Multiplayer\logs'

if (-not $Prefix -and (Get-Process -Name 'PITFALL The Lost Expedition' -ErrorAction SilentlyContinue)) {
	throw 'The game is already running. Close it first.'
}

$names = @('a', 'b', 'c', 'd', 'e', 'f', 'g', 'h')[0..($Players - 1)]
$room = "duo-$PID"
$procs = @{}
foreach ($name in $names) {
	$dir = Join-Path $logDir "$Prefix$name"
	if (Test-Path (Join-Path $dir 'shots')) { Remove-Item (Join-Path $dir 'shots\*') -Force }
	$vars = @{
		PTLE_MP_AUTOTEST = '1'; PTLE_MP_INSTANCE = "$Prefix$name"; GIZMOD_NO_CONSOLE = '1'; GIZMOD_BACKGROUND = '1'
		PTLE_MP_SERVER = $Server; PTLE_MP_ROOM = $room; PTLE_MP_NAME = "player-$name"; PTLE_MP_ECHO = '0'
		# The first two as Retro Harry, each in their own colours (hair, skin, shirt, trousers); the others in another outfit each.
		PTLE_MP_OUTFIT = "$(@(3, 3, 1, 2, 0, 1, 2, 0)[[array]::IndexOf($names, $name)])"
		PTLE_MP_COLORS = "$(@('F5F5F5,FFA17B,DC3228,3264DC', '1E1E1E,FFA17B,F0D73C,9650C8', '', '', '', '', '', '')[[array]::IndexOf($names, $name)])"
	}
	$i = [array]::IndexOf($names, $name)
	$perGame = @($PlayerEnv -split '\|')
	if ($PlayerEnv -and $i -lt $perGame.Count) {
		foreach ($pair in ($perGame[$i] -split ';')) { if ($pair -match '^([^=]+)=(.*)$') { $vars[$Matches[1]] = $Matches[2]; Write-Host "== Game $name : $($Matches[1])=$($Matches[2])" } }
	}
	foreach ($k in $vars.Keys) { Set-Item "Env:$k" $vars[$k] }
	try {
		$procs[$name] = Start-Process -FilePath $gameExe -WorkingDirectory $gameDir -PassThru
	} finally {
		foreach ($k in $vars.Keys) { Remove-Item "Env:$k" -ErrorAction SilentlyContinue }   # (An empty one was never set.)
	}
	# A test suite stopping early stops these. (Other runners may be writing it at the same moment : a few tries.)
	if ($env:PTLE_MP_PIDFILE) { for ($i = 0; $i -lt 10; $i++) { try { Add-Content -Path $env:PTLE_MP_PIDFILE -Value $procs[$name].Id; break } catch { Start-Sleep -Milliseconds 100 } } }
	Write-Host "== Started game $name (pid $($procs[$name].Id)) in room $room on $Server"
	Start-Sleep -Seconds 3   # Not all loading at the very same moment.
}

foreach ($name in $names) {
	$p = $procs[$name]
	if (-not $p.WaitForExit($TimeoutSec * 1000)) {
		Write-Host "== Game $name timed out, killing it"
		$p.Kill(); $p.WaitForExit()
	}
	Write-Host "== Game $name exited with code $($p.ExitCode)"
}

Add-Type -AssemblyName System.Drawing
foreach ($name in $names) {
	$shots = Join-Path $logDir "$Prefix$name\shots"
	if (Test-Path $shots) {
		Get-ChildItem $shots -Filter *.bmp | ForEach-Object {
			$img = [System.Drawing.Image]::FromFile($_.FullName)
			try { $img.Save([IO.Path]::ChangeExtension($_.FullName, '.png'), [System.Drawing.Imaging.ImageFormat]::Png) }
			finally { $img.Dispose() }
			Remove-Item $_.FullName
		}
	}
	Write-Host "== Game $name"
	Get-Content (Join-Path $logDir "$Prefix$name\multiplayer.log") | Select-String 'Joined|Showing|left|forgetting|spawned \(|Sent [0-9]+ snapshots|  Player \d+ :' | Select-Object -Last (4 + 2 * $Players)
}

# Each game must have heard every other player, kept receiving from them and spawned
# a puppet for each. (The autotest's own item checks fail here : they expect Evil
# Harry to replay the local player, and the other games run a few seconds apart.)
$ok = $true
# Kept receiving : snapshots come about 26 a second. Measured between the stats lines (every
# 10 s), so it doesn't depend on how long the test runs; the counts start again when the
# game loads a level (a death too), so each fall in the count starts a new stretch.
$minRate     = 15     # Snapshots a second, at least.
$minReceived = 200    # In all the stretches together : a few stats lines' worth.
foreach ($name in $names) {
	$log = @(Get-Content (Join-Path $logDir "$Prefix$name\multiplayer.log"))
	$me = ($log | Select-String 'Joined room .* as player (\d+)' | Select-Object -Last 1).Matches.Groups[1].Value
	# The stats lines (one per player heard) : for each other player, how many came between
	# lines and over how long, the most lost in a stretch, and whether their puppet was ever
	# shown. (The games finish at different times : the last lines may have forgotten the
	# ones that quit.)
	$byPlayer = @{}
	foreach ($l in @($log | Select-String '^(\d\d):(\d\d):(\d\d)\.(\d\d\d) \[NET\]   Player (\d+) : received (\d+), lost (\d+).*Puppet (.*)\.$')) {
		$g = $l.Matches.Groups
		if ($g[5].Value -eq $me) { continue }
		$id = $g[5].Value
		$sec = [int] $g[1].Value * 3600 + [int] $g[2].Value * 60 + [int] $g[3].Value + [int] $g[4].Value / 1000.0
		$received = [int] $g[6].Value
		if (-not $byPlayer.ContainsKey($id)) { $byPlayer[$id] = @{ received = 0; seconds = 0.0; lost = 0; seen = 0; shown = $false; lastSec = $null; lastReceived = 0 } }
		$e = $byPlayer[$id]
		if ($e.lastSec -ne $null -and $received -ge $e.lastReceived -and $sec -gt $e.lastSec) {
			$e.received += $received - $e.lastReceived
			$e.seconds  += $sec - $e.lastSec
		}
		$e.lastSec = $sec; $e.lastReceived = $received
		if ($received -ge $e.seen) { $e.seen = $received; $e.lost = [int] $g[7].Value }   # The longest stretch's losses.
		if ($g[8].Value -eq 'shown') { $e.shown = $true }
	}
	$others = @($byPlayer.Keys | Sort-Object)
	$good = $me -ne $null -and $others.Count -eq ($Players - 1)
	# Their names (PACKET_INFO) : every other game's "player-x".
	$named = @($log | Select-String 'Player (\d+) is "(player-[a-h])"' | ForEach-Object { $_.Matches.Groups[2].Value } | Sort-Object -Unique)
	$expected = @($names | Where-Object { $_ -ne $name } | ForEach-Object { "player-$_" })
	$missing = @($expected | Where-Object { $named -notcontains $_ })
	Write-Host ("== Game {0} : knows the names {1} : {2}" -f $name, ($named -join ', '), $(if ($missing.Count -eq 0) { 'ok' } else { 'WRONG' }))
	if ($missing.Count -ne 0) { $good = $false }
	foreach ($id in $others) {
		$e = $byPlayer[$id]
		$rate = $(if ($e.seconds -gt 0) { $e.received / $e.seconds } else { 0 })
		$fine = $e.received -ge $minReceived -and $rate -ge $minRate -and $e.lost -lt $e.seen / 20 -and $e.shown
		Write-Host ("== Game {0} (player {1}) : player {2} received {3} in {4:0} s ({5:0.0} a second), lost {6} of {7}, puppet shown {8} : {9}" -f $name, $me, $id, $e.received, $e.seconds, $rate, $e.lost, $e.seen, $e.shown, $(if ($fine) { 'ok' } else { 'WRONG' }))
		if (-not $fine) { $good = $false }
	}
	Write-Host ("== Game {0} : heard {1} of {2} other players : {3}" -f $name, $others.Count, ($Players - 1), $(if ($good) { 'ok' } else { 'WRONG' }))
	# Its own test's result (the autotest's last RESULT line) : a failed check fails the pair too.
	$result = ($log | Select-String '\[AT\] RESULT : (PASS|FAIL)' | Select-Object -Last 1)
	$passed = $result -ne $null -and $result.Matches.Groups[1].Value -eq 'PASS'
	Write-Host ("== Game {0} : its test : {1}" -f $name, $(if ($passed) { 'ok' } else { 'WRONG' }))
	if (-not $passed) { $good = $false }
	if (-not $good) { $ok = $false }
}
Write-Host $(if ($ok) { '== RESULT : PASS' } else { '== RESULT : FAIL' })
if (-not $ok) { exit 1 }
