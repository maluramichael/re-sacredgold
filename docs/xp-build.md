# Eigene Engine für Sacred Gold

Ziel (05.12.2026): eine eigenständige Engine in C++17 für Sacred Gold 2.28 (Sacred plus Underworld), die die Original-Spieldaten der GOG-Fassung liest. Kein Code aus `Sacred.exe`, keine Hooks, keine Original-DLLs (`granny.dll`, `mss32.dll`, `tincat2.dll`, `ijl15.dll` und die übrigen bleiben unbenutzt). Dazu ein Installer, ein moderner Auflösungsmodus (freie Auflösung, Breitbild, 4K) und Mod-Support. Läuft auf Windows XP SP3 und modernem Windows. Aufbau wie re-gruntz und re-silver.

## Wissensquellen

Klone unter `_extern/` (gitignored), flach geklont am 05.12.2026, nur gelesen, nichts ausgeführt, nichts kopiert. Weitere Quellen ohne Klon in `docs/quellen.md`.

| Quelle | Klon, Stand | Lizenz | Wofür |
|---|---|---|---|
| zarcsis/OpenSacred | `zarcsis-OpenSacred`, `a478bb4` | Apache-2.0 / MIT | `docs/02-data-formats.md` (alle Formate mit Zählungen), `docs/re/*.md` (Verhalten mit Adressen der GOG-Exe: Kampf, KI, Bewegung, Oberfläche, Skripte, Speichern) |
| openheilig/research | `openheilig-research`, `b487afc` | MIT laut README | `formats/` (PAK, Weltsektoren, Granny, global.res, balance.bin, Skript-Bytecode), `engine/combat-formulas.md` |
| openheilig/engine | `openheilig-engine`, `6c8cfaf` | MIT laut README | Godot-Nachbau, zweite Meinung zu Formaten und Regeln |
| Aytackydln/SacredEngineRemake | `Aytackydln-SacredEngineRemake`, `1397137` | MIT | `docs/game-file-formats.md`, C#-Strukturen |
| karolak6612/open-grn | `karolak6612-open-grn`, `7bd6969` | MIT | Granny 1.2b (Dateiaufbau, Sektionen, Typbaum) |
| kirides/sacred-bild | `kirides-sacred-bild`, `f71b420` | GPL-3.0 | `docs/RE_NOTES.md`, nur Wissen, kein Code |

Regel wie in re-gruntz: Formatwissen wird übernommen, Code nicht. Jede Formatannahme steht mit Herkunft im Kommentar, und was wir an den Dateien selbst geprüft haben, heißt "belegt". Wo die Quellen sich widersprechen oder schweigen, entscheidet die GOG-Exe in Ghidra 12.1.4 (nur lesen, Befund mit Adresse in `docs/`).

## Spieldaten

GOG-Installer `setup_sacred_gold_2.28_(17769).exe` plus `-1.bin` aus dem eigenen GOG-Konto, am 05.12.2026 mit `innoextract --language english` nach `.local/game` entpackt (2,6 GB, `serials.txt` ausgelassen). Die Dateilisten für Englisch und Deutsch sind gleich (390 Einträge), es gibt nur `scripts/us/global.res`. `Sacred.exe` md5 `b35c68aa71b2df1f99ba7e8232fb1013` (wie `docs/exe.md`).

| Ort | Inhalt |
|---|---|
| `PAK/` | `texture.pak` (860 MB, TEX), `models.pak` (434 MB, MDL, Granny), `sound.pak` (392 MB, SND), `tiles.pak`, `mixed.pak`, `Items.pak`, `Creature.pak`, `Weapon.pak`, `MOTIONS.PAK`, `sndProfiles.pak`, Zusatzarchive `*03.pak`, Ladebilder `*.bmp` |
| `World/` | `sectors.keyx`, `sectors.wldx` (64 MB), `Floor.PAK` (188 MB), `Static.PAK` (79 MB), `Triggers.PAK` |
| `bin/` | Tabellen (`Balance.bin`, `World.bin`, `sets.bin` ...) und Skript-Bytecode in 20 Verzeichnissen (`NetScript`, `TYPE_NPC_*`, `Addon/...`) |
| `scripts/us/global.res` | Texte (UTF-16LE) |
| `Templates/Hero0*.ptx` | Heldenvorlagen |
| `movie/*.wmv`, `mp3/*.mp3`, `font/*.TTF` | Filme (WMV3), Musik, Schriften |

## Technik

- C++17, CMake, Visual Studio 2022 mit Toolset v141_xp, Win32, statische Runtime, Windows SDK 7.1A, Mindestversion 5.01, `/LARGEADDRESSAWARE`. Bauen: `uv run --no-project python -I tools/build.py`.
- Archive per `RandomAccessFile` (ReadFile an einer Stelle) statt Einblenden: `texture.pak`, `models.pak`, `sound.pak` und `Floor.PAK` sind zusammen 1,9 GB und passen nicht gleichzeitig in den Adressraum eines 32-Bit-Prozesses.
- Entpacken: Inflate nach RFC 1950/1951 aus anvil (`re/inflate.h`) mit Nachschlagetabelle für Codes bis 9 Bit. Alle 25.538 Texturen (1,6 Milliarden Texel) entpacken in 15 s.
- Grafik: Sacred zeichnet Gelände und Objekte in fester Schrägansicht, Figuren sind Granny-Modelle. Renderer Direct3D 9 (auf XP ab DirectX 9.0c vorhanden, kann 4K und beliebige Auflösungen), mit Software-Rasterizer und GDI-Ausgabe als Rückfall und für Bildaufnahmen in den Tests. Bis der D3D9-Pfad steht, zeichnet die Engine in ein 32-Bit-`Image` und gibt es per GDI aus.
- Ton: DirectSound 8 mit eigenem Mischer wie re-gruntz. `sound.pak` enthält 3.194 RIFF-WAV (PCM und IMA-ADPCM) und 3.404 MP3 ohne Container (belegt 05.12.2026: Flag 32 mit `RIFF`, Flag 33 mit MPEG-Sync `FF FB`, 73 davon beginnen mit Nullbytes; openheilig nennt Ogg Vorbis, das stimmt für die GOG-Fassung nicht). MP3 über den ACM-Codec von Windows (`msacm32`, MPEG Layer-3 ist auf XP und neueren Windows dabei), kein Miles.
- Filme: WMV3 über DirectShow (auf XP mit Windows Media Player 9 oder neuer vorhanden), sonst übersprungen.
- Keine API ab Vista, keine neueren CRT-DLLs. Prüfen mit `dumpbin /imports`.

### Aufbau

Abhängigkeiten nur von oben nach unten: `app` → `game`, `ui`, `audio`, `world` → `gfx`, `platform` → `assets` → `core`. `assets` kennt kein Grafik-API, `game` braucht keine Windows-Header (ohne Fenster testbar).

| Ort | Inhalt |
|---|---|
| `engine/core/` | `bytes.h` (ByteView, ByteReader aus anvil), `file.h` (kurze Namen für anvils `re/file.h`, darunter `RandomAccessFile`), `open_file.h` (`fopen` und UTF-16 für UTF-8-Pfade), `image` (32-Bit-Bild, Mischen, BMP), `image_file` (TGA und PNG lesen/schreiben), `log.h` (anvil) |
| `engine/assets/` | `pak` (gemeinsamer Container), `texture` (TEX), `vfs` (Mod-Überlagerung) |
| `engine/mods/` | `mod_set`: Ladereihenfolge, `mod.ini`, lose Dateien für einzelne Einträge (Texturen, Modelle, Töne, Texte, Tabellenzeilen, NetScript-Funktionen), Konflikte (`docs/module-mods.md`, Anleitung `docs/mods.md`) |
| `engine/world/` | `sectors.keyx`/`.wldx`, `Floor.PAK`, `Static.PAK`, `tiles.pak`, `mixed.pak`, Zeichnen von Boden, Auflagen, Wasser, Sprites und Schatten in Schrägansicht (`docs/module-world.md`) |
| `engine/flow/` | Sitzung: Logos, Hauptmenü, Heldenwahl, Laden, Intro, Spiel, Esc-Menü; Testskript für reproduzierbare Läufe (`docs/module-flow.md`) |
| `engine/game/`, `engine/scene/` | Spielzustand ohne Fenster (Held, Laufen, Wegsuche, Begehbarkeit) und Darstellung der Welt über den Renderer mit Sektor- und Texturnachladen (`docs/module-game.md`) |
| `engine/interact/` | Klicken auf Kreaturen, Kisten und Türen, Kisten und Fässer mit Beute, Dialogfenster, Auslösebereiche und Teleports in Höhlen, Queststand (`docs/module-interact.md`) |
| `engine/model/` | MDL-Container, Granny 1.2b (Skelett, Netze, Materialien, Spuren), Animation, CPU-Skinning, eigener Rasterizer für die Prüfansicht (`docs/module-model.md`) |
| `engine/gamedata/` | `global.res` mit Hash, `Items.pak` mit Vererbung aus `Weapon.pak`, `Creature.pak`, `MOTIONS.PAK`, `sndProfiles.pak`, `Triggers.PAK`, `bin/*.bin`, Heldenvorlagen (`docs/module-gamedata.md`) |
| `engine/audio/` | `sound.pak`, WAV (PCM, IMA-ADPCM), MP3 über ACM, Software-Mischer, DirectSound 8, Musikstrom, Tonprofile (`docs/module-audio.md`) |
| `engine/gfx/` | Renderer-Schnittstelle mit Direct3D 9 (dynamisch geladen) und GDI/Software-Rückfall, Fenster/randlos/exklusiv zur Laufzeit, Oberflächenskalierung von 1024x768 (`docs/module-gfx.md`) |
| `engine/script/` | NetScript: alle 20 Skriptbäume (FunkCode, StartCode, QuestCode, Vectoren, DefPos), Disassembler, Interpreter-Kern mit Host-Schnittstelle (`docs/module-script.md`) |
| `engine/video/` | Filme (ASF/WMV3) über DirectShow mit eigenem Sample-Grabber-Header, Ausgabe über den Renderer, Abfolge wie im Original (`docs/module-video.md`) |
| `engine/ui/` | TTF-Schriften über GDI-Glyphen, Bausteine mit Originalgrafiken, Hauptmenü, Heldenwahl, Ladebildschirm, Optionen mit `sacred.ini`, Abspann (`docs/module-ui.md`) |
| `engine/hud/` | Spieloberfläche über der Welt: Leiste, Bildnis mit Lebensring, Inventar, Ausrüstung, Statistik, Tooltips, Mauszeiger, Gegenstandsbilder aus den Modellen; Zustand des Helden in `engine/game/hero_inventory`, `hero_character` (`docs/module-hud.md`) |
| `engine/rules/` | Spielregeln ohne Grafik in `sacred::rules`: Charakterwerte, Stufen, Kampf (Treffer, Schaden, Widerstände), Erfahrung, Beute, Handel, Inventar-Raster, Zufall wie das Original (`docs/module-rules.md`) |
| `engine/platform/` | `window` (Win32-Fenster, Tasten, Maus, Fenstermodi, Alt+Enter) |
| `app/` | `sacred.exe`: Optionen `-data`, `-mods`, `-res`, `-quit`, `-shot`, `-shot-at`, `-preview <name>`. Prüfansichten der Pakete als `app/preview_<modul>.cpp`, registriert mit `SACRED_PREVIEW` (`app/preview.h`), z. B. `-preview textures -gallery 8000` |
| `launcher/` | `re-sacredgold-launcher.exe` (Meilensteine 15 und 16, `docs/launcher.md`): auf dem Launcher aus anvil, hier nur Titelbild, Einstellungen und Schalter, `sacred.ini` wie die Engine sie liest, Kommandozeile, Konflikte über `ModSet` |
| `setup/` | `re-sacredgold-setup.exe` (Meilenstein 16, `docs/installer.md`): findet die Installation, prüft Hashes, installiert Engine und Launcher pro Benutzer |
| `symbols.txt` | belegte Adressen der GOG-Exe (`Name 0xADRESSE f|l`), nur selbst in Ghidra gelesene |
| `tests/` | `sacred_test.exe <spielverzeichnis> [filter]`: `test_core` (ohne Spieldaten), `test_assets` (alle Leser gegen alle Dateien), `test_world`, `test_game`, `test_model`, `test_gamedata`, `test_audio`, `test_gfx`, `test_script`, `test_video`, `test_ui`, `test_hud`, `test_setup`, `test_mods`, `test_launcher` |

## Meilensteine

Jeder Meilenstein endet mit Bildern unter dem Bilderordner und, sobald der XP-Testrechner verfügbar ist, einem Lauf dort.

| Nr | Inhalt | Fertig, wenn |
|---|---|---|
| 1 | Archive und Texturen: PAK-Container, TEX (ARGB4444 zlib, A8R8G8B8), Dateisystem mit Mod-Überlagerung, Testrahmen gegen echte Dateien | alle 25.538 Texturen lesbar, Prüfansicht zeigt sie |
| 2 | Welt: `sectors.keyx`/`.wldx`, `Floor.PAK`, `Static.PAK`, `tiles.pak`, `mixed.pak`; Gelände und statische Objekte eines Sektors zeichnen | Startgebiet (Seraphim) als Standbild, Kamera scrollt |
| 3 | Renderer: Direct3D 9 mit Rückfall, Kamera in Schrägansicht, Sektoren nachladen, freie Auflösung | ganze Welt durchscrollbar, 60 Bilder/s in 1080p |
| 4 | Granny-Modelle und Animationen: MDL-Container, GRN 1.2b (Skelett, Netze, Materialien, Kurven), Skinning | Held und Kreaturen stehen animiert in der Welt |
| 5 | Spieldaten: `global.res`, `Items.pak`, `Creature.pak`, `Weapon.pak`, `MOTIONS.PAK`, `bin/*.bin`, Heldenvorlagen | alle Tabellen lesbar, Texte nach Kennung |
| 6 | Held steuern: Laufen per Maus, Wegsuche, Kollision mit Statics, Kamera folgt | Seraphim läuft durchs Startgebiet |
| 7 | Kampf und Items: Formeln (OpenSacred `docs/re/fight.md`, openheilig `combat-formulas.md`), Beute, Inventar, Ausrüstung | erster Gegner besiegt, Beute aufgehoben |
| 8 | Kreaturen und NPCs: Spawning, KI, Gespräche | Gegner greifen an, Händler handelt |
| 9 | Quests und Skripte: NetScript-Bytecode (`FunkCode.bin` und Verwandte) | erste Quest annehmbar und lösbar |
| 10 | Oberfläche und Menü: Hauptmenü (GUI_OPTION-Kacheln), Heldenwahl, Leiste, Inventar, Questbuch, Karten, TTF-Schriften | vom Menü ins Spiel und zurück |
| 11 | Ton und Musik: WAV/IMA-ADPCM, MP3 über ACM, Tonprofile, Musik | Schritte, Kampf, Musik im Startgebiet |
| 12 | Filme: Intro und Akt-Filme über DirectShow | Logo-Folge vor dem Menü, Intro beim neuen Spiel wie im Original |
| 13 | Speichern und Laden: eigenes Format, Heldenvorlagen als Start | Spielstand übersteht Neustart |
| 14 | Moderner Auflösungsmodus: freie Auflösung, Breitbild, 4K, Oberfläche sauber skaliert, Fenster/Vollbild umschaltbar, im Optionsmenü einstellbar (Vorbild re-silver Meilenstein 9) | 3840x2160 und 2560x1080 sauber, Umschalten ohne Neustart |
| 15 | Mod-Support: Mod-Ordner mit Ladereihenfolge überlagern Dateien, Texturen, Modelle, Tabellen und Texte auch einzeln nach Namen (`docs/mods.md`); Skriptsprache für Mods entscheidet sich nach Meilenstein 9 | Beispiel-Mod ersetzt eine Textur und einen Text |
| 16 | Installer wie re-silver: findet die GOG-Installation (Registry, Pfad wählbar), prüft Hashes, meldet unbekannte Fassungen, installiert pro Benutzer ohne Adminrechte, keine Spieldateien im Paket | Setup installiert auf XP und Windows 11 |
| 17 | Mehrspieler (ganz am Ende) | zwei Engines spielen zusammen |

## Stand

| Nr | Stand |
|---|---|
| 1 | Texturen erledigt (05.12.2026): `sacred_test.exe` liest alle 15 PAK-Köpfe mit erwarteter Kennung, Version und Anzahl, entpackt alle 25.538 Texturen aus `texture.pak` und `texture03.pak` (25.309 Format 4, 227 Format 6, 2 leer) in 15 s. Prüfansicht `sacred.exe -preview textures -gallery <n>`, Bilder `m1-texturen-galerie.png`, `m1-texturen-kreaturen.png`, `m1-texturen-mix-atlanten.png`. Offen: `tiles.pak`, `mixed.pak` (gehören zu Meilenstein 2) |
| 2 | erledigt (05.12.2026): alle 6.050 Sektoren, 6.713.135 Bodenauflagen und 1.038.014 Statics über ihre Zellketten erreicht, 90.132 Kacheln, 16.255 Sprites. Startgebiet des Seraphim, Hafen, Sandmeer, Lava gezeichnet (`-preview world`, Bilder `m2-welt-*.png`), Software rund 16 Bilder/s in 720p. Offen: auf den D3D9-Renderer setzen, Nacht und Licht, zweite Wasserlage, Innenräume |
| 3 | erledigt (05.12.2026): Renderer D3D9 mit GDI-Rückfall (pixelgleich), Welt über den Renderer mit 370 bis 490 Bildern/s in 1080p und 330 bis 474 in 4K (Zoom 2), Sektoren und Texturen im Hintergrund nachgeladen, Bild gleich der Software-Darstellung (0,04 % Abweichung). Offen: echter Geräteverlust getestet |
| 4 | Modelle lesbar und in der Prüfansicht animiert (05.12.2026): alle 4.993 Granny-Dateien in 1,5 s, Zählungen wie OpenSacred, `-preview model`, Bilder `m4-modell-*.png`. Offen: Einbau in die Welt, Animationsmischer, eingebettete Bink-Texturen (26 Modelle) |
| 5 | erledigt (05.12.2026): alle Tabellen und 23.123 Texte lesbar in 0,1 s, Hashformel am Datensatz belegt, Vererbung der Waffentypen (19.783 belegte Typen), 8 Heldenvorlagen; Übersicht `sacred_test.exe <spiel> gamedata_overview`. Offen: Kennungskorrektur beim Vererben in Ghidra prüfen, Handkorrekturen des Clients an Item-Sätzen |
| 6 | begonnen (05.12.2026): Seraphim (Hero01.ptx) an der Startzelle des Startskripts (3236, 2511, in der Kapelle), Laufen per Linksklick mit A*-Wegsuche, Tempo 297 Einheiten/s (OpenSacred misst 294), Kamera folgt, Verdeckung durch Statics, `-preview game`. Offen: Modellschatten, Ausblenden der Bäume, Überblenden der Animationen, Türen als Skriptobjekte, Stockwerke an zweistöckigen Häusern prüfen |
| 6+9 | (05.12.2026) `sacred.exe` führt vom Menü ins Spiel, alle acht Klassen in beiden Feldzügen an ihrer Startzelle; der Skript-Host setzt Kreaturen und Objekte (Seraphim: 464 und 2.005 aus dem Startskript, mit Sektorfunktionen 589 und 2.014), Kreaturen laufen umher, 33 von 113 Skript-Befehlsarten mit Wirkung (58 % der Datensätze). Offen: Kampf im Spiel, Dialoge, Questbuch, Türen |
| 7 | Regeln stehen (05.12.2026): 113 Prüfungen gegen Werte aus den Quellen (Startwerte der Helden, Stufenkurve, Kreaturen, Trefferchance, Schaden, Erfahrung, Preise, Beute), Kennungskorrektur beim Laden der Items an der Exe geklärt (0x4257A0, 0x429950, 0x434100). Offen: Einbau ins Spiel (Schnittstelle in der Doku), Unikate, Sets, Runen, Schmied |
| 9 | Grundlage steht (05.12.2026): 2.203.278 Datensätze in 113 Typen ohne Rest gelesen, Zählungen wie OpenSacred, Vectoren konsistent, Interpreter führt alle Funktionsblöcke dreier Bäume ohne unbekannten Typ aus (Startskript des Seraphim setzt 464 Kreaturen, 2.005 Objekte, Startzelle 3236,2511). Offen: Host füllen (rund 90 Welt-Typen), Zeitgeber, Speichern des Zustands |
| 10 | erster Teil (05.12.2026): Hauptmenü Sacred und Underworld, Heldenwahl mit acht animierten Klassen, Ladebildschirm, Optionen (Auflösung, Fenstermodus, VSync, UI-Maßstab, Musik) ohne Neustart, Abspann; Klickpunkte treffen in 1024x768, 1080p, 4K und 21:9 dieselben Knöpfe (`-preview menu`, Bilder `m10-ui-*.png`). Zweiter Teil (05.12.2026, `docs/module-hud.md`): Leiste, Bildnis mit Lebensring und Erfahrung, Inventar mit Ziehen und Ablegen, Ausrüstung je Klasse mit Anforderungen, Statistikfenster mit Werten aus `engine/rules`, Tooltips, Mauszeiger des Spiels, Tasten I, C, Esc, Leertaste, in allen Auflösungen verankert (Bilder `hud-*.png`). Offen: Namenseingabe, Laden, Questbuch, Karten, Kampfkünste-Seite |
| 11 | technisch erledigt (05.12.2026): alle 6.598 Einträge erkannt, 3.194 WAV dekodiert, MP3 über ACM (Stichproben), Musik gestreamt in Schleife, 175 Tonprofile, DirectSound ohne Aussetzer, `-preview audio`. Offen: Hörprobe, Musiklogik des Spiels, `SoundProfile` (audio) und `SoundProfileRecord` (gamedata) lesen dieselbe Datei doppelt |
| 12 | erledigt bis auf XP-Abnahme (05.12.2026): alle 10 Filme mit Ton, Spulen bildgenau gegen ffmpeg, überspringbar, `-preview movie`. Startfolge wie im Original an der Exe belegt: beim Programmstart nur ASCARON und OEM, das Intro erst beim neuen Spiel (entschieden am 05.12.2026). Offen: Balken bei Breitbild ausschneiden, XP-Testrechner mit WMP 9/10/11 |
| 15 | erledigt (05.12.2026): lose Dateien ersetzen einzelne Einträge (Texturen als PNG/TGA mit eigenen Lesern, Modelle, Töne, Texte, Zeilen von Items/Weapon/Creature nach Feldnamen), NetScript-Funktionen nach Namen über einen eigenen Assembler (alle 18.768 Funktionen von `bin/NetScript` bytegleich zurückübersetzt), `mod.ini` mit Mindestversion, Konflikte im Log, `-preview mods`; Beispiel-Mod `mods-example/` ersetzt den Himmel des Hauptmenüs, einen Menütext und die Werte der Startwaffe der Seraphim (Bild `mod-example.jpg`). Launcher mit Mod-Manager (05.12.2026, `docs/launcher.md`, Bild `launcher.jpg`): Mods ein/aus und ordnen, Konflikte aller Arten samt NetScript-Funktionen über den Code der Engine, zu hohe `min_engine` markiert, Installieren aus .zip mit eigenem ZIP-Leser und Pfadschutz, Anzeige in `sacred.ini`, 5 Testfälle `launcher_*`. Offen: Anzeige im Optionsmenü (Paket ui), neue Archiveinträge, Heldenvorlagen, Lua (`docs/module-mods.md`), Mod-Sammlungen in einer .zip |
| 16 | erledigt bis auf XP-Abnahme (05.12.2026): `re-sacredgold-setup.exe` aus re-silver übernommen und angepasst, erkennt GOG 2.28 per SHA256, still installiert, gestartet und deinstalliert auf dem Entwicklungsrechner (`docs/installer.md`). Bringt seit 05.12.2026 den Launcher mit, Startmenü und Desktop zeigen auf ihn, "re-sacredgold (direct)" startet die Engine. Offen: Lauf auf dem XP-Testrechner, Fenster von Hand |

## Automatischer Build

`.github/workflows/build.yml` (Vorlage re-playbook `templates/`, Handbuch Abschnitt 13): windows-2022, installiert v141_xp und das Windows SDK 7.1A über den VS-Installer nach, ruft `tools/build_setup.py` und lädt `re-sacredgold-setup.exe` und `test-results.json` als Artefakte hoch; ein Tag `v*` legt ein Release mit dem Setup an (`tools/release.py` setzt das Tag auf master). `tools/build_setup.py` baut mit `tools/build.py --no-test --version` und lässt `sacred_test.exe` gegen den leeren Ordner `.local/no-game` laufen. Fälle mit `SACRED_TEST_DATA` (`tests/check.h`) brauchen Spieldaten und werden dort übersprungen, in `test-results.json` unter `skipped` statt `cases`. Stand 05.12.2026: 73 Fälle brauchen Spieldaten, ohne sie besteht der Rest mit 0 Fehlern. Der Workflow läuft auf GitHub erst nach dem Umstieg des Repos auf die normale History; bis dahin geht nichts nach GitHub.

Neue Testfälle, die etwas aus `.local/game` lesen, mit `SACRED_TEST_DATA` anlegen; prüfen mit `sacred_test.exe .local/no-game`.

## Fortschritt

`tools/progress.py` (Vorlage des Playbooks, Handbuch 16) misst, welche der Spielfunktionen aus `progress/features.txt` einen bestandenen Test haben, und den Anteil der Skript-Datensätze mit Wirkung (Testfall `progress_script_host`); `script_types` und `autopilot_step` zeigt eine kleine Erweiterung im Skript (`sacred_lines`); diese drei Zahlen stehen nur in `docs/progress.md`. Die Ausgaben (Chart `docs/progress.svg` und `docs/progress-dark.svg`, Übersicht `docs/progress.md`, Statusblock im README unter "What you get") entstehen nur aus eingecheckten Dateien: `progress/features.txt`, `progress/results.json` (bestandene Fälle und Fortschrittszahlen des letzten vollen Laufs) und `progress/verlauf.csv`. Also keine Uhr, kein Testlauf beim Schreiben, gleiche Eingaben ergeben dieselben Bytes, auch mit CRLF-Checkout.

- `uv run --no-project python -I tools/progress.py --record`: letzten vollen Lauf (`.local/bin/test-results.json`, ohne übersprungene Fälle) übernehmen, Verlaufszeile anhängen, Ausgaben schreiben. `--run` startet vorher `sacred_test.exe` im Hintergrundmodus, aus einem Worktree mit den Spieldaten des Hauptarbeitsbaums.
- `python -I tools/progress.py --check`: schreibt nichts, Exit 1, wenn Ausgaben veraltet sind. Läuft im Pre-Push-Hook (der `--record` und das Neuschreiben vorher macht und den Push bei Änderungen anhält) und in der CI (Schritt vor dem Bau, ohne uv).
- Die Spalten `extra` und `extra_gesamt` in `verlauf.csv` sind die Skript-Datensätze (früher `skript`).

## Parallele Arbeit

Wie bei re-gruntz und re-silver: ab dem Gerüst arbeiten Agenten in eigenen Worktrees (`.claude/worktrees/`, gitignored) an getrennten Modulen, ein Integrations-Agent führt zusammen. Regeln für alle Pakete:

- Neues Modul in eigenem Ordner unter `engine/` (Glob in `engine/CMakeLists.txt`, keine gemeinsame Dateiliste), Tests als eigene `tests/test_<modul>.cpp`.
- Bestehende Dateien nur ändern, wo es nicht anders geht, und das in der Moduldoku `docs/module-<modul>.md` unter "Integration" nennen.
- `tools/build.py` findet die Spieldaten aus Worktrees über den Hauptarbeitsbaum.
- Belegt und vermutet getrennt, Herkunft jeder Formatannahme im Kommentar, keine Zeile fremden Codes.
