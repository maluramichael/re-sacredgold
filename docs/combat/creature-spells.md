# Spells of the creatures

What a creature of Sacred Gold 2.28 casts, when, and what the spell then does. Engine: `engine/game/creature_casts.cpp` (who and when), `engine/game/creature_specials.cpp` (the specials of single types and summons), `engine/game/creature_arts.cpp` (the weapon arts), `engine/game/creature_spells.cpp` (effects), tests `combat_creature_arts*`, `combat_creature_specials*`, `combat_creature_weapon_arts*` and `net_world_creature_spells`.

"Read" means read in the decompiled GOG Exe 2.28 for SAC-6008, SAC-6136 and SAC-6320. "Reported" means taken from OpenSacred (`docs/re/ai.md`, `docs/re/arts.md`), not checked here.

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
| cage only | 187, 205 to 208, 253 to 255, 330 to 332 | cage (40) | reported |
| ice druid | 141 | cage (40); keeps 350 to 600; near, one decision of three: staff art 1018 (one of six 1019) or light blades (17) about itself (`0x4D4E50`, mark 0x209) | read |
| black magician | 271 | walks in from beyond 350; under 200 teleports up to 500 per axis; else ice shards (34) in one of two (mark 0x20) | read |
| trappers | 34, 81 | one decision of three after the deadline: venom trap (1052, type 34) or bomb (1049, type 81) at the hero (mark 0x1000) | read |
| Sharifa | 697 | an ally: heals (7) the hero under 1/3 of his health, else 5, 34, 40, 13 or 39 at his foe (`0x4D31C0`) | read |
| spiders | 55, 75, 348 | from 371 on in 5 of 101 their shot (75) or spit; near: 75 shoots, 55 brings 2 to 4 young (75) or spits, 348 spits, sometimes with a plant cage | reported |
| flowers | 186, 333 | never walk; hand to hand under 1.5 reaches; in one of seven spit from under 400, the leap 1043 from 400 to 800 (`0x4D9674`, mark 0x211) | read |
| ice elf | 140 | lightning (13) or holy light (15) near the target | reported |
| child of the gods | 145 | chain lightning (33) or lightning (13) | reported |

- Dryad druid (216): after its deadline, in one decision of six, it blinks to 3 reaches beside a hero who fights it, poison clouds (39) grow at him (`0x4D2E10`), the next cast waits 2 s (reported).
- Scripts give a creature its own spell (+0x2B6, tag `0x67` of CreateNPC and SetNPCState): the chooser casts it instead of the type's (read; the values of the names reported). ECS_NOSPELL and unknown names give a random one of 5, 3, 34, 43 (read). Kept in the save (section `CSPL`).
- Deadline between casts (`+0x24D`, `0x4D4670`, read): now + `⌊(6 + rand() % 3 + k) (1 - level / 300) b⌋` s, k the casting magicians on the hero, b 0.8 for bosses and champions. Types 144, 182 and 183 have none.
- Aid (`0x4D31C0`, read): before its spell a magician helps a friend within 700 in 30 of 101 cases (types 311 and 312: 60): the heal (7) for one under 3/4 of his health, else a shield for one who fights, 24 in two of three, else 2. Types 127, 143, 144, 182, 183 and 212 never do.

## The cast

- Start `0x51E110`: the creature stops, faces the point and plays the spell's motion slot (`0x522030`) at speed 1.2. Reported.
- The spell acts once less than a share of the clip is left (`0x521D60`): 5 → 0.66, 13 → 0.5, 26 → 0.5, 49 → 0.64, 70 → 0.95, 71 → 0.2 (`game::cast_share`). Reported.
- Spell level (`0x580A10`): `⌊level / 5⌋ + 1`, bosses times `SpellFakBoss`, champions times `SpellFakChamp`.
- Damage: the record's pairs (table `0x952A38`) at that level, times the `MagieAll` band factor of the level `5 L - 2` (`0x56A800`, read). The strike (`0x56B130`) goes against the hero's resistances without a hit roll. Spells without damages in their record (49, 50) are the caster's own strike with its hit chance.

## The spells

Executor `0x522480`. Shapes, speeds and times are reported.

| Spell | What happens here |
|---|---|
| 2, 24 shields | on a friend for the record's first value in seconds: attack, defence and resistances by the record's pairs; 24 also burns within 120 of him once a second |
| 3 bear | summons about the target at the caster's distance, first walkable degree from a random one; type by caster (543/567, 68/70, 76/118, 587, 142, 145, else 545, `0x426F60`); no second one while the first lives (read) |
| 5 fireball | bolt, speed 130 + 8 L, 2 + 0.5 L s |
| 7 heal | the friend gains the spell's value |
| 11 fire circle | five flames of radius 50 at 80 about the caster for 3 s (scripted casters) |
| 13, 33 lightning | strikes the hero nearest to the point |
| 15 holy light | area of radius 150 |
| 17 light blades | radius 110 about the caster |
| 23 purgatory | wanders 40 a second after the hero |
| 25 stone, 40 cage | the hero is held 3 s: no step, strike or art |
| 26 meteors | up to 16 spots within 120 of the point |
| 29, 34, 38, 52 | bolts: fan of souls, ghost meadow, plague, deadly fire |
| 29 knock back | a hero under 0.4 caster levels + 5 spell levels is pushed by the record's value 1 and held 3 s, without damage (reported) |
| 39 poison cloud | up to 10 spots within 75 |
| 43 raise dead | a dead hostile creature of the sector stands up whole; its next death gives no experience |
| 49 eye lasers | the caster's own strike |
| 50, 70 | homing fire after 2.5 s or 0.9 s |
| 53 goblins' ball | lands after 2/3 s; where it strikes nobody it summons a creature of the caster's kind |
| 69 rings of flames | the point, 8 spots at 160, 12 at 320 |
| 71 fan of flames | ten rows toward the target, one kind of damage by the prince's type |
| 72 | the terror sprinters within 270 get attack and defence times (300 + 30 L) / 100 and resistances + 10 + 10 L for 20 + 6 L s |

## Arts, spit and breath

Level as for spells, all reported.

| What | Here |
|---|---|
| 1049 bomb (81) | lands after 2/3 s: once 6 + 9 L physical, 12 + 18 L fire, radius 80 |
| 1052 venom trap (34) | lands after 2/3 s: 4 + 5 L physical and poison a second for min(24 + L, 50) s, radius 80 |
| 1018 (141) | one ball of record 8 times the caster's weapon factors, flies on |
| 1019 (141) | two bolts of record 51 times its spell factors |
| spit (55, 348, 186, 333) | 455 to 606 units in 0.83 to 1.11 s, L (1 + dex / 200) physical and 5 times that poison (flowers 0.8 and 0.5) |
| shot (75) | a bolt with the spider's own strike |
| dragon breath (52, 74, 88, 100 to 103) | from 371 on in 5 of 101: nine ground fires ahead, 1.5 to 4 s, 2 (L + 9) physical and 2.5 (L + 9) fire each, once |

## The weapon arts

The decisions are read (SAC-6320), R(a, b) includes both ends. Reach is half the sum of both sizes.

| Kind | Types | Mark, address | Behaviour |
|---|---|---|---|
| ice elf champion | 146 | 0x20A, `0x4D8133` | under reach + 30 in one decision of three: 1067 or 1066 by a coin |
| Fetzer | 202, 344 | 0x21A, `0x4D9A62` | takes a mark in the fight: beside another Fetzer who fights the hero 0x21B in one case of three, else 0x217; in a network game always 0x217 |
| Fetzer | 202, 344 | 0x217, `0x4DA90D` | 1067 with b = 50, type 344 with b = 30 |
| Fetzer | 202, 344 | 0x21B, `0x4DA9EC` | 1067 with b = 15 |
| queen | 247, 354 | 0x217, `0x4DA90D` | 1067 with b = 50 |
| hell golem | 204, 350 | 0x21C, `0x4DAA8A` | 1059 with b = 15 |
| mini mummy | 192, 329, 342, 343 | 0x20D, `0x4D8C4F` | while two others of its group strike it runs to 1.5 reaches about the hero; else 1059 with b = 40 (`0x4D2D90`) |
| their leader | 363, bosses, champions | 0x20D, `0x4D8F49` | under 1.5 reaches it blinks to 3 reaches from the hero; else by a coin after its deadline (363 without one) it takes a dagger (type 1712), with one in hand it throws 1013 and 2 to 4 more; else it runs about at 3 reaches |
| dryad | 218, 219 | 0x20E, `0x4D8657` | under 2 reaches in one of three the leap 1003; from 2 reaches on in one of six an art of the bow: 1062 in one of three, else 1004 or 1008 by a coin |
| dryad after the leap | 218, 219 | 0x210, `0x4D8980` | shoots; without a bow she makes one (`0x4D4A80`, type 1732 or 1733); under 2 reaches back to 0x20E |

- The roll: the art comes when `⌊b p / 100⌋ > R(1, 100)`, p = 20, 60, 80, 100 or 130 from bronze to niobium. No distance is asked: the maker of 1059 or 1067 walks up to the hero first.
- The dryad's leap goes to a walkable point R(300, 500) from her that she cannot walk to straight and from where a way leads to the hero. Landing turns her mark into 0x210 (`0x50B70E`).

What the arts do, L the art's level (as for spells). Every strike of an art has the attack factor 1.3 + 0.125 L.

| Art | Here | Status |
|---|---|---|
| 1059, 1067 flurry | a strike at every hit point of the clip while the hero is within reach + 45, factor 0.75 + 0.05 L and 0.7 + 0.04 L | factors read from the record, strikes reported |
| 1066 hard hit | one strike, 1.8 + 0.2 L | same |
| 1062 | one arrow, 1.6 + 0.2 L | same |
| 1004 | one arrow, 600 a second for 1.5 s, 2.35 + 0.35 L | same |
| 1008 | homes at 400 a second for 5.66 + 0.35 L s and flies on, every 0.5 s 0.7 + 0.05 L | same |
| 1013 dagger | the damage of a dagger alone times 2.75 + 0.25 L, a throw every 0.7 s | reported |
| 1043 leap (flowers) | clip slot 144, takes off at 0.3 of it, flies half of it, at most 400 + 50 L far and a twelfth of the width high, no strike (`0x509E7B`) | read |
| 1003 leap (dryads) | clip slot 84, takes off at 0.25, flies a quarter | read |

Both arts of the hands count half with a weapon of class 8 or two weapons. Clips by weapon class are the heroes' (`game::weapon_art_slot`); mini mummies play 144 (one of three), 145 or 146 for 1059, hell golems by a coin 211, with class 2 212, or their first attack (reported). A slot the model lacks plays its first attack.

## Magic defence (effect 858)

`0x561860`, reported: with magic defence v on the hero (items and sets 41 at five pieces, 44, 59 and 65 at three) a creature's spell is turned aside with chance `v / (v + (1 + c / 100) L)`, L the caster's level, c its Magic Lore curve (skill 14). It asks before the ward and for the same spells; arts, spit and breath do not ask.

## The Dark Elf's ward (1046)

`0x561860`, read: with effect 0x1A active a spell is turned aside with chance `c / (caster level + 9 + c)`, `c = 5 w + 9`, w the art's level. A turned spell deals its damage times `1 + 0.05 w`, divided among the foes within 173 of the hero. The engine asks for the spells 5, 13, 23, 25, 26, 29, 33, 34, 38, 39, 40, 49 and 53, not for 50, 52, 69, 70 and 71 (reported). The Seraphim's light shield (22) deflects arrows only, so it does not react to spells.

## Network

The host decides. A cast goes to the players as `Msg::Cast` (creature, spell, level, point): they play the motion and the sights without damage. Damage and holds arrive with the host's hit message.

## Differences from the original

- Weapon arts go at heroes only, like the spells. So does the plain shot of a creature with a bow (`docs/module-combat.md`, "Creatures that shoot").
- A Fetzer whose own target is gone or fights another does not stop (`0x4D9A62`).
- The dryad looks for her landing place in steps of 0.1 rad with at most 8 way searches; the original turns by 0.01 rad.
- A thrown dagger flies at most 2,400 a second and is drawn as a bolt, not as the item. Other players do not see a dagger or bow taken in the fight.
- Shields deflect no arrows. A cage of an ally does not hold a creature.
- 1018 and 1019 shoot once per cast; the original keeps the staff's bolts for 29.5 + 0.5 L s.
- One brood of spider young and one summon of spell 3 per caster at a time.
- Spit ignores the caster's skill 2 curve.
- The spells strike heroes only, but for Sharifa's: against another creature a caster fights hand to hand.
- A ward's shared damage counts as magic damage.
