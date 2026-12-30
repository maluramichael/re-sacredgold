# Modul gfx: Renderer (Meilenstein 3 und 14)

Stand 05.12.2026. Grundlage für den Renderer der Welt (Meilenstein 3) und den modernen Auflösungsmodus (Meilenstein 14). Eine Schnittstelle `Renderer` mit zwei Umsetzungen: Direct3D 9 und ein Software-Rasterer mit GDI-Ausgabe als Rückfall. Beide zeichnen pixelgleich (Test `gfx_d3d9_readback`: 0 von 19.200 Pixeln weichen ab).

## Aufbau

| Datei | Inhalt |
|---|---|
| `engine/gfx/types.h` | `RectI`, `RectF`, `Vertex` (x, y, z, u, v, Farbe), `BlendMode` (Opaque, Alpha, Additive), `DepthMode` (Off, TestWrite, Test), `TextureFilter`, `TexelFormat` (Argb8888, Argb4444), `WindowMode` (Windowed, Borderless, Exclusive), `DisplaySettings`. Ohne Windows-Header |
| `engine/gfx/viewport.h/.cpp` | `fit_letterbox` (ganzes Bild mit Rändern einpassen), `UiScale`/`make_ui_scale` (virtuelle Oberfläche 1024x768 auf die echte Auflösung, Anker an den Rändern) |
| `engine/gfx/renderer.h/.cpp` | Schnittstelle, `create_renderer` mit Rückfall, `parse_renderer_kind`, `fill_rect`/`draw_texture` |
| `engine/gfx/d3d9_renderer.cpp` | Direct3D 9, `create_d3d9_renderer`, `d3d9_available` |
| `engine/gfx/metal_renderer.mm`, `metal_shader.h` | Metal auf macOS mit Apple-GPU, `create_metal_renderer`, `metal_available` (`docs/macos.md`). `create_hardware_renderer` nimmt je System Direct3D 9, Metal oder OpenGL |
| `engine/gfx/gl_renderer.cpp`, `gl_shader.h` | OpenGL 3.3 on Linux, `create_gl_renderer`, `gl_available`, see "OpenGL on Linux" below |
| `engine/gfx/soft_renderer.h/.cpp` | `SoftRenderer`: Software-Rasterer in ein `Image`, mit Fenster Ausgabe per GDI, ohne Fenster für Tests; Mischformeln `blend_pixel`, `modulate`, `quantize_4444` einzeln prüfbar |
| `app/display.h/.cpp` | Optionen `-renderer d3d9\|metal\|gdi\|auto`, `-fullscreen`, `-exclusive`, `-vsync 0\|1`; Alt+Enter; Rückkehr zur letzten Fenstergröße |
| `app/preview_gfx.cpp` | Prüfansicht `-preview gfx` |
| `tests/test_gfx.cpp` | 9 Fälle, siehe unten |

### Schnittstelle

```
create_texture(Image, TexelFormat) -> TextureId    update_texture, destroy_texture, texture_size
begin_frame(löschfarbe) -> bool                    end_frame(Image* auslesen = nullptr)
set_clip(RectI*), set_filter(Point|Linear)
draw_sprite(tex, quelle RectI, ziel RectF, farbe, BlendMode)
draw_triangles(tex, Vertex*, anzahl, BlendMode, DepthMode)
present_image(Image)                               ganzes Bild mit Rändern (Software-Prüfansichten)
apply_display(DisplaySettings)                     Modus, Größe, VSync zur Laufzeit
```

`begin_frame` gibt `false`, solange nicht gezeichnet werden kann (Fenster minimiert, Gerät verloren); der Aufrufer lässt das Bild aus und wartet kurz. `end_frame(&img)` liest den Bildspeicher vor dem Zeigen aus (D3D9: `GetRenderTargetData` in eine `D3DPOOL_SYSTEMMEM`-Fläche), das liefert die Bilder für `-shot` und die Tests.

Gemeinsame Regeln beider Pfade (Kopf von `soft_renderer.h`):
- Pixelmitte bei (x + 0,5, y + 0,5). Direct3D 9 legt Pixelmitten auf ganze Zahlen, der D3D9-Pfad verschiebt die Ecken deshalb um einen halben Pixel (`d3d9_renderer.cpp`, `draw_sprite`/`draw_triangles`).
- Abdeckung nach Top-Left-Regel wie Direct3D, im Software-Pfad mit ganzzahligen Kantenfunktionen auf 1/16 Pixel: gemeinsame Kanten werden genau einmal gezeichnet (Test `gfx_soft_coverage`, Fächer aus 13 Dreiecken ohne Lücke und ohne Doppelung).
- Farbe = Texel x Eckfarbe; Alpha: q·a + z·(1 − a); additiv: z + q·a, gesättigt; multiplizierend: z·q ohne Alpha (D3D9: `SRCBLEND` `ZERO`, `DESTBLEND` `SRCCOLOR`; Weltfarbe von Tag und Nacht, `module-game.md`); Bildspeicher-Alpha immer 255. Der Vergleich der Pfade (`gfx_d3d9_readback`) enthält den Modus, ist mit ihm aber noch nicht auf einem D3D9-Gerät gelaufen.
- Texturen mit Clamp, Point oder Linear, keine Mipmaps.
- `Vertex` hat kein 1/w: Sacred zeigt die Welt in fester Schrägansicht ohne Perspektive (`docs/xp-build.md`, Technik), affine Interpolation ist dafür genau. Die Granny-Modelle werden vor dem Zeichnen auf den Bildschirm projiziert (Meilenstein 4), ebenfalls orthografisch.

## Entscheidungen

**Direct3D 9 statt D3D10/11 oder OpenGL.** D3D9 ist auf XP ab DirectX 9.0c vorhanden und läuft auf Windows 11 unverändert; D3D10/11 gibt es auf XP nicht. OpenGL hängt auf XP stark am Treiber (Intel-Grafik nur 1.4 mit Fehlern). Für Sacred reicht die feste Funktionspipeline (eine Texturstufe Texel x Farbe, Alpha- und additive Mischung, Z-Puffer, Scissor), also keine Shader und kein D3DX. Das kann jede Karte mit DirectX-9-Treiber.

**d3d9.dll zur Laufzeit laden.** `LoadLibraryA("d3d9.dll")` und `GetProcAddress("Direct3DCreate9")` (`D3D9Renderer::init`). Fehlt DirectX 9 oder gibt es kein HAL-Gerät, startet die Exe trotzdem und `create_renderer` fällt auf GDI zurück, der Grund steht im Log. Nur `d3d9.h` aus dem Windows SDK 7.1A wird gebraucht, keine `d3d9.lib`, keine GUIDs.

**Geräteverlust.** Alle Texturen liegen in `D3DPOOL_MANAGED`, die Auslesefläche in `D3DPOOL_SYSTEMMEM`, nichts in `D3DPOOL_DEFAULT`. `Reset` braucht deshalb nichts freizugeben und neu anzulegen, danach setzt `apply_states` die Zustände neu. `Present` mit `D3DERR_DEVICELOST` merkt den Verlust, `begin_frame` fragt `TestCooperativeLevel`: `DEVICELOST` lässt Bilder aus, `DEVICENOTRESET` setzt mit den aktuellen Einstellungen zurück. Test: `apply_display` mit neuem VSync geht über `Reset`, Texturen bleiben, das Bild danach ist bitgleich.

**Bildspeicher folgt der Zeichenfläche.** Im Fenster- und randlosen Modus ist der Bildspeicher immer so groß wie die Zeichenfläche des Fensters; ändert sie sich (Rahmen gezogen, F2, Monitorwechsel), setzt `begin_frame` das Gerät mit der neuen Größe zurück. So gibt es keine Streckung durch `Present` und die Auflösung ist frei. Format im Fenster: das des Desktops (`GetAdapterDisplayMode`), damit ein XP-Desktop mit 16 Bit Farbtiefe funktioniert; das Auslesen versteht X8R8G8B8, A8R8G8B8, R5G6B5 und X1R5G5B5.

**Vollbild randlos als Vorgabe, exklusiv wahlweise.** Randlos (`WS_POPUP` über den ganzen Monitor, `Window::set_borderless`): kein Moduswechsel des Monitors, Alt+Tab ohne Geräteverlust, Umschalten in Bruchteilen einer Sekunde. Exklusiv (`-exclusive`, `D3DPRESENT_PARAMETERS.Windowed = FALSE`): wählt den nächsten vorhandenen Modus in X8R8G8B8 nach Größe, bei Gleichstand die höchste Bildwiederholrate (`choose_mode`). Beim Zurückschalten erst `Reset` in den Fenstermodus, dann das Fenster umbauen (`apply_display`). Lehnt der Treiber einen Modus ab, bleiben die alten Einstellungen.

**FPU.** `D3DCREATE_FPU_PRESERVE`: ohne dieses Flag stellt D3D9 die FPU auf einfache Genauigkeit, das träfe jede `double`-Rechnung (Uhr, Spiellogik).

**Texturen beliebiger Größe.** Ohne `D3DPTEXTURECAPS_POW2` oder mit `NONPOW2CONDITIONAL` (unsere Bedingungen: Clamp, keine Mipmaps) frei; sonst auf Zweierpotenzen aufgefüllt (letzte Zeile und Spalte wiederholt, damit der lineare Filter nichts Fremdes mischt), u/v werden umgerechnet. `present_image` zerlegt Bilder größer als die größte Textur in Kacheln (alte Karten 2048, die RTX 3090 meldet 16384).

**A4R4G4B4.** Auf Wunsch je Textur (`TexelFormat::Argb4444`), halbiert den Grafikspeicher; 25.309 der 25.538 Texturen sind in `texture.pak` ohnehin so gespeichert (`docs/xp-build.md`, Stand Meilenstein 1). Der Software-Pfad rundet gleich (`quantize_4444`, Halbbyte = (v·15 + 127) / 255, zurück x 17), damit beide Pfade dasselbe zeigen.

**GDI-Rückfall.** Der Software-Rasterer folgt denselben Regeln und gibt per `StretchDIBits` aus (`Window::present`, unverändert). Ohne Fenster ist er der Bezug für Tests. GDI kennt kein exklusives Vollbild (wird randlos) und keinen VSync.

**Große Fenster und DPI.** `WM_GETMINMAXINFO` hebt die Grenze für Fenstergrößen auf 16384 an (kommt schon vor `WM_NCCREATE`, deshalb in der statischen Fensterprozedur), sonst begrenzt Windows Fenster auf die Bildschirmgröße und 3840x2160 ließe sich auf einem kleineren Monitor nicht als Fenster aufnehmen. `SetProcessDPIAware` (ab Vista) wird über `GetProcAddress` gerufen, ohne statischen Import: ohne DPI-Angabe skaliert Windows das Fenster als Bitmap und die Auflösung wäre nicht die echte.

## Wiederholte Texturkoordinaten

`Renderer::set_wrap` schaltet für `draw_triangles` von "am Rand festhalten" auf "wiederholen" (D3D9 `D3DTADDRESS_WRAP`, Software modulo). `scene::SceneModel::draw` braucht das: in `chest.grn` liegen die Texturkoordinaten des zweiten Netzdurchgangs bei v -0,99 bis -0,36 (gemessen 07.12.2026); festgehalten war der Truhendeckel eine einfarbige Fläche aus der Randzeile von `CHEST02.TGA`, wiederholt sieht er aus wie in `p09-kapelle`. Der eigene Modellrasterer (`model/raster.cpp`) wiederholt schon immer. Wiederholt wird nur bei eigener Textur mit Zweierpotenzen als Maßen: von den 25.536 Bildern in `texture.pak` und `texture03.pak` sind 4 keine (darunter `BOTTLE.TGA`, 160 x 128), und Karten ohne solche Größen füllen auf. Tests `gfx_soft_wrap`, `gfx_d3d9_readback`.

## Auflösungsmodus (Plan für Meilenstein 14)

- **Welt in voller Auflösung.** Gelände, Statics und Modelle werden direkt in der Ausgabeauflösung gerastert, nichts wird hochskaliert. Breitere Bildschirme zeigen mehr Welt. Offen für Meilenstein 3: ein Zoomfaktor der Kamera (Einstellung), damit die Welt in 4K nicht winzig wird; Vorschlag: Vorgabe so, dass die sichtbare Welthöhe der des Originals bei 768 Zeilen entspricht, mal Einstellung.
- **Oberfläche virtuell.** Die Oberfläche wird in virtuellen 1024x768 beschrieben (Vorgabe aus der Planung, in `Sacred.exe` noch nicht belegt) und mit einem Faktor für beide Achsen auf die echte Auflösung abgebildet (`make_ui_scale`): Faktor = min(Breite/1024, Höhe/768), wahlweise ganzzahlig (scharfe Pixel: auf den nächsten Faktor gerundet, solange höchstens 10 % überstehen, sonst abgerundet; verkleinerte das Abrunden um mehr als 25 %, bleibt der gebrochene Faktor) und nach oben begrenzt (Einstellung "Oberflächengröße").
- **Anker.** Jedes Element hat einen Anker (`Anchor`: Ecken, Kantenmitten, Mitte). `UiScale::place` hält den Abstand zum Bezugspunkt in virtuellen Pixeln mal Faktor: die Leiste bleibt unten mittig, die Karte oben rechts, Fenster wie Inventar und Questbuch mittig. Getestet in `gfx_ui_scale` für 1080p, 2560x1080 und 4K. Die Prüfansicht `-preview gfx` zeichnet ihre Oberfläche so.
- **Maus.** `UiScale::to_virtual` rechnet Bildschirmpunkte in virtuelle Koordinaten zurück, die Oberfläche prüft Treffer nur virtuell. Bei Ankern außer Mitte rechnet das Element selbst mit seinem Anker zurück (Meilenstein 10). Der Zeiger steht für die Mitte seines Fensterpixels (`pointer_in_picture`, +0,5), weil die Renderer einen Pixel nach seiner Mitte abdecken; sonst träfen Klicks am Rand bei gebrochenem Faktor einen Pixel daneben. Was am Zeiger hängt (Pfeil, Gegenstand, Hinweis), wird am ganzen Pixel gezeichnet (`pointer_pixel`). Test `gfx_pointer_hits_the_pixel_shown` vergleicht Bild und Treffer über das ganze Fenster.
- **Sprites und Schriften.** Oberflächentexturen werden mit `Linear` skaliert, bei ganzzahligem Faktor wahlweise `Point`. TTF-Schriften aus `font/` werden in der Zielgröße (virtuelle Größe x Faktor) gerastert, nicht hochskaliert (Meilenstein 10).
- **Optionsmenü.** Auflösung, Fenster/randlos/exklusiv, VSync, Oberflächengröße; `apply_display` wechselt ohne Neustart. Speichern in einer eigenen Einstellungsdatei (Meilenstein 13/14).

## Fenster: Alt+Enter, Maus einfangen, Hintergrundmodus

- Alt+Enter (`engine/platform/window.cpp`, WM_SYSKEYDOWN mit Bit 29) schaltet zwischen Fenster und Vollbild um und setzt Enter dabei nicht als gedrückt, sonst löste es im Menü die gewählte Schaltfläche aus. Die Spielschale (`app/game_shell.cpp`) schreibt den neuen Modus wie die Optionen nach `sacred.ini`, der nächste Start beginnt so. Test `window_alt_enter_and_capture`.
- Maus einfangen (`Window::set_mouse_capture`, ClipCursor auf die Zeichenfläche, Vorbild re-gruntz): nur im laufenden Spiel (State::Playing), nicht in Menüs und nicht im Esc-Menü; eingefangen erst nach einem Klick ins Fenster, freigegeben bei Fokusverlust (Alt+Tab), Größen- und Lageänderungen ziehen den Rahmen nach. Im Hintergrundmodus nie.
- Hintergrundmodus (`core/background.h`): Fenster minimiert ohne Fokus; `Window::minimized()` meldet dann false, damit D3D9 und Software-Renderer weiterzeichnen und `-shot` ein Bild hat. Größenwechsel am minimierten Fenster über SetWindowPlacement, ohne es hochzuholen.

## Anzeige und Steuerung automatisch prüfen (`tests/test_display.cpp`)

Kein Handtest mehr (Vorgabe 05.12.2026; re-playbook Handbuch Abschnitt 22). Alle Fälle laufen im Hintergrundmodus, die ohne Spieldaten auch im GitHub-Workflow. Kein SendInput, kein SetCursorPos, kein ClipCursor und kein exklusives Vollbild im Test: Eingaben gehen per SendMessage/PostMessage an das eigene unsichtbare Fenster, Bilder kommen aus dem Bildspeicher des Software-Renderers.

| Pflichtfall (Handbuch 22) | Testfall |
|---|---|
| 1 Skalierung, 10-%- und 25-%-Grenze, Faktortabelle | `display_scale_table`, `display_scale_limits`, `ui_integer_scale_rounding` |
| 2 Maus hin und zurück | `display_mouse_roundtrip` (ohne Daten), `ui_scale_clicks` (Menüknöpfe, mit Daten) |
| 3 Fenster und randlos | `display_window_style` (unsichtbar: WS_POPUP, Lage gleich rcMonitor, zurück mit Titelleiste), `display_window_modes` (minimiertes Fenster des Hintergrundmodus) |
| 4 Alt+Enter | `display_input_messages`, `window_alt_enter_and_capture`: einmal umschalten, gehalten nicht, Enter keine Taste, WM_SYSCHAR verschluckt, Enter allein bleibt Taste |
| 5 Mausfang | `display_mouse_capture`: `mouse_capture_wanted` als reine Funktion; scharf erst nach Klick, frei bei WA_INACTIVE, WM_KILLFOCUS, WM_ENTERSIZEMOVE und im Menü, Rechteck gleich Zeichenfläche, ClipCursor nie gerufen |
| 6 Ränder | `display_backdrop` (ohne Daten: Mittel über Blöcke, Blaugrau für Durchsichtiges, Rechteck deckt 4:3 und mittig, Bildkante an off_x/off_y), `display_menu_borders` (Hauptmenü offscreen, Randpixel nicht schwarz und dunkler als die Mitte) |
| 7 Eingaben | `display_input_messages`: Maus, Tasten, UTF-8-Text, Mausrad mit kleinen Schritten, Fokusverlust löst alles einschließlich Alt |
| 8 Kamera-Drehgeschwindigkeit | entfällt: Sacred dreht die Kamera nicht; das Mausrad (Zoom) sammelt kleine Schritte (Fall 7) |
| 9 Geräteverlust | `gfx_d3d9_readback` (erzwungener Reset behält Texturen und Bild) |
| 10 Hintergrundmodus | `display_window_modes`, `display_window_style`: Fenster nie vorne, Vordergrundfenster des Benutzers unverändert |

## Messwerte

Entwicklungsrechner, NVIDIA GeForce RTX 3090, Windows 11 über Remotedesktop (Desktop 1814x790), `sacred.exe -preview gfx` (Gelände aus 392 Dreiecken, zwei Flächen und Fächer mit Z, fünf additive Lichter, drei Alpha-Sprites, Oberfläche mit 30 Sprites und Clipping), Bilder pro Sekunde aus dem Log:

| Auflösung | Direct3D 9, VSync an | Direct3D 9, VSync aus | GDI |
|---|---|---|---|
| 1280x720 Fenster | 58 bis 65 | | 30 |
| 1814x790 randlos | 63 | 4.540 bis 4.620 | 24 |
| 1814x790 exklusiv | 32 bis 36 (Remotedesktop) | 4.590 bis 5.390 | |
| 1920x1080 Fenster | | 3.750 bis 4.820 | 13 |
| 2560x1080 Fenster | | 4.590 bis 4.750 | 13 |
| 3840x2160 Fenster (größer als der Bildschirm) | | 4.640 bis 4.870 | 3 bis 4 |

Umschalten zur Laufzeit geprüft (Tasten per `PostMessage` an das Fenster): Alt+Enter Fenster → randlos → Fenster, F2 auf 1920x1080 und 2560x1080, F3 VSync aus, Alt+Enter randlos; dasselbe mit `-renderer gdi` und mit `-exclusive` (Remotedesktop bietet nur einen Modus, 1280x720 fehlt, gewählt wird 1814x790; zurück ins Fenster mit der zuletzt per F2 gewählten Größe). Kein Fehler, keine verlorenen Texturen.

Die Prüfansicht Texturen (`-preview textures -gallery 400`) läuft jetzt über den Renderer; die Aufnahmen über D3D9 und GDI sind bitgleich (md5 `e8e6f64018df210798a2d5bdbea3069d`).

Bilder unter dem Bilderordner: `m3-gfx-d3d9-720p.png`, `m3-gfx-gdi-720p.png`, `m3-gfx-d3d9-4k.png` (3840x2160 aus dem Bildspeicher), `m3-gfx-d3d9-2560x1080.png`, `m3-gfx-d3d9-randlos.png`.

## Prüfung der Importe

`dumpbin /imports .local/bin/sacred.exe` (VS 2022, 14.44, 05.12.2026): nur `GDI32.dll`, `USER32.dll`, `KERNEL32.dll`, 103 Funktionen. `d3d9.dll` wird nicht statisch importiert (kein Treffer für d3d9). Neu durch dieses Modul: `MonitorFromWindow`, `GetMonitorInfoA` (ab Windows 2000/98), `SetWindowLongA`, `SetWindowPos`, `IsIconic`, `IsWindowVisible`, `LoadLibraryA`, `FreeLibrary`, `GetProcAddress`. Keine API ab Vista; `SetProcessDPIAware` erscheint nicht in der Importtabelle (nur `GetProcAddress`). Die übrigen Importe stammen aus der statischen CRT von v141_xp (`InitializeSListHead`, `GetModuleHandleExW` ab XP, `EncodePointer`/`DecodePointer` ab XP SP2). `dumpbin /headers`: Betriebssystem- und Subsystem-Version 5.01. `sacred_test.exe` importiert dieselben drei DLLs.

## Tests (`tests/test_gfx.cpp`)

| Fall | Prüft |
|---|---|
| `gfx_letterbox` | 4:3 in 1080p, 16:9 in 4K, 4:3 in 21:9, 21:9 in 16:9, ganzzahlig, leere Größen |
| `gfx_ui_scale` | Faktor und Lage für 1080p, Anker unten/oben rechts/oben links auf 2560x1080, ganzzahlig in 4K, Maus zurück, Begrenzung |
| `gfx_soft_blend` | Mischformeln, Modulation, Rundung A4R4G4B4 |
| `gfx_soft_clip` | Clipping-Rechteck genau, außerhalb nichts |
| `gfx_soft_coverage` | Rechteck aus zwei Dreiecken und Fächer aus 13 Dreiecken: kein Pixel doppelt, keine Lücke |
| `gfx_soft_sprite_scaling` | Point 2x2 auf 8x8, Quellrechteck, Linear, Texel x Farbe, A4R4G4B4, Freigeben |
| `gfx_soft_depth` | Z-Test kleiner-gleich, Schreiben, `DepthMode::Test` schreibt nicht, `begin_frame` löscht |
| `gfx_soft_present_image` | Ränder, Lage, gleich groß Pixel für Pixel, Auslesen |
| `gfx_d3d9_readback` | unsichtbares Fenster, D3D9-Gerät, Szene mit allen Mischmodi, Sprites (A8R8G8B8 und A4R4G4B4), Z und Scissor; Bildvergleich gegen den Software-Pfad (0 Abweichungen), Reset behält Texturen und Bild. Ohne D3D9 übersprungen, nicht gescheitert |

## Offene Punkte

- GDI-Pfad langsam bei großen Auflösungen (13 Bilder/s in 1080p, 3 in 4K). Möglich: Schnellweg für achsparallele Sprites, Spannen je Zeile statt Begrenzungsrechteck, Ganzzahl-Interpolation. Für Rechner ohne D3D9 (XP-Testrechner mit sehr alter Karte) reicht vermutlich 1024x768.
- Echter Geräteverlust (Alt+Tab im exklusiven Modus, Sperrbildschirm auf XP) ist nur über den Code-Pfad abgedeckt, nicht ausgelöst getestet; ausstehend auf dem XP-Testrechner (mit Sperre).
- Rendermaßstab (Bildspeicher kleiner als das Fenster, hochgestreckt, für schwache Karten in 4K) fehlt; bräuchte `D3DSWAPEFFECT_COPY` mit Zielrechteck oder ein Zwischenziel in `D3DPOOL_DEFAULT` (dann beim Reset neu anlegen).
- Mehrere Monitore: das Gerät nimmt immer `D3DADAPTER_DEFAULT`, randlos nimmt den Monitor des Fensters. Für Vollbild auf einem Zweitmonitor den Adapter per `GetAdapterMonitor` wählen.
- Mipmaps für verkleinerte Texturen (Welt weit herausgezoomt) fehlen.
- Fällt D3D9 zur Laufzeit dauerhaft aus (Reset scheitert immer), gibt es noch keinen Wechsel auf GDI ohne Neustart.
- `present_image` mit Kacheln und linearem Filter hat an Kachelgrenzen leichte Nähte (nur Bilder größer als die größte Textur, auf heutigen Karten nie).
- Kamera-Zoom der Welt und die Oberfläche nach Ankern sind Plan (oben), Umsetzung in Meilenstein 3, 10 und 14.

## Integration

Geänderte bestehende Dateien:
- `engine/platform/window.h/.cpp`: Konstruktor mit viertem Parameter `visible = true` (Vorgabe, bestehende Aufrufe unverändert); neu `set_windowed`, `set_borderless`, `set_popup`, `monitor_size`, `minimized`, `take_fullscreen_toggle` (Alt+Enter, geht nicht mehr an `DefWindowProc`, kein Warnton über `WM_SYSCHAR`), `take_resized`; `WM_GETMINMAXINFO` hebt die Größengrenze an; `SetProcessDPIAware` beim ersten Fenster über `GetProcAddress`; nach dem Anlegen wird die echte Zeichenfläche gelesen. `present` unverändert.
- `app/options.cpp`: `run_image_view` gibt das Bild über den Renderer aus (`DisplayControl`, `present_image`), Alt+Enter schaltet um, `-shot` speichert das ausgelesene Bild des Renderers (bei leerem Ergebnis wie bisher das Software-Bild). Signatur unverändert, bestehende Prüfansichten laufen ohne Änderung über D3D9.
- `app/app.h`: nur der Kommentar zu `run_image_view`.

Neue Dateien: `engine/gfx/*`, `app/display.h/.cpp`, `app/preview_gfx.cpp`, `tests/test_gfx.cpp`, diese Datei. `engine/CMakeLists.txt` bleibt unverändert: `d3d9.dll` wird dynamisch geladen, keine weitere Bibliothek.

Für den Integrations-Agenten: in `docs/xp-build.md` die Zeile `engine/gfx/` in die Tabelle "Aufbau" aufnehmen, bei `app/` die Optionen `-renderer`, `-fullscreen`, `-exclusive`, `-vsync` nennen und den Satz "Bis der D3D9-Pfad steht, zeichnet die Engine in ein 32-Bit-Image und gibt es per GDI aus" ersetzen; im Stand Meilenstein 3 und 14 auf diese Datei verweisen.

## OpenGL on Linux

Default since SAC-6622: `-renderer auto` takes OpenGL 3.3 core, `gdi` forces the software renderer. It stands on the OpenGL parts of anvil (`re/gl`), without a loader library.

- **Window:** `sacred::Window` comes with an OpenGL context (`window_sdl.cpp`). Without one (no OpenGL 3.3, or the shader does not compile) the software renderer draws and the log names the reason. Its first picture opens the window again without the context, because such a window cannot show a finished picture.
- **Same picture:** `GlRenderer::add` prepares a triangle like `SoftRenderer::triangle` (corners on 1/16 pixel, orientation, inverse area) and puts it into a buffer. The pixel shader interpolates and samples with the formulas of the software renderer. The interpolation of the card rounds differently: with it up to 0.34 % of the pixels differed, in rows of shadows whose samples fall exactly between two texels.
- **Blending** is the card's, OpenGL 3.3 cannot read the target pixel in the shader. An NVIDIA card is exact in all modes. llvmpipe (Mesa on the processor) is exact except for alpha blending, where it is off by up to 2 steps of 255. So the `hardware_*` cases allow 2 steps on Linux where alpha blending takes part, everything else has to be equal.
- **Changing textures:** OpenGL keeps the order of draws and uploads. The renderer only draws what it collected before a texture in use changes.
- **Compared with the software renderer** (30 December 2026, RTX 3090 through the D3D12 driver of Mesa in WSL): in the 16 pictures of an autopilot run up to section `07_quest` at most 0.039 % of the pixels differ, single pixels at edges in depth. The picture in the load menu is left out, it depends on the time of the run and also differs between two runs with the same renderer. All checksum lines of the report are equal.
