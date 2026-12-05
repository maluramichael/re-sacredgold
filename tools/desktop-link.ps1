# Legt auf dem Desktop eine Verknüpfung "re-sacredgold (dev)" an, die den Launcher aus .local/bin startet.
#   pwsh -File tools/desktop-link.ps1 [-Name "re-sacredgold (dev)"]
# tools/build.ps1 überschreibt .local/bin bei jedem Build, die Verknüpfung startet also immer den neuesten Stand
# des Hauptarbeitsbaums (Worktrees bauen in ihr eigenes .local/bin). Der Launcher findet daneben sacred.exe und
# bekommt das Spielverzeichnis .local/game per -data. Läuft Launcher oder Engine während eines Builds, schlägt das
# Kopieren fehl: vorher schließen.
param([string]$Name = "re-sacredgold (dev)")
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
$bin = Join-Path $repo ".local/bin"
$launcher = Join-Path $bin "re-sacredgold-launcher.exe"
$game = Join-Path $repo ".local/game"
if (-not (Test-Path $launcher)) { throw "Launcher fehlt: erst pwsh -File tools/build.ps1" }
$link = Join-Path ([Environment]::GetFolderPath("Desktop")) "$Name.lnk"
$shell = New-Object -ComObject WScript.Shell
$sc = $shell.CreateShortcut($link)
$sc.TargetPath = (Resolve-Path $launcher).Path
$sc.Arguments = "-data `"$((Resolve-Path $game).Path)`""
$sc.WorkingDirectory = (Resolve-Path $bin).Path
$sc.IconLocation = "$((Resolve-Path $launcher).Path),0"
$sc.Description = "re-sacredgold: launcher of the newest local build"
$sc.Save()
Write-Host "Verknüpfung: $link"
