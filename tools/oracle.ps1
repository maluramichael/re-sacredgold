# Orakel-Lauf (docs/slice.md): schickt ein Szenario an den Docker-Rechner, lässt dort das Original Sacred.exe unter
# Wine in Xvfb im Container re-sacredgold-oracle laufen (tools/oracle/) und holt Bilder und Protokoll nach
# .local/oracle/<name>/. Kein Fenster, kein Ton, kein Fokus, auch lokal nicht.
# oracle_host: ssh-Ziel eines Docker-Rechners oder "wsl:<Distribution>" für Docker in WSL auf diesem Rechner
# (dann kopiert -Setup .local/game statt den Installer zu entpacken).
#   pwsh -File tools/oracle.ps1 -Scenario tools/oracle/scenarios/slice1.txt [-Name slice1] [-Settings <Settings.cfg>] [-Build] [-Setup]
# -Extra <Datei,...> legt Dateien in den Ausgabeordner, das Szenario holt sie mit "put <Datei> <Ziel>" ins Spiel.
# -Settings legt diese Settings.cfg ins Spiel, z. B. __support/app/Settings.cfg der GOG-Installation (32 Bit,
# DETAILLEVEL 2). Ohne sie läuft das Spiel mit seinen Vorgaben, die in 16 Bit zeichnen.
# -Build baut das Image neu (nach Änderungen an tools/oracle/Dockerfile), -Setup entpackt einmalig das Spiel aus dem
# eigenen GOG-Installer. Rechner und Pfade aus .local/machine.json (oracle_host, oracle_dir, oracle_source).
param([string]$Scenario = "", [string]$Name = "", [string]$Settings = "", [string[]]$Extra = @(), [switch]$Build, [switch]$Setup)
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "machine.ps1")
$cfg = Get-MachineConfig $repo
$hostName = $cfg.oracle_host
$remote = $cfg.oracle_dir   # Arbeitsordner unter ~ auf dem Docker-Rechner, Spiel in $remote/game/app
if (-not $hostName -or -not $remote) { throw "oracle_host und oracle_dir fehlen in .local/machine.json" }
$distro = if ($hostName -match '^wsl:(.+)$') { $Matches[1] } else { "" }
function Invoke-Oracle([string]$Cmd) {
	if ($distro) { wsl.exe -d $distro --exec bash -c $Cmd } else { ssh $hostName $Cmd }
}
function ConvertTo-WslPath([string]$Path) {
	$p = (Resolve-Path $Path).Path
	return "/mnt/" + $p.Substring(0, 1).ToLower() + $p.Substring(2).Replace('\', '/')
}
# Ziel relativ zum Heimatordner.
function Send-Oracle([string]$Source, [string]$Target) {
	if ($distro) { Invoke-Oracle "cp '$(ConvertTo-WslPath $Source)' ~/$Target" } else { scp -q $Source "${hostName}:$Target" }
}

if ($Build -or $Setup) {
	Invoke-Oracle "mkdir -p ~/$remote"
	Send-Oracle (Join-Path $repo "tools/oracle/Dockerfile") "$remote/Dockerfile"
	Invoke-Oracle "cd ~/$remote && nice docker build -q -t re-sacredgold-oracle ."
	if ($LASTEXITCODE -ne 0) { throw "Image-Bau fehlgeschlagen" }
}
if ($Setup -and $distro) {
	$game = ConvertTo-WslPath (Join-Path (Get-MainWorktree $repo) ".local/game")
	Invoke-Oracle "mkdir -p ~/$remote/game/app && cp -r '$game/.' ~/$remote/game/app/ && md5sum ~/$remote/game/app/Sacred.exe"
	if ($LASTEXITCODE -ne 0) { throw "Kopieren fehlgeschlagen" }
} elseif ($Setup) {
	$src = $cfg.oracle_source
	if (-not $src) { throw "oracle_source fehlt in .local/machine.json" }
	Invoke-Oracle "cd ~/$remote && mkdir -p game && docker run --rm -v `"${src}:/src:ro`" -v `"`$PWD/game:/out`" re-sacredgold-oracle sh -c `"cd /out && innoextract -q --language english -I app '/src/setup_sacred_gold_2.28_(17769).exe'`" && md5sum game/app/Sacred.exe"
	if ($LASTEXITCODE -ne 0) { throw "Entpacken fehlgeschlagen" }
}
if (-not $Scenario) { return }
if (-not $Name) { $Name = [IO.Path]::GetFileNameWithoutExtension($Scenario) }
$run = "$remote/runs/$Name"
# Der Container läuft mit uid 1000, der WSL-Benutzer ist root.
Invoke-Oracle "rm -rf ~/$run && mkdir -p ~/$run && chmod 777 ~/$run"
Send-Oracle (Join-Path $repo "tools/oracle/run.sh") "$run/run.sh"
# Worktrees mit core.autocrlf checken run.sh mit CRLF aus, sh braucht LF.
Invoke-Oracle "sed -i 's/\r`$//' ~/$run/run.sh"
Send-Oracle $Scenario "$run/scenario.txt"
if ($Settings) { Send-Oracle $Settings "$run/Settings.cfg" }
# Beigaben (Szenariobefehl put), z. B. ein geschriebener Spielstand: landen im Ausgabeordner des Laufs.
foreach ($e in $Extra) { Send-Oracle $e "$run/$(Split-Path -Leaf $e)" }
# Höchstens ein Orakel zur Zeit (Name des Containers), Speicher hart begrenzt, Spiel auf tmpfs (run.sh).
Invoke-Oracle "cd ~/$remote && docker rm -f sg-oracle >/dev/null 2>&1; docker run --rm --name sg-oracle --memory 4g --tmpfs /sg:exec,uid=1000,size=1g -v `"`$PWD/game/app:/game:ro`" -v `"`$PWD/runs/${Name}:/out`" -v `"`$PWD/runs/${Name}/scenario.txt:/scenario.txt:ro`" re-sacredgold-oracle sh /out/run.sh"
if ($LASTEXITCODE -ne 0) { throw "Orakel-Lauf fehlgeschlagen" }
$local = Join-Path $repo ".local/oracle/$Name"
if (Test-Path $local) { Remove-Item -Recurse -Force $local }
New-Item -ItemType Directory -Force $local | Out-Null
if ($distro) { Invoke-Oracle "cp ~/$run/* '$(ConvertTo-WslPath $local)/'" } else { scp -q "${hostName}:$run/*" $local }
Write-Host "Orakel $Name -> $local"
Get-Content (Join-Path $local "log.txt")
