# macOS-Build (nativ, SDL2)

Stand 15.12.2026. Die Engine baut auf macOS nativ mit clang (Apple Silicon geprüft), ohne Wine. Der Windows-Pfad (XP, GDI, Direct3D 9, DirectSound, Win32) bleibt unverändert; jede Plattform hat genau eine Umsetzung der Plattformteile, CMake wählt sie nach dem Dateinamen. Vorbild ist der macOS-Build von re-silver.

## Bauen und starten

```
brew install cmake sdl2
sh tools/build-mac.sh -t        # baut nach .local/bin-mac und lässt sacred_test gegen ~/Games/sacred laufen
.local/bin-mac/sacred -data ~/Games/sacred
```

Das erste Konfigurieren lädt anvil (gemeinsamer Code, fester Tag v0.1.0 in `CMakeLists.txt`) von GitHub und braucht Netz. Gegen einen lokalen anvil-Checkout: `ANVIL_DIR=<pfad> sh tools/build-mac.sh -t` (setzt `FETCHCONTENT_SOURCE_DIR_ANVIL`). `SACRED_GAME_DIR=<ordner>` ersetzt `~/Games/sacred` für den Test.

Spielordner: die eigene GOG-Fassung 2.28, der Ordner mit `PAK/`, `World/`, `bin/`, `scripts/`. Er liegt außerhalb des Repos und wird nie eingecheckt. Spielstände und `sacred.ini` liegen neben dem Programm.

Installieren: `sh tools/install-mac.sh` kopiert `sacred` in den Spielordner (Standard `~/Games/sacred`). Start über das Terminal, ohne `-data`, weil das Programm den Ordner um sich herum erkennt:

```
cd ~/Games/sacred && ./sacred
```

Mehrspieler siehe README (`-host`, `-join <ip:port>`, `-name`, `-port`); Sockets, Master-Server und Protokoll sind portabel und liefen schon unter Linux.

## Aufbau der Plattformschicht

| Teil | Windows | macOS |
|---|---|---|
| Fenster, Eingabe, Bildausgabe | `engine/platform/window.cpp` (Win32, GDI) | `engine/platform/window_sdl.cpp`, Adapter auf `re::sdl::Window` (anvil::sdl) |
| Renderer | Direct3D 9 oder CPU-Renderer über GDI | nur der CPU-Renderer, das Bild geht als SDL-Textur ins Fenster |
| Tastencodes | Virtual-Keys | `platform/os.h` nimmt die Werte aus `re/vk.h` (anvil) |
| Ton | `audio_device_dsound.cpp` | `audio_device_sdl.cpp`, Adapter auf `re::sdl::AudioOutput` |
| MP3 | ACM-Codec von Windows (`mp3_decoder_win32.cpp`) | `mp3_decoder_posix.cpp` mit dr_mp3 (`third_party/dr_libs`) |
| Schrift | GDI (`ui/font_win32.cpp`) | `ui/font_posix.cpp` mit stb_truetype (`third_party/stb`), TTF aus dem Spielordner |
| Filme | DirectShow (WMV3) | Stub (`video/movie_player_posix.cpp`), Filme werden übersprungen |
| Ladebalken-Text | GDI (`ui/loading_bar_win32.cpp`) | leer (`ui/loading_bar_posix.cpp`) |
| Dateisystem | `core/file_win32.cpp` | `core/file_posix.cpp`, nimmt `\` und `/` |
| Zeit, Kommandozeile, Fäden | `platform/clock.cpp`, `args.cpp`, `thread.cpp` | dieselben Dateien |

Die Dateikonvention steht in `engine/CMakeLists.txt`: unter Windows entfallen `*_sdl` und `*_posix`, sonst `*_win32`, `*_dsound` und die Direct3D- und DirectShow-Dateien. Gemeinsamer Code kennt nur `platform/os.h`, `clock.h`, `args.h`, `thread.h`, `window.h` und `core/file.h`. `os.h` zieht unter Windows `windows.h`, sonst kleine Gegenstücke (`RECT`, `DWORD`, `VK_*`, `MulDiv`, `_stricmp`).

Windows nutzt weiter die Kopie `common/` aus dem Playbook; anvil kommt nur auf Nicht-Windows-Systemen per FetchContent. Die Umstellung von Windows auf anvil ist eine eigene Aufgabe.

## Eigenheiten

- Alle Größen sind echte Pixel. Auf Retina ist das Fenster in Punkten halb so groß, die Zeichenfläche hat die angeforderte Pixelzahl.
- Mausrad, Texteingabe und die Tasten + und - kommen über einen SDL-Ereignisbeobachter im Adapter, weil `re::sdl::Window` in v0.1.0 sie nicht liefert.
- Alt+Enter und Cmd+Enter wechseln Fenster und Vollbild (macht anvil). "Exklusiv" gibt es nicht.
- Hintergrundmodus (`SACRED_BACKGROUND=1`): Fenster versteckt, kein Ton. Tests und Autopilot laufen so.
- clang läuft mit `-ffp-contract=off`, damit Gleitkommarechnung nicht durch Fused-Multiply-Add von MSVC x86 abweicht.
- `long` ist unter macOS 8 Byte breit. Formate und Spielstände nutzen feste Breiten.
- Fehlt ein Rahmen im Bit-Vorrat am Anfang eines MP3-Stroms, gibt der Dekoder Stille für den Rahmen aus (wie der ACM-Codec), damit Länge und Takt zur Rahmenzahl passen.

## Belegt

- `sacred_test` gegen die GOG-Daten 2.28 auf dem Mac, ohne die Windows-Fälle (Setup, Launcher, Anzeige, DirectShow, Fensternachrichten, IMA-ADPCM-Gegenprobe über ACM, Ladebalken-Text): alle anderen Fälle laufen. Die Vergleiche mit den Windows-Referenzbildern (`../oracle`) laufen nur, wenn der Ordner neben dem Spielordner liegt.
- Der Autopilot (`-autopilot`, Hintergrundmodus) spielt Programmstart, Heldenwahl, Kapelle und den Weg hinaus durch: Hauptmenü, Optionen, Heldenwahl, Spielwelt mit Figuren, Truhe und Hilfetexten sind sichtbar, 700 Bilder/s im Soft-Renderer.

## Offen

- Filme (WMV3) laufen nicht; ein eigener Dekoder oder ein Wrapper ist eine eigene Aufgabe.
- Ladebalken zeigt keinen Schrittnamen.
- Kein GPU-Renderer (Metal), der CPU-Renderer reicht bei 1024x768 und 720p, bei 4K auf Retina ist er ein Risiko.
- Spielstände und Einstellungen in `~/Library/Application Support`, App-Bundle, Icons, Signatur.
- Windows auf anvil statt `common/` umstellen.
- Koop zwischen Mac und Windows: Netz und Zeit sind portabel, ein gemeinsamer Lauf steht aus.
