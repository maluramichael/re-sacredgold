# Kampfkünste: Bedienung, Ablauf, Regeln

Teil von [kampfkuenste.md](../kampfkuenste.md).

### Bedienung

- Rechte Taste in die Welt: die Kunst des gewählten Platzes auf die Kreatur unter dem Zeiger oder auf den Punkt (`0x6172C0`). Ist sie nicht bereit und steht eine Kreatur unter dem Zeiger, geht der Held hin.
- Tasten 6 bis 0 oder Linksklick wählen den Kunstplatz. Die Zoom-Rückstellung liegt dafür jetzt auf Pos1.
- Rechte Taste auf einem Platz legt die nächste bekannte Kunst darauf (eigene Festlegung; gezielt geht es über die Kunstseite des Inventars). Anfangs liegen erst die Waffenkünste, dann die Zauber auf den Plätzen. Die Belegung steht im Spielstand ("Saving").
- Zum Ausprobieren: Entwickler-Schalter `-cheat-arts` (alle umgesetzten Künste der Klasse auf Stufe 1, fünf Plätze), Stelle `kuenste` in `tools/try.txt` via `tools/try.py`.

### Ablauf

- Abstand (`0x4FD0F0`): 100 bis 250 in der Tabelle heißt Reichweite der beiden; liegt der Held mehr als 10 darüber, geht er heran und beginnt ab 30 darüber. Ist er näher, tritt er zurück ("Distance and step back").
- Bewegung: Platz nach Kunst und Waffenklasse, Tempo Angriffstempo oder 1, Zauber im Tempo des Wirkens (1,2, Waldelfe 1,0), alles mal GameSpeed. Die Attacke schlägt an jedem Trefferzeitpunkt aus MOTIONS.PAK (`0x4135D0`; Seraphim, Platz 211: sieben, 0,137 bis 0,747, Test `combat_arts_flurry`).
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
- Both banks are built (SAC-6140): the engine shows the row of the present form (`ArtBar` in `engine/game/hero_character.h`), our save keeps the night row in section `ABR2`. Behaviour on the change of form in [nachtform.md](../nachtform.md). Test `combat_arts_vampiress_bar`.
- Older saves without the two sections load an empty bar (filled as for a new hero) and no running art.
