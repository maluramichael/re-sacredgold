# Baut sacred.exe, sacred_test.exe, re-sacredgold-setup.exe und re-sacredgold-launcher.exe (Release, Win32, v141_xp) nach .local/bin und lässt den
# Test laufen. -Version setzt die Versionsnummer im Setup (docs/installer.md), sonst gilt die zuletzt gesetzte.
#   pwsh -File tools/build.ps1 [-NoTest] [-Game <spielverzeichnis>] [-Version 0.1.0]
#   -AppOnly: only sacred.exe and no tests (tools/autopilot.ps1 -Build needs nothing else)
# Braucht Visual Studio 2022 mit "MSVC v141 x86/x64 (14.16)" und "C++ Windows XP Support for VS 2017 (v141)".
param([switch]$NoTest, [switch]$AppOnly, [string]$Game = "", [string]$Version = "")
$ErrorActionPreference = "Stop"
# Drosselung (der Rechner wird nebenher benutzt, Vorbild re-evermore tools/build.ps1): niedrige Priorität, Kindprozesse erben sie,
# und höchstens ein Build samt Test zur Zeit, auch über Worktrees und Agents. Verlassene Sperre wird abgefangen.
(Get-Process -Id $PID).PriorityClass = 'BelowNormal'
$buildLock = [System.Threading.Mutex]::new($false, 'Global\re-sacredgold-build')
try { [void]$buildLock.WaitOne() } catch [System.Threading.AbandonedMutexException] { }
$repo = Split-Path -Parent $PSScriptRoot
# Spieldaten: eigene .local/game, sonst die des Hauptarbeitsbaums (Worktrees haben keine Kopie).
if (-not $Game) {
	$Game = Join-Path $repo ".local/game"
	if (-not (Test-Path $Game)) {
		. (Join-Path $PSScriptRoot "machine.ps1")
		$Game = Join-Path (Get-MainWorktree $repo) ".local/game"
	}
}
$build = Join-Path $repo ".local/build"
$bin = Join-Path $repo ".local/bin"

# Doppelte Typnamen zwischen Modulen verletzen die ODR still (tools/check-names.ps1).
& (Join-Path $PSScriptRoot "check-names.ps1")

if (-not (Test-Path (Join-Path $build "CMakeCache.txt"))) {
	cmake -S $repo -B $build -G "Visual Studio 17 2022" -A Win32 -T v141_xp
	if ($LASTEXITCODE -ne 0) { throw "CMake-Konfiguration fehlgeschlagen" }
}
if ($Version) {
	cmake -S $repo -B $build "-DSACRED_VERSION=$Version" | Out-Null
	if ($LASTEXITCODE -ne 0) { throw "CMake-Konfiguration fehlgeschlagen" }
}
$target = if ($AppOnly) { @("--target", "sacred") } else { @() }
cmake --build $build --config Release @target -- /m:4 /nologo /v:minimal /p:XPDeprecationWarning=false
if ($LASTEXITCODE -ne 0) { throw "Build fehlgeschlagen" }

New-Item -ItemType Directory -Force $bin | Out-Null
$exes = "app/Release/sacred.exe", "tests/Release/sacred_test.exe", "setup/Release/re-sacredgold-setup.exe", "launcher/Release/re-sacredgold-launcher.exe", "master_server/Release/re-sacredgold-master.exe"
if ($AppOnly) { $exes = @($exes[0]); $NoTest = $true }
foreach ($exe in $exes) {
	# Läuft die Exe gerade (z. B. über die Desktop-Verknüpfung aus tools/desktop-link.ps1), ist sie gesperrt.
	try { Copy-Item (Join-Path $build $exe) $bin -Force }
	catch { throw "$(Split-Path -Leaf $exe) läuft gerade und ist gesperrt: Launcher und Spiel schließen, dann neu bauen" }
}
Copy-Item (Join-Path $PSScriptRoot "try.txt") $bin -Force  # Reiter Try des Launchers
Write-Host "gebaut: $(($exes | ForEach-Object { "$bin/$(Split-Path -Leaf $_)" }) -join ', ')"

if (-not $NoTest) {
	# Testläufe immer im Hintergrundmodus (core/background.h): minimiert, ohne Fokus, ohne Ton.
	$env:SACRED_BACKGROUND = "1"
	# autopilot_playthrough alone takes over an hour, the default limit of a case is 30 minutes.
	if (-not $env:SACRED_TEST_TIMEOUT_S) { $env:SACRED_TEST_TIMEOUT_S = "12000" }
	& (Join-Path $bin "sacred_test.exe") $Game
	if ($LASTEXITCODE -ne 0) { throw "sacred_test fehlgeschlagen" }
}
# Sperre freigeben: tools/autopilot.ps1 ruft dieses Skript im selben Prozess auf und läuft danach Minuten weiter,
# so lange darf kein anderer Build warten. Bei Fehlern endet der Prozess und gibt sie ohnehin frei.
$buildLock.ReleaseMutex()
