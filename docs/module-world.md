# Modul world: Weltsektoren, Gelände und statische Objekte (Meilenstein 2)

Stand 05.12.2026, GOG 2.28 (`.local/game`). Das Modul liest die Weltdateien und zeichnet einen Ausschnitt in der festen Schrägansicht des Originals in ein `core/Image` (Software, ohne Grafik-API).

"Belegt" heißt: an den Spieldateien nachgezählt durch `tests/test_world.cpp` (Fall in Klammern). "Vermutet" heißt: aus einer Quelle übernommen oder abgeleitet, aber nicht an den Daten oder an der Exe geprüft. Quellen: OpenSacred `docs/02-data-formats.md` (kurz "docs/02"), OpenSacred `docs/re/drawing.md`, `docs/re/liquids.md`, openheilig `formats/world-sectors.md`, `formats/pak-containers.md`, `formats/footprints.md` und der Kopf von openheilig-engine `formats/statics.gd` (alle unter `_extern/`, nur gelesen, kein Code übernommen).

## Dateien

| Datei | Inhalt |
|---|---|
| `engine/world/record_file.h/.cpp` | Datensätze fester Länge hinter einem PAK-Verzeichnis, Lesen über einen Seitenspeicher (96 Seiten zu 64 KB) statt dauerhaft im Speicher |
| `engine/world/sectors.h/.cpp` | `SectorArchive` (sectors.keyx ganz, sectors.wldx nach Bedarf), `Sector`, `Cell`, `SectorLayer` |
| `engine/world/objects.h/.cpp` | `StaticArchive` (Static.PAK), `FloorArchive` (Floor.PAK), `StaticObject`, `FloorPatch` |
| `engine/world/tables.h/.cpp` | `TileTable` (tiles.pak), `SpriteTable` (mixed.pak), `ItemTypes` mit `StaticItemType` (nur die Felder von Items.pak, die das Zeichnen braucht; der Name unterscheidet sich von `ItemType` in engine/gamedata, siehe unten) |
| `engine/world/raster.h/.cpp` | Software-Rasterizer: texturierte Dreiecke mit affiner Interpolation, Punktfilter, Füllregel oben/links, vier Mischarten |
| `engine/world/texture_cache.h/.cpp` | entpackte Texturen nach Bedarf mit Speicherobergrenze (Vorgabe 192 MB, LRU) |
| `engine/world/world.h/.cpp` | `WorldData` (alle Archive), `load_sector`, Zeichenlisten, Flüssigkeitsmaterialien, `WorldRenderer` |
| `app/preview_world.cpp` | Prüfansicht `-preview world` |
| `tests/test_world.cpp` | 7 Fälle, 57 Prüfungen |

## Formate

### sectors.keyx (WLK v5)

Kopf 0x100, belegt: `6050, 100, 100, -18432, 112152` (world_sectors_all, Werte wie docs/02 §2). 6.050 Datensätze zu 768 Byte ab 0x100, ohne Verzeichnis. Felder nach docs/02 §5.1:

| Feld | Bedeutung | Stand |
|---|---|---|
| `+0x20 u32` | Sektorindex `y * 100 + x` | belegt: jeder Index einmal |
| `+0x24 u32` | Sektorkennung | belegt: 2579 für den Startsektor 50,39 |
| `+0x2C u16[8]` | Kennungen der acht Nachbarn | gelesen, nicht geprüft |
| `+0x6C u32` | Zahl der Lagenköpfe im dritten Abschnitt | belegt über die Lagenprüfung |
| `+0xEC`, `+0xF0`, `+0x108` | Offset in wldx, gepackte Größe, entpackte Größe | belegt: alle 6.050 Blöcke entpacken genau auf `+0x108` |
| `+0x1D8 u8`, `+0x2C0 u8`, `+0x2D8 u32` | Natur, Gebiet, Musik | Natur und Musik wählen die Gebietsmusik (`flow/soundtrack.h`, `module-audio.md` "Gebietsmusik"); Gebiet gelesen, nicht benutzt |
| `+0x2E0 u8`, `+0x2E1 u8` | Flüssigkeitsmaterial der Zellen `WATERA` (0x90) und `WATERB` (0xA0) | benutzt für die Oberflächen (docs/re/liquids.md "Which material a cell takes") |

### sectors.wldx (WLD v5)

Je Sektor ein zlib-Block (Kopf `78 9C`, Inflate aus anvil, `re/inflate.h`). Entpackt, belegt in world_sectors_all:

- `0x00 char[32]` Name `"Sector x,y"`, Rest 0xCD. 275 Sektoren tragen einen fremden oder keinen Namen (wie docs/02 §5.2), die Lage kommt deshalb aus keyx.
- `0x20` 4.096 Zellen zu 32 Byte, Zeile für Zeile, Zellindex `r * 64 + c`, `c` entlang x. Belegt über die Lagen der Statics (Zelle 3210,2496 ↔ Static 758295 bei 34197,136958, Rechnung `48 (cx - cy)`, `24 (cx + cy)`) und über die Ketten (alle Datensätze erreicht). 24.780.800 Zellen.
- `0x20020` Lagenköpfe zu 36 Byte: `u32 x, u32 y` (globale Zelle), `u16 Breite, u16 Höhe`, `u32 Art`, `u32 Offset`, `u32 Größe`, 12 Nullbytes. Belegt: der erste Kopf ist der Boden selbst (Lage des Sektors, Größe 0), die übrigen haben Art 6, Größe `Breite * Höhe * 32`, Offset ab Blockanfang (nicht ab Abschnitt), lückenlos hintereinander; nach der letzten Lage folgen genau 256 Byte (der Anhang: `+4` Maske, ab `+5` vier Einträge zu 28 Byte mit u16 Art; Art 4 heißt Verlies, `module-flow.md` "FillSector"; die übrigen Felder sind unbekannt). 1.870 Innenraumlagen in 361 Sektoren (wie docs/02 §5.2). Kloster im Startsektor 34 × 30 ab 3213,2502, Haus in 50,40 12 × 12 ab 3249,2568 (world_start_sector).

Zelle (docs/02 §5.2, openheilig `WldxEntry`):

| Feld | Bedeutung | Stand |
|---|---|---|
| `+0x00 u32` | Kachel in tiles.pak | belegt: immer unter 90.132 |
| `+0x04 u32` | Kopf der Static-Kette | belegt über die Kettenprüfung |
| `+0x08 u32` | Laufzeitliste beweglicher Objekte | belegt: in jeder Zelle 0 |
| `+0x0C u32` | Kopf der Floor-Kette | belegt über die Kettenprüfung |
| `+0x10 i8[4]` | Eckhöhen links, oben, rechts, unten, 1 Einheit = 1 Pixel nach oben | belegt: 78,4 % der Zellen flach; geteilte Ecken benachbarter Zellen innerhalb eines Sektors sind bei 2.420 von 97.574.400 Vergleichen verschieden, nie beide Ecken einer Kante (docs/02 §5.3 zählt anders: 2.082 von 48.787.200). Richtung und Maßstab vermutet nach docs/02 §5.3 (`v.y -= h / zoom`), im Bild stimmig (Ufer, Hügel) |
| `+0x14 u8[4]` | Ecklicht | benutzt als Helligkeit (docs/02 §5.2, "gray diffuse") |
| `+0x18 i8[4]` | zweite Eckhöhen (Stand der Figuren) | gelesen, nicht benutzt |
| `+0x1C i8`, `+0x1D i8` | Versatz zur Ankerzelle des Gebäudes | belegt: 107.846 Gebäudezellen, der Anker liegt immer im selben Sektor, bei 107.819 hält er ein Static mit Flag 0x10, bei 27 nicht |
| `+0x1E u8` | Bit 0 Gebäude, Bit 1 Siedlung, Bit 2 Tür | belegt: nie ein Bit über Bit 2 |
| `+0x1F u8` | oberes Halbbyte Natur, unteres Begehbarkeit | belegt: Anteile DESERT 4,3 %, WALD 13,1 %, GRASS 16,5 %, WATERA 7,7 %, IND-STONE 24,4 %, KIES 3,2 % wie docs/02 §5.2 |

### Static.PAK und Floor.PAK (OBJ v1)

Belegt für beide und für tiles.pak und Items.pak (world_records_contiguous): das Verzeichnis zählt die Datensätze lückenlos hinter sich auf, Eintrag `i` liegt bei `0x100 + count * 12 + i * stride`, jeder Eintrag hat die Größe `stride`, Verzeichnistyp 134 (Static), 135 (Floor), 66 (tiles). `RecordFile` rechnet deshalb die Stelle aus und hält das Verzeichnis nicht im Speicher (bei Floor.PAK wären das 80 MB).

Static.PAK, 1.038.014 × 64 Byte (docs/02 §5.5 und §6.1, openheilig `static.pak`, Kopf von `statics.gd`):

| Feld | Bedeutung | Stand |
|---|---|---|
| `+0x00 u32` | eigener Index | belegt: alle |
| `+0x04 u32` | Typ (Platz in Items.pak) | belegt: 2.361 Statics nennen einen leeren Platz, 1.871 davon Typ 0; sie zeichnen nichts |
| `+0x08 u32` | Flags: 0x08 Gebäudeteil, 0x10 Gebäude, 0x20 Miniatur, 0x40 Miniatur mit Bildfolge, 0x400 offenes Gebäude, 0x800 ohne Schatten; `& 0x290` nicht mit der Welt gezeichnet | belegt: 445.943 Miniaturen, 253 offene von 1.246 Gebäuden. Bedeutungen vermutet nach docs/02 §5.5/§6.1 |
| `+0x0E i32`, `+0x12 i32` | Lage in Weltpixeln, obere linke Ecke des Sprites | belegt über die Rechnung oben; Ecke vermutet nach openheilig "the header anchor must NOT be applied", im Bild stimmig |
| `+0x17 u32` | erstes Kind, 0 oder 0xCDCDCDCD keins | belegt: 1.246 Eltern mit 1.870 Kindern |
| `+0x1F u32` | nächstes Static der Kette | belegt: die Ketten sind lineare Listen |
| `+0x2B u16` | Maske, 0 oder ein Bit 1..16 | belegt: als u16 nie anders, 542.635 mal 1 |
| `+0x2E u8[5]` | Miniatur: x, y, Seite im Atlas; mit 0x40 Spalten, Zeilen, Drehung, Takt, Bilder | vermutet (openheilig `statics.gd`, docs/02 §6.1) |
| `+0x27`, `+0x2D`, `+0x33` | Auslöser, Lage eines Stockwerks, Höhe eines oberen Stockwerks | gelesen, nicht benutzt |

Ketten, belegt (world_sectors_all): über die Bodenzellen erreicht man 1.038.011 Datensätze, über die Zellen der Innenraumlagen 2 weitere, über die Kinder (Stockwerke, eigene Ketten über `+0x1F`) 1.870; zusammen jeder Datensatz außer 0 genau einmal. docs/02 §5.5 nennt "2 Waisen": das sind genau die beiden, deren Kette an einer Lagenzelle hängt. Ohne die Lagenketten: 586.002 Statics mit Sprite und 445.943 Miniaturen wie docs/02 §6.1 (über alle Datensätze 586.004, davon 70 mit einem Sprite ohne Stücke).

Floor.PAK, 6.713.136 × 16 Byte (docs/02 §5.5, openheilig `floor.pak`): `+0x00` eigener Index, `+0x04` untere 17 Bit Bildkachel, obere 15 Bit Maskenkachel (0 keine), `+0x08` 0 oder 0xCDCDCDCD, `+0x0C` nächste Auflage. Belegt (world_records_all, world_sectors_all): die Ketten erreichen jeden Datensatz außer 0 genau einmal; die Bildkachel reicht genau bis 90.131 (openheilig: daran hängt die Teilung 17/15); 2.497.298 Auflagen ohne Maske; die größte Maskenkachel ist 1.535; 3.369 Auflagen haben die Bildkachel 0, alle mit Maske.

### tiles.pak (ISO v3)

90.132 × 64 Byte (docs/02 §5.5, openheilig `tiles.pak`). Belegt (world_tables_all): `+0x00` Name `iso*.tga`, `+0x20` texture.pak-Eintrag, `+0x24` Raute = Index % 18, `+0x28` 0, `+0x2C` 65536; je 18 Kacheln eine Gruppe mit einem Namen und einer Textur, 5.008 Gruppen mit 5.008 verschiedenen Blättern, jedes 256 × 256.

### mixed.pak (MIX v0)

32.096 Einträge (docs/02 §3.3, openheilig `mixed.pak`). Eintrag 0 ist ein Kopf von 16 Byte. Sprite: `u32 n, u16 Breite, u16 Höhe, i16 dx, i16 dy, u32 0xCCCCCCCC`, dann `n` Stücke zu 64 Byte: `char[32]` Atlasname, `u32` texture.pak-Eintrag, `u16 x1, y1, x0, y0`, `u32 0`, `f32 u0, v0, u1, v1`.

Belegt (world_tables_all): 16.255 Sprites mit Stücken, 15.840 ohne; 209.956 Stücke; die Reihenfolge im Stück ist `x1, y1, x0, y0` (erster Sprite: Stück 11..75 × 0..64 zu UV 0..0,25); jedes Stück ist im Atlas so groß wie im Sprite und liegt auf ganzen Texeln; 62.406 Stücke ragen über Breite oder Höhe; die Stücke nennen 10.585 Atlanten `MIX*.444` zu 256 × 256. `dx, dy` ist bei 15.883 Sprites die Verneinung der kleinsten Stückecke, bei 372 nicht (docs/02 §3.3 sagt "die Verneinung", ohne Ausnahme). Angewendet wird es nicht (openheilig).

### Items.pak (ITM v5), nur fürs Zeichnen

32.768 × 128 Byte, Verzeichnistyp 2 = belegt (docs/02 §6.1). Belegt (world_tables_all): 17.408 belegte Plätze, Arten (`+0x00 u8`) 9: 9.010, 25: 4.533, 2: 2.485, 13: 737, 34: 543, 12: 38, 29: 11, 8: 8, 6: 5, 1: 2, 0: 36; jeder Sprite-Verweis `+0x10` liegt in mixed.pak. Gelesen und vermutet nach docs/02 §6.1: `+0x00` als u32 die Typflags (0x4 Unterlage, 0x200 oberes Stockwerk, 0x10000 Schatten, 0x800000 Liste 4), `+0x04` Atlas der Miniaturen, `+0x10` Sprite, `+0x37` Name, `+0x5B..+0x64` Schatten. `Items03.pak` (ein Typ, 3999, ein Modell) wird nicht gebraucht.

### Texturen nach Namen

Belegt (world_tables_all): `SHADOW_TREE00.TGA` ist texture.pak 14942 (wie docs/02 §6.1); alle Bilder der 14 Flüssigkeitsmaterialien (`B_WATER00.TGA` bis `E_LAVA49.TGA`, Reihen und Bildzahlen aus docs/02 §5.2) liegen in texture.pak.

## Darstellung

Koordinaten (docs/02 §5.3): globale Zelle `(cx, cy)`. In der Ebene der Statics (`X = 48 (cx - cy)`, `Y = 24 (cx + cy)`) liegt dort die obere Ecke der Raute, ihre Mitte 24 Zeilen darunter (siehe "Lage der Rauten"). Ecken um die Mitte links (-48,1875, 0), oben (0, -24,1875), rechts (48,1875, 0), unten (0, 24,1875), jede um ihre Eckhöhe angehoben. Die Kamera ist der Weltpixel in der Bildmitte, Zoom 1 = ein Texel je Pixel.

Ablauf je Bild (docs/re/drawing.md "The rows", "The liquid cells"):

1. Zeilen `d = cx + cy` von oben, jede von links nach rechts (`cx` aufsteigend). Für Zellen im Bild das Bodenviereck; für Zellen in einem erweiterten Bereich (2.100 Pixel unter dem Bild, 900 darüber, 1.200 rechts, 1.150 links; docs/02 §5.6 misst höchstens 2.034, 841, 1.139, 1.080) werden die Statics der Kette in fünf Listen einsortiert.
2. Bodenauflagen aller Zellen im Bild in derselben Reihenfolge.
3. Miniaturen der Liste 0 in Flüssigkeitszellen, dann die Flüssigkeitsoberflächen.
4. Listen 0 bis 4, jede in Einfügereihenfolge, ohne Tiefentest.

Einzelheiten:

- Bodenviereck: Kachel → Blatt und Raute, UV-Tabelle der 18 Rauten aus docs/02 §5.4 (Zeile `d / 2`, Spalte `d % 2`, ungerade Zeilen um 52 versetzt, Zeilenschritt 25, Spaltenschritt 104, Zuschläge 0,512 Texel). Gezeichnet als Streifen links, oben, unten, rechts, also geteilt an der senkrechten Diagonale (belegt am Orakel, "Lage der Rauten"). Farbe Texel mal Ecklicht, deckend.
- Bodenauflage: gleiches Viereck, Farbe der Bildkachel mal Ecklicht, Alpha aus der Maskenkachel an deren eigener Raute; ohne Maske Alpha der Bildkachel (openheilig `floor.pak`, docs/02 §5.6 Punkt 3).
- Flüssigkeit: Material nach Natur aus keyx, Bild aus der Uhr (alle Bilder in 2.048 ms), ein Bild über 4 × 4 Zellen, Oberfläche flach auf Höhe 0, Eckalpha = Betthöhe mal Materialfaktor auf 0..255, weiß (docs/re/liquids.md). Die zweite Lage der klaren Wasser (`DETAILLEVEL` 2) fehlt.
- Listen (docs/02 §6.1): Typbit 0x4 → Liste 0, wenn Miniatur oder Maske 1, sonst Liste 2; Typbit 0x800000 → Liste 4; sonst Liste 3. Liste 1 = eigene Schatten (Typbit 0x10000, ohne Flag 0x800, Maske 1); ein Sprite mit Schattentyp und Maske ≥ 2 bekommt den Schatten unmittelbar vor sich. Belegt im Startsektor (world_start_sector): Liste 0 442 Statics (186 Miniaturen), Liste 2 5, Liste 4 3, 267 Statics mit Schattentyp, alles wie docs/02 §6.1 und docs/re/drawing.md.
- Gebäude (docs/re/drawing.md "Buildings: masks and layers"): in einer Zelle mit Bit 0 kommt ein Static der Listen 0, 2, 4 oder mit Flag 0x8 nur, wenn seine Maske dem Zustand des Gebäudes gleicht. Gebäude = erstes Static mit Flag 0x10 in der Kette der Ankerzelle. Zustand fest 1 (draußen; Triggers.PAK hat in jedem Datensatz 1, docs/02 §5.5), Triggers.PAK wird deshalb nicht gelesen. Kinder (Stockwerke) werden nicht gezeichnet.
- Sprite: Ecke (0, 0) auf der Lage des Statics, Stücke eins zu eins aus den Atlanten, Texel mit Alpha ≤ 0x40 verworfen, die übrigen gemischt (docs/re/drawing.md "Blending").
- Miniatur: Quadrat aus dem Atlas des Typs, obere linke Ecke auf der Lage, mit Flag 0x40 Bild 0 des Rasters, gedreht um die Lage; gemischt ohne Alphatest (openheilig `statics.gd`, docs/re/drawing.md "Blending").
- Schatten: Zelle des Atlas `SHADOW_TREE00` (16 × 16), Viereck aus Fuß, Form und Größe des Typs, weiß mit Alpha 255 (Tag) (docs/re/drawing.md "The statics' shadows").

Leistung (world_start_sector, 1280 × 720 vor der Kapelle, Zoom 1, Texturen im Speicher): 0,06 s je Bild, davon etwa 0,011 s Boden, 0,029 s Auflagen (1.094 Stück), 0,02 s Statics. Der erste Aufbau eines Sektors (Entpacken, Ketten lesen) liegt im Millisekundenbereich; alle 6.050 Sektoren samt Ketten prüft der Test in 2,5 s.

## Lage der Rauten (06.12.2026, gegen das Orakel, Karte 3413)

Verglichen wurde die Kapelle am Start in 1024x768 (Lauf `s6-gog`, `docs/slice.md`).

- Boden, Auflagen und Flüssigkeiten lagen 24 Zeilen zu hoch, ebenso alle Figuren und Objekte gegenüber den Statics. Die Welteinheiten werden deshalb ohne Verschiebung abgebildet (`Y = 24 (gx + gy)`), die Mitte der Raute liegt bei `24 (cx + cy) + 24`. Gemessen am Pflaster: 48 bis 59 % abweichende Pixel vorher, 11 bis 17 % danach, mit den beiden Punkten darunter unter 2 %.
- Eckversatz des Originals ±48,2 / ±24,2 (belegt, `0x624A00`, Konstanten `0x8920C4` bis `0x8920D0`). Hier auf das Raster von 1/16 Pixel gerundet (48,1875 / 24,1875), damit Direct3D 9 und der Software-Renderer dieselben Pixel treffen.
- Direct3D 7 tastet an den ganzzahligen Bildpunkten ab, unsere Renderer in der Pixelmitte. Die Rauten bekommen das halbe Pixel dazu.
- Teilung an der senkrechten Diagonale: die waagerechte Teilung wich am Pflaster deutlich stärker ab (9,9 und 12,5 % gegen 5,1 %).

Offen: Sprites tastet das Original genau auf Texelgrenzen ab. Welcher Texel dort gewinnt, hängt vom Rasterer ab (hier Mesa llvmpipe); einzelne Sprite-Stücke sitzen im Orakel deshalb eine Zeile tiefer.

## Kamera (06.12.2026, Karte 3413)

`game::OriginalCamera` (`game/camera.h`), im Original-Modus statt der eigenen Kamera. The offset beside the open inventory: `module-hud.md` "The view beside the inventory".

- Ziel: Punkt des Helden samt Standhöhe, auf ganze Pixel abgeschnitten, in der Bildmitte. Die Lage des Helden ist im Original ganzzahlig. Belegt durch Lesen des Speichers im Orakel: Held `(173688, 134781)` (Objekt `+0x1C`, `+0x20`), Standhöhe `+0xF0` = 0, Punkt der Weltansicht (Objekt mit der vtable `0x8920F8`, `+0x14`, `+0x18`) `(34799, 137951)`.
- Folge (übernommen, `0x610380`, OpenSacred `docs/re/drawing.md` "The view's point"): je Bild den halben Weg, zur Null hin abgeschnitten, über 256 Pixel sofort. Nach zwei Gängen im Orakel stand die Ansicht je ein Pixel vor dem Ziel, auf der Seite, von der sie kam.

## Durchsichtige Bäume (08.12.2026, Karte 3714)

`scene::WorldScene`, nicht `world::WorldRenderer`.

Belegt an `Sacred.exe` (mit capstone gelesen):

- Betroffen sind Sprites, deren Typ das Bit `0x10` im ersten Wort von `Items.pak` trägt (`0x63061D`): Bäume, auch die Mauern mancher Gebäudehüllen (OpenSacred `docs/re/drawing.md` "The trees about the heroes").
- Das Bild führt eine Liste von Punkten (Renderer `+0x96B3C`, je x, y, Zähler, Anteil k), leer zu Beginn (`0x6325CE`), höchstens 99 (`0x631665`). Der Punkt ist die Mitte des Rahmens der Figur (`0x6315F0` bis `0x63162E`).
- Je Ecke eines Stücks im Kasten `r = TransSize / Zoom des Originals` um einen Punkt (`0x630626` bis `0x6306C6`): Abstand ganzzahlig gerundet, `t = min(d / r, 1)`, Alpha `TransValu * (1 - k) + (255 - TransValu) * t`, abgeschnitten (`0x630761` bis `0x6307AE`). Der letzte Treffer gilt, jeder zählt den Zähler hoch (`0x6307BA`).
- Nach jedem Sprite, gleich welchen Typs: `k += Zähler / (4 * Stücke)`, höchstens 0,8 (`0x6309B5` bis `0x630A16`, Konstante `0x890820`). Der Zähler wird im Bild nicht zurückgesetzt.
- `TransSize` 190 und `TransValu` 50 stehen in `Balance.bin` (Abbild `+0x960`, `+0x964`).

Der Alphatest der Sprites (> `0x40`) läuft auf Texel mal Eckalpha: nah am Punkt fallen Texel ganz weg, weiter außen bleibt die Krone als Schleier.

Wessen Punkt zählt (OpenSacred, dort am Code `0x631485` bis `0x6315EA`; hier nicht selbst gelesen): der eigene Held, sein Pferd, seine Begleiter, Feinde mit Fernwaffe, solange er lebt, und wer kämpft. Umgesetzt sind Held, Begleiter (`Creature::follows`) und Kreaturen in Kampfhaltung, Angriff oder Treffer.

Eigene Festlegungen und Lücken: der Punkt liegt 60,8 Pixel über den Füßen, das ist die Rahmenmitte für die Größe 20 x 170 (`0x44CF20`, OpenSacred `docs/re/cursor.md`); die Typen mit eigener Größe (`0x428850`) nehmen denselben Wert. Pferde und der Fall "Feind mit Fernwaffe, der noch nicht kämpft" fehlen. Der Weg der Flüssigkeitszellen (`0x62E410`) bleibt außen vor.

Test `sacred_test <spiel> game_tree`: Alphawerte wie am laufenden Original abgelesen, Held hinter Fichten bei 3470,2790 ohne Durchsicht zu 19 %, mit ihr zu 99 % sichtbar, Direct3D 9 gegen Software dabei gleich (68 von 160.000 Pixeln um mehr als 8 verschieden). Zum Ansehen: `uv run --no-project python -I tools/try.py baeume`.

## Innenräume und Stockwerke (08.12.2026, Karte 3714)

Im Spiel (`scene::WorldScene`, `scene::ActorScene`, `game::Terrain`); `world::WorldRenderer` bleibt beim Zustand 1.

- Der Zustand eines Gebäudes ist ein Bit: 1 draußen mit Dach und Hülle, `1 << n` auf Stockwerk n. Teile mit passender Maske werden gezeichnet (`building_admits`), Objekte und Kreaturen eines Stockwerks nur, wenn der Zustand es zeigt oder das Gebäude offen ist (Flag `0x400`), die der Ebene 0 immer (OpenSacred `docs/re/drawing.md` "Buildings: masks and layers").
- Eingang, Ausgang und Treppen wechseln Ebene und Zustand (Zellen mit den Halbbytes 9, 10 und 5 bis 8).
- Ab dem zweiten Stockwerk steht eine Figur um `Static.PAK +0x33` des Stockwerks mal 28 Einheiten höher.

Offen: die Tiefe der Bodensprites oberer Stockwerke (Typbit `0x200`, 220 Objekte in der Welt), durch die das Original verdeckt, was unter ihnen steht; hier sieht man dort Figuren der Ebene 0 durch den Boden. Offen auch: wird der Held aus einem Gebäude versetzt (`Game::place_hero`, Teleport, `-tp`), behält es seinen Zustand und bleibt ohne Dach, bis er es wieder betritt und verlässt; was das Original dabei tut, ist nicht gelesen.

Test `sacred_test <spiel> game_floors`: Haus bei 3334,2530 (Treppe hinauf und hinunter, Objekte nur im gezeigten Stockwerk), Turm bei 3342,2507 mit drei Stockwerken (Höhen 224 und 448).

## Prüfansicht

`sacred.exe -preview world [-sector X,Y] [-cell x,y] [-zoom z]`. Ohne Angabe steht die Kamera bei Zelle 3237,2520 vor der Kapelle des Klosters im Startsektor 50,39, dem Start des Seraphim (docs/re/drawing.md "An object's layer": die Stufen der Kapelle bei 3237,2522, der Novize der ersten Quest dort). Pfeiltasten oder WASD scrollen (Umschalt schneller), Bild auf/ab zoomt (0,1 bis 2), F1 bis F4 schalten Bodenauflagen, Statics, Schatten und Flüssigkeiten. Der Fenstertitel zeigt Sektor, Zelle, Zoom und Zähler.

Bilder unter dem Bilderordner, aufgenommen mit `-shot <datei.bmp> -shot-at 3`, mit ffmpeg nach PNG:

| Bild | Aufruf | Zu sehen |
|---|---|---|
| `m2-welt-kloster.png` | Vorgabe | Kapelle mit Treppe, Kreuzgang, Platz mit Statue, Büsche mit Schatten |
| `m2-welt-startgebiet.png` | `-cell 3237,2540 -zoom 0.25` | Kloster, Teich mit Pavillon und Brücke, Feld, Blumengarten, Haus, wie docs/02 §5.6 die Python-Ausgabe beschreibt |
| `m2-welt-teich.png` | `-cell 3230,2546` | Wasser mit flachem Ufer, Seerosen (Miniaturen), Brücke |
| `m2-welt-hafen.png` | `-sector 53,40 -zoom 0.5` | Stadt im Osten: Lagerhaus, Zaun, Boote, Brunnen |
| `m2-welt-hedgenton.png` | `-sector 48,35 -zoom 0.5` | Platz in Hedgenton mit Häusern |
| `m2-welt-sandmeer.png` | `-sector 45,54 -zoom 0.5` | Wüste mit Dünen, Kakteen, Schatten |
| `m2-welt-lava.png` | `-sector 52,85 -zoom 0.5` | Höhle mit Lava, Felswänden |

## Vermutet

- Höhenrichtung (positiv = nach oben auf dem Bildschirm) und 1 Einheit = 1 Pixel: docs/02 §5.3, im Bild stimmig, nicht an der Exe geprüft.
- Flüssigkeiten bekommen denselben Eckversatz und das halbe Pixel wie der Boden; an Wasser ist das nicht mit dem Orakel verglichen.
- Flüssigkeiten: u entlang x, v entlang y (docs/re/liquids.md sagt selbst "not verified").
- Miniaturen mit Bildfolge zeigen Bild 0; Takt und Bildzahl (`+0x31`, `+0x32`) sind nicht umgesetzt.
- Bildkachel 0 einer Bodenauflage wird gezeichnet wie jede andere Kachel (3.369 Auflagen, gehäuft in den Sektoren 34..35, 83..84, einer Mine). Ob das Original 0 als "keine" behandelt, ist offen; ohne sie fehlen dort helle Streifen neben den Gleisen.
- Statics, deren Typ einen leeren Platz nennt (2.361), und Sprites ohne Stücke (70) zeichnen nichts.
- Linearer Filter des Originals bei Zoom > 1,2 und für Schatten ist nicht umgesetzt, überall Punktfilter.

## Offene Punkte

- Nacht und Licht: Schattenalpha `255 - N` fehlt. `WorldRenderer` zeichnet Tag; Nacht, Verlies und die Lichtradien der Typen mit 0x20000 legt die Sitzung über das Bild (`module-game.md` "Lichtquellen und Verliesdunkel").
- Zweite Lage der klaren Wasser (`DETAILLEVEL` 2), Übergänge des Bodens (`0x62D3C0` laut docs/re/drawing.md) über die Auflagen hinaus sind nicht untersucht.
- `WorldRenderer` kennt nur den Gebäudezustand 1; Innenräume zeigt das Spiel (oben "Innenräume und Stockwerke"). Die Tiefe der oberen Stockwerke (Typbit 0x200, `+0x33`) fehlt.
- Bewegliche Objekte, Figuren und Skriptobjekte (Türen sind Skriptobjekte, docs/02 §5.7) kommen mit den Modellen (Meilenstein 4) und Skripten.
- Die 27 Gebäudezellen ohne Gebäude im Anker und die 372 Sprites, deren `dx, dy` nicht zur kleinsten Stückecke passt, sind nicht erklärt.
- Leistung: 0,06 s je Bild in 720p reicht für die Prüfansicht; flüssig wird es mit dem D3D9-Renderer (Meilenstein 3).

## Integration

Keine bestehende Datei geändert. Neu sind nur `engine/world/*` (vom Glob in `engine/CMakeLists.txt` erfasst), `app/preview_world.cpp` (registriert sich mit `SACRED_PREVIEW`), `tests/test_world.cpp` (vom Glob in `tests/CMakeLists.txt` erfasst) und dieses Dokument. Für den Integrations-Agenten: in `docs/xp-build.md` die Zeile 2 der Tabelle "Stand" nachtragen.

## Namensgleichheit (05.12.2026)

Zwei verschiedene Strukturen hießen `sacred::ItemType` (hier und in `engine/gamedata/items.h`). Beide haben Vorgabewerte, also eingebettete Konstruktoren und Destruktoren mit demselben Namen; der Linker behält davon nur eine Fassung (Verstoß gegen die Ein-Definition-Regel), und in einer Exe mit beiden Paketen kann der falsche Konstruktor Speicher überschreiben. Die Struktur dieses Pakets heißt deshalb `StaticItemType`. Derselbe Fehler bei `RasterVertex`/`RasterState` (hier und in engine/model) brachte die Heldenwahl zum Absturz (`docs/module-model.md`).
