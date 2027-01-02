# savegame: Spielstände des Originals

Teil von [module-savegame.md](../module-savegame.md).

## Spielstände des Originals

Stand 07.12.2026, Karte 3414. `gamedata/original_save.h` liest `Save/GAMEnn.PAK` (Version 27, GOG 2.28), `game/original_load.h` wendet den Stand auf eine frisch geladene Sitzung derselben Heldenklasse an. Die Dateien werden nur gelesen: nie überschrieben, nie gelöscht. Abschnittsnamen und Hinweise zum Aufbau stammen zuerst aus OpenSacred `docs/re/saves.md`; was hier als belegt steht, ist an der Exe (capstone) oder an den Testständen nachgeprüft.

### Liste und Laden

- Die Engine sucht `GAME00.PAK` bis `GAME511.PAK` im Ordner `Save` des Spielverzeichnisses (`-original-saves <ordner>` für Läufe mit Kopien). Sie stehen hinter den eigenen Ständen; `GAME00.PAK` steht im Kasten des Schnellspeichers, solange es keinen eigenen gibt, und F8 lädt ihn dann.
- Name, Datum und Bild kommen aus der Datei; die Datumszeile gleicht der des Originals (Bild `saves-run/s06-save-voll`: "Date 12/6/2026 - Time 22:03").
- Löschen ist für diese Zeilen gesperrt, Speichern auf eine solche Zeile legt einen neuen eigenen Stand im ersten freien Platz an.
- Plätze 1000 + n in der Liste sind `GAMEnn.PAK` (`flow/save_store.h`; auch `-load 1001` und der Skriptbefehl `load 1001`).

### Behälter

Derselbe wie bei den Heldendateien (`gamedata/am_container.h`): Kennung `AMS`, Version 27, u32 64 bei +4, ab `0x100` je Platz {Kennung, Offset, Größe}. Gepackte Abschnitte beginnen mit `0xBAADC0DE` und der gepackten Länge, dann 24 Nullen und zlib; sie tragen eine andere Kennung als ihre ungepackte Form (Tabelle `0x891EDC`, Packer `0x607520`: `8E`→`A0`, `91`→`A1`, `96`→`A2`, in den Heldendateien `C0`→`C7`, `C2`→`C8`, `C1`→`CA`, `C6`→`CB`, `CC`→`CD`). Bei ungepackten Abschnitten stimmt die Größe im Verzeichnis nicht immer (`92` und `9B` stehen mit 0 darin), es gilt die Strecke bis zum nächsten Offset.

Kopf nach dem Schreiber `cEngine::save` (`0x619BF0`, Felder `0x61A495` bis `0x61A7CF`), alle Felder u32:

| Offset | Inhalt |
|---|---|
| `0x14` | Heldenklasse |
| `0x24` | Feldzug: 2 Ancaria, 3 Unterwelt |
| `0x2C` | Mehrspieler |
| `0x48` bis `0x58` | Spielkalender: Jahr, Monat, Tag, Stunde, Minute |
| `0x5C` bis `0x78` | Uhr des Rechners: Jahr, Monat, Tag, Wochentag, Stunde, Minute, Sekunde, Millisekunde |
| `0x7C` | Marke `0xBAADF00D` |
| `0x84` | Schwierigkeit (0 Bronze) |
| `0xE8` bis `0xFC` | Summen über die Bytes ab `0x100`, siehe "Spielstände des Originals schreiben" |

### Gelesene Abschnitte

| Kennung | Inhalt | Beleg |
|---|---|---|
| `83` | Name, 64 Byte, Windows-1252 (Codepage vermutet) | Stände |
| `93` | Bild 128 x 96, A4R4G4B4, Zeilen von oben (`0x613670`) | Stände |
| `C3` | Übersicht wie in den Heldendateien | Stände |
| `80` | Engine; u32 bei +10 ist das gesteuerte Objekt (`+0x13C`) | `0x61AA58` bis `0x61AAB4` |
| `A0` | alle Objekte (`0x602300`): u32 `0x80`, u32 Zahl der Plätze, je Platz u32 Kategorie (0 leer) und bei Objekten `0xBAADBEEF`, der Satz, `0xDEADC0DE`. Die Satzlänge steht nicht dabei: der Leser sucht die Marken `0xBAADBEEF 0xFEEDF00D` | Exe, Stände |
| `8D` | u32 32, then per container `0xDEADC0DE` and the layout of `0xCA` (`0x5DEFA0`, one container `0x5DDA30`): 4,436 fixed bytes, u32 count and {u32 type, u32 name key} per main quest item, u32 count and u32 per scroll. Without entries 4,444 bytes, with them longer, so the following containers move. Container 1 is the backpack, 17 the second | program; samples only with empty lists |
| `98` | nur mit Gegenstand am Mauszeiger: u32 Art (1 Gegenstand), Kategorie, Objektkennung, Typ | ein Stand |
| `A1` | Queststand (`0x465690`) | Exe, Stände |

Satz eines Objekts, Stellen ab der Marke `0xFEEDF00D` (`cObject` `0x449AA0`, `cObject3D` `0x44FC50`): +10 Kennung (u32), +14 Typ, +24 x und +28 y (i32, Welteinheiten), +32 Ebene, +51 Namensschlüssel, +79 Richtung (drei floats, Länge beliebig). Die Kreatur ab 16 Byte vor der Marke hat den Aufbau von `0xC7` (`module-gamedata.md`): Ausrüstung bei 435, Werte ab 961 (`0x585260`, `cCreature +0x3A8`; zuerst `0x18` Byte ab Werte `+0x128`: bei 969 das höchste Leben `+0x4D4`, bei 973 das Leben `+0x4D8`), Klasse, Erfahrung, Attribute, Fertigkeiten, Gold, Stufe, Künste. Ein Item hat den Aufbau der Items in `0xC8` ohne den Typ vor der Marke.

Queststand: `0xFEEDF00D` (bei als Betrüger erkannten Helden `0xFEA4FEA4`), `0x12341234`, drei u32, dann je nach einer Marke `0x12341234` die Tabellen von `Vectoren.bin` mit ihrem Laufzeitstand: Funktionen zu 84 Byte ("erledigt" bei `+0x50`) und Quests zu 292 Byte (Flags bei `+0x120`). Nach den Regionen (variabel, übersprungen) folgen Marke, `0x2000` Byte, Tabelle zu 4, `0xA00` Byte, Dialoge zu 80, DefPos zu 100, Tabellen zu 8, 60 und 88, Marke, Tabelle zu 128, dann die Variablen zu 36 Byte (Name[32], i32) (`0x4660AD` bis `0x466312`).

### Die Welt (Karte 3540)

Satz eines Objekts, weiter ab der Marke `0xFEEDF00D` (`0x449AA0`): davor `0xBAADBEEF` und die Kategorie (u32), +18 Flags (`+0x14`), +22 Sektorkennung (u16), +45 Nummer des Auslösers (`+0x34`). Ein Objekt mit x = y = 0 ist nicht in der Welt (getragen), Bit `0x10` der Flags heißt zerstört.

| Was | Im Stand | Beleg |
|---|---|---|
| Behälter geleert | Kategorie 4, Flags Bit `0x4000` (`cChest3D`; Abfrage `0x5CA430`) | Stände: Truhe und Fass nach dem Öffnen, davor keiner. Die Stadttruhe 5200 ist ausgenommen |
| Gegenstand am Boden | Item mit Lage und ohne die Bits `0x603` der Flags (getragen: `0x2`, `0x200`, `0x400`; Zierde aus Skripten: `0x1`, `0x200`) | acht Stände: genau Flügel, Rune, abgelegter Trank und Goldhaufen, nach dem Aufheben nicht mehr |
| Goldmenge | `price` im Wertesatz des Haufens | Stand 52, das Original zeigt nach dem Aufheben "Gold 52" |
| Kreatur | Kreaturstrom wie beim Helden: Seite bei 511 (`+0x1F0`), Flagwort bei 515, Leben bei 973; Plätze bei 435 | 427 von 464 Flagworten gleich der frischen Sitzung, der Rest nur in den Bits `0x480000` |
| Getötete Kreatur | fehlt in der Objekttabelle (oder Leben 0) | der getötete Räuber (Objekt 705) fehlt im Stand danach |
| Auslöser | Abschnitt `81` (`0x63B580`): `0xFACEDEAD`, 256 Byte, u32 Zahl, je 20 Byte (`0x4165A0`: `0xDEAFFEED`, u32, u16 `+0x04`, u16 Zustand `+0x0A`, u32 Objekt, u32 Schlüssel). Zustand Bit 0 offen, Bit 15 gesperrt | Truhe, Fass und Haustür 0 vor, 1 nach dem Öffnen |
| Sektoren | dahinter `0xDEADC0DE`, u32 Länge der Tabelle (6.051), je Sektorkennung (`sectors.keyx +0x24`) ab 1, Platz 0 fehlt (`0x623240`): Flags `+0x30`, 128 Byte, u32, u32 n, n Auslöseflächen zu 76 Byte, nur bei behaltenen Kreaturen `0x01234321`, Alter, k, k × 48 Byte. Bit `0x400`: `Init` gelaufen (`0x626130`), Bit `0x800`: um den Helden, Bit `0x20000`: betreten. Die 128 Byte sind die aufgedeckte Karte des Sektors (`module-hud.md` "Karten") | 6.050 Sätze, dahinter die Zahl 8 des nächsten Teils; `0x800` an genau den 9 Sektoren um den Helden, auch nach seinem Weg in den Nachbarsektor |
| Auslöseflächen | die n Sätze je Sektor: u16 x, y, Ebene der unteren Ecke, u16 x, y der oberen, 2 Byte unbekannt (ändern sich zwischen Ständen), Name[64] | an den Ständen abgelesen (nicht an der Exe): `GAME01.PAK` 615 Sätze, jede Ecke innerhalb eines Sektors; alle in Name und Ecken wie in der frischen Sitzung. Nur der Sitzung gehören 14 Flächen `TT_*` der Spieltipps: das Skript `TT_KEINEMEHR` ("keine Tipps mehr") löscht sie mit `DelBaseTrigger`, der Stand führt also die Wahl des Spielers |
| Dialoge | Dialogtabelle im Queststand (Sätze zu 80): Name bei +4, Bild bei +`0x48`, Kreatur (Objektkennung) bei +`0x4C` | 144 Kreaturen wie in der frischen Sitzung, keine mit anderem Dialog; nach dem Gespräch führt die Novizin `auftrag09` statt `auftrag10` |
| Funktionen der Kreaturen | hinter dem Questbuch (`0x46655D` bis `0x466B29`): Tabelle zu 24 Byte mit je zwei Listen zu 44 und 4, vier Zuordnungen (Schlüssel und Liste zu 8; Paare zu 8; Schlüssel und Liste zu 4; Schlüssel und Liste zu 32), dann die Liste `+0x358`: höchstens 10.000 Sätze {Objektkennung, Name[64]} | neun Stände: 224 bis 227 Sätze, die sechs Räuber mit `tot1` bei den Objekten 695 bis 705, 707 mit `tot1_1` und `See:onseeall_1`; nach dem Tod von 705 fehlt sein Satz. Die erste Tabelle und die erste Zuordnung sind in allen Ständen leer, ihr Satzbau steht nur im Code |
| Questbuch | hinter den Variablen Tabellen zu 24, 72 und 8, Marke, `0x80` Byte, Tabelle zu 4, dann Einträge zu 368 Byte (im Speicher `0x174`, `0xAAD3A4`): +0 Art (3 Hauptquest), +4 Zustand (1, 2 läuft, 100 gewonnen, 101 verloren: `0x6B0908`), +8 Quest, +12 `-1` bei Kompass auf ein Objekt, +20/+24 Zielzelle, +28 Halbmesser, +32 Titel, +36 zehn Zeilen (Textkennungen mit Bit 31), +0x168 Kapitel (u16; im Speicher +0x16C, denn vor dem Titel fehlen vier Byte) | "Elesium" gewonnen und "River Pirates" laufend wie im Buch des Originals, Ziel beim Anführer der Räuber |

Anwenden (`game/original_load`, `game/original_creatures`, `interact/original_world`):

1. Für jeden Sektor mit `Init` im Stand läuft dessen `Init` auch in der Sitzung, danach die 3 x 3 um den Helden wie bisher; dann kommen Variablen und Flags noch einmal (was die `Init`s daran ändern, steckt im Stand schon).
2. Kreaturen haben auf beiden Seiten eigene Kennungen. Die des Startskripts werden über die Reihenfolge ihres Entstehens gepaart (Typ und Name; an `GAME01.PAK` 464 von 464), alle übrigen über Typ, Name und Nähe (höchstens eine Sektorbreite). Gepaarte stehen, wo sie im Stand standen, führen dessen Dialog und dessen Todes- und Sichtfunktion (ob die Sicht aussteht, sagt Bit `0x400000`); ungepaarte gehen, wo der Stand sie haben müsste; was der Stand um den Helden sonst hat (Füllungen würfelt jede Seite für sich), kommt dazu, feindlich bei den Seiten 2, 8, 9, 10, 12 und 14 (an den 464 Paaren abgelesen, 2 Ausnahmen). Passen weniger als die Hälfte der Startkreaturen (Mods), bleibt alles stehen.
3. Geleerte Behälter werden nach Typ und Zelle gemerkt (auch für Behälter, die erst später entstehen), Türen und Behälter bekommen den Zustand ihres Auslösers (gefunden über Typ und Zelle des Objekts, weil das Original Nummern führt und die Engine Namen), Gegenstände liegen an ihrem Punkt mit Werten, Namen und Sockeln, das Questbuch wird ersetzt. Was die Skripte der frischen Sitzung gelegt haben, wird dem Stand zugeordnet (gleicher Typ, ungetragen, höchstens eine Sektorbreite, die nächsten Paare zuerst); ohne Gegenstück ist es im Original aufgehoben und geht, der Name bleibt für die Bedingung 3A (`original_world_picked`, Karte 3687). The list of main quest items comes from container 1 of `8D` and replaces the session's: quest book and condition 3A know its entries, 3A also the named items in the backpack (`0x4988C1`) (`original_world_quest_items`). If the list has an entry with key 0, the original refused every later item (`0x5D8402`); the import names in the log what was lost that way, as far as the giving function has left its line in the quest book (`original_world_lost_quest_items`). Lost items are not given back. Die Auslöseflächen der Sitzung werden durch die des Stands ersetzt. Ein Gegenstand mit Funktion 41 geht nur, wenn sie samt Aufrufen nichts tut als Variablen, Questbuch, Kompass, Zeichen, Meldungen, Töne und Auslöseflächen (`take_restored`, etwa die Teleporterrune `TeleporterRune43`). Sonst (Kreaturen, Behälter, Türen, Auslöser, Quests) bleibt er liegen, und erneutes Aufheben holt das nach.

### Was in die Sitzung kommt

Held mit Stufe, Erfahrung, Gold, Attributpunkten (verteilt und frei), Fertigkeiten, Fertigkeitspunkten, noch zu lernenden Fertigkeiten (`0xC7` @1049), Kampfkünsten, Leben, Rucksack in seinen Zellen, Ausrüstung, Gegenstand am Zeiger, gesockelten Werten und Namen; Lage auf dem Punkt genau, Ebene, Blickrichtung; Uhrzeit des Spielkalenders; Questflags, erledigte Funktionen und Skriptvariablen (nur wenn Zahl und Kennungen zum Skriptbaum passen). Erledigte Funktionen werden nur dazugenommen: dass `+0x50` auch im Stand "erledigt" heißt, folgt daraus, dass die Tabelle roh geschrieben wird (`0x465E0C`), in keinem Stand und in keiner frischen Sitzung ist aber eine gesetzt. Die Sektoren um den Helden laufen danach wie nach einem Teleport. Die Waffen der Waffensätze 2 bis 5 liegen im Rucksack, wie bei den Heldendateien (`abweichungen.md`). Das Fenster zum Spielbeginn, das die frische Sitzung öffnet, wird verworfen.

Dazu die Welt nach der Tabelle oben: getötete und bewegte Kreaturen, Dialoge, geleerte Truhen und Fässer, Gegenstände und Gold am Boden, Türen, Questbuch mit Kompass.

### Was fehlt

- Leichen (ein Toter verschwindet), Wunden der Kreaturen (sie stehen mit vollem Leben da), ihr laufendes Verhalten und ihr Weg, Gefolge als Gefolge. Verwandlungen und Seitenwechsel durch Skripte nach dem Start bei den gepaarten Kreaturen.
- Füllungen verlassener Sektoren, die das Original noch 300 s behält: sie werden neu gewürfelt.
- Teleporter und Heimatpunkt des Helden: der Import liest beides nicht. Die Exe führt die Freischaltungen als Wort am Helden (`portals[%x]` in den Meldungen zu `saveHero` und `loadHero`, `0x95D81C` und `0x95DA34`); die Stelle im Stand ist nicht gesucht.
- Auslöser ohne Objekt (Tore, die nur Skripte schalten; der Stand führt sie nur mit Nummern, die Namensschlüssel sind 0), Gebäudezustände, Verstecke und Klickflächen.
- Liegende Gegenstände, die erst eine andere Funktion in die Welt gelegt hat (etwa eine fallen gelassene Rune), bekommen Name und Funktion 41 aus dem ersten `CreateObj` mit demselben Namensschlüssel und Typ (`original_world_dropped_rune`). Ohne Namen bleibt ein solcher Gegenstand ohne Funktion.
- Die Drehung liegender Gegenstände (sie liegen flach). Behälter, die erst später entstehen und deren Zelle in der Engine anders liegt als im Original.
- DefPos, Zeitgeber der Skripte.
- Statistik (getötete Gegner, Spielzeit, Siege; also the time in combat stance since the last death, read at `0x6066DB`, so the survival bonus of an imported hero starts at 0), Wetter, Tag des Kalenders, Partikel.
- Leiste: Plätze der Kampfkünste, gewählter Waffensatz, Combos, Kunst der rechten Taste; der zweite Behälter (17).
- Das Pferd: ein berittener Held steht zu Fuß. Dass der Platz 18 des Pferds den Reiter nennt, ist aus OpenSacred `horses.md` übernommen und an keinem Stand geprüft (sonst zählt die Kreatur vom Typ der Heldenklasse). Ungeprüft ist auch die Nachtgestalt der Vampirin: Typ 7 im Kopf oder Objekt zählt als Klasse 6.
- Andere Versionen als 27 und Stände mit Mods, deren Skripttabellen abweichen (dann ohne Queststand).

### Die Teststände

Unter `.local/oracle/saves/` (nie einchecken), vom Original unter Wine geschrieben, Seraphim, Ancaria, Bronze. `GAME01.PAK` und `GAME01-szenario.PAK`: in der Kapelle am Start (`tools/oracle/scenarios/saves.txt`). `GAME00-hand.PAK` und `GAME00-gelaufen.PAK` (`scenarios/save-state.txt`): Truhe geöffnet, "Sparkling Wings of the Menial" aufgehoben (Platz 17, Typ 2149), im ersten ein Trank am Mauszeiger vor der Truhe, im zweiten der Trank in Zelle (6, 3) und die Heldin nach rechts gelaufen (Bilder unter `~/.claude/screenshots/re-sacredgold/3414/orakel-*`). Lage, Richtung, Rucksack, Ausrüstung und Zeiger stimmen mit den Bildern überein (`original_save_files`, `original_save_into_session`).

Zur Welt (`scenarios/save-world.txt`, ein Lauf, in dieser Folge): `GAME00-boden.PAK` (Truhe offen, Flügel und Rune liegen), `GAME00-quest.PAK` (dazu mit der Novizin geredet), `GAME00-kampf.PAK` (Flügel aufgehoben, ein Räuber getötet), `GAME00-gold.PAK` (Trank abgelegt, Fass geöffnet, 52 Gold liegen), `GAME00-tuer.PAK` (Gold aufgehoben, Haustür im Süden offen). Bilder `~/.claude/screenshots/re-sacredgold/3414/orakel-welt-*`, geprüft in `tests/test_original_world.cpp`.

Gegenprobe: Von 686 Variablen und 602 Questflags des Stands stimmen 684 und 596 mit dem überein, was die Engine beim Spielbeginn selbst berechnet. Die Unterschiede sind die Variable `Tutorial` (im Lauf übersprungen), ein Pool und die Quests, die er einrichtet.

An den Ständen belegt (seit Karte 3707, `original_save_write_files`): Erfahrung 993 (50 in `GAME00-kampf`, `-gold` und `-tuer`, nach dem getöteten Räuber, sonst 0) und Gold 1051 (52 in `GAME00-tuer` nach dem Aufheben des Haufens, sonst 0). Nicht an einem Spielstand geprüft: Stufen über 1 und verteilte Attribute (derselbe Kreaturstrom ist an `hero06.pax` und `hero07.pax` belegt), Leben unter dem Höchstwert (nur die Stellen aus der Exe), Unterwelt, Silber und höher, erledigte Funktionen (in allen Ständen keine).

Das neue Spiel des Originals hat 0 Gold (Statistikfenster im Orakel und alle vier Stände, `original_save_files`), obwohl die Heldenvorlagen 5.000 tragen (Feld `cCreature +0x3EE`, `0xC7` @1051; Setzer `0x57FD80` addieren, `0x580110` setzen). Die Engine gibt einem neuen Helden darum kein Gold; Heldendateien und Spielstände behalten ihres. Nicht gefunden: die Stelle der Exe, die das Gold der Vorlage verwirft. Belegt nur für die Seraphim in der Kampagne, für andere Klassen und den Mehrspieler übernommen.

## Spielstände des Originals schreiben

Stand 09.12.2026, Karte 3707. `gamedata/original_save_write.h` baut aus den Bytes eines Spielstands des Originals (dem Grundstand) einen neuen: die bekannten Felder werden an ihrer Stelle ersetzt, alles andere bleibt Byte für Byte. `game/original_export.h` füllt die Änderung aus einer laufenden Sitzung, `app/save_play` ruft beides nach jedem eigenen Speichern (F9, Fenster der Spielstände, `AutoSave`).

Warum nur über einen Grundstand: der Objektabschnitt `0x8E` (gepackt `0xA0`) führt jede Kreatur und jedes Ding der Welt mit Zustand von KI, Modell, Weg, Skriptwarteschlange und Folgern (OpenSacred `saves.md`, "A creature's record": Satz von `cCreature` `0x54B3D0` mit rund 1.200 Byte und mehr), dazu kommen Partikel (`0x96`), Blut (`0x94`), Ansichten (`0x82`), Wetter (`0x92`) und Statistik (`0x9B`). Die Engine führt davon nur einen Teil; ein Stand von Grund auf wäre in den Teilen, die sie nicht kennt, erfunden. Die Engine schreibt deshalb nur, solange die Sitzung aus einem Stand des Originals geladen wurde (`SavePlay` merkt sich dessen Bytes); bei einem neuen Spiel oder aus einem eigenen Stand (`RSG`) geladen entsteht keine Datei. Offen: ein Grundstand aus den Heldenvorlagen und dem Startskript, wenn jemand die fehlenden Teile belegt.

Ziel ist `save/original/GAMEnn.PAK` neben der Exe, `nn` der Platz des eigenen Stands. In den Ordner `Save` des Spiels schreibt die Engine nie (Einstellung `export_original_saves` in `sacred.ini`, Vorgabe 1, im Launcher auf der Seite Game; 0 schreibt keine Kopie). Wer eine Kopie im Original laden will, kopiert sie von Hand.

### Belegt

| Was | Beleg |
|---|---|
| Abschnitte liegen lückenlos ab `0x400` in Platzreihenfolge, das Verzeichnis führt Offset und Größe | alle 9 Teststände; der Schreiber erzeugt aus dem Leseergebnis ohne Änderung dieselbe Datei Byte für Byte (`original_save_write_files`) |
| Kopfsummen `0xE8` bis `0xFC` über die Bytes ab `0x100` | Schreiber `0x61B2D8` bis `0x61B37D`; an allen 9 Ständen nachgerechnet: `0xE8` Xor der vierfach wiederholten Bytes ab `0xABCD1234`, `0xEC` Xor der Bytes, `0xF0` Summe ab `0x1234ABCD`, `0xF4` = `0xEC` xor `0xF0`, `0xFC` = `0xF8` xor `0xEC`. `0xF8` ist eine Zahl aus einem Aufruf von `0x849B40` mit Gleitkommarechnung (`0x61B34B`, vermutlich `rand()`) und bleibt, wie der Grundstand sie hat |
| Der Lader prüft die Summen nicht | `0x61B7E9` bis `0x61B81B` rechnet sie über die Bytes ab `0x100`, danach überschreibt `0x61B81B` das Xor (`edi`) und `0x61BBDF` die Summe (`ebp`), nie ein Vergleich (Disassemblat von `0x61B6F0` bis `0x61CA78` durchsucht). Gilt nur, solange die Rechnung Teil der Datei ist; die Summen werden trotzdem neu gerechnet |
| Gepackte Abschnitte: `0xBAADC0DE`, gepackte Länge, 24 Nullbytes, zlib-Strom, im Verzeichnis die entpackte Länge | Packer `0x607520` (`compress2` mit Stufe 9 bei `0x6075C3`, Kopf aus 7 Worten bei `0x607581`), Entpacker `0x607640` (Aufruf von `0x66E160` mit Ziel, Länge, Quelle und gepackter Länge, vermutlich zlib `uncompress`, nicht weiter gelesen); Köpfe von `0xA0`, `0xA1` und `0xA2` in drei Ständen mit 24 Nullbytes |
| Klartext `0x95` (256 Byte UTF-16): `Date[%2d/%2d/%4d] Time[%2d.%2d]` und Zeilenvorschub | Formatzeichenkette `0x95F550` bei `0x61A89A`, Inhalt in `GAME01.PAK` ("Date[14/ 2/1370] Time[ 8.30]") |
| Kalender `0x8B` (34 Byte): u32 `0x38`, f32 24,0, u32 Jahr, u16 Monat, Tag, Stunde, Minute, Sekunde, f32, u32 0, `0xDEADC0DE` | `0x417850`; Jahr, Monat, Tag, Stunde, Minute stehen in `GAME01.PAK` wie im Kopf (14.2.1370, 08:30). Die Gleitkommazahl bei +22 folgt der Uhr nicht (in den 9 Ständen 0,08 bis 0,87 bei Uhrzeiten von 08:18 bis 18:23, auch die Sekunde schwankt) und bleibt, wie sie ist; die Uhr des Spiels steht damit in den Wörtern Stunde und Minute (Annahme: der Lader liest `0x8B` für die Uhr, der Kopf dient nur der Liste) |

### Was geschrieben wird

Nur an festen Stellen, die der Leser schon belegt hat (Satzlängen und Kennungen ändern sich nie):

- Kopf: Spielkalender (`0x48` bis `0x58`), Uhr des Rechners (`0x5C` bis `0x78`, Wochentag bei `0x68`), Name `0x83`, Beschreibung `0x95`, Kalender `0x8B`, Bild `0x93` (128 x 96, A4R4G4B4), Übersicht `0xC3` (Stufe; hardcore at +0xF3, gold at +256). Hardcore stands in the header too, u32 at `0x80` ([module-savegame.md](../module-savegame.md) "Hardcore heroes").
- Held im Objektabschnitt (Strom ab 16 Byte vor der Marke, Stellen wie `parse_hero_stats`): höchstes Leben 969, Leben 973, Erfahrung 993, verteilte Punkte 1009, freie Attributpunkte 1016, Fertigkeitspunkte 1047, noch zu lernende Fertigkeiten 1049, Gold 1051, Stufe 1067; Lage am Helden und am gesteuerten Objekt (beritten das Pferd): Sektorkennung `+22`, x `+24`, y `+28`, Ebene `+32`, Richtung `+79` (Länge des gespeicherten Vektors bleibt).
- The hero's four combos behind the arts (u16 count at `1229 + 22 * arts`, 38 bytes each, only where the base save holds four; [combat/kampfkuenste.md](../combat/kampfkuenste.md) "Combos", SAC-6006).
- Queststand `0xA1`: Variablen nach Namen (nur bereits geführte), Questflags `+0x120`, erledigte Funktionen `+0x50` (nur setzen); the second copy of experience, gold and level ("Gold" below).
- Sektoren `0x81`: aufgedeckte Karte (128 Byte) und Bit `0x20000` "betreten".

### Was fehlt

- Gegenstände (Inventar `0x8D`, Sätze in `0xA0`), Fertigkeiten und Künste, gesockelte Werte: eine neue Reihenfolge oder Anzahl ändert die Satzlängen. Ein Held, der im Spiel Gegenstände gewechselt hat, hat in der Datei weiter die des Grundstands.
- Kreaturen (Lage, Leben, tot), Truhen, Türen, Auslöser, Gegenstände am Boden, Questbuch, Dialoge, Zeitgeber, Pferd, Wetter, Statistik, Partikel: die Engine ordnet ihre Kreaturen den Kennungen des Originals nur beim Laden zu (`game/original_creatures`), die Gegenrichtung gibt es nicht. Im geschriebenen Stand steht die Welt des Grundstands, der Held aber an seiner neuen Stelle.
- Ein Held, der im Grundstand mitten im Weg oder im Schlag stand, behält Ziel und Aktion (Block `+0x150` bis `+0x1A3`, Weg `+0x2ED`); er läuft dort nach dem Laden im Original weiter (Annahme).
- Tag, Monat und Jahr des Kalenders zählen nicht weiter (die Sitzung kennt nur die Uhrzeit).
- Die Flags `0x800` der Sektoren um den Helden und die Ansicht (`0x82`) bleiben die des Grundstands. Steht der Held danach in einem Sektor ohne dieses Flag, meldet der Schreiber es im Log (Annahme: die Kamera folgt dem Helden, das Original setzt sie beim Laden neu, `saves.md` "The view's point"; die Welt der Datei passt dann nur halb zur Lage).
- Questflags und erledigte Funktionen schreibt die Engine nur, wenn die Tabellen des Grundstands zum Skriptbaum passen (Zahl, Kennungen, Namen der erledigten Funktionen); mit Mods fehlen sie.

### Im Original geladen (10.12.2026)

Das Original 2.28 lädt die geschriebenen Dateien (Orakel, `tools/oracle/scenarios/save-load-engine.txt`: Datei als `Save/GAME01.PAK`, Load Game, Charakterfenster): Der Stand steht mit Name und Bild in der Liste, der Held mit Name, Stufe, Leben und Ort im Spiel. Geladen wurden Exporte aus zwei Grundständen (`GAME01.PAK`, `GAME00-tuer.PAK`).

### Gold (29.12.2026, SAC-7767)

The amount is a plain u32 and is not coded. The save holds it in three places, and experience and level stand twice as well:

| Where | What | Source |
|---|---|---|
| hero in `0xA0`, stream + 1051 (`cCreature +0x3EE`) | the hero's gold | `0x585260` |
| quest state `0xA1`, 16,444 bytes before its end in all samples | u32 key `0xEFEFEFEF`, then experience, gold and level, each xor the key, then 512 words the loader reads and drops, then `0xD00FD00F` | written at `0x467246` to `0x4672EF`, read at `0x46A2D7` to `0x46A3E5` |
| summary `0xC3` + 256 | gold, not compared by the loader (`0x61B6F0`, case `0xC3`) | samples |

After loading, the original compares the second copy with the hero (`0x46A319`, `0x46A35C`, `0x46A3A4`). If one of the three values differs, it takes the save for a forged one and kills him (`0x4E8DA0`). He rises at his home point like after any death and pays the toll of the difficulty, on Bronze a twentieth (`0x53E4A8`). That was the missing `g/20` of the exports before SAC-7767: they changed only the hero. The old recordings show it: the hero of `GAME00-tuer` with 20,052 gold stands in the chapel with 19,050 after loading, with his unchanged 52 he stands at the door where he was saved.

Three samples from one run of the original (`tools/oracle/scenarios/save-gold.txt`, started from `GAME00-tuer.PAK`), the amount read from the picture of the inventory made just before each save:

| Sample | Picture | Hero + 1051 | Copy in `0xA1` | `0xC3` + 256 |
|---|---|---|---|---|
| `gold-1-before` | 52 | 52 | 52 | 52 |
| `gold-2-sold`, after selling the sword for 200 | 252 | 252 | 252 | 252 |
| `gold-3-bought`, after selling wings and two potions (706 gold) and buying a healing potion for 585 | 121 | 121 | 121 | 121 |

The writer sets all three places, and the copies of experience and level with them. A base save whose copy is already wrong is repaired by the next export. Checked in the original: an export of the engine with 5,000 gold shows "Gold 5000" and the hero stands at the door; the same file with 300 experience and level 2 in all places loads as level 2, also alive.

A second rule for the level, read in the exe but not tried: a hero whose level is above what his experience gives dies too (`0x585260` for loading, `getLevelOnExp` `0x57F8D0`). The engine takes the level from the experience, so its exports keep it.

Nicht im Original geprüft: Quests, Uhr, aufgedeckte Karte und ein Held an anderer Stelle als im Grundstand.

### Tests

`deflate_roundtrip` (Packer gegen den Entpacker), `original_save_write_identity` (künstlicher Stand ohne Spieldaten: ohne Änderung dieselbe Datei bis auf die Kopfsummen), `original_save_write_patch` (jedes Feld geändert, Leser gibt es zurück, im Objektabschnitt weicht nur der Strom des Helden ab, höchstens 24 Byte im Queststand: 12 for variable, flags and function, 12 for the second copy of the hero's values), `original_save_write_rejects` (kaputter Grundstand, falsches Bild, unbekannte Namen), `original_save_write_files` (alle 9 Teststände des Originals: Kopfsummen wie im Original, ohne Änderung dieselbe Datei, zwei davon mit jedem Feld geändert, alle übrigen Abschnitte unverändert) `original_save_write_gold` (seven amounts from 0 to 2,147,483,646 written and read back in all three places, a wrong copy repaired), `original_save_gold_samples` (the three samples above, needs `s7-gold` in the native recordings) und `original_save_export_session` (Stand des Originals in eine Sitzung laden, spielen, mit `make_original_edit` schreiben, wieder lesen und auf eine zweite Sitzung anwenden: Gold, Erfahrung, Stufe, Lage, Uhr und Variable stimmen). Die Fälle mit Spieldaten brauchen die Teststände unter `.local/oracle/saves` und überspringen sonst mit einer Meldung.
