# Modul video: Filme (Meilenstein 12)

Stand 05.12.2026, geprüft an der GOG-Fassung 2.28 (`.local/game/movie/`) und der GOG-`Sacred.exe` (md5 `b35c68aa71b2df1f99ba7e8232fb1013`). Die zehn Filme laufen über DirectShow im Fenster, skaliert mit Seitenverhältnis, mit Ton, überspringbar. Code: `engine/video/`, Prüfansicht `app/preview_video.cpp`, Tests `tests/test_video.cpp`. macOS spielt dieselben Filme über die FFmpeg-Bibliotheken (`docs/macos.md`, "Filme").

"Belegt" heißt: an den Dateien, an der Exe oder am laufenden Graphen selbst geprüft. "Vermutet" heißt: Deutung oder Wissen ohne eigene Gegenprobe. "Laut OpenSacred" heißt: aus `_extern/zarcsis-OpenSacred/docs/re/movies.md` und `docs/02-data-formats.md` §10.3, nicht selbst nachgelesen.

## Befund der Dateien

Belegt mit ffprobe 7.1.1 (nur zur Untersuchung, nicht zur Laufzeit) am 05.12.2026. Alle zehn Dateien beginnen mit der ASF-Kopfkennung `30 26 B2 75 8E 66 CF 11 A6 D9 00 AA 00 62 CE 6C`, Container ASF. Video in allen zehn: WMV3 (Windows Media Video 9), Profil Main, 640x480, YUV 4:2:0, Kennung `DeviceConformanceTemplate = MP@ML`, `WMFSDKNeeded = 0.0.0.0000`. Ton immer Stereo.

| Datei | Bytes | Dauer s | Bilder/s | Videopakete | Schlüsselbilder | Ton | Abtastrate | Kodiert mit | Titel im Kopf |
|---|---|---|---|---|---|---|---|---|---|
| `ascaron.wmv` | 1.307.084 | 13,080 | 25 | 327 | 20 | WMA 2 (0x0161), 96 kbit/s | 44.100 | WMFSDK 9.00.00.2980 | |
| `oem.wmv` | 1.685.693 | 8,033 | 30 | 240 | 3 | WMA 2, 160 kbit/s | 44.100 | WMFSDK 11.0.5721.5145, Windows Movie Maker 2.0 | |
| `Intro.wmv` | 26.227.832 | 143,260 | 25 | 3.570 | 50 | WMA 2, 128 kbit/s | 44.100 | WMFSDK 9 | Sacred Intro |
| `act1.wmv` | 2.603.058 | 13,879 | 25 | 341 | 8 | WMA 2, 128 kbit/s | 44.100 | WMFSDK 9 | Sacred Act 1 |
| `act2.wmv` | 4.115.072 | 23,640 | 25 | 573 | 1 | WMA Pro (0x0162), 192 kbit/s | 44.100 | WMFSDK 9 | |
| `act3.wmv` | 6.691.090 | 26,600 | 25 | 642 | 3 | WMA Pro, 192 kbit/s | 44.100 | WMFSDK 9 | |
| `act4.wmv` | 5.739.096 | 27,280 | 25 | 682 | 4 | WMA Pro, 192 kbit/s | 44.100 | WMFSDK 9 | |
| `Extro.wmv` | 33.315.652 | 113,940 | 25 | 2.465 | 122 | WMA 2, 128 kbit/s | 44.100 | WMFSDK 9 | Sacred Extro |
| `introuw.wmv` | 21.198.368 | 69,800 | 25 | 1.708 | 58 | WMA Pro, VBR | 48.000 | WMFSDK 10.00.00.3646 | |
| `extrouw.wmv` | 10.413.223 | 34,279 | 25 | 853 | 22 | WMA Pro, VBR | 48.000 | WMFSDK 10.00.00.3646 | |

Das deckt sich mit OpenSacred (`docs/02-data-formats.md` §10.3: WMV3 640x480, 25 Bilder/s, `oem.wmv` 30; WMA 2 in Intro, Extro, act1, ascaron, oem, WMA Pro in act2 bis 4 und den Underworld-Filmen). Selbst ergänzt:

- **Bilder fehlen in einigen Dateien.** Bei 25 Bildern/s hätten `act2.wmv` 591, `Extro.wmv` 2.849 und `introuw.wmv` 1.745 Bilder, die Dateien haben 573, 2.465 und 1.708 Pakete (ffprobe meldet dort auch keine mittlere Bildrate). `act2.wmv` springt vom ersten Bild bei 0,00 s auf das zweite bei 0,76 s (Zeitstempel der Pakete). Der Kodierer hat unveränderte Bilder ausgelassen; ein Abspieler zeigt das letzte Bild weiter. Der Test `video_realtime` nimmt deshalb Dateien mit allen 75 Bildern in den ersten 3 s (`ascaron.wmv`, `act3.wmv`).
- **Schwarze Balken im Bild.** Gemessen an Einzelbildern (Zeilen mit Helligkeit unter 24 an den Rändern): Intro, Extro, act1 bis act4 und ascaron haben oben und unten je 60 Zeilen Schwarz (Bild 640x360, 16:9 im 4:3-Rahmen), introuw und extrouw je 89 bis 90 (Bild etwa 640x300, rund 2,1:1), `oem.wmv` nutzt die volle Fläche. Auf Breitbild bleibt so ein schwarzer Rand ringsum (Bilder unten); Ausschneiden ist ein offener Punkt.
- `act2.wmv` hat nur ein Schlüsselbild (bei 0 s): Spulen dekodiert dort immer vom Anfang, für 5 s in Bruchteilen einer Sekunde.

md5 der Dateien: ascaron `bbe67a5b275069a2a1da96345b73eb2d`, oem `d67bc72cc0d6207d6f0976b6eb006aeb`, Intro `11356506f963d09434d8212d534103f3`, act1 `db81298156bff22235c43ec4d5e38711`, act2 `003e962ee2ecac3ff130b99b9454d9e3`, act3 `edccdd772a6e802d76f8442fa6a0014c`, act4 `6d20d365075d4911d6467487de42914b`, Extro `630790f1592a30ce47390e06de5820d8`, introuw `eb632f4efad24be712390ca1330f0cc5`, extrouw `a6ea12acb17101c4f6092c2cbc7b75e8`. Laut OpenSacred unterscheidet sich die Steam-Fassung in `movie/oem.wmv`.

## Abfolge im Original

Belegt an der GOG-Exe (Disassemblierung mit capstone über die Abschnittstabelle der Exe, 05.12.2026; Ghidra-Projekt war in diesem Worktree nicht angelegt):

| Adresse | Befund |
|---|---|
| `0x9DFED0` | Tabelle mit 13 Zeigern auf Pfade: Eintrag 0 `.\MOVIE\OEM.WMV`, 1 `INTRO.WMV`, 2 `EXTRO.WMV`, 3 bis 10 `act1.WMV` bis `act8.WMV`, 11 `INTROUW.WMV`, 12 `EXTROUW.WMV` |
| `0x9DFDC8` | Zeiger auf `.\MOVIE\ASCARON.WMV`; `0x9DFDCC` Puffer mit `.\MOVIE\PUBLISHER.WMV`, `0x9E0084` `.\MOVIE\Take2.WMV` |
| `0x6A1660` | Holt das Abspielobjekt: legt beim ersten Aufruf 12 Bytes an (`0x849842` mit 0xC) und merkt es in `0x17E9FC8` |
| `0x6A16E0` | Spielt nach Nummer (Argument auf dem Stapel). Bricht ab, wenn Bit `0x100` der Flags gesetzt ist; setzt Bit 2 und im Spielzustand `0x182EE38` Bit `0x20000`; wartet 500 ms (`push 0x1F4`, `call [0x89023C]` = `Sleep`, `0x6A170E`). Kopiert `Take2.WMV` über `PUBLISHER.WMV`, wenn `_access(Take2, 4)` gelingt (`0x6A1756`). Dann Sprung über die Tabelle `0x6A1F48` für die Nummern 1 bis 13 |
| `0x6A1F48` | Sprungtabelle: Nummer n nimmt Eintrag n von `0x9DFED0`, außer 11 (`0x6A1EC4`, schreibt erst `0x81AA90`, dann Eintrag 12 = EXTROUW) und 12 (`0x6A1EA6`, Eintrag 11 = INTROUW); 2 ruft vorher `0x81A840`. 13 (`0x6A17A7`) spielt ASCARON, dann PUBLISHER/Take2, dann Eintrag 0 = OEM. Vor jedem Film `call 0x84BE21` mit (Pfad, 4) und Sprung am Film vorbei bei negativem Ergebnis: fehlende Dateien werden still übersprungen |
| `0x816D5E` | Programmstart: `push 0xD`, `0x6A1660`, `call 0x6A16E0`. Vor dem Hauptmenü läuft nur Nummer 13 (Logos) |
| `0x6A0D80` | Öffnet den Film: `CoCreateInstance` (`[0x89062C]`) mit `CLSID_AMMultiMediaStream` {49C47CE5-9BA4-11D0-8212-00C04FC32C45} (`0x89BE60`) und `IID_IAMMultiMediaStream` (`0x89BE70`), fügt `MSPID_PrimaryVideo` (`0x89BE40`) und `MSPID_PrimaryAudio` (`0x89BE30`) hinzu. GUIDs gegen `amstream.h`/`mmstream.h` des SDK 7.1A geprüft |
| `0x6A0EA0` | Abspielschleife: liest `COMPAT_VIDEO` (`0x6A0F23`), legt eine Fläche 1024x512 an (`0x6A106A`), fragt je Bild `GetAsyncKeyState` (`[0x8902B0]`) für 0x1B (Esc), 0x20 (Leertaste), 0x01 und 0x02 (linke, rechte Maustaste) ab (`0x6A11DD` bis `0x6A1206`) |

Damit stehen im Original diese Anlässe (Nummern und Dateien belegt, Aufrufer außer dem Start laut OpenSacred):

| Nr | Datei | Anlass |
|---|---|---|
| 13 | ASCARON, Take2 oder PUBLISHER (fehlen in GOG), OEM | Programmstart vor dem Hauptmenü (belegt `0x816D5E`) |
| 1 | INTRO | neues Spiel: Skriptbefehl `InfoPlayer` Modus 23; Extras-Menü |
| 3 bis 6 | act1 bis act4 | Kapitel: `InfoPlayer` Modus 100 bis 103 (act5 bis act8 nicht geliefert) |
| 2 | EXTRO | Ende Ancaria: Skriptbefehl `GameEnd`; Extras, sobald gesehen (`SHOWEXTRO`) |
| 12 | INTROUW | Underworld-Kampagne: `InfoPlayer` Modus 24; Extras |
| 11 | EXTROUW | Ende Underworld: `InfoPlayer` Modus 25; Extras, sobald gesehen (`SHOWEXTRO_UW`) |

**Abweichung von der Vorgabe des Meilensteins.** Der Plan sagt "Intro läuft vor dem Menü". Im Original läuft vor dem Menü nur die Logo-Folge (Nummer 13); das Intro kommt beim Start eines neuen Spiels aus dem Startskript (laut OpenSacred) und im Extras-Menü. Die Engine folgt dem Original: `MovieCue::Startup` sind die Logos, `MovieCue::Intro` ruft später das Spiel (Paket game, Skript-Host) auf. Entschieden am 05.12.2026: Das Intro bleibt wie im Original beim neuen Spiel.

Laut OpenSacred, nicht selbst geprüft: `Settings.cfg` `SHOWMOVIE : 0` setzt Bit `0x100` und schaltet alle Filme außer denen der Extras ab (`0x816BAB`); vor dem Film geht ein Ereignis `(0xC, 8, 1)` an den Tonverwalter (Musik aus), danach `(0xC, 8, 0)`; nach dem Film werden 250 ms lang Tasten und Klicks verworfen.

## Aufbau

| Datei | Inhalt |
|---|---|
| `engine/video/movie_table.h/.cpp` | `MovieCue` (Nummern 1 bis 13 des Originals), `movie_names` (Tabelle `0x9DFED0` mit der Vertauschung 11/12), `movie_paths` (vorhandene Dateien über eine Suchfunktion, z. B. `Vfs::find`, fehlende fallen still weg, vom Verleger nur der erste vorhandene), `shipped_movies` (die zehn Dateien mit den gemessenen Werten), `find_shipped_movie`. Ohne Windows-Header |
| `engine/video/sample_grabber.h` | `ISampleGrabber`, `ISampleGrabberCB`, CLSIDs von Sample Grabber und Null Renderer, selbst deklariert (siehe unten) |
| `engine/video/movie_player.h/.cpp` | `MoviePlayer`: Filtergraph bauen, Wiedergabe, Spulen, Uhr, Bilder abholen; `grab_frame_at` für Tests; `directshow_available` |
| `engine/video/movie_screen.h/.cpp` | `MovieScreen`: Film im Fenster über `engine/gfx` (Textur je Bild aktualisiert, `draw_sprite` mit `fit_letterbox`), Überspringen; `play_movies`: Folge blockierend wie `0x6A16E0` |
| `app/preview_video.cpp` | `sacred.exe -preview movie [-movie <name>|start|all|1..13] [-at <s>] [-mute]`, `-frame <s> -out <bmp>` |
| `tests/test_video.cpp` | `video_table`, `video_open_all`, `video_frames`, `video_realtime` |
| `tests/test_movie_flow.cpp` | `movie_sound_game_flow` |

### Filtergraph

```
WM ASF Reader (qasf.dll) --Video WMV3--> [DMO Wrapper + WMVideo Decoder DMO] --> Sample Grabber (RGB32) --> Null Renderer
                         --Ton WMA-----> [DMO Wrapper + WMAudio Decoder DMO] --> Standard-Audio-Renderer (DirectSound)
```

- Alles über `CoCreateInstance`: `CLSID_FilterGraph`, `CLSID_WMAsfReader`, Sample Grabber, Null Renderer. Die Decoder setzt der Graph per `IGraphBuilder::Connect` (Video) und `Render` (Ton) selbst ein. Gelinkt werden nur `strmiids.lib` (GUID-Konstanten, keine DLL) und `ole32.lib`.
- Der WM ASF Reader wird ausdrücklich angelegt und per `IFileSourceFilter::Load` geöffnet. Grund (belegt): Windows 11 hat unter `HKCR\Media Type\Extensions` keinen Eintrag `.wmv`, `AddSourceFilter` müsste nach Dateiinhalt raten. Scheitert der ASF-Leser, folgt `AddSourceFilter` als Rückfall.
- Der Sample Grabber verlangt `MEDIATYPE_Video`/`MEDIASUBTYPE_RGB32`/`FORMAT_VideoInfo`; der WMV-Decoder liefert RGB32 direkt, ein Farbraumwandler wird nicht gebraucht. Die Zeilen kommen von unten nach oben (`biHeight > 0`), `SampleCB` dreht sie um und setzt Alpha 255.
- **Uhr und Gleichlauf.** Der Graph nimmt die Uhr des Audio-Renderers, ohne Ton die Systemuhr. Der Null Renderer hält jedes Bild bis zu seiner Zeit zurück. Der Rückruf des Sample Grabbers kommt aber vor dem Null Renderer, also etwa ein Bild zu früh; deshalb legt `SampleCB` die Bilder mit ihrer Filmzeit in eine Warteschlange (höchstens 4) und `take_frame` gibt das jüngste, dessen Zeit nach `IMediaSeeking::GetCurrentPosition` erreicht ist. Filmzeit = Stelle des letzten Spulens + Zeitstempel (DirectShow beginnt die Zeitstempel nach dem Spulen bei 0).
- `MovieAudio::Decode` hängt statt des Audio-Renderers einen zweiten Sample Grabber (PCM) mit Null Renderer an: prüft den Tondecoder ohne Tongerät und liefert Abtastrate und Kanäle.
- Ohne Uhr (`realtime = false`, `IMediaFilter::SetSyncSource(nullptr)`) dekodiert der Graph so schnell er kann. `grab_frame_at` spult, startet und nimmt das erste Bild ab der gesuchten Zeit (Bilder mit `IsPreroll` werden übergangen).
- Fehlt etwas, gibt `open` false mit Grund zurück ("Sample Grabber (qedit.dll) fehlt", "kein Decoder für Video WMV3 nach RGB32", ...), `MovieScreen` schreibt "Film übersprungen: ..." ins Log, `play_movies` macht mit dem nächsten weiter. Fehlt nur der Ton (kein Decoder, kein Gerät: `VFW_E_NO_AUDIO_HARDWARE`), läuft der Film stumm, Grund in `MovieInfo::audio_note`.
- COM: `CoInitializeEx(COINIT_APARTMENTTHREADED)` im Faden, der den Film öffnet; `RPC_E_CHANGED_MODE` wird hingenommen. COM bleibt initialisiert, bis der `MoviePlayer` zerstört wird (damit lokale Schnittstellen nicht nach dem letzten `CoUninitialize` freigegeben werden).

### Sample Grabber ohne qedit.h

Belegt: das Windows SDK 7.1A enthält kein `qedit.h`. `engine/video/sample_grabber.h` deklariert die beiden Schnittstellen selbst, Kennungen und Reihenfolge der Methoden nach der DirectShow-Referenz von Microsoft (Seiten "ISampleGrabber", "ISampleGrabberCB", "Sample Grabber Filter", "Null Renderer Filter"). Gegenprobe: die CLSIDs `{C1F400A0-3F08-11d3-9F0B-006008039E37}` (Sample Grabber) und `{C1F400A4-...}` (Null Renderer) stehen auf dem Entwicklungsrechner in `HKCR\CLSID` und `HKCR\WOW6432Node\CLSID` mit `qedit.dll`; `QueryInterface` mit `{6B652FFF-11FE-4fce-92AD-0266B5D7C78F}` gelingt, `SetMediaType`, `GetConnectedMediaType` und `SetCallback` wirken wie beschrieben (alle Tests grün). Der eigene Renderer-Filter wäre die Alternative, wenn qedit.dll einmal fehlt (offener Punkt).

### Bild und Steuerung

- `MovieScreen::draw` zeichnet die Textur (640x480, `create_texture` beim ersten Bild, danach `update_texture`) über `draw_film` (Platzierung unten) mit `fit_letterbox` in den Bildspeicher, Filter linear, Mischung opak; Ränder bleiben in der Löschfarbe Schwarz. Gleich für Direct3D 9 und GDI.
- Überspringen: Esc, Leertaste, linke oder rechte Maustaste wie im Original (`0x6A11DD`); die Eingabetaste nur außerhalb des Original-Modus (`MovieScreen::set_enter_skips`, Start mit `-original` schaltet sie ab; Original: nein). Im Orakel belegt (06.12.2026, `docs/slice.md`, Szenario `logo-skip.txt`): gehaltenes Esc bricht ASCARON ab, ein gehaltener Linksklick OEM; ein kurzer Druck fällt zwischen zwei Abfragen von `GetAsyncKeyState` und wirkt nicht. Eine Taste, die beim Start des Films schon gedrückt ist, zählt erst nach dem Loslassen. Esc schließt das Fenster während der Filme nicht (`Window::set_escape_closes(false)`).
- `play_movies`: 0,5 s schwarz vor der Folge (wie `Sleep(500)` bei `0x6A170E`), dann die Filme, danach wartet sie höchstens 1 s, bis die Tasten losgelassen sind (statt die Meldungen 250 ms zu verwerfen wie laut OpenSacred das Original).

## Placement of the film: two ways of the original (SAC-3412, 29.12.2026)

`Movie_PlayLoop` (`0x6A0EA0`) reads `COMPAT_VIDEO` from `Settings.cfg` and only asks whether it has a value (`SUB EDX,EBP` / `SETZ` at `0x6A0FAA` to `0x6A0FBA`), so `0` and `1` act the same.

| `COMPAT_VIDEO` | What the original does | Where |
|---|---|---|
| with a value (the GOG release ships `1`) | decodes into a surface of the film's size and Blts all of it onto the window rectangle | `0x6A110D`, `0x6A13FE` |
| without the line or empty | decodes into a black 1024x512 surface at (0,0) and draws a quad over 1024x768 with `u` 1/1024 to 639/1024 and `v` 33/512 to 511/512, that is the texels (1,33) to (639,511) | `0x6A0FF3` to `0x6A13B0` |

On the second way the picture sits about 52 pixels higher (at 1024x768), its top 33 rows are lost and the lowest 50 screen rows stay black. `draw_film` (`engine/video/movie_screen.cpp`) does both, `GameShell` picks by the player's `Settings.cfg` (`original_compat_video`, `engine/ui/settings.h`); without that file the whole picture is stretched, as with the GOG file.

The recordings of the oracle show the second way, because a hook does not see the films of the first (`tools/oracle/native/run.py --movies` removes the line). `intro_film_vs_oracle` compares it with `p05-intro-000` to `-014`: 14 pictures differ in 0 permille of the pixels (more than 24 in a channel), the almost black first one in 1. Direct3D 7 samples a pixel at its whole coordinate, so the quad is drawn half a pixel further here; without that the edges differed by up to 16 permille. The first way is read from the exe only and has no recording.

## Messwerte

Entwicklungsrechner, Windows 11 IoT LTSC 2024 (26100), WOW64, Decoder `wmvdecod.dll` und `WMADMOD.DLL` aus `SysWOW64`:

- `video_open_all`: alle zehn Filme geöffnet und Tonstrom dekodiert in 218 bis 234 ms zusammen. Dauer gleich dem ASF-Kopf auf die Millisekunde, 640x480, 25 Bilder/s (`oem.wmv` 30), PCM 44.100 Hz Stereo, introuw und extrouw 48.000 Hz.
- `video_frames`: elf Bilder an festen Stellen in 2,5 s. Gefundene Filmzeit genau die gesuchte (oem 3,999 s bei 4 s gesucht). Mittlere Helligkeit 0,2 bis 1,4 über den Werten von ffmpeg am selben Bild (DirectShow wandelt YUV etwas heller). Pixelvergleich Intro bei 30 s gegen `ffmpeg -ss 30 -frames:v 1`: mittlere Abweichung 0,06 / 1,34 / 0,06 (R/G/B); das Bild davor (29,96 s) weicht um 4,0 / 4,2 / 3,0 ab, das danach um 6,3 / 5,9 / 4,4. Spulen trifft also genau das Bild.
- `video_realtime` (3 s Wanduhr, drei Läufe): ohne Ton Film bei 2,90 bis 2,92 s, 73 Bilder; mit Ton (act3, WMA Pro, Audio-Renderer als Uhr) Film bei 2,60 bis 2,64 s, 66 Bilder (Anlauf des Tongeräts 0,4 bis 0,6 s). Kein Bild vor seiner Zeit oder mehr als 90 ms dahinter.
- Auslastung (25.12.2026, SAC-6152): teilt sich der Test einen Kern mit nur einer Endlosschleife, kommen 40 von 73 Bildern an und `oem.wmv` endet nach 3,4 statt 1,5 s. `video_realtime` und `video_end_and_seek` messen deshalb erst nach einer verfehlten Zeitgrenze, wie viel CPU ein Faden in 0,5 s bekommt. Unter 90 % werden die Zeitgrenzen gemeldet und nicht gewertet; Reihenfolge, kein Bild vor der Uhr, Filmuhr nicht vor der Wanduhr und kein Abspielfehler gelten immer.
- `oem.wmv` (8,03 s) läuft mit Ton in der Prüfansicht 9,0 s vom Start bis zum Ende des Prozesses.
- Überspringen geprüft mit `PostMessage` an das Fenster: Esc bricht ASCARON nach 1,6 s ab, OEM startet, ein Linksklick bricht OEM nach 2,1 s ab, die Ansicht endet.

Bilder unter dem Bilderordner (über `-shot` aus dem Bildspeicher, nach PNG mit ffmpeg):

| Bild | Inhalt |
|---|---|
| `m12-film-intro.png` | Intro bei 90,4 s, 1280x720, Direct3D 9, 4:3 mittig mit Rand, im Film selbst schwarze Balken |
| `m12-film-act3.png` | act3 bei 7,3 s, 1280x720, Direct3D 9 |
| `m12-film-introuw-1080p.png` | Underworld-Intro bei 32,4 s, 1920x1080 |
| `m12-film-startfolge-ascaron-gdi.png` | Startfolge, ASCARON-Logo bei 10,9 s, 1024x768, GDI |

## XP-Tauglichkeit

Belegt (an der eigenen Exe):

- `dumpbin /imports .local/bin/sacred.exe` (05.12.2026): `GDI32`, `USER32`, `DSOUND`, `MSACM32`, `ole32`, `KERNEL32`. Neu durch dieses Modul nur `ole32.dll` mit `CoInitializeEx`, `CoUninitialize`, `CoCreateInstance`, `CoTaskMemFree` (alle seit Windows 2000/NT 4). Keine statischen Importe von `quartz.dll`, `qasf.dll`, `qedit.dll`, `wmvcore.dll` oder Codec-DLLs. Kein Treffer für Vista-Funktionen (`GetTickCount64`, SRW-Sperren, Bedingungsvariablen, `CreateEventEx`, `InitOnce`, Thread-Pool-API u. a.). Betriebssystem- und Subsystem-Version 5.01. `sacred_test.exe` importiert dieselben plus `ADVAPI32` (Setup-Prüfung).
- Kernel-Funktionen des Moduls: `CreateEventA`, `SetEvent`, `ResetEvent`, `WaitForSingleObject`, `GetTickCount`, `MultiByteToWideChar`, kritische Abschnitte; alle auf XP vorhanden. Sperre bewusst `CRITICAL_SECTION` wie im Modul audio.
- Die Dateien selbst verlangen keine neuere Laufzeit: `WMFSDKNeeded = 0.0.0.0000` in allen zehn, kodiert mit WMFSDK 9 (acht Dateien), 10 (Underworld) und 11 (oem), Video WMV3 Main Profile in allen.

Vermutet (nicht auf dem XP-Testrechner geprüft, der ist derzeit nicht verfügbar):

| Komponente | Auf XP SP3 | Begründung |
|---|---|---|
| DirectShow (`quartz.dll`, Filter Graph, DirectSound-Renderer) | vorhanden | Bestandteil von DirectX; XP bringt DirectX 8.1 mit, SP2 und SP3 DirectX 9.0c |
| Sample Grabber, Null Renderer (`qedit.dll`) | vorhanden | DirectShow Editing Services seit DirectX 8.0, Teil der Systemdateien von XP |
| WM ASF Reader (`qasf.dll`) | vorhanden | Windows Media Format Runtime, mit dem Windows Media Player ausgeliefert |
| WMVideo Decoder DMO für WMV3 (`wmvdmod.dll`) | ab Windows Media Player 9 | WMV9 kam mit WMP 9 Series; XP SP2/SP3 enthält WMP 9, WMP 10 und 11 bringen neuere Fassungen. Auf Windows 11 heißt die DLL `wmvdecod.dll`, CLSID gleich `{82D353DF-90BD-4382-8BC2-3F6192B76E34}` (belegt dort) |
| WMAudio Decoder DMO mit WMA Pro (`wmadmod.dll`, Formatkennung 0x0162) | ab WMP 9 vermutet, ab WMP 10/11 sicherer | WMA 9 Professional kam mit WMP 9 Series. Auf Windows 11 belegt: `HKCR\DirectShow\MediaObjects\{2EEB4ADF-...}\InputTypes` enthält 0x0160 bis 0x0163, act2 bis 4 und die Underworld-Filme dekodieren |
| XP N (ohne Media Player) | Filme fehlen | ohne WMP keine WM-Format-Laufzeit; die Engine meldet "kein Leser"/"kein Decoder" und überspringt |

Fehlt der Tondecoder, läuft der Film stumm weiter; fehlt der Video-Decoder oder der ASF-Leser, wird der Film mit Meldung übersprungen. Das Original selbst braucht dieselben Komponenten (Multimedia-Streaming von DirectShow, `amstream.dll`, plus die WM-Decoder), Sacred Gold lief also nur mit WMP 9 oder neuer (vermutet aus dem Kodierer WMFSDK 9 der Dateien).

## Offene Punkte

- **XP-Abnahme** auf dem XP-Testrechner (mit Sperre): Filme mit WMP 9, 10 und 11 abspielen, insbesondere WMA Pro in act2 bis 4 und den Underworld-Filmen; `qedit.dll` vorhanden?
- **Intro vor dem Menü** (Vorgabe Meilenstein 12) gegen das Original (nur Logos, Intro beim neuen Spiel): entschieden am 05.12.2026: wie im Original. Die Prüfansicht bietet beides (`-movie start`, `-movie Intro`).
- **Balken ausschneiden** für Breitbild (Meilenstein 14): die Filme tragen 60 bzw. 90 Zeilen Schwarz oben und unten. Ein Quellrechteck in `MovieScreen::draw` (z. B. 640x360) würde das Bild auf 16:9-Schirmen füllen; OpenSacred schneidet ebenso (laut `movies.md`, "Movies by their content").
- **Eigener Renderer-Filter** statt Sample Grabber und Null Renderer, falls qedit.dll auf einem Zielsystem fehlt (Microsoft führt die Schnittstelle als veraltet). Bisher kein Fall bekannt.
- `SHOWMOVIE`, `SHOWEXTRO`, `SHOWEXTRO_UW` aus `Settings.cfg` (laut OpenSacred `0x816BAB`, `0x81A840`, `0x81AA90`) gehören in die Einstellungen (Meilenstein 13/14); Musik vor dem Film anhalten (Ereignis an den Tonverwalter) beim Einbau ins Spiel.
- Lautstärke des Filmtons (`IBasicAudio`) an die Spieleinstellung binden.
- Geräteverlust während eines Films: Texturen liegen in `D3DPOOL_MANAGED`, sollte gehen, nicht ausgelöst getestet.
- Tonausgabe der Filme läuft über DirectShow neben der eigenen DirectSound-Ausgabe (`engine/audio`); beide teilen sich das Gerät. Bisher nicht gleichzeitig getestet.

## Integration

Geänderte bestehende Dateien:

- `engine/CMakeLists.txt`: eine Zeile am Ende, `target_link_libraries(sacred_engine PUBLIC strmiids ole32)` mit Kommentar.

Neu: `engine/video/*`, `app/preview_video.cpp`, `tests/test_video.cpp`, diese Datei.

Für den Integrations-Agenten:

- `docs/xp-build.md`: in "Aufbau" eine Zeile `engine/video/` (Filme über DirectShow, `docs/module-video.md`), bei `tests/` den Eintrag `test_video`, in "Stand" Meilenstein 12 (technisch erledigt: alle zehn Filme mit Ton, überspringbar; offen: XP-Abnahme, Intro vor dem Menü entscheiden, Balken für Breitbild).
- `symbols.txt`, selbst an der Exe belegt (siehe "Abfolge im Original"):
  ```
  Movie_GetPlayer 0x6A1660 f
  Movie_PlayNumber 0x6A16E0 f
  Movie_OpenStream 0x6A0D80 f
  Movie_PlayLoop 0x6A0EA0 f
  Movie_NameTable 0x9DFED0 l
  Movie_NumberJumpTable 0x6A1F48 l
  Movie_AscaronPath 0x9DFDC8 l
  Movie_Player 0x17E9FC8 l
  InitApp_PlayStartupMovies 0x816D5E l
  ```
- Einbau ins Spiel (Pakete game und ui): `play_movies(renderer, window, movie_paths(MovieCue::Startup, [&](auto& rel) { return vfs.find(rel); }))` vor dem Hauptmenü; `MovieCue::Intro`, `Act1` bis `Act4`, `Extro`, `UnderworldIntro`, `UnderworldExtro` an den Stellen der Tabelle oben (Skriptbefehle `InfoPlayer` und `GameEnd` im Skript-Host, Extras-Menü). `play_movies` setzt `Window::set_escape_closes(false)` und lässt es so.

## Movie sound in the game flow (SAC-5606, 22.12.2026)

The shell (`GameShell::frame_movie`, `app/game_shell.cpp`) asks for sound for every movie, unless `-mute` is set or the autopilot runs without sound. When a movie ends or is skipped, the log says how much sound the output has pulled and its largest sample: `Filmton: 4.99 s ausgegeben, Spitze 17692`. A peak of 0 is silence.

- **macOS, measured:** the real program, hidden and silent (`-background -original -realtime -script ...`), from the logos through a new game to the film of act 1, which plays inside the running game. Sound with a level arrived for `ascaron`, `oem`, `Intro` and `act1`. With the default settings (intro skipped) `act1` plays with sound too.
- **Test:** `movie_sound_game_flow` (`tests/test_movie_flow.cpp`) starts `sacred` beside the test program that way and reads its log, about 17 s. It fails for all four movies if the shell passes `MovieAudio::Off`.
- **Windows (SAC-5874):** DirectShow plays the sound itself, so a normal run has no `Filmton` line. In background mode `MoviePlayer::Impl::build` connects the sound to a sample grabber and a null renderer instead of the device; the graph runs by the system clock and `BufferCB` counts seconds and largest sample. That proves that the shell asks for sound and that the decoder delivers it at the pace of the movie, not that the audio device plays it. The seconds are about one decoder buffer ahead of the picture. The same test starts `sacred.exe` and reads `sacred.log` beside it.
- In a `-script` with movies use `-realtime`: movies run by the clock, script time otherwise by frames, and without VSync that is many times faster.

## Broken films (SAC-7770, 31.12.2026)

`MoviePlayer::open` asks `wmv_fault` (`engine/video/wmv_file.h`) before a decoder gets the file. A file that does not start with the ASF header object is refused, and one that is shorter than the "File Size" field of its file properties object says (unless the broadcast flag is set). All ten films of the GOG edition hold exactly the size their header names. A refused film writes one line, `Film übersprungen: <file>: <why>`, and the next one plays. A half copied film is skipped as a whole, it does not play up to the break. Damaged data inside a film of the right length costs its pictures (FFmpeg) or ends it with a message (DirectShow). Tests: `report_movies`, `report_movies_of_the_game` (`tests/test_reports.cpp`), the second one runs the game with a mod that replaces the company logos by broken files.

## Intro-Filme überspringen (Karte 3429, 06.12.2026)

Eigene Einstellung (Vorgabe für alle Spiele): `skip_intro` in `sacred.ini`, Vorgabe an; Haken "Intro-Filme überspringen" auf der Seite Anzeige des Optionsmenüs und im Launcher; Startschalter `-skipintro` erzwingt sie. Gestrichen werden die Anlässe Startup (Firmenlogos), Intro und Unterwelt-Intro beim neuen Spiel (`without_intro_cues`, `engine/video/movie_table.h`); Kapitelfilme (`act1`) und Abspänne laufen weiter, ebenso Filme, die der Spieler im Menü Extras wählt. Der Original-Modus (`-original`) spielt alle Filme wie das Original; dort schaltet nur `-skipintro` es ein. Test: `ui_options_game_settings`, `video_skip_intro_cues`.
