# Paket game: Welt über den Renderer, Held, Laufen (Meilenstein 3 und 6)

Stand 05.12.2026, GOG 2.28 (`.local/game`). Das Paket setzt die Welt aus `engine/world` auf den Renderer aus `engine/gfx` (Direct3D 9 mit Software-Rückfall), lädt Sektoren und Texturen im Hintergrund nach, stellt die Seraphim an ihre Startzelle und lässt sie per Mausklick laufen, mit Wegsuche über das Zellraster, Ebenenwechsel an Türen und Gebäudezuständen.

"Belegt" heißt: an den Spieldateien oder im laufenden Programm nachgeprüft (`tests/test_game.cpp`, Fall in Klammern, oder Messung). "Übernommen" heißt: aus OpenSacred `docs/re/*.md` (dort selbst als "confirmed by code" an der GOG-Exe gelesen), hier nicht selbst in Ghidra geprüft. "Vermutet" heißt: eigene Festlegung oder Ableitung ohne Beleg. Quellen unter `_extern/` nur gelesen, kein Code übernommen: OpenSacred `docs/re/drawing.md`, `movement.md`, `motions.md`, `liquids.md`, `docs/02-data-formats.md`; openheilig `formats/footprints.md`, `formats/world-sectors.md`.

Weitere Abschnitte in eigenen Dateien:

- [game/licht-wetter-partikel.md](game/licht-wetter-partikel.md): "Tag und Nacht", "Lichtquellen und Verliesdunkel", "Wetter", "Partikel", "Wirkungen der Künste"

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

Gemessen am 07.12.2026 unter Wine mit `walk.pl` im stehenden Lauf `s8-walk` (Szenario `s8-live.txt`, GOG-Einstellungen; beide Dateien mit dem Wine-Runner in SAC-6080 entfernt, in der Git-History): Eingaben per xdotool, Held und Novizin je rund 12 ms aus dem Speicher (Objektverwalter `[0xAD5C40]`, Objekt `+0x1C/+0x20` Lage, `+0x24` Stockwerk, `+0x64` Bewegungsplatz, `+0x158` Ziel, `+0x2ED` Wegpunkte, `+0x375` Tempo; Weltansicht über ihre vtable `0x8920F8`). Protokolle unter `.local/oracle/s8-walk/`.

Belegt (Speicher und Exe), so in der Engine (`engine/game/game.cpp`, Tests `walk_*`):

| Verhalten | Original | Beleg |
|---|---|---|
| Loslassen nach kurzem Klick | noch ein Befehl auf den Punkt, den der Zeiger dann meint; zieht die Maus vorher weg, geht der Held dorthin | gemessen (e1, f2, h2: neues Ziel einen Takt nach dem ersten); Stelle in der Exe nicht gelesen. Native run at 60 frames per second (`s8-laufen.txt`): both orders come at a world tick. The one after the release takes the pointer of that tick, a mouse that left 50 ms after the release already counts; a click that is pressed and released between two ticks gives only this second order |
| Ziel eines Klicks | der Punkt unter dem Zeiger, wenn er auf dem Boden in der gefundenen Zelle liegt, sonst deren Mitte | `0x616AD0` (Ende bei `0x616EFB`); gemessen: draußen 173983,135805 (der Zeiger), in der Kapelle Zellmitten |
| Tempo | Laufen 296, Gehen (Umschalt) 115 Einheiten/s | `+0x375`, `0x4F75F0` |
| Wegpunkte | gerader Weg nur das Ziel; gesucht die Zellmitten, vor einem Schrägschritt um 14 in dessen Richtung versetzt, höchstens 12 | `0x4F7710`, Tabelle `0x9556E0`, `0x4F7A47`; gemessen 3239,75/2520,76 |
| Erneute Suche | im Welttakt: nach 0,5 s, nach dem ersten Punkt eines gesuchten Wegs (dann ohne gerade Linie), am Ende eines abgeschnittenen | `0x4F4770`; gemessen etwa je Zelle |
| Passing a way point | the step of a frame is a whole number of units, the rest is kept; a point counts as passed only when the step is longer than the way to it, at equal length he stands on it for a frame | `0x5953EB` to `0x59544A` (rest in `+0x379`), `0x5954CD` to `0x595572`; measured in SAC-6743. The engine keeps fractions of a unit for smooth pictures and passes a point from one whole unit beyond it, which gives the same frames (`walk_to_and_fro`) |
| World tick | due when more than 0.1 s have passed, then it starts again at 0, the rest is dropped | `0x60E350`, `0x8907DC`; measured at 60 frames per second: 0.08334, then 0.00000, at 25 a tick every third frame |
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

Die Novizin der ersten Szene (Karte 3494): `NPC_Goto` nach (3237, 2514) mit Ebene 0 meint beim Start ihre eigene Ebene, den Boden. Beim erneuten Suchen nach 2,5 s (Kreaturen, Spieler 0,5 s) gilt das Ziel auf der Ebene, auf der sie jetzt steht, außer die Zielzelle liegt im Haus (`belongs_upstairs`): dann Stockwerk 1. Sonst gibt es von draußen keinen Weg in die Masse des Klosters, und sie bliebe in der Tür bei 3238,2518. Der native Lauf des Originals (Hook-Befehl `find 679`, drei Läufe, Karte 6310) zeigt sie von 3239,2525 auf dem Boden durch die Tür bis 3237,2514 auf Stockwerk 1; die älteren Läufe unter Wine mit 3238,2518 waren ein Artefakt (`scene_chapel_vs_oracle`, `flow_population`). Skriptwege suchen deshalb auch außerhalb des Original-Modus mit der Suche der Exe.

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

**Folgen** (`CreatureBrain::follow`, im Welttakt; `0x4EF150` und `0x4F4770`): Wer folgt, schläft nie und folgt auch mit Dialog. Stehend: näher als 150 am Helden ein Schritt zur Seite (Begleiter 220 in zufälliger Richtung, Gefolgsmann 195 vor, hinter oder neben ihm), weiter als 240 zu ihm, dazwischen stehen. Unterwegs wird weiter als 270 neu auf ihn gezielt und bei 200 angehalten. Gangart die des Helden, gesucht mit der Wegsuche samt seiner Ebene. Weiter als 1.500 wird er in die Nähe gesetzt (`0x4EBF20`: ab hinter dem Helden rundum), auch wenn er gerade läuft (nächster Absatz). Steht ein Feind näher als 300 beim Helden, wartet ein Begleiter, der weiter als 500 weg ist. Gefolge bleibt beim Verlassen eines Sektors.

**A follower on his way is fetched too** (SAC-6751, read in the GOG exe). The walk itself measures the distance to the master: a creature with `4` or `0x100` that is farther than 1,500 (`0x5DC`) away is put near him by `0x4EBF20` and stopped (`0x4F5EA2` to `0x4F5EEE`), except in the actions 1, 4 and 8 of `+0xFC` and only with bit `0x10000` of `0x182EE3C` (meaning not known). The teleport of the hero (`0x54D9D0`) also calls `0x4EBF20` for everyone in his list at once (`0x54E15E`), whatever they do. The engine used to fetch only a follower who stood or whose sector was gone. One who was walking when the hero took a gate ran on towards him until a wall stopped him and counted as walking for ever: Shareefa stayed behind in the cellar of the monastery at 5524,2266, and quest 50 released her there. The engine does it in its follow step (every 0.1 s), so a follower in a fight or in a script's queue comes only when that is over. Test `follow_walking_through_gate`.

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
- The autopilot does without the thread for sectors (`WorldScene::load_sectors_at_once`, SAC-5839): creatures only think and fight in loaded sectors, so the frame of the delivery would change the course of the game. Test `scene_sectors_without_the_thread`.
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

## The forge's ritual (quests 72 and 73, SAC-6271)

`CreateObj` of the types 911 to 915 (air, earth, water, fire, lost) and `SetObjState` with the tag `0x3C` (`Init73`) drive two particle systems of the original, `ParticleForgeElem` and `ParticleForgeBeam` (`symbols.txt`). All values below were read in the original's code.

- An element (start `0x7A7C30`, run `0x7A7500`, draw `0x7A7720`) fades in by 0.5 a second. The signal (bit 8, set at `0x5A4E17`) makes it narrow by 0.4 a second to 0.05 and then fade by 0.8 a second. It draws a column of 31 point pairs (radius 20, from 35 to 95 above the ground, `FX_FORGE01`, a bright edge that goes about it once in 2 s), two flat squares (`FX_FORGE02` half side 23 turning, `FX_FORGE03` half side 23) and its model `HQ_<Element>` at 55 + 5 sin 1.4t, turned by 2t.
- The air's element counts on after it has gone: from 2 s a quake of the screen of the value floor(6(t - 2)) ([Quake and jolt of the screen](game/licht-wetter-partikel.md#quake-and-jolt-of-the-screen)), and past 10 s it creates the type 916.
- The beam (run `0x7A7F50`, draw `0x7A8030`) stands at the constant world point (335920, 207822) (`0x5B38A0`): in and out by 5 a second, held while its clock is within 6 s. `LASERBEAMPART2` 25 wide and 1000 tall from 70 above the ground, `FX_HORIZON` 500 to each side, a glow of `PARTICLE_GLOW05`, a ring of `PARTICLE_RING01` every 0.5 s, `SPELL_BIGSUMMON` (2089) at its own rate, a light of the radius 500.

In the engine `scene/forge_fx.h` computes all of it from the time since an element was laid or signalled, so a save holds nothing new: `WorldObject::pose_time` is the time of laying, then of the signal, and `pose` 1000 plus the percent faded in at the signal (`game/forge.h`, set in `Interaction::set_object_state`). Departures: everything is drawn over the finished picture, the glows without a depth test as the other effects are, so a figure or a static in front of them does not cover them; the turn of the elements does not start at their laying.

## Vermutet

- Ausrichtung der Modelle ohne die Spiegelung der Zeilen des Originals (siehe Koordinaten).
- Reihenfolge der Schatten gegen andere Modelle: unsere liegen hinter allen Modellen (Z nahe 1), das Original prüft gegen den Tiefenpuffer der Modelle.
- Wegsuche A* statt der Generationen des Originals (im Original-Modus die Suche der Exe, siehe "Wegsuche des Originals").
- Türen gelten als offen, solange die Skript-Auslöser fehlen.
- Takt 132 aus OpenSacreds Angabe zur Startklinge, nicht aus den Item-Sätzen gerechnet.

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
