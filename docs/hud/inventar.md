# Inventar, Werte, Händlerfenster

Teil von [module-hud.md](../module-hud.md).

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

Statistikfenster (`hud::stats_view`, character.md "The window"): Stufe, Erfahrung, Ende der Stufe X(L), Leben, Erfahrung bis zur Stufe, A und D (abgeschnitten), Waffenschaden als Summe der Arten (gerundet), Widerstand als Summe floor(r + 0,5), Gold, sechs Attribute (blau, wenn Gegenstände sie heben), Fertigkeiten mit Stufe. Trefferchance und Schaden der gewählten Kunst: module-hud.md "Statistics window: To Hit and Combat Arts". Nicht gezeigt: Überlebensbonus (gibt es noch nicht im Spiel).

Tooltip eines Gegenstands (`hud::item_tooltip`, inventory.md §9 vereinfacht): Name in der Farbe der Qualität, falsche Klasse rot, Preis (Verkaufspreis ohne Handelsfertigkeit, `rules::item_worth` und `rules::sell_price`; belegt: Trank 125, Klinge 200, wie OpenSacred es am Original sah), Schaden mit den Faktoren des Helden bzw. Schutz, Stufe, A, D, Schaden je Art in der Farbe der Art, Anforderungen (rot, wenn nicht erfüllt), Widerstände, bei Heiltränken die Heilung in Prozent und der Hinweis auf die rechte Taste. Nicht nachgebaut: Setname, Questzeile, Verlangsamung, Bonuszeilen, Sockelzeile.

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
