# Autopilot kopflos: spielt den Slice vom Programmstart an in einem Lauf (docs/durchspielen.md). Kein Fenster im
# Vordergrund, kein Ton, mit äußerer Zeitgrenze. Bericht, Log und Bilder unter -Out (Vorgabe .local/autopilot).
#   pwsh -File tools/autopilot.ps1                       Lauf mit dem gebauten .local/bin/sacred.exe
#   pwsh -File tools/autopilot.ps1 -Build                vorher bauen (so ruft ihn der Pre-Push)
#   pwsh -File tools/autopilot.ps1 -To 02_kapelle        nach diesem Abschnitt aufhören
#   pwsh -File tools/autopilot.ps1 -Png <ordner>         Bilder der Wegmarken zusätzlich als PNG dorthin
#   -IfData: ohne Spieldaten still überspringen (Exitcode 0).
# Exitcode 0: der Lauf kommt so weit wie vermerkt (durch, oder bis zur Zeile "gap" der Routen); sonst der des Spiels.
param([switch]$Build, [switch]$IfData, [string]$To = "", [string]$Out = "", [string]$Png = "", [int]$TimeoutSec = 900)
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
if ($Build) {
	& (Join-Path $PSScriptRoot "build.ps1") -NoTest
	if ($LASTEXITCODE -ne 0) { throw "Build fehlgeschlagen" }
}
if (-not $Out) { $Out = Join-Path $repo ".local/autopilot" }
$Out = [IO.Path]::GetFullPath($Out)
$bin = Join-Path $repo ".local/bin"
$env:SACRED_BACKGROUND = "1"
if ($To) { $env:SACRED_PLAY_TO = $To } else { Remove-Item env:SACRED_PLAY_TO -ErrorAction SilentlyContinue }
$a = @("-autopilot", "-data", "`"$game`"", "-routes", "`"$(Join-Path $repo 'tests/playthrough')`"", "-autopilot-out", "`"$Out`"")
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
Write-Host ("autopilot: Ende mit Code {0} nach {1:n0} s" -f $p.ExitCode, $time.Elapsed.TotalSeconds)
$gap = [bool](Select-String -Path (Join-Path $repo "tests/playthrough/*.route") -Pattern '^\s*gap\s' -Quiet)
if ($p.ExitCode -eq 0 -or ($gap -and $p.ExitCode -eq 3)) { exit 0 }
exit $(if ($p.ExitCode) { $p.ExitCode } else { 1 })
