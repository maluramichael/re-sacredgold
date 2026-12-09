# Erzeugt alle Galerie-Bilder neu und schreibt die Galerie ins README.
#   pwsh -File tools/shots.ps1 [-Only name1,name2] [-Copy <ordner>] [-Out <ordner>]   Bilder aufnehmen (braucht Spieldaten)
#   pwsh -File tools/shots.ps1 -Check                                  nur prüfen: Galerie im README passt zu
#                                                                      docs/images/shots.txt, alle Bilder da
# Vorlage: re-playbook/templates/tools/shots.ps1 (nach re-nfsu tools/shots.ps1; HANDBUCH.md Abschnitt 21).
# Im Projekt nur den Block "Projekt" anpassen und docs/images/shots.txt schreiben.
# Abweichungen von der Vorlage in re-sacredgold (Spielsitzung per -script, Bilder schon da, siehe .inbox des Playbooks):
#   Endung der Bilder ($Ext, hier png), ein Aufruf mit {shot} im Argument nimmt das Bild selbst auf ({repo} steht für
#   den Repo-Ordner), Anführungszeichen in den Argumenten, vierte Spalte mit Bemerkung, Argumente "-" für Bilder, deren
#   Aufruf sich nicht belegen lässt (-Check prüft sie, die Aufnahme überspringt sie), -Out für einen anderen Ordner.
#
# docs/images/shots.txt, je Zeile:  name | Bildunterschrift (englisch) | Argumente der Engine | Bemerkung (optional)
#   menu  | Main menu                  | -mode menu -shot-at 4
#   chapel| The hero at the chapel     | -level 1 -cam 1200,800 -shot-at 6
# Jede Aufnahme: Engine im Hintergrundmodus (minimiert, ohne Fokus, ohne Ton), feste Auflösung, Bild aus dem eigenen
# Bildspeicher (-shot), dann als JPEG (oder PNG, $Ext) nach docs/images/<name>.<Endung>. Die Engine muss im Aufnahmemodus deterministisch
# sein (feste Zeitschritte, fester Zufall), damit dieselbe Szene dasselbe Bild ergibt.
# Danach steht die Galerie zwischen <!-- gallery:start --> und <!-- gallery:end --> im README (zwei Spalten).
# -Copy legt die Bilder zusätzlich mit Zeitstempel als Beleg ab (z. B. ~/.claude/screenshots/<repo>/).
param([string[]]$Only = @(), [string]$Copy = "", [string]$Out = "", [switch]$Check)
$ErrorActionPreference = "Stop"

# Projekt
$Exe = "sacred.exe"                      # in .local/bin
$BackgroundEnv = "SACRED_BACKGROUND"     # Hintergrundmodus (HANDBUCH.md Abschnitt 18)
$Fixed = @("-res", "1280x720", "-mute")  # gilt für jede Aufnahme, ein eigenes -res der Zeile ersetzt das Vorgegebene
$ShotAt = "-shot"                        # Schalter für die Bilddatei (BMP), entfällt bei Argumenten mit {shot}
$Ext = "png"                             # Endung der Bilder im Repo (jpg: JPEG wie die Vorlage, png: PNG)
$Limit = 120                             # Sekunden je Aufnahme
$Width = 1280                            # Breite der Bilder im Repo (die Docs nennen 1280 für die PNGs)
$Pixel = $false                          # Pixelgrafik (SNES, kleine 2D-Auflösung): nächster Nachbar statt bikubisch

$repo = Split-Path -Parent $PSScriptRoot
$images = Join-Path $repo "docs/images"
$list = Join-Path $images "shots.txt"
if (-not (Test-Path $list)) { throw "docs/images/shots.txt fehlt" }
$shots = Get-Content $list -Encoding utf8 | Where-Object { $_.Trim() -and -not $_.TrimStart().StartsWith("#") } | ForEach-Object {
	$name, $caption, $argLine, $note = $_ -split "\|", 4 | ForEach-Object { $_.Trim() }
	if ($name -notmatch '^[a-z0-9-]+$') { throw "Name '$name' in shots.txt: nur a-z, 0-9 und -" }
	# "-" als Argumente: Aufruf unbekannt, das Bild ist nur eingetragen (Bemerkung nennt, was bekannt ist).
	$tokens = if ($argLine -eq "-") { @() } else { @([regex]::Matches($argLine, '"[^"]*"|\S+') | ForEach-Object { $_.Value }) }
	[pscustomobject]@{ Name = $name; Caption = $caption; Args = $tokens; Note = $note }
}

function Get-Gallery {
	$rows = @("| | |", "|---|---|")
	for ($i = 0; $i -lt $shots.Count; $i += 2) {
		$cells = foreach ($s in $shots[$i..([Math]::Min($i + 1, $shots.Count - 1))]) { "![$($s.Caption)](docs/images/$($s.Name).$Ext)<br>$($s.Caption)" }
		if (@($cells).Count -eq 1) { $cells = @($cells) + "" }
		$rows += "| $($cells -join ' | ') |"
	}
	return ($rows -join "`n")
}

function Set-Gallery([string]$text) {
	$block = "<!-- gallery:start -->`n$(Get-Gallery)`n<!-- gallery:end -->"
	if ($text -match "<!-- gallery:start -->") { return [regex]::Replace($text, "(?s)<!-- gallery:start -->.*?<!-- gallery:end -->", { param($m) $block }) }
	return $text.TrimEnd() + "`n`n## Screenshots`n`n$block`n"
}

$readmePath = Join-Path $repo "README.md"
$readme = (Get-Content $readmePath -Raw -Encoding utf8) -replace "`r`n", "`n"

if ($Check) {
	$missing = @($shots | Where-Object { -not (Test-Path (Join-Path $images "$($_.Name).$Ext")) } | ForEach-Object { "docs/images/$($_.Name).$Ext" })
	$stale = (Set-Gallery $readme) -ne $readme
	if ($missing.Count) { Write-Host "Bilder fehlen: $($missing -join ', ')" }
	if ($stale) { Write-Host "Galerie im README passt nicht zu docs/images/shots.txt: pwsh -File tools/shots.ps1" }
	if ($missing.Count -or $stale) { exit 1 }
	Write-Host "Galerie passt ($($shots.Count) Bilder)"
	exit 0
}

Add-Type -AssemblyName System.Drawing
$game = Join-Path $repo ".local/game"
. (Join-Path $PSScriptRoot "machine.ps1")
$main = Get-MainWorktree $repo
if (-not (Test-Path $game)) { $game = Join-Path $main ".local/game" }  # Worktrees haben keine Kopie der Spieldaten (wie build.ps1)
$bin = Join-Path $repo ".local/bin"
$tmp = Join-Path $repo ".local/shots"
New-Item -ItemType Directory -Force $tmp | Out-Null
Set-Item "Env:$BackgroundEnv" "1"
$jpeg = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq "image/jpeg" }
if ($Out) { New-Item -ItemType Directory -Force $Out | Out-Null; $images = (Resolve-Path $Out).Path }
$quality = [System.Drawing.Imaging.EncoderParameters]::new(1)
$quality.Param[0] = [System.Drawing.Imaging.EncoderParameter]::new([System.Drawing.Imaging.Encoder]::Quality, [long]88)
$stamp = Get-Date -Format "yyyyMMdd-HHmmss"
$failed = @()
foreach ($s in $shots) {
	if ($Only.Count -and $Only -notcontains $s.Name) { continue }
	if (-not $s.Args.Count) { Write-Host "$($s.Name): übersprungen, Aufruf nicht bekannt ($($s.Note))"; continue }
	$bmp = Join-Path $tmp "$($s.Name).bmp"
	Remove-Item $bmp -ErrorAction SilentlyContinue
	$own = $s.Args -contains "-res"
	$fixed = if ($own) { @($Fixed | Where-Object { $_ -ne "-res" -and $_ -ne "1280x720" }) } else { $Fixed }
	$bmpArg = $bmp.Replace("\", "/")
	$line = @($s.Args | ForEach-Object { $_.Replace("{shot}", $bmpArg).Replace("{repo}", $repo.Replace("\", "/")) })
	# Aufnahme im Aufruf selbst ({shot}, etwa im -script einer Spielsitzung) oder über den Schalter der Engine.
	$tail = if (($s.Args -join " ").Contains("{shot}")) { @() } else { @($ShotAt, $bmpArg) }
	$argv = @("-data", ('"' + $game + '"')) + $fixed + $line + $tail
	$p = Start-Process (Join-Path $bin $Exe) -ArgumentList ($argv -join " ") -WorkingDirectory $bin -WindowStyle Minimized -PassThru
	if (-not $p.WaitForExit($Limit * 1000)) { $p.Kill(); Write-Host "$($s.Name): Zeitgrenze" }
	if (-not (Test-Path $bmp)) { Write-Host "$($s.Name): kein Bild (Exit $($p.ExitCode))"; $failed += $s.Name; continue }
	$src = [System.Drawing.Image]::FromFile($bmp)
	$h = [int][Math]::Round($src.Height * $Width / $src.Width)
	$dst = [System.Drawing.Bitmap]::new($Width, $h)
	$g = [System.Drawing.Graphics]::FromImage($dst)
	if ($Pixel) {
		$g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::NearestNeighbor
		$g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::Half  # sonst verschiebt sich das Raster um einen halben Pixel
	} else {
		$g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
	}
	$g.DrawImage($src, 0, 0, $Width, $h)
	$g.Dispose(); $src.Dispose()
	$out = Join-Path $images "$($s.Name).$Ext"
	if ($Ext -eq "png") { $dst.Save($out, [System.Drawing.Imaging.ImageFormat]::Png) } else { $dst.Save($out, $jpeg, $quality) }
	$dst.Dispose()
	# Aufnahmen werden nie gelöscht: das Rohbild wandert als Beleg weg (re-evermore).
	$keep = Join-Path $HOME ".claude/screenshots/$(Split-Path -Leaf $main)/galerie/$stamp"
	New-Item -ItemType Directory -Force $keep | Out-Null
	Move-Item $bmp $keep -Force
	if ($Copy) {
		New-Item -ItemType Directory -Force $Copy | Out-Null
		Copy-Item $out (Join-Path $Copy "$stamp-$($s.Name).$Ext")
	}
	Write-Host "$($s.Name): $out"
}
if (-not $Out) {
	[System.IO.File]::WriteAllText($readmePath, (Set-Gallery $readme), [System.Text.UTF8Encoding]::new($false))
	Write-Host "Galerie im README aktualisiert ($($shots.Count) Bilder)"
}
if ($failed.Count) { throw "ohne Bild: $($failed -join ', ')" }
