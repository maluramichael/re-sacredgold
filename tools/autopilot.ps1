# Autopilot kopflos: spielt den Slice vom Programmstart an in einem Lauf (docs/durchspielen.md). Kein Fenster im
# Vordergrund, kein Ton, mit äußerer Zeitgrenze. Bericht, Log und Bilder unter -Out (Vorgabe .local/autopilot).
#   pwsh -File tools/autopilot.ps1                       Lauf mit dem gebauten .local/bin/sacred.exe
#   pwsh -File tools/autopilot.ps1 -Build                vorher bauen (so ruft ihn der Pre-Push)
#   pwsh -File tools/autopilot.ps1 -To 02_kapelle        nach diesem Abschnitt aufhören
#   pwsh -File tools/autopilot.ps1 -Seed 2               anderer Startwert des Zufalls (die Routen sind für 1 geschrieben)
#   pwsh -File tools/autopilot.ps1 -Class 2              andere Heldenklasse (Nummern wie -class, Routen aus tests/playthrough/klasse2)
#   pwsh -File tools/autopilot.ps1 -Png <ordner>         Bilder der Wegmarken zusätzlich als PNG dorthin
#   pwsh -File tools/autopilot.ps1 -Record <ordner>      Video des Laufs mit Ton (1920x1080, ffmpeg im PATH) und .txt dazu
#   pwsh -File tools/autopilot.ps1 -Explore              Erkundungslauf mit Cheats (töten, Tempo 3x), kein Beweis;
#                                                        fährt auch tests/playthrough/erkundung (mit -Class n: erkundung/klasse<n>)
#   -IfData: ohne Spieldaten still überspringen (Exitcode 0). This is the pre-push gate: it stops after 28_luft
#   (about 10 min, 15 on a busy machine). The whole way takes longer and is opt-in: run without -IfData, or set SACRED_PLAY_ALL=1.
# Exitcode 0: der Lauf kommt so weit wie vermerkt (durch, oder bis zur Zeile "gap" der Routen); sonst der des Spiels.
param([switch]$Build, [switch]$IfData, [string]$To = "", [string]$Out = "", [string]$Png = "", [int]$TimeoutSec = 10800, [int]$Seed = 1, [switch]$Explore, [int]$Class = 1, [string]$Record = "", [double]$Tempo = 0, [string]$From = "")
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
$game = Join-Path $repo ".local/game"
if (-not (Test-Path $game)) {
	. (Join-Path $PSScriptRoot "machine.ps1")
	$game = Join-Path (Get-MainWorktree $repo) ".local/game"
}
if (-not (Test-Path (Join-Path $game "PAK/texture.pak"))) {
	if ($IfData) { Write-Host "autopilot: keine Spieldaten, übersprungen"; exit 0 }
	throw "keine Spieldaten in $game"
}
# Derselbe Stand läuft nicht zweimal: ein bestandener voller Lauf mit -Build merkt sich seinen Git-Baum, der Pre-Push
# (-IfData) überspringt ihn dann, auch wenn sich seither nur Dateien geändert haben, die nicht in sacred.exe und nicht
# in die Routen gehen (Doku, Setup, Launcher, Master-Server, Testfälle, CI). Mit uncommitteten Änderungen läuft er immer.
$stamp = Join-Path $repo ".local/autopilot-passed.txt"
$tree = if (-not (git -C $repo status --porcelain)) { git -C $repo rev-parse "HEAD^{tree}" }
if ($IfData -and $tree -and (Test-Path $stamp)) {
	$changed = @(git -C $repo diff --name-only (Get-Content $stamp) $tree 2>$null)
	$unrelated = '^(docs|setup|launcher|master_server|\.github|\.githooks)/|\.md$|^tests/[^/]+\.(cpp|h)$|^progress/verlauf\.csv$'
	if ($LASTEXITCODE -eq 0 -and -not ($changed -notmatch $unrelated)) {
		Write-Host "autopilot: dieser Stand ist schon durchgelaufen, übersprungen"
		exit 0
	}
}
if ($Build) {
	& (Join-Path $PSScriptRoot "build.ps1") -AppOnly
	if ($LASTEXITCODE -ne 0) { throw "Build fehlgeschlagen" }
}
if (-not $Out) { $Out = Join-Path $repo $(if ($Explore) { ".local/autopilot-explore" } else { ".local/autopilot" }) }
$Out = [IO.Path]::GetFullPath($Out)
$bin = Join-Path $repo ".local/bin"
$env:SACRED_BACKGROUND = "1"
if ($To) { $env:SACRED_PLAY_TO = $To } else { Remove-Item env:SACRED_PLAY_TO -ErrorAction SilentlyContinue }
$routes = Join-Path $repo "tests/playthrough"
if ($Explore) {
	# Dazu die Abschnitte, die der Beweislauf noch nicht trägt (tests/playthrough/erkundung, je Klasse erkundung/klasse<n>):
	# ihre Namen setzen die Zählung fort, im Erkundungslauf laufen sie hinter den anderen.
	$all = Join-Path $Out "routes"
	$sub = if ($Class -eq 1) { "" } else { "klasse$Class" }
	$own = Join-Path $all $sub
	New-Item -ItemType Directory -Force $own | Out-Null
	Remove-Item (Join-Path $all "*.route"), (Join-Path $own "*.route") -ErrorAction SilentlyContinue
	Copy-Item (Join-Path $routes "*.route") $all
	foreach ($set in (Join-Path $routes $sub), (Join-Path $routes "erkundung/$sub")) {
		Copy-Item (Join-Path $set "*.route") $own -ErrorAction SilentlyContinue
	}
	$routes = $all
}
$gate = $IfData -and -not $To -and -not $From -and -not $env:SACRED_PLAY_ALL
if ($gate) { $To = "28_luft"; $env:SACRED_PLAY_TO = $To } # same end as autopilot_playthrough (tests/test_autopilot.cpp)
$a = @("-autopilot", "-data", "`"$game`"", "-routes", "`"$routes`"", "-autopilot-out", "`"$Out`"")
if ($Seed -ne 1) { $a += @("-autopilot-seed", "$Seed") }
if ($Class -ne 1) { $a += @("-autopilot-class", "$Class") }
if ($Explore) { $a += @("-cheat-kill", "-cheat-speed", "3") }
if ($From) { $a += @("-autopilot-from", "$From") }
$full = -not $From -and -not $To -and -not $Explore -and $Seed -eq 1 -and $Class -eq 1
$length = Join-Path $repo ".local/autopilot-length.txt"
if ($Record) {
	# Rund eine Stunde Video: Tempo = Länge in 1x durch 3600 s (eine Nachkommastelle), die Länge merkt sich der letzte bestandene volle Lauf.
	if ($Tempo -lt 1) {
		if (-not (Test-Path $length)) { throw "autopilot: Länge unbekannt, erst ohne -Record laufen lassen oder -Tempo angeben" }
		$Tempo = [Math]::Max(1.0, [Math]::Round([double](Get-Content $length) / 3600, 1))
	}
	$rate = $Tempo.ToString("0.0", [Globalization.CultureInfo]::InvariantCulture)
	$commit = git -C $repo rev-parse --short HEAD
	New-Item -ItemType Directory -Force $Record | Out-Null
	$video = Join-Path ([IO.Path]::GetFullPath($Record)) "$(Get-Date -Format yyyyMMdd)-re-sacredgold-$commit.mp4"
	$a += @("-showcase-record", "`"$video`"", "-showcase-speed", $rate, "-showcase-nomusic")
	$TimeoutSec = [Math]::Max($TimeoutSec, 5400)
}
$time = [Diagnostics.Stopwatch]::StartNew()
$p = Start-Process -FilePath (Join-Path $bin "sacred.exe") -ArgumentList $a -WorkingDirectory $bin -PassThru -WindowStyle Hidden
$p.PriorityClass = 'BelowNormal'
$timedOut = -not $p.WaitForExit($TimeoutSec * 1000)
if ($timedOut) { $p.Kill() }
$report = Join-Path $Out "autopilot.txt"
if (Test-Path $report) { Get-Content $report -Encoding utf8 | Out-Host }
if ($Png) {
	Add-Type -AssemblyName System.Drawing
	New-Item -ItemType Directory -Force $Png | Out-Null
	foreach ($f in Get-ChildItem (Join-Path $Out "shots") -Filter *.bmp) {
		$img = [System.Drawing.Image]::FromFile($f.FullName)
		$img.Save((Join-Path $Png ($f.BaseName + ".png")), [System.Drawing.Imaging.ImageFormat]::Png)
		$img.Dispose()
	}
}
if ($timedOut) { throw "autopilot: nach $TimeoutSec s abgebrochen" }
if ($Record) {
	if (-not (Test-Path $video)) { throw "autopilot: kein Video, siehe $(Join-Path $bin 'sacred.log')" }
	# Ein abgebrochener Lauf darf nicht wie ein fertiges Video heißen.
	if ($p.ExitCode -ne 0) {
		$name = [IO.Path]::GetFileNameWithoutExtension($video) + "-abgebrochen.mp4"
		Move-Item $video (Join-Path (Split-Path $video) $name) -Force
		$video = Join-Path (Split-Path $video) $name
	}
	$seconds = [double]::Parse((ffprobe -v error -show_entries format=duration -of csv=p=0 $video), [Globalization.CultureInfo]::InvariantCulture)
	@("Commit: $commit", ("Dauer: {0:hh\:mm\:ss}, Tempo {1}x" -f [TimeSpan]::FromSeconds($seconds), $rate),
		"Endpunkt und Hilfen (Bericht des Autopiloten):", (Get-Content $report -Encoding utf8 -Tail 40)) |
		Set-Content ([IO.Path]::ChangeExtension($video, ".txt")) -Encoding utf8
	Write-Host "autopilot: Video $video"
}
Write-Host ("autopilot: Ende mit Code {0} nach {1:n0} s" -f $p.ExitCode, $time.Elapsed.TotalSeconds)
$gap = [bool](Select-String -Path (Join-Path $repo $(if ($Class -ne 1) { "tests/playthrough/klasse$Class/*.route" } else { "tests/playthrough/*.route" })) -Pattern '^\s*gap\s' -Quiet)
if ($p.ExitCode -eq 0 -or ($gap -and $p.ExitCode -eq 3)) {
	if ($Build -and ($full -or ($gate -and $Seed -eq 1 -and $Class -eq 1 -and -not $Explore)) -and $tree) { Set-Content $stamp $tree }
	if ($full -and -not $Record) {
		$m = Select-String -Path (Join-Path $Out "sacred.log") -Pattern "(\d+) s Video in 1x" -ErrorAction SilentlyContinue | Select-Object -Last 1
		if ($m) { Set-Content $length $m.Matches[0].Groups[1].Value }
	}
	exit 0
}
exit $(if ($p.ExitCode) { $p.ExitCode } else { 1 })
