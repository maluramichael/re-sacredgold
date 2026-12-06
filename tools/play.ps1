# Spielt ein Eingabeskript offscreen im Zeitraffer ab (Befehle: Kopf von engine/flow/script.h), z. B. um einen Stand zu
# erreichen und als Spielstand abzulegen (save N), und ihn später direkt zu laden (-Load N). Kein Fenster im
# Vordergrund, kein Ton. Bilder und Spielstände landen unter .local (shots/, bin/save/).
#   pwsh -File tools/play.ps1 tools/play/kapelle.txt
#   pwsh -File tools/play.ps1 tools/play/kampf.txt -Load 6 [-Turbo 16] [-Extra "-tp","3234,2530"]
param([Parameter(Mandatory)][string]$Script, [int]$Load = -1, [int]$Turbo = 16, [int]$TimeoutSec = 600, [string[]]$Extra = @())
$ErrorActionPreference = "Stop"
# pwsh -File reicht das Array als eine Zeichenkette durch ("-tp","3314,2520" bzw. -tp,3314,2520): wieder zerlegen.
if ($Extra.Count -eq 1 -and $Extra[0] -match ',') {
	$Extra = @($Extra[0].Replace('"', '') -split ',(?=-)' | ForEach-Object { if ($_.StartsWith('-')) { $_ -split ',', 2 } else { $_ } })
}
$repo = Split-Path -Parent $PSScriptRoot
$bin = Join-Path $repo ".local/bin"
New-Item -ItemType Directory -Force (Join-Path $repo ".local/shots") | Out-Null
# Spieldaten: eigene .local/game, sonst die des Hauptarbeitsbaums (Worktrees haben keine Kopie), wie build.ps1.
$game = Join-Path $repo ".local/game"
if (-not (Test-Path $game)) {
	. (Join-Path $PSScriptRoot "machine.ps1")
	$game = Join-Path (Get-MainWorktree $repo) ".local/game"
}
$env:SACRED_BACKGROUND = "1"
$a = @("-data", "`"$game`"", "-mute", "-res", "1024x768", "-original", "-skipintro", "-ini", "../shots/play.ini",
	"-turbo", "$Turbo", "-script", "`"@$((Resolve-Path $Script).Path)`"")
if ($Load -ge 0) { $a += @("-load", "$Load") }
$a += $Extra
$time = [Diagnostics.Stopwatch]::StartNew()
$p = Start-Process -FilePath (Join-Path $bin "sacred.exe") -ArgumentList $a -WorkingDirectory $bin -PassThru -WindowStyle Hidden
if (-not $p.WaitForExit($TimeoutSec * 1000)) {
	$p.Kill()
	throw "Abgebrochen nach $TimeoutSec s (hängt das Skript an einem await?)"
}
Write-Host ("Ende mit Code {0} nach {1:n0} s" -f $p.ExitCode, $time.Elapsed.TotalSeconds)
exit $p.ExitCode
