# Exe-Varianten von Sacred Gold

Stand 05.12.2026. "Belegt" heißt: selbst an der Datei geprüft. "Laut Quelle" heißt: nur aus fremder Doku, nicht nachgeprüft.

## Referenz: GOG 2.28 (belegt)

Installer `setup_sacred_gold_2.28_(17769).exe` plus `-1.bin` (Inno Setup, Setup-Daten 5.5.7, Sprachen Englisch und Deutsch), aus dem eigenen GOG-Konto. Am 05.12.2026 nur `app/Sacred.exe` per `innoextract -I` in ein Wegwerfverzeichnis entpackt und den PE-Kopf gelesen:

| Feld | Wert |
|---|---|
| Datei | `app/Sacred.exe`, 11.919.360 Bytes |
| md5 | `b35c68aa71b2df1f99ba7e8232fb1013` |
| PE-Timestamp | `0x452F85C7` (13.10.2006) |
| Linker | 6.0 (Visual C++ 6) |
| Basis / Einstieg | `0x400000` / RVA `0x44D964` |
| Importverzeichnis | RVA `0x4E4190` |

Sektionen (RVA, virtuelle Größe, Rohgröße, Characteristics):

| Name | RVA | VSize | Roh | Characteristics |
|---|---|---|---|---|
| `.text` | `0x1000` | `0x48E632` | `0x48F000` | `0x60000020` |
| `.rdata` | `0x490000` | `0x56846` | `0x57000` | `0x40000040` |
| `.data` | `0x4E7000` | `0xF4A794` | `0x13D000` | `0xC0000040` |
| `.rsrc` | `0x1432000` | `0x539A18` | `0x53A000` | `0x40000040` |

Weitere Befunde an der Datei:
- Kein Packer und kein Kopierschutz zu sehen: vier Standardsektionen, keine Fremdsektion. Ghidra kann die PE direkt laden, ein Speicherabbild wie bei re-nfsu (SafeDisc) ist nicht nötig.
- MSVC-RTTI vorhanden: 416 Vorkommen von `.?AV`. Daraus lassen sich Klassen und Vtables benennen.
- `.data` ist virtuell 15,3 MB groß, auf der Platte nur 1,2 MB: große statische Tabellen werden zur Laufzeit gefüllt.
- Der Installer enthält genau eine `Sacred.exe` für beide Sprachen. Weitere Binärdateien neben der Exe: `GameServer.exe`, `Config.exe`, `granny.dll` (Granny 3D), `mss32.dll` (Miles Sound System), `tincat2.dll` (Netz), `ijl15.dll` (Intel JPEG Library), `libxml2.dll`, `iconv.dll`, `unicows.dll`, `MSVCP60.DLL`, `MSVCRT.DLL`.

Die Adressen in kirides/sacred-bild (`docs/RE_NOTES.md`) und zarcsis/OpenSacred (`docs/re/`) beziehen sich laut Quelle auf eine Exe mit genau diesem Timestamp `0x452F85C7`. Damit sind sie direkt vergleichbar.

## Andere Varianten (laut Quelle)

- **Deutsche `sacred.exe` 2.0** (Retail-Patch 2.28): PE-Timestamp `0x451BBE74`. Gleicher Code an anderen Adressen, im Renderer-Bereich DE = ENG + `0x130` (kirides/sacred-bild, `docs/RE_NOTES.md`).
- **Steam**: dieselbe Exe mit SteamStub (Sektion `.bind`, `.text` verschlüsselt). `.rdata`, `.data` und `.rsrc` sind byte-identisch zu GOG. Von 319 Dateien weichen nur `Sacred.exe`, `PAK/loading0.bmp`, `PAK/loading1.bmp` und `movie/oem.wmv` ab (zarcsis/OpenSacred Issue 1484).
- **Retail-Schutz** laut GameCopyWorld: ProtectCD (DE, IT), VOB plus eigener Check (EN), StarForce 3 (FR). Ein deutsches Retail-Image hat laut `cd-kopierschutz` ProtectDISC 6.2.5.50712 (Redump 15896).
- **Abgeleitete Builds der Community**: `pureHD.exe` 2.0.2.118 (Vitaly Tokarev, mit `pHD.dll`), `SacredReborn.exe`, `sacred_229.exe` (inoffizieller Patch 2.29/2.30). Für Funktionsbedeutungen interessant, als Referenz ungeeignet.

## Ghidra project

The analysis lives in its own private repository `re-sacredgold-ghidra` (how to use it: `CLAUDE.md`, "Original: the Ghidra repository"). Ghidra 12.1.4, state of 2026-12-22 (counted with a Ghidra script over the built project):

| Program | md5 | Functions | Knowledge imported |
|---|---|---|---|
| `Sacred.exe` | `b35c68aa71b2df1f99ba7e8232fb1013` | 26,642 | 154 function names and 59 labels from `symbols.txt`, comments at 1,100 addresses from `docs/`, 5 structs |
| `GameServer.exe` | `5a29aa32469b08e981dfc55a5ef9566c` | 9,364 | none |
| `tincat2.dll` | `4be1ed8839ce89ccf6ef3dd48cc14627` | 1,726 | none |

## Offen

- Deutsche 2.0-Exe beschaffen und Adressabbildung DE zu GOG-ENG systematisch belegen (bisher nur Byte-Signaturen in sacred-bild).
- Prüfen, ob `GameServer.exe` denselben Spielcode enthält (Vermutung: gemeinsame Codebasis für den dedizierten Server).
