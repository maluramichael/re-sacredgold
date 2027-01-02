# Paket hud: Spieloberfläche, Inventar und Werte des Helden (Meilenstein 10, zweiter Teil)

Stand 05.12.2026. Paket `engine/hud/` mit dem Zustand des Helden in `engine/game/hero_inventory.*` und `engine/game/hero_character.*`, Test `tests/test_hud.cpp`. Umfang: Leiste unten wie im Original (Tag-und-Nacht-Scheibe, Kompassnadel, Schiene, Waffen- und Kunstplätze, fünf Knöpfe, Trankgürtel), Bildnisspalte mit Lebensring, Bildnis und Erfahrungsbalken, Inventar (Rucksack 20 x 8 mit Reitern), Ausrüstung mit den Plätzen je Klasse, Statistikfenster, Tooltips, Mauszeiger des Spiels, Ziehen und Ablegen, Anlegen mit den Anforderungen aus `engine/rules`, Heiltränke. Kampfkünste-Seite und Sortierknopf seit 21.12.2026 (Abschnitt "Reiter des Inventars"). Nicht enthalten: Kombo-Seite (leer), Händler, Schmied, Waffensätze 2 bis 5. Das Verteilen der Punkte beschreibt der Abschnitt "Punkte verteilen" (Karte 3717).

Weitere Abschnitte in eigenen Dateien:

- [hud/questbuch-karten.md](hud/questbuch-karten.md): "Questbuch", "Karten"
- [hud/zusatzfunktionen.md](hud/zusatzfunktionen.md): "Punkte verteilen (Karte 3717)", "Gegenstandsvergleich im Tooltip (Karte 3346)", "Lootfilter für die Namen am Boden (Karte 3348)", "Fenster der gemeinsamen Truhe (Karte 3349)", "Cheats im internen Menü (#3747, #3795)"
- [hud/inventar.md](hud/inventar.md): "Schnittstelle des Inventars", "Regeln des Inventars", "Werte des Helden", "Bilder der Gegenstände", "Händlerfenster", "Reiter des Inventars (21.12.2026, Karte 5569)", "Combos page and combat master (2026-12-23, card SAC-6007)"
- [hud/layout.md](hud/layout.md): "Layout", "Töne der Oberfläche", "Minikarte (Engine, Karte 3350)", "Hohe Auflösungen (15.12.2026, #4012)"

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
| Statistikfenster | belegt: Name, Stufe, Kopfleiste, Fertigkeiten, Leben, Erfahrung, A, D, Waffe, Künste, Widerstand und Gold stehen in denselben Zeilen und Spalten. "To Hit" and the damage of the combat art since 30.12.2026, see "Statistics window: To Hit and Combat Arts" |
| Ausrüstung | belegt: Rahmen des Dunkelelfen an denselben Stellen (Tabelle inventory.md §4), Ornament gleich |
| Inventar | belegt: Reiter, Raster und rechter Rand an derselben Stelle. Abweichung: das Raster des Originals ist dunkler (die Welt scheint gedämpft durch), die Linien der Engine sind heller; die Kanten oben und unten sind im Original glatter (Lage der Randstücke ohne ihre Anker aus der Tabelle geschätzt) |
| Bildnis und Ring | belegt: Lage gleich |
| View | proven since 2027-01-02: the view stands 200 right of and 80 below the hero while the windows are open, as in the original, see "The view beside the inventory" |

## Statistics window: To Hit and Combat Arts

Read in the exe on 2026-12-30 (draw `0x6A9F20`), compared with the recording `s7-laden/b7.png` (`hud_stats_inventory_vs_oracle`). Every row is there also with the value 0: "To Hit 0%", "0-0", the skill points "0" beside the header.

- **To Hit** (text 1117 at y 264, the value `%d%%` below it at y 283): the hero's chance `A / (A + D)` against the foe he **killed last**, at most 100 and cut (`0x424000`, curve `0x43EEE0`). `D` is the foe's defence at its death (`0x56AA90`: with the share of the difficulty, the factor of a boss or champion), cut to a whole number. The record of a kill is made by `0x424250`, for the kills of the hero and of his followers; the latest of the 16 records of the statistics at `+0x30A4` counts (`0x424700`), its `D` stands at `+0x1E`. Before the first kill the window shows 0 %. The chance uses the hero's `A` of now, so it rises with him.
- Evidence: the save `GAME00-kampf.PAK` of the original (section `0x9B`, the records come first) holds the thief 313 with `D` 12 and the chance 70 that the original worked out itself: 28 / (28 + 12) (`hud_stats_to_hit`). The engine keeps the foe in `HeroCharacter::last_foe`, reads it from saves of the original and stores it in its own (section `LFOE`).
- **Combat Arts** (text 1089, y 325, `0x6A6550`, engine `game/shown_damage.cpp`): the damage of the art in the selected slot at its level with the items' bonus. A weapon art: the ends of the weapon times the factor of the art, plus 0.5 for each kind, the sum plus 0.5, cut; a spell: its kinds times the factor of the spells, cut. `-` for zero is in the code but never shows, because 0.5 is added before the test: without an art the line reads `0-0`, with an art that deals no damage `2-2`. The Seraphim's 1071 at level 1 gives 26-28 as in the recording.
- **Weapon** (y 306, `0x563FD0`, `0x6AB5A0`): with two weapons, or with the fixed weapon of the Dark Elf, the Daemon or the Vampiress in the right hand (class 0), half the damage; each kind is rounded by itself, then summed. The Dark Elf begins with 11-19 (`hud_stats_damages`).
- The icons of the kinds (`0x6A7140`) begin with the physical one at x 154 and go left.
- `Gold`: centred by the width of `%s %8d` (`0x9E0470`), drawn with one space.
- Not built: the portrait of the last foe and the survival bonus in both damage lines ([abweichungen.md](abweichungen.md)). In multiplayer a guest's To Hit does not follow his kills, the host does not say who killed.

## The view beside the inventory

Read in the exe on 2027-01-02, engine `engine/game/camera.h`, used in `GameShell::follow_camera`.

- **Rule.** The equipment window sends the engine the event `0xD` when its shown bit has changed (`0x6B6690`, the last state at `0x17EA064`): **(100, 40)** when it opens, **(0, -30)** when it closes. No other place in the exe sends this event. Every window that brings the equipment with it (trader, smith, master, chest) therefore moves the view too. The event sets the offset of the world view (`0x619309` calls `0x6250B0`, fields `+0x24`, `+0x28`).
- **Glide.** In every frame the view goes half the way to the hero (`0x610380`), then the offset times the zoom is added (`0x624FC0`). So it glides and comes to rest at **twice the offset**: open 200 to the right and 80 down (the hero stands at 312, 304 of 1024 x 768), closed again **60 up** (his feet 60 lines below the middle). One pixel stays on the side the view came from.
- **Until a load.** The offset of the closed window stays for the rest of the session. Loading makes a new view without one (`0x61B8A5`).
- Evidence: `scene_loaded_original_vs_oracle` compares with the recordings `s7-laden`: window open (`b7`) the chapel wall differs in 1 of 1000 pixels; after closing (`a6`, `b5`) the whole picture differs in 10 and 14 of 1000, without the rule 660 and 700. Cases without recordings: `camera_*` in `tests/test_camera.cpp`, among them the click beside the open windows.
- **Statistics window alone** (key C, our own addition): no shift, because the equipment window is not open.
- **Own choice outside the original mode:** the hero comes to rest at the same place beside the open windows, scaled with the interface, at the same pace for every frame rate. When the window closes the view goes back to where it was: our camera looks at the body of the hero, which already puts his feet 86 pixels below the middle, so the 60 lines are not added.

## Collect

The bar button and A start one order. After each pickup the hero searches again, from the current cell out to square ring 19 (state 12, `0x4EC560`). The engine uses the current floor and breaks ties within a ring by object order. A new movement order cancels collection.

`PICKUPAUTO` (`0x81A4E0`, filter at `0x4EC330`) selects all items (0), selected loot (1), or gold (2). Quest items and active collection objectives bypass the filter. Mode 1 includes gold, runes, types 3999, 5058 and 5137 through 5141. Other potions stay on the ground. Gear qualifies by either quality or sockets.

| Hero level | Minimum quality | Socket alternative |
| --- | --- | --- |
| 1 to 9 | 7 | First socket |
| 10 to 24 | 10 | First two sockets |
| 25 to 34 | 12 | Both, at least one silver or better |
| 35 and up | 13 | First three, at least one of the first two gold |

The search checks backpack space before walking (`0x4EC9E5`). A failed individual pickup triggers sound event (8, 3) at `0x559092`. The hero has eleven CANTCARRYMORE lines per class (`0x680FE2`). The engine plays one when the search runs out of fitting items. This timing is an assumption. Test: `hud_collect` with game data.

## Abweichungen vom Original

- Keine Lebens- und Manakugel: Sacred hat kein Mana, das Leben zeigt der Ring um das Bildnis (interface.md). Die Engine folgt dem Original.
- Taste C für das Statistikfenster allein (eigene Ergänzung; in der Belegung des Originals öffnet C die Kombos, `module-ui.md` "Keys").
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
- Bonusliste; Beschreibung einer Fertigkeit oder eines Attributs unter dem Zeiger; Pulsieren des "+" nach dem Aufstieg.
- Tooltip vollständig (Set, Bonuszeilen, Sockel, Verlangsamung), Sockelsymbole im Raster.
- Randstücke des Inventars mit den Ankern der Tabelle, dunkleres Raster wie im Original.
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
