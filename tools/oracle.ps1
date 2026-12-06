# Orakel-Lauf (docs/slice.md): schickt ein Szenario an vault, lässt dort das Original Sacred.exe unter Wine in Xvfb
# im Container re-sacredgold-oracle laufen (tools/oracle/) und holt Bilder und Protokoll nach .local/oracle/<name>/.
# Auf beast startet nichts: kein Fenster, kein Ton, keine Last.
#   pwsh -File tools/oracle.ps1 -Scenario tools/oracle/scenarios/slice1.txt [-Name slice1] [-Build]
# -Build baut das Image neu (nach Änderungen an tools/oracle/Dockerfile).
param([Parameter(Mandatory)][string]$Scenario, [string]$Name = "", [switch]$Build)
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
if (-not $Name) { $Name = [IO.Path]::GetFileNameWithoutExtension($Scenario) }
$remote = "re-sacredgold-oracle"   # Arbeitsordner unter ~ auf vault, Spiel in $remote/game/app (innoextract, siehe docs/slice.md)
$run = "$remote/runs/$Name"

if ($Build) {
	scp -q (Join-Path $repo "tools/oracle/Dockerfile") "vault:$remote/Dockerfile"
	ssh vault "cd ~/$remote && nice docker build -q -t re-sacredgold-oracle ."
	if ($LASTEXITCODE -ne 0) { throw "Image-Bau fehlgeschlagen" }
}
ssh vault "rm -rf ~/$run && mkdir -p ~/$run"
scp -q (Join-Path $repo "tools/oracle/run.sh") "vault:$run/run.sh"
scp -q $Scenario "vault:$run/scenario.txt"
# Höchstens ein Orakel zur Zeit (Name des Containers), Speicher hart begrenzt.
ssh vault "cd ~/$remote && docker rm -f sg-oracle >/dev/null 2>&1; docker run --rm --name sg-oracle --memory 4g --tmpfs /sg:exec,uid=1000,size=1g -v `"`$PWD/game/app:/game:ro`" -v `"`$PWD/runs/${Name}:/out`" -v `"`$PWD/runs/${Name}/scenario.txt:/scenario.txt:ro`" re-sacredgold-oracle sh /out/run.sh"
if ($LASTEXITCODE -ne 0) { throw "Orakel-Lauf fehlgeschlagen" }
$local = Join-Path $repo ".local/oracle/$Name"
if (Test-Path $local) { Remove-Item -Recurse -Force $local }
New-Item -ItemType Directory -Force $local | Out-Null
scp -q "vault:$run/*" $local
Write-Host "Orakel $Name -> $local"
Get-Content (Join-Path $local "log.txt")
