# Modul model: Granny-Modelle und Animationen (Meilenstein 4)

Stand 05.12.2026. Eigener Leser für `PAK/models.pak` und `PAK/models03.pak` (MDL v3) und die darin liegenden Granny-1.2b-Dateien, CPU-Skinning, Animation und ein kleiner Software-Rasterizer. `granny.dll` wird weder geladen noch aufgerufen, kein fremder Code ist übernommen.

## Dateien

| Ort | Inhalt |
|---|---|
| `engine/model/mdl.h/.cpp` | `ModelPak`: MDL-Kopf, Beschreibungen (Name, Datenoffset, Flags, 256 Bewegungsplätze, Eigenmaßstab), Granny-Datei eines Eintrags lesen |
| `engine/model/grn.h/.cpp` | `parse_grn`: Container mit CRC-Prüfung, Knotenbaum, Zeichenketten, Objekte, Kanäle, Skelett, Form, Netze, Gewichte, Texturen, Materialien, Durchgänge, Spuren; `crc32_ieee` |
| `engine/model/anim.h/.cpp` | Kurven auswerten (Art 0, 1, 2), Spuren an ein Modellskelett binden, Weltmatrizen der Pose |
| `engine/model/render.h/.cpp` | `TextureLookup` (Texturname nach `texture.pak`), `Camera`, `ModelInstance` (Pose, Skinning, Zeichnen) |
| `engine/model/raster.h/.cpp` | Software-Rasterizer: Dreiecke mit perspektivisch richtiger Textur, Z-Puffer, Alphatest, Alphamischung, Gouraud-Helligkeit, Schnitt an der Nahebene, Linien |
| `engine/model/outfit.h/.cpp` | welche Teile ein Held zeigt und an welchen Knochen (Plätze, Steckdosen, Standardteile), gemeinsam für Heldenwahl und Welt |
| `engine/model/equipment.h/.cpp` | Weltmatrizen getragener und gehängter Teile aus der Pose des Trägers |
| `engine/model/item_effect.h/.cpp` | Zusatzschichten (Glanz) der Teile mit Item-Flag `0x100000` |
| `engine/model/math3d.h` | `Vec3`, `Quat`, `Mat3`, `Mat34` |
| `app/preview_model.cpp` | Prüfansicht `-preview model` |
| `tests/test_model.cpp` | `model_mdl_headers`, `model_grn_all`, `model_heroes` |

## Quellen

Formatwissen, nur gelesen, kein Code übernommen:

- OpenSacred `docs/02-data-formats.md` §4.1 (MDL-Container, Beschreibungen, Plätze, Maßstab), §4.2 (GRN-Container, Objekte, Skelett, Netze, Gewichte, Materialien, Durchgänge, Spuren, Interpolation), §4.5 (Texturbindung, unbenutzte Positionen, Normalen der Länge 0), `docs/re/motions.md` (Bedeutung der Plätze), `docs/re/drawing.md` ("The models' light", Alphatest).
- openheilig `formats/granny-grn.md`: "The material chain", "From the texture name to the pak entry" (letzter Eintrag gewinnt, finding 1258), "Which SUBMESH a draw batch paints", "Per-bone animation record", "Confirmed against retail" (Durchgänge der Seraphim).
- karolak6612/open-grn: README und Aufbau gelesen; nichts daraus übernommen, keine Angabe hier stützt sich allein darauf.

"Belegt" heißt unten: mit dem eigenen Leser an allen Dateien der GOG 2.28 nachgeprüft (`tests/test_model.cpp`), meist mit genau den Zahlen, die OpenSacred mit seinem Skript `grn_dump.py` gezählt hat.

## MDL-Container (`models.pak`, `models03.pak`)

Belegt an allen 4.993 + 4 Einträgen (`model_mdl_headers`):

- Kopf `MDL` v3: `+0x04` Anzahl, `+0x08` Modelle, `+0x0C` Bewegungen, `+0x10` 1194 (ModelDesc), `+0x14` 256 (MotionDesc), `+0x18` X. `models.pak`: 4.993 = 1.572 + 3.421, X = 13.268. `models03.pak`: 4 = 2 + 2.
- Verzeichnis ab `0x100` wie alle PAK (`assets/pak.h`): erst alle Modelle mit Flag `0x40`, dann alle Bewegungen mit `0x41`. Eintrag 0 und der erste Bewegungseintrag sind die Platzhalter `INVALID_MODEL` und `INVALID_MOTION` ohne Daten.
- Beschreibung: `char[32]` Name, `u32 0xFF`, `u32` Datenoffset (= Eintragsoffset + Beschreibungsgröße), `u32` Datengröße, `u16` Flags (3 Modell, 5 Bewegung, 0 Platzhalter). Verzeichnisgröße = 1194 + 2 x Daten (Modell) bzw. 256 + Daten (Bewegung), bei allen Einträgen.
- Genau ein Name hat 33 Zeichen (`VAMP_WEAPON_SWORDLONG_2HANDED.GRN`, Eintrag 1546) und überschreibt das `0xFF`-Wort; `ModelPak` kürzt auf 32 Zeichen, auch bei der Suche.
- ModelDesc `+0x70`: 256 x `u32` Bewegungsplätze, Ordinalzahl der Bewegung im selben Archiv (Eintrag = Modellzahl + Ordinalzahl), 0 = leer, Platz 0 immer 0, alle im Bereich. `SERAPHIM.GRN` Platz 1 ist `SERA_IDLE_BH.GRN`.
- ModelDesc `+0x470`: 3 x `f32` Eigenmaßstab, `MEDUSA.GRN` 0,43.

Vermutet (nicht geprüft, aus OpenSacred §4.1 übernommen): die Bedeutung der Plätze (1 bis 13 Stehen, 14 bis 26 Kampfhaltung, 27 bis 39 Gehen, 40 bis 52 Laufen, ab 79 Angriffe), die Bedeutung von X, und dass das Spiel den Maßstab der zweiten und dritten Achse negiert (Spiegelung, die auf dem Bildschirm nicht sichtbar wird). `ModelInstance` verwendet nur den ersten Wert ohne Spiegelung.

## Granny 1.2b (`.GRN`)

### Container und Knotenbaum

Belegt an allen 4.993 Dateien, CRC-32 in allen Sektionstabellen und Sektionen gültig:

- `0x00` 64 Byte Signatur, `0x40` Wurzelkopf `{0xCA5E0000, 3 Sektionen, CRC-32 der Sektionstabelle, 0, Größe ab 0x40 bis Dateiende, 12 Nullbytes}`, `0x60` Sektionstabelle 3 x `{Kennung, 0, Offset, CRC-32 der Sektion, 0}`. Eine Sektion reicht bis zur nächsten, die letzte bis Dateiende. CRC nach dem zlib-Polynom (eigene Umsetzung `crc32_ieee`).
- Sektion: `u32` Knotenzahl, 12 Byte ohne Bedeutung, dann Knoten `{u32 Kennung, u32 Offset ab Sektionsbeginn, u32 Anzahl Nachfahren}` in Vorordnung. Die Daten eines Knotens reichen bis zum Offset des nächsten Knotens; letzter Knoten `0xCA5EFFFF`. "Nachfahren" zählt den ganzen Teilbaum, nicht nur die Kinder (an den Daten geprüft: so gehen alle Teilbäume auf).
- Inhalt steht in Sektion `0xCA5E0103`; `0102` und `0101` werden nicht gebraucht.

Zur Aufgabenstellung (Kompression, Zeiger-Fixups, Typbaum): Granny 1.2b hat nichts davon. Belegt: alle Sektionen ergeben ohne Entpacken gültige CRC und einen geschlossenen Knotenbaum, Verweise sind Nummern (ab 1) auf Knoten gleicher Art und keine Zeiger. Gepackte Sektionen, Fixup-Tabellen und Typbeschreibungen sind Merkmale von Granny 2 (`.gr2`), die Sacred-Dateien kennen sie nicht. Es gibt deshalb keine Entpack- oder Fixup-Stufe im Leser.

### Objekte, Kanäle, Skelett, Form

Belegt (Struktur aus OpenSacred §4.2, am Datensatz nachgeprüft):

- `0200` Zeichenketten: `u32` Anzahl, `u32` Länge, dann nullterminiert.
- `0F03` → `0F00` Objekte → `0F05` → `0F01` Eigenschaft (`u32` Schlüssel) → `0F06` → `0F02` `{f32, u32 Zeichenkette}`. Gelesen werden `__ObjectName` und `__FileName`.
- `0B01` → `0B00` Kanäle, je ein `0F04` mit der Objektnummer ab 1.
- `0507` → `0505` → `0508` → `0506` Knochen zu 68 Byte: `u32` Elternteil (ab 0, Wurzel zeigt auf sich), `f32[3]` Verschiebung, `f32[4]` Quaternion x, y, z, w, `f32[9]` Skalierung/Scherung. Jeder Elternteil steht vor dem Kind (geprüft, sonst Ausnahme).
- Knochennamen: `0C01` → `0C00` → `0C07` → `0C08` → `0C02` mit einem Kanal ab 1 je Knochen; Name = `__ObjectName` des Kanalobjekts. `SERAPHIM.GRN` Knochen 0 heißt `__Root`.
- `0C06` → `0C03` Formnetz (`u32` Netznummer ab 1) → `0C09` → `0C0A` je 32 Byte `{u32 Knochen ab 0, f32 Radius, f32[3] min, f32[3] max}`; Eintrag k ist der lokale Knochen k der Gewichte.
- Ruhelage: lokal `T * R * SS`, Welt = Eltern * lokal. Belegt über die Hüllen der Formnetze: alle 22.457 Einträge mit gewichteten Positionen umschließen diese Positionen im Knochenraum der Ruhelage (Toleranz 0,5 % der Hüllengröße).
- Zahlen: 70.242 Knochen in Modelldateien, 258.760 in Bewegungsdateien (wie OpenSacred).

### Netze, Gewichte, Durchgänge

Belegt:

- `0602` → `0601` Netz → `0604` → `0603` → `0801` Positionen, `0802` Normalen (`f32[3]`), `0804` → `0803` Texturkoordinatensätze (`u32 3`, dann `f32[3]`). Danach `0702` Gewichte, `0901` Dreiecke, `0F04` Name.
- `0901`: 24 Byte je Dreieck, `u32 position[3], u32 normal[3]` (eigene Indizes je Attribut).
- `0702`: `u32` Eckenzahl (= Positionen, oder 0 bei starren Netzen), `u32` höchster lokaler Knochen, `u32` meiste Einflüsse, dann je Ecke `u32 n` und `n x {u32 lokaler Knochen, f32 Gewicht}`. Alle Gewichte summieren sich auf 1 (Toleranz 1e-4), höchstens 7 Einflüsse, 60 Ecken mit mehr als 4.
- Zahlen in Modelldateien: 2.555 Netze in 1.568 Dateien, 412.698 Positionen, 510.181 Normalen, 706.145 Dreiecke; 23 Bewegungsdateien tragen Netze (207 Netze).
- `0304` → `0301` Textur → `0305` → `0303 {u32 Breite, u32 Höhe, u32 Format}` mit Nutzlast, `0F04` Name. Formate: 7 extern 1.944, 4 und 5 VTex 126 und 129, 0 RGBX 6, 1 RGBA 9.
- `0D01` → `0D00` Material: `0D03 {0, u32 Textur ab 1, 1}` (2.214) oder `0D02 f32 rgba[4]` (325).
- `0E01` → `0E00` → `0E07` → `0E02` Durchgang `{u32 Formnetz ab 0, u32 Material ab 1}` → `0E03` mit zwei Quellen in der Folge Farbe, Texturkoordinaten (je `0E05` Konstante `f32[3]` oder `0E04` Satznummer), dann `0E06`: `u32` Anzahl, je Dreieck `u32` Dreieck und je Ecke ein `u32` Satzindex pro Satzquelle. Der Durchgang nennt ein Formnetz, das Formnetz das Netz (openheilig "Which SUBMESH").
- Jedes Dreieck eines gezeichneten Netzes gehört genau einem Durchgang (3.193 Durchgänge, keine Lücke, keine Doppelung).
- `SERAPHIM.GRN`: sechs Durchgänge mit 144, 358, 612, 390, 280, 270 Dreiecken und den Texturen `Sera_hair`, `_body`, `_arms`, `_legs`, `_head`, `_boots` (wie openheiligs Mitschnitt des Originals).

### Spuren

Belegt:

- `1205` → `1200` → `1203` → `1204` Spur: `u32` Kanal ab 1, `u32 0`, `u32` Anordnung (1 getrennt, 0 verschränkt).
- Getrennt: 52-Byte-Kopf (Anordnung, Arten der drei Kurven, Schlüsselzahlen nt, nq, ns, Zeitwähler 0, 1, 2, Nullwort), dann die Zeiten der drei Kurven, dann `f32[3]`, `f32[4]`, `f32[9]` Schlüssel. Größe genau `52 + 16 nt + 20 nq + 40 ns` bei allen 255.493 Spuren.
- Verschränkt: 12-Byte-Kopf, Bilder zu 68 Byte (Zeit, Verschiebung, Drehung, Skalierung/Scherung), 3.069 Spuren.
- 258.502 Spuren in 3.417 Bewegungen, 60 in Modellen. Alle Zeiten steigen streng ab 0, Arten nur 0 bis 2. Ein Längenfeld gibt es nicht: die Dauer ist die letzte Schlüsselzeit, 0,15 bis 80,9 s.

Vermutet: verschränkte Bilder werden linear gemischt (OpenSacred §4.5 macht es so; die Original-Laufzeit ist dazu nicht gelesen).

## Animation

- Interpolation (`anim.cpp`, Formel siehe Kopf von `anim.h`): Art 0 hält, Art 1 linear, Art 2 quadratischer B-Spline mit Kontrollpunkten. Herkunft: OpenSacred §4.2 "Interpolation", dort community-reported nach openheilig, das die Formel am Korpus hergeleitet und gegen Posen der Original-Laufzeit geprüft hat. Hier vermutet, nicht selbst gegen das Original geprüft.
- Drehungen: Schlüssel in die Halbkugel des späteren Schlüssels drehen, mischen, normieren.
- Bindung (`bind_animation`): eine Bewegung hat ein eigenes Skelett, oft in anderer Knochenfolge. Spur → Knochen der Bewegung über die Form, dann Abgleich mit dem Modell über den Namenspfad ab der Wurzel, sonst über den Namen, wenn er im Modell nur einmal vorkommt. `SERA_IDLE_BH` bindet 69 von 72 Knochen der Seraphim. Belegt ist nur, dass Namen nicht eindeutig sind; die Regel selbst ist eigene Festlegung nach OpenSacred §4.5.
- Knochen ohne Spur stehen in der Ruhelage des Modells (OpenSacred §4.5, Verhalten von Granny; vermutet).
- Maßstab: `ModelInstance` multipliziert Positionen und alle Verschiebungen (Ruhelage und Spuren) mit dem Eigenmaßstab, wie OpenSacred §4.1 es für `GrannyTransformModel`/`GrannyTransformAnimation` beschreibt.
- Skinning auf der CPU: Matrix je lokalem Knochen = Welt(Knochen) * Ruhelage(Knochen)^-1, je Position die gewichtete Summe. Normalen haben eigene Indizes und keine Gewichte; sie folgen der Mischmatrix ihrer Position (die Ecke gehört zu einer Position). Belegt: in der Ruhelage verschiebt das Skinning keine Position der Seraphim (Fehler 9e-6).
- Vom Mischer des Originals ist im Spiel das Überblenden umgesetzt (unten); Wurzelbewegung und `AddControlledPose` fehlen. Die Prüfansicht spielt eine Bewegung in Schleife.

### Überblenden (08.12.2026, Karte 3714)

`scene::MotionFade` und `anim.h` `blend_world`, in `scene::ActorScene` für den Helden und jede Kreatur.

Herkunft OpenSacred `docs/re/motions.md` "A clip over the clip in play" (dort in `granny.dll` und `Sacred.exe` gelesen und am laufenden Spiel gesehen): Der Clip-Spieler `0x593320` legt die neue Bewegung über die laufende und lässt ihr Gewicht über die Blendzeit linear von 0 auf 1 steigen; die alte läuft darunter weiter und wird danach entfernt. Knochenlagen mischen linear, Drehungen sphärisch.

| Wechsel | Dauer | Beleg |
|---|---|---|
| ins Stehen | 0,15 s | `0x4F717C`, `0x5453F6` |
| ins Gehen und Laufen | 0,125 s durch Tempo, höchstens 0,2 s | `0x4F552F`, `0x593343` (`game::Hero::fade_len`); bei Kreaturen 0,125 s |
| in den Angriff und aus ihm heraus | 0,25 s | OpenSacred `docs/re/fight.md` |
| in den Tod | 0,25 s | angenommen |

Die Trefferbewegung (Platz 175) ersetzt nichts: `0x593770` legt sie mit dem Gewicht `w + (1 - w) * e / 10` (`e` Sekunden seit Beginn, `w` 0,25, beim Helden 0,1) über die laufende Bewegung.

Eigene Festlegungen: wechselt die Bewegung während eines Überblendens noch einmal, fällt die älteste Schicht weg (das Original behält alle). Eine Figur, die länger als eine halbe Sekunde nicht gezeichnet wurde, beginnt ohne Überblenden. Nicht umgesetzt: der Treffer über einem laufenden Angriff (`game::FightPose` nennt dann nur den Angriff), die 0,2 s verketteter Schläge, Überblenden bei den Figuren anderer Spieler.

Test `sacred_test <spiel> game_motion`: Gewichte und Zeiten von `MotionFade`, im Spiel beim Loslaufen größter Sprung eines Knochens je Bild 23,2 Einheiten ohne und 7,0 mit Überblenden.

## Darstellung

- Texturen: Name des Materials + `.TGA`, ohne Rücksicht auf Groß-/Kleinschreibung, bei mehreren Einträgen gleichen Namens der letzte (openheilig finding 1258, OpenSacred §4.5). `TextureLookup` baut dafür ein eigenes Verzeichnis über `TextureArchive::info`, weil `TextureArchive::find` den ersten Eintrag liefert. `texture03.pak` wird nach `texture.pak` eingetragen (vermutet, die Namen überschneiden sich nicht).
- Belegt: 1.506 von 2.214 Texturmaterialien finden ihr Bild in `texture.pak`, 26 haben nur ein eingebettetes Bild, 682 keines (Ausrüstung, die das Spiel laut openheilig über `Items.pak +0x08` bemalt). Alle Durchgänge von Seraphim, Gladiator, Zwerg und Vampirin (Tag) finden ihre Textur.
- Durchgänge mit reinem Farbmaterial (Hilfsgeometrie) werden nicht gezeichnet (vermutet nach OpenSacred §4.2 und openheiligs Mitschnitt von `ELVE_SORCESS`; Schalter `-all-passes`). Farbsätze als Quelle (nur `EDLST_RUND_GESCHL_KLEIN.GRN` nicht weiß) werden nicht ausgewertet.
- V wird nicht gespiegelt, Bildzeilen von oben (OpenSacred §4.5; an den Bildern geprüft: Gesicht, Kleidung und Stiefel sitzen richtig).
- Licht nach OpenSacred `docs/re/drawing.md` "The models' light": weißes Richtungslicht entlang `(1, -1, -3)/sqrt(11)` im Bildraum, Umgebung 0,8 x 0,7 = 0,56, Streulicht 1, je Ecke. Normalen der Länge 0 nehmen die Dreiecksnormale.
- Alphatest: Texel mit Alpha <= `0x40` fallen weg, der Rest wird nach Alpha gemischt (OpenSacred `docs/re/drawing.md`: Vergleich `GREATER 0x40` der Sprites; dass Modelle dieselbe Schwelle nutzen, ist vermutet).
- Keine Rückseitenentfernung: 99,4 % der Dreiecke laufen gegen den Uhrzeigersinn (OpenSacred §4.2), die übrigen würden sonst Löcher reißen; der Z-Puffer genügt.
- Typen des Rasterizers heißen `ModelVertex` und `ModelRasterState` (bis 05.12.2026 `RasterVertex`/`RasterState`, gleichnamig mit den Typen von `engine/world/raster.h`): der Linker nahm für `ModelVertex v[3]` in `ModelInstance::draw` den Konstruktor der größeren Weltstruktur, der über das Feld hinaus schrieb; die Heldenwahl brach mit `0xC0000409` (Stapelprüfung) ab, belegt mit cdb an einem Build mit Symbolen.
- Rasterizer: Ecken im Kameraraum, Schnitt an der Nahebene, Tiefe als 1/w, Textur bilinear mit Wiederholung, Helligkeit perspektivisch richtig interpoliert.

## Prüfansicht

```
sacred.exe -preview model [-model <name|nr>] [-motion <name|nr>] [-slot <platz>] [-yaw <grad>] [-pitch <grad>]
           [-zoom <f>] [-time <s>] [-speed <f>] [-skeleton] [-all-passes]
```

Vorgabe ist `SERAPHIM.GRN` mit der Bewegung ihres Platzes 1 (`SERA_IDLE_BH`). Nummern sind Eintragsnummern in `models.pak`, Namen werden auch in `models03.pak` gesucht. `-time` hält die Bewegung an einer Stelle fest (für Bilder mitten in einer Animation). Tasten: Pfeile links/rechts drehen, auf/ab neigen, Bild auf/ab blättert durch alle 1.572 Modelle, Leertaste/N und B wechseln die Bewegungen der Plätze, +/- Abstand, K Skelett, P Pause. Der Fenstertitel nennt Modell, Bewegung, gebundene Knochen, Dauer, Dreiecke und fehlende Texturen; `sacred.log` listet die Durchgänge mit Netz, Textur und Hülle.

Bilder (Meilenstein 4) unter dem Bilderordner: `m4-modell-seraphim.png`, `m4-modell-seraphim-lauf.png`, `m4-modell-gladiator-angriff.png`, `m4-modell-zwerg.png`, `m4-modell-wolf-angriff.png`, `m4-modell-drache.png`, `m4-modell-skelett-angriff.png`, `m4-modell-troll-gehen.png`.

## Test (`sacred_test <spiel> model`)

Alle 4.993 Granny-Dateien in 1,5 s. Geprüft und bestanden: Köpfe und Beschreibungen beider Archive, CRC aller Dateien, alle Zähler oben (Knochen, Netze, Positionen, Normalen, Dreiecke, Spuren, Texturformate, Materialien, 682 fehlende Ausrüstungstexturen), Indizes im Bereich (Ausnahme im Leser sonst), Gewichte summieren zu 1, jedes Dreieck in genau einem Durchgang, Knochenhüllen der Ruhelage, Kurvenzeiten, endliche Abtastwerte, Seraphim-Durchgänge, Skinning in der Ruhelage, Bindung von `SERA_IDLE_BH`.

## Abgleich mit Bildern des Originals (05.12.2026)

Verglichen mit Bildern der Heldenwahl des Originals 2.28 in 1024x768 ohne Skalierung (Video https://www.youtube.com/watch?v=KeII65pZsak, Spiel mittig im 1080p-Bild bei (448, 156), Einzelbilder mit ffmpeg) gegen `-preview menu -screen hero -uw` der Engine:

- **Spiegelung**: nicht spiegelverkehrt, belegt durch das Bild: der Gladiator trägt Narben und Armband am Arm auf der linken Bildseite (sein rechter Arm), die Waldelfe stemmt die Hand auf der linken Bildseite in die Hüfte, der Dunkelelf blickt nach rechts, in beiden Bildern gleich. Damit ist die Wahl "Granny-Modell ohne die Spiegelung der Zeilen" (`docs/module-game.md`, Koordinaten) für die Heldenwahl bestätigt.
- **Ausrüstung**: das Original zeigt die Schauausrüstung der Figurentabelle, belegt durch die Bilder: Gladiator mit Zweihänder, weißem Rock und Gürtel, Seraphim mit Flügelbogen am Rücken, Dämonin mit Rüstung, Schwert und Schild, Zwerg mit Muskete und Lederzeug, Waldelfe mit Bogen, Kampfmagier mit Stab und Kapuze, Dunkelelf mit Klingen, Vampirin mit Schwert und weißem Haar. Die Engine hängt sie seit 06.12.2026 an (Karte 3418, `engine/model/equipment.h`): die acht Item-Typen der Tabelle kommen nach `0x70C710` in die Plätze 13, 12, 1, keinen, 0, 4, 2, 17; getragene Teile (Plätze 0 bis 7) nehmen die Trägerknochen gleichen Namens, Waffen und Schilde hängen mit ihrer Steckdose (`Bone_weapon_01`/`_02`, `Bone_spine`) an `Bone_weapon_01` bzw. `Bip01 R Hand`, `Bip01 L Forearm` (Schild) bzw. `Bip01 L Hand`, `Bip01 Spine2` (Flügel), ohne Maßstab der Steckdose; ein leerer Platz 0 oder 2 bekommt das Standardteil der Klasse. Die Umrisse (Schwert, Flügel, Schilde, Stäbe, Muskete) liegen im Bild wie im Orakel `p03`. Offen (Karte 3432): im Orakel `p03` sind Kopf und Haar des Gladiators (und Bart und Mütze des Zwergs in `p04`) trotz dunkler Figur hell: gemessen Haar (140, 109, 25), Gesicht (82, 73, 58), das ist die Textur mal (135, 171, 207) / 255, also die Tönung der beleuchteten Figur, während der Körper mit (16, 21, 25) dunkel ist; warum nur diese Teile, ist nicht gelesen (die Engine tönt die ganze Figur dunkel); die Haltung hängt vom Zeitpunkt der Bewegung ab und wird erst mit festem Zeitpunkt vergleichbar.
- **Licht der Heldenwahl** (Karte 3432, an der Exe belegt): keine Tönung. Je Figur legt `0x6F1250` zwei Richtungslichter an (`0x642B90`): A (Farbe 0,6/0,9/1,0, Umgebungsanteil 0,1 mal Farbe) brennt immer und kommt von oben, hinten, rechts; B (0,65/0,8/1,0, von oben vorn) schaltet `0x6F1B30` (`0x6F1C53` bis `0x6F1CC0`, `0x642FD0`) nur für die Figur unter der Maus und die gewählte zu. Material: Streulicht 1, Umgebung 0,7 (`0x642910`). Umsetzung `figure_light` in `engine/ui/hero_figures.cpp`, Bild gegen das Original praktisch deckungsgleich. Teile mit Item-Flag `0x100000` (Stiefel, Handschuhe, Gürtel, Flügel der Seraphim) bekommen zusätzlich den Glanz aus dem Abschnitt "Zusatzschichten".

## Zubehör des Helden (06.12.2026, Karte 3416)

Regeln in `engine/model/outfit.h` (Herkunft OpenSacred `docs/re/equipment.md`, dort am Code gelesen): Plätze 0 bis 7 und 14 bis 16 getragen (`0x401A70`), ebenso die Faustwaffen 4067 bis 4072 (`0x43EE30`); rechts `Bone_weapon_01` an `Bone_weapon_01` bzw. `Bip01 R Hand`, links `Bone_weapon_02` an `Bone_weapon_02` bzw. `Bip01 L Hand`, Schilde an den linken Unterarm (Zwerg `Shildbone`), Flügel mit `Bone_spine` an `Bip01 Spine2`; fehlt jeder Knochen, hängt das Teil an der Wurzel (`0x44C670`). Ringe und Pferd werden nicht gezeichnet. Ein leerer Platz zeigt das Standardteil der Klasse (`0x426580`). Jedes Teil nimmt die Textur seines Typs (`Items.pak +0x08`) für alle Durchgänge, wie es der Objektzeichner als Überschreibung setzt (`0x44B230`, OpenSacred `docs/re/drawing.md`); ohne Textur im Typ gelten die Namen im Modell. Das gilt auch für die Heldenwahl (vorher nur als Rückfall).

In der Welt hält `scene::ActorScene` die Teile des eigenen Helden nach seiner Ausrüstung (`HeroInventory::worn_types`, Wechsel wirkt im nächsten Bild) und `scene/scene_outfit` zeichnet sie nach dem Körper in dessen Pose. Die Texturnummern zählen über alle Archive hintereinander (`assets/texture_set.h`, gemeinsam für `TextureLookup` und `scene::TexturePages`); über `texture.pak` hinaus liegt in 2.28 nur `texture03.pak` (Items03, Typ 3999).

Test `sacred_test <spiel> outfit`: Regeln, Sitz von Schwert und Haar auf den Trägerknochen, Inventarwechsel, Pixelunterschied in der Welt mit Waffe und mit Rüstungsteilen an Kopf, Rumpf, Armen und Beinen, Textur 25536. Zum Ansehen legt `sacred.exe -wear TYP,TYP,...` Gegenstände beim Start ohne Prüfung der Anforderungen an.

Kreaturen halten ihre Waffen und Schilde (`ActorScene::weapons_of`), Stehen, Gehen und Laufen des Helden folgen der Waffenklasse (`ActorModels::gait_motion`).

Nicht nachgebaut: die Wanderung einer linken Waffe ohne `Bone_weapon_02` in die rechte Hand (`0x5555F3`), Zubehör anderer Spieler im Mehrspieler (`scene::PlayerFigures` zeichnet nur den Körper).

## Zusatzschichten: der Glanz der Teile mit Flag `0x100000` (07.12.2026, Karte 3484)

Belegt an `Sacred.exe` (selbst mit capstone gelesen). Die Deutung der Zeichnerzustände folgt aus dem Zustandssetzer `0x643430`, dessen Bits auf `SetRenderState` und `SetTextureStageState` von Direct3D 7 gehen.

- Wahl des Zeichners: `0x44A8C0` ruft `0x406510` statt `0x405C90`, wenn `0x426450` das Bit `0x100000` im ersten Wort des Typsatzes findet und das Byte `0x182EE78` nicht 0 ist (vermutet: Detailstufe der Einstellungen). Die Heldenwahl (`0x6F1B30`, Aufrufe `0x6F1DED` und `0x6F1EA1`) prüft nur das Bit.
- `0x406510` liest die Effekttextur des Typs (`Items.pak +0x66`, `0x4262D0`) und die Art (`+0x6E`, `0x426520`). Die Glanztextur `FX_MULTITEXGLOW01` lädt der Zeichner einmal beim Start (`0x401239` bis `0x40124C`, Feld `+0x98`).
- Uhr: Millisekundenzähler `& 0xFFFF` (`0x406592` bis `0x4065BB`), für alle Objekte gleich.
- Zustände vor der Schleife (`0x406983` bis `0x4069E5`): Z-Test LESSEQUAL, Rückseiten (CCW) weg, Alphamischung SRCALPHA/INVSRCALPHA, linearer Filter, **Alphatest aus**.
- Je Zeichenzustand von Granny bis zu drei Aufrufe über dieselben Dreiecke:
  1. Effekt (`0x406B5F` bis `0x406BBD`): Textur `+0x66` über eine Texturmatrix verschoben, Licht aus, Z-Schreiben aus, eine Farbe `0xFFFFFFFF` für alle Ecken.
  2. Glanz, nur Art 1 (`0x406BC0` bis `0x406C3B`): `FX_MULTITEXGLOW01` mit zweiter Matrix, additiv (ONE, ONE).
  3. Das Teil selbst (`0x406C78` bis `0x406D29`): Licht an, Z schreiben, Textur-Überschreibung des Typs oder die des Netzes, gemischt nach Alpha.

Der Glanz scheint also dort durch, wo die Textur des Teils durchsichtig ist: bei `SERABELT01` ist das genau der Stein. Der Alphatest der Engine hatte diese Texel weggeworfen.

| Art (Sprungtabelle `0x406FC0`) | Typen | Verschiebung und Durchgänge (t in ms) |
|---|---|---|
| 1 (`0x4065E3`) | 50, darunter 4001, 4002, 4005, 4006 | Effekt u, v um t/16384; Glanz u, v um t/32767 |
| 2 (`0x406649`) | 4017 `SeraShield02` | Effekt v um t/2048, kein Glanz |
| 3 (`0x40667E`) | 4018 `SeraWings04` | Effekt u um t/2048 |
| 4 (`0x4066B3`) | 1747 `BOW_ELB01` | Effekt u um t/1024 |
| 5 (`0x4066E8`) | 53, 94, 184 | `0x405C90`, dann zweimal `0x40D310`, das zweite Mal in einem mit sin(t) pulsierenden Grau. Nicht nachgebaut |
| 6 (`0x406786`) | 905 | Effekt v um t/1024, ohne den dritten Aufruf. Nicht nachgebaut |
| 7 (`0x4067C0`) | keine | wie 5 ohne `0x405C90` |
| 8 (`0x406847`) | 135 `SERAPHIM_holo` | Verschiebung aus `rand()` je Bild, Farbe `0x80FFFFFF`. Nicht nachgebaut |
| 9 (`0x4068B9`) | 3111 `SeraWings05` | eigene Matrix und ein zweiter Lauf nur über den ersten Zeichenzustand (`0x406EB1` bis `0x406F5D`). Nicht nachgebaut |

Daten: die vier Teile der Seraphim nennen die Textur 194 `FX_MULTITEXBASE01`; die Arten 1 nutzen 194 bis 199 (`FX_MULTITEXBASE01` bis `06`, alle ohne Durchsicht). Die Typzahlen sind in `Items.pak` ohne die Vererbung des Laders gezählt.

Umsetzung (`engine/model/item_effect.h`): Effekt und Glanz werden je Bild in ein Bild der Effektgröße zusammengerechnet (eigene Festlegung) und als eine Unterlage mit den Texturkoordinaten des Teils gezeichnet, ohne Licht und ohne Tiefe zu schreiben; darüber das Teil ohne Alphatest. Rückseiten fallen nur bei diesen Teilen weg, wie im Original. Das gilt in der Heldenwahl (`ModelInstance::set_effect_layer`) und für das Zubehör des Helden in der Welt (`SceneModel::effect_layer`, `TexturePages::animated`). Die Zeit ist die Bildzeit der Engine, die Phase stimmt deshalb nicht mit dem Original überein. Abweichung: überdecken sich zwei Vorderseiten desselben Zeichenzustands, addiert das Original den Glanz je Fläche, die Engine einmal.

Abgleich mit den Originalbildern der Heldenwahl (Seraphim dunkel und gewählt): Flügelklingen, Gürtelstein und Armschienen leuchten an denselben Stellen in Blau bis Violett, auch an der dunklen Figur. Farbton und Helligkeit eines Flecks hängen vom Zeitpunkt ab (über dem Gürtelstein reicht die Unterlage im Mittel von (56, 81, 122) bis (197, 216, 234)), und die Haltung ist bis etwa 5 Pixel an den Flügelspitzen versetzt, ein Vergleich Pixel für Pixel geht also nicht. Gemittelt über die Stellen, die sich in der Engine geändert haben (dunkle Figur, 895 Pixel): Original (52, 73, 95), Engine (80, 119, 146), Verhältnis G/R 1,40 gegen 1,49, B/R 1,83 gegen 1,82. Ob die geringere Helligkeit des Originals dort nur vom Versatz und vom Zeitpunkt kommt, ist nicht geklärt.

Test `sacred_test <spiel> item_effect`: Verschiebungen und Uhr, Zusammenrechnen, Zustände des Rasterers, Richtung der Vorderseiten in beiden Zeichenwegen, Bewegung in der Welt.

Offen: die Arten 5, 8 und 9; ein siebtes Argument von `0x406510`: ist es nicht 0, bekommt der dritte Aufruf eine zweite Textur auf Stufe 1 (`0x406CB9` bis `0x406CF1`, Zustand `0x20000`). Die Heldenwahl übergibt 0, die Welt (`0x44A8C0`) `0x426320(Typ, ((Objekt +0xB0 >> 20) & 0xF) - 1)`, wenn die vier Bits gesetzt sind; gesehen, nicht gedeutet. Körper der Kreaturen mit Art 1 (34, 119 bis 123, 601, 711, 712) und liegende Gegenstände in der Welt; kein Schalter für die Detailstufe; die Welt ist mit dem Software-Renderer geprüft, nicht im Direct3D-Fenster.

## Offene Punkte

- VTex (eingebettete Bink-1-Bilder, Format 4 und 5) wird nicht entpackt. Betroffen sind die 26 Texturen ohne Gegenstück in `texture.pak`, z. B. der Körper von `ZOMBIE.GRN`, `CITIZEN_FEM.GRN`, `FARMER_MAL.GRN`; sie erscheinen ungefärbt. Was das Spiel dort zeigt, ist unbekannt (OpenSacred §4.2).
- Vom Animationsmischer des Originals fehlen Wurzelbewegung und die Posen für Kopf und Arme; Überblenden siehe "Animation", Ausrüstung siehe "Zubehör des Helden".
- Interpolation Art 2 und die Bindung nach Namen sind nicht gegen das Original geprüft (Ghidra/Oracle).
- Spiegelung durch den negierten Maßstab der zweiten Achse ist nicht nachgebaut; OpenSacred berichtet, dass sie auf dem Bildschirm nicht sichtbar wird.
- Bewegungsplätze aus `CUSTOMMOTION.TXT`/`Models.tmp` (z. B. `KROMBACHER.GRN` 169/170) werden nicht ausgewertet.
- Der Software-Rasterizer ist nur für Prüfansichten und Bilder gedacht; im Spiel zeichnet der Renderer aus `engine/gfx` (Meilenstein 3) die Netze aus `ModelInstance`.

## Integration

- Keine bestehende Datei geändert. Neue Dateien: `engine/model/*` (Glob in `engine/CMakeLists.txt`), `app/preview_model.cpp` (Glob in `app/CMakeLists.txt`, Registrierung über `SACRED_PREVIEW`), `tests/test_model.cpp`, diese Doku.
- Abhängigkeiten: `assets/pak`, `assets/texture` (`TextureArchive`, `to_upper_ascii`), `core/bytes`, `core/image`. Kein Windows-Header in `engine/model`.
- Für den Renderer (Meilenstein 3/4 in der Welt): `ModelInstance::update(t)` liefert Pose und gehäutete Positionen; ein D3D9-Pfad kann die Durchgänge (`GrnFile::passes`) als Zeichenaufrufe je Textur übernehmen. `TextureLookup` kann durch den Texturcache des Renderers ersetzt werden.
- Vorschlag für `docs/xp-build.md`, Abschnitt "Stand" (nicht von diesem Paket geändert): "4: Modelle und Animationen lesbar und in der Prüfansicht gezeichnet (05.12.2026): alle 4.993 Granny-Dateien, Zähler wie OpenSacred; offen: Einbau in die Welt, Mischer, VTex."
