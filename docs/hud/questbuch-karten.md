# hud: Questbuch und Karten

Teil von [module-hud.md](../module-hud.md).

## Questbuch

`engine/hud/quest_book.h/.cpp` (Karte 3681), Zustand in `interact::QuestJournal`, Test `quest_book_window` in `tests/test_quest_book.cpp`.

Beleg:

- **Selbst an der GOG-Exe gelesen** (08.12.2026): die Einträge der Bildtabelle `0x9ECEB0` für Schließen (359), Zierleiste (238, 239), Pfeile (1170 bis 1173), Zeichen der Einträge (1174 bis 1180), Lesezeichen (1181 bis 1234), Pergament (1447 bis 1454) und Reiter (1463 bis 1473); die Paare der Lesezeichen (`0x9E075C`) und die Titel der Kapitel (`0x9E07CC`: 9000 bis 9004); die Texturen `GUI_BOOK_BASE1` bis `6` und `GUI_BOOK_CIRCLE` stehen in der Exe und in `texture.pak`; Einträge nach Kapitel (`0x6B07E0`, `0x6B089C`), Hauptquest an der Art 3 (`0x6B090F`).
- **Übernommen** aus OpenSacred `docs/re/questbook.md` (dort am Code belegt und an Bildern gemessen, hier nicht nachgeprüft): alle Lagen und Maße, Farben, Schriften 1, 5 und 6, Zeilenabstand, Seitenumbruch der Liste (334 unter dem Anfang), höchstens neun Logbuchzeilen ohne Wiederholung, Titel 9033 und Aufbau des Kapitels der Gegenstände, Bild des Reiters je Held, Taste L (`0x757840`), Esc, gegenseitiges Schließen mit dem Inventar, Töne 7104 und 7106.

Inhalt:

- Reiter Quests: je Kapitel ein Lesezeichen, sichtbar, solange es Einträge hat; links die angenommenen Quests in der Reihenfolge ihres Betretens mit Zeichen für läuft, gewonnen und verloren, Hauptquests größer, Nebenquests eingerückt; rechts Titel und Logbuchzeilen im Blocksatz, mit Pfeilen geblättert. Ein Klick auf die erste Textzeile eines Eintrags wählt ihn, ohne Wahl steht der erste da.
- Reiter des Helden: nur das Kapitel der Hauptquest-Gegenstände. Zeile und Titel sind der Text des Schlüssels, ohne ihn der Name des Typs; rechts das Modell des Typs im Kreis.
- Reading books (Karte 9352, read in the GOG exe): a right click on a book in the backpack (`0x54AA80`, `0x5CBFC0`) puts its type on the list of read books of the inventory (+0xC, appended once by `0x5DD5D0`) and uses the book up, also when it was read before. Sound 7006 as the item leaves the bag (`0x5D8000`).
- Tab of the read books (third tab, image 1468; `0x6B04B0`): five chapters by byte +0x62 of the item type, titles 9021, 9020, 9022, 9023, 9024 (`0x9E07CC`), bookmarks 1202/1207, 1203/1208, 1204/1209, 1205/1210, 1195/1201 (`0x9E075C`). A chapter lists its books in the order of reading; the title is the text `book_text` (+0x1C) of the type, the text of the book the one after it (`0x43AEB0`). Own choice: an empty chapter gives way to the first one with a book. Test `quest_book_read_books`.
- L oder der Knopf der Leiste öffnet und schließt, Esc und das Kreuz schließen. Das Buch schließt das Inventar, das Inventar das Buch. Die Welt läuft weiter.

Abweichungen (eigene Festlegung): Pergament links Satz 1, rechts Satz 2 statt gewürfelt, Lesezeichen ohne Versatz; das Buch zeigt den laufenden Stand statt des Stands vom Öffnen; der Gegenstand ruht; ein Schlüssel, den `global.res` nicht kennt, zeigt den Namen des Typs; Hauptquest ist wie beim Kompass eine Nummer unter 100.

Offen: read books from saves of the original; the book button of the bar does not light up for a new book (`0x5CBFC0` tells `UI_TB_BOOK`); der Reiter für Statistik und die übrigen Kapitel des Helden; Tooltips der Reiter; das Bild des Kompassziels auf der rechten Seite (gehört zu den Karten); eine Nebenquest für den Kompass wählen; das Rot neuer Einträge; die Beschreibung eines Gegenstands ohne Schlüssel; die Liste der Gegenstände aus Ständen des Originals. Mit einem Bild des Originals ist das Fenster noch nicht verglichen.

## Karten

Karte 3711. `engine/game/explored_map.*` (Zustand), `engine/world/map_data.h` (Abbildungen, Bildnamen), `engine/hud/map_view.*` (Lupe, Texturen), `world_map.*`, `overview_map.*`, `map_screens.*` (Anschluss), Test `tests/test_map.cpp`.

Das Original hat keine ständig sichtbare Minikarte in der Leiste: die kleine Karte ist die Übersichtskarte, die erscheint, solange Tab gehalten ist. Der Hilfetext 9914 der Spieldaten nennt Tab dafür.

### Belegt (selbst an der GOG-Exe 2.28 oder an den Daten, 08.12.2026)

- Aufgedeckt: je Sektor 128 Byte ab `+0x180`, ein Bit je 2 x 2 Zellen, Byte `(dy / 2) * 4 + dx / 16`, Bit `(dx / 2) & 7` (`0x622B10` setzt, `0x622C80` liest). Der Spielstand schreibt sie hinter den Flags `+0x30` (`0x623240`). Nur Zellen unter 8192 (`0x638E00`).
- Stempel um den Helden bei jedem Zellenwechsel (`0x5997C0`): Tag 29 x 29 (`0x8915CC`), Nacht 15 x 15 (`0x891328`), Verlies 15 x 15 (`0x891409`). Gegenprobe `savegame_map_original`: in `GAME01.PAK`, am Start gespeichert, sind genau die 169 Bits der Tagmaske gesetzt, kein Bit mehr.
- Weltkarte: 2048 x 2816 aus 88 Bildern, Zeilen 0 bis 2 `UI_WORLDMAPUW<z><s>`, 3 bis 10 `UI_WORLDMAPX<z-3><s>` (alle in `texture.pak`). Abbildung (`0x6CB3B0`): Schrägebene (`0x622620`) mal 0,007446 bzw. 0,014914 plus (1018,74994, -186,94739) (`0x8966B8` bis `0x8966C4`).
- Teleporter der Weltkarte: die Zellen der Fälle 0 bis 12 der Sprungtabelle `0x6C92C0`; die Schleife der Karte endet nach 13 (`0x6C923D`), weitere Fälle der Tabelle zeichnet sie nicht. Alle 13 liegen in vorhandenen Sektoren.
- M bei offener Weltkarte schließt sie (`0x7586A6`).
- Bildtabelle `0x9ECEB0`: 125, 126 (Orte), 136, 137 (Kompassnadeln), 138, 139 (Questzeichen), 228 bis 233 (Ornament und Knöpfe), 234 bis 237 (Randpfeile), 310 bis 313 und 318 bis 321 (Rahmen).
- Übersichtskarte: ein Bild `MINIMAP<x><y>` (256 x 256) je Sektor, 6046 Stück in `texture.pak`.

### Übernommen (OpenSacred `docs/re/maps.md`, dort am Code belegt und an Bildern gemessen, hier nicht nachgeprüft)

- Wann welche Maske gilt (Nacht 22:20 bis 03:20, Verlies unabhängig von der Uhr).
- Weltkarte: M und Knopf der Leiste öffnen, Esc und Kreuz schließen, sie hält ein Spiel allein an und schließt Inventar und Buch; Mitte auf dem Helden; Rand schiebt 4 Pixel je Bild, rechte Taste zieht; Lupe (700 x 525, 0,2 s) beim Halten der linken Taste; Nadelmodus; Held als weißes Kreuz; Questzeichen an der Zelle des Kompasses mit Farbe nach Zustand; Grenze des betretenen Lands als rote Punkte; Rahmen, schwarzer Rand, Lage von Ornament und Knöpfen.
- Übersichtskarte: Fenster (162, 120) 700 x 525, Boden mit Alpha `255 - MINIMAP_ALPHA` (mindestens 96), Nebel nach `EXPLOREMAP`, Pfeile der Kompassmarken 0 bis 2 am Rand (gelb, blau, rot), Schwierigkeit oben links, auch mittlere Maustaste.
- Lupe: Boden je Sektor lückenlos versetzt, Nebel je Raute, Kreaturen als Punkte (Farbe nach Feind, Gespräch, Händler, Gefolge, tot), Sichtweite 650, nachts 350, im Verlies 300.
- Kompass der Leiste: Nebenquest als Nadel auf der inneren Ellipse, Nadel der Weltkarte auf der äußeren.

### Eigene Festlegungen

- Freie Auflösung: die Weltkarte füllt den ganzen Schirm, Ausschnitt und Rahmen wachsen mit; die Übersichtskarte bleibt mittig in der 4:3-Fläche.
- Die Übersichtskarte liegt um den Helden, nicht um den Punkt der Kamera.
- Der Nadelmodus bleibt nach dem Setzen, bis ein rechter Druck daneben ihn beendet (vermutet).
- Nadel und aufgedeckte Karte stehen im Spielstand im Abschnitt `MAPS`.
- Reise-Karte der Teleportersteine (#3748): `WorldMapWindow::open_travel` zeigt statt der Zeichen betretener Sektoren die Steine zur Wahl und meldet den Klick als `MapFrame::stone`; Beschreibung und Test in `module-interact.md` "Stand und Reise-Karte".

### Marken der Skripte

Die Karten lesen, was `SetMapIcon` (97) im Skript-Host abgelegt hat (`script_items.h`, `ItemScripts::map_icons`, im Spielstand im Abschnitt `ITEM`): mit Text ein Ortsname, gezeigt auf der Weltkarte, sobald sein Sektor gesehen ist, ohne Text ein Zeichen der Art 1 bis 4 auf der Lupe, nur auf Aufgedecktem.

### Offen

Zeichen der Händler, Schmiede, Meister und Pferdehändler aus `bin/merc.bin` und befriedete Gebiete auf der Weltkarte; Ortsnamen auf ihrem Bogen mit der Wolkentextur; Randverlauf der Sektorbilder an Küsten; versteckte Sektoren schwarz in der Lupe der Weltkarte; Auseinanderrücken überlappender Questzeichen; Zeile der Region mit Zähler; Randzeiger beim Schieben; Weg über Verlieseingänge für Ziele in Verliesen; blinkende Kompassnadel (`GroupIsDead`). Mit einem Bild des Originals sind die Fenster noch nicht verglichen.
