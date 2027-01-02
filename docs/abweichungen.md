# Abweichungen vom Original

Stand 05.12.2026, master e8f3584. Zum Durchgehen: was die Engine bewusst anders macht, was mir selbst schon als falsch oder fehlend aufgefallen ist, und was nur vermutet ist. Einzelheiten und Belege stehen in den Modul-Dokus (Spalte "Doku").

## 1. Bewusst anders (eigene Entscheidung oder Ergänzung)

Entscheidung (06.12.2026): Menü sofort klickbar, Taste C, HUD an den Rändern, Werteband in der Heldenwahl und A* bleiben, jeweils als Einstellung. Im Original-Modus (`docs/plan.md`) sind sie aus, dort wird gegen das Orakel geprüft; die Wegsuche läuft dort nach dem Verfahren der Exe.

| Was | Original | Engine | Doku |
|---|---|---|---|
| Auflösung und Oberfläche | 1024x768, im Spiel fest | freie Auflösung, Oberfläche eingepasst, wahlweise ganzzahlig mit 10-%- und 25-%-Grenze | module-gfx |
| Ränder breiter und hoher Schirme | gibt es nicht | unscharfes, abgedunkeltes Abbild in den Menüs; im Spiel schwarz | module-ui, module-gfx |
| Fenster, randlos, Alt+Enter, Mausfang | Vollbild | drei Modi, Alt+Enter wird gespeichert, Maus nur im Spiel nach Klick gefangen | module-gfx |
| HUD auf breiten Schirmen | nur 1024x768 | Gruppen an den Schirmrändern verankert | module-hud |
| Key C | combos page of the inventory | our layout: the statistics alone. The layout of the original (original mode, or `key_layout = original`) opens the combos | module-ui "Keys" |
| "+" für eine neue Fertigkeit | nur sichtbar, solange Punkte warten (`0x6AA572`) | auch ohne freie Punkte, solange eine Wahl offen ist | module-hud |
| Belegung der Kunstplätze | über die Zauberseite und F1 bis F6, im Spielstand | ebenso (F6 nur in der Belegung des Originals) und rechte Taste auf dem Platz; ein Platz lässt sich nicht leeren (leere füllt `fill_art_bar`, auch in der Nachtreihe der Vampirin, die im Original leer beginnt) | module-ui "Keys", module-hud, module-combat |
| Keys 1 to 5 | weapon sets 1 to 5 (`0x6E1BC0`) | no effect: the engine has weapon set 1 only | module-hud |
| Key N | window with the players and their connection, multiplayer only (`0x757840`) | no effect: our multiplayer has no such window, Ctrl+F11 shows the connection | module-net |
| Key T | switches a state bit of the interface (`0x757840`) whose effect is not known; the printed key list does not name it | no effect | module-ui "Keys" |
| Key left of the 1 | console of the original (`0x618090`) | no effect: the cheats are in the F10 menu | module-ui |
| Page up and down | scroll the chat (`0x618090`) | zoom in steps, also in original mode: the chat does not scroll | module-ui "Keys" |
| Taste 0 | fünfter Kunstplatz | ebenso; die eigene Zoom-Rückstellung liegt auf Pos1 | module-combat |
| Wartende Teile beim Leeren eines Sockels | gehen verloren (`0x6A27B0`) | zurück in den Rucksack | module-smith |
| Speichern mit offenem Schmiedefenster | nicht möglich | das Fenster schließt vorher, die Werkbank geht in den Rucksack | module-smith |
| Pferd im Sattel | das Pferd wird gesteuert, der Reiter sitzt auf seinem Knochen (`0x4F4770`) | der Held wird gesteuert, das Pferd folgt jedes Bild seiner Stelle | module-horses |
| Eingang, Treppe und Teleport für Reiter | Treppen und Teleporte sperrt der Schritt, der Eingang nimmt das Pferd nicht auf | alle vier Arten sperren die Zelle | module-horses |
| Pferd rufen, besteigen, absteigen | Knopf des Pferdes in der Bildnisspalte | no button: our layout has key H. In the layout of the original H is the help and the horse has no key until the player sets one; a click on it mounts, shift and a click dismount, only calling it from afar needs the key | module-horses |
| Aufsitzen und Absteigen | spielen die Bewegungen 165 und 167 | sofort | module-horses |
| Stufe eines nachgestellten Pferdes im Stall | nach den Stufen des Sektors (`0x537270`) | Stufe des Helden | module-horses |
| Spielstand des Originals mit Reiter | das Pferd mit Klasse, Stufe und Leben | ein neues Pferd der Klasse 1 und Stufe 1 unter dem Helden | module-horses, module-savegame |
| Hauptmenü | nimmt erst nach einigen Sekunden Klicks an | sofort | module-ui |
| Werteband und gesperrte Einträge in der Heldenwahl, Anzeige-Einstellungen | gibt es nicht | eigene Ergänzung | module-ui |
| Ansicht des ersten Spiels (Sacred-Look) | 2.28 zeigt nur die Addon-Ansicht | beide Ansichten; die Sacred-Heldenwahl mit sechs Felsen ist geraten (kein Bild gefunden) | module-ui |
| Kachel GUI_UW_OPTION12 | fast durchsichtig, Wasser scheint durch | Alpha gestreckt wie der Gemeinschaftsfix | module-ui |
| Heldendateien | `save/` im Spielordner | ebenso; fehlt der Ordner (ausgepacktes Setup), `__support/save/save` | module-ui |
| Rotes Kreuz der Charakterliste | fragt und löscht die Heldendatei | nur gezeigt, die Engine schreibt und löscht keine Heldendateien | module-ui |
| Waffensätze eines Helden aus der Datei | fünf Sätze | die Hände wie gespeichert, die übrigen Waffen im Rucksack | module-ui |
| Mehrspieler | Ascaron-Protokoll und Closed Net; Untermenü Local Network, Closed Internet, Open Internet | Untermenü wie im Original, alle drei Zeilen öffnen dieselbe eigene Spielsuche; eigenes UDP-Protokoll, eigener Master-Server (Test auf games.devnetik.de:26181), nicht mit dem Original kompatibel | module-net |
| Mods | keine | Mod-Ordner mit Überlagerung, NetScript-Assembler, Launcher mit Mod-Manager | module-mods, launcher |
| Wegsuche | Generationen-Verfahren der Exe | A* | module-game |
| Hintergrundmodus für Tests | gibt es nicht | minimiert, ohne Ton, nie im Vordergrund | module-gfx |
| Versionszeile unten rechts im Hauptmenü | "2.28 ASE" | "re-sacredgold" (Entscheidung 06.12.2026); im Original-Modus beim Vergleich per Maske ausgenommen | module-ui |
| Zeitgeber der Skripte | Moment aus dem Kalender mit Monaten zu 30 Tagen, über Monats- und Jahresende laufen sie falsch (OpenSacred) | vollendete Spielminuten seit dem neuen Spiel | module-script |
| Schilder liegender Gegenstände | nur mit Alt, klickbar erst, wenn sonst nichts getroffen ist | immer sichtbar, Trefferfläche mit dem Rang des Gegenstands (Gegner geht vor, außer mit Alt) | module-interact |
| Auswahl der Wegpunkte | Textliste im Fenster `DEFAULT_BUSYDLG` | dieselben Zeilen und Farben; Lage, Rahmen, Zeilenabstand und die Zeile zum Schließen (`UI_CANCEL`) sind eigene; Esc, ein Klick in die Welt und jede Bewegung schließen sie; die Insel des Netzwerkspiels fehlt | module-interact |
| Auswahl der Wegpunkte auf der Weltkarte | gibt es nicht | Einstellung `waypoint_map` (Vorgabe aus, im Original-Modus ohne Wirkung): die Weltkarte zeigt die freigeschalteten Steine der Hauptwelt, ein Klick reist; Unterwelt bleibt bei der Liste | module-interact |
| Gegenstandsvergleich im Tooltip | gibt es nicht | Einstellung `compare_tooltip` (Vorgabe an, im Original-Modus ohne Wirkung; Launcher, Reiter Graphics, und internes Menü, Reiter Spiel): unter den Zeilen des Tooltips stehen Schaden, Schutz, A, D, Schaden und Widerstände je Art als Unterschied zum Getragenen im selben Platz (besser grün, schlechter rot, gleich grau); im Rucksack, im Händlerfenster und für liegende Gegenstände (dort nur die Vergleichszeilen unter dem Zeiger) | module-hud |
| Lootfilter für die Namen am Boden | gibt es nicht | Einstellung `loot_filter` (Vorgabe aus, im Original-Modus ohne Wirkung; Launcher, Reiter Controls, und internes Menü, Reiter Spiel) mit den Regeln `loot_min_quality`, `loot_hide_types`, `loot_min_value`: ungewollte Beute trägt ein abgedunkeltes Schild (`dim`) oder keines (`hide`); Aufheben, Beute und Welt bleiben unberührt, Gold, Einzigartiges, Sets und Questgegenstände nie gefiltert; gehaltene Taste `loot_key` (Vorgabe X) zeigt alle Namen | module-hud |
| Gemeinsame Truhe aller Helden | gibt es nicht (nur die Truhe des einzelnen Helden im Spielstand) | Einstellung `shared_chest` (Vorgabe an, im Original-Modus, unter dem Autopiloten und als Gast im Mehrspieler ohne Wirkung; Launcher, Reiter Game, und internes Menü, Reiter Spiel, Zeile "Gemeinsame Truhe öffnen"): Datei `shared_chest.rsc` neben der `sacred.ini`, Raster 20 x 8, Klick legt ein oder nimmt heraus; Reihenfolge der Schreibvorgänge so, dass ein Absturz einen Gegenstand verdoppeln, aber nie verlieren kann | module-savegame |
| Tor eines Wegpunkts | Effekt `FX_STARGATE` mit Kartenbild und Wirbeln | flaches violettblaues Oval; ein Klick schickt den Helden auf das Tor, auf dem Tor öffnet er die Liste (das Verhalten der Exe beim Klick ist nicht gelesen) | module-interact |
| Questbuch | vier Reiter, Pergament und Lesezeichen gewürfelt, Stand des Logs vom Öffnen, Bild des Kompassziels, schaukelnder Gegenstand | Reiter Quests und Held (nur Hauptquest-Gegenstände), Pergament fest, immer der laufende Stand, ohne Zielbild, Gegenstand ruht | module-hud |
| Liste der Hauptquest-Gegenstände | ein Eintrag mit Schlüssel 0 sperrt jeden weiteren (`0x5D8406`) | je Typ ein Eintrag, ohne Sperre | module-interact |
| Zufall und Zeiten des Wetters | Tabelle von 256 Byte bei `0x95FA84`; ein Wurf 0 macht die Zeit unendlich (die Art bleibt für den Rest des Laufs, wie sie ist) | eigener Zufallserzeuger, Wurf 1 bis 255, nie unendlich (die Zeit ist trotzdem fast immer die kürzeste, wie im Original) | module-game "Wetter" |
| Kills until a region boss | not in the save, full again with every start of the engine (`0x425290`) | kept in the save; as in the original in the original mode | combat/region-bosses |
| Survivors of a left sector | come back with full health, the kept record has none (`0x4954C0`) | keep their wounds; full health in the original mode | module-flow |
| Schnee im Wetter | der Schnee gilt als an, solange das Flag des Regens gesetzt ist: in einem Sektor mit Schnee beginnt er nach jeder Zeit aus neu und endet nie (OpenSacred, nicht selbst nachgeprüft) | eigener Schalter "an", der Schnee endet nach seiner Zeit | module-game "Wetter" |
| Reihenfolge von Regen, Schnee, Nebel und Licht | Tropfen und Flocken werden an ihrer Stelle vom Licht gefärbt, der Nebel liegt über dem Schnee | Regen und Schnee liegen vor dem Lichtdurchgang der Welt und werden damit gefärbt, der Nebel danach mit eigener Nachtfarbe | module-game "Wetter" |
| Funken, Ringe und Rauch der Skripte | Teilchen in den Zellketten der Welt, mit Tiefe zwischen Statics und Modellen | Funken und Ringe über der fertigen Welt ohne Tiefenprüfung, der Rauch unter dem Licht | module-game "Partikel" |
| Fest eingestelltes Wetter (`-weather`, Skriptbefehl `weather`) | nur über die Konsole (`setrain`, `setfog`, `setsnow`) | Schalter über `-set -weather=<value>` | module-game "Wetter" |

## 2. Selbst als falsch oder fehlend aufgefallen

**Grundspiel, fehlt ganz**
- Speichern und Laden (Meilenstein 13), damit auch kein "Spiel laden" im Menü.
- Abwehr, ein Teil der Kampfkünste und Zauber (module-combat "Kampfkünste im Spiel"); Seite Kombos im HUD (die Seite Kampfkünste gibt es seit 21.12.2026).
- Schmied, Karte.
- Licht: Tag, Nacht, Verliese, Lampen und das Licht des Helden seit 08.12.2026 (module-game "Lichtquellen und Verliesdunkel"); die Scheine über den Lampen und Feuer aus den Skripten fehlen. Wetter (Regen, Nebel, Schnee) und die Partikel der Skripte (Varianten 1, 2, 4, 10 und die Kraftquelle der Statuen) seit 09.12.2026 (module-game "Wetter" und "Partikel"); Zauberbilder, Gewitter, Erdbeben, Schmetterlinge und Krähen fehlen.

**Sieht anders aus als im Original**
- Der Held trägt seine Ausrüstung seit 06.12.2026 (module-model), steht und läuft seit 07.12.2026 in der Haltung seiner Waffenklasse; Kreaturen und andere Spieler tragen nichts. In der Heldenwahl sind die dunklen Farben noch zu schwach.
- Schatten der Figuren seit 06.12.2026 (module-game); Kompass ohne Pins und Sonar (S6).
- Laufen (S8, module-game "Laufen gegen das Original"): Befehl ohne die Verzögerung des Welttakts, Ausweichen bei gehaltener Taste vereinfacht, Kreaturen ohne Überblenden.
- First fight (SAC-3416, 323 counted goblins, no pictures: the comparison is one of numbers): the whole time from the first to the deadly blow on a goblin of level 2 is 3.45 s in the original (99 % range 3.12 to 3.78) and 3.10 s in the engine. 0.31 s of it are changes between the four goblins around her and walks, which the duel of `combat_first_fight_vs_original` does not have; the time in the chain of blows agrees (3.14 against 3.10 s). Not compared: how she changes between several foes. In multiplayer the survival bonus of a guest goes on the damage after the resistance instead of before it, because the packet of a strike has no field for it.
- The native `s8-laufen` walk stays within 53 world units over 38.8 seconds and ends in adjacent cells. See [the trace and the ten pictures](#9-s8-walk-comparison) for the differences in cell order, timing and camera position.
- The hero can turn round a few times between two cells before he goes on, as in the original (SAC-6743). The search takes the long way round when the corner fault closes a free cell (`0x4FB025`, `0x4FB051`), and it is repeated at the first way point (`0x4F4770`, call at `0x4F6426`); nothing in the original ends such a walk or keeps the old way, `Creature_OrderWay` (`0x4F7710`) always takes the new one. Until 30.12.2026 our hero did it for ever, because a way point counted as passed when he had just reached it. The original asks for a longer step (`0x5954CD`) and gets free. Example: from 42261,256280 to 42042,255634 on the ground, test `walk_to_and_fro`, scenario `walk-to-and-fro.txt`. In the original creatures on the way change it from run to run: of five runs two arrived (after 200 and 421 frames), one was still under way when the record ended (529 frames, the first 400 of them with 28 searches between the cells 787,4774 and 787,4777), in two the game ended the walk early, the reason was not looked for. At 25 frames per second the three runs that were not ended early arrived after 111 to 123 frames.
- Die Feuerschalen auf dem Platz vor der Kapelle brennen nicht; die Figuren am Platz stehen an anderen Stellen (Bildvergleich S8, 07.12.2026).
- Bäume vor dem Helden werden nicht ausgeblendet.
- 26 Modelle mit eingebetteten Bink-Texturen (u. a. Zombies, Bürgerinnen, Bauern) erscheinen untexturiert.
- Gegenstände am Boden liegen sofort (kein Wurfbogen) und funkeln nicht; ihr Namensschild steht immer da.
- Inventar: Raster heller und Ränder härter als im Original, Gegenstandsbilder eingepasst statt im Maßstab, Bilder aus 3D-Modellen gerendert.
- Statistics window: no portrait of the foe killed last at (148, 264) to (188, 304) (`0x4345C0`), and the lines Weapon and Combat Arts lack the survival bonus (`0x6AA062`, grows with the minutes in the fight stance since the last death; 0 in the recording `s7-laden/b7.png`). To Hit and Combat Arts are there since SAC-7762. A guest in multiplayer keeps his old To Hit.
- Dialogfenster ohne Bildnis und ohne die Randbilder des Originals; Skriptmeldungen als Zeile oben statt Sprechblase.
- Optionen: Werte der Kästen werden nur gespeichert, ohne Wirkung im Spiel; kein Klickton.
- Ladebild beim neuen Spiel noch ohne Schrittnamen (S5); Bild, Balken und Zierstücke stimmen seit S1 (06.12.2026).
- Kein Schein unter der Maus, kein Funkeln, kein Alarm bei niedrigem Leben.
- Animationen werden nicht überblendet, Treffer ersetzt die laufende Bewegung.

**Verhält sich anders**
- Keine Sprachausgabe (die Namen stehen in einer Tabelle der Exe).
- Musik: Atmosphäre und Gebietsmusik wechseln wie im Original, Kampfmusik, Kampf-Jingles, Todesmusik, Fanfaren, Nacht, Friedhofsschleife und Belagerungsmusik fehlen (`module-audio.md` "Gebietsmusik").
- Der Held und die Truhe in der Kapelle stehen rund 25 Bildzeilen höher als im Original, die Welt deckt sich (`p09-kapelle`, 07.12.2026): Standhöhe auf Ebene 1 prüfen.
- Kreaturen öffnen keine Türen, kämpfen nicht gegeneinander, keine mitkämpfenden NPCs.
- Kreaturen haben Stufe 1, wenn der Sektor keine Spawnwerte liefert; Waffen der Kreaturen aus ihrer Ausrüstung fehlen.
- A thrown item lies on the ground at once, without its flight (`0x44DED0`); only the weapon of the Gladiator's 1013 flies (`combat/kampfkuenste.md`). A picked up item goes into a free matching slot as in the original (`module-hud.md` "Regeln des Inventars"), except that a crossbow goes into the right hand (the original's `0x54ACC0` names the left one). Closing the inventory puts a held item back into the backpack, in the original it stays on the pointer.
- Nur Waffensatz 1, keine Punkte verteilen.
- KI der Bürger nur Schlendern um die Heimat (keine Häuser, Tageszeiten).
- Mehrspieler: Kreaturen, Kampf und Beute laufen je Rechner, nicht beim Host.

## 3. Nur vermutet (nicht belegt, kann falsch sein)

- Reichweite zum Sprechen 100 Einheiten, Enter wählt den ersten Dialogknopf.
- Alle Kreaturen ketten Schläge in einem von vier Fällen; Wildtiere sind angreifbar.
- Stimme der Kreaturen aus Items.pak +0x24; Bodenart der Schritte (Gras draußen, Holz drinnen).
- Beute liegt 5 bis 25 Einheiten um die Leiche.
- Behälterinhalt: Kategorie, Typ und Stufe der Gegenstände.
- Takt 132 der Startklinge für alle Klassen; Bewegung der Klasse 0.
- Höhenrichtung des Bodens.
- Punktfilter überall (das Original filtert linear bei Zoom > 1,2 und für Schatten).

## 4. Noch nicht geprüft

- Hörprobe: Ton und Musik hat noch niemand angehört.
- XP-Testrechner: Filme (WMP 9 bis 11), MP3-Codec, D3D9.
- Exklusives Vollbild am echten Monitor.
- Lochstanzen des Mehrspielers an echten Routern (nur 127.0.0.1 und Test-Master).

## 5. Underworld-Quests gegen das Skript

Stand 22.12.2026, Karte SAC-3868. Lösungshilfen (sacredwiki, GRYOnline und andere) nennen Quests, die nicht abzuschließen sind oder leicht scheitern. Gelesen sind die Addon-Bäume (`bin/Addon/TYPE_NPC_*`, für alle acht Klassen und `NetScriptCamp` im Decompilat gleich) und die GOG-Exe 2.28. Das laufende Original ist nur für Remembrance gestartet (Karte SAC-5730, unten). Tests: `uw_quest_demon_lords`, `uw_quest_remembrance`, `uw_quest_start_and_gate`.

| Behauptung | Befund im Skript | Engine |
|---|---|---|
| Never Trust a Demon (7608) ist nicht abschließbar | Abschließbar. Kette 7605, 7606, 7607, 7608, jede richtet in `QIS_OnExit` die nächste ein; 7605 bekommen beim Start nur Dämonin, Dunkelelf und Vampirin. 7608 endet in `od_760801`, wenn die Gruppe 760801 (drei Lords, `res:19533` bis `res:19535`) tot ist | war falsch, seit 22.12.2026 richtig: die Lords wechselten den Ort nicht (`Attack` mit `ECS_TELEPORT`), und 7608 endete schon mit dem ersten Tod (`SetNPCState` ohne Gruppe `11`) |
| Remembrance (7622) ist nicht abschließbar | Kein Fehler im Skript. `enable_uw_nq_pirate_region` richtet sie für jede Klasse ein (aus `od_3201`, Quest 32). Das Ziel `res:179` (Typ 179, 3223,4731) ruft beim Tod `od_7622`, das gibt Hanniveko (`res:19544`) den letzten Dialog, dessen Knopf `ExitQuest` | abschließbar. Spieler berichten vom Original, dass der Tod nichts auslöst oder das Ziel fehlt. Im laufenden Original löst der Tod immer aus (unten "Remembrance im laufenden Original") |
| Pirate Treasure (9513) ist nicht abschließbar | Abschließbar, aber nur für die Dämonin eingerichtet. Die Truhe `res:19536` (5141,6047) ruft `ot_Schatzkiste9513` mit `ExitQuest` | Seit SAC-5728 abschließbar: in der Gestalt 1094 fliegt die Dämonin von der Pirateninsel zur Schatzinsel, der Eingang (2919,4752) führt durch zwei Höhlen zur Truhe (Test `daemon_flight_pirate_treasure`, [kampfkuenste.md](combat/kampfkuenste.md) "Flight of the Daemon"). Vorher fehlte der Flug, und die Truhe rief `ot_Schatzkiste9513` nicht auf, weil die Engine nur Funktionen mit `Fill` oder `Chest` im Namen ausführte |
| Das große Tor (Quest 52, "Quest 23" der Hilfen) verlangt vier Glyphen, genannt sind sieben Fundstellen | Quest 52 prüft keinen Gegenstand. Vier Schlösser (Typ 1397) erscheinen nacheinander, `schloss1_oeffnen` bis `schloss4_oeffnen`, das vierte ruft `ExitQuest` und richtet 53 ein. Glyphen gibt es acht (Typen 4939 bis 4946, `res:17819` bis `res:17826`), je eine aus den Quests 14, 15, 25, 26, 36, 37, 42 und 43. Den Hilfen fehlt die aus Quest 26. Jede dieser Quests endet mit dem Aufheben ihrer Glyphe, deshalb hat sie am Tor jeder | wie im Skript |
| Die Vernon-Quest (34) scheitert, wenn Cook oder Pigeon sterben | Nicht im Skript. 34 nennt beide nicht, in 31 bis 35 steht kein `LoseQuest`, und keiner der beiden hat in 31 bis 34 eine Todesfunktion. Cook (`res:17818`, 33) und Pigeon (`res:17816`, 31) entstehen mit `6B:1` und nehmen keinen Schaden (unten). Cook läuft in 33 als Begleiter mit und ist dann verwundbar, steht aber laut OpenSacred nach 20 s wieder auf | friedliche Figuren und Begleiter werden nicht angegriffen, die Quest kann daran nicht scheitern |

Belege an der Exe:

- `Attack` mit `67` `ECS_TELEPORT` (Kunst 1) und Ort `04`: die Zelle wird mit Vorzeichen zu `(Zelle + 0,5) * 53,6656` (`0x4A3DBB` bis `0x4A3DE3`). Eine ruhende Kreatur (Bit `0x80` von `+0x08` aus, `0x6405D0`; die Bedeutung "ruhend" ist vermutet) wird sofort versetzt, mit den Beträgen (`0x4A3E19` bis `0x4A3E75`, `Creature_Teleport`). Sonst wirkt sie den Zauber, und der nimmt bei zwei negativen Werten ebenfalls die Beträge und landet genau dort (`0x522742` bis `0x52277F`). Negative Zellen heißen also "genau dorthin, egal wie weit". Zelle -1556 wird dabei Zelle 1555.
- Eigene Vereinfachung: ein positiver Ort ist beim wirkenden Zauber durch die Reichweite begrenzt (`0x4D26B0`, Schritte ab `0x52292D`), hier landet die Kreatur genau. Das betrifft in den Addon-Bäumen nur `pos_valor_hq_11` (Quest 11).
- `SetNPCState` mit `11` trägt die Kreatur in die Gruppe ein und merkt die Nummer in `+0x249` (`0x4629D7` bis `0x4629FB`).
- `6B` über 0 setzt Bit 8 von `+0x2B7` (`0x461F8E`, `0x461F9B`). Ein Schlag überspringt dann den Lebensverlust, außer der Herr der Kreatur ist ein Spieler (`0x56F859` bis `0x56F873`). Trifft ein Held eine solche Figur ohne Dialog, ohne Skripteintrag und ohne Spieler als Herrn, geht das Bit weg (`0x56B296` bis `0x56B306`).

### Remembrance im laufenden Original

Stand 23.12.2026, GOG 2.28, nativ unter Windows (`tools/oracle/native/`, unsichtbarer Desktop, Bilder aus dem Backbuffer des Spiels). Neues Unterwelt-Spiel, Dämonin der Stufe 29 (Heldenvorlage der GOG-Installation), Bronze. Die Quest ist nicht erspielt, sondern mit den Skriptfunktionen des Spiels eingerichtet (`0x46BF40` mit `enable_uw_nq_pirate_region`, dann `btn_accept_hanniveko_7622_a`). Der Held steht per `Creature_Teleport` (`0x54D9D0`) neben dem Ziel, hat viel Leben; das Leben des Ziels wird auf 1 gesetzt und es stirbt an einem gewöhnlichen Schlag (Linksklick). Gelesen aus dem Speicher: die Funktionsliste des Skriptmanagers (`0xAACF80` +`0x358`) und der Dialog von `res:19544` (Kreatur +`0x245`). Jeder Lauf zweimal, erst von Hand, dann nach den Szenarien `7622-*.txt`.

| Lauf | Ablauf | `od_7622` | Dialog von Hanniveko danach |
|---|---|---|---|
| 1 direkt | neben das Ziel, töten | lief, Eintrag aus der Liste | `dlg_7622_hanniveko_c` |
| 2 nach Speichern und Laden | Schnellspeichern (F9) neben dem Ziel, Spiel beendet, neu gestartet, über das Hauptmenü geladen, töten | Eintrag nach dem Laden an derselben Objektkennung; lief | `dlg_7622_hanniveko_c` |
| 3 nach Verlassen und Rückkehr | neben das Ziel, 30 s an den Startpunkt (rund 3000 Zellen weg, am Ziel fällt das Flag `0x04000000` weg, vermutet: es ist inaktiv), zurück, töten | Eintrag bleibt auch in der Ferne; lief | `dlg_7622_hanniveko_c` |

Das Original verliert die Todesfunktion also in keinem der drei Fälle. Umzusetzen ist nichts.

Beobachtet: Um das Ziel stehen weitere Restless Pirates, auch mit demselben Typ 179 (in einem Lauf 2 Zellen daneben, in den geladenen Sektoren ringsum sieben weitere) und mit den Typen 180 und 181, die ähnlich aussehen. Nur eine Kreatur trägt `od_7622`. Vermutet, nicht belegt: die Berichte "der Tod löst nichts aus" stammen von Spielern, die einen der anderen getötet haben. Nicht geprüft: andere Heldenklassen und Schwierigkeiten, Zufußgehen statt Teleport, Laden eines Stands, der fern vom Ziel gespeichert wurde.

## 6. Questlog-Eigenheiten des Originals

Stand 22.12.2026, Karte SAC-3869. Lösungshilfen (CobaltBlu) nennen drei Ungereimtheiten im Questlog. Gelesen sind die acht Ancaria-Bäume (`bin/TYPE_NPC_*`, die genannten Funktionen sind in allen gleich) und die GOG-Exe 2.28. Das laufende Original wurde dafür nicht gestartet, die CobaltBlu-Seite war nicht abrufbar (403), ihre Aussagen stehen hier nach der Karte. Alle drei kommen aus den Skripten und bleiben so. Tests: `quest_log_demon_horn`, `quest_log_heart_theft`, `quest_log_shaddar_nur_goal`.

| Behauptung | Befund im Skript | Engine |
|---|---|---|
| "The Demon Horn" (Nummer 117 der Hilfe) steht nicht im Questlog | Stimmt. Eine Quest 117 gibt es nicht, die Nummer ist die der Hilfe. Das Horn (`res:18238`) gehört zu Quest 55: `NimmtDaemonenhorn` beendet 55 und betritt 56, ohne eigenen Titel. Erwähnt wird es nur in der ersten Zeile von 56 (`HQ_5_6_1_Log_Qstart`) | gleich |
| Das Questlog meldet den Diebstahl des Herzens zu früh | Stimmt. Die Zeile `HQ_7_4_1_Log_Qziel` (Quest 74) nennt schon Shareefas Verrat, `TakeHeart74` schreibt sie aber, sobald der Held das Herz nach dem Tod des Dämons vom Sockel nimmt. Shaddar zeigt sich erst danach im Thronsaal (`OMO74miesesau74`, `ShaddarKommt74`) | gleich |
| Das Goldbuch-Symbol bleibt nach Shaddar-Nur dort, statt in die Kanalisation zu wechseln | Stimmt, wenn mit dem Symbol das Ziel der Hauptquest gemeint ist (vermutet). Mit dem Element aus dem Keller zurück im Turm setzt `OMO-1tprausHQ_Finale_1` das Ziel auf 4609,2876, den Eingang der Höhle hinaus. Danach gibt Glubba das Buch, `Dialog:DlgOgreGlubba67` versetzt Shareefa und Valor ins Rebellenlager und schreibt die Logzeile, aber kein neues Ziel. In die Hauptstadt (2506,2193, der Weg in die Kanalisation) springt es erst beim Verlassen der Höhle (`OMO-1tprausHQ_6.5c`) oder durch das Portal zur Enklave (`OMO-1TeleportShaddarNur67`); wer mit einem Wegpunkt reist, behält das alte. Der Zweig von `OMO-1tprausHQ_Finale_1`, der auf Shareefa zeigen soll, läuft nie: seine Bedingung ist im ersten Zweig schon enthalten | war falsch, seit 22.12.2026 gleich: die Engine überging benannte Orte und die Questnummer (`module-interact.md` "Quests"), das Ziel blieb beim Eingang vor dem Turm |

## 7. Vampirin: Tageslicht und Formwechsel

Stand 22.12.2026, Karte SAC-3872. Hilfen und Handbuch sagen Verschiedenes über die Nachtform am Tag. Gelesen ist die GOG-Exe 2.28, Adressen und Formeln in [combat/nachtform.md](combat/nachtform.md), Test `combat_night_form`.

| Behauptung | Befund in der Exe | Engine |
|---|---|---|
| Die Nachtform verliert am Tag langsam Leben (Lösungshilfe von Matt P) | Stimmt. Im Freien und im Erdgeschoss alle 4 s ein Anteil des Lebens, nie das letzte (`0x560A16`). Im Verlies, in oberen Stockwerken, nachts und in der Dämmerung nichts | gebaut 22.12.2026, vorher fehlte der Brand |
| Vampirismus lindert den Schaden am Tag (Handbuch) | Stimmt. Der Verlust hängt am Quadrat von L / (L + S), L Stufe der Wandlung, S Fertigkeit (`0x560AD2`) | gebaut |
| Am Tag kann sie sich nicht verwandeln | Stimmt nicht. 1022 geht zu jeder Zeit, am Tag hält die Nachtform nur halb so lange (`0x5128C3`) | gleich |

## 8. Easter Eggs und Sonderausrüstung

Stand 22.12.2026, Karte SAC-3870. Lösungshilfen (Matt P auf cheatbook.de) nennen vier versteckte Dinge und vermuten, dass manche in neueren Fassungen fehlen. Gelesen sind die Skriptbäume und Tabellen der GOG-Fassung 2.28: alle vier sind noch da. Das laufende Original ist nur für Remembrance gestartet (Karte SAC-5730, unten). Tests: `easter_egg_jason`, `easter_egg_jacquaire`, `easter_egg_lightsaber`, `easter_egg_island`, `phase_shift_stops_at_walls`. Zum Anspielen: `tools/try.txt`, Zeilen `jason`, `jacquaire`, `lightsaber`, `island`.

| Fund | Befund im Skript | Engine |
|---|---|---|
| Jasons Maske und Machete bei Drakenden | `Sector55034Init` legt in jedem Baum (Haupt- und Addon-Bäume) die Hockey Mask (Typ 3268) auf Zelle 3544,2220 und die Battered Machete (Typ 1820) auf 3542,2222, offen auf den Boden und für jede Klasse. Anlegen darf beide nur der Gladiator (Klassenbits in `weapon.pak`). Das Grab "Jason of the Price" (`GRAB_187`, 4170,2334) gibt nichts davon | wie im Skript, zu Fuß erreichbar; Route `tests/playthrough/erkundung/klasse2/05_jason` (nur mit `-Explore`) |
| Jacquaire's Battle Uniform | Quest 9006 "The Unknown Warrior" (Begleiter `res:17518` bei 1419,3541) richtet 9007 "Jacquaire's Battle Uniform" ein. Vier Teile: Axt 1741 vom Dieb (`res:17524`, 2585,1827), Helm 3846 und Rüstung 3852 vom Händler (`res:17530`, 800 Gold), Schild 1217 vom Hehler (`res:17529`). Jacquaire behält sie, der Lohn ist `Gewinn 34,20,5`. Das Set "Jacquaire's Looks" (Typen 7550 bis 7553) trägt nur der Gladiator | wie im Skript, Quest 9007 im Test ab ihrer Einrichtung durchgespielt |
| Lichtschwert der Seraphim | Gefangene `res:17436` (3782,99), Wächter `res:17435`. Nur der Seraphim-Zweig von `Dialog:ziel209` ruft `undweiter209`: sie steht danach in der Wüste (3973,3370) zwischen sieben Angreifern, und `beweise209` legt ein Buch (4304) und das Magic Saber of Light (3072) hin. Andere Klassen bekommen eine Rune (`exit209`). Die übrigen Lichtschwerter (2296 bis 2304) nennt kein Skript | wie im Skript |
| Versteckte Insel bei "Silverbell" | Den Ort "Silverbell" gibt es in den Texten von 2.28 nicht, gemeint ist vermutlich Silver Creek (3120,2774). Dort liegt im Wasser eine abgetrennte Fläche (694 Zellen, x 3236 bis 3291, y 2836 bis 2869): der zweite Startplatz des Mehrspielers (`MPStart2`) mit Schmied, Händler, Kampfkunstmeister, Truhe und einem Ausgang (3248,2849), der nach 3358,2529 versetzt. Vom Ufer bei 3297,2870 sind es 849 Einheiten, Phasen reicht auf Stufe 1 schon 900 | war falsch, seit 22.12.2026 richtig: Phasen endete am Wasser |

Belege an der Exe für Phasen (Kunst 1):

- Schritte zu 10 Einheiten zum Zielpunkt, je Achse gegen 0 abgeschnitten (`0x52292D` bis `0x522A92`), höchstens so viele wie die Reichweite (`0x4D26B0`).
- Der Weg endet, wo `0x636A60` falsch ist: durch kommt, was begehbar ist (`0x636C10`), und jede Zelle mit unterem Halbbyte 2 (Wasser, Hindernis). Halbbyte 1 (Wand) und Flag 8 halten auf.
- Landeplatz ist die letzte Zelle, die für die Figur begehbar ist (`0x636DB0`).

Die Exe nimmt beim Erzeugen die Typen 1820 und 3268 von den Anforderungen an Attribute und Fertigkeiten aus (`0x5D48E3` bis `0x5D4905`, die Stufe rechnet sie bei `0x5D49AB` neu). In 2.28 stehen dort ohnehin nur Nullen, die Engine braucht die Ausnahme nicht.

## 9. S8 walk comparison

Measured on 31 December 2026 using the existing GOG 2.28 recording `oracle-native/s8-laufen` ([scenario and trace format](slice.md)) and a Windows replay of [`tools/play/s8-laufen.txt`](../tools/play/s8-laufen.txt) in original mode. The scripts use the same cursor points and button sequence, with the original's inputs placed between world ticks. The two traces are aligned at their first hero sample, then compared by simulation frame at 60 Hz. The engine writes only changes, so each omitted hero frame carries forward the last sample. Cells include the floor and are derived from the logged whole-unit positions using 53.66563 units per cell (`0x892044`, conversion at `0x6224E0`).

- The hero occupies the same cell and floor in 1,659 of 2,330 frames. The original records 87 cell visits and the engine records 111, counting return visits and collapsing consecutive samples in the same cell. The horizontal distance is 16.6 units at the median and 53.0 units at its maximum. The original stops at `(3254, 2538, 0)` and the engine at `(3254, 2539, 0)`.
- The engine first moves five frames (83 ms) earlier and reaches the ground floor four frames (67 ms) later. For the 50 shared cells visited exactly once and traced from entry to exit on both sides, the engine enters 9 frames earlier to 11 frames later and spends 21 frames fewer to 6 frames more in a cell. These timing ranges describe this run. They leave out unmatched, repeated and partially observed visits.

Each image number is the integer number of pixels per thousand that differ by more than 24 in any RGB channel at 1024 × 768. Both columns exclude the rectangle from `(440, 250)` to `(590, 450)`, with the upper bounds excluded. The native column compares the two scripted captures as drawn. Hero and camera offsets are samples at the native shot marker's elapsed frame, with camera values given as engine minus original in world-view pixels. The legacy column comes from `sacred_test <game folder> walk`. Its `walk_pictures_vs_oracle` case uses the older `s8-walk` files and renders at the recorded original camera and hero position.

| Shot | Hero gap (world units) | Camera offset (x, y) | Native (‰) | Legacy (‰) | Legacy limit (‰) |
| --- | ---: | ---: | ---: | ---: | ---: |
| `s8-e1` | 17.0 | +11, −5 | 675 | 640 | 1000 |
| `s8-e2` | 15.3 | −4, −9 | 660 | 33 | 60 |
| `s8-f1` | 19.2 | +15, −10 | 705 | 46 | 80 |
| `s8-f2` | 17.5 | +8, −11 | 690 | 20 | 50 |
| `s8-f3` | 10.2 | +7, +5 | 643 | 32 | 60 |
| `s8-g1` | 5.4 | +3, +3 | 627 | 34 | 60 |
| `s8-h1-held` | 5.0 | −6, +2 | 690 | 846 | 1000 |
| `s8-h1` | 15.0 | −16, +7 | 715 | 946 | 1000 |
| `s8-h2-run` | 21.4 | −16, +8 | 711 | 851 | 1000 |
| `s8-h2` | 53.0 | −47, +24 | 759 | 938 | 1000 |

The legacy limit of 1000 displays a result without enforcing image agreement. The legacy `s8-e1` rendering cuts away the chapel, while the façade is visible in both native captures. The four legacy `h` pictures show a haze absent from the native series. Its source is unknown. The braziers are lit only in the original where they are in view (`s8-e1` through `s8-f2`), and the novice stands in different places in `s8-f1` and the `h` pictures.

At the final click after `s8-h1`, the engine camera is 16 pixels left and 7 pixels down from the original's recorded camera. At `s8-h2` the two end positions are one cell apart and the camera offset reaches `(−47, +24)`. Applying just that measured translation drops the native difference in the patch `160 ≤ x < 800`, `120 ≤ y < 240` from 759 to 11 per mille. Raw native image scores therefore include the effect of framing. They are measurements of one route, with no new pass/fail limits.
