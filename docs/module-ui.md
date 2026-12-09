# Modul ui: Oberfläche und Menüs (Meilenstein 10, erster Teil)

Stand 05.12.2026. Paket `engine/ui/` mit Prüfansicht `sacred.exe -preview menu` und Test `tests/test_ui.cpp`. Umfang: Schriften (TTF über GDI in Texturseiten), Textausgabe, Bausteine im Sofortmodus, Abbildung der virtuellen 1024x768 auf beliebige Auflösungen, Hauptmenü mit Untermenüs, Abfrage vor dem Beenden, Heldenwahl mit drehenden Modellen, Ladebildschirm, Optionsmenü mit Einstellungsdatei, Abspann, bewegtes Wasser der Menüs. Nicht enthalten: Leiste, Inventar, Questbuch, Karten (zweiter Teil von Meilenstein 10).

## Quellen und Kennzeichnung

- **OpenSacred** (`_extern/zarcsis-OpenSacred`, Apache-2.0/MIT): `docs/re/menus.md` (Hauptmenü, Heldenwahl, Wasser, Ton, Optionsfenster, Abspann, Abfrage, Wörter der Knöpfe), `docs/re/interface.md` ("The images' table at run time", "The fonts' pen and the kerning", "The wrapped texts' lines", "The info lines"), `docs/re/equipment.md` ("The choice of the hero's figures"), `docs/re/character.md` (Namen der Grundwerte), `docs/re/questbook.md` (Systemschrift), `docs/02-data-formats.md` §3.1, §6.7, §6.8, §11.
- `docs/re/window.md` und `docs/re/cursor.md` gelesen: sie betreffen Fensterzustände des laufenden Originals und den Mauszeiger im Spiel, für dieses Paket nicht gebraucht (Zeiger offen, siehe unten). openheilig `formats/ui-taskbar.md` gehört zur Leiste (zweiter Teil). sacred-bild (GPL-3.0) nicht benutzt.
- **re-silver** (eigenes Projekt, Bauweise): Einstellungsdatei neben der Exe mit `schlüssel = wert` und denselben Funktionsnamen (`parse_settings`, `format_settings`, `load_settings`, `save_settings`, `default_settings_path`).
- **GOG-Exe 2.28**: drei Tabellen am PE-Abbild selbst gelesen (Abbildung VA auf Dateistelle über die Sektionstabelle, Bildbasis `0x400000`, Python-Skript im Scratchpad, nur gelesen), Ergebnisse unten mit Adresse.

Kein Code übernommen. **belegt** heißt: am Datensatz der GOG 2.28 oder an der Exe selbst geprüft (Test oder eigene Lesung mit Adresse). **vermutet** heißt: aus einer Quelle übernommen, dort belegt, hier nicht nachprüfbar, oder eigene Schätzung (so genannt). Spieltexte stehen in keiner Repo-Datei, nur Kennungen.

## Aufbau

| Datei | Inhalt |
|---|---|
| `engine/ui/font.h/.cpp` | `FontLibrary` (TTF per `AddFontResourceExA` mit `FR_PRIVATE`), `GlyphFont` (eine Schrift in einer Pixelgröße, Glyphen über `GetGlyphOutlineW` in Seiten zu 1024x1024, beim ersten Gebrauch), `FontCache`, Schrifttabelle des Originals (`original_font_pixels`), UTF-8 |
| `engine/ui/text.h/.cpp` | `TextPainter`: Breite, Zeile, Umbruch mit Blocksatz, Farbmarken `<colorw=AARRGGBB>`, Verlauf und Kontur |
| `engine/ui/ui.h/.cpp` | `UiInput`, `Ui` (Sofortmodus: Abbildung über `UiScale`, Treffer, Zeichenhilfen), `UiImages` (Stücke der Interface-Bildtabelle der Exe und ihre Atlanten), `make_soft_rect` |
| `engine/ui/widgets.h/.cpp` | Knopf mit vier Zuständen, Haken, Regler, Klappliste mit Liste, Rahmen, Titelleiste, Trennleiste, Eingabefeld (Anzeige), Menüzeile |
| `engine/ui/menu_water.h/.cpp` | `MenuWater`: Wellengitter 64x64, Tropfen, Projektion, drei Durchgänge |
| `engine/ui/hero_figures.h/.cpp` | Figurentabelle, Kamera der Heldenwahl, `HeroFigures` (Modelle über `engine/model`) |
| `engine/ui/frontend.h/.cpp` | `Frontend`: Zustandsautomat der Bildschirme, Ereignisse an die Anwendung |
| `engine/ui/frontend_assets.h/.cpp` | Texturen der Menüs im Renderer: zusammengesetzte Hintergründe, unscharfe Randfüllung, Ladebilder, Figurenbilder |
| `engine/ui/bmp.h/.cpp` | BMP-Leser (24, 32, 16 Bit 5-5-5; von unten und von oben) |
| `engine/ui/settings.h/.cpp` | `UiSettings`, `sacred.ini` |
| `app/preview_ui.cpp` | Prüfansicht `-preview menu` |
| `tests/test_ui.cpp` | 9 Fälle, siehe unten |

Abhängigkeiten: `gfx` (Renderer, `UiScale`), `model` (Figuren), `gamedata` (Texte, Heldenvorlagen, `Items.pak`), `assets`, `core`. Windows-Header nur in `font.cpp` (GDI). `Frontend` läuft ohne Renderer und ohne Texturen (nur Ablauf), so prüft der Test die Zustandswechsel ohne Fenster.

## Schriften

| Befund | Herkunft |
|---|---|
| Schrifttabelle bei VA `0xA1CDB4`, 7 Einträge zu `0x44` Byte: `char[32]` Name, bei `+0x40` u16 Punktgröße, u8 AA, u8 FF. Werte: 1 AntiquaSSK 13, 2 Carolingia 12, 3 AntiquaSSK 16, 4 Carolingia 20, 5 Carolingia 16, 6 Carolingia 18, 7 AntiquaSSK 8, alle AA 1 FF 1 | belegt, selbst an der Exe gelesen (deckt sich mit OpenSacred questbook.md und interface.md) |
| Pixelgröße des Gevierts `MulDiv(Punkt, 96, 72)`: 17, 16, 21, 27, 21, 24, 11 | OpenSacred interface.md, vermutet; Test prüft die Rechnung |
| AntiquaSSK bei 17 Pixeln: `tmHeight` 20, Leerzeichen `tmHeight / 4` = 5 | belegt (Test `ui_fonts_raster`), wie OpenSacred es fürs Original misst |
| Schrittregel: Buchstabe rückt um seine ganzzahlige Breite (`GetTextExtentPoint32W`) plus 1 vor, Leerzeichen um `tmHeight / 4`, keine Unterschneidung | OpenSacred interface.md, vermutet; umgesetzt in `text.cpp` |
| `texture.pak` Satz 19 `FONT_SYSTEM.TGA`: 256x256, nur Alpha 0 und 255 (Bitmap-Schrift 8x10, Codepage 437 laut OpenSacred questbook.md) | Größe und Alpha belegt (Test `ui_font_textures`), Aufbau vermutet |
| `texture.pak` Sätze 20 bis 51 `FONT_TTF01..32.TGA`: 32 einfarbige Platzhalter, alle 65.536 Texel `0xFCCC` | belegt (Test). Die Glyphenseiten entstehen im Original zur Laufzeit; weitere Bitmap-Schriften gibt es in `texture.pak` nicht (Namenssuche nach `FONT`) |
| Hauptmenü: Carolingia, Schrift 4 (27 Pixel). OpenSacred nennt "etwa 29 Pixel hoch" und "Ancaria Campaign" 233 Pixel breit (Spalten 395 bis 628); mit Schrift 4 und der Schrittregel misst die Engine 236 | Breite belegt (Test), Zuordnung zu Schrift 4 vermutet; Höhe der Buchstaben am Bild des Originals stimmig (Abgleich mit Bildern, Frage 3) |
| Tafel der Heldenwahl, Knöpfe, Felder: Schrift 1; Beschriftungen der Optionen: Schrift 3; Titel: Schrift 7; Abspann: Schrift 3 | OpenSacred menus.md, vermutet |

Rastern wie das Original (belegt an der Exe 06.12.2026, cFontTTF; `engine/ui/font.cpp`): Schrift über `CreateFont` mit Höhe `-MulDiv(Punkt, 96, 72)`, Gewicht 500 und `ANTIALIASED_QUALITY` (Schalter AA der Tabelle; `0x64B506`). Jede Glyphe zeichnet `DrawTextA` weiß auf Schwarz (OPAQUE) in eine 32-Bit-Fläche ab (1, 1), Maß aus `DT_CALCRECT` (gw x gh, mindestens 2 x 2; `0x64B6E1`). Die Deckung wird 4 Bit: Weiß 15, Schwarz 0, sonst der abgeschnittene Mittelwert der 4-Bit-Kanäle, mindestens 1 bei Summe > 1 (`0x64BAE0`, Seiten ARGB4444 vermutet). Die Zelle (gw+2) x (gh+2) mit 1 Pixel Rand liegt in einer 256er-Seite; gezeichnet wird ein Quad von (gw+1) x (gh+1) Pixeln ab dem Stift, UV von Zelle 1,0 bis gw+1,5 (`0x64B8B6`), mit linearer Filterung (Schalter FF, `0x643605`), Vorschub gw+1 (`0x64C4EF`). Weil D3D die Pixel an ihrer Ecke abtastet, liest Pixel px die Zelle bei 1 + px * (gw+0,5) / (gw+1); die Striche werden dadurch rund einen Pixel breiter und an den Kanten halb gedeckt. Die Engine rechnet genau diese Abtastung beim Rastern auf der CPU aus (`original_glyph`) und zeichnet das Ergebnis Pixel für Pixel; gegen das Orakel (Hauptmenü) stimmen Strichstärke, Form und Breite. Früher: `GetGlyphOutlineW` mit `GGO_GRAY4_BITMAP`, deutlich dünner. Die Bemerkung unten zu AntiquaSSK bei 17 Pixeln gilt weiter: GDI glättet sie mit `ANTIALIASED_QUALITY` nicht, das Original also auch nicht.

Zielgröße: jede Schrift wird in `virtuelle Größe x Oberflächenfaktor` gerastert (`TextPainter::font`), Glyphen auf ganze Pixel gesetzt. In 4K (Faktor 2,8125) ist die Hauptmenüschrift also 76 Pixel groß gerastert, nicht hochskaliert. Ändert sich der Faktor (Fenstergröße, Optionen), verwirft `Frontend::frame` den Schriftzwischenspeicher samt Texturen.

## Abbildung und Anker

- Virtuelle Fläche 1024x768 (`gfx/viewport.h`, `make_ui_scale`): ein Faktor für beide Achsen = min(Breite/1024, Höhe/768), wahlweise ganzzahlig, wahlweise nach oben begrenzt (Einstellung `ui_scale`). Die Menüs sind ganze 4:3-Bilder und sitzen mit Anker Mitte.
- Treffer werden auf dem Bildschirm geprüft (`Ui::hover`: virtuelles Rechteck über `UiScale::place` mit seinem Anker), damit jeder Anker trifft. Test `ui_scale_clicks`: in 1024x768, 1920x1080, 3840x2160 und 2560x1080 lösen die Mittelpunkte aller sieben Hauptmenüeinträge ihre eigene Wirkung aus, ein Klick 4 Pixel links neben "Optionen" nichts, Figur und Knopf der Heldenwahl treffen; mit Höchstfaktor 1 sitzt das Menü in 4K 1:1 in der Mitte und trifft ebenfalls.
- Ränder breiter oder hoher Schirme (eigene Festlegung): das Bild des Bildschirms auf 32x24 verkleinert (über dunklem Blaugrau gemischt, `make_backdrop`), linear gefiltert über den ganzen Schirm gestreckt und abgedunkelt; dazu ein weicher Schatten von 64 virtuellen Pixeln am Rand des 4:3-Bildes. Das Wasser wird auf das 4:3-Rechteck beschnitten (sein Gitter reicht ohnehin nur so weit).
- Hintergründe aus 12 Kacheln werden vor dem Hochladen zu einem Bild von 1024x768 zusammengesetzt (`assemble_background`): beim Skalieren entstehen so keine Nähte an den Kachelgrenzen (wie OpenSacred docs/02 §11 es für 4K beschreibt).

## Bausteine

Sofortmodus: jeder Bildschirm ruft je Bild seine Bausteine auf, die Eingabe auswerten und zeichnen. `Ui` merkt den aktiven Baustein (Druck begann über ihm) und eine offene Klappliste.

| Baustein | Aussehen (Stücke der Bildtabelle) | Herkunft |
|---|---|---|
| Knopf | 281 über das Rechteck gestreckt, 280 links (45 breit), 282 rechts (46 breit) außen; Wort in Schrift 1 mittig, Füße auf `y + dy + floor(h/2) + 8` (dy -4 Heldenwahl und Abfrage, -3 Optionen und Abspann); weiß, unter der Maus (255, 255, 128), gesperrt (127, 127, 127) | OpenSacred menus.md "The buttons' words", vermutet. Gedrückt: Wort einen Pixel tiefer, Knopf abgedunkelt (eigene Festlegung, das Original hat kein Bild dafür) |
| Haken | 323 an, 272 aus (35x36), schaltet beim Drücken; Schein unter der Maus (8 versetzte additive Kopien statt 49) | menus.md "How the controls work", vereinfacht |
| Regler | 263 "-" (37x37), 265 "+" (40x37), 264 Schiene dazwischen, 262 Knauf (30x37); innere Bahn ab x + 52, Breite w - 107; Druck auf "-"/"+" eine Stufe, sonst an die Stelle, Ziehen | menus.md (cUI_Scrollbar), vermutet |
| Klappliste | 281 über die Leiste, 324 und 325 an den Enden; Druck auf die Leiste oder 36 Spalten daneben öffnet; Liste: Kasten (31, 31, 31) Alpha 175 ab 8 Spalten links, 28 Zeilen unter der Leiste, Einträge 22 Pixel Abstand, erste Grundlinie Leiste + 46, Eintrag unter der Maus gelb; die offene Liste nimmt jeden Druck | menus.md "The choice of the hero" (Schwierigkeit), vermutet |
| Rahmen Art 1 | 314/315 Krone oben, 316/317 unten, 318 bis 321 Ecken, 311 Kanten oben, 313 Kanten unten ab 12 Zeilen unter dem Kästchen, 310 Seiten links, 312 Seiten rechts ab 15 Spalten außerhalb | Reihenfolge und Lage nach menus.md; Versätze aus den Stückgrößen abgeleitet (vermutet, Ecken links 41, rechts 39 breit nach der Breitenregel der Tabelle) |
| Titelleiste Art 2 | 342, 343 wiederholt `floor((w - 64)/32) + 1` mal, 344; Text Schrift 7 | menus.md; Grundlinie y + 20 geschätzt |
| Trennleiste | 296, 294 wiederholt, 297 zuletzt über das letzte Mittelstück | menus.md |
| Eingabefeld | 331 (31 breit), 333 gestreckt, 334; Einfügemarke "_" 0,3 s an, 0,3 s aus | menus.md; Tastatureingabe fehlt (offen) |

**Interface-Bildtabelle** bei VA `0x9ECEB0`, Einträge zu `0x54` Byte (u32 Nummer, u32 Art, `char[36]` TGA-Name, ab `+0x2C` vier f32 links, oben, rechts, unten einschließlich): die 36 benutzten Einträge selbst an der Exe gelesen (belegt), Werte unverändert in `ui.cpp`. Gespiegelte Einträge (rechts < links oder unten < oben) werden gespiegelt gezeichnet, Breite `|rechts + 1 - links|`, Texturkoordinaten bis `(rechts + 1)/256 + 1/512` (OpenSacred interface.md und docs/02 §6.7, vermutet). Am Orakel gemessen (`menus/m08`, Eckstücke 319 bis 321): gespiegelt zeigt der Pixel k den Texel `links - k` (bzw. `oben - k`), weil das Original an der Pixelecke abtastet; nur der erste Pixel, genau auf der Texelgrenze, rundet unter Wine je nach Lage auf den Nachbartexel. Vorher verschob die Engine das ganze Stück um einen Pixel und ließ davor eine Fuge (Spalte x1, Zeile y1 eines Kastens).

## Hauptmenü

| Wert | Herkunft |
|---|---|
| Hintergrund 4x3 Kacheln zu 256x256, Format 6: `GUI_OPTION1..12` (erstes Spiel, `texture.pak` Sätze 332 bis 343) bzw. `GUI_UW_OPTION1..12` (Addon, Sätze 344 bis 355) | belegt (Test `ui_background_tiles`). OpenSacred menus.md sagt, `texture.pak` fehle `gui_option1..12`; in der GOG 2.28 sind sie da (Widerspruch, am Datensatz entschieden) |
| Das Original 2.28 zeigt das Addon-Bild | OpenSacred menus.md, gesehen; vermutet. `-uw` wählt diese Ansicht, ohne `-uw` zeigt die Engine die des ersten Spiels |
| Himmel `UI_MAIN_SKY.TGA` (1024x256) hinter dem Bild des ersten Spiels, dessen Himmel durchsichtig ist | Textur belegt, Name in der Exe bei `0x9E3DC0` (neben `UI_MAIN_CENTER.TGA`); Lage oben ohne Bewegung ist eigene Schätzung |
| Einträge mittig um Spalte 512, Zeilenmitten 287, 319, 351, 383, 415, 447, 511 (479 leer); Texte `UI_MAINMENU_CAMPAIGN_SACRED`, `UI_MAINMENU_CAMPAIGN_ADDON`, `res:1042`, `1043`, `1045`, `1044`, `1046` | menus.md, gesehen; Texte belegt (Test). Lage belegt durch Bilder des Originals (Abgleich, Frage 3): die Grundlinie steht 2 Pixel über `Mitte + Versalhöhe / 2` (`draw_menu_item`) |
| Goldener Verlauf (245, 192, 71) nach (138, 98, 30), dunkle Kontur; unter der Maus (255, 255, 255) nach (255, 247, 197) mit weichem hellem Schein dahinter; Einblenden über 0,3 s | menus.md, gesehen; Konturbreite, Schein und Einblenddauer geschätzt |
| Mehrspieler: `UI_MAIN_LAN2`, `UI_MAIN_INET_CLOSED`, `UI_NET_OPENNET`, Zurück (Zeilenmitten 319, 351, 383, 447); Extras: `UI_MAIN_CREDITS`, `UI_MAIN_INTRO`, `UI_MAIN_INTRO_UW`, Zurück (287, 319, 351, 415) | Raster des Hauptmenüs, am Orakel gemessen (`menus/m02`, `m04`, Test `ui_submenus_vs_oracle`); die Zahlen 276, 309, ... in menus.md sind die Oberkanten der Schrift. Zurück-Text `UI_NET_BACK` vermutet |
| Beenden schließt ohne Frage; Esc im Hauptmenü fragt eine von acht Fragen `UI_BUSY_REALLY_QUIT1..8` mit OK (`res:1024`) und Abbrechen (`res:1025`) | menus.md (`0x712410`), vermutet |
| Abfrage: Schirm abgedunkelt, Kasten (288, 288)-(736, 480), Rahmen um (320, 320)-(704, 448), Frage weiß | menus.md; Knopfzeile 437 und Abdunklung 50 % geschätzt; kein Bild des Originals gefunden (weiter vermutet) |
| Fassung unten rechts klein | menus.md (dort "2.28 ASE"); hier steht der Name der Engine |
| Trefferfläche je Eintrag 320x32 mittig | eigene Festlegung (die des Originals ist nicht gelesen) |

### Einträge des Hauptmenüs an der Exe (belegt 06.12.2026, S2)

Am Code der GOG-Exe gelesen (Disassembly, ohne Ghidra-Analyse), gegen die Orakel-Bilder `slice1a` geprüft. Ersetzt die Zeilen "Goldener Verlauf" oben, die aus OpenSacred stammen.

- Klasse `cUI_StaticText64FX` (vtable `0x897758`), angelegt mit `0x754490(Name, Rechteck, Eltern, Schrift 4, Text, Klick, Flags 0x80605)` bei `0x713993` (und `0x7144E3` für Load Game); Rechteck x 384, Breite 256, Höhe 30, je 32 tiefer. Schrift 4 = Carolingia 20 Punkt (Tabelle `0xA1CDB4`). Flag 0x400 = Leuchten unter der Maus; 0x200 unbekannt. Es gibt keinen ausgegrauten Zustand: Load Game ist ohne Spielstände gleich gezeichnet.
- Zeichnen `0x754900` in vier Durchgängen. Zeit t = QueryPerformanceCounter / Frequenz in Sekunden (`[0xCD7A58]`, `0x64159B`).
  1. Schatten: Rechteck um (+4, +2), Farbe 0xA0000000.
  2. Grundschrift: Textur `fx_multiTexBase06.tga` in Bildschirmkoordinaten, u = x / 512 + sin(0,024 t), v = y / 512 + sin(0,032 t) (`0x65070A`, `0x64C5A3`, 1/512 bei `0x8906F0`), maskiert mit der Glyphenform, Farbe weiß, Mischung SRCALPHA / INVSRCALPHA.
  3. Schimmer: Textur `fx_multiTexGlow01.tga`, u = x / 512 + sin(0,033 t), v = y / 512 + sin(0,058 t), additiv (SRCALPHA / ONE).
  4. Nur mit Flag 0x400: Wert g (+0x80) wird 1, solange die Maus im Rechteck ist, sonst sinkt er um 2 je Sekunde; bei g > 0 Textur `fx_multiTexGlow02.tga`, Grauwert trunc(g * 16), 36 Kopien mit Versatz dx, dy aus {-5, -3, -1, 1, 3, 5}, additiv, UV-Verschiebung wie Durchgang 3.
- Folge: Die Farbe der Schrift kommt aus der Textur, nicht aus einem festen Verlauf. Die Texturen wandern langsam über den Schirm (Perioden 108 bis 262 s), jeder Eintrag liegt über anderen Stellen; daher leuchten im Original einzelne Einträge wechselnd auf, ohne Zufall.
- Der Kreis hinter den Einträgen pulsiert nicht: in 24 Orakel-Bildern über 32 s pixelgleich. Der Hintergrund sind 12 Kacheln `cUI_Static2` (Schleife `0x713729`) und `UI_MAIN_SKY.TGA`, Flags 5; der Pulsmodus von `cUI_Static2::Draw` (`0x7537C0`, Flags 0x20000 oder 0x20000000) ist aus.
- Vermutet: Adressmodus WRAP für die Effekt-Texturen.

Gesperrt (blass, nicht anklickbar): Spiel laden (Meilenstein 13), die drei Mehrspielereinträge (Meilenstein 17), beide Intros (Paket video). Das Original kennt keine gesperrten Einträge. Pfeiltasten wählen, Eingabe löst aus, Esc geht zurück.

## Wasser der Menüs

Umgesetzt nach OpenSacred menus.md "The water" (dort am Code `0x75E6E0`, `0x75EF40`, `0x75ED40`, `0x75F7D0` belegt), hier vermutet; Einzelheiten im Kopf von `menu_water.h`. Belegt durch Nachrechnen (Test `ui_water`): mit (A, B, C, D) = (45, 1,43, 77,5, 14,4) fällt die Gittermitte auf Zeile 619, der ferne Rand auf 499, wie OpenSacred sie gesehen hat; Tropfen alle 1,5 bis 4 Sekunden; Wellen klingen ab, Punkte außerhalb der Scheibe bleiben still.

| Bildschirm | Grund | Spiegelbild |
|---|---|---|
| Hauptmenü erstes Spiel | `UI_MAIN_CENTER.TGA` | `UI_MAIN_REF.TGA` |
| Hauptmenü Addon | `UI_UW_MAIN_CENTER.TGA` | `UI_UW_MAIN_REF.TGA` |
| Heldenwahl Ancaria | `UI_CHAR_CENTER.TGA` | `UI_CHAR_REF.TGA` |
| Heldenwahl Unterwelt | `UI_CHAR_CENTER.TGA` | keines |

Das Original zeigt beim ersten Erscheinen des Addon-Hauptmenüs das Spiegelbild des ersten Spiels (menus.md); nicht nachgebaut. Vorzeichen der Höhendifferenzen in der Normale sind dort offen und hier eigene Wahl. `Vertex` hat kein 1/w, die Texturen des Grunds werden je Dreieck affin abgebildet (bei 63x63 Zellen nicht sichtbar).

## Heldenwahl

**Figurentabelle** bei VA `0x9E3248`, 8 Einträge zu `0x50` Byte, selbst an der Exe gelesen (belegt):

| Platz | Klasse | Item-Typen (+0x04) | Lage (x, y, z), Drehung | Fenster (l, o, b, h) |
|---|---|---|---|---|
| 0 | 2 Gladiator | 1726, 0, 4054 | (-100, -82,5, -59), -30 | 35, 320, 120, 320 |
| 1 | 1 Seraphim | 4008, 0, 4004, 4002, 4007, 4001, 4005, 4006 | (-86,67, -120, -26), -45 | 170, 220, 100, 290 |
| 2 | 9 Dämonin | 1242, 1246, 1220, 1224, 1222, 1221, 1219 | (-40, -92,5, -31), 0 | 300, 230, 120, 290 |
| 3 | 8 Zwerg | 1853, 0, 3009, 3010, 3012, 3011, 3008 | (6,67, -110, -31,3), -45 | 465, 330, 125, 200 |
| 4 | 5 Waldelfe | 0, 1743 | (40, -150, -14,3), -85 | 605, 240, 65, 230 |
| 5 | 3 Kampfmagier | 1716, 0, 0, 0, 3219 | (66,67, -110, -34,3), 45 | 680, 280, 75, 260 |
| 6 | 4 Dunkelelfe | 1865, 1862 | (100, -140, -20,6), -45 | 760, 250, 90, 220 |
| 7 | 6 Vampirin | 1726, 0, 0, 0, 4028 | (93,33, -82,5, -57), 0 | 860, 345, 90, 310 |

Die drei f32 bei `+0x34` (z. B. -80, 90, 40 beim Gladiator) liest laut OpenSacred kein Code. Aufbau der Einträge nach OpenSacred docs/02 §6.8, Werte selbst gelesen.

- **Kamera** (OpenSacred equipment.md, Code `0x6F50B0`, vermutet): Auge 100 vom Ursprung, Neigung -0,0592 rad, Z oben, waagerecht 69,7°, senkrecht 0,75 davon, Nahebene 10. Belegt durch Nachrechnen (Test `ui_figures`): die Füße des Gladiators fallen auf (101, 663), die aller acht Figuren auf ihre Sockel in `GUI_UW_CHAR_01..12` (Bild geprüft). Die Winkel sind nicht seitenrichtig; die Engine rendert deshalb in ein Bild mit dem Seitenverhältnis tan(34,85°)/tan(26,14°) = 1,42 und streckt es auf 4:3.
- **Händigkeit**: die Welt des Originals ist linkshändig (X rechts, Y zur Kamera, Z oben), der Rasterer von `engine/model` rechtshändig. `HeroFigures::render` spiegelt X für die Lage und legt die Kamera in den Modellraum (Drehung um 90° minus Winkel). Die Drehrichtung ist an Bildern der Prüfansicht verglichen: mit Drehung 0 blicken alle Figuren außer der Waldelfe zur Kamera; mit umgekehrtem Vorzeichen zeigt die Waldelfe klar den Rücken und der Gladiator blickt nach außen, mit dem gewählten halb seitlich. Belegt durch Bilder des Originals (Abgleich, Fragen 1 und 2): auch dort steht die Waldelfe mit dem Rücken zur Kamera, die Hand auf der linken Bildseite in der Hüfte; Kampfmagier blickt nach links, Dunkelelf nach rechts, die übrigen zur Kamera, wie in der Engine.
- **Bewegung** je Figur aus dem Platz der Tabelle in equipment.md (Gladiator 3, Seraphim 2, Dämonin 2, Zwerg 13, Waldelfe 8, Kampfmagier 5, Dunkelelfe 22, Vampirin 16), vermutet. Modell der Klasse: Name in `Items.pak` Satz = Klasse (`+0x37`), belegt für alle acht (Test).
- **Erstes Spiel**: `GUI_CHAR_01..12` hat sechs Felsen statt acht Sockel, eine Tabelle dafür gibt es in der Exe 2.28 nicht. Die sechs Klassen des ersten Spiels stehen auf Fußpunkten, die am Bild abgelesen sind (130, 566), (268, 530), (437, 508), (590, 510), (718, 545), (875, 603), Tiefe y = -150 + 0,328 (Zeile - 457) aus den Sockeln der Tabelle angepasst, Drehung wie in der Tabelle: eigene Schätzung, weiter vermutet (kein Bild der Heldenwahl von Sacred 1.0 mit sechs Felsen gefunden, Abgleich Frage 1).
- **Leuchten**: Figuren stehen dunkel, die unter der Maus und die gewählte leuchten (menus.md, gesehen). Das kommt aus dem Licht, nicht aus einer Tönung (`docs/module-model.md`, "Licht der Heldenwahl"). Ein Zielbild je Bild, Software-Rasterer, Höhe höchstens 1080 Pixel.
- **Tafel** (menus.md, dort am Code belegt; Lage hier belegt durch das ungeskalierte Bild des Originals, Abgleich Frage 1: Rahmen, Knopfzeile und Krone decken sich ohne Verschiebung): Füllung schwarz Alpha 159 über (300, 563)-(723, 730), Rahmen um (320, 583)-(703, 710), Trennleiste Zeile 683 ab Spalte 300; Zurück (`UI_NET_BACK`, vermutet) 368..463, Spiel starten (`res:1029`) 560..655 ab Zeile 698, gesperrt bis zur Wahl; Importieren (`UI_IMPORT`) 448..575 ab 646, hier gesperrt; Namensfeld 380..643 x 575..598 mit `UI_DEFAULT_<KLASSE>`, höchstens 63 Zeichen, jedes Zeichen erlaubt (auch `\ / : < > | * ? "` und Umlaute), bei längerem Text steht das Ende da; ein Klick auf eine andere Figur setzt die Vorgabe wieder, Start geht auch mit leerem Namen (laufendes Original, 06.12.2026; bei leerem Namen setzt die Engine die Vorgabe ein); Schwierigkeit als Klappliste 448..575 x 606..642 mit `UI_DIFFICULTY_BRONZE` und `_SILVER` (einem neuen Helden offen).
- **Beschreibung** unter der Maus statt der oberen Tafel: `res:1060` bis `1067` (Gladiator, Seraphim, Dunkelelfe, Waldelfe, Kampfmagier, Vampirin, Dämonin, Zwerg), Kasten 390x150 ab (316, 562), erste Grundlinie 580, Zeilen 20, Farbe (198, 202, 187), markierte Wörter (255, 255, 128), Blocksatz; nicht für die gewählte Figur (menus.md, gesehen). Alle acht Texte und Vorgabenamen sind belegt (Test).
- **Eigene Ergänzung**: oben mittig Klassenname (Text der Klassennummer) und die sechs Grundwerte aus der Heldenvorlage (`Templates/Hero0*.ptx`, Abschnitt `0xC7` @1055) mit den Namen `res:1090` bis `1095` (OpenSacred character.md). Das Original zeigt das nicht (belegt durch die Bilder, Abgleich Frage 1).
- **Ton**: nach einer halben Sekunde auf einer Figur ihre Vorstellung (17000 Gladiator, 18120 Seraphim, 16600 Dunkelelfe, 17370 Waldelfe, 17750 Kampfmagier, 18510 Vampirin, 21219 Dämonin, 21545 Zwerg), beendet beim Verlassen (menus.md, vermutet).

Spiel starten meldet `StartGame` (Klasse, Schwierigkeit, Name) und öffnet den Ladebildschirm.

## Charakterliste (Unterwelt-Feldzug)

`engine/ui/hero_list_screen.cpp`. Der Unterwelt-Feldzug zeigt statt der Klassen die Helden aus `save/hero00.pax` bis `hero07.pax` (Leser `gamedata/hero_save.h`), ohne Spiegelbild im Wasser und ohne Importieren. Im Mehrspieler bleibt die Klassenwahl.

| Was | Wert | Beleg |
|---|---|---|
| Platz n | Datei `heroNN.pax`, Lage, Drehung und Fenster vom Eintrag n der Figurentabelle | OpenSacred underworld.md (`0x70C4A0`, `0x70C7E0`); Zwerg und Dämonin auf 6 und 7 am laufenden Original |
| Figur | Modell der Klasse, Ausrüstung der Übersicht `0xC3`; hell unter der Maus und gewählt | OpenSacred (`0x6F4E60`), Bilder |
| Haltung | nach dem, was die Hände halten: Klasse 8 für eine Waffe in jeder Hand außer Schild, sonst Waffenart (`Weapon.pak +0x1E`) rechts, sonst links (`0x546F80`); Bewegungsplatz 1 + Klasse, Klasse 13 auf 235; Vampirin und Dunkelelfe 14 + Klasse bzw. 236 | OpenSacred motions.md und equipment.md (Tabelle `0x956E40`, `0x6F4C58`); Zwerg mit Platz 235 deckt sich mit dem Bild des Originals |
| Freier Sockel | `UI_SAVE_EMPTY` ("<empty>", wörtlich) in Schrift 3, Mitte (x + b/2, y + h/2 + 17), gelb unter der Maus; Klick wirkungslos | an den Bildern gemessen |
| Schild | (x, y + h - 38, b, 43), schwarz Alpha 159, gewählt `0x7F000068`; Name und "Level: n" in Carolingia 12 | OpenSacred (`0x6F15A0`), Bilder: (760, 432) und (860, 617), 90x43 |
| Farbe je Klasse | 1 `87CEFA`, 2 `E38217`, 3 `6C4CE5`, 4 `A020F0`, 5 `228B22`, 6/7 `B75555`, 8 `00FFFF`, 9 `FF6C00` | selbst gelesen, Exe `0x43C250` (Sprungtabelle `0x43C2AC`) |
| Medaille | Bild 414 + höchste gewonnene Schwierigkeit, `GUI_main_icons.TGA` ab (137, 18) alle 17 Spalten | Bildtabelle selbst gelesen |
| Wahl | ab Stufe 25; darunter nur der rote Hinweis `UI_ADDON_MINREQ`, solange die Maus darauf steht | OpenSacred (`0x70CA30`, `0x70F450`), nicht selbst gesehen |
| Gewählt | Name im Feld nur zum Lesen (Stück 332 statt Wappen), rotes Kreuz (Bild 129, `GUI_main_01.TGA` (165, 172), 16x16) bei (680, 578), Schwierigkeit bis eine über der höchsten gewonnenen (mindestens Silber), Start Game an | Bilder; Bildtabelle selbst gelesen |

Start Game meldet `StartGame` mit der Datei (`hero_file`); die Sitzung baut den Helden aus ihr (`game::HeroCharacter`) und lädt den Unterwelt-Skriptbaum der Klasse, Startplatz und Quests kommen aus dem Startskript (wie im Original, OpenSacred underworld.md "`IMPORT_DO`"). Aus der Datei kommen Stufe, Erfahrung, Gold, Punkte, Fertigkeiten, Kampfkünste, Ausrüstung und Rucksack. Nicht übernommen: Plätze der Kampfkünste in der Leiste, gewählter Waffensatz als Satz, Welt-Zustand `0xCD`, Statistik `0xC4`/`0xCE`, Hardcore. Die Tests `hero_save_*` vergleichen die Attribute mit den Werten, die das Original in die Datei geschrieben hat. Das Statistikfenster zeigt die Fertigkeiten wie das Original mit dem Anteil der Items, erhöhte blau. Angriff und Abwehr weichen noch ab (Zwerg 232 und 169, im Original laut OpenSacred 240 und 179: die Item-Wirkungen 845 und 848 fehlen den Regeln).

## Ladebildschirm

- `PAK/loading0.bmp`, `loading1.bmp` (erstes Spiel), `PAK/LoadingUW00.bmp`, `LoadingUW01.bmp` (Addon): belegt 1024x768, 24 Bit (Test `ui_bmp_loading`, auch `loadgame.bmp`, `savegame.bmp`). Das Ladebild trägt seinen Schriftzug selbst (am Bild gesehen), die Engine schreibt keinen.
- Welches Bild: belegt an der Exe (06.12.2026) und im Orakel (`docs/slice.md`). Beim Programmstart nach den Logos nimmt das Original den Einstellungsschlüssel `GFXSTARTUP`, beim neuen Spiel `GFXLOADING`; beide mit der Vorgabe `PAK\LOADING0.BMP` (Elfe mit Bogen, Logo, "Loading ..."), bei mehreren Einträgen zufällig einen (`0x81884B`, `0x818977`). `PAK\LOADGAME.BMP` (Medaillon) zeigt es nur beim Laden eines Spielstands aus dem laufenden Spiel (`0x61BB89`; Orakel `saves-run/s10`), dort ohne Schrittnamen mit einem durchlaufenden Balken (Füllungen 106 bis 658 Pixel). Beim Laden aus dem Hauptmenü zeigt es dagegen `loading0.bmp` mit den Schritten "Mixloader", "Initgame" und "Loading savegame" bei Füllungen von 44, 67 und 751 Pixeln, also rund 3, 6 und 94,9 Prozent (`saves-run/s16`, `s7-live/loading-*`); die früheren Videos zeigten also das Laden aus dem Spiel. Die Engine nimmt `loading0.bmp` als Vorgabe (`-loading 0`) unabhängig vom Feldzug; `-loading 1` und `2` zeigen die übrigen.
- Balken und Schrittname (`ui/loading_bar.h`), belegt an `dxDriver7_drawLoadingScreen` (`0x6468A0`, GDI): bei (105, 700), 813 x 35, links der gefüllte Teil aus RT_BITMAP 113 der Exe (rot), rechts RT_BITMAP 112 (leer); gefüllte Breite 23 - ftol(Prozent * -7,67), also 23 bis 790 Pixel. Text mit DrawTextA zentriert in (105, 700, 919, 735), Times New Roman, lfHeight 20, Gewicht 400, erst schwarz um (2, 2) versetzt, dann in R 248, G 232, B 165. Die Engine liest die beiden Bilder aus `Sacred.exe` als Daten (`assets/pe_resource.h`) und zeichnet den Text mit denselben GDI-Aufrufen. Schritte beim Programmstart (`0x816E4F` bis `0x8170E2`): leer 0, TypeManager 30, TextureLoader 50, still TextureManager 60, Fonts 70, Balancing 80, Ready 100 (Zustand `startup` im Ablauf). Gegen das Orakel: außerhalb des Schriftzugs 0 abweichende Pixel (`ui_startup_loading_vs_oracle`); den Schriftzug zeichnet Wine mit einer Ersatzschrift, dieser Vergleich wartet auf den XP-Testrechner.
- Ränder breiter Schirme wie bei den Menüs (unscharfes Abbild).

## Spielstände und Menü im Spiel

`engine/ui/saves_screen.cpp`. Aufbau nach OpenSacred menus.md ("The saves' window", "The menu over a game (Esc)"), am 06.12.2026 gegen Bilder des Originals 2.28 bei 1024x768 gemessen (Orakel `saves-run`, `s7-live`) und an den genannten Stellen selbst in der Exe gelesen. Vergleichspaare unter `~/.claude/screenshots/re-sacredgold/3414`.

- Hintergrund des Fensters: `UW_option_01..12.tga` (Namen ab `0x9E4784`), nicht die Kacheln der Optionen (`UW_option_1_*`).
- Immer drei Zeilen. Eine Zeile ohne Spielstand zeigt dreimal `UI_SAVE_EMPTY` ("<empty>") und ein graues Bild: das Original füllt es mit `0x5555` in A4R4G4B4 (`0x71DF61`), in der Engine `0x55555555`. Die Textausgabe liest dort `<` nicht als Farbmarke (`TextStyle::literal`). Im Spiel rollt die Liste höchstens bis Länge minus 2, im Hauptmenü bis Länge minus 3.
- Felder: linkes Ende links vor x 264, Mitte 384 breit, rechtes Ende dahinter, so breit wie die Mitte (`0x7382F0`); sichtbar von x 236 bis 677. Schrift 1 ab (269, Feld + 19).
- Namensfeld (`0x71E1AA`, Druck `0x71DBE9`, Rollen `0x71E59A`): nur die Namensfelder der Listenzeilen im Spiel nehmen Eingaben. Jede nicht gewählte Zeile zeigt ihren Namen oder den Platzhalter. Das Feld der gewählten behält seinen Inhalt, bis man in eine Zeile drückt oder rollt: beim ersten Öffnen einer Sitzung ist es leer, auch über einem Spielstand, beim nächsten steht das Getippte noch darin. Enter speichert, wenn das Feld vom Namen der Zeile abweicht, sonst lädt es (`0x71CE0B`).
- Der Platzhalter wird nicht Teil des Namens (Vorgabe der Karte 3481). Offen: OpenSacred liest, ein nie betippter neuer Spielstand heiße wie der Platzhalter; im Speicherpfad `0x71CFF1` wird der Feldtext unverändert genommen, was danach damit geschieht, ist nicht gelesen.
- Datumszeile: `"%s %s - %s %02d:%02d"` mit `UI_DATE_DATE`, Datum in der kurzen Form des Rechners, `UI_DATE_TIME` und Uhrzeit (`0x71E814`, Format ab `0x9E490C`).
- Vorschaubild: das letzte Spielbild ohne Menü darüber (`flow/save_store.h`, `SavePicture`), samt Oberfläche, höchstens eine Sekunde alt. Das Original nimmt es, wenn das Menü aufgeht.
- Menü im Spiel: Fenster (380, 284) 264 x 200, die Welt scheint darin mit 0,57 der Helligkeit durch (`0x6E000000`), außerhalb bleibt sie unverändert. Einträge flach in (230, 215, 173) mit dunklem Schatten, unter der Maus (249, 249, 249).
- Abfragen (`cUI_BusyDlg`): Schirm und Kasten (288, 288) 448 x 192 je `0xAF000000` (`0x722585`, `0x7229E0`; gemessen bleiben außen 0,28 bis 0,31), Frage in Schrift 1 mit der Grundlinie 373, Knöpfe 76 x 37 ab (384, 424) und (564, 424) (`0x7208F0`: erster ab x + 64, zweiter endet bei x + w - 64, Zeile y + h - 24).

Offen: das Fenster "Export" (`s12-export`) ist nicht gebaut, der Eintrag steht ohne Wirkung im Menü; die Dateien heißen `GAMEnn.RSG` (eigenes Format); während des Speicherns zeigt das Original `PAK\SAVEGAME.BMP`.

## Optionen und Einstellungsdatei

- Hintergrund: `UW_OPTION_1_01..12` (Addon, menus.md "The panels, the background and the buttons' looks", vermutet) bzw. `GUI_OPTION_BACKGROUND00..23` (erstes Spiel; Namen in der Exe ab `0x9E2EE4` als `GUI_Option_background%d%d`, Zeile und Spalte; Zuordnung vermutet).
- Aufbau (06.12.2026, an der Exe `0x718CA0`, Vorlage aus OpenSacred menus.md und eigener Lesung): sechs Kästen mit Füllung (schwarz, Alpha 159, auf allen Seiten 20 größer), Rahmen Art 1 und Titelleiste Art 2 (200 breit): Grafik (64, 64), Lautstärke (544, 64), Einsammeln (64, 288), Tonqualität (544, 288), Sonstiges (64, 512, 160 hoch), Internet (544, 512, 64 hoch); zwei Trennleisten bei (44, 310) und (524, 310), Breite 424. Hintergrund immer `UW_option_1_01..12`, auch in der Ansicht des ersten Spiels. Abbrechen (604, 644) und OK (804, 644), 95x37, kein gedrücktes Aussehen. Der linke Knopf hat den Text `UI_CANCEL` (Exe `0x719A01`), im englischen Orakel "Cancel".
- Schriftlage (07.12.2026, `menus/m08` und `m07`, Test `ui_options_vs_oracle`): die Zeile beginnt 2 Pixel unter dem Rechteck. Titel (Schrift 7, Oberlänge 10): Grundlinie Leiste + 12, auch bei Quicksave und Savegames. Beschriftungen (Schrift 3, Oberlänge 20): Grundlinie y + 22, linksbündige ab x + 1, rechtsbündige enden an x + w. Rest: Wine rastert AntiquaSSK 1 bis 2 Pixel anders als GDI (Breite, Unterlängen).
- Vorgaben ohne Schlüssel: Gegner verfolgen an (`0x81409D` schreibt `AUTOTRACKENEMY` 1), Autosave an (der Getter gibt ohne Schlüssel 1, `0x81B88C`, schreibt dabei aber 0 in den Speicher, `0x81B83F`: nach dem ersten Lesen und Abbrechen läse das Original 0; die Engine bildet das nicht nach), Musik 64 von 125 (`0x81B226`), in der Engine `music_volume = 51` (Prozent). Eine vorhandene `sacred.ini` behält ihre Werte.
- Steuerelemente: Haken und Auswahlknöpfe 35x36 (Bild 323 gesetzt, 272 leer), Regler 192x32 (Kartentransparenz, 255 Stellungen) bzw. 288x32 (Lautstärken, 126 Stellungen), Knauf bei x + 52 + trunc(f * (w - 107) - 15) an der Oberkante, "-" und "+" wiederholen beim Halten. Leuchten unter der Maus: 49 Kopien im Raster -6 bis 6, Alpha 3, additiv, nach dem Bild (Exe `0x732220`). Schlüssel der Settings.cfg und Vorgaben: Tabelle in `engine/ui/settings.h` (`GameOptions`), von der Engine klein in `sacred.ini` geschrieben. Lautstärke von Musik, Effekten, Sprache und der Ton-Haken wirken beim Ziehen und bleiben nach Abbrechen im Speicher (Original); alles andere verwirft Abbrechen.
- Noch ohne Wirkung im Spiel: Detailstufe, Kartentransparenz, Effekt- und Sprachlautstärke, Einsammel-Einstellungen, Tonqualität, Gewalt, FSAA, Datenfluss (nur gespeichert; `autosave` und der Kartennebel wirken, `GameShell` fragt `settings_.opt.autosave` beim Befehl 121 und `explore_map` bei der Übersichtskarte); `UI_CLICK01` beim Klick fehlt. Die Zeile "Display of violence" steht wie im Original nur, wenn die `Settings.cfg` im Spielordner `VIOLENCE` nennt und nicht als 2 (`0x81A180`); ohne die Datei bleibt sie, die GOG-Fassung liefert 0 mit (08.12.2026, Karte 3533). Die 3D-Stufe der Tonqualität zeigt die Engine immer: das Original versteckt ihren Knopf nur, wenn kein 3D-Treiber öffnet (`0x692B60` fragt dessen Kennung), im Orakel ohne 3D-Karte also dort `UI_LABEL_SNDQ_NO3D`. Die verkleinerten Auswahlecken im Laden-Fenster zeichnet sie ungefiltert (am Orakelbild 6 bis 18 % abweichende Pixel, gefiltert 15 bis 22 %).
- Eigene Seite "Anzeige" (Meilenstein 14, Knopf unter dem Fenster, im Original-Modus aus): Auflösung (Klappliste, 11 feste Größen von 1024x768 bis 3840x2160), Anzeige (Fenster, Randlos, Exklusiv), VSync (Haken), Oberflächengröße (auto, auto ganzzahlig, 1x, 1,5x, 2x); Beschriftungen eigene deutsche Wörter.
- OK meldet `ApplySettings`; die Prüfansicht stellt über `DisplayControl::apply` ohne Neustart um und schreibt die Datei. Esc wie Abbrechen.
- **`sacred.ini`** neben der Exe (`-ini` für einen anderen Ort), Zeilen `schlüssel = wert`, Kommentar mit `#` oder `;`, unbekannte Schlüssel und kaputte Werte werden übergangen: `resolution`, `window` (windowed, borderless, exclusive), `vsync`, `ui_scale` (auto oder Faktor), `ui_integer`, `music_volume`, `renderer` und die Schlüssel der Optionskästen (`detail_level`, `map_alpha`, `sfx_volume`, `voice_volume`, `pickup_anim`, `pickup_auto`, `sound`, `sound_quality`, `auto_track`, `autosave`, `explore_map`, `violence`, `fsaa`, `net_speed`) und die vier des Auto-Saves der Engine (`modern_autosave` 0|1, Vorgabe 1; `autosave_minutes` 1 bis 60, Vorgabe 5; `autosave_slots` 1 bis 10, Vorgabe 3; `autosave_wait_combat` 0|1, Vorgabe 1; `docs/module-savegame.md`). Die Kommandozeile (`-res`, `-fullscreen`, `-exclusive`, `-vsync`, `-renderer`) geht vor. Kein `Settings.cfg` des Originals.

## Abspann

`credits2.txt` (OpenSacred menus.md "The credits", Code `0x715F10`, vermutet): Wörter der Reihe nach, `//` nimmt den Rest der Zeile, `TYPE = KEY` Überschrift (weiß), `SUB = KEY` Name (`0xFFFFFF80`), `NEWLINE` Leerzeile. Belegt: die Datei schreibt `TYPE=KEY` ohne Leerzeichen, "=" ist deshalb ein eigenes Wort. Schrift 3, mittig, 25 Pixel Abstand, Oberkante beginnt bei 768 und steigt 50 Pixel je Sekunde über Bild und Wasser des Hauptmenüs; Ende, wenn die Oberkante über -(25 Zeilen + 100) steht; Abbrechen bei (844, 704) 76x37 und Esc führen zu den Extras. Test: der Abspann endet von selbst.

## Internes Menü (#3795)

Eigene Ergänzung der Engine nach re-playbook HANDBUCH 37, im Original gibt es nichts Vergleichbares (das Esc-Menü des Originals bleibt, siehe oben). Dateien: `engine/ui/internal_menu.*` (Eintragstabelle, Beschriftungen, Zeichnen, Maus), `engine/ui/key_names.*` (Tastennamen), der Baustein `common/include/re/menu.h` (Reiter, Navigation, Werte; aus dem Playbook, hier nicht geändert), Einbau in `app/game_shell.cpp`, Tests `tests/test_internal_menu.cpp`.

**Taste.** `menu_key` in der `sacred.ini` (Name wie `F10`, Vorgabe F10; erlaubt sind F1 bis F7, F10 bis F12, Insert, Delete, Home, End, Pause, ScrollLock und die Taste links der 1; F8 und F9 bleiben Schnellladen und Schnellspeichern des Spiels, Esc und Enter gehören dem Menü). Einstellbar im Launcher (Reiter Controls), im Menü selbst (Reiter Steuerung: Enter, dann die nächste Taste; Esc bricht ab) und beim Start mit `-menukey <Name oder Zahl>`. Das Menü schließt dieselbe Taste oder Esc.

**Wann.** Im laufenden Spiel, nicht im Esc-Menü, nicht bei offener Weltkarte, offenem Questbuch oder Dialogfenster (die zeichnen darüber). Im Original-Modus und im Mehrspielerspiel ist es erreichbar, aber nur mit den Reitern Oberfläche, Grafik, Ton, Steuerung, Spiel. Die Reiter Cheats, Teleporter und Entwickler (`Entry.developer`, Beschreibung der Cheats in `docs/module-hud.md`) gibt es nur mit `-cheat-menu` (Launcher, Reiter Try), nie im Original-Modus, nie im Autopiloten, nie im Mehrspielerspiel. Im Hintergrundmodus (`SACRED_BACKGROUND=1`) und im Autopiloten öffnet es nie (`Menu::set_allowed(false)`), außer ein Testskript fordert es mit `key f10` ausdrücklich (`pgup`, `pgdn` wechseln die Reiter).

| Reiter | Zeilen (Schlüssel der `sacred.ini`) | Wirkung |
|---|---|---|
| Interface | `ui_scale` (auto, 1, 1.5, 2, 2.5, 3, 4), `ui_integer` | sofort (`Frontend::ui_scale` liest den Stand in jedem Bild) |
| Graphics | `vsync`, `detail_level`, `fsaa`, `map_alpha` | `map_alpha` sofort; `vsync` nach einem Neustart; `detail_level` und `fsaa` speichert das Spiel nur (wertet es noch nicht aus) |
| Sound | `music_volume`, `sfx_volume`, `voice_volume`, `sound` | Musik und Effekte sofort (`Soundtrack`), Sprache und `sound` nur gespeichert |
| Controls | `menu_key` | sofort |
| Game | `autosave` (Speicherpunkte der Quests, Original), `modern_autosave`, `autosave_minutes`, `autosave_slots`, `autosave_wait_combat`, Zeile `autosave_now` (Jetzt speichern), `explore_map`, `pickup_anim`, `pickup_auto`, `auto_track`, `compare_tooltip`, `achievements`, Zeile `achievements_list` (Erfolge anzeigen) | `autosave`, die Schlüssel des Auto-Saves der Engine (`GameShell::autosave_frame` liest `settings_` in jedem Bild) und `explore_map` sofort, die übrigen nur gespeichert; "Jetzt speichern" ist ein Befehl (`MenuCommand::Kind::SaveNow`); `achievements` wirkt sofort (`app/achievement_play.cpp`), "Erfolge anzeigen" öffnet die nur lesende Liste `ui/achievement_page.*` an der Stelle der Reiter (Esc oder Enter zurück, `docs/module-events.md`) |
| Cheats | god, kill, unseen, speed, heal, killall, level, attr, skill, gold1, gold2, arts, item_type, item_give | `flow::apply_cheat`, siehe `docs/module-hud.md` |
| Teleporter | Kapelle, Händler im Dorf, Schmied, Stall, Goblinlager, Verlies, zwei Teleportersteine | `GameShell::teleport` auf die Zellen der `-tp`-Zeilen aus `tools/try.txt`; die Weltkarte der Teleportersteine bleibt, wie sie ist |
| Developer | `dev_weather` (Sektoren, Regen, Nebel, Schnee, keines), `dev_turbo` (aus, 4, 8, 16), `dev_daytime` (Stunde) | wie `-weather`, `-turbo`, `-daytime`; nicht gespeichert |

Die Zeile zur gewählten Zeile unter dem Fenster nennt "wirkt nach Neustart" bzw. "das Spiel wertet es noch nicht aus" (belegt: außer `Optionen` des Frontends liest nichts in `app/` diese Werte; `grep` über `pickup_`, `auto_track`, `voice_volume`, `detail_level`, `fsaa`, `settings_.opt.sound`).

**Speichern.** Die `sacred.ini` kennt keine Abschnitte. `InternalMenu::load` liest die Zeilen von `format_settings` in eine Map (`ini_lines`, `ini_store`), das Menü ändert nur ihre Einträge, `parse_settings` macht daraus wieder `UiSettings`, das Spiel gibt sie an `Frontend::set_settings` und `save_settings` (nie unter dem Autopiloten). `Menu::save` schreibt jeden Eintrag, deshalb geht nur zurück, was der Spieler geändert hat: ein `ui_scale` von 1.25, den die Liste nicht kennt, bleibt so stehen. Ungültige Werte gelten beim Laden als Vorgabe, unbekannte Schlüssel bleiben in der Map (die Datei selbst schreibt `format_settings` immer vollständig in fester Reihenfolge).

**Bedienung.** Pfeil hoch und runter wählen die Zeile, links und rechts ändern (Zahlen um die Schrittweite, Listen ringsum, ein/aus), Enter schaltet bzw. führt aus, Bild auf und ab oder Tabulator (mit Umschalt rückwärts) wechseln den Reiter, auf einer Zahlenzeile geben Ziffern und Enter einen genauen Wert (höchstens sechs Stellen, Esc bricht ab). Maus: Klick auf einen Reiter oder eine Zeile wählt und löst aus, die Pfeile `<` und `>` links und rechts vom Wert ändern ihn, das Mausrad über einer Zahl oder Liste ebenso. Ein Klick auf das Fenster läuft nicht in die Welt (`InternalMenu::over`). Maße in virtuellen Pixeln (640 breit, oben mittig), Maßstab wie die übrige Oberfläche; Schrift 1 und 7 des Originals.

**Abweichungen vom Baustein und offene Punkte.** `Menu::draw` zeichnet das Menü nicht: es gibt keine Trefferflächen und es ist auf 160 Pixel Breite gebaut, deshalb zeichnet `InternalMenu` über die öffentliche Schnittstelle selbst (Reiter und Zeilen wählt es über `nav`, weil `Menu` kein `set_tab` hat). Zahleneingabe und Maus fehlen im Baustein und sind darum herum gebaut (Hinweis für das Playbook: Eingabefelder für Zahlen und Trefferflächen wären im Baustein sinnvoll). Offen: der Reiter Sprache (die Spieldaten haben eine feste Sprache; die Beschriftungen des Menüs folgen der Windows-Oberfläche, `-menulang de|en` geht vor) und der Reiter Spielstände (bleiben im Esc-Menü), die Zeile `violence` (ihre Sichtbarkeit hängt an der `Settings.cfg`, `original_shows_violence`), `waypoint_map` und die Fensterwahl (Auflösung, Modus, Renderer: brauchen Neustart und bleiben im Launcher bzw. im Optionsfenster des Esc-Menüs).

Geprüft: `tests/test_internal_menu.cpp` (Tabelle ohne doppelte Kennungen, Beschriftungen in beiden Sprachen, Zahlengrenzen wie `parse_settings`, Store, Sichtbarkeit der Entwickler-Reiter, `set_allowed`, Befehle der Cheat-, Teleporter- und Entwickler-Reiter, Zahleneingabe, Maus, Tastenfang) und `tests/test_launcher.cpp` (`menu_key` hat ein Bedienelement, `-menukey` ist sein Alias). Im Bild geprüft am 09.12.2026 mit `sacred.exe -script ... -shot` im Hintergrundmodus: Reiter Interface und Sound mit Wertänderung (Effekte 64 auf 69, danach in der Datei), mit `-cheat-menu` und deutscher Sprache alle acht Reiter, Heilen, Tempo und Teleport zum Schmied, mit `-original -cheat-menu` nur die fünf Einstellungs-Reiter. Nicht an der Tastatur ausprobiert: F10 gegen den Menümodus von Windows (`window.cpp` schluckt `SC_KEYMENU`), Tastenfang mit echten Tasten, Mausrad.

## Ton

Ereignisse des `Frontend`, die Prüfansicht spielt sie über `engine/audio`:
- Menümusik in Schleife: Addon-Ansicht `mp3/MENU_ADDON.mp3` (das Original spielt `SOUND_FX_MENU_ADDON` 6700, menus.md, gesehen), erste Ansicht `mp3/MUSIC_MENU.mp3` (6506; spielt im Original kein Code, eigene Festlegung nach dem Namen; beide Kennungen stehen in der Exe bei `0x96E1B8` und `0x96D294`).
- Tropfen: 7015/7016 im Hauptmenü, 7017/7018 in der Heldenwahl, Panorama nach der Spalte des Tropfens (menus.md, vermutet; die Abweichung der Tonhöhe fehlt, der Mischer kennt keine Rate je Ton).
- Leerlaufgeräusche des Originals (alle halbe Sekunde eine Chance von eins zu fünf) fehlen.

## Prüfansicht

```
sacred.exe -preview menu [-screen main|hero|loading|options|credits|extras|multiplayer] [-uw]
           [-hover x,y] [-select <figur>] [-progress <0..1>] [-loading <0|1|2>] [-ini <datei>] [-mute] [-quit-dialog <1..8>]
```

Maus und Tastatur (Pfeile, Eingabe, Esc). `-hover` hält die Maus auf einem virtuellen Punkt (für Bilder mit `-shot`), `-select` wählt eine Figur. Spiel starten endet im Ladebildschirm (Fortschritt läuft in 3 s voll), danach führt Esc oder ein Klick ins Hauptmenü. Alt+Enter schaltet wie überall um.

## Tests (`tests/test_ui.cpp`)

| Fall | Prüft |
|---|---|
| `ui_bmp_loading` | alle sechs Ladebilder 1024x768, 24 Bit; künstliches 16-Bit-BMP von oben; kurzes BMP wirft |
| `ui_font_textures` | `FONT_SYSTEM` Satz 19, nur Alpha 0/255; `FONT_TTF01..32` einfarbig |
| `ui_fonts_raster` | Anmeldung, Pixelgrößen der Tabelle, `tmHeight` 20, Leerzeichen 5, Glättung, Umlaute, Breite "Ancaria Campaign" 236 (Original 233), Breite wächst mit dem Faktor, Farbmarken, Umbruch der Beschreibung 1061 mit Blocksatz |
| `ui_scale_clicks` | vier Auflösungen: Punkt hin und zurück, alle Hauptmenüeinträge, Klick daneben, Figur und Start; Höchstfaktor 1 in 4K |
| `ui_menu_flow` | Musik je Ansicht, Texte aller Einträge, Tastatur, Optionen (Haken, Klappliste, OK, Abbrechen), Extras, Abspann, gesperrte Einträge, Heldenwahl, Abfrage Abbrechen/OK, Abspann endet selbst |
| `ui_settings_file` | schreiben und lesen, kaputte Werte, Datei, fehlende Datei |
| `ui_water` | Projektion (Zeilen 619 und 499), Scheibe, Ausbreitung, Abklingen, Tropfenhäufigkeit |
| `ui_figures` | Projektion und Umkehrung, Reihenfolge der Klassen, Füße unter den Fenstern, Fußpunkte des ersten Spiels, Texte, Modelle und Vorlagen je Klasse |
| `ui_background_tiles` | alle 84 Kacheln der sieben Hintergründe, `GUI_OPTION1` Satz 332 Format 6, Kachel 347 durchscheinend und nach der Korrektur deckend |
| `ui_saves_window` | drei Zeilen, Namensfeld über Öffnen, Druck und neue Sitzung, Platzhalter nie im Namen, Enter, Rollen, Menüansicht ohne Spielstand |

## Bilder

Unter dem Bilderordner, aufgenommen mit `-shot` im Hintergrundmodus (`SACRED_BACKGROUND=1`), Direct3D 9:

- Hauptmenü erstes Spiel und Addon in vier Auflösungen: `m10-ui-menu-sacred-{1024x768,1920x1080,3840x2160,2560x1080}.png`, `m10-ui-menu-uw-{...}.png` (Maus auf "Optionen" bzw. "Ancaria-Feldzug")
- Heldenwahl: `m10-ui-heldenwahl-sacred-1920x1080.png` (sechs Figuren, Seraphim unter der Maus mit Beschreibung), `m10-ui-heldenwahl-uw-1920x1080.png` (acht Figuren, Seraphim gewählt, Name und Schwierigkeit), `m10-ui-heldenwahl-uw-3840x2160.png` (Zwerg gewählt, Vampirin unter der Maus)
- Ladebildschirm: `m10-ui-laden-sacred-1920x1080.png`, `m10-ui-laden-uw-2560x1080.png`
- Optionen: `m10-ui-optionen-1920x1080.png`; Abfrage: `m10-ui-abfrage-1024x768.png`; Abspann: `m10-ui-abspann-1024x768.png`

Prüfansicht für die Abfrage: `-quit-dialog <1..8>` öffnet sie beim Start.

## Abweichungen vom Original

- Kachel `GUI_UW_OPTION12.TGA` (Satz 347) ist fast ganz durchscheinend (39.062 Texel mit Alpha 195 bis 254, belegt); sonst schiene das Wasser durch die Felsen. Alpha wird mit 255/195 gestreckt (wie OpenSacred und der Gemeinschaftsfix "Main Menu Graphics FIX").
- Ansicht des ersten Spiels (Hauptmenü, Heldenwahl mit sechs Figuren, Ladebilder, Optionen) neben der Addon-Ansicht, die das Original 2.28 allein zeigt.
- Gesperrte Einträge, Randfüllung breiter Schirme, Werteband der Heldenwahl, Anzeige-Einstellungen: eigene Ergänzungen. Der Fortschrittsbalken folgt seit dem Abgleich dem des Originals (Zierstücke und Schrittnamen fehlen).
- Die Ansicht des ersten Spiels behält die sieben Einträge von Gold; das Hauptmenü von Sacred 1.0 hatte sechs ("New Campaign", "Multiplayer", "Options", "Load Game", "Extras", "Quit", Vorschaubild https://i.ytimg.com/vi/dTU5tv2TnJI/maxresdefault.jpg).
- Das Hauptmenü nimmt sofort Klicks an (das Original einige Sekunden nach dem ersten Erscheinen nicht).

## Abgleich mit Bildern des Originals (05.12.2026)

Werte, die vorher nur geschätzt oder aus OpenSacred übernommen waren, mit Bildern des Originals verglichen. Die Bilder sind nur zum Ansehen geladen und liegen nicht im Repo; hier stehen ihre Adressen. Engine-Bilder dazu mit `-shot` im Hintergrundmodus an derselben Stelle.

Quellen:
- **K**: https://www.youtube.com/watch?v=KeII65pZsak ("Sacred Gold - Character Introductions", deutsch, 2.28): die Heldenwahl ungeskaliert in 1024x768, mittig im 1080p-Bild bei (448, 156), belegt durch die schwarzen Ränder (Spalten 448 bis 1471, Zeilen 156 bis 923). Jede Figur einmal unter der Maus, dazwischen ohne Maus mit "Importieren". Pixelgenauer Vergleich möglich.
- **V**: https://www.youtube.com/watch?v=VRN2OlSrp4s ("Let's Play Sacred - Charakter und die Einführung", deutsch, 2.28): Hauptmenü (0:05), Heldenwahl mit Name und Schwierigkeit (0:30), Ladebildschirm (0:45 bis 0:50), Optionen aus dem Spiel (1:33), Spiel. 960x720 im 1280x720-Bild ab Spalte 160, auf 1024x768 zurückgerechnet (Faktor 0,9375, etwa 1 Pixel Unschärfe).
- **O**: https://www.youtube.com/watch?v=OyTUQk1ebq0 (Sacred, Gladiator, neues Spiel): Ladebildschirm.
- **S**: https://www.youtube.com/watch?v=VJ0x1OJQoTk, Vorschaubild https://i.ytimg.com/vi/VJ0x1OJQoTk/maxresdefault.jpg (Heldenwahl 2.28, spanisch, Kampfmagier unter der Maus).
- **H**: Handbuch `Manual.pdf` der GOG-Installation, S. 6 und 7 (Hauptmenü, Heldenwahl beim Export mit offener Schwierigkeitsliste, Bilder 512x384).
- Mobygames, PCGamingWiki und sacredwiki.org lieferten 403 oder eine Cloudflare-Seite; ein Bild der Heldenwahl von Sacred 1.0 (sechs Felsen) fand sich in keiner Quelle.

| Frage | Ergebnis |
|---|---|
| 1 Heldenwahl Sacred-Look (sechs Felsen): Plätze, Blickrichtung | weiter vermutet: kein Bild gefunden. Das Original 2.28 zeigt diesen Bildschirm nicht, auch der Ancaria-Feldzug nimmt die acht Sockel (K, V, H) |
| 1 Heldenwahl: Lage von Tafel, Namensfeld, Schwierigkeitsliste, Knöpfen, Beschreibung | belegt durch K und V: Rahmen, Krone und Knopfzeile decken sich mit dem Original ohne Verschiebung (mittlere Abweichung der Grauwerte 4,6 bis 15,4 bei Verschiebung 0, jede Verschiebung bis 3 Pixel schlechter); Namensfeld, Schwierigkeit, "Importieren", "Zurück" und "Spiel starten" an den Stellen von menus.md (V 0:30); Beschreibung mit erster Grundlinie bei 580 und Zeilen zu 20 wie im Original (K). Keine Änderung nötig |
| 1 Werteband oben | belegt: das Original zeigt keins (K, V, S); bleibt eigene Ergänzung |
| 1, 2 Figuren: Plätze und Drehungen (Underworld-Look, Tabelle `0x9E3248`) | belegt durch K: die Füße stehen auf denselben Sockeln, Blickrichtungen gleich, auch die abgewandte Waldelfe. Keine Änderung |
| 1, 2 Helligkeit der Figuren | erledigt (Karte 3432): Licht je Ecke wie in der Exe statt Tönung (`docs/module-model.md`, "Licht der Heldenwahl") |
| 3 Hauptmenü: Schrift, Größe, Lage | belegt durch V: Zeilen und Buchstabenhöhen wie in der Engine, aber alle Zeilen 1,4 bis 2,3 Pixel höher (Mitten der goldenen Pixel 288,5, 321,1, 384,5, 448,5 gegen 290,5, 322,5, 386,5, 450,5). Korrigiert: Grundlinie 2 Pixel höher, danach 288,5, 320,5, 384,5, 448,5. Breiten nicht vergleichbar (deutsche gegen englische Texte) |
| 3 Beenden-Abfrage | weiter vermutet: kein Bild gefunden |
| 4 Optionen | belegt durch V: Lage der beiden oberen Kästen, Titelleisten und Knöpfe wie in der Engine. Der linke Knopf heißt in V "Zurück"; die Engine nimmt den Text `UI_CANCEL` der Exe (siehe Optionen). Das Original hat vier Kästen mehr (siehe Optionen) |
| 4 Ladebildschirm, Fortschrittsbalken | belegt durch V und O: beim neuen Spiel `loadgame.bmp` mit rotem Fortschrittsbalken (Lage siehe Ladebildschirm). Korrigiert: Bild und Lage, Farbe und Aufbau des Balkens; Zierstücke und Schrittnamen fehlen |
| 4 Abspann | weiter vermutet: kein Bild gefunden |
| 5 Im Spiel | siehe `docs/module-game.md`, Abgleich |
| 6 Modelle: Spiegelung, Ausrüstung | siehe `docs/module-model.md`, Abgleich: nicht gespiegelt (belegt); Ausrüstung zeigt das Original, die Engine noch nicht |

Vor dem Abgleich brach die Heldenwahl in jedem Build mit `0xC0000409` ab (auch auf master): gleichnamige Strukturen in engine/model und engine/world, siehe `docs/module-model.md` und `docs/module-world.md`.

## Vorschlag für `symbols.txt` (selbst an der Exe gelesen, nicht eingetragen)

```
g_hero_choice_figures 0x9E3248 l
g_ui_images 0x9ECEB0 l
g_font_table 0xA1CDB4 l
```

Belegt durch eigene Lesung der Bytes (Inhalt oben); Namen frei gewählt. Die Funktionsadressen in diesem Dokument stammen aus OpenSacred und sind nicht selbst in Ghidra geprüft.

## Offene Punkte

- Tastatureingabe für das Namensfeld (die Fensterklasse liefert kein `WM_CHAR`), Importieren, Löschen von Helden, Spiel laden.
- Schauausrüstung der Figuren (Flügel, Waffen, Schilde über Knochen, equipment.md): das Original zeigt sie, belegt durch die Bilder (`docs/module-model.md`, Abgleich); VTex-Texturen.
- Hover-Schein der Haken (49 Kopien, Alpha 3) und Konturbreite der Menüschrift nicht gemessen; Lage der Titelzeile und der Knöpfe der Abfrage geschätzt (kein Bild der Abfrage gefunden).
- Mauszeiger des Spiels (`MOUSE_MAIN.TGA`, OpenSacred cursor.md); bisher Windows-Zeiger.
- Leerlaufgeräusche, Tonhöhe der Tropfen, Spiegelbild beim ersten Erscheinen des Addon-Hauptmenüs.
- Exklusiver Modus: die Auflösungsliste ist fest; die Modi des Adapters sollten aufgezählt werden.
- Figuren rendert der Software-Rasterer je Bild (in 4K etwa 1080 Zeilen hoch); für den D3D9-Pfad die Netze als Dreiecke über den Renderer zeichnen.
- Ob das Original im Hauptmenü Schrift 4 nimmt (Breite passt auf 3 Pixel), in Ghidra am Aufbau `0x713670` prüfen.

## Integration

Geänderte bestehende Dateien:
- Abgleich mit Bildern (05.12.2026): `engine/ui/frontend.cpp` (Farben der Figuren, Ladebildschirm, Knopf der Optionen), `engine/ui/frontend_assets.cpp` (`loadgame.bmp`), `engine/ui/frontend.h` (Vorgabe Ladebild 2), `engine/ui/widgets.cpp` (Grundlinie der Menüzeilen), `app/preview_ui.cpp` (Hilfetext). Absturz der Heldenwahl: `engine/model/raster.h/.cpp`, `render.cpp`, `app/preview_model.cpp` (`ModelVertex`, `ModelRasterState`), `engine/world/tables.*`, `world.*`, `engine/scene/world_scene.*`, `tests/test_world.cpp` (`StaticItemType`).
- `app/display.h/.cpp`: nur erweitert um `set_initial(DisplaySettings)` (Startwerte aus `sacred.ini`, schaltet bei Exclusive das exklusive Vollbild für Alt+Enter ein), `set_kind(RendererKind)` und `apply(Renderer&, DisplaySettings)` (Optionsmenü). Bestehende Aufrufe unverändert. Beide neuen Wege halten den Hintergrundmodus ein (`core/background.h`: nie Vollbild).

Neue Dateien: `engine/ui/*` (Glob in `engine/CMakeLists.txt`), `app/preview_ui.cpp` (Glob, `SACRED_PREVIEW`), `tests/test_ui.cpp`, diese Datei. Keine neue Bibliothek (`AddFontResourceExA`, `GetGlyphOutlineW` und `CreateFontA` liegen in `gdi32`, ab Windows 2000).

Für den Integrations-Agenten:
- In `docs/xp-build.md` die Aufbau-Tabelle um `engine/ui/` ergänzen ("Schriften, Bausteine, Menüs, Heldenwahl, Ladebildschirm, Optionen, `sacred.ini`, `docs/module-ui.md`"), bei `app/` `-preview menu` nennen, beim Stand Meilenstein 10 (erster Teil) und 14 (Optionsmenü mit Auflösung, Fenster/Vollbild, VSync, Oberflächengröße) auf diese Datei verweisen, `tests/` um `test_ui` ergänzen.
- `symbols.txt`: Vorschlag oben.
- Paket game: der Spielstart kann `FrontendEvent::Kind::StartGame` (Klasse, Schwierigkeit, Name) übernehmen und `Frontend::set_loading_progress` während des Ladens füttern; Rückkehr ins Menü über `Frontend::open(Screen::Main)`.
- Paket video: die gesperrten Einträge Intro und Unterwelt-Intro in `Frontend` (`extras_`) freigeben, sobald ein Abspieler da ist.
