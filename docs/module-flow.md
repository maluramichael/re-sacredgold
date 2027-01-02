# Paket flow: Sitzung vom Menü ins Spiel, Skript-Host, Kreaturen und Objekte

Stand 05.12.2026, GOG 2.28. `sacred.exe` ohne `-preview` startet jetzt die Spielsitzung: Logo-Filme, Hauptmenü, Heldenwahl (Klasse, Name, Schwierigkeit), Ladebildschirm mit echtem Fortschritt, Intro beim neuen Spiel, das Spiel mit dem gewählten Helden an der Startzelle seines Skriptbaums und ein Esc-Menü (weiter, Hauptmenü, beenden). Das Startskript und die Sektorfunktionen um den Helden füllen die Welt mit Kreaturen und Objekten, die als Granny-Modelle in der Welt stehen und umherlaufen. Kein Kampf (Paket rules), keine Dialoge, kein Questbuch.

"Belegt" heißt: an den Spieldaten oder im laufenden Programm nachgeprüft (`tests/test_flow.cpp`, Fall in Klammern, oder Messung). "Übernommen" heißt: aus OpenSacred `docs/re/*.md` und `docs/02-data-formats.md` (dort am Code der GOG-Exe gelesen), hier nicht selbst in Ghidra geprüft, kein Code übernommen. "Vermutet" heißt: eigene Festlegung oder Ableitung ohne Beleg. Bauweise (Zustandsautomat mit Aufträgen, Testskript in Teilschritten) aus den eigenen Projekten re-silver (`engine/game/shell_flow`) und re-gruntz (`engine/flow/script`).

## Dateien

| Ort | Inhalt |
|---|---|
| `engine/flow/flow.h/.cpp` | `SessionFlow`: Zustände Logos, Menu, Loading, Movie, Playing, GameMenu, Quit; Ereignisse und Aufträge (Filme, Laden, Spiel betreten, verlassen, beenden), ohne Fenster |
| `engine/flow/script.h/.cpp` | Testskript der ganzen Sitzung: Klicks auf Bildpunkte, Menüziele und Figuren, Tasten, `await` auf Zustände, Spielbefehle, Bildaufnahmen |
| `engine/game/session.h/.cpp`, `session_data.h/.cpp` | `GameSession`: Laden in Schritten, Spieldaten, Held, Interpreter mit Host, Spielobjekte, Sektorfunktionen, KI; `update(dt)` je Bild |
| `engine/game/script_host.h/.cpp` | `GameScriptHost` (alle Methoden von `script::ScriptHost`), FillSector, SpawnValues, MakeGroup, `SectorRunner` (Init/Enter/Verlassen der 3 x 3 Sektoren) |
| `engine/game/actors.h/.cpp` | `Creature`, `WorldObject`, `Population`, Typdaten (`ActorTypes` aus Items.pak und Creature.pak), Flagwort aus den Marken |
| `engine/game/actor_ai.h/.cpp` | `CreatureBrain`: Takt der Welt, Wachen und Schlafen, Umherlaufen nach dem Flagwort, Skriptwege |
| `engine/game/start.h/.cpp` | erweitert: `hero_script_tree`, `hero_tree_name`, `make_hero_setup` (Held jeder Klasse) |
| `engine/scene/actor_models.h/.cpp` | `ActorModels`: Modellzwischenspeicher mit Speicherbudget, Bewegungen Stehen, Gehen, Laufen |
| `engine/scene/actor_scene.h/.cpp` | `ActorScene`: Held, Kreaturen und Objekte als bewegliche Objekte der Welt (Liste 3), Sichtbarkeit nach Gebäudezustand |
| `app/game_shell.h/.cpp` | die Sitzung in `sacred.exe`: Fenster, Renderer, Filme, Frontend, Ton, Spiel, Esc-Menü, Testskript, Messung |
| `tests/test_flow.cpp` | 5 Fälle, 60 Prüfungen |

`engine/flow` und `engine/game` haben keinen Windows-Header; die Zustandswechsel und die ganze Spielsitzung laufen im Test ohne Fenster.

## Ablauf

| Zustand | Was läuft | Weiter |
|---|---|---|
| Logos | `MovieCue::Startup` (ASCARON, OEM), überspringbar | Hauptmenü |
| Menu | `Frontend` (engine/ui): Hauptmenü, Untermenüs, Optionen, Heldenwahl | "Spiel starten": Loading |
| Loading | Ladebildschirm des Frontends, `GameSession::load_step` je Bild (höchstens 12 ms je Bild), Balken = echter Fortschritt | Intro (Movie) oder Playing |
| Movie | Intro des Feldzugs beim neuen Spiel, Filme aus Skripten (InfoPlayer, GameEnd) | Playing |
| Playing | Spiel: Linksklick läuft, Bild auf/ab zoomt, Esc öffnet das Esc-Menü | GameMenu |
| GameMenu | Spiel angehalten, Kasten mit "Weiter spielen", "Hauptmenü", "Spiel beenden" | Playing, Menu, Quit |

- Belegt (`docs/module-video.md`, an der Exe gelesen): beim Programmstart nur die Logos (Nummer 13), das Intro erst beim neuen Spiel. Übernommen: das Original spielt es über den Skriptbefehl `InfoPlayer` Modus 23 (Unterwelt 24).
- Belegt (`flow_session_seraphim`, Aufträge des Hosts): bis zum Spielstart laufen beim Seraphim zwei `InfoPlayer`-Datensätze, einer davon mit Modus 23; der Host gibt genau einen Filmauftrag, das Intro (MovieCue 1). Die Sitzung spielt nach dem Laden die Filme, die die Skripte verlangt haben; nur wenn keiner verlangt wurde, das Intro des Feldzugs (`MovieCue::Intro`, beim Unterwelt-Feldzug `UnderworldIntro`, eigene Festlegung als Rückfall).
- Feldzug: Ancaria nimmt `bin/TYPE_NPC_<Klasse>`, der Unterwelt-Feldzug `bin/Addon/TYPE_NPC_<Klasse>` (Verzeichnisse belegt: alle acht Klassen in beiden Bäumen vorhanden, auch Zwerg und Dämonin in den Ancaria-Bäumen). Das Frontend meldet den Feldzug neu im Ereignis `StartGame` (`underworld_campaign`).
- Esc-Menü: eigene Gestaltung mit den Bausteinen des Originals (Rahmen, Knöpfe), eigene Wörter; das Esc-Menü des Originals ist nicht gelesen.
- Die Hauptmenü-Ansicht ist die des Addons wie im Original 2.28 (`docs/module-ui.md`), `-look sacred` wählt die des ersten Spiels.

## Laden

Schritte (`GameSession::load_step`): Spieldaten (alle Tabellen über `GameData::load`), Held und Skriptbaum, Startskript mit QuestCode, Startposition, je ein Sektor der 3 x 3 um den Start (laden, Init, Enter), Abschluss. Davor einmal je Programmlauf die Welt (`WorldData`, Texturseiten, Hintergrundfaden, Modellzwischenspeicher), danach die Darstellung und das Vorladen aller Modelle im Umkreis von 96 Zellen um den Start.

Belegt: Seraphim in 14 Schritten, 0,14 bis 0,20 s für die Sitzung; 26 Modelle um den Start in 21 bis 40 ms; der Fortschritt steigt streng bis 1 (`flow_session_seraphim`).

## Skript-Host

`GameScriptHost` setzt alle Methoden von `script::ScriptHost` um. Kreaturen und Objekte entstehen mit Herkunft (Startskript, Init, Enter, Füllung, Skript) und dem Sektor ihrer Funktion.

| Typ | Befehl | Umsetzung | Herkunft |
|---|---|---|---|
| 1 | `CreateNPC` | Kreatur: Typ (Items.pak-Platz), Ausrüstung (gemerkt, nicht gezeichnet), Zelle oder DefPos (Mitte `(Zelle + 0,5) * 53,66563`), Ebene, Richtung (ohne: `rand() % 361`), Gruppe, Flagwort aus den Marken, 08/0E feindlich/friedlich, Dialog (09), Todes- und Sichtfunktion (05, 60; `module-script.md`) | übernommen, docs/02 §7.3 |
| 8 | `CreateObj` | Objekt: Typ, Zelle (04) oder Zelle unter dem Weltpunkt (20), Weltpunkt des Modells, Richtung (nur über 0, sonst Items.pak `+0x57`), Auslöser (29), Inhalt (41); 61/62 ohne 8E: Gegenstand an den Helden (gezählt) | übernommen, docs/02 §7.3 |
| 3 | `SetNPCState` | Dialog (09), Modusmarken setzen das Flagwort, 08/0E, 05 und 60 | übernommen, docs/re/spawning.md, docs/re/ai.md |
| 7 | `EquipNPC` | Gegenstand an die Ausrüstung | übernommen |
| 45 | `StartPosition` | Startzelle und Ebene des Helden | belegt für alle 16 Bäume (`flow_classes_start`) |
| 46 | `Teleport` | Kreatur sofort an die Zelle, "hero" setzt den Helden | übernommen |
| 55 | `DelNPC`/`DelOBJ` | entfernt Kreaturen und Objekte des Namens | übernommen |
| 72 | `NPC_Goto` | Weg der Kreatur (gerade Linie, sonst Wegsuche wie beim Helden), nachgeholt, sobald die Sektoren geladen sind | belegt: der Novize 679 aus `QIS_OnEnter1` läuft nach (3237, 2514) |
| 51 | `FillSector` | Zufallsfüllung, siehe unten | übernommen, docs/re/spawning.md "FillSector" |
| 100 | `SpawnValues` | Dichte, niedrigste und höchste Stufe je Sektor (Zustand) | übernommen |
| 115 | `MakeGroup` | Ausrüstungsregeln des laufenden Enter gesammelt, vor jedem Enter geleert (für das Paket rules) | übernommen |
| 127, 128, 129 | `PlayMusic`, `PlayJingle`, `SetScriptSoundControle` | Auftrag an den Ton (Name ohne `SOUND_FX_` über die Musiktabelle, sonst Kennung): `PlayMusic` blendet auf das Stück, `PlayJingle` spielt es einmal darüber, 129 hält die Gebietsmusik an bzw. gibt den Strom zurück (`flow/soundtrack.h`, `module-audio.md` "Gebietsmusik") | an der Exe belegt; Namen der Operanden vermutet |
| 132 | `InfoPlayer` | Modus 23 Intro, 24/25 Unterwelt, 100 bis 103 Akte 1 bis 4: Filmauftrag an den Ablauf | übernommen, docs/module-video.md |
| 120 | `GameEnd` | Abspannfilm | übernommen |
| 17, 18 | `AddExp`, `AddGold` | nur Zustand (Summen) | |
| 104 | `PlaySound` | Ton nach Namen, eine Zeile zur Zeit (`module-script.md` "Verhalten, Animation, Ton und Szene") | übernommen |
| 53, Quests | `QuestBook`, Questereignisse | Logbuchzeilen und Questzustand als Zustand; Variablen, Questflags, DefPos und Dialogtabelle führt der Interpreter | |
| 24 | `GroupIsDead` | wahr, solange keine lebende Kreatur die Gruppe trägt | |
| 41 | Blockwähler | Block 1 gilt (Anfangszustand jedes Dialogs) | vermutet |
| übrige | Auslöser (4, 5, 48 bis 50), Zustände (2, 73), Kompass (63, 64), Symbole (86, 97), Zeitgeber (56, 57), Kino (134), ... | gezählt (`HostStats::world_ops`), ohne Wirkung | offen |

Weltbedingungen (`test_condition`) antworten wie ein frisches Spiel mit "falsch", Netzspiel nein.

### Zahlen (belegt, `flow_session_seraphim`, `flow_classes_start`)

- Startskript des Seraphim: **464 Kreaturen und 2.005 Objekte**, wie `docs/module-script.md`. Bis zum Spielstart laufen 493 `CreateNPC` und 2.014 `CreateObj` (davon 29 und 9 aus den Sektorfunktionen), alle mit Lage; kein Gegenstand geht an den Helden.
- Sektorfunktionen der 3 x 3 Sektoren um 50,39: 9 Init, 9 Enter, 8 Init-Kreaturen (vier Goblins in 51,39 und zwei Diebe in 50,40 unter ihnen), 21 Enter-Kreaturen (Novizen, Huhn, Schweine, Bauern, Bürger), 96 Füllkreaturen (72 Hasen 516, 17 Variante 592, 7 Variante 593: "etwa zehn Hasen je Sektor", wie OpenSacred `docs/re/spawning.md` "The start of the Seraphim"), 9 Enter-Objekte; zusammen 589 Kreaturen und 2.014 Objekte.
- Um den Start (±96 Zellen): 116 Kreaturen und 22 Objekte, alle mit Granny-Modell in models.pak; dazu 7 Effekte (Kategorie 12, `FX_FIRE_L`) ohne Modell.
- Alle acht Klassen in beiden Feldzügen starten an der Zelle ihres Startskripts, die Zelle ist auf ihrer Ebene begehbar, das Modell der Klasse liegt in models.pak: Ancaria Seraphim (3236, 2511, 1), Gladiator (3790, 349, 0), Kampfmagier (3292, 2508, 0), Dunkelelfe (3442, 2698, 0), Waldelfe (3440, 2703, 0), Vampirin (3500, 2477, 2), Zwerg (3470, 2779, 0), Dämonin (352, 1722, 0); Unterwelt alle acht (6265, 3864, 0). Die Ancaria-Startskripte setzen 463 bis 476 Kreaturen und 2.004 bis 2.021 Objekte, die Unterwelt-Startskripte 262 und 2.275.

### FillSector (übernommen, vereinfacht)

Nach OpenSacred `docs/re/spawning.md` "FillSector" (0x47C610), die Dichte selbst an der Exe gelesen (`fill_density`, 08.12.2026): `a` bis `b` je `area` Zellen, ganzzahlig um die Dichte d des Sektors in Prozent geändert (`0x47CDF5` bis `0x47CECF`; bei `a = b` zählt unten bzw. bei negativem d oben nur d / 2). Ein Held höchstens auf der niedrigsten Stufe des Sektors bekommt den unteren Wert, ab der höchsten den oberen, dazwischen einen Wurf (`0x47D3D4`). Offen: die Zuschläge der Schwierigkeit auf die beiden Sektorstufen. Faktor 0,8 (`SpawnAnimalsSP`), wenn die erste Zeile Klasse 3, 4 oder 6 hat, sonst 1,2 (`SpawnEnemysSP`; Werte laut OpenSacred, die Stellen in `Balance.bin` sind hier nicht gelesen). Zahl `4096 * Dichte / area`, mindestens 1. Typ nach Gewicht (`rand() % Summe`, erste Zeile, deren Gewichte bis dahin die Zahl erreichen). Zelle: bis zu 50 Versuche, begehbar mit drei weiteren in Folge entlang einer Achse (hier nur innerhalb des Sektors). Varianten: ein Viertel der Hasen wird 592 oder 593, ein Neuntel der Krähen 589 oder 590. Feindlich setzt Bit 0, friedliche Tiere bekommen 0x40 oder 0x10 nach ihrer Liste.

Rudel (selbst gelesen, Karte 3608, `engine/game/fill_packs`): drei Zähler je Lauf bestimmen, wer anführt (`0x47D755` bis `0x47DD6B`; Goblinkrieger 4 oder 5 Plätze, Diebe 3 oder 4, Wölfe 2 bis 4, Dunkel- und Eiselfen 4 bis 8, einige Typen führen immer). Ein Anführer verlangt 2.000 Zellen Abstand zu jedem früheren (`0x47DEE5`, verglichen werden Zellen), also stellt ein Lauf nur den ersten auf und lässt jeden weiteren fallen. Danach rückt, wer die Klasse des Anführers teilt, auf eine begehbare Zelle höchstens zwei neben ihn, bis die Plätze voll sind (`0x47E14E` bis `0x47E3C7`). Belegt (`combat_pack_slots`, `combat_fill_packs`): in den neun Sektoren 45 bis 47, 42 bis 44 standen im laufenden Original mindestens 130 feindliche Kreaturen (in dreien hatte die Heldin vor der Zählung gekämpft), in den meisten Sektoren ein Rudel von fünf oder sechs beieinander; die Engine macht 135 (vorher 147). In Verliesen sind es halb so viele Plätze, auch im Zähler (alle Zweige enden in `0x47DD6B`). Verlies ist ein Sektor, in dessen 256-Byte-Anhang aus `sectors.wldx` ein belegter Eintrag die Art 4 hat (`0x622E20`, Zeiger `+0x17C` gesetzt bei `0x638081`; 2.428 von 6.050 Sektoren; `combat_dungeon_packs`). Anführer und Nachrücker teilen eine Gruppennummer, die den Alarm trägt (`module-combat.md` "Gruppenalarm").

Stufe und Waffen: `module-combat.md`. Abweichungen (eigene Festlegung): keine Champions und Bosse beim Füllen, keine Respawn-Zeiten, keine Krabben und Fische in den Gewässern, kein `ReplaceSpawn`.

### Kept creatures (SAC-9333, read in the exe)

What a fill made and is still alive when the hero leaves comes back with him, what he killed does not (`engine/game/kept_creatures`, tests `kept_creatures_*`).

- **Who is kept** (`0x4954C0`): only creatures of the fill (`0x480D40` marks them, `+0x2B8` bit `0x80`), alive, with more than 1 health (`0x495848`), and not of class 5 in `Creature.pak` (`0x426A80`). Creatures that the Enter function of a script made are removed and made again by it.
- **What is kept:** a record of 48 bytes with type, flags, equipment, level, spell, group, champion mark, side and place, in a list at the sector (`+0x5A0`), and the time of leaving (`+0x59C`, written at `0x495A12`). The time is only written when a creature was kept, and a later leaving empties the list but not the time. So a camp that was killed to the last before the first leaving is filled again, one that was emptied after a return stays empty.
- **When a sector fills** (`0x47C610`): not while it has a time and the last fill was in its own area (`0x47CD02` to `0x47CD18`; area: keyx `+0x2C0`, last area: `0x94E080`). A fill in another area drops the lists and times of all sectors outside of it (`0x47CD5A` to `0x47CDEF`). `FillRegion` shares this code. After the Enter function `0x4939F0` puts the kept creatures back.
- **Network game** (`0x182EBEC`): keeps nothing, every entering fills.
- **Saves:** the original writes time and list with the sector (`0x623240`, mark `0x01234321`), our save has the section `KEPT` (`module-savegame.md`). The kept creatures of an original save are not read yet: its sectors fill at the first entering.

**Deviation:** the record of the original has no health, its survivors come back unhurt. Here they keep their wounds, only the original mode heals them (`SessionConfig::survivors_heal`). The times after which a sector fills again although it was left (respawn) are missing, and the horse of a rider is not treated apart.

### Sektorfunktionen (übernommen, angepasst)

`Sector%d%03dInit` einmal, `...Enter` bei jedem Betreten, für die 3 x 3 Sektoren um den Sektor des Helden; beim Verlassen gehen die Kreaturen und Objekte der Enter-Funktionen und Füllungen des Sektors, die lebenden der Füllungen kommen wieder ("Kept creatures"; docs/re/spawning.md "The sectors' functions"). Abweichung: die Funktionen laufen erst, wenn der Sektor geladen ist (der Hintergrundfaden lädt ihn ohnehin für die Ansicht), höchstens zwei Sektoren je Bild; beim Laden der Sitzung sofort. Die Regionsfunktionen (`Region<n>Init`, `Enter`, `Exit`) laufen mit (docs/module-script.md "Regionsfunktionen").

## Kreaturen

Typdaten: Modell aus Items.pak `+0x37`, Kategorie `+0x2E`, Klasse und Geschwindigkeit aus Creature.pak (`+0x26` Gehen, `+0x28` Laufen; ohne Satz 100 und 200), Tempo = Wert · GameSpeed · 130 / 100 (übernommen, `docs/re/movement.md` "The speed").

KI ohne Gegner (`CreatureBrain`, übernommen aus `docs/re/ai.md`, vereinfacht): Entscheidungen auf einem Takt der Welt von 0,1 s (belegt: 599 Takte in 60 s Spielzeit), Bewegung in jedem Bild; wach bis 1.500 Einheiten entlang x und 1.000 entlang y vom Helden. Wildtiere fliehen unter 300 im Lauf und schlendern mit 1/101 je Takt um ihre Heimat, Nutztiere weichen unter 200 auf den Spiegelpunkt aus, Wachen schlendern bis 200 um den Posten und kehren über 90 zurück, 0x800 und 0x1000 stehen, Kategorie 0x20 bewegt sich nie, Kreaturen mit Dialog stehen still; feindliche Kreaturen machen beim Umsehen des Helden (alle 0,3 s) zwischen 800 und 1.875 Abstand Leerlaufschritte. Enter-Kreaturen ohne Marken bekommen beim ersten Takt 1, 0x20, 0x10000000 oder 8. Vermutet: Bürger (8, 0x400) schlendern wie Wachen bis 200 um die Heimat. Wege sind gerade Linien über begehbare Zellen geladener Sektoren, sonst bleibt die Kreatur stehen; Skriptwege suchen wie der Held. Belegt in 60 s Spielzeit um den Start: 51 Wege begonnen, 3 verworfen.

## Darstellung

- Modelle aus models.pak über `ActorModels`: ein `SceneModel` je Modellname, von allen Kreaturen dieses Typs geteilt; Bewegungen Stehen (Plätze 1 bis 13), Gehen (27 bis 39, sonst Läufe), Laufen (40 bis 52, sonst Gänge), jeweils der erste belegte Platz (Reihen übernommen aus `docs/re/motions.md`, ohne Waffenklasse vermutet). Bewegungen werden zwischen Modellen geteilt.
- Speicherbudget 160 MB für die Modelle (32-Bit-Prozess, Texturen liegen getrennt in den Texturseiten): darüber werden die am längsten unbenutzten Modelle freigegeben, nie eines aus den letzten 5 s; höchstens zwei neue Modelle je Bild. Belegt (`flow_scene_actors`): mit 1 MB Budget bleiben sechs Modelle (3,8 MB) nach 3 s alle, nach 10 s werden alle freigegeben.

### Memory over a long session

Caches that live as long as the session give memory back (SAC-6352, `tests/test_cache_budgets.cpp`). Trimming happens between two pictures, what was unused for longest goes first.

| Cache | Budget | Before |
|---|---|---|
| models and their motions, `ActorModels` | 160 MB, real sizes, a shared motion counted once | motions loaded later were not counted, but subtracted when their model went; the poses of the bone lookups kept motions for ever |
| decoded textures, `TextureLookup` | 32 MB | no limit |
| pictures of the items, `hud::ItemPictures` | 24 MB | no limit |
| decoded sounds, `SoundBank` | 48 MB | no limit (sound is off in the autopilot, a player's session grew) |
| sectors of one search, `plan_march` of the autopilot | 96 sectors | every sector the search touched, until its end |

The line `Bilder/s` in `sacred.log` names the first three.

- Gezeichnet wird nur, was im Bild liegt und in einem geladenen Sektor steht. Kreaturen und Objekte liegen in Liste 3 ihrer Zelle wie der Held; Statics späterer Zeilen verdecken sie. Untereinander verdecken sich die Modelle über den Z-Puffer: neu `SceneModel::world_depth` (Z mit dem Abstand des Fußpunkts zum Betrachter), sonst würde ein später gezeichnetes Modell am früheren hängen bleiben.
- Ebenen (übernommen, `docs/re/drawing.md` "Buildings: masks and layers"): Objekte und Kreaturen der Ebene 0 immer, die eines Stockwerks n nur, wenn der Gebäudezustand die Ebene n zeigt, bei offenen Gebäuden (Flag 0x400) immer. Belegt (`flow_scene_actors`): die Kreatur auf Ebene 1 der Kapelle bei (3237, 2514) ist mit der Heldin drinnen sichtbar, nach dem Hinausgehen verborgen; ohne diese Regel stand die Novizin sichtbar auf der Außenwand.
- Objekte stehen am Weltpunkt (20) auf der Standhöhe ihrer Zelle auf ihrer Ebene, in Ruhelage (Türen geschlossen), ausgerichtet nach ihrer Richtung (übernommen, docs/02 §7.3). Texturnamen, die nicht in texture.pak stehen (`Chest`, `door_flat7a` um den Start), nehmen den Eintrag aus Items.pak `+0x08` (OpenSacred docs/02 §4: "overridden by the index from Items.pak +0x08", dort community-reported; hier nur als Rückfall, vermutet). Belegt am Bild: die Truhen erscheinen damit texturiert statt weiß.
- Belegt (`flow_scene_actors`, Software-Renderer 960 x 540): im Dorf in 50,40 zeichnen sich 7 Kreaturen (mit der Heldin) und 3 Objekte, 7.758 Pixel ändern sich durch die Modelle.

## Testskript

`sacred.exe -script "..."` (Schreibweise im Kopf von `engine/flow/script.h`): `await ZUSTAND`, `click X Y`, `click campaign|underworld|options|extras|exit|start|back|resume|menu|quit`, `vclick X Y` (virtuelle 1024 x 768), `hero N`, `key esc|enter|space|up|down|left|right|i|c|l|m|backspace|delete|f10|pgup|pgdn` (`f10` schaltet das interne Menü um, auch im Hintergrundmodus; `pgup` und `pgdn` wechseln seine Reiter), `skip`, `walk CX CY [E]`, `cell CX CY`, `cam CX CY`, `follow`, `zoom Z`, `shot DATEI`, `quit`; Zeiten `+ms:` nach dem vorigen Schritt oder `t=ms:` ab Beginn. Mit Skript läuft die Zeit in festen Schritten von 1/60 s und Eingaben von Hand zählen nicht (`-realtime` und `-script-input` heben das auf). Weitere Optionen: `-no-logos`, `-no-intro`, `-class N` (gleich ins Spiel), `-uw` (Unterwelt-Feldzug mit `-class`), `-look sacred`, `-mute`, `-zoom z`.

Beispiel (Bilder unten):

```
sacred.exe -res 1920x1080 -vsync 0 -script "await logos; +1000:skip; +1000:skip; await menu; +200:click campaign;
  +2500:hero 1; +1000:shot hero.bmp; +300:click start; await loading; +30:shot loading.bmp; await movie; +1500:skip;
  await game; +3000:shot chapel.bmp; +100:walk 3237 2527; +6000:shot square.bmp; +100:cam 3234 2572;
  +3000:shot village.bmp; +100:follow; +300:key esc; +600:shot esc.bmp; +200:click menu; +300:click yes; await menu;
  +1500:click campaign; +2500:hero 3; +300:click start; await movie; +1500:skip; await game; +4000:shot dwarf.bmp; quit"
```

## Tests (`tests/test_flow.cpp`)

| Fall | Prüft |
|---|---|
| `flow_states` | alle Übergänge ohne Fenster: Logos, Menü, Laden, Intro (Ancaria 1, Unterwelt 12), Spiel, Esc-Menü hin und zurück, Kapitelfilm, zurück ins Hauptmenü, Beenden, Laden fehlgeschlagen, ohne Logos, ohne Intro |
| `flow_script` | Lesen, Fehler bei unbekanntem Befehl und Ziel, `await` hält die Zeit an, Klicks in Teilschritten, Spielbefehl, Bild, Esc, Ende |
| `flow_session_seraphim` | Laden in Schritten, Startzelle, Modell, 464 Kreaturen und 2.005 Objekte, Intro aus InfoPlayer 23, Sektorfunktionen, Füllungen, Modelle aller Kreaturen und Objekte um den Start, KI-Takt, Kreaturen laufen, Novize läuft seinen Skriptweg |
| `flow_scene_actors` | Bild über den Software-Renderer, Sichtbarkeit nach Gebäudezustand, Speicherbudget |
| `flow_classes_start` | 16 Starts (8 Klassen, 2 Feldzüge) |

## Leistung

Entwicklungsrechner, NVIDIA GeForce RTX 3090, Direct3D 9, 1920 x 1080, VSync aus, Hintergrundmodus, die Seraphim läuft aus der Kapelle über den Platz ins Dorf von 50,40 (Sektorwechsel mit neuen Enter-Funktionen), Werte je 2-s-Fenster: **154 bis 222 Bilder/s**, mittlere Bildzeit 4,5 bis 6,5 ms, längste 6 bis 10 ms (einmal 48 ms beim Sektorwechsel), 6 bis 14 Kreaturen und bis zu 7 Objekte gezeichnet. Davon Zeichnen auf der CPU 4,2 bis 6,1 ms (Welt und Modelle, die Modelle mit Häutung auf der CPU etwa 0,4 ms je Modell), Spiel 0,01 bis 0,03 ms, Sammeln 0,1 bis 0,2 ms. Das Ziel 60 Bilder/s ist erreicht. In einem zweiten Lauf, während im Vordergrund ein 3D-Spiel die Grafikkarte belegte, kamen sowohl die Sitzung als auch die unveränderte Prüfansicht `-preview game` nur auf 20 bis 40 Bilder/s (Present wartete 30 bis 37 ms auf die Karte); das ist keine Eigenschaft der Engine.

## Bilder

Unter `docs/images/`, aufgenommen mit dem Testskript oben im Hintergrundmodus über Direct3D 9 in 1920 x 1080, BMP mit ffmpeg nach PNG:

| Bild | Zu sehen |
|---|---|
| `game-session-hero-choice.jpg` | Heldenwahl aus dem Hauptmenü per Testskript, Seraphim gewählt |
| `game-session-loading.jpg` | Ladebildschirm mit dem Balken bei etwa der Hälfte (echter Fortschritt der Sitzung) |
| `game-session-chapel-start.jpg` | Start in der Kapelle (Ebene 1, Zustand 2), eine Novizin auf der Treppe, Truhen mit der Textur aus Items.pak `+0x08` |
| `game-session-novices.jpg` | nach dem Lauf auf den Platz: Novizinnen aus Startskript und Enter-Funktion |
| `game-session-village.jpg` | Dorf in 50,40: Bauern, Schwein, Hühner, Bürger der Enter-Funktion |
| `game-session-esc-menu.jpg` | Esc-Menü im Spiel |
| `game-session-dwarf-start.jpg` | zurück ins Hauptmenü und zweites Spiel mit dem Zwerg an seiner Startzelle (3470, 2779) beim abgestürzten Luftschiff |

## Vermutet

- Rückfall auf das Intro des Feldzugs, wenn kein Skript einen Film verlangt (beim Seraphim verlangt das Skript es selbst).
- Block 1 der Dialogblöcke gilt als gewählt; Weltbedingungen sind falsch.
- Verhalten der Bürger als Schlendern um die Heimat.
- Bewegungsplätze ohne Waffenklasse (erster belegter Platz der Reihe).
- Texturrückfall über Items.pak `+0x08`.
- Takt 132 der Seraphim auch für die anderen Klassen (`make_hero_setup`).
- Operanden von PlayMusic (Name und Zahl). Belegt aus den Daten (`TYPE_NPC_SERAPHIM`, 06.12.2026): 19 Funktionen führen `PlayMusic` aus, etwa `OMO-1tprein22.1` (`MusicFightGiantSpider`, `0B:1`), `ShaddarGeht74` (`MUSIC_KING_IS_DEAD`, `0B:1`), `OMO42BewegeSoldat42` (`ATMO_WOOD`, `0B:0`), `Mukke_neu74` (`SOUND_FX_MUSIC_DEMON_ENDFIGHT`, `0B:0`); StartCode und QuestCode haben keins. Bei `0x4ADD24` reicht `0x4ADAA0` als zweites Argument an `cMSS::playMusic` (Schnitt statt Blende), ob eine zweite Zahl gesetzt ist; die einzige Zahl der Daten wertet die Engine nicht aus. Die Grundmusik beim Umherlaufen kommt nicht aus diesen Aufrufen, sondern aus dem Musikfeld der Sektoren (`module-audio.md` "Gebietsmusik").

## Offene Punkte

- Kampf, Stufen, Gegenstände der Kreaturen (MakeGroup, Waffenpools), Beute: Paket rules. Die Ausrüstung der Kreaturen wird gemerkt, aber nicht gezeichnet.
- Dialoge, Questbuch, Kompass, Auslöser (Türen öffnen, `TriggerPatch`), Zeitgeber.
- FillSector vollständig (eine Stufe je Lauf (`0x47D1AF`: die Heldenstufe zwischen niedrigster und höchster gehalten), Waffen aus `MakeGroup`, halbe Rudelplätze in Verliesen, Respawn), Krabben und Fische, `ReplaceSpawn`, `RegionChange`, `FillRegion`.
- KI der Bürger (Häuser, Partner, Tageszeiten), Gesten, Gruppenschritte, Ausweichen, Gedränge.
- Speichern des Sitzungszustands (Meilenstein 13), Namenseingabe in der Heldenwahl (Name ist der Vorgabename der Klasse).
- Modelle: Häutung auf der CPU je Kreatur und Bild; bei vielen Kreaturen im Bild (Städte) wäre eine Pose je Modell und Bewegungsbild oder Häutung auf der Grafikkarte besser.
- Mausrad im Spiel (die Fensterklasse meldet es nicht), Mauszeiger des Originals.

## Integration

Geänderte bestehende Dateien (nur erweitert, keine Schnittstelle gebrochen):

- `app/main.cpp`: ohne `-preview` startet `run_game_shell` (neu `app/game_shell.h/.cpp`); mit `-preview` wie bisher die Prüfansichten.
- `engine/game/start.h/.cpp`: neu `hero_script_tree`, `hero_tree_name`, `make_hero_setup`; `load_hero_setup` und `read_start_position` unverändert.
- `engine/scene/scene_model.h/.cpp`: neu `world_depth` (Vorgabe aus) und `texture_fallback` (Vorgabe -1, Textur für Durchgänge ohne Namenstreffer; `texture_override` ersetzt seit 06.12.2026 alle Texturen, für Zubehör und liegende Gegenstände); `set_motion` bindet die gleiche Bewegung nicht neu. Mit den Vorgaben zeichnet der Held in `-preview game` wie bisher (Tests `game_*` unverändert bestanden).
- `engine/ui/frontend.h/.cpp`: `FrontendEvent::underworld_campaign` (Feldzug beim Ereignis `StartGame`).
- `README.md`: Stand, Bilder, Aufruf ohne `-preview`.

Neue Dateien: `engine/flow/*`, `engine/game/actors.*`, `actor_ai.*`, `script_host.*`, `session.*`, `session_data.*`, `engine/scene/actor_models.*`, `actor_scene.*`, `app/game_shell.*`, `tests/test_flow.cpp`, diese Datei, sieben Bilder `docs/images/game-session-*.jpg`. Keine neue Bibliothek, keine Windows-API über XP SP3 hinaus.

Für den Integrations-Agenten:
- `docs/xp-build.md`, Tabelle "Aufbau": Zeile `engine/flow/` (Ablauf der Sitzung, Testskript, `docs/module-flow.md`); bei `engine/game/` und `engine/scene/` Skript-Host, Spielobjekte, KI, Modellzwischenspeicher nennen; bei `app/` den Start ohne `-preview` und `-script`; Testliste um `test_flow`.
- Stand: Meilenstein 10 "vom Menü ins Spiel und zurück" erreicht (Esc-Menü, Hauptmenü, zweites Spiel); Meilenstein 8 begonnen (Kreaturen aus Skripten und Füllungen, Umherlaufen ohne Kampf); Meilenstein 9 Host mit Kreaturen, Objekten, Spawns, Laufbefehlen, Musik und Filmen; Meilenstein 12 Intro beim neuen Spiel eingebaut.
- Paket rules: Kreaturen über `game::Population` (Typ, Ausrüstung, Feindlichkeit, Gruppe, Herkunft), Ausrüstungsregeln über `GameScriptHost::group_rules()`, Sektorwerte über `spawn_values()`; der Takt der Welt liegt in `CreatureBrain::update`.
- Prüfansicht `-preview game` könnte auf `GameSession` und `ActorScene` umgestellt werden, dann zeigt auch sie Kreaturen.
