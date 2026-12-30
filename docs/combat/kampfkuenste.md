# combat: Kampfkünste

Teil von [module-combat.md](../module-combat.md).

## Kampfkünste im Spiel (#3708)

`engine/game/arts.h/.cpp` (`HeroArts`, gehört dem Kampf: `Combat::arts()`), Tests `tests/test_arts.cpp` (`combat_arts_*`). Ablauf, Zeitpunkte und Wirkungen sind aus OpenSacred `docs/re/arts.md`, `effects.md` und `sound.md` übernommen (dort am Code der GOG-Exe 2.28 gelesen, teils im Original gesehen; hier nicht selbst nachgeprüft, kein Code übernommen). Selbst an der Exe gelesen sind die Zahlen beider Kunsttabellen und die Bildnummern (`rules/art_tables.inc`, `hud/art_pieces.inc`).

Weitere Abschnitte in eigenen Dateien:

- [kampfkuenste/ablauf.md](kampfkuenste/ablauf.md): "Bedienung", "Ablauf", "Rules for all"
- [kampfkuenste/klassen.md](kampfkuenste/klassen.md): "Seraphim", "Seraphim: what the original does (SAC-6044)", "Flying blades (1054)", "The thrown weapon (1013)", "Andere Klassen", "Battle Mage and Dark Elf: what the original does (SAC-6045)", "Vampiress and Daemon: what the original does (SAC-6047)", "Wood Elf and Dwarf: what the original does (SAC-6046)", "The fires of the gun arts (1085, 1086, 1087)", "Back-breaker (1010)", "Flight of the Daemon (1094)", "Gerufene Kreaturen"
- [kampfkuenste/combos.md](kampfkuenste/combos.md): "Combos"

### What is still missing

As of 2026-12-23, card SAC-3708, checked against the code. The tests `combat_arts_*` and `combat_night_form` cover what is built, they do not prove that an art equals the original. The addresses come from OpenSacred `arts.md` and were not read again here.

| Missing | In the original | State here |
|---|---|---|
| Weapon arts and some spells of creatures | trappers, the black magician, ice elf and dryad arts, dragon breath, summons, shields | the spells and weapon arts are built, see [creature-spells.md](creature-spells.md) |
| Side effects of single arts | per class | columns "Fehlt" in the tables of [klassen.md](kampfkuenste/klassen.md) |

Already there, although older notes called it open: reading runes (`HeroCharacter::read_rune`), the page of the arts with dragging onto the bar (docs/module-hud.md), extra levels and regeneration from items and sets (`rules::apply_art_bonuses`, effects 813 and 814), experience for kills of summoned creatures, the fan of the multi arrow 1005, the night model of the Vampiress.

New heroes start only with the arts of the template whose bit 0 is clear (`HeroCharacter`, OpenSacred `arts.md` "The heroes' starting arts"): the Seraphim only with 1071, not with spell 18.

## Arts without a sound

Test `combat_arts_sounds_all` (`tests/test_arts_sounds.cpp`) orders every art of all eight classes and collects its sounds: those of the art, its own cry and the hero's weapon strikes. The class's battle cry is rolled and does not count. The arts below stay silent here. The test fails when this table and its list name different arts.

| Art | Why |
|---|---|
| 27 cataract | no sound at the cast (`0x51E110`), at the act (`0x522480`) or from its object 825 |
| 38 camouflage | no sound at the cast, at the act or from its object 847 |
| 1005 multi-shot | plays no clip and no sound |
| 1023 change back | the Vampiress's executor `0x50E6C0` pushes a sound for 1022 only |
| 1024 domination | only the loop 2075 of its object 857 |
| 1025 domination by night | only the loop 2075 of its object 857 |
| 1031 master bite | only the loop 2075 |
| 1033 death's kiss | only loops: 2077 at each cursed creature, the skull's 2058 |
| 1036 distracting bat | no sound in its case of the executor |
| 1037 guarding bat | no sound in its case of the executor |
| 1042 viper | its sights 864 are a silent variant |
| 1045 arrow deflection | no sound |
| 1046 spell deflection | no sound |
| 1064 kick of the Wood Elf | a clip that strikes nothing |
| 1082 frenzy | only the loop 2040 of its object 1019 |
| 1094 rage of the Daemon | silent but for the battle cry, seen in the original |
| 1101 ring of poison | the Daemon's executor `0x5192E0` plays nothing for it |
| 1102 breath of fire | the Daemon's executor plays nothing for it |

Source: OpenSacred `docs/re/sound.md` "Spells and arts" and `docs/re/arts.md` (read there in the exe). The looping sounds named above are not built yet (SAC-7773 left them out). The numbers SAC-7773 added (2002, 2020, 2042, 2078, 2105, 2110, 2113, 2117, 2122) were checked here: the reference exe pushes each at the address the note gives.
