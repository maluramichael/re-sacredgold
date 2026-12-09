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
- Stockwerk beim Erzeugen (Karte 3611, selbst an der Exe gelesen): `0x5FCCB0` ist die eine Bewegungsfunktion des Objektverwalters, und auch das Erzeugen läuft durch sie (`sdk_CREATE` `0x5FBA40` ruft sie an `0x5FBB61`, `CreateNPC` an `0x483302`). Steht die neue Stelle auf Ebene 0 (`0x5FCEAE`), ist das untere Halbbyte von `+0x1F` der Bodenzelle 1 oder 2 (`0x5FCEE9`), der Typ nicht in `0x300` bis `0x39C` (`0x5FCEFA`), gibt es ein Gebäude (`0x6354D0`) und ist die Zelle auf Stockwerk 1 begehbar (`0x636890`, das `0x636C10` fragt), bekommt das Objekt die Ebene dieses Stockwerks (`0x635440`, `0x4498F0`). Die Engine tut das für Kreaturen (`CreatureBrain::settle`): beim Erzeugen, bei geladenem Sektor sofort und sonst, sobald er da ist, nach einem Teleport und einmal nach dem Laden eines Spielstands. Baron DeMordrey (`Res:18106`, 1676,2352) steht so auf Stockwerk 1 (`follow_demordrey_upstairs`). Offen: das Original führt auch Objekte durch diese Funktion (`CreateObj` `0x487328`), die Engine lässt ihre Ebene wie im Skript.
- Gebäudezustand: Eingang 2, Ausgang 1, Stockwerk n `1 << n`; Vorgabe 1 (Triggers.PAK hat überall 1, `docs/module-world.md`). Die Darstellung wählt danach die Masken der Statics in Gebäudezellen (`docs/re/drawing.md` "Buildings: masks and layers"): drinnen fallen Dach und Außenwände weg, Boden und Möbel des Stockwerks erscheinen.

Belegt an den Daten (`game_terrain`, `game_walk`): Startzelle (3236, 2511) gehört zum Kloster (Static 758529, Anker 3219,2511, ein Stockwerk), auf Stockwerk 1 begehbar, auf dem Boden Masse; Eingang der Kapelle (3237, 2519), (3238, 2519) Halbbyte 9, die drei Zellen davor auf Stockwerk 1 Halbbyte 10; Startsektor 50,39: 2.769 von 4.096 Zellen begehbar, 637 Masse, 690 Mauer/Zaun/Teich; Haus in 50,40: Tür (3256, 2578) mit Flags 5, 131 Zellen Hauswand/Masse nicht begehbar. Die Seraphim läuft aus der Kapelle durch die Tür auf den Platz, wechselt dabei auf den Boden, der Zustand des Klosters geht von 2 auf 1, und zurück wieder auf 2.

## Startposition und Held

- Startposition: `read_start_position` führt `bin/TYPE_NPC_SERAPHIM/StartCode.bin` mit einem stillen Host aus (Interpreter aus dem Paket script). Belegt (`game_start`): Datensatz 45 setzt (3236, 2511, Ebene 1), wie das Paket script meldet; Laufzeit 0,01 s.
- Vorlage: `Templates/Hero01.ptx` ist die Seraphim (Klasse 1, belegt in `docs/module-gamedata.md`), nicht Hero00 (Klasse 2). Laufen aus Creature.pak `+0x28` = 180, GameSpeed aus Balance.bin = 1,25 (belegt).
- Tempo (belegt, `0x4F75F0`): Creature.pak Gehen oder Laufen · GameSpeed · f, abgeschnitten; f ist der Takt mal 0,01 in einfacher Genauigkeit (`0x890CB0`), Takt 130 plus Itemwirkung 812 der Startklinge (2, laut OpenSacred `docs/re/items.md`, hier nicht aus den Item-Sätzen gerechnet) = 132. Seraphim: Laufen 180 -> 296, Gehen 70 -> 115 Einheiten/s, beides so im Speicher des Originals (`+0x375`, Lauf `s8-walk`). Die Gangbewegungen spielen mit GameSpeed · f = 1,65, das Stehen mit GameSpeed = 1,25 (`0x4F7192`).
- Modell `SERAPHIM` aus models.pak mit Eigenmaßstab `+0x470`, Bewegungsplätze nach der Waffenklasse c der Hand: Stehen 1 + c, Gehen 27 + c, Laufen 40 + c (belegt: im Speicher des Originals hat die Seraphim mit der Startklinge die Plätze 2, 28 und 41, `+0x64`).
- Laufen und Maus: siehe "Laufen gegen das Original".

## Laufen gegen das Original

Gemessen am 07.12.2026 mit `tools/oracle/walk.pl` im stehenden Lauf `s8-walk` (Szenario `tools/oracle/scenarios/s8-live.txt`, GOG-Einstellungen): Eingaben per xdotool, Held und Novizin je rund 12 ms aus dem Speicher (Objektverwalter `[0xAD5C40]`, Objekt `+0x1C/+0x20` Lage, `+0x24` Stockwerk, `+0x64` Bewegungsplatz, `+0x158` Ziel, `+0x2ED` Wegpunkte, `+0x375` Tempo; Weltansicht über ihre vtable `0x8920F8`). Protokolle unter `.local/oracle/s8-walk/`.

Belegt (Speicher und Exe), so in der Engine (`engine/game/game.cpp`, Tests `walk_*`):

| Verhalten | Original | Beleg |
|---|---|---|
| Loslassen nach kurzem Klick | noch ein Befehl auf den Punkt, den der Zeiger dann meint; zieht die Maus vorher weg, geht der Held dorthin | gemessen (e1, f2, h2: neues Ziel einen Takt nach dem ersten); Stelle in der Exe nicht gelesen |
| Ziel eines Klicks | der Punkt unter dem Zeiger, wenn er auf dem Boden in der gefundenen Zelle liegt, sonst deren Mitte | `0x616AD0` (Ende bei `0x616EFB`); gemessen: draußen 173983,135805 (der Zeiger), in der Kapelle Zellmitten |
| Tempo | Laufen 296, Gehen (Umschalt) 115 Einheiten/s | `+0x375`, `0x4F75F0` |
| Wegpunkte | gerader Weg nur das Ziel; gesucht die Zellmitten, vor einem Schrägschritt um 14 in dessen Richtung versetzt, höchstens 12 | `0x4F7710`, Tabelle `0x9556E0`, `0x4F7A47`; gemessen 3239,75/2520,76 |
| Erneute Suche | im Welttakt: nach 0,5 s, nach dem ersten Punkt eines gesuchten Wegs (dann ohne gerade Linie), am Ende eines abgeschnittenen | `0x4F4770`; gemessen etwa je Zelle |
| Zelle, die den Schritt abweist | Held bleibt an seinem Platz, die Stelle auf dem Weg läuft weiter | `0x593CE0`; gemessen am Zaun |
| Ankunft | Gangbewegung noch rund 0,1 s am Ort, dann Stehen eingeblendet über 0,15 s | `0x4F7192`; gemessen Platzwechsel 0,25 s nach der Ankunft |
| Überblenden | Gehen und Laufen über 0,125 / 1,32 = 0,095 s, Stehen über 0,15 s, höchstens 0,2 s | `0x593320`, `0x4F552F`, `0x4F717C`; gemessen Platzwechsel rund 0,09 s nach dem Befehl |
| Gehaltene Taste | nach 0,4 s gerade in die Richtung des Zeigers, höchstens eine Sekunde Wegs voraus, je Takt neu; beim Loslassen steht der Held sofort | gemessen (`w=0/2`, `+0x164` = 1); `0x4FB7E0` |
| Richtung dabei | vom Helden aus (sx + sy, sy - sx / 2) Welteinheiten, sx und sy der Abstand des Zeigers vom Helden in Bildpunkten, nicht der Boden unter dem Zeiger | `0x4FB8AF`; gemessen Steigung 1/7 bei Zeiger 800,600 |
| Kamera | je Bild der halbe Weg, ein Pixel Rest (`OriginalCamera`) | gemessen 34751,138024 gegen den Punkt des Helden 34751,138023 |

Dieselben Eingaben in der Engine (`tools/play/s8-laufen.txt`) und in den Tests `walk_*`:

| Lauf | Original endet bei | Engine endet bei |
|---|---|---|
| e1 aus der Kapelle (Zwischenstand am Fuß der Treppe) | 173796,135241 | 173796,135238 |
| e2 Klick während des Gangs | 174171,135586 | 174177,135573 |
| f1 gerader Klick | 173983,135805 (1,0 s) | 173989,135793; Test vom selben Punkt 173983,135805 (0,98 s) |
| f2 Gehen | 174188,135679 (2,1 s) | 174189,135669 (2,0 s) |
| f3 gehalten 3 s | 175009,135852 | 175022,135854; Test 175028,135852 |
| h1 gehalten 4,1 s am Zaun entlang | 173845,136395 | Test 173841,136406 |
| g1 am Zaun | 174791,135839, bleibt stehen | läuft vorbei zum Ziel; Test von der Lage der letzten Suche 174792,135838 |

Die Abweichungen von bis zu 20 Einheiten kommen aus der Lage im Welttakt und daraus, wo die Kamera beim Klick steht. Die Bilder an den Haltepunkten zeigen denselben Ausschnitt und denselben Helden (`s8-vergleich-*` bei den Karten-Bildern, angesehen, nicht Pixel für Pixel geprüft).

Vereinfacht oder offen:

- `0x4FB7E0` weicht einer geschlossenen Zelle auf eine der beiden Zellen daneben aus; die Engine nimmt die mit dem größten Kosinus über -0,6 statt der drei Schwellen der Exe, und merkt sich keine zuletzt betretenen Zellen (das Ausweichen ab `0x4FBB49` ist nicht nachgelesen, nach OpenSacred).
- Der Befehl wirkt sofort statt im nächsten Welttakt (im Original 0 bis 0,1 s später).
- Am Zaun östlich des Platzes (Lauf g1) führt die erneute Suche durch die geschlossene Zelle 3256,2531 (Fehler der Exe, "Wegsuche des Originals"), der Schritt wird abgewiesen, und die nächste Suche findet keinen Weg: der Gang endet (`0x4F642B`). Ob die Suche dorthin führt, hängt an wenigen Einheiten Lage; die Engine rechnet in Gleitkomma und befiehlt ohne Takt, vom Start des Laufs aus kommt ihr Held deshalb vorbei und läuft zum Ziel. Vom Punkt der letzten fündigen Suche des Originals aus bleibt er wie dort stehen (174792,135838 gegen 174791,135839).
- Breite Läufer sind in der Wegsuche gebaut (`path_radius`, `0x4FB780`), aber an keinem Lauf des Originals geprüft.

Die Novizin der ersten Szene (Karte 3494): `NPC_Goto` nach (3237, 2514) mit Ebene 0 meint ihre eigene Ebene, den Boden. Die Linie gilt nach der Zweidrittel-Regel zuerst als gerade; beim erneuten Suchen nach 2,5 s (Kreaturen, Spieler 0,5 s) gibt es in die Masse des Klosters keinen Weg, die Linie ohne Weg endet bei 3238,2518, und diese Zelle wird ihr Ziel. Hinter dem Eingang steht sie auf Stockwerk 1 bei 173796,135156 wie im Original (`scene_chapel_vs_oracle`, `flow_population`). Skriptwege suchen deshalb auch außerhalb des Original-Modus mit der Suche der Exe.

## Wegsuche

- Teilziel (übernommen, `0x4FABE0`): weiter als 25 Zellen auf einer Achse wird entlang der Linie herangeholt, d = gerundete Wurzel des Abstandsquadrats + 1, getestet `start + ⌊span · k / d⌋` für k = 27 bis 2. Belegt (`game_path`): Ziel 163 Zellen östlich -> Teilziel 3263,2527 (26 Zellen).
- Gerade Linie (übernommen, #981): Schritt entlang der längeren Achse, entlang der kürzeren beim Überlauf, bei Schrägschritten auch die beiden Eckzellen. Belegt: auf dem Platz vor der Kapelle sind 7 von 16 Richtungen über 6 Zellen gerade.
- Suche (vermutet, eigene Festlegung): A* mit acht Nachbarn im 55 x 55-Fenster mit Ebenen 0 bis 3; Schrägschritt nur, wenn beide Eckzellen begehbar; jede Zelle auf der Ebene des Läufers begehbar, Ebenen wechseln wie beim Laufen. Das Original (`0x4F8AF0`) sucht mit vier Nachbarn in Generationen nach Kosten 1/3/6 und macht aus L-Ecken Schrägschritte; Wege sind ähnlich, aber nicht zellgleich. Ohne Weg ein Teilweg zur nächsten erreichten Zelle (Original: bis 15 Zellen entlang der Linie).
- Belegt (`game_path`): Kapelle (Stockwerk 1) -> Platz 16 Zellen durch die Tür, 23 Knoten, 1 ms; Platz -> Garten nordöstlich um das Kloster herum 24 Zellen bei Luftlinie 21 (die gerade Linie ist versperrt), 175 Knoten; Ziel in der Masse nur Teilweg.

### Wegsuche des Originals (`PathOptions::exe_search`)

Für den Original-Modus (docs/plan.md "Bewusste Abweichungen im Original-Modus") gibt es neben A* die Wegsuche der Exe, gewählt per `PathOptions::exe_search` (Vorgabe aus; `HeroConfig::exe_path_search` für den Helden, die Anwendung setzt es). Sie steht in `engine/game/path_exe.cpp`, am 07.12.2026 an der Exe gelesen (vorher nach OpenSacred nachgebaut) und an Wegen im Speicher geprüft.

Belegt an der Exe:

- Teilziel für Ziele weiter als 25 Zellen wie oben (`0x4FABE0`, Abschneiden gegen null).
- Gerade Linie (`0x4FAF43` bis `0x4FB1A6`): ein Schritt entlang x, solange der Fehler unter |dx| liegt, mit y, sobald er ihn erreicht; Anfangsfehler max / 2. Bei Schrägschritten (und beim ersten) die beiden Eckzellen. Gerade, wenn das Ende erreicht ist oder der Zählstand über 5 und bei zwei Dritteln der längeren Achse liegt (`0x4FB125`; erste und schräge Schritte zählen doppelt).
- Jede geprüfte Zelle wird im Raster der Suche markiert (`0x4FAA60`: 1 offen, 2 zu); frühere Marken lassen die Linie nicht scheitern.
- Ein Fehler der Exe darin, nachgebaut: die Rasterlage der Eckzellen rechnet sie immer wie bei einem Schrägschritt (`0x4FB025`, `0x4FB051`). Ist der erste Schritt gerade, landet das Ergebnis der zweiten Ecke eine Zelle daneben. So gilt eine geschlossene Zelle als offen (am Spiel belegt: der Weg durch den Zaun bei 3256,2531, Lauf g1).
- Nach einer zuen Ecke nimmt sie immer einen Schrägschritt zurück, auch nach einem geraden (`0x4FB178`, `0x4FB1A8`).
- Scheitert die Linie unter dem Zählstand 4, läuft sie bis 4 (höchstens zum Ziel) weiter und markiert je das 3 x 3 (`0x4FB20A`), dann das 5 x 5 um den Läufer (`0x4FB285`).
- Das letzte Argument (nach einem gesuchten Weg gesetzt, `+0x175` = 123, `0x4F6404`): kein Test der Linie, nur die Ecken des ersten Schritts und die Marken.
- Suche (`0x4F8AF0`): vier Seitennachbarn in der Reihenfolge (0, -1), (1, 0), (0, 1), (-1, 0); Kosten 1 zum Ziel hin, 3 quer, 6 weg, nach der längeren Achse, bei Gleichstand y (`0x4F8D09`). Zwei Listen im Wechsel, ein Eintrag wartet so viele Generationen wie seine Kosten; ein Wartender über 1.024 entfällt, ein neuer lässt die Suche scheitern. Jede Zelle bekommt beim Entdecken den Wert Vorgänger minus Kosten (Start 15000) und wird bei einem höheren Wert neu eingereiht. Ende beim ersten Entdecken des Ziels, bei geschlossenem Ziel einer Zelle daneben (`0x4F8560`).
- Rückweg (`0x4F9F20`): je der Seitennachbar mit dem größten Anstieg des Werts, dann vom Start her L-Ecken zu Schrägschritten, wo die andere Ecke der Raute einen Wert hat.
- Ohne Weg (`0x4FB44A`): die Linie zum übergebenen Ziel, höchstens 14 geprüfte Zellen auf der Ebene des Läufers, dann die Suche zur letzten, die passierte.
- Breite Läufer (`0x4F9410`, 23 Typen, `0x4FB780`): Quadrate mit Radius 1 oder 2 auf der Linie, in der Suche zusätzlich die Ecken im Radius.

Vermutet oder vereinfacht: Wechsel der Ebene nach `Terrain::enter_cell` statt der Verweise der Exe (Teleporter fehlen); 4 statt 8 Stockwerksnummern; die Kosten der Zonen und der Feuerspirale fehlen.

Belegt am Spiel (`walk_ways_of_the_original`, `path_exe_*`): der Weg um den Zaun (3261,2531 -> 3259,2536) und aus der Kapelle (3238,2511 -> 3246,2510) sind Zelle für Zelle die des Originals; von keiner Zelle am Altar läuft der Held im Kreis; auf freiem Feld Kosten gleich Dijkstra.

## Gefolge

Karte 3605: Wilbur geht nach dem Gespräch in der Hütte mit zu Prinz Valor. Anwerben, Bedingung und die Maske des Flagworts sind an der GOG-Exe selbst gelesen (capstone), die Werte des Folgens stammen aus OpenSacred `docs/re/ai.md` ("Followers", "The scripts' hired followers", nicht selbst nachgeprüft). Test `follow_wilbur`.

**Anwerben und Entlassen.** `SetNPCState` (Leser `0x48BB40`) sammelt die Tags in einem zweiten Zustandswort: `37` setzt `0x100`, `4B` `0x300`, `71` `0x900`, `39` löscht `0x300` und setzt `0x400`, `65` löscht `0x200` und setzt `0x400`. Angewandt wird es zuletzt (`0x462A1F` in `0x461540`): mit `0x100` ruft die Exe `0x54CF70` für den Helden (Meister `+0x251`, Flagwort `+0x1F4` auf `(F & 0xEFF62000) | 0x100`, Eintrag in der Liste am Helden `+0x39C`, 9 Byte mit der Kennung vorn). Ohne `0x200` wird danach `0x100` gelöscht und `4` gesetzt (`0x462A99`): der Begleiter. `4B` behält `0x100`: er kämpft mit. `39` und `65` entlassen (OpenSacred: `0x54D380`, Flagwort `& 0xDFFFFEFB`). Ein späteres Flagwort behält `4` und `0x100` (`0x461695`, Maske `0x6682304`). `CreateNPC` mit `4B` wirbt ebenso an, mit `37` oder `71` kommt nur die `4` dazu (OpenSacred `0x484774`).

**Bedingung `40`** (`0x4989B8`): die genannte Kreatur steht in der Liste des Helden (`+0x39C`) oder ist sein Pferd (`+0x570`); der Abstand zählt nicht. Hier: Kreatur mit `4` oder `0x100`, nicht tot (`Creature::follows`). Eine eigene Liste gibt es nicht, weil nur Anwerben und Entlassen diese Bits ändern; im Spielstand steht das Flagwort schon.

**Folgen** (`CreatureBrain::follow`, im Welttakt; `0x4EF150` und `0x4F4770`): Wer folgt, schläft nie und folgt auch mit Dialog. Stehend: näher als 150 am Helden ein Schritt zur Seite (Begleiter 220 in zufälliger Richtung, Gefolgsmann 195 vor, hinter oder neben ihm), weiter als 240 zu ihm, dazwischen stehen. Unterwegs wird weiter als 270 neu auf ihn gezielt und bei 200 angehalten. Gangart die des Helden, gesucht mit der Wegsuche samt seiner Ebene. Weiter als 1.500 wird er in die Nähe gesetzt (`0x4EBF20`: ab hinter dem Helden rundum). Steht ein Feind näher als 300 beim Helden, wartet ein Begleiter, der weiter als 500 weg ist. Gefolge bleibt beim Verlassen eines Sektors.

Eigene Festlegungen und Lücken: Der Abstand beim Heransetzen ist fest 1.024 (die Exe teilt durch den Zoom der Kamera), ohne passenden Punkt steht er an der Stelle des Helden. Es fehlen die Flucht des Begleiters, wenn ein Feind auf den Helden zukommt (`0x4E0010`), das Mitkämpfen mit `0x100`, die Stufe des Angeworbenen, das Wiederaufstehen mit `6B`, der Takt des Helden für den Folgenden (`0x585070`, hier ohnehin für alle 130) und die Marke der Quest bei `71`. Aus Ständen des Originals wird das Gefolge nur für benannte Kreaturen mit `4` oder `0x100` übernommen (Annahme, den Meister `+0x251` liest der Leser nicht). Die von Kampfkünsten gerufenen Gefolgsleute (Einhorn, Wolf, Fledermäuse, Erweckte) kämpfen mit: `HeroArts` schickt sie gegen einen Feind, der den Helden angreift, sonst gegen sein Ziel (vermutet, `docs/module-combat.md` "Gerufene Kreaturen"); das allgemeine Mitkämpfen des angeworbenen Gefolges (`0x100`, Wilbur) bleibt offen.

## Zelle unter dem Mauszeiger

Nach `0x616AD0` (übernommen, "The cursor's point"): ab der Zelle des Weltpunkts auf Höhe 0 die Rauten auf ihrer Standhöhe absuchen, Schritte (+1, +1) nach unten, je Schritt die Zellen (0, 0), (1, 0), (0, 1); Masse, Mauern und nicht begehbare Zellen fallen weg; Ebenen aufsteigend: Boden, Stockwerk 1, ein höheres nur als das des Helden. Von mehreren Treffern die vorderste (größtes cx + cy), auf derselben Zelle der erste, also der Boden.

Höhe (selbst gelesen, Karte 3601): je Kandidat nimmt die Exe die Standhöhe in der Zellmitte (`0x616DCF` ruft `0x636520`, zweite Eckhöhen mal 2,5, ab Stockwerk 2 dazu Static `+0x33` mal 28, `0x616CD1`) und legt sie auf die Sichtlinie (0, -400, -200), also 1,717 Pixel je Modelleinheit nach oben. Die gezeichnete Bodenhöhe (erste Eckhöhen) spielt keine Rolle. Auf normalem Gelände liegen beide wenige Pixel auseinander, auf Brücken nicht: an der Steinbrücke östlich der Garnison (Zellen 3396 bis 3411, 2527 bis 2531) ist der Boden das Flussbett (0 bis -10 Pixel), die Fahrbahn bis 145 Modelleinheiten. Mit der Bodenhöhe fand ein Klick auf die Fahrbahn keine Zelle. Belegt (`walk_click_on_the_bridge`): mit der Kamera des Originals steht die Heldin auf der Brücke in der Bildmitte, und ein Klick dorthin gibt ihre Zelle; im Lauf des Autopiloten (Bild `19-bruecke`) steht sie sichtbar auf der Fahrbahn und geht hinüber. Dass 90 von 90 Zellen der Brücke über ihren Bildpunkt zurückfinden, zeigt nur, dass Hin- und Rückrechnung zusammenpassen.

Das Original (selbst gelesen, `0x616AD0`) nimmt statt der vordersten den höchsten Treffer und bei gleicher Höhe den ersten (`0x616ED2`: ein späterer muss auf der Sichtlinie näher liegen), mit den Ebenen aufsteigend (`0x616C6B` bis `0x616F82`) und dem Boden immer dabei. Bis zur Karte 3593 prüfte die Engine zuerst das Stockwerk des Helden: ein Klick aus der Kapelle auf eine Zelle vor der Tür, über die das Stockwerk der Kapelle noch reicht, galt dem Stockwerk, und die Wegsuche der Exe führte auf ihm nach Westen außen herum (Stillstand bei 173263,135156). Das Original gibt demselben Klick den Boden (Orakellauf `s3593`: Befehl `+0x158` 173742,135425, Stockwerk `+0x160` = 0, Wegpunkte durch die Tür, dieselben Zellen wie die Suche der Engine mit Ziel am Boden; Test `walk_click_out_of_the_chapel`).

Noch abweichend: wir prüfen den Punkt gegen die angehobene Raute im Bild, das Original gegen einen Abstand von √1200 Modelleinheiten auf der Höhe der Zelle (`0x616EBD`, Konstante `0x891F70`). Es sucht 8 + |Standhöhe des Helden| / 24 Schritte nach unten (`0x616BA4`, `0x616BC2`) und keinen zurück; wir suchen fest 14 nach unten und 12 zurück, für Gelände unter der Höhe 0. Belegt (`game_view`): Zelle -> Bildpunkt -> Zelle bei 491 von 491 begehbaren Zellen (Zoom 1) und 204 von 204 (Zoom 2) um den Start, 1.122 von 1.122 angehobenen Zellen in 25 Sektoren.

## Darstellung über den Renderer

`WorldScene` baut dieselben Listen in derselben Reihenfolge wie `WorldRenderer` (Code nachgebaut, nicht geteilt, damit `engine/world` unverändert bleibt): Zeilen der Rauten mit Boden und Einsortieren der Statics in fünf Listen, Bodenauflagen, Miniaturen unter Wasser, Flüssigkeiten, Listen 0 bis 4. Belegt (`game_render`): Listenlängen gleich `WorldRenderer` (424/236/0/396/6 am Platz vor der Kapelle).

- Boden: Viereck mit UV-Tabelle der 18 Rauten (Kopie der Tabelle aus `engine/world`, normiert) und Ecklicht als Eckfarbe, deckend.
- Bodenauflagen mit Maske: neue Renderer-Funktion `draw_triangles_masked`, Farbe aus der Bildkachel mal Ecklicht, Alpha aus der Maskenkachel (D3D9: zweite Texturstufe, Alpha `MODULATE(TEXTURE, CURRENT)`).
- Sprites: Punktfilter, Alphatest > 0x40 (neue Renderer-Funktion `set_alpha_test`), Alphamischung (übernommen, "Blending").
- Miniaturen, Schatten, Flüssigkeiten wie `engine/world`.
- Bewegliche Objekte (der Held) als Eintrag in Liste 3 nach den Statics ihrer Zelle (übernommen, "The models": "a model is drawn after every sprite of an earlier row and of an earlier cell of its row, and after its cell's statics"). Statics zeichnen ohne Tiefe; was danach kommt, liegt über dem Helden. So verdecken Häuser und Bäume späterer Zeilen den Helden, ganz wie im Original. Belegt (`game_occlusion`): auf freiem Platz (3237, 2527) 100 % von 2.589 Heldenpixeln sichtbar, hinter den Birken bei 3264,2520 nur 22 %.
- Modell (`SceneModel`): Pose und Skinning mit `pose_world` und `blend_matrix` aus `engine/model`, Projektion wie oben, Z = 0,5 − (Abstand zum Betrachter) / 4000 nur gegen sich selbst, Alphatest 0x40, Alphamischung, linearer Filter, keine Rückseitenentfernung (übernommen, "The models"; `docs/module-model.md`). Texturen der Modelle als Einzeltexturen (Bilinearfilter ohne Nähte zu Nachbarplätzen).
- Licht der Modelle (belegt, `0x62478C` bis `0x624825` und `0x631B59` bis `0x631C42`): ein weißes Richtungslicht entlang (1, −1, −3)/√11 im Rahmen der Modelle, je Ecke min(1, 0,7 s + max(0, N·L)) mit s = 0,3 für Typen der Kategorie 3 (`Items.pak +0x2E`) und 0,8 für alles andere. Bei Tag ist die Farbe weiß; Nacht und Verlies liegen über dem ganzen Weltbild ("Lichtquellen und Verliesdunkel").
- Schatten der Modelle (belegt, `0x44B230`, `0x406FF0`, `0x407960`, `0x5C97B0`): Kreaturen auf dem Boden werfen den Schatten ihrer Gestalt samt Waffen (Punkt h über dem Boden wandert um h/2 nach rechts und h/2 nach hinten, schwarz mit Alpha 170, jedes Pixel einmal je Bild über `DepthMode::Once` statt Schablone). Auf einem Stockwerk eines Gebäudes (Objekt `+0x2C` gesetzt) stattdessen fünf weiche Punkte `SHADOWDOT.TGA` unter Wurzel und Füßen (halbe Seite 0,6 · `Items.pak +0x14`, Farbe `0x50000000`). Behälter der Kategorie 4 werfen immer den Schatten ihrer Gestalt. Kreaturen mit dem Flag NOSHADOW keinen. Im Orakel: Punkte unter der Seraphim in der Kapelle, Gestalt draußen und an der Truhe. Auch die Helden anderer Spieler werfen ihn (`scene::PlayerFigures`, Punkte mit der Vorgabegröße 50). Der Schatten bleibt bei Nacht gleich dunkel (OpenSacred `docs/re/drawing.md` "The models' shadows"). Offen: Schatten fliegender Wesen auf dem Boden unter ihnen, und die Einstellung `DETAILLEVEL` 0 (Punkte überall). Test `sacred_test <spiel> game_model_shadow`: auf dem Boden Grund 150 zu 50 an jedem getroffenen Pixel, Wurf nach rechts oben, auf dem Stockwerk die weichen Punkte.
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

## Tag und Nacht

Die Welt folgt der Spieluhr (`game/clock.h`, dieselbe Zeit wie die Scheibe der Leiste). `world_light` gibt je Uhrzeit eine Farbe, die Sitzung multipliziert damit einmal das fertige Weltbild (`app/game_shell.cpp`, nach `WorldScene::render`, `BlendMode::Multiply` in beiden Renderern). Boden, Sprites, Schatten und Modelle liegen darunter; Namen, Schadenszahlen, Gesprächszeichen, Torovale, Oberfläche und Menüs kommen später und bleiben hell. Am Tag ist die Farbe weiß, dann entfällt der Durchgang. Der Spielzustand und der Zufall bleiben unberührt.

Selbst gelesen (GOG 2.28):

- Der Aufbau des Zeichners schreibt vier Minuten des Tages: 200 (03:20), 320 (05:20), 1220 (20:20), 1340 (22:20) (`0x417F21` bis `0x417F3C`).
- Stufe der Nacht N zur Minute t (`0x41C2D0`): 255 vor 200 und nach 1340; (320 − t) · 2,125 von 200 bis 320; (t − 1220) · 2,125 von 1220 bis 1340; sonst 0, und nur dann ist das Nachtbit (`0x20`) aus. 2,125 steht bei `0x8909AC`, `0x84A1F4` schneidet ab.
- Nachtrampe über die Lichtstufe 0 bis 255 (`0x418884` bis `0x41894D`, Tabellen `+0xFE18`, `+0x10218`, `+0x10618`): Rot und Grün 64 + 64 d + Stufe · 0,25, Blau 64 + 64 d + Stufe · 0,33333334, abgeschnitten. d ist `NIGHT_DARKNESS` aus `Settings.cfg` mal 0,01 (`0x81D7A0`, Faktor `0x890CB0`); ein Wert außerhalb von 0 bis 1 gilt als 0.
- Farbe eines Punkts (`0x41B510`): ohne Nachtbit weiß. Sonst beginnt die Lichtstufe bei 32 (`0x41B7BE`), Lichtquellen in Reichweite heben sie; auf jeden Kanal der Rampe kommt 255 − N, höchstens 255 (`0x41B8FA` bis `0x41B981`).
- Die Verliesfarbe ist ein Grau 64 + 0,75 · Stufe ohne d (`0x41890C` rechnet mit der Stufe, die nach dem `_ftol` bei `0x418907` oben auf dem x87-Stapel liegt). Nicht gebaut.

Daraus mit `NIGHT_DARKNESS` 50 (Wert der `Settings.cfg` der GOG-Installation): fern jeder Lichtquelle ist die Nacht (104, 104, 106), die hellste Rampe (159, 159, 181). OpenSacred `docs/re/daynight.md` nennt 107 und 160; die Exe schneidet ab. Übernommen von dort: eine neue Uhr zeigt 08:00 und läuft mit 24 Spielsekunden je Sekunde.

Sichtbar wird die Dämmerung erst ab N 105, weil darunter alle Kanäle bei 255 sättigen: abends ab 21:10, morgens bis 04:31 (`game_daylight`).

Eigene Festlegungen:

- Ein Durchgang über das Bild statt einer Farbe je Ecke. Für deckend und per Alpha gemischt Gezeichnetes ist das bis auf Rundung dasselbe. Die Exe rechnet bei beleuchteten Modellen die Farbe vor dem Begrenzen ins Licht (übernommen, OpenSacred "The models' light"), helle Modellteile können bei uns deshalb etwas dunkler sein.
- `NIGHT_DARKNESS` fest 50, die `Settings.cfg` wird dafür nicht gelesen.
- `-daytime HH:MM` lässt die neue Uhr für die Darstellung bei dieser Zeit beginnen (Leiste und Weltfarbe), Spielzeit und Zeitgeber bleiben. Für Bilder.

Offen: Lichtquellen (Laternen, Feuer, Zauber und das Licht des Helden, das im Original bei Nacht den Umkreis aufhellt, `0x54A7B0` laut OpenSacred), ihre Leuchtscheiben, Verliese (gebaut, "Lichtquellen und Verliesdunkel"), Wetter (gebaut, "Wetter"), die Gegenstandseffekte 850 und 851 auf den Gang der Uhr, das Verblassen der Schatten der Statics mit 255 − N (`module-world.md`, nicht selbst gelesen; bei uns werden sie nur mit der Welt dunkler).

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
- Wegsuche A* statt der Generationen des Originals (im Original-Modus die Suche der Exe, siehe "Wegsuche des Originals").
- Türen gelten als offen, solange die Skript-Auslöser fehlen.
- Takt 132 aus OpenSacreds Angabe zur Startklinge, nicht aus den Item-Sätzen gerechnet.

## Lichtquellen und Verliesdunkel

Code: `engine/scene/lighting.h`, Tests `game_lights` und `game_dungeon_light` (#3713). Der Durchgang aus "Tag und Nacht" ist seitdem ein Gitter (24 Weltpixel) aus Dreiecken, deren Eckfarben das Licht an der Stelle tragen, weiter multiplizierend über dem fertigen Weltbild, in beiden Renderern.

Selbst gelesen (GOG 2.28):

- Farbe eines Punkts (`0x41B510`): im Verlies (`+0x9E0C`) zu jeder Uhrzeit, sonst mit Nachtbit. Die Lichtstufe beginnt bei 32 (`0x41B5E7`, `0x41B7BE`), jede Quelle, deren y höchstens ihren Radius entfernt ist, gibt Radius minus Abstand dazu, höchstens 223, die Summe endet bei 255 (`0x41D860`, `0x41B627` bis `0x41B69E`).
- Verliesrampe (`0x41890C` bis `0x418939`, Tabellen `+0x10A18` bis `+0x11218`): grau, Stufe · 0,75 + 64, also 88 fern jeder Quelle und weiß im vollen Licht. OpenSacred `docs/re/daynight.md` nennt (Blaurampe) · 0,75 + 64; das passt nicht zum x87-Stapel an dieser Stelle (multipliziert wird die Stufe, nicht der gerundete Blauwert).

Aus OpenSacred `docs/re/daynight.md` übernommen (dort am Code gelesen):

- Quellen der Welt: Statics der Zeichenlisten, deren Typ das Flag `0x20000` hat, an ihrer Lage mit dem Radius aus `Items.pak +0x32` (`0x41B170`), nur Radien über 10. Die Radien 220, 300, 450 und 600 der vier `SimpleLight`-Typen sind an den Daten geprüft.
- Licht des Helden (`0x54A7B0`): im Verlies 200, mit Fackel (Typen `0x1600`, `0x1601`) 300; draußen nachts 1000 − N · 700 / 255, doppelt für Waldelfe und Vampirin bei Nacht, mit Fackel halb mehr.
- Verlies ist der Sektor des Helden mit einem Anhangeintrag der Art 4 (`0x622E20`, `Sector::dungeon`).

Eigene Festlegungen (Annahmen):

- Der Abstand wird in Weltpixeln gemessen (Bildschirmpixel bei Zoom 1), mit `sqrt` statt der schnellen Kehrwurzel des Originals.
- Das Original gibt die Farbe den Ecken seiner Weltflächen mit; hier liegt sie als Gitter über dem Bild.
- Das Licht des Helden sitzt an seinem Fußpunkt auf Standhöhe. Als Fackel zählt jeder getragene Gegenstand der beiden Typen, auch im nicht gewählten Waffensatz.

Offen: Scheine über den Lampen (`PARTICLE_GLOW01`), Licht der Feuer aus den Skripten (Partikelobjekte 884 bis 886) und der Zauber, Licht der Begleiter und anderer Spieler, Gegenstandseffekt 865.

## Wetter

Code: `engine/game/weather.h` (Regeln, ohne Fenster), `engine/scene/weather_view.h` (Zeichnen), `engine/world/sectors.h` (`WeatherEntry`). Tests `game_weather_wind`, `game_weather_rules`, `game_weather_script`, `game_weather_sectors`, `game_weather_draw` (#3713). Bilder: `SACRED_TEST_SHOTS=<ordner> sacred_test <spiel> game_weather_draw`.

An den Daten belegt und in der Exe gelesen (GOG 2.28; die Adressen der Wetterfunktionen, `0x625290` und `0x41A4F0`, stammen aus OpenSacred und sind nicht nachgeprüft):

- Anhang des Sektors (`+0x17C` des Sektors nach OpenSacred, die letzten 256 Byte des entpackten Blocks, an den Daten belegt): `+4` Maske der belegten Einträge, ab `+5` vier Einträge zu 28 Byte: `u16` Art (0 Regen, 1 Nebel, 2 Schnee, 4 Verlies, 5 Schmetterlinge), vier `u32` in Sekunden bei `+2` (kürzeste und längste Zeit aus, kürzeste und längste Zeit an), `u8` kleinste und größte Stärke bei `+18` und `+19`. An allen 6.050 Sektoren gezählt (`game_weather_sectors`): 307 Regen, 1.031 Nebel, 46 Schnee, 2.428 Verlies, 37 Schmetterlinge, 10 der Art 3 (nicht gelesen); fast alle Regen, Nebel und Schnee mit 480 bis 600 s aus, 480 bis 600 s an, Stärke 20 bis 40. Der Startsektor 50,39 hat Nebel, 51,43 und 52,43 Regen, 51,19 Nebel und den einen raschen Schnee (5 bis 15 s, 10 bis 30 s, Stärke 15 bis 25).
- Die Zahlen 1,0 und 1000,0 (`0x89066C`, `0x890B54`, in der Exe gelesen; OpenSacred nennt sie für die Zeiten) und die Zahlen 0,2734375 (`0x890940`) und 0,5078125 (`0x890944`). Dass die zweite Rot und Grün des Nebels bei Nacht ist (`255 - 0,5078125 N`) und die erste Blau (`255 - 0,2734375 N`), N die Stufe der Nacht, steht bei OpenSacred (dort 0,508 und 0,273), die Verwendung ist nicht nachgeprüft.
- Die Texturen (aus `texture.pak`, selbst entpackt): `WEATHER_FOG01` 64 x 64 weiß mit Alpha 85 bis 255 (Mittel 178), `PARTICLE_SPARK03` 32 x 32 mit Alpha gleich Rot (Mittel 4,7 von 255, Spitze 238), `PARTICLE_SPARK02` 32 x 32 und `PARTICLE_SPARK06` 64 x 64 deckend, `PARTICLE_SMOKE04` 128 x 128 weiß mit Alpha bis 153.

Aus OpenSacred `docs/re/weather.md` übernommen (dort am Code gelesen, hier nicht nachgeprüft):

- Ein Zeitgeber je Art, geteilt von allen Sektoren, in echter Zeit; er beginnt, wenn der erste Sektor der Art zum ersten Mal gezeigt wird, mit einer Zeit aus. Läuft er bei ausgeschalteter Art ab, beginnt sie mit der Stärke `kleinste + b % (größte - kleinste + 1)` und er nimmt eine Zeit an; läuft er bei eingeschalteter ab, endet sie. Zeit = kürzeste + (längste - kürzeste) / b.
- Beim Wechsel des Sektors, den die Kamera zeigt, setzt Ereignis 1 alle Wunschwerte auf 0: das Wetter blendet aus und kommt erst wieder, wenn ein Zeitgeber des neuen Sektors abläuft.
- Wunschwerte: Regen 30 Tropfen, Schnee 30 Flocken (höchstens 3.000), Nebel Alpha 2 je Stärke. Die Stufen laufen etwa 3 Schritte je Sekunde (Regen 10 Tropfen, Schnee 20 Flocken, Nebel 1 Alpha je Schritt).
- Wind der Uhrzeit (`0x41A4F0`): `(cos θ, sin θ) · k`, `θ = 0,0043641417 m`, `k = 2 |m / 1439 - 0,5| + 0,2`; Regen und Schnee nehmen `k cos θ`.
- Regen: Striche ohne Textur, jedes Bild jeder Tropfen neu an einer zufälligen Stelle, 5 bis 20 Pixel lang, Alpha 0 oben und 255 unten, nach Alpha gemischt, unter der Oberfläche; Ton: Schleife der Probe 205 mit der Lautstärke Tropfen / 3.000 (auch im Verlies, wo nichts gezeichnet wird). Schnee: `PARTICLE_SPARK03`, Vierecke der Größe 2 bis 10, fallen mit 10 · Größe Pixel je Sekunde, schwanken mit `cos(0,1 y) · dt · Größe · 5`, treiben je Bild um `k cos θ`; additiv (`ONE`, `ONE`). Nebel: `WEATHER_FOG01` in zwei Schichten, mit der Kamera und mit (0,045, 0,028) und (0,079, 0,061) je Sekunde bewegt, nach Alpha gemischt; nichts davon im Verlies.

Eigene Festlegungen (Annahmen, wo nichts gelesen ist):

- Zufall des Wetters: eigener Erzeuger (`rules::Random`), der den Zufall des Spiels nicht berührt, statt der Tabelle bei `0x95FA84`; Wurf 1 bis 255, ein Wurf 0 (im Original eine unendliche Zeit) gibt es nicht. Der Schnee hat einen eigenen Schalter "an" statt des Flags des Regens (`docs/abweichungen.md`).
- Reihenfolge im Bild (`app/game_shell.cpp`): Welt, Regen, Schnee, Rauch der Skripte, Licht von Nacht und Verlies, Funken der Skripte, Nebel, Oberfläche. Regen und Schnee werden damit vom Licht an ihrer Stelle gefärbt (nachts dunkel, hell an Lampen), der Nebel hat seine eigene Nachtfarbe und liegt über dem Schnee.
- Sektor des Wetters: folgt die Kamera dem Helden, sein Sektor, sonst der Punkt der freien oder geführten Kamera (`SetFocus`, `cam`) auf Höhe 0, der um die Höhe der Kamera über dem Boden verschoben ist (eigene Festlegung).
- Größen für ein Bild von 768 Zeilen, sie wachsen mit der Bildhöhe. Die Tropfen sind Vierecke von einem Pixel Breite; die Neigung (Kopf links vom Fuß bei negativem `k cos θ`, also mittags nach links, um Mitternacht stark nach rechts) ist geraten. Flocken fallen zweimal durch das Bild (zweimal die Höhe, `0x3FF`-Wickeln des Originals), dann entstehen sie neu an einer zufälligen Stelle.
- Nebel: Kachelgröße 1.024 und 768 Pixel (bei 768 Zeilen), Mitführung der Kamera zu 0,5 und 0,75 und das Kacheln mit Vierecken statt einer Textur mit Wiederholung sind geschätzt. Die Textur steht nicht in einer Seite mit Wiederholung, darum Kacheln.
- `SPARK03` hat Alpha gleich Rot, das Original addiert ohne Alpha. Die Flocken laden eine eigene Kopie der Textur mit Alpha 255 (`TexturePages::upload` unter dem Schlüssel `0xFFFF0003`), damit `BlendMode::Additive` dasselbe rechnet.
- Der Ton des Regens läuft über `Soundtrack::loop_sound` (Probe 205, Lautstärke Tropfen / 3.000 mal 0,8), ein Neuanlauf nach dem Ende der Probe.
- Fest eingestellt: `-weather rain|fog|snow|none` mit `:Stärke` (Vorgabe 60), im Launcher auf dem Reiter Try (Feld "Weather"), und der Skriptbefehl `weather ART [N]` (`engine/flow/script.h`). Festes Wetter steht sofort und hält über Sektorwechsel.

Offen: Gewitter (Regen über 75, Blitz und Donner 200 bis 204, kein Eintrag der Daten erreicht es), Erdbeben und Rucken des Bildes (Ereignisse 7 und 12), Schmetterlinge (Art 5, Typ 873), Krähen und Fledermäuse über der Kamera, Wetter im Mehrspieler (Ereignis über das Netz), Stufe `DETAILLEVEL` 0 (kein Wetter), Geräusche des Gewitters, Vergleich mit dem laufenden Original (Neigung, Kachelgrößen des Nebels), Ereignis 5 des Satzes 39 (Schnee beim Anlegen).

## Partikel

Code: `engine/scene/particles.h`, Auftrag `ParticleRequest` in `engine/game/script_scene.h`, Befehl in `engine/game/script_ops_actors.cpp`. Tests `game_particles_systems`, `game_particles_draw`, `script_partikel`, `script_partikel_world` (#3713).

Selbst gelesen (`0x4A8BB0`, `0x4A9440` bis `0x4A9645`): der Befehl liest den ersten Namen, den zweiten und fünf Zahlen mit den Vorgaben -1, -1, -1, 0, 0 (Zelle x, Zelle y, Farbe, Variante, Stockwerk). Der Zweig der Statuen (`0x4A9502`) gilt bei genau zwei Zahlen und ohne ersten Namen (die Kennung des ersten Namens bei `[esp+0x78]` muss -1 sein, `0x4A950B`; der zweite Name hat den Platz `[esp+0x7C]`): die Wirkung 33 am Helden (`0x582D50` mit `n0` und `n1` als Sekunden), der Held bleibt stehen (`0x54E6D0`, Bewegungsplatz 172), ein System des Typs 856 (`0x358`) am Helden mit der Farbe `0xFFD0A527` und der Variante 2, der Ton 7002 (`0x1B5A`).

Aus OpenSacred `docs/re/effects.md` und `docs/re/netscript.md` übernommen (am Code von `0x796E10` gelesen, hier nicht nachgeprüft): Variante 1: 150 Teilchen von `PARTICLE_SPARK02` auf einem Ring vom Halbmesser 25, steigen mit 2 und dem Auftrieb -(10 + 80 U), Größe 20, die um 8 je Sekunde fällt, drehen mit 3 je Sekunde, tot nach 2,45 s. Variante 4: 500 auf einem Ring von 10, steigen mit 1, Größe 7, tot nach 0,875 s, mit Ton 2050 (`SOUND_FX_SPAWN`). Variante 2: 500 Funken von `PARTICLE_SPARK06` am Körper, Größe 7 ± 3, die um 5 je Sekunde fällt, still. Variante 10: 25 Wolken von `PARTICLE_SMOKE04` in der Farbe, Auftrieb -60 ± 10, Größe 8 ± 1, wächst mit 10 je Sekunde, 1,275 s, Alpha von 0,996 über 0,39 (nach 60 Einträgen) auf 0; vom Licht gefärbt.

Gebaut: die Varianten 1, 2, 4, 10 und die Statuen-Form. Der Befehl zählt nur dann als umgesetzt (`progress_script`), wenn der Datensatz eine dieser Formen hat; Variante 0, 3 (goldene Pfeile der Quest 30), 5 und die übrigen, `n0` -2 (Zauberblicke, FX 791) und ein zweiter Name (Warteschlange, Löschen nach Name) bleiben offen. Die Statuen-Form heilt den Helden ganz (`FightOrder::Health` 100), hält ihn an und spielt die Funken mit dem Ton 7002. Der Lauf der 34 Funktionen des Baums der Seraphim mit solchen Befehlen (`script_partikel_world`: 31 Ringe, 2 Rauch, `statue_ok`) macht aus 45 Aufträgen 36 Systeme.

Eigene Festlegungen (Annahmen):

- Die Teilchen leben im Rahmen der Modelle (x rechts, y zum Betrachter, z oben, 1,92 Pixel je Einheit bei Zoom 1, halbe Seite = Größe mal 1,92 mal Zoom, zur Kamera gedreht) und bleiben am Ort des Auftrags stehen, auch wenn der Held weitergeht.
- Die Funken der Statue liegen in einem Zylinder (Halbmesser 16, Höhe 60) um den Helden, das Original nimmt die Ecken des Modells. Bei Kreaturen als Ort 50 Einheiten Höhe, das Original rechnet die Größe des Typs.
- Das Alpha der Funken von Variante 1 und 4 folgt linear dem Leben (die Rampe ist nicht gelesen); die der Statue bleiben hell, nur ihre Größe fällt.
- Zeichnen: Funken und Ringe nach dem Licht der Welt, ohne Tiefenprüfung (Nacht tönt sie nicht, wie im Original, aber sie liegen über Statics und Figuren statt zwischen ihnen); der Rauch vor dem Licht (Nacht dunkelt ihn), sonst gleich. Additiv ist `SRCALPHA, ONE`, was für die deckenden Funkentexturen das `ONE, ONE` des Originals ist.
- Die Wirkung 33 der Statue (Werte `n0`, `n1` Sekunden, der Summierer wandelt sie in 0,5) und das Bereitmachen der Kampfkünste sind nicht gebaut (Kampfkünste gehören dem Paket combat), ebenso der Bewegungsplatz 172 (Niederknien).
- Der Testskriptbefehl `fx V [RRGGBB]` (`engine/flow/script.h`) macht ein System am Helden für Bilder und `tools/try.txt`.

Offen: Wirkung 33 der Statue samt Niederknien, Licht der Systeme (Variante 1: 150, 4: 100), Wind für den Rauch (`k` mal Vektor im Auftrieb), Teilchen mit Tiefe zwischen den Figuren, Vergleich der Ringe mit dem laufenden Original, Varianten 3, 5 und 6 bis 12.

## Wirkungen der Künste

Code: `engine/scene/art_fx.h` und `art_fx.cpp` (Sätze und Tabelle, `ArtEffects`), `Particles::emit_preset` in `engine/scene/particles.cpp`, Ereignisse `ArtFx` und `HeroArts::take_fx` in `engine/game/arts.h`, Anschluss in `app/game_shell.cpp` (ein Aufruf je Bild) und `app/combat_view.cpp`. Tests `art_fx_table`, `art_fx_systems`, `art_fx_draw`, `art_fx_session` (#3713). Ausprobieren: Stelle `kuenste-wirkungen` in `tools/try.txt`.

Aufbau: Die Spiellogik (`HeroArts`) kennt nur die Kunst und den Ort. Sie meldet Ereignisse (`ArtFx`: `Self` am Helden, `There` an einem Ort, `Hit` bei einem Schlag oder Treffer einer Kunst) aus `burst`, `strike` und `sure_strike` und führt Daueranzeigen (`ArtVisual` mit der Kunst: Flächen als `Ring`, Geschosse als `Bolt`). `scene::ArtEffects` macht daraus Teilchensysteme: Ereignisse einmal, Flächen und Geschosse alle 0,08 s eine Welle (`zone`, `trail`). Welcher Satz (`FxPreset`: Bild, Form, Anzahl, Geschwindigkeit, Schwerkraft, Größe, Lebensrate, Farbe) zu welcher Kunst und Rolle läuft, steht allein in der Tabelle `kSpecs` (je Kunst oder Bereich von Kennungen fünf Rollen mit je bis zu zwei Sätzen, besondere Einträge vor den allgemeinen). Eine neue Wirkung ist eine Zeile dort und gegebenenfalls ein Satz, kein Code je Kunst. Wo die Tabelle für eine Kunst und Rolle etwas hat, lässt die Oberfläche die alten Punkte (`CombatView`) weg; wo nicht, bleiben sie.

Bilder und Mischung: Funken und Glühen (`PARTICLE_SPARK02`, `SPARK06`, `SPARK07`, `GLOW01`, `GLOW03`) additiv, Wolke (`CLOUD01`) und Rauch nach Alpha, alle ohne Tiefenprüfung nach dem Licht der Welt, wie die Funken der Skripte (Abschnitt Partikel). Das Alpha folgt dem Leben, die Farbe ist die des Satzes oder die des Ereignisses. Das gilt für Direct3D 9 wie für den Softwarerenderer (derselbe Weg über `draw_triangles`).

Aus der Exe gelesen und mit dem Code von OpenSacred `docs/re/effects.md` ("The hit sparks") verglichen: der Standardzweig des Starts der fünf Trefferklassen (`0x78F180`, Zweig ab `0x78F26C`, selbst nachgelesen): Auftrieb 180 ± 40 (die Teilchen fallen), Größe 6 ± 1, die um 4 je Sekunde fällt, Geschwindigkeit (0, 0, 60) ± 40, Ort ± 10, Lebensrate -200 (1,275 s), nicht gedreht. Anzahl und Farbe je Klasse sind aus OpenSacred übernommen und hier nicht nachgeprüft: 843 (Seraphim) 151 blaue (127, 127, 255), 842 (Gladiator, Zwerg, Dämonin, Tritt der Vampirin) 600 grüne, 860 (Waldelfe, Angriff des Magiers) 152 grüne, 862 (Vampirin) 250 rote aus `PARTICLE_GLOW07`, 864 (Dunkelelfe) 153 gelbe. Auch übernommen: die Funken der Seraphim bei 1018 (844: `PARTICLE_SPARK07`, Größe 3 ± 0,3, Geschwindigkeit ± 45, Lebensrate -300) und 1019 (200 Funken der Größe 2,5, ± 60, Lebensrate -400) und welche FX-Typen und Bilder die Zauber im Original nehmen (Tabelle in OpenSacred `arts.md` "The spells' executor", `effects.md` Katalog).

Umgesetzt (Spalte der Rollen in `kSpecs`):

| Klasse | Kunst | Wirkung |
|---|---|---|
| Seraphim, Treffer | 1069 bis 1072, 1020, 1054, 1017, 1003 | `HitSera`, die blauen Funken des Originals |
| Seraphim, Waffe | 1017 und 1003 Landung | `DustRing`, ein Staubring (eigene Festlegung) |
| Seraphim, Stab | 1018 Ladung, Geschoss mit Spur und Einschlag; 1019 Funken an der Heldin, Spur der Schienengeschosse, Einschlag | `ChargeSera`, `TrailBfg`, `BoltsSera`, `TrailRail`, `ImpactBlue` |
| Seraphim, Zauber | 13 und 33 Blitz | `LightningColumn` und `LightningFlash` am Ziel |
| | 15 Himmelsleuchten | `HolyGround` am Punkt, `HolyZone` solange die Fläche steht |
| | 17 Lichtklingen, 20 Licht | `BladesZone` und `LightZone` auf der Fläche um die Heldin |
| | 18 Irritation, 19 Bekehrung | `StirUp`, `ConvertColumn` am Ziel |
| | 21 Glaubensstärke, 22 Lichtschild, 2 Steinhaut | `FaithColumn`, `ShieldRing`, `StoneSkin` an der Heldin |
| | 7, 42, 32 Heilkraft und Reiki, 31 Aue | `HealRise`, `ManaRise` |
| Magier | 5 Feuerball (Spur und Einschlag), 29 und 34 (Spuren der Geschosse), 11 und 23 (Flammen), 35 (Frostring), 1 und 4, 16, 25 | `FireTrail`, `FireImpact`, `WindTrail`, `IceTrail`, `FireZone`, `FrostZone`, `PhaseColumn`, `WaterAura`, `RuneColumn`, `StoneHold` |
| alle anderen | Treffer der Angriffe, Hardhit und Rundum aller Klassen (842, 860, 862, 864 wie oben) | `HitGreenBig`, `HitGreen`, `HitVamp`, `HitDark` |
| | alle übrigen Zauber (1 bis 72) und Künste (1004 bis 1008, 1010 bis 1016, 1022 bis 1033, 1042 bis 1053, 1082 bis 1089, 1094 bis 1103) | allgemeine Sätze `AuraRise`, `ImpactBurst`, `ZoneGlow`, `BoltGlow` in der Farbe, die die Kunst für ihre Punkte hatte |

Eigene Festlegungen (Annahmen, nicht aus der Exe):

- Die Sätze der Zauber und der allgemeinen Wirkungen nehmen vom Original nur den FX-Typ und die Bilder (Katalog in OpenSacred `effects.md`); Form, Anzahl, Größe, Geschwindigkeit und Farbe sind geschätzt, in den Farben der alten Punkte der Kunst oder der Zauberfarbe der Klasse. Das Original zeichnet vieles davon mit eigener Geometrie (Wendeln, Lichtschläge, Bodenzeichen, Eisberge, Modelle), die hier fehlt.
- Die Treffer sitzen 35 ± 10 Einheiten über dem Boden der Kreatur (das Original nimmt den Knochen `Bip01 Neck`), die Tritte funken am Ziel, nicht am Fuß des Treters, und `PARTICLE_GLOW07` der Vampirin ist durch `GLOW03` ersetzt (das Bild ist nicht gewandelt).
- Die Treffer des Originals kommen bei jedem Schlag, auch beim Fehlschlag (OpenSacred, `0x4EA3F0`); hier funkt jeder Schlag, den `strike` oder `sure_strike` ausführt, also auch jeder Treffer einer Fläche oder eines Geschosses der Zauber (Rolle `hit` der Kunst, meist leer).
- Die Töne der Künste bleiben die der Kampfereignisse (`CombatEvent::sound`); die Töne der Systeme des Originals (zum Beispiel 2065 bei der Ladung) sind nicht ergänzt.
- Höchstens 192 Systeme laufen zugleich (`kMaxSystems`, das älteste fällt weg), von den Ereignissen liegen höchstens 128 bereit.
- Der Halbmesser einer Fläche in Welteinheiten wird mit 0,659 (waagerecht) und 0,736 (zum Betrachter) in den Modellrahmen umgerechnet (`game/coords.h`, `kWorldToModelX` und `kWorldToModelY`).

Offen: Wirkungen von Dunkelelfe, Waldelfe, Vampirin, Zwerg, Dämonin und Gladiator über die Treffer und die allgemeinen Sätze hinaus (Fallen, Pfeile, Gestalten, Kanone, Scheibe der Hölle, Ringe des Gladiators 842 mit 1015 und 1016), Lichter der Systeme in der Nacht (`Lights` in `effects.md`), Töne, Systeme mit Modellen, Rampen der Farben (hier Alpha nach dem Leben), Vergleich mit Bildern des laufenden Originals.

## Offene Punkte

- Ausblenden der Bäume um den Helden (`docs/re/drawing.md` "The trees about the heroes"), Fußspuren ("The footprints") fehlen. Ein Held direkt hinter einem Haus ist deshalb ganz verdeckt.
- Die Partikel der Feuerschalen und ihr Licht ("Lichtquellen und Verliesdunkel").
- Kreaturen blenden noch nicht über und stehen in der Haltung ohne Waffenklasse; die erneute Suche läuft nur für Skriptwege, nicht für Verfolger.
- Obere Stockwerke mit Tiefe (Typbit `0x200`, `+0x33`, "Depth") und Treppen sind im Code, aber nicht an einem Gebäude mit zwei Stockwerken geprüft; das Kloster hat nur eines.
- Skript-Auslöser für Türen (`TriggerPatch`) und `bin/treppe.bin` für Klicks vor Treppen.
- Gebäudezustand nur für den Helden; NPC und Objekte auf Stockwerken kommen mit dem Host des Pakets script.
- Ghidra: außer im Abschnitt "Gefolge" stammen alle Adressen hier aus OpenSacred und sind nicht selbst gelesen; deshalb kein Vorschlag für `symbols.txt`.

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
