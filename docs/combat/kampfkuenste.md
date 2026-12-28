# combat: Kampfkünste

Teil von [module-combat.md](../module-combat.md).

## Kampfkünste im Spiel (#3708)

`engine/game/arts.h/.cpp` (`HeroArts`, gehört dem Kampf: `Combat::arts()`), Tests `tests/test_arts.cpp` (`combat_arts_*`). Ablauf, Zeitpunkte und Wirkungen sind aus OpenSacred `docs/re/arts.md`, `effects.md` und `sound.md` übernommen (dort am Code der GOG-Exe 2.28 gelesen, teils im Original gesehen; hier nicht selbst nachgeprüft, kein Code übernommen). Selbst an der Exe gelesen sind die Zahlen beider Kunsttabellen und die Bildnummern (`rules/art_tables.inc`, `hud/art_pieces.inc`).

### Bedienung

- Rechte Taste in die Welt: die Kunst des gewählten Platzes auf die Kreatur unter dem Zeiger oder auf den Punkt (`0x6172C0`). Ist sie nicht bereit und steht eine Kreatur unter dem Zeiger, geht der Held hin.
- Tasten 6 bis 0 oder Linksklick wählen den Kunstplatz. Die Zoom-Rückstellung liegt dafür jetzt auf Pos1.
- Rechte Taste auf einem Platz legt die nächste bekannte Kunst darauf (eigene Festlegung; gezielt geht es über die Kunstseite des Inventars). Anfangs liegen erst die Waffenkünste, dann die Zauber auf den Plätzen. Die Belegung steht im Spielstand ("Saving").
- Zum Ausprobieren: Schalter `-cheat-arts` (alle umgesetzten Künste der Klasse auf Stufe 1, fünf Plätze), im Launcher "All combat arts", Stelle `kuenste` in `tools/try.txt`.

### Ablauf

- Abstand (`0x4FD0F0`): 100 bis 250 in der Tabelle heißt Reichweite der beiden; liegt der Held mehr als 10 darüber, geht er heran und beginnt ab 30 darüber. Ist er näher, tritt er zurück ("Distance and step back").
- Bewegung: Platz nach Kunst und Waffenklasse, Tempo Angriffstempo oder 1, Zauber 1,2, alles mal GameSpeed. Die Attacke schlägt an jedem Trefferzeitpunkt aus MOTIONS.PAK (`0x4135D0`; Seraphim, Platz 211: sieben, 0,137 bis 0,747, Test `combat_arts_flurry`).
- Schlag einer Waffenkunst: A (1,3 + 0,125 L), Schaden mal Faktor, mit zwei Waffen oder Waffenart 8 halb. Zauber und Geschosse treffen sicher, Schaden (Basis + Schritt L) mal Faktor der Zauber (`CombatBlock::spell_factor`; neue Seraphim 1,4187 wie im Original, Test `combat_arts_seraphim`).
- Regeneration: einmal je Ausführung auf alle Künste der Art (`0x562470`), Takt 0,1 s mit 1 + a3/100 bzw. 1 + a4/100, bereit bei höchstens 0,01. Zeiten und Reste stehen in `HeroCharacter::arts()` und damit im Spielstand.
- Zauber mit anhaltender Wirkung sind gesperrt, solange sie hält (`0x51D840`).
- Töne: Wirken (`0x51E110`) und Tat (`0x522480`) nach Kennung, Waffenkünste klingen wie ihre Schläge. Schlachtrufe: "Battle cries".
- Effekte: Teilchensysteme nach einer Tabelle je Kunst (Treffer aller Klassen, die Zauber und Stäbe der Seraphim, Feuerball und weitere des Magiers, allgemeine Sätze für die übrigen), siehe `module-game.md` "Wirkungen der Künste" (#3713); wo die Tabelle nichts hat, bleiben Ringe, Punkte und Funken (`CombatView::draw`).
- Laufende Wirkungen, Flächen und Geschosse stehen im Spielstand ("Saving"); der Tod beendet sie.
- Ein Klick während einer Kunst: "Clicks during an art".

### Rules for all

As of 2026-12-23, card SAC-6009. The addresses are of the GOG exe 2.28 and come from OpenSacred `arts.md`, `sound.md` and `saves.md` (read there at the code, partly seen in the running original); only where it says so they were looked at again here. The running original was not started for this card. Tests `tests/test_art_rules.cpp`.

#### Distance and step back

Code: `engine/game/arts_order.cpp`, test `combat_arts_step_back`.

- The distance D of an art (`0x4FD0F0`) is the record's, or the reach of the two where the record says 100 to 250. It is 0 for the jumps 1003, 1017, 1032 and for Rundum, Hardhit and Attacke with a bow.
- At the order: within 10 of D (120 for a rider) the art is made at once, farther the hero walks, nearer he steps back to the point at distance D on the line from the target to him. Where that point cannot be reached, 16 tries turn the line by `i * 22.5` (radians, `0x891054`); if none fits, nothing is made.
- On the way, each tick (`0x4FDB3F`, `0x4FDB8A` to `0x4FDD98`): farther than D + 30 he walks again; nearer than D - 35 he takes a new point, 8 tries at `+-k * 45`; else the art is made. A hero who stands again makes it where he stands (`0x4FD87A`).
- Stepping back he walks backwards, facing the target (bit `0x800`). Riders do not.

#### Clicks during an art

Test `combat_arts_walk_click` and `combat_arts_click_after_act`.

- A walk (event 4, `0x52EE60`, seen in the disassembly: `+0x200` bit `0x10` set drops it at `0x52EE6B`) ends the art, and nothing of its later runs happens. Arts that hold the hero lose the walk, it is not kept: 1003 and 1017 until they land, 1022 and 1023 until the change, 1010, 1018, 1019, 1091 and 1094 to their end, 1030 and 1085 from the act on. A walk also ends a combo (`0x542C6A`).
- A click on a foe is taken one tick after the act has set `+0x2B8` bit 8, by Hardhit, Attacke after its last strike, the kicks, 1013, the jumps and the Vampiress's arts. Spells play to their end and the attack follows.

#### Battle cries

Code: `engine/game/arts_cry.cpp`, test `combat_arts_battle_cry`. Handler `0x6828E0` of the event (5,1).

- Some arts have their own cry: 1003 sound 2098; 1009 to 1011 sound 2099 or 2100; 1012 sound 2102 at the order and 2101 after a walk; 1013 sound 2103 or 2104; 1014 to 1016 sound 2101.
- On top, one of the class's ten lines `BATTLECRY_01` to `_10` (`0x6835F4`, `0x682ACB`): one start in two for the Gladiator and the Vampiress, one in three for the others, always after the own cry of 1003, 1009 to 1011 and 1013, never after 1012.
- No line when the art is made after walking or stepping back (`0x4FD87A`, `0x4FDE34`), and none while the hero's last line still plays (`0x682A86`).
- The sound ids come from the name table of the exe (`0x964870`): Dark Elf 16350, Gladiator 16390, Wood Elf 16430, Mage 16466 to 16469, 16496 to 16499, 16536 and 16537, Seraphim 16500, Vampiress 16540 (night 20300), Daemon 21546, Dwarf 21578.

#### Saving

Code: `engine/game/arts_save.cpp`, sections `ARTR`, `ABAR` and `ABR2` of our save, tests `combat_arts_saved` and `combat_arts_bar_of_the_original`.

- The original's save holds every object (`0x602300`) with its creature block: the art in progress, the arrows in flight, the effect objects and the step of a combo. Ours holds the same as far as the engine has it: the action, effects, areas, bolts, delayed strikes, summons, flight and combo, and of the creatures' spells (SAC-6008) what flies, the stone or cage on the hero, the sprinters' aura and a cast under way. Visuals and particle systems are not saved, a clip goes on from the saved time.
- The bar is in the hero's inventory block at `+0xC90`: five slots for two banks (bank 1 is the Vampiress at night), 20 bytes each, record of slot s and bank b at `20 * (2 s + b)`, kind u16 at +0, id u32 at +4 (writer `0x5D94C0`); the selected slot is a u16 at `+0xD5A`. The engine reads it from original saves and hero templates.
- On purpose unlike the original: its load drops effect objects that check the stamp of caster or target (ground poison, bleeding), which `saves.md` calls a defect. We keep them.
- Both banks are built (SAC-6140): the engine shows the row of the present form (`ArtBar` in `engine/game/hero_character.h`), our save keeps the night row in section `ABR2`. Behaviour on the change of form in [nachtform.md](nachtform.md). Test `combat_arts_vampiress_bar`.
- Older saves without the two sections load an empty bar (filled as for a new hero) and no running art.

### Seraphim

Namen wie die Bilddateien der Tabellen.

| Kunst | Umgesetzt | Fehlt oder genähert |
|---|---|---|
| 1071 ATTACKE | sieben Schläge, nächster Gegner, wenn das Ziel weg ist; mit Bogen oder Armbrust Pfeile 3079 | |
| 1070 HARDHIT | ein Schlag am Trefferzeitpunkt; mit Bogen der Strahl 3068 | |
| 1069 RUNDUM | je Takt die der Klinge nächste, nie zweimal nacheinander; die Klinge folgt dem Waffenknochen; mit Bogen Pfeile 3069 | |
| 1072 KICK | Schlag und Rückstoß (400 je Sekunde, 3 s still), Funken am linken Fuß | |
| 1020 WIRBELSCHLAG | Drehung 1.000 Grad je Sekunde im Uhrzeigersinn, Rundum mit Rückstoß, die Klinge folgt dem Waffenknochen | |
| 1054 SCHLEUDERKLINGEN | the blade follows the weapon bone of the motion and hits what it touches, see "Flying blades (1054)" | of several bodies it touches at once the nearest, the original takes the first of its sector list |
| 1017 KAMPFSPRUNG | Flug zum Ziel im Bogen, Ende vor Hindernissen, ein Schlag, unverwundbar | |
| 1018 BFG | 29,5 + 0,5 L s, der Stab 3809 in der rechten Hand, die linke leer, ab 200 Abstand Geschoss (Satz 8), fliegt weiter | |
| 1019 ENERGIEBLITZE | 29,5 + 0,5 L s, beide Hände leer, jeder Angriff zwei Geschosse (Satz 51) | |
| 13 BLITZ_SERA | sicherer Treffer auf das Ziel | |
| 15 HIMMELSLEUCHTEN | Fläche 150 am Punkt, jede Sekunde | |
| 17 LICHTKLINGEN | Fläche 110 um die Heldin | |
| 18 IRRITATION | Ziel läuft und nimmt Gegner, schlägt aber nicht, Dauer nach Stufe (3 s bei Goblin Stufe 5) | |
| 19 BEKEHRUNG | Ziel greift den nächsten anderen Gegner bis 1.000 an, bekehrte eingeschlossen, Stufengrenze, keine großen Typen | |
| 20 LICHT | Fläche 200 um die Heldin gegen Untote, Dämonen, Geister; bei Nacht Licht vom Radius min(700, 400 + 25 L); Kugel aus 21 Leuchtpunkten um den Kopf | |
| 21 GLAUBENSSTAERKE | nach 1,6 s A plus 75 Prozent des Faktors (28,5 auf 49,9; die Quelle nennt 49, die Rechnung dahinter ist nicht geprüft), pulsierende Kreuze (FX_CROSS) über Körper und Kleidung | |
| 22 LICHTSCHILD | lenkt Treffer von Fernkämpfern mit der Chance des Originals ab | |

### Seraphim: what the original does (SAC-6044)

Read in the GOG exe 2.28 (addresses) and compared with OpenSacred `arts.md` and `fight.md`; the running original was not started. Tests `combat_arts_seraphim`, `combat_arts_seraphim_bow`, `combat_arts_jump`.

- **Bows** (`0x5038F0`, `0x4DCB80`): with a bow or a crossbow 1069, 1070 and 1071 are shots from where she stands. 1069 shoots `min(L + 1, 5)` arrows of the type 3069, fanned by 0.05 rad, its further arrows at her other foes; 1071 as many of the type 3079, fanned by 0.01 rad; 1070 lays the ray 3068, a point every 40 up to 25 points while the arrows fly over the cell, which ends at its first foe. Their hit has the factor of the Wood Elf's 1061 to 1063 (`0x5BCA5B` to `0x5BCB6F`). 3069 and 3079 pass through a ghost (`Creature.pak` class 11) and strike it again after 0.5 s (`0x5BB010`). Not rebuilt: arrows stick in no model, and the ray starts at her feet, not at her left hand.
- **1020** turns by `+1.000` degrees a second on the screen's plane (`0x44DDC0` takes degrees through `0x622660`, the inverse of the projection `0x622620`), that is clockwise; ours turns the same way.
- **1017** (and the Gladiator's 1003): the arc is a twelfth of the distance to the target's place (`0x5005CD`, `0x504624`); an obstacle on the line ends the flight before it (`0x44DFE0`, as `0x636A60` lets arrows pass).
- **18 IRRITATION**: the confused creature walks and takes its foe, only its strikes are stopped (`0x4E0509` to `0x4E05C5`, ranged `0x4DC293`). The wandering behaviour (`0x4EFD29`: a strike's clip or a walk to a random angle) is reached only by creatures that are not hostile, so a target of single player never takes it.
- **19** takes the nearest creature of the hero's hostiles within 1.000, turned ones included (`0x4EFE3F`).

### Flying blades (1054)

As of 2026-12-23, card SAC-5821. Read in the GOG exe 2.28; the running original was not started. Code: `HeroArts::blade_at`, `ActorModels::bone_at`, test `combat_arts_blades_close`.

- Start (`0x505D01`): motion slot 148 at 1.6 times the speed, refused with the weapon classes 7 and 12. The creature struck last (`+0x190`) is cleared.
- Every tick (`0x504D29`): the point is the bone `Bone_weapon_01` of the hero's own body (`Bone_weapon_02` if only the left hand holds something), dropped to the ground (`0x44CA30`, `0x623AD0`). Without a weapon nothing happens.
- Touch (`0x600340`): the distance is below the size of the weapon plus the size of the creature (Items.pak `+0x14`, 0 means 50). The creature struck last does not count, so a single one is hit once.
- The way, measured in the motion in models.pak: at the body until 0.27 of the motion, then straight ahead to 229 model units (about 350 world units) at 0.53 and back at the body at 0.83, at most 87 units to the side.

Before this card the engine moved the blade in a circle around the heroine. Close to her it was never on the side of the enemy: of 24 goblins one to five cells away 11 lost health in three tries each, now all 24.

### The thrown weapon (1013)

As of 2026-12-23, card SAC-5983. Read in the GOG exe 2.28; the running original was not started. Code: `engine/game/arts_throw.cpp`, test `combat_arts_thrown_weapon`. The game manual says the same about the outcome: the weapon falls to the ground afterwards.

- Start (`0x5031C6`): refused unless the right hand, or the left if the right is empty, holds a weapon (category 5, `0x427A40`).
- Throw (`0x501CF9`): once 0.6 of the motion are left. The item in the left hand, else the one in the right (`0x501D39`), leaves its slot (`0x556A30`), is put at its weapon bone (`0x44CA30`) and thrown (`0x44DED0`).
- Where to (`0x501D7E`): d is the distance from the hero to the target. The weapon flies to the target plus (d + 200) along the same line, that is 2 d + 200 from the hero.
- Flight (`0x44DFE0`): d / 1000 seconds, a straight line with an arc `80 (1 - 4 (s - 0.5)^2)` (a creature's throw 55). Each frame it checks six points s = f (1/15 + k/5), k 0 to 5, f the share of the time gone. Walls do not stop an item of a type above 8.
- Touch (`0x600340`): distance below the size of the weapon plus the size of the creature. The first one touched is struck, the weapon stops and lies there. Without a touch it lands at the far end.
- Strike (`0x56BC1A`, strike kind 3): the damage is rolled from the thrown item alone (`0x56ACD0`: its values, its bonuses 801 to 804 and 805 to 808), times `2.75 + 0.25 L` from the art's record; the hit roll takes A times `1.3 + 0.125 L` (constants `0x8912C0`, `0x8910C8`). Two weapons do not halve it.
- Back (`0x558080`): picking up a weapon while both hands are empty puts it straight into a hand.

Ours differ in this: a shield in the left hand stays on the arm and the weapon in the right hand flies (the original throws whatever the left hand holds); a weapon that would land where nobody can stand falls back along its way; it spins about the upright while it flies (not read); a picked up weapon goes into a hand only while the hero holds no weapon, so with a second blade still in hand it goes to the backpack; the autopilot does not use 1013; other players of a network game do not see it fly.

### Andere Klassen

Aufbau (#3708): jede Klasse hat ihre Datei `engine/game/arts_<klasse>.cpp` (gladiator, mage, dark_elf, wood_elf, dwarf, daemon, vampiress) mit ihrer Bewegungstabelle (`<klasse>_motion`) und Teilen von `HeroArts` (`run_<klasse>`, `cast_<klasse>`, `may_make_<klasse>`, `tick_<klasse>`); `arts_classes.cpp` verteilt und führt die Plätze und Anteile der Zauber (Quelle `arts.md` "The spells' cast"). Beim Ändern einer Kunst nur die Datei der Klasse anfassen. Quelle aller Angaben unten ist OpenSacred `arts.md` (dort an der Exe gelesen), hier nicht selbst nachgeprüft; Wirkungen sind einfach (Ringe, Funken, Flächen, Geschosse der Kunst).

| Klasse | Belegt umgesetzt | Vermutet umgesetzt | Fehlt |
|---|---|---|---|
| Gladiator | 1057, 1058, 1059, 1060, 1003, 1013, 1012 (Ziel und Gegner im Umkreis der Reichweite, 0,65 der Bewegung), 1014 (Rückstoß mit Halten 3 + 0,35 L), 1015 (A und D 0,5 + 0,2 L), 1016 (Wirkung 18, Schlag je Sekunde), 1010 (siehe "Back-breaker (1010)") | | |
| Kampfmagier | 1 (nach 2,8 s am Ziel), 2, 4 (Kreaturen nehmen den Helden nicht zum Ziel), 5, 7, 11, 16 (Zone 5 Zellen, Flucht als Rückstoß 700), 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35 (siehe "Battle Mage and Dark Elf") | | |
| Dunkelelf | 1042, 1043, 1044, 1045, 1046 (lenkt Zauber der Kreaturen ab, der geteilte Schaden zählt als Magie, siehe [creature-spells.md](creature-spells.md)), 1047, 1048, 1049 bis 1053 (siehe "Battle Mage and Dark Elf"), 1065 bis 1068 | | |
| Waldelfe | 1061 bis 1064 (mit Bogen oder Armbrust Pfeile: der Rundum `min(L + 1, 5)` Pfeile 3069 um 0,05 gefächert auf Ziel und die anderen Feinde, der Harte Schlag der Strahl 3068, der Angriff Pfeile 3079 um 0,01; im Nahbereich ihre Schläge), 1004, 1007, 1008 (der Pfeil fliegt als Geschoss der Kunst, nur mit Bogen oder Armbrust in der Hand), 1005 (Wirkung 21 mit `⌊(50 + 144 L) / (77 + 20 L)⌋` Pfeilen je Schuss, jeder Schuss der Waffenkünste und der gewöhnliche Schuss schießt sie, Schaden je Pfeil mal `0,83^n`), 36 (Verwandlung: bis zu 20 feindliche Kreaturen im Umkreis 179, Stufe unter `0,4 l + 5 L`, nicht groß und nicht Klasse 10, werden eines von 14 Tieren, Flagwort 0x20, zurück nach `v0` s, ein Drittel bei Bossen; EP nach dem eigenen Typ, Beute nach dem des Tiers; im Spielstand), 37, 38, 39, 40, 41, 42; 1006 (Pfeil ohne Schlag, am Ziel `⌊(10 + 130 L) / (50 + 20 L)⌋` Spinnen vom Typ 71 der Stufe `min(5 L, M)`, nach 15 s Leben 0) und 3 (nach 1,5 s ein Einhorn vom Typ 72 der Stufe 5 L, höchstens 250, als Gefolge, eines zugleich); Gefolge (Einhorn, Wolf, Fledermäuse, Erweckte) wählt wie im Original: ein Feind, der den Herrn angreift (350, mit Fernwaffe 600), im Kampf der zweite der Feindesliste innerhalb 350, sonst das Ziel des Herrn (siehe "Wood Elf and Dwarf: what the original does") | Spinnen (Typ 71): ohne Befehlsregel in der Quelle, sie greifen das Ziel des Pfeils, dann den nächsten Feind innerhalb 600 an (Annahme, in OpenSacred als Vermutung); die Tiere der Verwandlung stehen still, wo sie im Original umherlaufen (nicht gelesen, wie ihre Seele sie lenkt) | |
| Vampirin | 1073 bis 1076, 1022, 1023 (Nachtform als Wirkung 22 oder Klasse 7 am Start: Werte, Sonnenbrand, Blutrausch und Ende in [nachtform.md](nachtform.md); Dauer außerhalb des Tages, also vor 05:20 oder ab 20:20, doppelt, `0x5128C3`), 1024, 1025, 1028, 1029, 1030, 1031, 1032, 1033 (skull 905: speed 150, turns at most 3 rad/s, 8 + 0.5 L s, curses what it touches with the effects 2 and 1 of -1/w and a bleed of 10 w for 5 s, then flies on to the next creature within 1000 that is not cursed); Regel von Tag und Nacht: 1022, 1024, 1028 nur in der Tagesform, 1025, 1029, 1030 bis 1033 und 1038 bis 1041 nur in der Nachtform (`0x51D840`, `0x51327F`); 1026 (Tag) und 1027 (Nacht) Wolfsruf: Platz 147, nach 0,4 der Bewegung der erste Punkt 20 bis 200 um den Punkt der Order mit gerader Linie, 1,5 s später ein Wolf (Typ 588) der Stufe `⌊0,4 l + ⌊k L⌋⌋` (k 2,5 Tag, 3,0 Nacht) als Gefolge, eines zugleich, Wartezeit läuft auch ohne Punkt (Tabelle `30 + 18 L` selbst gelesen); 1034 Erweckung (nur Nacht, Leiche bis 400 weit, nicht Klasse 10, Typ 55, Dialog, Gefolge): Leiche steht als Gefolge auf, Stufe `⌊3 L + 0,4 l⌋`, nach `2 (27 + 3 L)` s Leben 0; 1035 bis 1037 Fledermäuse (nur Nacht, Platz 145, Typ 594 bis 596 beim Helden mit Versatz bis 50, Zahl `5 L` bzw. `⌊(34 L + 8) / (7 L + 35)⌋`, die ältesten darüber hinaus sterben, Stufe die größere von Heldenstufe und Mitte der Sektorstufen); die Blutfledermaus gibt ihm die Hälfte ihres Schadens zurück 1028 and 1029 (the line: the point must be walkable and in a straight line, she lands at the first walkable point beyond the reach `c + c1 L` along the line, a figure every 30 units on the way); 1036 (a creature a distracting bat strikes turns on it) and 1037 (the guard bats take the damage creatures do to her before her health, `0x54E350`, in the order of the list); 1034 (kills of the raised dead raise their victims in one of two, level of the killer less 1, no timer); the summoned, bats included, are saved and come back after loading | 1034 picks the nearest corpse within 100 of the pointer's ground point (the surface hands over no corpse under the pointer); the skull's speed is the flight table's 150, its turning and nearest-creature search as the source; the slot 199 in the saddle | the corpse is raised with `rise`, without the skin `FX_BLOODLINES` |
| Zwerg | 1078 bis 1080 (ohne Schusswaffe wie die Waffe, mit Pistole oder Muskete die Schüsse: der Rundum fünf an den Trefferpunkten des Clips, der erste aufs Ziel, drei auf die nächsten anderen Feinde innerhalb 1000 in Sicht, der fünfte auf niemanden, Faktor `0,8 + 0,1 L`; Harter Schlag und Angriff alle Schüsse aufs Ziel), 1082 (Wutanfall: Schaden mal 1 + p / 100 (1 - H / M), Angriffstempo `+ int(x)` bis 220, `x` steigt mit jedem Treffer um ein Drittel zum ganzen Wert `28 + 2 L`, fällt je Sekunde um 5, im Kampf um 1), 1083 (Flug mit Halten `max(2, 2 L + 3 - M)` s; die erste Kreatur auf dem Weg, nicht groß, bekommt den Schlag des Zwergen ohne Trefferwurf, fliegt mit 0,9 weiter, 2 s gehalten, je Flug einen Schlag), 1084 (nur mit Zweihandwaffe), 1085 bis 1087 (nur mit Kanone im Platz 14, -cheat-arts legt eine an; Brenndauer `max(2, ⌊(93 + 122 L) / (50 + 20 L)⌋)` s), 1089 (Gefolge zu halben Werten, jede Entfernung), 55 (Beute der Kills: Wert 1 des Satzes 55 auf der Stufe der Wirkung, `15 + 5 L`), 56, 57, 58, 59 | Die Kanone schlägt mit den Zahlen, wie die Quelle sie liest (Physisch `18 + 27 L`; die Quelle vermutet, dass die Mehrfaktoren im Original vertauscht sind) | Weder Granate noch Kugel fliegen, auch im Original nicht: beim Wurf bzw. Schuss nur das Feuer an der Mündung (1018 bzw. 1017), der Einschlag des Mörsers (1020) 0,775 s später am Zielpunkt (`0x7B4DC0`), die Kanone schlägt sofort entlang der Linie (`0x5174E7`). Unser Feuer an der Mündung ist ein Funkenstoß in seiner Farbe, ohne die vier Teilchenschichten des Originals |
| Dämonin | 1092, 1091 (nur in der Gestalt 1094), 1094, 1097 bis 1100 (Widerstände und Wirkungen), 1101 bis 1103 (nur in der passenden Form), 60, 62, 64, 65, 66, 67 (Höllenfurcht: fünf Stellen 160 um ihn bei `0,733 + k 2π/5`, je 25 s, wer im Umkreis 150 steht und die Wirkung nicht trägt, hat 1 s lang A und D mal `100 / (110 + 10 L)`; Ton 2122); 1101 and 1102 burn S = ⌊(93 + 122 L) / (50 + 20 L)⌋ s, 1103 flies n = ⌊(176 + 160 L) / (311 + 25 L)⌋ pairs of bolts and its bolt strikes the first creature alone; 1102 stops at the point (at most 650) and lays two fires every 0.15 s across its way; 1097 raises the physical damage factor by (15 + 5 L) / 100, 1098 to 1100 turn the share 1 - 0.871^L of the physical damage into fire, poison or magic and raise a damage factor by 0.02 L (the fire form the poison's, as the original); 63 (effects 4, 59 and 1, twice); 66 slows (effect 15); in flight his plain strike plays the slot 147 | the fire lines' spread (30 per pair up to 200, six pairs, an estimate: the source gives 200 a second), their size 40 and that the breath's fire lines hold each creature once; 63 counted twice (the source calls it a hypothesis); 67: the five objects stand where he made them (the executor `0x528024` puts them once, the object's run (`0x7B07B0`) only fades and grows its ring, nothing follows him); the tentacles of 65 rise at every death while it holds, not only at his kills; in flight only the picture of the strike is the slot 147, its hit moment stays the attack slot's | whether a kill under 65 gives loot as any other kill (the source only says it bursts as the undead do, and the engine drops as for any kill) |

### Battle Mage and Dark Elf: what the original does (SAC-6045)

"Ghidra" marks what was read in the original here, "OpenSacred" what comes from its notes (`arts.md`, `sound.md`, `fight.md`). Tests: `combat_arts_mage`, `combat_arts_dark_elf`.

| Art | Behaviour | Source |
|---|---|---|
| Effect 12 (1048, Reiki 32) | the regeneration value `+0x138` is multiplied by 1 + v and truncated; several multiply. 32 is 2.5 times at level 1, 1048 1.25 | Ghidra `Stats_Recompute` `0x57C35D` to `0x57C378` |
| 24 fire skin | deflects arrows (effect 0x19, level L), D and fire resistance at once, 2 + 3 L fire once a second to foes within 120 | OpenSacred |
| 27 cataract | attack (A) and effect 28 (attack speed and pace), 1.6 s over the cast rate after the act | OpenSacred, record pairs |
| 28 gust | the twister (vtable `0x8980E4`) starts effect 0x19 only and never applies the record's pairs: no stats. It strikes 2 + L physical within 125 once a second and loops sound 2017 | Ghidra `0x788D90`, `0x7888E0` |
| 28 disarming | rolled at each strike (`0x5ACFEF`): sure at level 0 or above the creature's level M by more than 3, else 1 in 3 (M - L + 6) + 1. Followers and players keep their things. Right hand, else left, else armour, else helmet, thrown down beside it; A and physical resistance fall to a fifth, D to a third | Ghidra `0x4E9900` |
| 30 shield wall | effects 0x19 and 0x1A at once, the resistances about 1 s later. A turned spell is dropped; only 1046 shares its damage | OpenSacred |
| 31 mana spring | effect 11 at once, sound 2028 | OpenSacred |
| 33 chain lightning | the bolt runs in segments of 30, at most 19, and needs passable ground; 0.2 s after a strike it leaps to the nearest hostile creature within a squared 100,000, the caster and the one just struck left out, min(2 + L, 8) strikes | OpenSacred, the leap in Ghidra `0x5B46CA` |
| 35 frost ring | for 25 s foes closer than 5 cells on both axes about the casting cell run on effect 15 (time factor) M / 15 L, doubled for a boss and for creature class 10 (`0x426B70`), between 0.3 and 0.8, for 1 s, renewed while inside | Ghidra `0x59F960` |
| 1044 soulcatcher | a creature dying within 500 plus its size loses its body 2 s after its death (`0x53E889`); a body that goes at 20 s within 550 sends its soul too, a held body none. Sounds 2068 while it holds, 2069 about 1 s after a heal | OpenSacred |
| 1047 | effect 6: 0.2 + 0.05 L on the poison damage factor, beside A | OpenSacred |
| 1049 to 1053 trap ball | flies from the hand in 2/3 s, 60 model units up, and breaks without a trap at a cell it cannot pass | OpenSacred |
| Trap factor | 1 + (curve of skill 2 + curve of skill 26) / 100 + (points spent on dexterity + dexterity) / BalanceGeschick (200) | Ghidra `0x5AC6BF` to `0x5AC784` |
| Sounds | 2057 throw, 2056 bomb, 2008 pentagram with 2010 once armed and 2009 on its burst, 2067 confusion, 2054 poison ground, 2055 fog; 2066 and, for the boon's time, 2053 for 1047 and 1048 | OpenSacred |

Simpler than the original, none of them changes a value of an art: the disarmed item lies where its throw would end, without the flight; the soul heals at once instead of flying to her, and whether the death was near enough is judged once, at the death; the frost ring slows walk, clips and strikes, not a caster's wait; the looks are sparks, rings and glow points like the other arts.

### Vampiress and Daemon: what the original does (SAC-6047)

Source: OpenSacred `arts.md` ("The Vampiress's", "The Daemon's", "The effects"), read for facts only; the constants `+0x68` and `+0x6C` of the weapon art records 1101 to 1103 are read from the exe's table (the rules table holds the first pair only, `ring_seconds` and `emperor_pairs` in `arts_daemon.cpp` carry the second).

- **1033, the death's kiss** (`0x50E6C0`): from `left` < 0.6 a skull 905 with `w = 1 + 0.1 L` and a life of `8 + 0.5 L` s flies at 150 a second, turning at most 3 rad/s toward its target, else the nearest creature within about 316, else about her. A creature it touches takes the effects 2 and 1 of `-1/w` and the bleeding effect 23 of `10 w` for 5 s; the skull then goes on to the nearest creature within 1000 that does not hold the curse and ends if there is none (`HeroArts::send_skull`, `tick_skulls`, `touch_skull`; test `check_death_kiss`).
- **1028 and 1029**: refused without a walkable point in a straight line. The line is walked in steps of 30 units; the first walkable point beyond the reach `c + c1 L` is where she lands, a figure stands on each step before it (test `check_storm`).
- **1034** (`0x52F4CD`): a kill by a raised dead raises its victim in one case of two (victim id above 16, not class 10, type 55, a dialogue or a follower) at the killer's level less 1, without the timer of the first (`HeroArts::raised_kill`, called from `Combat::strike_creature`; test `check_raise_chain`). The corpse is the nearest within 100 of the pointer's ground point (assumption: the surface hands over only the ground point).
- **595 and 596**: the distracting bat makes what it strikes turn on it (`on_creature_strike`); the guard bats take the damage creatures do to her before her health, in the order of the list (`0x54E350`, `HeroArts::guard`, called from `Combat::hero_takes_damage`). The summoned are in the save list, so wolf and bats come back after loading (test `check_guard`).
- **1101 and 1102** burn `S = ⌊(93 + 122 L) / (50 + 20 L)⌋` s (3 at level 1, 5 at level 10), **1103** flies `n = ⌊(176 + 160 L) / (311 + 25 L)⌋` pairs (1 up to level 4, 2 at 5, 3 at 10) and its bolt strikes the first creature alone.
- **1102** (`0x51AD2B`): the breath flies at 150 a second to the point, at most 650 units, strikes each creature it meets once and stops there; then, every 0.15 s, two fires burn across its way, on walkable ground only, each creature they meet once (test `combat_arts_daemon`). The spread of the fires and their size are estimates (30 units per pair up to 200, radius 40).
- **1097 to 1100**: 1097 raises the physical damage factor and A by `(15 + 5 L) / 100` and the physical resistance; 1098 to 1100 turn the share `1 - 0.871^L` of the physical damage into fire, poison or magic (effect 53, `0x57CA45`) and raise a damage factor by `0.02 L`, the fire form the poison's (`0x57B5C8`, `0x57B67E`, `0x57B623`; a slip of the original, kept). `HeroBoost` carries them into `HeroCharacter::recompute`.
- **62** rises by `(w - 1000 (value - 1)) / 3000` per kill and falls by `v2 / 1000` per second, as built. **63** (`0x5283B4`): two objects, each effect 4 of `(25 + 5 L) / 100` on the fire factor, effect 59 of `4 + L` fire and effect 1 of `(20 + 20 L) / 100` on A, for `29 + L` s (at most 90); counted twice (the source's hypothesis). **66** also slows the creatures by `clamp(2 M / (15 L), 0.5, 1)` (M the creature's level, a boss's times 1.3). **67**: the objects stay where he made them.
- **Not provable from the sources**: the loot of kills under 65 (the engine drops as for any kill), the hit moments of his slot 147 in flight.

### Wood Elf and Dwarf: what the original does (SAC-6046)

"Ghidra" marks a function whose address was looked up in the private analysis (its container and callers match the text), "OpenSacred" what comes from its notes (`arts.md`, `ai.md`); where the offset inside a function is only from OpenSacred the entry says so. Tests: `combat_arts_wood_elf`, `combat_arts_wood_elf_more`, `combat_bow`, `combat_arts_dwarf`, `combat_arts_dwarf_more`.

| Art | Behaviour | Source |
|---|---|---|
| 36 changeling | the first 20 hostile creatures within 179 whose level is below `0.4 l + 5 L` (a boss counts times 1.3), not big and not Creature.pak class 10, become one of the types 516, 520, 521, 522, 531, 532, 533, 544, 560, 561, 562, 563, 565, 566. The flag word becomes 0x20; side, level, health and stats stay, it does not fight. As a farm animal it steps away from the hero within 200 and strolls within 150 of its home (the behaviour `0x4EF150` reads no hostile bit); struck, it takes its foe again and stands without striking. It lasts `v0` s (a third for a boss), then the type is given back. A kill pays XP by the creature's own type but drops by the animal's, the corpse stays the animal's. A creature already changed is passed over | OpenSacred `arts.md` "The Wood Elf's spells"; adder `0x582D50` (Ghidra, effect 20 at `0x5848A8` inside it) |
| 1061 to 1063 with a bow | `0x580A10` makes the Wood Elf's Rundum, Hardhit and Attacke shots: `min(L + 1, 5)` arrows 3069 fanned by 0.05 (Rundum, the others at the other foes), the ray 3068 (Hardhit, a point every 40, up to 25), arrows 3079 fanned by 0.01 (Attacke); the factor is the record's of 1061 to 1063 (`0x5BCA5B` to `0x5BCB6F`) times `0.83^n` under the multi-shot | OpenSacred `arts.md` "The Wood Elf's" |
| 1005 multi-shot | effect 21 with `n = ⌊(50 + 144 L) / (77 + 20 L)⌋` arrows a shot for 20 s; every shot of the bow arts and the plain shot fires n, fanned 0.05 each way alternately | OpenSacred `arts.md` |
| Followers | a foe that comes at the master within 350 (600 with a ranged weapon) gives the follower the event 0x100; while the master fights, the follower takes the master's target, or the second nearest of the hero's hostile list where there are two or more and it stands within 350 of the master. Applies to unicorn 3, wolves, bats and the raised. Spiders (3074) are the source's hypothesis: they go for the target of the arrow | Ghidra `0x4E0010` (follower AI, 743 bytes); rules from OpenSacred `ai.md` "Followers" (`0x535E8F`, `0x4F4044` not looked up) |
| 1082 frenzy | effect 47 with the whole value `28 + 2 L` for `39 + L` s. Each landed strike of the Dwarf sets `x` to `x + (w - x) / 3` (to `w` above it), with no effect to 0; the update lowers `x` by 5 a second, times 0.2 while he fights, to 0; the attack speed getter adds `int(x)` and holds 220 | Ghidra `Creature_ResolveStrike` `0x56B130` (`0x56DC09` inside), getter `0x584FE0` (`0x584FFC`), creature update `0x5375C0` (`0x537E57`) |
| 1083 | the target is thrown (`Creature_StartFlight` `0x44DED0`) and held `max(2, 2 L + 3 - M)` s. While it flies (`Creature_StepFlight` `0x44DFE0`, which calls `Creature_FindTouched` `0x600340`) the first creature that is alive, not big and without effect 48 takes the Dwarf's ordinary strike with no roll of a hit, factor 1, at least 1, is thrown on along the sum of the heading and the line to it at 0.9 of the speed and held 2 s; the flyer keeps 0.9 of its speed. One blow a creature a flight | Ghidra `0x44DFE0` and callees; blow details OpenSacred `arts.md` "1083" (`0x517EE2`) |
| 1078 to 1080 with a gun | the weapon kinds 13 (pistol) and 14 (musket) of `Weapon.pak +0x1E`; `0x546F80` gives 14 as 12 unless the caller asks with the flag, which the Dwarf's executor does. 1078: clip 248, five shots at its hit points 0.369, 0.442, 0.508, 0.587, 0.651: the first at the target, three at the nearest other hostile creatures within 1000 in his line of sight, the fifth at nobody (flash only). Each shot strikes with the art's roll, factor `0.8 + 0.1 L`, with flash 1172 and impact 1151; the regeneration starts at the first shot. 1079 (clips 247 pistol, 148 musket) and 1080 (248) fire every shot at their one target at any distance | Ghidra executor `0x514790`; clips and shot order from OpenSacred `arts.md` "His guns" (`0x515522`, `0x518760`) |
| 1085 | burns for `max(2, ⌊(93 + 122 L) / (50 + 20 L)⌋)` s, 3 s at level 1, fire damage `12 + 12 L` along the line of 300. The four numbers are the record's `+0x60` to `+0x6C` read from the exe's table `0x94FDB0` (id 1085, 120 bytes) | exe file read for this card |
| 1086, 1087 | shell 0.775 s after the throw, radius 150 plus size, at least 200 from him; the cannon strikes along steps of 40, at most 25, others take 0.1 | OpenSacred `arts.md` "1086, the mortar" and "1087, the cannon" (`0x5174E7`), as built before this card. Neither flies: the mortar's fire 1018 burns at the muzzle and asks the impact 1020 at the point 0.775 s on (`0x7B4DC0`, Ghidra); the cannon's fire 1017 comes while he still leans forward, at the first hit point of slot 146 (0.4304) less 0.05 of the motion's rate (`0x51724D`), and the strike along the line only when less than `0.5 - 0.0002 d` of the motion is left (`0x5173B5`). Footage of the original shows no ball in the air. The pictures: "The fires of the gun arts" below |
| 55 greed | effect 42 with the whole value `L`: his `D` divided by `(100 + 10 L) / 100`; each drop of his kills gets `s`, the record's value 1 at the effect's level (`15 + 5 L`), into the drop formula | OpenSacred `items.md` "Drops" |
| 1089 war cry | effects 1 and 2 of `0.4 + 0.1 L` for `29.5 + 0.5 L` s; each follower of his, whatever its distance, takes them at half the values for as long (`0x5163BC` to `0x5165E4`, OpenSacred) | Ghidra executor `0x514790`; details OpenSacred |
| 58, 59 | spell 58: the fire and poison resistances `13 + 22 L` for `44 + L` s (at most 120); spell 59: effect 56 of `100 + 15 L` for `29 + L` s (at most 90) and effects 1 of `(15 + 10 L) / 100` and 2; tested in `combat_arts_dwarf_more` (effect time and the armour's fire resistance) | OpenSacred `arts.md` "The Dwarf's spells" |

Ours differ: a changed animal steps away from the hero alone, not from every creature other than an animal; the mortar's radius and the cannon's multipliers are as OpenSacred reads them, not looked up again. The hit roll of the flyer's blow is drawn like any other but its result is ignored (the original takes none for the kind 2; whether it draws is not read).

### The fires of the gun arts (1086, 1087)

As of SAC-6331. Read in the GOG exe 2.28 and compared with OpenSacred `effects.md`; code `engine/scene/gun_fx.h`, tests `gun_fx_*`. The arts report a `game::GunShot` (muzzle or impact), the scene does the rest.

**Muzzle fires.** `cParticleSystem_dwarf_shoot` (type 1017, the cannon: constructor `0x7B40D0`, run `0x7B41B0`, draw `0x7B4410`, start `0x7B4480` with the sound 2116) and `cParticleSystem_dwarf_grenade` (type 1018, the mortar: `0x7B4CB0`, `0x7B4DC0`, `0x7B5080`, `0x7B50F0`, sound 2114) are the same picture. It is set once at the bone `canon_fx01` of his body and stays there; the x axis of the bone is the way out. For 0.15 s one particle comes every 0.001 s (`0x764760`), of a layer drawn with the weight of one over the layer's interval (`0x7687F0`). The picture is `PARTICLE_SHOOT`, a grid of two by two with one cell a layer:

| Layer | Interval | Speed along the muzzle | Size, growth a second | Life | Else |
|---|---|---|---|---|---|
| smoke | 0.001 | 25 ± 5 | 10 ± 4, +20 | 2.55 s | rises by 60 ± 20, blended by its alpha; the other three are added |
| sparks | 0.00007 | 100 ± 40 | 4 ± 1 | 0.85 s | pulled back to the muzzle by 80 a second, so that they hang there and fade from orange to grey |
| fire | 0.0006 | 15 ± 7 | 4 ± 2, +17 | 0.73 s | starts within 5 of the muzzle, white to red |
| streaks | 0.0001 | 1500 ± 2 | 5 ± 1 | 0.21 s | yellow, slowed by a wind against the way |

**Impact.** `cParticleSystem_grenadeimpact` (type 1020: `0x7B67E0`, run `0x7B6BE0`, draw `0x7B6DD0`, start `0x7B70A0`) plays the sound 2115 and sends a quake of the value 24 ([Quake and jolt of the screen](../game/licht-wetter-partikel.md#quake-and-jolt-of-the-screen)). It comes whether the shell meets somebody or not. In the order they are drawn:

- the crater `FX_KRATER03` or `FX_KRATER04` (one in two), flat, half side 50; it stays 10 s and fades in 4;
- the flaming ring `FX_DWARF_EXPLOSION2`, flat, its half side growing by 200 a second, past 70 fading by 4 a second, added;
- the dark cloud `FX_DWARF_EXPLOSION1`, flat, growing by 170, past 25 fading by 10;
- 75 tongues of `FX_DWARF_EXPLOSION4` round the middle, leaning outward, 21 to 33 high, their scale growing by 4 a second, past 1.3 fading by 4;
- 150 glowing sparks and 60 pieces of debris of `FX_DWARF_EXPLOSION3`; the debris falls by 300 ± 50 and bounces on the ground without loss (`0x7645C0`).

The night darkens the crater and the tongues, nothing else.

Compared with footage of the original: the streaks run level to the target while he leans, pale fire at the muzzle turns into red-brown sparks that hang for about a second, and the mortar leaves a flaming ring with a dark middle and then a dark round crater.

Ours differ: the Direct3D light (1, 0.8, 0.4) that the three systems throw on figures is missing; the effects other than the crater are drawn over the finished picture without a depth test; other players in a network game do not see them. The dice are our own, so no two particles agree with the original's.

### Back-breaker (1010)

As of SAC-6044. Read in the GOG exe 2.28 and compared with OpenSacred `arts.md` "1010"; code `engine/game/arts_gladiator.cpp`, test `combat_arts_classes`.

- Take-up (`0x502DF5` to `0x50317B`): the target's `Bip01 Neck` is fastened to the Gladiator's `Bip01 R Hand` (`0x44C670`), so it hangs from his fist and turns with it, his weapon out of that hand meanwhile (`0x50308D`); it plays slot 175 once. He is spared meanwhile (`+0x200` bit `0x10`, `0x5030AF`). Held `2 L' + 3 - M` seconds, 5 to 10.
- Let-go (`0x5013F5`, left below 0.5, with weapons of the classes 2 and 3 below 0.7): thrown from the hand's height, rising at 10 against a fall of 290.81 a second squared (`0x44DED0`), in its dying clip (slot 173) lying until the hold ends; a strike of the factor `1 + 0.1 L`; unless a roll keeps it, the hold ends within 0.5 s.
- Ours differ: the original throws the target toward the world's corner 0,0 (its position is 0 while it hangs, `0x5014C7`), a bug; ours throws away from the hero. The original's distance falls a tenth of the speed each second; ours slides `0.9 v`.

### Flight of the Daemon (1094)

As of 2026-12-22, card SAC-5728. Read in the GOG exe 2.28; the running original was not started. Code: `engine/game/arts_flight.cpp`, `Terrain::passable`, tests `daemon_flight_pirate_treasure`, `daemon_flight_end` and `daemon_flight_houses_steering_save`.

The form that flies is 1094, not one of 1097 to 1100. She passes a cell because she carries the effect with the key `0x446` (1094).

**Which cells** (`0x4EBCA0`, used by the path search `0x4FABE0`, the single step `0x4F7E10`, the held button `0x4FB7E0` and the order `0x4F7710`):

- Nibble 1 of `+0x1F` (rock, wall): never, also not in flight.
- Nibble 2 (water, chasms): in flight, if at least one of the four drawn corner heights `+0x10` to `+0x13` is below 2 (`0x4EBD93` to `0x4EBDAB`). Flag 8 does not matter there.
- Every other nibble: as on foot, so flag 8 closes the cell.
- A closed trigger cell stops her.

The cell under the cursor (`0x616AD0`) still has to be walkable (`0x616EEE`). Over open water she is steered with the held button, or sent to a place on land by a click.

**Start.** On a building cell (`0x635240`, bit 0 of `+0x1E`) the art is refused (`0x51DE62`). Duration, defence and speed are in the table above.

**While she flies.** 1097 to 1100 are refused over a cell she could not stand on (`0x51DAD1` to `0x51DAFF`). Walking onto a building cell ends the flight (`0x594C42`), so does the strike of 1091 (`0x519D52`). Whatever takes the effect away only sets its time to 0 (`0x5888F0`), the end below follows in every case.

**The end** (`0x5880CB` to `0x5884F3`):

1. If the cell can be walked on, she stands there.
2. Otherwise rings of radius 1 to 5 are searched; from the first ring with walkable cells a random one is taken, she is moved to its middle and stops.
3. Without land in reach the flight goes on for 1 s at a time. Once, effect `0x37` is added with the value `⌊H / 10⌋ + 1` (H is her health at that moment, `0x588280`). It takes that much health every 0.5 s (`0x563412` to `0x5634A2`, limit `0x890670`) until she lands or dies, so she has about five seconds.

The last 5.5 s are counted down above her head (`0x5635BF` to `0x563700`), yellow over land, turning red over water.

**Motions** (`0x5469F2` to `0x546A77`): hovering 145, moving 148, attack 147; with weapon class 2 146 and 149. His plain strike plays the attack motion 147 (SAC-6047, `animate` in `engine/scene/actor_scene.cpp`; whatever he holds, `0x5469F2` to `0x546A69`); its hit moments stay those of the usual attack slot, because the hit times of the slot 147 are not read.

**Saves:** the flight is saved ("Saving"). A save without the running arts (an older one) puts a Daemon saved over water on the nearest shore.

**Own choices:** `assumption:` the damage of `0x37` is taken as plain health loss; resistances in the message it sends (`0x5634A4`) were not followed.

**The way to the treasure of quest 9513.** Pirate Island and Treasure Island are separated by water, on foot there is no way. In flight it is about 140 cells from Pirate Island (81 from the volcano island), roughly 20 of the 30 s that level 1 gives. The cave entrance is the area `tp_SCHATZSUCHE_rein` (2919,4752); it leads to 5234,6297, `tp_SCHATZSUCHE2_rein` (5061,6319) to 5302,6056, and from there it is a walk to the chest (5141,6047). Whether another art or a horse reaches the island in the original was not checked.

### Gerufene Kreaturen

`engine/game/arts_summons.cpp` (Tests `combat_arts_wood_elf`, `combat_arts_vampiress`): Spinnenpfeil 1006, Einhorn 3, Wolf 1026 und 1027, Fledermäuse 1035 bis 1037 und Erweckung 1034 rufen eine echte Kreatur der Welt (`Population`), die für den Helden kämpft. Aus OpenSacred `arts.md` (dort an der Exe gelesen, hier nicht selbst nachgeprüft, kein Code): Wolf und Einhorn immer nur eines, ein neues lässt das alte sterben (Leben 0), das Einhorn entsteht 1,5 s nach der Tat am Punkt der Order; Spinnen tragen die Wirkung 29 (15 s, dann Leben 0). Eigene Festlegung (vermutet): die Kreatur ist weder feindlich noch angreifbar (kein Bit 0 im Flagwort; das Original bestimmt Feindschaft über Seiten, Seite 3), Gefolge wird per `hire` angeworben und folgt dem Helden wie die Begleiter. Wen sie angreift: Spinnen das Ziel des Pfeils, danach den nächsten Feind bei sich (bis 600), Gefolge einen Feind, der den Helden angreift (bis 800 um ihn), sonst das Ziel des Helden; das ist die vereinfachte Fassung dessen, was die Quelle für Gefolge beschreibt ("by the alert of a creature coming at her, by the tail of a strike at her, and by her own fight"). Der Kampf läuft über `Combat::script_attack` und die Schläge der Kreaturen gegeneinander; Tötungen der Gerufenen geben dem Helden Erfahrung und Beute (`0x533CD2`). Tracking der Gerufenen steht nicht im Spielstand (die Kreaturen schon, ohne Zeit).

Nicht am Bild geprüft: mit `-cheat-arts` auf Stufe 1 liegen fünf Kunstplätze über der Schiene für einen.

### Combos

As of 2026-12-23, card SAC-6006. Read in the GOG exe 2.28; the running original was not started. Code: `engine/game/arts_combos.cpp`, test `combat_combos`. The combat master fills them and the inventory's combos page puts them on the bar (docs/module-hud.md, "Combos page and combat master", SAC-6007).

A hero has four combos of up to four arts, each step an art and a level. On the bar a combo has the id `0x200 + index`, and the right button runs it like an art.

**Setting** (`0x5813D0`): the wait is 1 + the sum of the table's regeneration times of the steps at their levels, not shortened by skills or items, speed 1, regenerated 0. A new combo is not ready.

**Regeneration** (`0x562730`): while regenerated is below the wait, speed = 1 + the mean over the steps of attribute / 100, magic regeneration for spells (art id below 1000), physical regeneration otherwise, and regenerated grows by the tick times the speed. Ready (`0x581A60`): wait <= regenerated. OpenSacred's example: Seraphim arts of 14, 33 and 32 s wait 80 s of table time, 58.4 s at speed 1.37.

**Use** (`0x562470`): while a combo runs, and after it until the hero is idle (mark `+0x401`, cleared at `0x542C91`), an art's use does not start the single arts over. The running combo goes to 0, and every combo loses the art's time, held between 0 and its wait.

**Run** (order `0x530186`, first step `0x542B5B`, runner `0x4FE870`):

- The order is taken only if the combo is ready. The first step goes at once to the creature and point of the order. An empty first step gives nothing.
- The next step comes once less than 0.3 of the clip is left. Empty steps and refused arts pass.
- The creature of a later step depends on the step's art. Jumps (1003, 1017, 1032) take the first other hostile with a straight way. Arts that raise keep their corpse or take another. Arts that need a foe keep it while it lives and may be struck, else they take another: 5 points each for no animal, nearer than the old one, level within 5, the nearest of a tie. Arts on a point or on the hero keep what they have. No creature to take: the combo ends. The point is the order's one.
- Art orders are dropped while it runs. A click that walks or strikes ends it (`0x542C6A`).

**Potions** (`0x5CAA60`): the yellow potions 5141, 5146 and 5172 fill the combos and are used up. The engine fills them all completely; the original gives each cocktail a time (balance time by size, divided by `PotionDiv`), which is at least 24 times any wait.

**Saves.** The creature stream holds the four combos behind the arts (`0x585260`): u16 count, then 38 bytes each, id at +0, four art ids (u32) at +2, four levels (u16) at +0x12, wait, speed and regenerated (f32) at +0x1A, +0x1E, +0x22. The engine reads them from original saves and hero templates and writes them back. In its own saves they are the section `CMBO`; saves without it load four empty combos.

**Choices of the engine.** `assumption:` the runner takes its hostiles from 1000 units around the hero, the original from the hero's own list, whose range was not read. The original maps art ids for the other form of a hero (`0x552370`), which is not rebuilt. A combo on the bar is saved like the rest of the bar ("Saving").

### What is still missing

As of 2026-12-23, card SAC-3708, checked against the code. The tests `combat_arts_*` and `combat_night_form` cover what is built, they do not prove that an art equals the original. The addresses come from OpenSacred `arts.md` and were not read again here.

| Missing | In the original | State here |
|---|---|---|
| Weapon arts and some spells of creatures | trappers, the black magician, ice elf and dryad arts, dragon breath, summons, shields | the spells and weapon arts are built, see [creature-spells.md](creature-spells.md) |
| Side effects of single arts | per class | columns "Fehlt" in the tables above |

Already there, although older notes called it open: reading runes (`HeroCharacter::read_rune`), the page of the arts with dragging onto the bar (docs/module-hud.md), extra levels and regeneration from items and sets (`rules::apply_art_bonuses`, effects 813 and 814), experience for kills of summoned creatures, the fan of the multi arrow 1005, the night model of the Vampiress.

New heroes start only with the arts of the template whose bit 0 is clear (`HeroCharacter`, OpenSacred `arts.md` "The heroes' starting arts"): the Seraphim only with 1071, not with spell 18.
