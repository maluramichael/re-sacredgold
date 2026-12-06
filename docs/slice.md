# Orakel und Prüfpunkte für Slice 1

Stand 06.12.2026. Gehört zu Schritt S0 in `docs/plan.md` (Karte 3407). Das Orakel ist das Original selbst: `Sacred.exe` der GOG-Fassung 2.28 (md5 `b35c68aa71b2df1f99ba7e8232fb1013`) läuft mit festen Eingaben und legt an festen Prüfpunkten Bilder und Zeitstempel ab. Die Engine wird an denselben Punkten dagegen geprüft. Auf Build-Rechner startet dabei nichts: kein Fenster, kein Ton, keine Last.

## Aufbau

| Teil | Ort | Inhalt |
|---|---|---|
| Image | `tools/oracle/Dockerfile` | Debian trixie, Wine 10 (32 Bit), Xvfb, xdotool, ImageMagick, Mesa (Software-OpenGL), GStreamer i386; nur Debian-Pakete |
| Lauf im Container | `tools/oracle/run.sh` | Xvfb 1024x768x24, frisches Wine-Präfix (Windows XP), Spiel auf tmpfs, `Sacred.exe` im virtuellen Desktop von Wine, Szenario abarbeiten |
| Szenario | `tools/oracle/scenarios/*.txt` | Befehle `wait`, `shot`, `burst`, `move`, `click`, `rclick`, `key`, `type`, `live` |
| Start von Build-Rechner | `tools/oracle.ps1` | schickt Szenario und `run.sh` nach Server, startet den Container (`--memory 4g`, höchstens einer), holt das Ergebnis nach `.local/oracle/<name>/` |
| Vergleich zweier Läufe | `tools/oracle_compare.py` | je Prüfpunkt Anteil abweichender Pixel (Abstand > 24 in einem Kanal) und mittlere Abweichung |

Einmalig auf Server (Arbeitsordner `~/re-sacredgold-oracle`): Spiel aus dem eigenen GOG-Installer entpacken, `docker run --rm -v "<Spieldatenordner>:/src:ro" -v "$PWD/game:/out" re-sacredgold-oracle sh -c "cd /out && innoextract -q --language english -I app '/src/setup_sacred_gold_2.28_(17769).exe'"`, dann `pwsh -File tools/oracle.ps1 -Scenario tools/oracle/scenarios/slice1.txt -Build`. Das Spiel liegt danach in `game/app` und wird im Container nur gelesen.

Ein Lauf: `pwsh -File tools/oracle.ps1 -Scenario tools/oracle/scenarios/slice1.txt`, Dauer rund 90 s (davon 65 s Szenario). Ergebnis: `pNN-*.png` und `log.txt` (Millisekunden seit dem Start von `Sacred.exe` je Befehl).

## Was Wine braucht (belegt am 06.12.2026)

- **Virtueller Desktop.** Ohne `explorer /desktop=sacred,1024x768` scheitert der Moduswechsel des Spiels (`NtUserChangeDisplaySettings ... returned -2`), und `Sacred.exe` meldet "initApp() Error initializing DirectX". Mit virtuellem Desktop läuft DirectDraw 7 mit Direct3D 7 über wined3d und Mesa (Software) in Xvfb.
- **Schreibbare Spieldateien.** Sacred öffnet beim Start eines neuen Spiels `World/sectors.wldx` (64 MB) und `bin/TYPE_NPC_<Klasse>/DefPos.bin` mit `GENERIC_WRITE` (gemessen mit `WINEDEBUG=trace+file`). Liegen sie schreibgeschützt da, scheitert das Öffnen ohne Meldung, die Sektoren bleiben leer, und im Ladeschritt "Scripts" schreibt `0x49354A` (`or byte [eax+0x1e], 0x80`) an `0xFB5E`: `0x634C50` sucht die Zelle eines Punkts aus der Tabelle bei `[edi+0x370]` und gibt den Datenzeiger des Sektors (`+0x6C`, hier 0) plus 32 x Zellnummer zurück, ohne zu prüfen, ob der Sektor geladen ist. `run.sh` kopiert deshalb alle Dateien unter 16 MB und `sectors.wldx` nach tmpfs und legt für die großen Archive Verweise an.
- Weitere Dateien, die das Original zum Schreiben öffnet: `DEBUG.LOG`, `ExpLog.LOG`, `GLOBAL.TXT`, `PAK/Models.tmp`, `Pak/Texture.TMP`. Sie entstehen im Container und gehen mit ihm weg.
- **Reihenfolge in Verzeichnissen.** Wine reicht die Reihenfolge des Linux-Dateisystems an `FindFirstFile` weiter, NTFS liefert sortiert. `run.sh` legt den Baum so auf tmpfs an, dass er sortiert gelesen wird. Dass Sacred davon abhängt, ist nicht belegt; es kostet nichts und kommt dem Original näher.
- Keine Original-DLL wird ersetzt oder gepatcht, `Sacred.exe` bleibt unverändert.

## Prüfpunkte (Szenario `slice1.txt`)

Seraphim, Feldzug Ancaria, Schwierigkeit Bronze, Name wie vorgegeben ("Seraphim"). Mauszeiger für Standbilder bei (1000, 600).

| Prüfpunkt | Eingabe davor | Was zu sehen ist | belegt für |
|---|---|---|---|
| `p01-start-000` bis `-023` | Programmstart, alle 0,5 s (Abstand mit Aufnahme rund 0,5 bis 1 s) | rund 11 s schwarz, dann Ladebild mit Elfe, Logo und Balken (Schritt "TypeManager"), Hauptmenü ab rund 13 s | S1 |
| `p02-menu` | 8 s warten | Hauptmenü der Addon-Ansicht: Ancaria Campaign, Underworld Campaign, Multiplayer, Options, Load Game, Extras, Quit; Version "2.28 ASE" unten rechts | S2 |
| `p03-heldenwahl` | Klick (512, 288) "Ancaria Campaign" | Heldenwahl direkt (kein Zwischenmenü "neues Spiel/laden"): acht Figuren auf Felsen, alle dunkel, Kasten mit "Import", "Back", "Start Game" (aus) | S3, S4 |
| `p04-seraphim` | Klick (215, 380) auf die Seraphim | Seraphim hell und animiert, Kasten mit Namensfeld "Seraphim", Schwierigkeit "Bronze" mit Pfeilen, "Start Game" an | S4 |
| `p05-laden-000` bis `-009` | Klick (600, 714) "Start Game", alle 0,5 s | Ladebild mit Schrittnamen (u. a. "Scripts"), Wechsel ins Spiel; ein Intro-Film ist unter Wine nicht zu sehen | S5 |
| `p06-traum` | 15 s warten | erste Spielszene: Seraphim in der Kapelle, Fenster "The Dream..." mit "OK" und "Skip Tutorial", HUD | S6 |
| `p07-tipp` | Klick (370, 625) "OK" | Tipp-Fenster "Welcome to Ancaria!" mit "OK" und "No more Tips" | S6 |
| `p08-erste-schritte` | Klick (350, 462) "OK" | Tipp-Fenster "Introduction - First Steps" mit Bildern von Truhe und Figur, "?!" über der Figur unten links | S6 |
| `p09-kapelle` | Klick (350, 448) "OK" | Kapelle ohne Fenster | S6 |

## Reproduzierbarkeit

Zwei Läufe hintereinander (`slice1a`, `slice1b`), verglichen mit `tools/oracle_compare.py`:

| Prüfpunkte | abweichende Pixel | mittlere Abweichung |
|---|---|---|
| `p01-start-000` bis `-022` (schwarz, Ladebild) | 0,00 % | 0,00 |
| `p01-start-023` (erstes Menübild) | 0,74 % | 0,44 |
| `p02-menu` | 3,10 % | 1,80 |
| `p03-heldenwahl`, `p04-seraphim` | 1,70 %, 1,31 % | 1,22, 1,01 |
| `p05-laden-000` bis `-009` | 0,00 bis 0,36 % | 0,00 bis 1,18 |
| `p06-traum` bis `p09-kapelle` | 0,02 bis 0,07 % | 0,01 bis 0,04 |

Standbilder (Startfolge, Ladebild, Spielszene) sind gleich bis auf wenige Pixel. Menü und Heldenwahl weichen um 1,5 bis 3,4 % ab: Wasser, Lichtstrahlen und die Leerlaufbewegung der Figuren laufen nach der Uhr. Diese Stellen bekommen beim Vergleich mit der Engine Masken (S2, S4). Einzelbilder einer Serie, die auf einen Wechsel fallen (z. B. `p05-laden-005`), hängen am Takt und werden nur über den Zeitpunkt des Wechsels verglichen.

## Offen

- **Filme.** In den ersten rund 11 s bleibt der Schirm schwarz; dort spielt das Original die Logo-Filme (`docs/module-video.md`). Das Intro beim neuen Spiel ist ebenfalls nicht zu sehen. Ob DirectShow unter Wine die WMV-Dateien nicht dekodiert oder nur nicht zeigt, ist ungeklärt (S1, S5).
- **Zustand aus dem Speicher.** Für S6 bis S10 (Position, Werte, Inventar) liest das Orakel später den Speicher von `Sacred.exe` (unter Wine ein Linux-Prozess, `/proc/<pid>/mem`), Adressen aus Ghidra.
- **Farbtiefe.** Xvfb läuft mit 24 Bit, das Spiel wählt ohne `Settings.cfg` seine Vorgabe; welche Tiefe es intern nutzt, ist nicht geprüft. Ein Lauf mit 16 Bit (Xvfb `1024x768x16`, ohne virtuellen Desktop) zeigte dasselbe Menü; verglichen wurden die beiden nicht.
- **Ton.** Im Container gibt es kein Tongerät; Musik und Geräusche des Originals werden nicht aufgenommen.
