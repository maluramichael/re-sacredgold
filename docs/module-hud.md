# Paket hud: Spieloberfläche, Inventar und Werte des Helden (Meilenstein 10, zweiter Teil)

Stand 05.12.2026. Paket `engine/hud/` mit dem Zustand des Helden in `engine/game/hero_inventory.*` und `engine/game/hero_character.*`, Test `tests/test_hud.cpp`. Umfang: Leiste unten wie im Original (Tag-und-Nacht-Scheibe, Kompassnadel, Schiene, Waffen- und Kunstplätze, fünf Knöpfe, Trankgürtel), Bildnisspalte mit Lebensring, Bildnis und Erfahrungsbalken, Inventar (Rucksack 20 x 8 mit Reitern), Ausrüstung mit den Plätzen je Klasse, Statistikfenster, Tooltips, Mauszeiger des Spiels, Ziehen und Ablegen, Anlegen mit den Anforderungen aus `engine/rules`, Heiltränke. Kampfkünste-Seite und Sortierknopf seit 21.12.2026 (Abschnitt "Reiter des Inventars"). Nicht enthalten: Kombo-Seite (leer), Händler, Schmied, Waffensätze 2 bis 5. Das Verteilen der Punkte beschreibt der Abschnitt "Punkte verteilen" (Karte 3717).

Weitere Abschnitte in eigenen Dateien:

- [hud/questbuch-karten.md](hud/questbuch-karten.md): "Questbuch", "Karten"
- [hud/zusatzfunktionen.md](hud/zusatzfunktionen.md): "Punkte verteilen (Karte 3717)", "Gegenstandsvergleich im Tooltip (Karte 3346)", "Lootfilter für die Namen am Boden (Karte 3348)", "Fenster der gemeinsamen Truhe (Karte 3349)", "Cheats im internen Menü (#3747, #3795)"

## Quellen und Kennzeichnung

- **OpenSacred** (`_extern/zarcsis-OpenSacred`, Apache-2.0/MIT), nur gelesen: `docs/re/interface.md` (Leiste, Bildnisspalte, Tooltip, Knöpfe, Tasten), `docs/re/inventory.md` (drei Fenster, Raster, Größen, Klicks, Ausrüstung mit Plätzen je Klasse, Anforderungen, Zeiger, Gürtel, Gold, Tooltip-Zeilen), `docs/re/character.md` (Statistikfenster), `docs/re/cursor.md` (Mauszeiger), `docs/re/equipment.md` (Hände). Die Adressen in diesem Dokument stammen von dort, wo nicht "selbst gelesen" steht.
- openheilig `formats/ui-taskbar.md` gelesen; die Lage der Leiste deckt sich mit interface.md, übernommen ist nur interface.md.
- **GOG-Exe 2.28**, selbst gelesen (Python über das PE-Abbild, Bildbasis `0x400000`, nur gelesen): 145 Einträge der Interface-Bildtabelle `0x9ECEB0` (Einträge zu `0x54` Byte; am 08.12.2026 dazu 46 für das Questbuch, am 21.12.2026 dazu 25 für die Kunstseite (Rahmen 174, Hintergründe 1487 bis 1510)), die Bilder der 19 Künste der Heldenvorlagen aus den Kunsttabellen `0x952A38` (Zauber, `0x94` Byte, Kennung `+0x00`, Bilder `+0x30`, `+0x34`, `+0x38`) und `0x94FDB0` (Waffenkünste, `0x78` Byte). Werte unverändert in `engine/hud/hud_images.cpp`.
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
| Picked up from the world (`0x558080`, SAC-6094): a usable item (`0x54ABE0`) goes straight on. A weapon only while both hands are empty, anything else into the first of the 19 slots, hands excluded (`0x43F3B0`), that takes it (`0x43EFC0`) and is empty or holds a stock piece (`Items.pak` flag `0x2000000`, `0x426550`), which is destroyed (`0x555E00`); else the backpack. So a shield always goes to the backpack. Not read: the creature flags `0x600000` in `+0x200` that switch this off. | disassembly; `HeroInventory::equip_picked`, tests `inventory_pickup_slots`, `inventory_pickup_rules`, `inventory_pickup_helmet` |
| Plätze je Klasse (Seraphim mit Flügeln, ohne Handschuhe und Beinschienen; Zwerg mit Kanone ...) | inventory.md §4 Tabelle; Test `hud_layout_clicks` prüft, dass die Tabelle der Lage und `rules::class_has_slot` dieselben Plätze haben |
| Zweihändige Waffe rechts macht die linke Hand frei (und umgekehrt) | eigene Festlegung; das Original führt die Hände über die fünf Waffensätze der Leiste (inventory.md §5) |
| A click into the world with an item on the pointer throws it down: middle of the free cell next to the hero, first the one towards the click, at his feet if all eight are closed. With a creature or object under the pointer nothing happens | `0x617683` to `0x6176CE`, `0x611620`; `hud::throw_held`, `Interaction::throw_down`, tests `hud_throw_asked` and `hud_throw_held`; the flight is missing, the item lies there at once |
| Inventar schließen mit gehaltenem Gegenstand: zurück in den Rucksack | eigene Festlegung; im Original bleibt er am Zeiger (inventory.md §1) |
| Trankgürtel: Flasche k zeigt ihre Farbe, solange ein Trank der Gürtelart k im Rucksack liegt; Klick oder Leertaste trinkt den ersten Zeile für Zeile (`0x5DA8C0`); Heiltrank nur unter vollem Leben (`rules::drink_healing`) | inventory.md §7; die Wahl des Heiltranks nach fehlendem Leben ist nicht nachgebaut (der erste wird getrunken); andere Tränke ohne Wirkung (nicht verbraucht) |
| Gold steht nur im Statistikfenster (letzte Zeile) | inventory.md §8 |

## Werte des Helden

`HeroCharacter` nimmt die Vorlage der Klasse (`Templates/Hero0*.ptx`), baut daraus mit `rules::sheet_from_template` den Bogen, legt die Gegenstände der Vorlage über ihre Objektkennungen in Ausrüstung (`0xC7` @435) und Rucksack (`0xCA`) und rechnet `rules::compute_hero_block` mit den getragenen Wertesätzen. Belegt (`hud_hero_template`): für alle acht Klassen gleich der direkten Rechnung aus `engine/rules`; die Seraphim mit Leben 119, A 28, D 26, Waffe 30-33 (29,79 bis 32,63 gerundet), Gold 0 (die Vorlage trägt 5.000, ein neues Spiel beginnt ohne, `docs/module-savegame.md`). Ablegen der Klinge senkt den Schaden auf den unbewaffneten, Anlegen bringt 32,63 zurück, das Leben bleibt. 300 Erfahrung geben Stufe 2 mit vollem Leben, einem Attributpunkt und zwei Plätzen je Seite der Leiste.

Statistikfenster (`hud::stats_view`, character.md "The window"): Stufe, Erfahrung, Ende der Stufe X(L), Leben, Erfahrung bis zur Stufe, A und D (abgeschnitten), Waffenschaden als Summe der Arten (gerundet), Widerstand als Summe floor(r + 0,5), Gold, sechs Attribute (blau, wenn Gegenstände sie heben), Fertigkeiten mit Stufe. Nicht gezeigt: Trefferchance gegen den letzten Gegner, Schaden der gewählten Kunst, Überlebensbonus (gibt es noch nicht im Spiel).

Tooltip eines Gegenstands (`hud::item_tooltip`, inventory.md §9 vereinfacht): Name in der Farbe der Qualität, falsche Klasse rot, Preis (Verkaufspreis ohne Handelsfertigkeit, `rules::item_worth` und `rules::sell_price`; belegt: Trank 125, Klinge 200, wie OpenSacred es am Original sah), Schaden mit den Faktoren des Helden bzw. Schutz, Stufe, A, D, Schaden je Art in der Farbe der Art, Anforderungen (rot, wenn nicht erfüllt), Widerstände, bei Heiltränken die Heilung in Prozent und der Hinweis auf die rechte Taste. Nicht nachgebaut: Setname, Questzeile, Verlangsamung, Bonuszeilen, Sockelzeile.

## Layout

Alle Lagen in virtuellen Pixeln der 1024 x 768-Fläche, dort deckungsgleich mit dem Original. Auf anderen Schirmen bleibt jede Gruppe an ihrem Rand (eigene Festlegung): Leiste `Anchor::Bottom`, Bildnisspalte und Statistik `Anchor::TopRight`, Rucksack `Anchor::BottomLeft`, Ausrüstung `Anchor::TopRight` (eine Spalte mit der Statistik: unten verankert schob sie sich bei Faktor 2 auf 1440 Zeilen unter die Gold-Zeile, Test `hud_layout_no_overlap`). Maßstab wie die Menüs (`fe_->ui_scale`, Einstellung `ui_scale` in `sacred.ini`).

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
| Reiter | Bild 108 über dem Fenster, Breite Text + 44, mindestens 128 | inventory.md §2; Höhe der Reiter geschätzt; klickbar seit 21.12.2026 (Karte 5569) |
| Ausrüstung | Fenster (656, 388) 256 x 256, Ornament 376 mit Alpha `0x9F`, Rahmen je Platz (146 Helm ... 164 Flügel, 1611 Kanone) an den Ecken der Tabelle in inventory.md §4; Rahmen weiß, mit gehaltenem Gegenstand grün oder rot | inventory.md §4 |
| Statistik | Fenster (656, 0) 256 x 388, Grund 376 und 380 mit `0x9FFFFFFF`, Schließen 132 bei (242, 10), Kopfleiste 1605/1604 bei (9, 49), Trennlinien `0xFFAC8A67` bei 48, 222, 263, 305, 365, Zeilen bei 24, 67/69 + 19 i, 181, 200, 222, 241, 264, 283, 306, 325, 344, 365 | character.md; Grundlinie je Zeile (Oberkante + 15) geschätzt, belegt durch das Bild des Originals (Zeilen decken sich) |
| Tooltip | Grund schwarz Alpha 0,5, Rand 21/34/55, Zeilen zu 20 Pixeln ab 4 Pixel innen, 16 Pixel vom Schirmrand; Gegenstand rechts neben seinem Rechteck, Knopftexte mittig 20 über dem Knopf | interface.md "The tooltip" |
| Mauszeiger | `MOUSE_MAIN.TGA` 64 x 64 bei Maßstab 1, Spitze am Punkt; mit gehaltenem Gegenstand dessen Bild mittig am Zeiger, ohne Pfeil | cursor.md, inventory.md §6; Windows-Zeiger im Spiel ausgeblendet |

Tasten: I öffnet und schließt Inventar, Ausrüstung und Statistik zusammen (inventory.md §1); C nur die Statistik (eigene Ergänzung, das Original hat keine Taste dafür); Esc schließt zuerst offene Fenster, erst dann öffnet es das Esc-Menü (eigene Festlegung nach der Reihenfolge des Originals für das Hilfefenster, interface.md "The help screen"); Leertaste trinkt einen Heiltrank (inventory.md §7). Der Knopf Optionen öffnet das Esc-Menü; Der Knopf Buch öffnet das Questbuch; Karte und Einsammeln melden nur, dass ihr Fenster fehlt.

## Töne der Oberfläche

`HudFrame::sounds`, gespielt in `app/game_shell.cpp` (übernommen, `sound.md` "Items, gold and levels" und "(14, 2)", dort am Original mitgeschnitten):

| Anlass | Ton |
|---|---|
| Gegenstand ins Raster oder in einen Platz gelegt | nach Kategorie (`put_sound`): Stoff 7116, Ring 7007, Trank 7019, Schild 7115, Schlüssel 7114, Buch 7107, Helm 7113, Amulett 7020, sonst Metall 7005 |
| Waffensatz nehmen oder belegen | 7005 |
| Heiltrank getrunken | 7003, 7001 oder 7008 (Original: `rand() % 3`, `0x5CAA60`), dann 7006 |
| Knopf der Leiste | 7000 |
| Inventar von Hand geöffnet | 7112 |

Aufnehmen an den Zeiger ist im Original stumm, hier ebenso. Fehlt: Ton beim vergeblichen Ablegen (7004), die übrigen Fensterseiten.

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

## Minikarte (Engine, Karte 3350)

Kein Teil des Originals: Einstellung `minimap` (Vorgabe 0, internes Menü Reiter Spiel, Launcher), nie im Original-Modus. `draw_minimap` (`engine/hud/overview_map.cpp`) zeichnet mit der Lupe der Übersichtskarte (`draw_lens`, halber Maßstab) ein Fenster 208 x 156 bei (800, 112) oben rechts unter dem Porträt: Boden aus `MINIMAP<x><y>`, Kriegsnebel, Kreaturen, Questzeichen ohne Titel, Held in der Mitte. Verdeckt, solange Übersichts- oder Weltkarte, Inventar oder Questbuch offen sind. Klicks gehen durch auf die Welt. Zoomstufen und andere Lagen gibt es nicht.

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
| `hud-bar-1920x1080.jpg` | Seraphim in der Kapelle: Leiste, Bildnis mit Lebensring und Erfahrungsbalken |
| `hud-inventory-1920x1080.jpg` | Inventar, Ausrüstung und Statistik offen, ein Trank per Klick von (0, 2) nach (6, 2) gelegt, sein Tooltip unter dem Zeiger des Spiels |
| `hud-character-1920x1080.jpg` | nur das Statistikfenster (C), Kopfleiste auf Attribute umgeschaltet |
| `hud-inventory-darkelf-1024x768.jpg` | Dunkelelf in der Auflösung des Originals mit offenem Inventar (Vergleichsbild zum Abgleich) |
| `hud-dwarf-2560x1080.jpg`, `hud-dwarf-3840x2160.jpg` | Zwerg in 21:9 und 4K, Gruppen an ihren Rändern, Tooltip des leeren Helmplatzes |
| `hud-bar-3840x2160-crop.jpg` | Ausschnitt der Leiste in 4K |
| `hud-vergleich-besser.jpg`, `hud-vergleich-schlechter.jpg` | Tooltip mit Gegenstandsvergleich (Karte 3346): Streithammer grün, Wurfdolch rot gegen die Klinge in der rechten Hand, 1280 x 720 |

## Abgleich mit Bildern des Originals (05.12.2026)

Quellen, nur angesehen, nicht im Repo: das deutsche Let's Play https://www.youtube.com/watch?v=VRN2OlSrp4s bei 3:50 (Dunkelelf auf Stufe 2 mit offenem Inventar, 960 x 720 im 1280 x 720-Bild ab Spalte 160, auf 1024 x 768 zurückgerechnet) und das Steam-Bild https://shared.akamai.steamstatic.com/store_item_assets/steam/apps/12320/0000003573.1920x1080.jpg (1024 x 768, Leiste auf Stufe 1). Engine-Bild dazu `hud-inventory-darkelf-1024x768.jpg` (Dunkelelf, Stufe 1).

| Teil | Ergebnis |
|---|---|
| Leiste | belegt: Scheibe, Gehäuse, Knöpfe, Gürtel, Waffen- und Kunstplatz mit Ringen liegen auf beiden Bildern an denselben Stellen wie in der Engine (Ausschnitte nebeneinander, auf etwa einen Pixel); das Steam-Bild zeigt wie die Engine auf Stufe 1 je einen Platz |
| Statistikfenster | belegt: Name, Stufe, Kopfleiste, Fertigkeiten, Leben, Erfahrung, A, D, Waffe, Künste, Widerstand und Gold stehen in denselben Zeilen und Spalten. Abweichung: das Original zeigt rechts von A und D "Treffer" mit der Trefferchance und das Bildnis des letzten Gegners, dazu den Schaden der Kunst; fehlt hier |
| Ausrüstung | belegt: Rahmen des Dunkelelfen an denselben Stellen (Tabelle inventory.md §4), Ornament gleich |
| Inventar | belegt: Reiter, Raster und rechter Rand an derselben Stelle. Abweichung: das Raster des Originals ist dunkler (die Welt scheint gedämpft durch), die Linien der Engine sind heller; die Kanten oben und unten sind im Original glatter (Lage der Randstücke ohne ihre Anker aus der Tabelle geschätzt) |
| Bildnis und Ring | belegt: Lage gleich |
| Sicht | Abweichung: das Original verschiebt die Kamera beim Öffnen der Ausrüstung um (100, 40) (Ereignis `0xD`, inventory.md §1), die Engine nicht |

## Abweichungen vom Original

- Keine Lebens- und Manakugel: Sacred hat kein Mana, das Leben zeigt der Ring um das Bildnis (interface.md). Die Engine folgt dem Original.
- Taste C für das Statistikfenster allein (eigene Ergänzung).
- Closing the inventory puts a held item back into the backpack; with a full backpack it stays on the pointer.
- Waffensätze: nur Satz 1, er hält die Hände 12 und 13.
- Gegenstandsbilder im Rucksack und in der Ausrüstung eingepasst, nicht im Maßstab des Originals.
- Kunstplätze: gewählt und bereit das kräftige Bild, sonst das blasse, während der Regeneration das graue, das sich von unten füllt (welches Bild wann ist vermutet), ohne Brennen. Belegung und Rechtsklick: `module-combat.md` "Kampfkünste im Spiel".
- Kompass ohne Sonar, ohne blinkende Nadel und nicht mit dem Weg über Verlieseingänge.
- Kein Schein unter der Maus (49 additive Kopien), kein Funkeln, kein Alarm bei niedrigem Leben (nur ein hellerer roter Teil unter einem Viertel).
- Verankerung je Gruppe an den Schirmrändern (eigene Festlegung für breite Schirme; das Original kennt nur 1024 x 768).
- Der erste freie Fertigkeitsplatz behält sein "+", solange eine Wahl offen ist. Das Original zeigt die "+" nur, solange Punkte warten oder der Lernmodus läuft (`0x6AA572` bis `0x6AA58C`): wer alle Punkte ausgegeben hat, kommt dort erst nach dem nächsten Aufstieg an seine Wahl.

## Offene Punkte

- Waffensätze 2 bis 5 mit Tasten 1 bis 5, Kunstplätze aus `0xCA` lesen, Bearbeitungsmodus der Leiste.
- Trefferchance, Schaden der Kunst, Bonusliste; Beschreibung einer Fertigkeit oder eines Attributs unter dem Zeiger; Pulsieren des "+" nach dem Aufstieg.
- Einsammeln (Fenster fehlt). Schmiedefenster: module-smith.md.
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

Neue Dateien: `engine/hud/*`, `engine/game/hero_inventory.*`, `engine/game/hero_character.*`, `tests/test_hud.cpp`, diese Datei, sieben Bilder `docs/images/hud-*.jpg`. Keine neue Bibliothek, keine Windows-API über XP SP3 hinaus (`SetClassLongPtrA` ist auf Win32 `SetClassLongA`).

Für die Pakete combat und Speichern: Leben über `HeroCharacter::set_health`, Erfahrung über `add_experience`, Kampfwerte aus `block()`; Beute über `give_item`; alles für den Spielstand über `HeroInventory::items()`, `backpack().items()`, `worn()`, `gold()` und `HeroCharacter::sheet()`.

## Hohe Auflösungen (15.12.2026, #4012)

Belegt: Das Original kennt im Spiel nur 1024 x 768 (`docs/plan.md`; in der Exe findet eine Suche nach den Wortpaaren 800 x 600, 1280 x 1024, 1600 x 1200 und 1920 x 1080 keine Modustabelle, die Treffer bei 1024 x 768 sind Bitmap-Köpfe von Bildpuffern). Bei großen Schirmen gibt es also kein Original-Bild; Soll ist das 1024 x 768-Bild, mit dem Faktor der Oberfläche vergrößert, ohne dass sich Fenster überdecken.

Gemessen bei 2560 x 1440 (Faktor 2, ganzzahlig) gegen die Engine bei 1024 x 768 und das Original-Bild `hud-inventory-darkelf-1024x768.jpg`: Das Inventar zeigt den Rucksack ohne dichten Grund, Rahmen oben und unten, die senkrechte Zierleiste bei x 640 (bei Faktor 2 die Bildmitte) und gestufte Randstücke oben; das ist im Original-Bild genauso. Die Schrift wird in der Zielgröße gerastert, nicht gestreckt. Behoben: die Ausrüstung hing unten rechts und schob sich bei Faktor 2 auf 1440 Zeilen (1536 virtuelle Zeilen) unter die Gold-Zeile der Statistik (Helm- und Schulterplatz verdeckt), bei 1280 x 1024 klaffte ein Spalt. Jetzt hängen Statistik und Ausrüstung beide oben rechts (Test `hud_layout_no_overlap`, neun Auflösungen).

### Eigene Oberfläche bei großen Schirmen (Karte #4012, 15.12.2026, Abweichung vom Original gewollt)

- Vorgabe `ui_scale` 1,5 (Höchstfaktor, `UiSettings::ui_scale`): bei 1920 x 1080 bleibt es beim Einpassen (1,41), ab 2560 x 1440 gilt 1,5. Die Einstellung bleibt änderbar (auto, 1x, 1,5x, 2x oder ein Wert in `sacred.ini`). `make_ui_scale` rundet im ganzzahligen Modus nicht mehr über den Höchstfaktor.
- Rahmen: Rucksack, Ausrüstung und Statistik haben rundum eine glatte Leiste (`draw_window_frame`, `draw_bar_h`, `draw_bar_v`, Bild 22 in gleichen Stücken, senkrecht um 90 Grad gedreht) und einen dunklen Grund (Alpha 0xB4) hinter den Bildern. Die versetzten Randstücke des Originals (22 bis 27, 3, 13 bis 19) und die senkrechte Zierleiste (28 bis 33) werden im Rucksack nicht mehr gezeichnet; die Statistik behält ihre Kopfleiste, die Seiten sind jetzt dieselben Leisten und gehen in die der Ausrüstung über.
- Texte in Knöpfen und Reitern: `Ui::text_fit` setzt Text in eine Breite (erst ohne zusätzliche Laufweite, dann bis 60 % kleiner, `Ui::fitted`, Test `ui_text_fit`). Reiter (`draw_tab`, Bild 108: Rucksack, Händler) setzen die Grundlinie auf die Mitte der Pille (vorher stand sie auf ihrer Unterkante und lief in die Leiste), der Rucksack-Reiter wird um den Text 44 breiter statt 24. Ebenso Knöpfe (`draw_button`, Auswahl), Pferdefenster, Ja/Nein des Händlers und das interne Menü (Reiter, Zeilen, Werte).
- Nicht geprüft: deutsche Texte im Bild (kein deutsches Spielverzeichnis hier), nur der Messtest mit langen Wörtern.

## Reiter des Inventars (21.12.2026, Karte 5569)

Die drei Reiter über dem Rucksack (Texte 1155 bis 1157) und der Sortierknopf waren gezeichnet, aber tot: Klicks gingen an die Welt. Jetzt zählen Reiter und Knopf zur Oberfläche (`over_ui`, Klick verbraucht). Code: `engine/hud/hud_pages.cpp` (Auswertung, Zeichnen), `engine/hud/arts_page.*` (Plätze, Bilder, Tag und Nacht der Vampirin), Zustand in `Hud` (`page()`, `held_art()`, `set_night_form`).

| Was | Verhalten | Beleg |
|---|---|---|
| Seite | 0 Rucksack, 1 Kampfkünste, 2 Kombos. Das Öffnen beginnt immer bei 0. Raster, seine Klicks und Tooltips gibt es nur auf Seite 0 | OpenSacred arts.md "The spells page", vermutet für den Seitenwechsel mit gehaltener Kunst (sie wird losgelassen) |
| Kunstseite | je Klasse drei Hintergründe (Bilder 1487 bis 1510, 256, 256 und 129 Pixel breit, getönt `0xAFFFFFFF`, Waldelfe `0xCFFFFFFF`) und feste Plätze 64 x 64 mit Rahmen 174; gelernte Künste kräftig, die übrigen grau | Plätze nach OpenSacred arts.md, die Bilder 174 und 1487 bis 1510 selbst an `0x9ECEB0` gelesen (Python, nur gelesen) |
| Vampirin | die ersten acht Plätze zeigen bei Tag 1022 bis 1076, bei Nacht 1023 bis 1041; Künste der falschen Tageszeit sind grau und lassen sich nicht nehmen | arts.md; die Tageszeit kommt aus `HeroArts::night_form()` |
| Linksklick | eine gelernte Kunst hängt am Zeiger (kräftiges Bild, mittig, ohne Pfeil), ein zweiter Klick lässt sie los; Linksklick auf einen Kunstplatz der Leiste legt sie dorthin (Tausch, wenn sie schon auf einem anderen liegt) und wählt den Platz | arts.md; `game::put_art_in_slot` |
| Rechtsklick | legt die Kunst in den gewählten Kunstplatz | arts.md |
| Schließen | lässt eine Kunst am Zeiger los | arts.md |
| Tooltip | Name der Kunst an der Ecke des Bilds + (70, 32); am Sortierknopf `UI_TOOLTIP_AUTOSORT`; auf der Kombo-Seite Text 9922 | arts.md, inventory.md |
| Kombos | see "Combos page and combat master" below | |
| Sortieren | `HeroInventory::sort_backpack(by_rows)`: nach Kategorie in der Reihenfolge 28, 30, 31, 8, 20, 9, 15, 14, 16, 5, 17, 18, 19, 6, 13, 21 bis 25, 29, 33, 0, 10, 11, 12, 27, 1, 26, 7, 2, 3, 4, darin große Flächen zuerst, dann zeilen- oder spaltenweise neu gelegt; passt etwas nicht, bleibt alles wie es war. Jeder Druck wechselt zwischen Zeilen (erster Druck) und Spalten, Bild 71 oder 73 | inventory.md "The sort"; die Kategorienfolge dort am Code gelesen, nicht an der Exe nachgeprüft |

Test: `hud_pages` (Klicks in fünf Auflösungen, Zeiger, Kunstplatz, Schließen, Sortieren), `hud_inventory_sort` (Reihenfolge und Füllrichtung). Testskript: `click hud:tab:N`, `hud:spot:ID`, `hud:sort`.

## Combos page and combat master (2026-12-23, card SAC-6007)

Read in the GOG exe 2.28 and OpenSacred `arts.md`, checked against the running original (`tools/oracle/native/`, master type 317 at 3258,2851). Code: `engine/hud/combos_page.cpp`, `engine/hud/master_window.*`, `engine/game/combo_master.*`, `engine/interact/master.*`. Tests `hud_combos_page` and `hud_combat_master` (`tests/test_combo_master.cpp`) click through both in 1024x768, 1920x1080, 3840x2160 and 1280x1024; `SACRED_MASTER_SHOTS=<folder>` writes pictures.

### Combos page (`0x6BFCF0` layout, `0x6BF420` input, `0x6BF6F0` draw)

- Third page of the inventory: `GUI_hero_combo1..3.tga` tinted `0xAFFFFFFF`, four controls of 64 x 64 at (32, 32), (320, 32), (32, 140), (320, 140) with the symbols `UI_COMBO1..4.TGA`, beside each a line "name: level" per step.
- Left press: the combo (also an empty one) hangs on the pointer; a left press on a slot of the bar puts it there (id `0x200 + index`), any other press lets it go. Right press: into the selected slot.
- Tooltip `UI_TOOLTIP_COMBOSYMBOL`, with the master's window open text 9937.
- Tooltip of a combo on the bar (`0x581550`, mode 3): the steps and "Regeneration: x.xs" (wait / speed), at the slot's corner - (92, 92).

### The combat master (`0x52AB70`, window `0x6D1460`)

A creature with mark 25 and without a dialogue opens the inventory on the combos page and `UI_WND_MASTER`: 640 x 336 top left, the portrait (type 317 picture 833, type 84 picture 896, else the dialogue's), title 1198, tabs `UI_MASTER_COMBO` and `UI_MASTER_LOTTO`. Closing the inventory closes it. Sounds 7110 (window) and 7000 (combos page).

**COMBO** (`0x6D26D0` input, `0x6D2DF0` draw):

- A combo from the pointer into the frame loads its steps (`0x6D2130`) and shows the arts page; the frame pressed again gives it back.
- Steps: the left button swaps the step's art with the one on the pointer, the right button empties it. While the window is open the Vampiress can take her night arts by day.
- Price (`0x6D23E0`): the number of steps that hold an art times the sum of 100 x level over the steps whose art or level changed.
- The button is lit where gold >= price, but `0x6D22A0` makes the combo only where the price is below the gold. Followed as in the original. It sets the combo (not ready), takes the gold and empties the page (sounds 7100, 7000).

**EXCHANGE** (`0x6D3C80` draw, `0x6D5760` input):

- Four slots for runes (from the pointer), a result slot, a button. Price by the number of runes: 2, 3, 4 runes cost `lotto2`, `lotto3`, `lotto4` of balance.bin (offset `0x6A4`: 100, 500, 2000).
- The button (`0x6D4520`): two runes give a random rune of every class, three one of the hero's class, four the one chosen with the arrows. The lists (`0x6D4160`) are the item types 5375 to 5782 that name an art, in order.
- The made rune waits in the result: left press to the pointer, right press into the backpack. As the window hides, the runes of the slots and the result go back into the backpack (without room: at the master's feet).

Differences: a press on a filled slot with something else than a rune on the pointer does nothing (the original loses that item). The runes are drawn as their item pictures, not as turning models.

Test script: `click hud:combo:N`, `hud:master:tab:N`, `hud:master:symbol`, `hud:master:step:N`, `hud:master:button`, `hud:master:slot:N`, `hud:master:result`, `hud:master:left`, `hud:master:right`.

