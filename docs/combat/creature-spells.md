# Spells of the creatures

What a creature of Sacred Gold 2.28 casts, when, and what the spell then does. Engine: `engine/game/creature_casts.cpp` (who and when), `engine/game/creature_spells.cpp` (effects), tests `combat_creature_arts*` and `net_world_creature_spells`.

"Read" means read in the decompiled GOG Exe 2.28 for SAC-6008. "Reported" means taken from OpenSacred (`docs/re/ai.md`, `docs/re/arts.md`), not checked here.

## Who casts

The mark at creature +0x25F comes from the type (`0x43C540`, read).

| Kind | Types | Behaviour | Status |
|---|---|---|---|
| low caster | 44, 48, 64 to 67, 80 | one spell each (29, 5, 26, 13); stone (25) from 400 away; keeps 240 to 300; else runs about or stands (`0x4D4E50`) | mark read, rolls reported |
| magician | 105, 127, 143, 144, 182, 183, 212, 216, 258, 262 to 270, 311, 312, 693, 700 | chooser `0x4D31C0`; cage (40) from 400 away; keeps 350 to 600 | chooser read, rest reported |
| dragon | 52, 74, 88, 100 to 103 | meteors (26) beyond reach + 500 | reported |
| big demon | 53, 94 | eye lasers (49) or homing fire (50) | reported |
| demon prince | 185, 250 to 252 | fan of flames (71) beyond reach + 30 | reported |
| guard | 184, 249 | homing fire (70) | reported |
| cage only | 141, 187, 205 to 208, 253 to 255, 330 to 332 | cage (40) | reported |
| ice elf | 140 | lightning (13) or holy light (15) near the target | reported |
| child of the gods | 145 | chain lightning (33) or lightning (13) | reported |

- Deadline between casts (`+0x24D`, `0x4D4670`, read): now + `⌊(6 + rand() % 3 + k) (1 - level / 300) b⌋` s, k the casting magicians on the hero, b 0.8 for bosses and champions. Types 144, 182 and 183 have none.
- Healing (`0x4D31C0`, read): before its spell a magician heals (7) a friend within 700 who is under 3/4 of his health, in 30 of 101 cases (types 311 and 312: 60). Types 127, 143, 144, 182, 183 and 212 never do.

## The cast

- Start `0x51E110`: the creature stops, faces the point and plays the spell's motion slot (`0x522030`) at speed 1.2. Reported.
- The spell acts once less than a share of the clip is left (`0x521D60`): 5 → 0.66, 13 → 0.5, 26 → 0.5, 49 → 0.64, 70 → 0.95, 71 → 0.2 (`game::cast_share`). Reported.
- Spell level (`0x580A10`): `⌊level / 5⌋ + 1`, bosses times `SpellFakBoss`, champions times `SpellFakChamp`.
- Damage: the record's pairs (table `0x952A38`) at that level, times the `MagieAll` band factor of the level `5 L - 2` (`0x56A800`, read). The strike (`0x56B130`) goes against the hero's resistances without a hit roll. Spells without damages in their record (49, 50) are the caster's own strike with its hit chance.

## The spells

Executor `0x522480`. Shapes, speeds and times are reported.

| Spell | What happens here |
|---|---|
| 5 fireball | bolt, speed 130 + 8 L, 2 + 0.5 L s |
| 7 heal | the friend gains the spell's value |
| 13, 33 lightning | strikes the hero nearest to the point |
| 15 holy light | area of radius 150 |
| 23 purgatory | wanders 40 a second after the hero |
| 25 stone, 40 cage | the hero is held 3 s: no step, strike or art |
| 26 meteors | up to 16 spots within 120 of the point |
| 29, 34, 38, 52 | bolts: fan of souls, ghost meadow, plague, deadly fire |
| 39 poison cloud | up to 10 spots within 75 |
| 43 raise dead | a dead hostile creature of the sector stands up whole; its next death gives no experience |
| 49 eye lasers | the caster's own strike |
| 50, 70 | homing fire after 2.5 s or 0.9 s |
| 53 goblins' ball | lands after 2/3 s |
| 69 rings of flames | the point, 8 spots at 160, 12 at 320 |
| 71 fan of flames | ten rows toward the target, one kind of damage by the prince's type |
| 72 | the terror sprinters within 270 get attack and defence times (300 + 30 L) / 100 and resistances + 10 + 10 L for 20 + 6 L s |

## The Dark Elf's ward (1046)

`0x561860`, read: with effect 0x1A active a spell is turned aside with chance `c / (caster level + 9 + c)`, `c = 5 w + 9`, w the art's level. A turned spell deals its damage times `1 + 0.05 w`, divided among the foes within 173 of the hero. The engine asks for the spells 5, 13, 23, 25, 26, 29, 33, 34, 38, 39, 40, 49 and 53, not for 50, 52, 69, 70 and 71 (reported). The Seraphim's light shield (22) deflects arrows only, so it does not react to spells.

## Network

The host decides. A cast goes to the players as `Msg::Cast` (creature, spell, level, point): they play the motion and the sights without damage. Damage and holds arrive with the host's hit message.

## Differences from the original

- Spell 3 (summon a bear) is not built; type 263 casts the fireball instead. The goblins' ball summons nothing where it misses.
- The shields (2, 24) as aid for friends and the knock back of the hero (29) are missing.
- Weapon arts of creatures, trappers (34, 81), the black magician (271), the ice druid's arts, Sharifa (697), dragon breath, spider shots and spit, scripted spells and the dryad druid's blink are not built.
- The spells strike heroes only: against another creature a caster fights hand to hand.
- A ward's shared damage counts as magic damage.
- Running casts, what flies, holds and the raised mark are not in the save.
