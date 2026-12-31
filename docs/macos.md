# macOS-Build (nativ, SDL2)

Stand 22.12.2026. Die Engine baut auf macOS nativ mit clang (Apple Silicon geprüft), ohne Wine. Der Windows-Pfad (XP, GDI, Direct3D 9, DirectSound, Win32) bleibt unverändert; jede Plattform hat genau eine Umsetzung der Plattformteile, CMake wählt sie nach dem Dateinamen. Vorbild ist der macOS-Build von re-silver.

## Bauen und starten

```
brew install cmake sdl2 ffmpeg pkgconf
sh tools/build-mac.sh -t        # baut nach .local/bin-mac und lässt sacred_test gegen ~/Games/sacred laufen
sh tools/build-mac.sh -a        # baut und packt "Sacred Gold.app" (section "App bundle")
.local/bin-mac/sacred -data ~/Games/sacred
```

Das erste Konfigurieren lädt anvil (gemeinsamer Code, fester Tag in `CMakeLists.txt`) von GitHub und braucht Netz. Gegen einen lokalen anvil-Checkout: `ANVIL_DIR=<pfad> sh tools/build-mac.sh -t` (setzt `FETCHCONTENT_SOURCE_DIR_ANVIL`). `SACRED_GAME_DIR=<ordner>` ersetzt `~/Games/sacred` für den Test und für `tools/autopilot.py` und `tools/play.py`; diese nehmen zuerst `.local/game`, wenn es den Ordner gibt.

Spielordner: die eigene GOG-Fassung 2.28, der Ordner mit `PAK/`, `World/`, `bin/`, `scripts/`. Er liegt außerhalb des Repos und wird nie eingecheckt. Spielstände und `sacred.ini` liegen neben dem Programm (bei der App im Spielordner, section "App bundle").

**Recordings of the original for the picture tests.** `sacred_test` compares pictures with recordings that lie next to the game folder and never in the repo:

| Folder (game in `~/Games/sacred`) | Content | If it is missing |
|---|---|---|
| `~/Games/oracle-native` | the native recordings ([slice.md](slice.md)): `heroes`, `menus`, `s6-gog`, `s7-laden`, `s7-live`, `saves`, `slice1a` | the picture tests take the older recordings; the five cases that only fit the native ones print `skipped <case>: native recording missing` |
| `~/Games/oracle` | the older recordings: walk traces and the saves of the reader tests | those cases print `übersprungen` |

The recorder runs only on Windows. Record there or copy `.local/oracle-native` of the Windows work tree to the Mac. `SACRED_ORACLE=<folder>` replaces both folders.

Installieren: `sh tools/install-mac.sh` kopiert `sacred` und den Launcher (`re-sacredgold-launcher`, [launcher.md](launcher.md)) in den Spielordner (Standard `~/Games/sacred`). Start über das Terminal, ohne `-data`, weil das Programm den Ordner um sich herum erkennt:

```
cd ~/Games/sacred && ./sacred
```

Mehrspieler siehe README (`-host`, `-join <ip:port>`, `-name`, `-port`); Sockets, Master-Server und Protokoll sind portabel und liefen schon unter Linux.

## App bundle

`sh tools/build-mac.sh -a` builds and packs `.local/bin-mac/Sacred Gold.app`; `tools/make-app-mac.sh` alone packs an existing build, and `tools/make-app-mac.sh --install` also copies it to `/Applications`. A double click starts the game like `sacred` without arguments. Command line: `"Sacred Gold.app/Contents/MacOS/sacred" -load 1`, all switches work. The launcher lies beside it as `re-sacredgold-launcher` and is started from there.

- **Game data stays outside of the app.** The program looks for `PAK/texture.pak` in the folder that contains `Sacred Gold.app`, otherwise it uses `~/Games/sacred`. `-data <folder>` overrides the data folder.
- **Settings, saves, mods and the log** go to that same folder, never into the bundle: writing there would break the signature, and an update would delete them. The app and `~/Games/sacred/sacred` therefore share settings and saves. The rule is `program_directory()` in `engine/core/folders.h`, test `app_bundle_folders`.
- **Routes** (`-showcase`), the try list of the launcher and the licences are in `Contents/Resources` (`resource_directory()`). `-autopilot` and `-showcase` from the app write to `autopilot/` and `showcase/` in the game folder.
- **SDL** is in `Contents/Frameworks`. SDL2 from Homebrew may be sdl2-compat, which loads SDL3 from the folder it is in, then both are copied. The script removes every search path into Homebrew and stops if a library other than FFmpeg still points there.
- **FFmpeg** is not packed (section "Filme"): the app loads the libraries of Homebrew if they are there and skips the movies otherwise.
- **Icon:** `app/macos/sacred.icns`, drawn by `tools/make-icon-mac.sh` with the drawing of the Windows icon (`tools/make_icon.py`), nothing from the game.
- **Signature:** ad hoc, which is enough on the Mac that built it. `CODESIGN_IDENTITY="Developer ID Application: ..."` signs with a certificate (not tried). There is no notarization.
- **Not a download yet:** the Homebrew libraries need the macOS version they were built for, and the script writes that version into `LSMinimumSystemVersion`. An app for other Macs needs its own SDL build with an older target.

## Aufbau der Plattformschicht

| Teil | Windows | macOS |
|---|---|---|
| Fenster, Eingabe, Bildausgabe | `engine/platform/window.cpp` (Win32, GDI) | `engine/platform/window_sdl.cpp`, Adapter auf `re::sdl::Window` (anvil::sdl) |
| Renderer | Direct3D 9 oder CPU-Renderer über GDI | Metal (`gfx/metal_renderer.mm`), auf Macs ohne Apple-GPU oder mit `-renderer gdi` der CPU-Renderer als SDL-Textur |
| Tastencodes | Virtual-Keys | `platform/os.h` nimmt die Werte aus `re/vk.h` (anvil) |
| Ton | `audio_device_dsound.cpp` | `audio_device_sdl.cpp`, Adapter auf `re::sdl::AudioOutput` |
| MP3 | ACM-Codec von Windows (`mp3_decoder_win32.cpp`) | `mp3_decoder_posix.cpp` mit dr_mp3 (`third_party/dr_libs`) |
| Schrift | GDI (`ui/font_win32.cpp`) | `ui/font_posix.cpp` mit stb_truetype (`third_party/stb`), TTF aus dem Spielordner |
| Filme | DirectShow (WMV3) | FFmpeg-Bibliotheken des Systems (`video/movie_player_libav.cpp`), ohne sie der Stub `movie_player_posix.cpp`: Filme werden übersprungen |
| Ladebalken-Text | GDI (`ui/loading_bar_win32.cpp`) | stb_truetype mit der Times New Roman des Systems (`ui/loading_bar_posix.cpp`) |
| Dateisystem | anvil `re/file.h` | anvil `re/file.h`; `re::native_path` nimmt `\` und `/` und sucht die Schreibweise auf der Platte |
| Zeit, Kommandozeile, Fäden | `args.cpp`, `thread.cpp`, die Uhr aus anvil (`re/clock.h`) | dieselben Dateien |

Die Dateikonvention steht in `engine/CMakeLists.txt`: unter Windows entfallen `*_sdl` und `*_posix`, sonst `*_win32`, `*_dsound` und die Direct3D- und DirectShow-Dateien. Gemeinsamer Code kennt nur `platform/os.h`, `clock.h`, `args.h`, `thread.h`, `window.h` und `core/file.h`. `os.h` zieht unter Windows `windows.h`, sonst kleine Gegenstücke (`RECT`, `DWORD`, `VK_*`, `MulDiv`, `_stricmp`).

Windows und macOS nehmen denselben anvil-Tag; `ANVIL_SDL` (Fenster, Ton, Tasten) ist nur außerhalb von Windows eingeschaltet.

## Eigenheiten

- Alle Größen sind echte Pixel. Auf Retina ist das Fenster in Punkten halb so groß, die Zeichenfläche hat die angeforderte Pixelzahl.
- Mausrad, Texteingabe und die Tasten + und - kommen über einen SDL-Ereignisbeobachter im Adapter, weil `re::sdl::Window` bis v0.3.0 sie nicht liefert.
- Alt+Enter und Cmd+Enter wechseln Fenster und Vollbild (macht anvil). "Exklusiv" gibt es nicht.
- Hintergrundmodus (`SACRED_BACKGROUND=1`): Fenster versteckt, kein Ton. Tests und Autopilot laufen so.
- clang läuft mit `-ffp-contract=off`, damit Gleitkommarechnung nicht durch Fused-Multiply-Add von MSVC x86 abweicht.
- `long` ist unter macOS 8 Byte breit. Formate und Spielstände nutzen feste Breiten.
- Fehlt ein Rahmen im Bit-Vorrat am Anfang eines MP3-Stroms, gibt der Dekoder Stille für den Rahmen aus (wie der ACM-Codec), damit Länge und Takt zur Rahmenzahl passen.

## Metal-Renderer

Vorgabe seit SAC-4036 (`-renderer auto` oder `metal`; `gdi` erzwingt den CPU-Renderer). Fehlt eine Apple-GPU oder die Metal-Ebene des Fensters, zeichnet der CPU-Renderer, der Grund steht im Log.

- **Gleiches Bild:** Der Shader (`gfx/metal_shader.h`) rechnet Texel, lineares Filtern und Mischen mit den Ganzzahlformeln von `soft_renderer.cpp` und liest dafür das Zielpixel im Shader. Ecken rasten auf 1/16 Pixel ein. Die feste Mischstufe der Karte würde anders runden.
- **Ausgabe:** Gezeichnet wird in eine eigene Textur in Fenstergröße, am Bildende geht sie 1:1 in die `CAMetalLayer`, die SDL für das Fenster angelegt hat. Im Hintergrundmodus wird nichts gezeigt.
- **Texturen während des Bildes:** Die Karte arbeitet später als der Code. Jeder Inhalt geht deshalb als Kopierbefehl in die Warteschlange: vor das Bild oder, wenn die Textur in diesem Bild schon gezeichnet ist, dazwischen.
- **`set_raster(false)`** gilt wie im CPU-Renderer: der kopflose Autopilot zeichnet nur, was er speichert.

Gemessen am 22.12.2026 auf einem Apple M5 Max (`-preview game -vsync 0`, Hintergrundmodus, der Rechner war nebenher belastet):

| Größe | CPU-Renderer | Metal |
|---|---|---|
| 1280x720 | 19 Bilder/s | rund 1.400 Bilder/s |
| 3840x2160 | 3,5 Bilder/s | rund 700 Bilder/s |

Vergleich mit dem CPU-Renderer: unskalierte Sprites in allen Mischmodi, die Abdeckung von 2.000 Dreiecken und der Ladebildschirm sind bitgleich (`hardware_sprites_identical`, `hardware_coverage_identical`). In 15 Bildern eines Autopilotlaufs weichen höchstens 0,21 % der Pixel ab, höchstens 0,12 % um mehr als 8 Stufen: einzelne Punkte an Kanten, an denen die Abtastung genau zwischen zwei Texeln liegt. Der Bericht des Autopiloten ist mit beiden gleich.

## Filme

Alle zehn Filme laufen mit Ton, Überspringen (Esc, Leertaste, Maustasten) und `skip_intro` wie unter Windows (SAC-4035).

- **Warum FFmpeg:** macOS hat keinen Decoder für WMV3, WMA 2 und WMA Pro. WMV3 ist als SMPTE 421M (VC-1) veröffentlicht, für WMA gibt es keine öffentliche Beschreibung, nur den Quelltext von FFmpeg (LGPL). Ein eigener Tondecoder wäre daraus abgeschrieben. Deshalb nutzt die Engine die installierten Bibliotheken, wie unter Windows DirectShow; im Repo und im Programm liegt nichts davon.
- **Bauen:** `engine/CMakeLists.txt` sucht sie per `pkg-config` (ab FFmpeg 5.1). Fehlen sie, baut der Stub, und die Ausgabe von CMake nennt den Grund.
- **Laufzeit:** schwach gelinkt (`-weak_library`). Ist FFmpeg entfernt oder auf eine neue Hauptversion gewechselt, startet das Spiel trotzdem, überspringt die Filme und nennt im Log den Grund; nach einem Hauptversionswechsel neu bauen.
- **Uhr:** das Tongerät ist die Uhr, ohne Ton die Systemuhr. Kommt der Decoder nicht nach, warten Bild und Ton gemeinsam.
- **Ton ab 93 ms:** die Tonspur der WMA-2-Filme beginnt laut Zeitstempel erst nach 93 ms, der Spieler legt Stille davor (`ffmpeg -f s16le` lässt sie weg).

Belegt am 22.12.2026 mit FFmpeg 9.0.2: bei allen zehn Filmen stimmt die Zahl der Bilder mit `ffmpeg` überein, der Ton ist bitgleich (nach der Stille am Anfang). Fälle: `video_open_all`, `video_frames`, `video_realtime`, `video_end_and_seek`.

Mit Homebrews `sdl2` bleibt ein Programm unter AddressSanitizer und ThreadSanitizer schon vor `main` stehen. Sanitizer-Läufe auf dem Mac brauchen deshalb ein Ziel ohne SDL.

## Belegt

- `sacred_test` gegen die GOG-Daten 2.28 auf dem Mac, ohne die Windows-Fälle (Setup, Launcher, Anzeige, Fensternachrichten, IMA-ADPCM-Gegenprobe über ACM): alle anderen Fälle laufen. Die Vergleiche mit den Aufnahmen des Originals laufen nur, wenn deren Ordner neben dem Spielordner liegen (siehe oben).
- Der Autopilot (`-autopilot`, Hintergrundmodus) spielt Programmstart, Heldenwahl, Kapelle und den Weg hinaus durch: Hauptmenü, Optionen, Heldenwahl, Spielwelt mit Figuren, Truhe und Hilfetexten sind sichtbar, 700 Bilder/s im Soft-Renderer.
- Launcher (2026-12-29, GitHub runner macOS 15): it builds, and the launcher and game folder cases that need no game data pass. Not tried: the window on a Mac, and Play with game data.

## Offen

- Lautstärke des Filmtons folgt der Spieleinstellung noch nicht (wie unter Windows, `docs/module-video.md`).
- Intel-Macs zeichnen mit dem CPU-Renderer: ihre Grafikkarten können das Zielpixel nicht im Shader lesen.
- App bundle for other Macs: Developer ID signature, notarization, SDL built for older macOS versions.
- Spielstände und Einstellungen liegen im Spielordner statt in `~/Library/Application Support`.
- Koop zwischen Mac und Windows: Netz und Zeit sind portabel, ein gemeinsamer Lauf steht aus.

## Checks before a push

On macOS `.githooks/pre-push` runs `tools/check.sh` in place of `tools/check.py`: clang-format over all files, clang-tidy with the rules of `.clang-tidy` over the changed `.cpp`, a build with AddressSanitizer and its tests without game data, then `tools/sauber.py --gate`. Findings in code that Windows never compiles are counted in `.sauber-basis-posix.json` (`uv run --no-project python -I tools/sauber.py --only tidy --update` writes it). The tools come through `uvx` in fixed versions. `sh tools/check.sh --fix` formats, `--all` lints every file. A tree that passed is not checked twice.

Only Windows and the CI check for leaks, 32 bit and the files that only the Windows build compiles. clang-tidy is 19.1.0.1 here and 19.1.5 in the CI, and a few checks that misfire on macOS are off (`TIDY_OFF` in the script), so the CI can still find something.
