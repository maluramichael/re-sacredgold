# Orakel und Prüfpunkte für Slice 1

Stand 06.12.2026. Gehört zu Schritt S0 in `docs/plan.md` (Karte 3407). Das Orakel ist das Original selbst: `Sacred.exe` der GOG-Fassung 2.28 (md5 `b35c68aa71b2df1f99ba7e8232fb1013`) läuft mit festen Eingaben und legt an festen Prüfpunkten Bilder und Zeitstempel ab. Die Engine wird an denselben Punkten dagegen geprüft. Auf dem Arbeitsrechner startet dabei nichts: kein Fenster, kein Ton, keine Last.

**Stand 06.12.2026 spät:** Orakel-Läufe laufen auf dem Arbeitsrechner selbst, in Docker unter WSL (`oracle_host`: `wsl:<Distribution>`): der Auftraggeber: "Wir ballern hier auf Build-Rechner alles durch. Hier kannst du testen im Hintergrund, wie du willst." Nichts läuft auf dem Server. Der erste Lauf dort (`Build-Rechner-slice1`) gegen `slice1a`: Menü 0,00 %, Ladebild 0,00 bis 0,08 %, erste Spielszene bis Kapelle 0,17 bis 0,21 %, Heldenwahl 3,5 % (Animationsphase der Figuren und Wasser).

## Aufbau

| Teil | Ort | Inhalt |
|---|---|---|
| Image | `tools/oracle/Dockerfile` | Debian trixie, Wine 10 (32 Bit), Xvfb, xdotool, ImageMagick, Mesa (Software-OpenGL), GStreamer i386 mit plugins-ugly (ASF) und libav (WMV3, WMA); nur Debian-Pakete |
| Lauf im Container | `tools/oracle/run.sh` | Xvfb 1024x768x24, frisches Wine-Präfix (Windows XP), Spiel auf tmpfs, `Sacred.exe` im virtuellen Desktop von Wine, Szenario abarbeiten |
| Szenario | `tools/oracle/scenarios/*.txt` | Befehle `wait`, `shot`, `burst`, `move`, `click`, `rclick`, `key`, `hold`, `press`, `type`, `live` |
| Start | `tools/oracle.ps1` | schickt Szenario und `run.sh` an den Docker-Rechner, startet den Container (`--memory 4g`, höchstens einer), holt das Ergebnis nach `.local/oracle/<name>/` |
| Vergleich zweier Bildreihen | `tools/oracle_compare.py`, `tools/oracle/masks.txt` | je Prüfpunkt Anteil abweichender Pixel (Abstand > 24 in einem Kanal) und mittlere Abweichung ohne die Masken; Schwelle 1 %, Serienbilder (`-NNN`) nur zur Anzeige |

Rechner und Pfade stehen in `.local/machine.json` (Vorlage `tools/machine.example.json`): `oracle_host` (ssh-Ziel eines Rechners mit Docker oder `wsl:<Distribution>`), `oracle_dir` (Arbeitsordner dort unter `~`), `oracle_source` (Ordner mit dem eigenen GOG-Installer auf diesem Rechner). Einmalig `pwsh -File tools/oracle.ps1 -Setup`: baut das Image und entpackt das Spiel mit innoextract nach `<oracle_dir>/game/app`, wo es im Container nur gelesen wird.

Ohne `Settings.cfg` läuft das Spiel mit seinen Vorgaben und zeichnet in 16 Bit (die Bilder von `slice1a` haben 32 Stufen in Rot und Blau, 64 in Grün). Mit `-Settings .local/game/__support/app/Settings.cfg` läuft es wie die GOG-Installation: 32 Bit, `DETAILLEVEL` 2. Der Vergleich der ersten Spielszene nimmt diesen Lauf:

`pwsh -File tools/oracle.ps1 -Scenario tools/oracle/scenarios/s6.txt -Name s6-gog -Settings .local/game/__support/app/Settings.cfg`

Er legt `p06-traum`, `p09-kapelle`, `p10-ruhe`, `p11-gelaufen` und `p12-draussen` ab; `sacred_test` prüft `p09-kapelle` (`scene_chapel_vs_oracle`).

**Gang messen** (07.12.2026, S8): `tools/oracle/scenarios/s8-live.txt` bringt das Spiel in die Kapelle und lässt es stehen (das Intro läuft ganz, ein Überspringen ließ den Film unter Wine hängen). Dann fährt `tools/oracle/walk.pl` Klicks, gehaltene Taste und Umschalt und protokolliert Held, Novizin, Wegpunkte, Kamera und Zellbytes in einem Prozess mit einer Uhr: `docker exec --privileged -u 0 -e DISPLAY=:1 sg-oracle perl /out/walk.pl /out/<befehle>.txt /out/<protokoll>.txt` (Skript vorher nach `~/<oracle_dir>/runs/<name>/` kopieren). Gegenstück in der Engine: `tools/play/s8-laufen.txt` mit dem Befehl `trace`.

**Speicher lesen** (06.12.2026): bei einem stehenden Lauf (`live`) liest `docker exec --privileged -u 0 sg-oracle perl <skript> <pid>` aus `/proc/<pid>/mem`; ohne `--privileged` verweigert der Kern den Zugriff. Gefunden: Weltansicht über ihre vtable `0x8920F8` (Punkt `+0x14`, `+0x18`), Objekte über ihre Lage (`+0x1C`, `+0x20`, Stockwerk `+0x2C`, Höhe `+0xF0`).

Ein Lauf: `pwsh -File tools/oracle.ps1 -Scenario tools/oracle/scenarios/slice1.txt`, Dauer rund 5 min (die Filme laufen ganz). Ergebnis: `pNN-*.png` und `log.txt` (Millisekunden seit dem Start von `Sacred.exe` je Befehl).

Mit `wsl:` kopiert `-Setup` das schon entpackte Spiel aus `.local/game` in die Distribution statt den Installer zu entpacken. Szenarien dürfen Windows-Zeilenenden haben. Für Erkundung von Hand: Szenario `menu-live.txt` bleibt im Hauptmenü stehen, weiter mit `wsl -d <Distribution> --exec docker exec -e DISPLAY=:1 sg-oracle xdotool ...` und `import -window root`.

## Was Wine braucht (belegt am 06.12.2026)

- **Virtueller Desktop.** Ohne `explorer /desktop=sacred,1024x768` scheitert der Moduswechsel des Spiels (`NtUserChangeDisplaySettings ... returned -2`), und `Sacred.exe` meldet "initApp() Error initializing DirectX". Mit virtuellem Desktop läuft DirectDraw 7 mit Direct3D 7 über wined3d und Mesa (Software) in Xvfb.
- **Schreibbare Spieldateien.** Sacred öffnet beim Start eines neuen Spiels `World/sectors.wldx` (64 MB) und `bin/TYPE_NPC_<Klasse>/DefPos.bin` mit `GENERIC_WRITE` (gemessen mit `WINEDEBUG=trace+file`). Liegen sie schreibgeschützt da, scheitert das Öffnen ohne Meldung, die Sektoren bleiben leer, und im Ladeschritt "Scripts" schreibt `0x49354A` (`or byte [eax+0x1e], 0x80`) an `0xFB5E`: `0x634C50` sucht die Zelle eines Punkts aus der Tabelle bei `[edi+0x370]` und gibt den Datenzeiger des Sektors (`+0x6C`, hier 0) plus 32 x Zellnummer zurück, ohne zu prüfen, ob der Sektor geladen ist. `run.sh` kopiert deshalb alle Dateien unter 16 MB und `sectors.wldx` nach tmpfs und legt für die großen Archive Verweise an.
- Weitere Dateien, die das Original zum Schreiben öffnet: `DEBUG.LOG`, `ExpLog.LOG`, `GLOBAL.TXT`, `PAK/Models.tmp`, `Pak/Texture.TMP`. Sie entstehen im Container und gehen mit ihm weg.
- **Reihenfolge in Verzeichnissen.** Wine reicht die Reihenfolge des Linux-Dateisystems an `FindFirstFile` weiter, NTFS liefert sortiert. `run.sh` legt den Baum so auf tmpfs an, dass er sortiert gelesen wird. Dass Sacred davon abhängt, ist nicht belegt; es kostet nichts und kommt dem Original näher.
- **Tongerät für die Filme.** Ohne Tongerät legt DirectShow den Ton-Renderer nicht an (`CoCreateInstance` von CLSID_DSoundRender: `0x80040256`, VFW_E_NO_AUDIO_HARDWARE), und Sacred bricht jeden Film sofort ab. `run.sh` legt deshalb ein ALSA-Gerät vom Typ `null` an (verwirft allen Ton). Danach fehlte GStreamer noch der ASF-Demuxer ("missing a plug-in", `video/x-ms-asf`), der steckt in `gstreamer1.0-plugins-ugly`.
- Keine Original-DLL wird ersetzt oder gepatcht, `Sacred.exe` bleibt unverändert.

## Prüfpunkte (Szenario `slice1.txt`)

Seraphim, Feldzug Ancaria, Schwierigkeit Bronze, Name wie vorgegeben ("Seraphim"). Mauszeiger für Standbilder bei (1000, 600).

| Prüfpunkt | Eingabe davor | Was zu sehen ist | belegt für |
|---|---|---|---|
| `p01-start-000` bis `-054` | Programmstart, je Sekunde ein Bild (mit Aufnahme 1,0 bis 1,5 s Abstand) | 0 bis 12 s schwarz; ASCARON-Film von 12,5 bis 25 s; OEM-Film ("Strategy First") von 25 bis 33 s; kurz schwarz; Ladebild mit Elfe, Logo und Balken (Schritt "TypeManager") bei 34,8 s; Hauptmenü ab rund 36 s | S1 |
| `p02-menu` | 5 s warten (bei rund 75 s) | Hauptmenü der Addon-Ansicht: Ancaria Campaign, Underworld Campaign, Multiplayer, Options, Load Game, Extras, Quit; Version "2.28 ASE" unten rechts | S2 |
| `p03-heldenwahl` | Klick (512, 288) "Ancaria Campaign" | Heldenwahl direkt (kein Zwischenmenü "neues Spiel/laden"): acht Figuren auf Felsen, alle dunkel, Kasten mit "Import", "Back", "Start Game" (aus) | S3, S4 |
| `p04-seraphim` | Klick (215, 380) auf die Seraphim | Seraphim hell und animiert, Kasten mit Namensfeld "Seraphim", Schwierigkeit "Bronze" mit Pfeilen, "Start Game" an | S4 |
| `p05-laden-000` bis `-009` | Klick (600, 714) "Start Game", alle 0,5 s | Ladebild mit Schrittnamen (u. a. "Scripts") | S5 |
| `p05-intro-000` bis `-014` | alle 10 s | Intro (143 s), mit Balken oben und unten | S5 |
| `p06-traum` | 25 s warten (bei rund 270 s) | erste Spielszene: Seraphim in der Kapelle, Fenster "The Dream..." mit "OK" und "Skip Tutorial", HUD | S6 |
| `p07-tipp` | Klick (370, 625) "OK" | Tipp-Fenster "Welcome to Ancaria!" mit "OK" und "No more Tips" | S6 |
| `p08-erste-schritte` | Klick (350, 462) "OK" | Tipp-Fenster "Introduction - First Steps" mit Bildern von Truhe und Figur, "?!" über der Figur unten links | S6 |
| `p09-kapelle` | Klick (350, 448) "OK" | Kapelle ohne Fenster | S6 |

## Reproduzierbarkeit

Zwei Läufe hintereinander (`slice1a`, `slice1b`), verglichen mit `tools/oracle_compare.py`:

| Prüfpunkte | abweichende Pixel | mittlere Abweichung |
|---|---|---|
| `p02-menu` (2 Masken) | 0,00 % | 0,00 |
| `p03-heldenwahl`, `p04-seraphim` (je 1 Maske) | 0,33 %, 0,15 % | 0,31, 0,08 |
| `p05-laden-000` bis `-009` | 0,00 bis 0,96 % | 0,00 bis 0,38 |
| `p06-traum` bis `p09-kapelle` | 0,01 bis 0,05 % | 0,01 bis 0,03 |

`tools/oracle_compare.py` endet mit Exitcode 0. Ohne Masken lagen Menü und Heldenwahl bei 1,3 bis 3,4 %: das Pulsieren im Kreis des Hauptmenüs und das Wasser unten laufen nach der Uhr; die Leerlaufbewegung der Figuren bleibt unter 0,3 % und braucht keine Maske. Serienbilder (`p01-start-*`, `p05-intro-*`) werden nur angezeigt: In den Filmen liegen zwei Läufe um Bruchteile einer Sekunde auseinander (bis 50 % im Intro, 3 bis 4 % im OEM-Film); verglichen werden dort die Zeitpunkte der Wechsel aus `log.txt`. Die Masken nehmen im Menü auch die Einträge selbst aus (sie liegen im Kreis); deren Bild prüft S2 eigens.

## Offen

- **Überspringen.** Filme fragen die Tasten mit `GetAsyncKeyState` einmal je Bild ab (`0x6A11DD`, `docs/module-video.md`); ein kurzer Druck per `xdotool key` oder `click` fällt dazwischen und wirkt nicht. Gehalten (`hold Escape 0.3`, `press x y 0.3`) wirkt er: Esc bricht ASCARON nach rund 1,3 s ab, ein Linksklick OEM sofort (Szenario `logo-skip.txt`, 06.12.2026). Das Intro wird ebenso übersprungen, sobald S5 es braucht; `slice1.txt` lässt es ganz laufen.
- **Grenze des Orakels.** Das Bild entsteht über wined3d und Mesa llvmpipe, nicht über einen Windows-Treiber. Filterung, Rundung beim Mischen und die Farbtiefe können vom Original auf echter Hardware abweichen. Wo ein Vergleich daran scheitert, wird das an der Exe geklärt und hier vermerkt.
- **Zustand aus dem Speicher.** Lage und Kamera am Start sind gelesen (oben) und werden von `scene_chapel_vs_oracle` geprüft; Werte und Inventar für S6 bis S10 fehlen noch.
- **Farbtiefe.** Xvfb läuft mit 24 Bit; das Spiel wählt ohne `Settings.cfg` 16 Bit, mit der GOG-Datei 32 Bit (belegt an den Farbstufen der Bilder, 06.12.2026).
- **Ton.** Das Tongerät im Container verwirft alles; Musik und Geräusche des Originals werden nicht aufgenommen. Möglich wäre ein ALSA-Gerät vom Typ `file`, das den Ton als WAV schreibt (für S2, Musik im Menü).

