# Frisch Gebautes direkt ausprobieren: startet das Spiel an der Stelle, um die es geht, ohne Menü und Intro, mit
# echter Maus und Tastatur. Ohne Namen kommt die Auswahl.
#   pwsh -File tools/try.ps1                  Liste, Nummer eingeben
#   pwsh -File tools/try.ps1 questbuch        direkt starten
#   pwsh -File tools/try.ps1 nacht -Shot      unsichtbar: nach ein paar Sekunden ein Bild unter .local/shots, dann Ende
#   pwsh -File tools/try.ps1 koop             Mehrspieler allein: Host und Gast in zwei Fenstern am Goblinlager
#   pwsh -File tools/try.ps1 alle             alle Stellen gleichzeitig, jede in ihrem Fenster
#   pwsh -File tools/try.ps1 zuschauen [-Count 4] [-Speed 4]   so viele Autopiloten nebeneinander als Kacheln, jeder
#                                             mit eigenem Startwert, ohne Fokus und Ton; Esc oder X beendet einen
# Neues Merkmal gebaut: eine Zeile in tools/try.txt dazu.
param([string]$Name = "", [switch]$Shot, [int]$Count = 4, [string]$Speed = "4", [string]$Card = "")
$ErrorActionPreference = "Stop"
# "close": den Film zum ersten Akt, die Begrüßung und die Hilfefenster zum Spielbeginn wegdrücken.
$close = "await movie; +700:skip; await game; +1500:key enter; +900:key enter; +900:key enter; +900:key enter"
# Die Stellen stehen in tools/try.txt, das auch der Launcher liest.
$presets = [ordered]@{}
foreach ($line in Get-Content -Encoding utf8 (Join-Path $PSScriptRoot "try.txt")) {
	if (-not $line.Trim() -or $line.StartsWith("#")) { continue }
	$n, $text, $extra, $more = $line.Split("|")
	$presets[$n] = @{ text = $text; args = @($extra.Split(" ", [StringSplitOptions]::RemoveEmptyEntries))
		script = $(if ($more) { "$close; $more" } else { $close }) }
}
if (-not $Name) {
	$i = 0
	foreach ($k in $presets.Keys) { $i++; Write-Host ("{0}  {1,-10} {2}" -f $i, $k, $presets[$k].text) }
	Write-Host "   koop       Mehrspieler: Host und Gast in zwei Fenstern"
	Write-Host "   alle       alle gleichzeitig"
	Write-Host "   zuschauen  vier Autopiloten nebeneinander"
	$pick = Read-Host "Nummer oder Name"
	$Name = if ($pick -match "^\d+$") { @($presets.Keys)[[int]$pick - 1] } else { $pick }
}
$repo = Split-Path -Parent $PSScriptRoot
$bin = Join-Path $repo ".local/bin"
$game = Join-Path $repo ".local/game"
function Start-Spot($spot) {
	$script = $spot.script
	if ($Shot) {
		$env:SACRED_BACKGROUND = "1"
		$shots = Join-Path $repo ".local/shots"
		New-Item -ItemType Directory -Force $shots | Out-Null
		$file = (Join-Path $shots "try-$($spot.name).bmp").Replace('\', '/')
		$script += "; +3000:shot $file; +500:quit"
	} else {
		Remove-Item env:SACRED_BACKGROUND -ErrorAction SilentlyContinue
	}
	$cls = if ($spot.args -contains "-class") { @() } else { @("-class", "1") }  # eine Zeile mit eigenem -class gewinnt
	$a = $cls + @("-skipintro", "-data", "`"$game`"", "-script", "`"$script`"", "-script-input", "-realtime") + $spot.args
	$proc = Start-Process -FilePath (Join-Path $bin "sacred.exe") -ArgumentList $a -WorkingDirectory $bin -PassThru
	if ($Shot) {
		if (-not $proc.WaitForExit(120000)) { $proc.Kill(); throw "try: nach 120 s abgebrochen" }
		Write-Host "Bild: $file (Code $($proc.ExitCode))"
		if ($Card) {  # Belege je Karte aufheben
			$keep = Join-Path $HOME ".claude/screenshots/re-sacredgold/$Card"
			New-Item -ItemType Directory -Force $keep | Out-Null
			Copy-Item $file $keep -Force
		}
	}
}
if ($Name -eq "koop") {
	# Je Prozess eine eigene Kopie, sonst teilen sich beide sacred.ini und sacred.log. Nur 127.0.0.1, ohne Master.
	Remove-Item env:SACRED_BACKGROUND -ErrorAction SilentlyContinue
	$seats = @{ host = @("-host", "-class", "1", "-name", "Gastgeber", "-cheat-god")
		gast = @("-join", "127.0.0.1:26180", "-class", "2", "-name", "Gast") }
	foreach ($seat in "host", "gast") {
		$dir = Join-Path $repo ".local/koop/$seat"
		New-Item -ItemType Directory -Force $dir | Out-Null
		Copy-Item (Join-Path $bin "sacred.exe") $dir -Force
		Set-Content -Encoding utf8NoBOM (Join-Path $dir "sacred.ini") "window = windowed`nmaster_server ="
		$a = $seats[$seat] + @("-bind", "127.0.0.1", "-res", "960x720", "-skipintro", "-no-logos", "-tp", "2976,2784",
			"-data", "`"$game`"")
		Start-Process -FilePath (Join-Path $dir "sacred.exe") -ArgumentList $a -WorkingDirectory $dir
		if ($seat -eq "host") { Start-Sleep -Seconds 3 }  # der Port muss offen sein
	}
	return
}
if ($Name -eq "zuschauen") {
	# Kacheln in echten Pixeln über den Hauptbildschirm, die Taskleiste bleibt frei.
	$card = Get-CimInstance Win32_VideoController | Where-Object CurrentHorizontalResolution | Select-Object -First 1
	$cols = [int][Math]::Ceiling([Math]::Sqrt($Count))
	$rows = [int][Math]::Ceiling($Count / $cols)
	$w = [int]($card.CurrentHorizontalResolution / $cols)
	$h = [int](($card.CurrentVerticalResolution - 80) / $rows)
	for ($n = 0; $n -lt $Count; $n++) {
		$x = ($n % $cols) * $w
		$y = [int][Math]::Floor($n / $cols) * $h
		$a = @("-showcase", "-showcase-window", "$x,$y,$w,$h", "-showcase-speed", $Speed, "-autopilot-seed", "$($n + 1)",
			"-data", "`"$game`"", "-routes", "`"$(Join-Path $repo 'tests/playthrough')`"",
			"-autopilot-out", "`"$(Join-Path $repo ".local/showcase-$($n + 1)")`"")
		Start-Process -FilePath (Join-Path $bin "sacred.exe") -ArgumentList $a -WorkingDirectory $bin
	}
	return
}
foreach ($k in @($presets.Keys)) { $presets[$k].name = $k }
if ($Name -eq "alle") { foreach ($k in $presets.Keys) { Start-Spot $presets[$k] }; return }
if (-not $presets.Contains($Name)) { throw "unbekannt: $Name (es gibt: $($presets.Keys -join ', '), koop, alle, zuschauen)" }
Start-Spot $presets[$Name]
