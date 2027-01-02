# Durchspielen: der Autopilot

Stand 23.12.2026, Karten 3543, 3592, 3601, 3602, 3605, 3607, 3611, 3612, 3613, 3706 und 6023. Der Autopilot spielt den Slice vom Programmstart an in einem Lauf, nur mit dem, was ein Spieler hat (re-playbook Handbuch Abschnitte 30 und 31). Er liest den Spielzustand und die gezeichneten Rahmen, um Ziele zu finden, und gibt ausschließlich Maus und Tasten zurück: dieselben Eingaben, die auch ein Testskript liefert, ohne dessen Spielbefehle (`tp`, `spawn`, `attack`, `walk`, `save`, `load`). Weg und Quellen: `docs/loesungsweg.md`.

## Aufruf

```
uv run --no-project python -I tools/autopilot.py [--build] [--if-data] [--to <section>] [--from <section>] [--out <folder>] [--png <folder>] [--timeout <seconds>] [--seed <n>] [--class <n>] [--explore] [--record <folder>] [--tempo <n>] [--bin <folder>]
sacred.exe -autopilot [-data <spiel>] [-routes <ordner>] [-autopilot-out <ordner>] [-autopilot-seed <n>] [-autopilot-class <n>]
```

Die Abkürzungen der Engine (`-tp`, `-load`, `-class`, `-script`, `-host`, `-join`) lehnt er ab.

Kopflos: Fenster im Hintergrundmodus, kein Ton, feste Schritte von 1/60 s, gezeichnet wird jedes 30. Bild und jedes, auf dem er hinsieht. Der ganze Lauf dauert auf dem Arbeitsrechner gut 15 Minuten (900 s am 09.12.2026 bis `24_kanalisation`, nach dem Rebase auf den Stand vom Abend wiederholt mit denselben Prüfsummen und Hilfen; 1.001 s bei Last nebenher; 876 s bis `23_braverock`, 636 s bis `22_khorad_nur`, bis `17_wilburs_tod` 245 s). Original-Modus (1024x768, Wegsuche der Exe), Vorgaben statt `sacred.ini`, eigener Ordner für Spielstände (`.local/autopilot/save`), keine Spielstände des Originals.

Repeatable (SAC-5839): the same build and the same seed give the same checksum in every section, on a busy machine too. Nothing the autopilot or the creatures react to may hang on the clock: the loading screen does one step a frame instead of 12 ms of work (`flow::load_another_step`; it used to last 5 or 6 frames after `06_speichern`, which moved every later decision by a frame), and the scene loads the sectors of the view itself instead of waiting for the thread (`WorldScene::load_sectors_at_once`, `SessionConfig::sync_sectors`). To look for such a difference, compare the reports of two runs and delay the suspect on purpose; waiting for it to happen by chance takes far longer.

Ausgaben unter `.local/autopilot/` (Schaufenster: `.local/showcase/`): `autopilot.txt` (Bericht), `sacred.log`, `shots/` (Bilder der Wegmarken). Exitcode 0 durch, 2 Hänger, 3 an einer vermerkten Lücke beendet, 4 eine vermerkte Lücke ist geschlossen (Zeile `gap` entfernen). Bei einem Hänger stehen Lage, Fenster, Quests mit Ziel, Figuren in der Nähe und Besitz im Bericht, dazu `shots/haenger.bmp`.

Läuft als Testfall `autopilot_playthrough` in `sacred_test` (so in `tools/build.py`; nicht unter ASan und Debug-Heap) und im Pre-Push (`tools/autopilot.py --build --if-data`). Ohne Spieldaten, also in der CI, wird er übersprungen; die Fälle `autopilot_routes_only_player_commands`, `autopilot_ends`, `autopilot_leaves_the_game_menu`, `autopilot_await_movie_counts_the_step_before`, `autopilot_gate_taken_early`, `autopilot_showcase_window` und `autopilot_showcase_speed` laufen auch dort.

**How long the gate takes (SAC-6073, 24.12.2026):** the run to `28_luft` took 42 minutes of frames before (and did not finish within 50 minutes with other work on the machine), now 14 to 16 minutes with the machine at full load from other sessions. All 28 section checksums are the same as before. What it cost: `std::hypot` of the XP runtime for every creature and frame, a creature index rebuilt with one allocation per creature and frame, sector, door, animation and bone lookups repeated cell by cell, and shading for pictures nobody sees. When the gate gets slow again, sample the running exe instead of guessing: all of this was visible in one profile. The hook also skips the run when only files changed that reach neither `sacred.exe` nor the routes, and builds only `sacred.exe` for it (`tools/build.py --app-only`).

**Where the long part runs (SAC-6023):** the pre-push gate and the test case stop after `28_luft`, so a push does not get longer with every new section. The whole way (`29_feuer` onwards) is opt-in: `uv run --no-project python -I tools/autopilot.py --build` (without `--if-data`), or `SACRED_PLAY_ALL=1` for the gate and for `sacred_test`. Run it after changes to combat, scripts, movement or the routes of those sections; CI has no game data and runs neither.

**Run once per state:** the test case is in `tests/test_playthrough.cpp`, which `tests/CMakeLists.txt` links last, so a failure of any other case is printed before the nine minutes of the playthrough. A passed full run of `tools/build.py` notes its git tree in `.local/autopilot-passed.txt`, as a passed `tools/autopilot.py --build` does; the pre-push gate then skips that state instead of playing the same run again (the reports of both runs were byte for byte the same). This needs a committed, clean state when the run starts: commit first, then run `tools/build.py`. A run on uncommitted work notes nothing, and after the commit the gate plays the whole run again. Beside the tree the note holds `inputs()`: the game data, the CMake cache, compiler and fetched sources of the build folder, `sacred.ini` beside the program, the variables the game reads and the work tree. The gate plays again when one of them changed. A run is not noted when any of that, or a tracked file or source folder (`newest_write()`, by change time), changed while it ran; `tools/test_stamp.py` tests both on a git folder of its own. Both stop at `GATE_END` in `tools/autopilot.py`: `tools/build.py` hands it to the case as `SACRED_PLAY_TO`.

## Weite Wege

Einstieg mittendrin: jeder Lauf legt am Anfang jedes Abschnitts einen Stand nach `<Ausgabe>/snap/<Abschnitt>/GAME08.RSG`; `tools/autopilot.py --from <Abschnitt>` lädt ihn und beginnt dort (Schalter `-autopilot-from`). Der Stand trägt Held, Ausrüstung und Quests, ein Beweislauf bleibt nur der volle.

`buy <n> [cx cy [cx cy]]` sells the loot to the merchant and buys healing potions until `n` are in the backpack or gold, room or stock run out (tab and right click like a player, #3874). Without an open trade window he walks to the merchant nearest to the place (without a place: nearest to him) and speaks to him; if he gets no answer he goes on without shopping. When somebody attacks him there, the window closes, he defends himself and starts again. A merchant only fills up his shelf while fewer than eight potions stand on the page (0x6DA110), so on an empty shelf he opens the shop again, up to thirty times. Six in ten of the new potions heal, the others jam the shelf after a while. With two places he goes to and fro between two merchants: one he has not just been to lays out a new shelf, which never runs dry (3374,2541 and 3423,2550 in Mascarell, 49 cells apart). Every healing potion restores all his health and costs the same, 585 gold at Bronze. Potions that do not heal he sells only while the merchant still gets new ones afterwards; he throws the rest away, on ground that no door or chest covers.

`march <cx> <cy> [r]` und `march <Name> [r]` planen den Weg über die ganze Karte (`engine/flow/autopilot_march.cpp`, A* auf Zellen mit Stockwerken, Aufschlag neben Hindernissen) und klicken ihn dann ab wie `walk` (Karte 3706). Die Planung liest eigene Sektoren aus den Spieldaten, lädt also in der Sitzung nichts, und fragt dieselben Auslöser der Skripte ab wie das Spiel. Türen, die ein Klick öffnet, plant er ein und klickt sie auf dem Weg an. Bleibt er hängen, plant er neu und meidet die Stelle. Gibt es keinen Weg, stehen die Zellen um das Ziel im Bericht. Ein Teleporter oder Verlieseingang verbindet für `march` nichts: dafür bleibt `gate` (auch mit dem Namen des Objekts); `gate` endet auch, wenn der Held von einem Bild zum nächsten um mehr als 30 Zellen springt (der Teleport, Zielstelle `0 0`, wenn sie nicht bekannt ist; `24_kanalisation` nutzt es). `march <Name> <r> floor` verlangt zusätzlich das Stockwerk der Figur (Karte 3706, Vampirin: die Novizin steht eine Treppe tiefer), ohne `floor` zählt nur der Abstand in Zellen.

`gate <cx> <cy> <zx> <zy>` has to step onto the cell itself, because a trigger area can be a single cell (the compass at 513,4386 in `24_kanalisation`, SAC-5930). From four cells away the autopilot therefore looks for a pixel whose click picks exactly this cell (`engine/flow/autopilot_aim.cpp`), then for a cell behind it whose way leads over the gate, and only every fourth time does it click the usual way (a click within one cell of the goal, shifted sideways when he is stuck). The usual click alone never got there once he had been stuck: the sideways shift of 48 by 24 pixels is exactly one cell, so he swung between 513,4385 and 512,4386. If he already stands on the cell, he first walks off, because an area only fires when he walks in. Test `autopilot_gate_reaches_one_cell` starts from every cell up to three away.

When he stands on one cell for about ten seconds during a `gate`, he goes back eight cells the way he came and walks in again (`GateRetreat`, SAC-6297). Near a cave entrance `treppe.bin` sends every click to one stored cell, so once he stands on that cell no click there moves him. Test `autopilot_gate_walks_in_again`.

A jump of more than 30 cells between two looks counts as the teleport of a `gate`. Until SAC-7759 the step compared with the cell where it had last run itself, and it does not run while he fights: in `26_bibliothek` (Seraphim, seed 2) the foes drew him from 5566,2266 to 5606,2268, the step counted as done, and the next `gate` hung until the time limit. A gate he goes through and back in the same fight does not count either (`42_turm`, seed 1). Test `autopilot_fight_is_no_teleport`.

`await movie` also counts a film that began in the step before: the film of the second act in `17_wilburs_tod` can start and be skipped while `touch res:18103` still runs. A film older than that does not count. Test `autopilot_await_movie_counts_the_step_before`.

`area <cx> <cy>` klickt einmal auf den Bildpunkt der Zelle, wo eine Klickfläche eines Skripts (`MouseEvent`) liegt, auch auf gesperrten Zellen (Luft-Element in `28_luft`, Karte 3988); `expect area <cx> <cy> gone` prüft danach, dass die Fläche ausgelöst ist. `28_luft` läuft damit im Erkundungslauf durch (644 s ab dem Stand von `28_luft`, 0 Hilfen). An enemy under that point is attacked first.

Klicks auf Beute, Figuren und Gegner setzt er nie auf die Leiste oder das Bildnis (`Hud::over_bar`): dort nimmt die Oberfläche den Klick. Beute 8812 lag unter dem Knopf Optionen, der Klick bei 437,734 öffnete das Spielmenü, und `march res:18200 6` wartete darin stumm bei voller Last (SAC-5822, Startwert 4; das sah aus wie eine hängende Wegplanung). Steht ein Menü über dem Spiel, während ein Schritt das Spiel braucht, meldet er das jetzt mit dem letzten Klick und schließt es mit Esc, nach fünf Versuchen endet der Lauf als Hänger (`Autopilot::leave_menu`). Die Wegplanung selbst hat eine Grenze von 6 Millionen Zellen; ein unerreichbares Ziel kostet auf dem Mac rund 13 s für die 3,8 Millionen erreichbaren Zellen der Karte.

What the runs over seeds 1 to 8 needed besides that (SAC-6293):

- `hunt x y r <Name>`: the named creature is sought wherever it is, and the hunt does not end while it lives. When he gets nowhere with it (300 clicks without a wound, no way, a closed door), he tries each free cell beside it once; if no blow lands from there either, the run stops in this step (exit code 2) with a line that names the creature, its type, its health and its cell (`engine/flow/autopilot_hunt.cpp`, SAC-7759). Before, such a hunt ended as if done, and the run stopped sections later. A creature without a name is still left behind. Whoever he attacked and who walks up to 20 cells past the radius is finished too. A foe he does not get closer to (a closed door between them) is given up. `hunt x y r !<Name>` leaves that one alone: in `44_vilya` Shaddar could fall together with the priests, and the end film ran before the steps that wait for it (SAC-6294, seed 7).
- A `hunt` waits while a foe is turned by Conversion (art 19): it is on the hero's side for a while and cannot be attacked, then it is a foe again. With a name that holds wherever the creature is, without one for a turned foe within the radius, both for at most 120 s of game time. Before, an unnamed `hunt` ended there and the foe lived: the gate keeper `res:17500` in `22_khorad_nur` kept his key (Seraphim, seed 3 on 4ba3a06, SAC-6744), DeMordrey in `38_hohenmut` stood with 2545 health and the demon in `41_herz` died only after the click on the plinth, so the heart stayed there (Dark Elf, seed 1, SAC-6295). Test `autopilot_hunt_waits_for_a_turned_foe`.
- `loot` goes back for a thing whose pickup runs a script (a key, a rune) up to twice its radius, after the rest (the fire dragon's rune in `29_feuer`, seed 8).
- A thing he may pick up during a fight is no target for `march`: in `19_wasser` he took the water bottle `res:18261` right after the hunt, and the step that looked for it by name found nothing (Seraphim, seed 1, SAC-3416). The route names the place instead.
- `march` takes the last `gate` again when a fight put him back through it and there is no way from where he stands (cave 6.5a in `42_turm`, seed 5).
- A portal can take him before the route gets to its `gate`: the click on the plinth in `41_herz` walks him to 6051,2515, beside the portal that opens when he takes the heart (Dwarf, seed 2, SAC-6342). No portal leads back from 2348,1943, so the `hunt` that was still to come held him in the palace until the time limit. When a teleport puts him where the next `gate` of the section leads he goes on behind that `gate`. With a portal back beside him he does so only when nothing but `march`, `walk`, `wait` or `shot` was left before it (SAC-6297). Only `hunt`, `march`, `walk`, `area`, `wait` and `shot` are left out this way, never a check (`gate_taken_early`, `engine/flow/autopilot_gates.cpp`).
- A click on a foe beside the picture does nothing. While no point of him is in the picture the autopilot walks towards him instead (`Autopilot::attack_click`, SAC-7759). Before, it clicked there 30 times and then at the left edge, and where that point had no ground the hero never took a step: on a99d812 the Vampiress (seed 1) stood at 6290,1432, Shaddar at 6283,1436 with his figure at x = -28, 293 clicks went there, and the hunt in `44_vilya` gave him up at 4418 of 4418 health. Her reach and his size have nothing to do with it: the first art and the first blow that reached him took 184 and 207. Test `autopilot_hunt_walks_to_a_foe_beside_the_picture`.
- A `hunt` whose hero runs for 60 s without reaching the foe sends him aside for 3 s and tries another side; after four such tries he leaves the foe (`Autopilot::watch_blow`, test `autopilot_hunt_ends_a_run_to_and_fro`, SAC-7761). Before, only a hero who stood on exactly the same spot counted as stuck, and one who swung between two cells ran until the time limit.

## Erkundungslauf

`--explore` fährt mit Cheats (ein Treffer tötet, Tempo 3x) und zusätzlich die Abschnitte unter `tests/playthrough/erkundung/`. Er beweist nichts, zeigt aber, ob Skripte und Wege tragen. Am 09.12.2026 lief er durch alle Abschnitte bis `26_bibliothek` (rund 450 s, Quest 50 offen am Eingang der Bibliothek der Ahnen; davor `25_klosterfeste`, Quest 59 endet bei der Oberin). Die Hänger auf dem Weg dorthin (Karte 3706) hatten drei Ursachen im Autopiloten, nicht in der Engine: erstens hielt `Autopilot::interrupt` bei einer Kunst, die noch zum Gegner "geht" (`arts().busy()` statt `playing()`), alle Klicks an, sobald ein Gegner in der Nähe war, den er nicht erreicht (Stillstand bei 2426,3853, über 100 Hilfen); dagegen hilft der Wechsel auf `playing()` vom selben Tag (Commit eb61766; `busy()` schließt das Herangehen ein, `engine/game/arts.h`). Das ist die vermutete Ursache, nicht belegt: der Stand vor dem Wechsel wurde nicht neu gefahren, und `busy()` allein in `interrupt` lässt den Lauf bis `18_lindwurmpass` ebenfalls durchlaufen (gleiche Prüfsumme a700e71e, 148 s): die Lage bei 2426,3853 hängt also vom Verlauf des Zufalls ab. Im Erkundungslauf (Cheats) braucht er jetzt bis `23_braverock` vier Hilfen. Zweitens blieb das Inventar, das er selbst zum Anlegen geöffnet hatte, offen, wenn dann ein Gegner kam: es deckt die Welt zu, und seine Klicks auf den Gegner trafen das Fenster (Stillstand bei 2588,4097 in `20_vilya`; jetzt schließt er es zuerst). Drittens verstellten Feinde, die nicht angriffen (Goblins bei 2761,2764), den Weg: sein seitlich versetzter Klick traf sie, der Held schlug einmal zu, der nächste Klick brach den Schlag ab, und der Lauf stand (Stillstand bei 2761,2762 in `23_braverock`; jetzt greift er einen Feind in 5 Zellen an, wenn er drei Klicks lang nicht vorankommt). Dazu kamen zwei Kleinigkeiten: `march <Name>` behält sein Ziel, wenn die Figur unterwegs fällt (der Hauptmann am Westtor), und `hunt` lässt Kreaturen, zu denen er in einer Minute nicht hinkommt (Goblin hinter den Zuschauerrängen der Arena).

## Wo er von einem normalen Start abweicht

- Original-Modus mit den Vorgaben, nicht die Einstellungen des Spielers.
- Die Sektorfunktionen laden ihren Sektor selbst (`SessionConfig::sync_sectors`), statt auf den Lader der Darstellung im Hintergrund zu warten. Sie laufen dadurch ein paar Bilder früher oder später als bei einem normalen Start, dafür hängt der Lauf nicht an der Uhr.
- Headless, only the pictures it saves get pixels (`Renderer::set_raster`, SAC-6073). On the other drawn frames nothing is shaded or sent to the card, only the hit frames are computed; with Direct3D 9 every 100th drawn frame is still rendered fully, so the run goes through the renderer and the taskbar preview moves now and then. Which frames are drawn is unchanged, and so are the section checksums. Leaving out the periodic draw altogether is not possible: the run diverges and hangs.
- Er speichert und lädt einmal über die Menüs (`06_speichern`), nicht nach jedem Abschnitt. Zum Iterieren kann ein Teillauf mit `--from <Abschnitt>` aus einem früheren Stand einsteigen (Handbuch Abschnitt 30, "Gezielt testen"); er ist nur ein Arbeitslauf und zählt nie als Abnahme. Abnahme bleibt der ununterbrochene Lauf vom Start.
- Nach einem Klick zum Laufen wartet er, solange der Held läuft (höchstens 2 s), wie ein Spieler, der zusieht.
- Punkte eines Aufstiegs verteilt er von sich aus, nur mit der Maus (Karte 3717): in `walk`, `march`, `gate`, `loot`, `open` und `touch`, wenn kein Gegner in 8 Zellen kämpft. "+" neben der Bildnisspalte, Attribute reihum Stärke, Geschick, Stärke, körperliche Regeneration, die niedrigste Fertigkeit, bei offener Wahl die erste angebotene (eigene Festlegung), dann Fenster zu. Test `levelup_pilot`.

## Hilfen

Erlaubt ist nur die Unverwundbarkeit (`protect on` in einer Route): ein Treffer, der den Helden töten würde, füllt stattdessen sein Leben und wird gezählt. Heiltränke trinkt er mit der Leertaste wie ein Spieler (rund 150 im jetzigen Lauf).

**Zurzeit 0 bis 15 Hilfen, Median 2,5** (23.12.2026, SAC-5820, Startwerte 1 bis 8, alle bis `24_kanalisation` durchgelaufen, gemessen auf dem Mac, unter Windows nicht). Die Zeile "vorher" ist derselbe Mac mit dem Stand davor (250cc7b, Median 63; SAC-3874 hatte einen Tag früher Median 57 gemessen):

| Startwert | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|
| vorher | 100 | 12, hängt in 17 | 65 | 77, hängt in 23 | 24 | 105 | 61 | 30 |
| jetzt | 3 | 4 | 0 | 7 | 2 | 15 | 1 | 0 |

Die 32 Hilfen fallen alle vor `14_baron`: `09_porto` 14, `12_krahfels` 7, `13_demordrey` 5, `10_wilbur` 3, `11_valor` 3. Jede davon hatte null Heiltränke im Rucksack: auf Stufe 4 bis 8 reicht das Gold noch nicht für genug Tränke. Ab `14_baron`, also auch in `19_wasser`, `20_vilya` und `23_braverock`, fällt keine mehr. Zwischen zwei Messreihen schwankt der Median um einige Hilfen (3,5 im Lauf davor).

**Windows, seed 1, through `28_luft`** (23.12.2026, SAC-3706): 28 helps in a full run of 2,641 s with other work on the machine: 1 in `09_porto`, 25 in `18_lindwurmpass`, 2 in `20_vilya`, each with no healing potion in the backpack. Sections `19` and `21` to `28` had none. The Mac numbers above end at `24_kanalisation` and do not match Windows in `18_lindwurmpass`; bringing both to zero is step S17 (SAC-6027).

Was sie gesenkt hat, alles mit den Eingaben eines Spielers:

- **Verkaufen:** Er hebt Waffen, Rüstung und Schmuck auf, solange Platz ist, und verkauft beim Händler, was nicht besser ist als das, was er trägt. Vorher reichte das Gold nur für wenige Tränke.
- **Umweg:** Mit wenigen Tränken und genug Gold oder Beute geht er in `walk` und `march` von sich aus zu einem Händler in der Nähe.
- **Punkte:** Attribute und Fertigkeiten gehen dorthin, wo sie ihn im Kampf am stärksten machen (`engine/flow/autopilot_gear.h`: Schaden je Sekunde mal Zeit bis zum eigenen Tod gegen einen Gegner mit seinen eigenen Werten, gerechnet mit den Kampfwerten des Spiels an einer Kopie des Helden). Vorher ging die niedrigste Fertigkeit hoch, auch Magiekunde (14), die einem Nahkämpfer nichts nützt.
- **Ausrüstung:** Dasselbe Maß entscheidet, was er anlegt, auch über Waffenarten hinweg (keine Bögen, links nur Schilde). Vorher zählte die Summe aller Werte und nur dieselbe Waffenart.
- **Buying gear:** from 15 % gain on he buys what makes him strongest per gold piece, as long as gold for twelve potions stays, fifty before a long way (`buy` with 100 or more). When the gold does not pay for all the potions he wants, the gear has to take him farther than the potions for the same gold: twice as strong, a potion lasts twice as long.
- **Supply run:** with fewer than 15 healing potions (some are for the way) he goes back to the nearest merchant he has been to, buys up to 80 and returns to the place (`engine/flow/autopilot_supply.cpp`, at most six times per section and 1,500 cells of way). Gold and loot together have to pay for 20 potions, 4 when he is out of them, and one more for every hundred cells.
- **Rest:** below 85 % health and without enemies he stands still until his health is back, also with potions in the backpack, but never while an enemy within 30 cells fights somebody else: the abbess of `25_klosterfeste` died beside him. Rest, detour and supply run do not count against the time limit of the section.
- **Pferd:** Ein Klick ins Gedränge kann ihn auf ein fremdes Pferd setzen, und als Reiter kommt er durch keine Tür (er hing so vor dem Haus des Händlers bei 2082,3506). Er steigt mit `H` wieder ab.
- **Choice of target:** the attacker with the least health first, up to eight cells away. With three cells he struck at raptors that healed faster than they fell, for half an hour of game time, while the priests behind them (a third of the health) wore him down: 77 potions and 241 helps on one cell of `35_hoehlen`. Whoever strikes a friend within 16 cells comes before that, also on the way: the abbess lives through the ice giants in all eight seeds since then.
- **Potions:** a potion heals fully, so he drinks late: below 22 % health, or below 1.4 times the hardest blow of the last 60 seconds (at most 60 %). With a boss or a foe of twice his health within 12 cells he reckons with the hardest blow its damage allows against his resistance before he has felt one: the first bite of the fire dragon killed him from 208 of 1,049 health with 82 potions left. Drinking at 60 % beside every such foe wasted a third of the potions. He drinks in every kind of step and also in the pause after a click. At a fixed 35 % he drank about 15 % more over `30_staudamm` to `35_hoehlen`, and the fire dragon still killed him from 286 health while he waited for the end of a click.
- **Loot:** he walks up to 12 cells for a potion or for anything worth selling, and sells the runes that only other classes can read. With fewer than 60 free cells he takes only goods that bring 250 gold per cell. He sorts the backpack after each sale, and when loot fits by its cells but not in one piece: before that, loot for about 40,000 gold per seed stayed lying in `29_feuer` and `30_staudamm`. Eight cells of the backpack always stay free: in a full one the ice dragon's rune found no room, and without it nothing opens the way out.
- **Round the enemies:** `wary <cells>` makes `march` keep that far away from enemies he can see where the way allows it (`wary on`: 9), and he looks again in every new sector of 64 cells. A big foe that sleeps on the only stairs covers every click beside it (4732,2557 in `37_lager`): then he strikes it.
- **Doors:** `march` never aims behind a shut door. The game would lead him round the house, he would plan again there and turn back for ever (2497,2392 in `37_lager`). A door outside the picture he walks up to first.
- **Strikes without effect:** after two combat arts without effect he uses the weapon for 30 s (the blades of art 1054 never hit in close combat, fixed with SAC-5821). After ten full strikes of his weapon without effect, at least 20 looks at the foe, he moves elsewhere. A fixed 20 looks gave a slow two-hander only a few swings, and he left foes he was about to hit.
- **One foe at a time:** `hunt` stays with the foe he has begun while it is within three cells. Before, he spread his blows over a whole group in `29_feuer` and all of them kept striking back.
- **Between sleeping enemies:** a hero who stands wakes enemies up to 800 units away (15 cells), one who runs only up to 400 (`module-combat.md`, "Wecken"). With `wary` he therefore clicks on before he has arrived, and neither rests nor tidies up with an enemy within 16 cells. Keeping 13 cells away instead of 9 saved a fifth of the potions of `30_staudamm`, where the moor before the merchant at 3435,1555 holds about 100 enemies; 17 cells saved no more. In the caves of `35_hoehlen` and `37_lager` 13 cells gain nothing, there it stays at 9. Running on through a pack was measured and dropped: over 13 runs of `30_staudamm` it saved nothing, and in `29_feuer` he took the whole pack along to the dragon.
- **Horse dealer:** a click on the way can hit a horse for sale. He closes the window with Esc.
- **Clicks on areas:** a blow at a foe drops the walk to a click area (`area`), so clicks made while somebody fights him do not use up his eight tries.
- **Wrong portal:** when `gate` takes him through another portal than the one it names (he comes out right beside one), he goes back through it and on to his own. `hunt` does the same when a blow has put him on the open portal of `41_herz`.
- **Warten:** Auch in `wait` trinkt er und wehrt sich.

Verworfen, weil gemessen schlechter: schwer verletzt auf dem eigenen Weg zurücklaufen, bis die Verfolger aufgeben. Hinter ihm stehen wieder neue Gegner, und der Weg zurück kostet mehr Leben als der Kampf (bis zu 164 Hilfen allein in `18_lindwurmpass`). Kampfkünste weglassen ist ebenfalls schlechter (`20_vilya`: 85 statt 70 Schaden je Tötung).

**The whole way to the credits, seeds 1 to 8** (26.12.2026, SAC-6293, Windows, Seraphim, full runs from program start, up to ten runs side by side): all eight seeds end on the credits. Seed 5 ran on c9a4213c, the others on 26b09324; the one thing c9a4213c adds (taking a gate again) does not come up in their logs. Numbers are helps (`protect` prevented a death); every help fell with no healing potion in the backpack, so supply decides, not tactics.

| section | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|
| `09_porto` | 0 | 6 | 2 | 17 | 6 | 11 | 16 | 8 |
| `11_valor` to `20_vilya` | 15 | 8 | 6 | 10 | 5 | 14 | 0 | 0 |
| `21_waldfeste` to `28_luft` | 4 | 0 | 0 | 1 | 0 | 0 | 5 | 0 |
| `29_feuer` | 29 | 0 | 0 | 2 | 26 | 0 | 11 | 10 |
| `30_staudamm` | 35 | 39 | 129 | 35 | 41 | 16 | 51 | 50 |
| `31_wasser` to `33_shareef` | 76 | 123 | 122 | 92 | 106 | 52 | 82 | 40 |
| `34_stein5` to `37_lager` | 38 | 42 | 62 | 71 | 72 | 36 | 45 | 46 |
| `38_hohenmut` to `45_ende` | 5 | 17 | 10 | 0 | 6 | 7 | 10 | 1 |
| **total** | 202 | 235 | 331 | 228 | 262 | 136 | 220 | 155 |

**With the potion rules of SAC-6294** (27.12.2026, Mac, Seraphim, full runs from program start, eight side by side in 11 minutes): all eight seeds end on the credits. From `29_feuer` on 6 of 8 seeds need no help, the sum there fell from 1635 (Mac, before) to 78.

| section | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|
| `01_start` to `08_romata` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `09_porto` | 1 | 0 | 3 | 0 | 0 | 3 | 5 | 0 |
| `10_wilbur` to `28_luft` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `29_feuer` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `30_staudamm` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `31_wasser` to `33_shareef` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `34_stein5` to `36_keller` | 0 | 0 | 0 | 22 | 0 | 0 | 0 | 0 |
| `37_lager` | 0 | 0 | 24 | 32 | 0 | 0 | 0 | 0 |
| `38_hohenmut` to `45_ende` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| **`29_feuer` to `45_ende`** | 0 | 0 | 24 | 54 | 0 | 0 | 0 | 0 |
| **total** | 1 | 0 | 27 | 54 | 0 | 3 | 5 | 0 |

The remaining helps in those runs came with no healing potions in the backpack. Seed 4 ran out in `35_hoehlen`; seeds 3 and 4 ran out on the way through `37_lager`. A change in one fight can shift every later encounter, so a rule is judged over all eight seeds.

**Rounds before the road to Porto Vallum, and archers** (31.12.2026, SAC-6295, Mac, Seraphim). Full runs from program start to the credits, seeds 1 to 8. Before, on 505e4c2: 112 helps, all before `21_kristalltempel`, 111 of them with no healing potion in the backpack. After, on 505e4c2 with SAC-6295: no help in any section, all eight seeds reach the credits.

| section | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|
| before: `09_porto` | 0 | 0 | 7 | 15 | 10 | 11 | 6 | 0 |
| before: `18_lindwurmpass` to `20_vilya` | 0 | 0 | 0 | 0 | 1 | 0 | 0 | 62 |
| before: every other section | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| **before: total, `01_start` to `45_ende`** | 0 | 0 | 7 | 15 | 11 | 11 | 6 | 62 |
| after: `01_start` to `28_luft` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| **after: total, `01_start` to `45_ende`** | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

- **Resting under fire:** he looked for attackers within 8 cells only. An archer twelve cells off was none, so he stood still to rest and was shot from 146 of 184 health down to 3 (seed 3, 3028,2808), again and again. Now he goes for whoever hits him from up to 20 cells, and does not rest while one does. That alone brought `09_porto` from 49 helps to 31 over the eight seeds. Test: `autopilot_goes_for_the_archer_instead_of_resting`.
- **New section `09_beute`:** a potion costs 585 gold on level 2, he left with six to eight and met the camps at x 3050 and 2900 (5 to 15 enemies) on level 3 or 4. Now he first clears small groups around Bellevue in four rounds, the last one up to the camp at 3056,2805, and sells the loot to the merchant of the town after each. After the first three rounds 6 helps were left over the eight seeds, with a fourth on the road up to 3124,2796 4, up to the camp 0.
- **Measured and dropped:** turning back for potions earlier or with less gold (four settings of the supply run): 38 to 55 helps in `09_porto` instead of 49; with the archer rule 28 and 34 instead of 31, with three rounds 8 instead of 6.

**Caves, cellar and return to camp (SAC-6704, 31.12.2026).** On `d64d320`, all eight macOS Seraphim runs went
from program start to the credits with the route's `protect` steps enabled.

| Helps by section | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|
| `35_hoehlen` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `36_keller` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `37_lager` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| **`29_feuer` through `45_ende`** | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

Seeds 3 and 4 left the cave-side shop at 4082,2609 with 134 and 147 potions. Each logged 20 drinks in
`35_hoehlen`. Seed 4 drank four at 4746,2862 on the approach to the tower. In `36_keller` they drank one and two,
respectively. Both logged 14 drinks in `37_lager` and left the scheduled Mascarell stop with 138 potions.
All eight seeds made that section without a supply detour.

A full run takes up to 24 h of game time. On macOS, the footprint can reach 1.1 GB, including about 0.6 GB of graphics
textures. In SAC-6352, the seed 5 peak fell from 1232 MB to 1063 MB with the same section checksums. The long search
in `plan_march` had kept all 442 sectors it touched over 2,973 cells from 4415,2993 to 3374,2541. Session caches had
missing limits or incorrect counts ([module-flow.md](module-flow.md), "Memory over a long session"). Metal can also
shift the reported footprint by 310 MB during a long search when it releases textures.

**Windows seed 5** (01.01.2027, SAC-6754, `51f807f5`). Use `SACRED_TEST_MEM_MB=1024` for this headless run from program
start. It reached `45_ende` with exit code 0, zero helps and zero deaths. The Windows private commit peak of 841.2 MiB
first appeared in `45_ende`, leaving 182.8 MiB below the process limit. A control on the same build with a 2,048 MiB
limit completed the same 46 sections, with all 45 emitted checksums identical. Use `SACRED_TEST_MEM_MB=2048` for video
recordings, which also need memory for encoding.

**`25_klosterfeste` and `11_valor`** (26.12.2026, SAC-6292, Windows): the abbess was gone because tag `12` of `ScriptAni50` made her the hero's foe and his own blows killed her; hostility by sides (SAC-6272, `module-combat.md` "Seiten") fixed that, seeds 2 and 7 and the classes 3, 5 and 8 pass `25_klosterfeste`. The Wood Elf then stopped earlier, in `11_valor`: the ork leader at Wilbur's door (`Res:18105`) walked off with 40 health, out of the radius of the `hunt`. Without his death (`OrkChampionTot43`) Wilbur does not join, and without Wilbur the guards at y 3310 (`WachenPrinzValor`) stay. `hunt x y r Res:18105` in `10_wilbur` goes after him wherever he is (SAC-6293: with seed 8 the hunt had also ended with him alive before he had attacked him).

**Windows, seed 1, the whole way through `33_shareef`** (24.12.2026, SAC-6023): two full runs from program start gave identical checksums in every section (`33_shareef`: `59cd39dd`), 38,127 s of game time, exit code 0, no deaths. Each took about 5,050 s of real time with the test suite and the second run beside it. 83 helps (`protect` prevented a death): 5 up to `29_feuer`, 23 in `30_staudamm`, 5 in `31_wasser`, 29 in `32_erde`, 21 in `33_shareef`, the S13 sections without healing potions.

The outer time limit of `tools/autopilot.py` and of the test case is 10,800 s (SAC-6023).

Stand davor (09.12.2026, unter Windows, Startwert 1): 129 Hilfen, 127 davon ohne Heiltrank im Rucksack. Was sie gesenkt hat (Karte 3706, alles mit denselben Eingaben, die ein Spieler hat): Kampfkünste mit der rechten Taste (`Autopilot::use_art`: wählt mit der linken Taste den Platz der bereiten Kunst, klickt dann mit der rechten auf den Gegner, wartet eine laufende Kunst ab; im Lauf 416 Einsätze), Beute einsammeln, die sich lohnt (Gold, Heiltränke, Runen, Besseres als er trägt, bis 6 Zellen, nur in Ruhe), und Anlegen und Runenlesen mit dem Rechtsklick im Rucksack (`Autopilot::scavenge`, `tidy`; "Besser" heißt Summe aus Schaden, Angriff, Verteidigung und Widerständen, Waffen nur gegen die Waffe derselben Art, keine Bögen). Die Startwerte 2 und 3 sind mit diesem Stand nicht neu gefahren. Die Zahlen des Kampfs sind gegen das Original gemessen und nicht härter (`module-combat.md` "Ist der Kampf zu hart?"). Die Zahl der Hilfen schwankt mit jeder Änderung am Zufall um ein Dutzend je Abschnitt (Beweis: derselbe Stand bis `22_khorad_nur` hatte 135, nach den Änderungen dieser Karte 115). Wer weit draußen fällt, steht wieder in der Kapelle (der Heimatpunkt, den die Skripte versetzen, ist von dort aus zu weit weg für die Wegmarken) und findet mit den Wegmarken nicht zurück.

## Andere Heldenklassen

**Current state per class.** This table is the current state; the paragraphs below it are history. The rows are full runs from program start on the Mac. Before SAC-7759, on 7cbe17b, the same runs gave: Seraphim seed 1 credits with 172 helps, seed 2 stopped in `26_bibliothek` line 12 after 18, Vampiress seed 1 credits with 20.

| class | measured on | seed | result | helps | card for the stop |
|---|---|---|---|---|---|
| Seraphim (1) | SAC-9333, 2027-01-02 | 1, 2, 3 | credits | 0, 110, 0: 77 in `35_hoehlen`, 3 in `36_keller`, 30 in `37_lager` (0 on 2a13db4) | none |
| Gladiator (2) | SAC-9333, 2027-01-02 | 1 | credits | 0 | none |
| Battle Mage (3) | SAC-9333, 2027-01-02 | 1 | credits | 12: 10 in `09_porto`, 1 in `12_krahfels`, 1 in `22_khorad_nur` (23 on 505e4c2) | none |
| Dark Elf (4) | SAC-9333, 2027-01-02 | 1 | credits | 0 | none |
| Wood Elf (5) | SAC-9333, 2027-01-02 | 1 | credits | 10: 3 in `09_beute`, 7 in `09_porto` (10 on 505e4c2) | none |
| Vampiress (6) | SAC-9333, 2027-01-02 | 1 | credits | 6 in `09_porto` (0 on 505e4c2) | none |
| Dwarf (8) | SAC-9333, 2027-01-02 | 1 | credits | 0 | none |
| Daemon (9) | SAC-9333, 2027-01-02 | 1 | credits | 0 | none |

**What the kept creatures changed (SAC-9333).** Until then every entering of a sector laid out new foes, and the autopilot, who walks most ways twice, lived on them. Now the killed ones stay dead. Measured on the Mac, full runs, Seraphim, before (2a13db4) and after:

| seed | end of | gold after the last shopping | level | healing potions drunk in the whole run | helps |
|---|---|---|---|---|---|
| 1 | `28_luft` | 55,170 before, 14,194 after | | 164 before, 287 after | 0 before, 0 after |
| 2 | `28_luft` | 60,048 before, 1,534 after | 19 before, 17 after | 317 before, 409 after | 0 before, 110 after |
| 2 | `35_hoehlen` | 63,655 before, 390 after | 25 before, 24 after | | |

He has less gold for potions and gear, and where many foes stand close together (`35_hoehlen`, seed 2, seven at once) the potions run out. Every section checksum from `04_raeuber` on is a new one, the first three are the same as before. All rows are runs to the credits. They were made before the `march` ahead of `loot 6` in `22_khorad_nur` was added, the Dwarf after it: a fight had drawn him 50 cells away from the gate keeper's key, and he left it there. For the other runs the sections 22 and 23 were played again with that line from their snapshots, all passed.

**`klasse2/03_garnison` line 11, `gate 3778 328 3338 2602` until the time limit** (Gladiator, seeds 1 and 2 on b9cd355, seed 3 passes, SAC-6297): the trigger areas of the way out (`teleportTrigger1_rg1` to `8_rg1`) are not there from the start. `trigger2_2` lays them when the agent Rocheford has reached 3781,333. In seeds 1 and 2 he was there before her, and the area appeared under his feet. An area only fires when he walks in, and `treppe.bin` sends every click around the entrance to 3781,333, the cell he stood on. So he stood there for 1500 s. A player walks off and comes back, now the autopilot does too (`gate`, above). No rule of the game was changed. That the original behaves the same at this place was not measured.

**`32_erde` line 26, no way to 4595,985** (Gladiator, seed 1, SAC-6297): three cells before the way out of the mine he went for a thing on the ground and stepped on the portal 4596,984. That took him to 3176,1145, where the next `gate` leads anyway. The autopilot did not count it, because the portal back lay beside him, and a fight drew him 14 cells off, too far to find that portal again. Now a gate that takes him early counts when only `march`, `walk`, `wait` or `shot` come before it, and he goes on with the line behind the `gate`. The same run then reaches the credits. Test for the first half: `autopilot_gate_taken_early`; the second half is shown only by the full run.

**`27_buch` line 12, no way to 5524,2265** (Daemon, SAC-6751): on bf6a89c 7 of the seeds 1 to 10 stopped there (2, 4, 5, 7, 8, 9, 10), seed 1 passed by chance. The scripts of quests 50 and 61 are the same for the Daemon and the Dwarf. No script brings Shareefa into the library, she comes as a companion. When she was walking at the moment the hero took the gate 5621,2254 out of the cellar of the monastery, the engine did not fetch her: she ran against the wall at 5524,2266, and the book (`NimmtBuch50`) released her there. That could happen to a player of any class. The original fetches a walking follower too (`module-game.md`, "Gefolge"), now the engine does as well. Replayed from their snapshots, all seven seeds pass `27_buch` with the fix, without it five of them stop again. Test: `follow_walking_through_gate`.

**`32_erde` line 17, `hunt 4498 571 20` until the time limit** (Dwarf, seed 1 on a99d812, SAC-7761): not the line of fire, he holds a sword. He ran towards the Magical Wargh (type 574 at 4506,575) for five hours of game time and swung between 4499,567 and 4500,568. From the one cell the way led past the other, from there it led back, and the engine ordered the way again every 0.3 s although the foe slept. Two things changed. The engine orders a new way only to a foe that has moved, as the original does (`module-combat.md`, "Coming on"), and the autopilot ends such a run by itself (`hunt`, above). The hanging run of a99d812 with only the autopilot's change put in at that point tries another side once and passes `32_erde`. On e9b3c92 the course had already shifted and seed 1 reached the credits without either change.

The helps of the Dwarf depend on the seed, every one fell with no healing potion in the backpack. Up to the end of `09_porto`, seeds 1 to 32: 0 to 36 before the change (mean 9.8, median 7), 0 to 42 after it (mean 12.7, median 10.5). That is no proven difference (permutation test, p = 0.28), a small rise is not ruled out. `37_lager` was not compared.

**`31_wasser`, no way to 3564,1321** (Battle Mage, seed 1 on a99d812, SAC-7760): 3564,1311 is only the nearest cell outside the sunken fortress. Its gate (`VersunkeneFestung`, cells 3564 to 3566,1335) was shut, because he had not used the pump switch in `30_staudamm` (`SwitchPump65`). A sleeping water gargoyle at 5675,1064 stood before the switch in the picture and covered all six points he clicks on, so there was no click, and `touch` counted the switch as used because he had tried eight times. The way out of the mine opens without the switch (`OMO-1tprausHQ_6.3b2`), so the run stopped one section later. Now `touch` and `open` end only when the container is open, and he first strikes a foe that covers all of it. The same commit with this change passes `31_wasser`: he strikes the gargoyle and the first click works. On c390981 the course had already shifted and the same run reached the credits without the fix. His 28 helps on a99d812 were 9 in `09_porto`, 2 in `11_valor`, 6 in `13_demordrey`, 1 in `18_lindwurmpass`, 3 in `23_braverock`, 1 in `30_staudamm` and 6 in `31_wasser`. Tests: `autopilot_touch_needs_the_switch_to_work`, `autopilot_strikes_the_foe_before_the_switch`.

Gemessen an den Skriptbäumen `bin/TYPE_NPC_*` (09.12.2026, Zeichenketten der FunkCode.bin verglichen): rund 12.970 von 13.000 Namen sind in allen acht Bäumen gleich, darunter Init43, Init44, Init45, Init51, Init55, Cinematic2, DlgPrinzValor44, DlgDeMordrey45 und Init57. Die Hauptquest ab Quest 43 ist also dieselbe; verschieden sind die ersten Aufträge je Klasse (Seraphim HQ_3_2_1_sera_*, Gladiator HQ_3_1_*_glad_*, Kampfmagier HQ_3_6_*, Dunkelelfe HQ_3_4_*, Waldelfe HQ_3_3_*, Vampirin HQ_3_5_*, Zwerg HQ_3_1_1_DWA_*, Dämonin HQ_3_1_*_DEM_*) mit eigenen Startstellen und Novizinnen, dazu HQ_3_2_2_nosera_* für alle anderen als Seraphim.

Wahl der Klasse: -autopilot-class <n> (Nummern wie -class: 1 Seraphim, 2 Gladiator, 3 Kampfmagier, 4 Dunkelelfe, 5 Waldelfe, 6 Vampirin, 8 Zwerg, 9 Dämonin), im Launcher auf dem Reiter Autopilot "Hero class", im Skript `tools/autopilot.py --class <n>`. Der Lauf nimmt dann `01_start` (die Route klickt mit hero class die Figur der Klasse), die Abschnitte aus `tests/playthrough/klasse<n>/` und danach die gemeinsamen Kapitel ab `09_porto` (SAC-6027, `flow::load_routes`). Solange es dort keine Route gibt, meldet der Start das. Für neue Klassen liefert ein Abschnitt mit einer absichtlich scheiternden `expect`-Zeile den Bericht mit Figuren, Quests, Auslöseflächen und Besitz.

**Gladiator** (`--class 2`, Karte 3706, `tests/playthrough/klasse2/`, Skriptbaum `TYPE_NPC_GLADIATOR`, Quests `HQ_3_1_*`): `02_arena` und `03_garnison` laufen am 09.12.2026 ohne Hilfe in 44 s. Weg: Julius (`res:17086`) ansprechen (Quest 1 endet, Quest 10 beginnt); das Gitter der Arena (`GLAD_START_GITTER02`, Typ 5674) öffnet die Auslösefläche `arenator10` bei 3792..3796,336..340, die der Held betritt (`walk 3794 338`); der Gang dahinter endet in einem Teleport (`teleportTrigger14_rg1`) auf den Kampfplatz in Ancaria bei 3300,2715, wo der Löwe Kura (Typ 689, 1 Treffer) und danach der Orkwürger Aruka (Typ 86, kommt erst nach Kuras Tod, `tot1_1`) angreifen; zurück in die Arena (`teleportTrigger13_rg1` an 3290,2715, mit `gate`: `walk 3290 2715 2` war schon zwei Zellen davor fertig, der Held kehrte um und der Lauf hing bei Julius, SAC-5929; Startwerte 1 bis 4 laufen seit dem 23.12.2026 ohne Hilfe bis `04_romata`), Julius ansprechen (Quest 10 endet, Quest 20 beginnt), er und die Wächter greifen an (Kampf mit `protect on`, 5 Tötungen), mit Julius' Tod endet Quest 20 (`tot2_2`) und Quest 30 beginnt; die Agentin Rocheford (`res:17089`) ansprechen, durch den Gang im Norden (3778,328: Teleport nach Ancaria bei 3338,2602, dort Goblins) und rund 150 Zellen zu Fuß zur Garnison (3385,2528, Auslösefläche `win30`). Dort bleibt Quest 30 offen, bis er Kommandant Romata (`res:17085`) anspricht (`04_romata`, 09.12.2026, ohne Hilfe, 12 s): sein Dialog `auftrag22` (Bit 0 der Variable "31", gesetzt von `QIS_OnEnter1`) beginnt Quest 31, und `QIS_OnEnter31` ruft `win30` selbst auf, das Quest 30 beendet; die Auslösefläche `win30` an der Garnison braucht es dafür nicht (für sie gibt es keine Bindung, kein `OMO30win30`, nur den Aufruf `CallFunktion win30` in `QIS_OnEnter31`). Romatas Text ist derselbe wie bei den Seraphim (Treville in Porto Vallum, Empfehlungsbrief, 2.300 Gold); Quest 31 hat dieselben Ziele wie Quest 22 der Seraphim (Treville `res:18101`, Kompass 3217,2771). Der frühere Verdacht, Quest 31 beginne über `OMO-1leave_rg1` erst mit Quest 41, war falsch (`leave_rg1` ist nach dem Textschlüssel seines Dialogs NPC_THEREISNOPLACELIKEHOME vermutlich der Weg aus der Region). Weiter ab Treville: nicht gefahren; ab Quest 43 sind die Skriptbäume gleich, die Abschnitte `09_porto` bis `23_braverock` ließen sich mit denselben Eingaben fahren, ob die Wege für den Gladiator tragen, ist nicht geprüft. Nur im Erkundungslauf (`--explore --class 2`) folgt `erkundung/klasse2/05_jason`: 3.577 Zellen von der Garnison nach 3546,2224 bei Drakenden, dort hebt er Jasons Maske und Machete auf (Karte SAC-3870, `docs/abweichungen.md` Abschnitt 8). Am 22.12.2026 ab dem Stand von `05_jason` mit den Cheats durchgelaufen (6 Hilfen, beide Gegenstände aufgehoben); ohne Cheats blieb der Held auf Stufe 2 vor den Sakkara-Priestern bei 2709,2195 hängen.

**Through the common chapters** (one run per class, Windows; classes 3 and 5 measured again on 26.12.2026 with SAC-6293, class 8 on 28.12.2026 with SAC-6342, the others on 25.12.2026 with SAC-6027): the Battle Mage (232 helps) and the Wood Elf (141 helps) reach the credits.

| class | stops at |
|---|---|
| Gladiator (2) | `03_garnison`, `gate 3778 328 3338 2602` runs out of time (ran on 09.12.2026) |
| Dwarf (8) | reaches the credits (28.12.2026, Mac, seeds 1 to 6: 8, 13, 0, 0, 3 and 10 helps, SAC-6342) |
| Dark Elf (4), Vampiress (6), Daemon (9) | `41_herz`, `march res:18237 4`: no way to 222,5022, only to 6032,2614 (SAC-6293 changed this route line, not measured again) |

**Die übrigen Klassen** (Karte 3706, 09.12.2026, `tests/playthrough/klasse<n>/`, je Klasse ein kurzer Anfang bis zum Auftrag an Treville; alle ohne Hilfe, jeweils unter einer Minute Wanduhr; Skriptbäume `bin/TYPE_NPC_*`, Quellen die Funktionsblöcke der Bäume):

| Klasse | Route | Weg | Stand |
|---|---|---|---|
| Kampfmagier (`--class 3`) | `02_meister`, `03_pruefung`, `04_romata` | den Meister (`res:17309`) ansprechen (Quest 1 endet, Quest 10 beginnt); die Auslösefläche `prüfung_beginnen` (3280..3310,2496) stellt das Prüfungsmonster hin (`res:17310`, `tot10`), der Meister meldet den Sieg (`exit10` beginnt Quest 12); Romata (`res:17085`, Dialog `ziel12`) beendet sie, `exit12` und sein Dialog `auftrag22` beginnen Quest 20 (2.300 Gold, Kompass auf Treville) | Quest 20 offen |
| Dunkelelfe (`--class 4`) | `02_meister`, `03_romata` | den Meister `res:17459` ansprechen (Quest 1 endet, Quest 10 beginnt, Kompass 3431,2697), durch das Haus HE_3_3_1 hinaus (siehe unten); Romata (Dialog `ziel10`, dann `auftrag22`) beginnt Quest 31 | Quest 31 offen |
| Waldelfe (`--class 5`) | `02_meister`, `03_romata` | den Meister `res:17442` ansprechen; sonst wie die Dunkelelfe (Quest 10, 31) | Quest 31 offen |
| Vampirin (`--class 6`) | `02_meisterin`, `03_romata` | die Novizin Itaria (`res:17433`) steht auf Stockwerk 1, die Heldin beginnt auf 2: `march res:17433 3 floor` plant die Treppe ein; Quest 1 endet, Quest 10 beginnt; Romata (Dialog `auftrag30`) beginnt Quest 30 | Quest 30 offen |
| Zwerg (`--class 8`) | `02_weston`, `03_romata` | Weston (`res:17437`, Quest 1 endet, Quest 2 beginnt), Romata (Dialog `dlg_HQDWARF_Romata03`) beginnt Quest 3 | Quest 3 offen |
| Dämonin (`--class 9`) | `02_anducar`, `03_romata` | Anducar (`res:Anducar01`, `HQANIM_01`), nach einer Sekunde steht sie am neuen Ort und Mirrordem (`res:Daemonin01`) beendet Quest 1 und beginnt Quest 2; Romata (Dialog `dlg_HQRomata03`) beginnt Quest 3 | Quest 3 offen |

Fallen auf diesem Weg: `march` zählte "angekommen", sobald die Zelle (ohne Stockwerk) nahe war, und blieb bei der Vampirin auf dem falschen Stockwerk stehen; `march <Name> <r> floor` verlangt das Stockwerk der Figur mit (`engine/flow/autopilot_march.cpp`). Dazu wartete der Autopilot bei der Vampirin eine Kunst ab, die nie endete: er wählte die Wandlung (1022 in die Nacht-, 1023 in die Tagesform), die niemanden angreift; `use_art` überspringt sie jetzt. Ob 1023 (Wandlung zurück) im Spiel endet, wenn man sie wirklich so einsetzt, ist nicht geprüft (vermutet: die Bewegung des Platzes 144 hat in der Tagesform kein Ende, `engine/game/arts_vampiress.cpp`).

Dunkelelfe und Waldelfe: ihr Startplatz (3433..3442, ab y 2693) ist in den Geländedaten rundum zu, ohne Tür und Treppe. Hinaus geht es über die Auslösefläche `tprein2HQ_HE_3_3_1` (3431,2697): sie versetzt ins Haus HE_3_3_1, dessen Vordertür `tprausHQ_HE_3_3_1` (5863,3890) nach Ancaria führt, die Hintertür `tpraus2HQ_HE_3_3_1` (5862,3851) zurück auf den Startplatz (Flächen und Skriptfunktionen `OMO-1tp...` aus `TYPE_NPC_DARKELVE`, gefahren am 11.12.2026, #3875). `march` kennt Teleporter nicht als Verbindung, die Route `03_romata` nimmt dafür `gate`.

## Frisch Gebautes ausprobieren

`uv run --no-project python -I tools/try.py` zeigt eine Liste und startet das Spiel direkt an der Stelle, um die es geht (Questbuch, Nacht, Händler, Goblinlager, Verlies), mit echter Maus und Tastatur. `alle` öffnet jede Stelle in einem eigenen Fenster, `zuschauen` stellt mehrere Autopiloten mit verschiedenen Startwerten als Kacheln nebeneinander. Mit `--shot` läuft eine Stelle unsichtbar und legt ein Bild ab. Wer etwas Neues baut, ergänzt dort eine Zeile.

Läuft ein Test oder der Autopilot im Hintergrund, holt ein Klick auf sein Symbol in der Taskleiste das Fenster auf den Bildschirm; Schließen schickt es wieder weg, der Lauf geht weiter.

## Schaufenster

```
sacred.exe -showcase [-showcase-window x,y,b,h] [-showcase-speed n|max] [-showcase-sound] [-showcase-hold]
uv run --no-project python -I ../re-playbook/tools/showcase.py --games sacred
```

Derselbe Lauf sichtbar. Das Fenster liegt genau auf der Kachel, nimmt keinen Fokus (`WS_EX_NOACTIVATE`), ist nicht dauerhaft oben, geht nie ins Vollbild, fängt keine Maus und liest und schreibt keine `sacred.ini`. Oben steht "Schritt S<n>, Hilfen k, Tempo 4x"; am Ende bleibt das Ergebnis 10 Sekunden stehen (`-showcase-hold`: bis zum Schließen). Echte Eingaben ändern den Lauf nicht, außer den Tempotasten; Esc und Schließen beenden. Die Tastatur bekommt das Fenster erst mit einem Klick in seine Zeichenfläche (`SetForegroundWindow` in `WM_LBUTTONDOWN`, `engine/platform/window.cpp`). Gezeichnet wird in der Größe der Kachel; Klickpunkte und damit die Wege können sich deshalb leicht vom kopflosen Lauf unterscheiden. Geprüft nur mit minimiertem Fenster (Kacheln 3840x2088, 1280x1400 und 960x560, damals bis zur Brücke; auf dem längeren Weg noch nicht wieder) und über `autopilot_showcase_window`; sichtbar noch nicht angesehen.

### Tempo

`-showcase-speed` nimmt 1 bis 128 oder `max`. Im Fenster verdoppeln `+` und halbieren `-` (auch Ziffernblock) in den Stufen 1x 2x 4x bis 128x, darüber `max` (ohne Warten). Die Logik läuft immer in festen Schritten von 1/60 s; das Tempo bestimmt nur das Warten und das Zeichnen (`engine/flow/showcase.h`). Ab 4x liegen in Spiel und Filmen zwischen zwei Bildern mindestens 7 ms und mindestens die doppelte Zeit des letzten Bildes (höchstens 0,25 s), das Zeichnen nimmt also höchstens ein Drittel der Zeit; dazu kommt jedes Bild, das der Autopilot braucht (Eingabe, Blick, Wegmarke); Menüs und Ladebilder zeichnen immer, weil sie Klicks beim Zeichnen auswerten. Filme laufen ohne Ton mindestens 16x (die Route überspringt sie ohnehin nach 30 Bildern mit Esc, es sind dieselben Takte wie im Test). Nach dem Ende läuft das Schlussbild in Echtzeit. `-showcase-sound` gilt nur bei Tempo 1 (sonst bleibt der Lauf stumm); mit Ton gibt es weder Tempotasten noch Film-Zeitraffer. Was die Maschine wirklich schafft, begrenzt jedes Tempo nach oben; ein Spielbild kostet in 1024x768 9 bis 17 ms (RTX 3090, `Bilder/s` im Log), 2x kann deshalb darunter bleiben, weil bis 2x jedes Bild gezeichnet wird.

Geprüft sind die Tempologik (`autopilot_showcase_speed`) und die Tasten als Fensternachrichten an ein verstecktes Fenster (`autopilot_showcase_window`). Klick, Esc, Tasten und Taskleisteneintrag am sichtbaren Fenster sind nicht geprüft.

## Video aufnehmen (#3886)

```
uv run --no-project python -I tools/autopilot.py --record <ordner>
```

Oder `sacred.exe -showcase-record <datei.mp4>` (Launcher: Reiter Developer, Feld "Record to MP4"). Derselbe Lauf wie kopflos, aber jeder Logikschritt wird gezeichnet (1920x1080, 60 Bilder/s) und per Pipe an ffmpeg gegeben (ab etwa 60 Minuten nur jedes n-te: `-showcase-speed`, `--record` rechnet es aus der Länge in `.local/autopilot-length.txt`, die der letzte bestandene volle Lauf schreibt; ein abgebrochener Lauf heißt `…-abgebrochen.mp4`), dazu 735 Zeitpunkte Ton aus dem eigenen Mischer (`app/record_play.cpp`). Nichts kommt vom Bildschirm; oben rechts steht der laufende Schritt (#3893). Das Spiel selbst wird in 1920x1080 gezeichnet (breiterer Ausschnitt, nicht hochskaliert), nur die Menüs und Ladebilder des Originals sind 4:3-Kunst und behalten ihren Rand. Der Rechner darf langsamer oder schneller sein als das Video. Die Filme (Logos, Intro, Kapitel) fehlen: sie laufen in DirectShow an der Aufnahme vorbei. `--record` schreibt neben das Video eine `.txt` mit Commit, Dauer und dem Ende des Berichts. Braucht ffmpeg im PATH und Direct3D 9, also einen wachen, entsperrten Bildschirm. Sie hält ihn selbst wach; geht das Gerät trotzdem verloren (Sperrbildschirm), wartet der Lauf und macht danach weiter.

For videos `-showcase-nomusic` leaves out the music (menus, areas, fights, jingles, death, credits): every streamed piece but the atmospheres (`ATMO...`) stays at volume 0, effects, atmosphere and speech stay, and the films are silent. `--record` always passes it. The films are silent while recording in any case (they would play to the sound card). The recording shows section and step only, without helps and tempo. It keeps only every tenth step while the hero rests (about 28,000 of 72,000 s of a full run), and the length in 1x in the log is counted the same way. The autopilot clicks only into a 1024x768 window in the middle of a larger picture (the size the routes were driven in); without it a recording hung at the stairs of `28_luft` and in `29_feuer`. A recording still is its own run and can hang where the headless run does not; then record on with `-autopilot-from <section>` and join the takes.

## Stand je Abschnitt

| Abschnitt | Schritt | Inhalt | Stand |
|---|---|---|---|
| `01_start` | S1 bis S5 | Logos, Hauptmenü, Optionen auf und zu, Feldzug Ancaria, Seraphim, Ladebild, Intro | läuft |
| `02_kapelle` | S6 | Begrüßung und Hilfefenster, Novizin, Quest 9 angenommen, Truhe, zwei Gegenstände | läuft |
| `03_hinaus` | S8 | aus der Kapelle auf den Platz und um die Abtei | läuft |
| `04_raeuber` | S9 | sieben Räuber, Beute aufheben, Stufe 2 | läuft, ohne Hilfe |
| `05_inventar` | S10 | Inventar, Flügel anlegen | läuft |
| `06_speichern` | S7 | Menü im Spiel, speichern, Hauptmenü, "Load Game", laden, Zustand gleich | läuft |
| `07_quest` | nach S10 (S11) | zurück zur Novizin, Sieg melden, Quest 11 | läuft |
| `08_romata` | S11 | in die Garnison zu Kommandant Romata, Quest 11 abgeben, Quest 22 mit 2.300 Gold | läuft |
| `09_beute` | S11 | four rounds around Bellevue: small groups of enemies, sell the loot, buy healing potions (SAC-6295) | läuft |
| `09_porto` | S11 | über die Steinbrücke und die Straße nach Porto Vallum zu Sergeant Treville, Quest 22 abgeben, Quest 43 | läuft |
| `10_wilbur` | S11 | in die Festung der Orks, den Anführer besiegen, mit Wilbur sprechen | läuft |
| `11_valor` | S11 | zurück zu Prinz Valor, Quest 43 abgeben, Quest 44 | läuft |
| `12_krahfels` | S11 | die Rune bei Valor aufheben, durch das Tor zur Festung, die Straße rund 1.070 Zellen nach Westen bis vor Krähenfels | läuft |
| `13_demordrey` | S11 | rund 720 Zellen nach Norden bis in den Hof von Baron DeMordrey | läuft |
| `14_baron` | S11 | Quest 44 abgeben, Quest 45 | läuft |
| `15_hauptmann` | S11 | rund 950 Zellen zu DeMordreys Hauptmann | läuft |
| `16_verrat` | S11 | der Hauptmann greift an, Wilbur fällt | läuft |
| `17_wilburs_tod` | S11 | Wilbur ansprechen (`touch`), Film des zweiten Akts, Quest 45 abgeben, Quest 51 | läuft |
| `18_lindwurmpass` | S11 | Quest 51 am Brückenwächter, weiter zum sterbenden Soldaten (rund 2.200 Zellen) | läuft |
| `19_wasser` | S11 | Wasser holen, Quest 52 abgeben, Quest 53 | läuft |
| `20_vilya` | S11 | Vilya aus ihrem Haus holen, Quest 54, den Hauptmann am Westtor besiegen | läuft |
| `21_waldfeste` | S11 | zur Waldfeste, Quest 55, das Tor in die Wüste | läuft |
| `22_khorad_nur` | S11 | Torwächter und Orkschamane von Khorad-Nur, Dämonenhorn: Quest 55 endet, Quest 56 beginnt | läuft |
| `23_braverock` | S11 | Lara Aisha (`res:18239`, Quest 56 endet), der Spitzel Pry (`res:18243`), Quest 57 beginnt, zur Taverne der Hauptstadt (2506,2194) | läuft |
| `24_kanalisation` | S11 | in die Taverne, hinter Pry her über drei Ebenen der Kanalisation ins Lager der Rebellen, Prinz Valor (Quest 57 endet, 58 beginnt), Shareefa (Quest 58 endet, 59 beginnt) | läuft |
| `25_klosterfeste` | S12 | der Teleporter im Lager (152,4298) in die Hauptstadt, rund 2.150 Zellen zur Klosterfeste, die Oberin (`res:18245`): Quest 59 endet, Quest 50 beginnt | läuft |
| `26_bibliothek` | S12 | die Eisriesen der Klosterfeste, durch den Keller (5.7, hinaus über 5.7.3) und den Teleporter 5.8 in die Bibliothek der Ahnen | läuft |
| `27_buch` | S12 | the hologram (`res:18213`; its trigger `KellerEing50` covers only 3987..3988,6276..6278, so the route walks with radius 1) and the book, then Shareefa: Quest 61 begins | läuft |
| `28_luft` | S12 | out through the cellar exit 5.7.4 to the click area of the element of air (`area 857 1755`) | läuft |
| `29_feuer` | S13 | the ice dragon (`res:17563`), its rune and the teleporter back to the world, the caves 6.4a to 6.4d, the fire dragon (`res:17564`), the element of fire (`area 1740 4192`), out over the dragon's teleporter | läuft |
| `30_staudamm` | S13 (65) | the peat cutter (`res:18306`, `Init65`), his rune and the swamp teleporter, the pump switch of the dam in the mine 6.3 (`SwitchPump65`) | läuft |
| `31_wasser` | S13 | the drained fortress through the caves 6.3c and 6.3d, the element of water (`area 200 3299`) | läuft |
| `32_erde` | S13 | cave 6.2, the dark elf `res:17573` with the key to the locked door, the Medusa guard that holds the second door, the element of earth (`area 4513 489`) | läuft |
| `33_shareef` | S13 | Shareefa offers `DlgShareef67` (`expect dialog`) | läuft |
| `34_stein5` | S14 | Shareefa (`DlgShareef67`, `Init67`): Quest 67 begins | läuft |
| `35_hoehlen` | S14 | through the caves 6.5a to 6.5d to Shaddar's tower, the only way there on foot | läuft |
| `36_keller` | S14 | the cellar (group 67), Shaddar's diary, the fifth element | läuft |
| `37_lager` | S14 | back through the caves, the tavern and the canals to the rebel camp: `DlgShareef71`, `DlgPrinzValor71` (`Init71`), Quest 71 begins | läuft |
| `38_hohenmut` | S14 | through the camp teleporter into Hohenmut, through the palace gate, DeMordrey and the guards fall, Valor offers `DlgPrinzValor72` | läuft |
| `39_schmiede` | S15 | `DlgPrinzValor72` (`Init72`), three teleporters down to the forge, Shareefa lays the five elements, Quest 73 begins | läuft |
| `40_symbol` | S15 | the sacred symbol, `DlgShareef73`, the gate to the throne hall, `DlgShareef74` offered | läuft |
| `41_herz` | S16 | `DlgShareef74` (`Init74`), the plinth, horn and demon (`hunt`), the heart (`TakeHeart74`), the portal up to the palace, Shaddar's trap, Alcalata (`touch`, film of act IV, then `DlgMagier81`): Quest 81 begins | läuft |
| `42_turm` | S16 | the chain of caves 6.5a to 6.5d again (as `35_hoehlen`) to the tower door and into the tower | läuft |
| `43_finale` | S16 | the trigger area `AutoSavevorShaddar` and the teleporter `tpreinHQ_Finale_2` (`gate 4969 1761 6300 1425`) up to the priests | läuft |
| `44_vilya` | S16 | the seven priests (group 81) and Shaddar (`res:17548`, death function `GAMEFINALWIN81`) | läuft |
| `45_ende` | S16 | the end film (`await movie`), back to the main menu (`await menu skip`), Extras, `click credits`, a shot of the credits | läuft, endet hier |

## Lücken

No `gap` line stops the run: it ends on the credits screen (`45_ende`, SAC-6026) after the end film. What is left, `docs/plan.md` step S17: seeds 2 to 8 to the credits, zero helps (SAC-6294, table under "Hilfen") and all classes (the run uses `protect on` and the helps count in the final line). The stops are listed under "Hilfen" and "Andere Heldenklassen"; cards SAC-6292 to SAC-6298 hold the work.

- Quest 81 and the end: `InfoPlayer 6` (`GAMEEND_WIRKLICH81`) was not implemented. The original calls the leave routine `0x756250` from the handler `0x4AE350` (the same routine as the Esc menu's "leave"), so the engine goes back to the main menu once the end film (`GameEnd`, movie 2) is over (`GameScriptHost::take_leave_game`, `GameShell`). The credits are the first line of the Extras menu, `click credits` (a route target next to `extras`).

- Two things stopped the long run where no fixed route step could: a key that lay too far off to be clicked (`loot` now walks up to a thing whose pickup runs a script), and a big spider that the autopilot had given up on while it still kept the hero from passing (it is fought again).
- `touch <name>` also uses a named container (the pump switch `res:SCHALTER_STAUDAMM`): he clicks it until it is open, at most 15 times, else the run stops there. A foe who covers all of it in the picture he strikes first (`Autopilot::open_container`, the same for `open`, SAC-7760). `expect dialog <creature> <function>` checks which dialog a figure offers.
- `buy` without a place picks the nearest merchant however far he is, and the hero then walks blindly towards him: give it the place.
- `talk` und `touch` zählen den Klick, wenn die Kreatur danach weg ist (Dämonenhorn `res:18238`: `Cinematic2` beginnt Quest 56 und entfernt sie), `22_khorad_nur` nutzt es.

### Auferstehung und Wegpunkte im Lauf noch ungenutzt

Seit Karte 3606 steht ein gefallener Held am Heimatpunkt auf, den die Skripte versetzen (`module-combat.md` "Auferstehungspunkt"), und die Wegpunkte lassen sich benutzen (`module-interact.md` "Wegpunkte"). Die Routen sind damit nicht neu gefahren, keine nutzt ein Tor. Die Abschnitte 09 und 10 kommen dem Tor von Porto Vallum nahe; ob eine Route eine Torzelle betritt, ist nicht gefahren. Tritt der Held darauf, hält er an und die Liste geht auf; der Autopilot soll sie dann mit Esc schließen, auch das ist nicht gefahren. Für später: die Lösung macht vor Romata Nebenaufgaben um Bellevue, die Seraphim ginge dann mit höherer Stufe als jetzt (3 bis 5) auf die Straße.

### Auf dem Weg gesehen, noch ohne Folgen im Lauf

- Wer mit einem Spielstand von vor Karte 3592 schon Räuber getötet hat, kann Quest 9 dort nicht mehr abschließen: deren Todesfunktionen liefen nie.
- Wer mit einem Spielstand von vor Karte 3605 schon mit Wilbur gesprochen hat, bleibt vor Prinz Valor stehen: `Exit43` lief, ohne ihn anzuwerben, und Wilbur hat keinen Dialog mehr.
- Die Wege der Abschnitte 12 und 13 stammen aus einer groben Wegsuche über die ganze Karte, nicht aus der Komplettlösung.

## Erledigt

- Goldhaufen aus Skripten bringen Gold, und die Funktion 41 eines direkt gegebenen Gegenstands läuft (Karte 3614, `module-interact.md`).
- `GroupGoto` und Wiederaufstehen (Karte 3603, `module-script.md`): nach dem Tod der Magierin laufen die übrigen Räuber ins Lager, und eine Todesfunktion mit `SetHP` stellt ihre Kreatur wieder auf.
- Beim Verrat fällt Wilbur (Karte 3651): `SetGroupState`, `SetHP` und `Attack` wirken, seine Leiche bleibt zum Ansprechen liegen (`module-script.md`). Die Wachen sind seitdem auch dem Helden feind; der Lauf durch die Abschnitte 16 und 17 ist damit noch nicht wiederholt.
- DeMordrey stand am Boden im Mauerwerk seines Hauses (Karte 3611): die Exe führt auch das Erzeugen durch die Bewegung, die vom Mauerwerk auf Stockwerk 1 setzt (`module-game.md`).
- `SetTimer` und `DelTimer` (Karte 3612, `module-script.md` "Zeitgeber"): `Cutscene1` läuft.
- Beuteschilder lagen im Treffertest vor den Gegnern (Karte 3613): ein Gegner geht vor, mit Alt der Gegenstand (`module-interact.md`).
- Gegenstände, die Skripte in die Welt legen, lassen sich aufheben (Karte 3607), samt Funktion 41 und Bedingung 3A (`module-interact.md`).
- Wilbur folgt nicht (Karte 3605): `SetNPCState` 37, 4B, 71, 39 und 65 werben an und entlassen, Bedingung 40 fragt das Gefolge (`docs/module-game.md` "Gefolge"). Damit öffnet `OMO42BewegeSoldat42` den Weg an der Wache vorbei.
- Weg aus der Kapelle in die falsche Richtung (Karte 3593): nicht die Wegsuche, sondern der Treffertest. Er gab einem Klick vor die Tür das Stockwerk der Kapelle, das Original nimmt den Boden (`docs/module-game.md` "Zelle unter dem Mauszeiger").
- Klicks auf Brücken (Karte 3601): der Treffertest rechnete mit der gezeichneten Bodenhöhe, unter einer Brücke also mit der des Flussbetts, und ein Klick auf die Fahrbahn fand keine Zelle. Er rechnet jetzt wie die Exe mit der Standhöhe (`docs/module-game.md` "Zelle unter dem Mauszeiger").
- Gegenstände, die ein Skript dem Helden direkt gibt (Karte 3602): Romatas Brief an Treville (Typ 6100) ging seitdem in den Rucksack; seit Karte 3689 steht er wie im Original nur für das Questbuch vor (`module-interact.md`).
