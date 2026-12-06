# Paket game: Welt über den Renderer, Held, Laufen (Meilenstein 3 und 6)

Stand 05.12.2026, GOG 2.28 (`.local/game`). Das Paket setzt die Welt aus `engine/world` auf den Renderer aus `engine/gfx` (Direct3D 9 mit Software-Rückfall), lädt Sektoren und Texturen im Hintergrund nach, stellt die Seraphim an ihre Startzelle und lässt sie per Mausklick laufen, mit Wegsuche über das Zellraster, Ebenenwechsel an Türen und Gebäudezuständen.

"Belegt" heißt: an den Spieldateien oder im laufenden Programm nachgeprüft (`tests/test_game.cpp`, Fall in Klammern, oder Messung). "Übernommen" heißt: aus OpenSacred `docs/re/*.md` (dort selbst als "confirmed by code" an der GOG-Exe gelesen), hier nicht selbst in Ghidra geprüft. "Vermutet" heißt: eigene Festlegung oder Ableitung ohne Beleg. Quellen unter `_extern/` nur gelesen, kein Code übernommen: OpenSacred `docs/re/drawing.md`, `movement.md`, `motions.md`, `liquids.md`, `docs/02-data-formats.md`; openheilig `formats/footprints.md`, `formats/world-sectors.md`.

## Dateien

| Ort | Inhalt |
|---|---|
| `engine/game/coords.h` | Welteinheiten, Zellen, Weltpixel, Rahmen der Modelle, Richtung Raster -> Modell |
| `engine/game/sector_store.h/.cpp` | `SectorData` (Zellen, Ketten wie `world::LoadedSector`, Zellraster der Innenraumlagen), `load_sector_data`, `SectorStore` (Sektoren im Hauptfaden, Obergrenze, Freigabe nach LRU außerhalb des Sichtbereichs) |
| `engine/game/terrain.h/.cpp` | Gebäude einer Zelle, Stockwerke, Zelle einer Ebene, Begehbarkeit, Standhöhe, Ebenenwechsel beim Betreten |
| `engine/game/path.h/.cpp` | Teilziel für ferne Ziele, gerade Linie, A* mit Ebenen im 55er-Fenster |
| `engine/game/game.h/.cpp` | `Hero`, `Game` (Laufen, Gebäudezustände), `View` (Kamera), `default_zoom`, `screen_to_cell`, `cell_to_screen` |
| `engine/game/start.h/.cpp` | Startposition aus dem Startskript (stiller `ScriptHost`), `HeroSetup` aus Vorlage, Creature.pak und Balance.bin |
| `engine/game/test_script.h/.cpp` | Testskript für wiederholbare Läufe |
| `engine/scene/texture_pages.h/.cpp` | Texturen im Renderer: 256er-Bilder in Seiten zu 8 x 8 Plätzen, Rest einzeln, LRU mit Obergrenze |
| `engine/scene/streamer.h/.cpp` | Hintergrundfaden: Sektoren laden, Texturen entpacken (eigene Dateien) |
| `engine/scene/world_scene.h/.cpp` | Welt über den Renderer: Listen wie `WorldRenderer`, bewegliche Objekte in Liste 3, Vorlaufrand |
| `engine/scene/scene_model.h/.cpp` | Granny-Modell in der Schrägansicht: Pose, CPU-Skinning, Projektion, Licht, Dreiecke mit Z |
| `app/preview_game.cpp` | `sacred.exe -preview game` |
| `tests/test_game.cpp` | 9 Fälle, 45 Prüfungen |

`engine/game` hat keinen Windows-Header und keinen Renderer; `engine/scene` hängt an `game`, `world`, `model` und `gfx`, der Faden steckt in `streamer.cpp`.

## Koordinaten

- Welteinheiten: eine Zelle hat die Seite 53,66563 (übernommen, `0x892044`, = √(48² + 24²)); Zelle = Einheiten / 53,66563 abgeschnitten (`0x6224E0`). Geschwindigkeiten sind Einheiten je Sekunde (übernommen, `docs/re/movement.md` "The speed", dort im Original gemessen).
- Weltpixel wie `engine/world`: für einen Punkt g = Einheiten / 53,66563 gilt X = 48 (gx − gy), Y = 24 (gx + gy), die Matrix des Originals (übernommen, `0x622580`, `0x6225B0`) ohne Verschiebung, in derselben Ebene wie die Statics. Die Mitte der Zelle liegt bei Y = 24 (cx + cy) + 24 (belegt am Orakel, `docs/module-world.md` "Lage der Rauten"; `game_coords`).
- Modelle (übernommen, `docs/re/drawing.md` "Depth"): orthografisch `ortho(±267, ±200, −600, 2500)` für 1024 x 768, also 1,92 Pixel je Modelleinheit bei Zoom 1, Blick unter atan(1/2) von oben. Modellrahmen x rechts, y zum Betrachter, z oben; eine Einheit nach oben sind 1,717 Pixel, eine zum Betrachter 0,859 Pixel nach unten.
- Ausrichtung (übernommen, "The models' turn", `0x44DBF0`): Richtung im Raster über den Bildschirm zurück in den Modellrahmen, normiert zu (a, b); die x-Achse des Modells zeigt in die Laufrichtung. Das Original setzt die Zeilen (a, b, 0), (−b, a, 0), (0, 0, 1); wir nehmen für die y-Achse (b, −a) (oben × vorn), damit das rechtshändige Granny-Modell im linkshändigen Modellrahmen nicht gespiegelt erscheint. Vermutet; OpenSacred berichtet, dass die Spiegelung im Original auf dem Bildschirm nicht sichtbar wird. Geprüft an Bildern: Laufen vom Betrachter weg zeigt den Rücken, zu ihm hin die Vorderseite.
- Standhöhe (übernommen, "The height", `0x636520`, `0x636310`): zweite Eckhöhen (`+0x18`) mal 2,5 Modelleinheiten, linear im Dreieck aus Rautenmitte und der Seite zum Punkt, plus Stockwerk `+0x33` mal 28 ab Stockwerk 2. Belegt (`game_terrain`): erste Eckhöhe / zweite im Median 5,0 über 5.212 Ecken der Sektoren 50,39 und 50,40, gegenüber 2,5 · 1,717 = 4,29 Pixel je Einheit; die Füße stehen also auf Hängen bis etwa 15 % tiefer als der gezeichnete Boden, wie im Original zu erwarten.

## Begehbarkeit, Gebäude, Ebenen

Übernommen aus OpenSacred `docs/re/movement.md` (dort "confirmed by code"), gleichlautend openheilig `formats/footprints.md` (Gold `0x00636C10`):

- Eine Zelle ist begehbar, wenn das untere Halbbyte von `+0x1F` weder 1 (Masse) noch 2 (Mauer, Zaun, Teich) ist und die Flags `+0x1E` kein Bit 3 haben (`0x636C10`). Die ältere Lesart mit Kollisionsmasken der Statics (Armalion) ist für Gold zurückgezogen (openheilig `footprints.md`, Korrektur 29.09.2026); die "Fußabdrücke" der Gebäude stehen in Gold als Halbbyte 1 in den Zellen. Türzellen (Bit 2) fragen im Original einen Auslöser der Skripte (`TriggerPatch`); den gibt es hier noch nicht, deshalb entscheidet die Regel (vermutet: Türen gelten als offen).
- Gebäude einer Zelle (`0x6354D0`): Bodenzelle plus Versatz `+0x1C/+0x1D` ist die Ankerzelle, darin das erste Static mit Flag `0x10`; Stockwerk n ist sein n-tes Kind (`+0x17`, dann `+0x1F`), dessen `+0x2D` die Innenraumlage des Sektors (Index ab 1) nennt. Zelle auf Ebene f für die Wegsuche: der Boden für 0, sonst Stockwerk f des Gebäudes dort, der Boden, wo es keines gibt, keine Zelle außerhalb des Rasters.
- Ebenenwechsel beim Betreten (`0x5FCCB0`, "Changing layers"): Halbbyte 9 (Eingang, Gebäudezelle, vom Boden) auf Stockwerk 1, 10 (Ausgang) auf den Boden, 5 bis 8 Treppen (ein/zwei hoch/runter, Versatz der Treppenzelle, Sperre gegen erneutes Wechseln wie Flag `0x100`), Masse auf dem Boden einer Gebäudezelle auf Stockwerk 1, wo es dort begehbar ist; eine Ebene außer dem Boden nur auf Gebäudezellen.
- Gebäudezustand: Eingang 2, Ausgang 1, Stockwerk n `1 << n`; Vorgabe 1 (Triggers.PAK hat überall 1, `docs/module-world.md`). Die Darstellung wählt danach die Masken der Statics in Gebäudezellen (`docs/re/drawing.md` "Buildings: masks and layers"): drinnen fallen Dach und Außenwände weg, Boden und Möbel des Stockwerks erscheinen.

Belegt an den Daten (`game_terrain`, `game_walk`): Startzelle (3236, 2511) gehört zum Kloster (Static 758529, Anker 3219,2511, ein Stockwerk), auf Stockwerk 1 begehbar, auf dem Boden Masse; Eingang der Kapelle (3237, 2519), (3238, 2519) Halbbyte 9, die drei Zellen davor auf Stockwerk 1 Halbbyte 10; Startsektor 50,39: 2.769 von 4.096 Zellen begehbar, 637 Masse, 690 Mauer/Zaun/Teich; Haus in 50,40: Tür (3256, 2578) mit Flags 5, 131 Zellen Hauswand/Masse nicht begehbar. Die Seraphim läuft aus der Kapelle durch die Tür auf den Platz, wechselt dabei auf den Boden, der Zustand des Klosters geht von 2 auf 1, und zurück wieder auf 2.

## Startposition und Held

- Startposition: `read_start_position` führt `bin/TYPE_NPC_SERAPHIM/StartCode.bin` mit einem stillen Host aus (Interpreter aus dem Paket script). Belegt (`game_start`): Datensatz 45 setzt (3236, 2511, Ebene 1), wie das Paket script meldet; Laufzeit 0,01 s.
- Vorlage: `Templates/Hero01.ptx` ist die Seraphim (Klasse 1, belegt in `docs/module-gamedata.md`), nicht Hero00 (Klasse 2). Laufen aus Creature.pak `+0x28` = 180, GameSpeed aus Balance.bin = 1,25 (belegt).
- Tempo (übernommen, `0x4F75F0`): Laufen · GameSpeed · Takt / 100, abgeschnitten; Takt 130 plus Itemwirkung 812 der Startklinge (2, laut OpenSacred `docs/re/items.md`, hier nicht aus den Item-Sätzen gerechnet) = 132, also 297 Einheiten/s; im Original gemessen 294 (OpenSacred). Belegt im eigenen Lauf (`game_walk`): 296,9 Einheiten/s, 5,5 Zellen/s. Die Bewegung spielt mit GameSpeed · Takt / 100 = 1,65.
- Modell `SERAPHIM` aus models.pak mit Eigenmaßstab `+0x470`, Bewegungen aus den Plätzen 1 (Stehen, `SERA_IDLE_BH`) und 40 (Laufen, `SERA_RUN_1H`) (Bedeutung der Plätze übernommen, `docs/re/motions.md` "The slots of the actions": Stehen 1 bis 13, Laufen 40 bis 52 je Waffenklasse). Klasse 0 (bloße Hände), weil die Waffe noch nicht gezeichnet wird; das Original nähme die Klasse der Klinge 7901.
- Laufen (übernommen, `0x5941A0`, "The way's points"): Wegpunkte sind Zellmitten, die Zielzelle ihr Punkt, ein gerader Weg nur der Zielpunkt; Strecke je Bild = Tempo · Bildzeit, Bildzeit auf 0,3 s begrenzt; Richtung = Richtung des Schritts.
- Maus (übernommen, "The hero's orders and its stop", `0x60F130`): Linksklick schickt den Helden los, gehalten ab 0,4 s alle 0,1 s ein neuer Befehl.

## Wegsuche

- Teilziel (übernommen, `0x4FABE0`): weiter als 25 Zellen auf einer Achse wird entlang der Linie herangeholt, d = gerundete Wurzel des Abstandsquadrats + 1, getestet `start + ⌊span · k / d⌋` für k = 27 bis 2. Belegt (`game_path`): Ziel 163 Zellen östlich -> Teilziel 3263,2527 (26 Zellen).
- Gerade Linie (übernommen, #981): Schritt entlang der längeren Achse, entlang der kürzeren beim Überlauf, bei Schrägschritten auch die beiden Eckzellen. Belegt: auf dem Platz vor der Kapelle sind 7 von 16 Richtungen über 6 Zellen gerade.
- Suche (vermutet, eigene Festlegung): A* mit acht Nachbarn im 55 x 55-Fenster mit Ebenen 0 bis 3; Schrägschritt nur, wenn beide Eckzellen begehbar; jede Zelle auf der Ebene des Läufers begehbar, Ebenen wechseln wie beim Laufen. Das Original (`0x4F8AF0`) sucht mit vier Nachbarn in Generationen nach Kosten 1/3/6 und macht aus L-Ecken Schrägschritte; Wege sind ähnlich, aber nicht zellgleich. Ohne Weg ein Teilweg zur nächsten erreichten Zelle (Original: bis 15 Zellen entlang der Linie).
- Belegt (`game_path`): Kapelle (Stockwerk 1) -> Platz 16 Zellen durch die Tür, 23 Knoten, 1 ms; Platz -> Garten nordöstlich um das Kloster herum 24 Zellen bei Luftlinie 21 (die gerade Linie ist versperrt), 175 Knoten; Ziel in der Masse nur Teilweg.

### Wegsuche des Originals (`PathOptions::exe_search`)

Für den Original-Modus (docs/plan.md "Bewusste Abweichungen im Original-Modus", S8) gibt es neben A* die Suche der Exe, gewählt per `PathOptions::exe_search` (Vorgabe aus; `HeroConfig::exe_path_search` reicht sie für den Helden an `find_path` in `Game::walk_to` durch, die Anwendung setzt das Feld). Gerade Linie, Fenster 55 x 55, Teilziel und Teilweg-Regel bleiben dieselben Schritte von `find_path`; ersetzt wird nur die Fenstersuche. Quelle ist OpenSacred docs/re/movement.md ("The search (`0x4F8AF0`)", "The way's goal (`0x4F8560`)", "With no way"), nur gelesen.

Belegt (dort "confirmed by code"), umgesetzt in `engine/game/path.cpp`:

- Raster 55 x 55 Zellen mal Stockwerksnummern (`max_floors` 4 statt 8, Gold hat höchstens 4 Stockwerke); jede erreichte Zelle merkt ihren Vorgänger.
- Vier Seitennachbarn in der Reihenfolge der Offsets (0, -1), (1, 0), (0, 1), (-1, 0).
- Kosten als Verzögerung in Generationen: 1 zum Ziel hin, 3 quer, 6 weg, jeweils nach der längeren Achse des Knotens zum Ziel. Zwei Listen werden abwechselnd genommen, je höchstens 1.024 Einträge (`PathOptions::list_limit`); ein Eintrag darüber lässt die Suche scheitern, ein wartender, dessen Zelle inzwischen erreicht wurde, entfällt.
- Ende beim ersten Schritt aufs Ziel. Ebenenwechsel (Eingang, Ausgang, Treppen nach `Terrain::enter_cell`) nur, wo die Ebene des Läufers von der des Ziels abweicht; sonst sind Eingänge, Ausgänge und Treppen Zellen wie die anderen und die Suche bleibt auf der Ebene des Läufers. Teleporter fehlen (keine Skript-Auslöser).
- Rückweg (`0x4F9F20`): aus einer L-Ecke wird ein Schrägschritt.
- Ohne Weg (`0x4FB44A`): gerade Linie vom Läufer zum übergebenen Ziel, jede Zelle einzeln auf der Ebene des Läufers geprüft, höchstens 14 Zellen (Ziel und 15. Schritt ungeprüft), danach Suche zur letzten Zelle, die passierte; scheitert schon die erste Zelle, gibt es keinen Weg.

Vermutet (die Quelle lässt es offen; steht auch als Kommentar in `path.cpp`):

- Eine Zelle gilt als erreicht, wenn ihr Eintrag abläuft, nicht schon beim Einreihen. Die Ankunft ist dann die kleinste Kostensumme; auf freiem Feld ist sie gleich einer unabhängigen Dijkstra-Rechnung. Der Rückweg folgt den Verweisen auf den Vorgänger statt dem "Nachbarn des größten Anstiegs des Werts".
- Längere Achse bei Gleichstand: x. Ein Schritt auf der kürzeren Achse zum Ziel hin kostet 3 ("quer").
- Ein Ziel, das die Prüfung eines Schritts nicht zulässt (`0x4F8560`, Byte `0xAD3BA5`), beendet die Suche an der ersten erreichten Zelle im Abstand 1 je Achse auf der Ebene des Ziels. Bei begehbarem Ziel endet sie nur auf dem Ziel (sonst käme jeder Weg eine Zelle vorher an). Liegt der Läufer schon daneben, ist der Weg leer und gefunden.
- Ein Wechsel der Ebene ist geschlossen, wenn er auf die Startebene des Läufers führt oder sich von der Ebene des Ziels entfernt.
- Die andere Ecke der Raute gilt als "erreicht", wenn die Suche sie erreicht hat; nur dann wird die L-Ecke zum Schrägschritt, und nur auf einer Ebene ohne Versatz.
- Die Linie ohne Weg steppt wie `straight_line` (Schritte der Linie `0x4FCC80`) und zieht zum Ziel, wie es übergeben wurde, nicht zum Teilziel.
- Das Teilziel rechnet im Original-Modus mit Abschneiden gegen null statt Abrunden: die Messung "Probed" (#1344) nennt für span (750, -698), d 1026, k 27 den Schritt (+19, -18), Abrunden gäbe -19. Mit A* bleibt es beim Abrunden (Teilziel dort 3255,2492 statt 3255,2493).
- Nicht abgebildet: breite Läufer (`0x4F9410`, Radius 1 und 2), Feuerspirale und Zonen mit Kosten, der Zweidrittel-Test der geraden Linie, die 8 Stockwerksnummern.

Belegt (`tests/test_path_exe.cpp`, `path_exe_*`): auf freiem Feld (15 x 15 Zellen, Mitte 3242,2440) enden 8 von 8 Wegen am Ziel, die Kosten sind gleich der Dijkstra-Rechnung und gleich dem Manhattan-Abstand, die Zahl der Zellen ist Manhattan minus Schrägschritte (16 Schrägschritte); der Zaun der Zeile 2511 (3201 bis 3212) nach "Seen" (#3069): von 3208,2515 nach 3208,2507 führt der Weg (15 Zellen, A*: 12) durch die Lücke 3213,2511; ein vom Start 3208,2515 nicht erreichbares Ziel (3233,2497) ergibt den Teilweg bis 3213,2511, der letzten freien Zelle der Linie; A* mit `exe_search = false` liefert unverändert 24 Zellen und 175 Knoten für Platz -> Garten (Exe-Suche: 28 Zellen, 403 erreichte Zellen); Kapelle -> Platz 16 Zellen wie mit A*; das Teilziel der Seraphim aus der Kapelle nach 3986,1813 ist 3255,2493 ("Probed", #1344) und der Weg dorthin 47 Zellen. Der Westausgang 3227,2517 der Messung ist keine Erwartung, weil das Original bei jedem Tick neu sucht; unser Einzelweg führt nicht dort entlang.

## Zelle unter dem Mauszeiger

Nach `0x616AD0` (übernommen, "The cursor's point"): ab der Zelle des Weltpunkts auf Höhe 0 die Rauten mit ihrer gezeichneten Höhe absuchen, Schritte (+1, +1) nach unten (hier auch drei zurück, für Flussbetten mit negativer Höhe), je Schritt die Zellen (0, 0), (1, 0), (0, 1); Masse, Mauern und nicht begehbare Zellen fallen weg; Ebenen des Helden, Boden, Stockwerk 1. Von mehreren Treffern die vorderste (größtes cx + cy). Abweichung: wir prüfen den Punkt gegen die angehobene Raute im Bild, das Original gegen einen Abstand von √1200 Modelleinheiten auf der Sichtlinie. Belegt (`game_view`): Zelle -> Bildpunkt -> Zelle bei 491 von 491 begehbaren Zellen (Zoom 1) und 204 von 204 (Zoom 2) um den Start, 1.120 von 1.122 angehobenen Zellen in 25 Sektoren.

## Darstellung über den Renderer

`WorldScene` baut dieselben Listen in derselben Reihenfolge wie `WorldRenderer` (Code nachgebaut, nicht geteilt, damit `engine/world` unverändert bleibt): Zeilen der Rauten mit Boden und Einsortieren der Statics in fünf Listen, Bodenauflagen, Miniaturen unter Wasser, Flüssigkeiten, Listen 0 bis 4. Belegt (`game_render`): Listenlängen gleich `WorldRenderer` (424/236/0/396/6 am Platz vor der Kapelle).

- Boden: Viereck mit UV-Tabelle der 18 Rauten (Kopie der Tabelle aus `engine/world`, normiert) und Ecklicht als Eckfarbe, deckend.
- Bodenauflagen mit Maske: neue Renderer-Funktion `draw_triangles_masked`, Farbe aus der Bildkachel mal Ecklicht, Alpha aus der Maskenkachel (D3D9: zweite Texturstufe, Alpha `MODULATE(TEXTURE, CURRENT)`).
- Sprites: Punktfilter, Alphatest > 0x40 (neue Renderer-Funktion `set_alpha_test`), Alphamischung (übernommen, "Blending").
- Miniaturen, Schatten, Flüssigkeiten wie `engine/world`.
- Bewegliche Objekte (der Held) als Eintrag in Liste 3 nach den Statics ihrer Zelle (übernommen, "The models": "a model is drawn after every sprite of an earlier row and of an earlier cell of its row, and after its cell's statics"). Statics zeichnen ohne Tiefe; was danach kommt, liegt über dem Helden. So verdecken Häuser und Bäume späterer Zeilen den Helden, ganz wie im Original. Belegt (`game_occlusion`): auf freiem Platz (3237, 2527) 100 % von 2.589 Heldenpixeln sichtbar, hinter den Birken bei 3264,2520 nur 22 %.
- Modell (`SceneModel`): Pose und Skinning mit `pose_world` und `blend_matrix` aus `engine/model`, Projektion wie oben, Z = 0,5 − (Abstand zum Betrachter) / 4000 nur gegen sich selbst, Alphatest 0x40, Alphamischung, linearer Filter, keine Rückseitenentfernung (übernommen, "The models"; `docs/module-model.md`). Texturen der Modelle als Einzeltexturen (Bilinearfilter ohne Nähte zu Nachbarplätzen).
- Licht der Modelle (belegt, `0x62478C` bis `0x624825` und `0x631B59` bis `0x631C42`): ein weißes Richtungslicht entlang (1, −1, −3)/√11 im Rahmen der Modelle, je Ecke min(1, 0,7 s + max(0, N·L)) mit s = 0,3 für Typen der Kategorie 3 (`Items.pak +0x2E`) und 0,8 für alles andere. Bei Tag ist die Farbe weiß; Nacht und Verliese fehlen.
- Schatten der Modelle (belegt, `0x44B230`, `0x406FF0`, `0x407960`, `0x5C97B0`): Kreaturen auf dem Boden werfen den Schatten ihrer Gestalt samt Waffen (Punkt h über dem Boden wandert um h/2 nach rechts und h/2 nach hinten, schwarz mit Alpha 170, jedes Pixel einmal je Bild über `DepthMode::Once` statt Schablone). Auf einem Stockwerk eines Gebäudes (Objekt `+0x2C` gesetzt) stattdessen fünf weiche Punkte `SHADOWDOT.TGA` unter Wurzel und Füßen (halbe Seite 0,6 · `Items.pak +0x14`, Farbe `0x50000000`). Behälter der Kategorie 4 werfen immer den Schatten ihrer Gestalt. Kreaturen mit dem Flag NOSHADOW keinen. Im Orakel: Punkte unter der Seraphim in der Kapelle, Gestalt draußen und an der Truhe.
- Filter: das Original filtert Boden und Miniaturen über Zoom 1,2 linear. Vergrößert zeigt das Nähte zwischen den Rauten (Nachbartexel im Blatt und in der Seite); Vorgabe deshalb überall Punktfilter (gleich dem Software-Bild), `-linear 1.2` stellt das Original ein.

### Texturen

`TexturePages`: Einträge aus texture.pak werden einmal hochgeladen. 256 x 256-Bilder (alle Kachelblätter, MIX-Atlanten und Miniaturatlanten, belegt in `docs/module-world.md`) liegen in Seiten zu 2048 x 2048 mit 8 x 8 Plätzen, getrennt nach ARGB4444 (Format 4, verlustfrei als `D3DFMT_A4R4G4B4`, 8 MB je Seite) und A8R8G8B8 (Format 6). Damit behalten aufeinanderfolgende Zeichenaufrufe dieselbe Textur und der D3D9-Renderer fasst sie zu einem `DrawPrimitiveUP` zusammen. Obergrenze 1.024 Plätze (16 Seiten, 128 MB in `D3DPOOL_MANAGED` bei ARGB4444) und 64 MB Einzeltexturen; ersetzt wird der am längsten unbenutzte Platz, nie einer aus dem laufenden Bild. Gemessen: 1080p braucht 6 bis 7 Seiten, 4K mit Zoom 1 bis 9; `-preview game` legt 8 (4K: 10) im Voraus an, weil eine neue Seite mitten im Spiel 20 bis 26 ms kostete.

### Nachladen

- `SectorStore` (Hauptfaden) hält die Sektoren, `trim` gibt außerhalb des angeforderten Rechtecks die am längsten unbenutzten frei, bis höchstens `max(48, Bedarf + 8)` bleiben. Ein Sektor belegt geladen etwa 0,26 MB (Zellen, Ketten, Lagen). Belegt (`game_streaming`): 40 Sektoren nach Osten durchquert mit Grenze 24: höchstens 24 geladen, 98 freigegeben, höchstens 6,6 MB.
- `Streamer` (eigener Faden, `CreateThread`, `CRITICAL_SECTION`, Ereignis; XP-tauglich, kein `std::thread`): eigene `SectorArchive`, `StaticArchive`, `FloorArchive` und `TextureArchive`, weil `RandomAccessFile` nicht threadsicher ist. Sektoren vor Texturen. Hochladen nur im Hauptfaden, höchstens 48 Texturen je Bild. Belegt: 9 Sektoren und eine Textur in 0,09 s ohne sofortiges Laden.
- Je Bild werden die Sektoren des Zeichenbereichs mit Vorlaufrand (35 % der Bildgröße) und einem Sektor Rand angefordert. Was nur im Vorlaufrand liegt, fordert seine Texturen an; fehlt beim Zeichnen doch etwas, wird es sofort geladen und gezählt.
- Gemessen im Lauf nach Osten (1920 x 1080, siehe unten): nach dem ersten Aufbau 0 sofortige Ladevorgänge beim Zeichnen.

## Auflösungsmodus

Die Welt wird in voller Ausgabeauflösung gerastert; ein größeres Bild zeigt mehr Welt bei festem Maßstab wie das Original bei 1024 x 768. Vorgabezoom ganzzahlig, damit der Punktfilter scharf bleibt: `max(1, ⌊Höhe / 1000⌋)`, also 1 bis 1440p und 2 bei 2160p (4K zeigt dann so viel Welt wie 1080p, statt winzig). Mausrad und Bild auf/ab ändern den Zoom stufenlos (0,25 bis 4), `0` stellt zurück, `-zoom z` setzt ihn fest. Eigene Festlegung nach dem Plan in `docs/module-gfx.md`.

## Leistung

Entwicklungsrechner, NVIDIA GeForce RTX 3090, Windows 11, `-vsync 0 -realtime`, Held läuft 25 s nach Osten durch drei Sektoren (Sektoren und Texturen werden laufend nachgeladen), Werte je 2-s-Fenster aus dem Log, ohne die ersten 10 Bilder:

| Auflösung, Zoom | Bilder/s | mittlere Bildzeit | längste Bildzeit |
|---|---|---|---|
| 1920 x 1080, 1 | 370 bis 490 | 2,0 bis 2,7 ms | 3 bis 13 ms (einmal 25 ms beim Anlegen einer Seite) |
| 3840 x 2160, 2 (Vorgabe) | 330 bis 474 | 2,1 bis 3,0 ms | 3 bis 13 ms (einmal 21 ms, neue Seite) |
| 3840 x 2160, 1 | 180 bis 193 | 5,2 bis 5,6 ms | 7 bis 11 ms (einmal 26 ms, neue Seite) |

Die Spitzen fielen jeweils mit einer neuen Seitentextur zusammen; seitdem legt die Prüfansicht die Seiten vorab an. Zweite Messung danach im Hintergrundmodus (`SACRED_BACKGROUND=1`, Fenster hinten ohne Fokus, während im Vordergrund ein 3D-Spiel lief): 1080p 318 bis 456 Bilder/s, 4K mit Zoom 1 132 bis 184; keine neue Seite und kein sofortiges Laden mehr nach dem Aufbau, vereinzelte Spitzen von 29 bis 71 ms ohne Ladevorgang (vermutlich die geteilte Grafikkarte, nicht nachgeprüft). Das Ziel 60 Bilder/s in 1080p ist mit VSync an erreicht, ohne VSync mit Faktor 6 Reserve. Der Software-Pfad zeichnet den Ausschnitt 960 x 540 in 0,19 s (Bezug für Tests, kein Spielbetrieb).

## Vergleich Direct3D 9 und Software

`game_render`, 960 x 540 am Platz vor der Kapelle (Kamera auf Zelle 3237,2527, Zoom 1):

- Szene über den Software-Renderer gegen `WorldRenderer` (engine/world): 216 von 518.400 Pixeln weichen um mehr als 8 ab (0,04 %), mittlere Abweichung 0,04 (Rundung der Modulation und Kanten der Dreiecke).
- Szene mit Held über Direct3D 9 gegen Software: 523 von 518.400 Pixeln weichen um mehr als 8 ab (0,10 %), an Kanten der Dreiecke und am linear gefilterten Modell.

## Prüfansicht

```
sacred.exe -preview game [-cell x,y] [-floor n] [-zoom z] [-linear z] [-template n] [-script "..."]
           [-realtime] [-fixed-step] [-script-input] [-no-hero] [-no-stream] [-slots n]
```

Ohne Angabe steht die Seraphim an der Startzelle des Startskripts in der Kapelle. Linksklick läuft, Pfeile/WASD schieben die Kamera (Folgen aus), F folgt wieder, Mausrad oder Bild auf/ab zoomt, F1 bis F4 schalten Auflagen, Statics, Schatten, Flüssigkeiten. Das Log nennt alle 2 s Bilder/s, mittlere und längste Bildzeit, Sektoren, Texturen und Nachladen beim Zeichnen.

Testskript (`engine/game/test_script.h`, Vorbild re-gruntz `engine/flow/script.h`): `t=<ms>:` oder `+<ms>:` vor `click X Y`, `cell CX CY`, `walk CX CY [E]`, `hero CX CY [E]`, `cam CX CY`, `follow`, `zoom Z`, `shot DATEI`, `quit`. Mit Skript läuft das Spiel in festen Schritten von 1/60 s und nimmt keine Eingabe von Hand an (`-realtime` misst mit echter Zeit, `-script-input` lässt Eingaben zu).

Bilder unter dem Bilderordner, alle über Direct3D 9 aus dem Bildspeicher (`shot` im Testskript, BMP mit ffmpeg nach PNG):

| Bild | Aufruf (`sacred.exe -preview game -vsync 0 ...`) | Zu sehen |
|---|---|---|
| `m6-spiel-kapelle-1080p.png` | `-res 1920x1080 -script "t=600:shot ..."` | Start in der Kapelle (Stockwerk 1, Zustand 2): Dach und Außenwände weg, Bänke, Altar, die Seraphim steht |
| `m6-spiel-startgebiet-1080p.png` | `-res 1920x1080 -script "t=300:walk 3237 2527; +3800:shot ..."` | nach dem Lauf aus der Kapelle auf dem Platz (Zustand 1, Kapelle mit Dach) |
| `m6-spiel-startgebiet-4k.png` | `-res 3840x2160` wie oben | 4K mit Vorgabezoom 2: so viel Welt wie 1080p, Modell in voller Auflösung |
| `m6-spiel-lauf.png` | `-res 1920x1080 -zoom 2 -cell 3237,2527 -script "t=300:walk 3226 2538; +800:shot ..."` | mitten im Laufen nach links, Blick in Laufrichtung |
| `m6-spiel-verdeckt-baum.png` | `-res 1280x720 -zoom 1.5 -cell 3256,2516 -script "t=300:walk 3272 2524; +1200:shot ..."` | Held hinter einer Birke: die Krone verdeckt den Körper, die Beine sind darunter zu sehen |

## Abgleich mit Bildern des Originals (05.12.2026)

Quellen: die acht Shop-Bilder von Steam (https://store.steampowered.com/app/12320, z. B. https://shared.akamai.steamstatic.com/store_item_assets/steam/apps/12320/0000003572.1920x1080.jpg; trotz des Namens 1024x768, ungeskaliert, auf GOG dieselben), Bilder aus den Videos https://www.youtube.com/watch?v=VRN2OlSrp4s (deutsch, 960x720 im 1280x720-Bild, auf 1024x768 zurückgerechnet) und https://www.youtube.com/watch?v=OyTUQk1ebq0. Nur zum Ansehen geladen, nicht im Repo.

| Frage | Ergebnis |
|---|---|
| Größe des Helden gegenüber der Welt | stimmig, nicht genau messbar: im Original (VRN2OlSrp4s bei 1:40, Vorgabezoom, 1024x768) ist die Waldelfe etwa 125 Pixel hoch, in der Engine die Seraphim bei Zoom 1 in 1024x768 etwa 137 Pixel samt Haarhörnern. Gleiche Klasse an gleicher Stelle fehlt; weiter vermutet |
| Kamera und Zoom bei 1024x768 | stimmig: die Spielbilder des Videos zeigen Kacheln und Sprites ohne Vergrößerung wie Zoom 1 der Engine; die Steam-Bilder sind nah herangezoomt (Figur etwa 300 Pixel hoch) und taugen dafür nicht |
| Licht und Farben des Bodens | erledigt (06.12.2026): bei Tag weiß, Mittelwerte der Kapelle gleich dem Orakel auf 0,1 (Lauf `s6-gog`) |
| Schatten der Figur | erledigt (06.12.2026), siehe "Darstellung über den Renderer" |
| Leiste unten (für später) | am Steam-Bild 3573 abgelesen (etwa auf 5 Pixel): Leiste mittig um Spalte 512 von etwa 300 bis 724, unterer Rand auf Zeile 768; großer Ring um (512, 712), fünf kleine Fassungen im Bogen darüber (Zeilen 655 bis 690, Spalten 450 bis 575), Kugeln links um (360, 722) und rechts um (672, 722), mit Gürtelplätzen weitere Kugeln bis Spalte 265 bzw. 770 (Bild 3572). Bildnis des Helden oben rechts im roten Ring um (975, 70), Halbmesser etwa 42, darunter ein grüner Balken (Spalten 942 bis 1012, Zeilen 126 bis 131), links davon ein Knopf "+" um (913, 25). Die Leiste des ersten Sacred 1.0 hatte mehr Fassungen (PC-Games-Galerie https://www.pcgames.de/Sacred-Spiel-31275/Tests/Sacred-287980/galerie/395104/, 1280x960) |

## Vermutet

- Ausrichtung der Modelle ohne die Spiegelung der Zeilen des Originals (siehe Koordinaten).
- Reihenfolge der Schatten gegen andere Modelle: unsere liegen hinter allen Modellen (Z nahe 1), das Original prüft gegen den Tiefenpuffer der Modelle.
- Wegsuche A* statt der Generationen des Originals (im Original-Modus die Suche der Exe, siehe "Wegsuche des Originals" mit ihren Annahmen).
- Türen gelten als offen, solange die Skript-Auslöser fehlen.
- Bewegung der Klasse 0 statt der Klasse der Startklinge.
- Takt 132 aus OpenSacreds Angabe zur Startklinge, nicht aus den Item-Sätzen gerechnet.

## Offene Punkte

- Ausblenden der Bäume um den Helden (`docs/re/drawing.md` "The trees about the heroes"), Fußspuren ("The footprints") fehlen. Ein Held direkt hinter einem Haus ist deshalb ganz verdeckt.
- Nacht, Verliese und die Lichtquellen der Welt (`docs/re/daynight.md`), die Partikel der Feuerschalen.
- Überblenden zwischen Stehen und Laufen, Weiterlaufen am Ziel für ein bis zwei Takte, Waffe in der Hand.
- Obere Stockwerke mit Tiefe (Typbit `0x200`, `+0x33`, "Depth") und Treppen sind im Code, aber nicht an einem Gebäude mit zwei Stockwerken geprüft; das Kloster hat nur eines.
- Skript-Auslöser für Türen (`TriggerPatch`) und `bin/treppe.bin` für Klicks vor Treppen.
- Gebäudezustand nur für den Helden; NPC und Objekte auf Stockwerken kommen mit dem Host des Pakets script.
- Ghidra: alle Adressen hier stammen aus OpenSacred, keine selbst gelesen; deshalb kein Vorschlag für `symbols.txt`.

## Integration

Geänderte bestehende Dateien (nur erweitert, keine Schnittstelle gebrochen):

- `engine/gfx/types.h`: neue Struktur `Vertex2` (zwei Texturkoordinatenpaare).
- `engine/gfx/renderer.h/.cpp`: neue virtuelle Funktionen mit Vorgabe in der Basisklasse, damit fremde Unterklassen übersetzbar bleiben: `set_alpha_test(on, ref)`, `update_texture_region(id, x, y, img)`, `draw_triangles_masked(tex, mask, Vertex2*, n, blend, depth)` (Vorgabe: ohne Maske über `draw_triangles`), `max_texture_size()`.
- `engine/gfx/soft_renderer.h/.cpp`: die vier Funktionen umgesetzt; `triangle` arbeitet mit `Vertex2` und optionaler Maske; Z wird erst nach dem Alphatest geschrieben (wie Direct3D 9). Bestehende Tests `gfx_*` unverändert bestanden.
- `engine/gfx/d3d9_renderer.cpp`: die vier Funktionen umgesetzt; zweite Zeichenschlange `batch2_` mit `D3DFVF_TEX2` für maskierte Dreiecke, zweite Texturstufe nur während dieser Aufrufe, Alphatest als Zustand (`D3DRS_ALPHATESTENABLE`, `ALPHAREF`, `ALPHAFUNC GREATER`), Sampler 1 mit Clamp und dem Filter von Stufe 0; Prüfung `MaxSimultaneousTextures >= 2`, sonst ohne Maske.

Nicht geändert: `engine/world`, `engine/model`, `engine/platform/window` (das Mausrad fängt `app/preview_game.cpp` per Unterklasse der Fensterprozedur ab; besser wäre `Window::take_wheel()`, gehört aber in das Paket ui oder die Integration), `app/main.cpp`, alle `CMakeLists.txt` (Globs).

Für den Integrations-Agenten:
- `docs/xp-build.md`, Tabelle "Aufbau": Zeilen für `engine/game/` (Spielzustand ohne Fenster) und `engine/scene/` (Darstellung über den Renderer, Hintergrundfaden) aufnehmen; bei `app/` die Prüfansicht `-preview game` nennen; Testliste um `test_game` ergänzen.
- Stand Meilenstein 3: "Welt über den Renderer, Sektoren und Texturen im Hintergrund, 370 bis 490 Bilder/s in 1080p ohne VSync, 4K mit Zoom 2 330 bis 470 (docs/module-game.md)"; Meilenstein 6 begonnen: "Seraphim läuft per Maus mit Wegsuche aus der Kapelle durchs Startgebiet; offen: Modellschatten, Bäume ausblenden, Überblenden".
- Wenn das Paket ui ein Mausrad in `Window` einführt, die Unterklasse in `preview_game.cpp` entfernen.
