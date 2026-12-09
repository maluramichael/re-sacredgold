# Paket hud: Spieloberfläche, Inventar und Werte des Helden (Meilenstein 10, zweiter Teil)

Stand 05.12.2026. Paket `engine/hud/` mit dem Zustand des Helden in `engine/game/hero_inventory.*` und `engine/game/hero_character.*`, Test `tests/test_hud.cpp`. Umfang: Leiste unten wie im Original (Tag-und-Nacht-Scheibe, Kompassnadel, Schiene, Waffen- und Kunstplätze, fünf Knöpfe, Trankgürtel), Bildnisspalte mit Lebensring, Bildnis und Erfahrungsbalken, Inventar (Rucksack 20 x 8 mit Reitern), Ausrüstung mit den Plätzen je Klasse, Statistikfenster, Tooltips, Mauszeiger des Spiels, Ziehen und Ablegen, Anlegen mit den Anforderungen aus `engine/rules`, Heiltränke. Nicht enthalten: Kampfkünste- und Kombo-Seite, Händler, Schmied, Waffensätze 2 bis 5. Das Verteilen der Punkte beschreibt der Abschnitt "Punkte verteilen" (Karte 3717).

## Quellen und Kennzeichnung

- **OpenSacred** (`_extern/zarcsis-OpenSacred`, Apache-2.0/MIT), nur gelesen: `docs/re/interface.md` (Leiste, Bildnisspalte, Tooltip, Knöpfe, Tasten), `docs/re/inventory.md` (drei Fenster, Raster, Größen, Klicks, Ausrüstung mit Plätzen je Klasse, Anforderungen, Zeiger, Gürtel, Gold, Tooltip-Zeilen), `docs/re/character.md` (Statistikfenster), `docs/re/cursor.md` (Mauszeiger), `docs/re/equipment.md` (Hände). Die Adressen in diesem Dokument stammen von dort, wo nicht "selbst gelesen" steht.
- openheilig `formats/ui-taskbar.md` gelesen; die Lage der Leiste deckt sich mit interface.md, übernommen ist nur interface.md.
- **GOG-Exe 2.28**, selbst gelesen (Python über das PE-Abbild, Bildbasis `0x400000`, nur gelesen): 145 Einträge der Interface-Bildtabelle `0x9ECEB0` (Einträge zu `0x54` Byte; am 08.12.2026 dazu 46 für das Questbuch), die Bilder der 19 Künste der Heldenvorlagen aus den Kunsttabellen `0x952A38` (Zauber, `0x94` Byte, Kennung `+0x00`, Bilder `+0x30`, `+0x34`, `+0x38`) und `0x94FDB0` (Waffenkünste, `0x78` Byte). Werte unverändert in `engine/hud/hud_images.cpp`.
- **Spieldaten**, selbst geprüft: `Items.pak +0x04` (Miniatur) ist bei allen 1.563 Ausrüstungstypen der Kategorien 5, 6, 8, 9, 13, 16 bis 25 und 28 null; Gegenstände haben im Original also kein Symbol, sie werden als 3D-Modell gezeichnet (inventory.md "Drawing it"). Die Künste der Vorlagen (`0xC7` ab 1227): Hero00 1059, 1057; Hero01 1071, Zauber 18; Hero02 1097, 1092, Zauber 66; Hero03 1080, Zauber 55; Hero04 1062, Zauber 42; Hero05 Zauber 5 und 32; Hero06 1066, 1051; Hero07 1022, 1023, 1074, 1039.
- **re-silver** (eigenes Projekt): Bauweise Sofortmodus und Inventar mit Zeiger angesehen, keine Zeile übernommen (das Inventar von Silver ist anders aufgebaut).

**belegt** heißt: an den Spieldaten oder der Exe geprüft, im Test nachgerechnet oder an einem Bild des Originals verglichen. **vermutet** heißt: aus OpenSacred übernommen (dort am Code belegt, hier nicht nachgeprüft) oder eigene Festlegung (so genannt). Spieltexte stehen in keiner Repo-Datei, nur ihre Kennungen.

## Aufbau

| Datei | Inhalt |
|---|---|
| `engine/game/hero_inventory.h/.cpp` | `game::HeroInventory`: Rucksack (`rules::InventoryGrid` 20 x 8), 19 Plätze, Zeiger, Gold, Revision; Regeln für Ablegen, Tauschen, Anlegen |
| `engine/game/hero_character.h/.cpp` | `game::HeroCharacter`: Held aus seiner Vorlage, Bogen und Kampfwerte über `rules::compute_hero_block`, Leben, Erfahrung, Künste; `make_inventory_item` |
| `engine/hud/hud_images.h/.cpp` | Bildtabelle (Auszug), Kunstbilder, Bildnisse, Atlanten, Zeichenhilfen mit Anker (Teilstück, gedreht, Viereck) |
| `engine/hud/hud_layout.h/.cpp` | Lage aller Teile in virtuellen 1024 x 768, Anker je Gruppe, Umrechnung Maus in Gruppenkoordinaten |
| `engine/hud/hud_text.h/.cpp` | Name, Farbe, Preis und Tooltip eines Gegenstands, Werte des Statistikfensters (`StatsView`) |
| `engine/hud/item_tip_compare.cpp`, `engine/rules/item_compare.h/.cpp`, `app/ground_tip.h/.cpp` | Gegenstandsvergleich im Tooltip (Abschnitt "Gegenstandsvergleich im Tooltip"), Test `tests/test_item_compare.cpp` |
| `engine/hud/item_pictures.h/.cpp` | Bilder der Gegenstände aus ihren Modellen (Software-Rasterer, je Typ und Pixelgröße einmal) |
| `engine/hud/hud.h/.cpp` | `hud::Hud`: Eingabe und Zeichnen je Bild, Ziele für das Testskript, Mauszeiger |
| `engine/hud/quest_book.h/.cpp` | `hud::QuestBookWindow`: das Questbuch (unten) |
| `engine/hud/hero_item_sink.h` | `hud::HeroItemSink`: Ablage der Interaktion (`interact::ItemSink`) im Inventar |
| `tests/test_hud.cpp` | 6 Fälle, siehe unten |

Abhängigkeiten: `engine/game/hero_*` braucht `rules` und `gamedata`, keine Windows-Header. `engine/hud` braucht `ui` (Schriften, `Ui`), `gfx`, `model`, `gamedata`, `game`, `interact` (nur der Adapter). `Hud::frame` läuft ohne Renderer (nur Logik), so prüft der Test den Ablauf ohne Fenster.

## Schnittstelle des Inventars

Für Speichern (Meilenstein 13), Kisten und Beute (Paket interact) und Kampf. Die Sitzung hält den Helden: `game::GameSession::character()` (ab Ladeschritt 1, `has_character()`).

```cpp
game::HeroCharacter& hero = session.character();
hero.give_item(type, &values);            // Kiste, Beute: erste freie Stelle spaltenweise, 0 ohne Platz
game::HeroInventory& inv = hero.inventory();
inv.add_item(make_inventory_item(gd, type, &values));      // dasselbe mit eigenem Gegenstand
inv.add_item_at(item, x, y); inv.add_equipped(item, slot); // Laden eines Spielstands (Kennung bleibt)
inv.remove(id, &out);                     // herausnehmen (Händler, Wegwerfen, Verbrauch)
inv.pick_up(id); inv.drop_at(x, y); inv.equip_held(slot, hero.requirements());
inv.equip_from_backpack(id, who); inv.unequip_to_backpack(slot); inv.stow_held();
inv.add_gold(n); inv.spend_gold(n); inv.gold();
inv.items(); inv.backpack().items(); inv.worn(); inv.held();  // alles für den Spielstand
hero.refresh();                           // nach Änderungen: Werte neu (Leben bleibt), sonst tut es die Oberfläche
hero.add_experience(xp); hero.set_health(h);
```

- Jeder Gegenstand (`game::InventoryItem`) trägt Kennung, Typ, Kategorie, Waffenart, Größe, `ItemValues`, gesockelte Sätze und den Namensschlüssel. Kennungen der Vorlage bleiben (die Klinge der Seraphim ist Objekt 18 wie in `Hero01.ptx`), neue zählen ab `0x10000`.
- Orte: Rucksack, einer der 19 Plätze (`rules::EquipSlot`, die Hände 12 und 13 eingeschlossen) oder der Zeiger. `place_of(id)` sagt, wo.
- `revision()` zählt jede Änderung; `HeroCharacter::refresh()` rechnet nur dann neu.
- Ergebnis jeder Handlung: `game::InventoryResult` (`Ok`, `NoRoom`, `Blocked`, `WrongSlot`, `WrongClass`, `Level`, `Attribute`, `Skill`, ...).
- Interaktion: `hud::HeroItemSink` gibt `take_item` an `give_item` und Goldhaufen sowie `take_gold` (AddGold der Skripte) an die Börse; `app/game_shell.cpp` setzt ihn mit `Interaction::set_sink`, sobald die Sitzung entsteht. Ohne Helden (vor Ladeschritt 1) bleibt ein Gegenstand liegen.

## Regeln des Inventars

| Regel | Herkunft |
|---|---|
| Rucksack 20 x 8, Größe je Typ aus Weapon.pak `+0x1C`/`+0x1D` oder nach Kategorie (`rules::item_footprint`, `0x428D60`) | inventory.md §3; belegt an den Vorlagen (`hud_hero_template`: drei Tränke 5171 in Spalte 0, Fackel 5633 1 x 2 darunter) |
| Hinzufügen an die erste freie Stelle spaltenweise (Modus 0, `0x5DABA0`) | inventory.md §3; belegt (Vorlage, Test `rules_equipment_inventory`) |
| Ablegen: frei, oder Tausch mit genau einem Gegenstand, zwei oder mehr gesperrt (`0x5DB0D0`, `0x6C0150`) | inventory.md §3, vermutet; Test `hud_inventory_logic` |
| Zelle eines Klicks mit gehaltenem Gegenstand: Zelle unter dem Zeiger weniger 8 w (gerade) bzw. 16 w - 16 (ungerade) (`0x655580`, `0x655810`) | inventory.md §6, vermutet |
| Anlegen nur, wenn der Held darf (Klassenbits, Waffenart, Stufe `+0x14`, Attribute `+0x15` bis `+0x18`, Fertigkeit; `0x54ABE0`) und der Platz die Kategorie nimmt (`0x43EFC0`); der alte Gegenstand kommt an den Zeiger | inventory.md §4, `rules::check_requirements`, `rules::slot_accepts`, `rules::class_may_wield` |
| Rechtsklick im Rucksack: erster freier passender Platz, sonst erster passender; der alte Gegenstand geht in die frei gewordene Zelle (Ereignis `0x2C` Art 1 und 3) | inventory.md §3 und §4, vermutet |
| Rechtsklick auf einen getragenen Gegenstand: erste freie Stelle, dann ab (Art 2) | inventory.md §4, vermutet |
| Plätze je Klasse (Seraphim mit Flügeln, ohne Handschuhe und Beinschienen; Zwerg mit Kanone ...) | inventory.md §4 Tabelle; Test `hud_layout_clicks` prüft, dass die Tabelle der Lage und `rules::class_has_slot` dieselben Plätze haben |
| Zweihändige Waffe rechts macht die linke Hand frei (und umgekehrt) | eigene Festlegung; das Original führt die Hände über die fünf Waffensätze der Leiste (inventory.md §5) |
| Klick in die Welt mit gehaltenem Gegenstand: zurück in den Rucksack | eigene Festlegung, bis es abgelegte Gegenstände gibt; das Original wirft ihn neben den Helden (`0x611620`) |
| Inventar schließen mit gehaltenem Gegenstand: zurück in den Rucksack | eigene Festlegung; im Original bleibt er am Zeiger (inventory.md §1) |
| Trankgürtel: Flasche k zeigt ihre Farbe, solange ein Trank der Gürtelart k im Rucksack liegt; Klick oder Leertaste trinkt den ersten Zeile für Zeile (`0x5DA8C0`); Heiltrank nur unter vollem Leben (`rules::drink_healing`) | inventory.md §7; die Wahl des Heiltranks nach fehlendem Leben ist nicht nachgebaut (der erste wird getrunken); andere Tränke ohne Wirkung (nicht verbraucht) |
| Gold steht nur im Statistikfenster (letzte Zeile) | inventory.md §8 |

## Werte des Helden

`HeroCharacter` nimmt die Vorlage der Klasse (`Templates/Hero0*.ptx`), baut daraus mit `rules::sheet_from_template` den Bogen, legt die Gegenstände der Vorlage über ihre Objektkennungen in Ausrüstung (`0xC7` @435) und Rucksack (`0xCA`) und rechnet `rules::compute_hero_block` mit den getragenen Wertesätzen. Belegt (`hud_hero_template`): für alle acht Klassen gleich der direkten Rechnung aus `engine/rules`; die Seraphim mit Leben 119, A 28, D 26, Waffe 30-33 (29,79 bis 32,63 gerundet), Gold 0 (die Vorlage trägt 5.000, ein neues Spiel beginnt ohne, `docs/module-savegame.md`). Ablegen der Klinge senkt den Schaden auf den unbewaffneten, Anlegen bringt 32,63 zurück, das Leben bleibt. 300 Erfahrung geben Stufe 2 mit vollem Leben, einem Attributpunkt und zwei Plätzen je Seite der Leiste.

Statistikfenster (`hud::stats_view`, character.md "The window"): Stufe, Erfahrung, Ende der Stufe X(L), Leben, Erfahrung bis zur Stufe, A und D (abgeschnitten), Waffenschaden als Summe der Arten (gerundet), Widerstand als Summe floor(r + 0,5), Gold, sechs Attribute (blau, wenn Gegenstände sie heben), Fertigkeiten mit Stufe. Nicht gezeigt: Trefferchance gegen den letzten Gegner, Schaden der gewählten Kunst, Überlebensbonus (gibt es noch nicht im Spiel).

Tooltip eines Gegenstands (`hud::item_tooltip`, inventory.md §9 vereinfacht): Name in der Farbe der Qualität, falsche Klasse rot, Preis (Verkaufspreis ohne Handelsfertigkeit, `rules::item_worth` und `rules::sell_price`; belegt: Trank 125, Klinge 200, wie OpenSacred es am Original sah), Schaden mit den Faktoren des Helden bzw. Schutz, Stufe, A, D, Schaden je Art in der Farbe der Art, Anforderungen (rot, wenn nicht erfüllt), Widerstände, bei Heiltränken die Heilung in Prozent und der Hinweis auf die rechte Taste. Nicht nachgebaut: Setname, Questzeile, Verlangsamung, Bonuszeilen, Sockelzeile.

## Layout

Alle Lagen in virtuellen Pixeln der 1024 x 768-Fläche, dort deckungsgleich mit dem Original. Auf anderen Schirmen bleibt jede Gruppe an ihrem Rand (eigene Festlegung): Leiste `Anchor::Bottom`, Bildnisspalte und Statistik `Anchor::TopRight`, Rucksack `Anchor::BottomLeft`, Ausrüstung `Anchor::BottomRight`. Maßstab wie die Menüs (`fe_->ui_scale`, Einstellung `ui_scale` in `sacred.ini`).

| Teil | Lage | Herkunft |
|---|---|---|
| Plätze je Seite | 1, 2 ab Stufe 2, 3 ab 8, 4 ab 16, 5 ab 30 (`0x95703C`) | interface.md; Test |
| Waffenplatz i | (394 + 66 (i - n), 691), 64 x 64; Grund 515 gewählt, 635 sonst; Ring 103 gewählt, 102 sonst | interface.md, dort gemessen; belegt durch das Bild des Originals (VRN2OlSrp4s, Stufe 2: zwei Plätze an derselben Stelle) |
| Kunstplatz i | (640 + 66 i, 691); Platz 0 mit dem kräftigen Bild der ersten Kunst der Vorlage (Waffenkunst vor Zauber), sonst 479 bzw. 635 | interface.md; welche Kunst im Platz liegt, ist vermutet (die Plätze stehen in `0xCA` hinter dem Raster, nicht gelesen) |
| Schiene | Enden 5 bei (362 - 66 n, 747) und 8 bei (570 + 64 n, 747), Mittelstücke 6/7 links bis 397, 9/10 rechts ab 570 + 64 n - 64 | interface.md; Wahl der Mittelstücke mit eigenem Zufall statt `rand()` |
| Gehäuse 11 | (397, 680), 231 x 87 | interface.md, gemessen |
| Scheibe | Viereck ±27,5 gedreht um Minuten · 0,004363323, als Ellipse 110 x 55 um (513, 710,5), Runenring darüber ungedreht | interface.md; Uhr: `game/clock.h`, Start 08:00, 24 Spielsekunden je Sekunde (übernommen, daynight.md) |
| Knöpfe | Inventar (399, 705), Optionen (434, 729), Karte (558, 729), Buch (594, 705) zu 34 x 34; Einsammeln (496, 743) 36 x 26; gedrückt das Bild darunter | interface.md, gemessen |
| Gürtel | (435, 667), (465, 653), (497, 649), (530, 653), (560, 667), 32 x 32 | interface.md, gemessen |
| Kompassnadel 101 | dreht um (512, 710) zur neuesten offenen Hauptquest: φ = atan2(dx − dy, −(dx + dy)) mit der Richtung vom Helden zum Ziel in Welteinheiten | interface.md "The compass" (`0x6E3F70`), am Start gegen das Orakel (Novizin, Nadel deckungsgleich) |
| "+" der Boni | Bild 110 bei (1000, 34), 16 x 16 | interface.md, im Orakel am Start zu sehen; seine Liste fehlt |
| Mausfläche der Leiste | x 384 - 80 n bis 640 + 80 n, y 676 bis 768 | interface.md |
| Lebensring | (932, 16), 96 x 108; grau 42 über die oberen g = floor(97 (1 - f) + 11) Zeilen, darunter rot 41 | interface.md, gemessen; Test |
| Bildnis | (941, 34), 64 x 71 auf 64 x 74 gestreckt; 1255 Seraphim, 1257 Gladiator, 1256 Kampfmagier, 1260 Dunkelelf, 1261 Waldelfe, 1259 Vampirin, 1438 Zwerg, 1437 Dämonin | interface.md (`0x435D30`); Bildnummern selbst in der Tabelle geprüft |
| Erfahrung | Rahmen 66 bei (940, 122) 73 x 10, Füllung 67 bei (940, 124), Breite floor(73 e) | interface.md, gemessen |
| Inventar | Fenster (0, 388) 640 x 256, Raster ab (0, 392), Zellen 32, Grund 165, Tönung Alpha `0x40`: Gegenstand blau, frei grün, Tausch lila, passt nicht oder nicht benutzbar rot | inventory.md §2 und §3 |
| Reiter | Bild 108 über dem Fenster, Breite Text + 24, mindestens 128 | inventory.md §2; Höhe der Reiter geschätzt |
| Ausrüstung | Fenster (656, 388) 256 x 256, Ornament 376 mit Alpha `0x9F`, Rahmen je Platz (146 Helm ... 164 Flügel, 1611 Kanone) an den Ecken der Tabelle in inventory.md §4; Rahmen weiß, mit gehaltenem Gegenstand grün oder rot | inventory.md §4 |
| Statistik | Fenster (656, 0) 256 x 388, Grund 376 und 380 mit `0x9FFFFFFF`, Schließen 132 bei (242, 10), Kopfleiste 1605/1604 bei (9, 49), Trennlinien `0xFFAC8A67` bei 48, 222, 263, 305, 365, Zeilen bei 24, 67/69 + 19 i, 181, 200, 222, 241, 264, 283, 306, 325, 344, 365 | character.md; Grundlinie je Zeile (Oberkante + 15) geschätzt, belegt durch das Bild des Originals (Zeilen decken sich) |
| Tooltip | Grund schwarz Alpha 0,5, Rand 21/34/55, Zeilen zu 20 Pixeln ab 4 Pixel innen, 16 Pixel vom Schirmrand; Gegenstand rechts neben seinem Rechteck, Knopftexte mittig 20 über dem Knopf | interface.md "The tooltip" |
| Mauszeiger | `MOUSE_MAIN.TGA` 64 x 64 bei Maßstab 1, Spitze am Punkt; mit gehaltenem Gegenstand dessen Bild mittig am Zeiger, ohne Pfeil | cursor.md, inventory.md §6; Windows-Zeiger im Spiel ausgeblendet |

Tasten: I öffnet und schließt Inventar, Ausrüstung und Statistik zusammen (inventory.md §1); C nur die Statistik (eigene Ergänzung, das Original hat keine Taste dafür); Esc schließt zuerst offene Fenster, erst dann öffnet es das Esc-Menü (eigene Festlegung nach der Reihenfolge des Originals für das Hilfefenster, interface.md "The help screen"); Leertaste trinkt einen Heiltrank (inventory.md §7). Der Knopf Optionen öffnet das Esc-Menü; Der Knopf Buch öffnet das Questbuch; Karte und Einsammeln melden nur, dass ihr Fenster fehlt.

## Bilder der Gegenstände

Jeder Gegenstand wird aus seinem Modell gerendert (`Items.pak +0x37` in `models.pak`), gedreht nach den Inventarwerten seines Weapon.pak-Satzes (`+0x04`, `+0x08`, `-(+0x0C)`, Reihenfolge X, Y, Z wie `0x434270` in inventory.md), mit dem Software-Rasterer von `engine/model` in ein Bild von w x h Zellen bei der Pixelgröße der Zelle auf dem Schirm, einmal je Typ und Größe, höchstens acht neue je Bild. Abweichungen (eigene Festlegung): eingepasst statt Maßstab 1 und Verschiebung `+0x10`/`+0x18`; sehr ferne Perspektive statt orthografisch; der rechtshändige Rasterer blickt von +Y, das Bild wird gespiegelt, damit X wie im Original nach rechts zeigt. Belegt (`hud_item_pictures`): Klinge 7901, Trank 5171, Fackel 5633, Rüstung 4004, Zweihänder 1726 haben sichtbare, nicht schwarze Bilder.

**Textur** (08.12.2026, Karte 3682): jeder Durchgang nimmt die Textur des Typs (`Items.pak +0x08`), die des Modells nur, wenn der Typ keine hat (`0x40F0A7` bis `0x40F0FA`, gelesen über `0x4262B0`). Viele Modelle nennen Texturnamen, die es nicht gibt, und blieben ohne diese Regel weiß; Typen mit demselben Modell unterscheiden sich allein durch sie (Fall in `hud_item_pictures`).

**Waffenplatz der Leiste** (06.12.2026, Karte 3413): wie das Original (`0x6E29E0` über `0x40E9C0`) orthografisch im Maßstab des Satzes, unbeleuchtet (`0x40EFEC`), der Ursprung des Modells bei Ecke des Platzes + (Zellen · 16 − Byte `+0x14`/`+0x15` + 2 bzw. 5) (`0x434480`), zwei Waffen 8 Pixel auseinander. Der Rahmen der Modelle spiegelt die y-Achse der Dateien: die Drehungen um X und Z laufen fürs Bild andersherum, Blick von -Y. Belegt am Schwert der Seraphim im Orakel (`s6-gog`). Die Bilder im Rucksack laufen noch den alten Weg und dürften deshalb kopfstehen (S10, ungeprüft).

## Händlerfenster

`engine/hud/merchant_window.h/.cpp` (Fenster), `engine/hud/trade_screen.h/.cpp` (Verbindung zu Interaktion und Inventar), Tests in `tests/test_trade.cpp`.

- Ansprechen öffnet Inventar, Ausrüstung, Statistik und das Händlerfenster; schließt das Inventar (I, Esc, Knopf), endet der Handel. Ein Klick in die Welt beendet ihn auch (eigene Festlegung).
- Lage in virtuellen Pixeln, oben links verankert: Fenster 640 x 336 (`0x6DB9B0`, belegt), drei Reiter (Texte 1057 bis 1059, Bild 108), Seite 16 x 9 Zellen zu 32 ab (0, 52), rechts die Leiste mit Bildnis und Text 1197. Lage der Rahmenstücke und des Bildnisses angenähert (vermutet).
- Zellen wie im Rucksack blau, rot für Unbenutzbares, gelb für das, was mehr kostet als das Gold. Tooltip einer Ware mit dem Kaufpreis.
- Linksklick auf Ware: Rückfrage (Texte 1000, 1055, 1004, Knöpfe 1034 und 1035) oder Hinweis zu Gold (1002) bzw. Platz (1190); Rechtsklick kauft sofort. Gegenstand am Zeiger auf die Seite: Rückfrage zum Verkauf (1001), Nein lässt ihn am Zeiger. Umschalt und Linksklick im Rucksack verkauft sofort. Solange gefragt wird, nimmt nichts anderes Eingaben an; Esc antwortet Nein (eigene Festlegung).
- Töne: 7109 beim Zeigen, 7100 bei Kauf und Verkauf (Nummern nicht an der Exe nachgeprüft, vermutet). Ebenso nicht nachgeprüft: Umschalt-Klick im Rucksack.

## Questbuch

`engine/hud/quest_book.h/.cpp` (Karte 3681), Zustand in `interact::QuestJournal`, Test `quest_book_window` in `tests/test_quest_book.cpp`.

Beleg:

- **Selbst an der GOG-Exe gelesen** (08.12.2026): die Einträge der Bildtabelle `0x9ECEB0` für Schließen (359), Zierleiste (238, 239), Pfeile (1170 bis 1173), Zeichen der Einträge (1174 bis 1180), Lesezeichen (1181 bis 1234), Pergament (1447 bis 1454) und Reiter (1463 bis 1473); die Paare der Lesezeichen (`0x9E075C`) und die Titel der Kapitel (`0x9E07CC`: 9000 bis 9004); die Texturen `GUI_BOOK_BASE1` bis `6` und `GUI_BOOK_CIRCLE` stehen in der Exe und in `texture.pak`; Einträge nach Kapitel (`0x6B07E0`, `0x6B089C`), Hauptquest an der Art 3 (`0x6B090F`).
- **Übernommen** aus OpenSacred `docs/re/questbook.md` (dort am Code belegt und an Bildern gemessen, hier nicht nachgeprüft): alle Lagen und Maße, Farben, Schriften 1, 5 und 6, Zeilenabstand, Seitenumbruch der Liste (334 unter dem Anfang), höchstens neun Logbuchzeilen ohne Wiederholung, Titel 9033 und Aufbau des Kapitels der Gegenstände, Bild des Reiters je Held, Taste L (`0x757840`), Esc, gegenseitiges Schließen mit dem Inventar, Töne 7104 und 7106.

Inhalt:

- Reiter Quests: je Kapitel ein Lesezeichen, sichtbar, solange es Einträge hat; links die angenommenen Quests in der Reihenfolge ihres Betretens mit Zeichen für läuft, gewonnen und verloren, Hauptquests größer, Nebenquests eingerückt; rechts Titel und Logbuchzeilen im Blocksatz, mit Pfeilen geblättert. Ein Klick auf die erste Textzeile eines Eintrags wählt ihn, ohne Wahl steht der erste da.
- Reiter des Helden: nur das Kapitel der Hauptquest-Gegenstände. Zeile und Titel sind der Text des Schlüssels, ohne ihn der Name des Typs; rechts das Modell des Typs im Kreis.
- L oder der Knopf der Leiste öffnet und schließt, Esc und das Kreuz schließen. Das Buch schließt das Inventar, das Inventar das Buch. Die Welt läuft weiter.

Abweichungen (eigene Festlegung): Pergament links Satz 1, rechts Satz 2 statt gewürfelt, Lesezeichen ohne Versatz; das Buch zeigt den laufenden Stand statt des Stands vom Öffnen; der Gegenstand ruht; ein Schlüssel, den `global.res` nicht kennt, zeigt den Namen des Typs; Hauptquest ist wie beim Kompass eine Nummer unter 100.

Offen: die Reiter für Informationen und Statistik und die übrigen Kapitel des Helden; Tooltips der Reiter; das Bild des Kompassziels auf der rechten Seite (gehört zu den Karten); eine Nebenquest für den Kompass wählen; das Rot neuer Einträge; die Beschreibung eines Gegenstands ohne Schlüssel; die Liste der Gegenstände aus Ständen des Originals. Mit einem Bild des Originals ist das Fenster noch nicht verglichen.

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

## Tests (`tests/test_hud.cpp`)

| Fall | Prüft |
|---|---|
| `hud_layout_clicks` | ohne Spieldaten: Plätze je Stufe, Lage der Waffen- und Kunstplätze, Schiene bei n = 1, Lebensring, Erfahrungsfüllung, Versatz des Zeigers; Ausrüstungsplätze aller Klassen im Fenster, ohne Überlappung, wie `class_has_slot`; in 1024x768, 1920x1080, 3840x2160, 2560x1080 und 1280x1024 liegen alle Ziele auf dem Schirm, der Mittelpunkt jeder der 160 Zellen und jedes Platzes führt auf sich zurück, Leiste unten, Bildnis oben rechts |
| `hud_inventory_logic` | ohne Spieldaten: spaltenweises Ablegen, Zeiger, freies Ablegen, Tausch, Sperre bei zwei Gegenständen und am Rand, Anlegen mit falschem Platz, fehlendem Platz der Klasse, Stufe, Klasse, Attribut, Rechtsklick mit Tausch in die frei gewordene Zelle, Ablegen, Schild und Zweihänder, Waffenart 3, Gold, Entfernen, 160 Tränke |
| `hud_hero_template` | acht Klassen aus ihrer Vorlage gleich `compute_hero_block`, Statistik der Seraphim, Rucksack der Vorlage, Preise 125 und 200, Tooltips, Ab- und Anlegen ändert die Werte, Stufenaufstieg, Ablage der Interaktion (Gegenstand, Goldhaufen, AddGold) |
| `hud_frame_flow` | `Hud::frame` ohne Fenster in fünf Auflösungen: I, Ziehen und Ablegen per Klick, Rechtsklick legt die Fackel in die linke Hand, Knopf Inventar schließt, Esc ohne Fenster nicht genommen, C, Esc schließt und wird genommen, gehaltener Gegenstand bei Esc zurück, Klick in die Welt frei, Trank vom Gürtel |
| `hud_item_pictures` | fünf Gegenstände als Bild (mit `SACRED_HUD_DUMP=<ordner>` als PNG) |
| `hud_images_table` | alle Stücke im Atlas, alle Atlanten und `GUI_DAYNIGHTDISC`, `GUI_DAYNIGHTALPHA`, `MOUSE_MAIN` in `texture.pak`, Bilder für alle 19 Künste der Vorlagen, Bildnis je Klasse |

Die Fälle mit Spieldaten sind mit `SACRED_TEST_DATA` angelegt und werden ohne `texture.pak` übersprungen.

Testskript: `click hud:NAME` mit `inventory`, `options`, `map`, `book`, `collect`, `weapon`, `art`, `close`, `header`, `portrait`, `potion:K`, `cell:X:Y`, `slot:N`; neue Tasten `key i` und `key c`. Lauf mit offenem Inventar (Bilder unten, Log "Oberfläche: aufnehmen: ok", "ablegen: ok"):

```
SACRED_BACKGROUND=1 sacred.exe -res 1920x1080 -vsync 0 -mute -no-logos -no-intro -class 1 -script "await movie;
  +500:skip; await game; +1000:key enter; +500:key enter; +500:key enter; +1500:click hud:weapon; +800:shot bar.bmp;
  +100:key i; +400:click hud:cell:0:2; +200:click hud:cell:6:2; +900:shot inventory.bmp; +100:click hud:cell:0:3;
  +300:click hud:slot:1; +600:shot drag.bmp; +100:click hud:cell:0:3; +200:key i; +300:key c; +300:click hud:header;
  +600:shot character.bmp; +200:quit"
```

## Bilder

Unter `docs/images/`, Hintergrundmodus, Direct3D 9, mit ffmpeg nach PNG (1920 und mehr auf 1280 Breite verkleinert):

| Bild | Zu sehen |
|---|---|
| `hud-bar-1920x1080.png` | Seraphim in der Kapelle: Leiste, Bildnis mit Lebensring und Erfahrungsbalken |
| `hud-inventory-1920x1080.png` | Inventar, Ausrüstung und Statistik offen, ein Trank per Klick von (0, 2) nach (6, 2) gelegt, sein Tooltip unter dem Zeiger des Spiels |
| `hud-character-1920x1080.png` | nur das Statistikfenster (C), Kopfleiste auf Attribute umgeschaltet |
| `hud-inventory-darkelf-1024x768.png` | Dunkelelf in der Auflösung des Originals mit offenem Inventar (Vergleichsbild zum Abgleich) |
| `hud-dwarf-2560x1080.png`, `hud-dwarf-3840x2160.png` | Zwerg in 21:9 und 4K, Gruppen an ihren Rändern, Tooltip des leeren Helmplatzes |
| `hud-bar-3840x2160-crop.png` | Ausschnitt der Leiste in 4K |
| `hud-vergleich-besser.png`, `hud-vergleich-schlechter.png` | Tooltip mit Gegenstandsvergleich (Karte 3346): Streithammer grün, Wurfdolch rot gegen die Klinge in der rechten Hand, 1280 x 720 |

## Abgleich mit Bildern des Originals (05.12.2026)

Quellen, nur angesehen, nicht im Repo: das deutsche Let's Play https://www.youtube.com/watch?v=VRN2OlSrp4s bei 3:50 (Dunkelelf auf Stufe 2 mit offenem Inventar, 960 x 720 im 1280 x 720-Bild ab Spalte 160, auf 1024 x 768 zurückgerechnet) und das Steam-Bild https://shared.akamai.steamstatic.com/store_item_assets/steam/apps/12320/0000003573.1920x1080.jpg (1024 x 768, Leiste auf Stufe 1). Engine-Bild dazu `hud-inventory-darkelf-1024x768.png` (Dunkelelf, Stufe 1).

| Teil | Ergebnis |
|---|---|
| Leiste | belegt: Scheibe, Gehäuse, Knöpfe, Gürtel, Waffen- und Kunstplatz mit Ringen liegen auf beiden Bildern an denselben Stellen wie in der Engine (Ausschnitte nebeneinander, auf etwa einen Pixel); das Steam-Bild zeigt wie die Engine auf Stufe 1 je einen Platz |
| Statistikfenster | belegt: Name, Stufe, Kopfleiste, Fertigkeiten, Leben, Erfahrung, A, D, Waffe, Künste, Widerstand und Gold stehen in denselben Zeilen und Spalten. Abweichung: das Original zeigt rechts von A und D "Treffer" mit der Trefferchance und das Bildnis des letzten Gegners, dazu den Schaden der Kunst; fehlt hier |
| Ausrüstung | belegt: Rahmen des Dunkelelfen an denselben Stellen (Tabelle inventory.md §4), Ornament gleich |
| Inventar | belegt: Reiter, Raster und rechter Rand an derselben Stelle. Abweichung: das Raster des Originals ist dunkler (die Welt scheint gedämpft durch), die Linien der Engine sind heller; die Kanten oben und unten sind im Original glatter (Lage der Randstücke ohne ihre Anker aus der Tabelle geschätzt) |
| Bildnis und Ring | belegt: Lage gleich |
| Sicht | Abweichung: das Original verschiebt die Kamera beim Öffnen der Ausrüstung um (100, 40) (Ereignis `0xD`, inventory.md §1), die Engine nicht |

## Punkte verteilen (Karte 3717)

Nach einem Stufenaufstieg (Punkte je Stufe: `module-rules.md`) steht das "+" (Bild 81) neben der Bildnisspalte, solange Attributpunkte, Fertigkeitspunkte oder eine Wahl offen sind. Ein Klick darauf öffnet das Inventar (OpenSacred character.md, `0x6E1BC0`, übernommen). Das Statistikfenster hat acht "+" bei (232, 72 + 19 i), Bild 110 (`0x6AC470`, übernommen). Eingabe `0x6A6110`, selbst gelesen:

| Liste | Klick auf "+" i | Beleg |
|---|---|---|
| Attribute, Attributpunkte frei, i bis 5 | ein Punkt auf Attribut i, Werte neu, das Leben bleibt, das höchste steigt | `0x6A6343` bis `0x6A6362`, `0x580E90` |
| Fertigkeiten, Platz belegt, Punkte frei | Grundstufe + 1, wenn sie unter der Heldenstufe liegt, sonst nichts | `0x6A63AF` bis `0x6A63E4`, `0x582400`, `0x5824A0` (höchstens 255) |
| Fertigkeiten, Platz leer oder keine Punkte, Wahl offen | Lernmodus: die Liste zeigt die Fertigkeiten zur Wahl | `0x6A63FD` |
| Lernmodus | die i-te angebotene Fertigkeit auf Grundstufe 1 in den ersten freien Platz | `0x6A640D` bis `0x6A643E`, `0x581070`, `0x581120` |

Sichtbar sind die "+" der Attribute, solange Attributpunkte warten, die der belegten Plätze, solange Fertigkeitspunkte warten, und im Lernmodus die der Angebote (`0x6AA554` bis `0x6AA594`, Listen `0x6A8DF0` und `0x6A9790`). Eine Fertigkeit an der Heldenstufe steht rot (`0xFFFF6347`, übernommen). Die Kopfleiste schaltet zwischen den Listen und beendet hier auch den Lernmodus (vermutet). Das Fenster beginnt ohne Lernmodus (`0x6A5FA0`, übernommen). Töne spielt das Original dabei keine (OpenSacred). Das Pulsieren und Funkeln des "+" fehlt.

Am Original gesehen (OpenSacred): zwei Punkte auf Stärke heben das höchste Leben der Seraphim auf Stufe 3 von 155 auf 161. Die Engine rechnet dasselbe (Test `levelup_hud`).

Nebenbei behoben: der Schließknopf des Statistikfensters ragt über dessen rechten Rand, seine Mitte nahm keine Klicks an.

## Gegenstandsvergleich im Tooltip (Karte 3346)

Modernes Extra, kein Verhalten des Originals: unter den Zeilen des Tooltips eines Gegenstands stehen die Unterschiede zu dem, was der Held in dem Platz trägt, in den der Gegenstand käme. Die Tooltip-Zeilen des Originals bleiben unverändert, der Vergleich hängt Zeilen an (`hud::item_tooltip_compared`, `hud::compare_lines` in `engine/hud/item_tip_compare.cpp`). Die Rechnung steckt in `engine/rules/item_compare.h/.cpp` ohne Fenster und Spieldaten (Eingabe `CompareItem` mit Wertesatz, Kategorie, Typ, Waffenart und Wert, Ausgabe `Comparison` mit Platz und je Wert beiden Seiten, Unterschied und Richtung).

**Einstellung.** `compare_tooltip` in `sacred.ini` (0|1, Vorgabe 1), im Launcher Reiter Graphics, Kasten Tooltips ("Item tooltips compare with the worn item"), im internen Menü Reiter Spiel (Beschriftung deutsch und englisch, Hinweis "im Original-Modus ohne Wirkung"). Im Original-Modus gilt sie nie: `rules::compare_tooltip_active(setting, original_mode)` ist die eine Stelle, die `GameShell::apply_tip_compare` in jedem Bild für Rucksack und Händler auswertet. Eine Änderung im internen Menü wirkt sofort.

**Was verglichen wird.** Genau die Werte, die der Tooltip des Gegenstands zeigt: Schaden (Spanne, mit den Faktoren des Helden und je Art abgeschnitten, wie die Zeile "Schaden" des Tooltips), Schutz (Summe der Widerstände, nur bei Gegenständen ohne Waffe, wie dort), A, D, Schaden der Arten Feuer, Magie und Gift (die physische steckt im Schaden) und die vier Widerstände einzeln. Eine Zeile gibt es nur, wenn der Wert auf einer der beiden Seiten nicht 0 ist. Die Richtung folgt dem Unterschied der Mitten der Spannen (neu minus getragen): größer grün (`0xFF30FF30`), kleiner rot (`0xFFFF4040`), gleich grau (`0xFFAFAFAF`, "="). Eine Zeile lautet "Schaden: +4 (10-14)": Unterschied, in Klammern der Wert des Getragenen; der Unterschied ist ganzzahlig und von null weg gerundet (10-11 gegen 10-10 gibt +1, die Richtung bleibt genau). Die Wörter kommen aus `global.res` wie im Tooltip (1176, 1177, 1074, 1075, 1078 + Art, `INVENTAR_RES_*`), nur die Überschrift "Compared with: <Name>" bzw. "Verglichen mit: <Name>" ist eigener Text; die Sprache ist die des internen Menüs (Windows-Oberfläche, `-menulang de|en` geht vor).

**Nur sichtbare Werte.** Die Engine kennt keinen Zustand "unbekannt" (alle Werte eines Gegenstands sind sichtbar, die Zeilen des Tooltips zeigen sie ohne Vorbehalt); so ist auch der Vergleich frei von verborgenen Werten. Bonusplätze, Setboni, Stufe und Anforderungen gehören nicht dazu (belegt durch die Liste oben, nicht aus dem Original).

**Wann nichts erscheint.** Der Gegenstand ist selbst getragen (kein Vergleich mit sich selbst), der Held darf ihn nicht benutzen (falsche Klasse oder Waffenart, wie die rote Zeile `UI_ITEM_CANTUSE` des Tooltips; eine zu niedrige Stufe zählt nicht, der Held wächst hinein), der Gegenstand hat keinen Platz (Tränke, Runen, Bücher, Klasse ohne den Platz) oder der Platz ist frei (dort gibt es nichts zu vergleichen).

**Platzwahl (eigene Festlegung).** Unter den Plätzen, die die Klasse hat und die den Gegenstand nehmen (`class_has_slot`, `slot_accepts`), gilt der erste, in dem nichts getragen wird und der nichts mitnimmt: dann gibt es keinen Vergleich. Sind alle belegt, gilt der Platz mit dem kleinsten Wert (`rules::item_worth` der Gegenstände, die er frei macht), bei Gleichstand der mit der kleineren Nummer. Ringe: vier Plätze beim Magier, der Waldelfe, der Dunkelelfe, den Vampirinnen, dem Dämon und dem Zwerg, sonst zwei. Hände: Die Engine lässt jede Waffe, die nicht Art 12 oder 14 ist, nur nach rechts, Schilder, Fackeln und Waffen der Art 12 und 14 nur nach links (`slot_accepts`), zwei Waffen in zwei Händen gibt es also nicht; die Wahl betrifft nur Ringe und Amulette. Was der Gegenstand außerdem frei macht, zählt wie bei `HeroInventory::clear_other_hand` mit: eine zweihändige Waffe rechts nimmt das Schild links mit (der Schutz des Schilds geht in den Vergleich ein, "Schutz: -9 (9)"), ein Schild links die zweihändige Waffe rechts. Abweichung: der Rechtsklick im Rucksack (`HeroInventory::slot_for`) tauscht mit dem ersten belegten Platz, der Vergleich zeigt den schwächeren, wie die Karte es verlangt; die Engine ändert den Rechtsklick nicht.

**Wo.** Rucksack (`Hud::draw_tooltip`, nur Gegenstände im Rucksack), Händlerfenster (`MerchantWindow::draw_overlay`, Waren) und der Boden: zeigt der Zeiger auf das Schild eines liegenden Gegenstands, stehen die Zeilen des Vergleichs unter dem Zeiger (`app/ground_tip.h/.cpp`, `ground_compare_lines` und `draw_ground_tip`). Das Original hat für liegende Gegenstände keinen Tooltip, darum kommen dort nur die Vergleichszeilen, ohne die Werte des Gegenstands. Gold und Questgegenstände (gehen nicht in den Rucksack) vergleicht niemand. Der Schmied zeigt keinen Vergleich.

**Tests** (`tests/test_item_compare.cpp`): `item_compare_stats` (besser, schlechter, gleich je Wertart, Faktor 1,5 des Schadens), `item_compare_rounding_and_kinds` (Rundung, Schaden je Art), `item_compare_ring_slots` (erster freier Platz, schwächerer Platz, Gleichstand, Magier mit vier Plätzen, Klasse ohne Platz), `item_compare_hand_slots` (Zweihänder nimmt die Hand mit, Schild gegen Zweihänder), `item_compare_original_mode` (nie im Original-Modus), `item_compare_setting` (Datei, Vorgabe, Fremdwerte), `item_compare_menu_row` (Zeile im internen Menü), `item_compare_script_hover` (Skriptzeile `move hud:NAME`) und `item_compare_tooltip` (mit Spieldaten: Seraphim mit der Klinge 7901 gegen Streithammer 1720 grün und Wurfdolch 1735 rot, Überschrift deutsch und englisch, getragener Gegenstand, falsche Klasse, Trank, Ringe frei und belegt). Der Boden ist nur von Hand gesehen, nicht im Test.

**Ausprobieren.** `pwsh -File tools/try.ps1 vergleich` (Zeile in `tools/try.txt`): Seraphim im Goblinlager mit zwei Ringen am Finger, einem dritten Ring, einem Streithammer und einem Wurfdolch im Rucksack, Inventar offen, Zeiger auf dem Hammer. Dazu Zeiger auf die anderen Gegenstände fahren. Bilder `docs/images/hud-vergleich-besser.png` (Streithammer 1720 gegen die Klinge: Schaden +102, A +17, D +7, Feuer +30, alle grün) und `docs/images/hud-vergleich-schlechter.png` (Wurfdolch 1735: Schaden -13, A -2, D -2, rot), beide 1280 x 720, Direct3D 9, mit `tools/shots.ps1` aus den Zeilen von `docs/images/shots.txt` aufgenommen. Das Skript der Zeile (`move hud:cell:1:0`) ist die neue Skriptzeile "move hud:NAME" (fährt die Maus auf ein Ziel der Oberfläche, ohne zu klicken).

**Offen.** Der Vergleich der Bonusplätze (Boni mit eigener Wirkung wie "+4 Waffenfertigkeit") fehlt; der Boden-Tooltip zeigt keine Werte des Gegenstands; die Überschrift folgt der Menüsprache, nicht der Sprache der Spieldaten (die Spieldaten haben eine feste Sprache).

## Lootfilter für die Namen am Boden (Karte 3348)

Eigene Ergänzung der Engine, im Original gibt es nichts Vergleichbares (dort stehen die Namen am Boden nur mit gehaltener Alt-Taste, `abweichungen.md`). Ungewollte Beute bekommt ein abgedunkeltes Schild (Alpha 40 Prozent, Kasten und Schrift) oder keines. Der Filter betrifft **nur die Anzeige des Namens**: Aufheben per Klick, Autoaufheben, die Beute und alles, was die Welt tut, kennen ihn nicht. Ein verstecktes Schild bleibt Trefferfläche (`InteractView::labels_`, der Autopilot klickt deren Mitte), und unter dem Zeiger erscheint jedes Schild in voller Stärke.

**Wo.** Reine Regeln in `engine/rules/loot_filter.{h,cpp}` (`LootFilter::decide`: Gegenstand zu `Normal`, `Dim`, `Hidden`, ohne Fenster und ohne Spieldaten), Zeichnen in `InteractView::draw_item_labels` (`app/interact_view.cpp`), Einstellungen in `engine/ui/settings.{h,cpp}`, Zeilen im internen Menü (`engine/ui/internal_menu.cpp`, Reiter Spiel), Auswahlfelder im Launcher (Reiter Controls). `GameShell::apply_loot_filter` reicht in jedem Bild Regeln, Original-Modus und gehaltene Taste weiter.

**Regeln** (`sacred.ini`; Vorgabe: aus). Ungewollt ist ein Gegenstand, wenn eine der Regeln ihn trifft:

| Schlüssel | Werte | Wirkung |
|---|---|---|
| `loot_filter` | `off`, `dim`, `hide` | Modus; `off` zeigt alles |
| `loot_min_quality` | `normal`, `magic`, `rare`, `unique`, `set` | Gegenstände unter dieser Stufe sind ungewollt, Vorgabe `magic` (das Weiße), `normal` schaltet die Regel ab |
| `loot_hide_types` | `none` oder Liste aus `weapon`, `shield`, `armour` (auch `armor`), `helmet`, `boots`, `belt`, `shoulder`, `arms`, `greaves`, `gloves`, `wings`, `ring`, `amulet`, `potion`, `book`, `rune`, `upgrade`, `other` | Typklassen nach der Kategorie (Items.pak +0x2E, `rules::cat`); `gold` ist erlaubt und ohne Wirkung |
| `loot_min_value` | ganze Zahl 0 bis 100000000 | Gegenstände unter diesem Wert (`rules::item_worth`, Bronze) sind ungewollt, 0 keine Regel |
| `loot_key` | Buchstabe außer C, F, H, I, L, M, oder `Ctrl`, `Alt` | gehaltene Taste zeigt alle Namen ungefiltert, Vorgabe `X`; Taste des internen Menüs wird ignoriert |

Kaputte Werte lassen den bisherigen Wert stehen (eine Liste mit einem unbekannten Namen wird ganz verworfen). **Nie gefiltert** werden Gold, Einzigartiges, Setteile und Gegenstände von Skripten (Quest), auch nicht abgedunkelt. Im Original-Modus (`original_mode`, `-original`) gilt der Filter nie. Im Mehrspieler ist er reine Anzeige der eigenen Seite; die Werte der Gegenstände (Flags, Bonusplätze) gehen vollständig über die Leitung (`write_item` in `engine/coop/net_world.cpp`, am Code gelesen), die Stufe eines Gegenstands vom Host rechnet der Gast also gleich. Im Mehrspieler nicht ausprobiert.

**Stufen** (eigene Festlegung, `loot_tier_of`). Die Stufe folgt der Farbe, die der Tooltip dem Namen gibt (`hud::item_name_color`, belegt in `hud_text.cpp`): Setteil (grün), Qualität 15 (Bits 16 bis 19 der Flags, Einzigartige, `LootTables` Konstruktor), 12 bis 14 (gelb, selten), 5 bis 11 (blau, magisch), sonst normal. **Abweichung vom Tooltip**: ein Gegenstand mit gefülltem Bonusplatz (`bonus_effect`) gilt mindestens als magisch. Grund (am Code und im Test `loot_filter_real_drops` belegt): der Qualitätsdurchgang des Originals ist nicht nachgebaut (`module-rules.md`), `make_item` schreibt die Qualitätsbits nie, die Beute trägt aber Bonusplätze. Ohne diese Regel wäre alles außer Einzigartigem und Sets "normal", und `loot_min_quality = magic` würde fast alles abdunkeln; der Tooltip färbt dieselben Gegenstände weiß. Im Lauf des Tests (20000 Tötungen einer Kreatur der Stufe 10) waren von der Beute ohne Gold rund drei Viertel magisch und ein Viertel normal, selten kam nicht vor. Ob die Schwellen 12 bis 14 im Original "selten" heißen, ist vermutet, nicht belegt.

**Taste.** Alt zeigt im Original die Namen am Boden und lässt Gegenstände vor Gegnern klicken (`items_first` in `GameShell`, Exe `0x626F1C`); weil Alt dort schon eine Bedeutung hat, ist die Vorgabe `X` (am Code geprüft: keine Spieltaste, `game_shell.cpp`, `hud`). `loot_key_allowed` (`ui/key_names.cpp`) nimmt Buchstaben außer den belegten (C, F, H, I, L, M), Ctrl und Alt; Alt als `loot_key` wirkt dann zusätzlich als `items_first`.

**Einstellen.** `loot_filter` und `loot_min_quality` im Launcher (Reiter Controls, rechts neben dem Aufheben) und im internen Menü (Reiter Spiel, Auswahl, deutsch und englisch beschriftet). `loot_hide_types`, `loot_min_value` und `loot_key` nur in der `sacred.ini` (der Launcher bleibt klein; `tests/test_launcher.cpp` führt sie als bewusst nur in der Datei auf). Startschalter `-loot-filter off|dim|hide` für einen Lauf (steht danach in der Datei, wenn das Menü etwas speichert, wie `-menukey`).

**Tests** (`tests/test_loot_filter.cpp`): `loot_filter_off_shows_everything`, `loot_filter_min_quality`, `loot_filter_hide_types`, `loot_filter_min_value` (je Regel einzeln), `loot_filter_exceptions` (Gold, Einzigartiges, Sets, Quest nie), `loot_filter_original_mode_and_reveal`, `loot_filter_tiers` (Schwellen des Tooltips, Bonusplatz), `loot_filter_classes`, `loot_filter_parse_names` und `loot_filter_settings(_broken_values)` (Datei lesen und schreiben, kaputte Werte), `loot_filter_key_allowed`, `loot_filter_menu_rows` (Zeilen im internen Menü) und `loot_filter_real_drops` (mit Spieldaten: Stufen echter Beute). Der Boden ist nur von Hand gesehen, nicht im Test.

**Ausprobieren.** `pwsh -File tools/try.ps1 lootfilter` (Zeile in `tools/try.txt`): 30 Kreaturen fallen im Goblinlager, danach liegt ihre Beute mit Namen am Boden, Weißes abgedunkelt; X halten zeigt alle Namen, ein Schild unter dem Zeiger leuchtet auf. Mit `hide` statt `dim` (Menü F10, Reiter Spiel, "Names of unwanted loot") verschwinden die Schilder. Bild: `docs/images/hud-lootfilter-dim.png`.

**Offen.** Keine Regel nach Klasse des Helden (Gegenstände, die er nicht tragen kann), keine nach dem Vergleich zum Getragenen (`item_compare`), keine Listen von Typnummern. Hover-Hervorhebung und Taste wirken nur im Spiel, der Autopilot und das Skript halten keine Taste. Der Boden-Tooltip des Vergleichs (Karte 3346) hängt wie bisher am Schild unter dem Zeiger, auch bei einem versteckten.

## Fenster der gemeinsamen Truhe (Karte 3349)

Modernes Extra, kein Fenster des Originals (das Original hat keine Truhe, die alle Helden teilen). Gilt nie im Original-Modus; Datei, Format, Reihenfolge der Schreibvorgänge und Grenzen stehen in `docs/module-savegame.md` "Gemeinsame Truhe aller Helden". Code: `engine/hud/shared_chest_window.h/.cpp`, Sofortmodus wie `MerchantWindow` und `SmithWindow` (erst `before_hud()`, dann `Hud::frame`, Zeichnen vor `Hud::draw`, Tooltip danach), Anschluss in `app/shared_chest_play.h/.cpp`, in `app/game_shell.cpp` nur der Aufruf von `before_hud`, die Flags `over_ui` und `click_used`, Zeichnen, Menübefehl und Schließen beim Verlassen.

**Öffnen.** Ein Objekt in der Stadt, das der Spieler als eigene Truhe öffnet, ist in der Engine nicht belegt (die Truhen der Welt sind Behälter mit Beute, `interact/chest_fill`; der zweite Behälter 0xCB der Heldenvorlagen hat noch kein Fenster, `docs/module-gamedata.md`), darum die einfachste belegbare Lösung (eigene Festlegung): Es öffnet sie die Zeile "Gemeinsame Truhe öffnen" im Reiter Spiel des internen Menüs (`MenuCommand::Kind::OpenChest`, `GameShell::apply_menu_command`). Sie öffnet nicht im Kampf (`flow::hero_in_combat`), nicht bei offenem Dialog, Händler, Schmied, Pferdefenster, Teleporterliste, Weltkarte oder Questbuch (`GameShell::other_window_open`), nicht ohne lebenden Helden und nicht, wo die Truhe nicht gilt (Original-Modus, Autopilot, Gast im Mehrspieler, Einstellung aus); in jedem Fall steht der Grund in der Statuszeile des Menüs. Beim Öffnen wird die Datei neu gelesen.

**Aufbau.** Fenster 640 x 312 oben links (`Panel::Merchant`, 1024x768-Fläche, endet über den Reitern des Rucksacks bei 352): Kopf mit Titel "Gemeinsame Truhe" bzw. "Shared chest" (Sprache des internen Menüs) und Zahl der Gegenstände, darunter das Raster 20 x 8 mit Zellen zu 32 Pixeln ab (0, 52) und dem Zellenstück 165 des Händlerfensters, Randstücke 21 und 34. Gegenstände zeigt `draw_item_picture` wie im Rucksack, blau getönt, rot, wenn der Held sie nicht benutzen darf (`HeroInventory::may_use`, wie im Händlerfenster). Der Tooltip ist der des Rucksacks samt Vergleich (`item_tooltip_compared`). Das Inventar öffnet mit dem Fenster (`Hud::set_inventory_open`) und bleibt offen; schließt der Spieler es (I, Esc), geht die Truhe zu, wie beim Händler. Die Wörter des Fensters (Titel, Meldungen) sind eigener Text in Deutsch und Englisch, nicht aus `global.res`.

**Bedienung (eigene Festlegung).** Linksklick auf einen Gegenstand im Rucksack legt ihn in die Truhe (erste freie Stelle spaltenweise); Linksklick auf einen Gegenstand der Truhe nimmt ihn in den Rucksack (erste freie Stelle); Linksklick in die Truhe mit einem Gegenstand am Zeiger legt diesen ein. Es gibt kein Ziehen in eine Zelle der Truhe, keine Tausche und keinen Rechtsklick; vorhandene Mechanik des Rucksacks bleibt (Rechtsklick legt an, Ziehen und Ablegen im Rucksack, Klick mit gehaltenem Gegenstand im Rucksack legt dort ab). Ein Klick im Rucksack gehört der Truhe nur, solange nichts am Zeiger hängt. Jeder Klick ist ein Vorgang aus `game/shared_chest_move.h`; schlägt er fehl, steht der Grund vier Sekunden im Kopf des Fensters ("Kein Platz in der Truhe", "Kein Platz im Rucksack", "Truhendatei nicht geschrieben", "Spielstand nicht geschrieben, bitte speichern") und im Log.

**Skript.** `click hud:chest:X:Y` und `move hud:chest:X:Y` (`SharedChestWindow::target`) fahren auf eine Zelle der Truhe; der Rucksack ist wie bisher `hud:cell:X:Y`.

**Belegt und vermutet.** Belegt (selbst gesehen, 09.12.2026, Direct3D 9, 1280 x 720): Das Fenster öffnet über die Menüzeile, zeigt eingelegte Gegenstände samt Bild, Tooltip und Vergleich, die Zahl im Kopf stimmt (`docs/images/hud-truhe.png`); drei Klicks legen drei Gegenstände ein, drei Klicks nehmen sie wieder heraus, jedes Mal mit einem Stand in den Plätzen des Auto-Saves (Log "Gemeinsame Truhe: einlegen: Ok"); im Original-Modus bleibt die Datei aus und die Statuszeile des Menüs nennt den Grund. Vermutet oder eigene Festlegung: Gestaltung und Größe des Fensters (kein Fenster des Originals als Vorbild), die Klickbedienung, der Ort in der Menüzeile. Getestet ohne Renderer (`tests/test_shared_chest_window.cpp`, mit Spieldaten, bei 1024 x 768 und 1920 x 1080): Klick auf den Rucksack legt ein, Klick auf die Truhe nimmt heraus, leere Zellen tun nichts, Gegenstand am Zeiger wird eingelegt, ein Klick im Rucksack mit gehaltenem Gegenstand legt dort ab, Schließen des Inventars schließt das Fenster; das Zeichnen ist nur gesehen (Bilder), nicht getestet.

**Ausprobieren.** `pwsh -File tools/try.ps1 gemeinsame-truhe` (Zeile in `tools/try.txt`): öffnet das Menü, die Truhe, legt drei Gegenstände ein und zeigt den Tooltip des Tranks; Bild `docs/images/hud-truhe.png` mit `tools/shots.ps1` aus der Zeile `hud-truhe` von `docs/images/shots.txt`.

**Offen.** Ziehen in eine bestimmte Zelle der Truhe und Sortieren; Gold in der Truhe; Tonrückmeldung; die Truhe als Objekt in der Stadt (der Behälter 0xCB und das Truhenfenster des Originals sind nicht gelesen).

## Cheats im internen Menü (#3747, #3795)

Eigene Ergänzung der Engine, im Original gibt es nichts Vergleichbares. Seit #3795 ist das Cheat-Fenster (`hud/cheat_menu`) kein eigenes Fenster mehr, sondern sind die Reiter Cheats, Teleporter und Entwickler des internen Menüs (`docs/module-ui.md` "Internes Menü"). Dateien: `engine/ui/internal_menu.*` (Zeilen, Zeichnen, Maus), `engine/flow/cheats.h` (Zustand und Befehle), `engine/flow/cheat_actions.*` (Wirkung), `engine/game/cheat_mark.*` (Marke im Spielstand), Tests `tests/test_cheats.cpp` (Wirkung an einer Sitzung) und `tests/test_internal_menu.cpp` (Zeilen und Befehle).

Wann es die Reiter gibt (am Code geprüft): nur mit dem Schalter `-cheat-menu` (Launcher, Reiter Try, Kästchen "Unlock cheats, teleporters and developer tabs"), nie im Original-Modus, nie im Autopiloten (auch nicht im Erkundungslauf mit ausdrücklichen `-cheat-*`), nie im Mehrspielerspiel. Das entscheidet `GameShell::open_window` (`cheats_.developer`) und jedes Bild (`net_->in_session()` nimmt `set_developer` zurück). Das Menü selbst öffnet die Taste `menu_key` (Vorgabe F10), Esc schließt zuerst das Menü, dann erst Portalliste und Esc-Menü. F10 kommt als `WM_SYSKEYDOWN`; `window.cpp` schluckt das folgende `SC_KEYMENU`, der Menümodus von Windows startet nicht. Im Testskript schaltet `key f10` es um.

Das Menü tut nichts am Spiel, es sammelt `MenuCommand` (`take_commands`), darunter `CheatCommand`, die `flow::apply_cheat` ausführt. Solange es offen ist, gehören ihm die Tasten (wie dem Chat: keine Hotkeys, kein Auslösen der Kunstplätze 6 bis 0 beim Tippen einer Zahl), ein Klick darüber läuft weder in die Welt noch in die Leiste, und die rechte Taste führt keine Kunst aus. Die Welt läuft weiter.

| Zeile (Reiter Cheats) | Befehl und Wirkung |
|---|---|
| Invulnerable / Unverwundbar | `Combat::set_hero_protected` (wie `-cheat-god`) |
| One hit kills | `Combat::set_cheat_kill` (wie `-cheat-kill`) |
| Enemies ignore the hero | `Combat::set_cheat_unseen`: dieselben zwei Stellen wie die Tarnung (`hero_unseen`): das Wecken beim Umsehen entfällt, wer schon kämpft, steht still. Sichtfunktionen der Skripte laufen weiter (sie treiben Quests) |
| Walk speed | Zahl 1 bis 10 (Pfeile, Mausrad, oder Ziffern tippen und Enter); `GameSession::set_hero_speed` setzt Lauf, Gang und Takt sofort (im Sattel erst beim nächsten Aufsitzen, `horses.cpp` liest den Faktor dort). Der Befehl `Speed` mit Wert setzt genau diesen Faktor, ohne Wert schaltet er 1, 2, 3, 5, 10 |
| Heal | `Combat::script_health(0, 100)` |
| Kill all in sight | `Combat::cheat_kill_in_sight`: feindliche, angreifbare Kreaturen der Ebene des Helden im geladenen Sektor, in Sichtweite 600 mal 400 und mit Sichtlinie, getötet wie ein Schlag des Helden (Erfahrung, Beute, `SetOnKill`, Todesfunktion) |
| Level up | `Combat::add_experience` mit der Erfahrung bis zur nächsten Stufe (Ereignis und Punkte wie im Spiel) |
| Learn all combat arts | `HeroArts::learn_all` (wie `-cheat-arts`); eine Aktion, kein Schalter, weil sich Künste nicht zurücknehmen lassen |
| +5 attribute / skill points | `HeroCharacter::add_points` |
| +1000 / +10000 gold | `HeroInventory::add_gold` |
| Item type number, Give the item | Typnummer wie bei `-wear` (Ziffern tippen, Enter nimmt die Zahl, Vorgabe 3015): muss in `Items.pak` liegen und tragbar sein (dieselbe Auswahl wie beim Aufheben, `Interaction::adopt_item`: Waffen, Rüstung, Ringe, Tränke, Schilde, Bücher bis Aufwertungen, Runen, keine Wegweiser), Kreaturen wie 76 und Tore wie 802 lehnt das Menü ab (`-wear` prüft das nicht); `give_item` legt in den Rucksack, bei vollem Rucksack Meldung statt Gegenstand |

Marke im Spielstand: `GameSession::cheated()` klebt. Sie wird gesetzt, sobald ein Befehl gewirkt hat (ein Befehl, der nichts tut, setzt sie nicht), außerdem beim Start mit `-cheat-kill`, `-cheat-god`, `-cheat-arts`, `-cheat-speed`, `-gold` und `-wear`. Das Öffnen des Menüs allein zählt nicht. Der Stand bekommt dann einen eigenen, freiwilligen Abschnitt `CHT1` (zwei u32: Version 1, Flags mit Bit 0 "Cheat benutzt"), angehängt von `interact::save_game` wie `HORS`. Stände ohne Cheat bleiben byte-gleich (kein Abschnitt), `kSaveVersion` bleibt 1, ältere Engines überspringen den Abschnitt. Beim Laden setzt der Abschnitt die Marke wieder, sie überlebt jedes weitere Speichern. Spätere Erfolge (#3344) lesen sie mit `game::cheat_mark_in(ByteView)` ohne die Sitzung zu laden. Im Format des Originals gibt es keine Stelle dafür; ein daraus exportierter Stand (`save/original`) trägt die Marke nicht (offen).

Die Zeilen zeigen den Zustand der Cheats (`Cheats`, über Sitzungen im Fenster der Anwendung; ein neues Spiel im selben Lauf beginnt mit den eingeschalteten Cheats und trägt die Marke). Schalten im Menü gibt einen Befehl, der Zustand folgt erst mit der Wirkung (`InternalMenu::sync_cheats` in jedem Bild).

Bei offener Weltkarte oder offenem Questbuch (beide zeichnen darüber) und bei offenem Dialogfenster gibt es kein Menü: die Taste tut dann nichts, ein offenes Menü schließt.

Geprüft (`tests/test_cheats.cpp`): jede Wirkung an einer echten Sitzung (Gold, Gegenstand 3081, Stufe, Punkte, Heilen, Tempo am laufenden Helden, Schalter), Wolf bemerkt die Heldin ohne Cheat und nicht mit "Enemies off" (kein Biss in 10 s), "Kill all in sight" tötet drei Wölfe in Sicht und lässt einen 5000 Einheiten entfernten stehen (Zählung und Erfahrung wie ein Schlag), Marke: sauberer Stand ohne Abschnitt, Stand nach Cheat mit, Laden setzt sie, Speichern behält sie, Stand ohne Abschnitt lädt sauber. Die Zeilen und ihre Befehle prüft `tests/test_internal_menu.cpp` (`internal_menu_cheat_switches`, `internal_menu_cheat_actions`, `internal_menu_item_typing`, `internal_menu_teleport_developer`); im Bild geprüft am 09.12.2026 (Reiter Cheats mit `-cheat-god`, Heilen, Tempo über die Pfeiltasten, Teleport zum Schmied).

## Abweichungen vom Original

- Keine Lebens- und Manakugel: Sacred hat kein Mana, das Leben zeigt der Ring um das Bildnis (interface.md). Die Engine folgt dem Original.
- Taste C für das Statistikfenster allein (eigene Ergänzung).
- Gehaltener Gegenstand geht beim Schließen und beim Klick in die Welt zurück in den Rucksack (bis es abgelegte Gegenstände gibt).
- Waffensätze: nur Satz 1, er hält die Hände 12 und 13.
- Gegenstandsbilder im Rucksack und in der Ausrüstung eingepasst, nicht im Maßstab des Originals.
- Kunstplätze: gewählt und bereit das kräftige Bild, sonst das blasse, während der Regeneration das graue, das sich von unten füllt (welches Bild wann ist vermutet), ohne Brennen. Belegung und Rechtsklick: `module-combat.md` "Kampfkünste im Spiel".
- Kompass ohne Sonar, ohne blinkende Nadel und nicht mit dem Weg über Verlieseingänge.
- Kein Schein unter der Maus (49 additive Kopien), kein Funkeln, kein Alarm bei niedrigem Leben (nur ein hellerer roter Teil unter einem Viertel).
- Verankerung je Gruppe an den Schirmrändern (eigene Festlegung für breite Schirme; das Original kennt nur 1024 x 768).
- Der erste freie Fertigkeitsplatz behält sein "+", solange eine Wahl offen ist. Das Original zeigt die "+" nur, solange Punkte warten oder der Lernmodus läuft (`0x6AA572` bis `0x6AA58C`): wer alle Punkte ausgegeben hat, kommt dort erst nach dem nächsten Aufstieg an seine Wahl.

## Offene Punkte

- Seiten Kampfkünste und Kombos, Waffensätze 2 bis 5 mit Tasten 1 bis 5, Kunstplätze aus `0xCA` lesen, Bearbeitungsmodus der Leiste.
- Trefferchance, Schaden der Kunst, Bonusliste; Beschreibung einer Fertigkeit oder eines Attributs unter dem Zeiger; Pulsieren des "+" nach dem Aufstieg.
- Einsammeln (Fenster fehlt). Schmiedefenster: module-smith.md.
- Gegenstände in die Welt werfen (`0x611620`), sobald das Paket interact abgelegte Gegenstände ohne Kiste anbietet (`drop_loot`).
- Wahl des Heiltranks nach fehlendem Leben, Wirkung der übrigen Tränke.
- Tooltip vollständig (Set, Bonuszeilen, Sockel, Verlangsamung), Sockelsymbole im Raster.
- Randstücke des Inventars mit den Ankern der Tabelle, dunkleres Raster wie im Original.
- Kamera beim Öffnen der Ausrüstung verschieben.
- Schein, Funkeln, Alarm, Sonar, Brennen.

## Vorschlag für `symbols.txt` (selbst gelesen, nicht eingetragen)

```
g_spell_table 0x952A38 l
g_weapon_art_table 0x94FDB0 l
```

Belegt durch eigene Lesung der Bytes (Kennung bei `+0x00`, Bilder bei `+0x30` bis `+0x38`, Inhalt oben); Namen frei gewählt. `g_ui_images 0x9ECEB0` schlägt schon `docs/module-ui.md` vor.

## Integration

Geänderte bestehende Dateien:

- `app/game_shell.cpp`: `hud::Hud` mit Bildern und Gegenstandsbildern (in `open_frontend`); Logik vor dem Laufklick (Klicks über der Oberfläche laufen nicht, gehaltene Taste wiederholt nicht), Tasten I, C, Leertaste und Esc (Esc schließt erst Fenster); gezeichnet nach der Welt und vor den Fenstern der Interaktion, Mauszeiger zuletzt (auch über dem Esc-Menü); Windows-Zeiger im Spiel ausgeblendet (`SetClassLongPtrA` mit leerem Klassenzeiger, beim Verlassen zurück); Ziele `hud:NAME` des Testskripts; `HeroItemSink` an der Interaktion; Hover der Interaktion nicht über der Oberfläche; ohne Eingabe für die Oberfläche, solange ein Dialogfenster oder der Chat offen ist.
- `engine/game/session.h/.cpp`: `GameSession::character()` (neu `HeroCharacter`, angelegt in Ladeschritt 1).
- `engine/flow/script.h/.cpp`: Tasten `i` und `c` (`ScriptFrame::key_i`, `key_c`), Ziele mit `hud:` gelten beim Lesen als bekannt.
- `engine/interact/interaction.h`: `external_sink()`; `app/interact_view.cpp`: die Zeile mit Gold und Zahl der Gegenstände nur ohne eigene Ablage.
- `progress/features.txt`: "Bottom bar (health ring, experience, arts, potion belt)" (statt "health, mana, arts", Sacred hat kein Mana), "Inventory window", "Character window", "Game mouse cursor" mit den Fällen oben.
- `README.md`: Stand, Bilder; `docs/xp-build.md`: Aufbau, Stand Meilenstein 10.

Neue Dateien: `engine/hud/*`, `engine/game/hero_inventory.*`, `engine/game/hero_character.*`, `tests/test_hud.cpp`, diese Datei, sieben Bilder `docs/images/hud-*.png`. Keine neue Bibliothek, keine Windows-API über XP SP3 hinaus (`SetClassLongPtrA` ist auf Win32 `SetClassLongA`).

Für die Pakete combat und Speichern: Leben über `HeroCharacter::set_health`, Erfahrung über `add_experience`, Kampfwerte aus `block()`; Beute über `give_item`; alles für den Spielstand über `HeroInventory::items()`, `backpack().items()`, `worn()`, `gold()` und `HeroCharacter::sheet()`.
