# combat: Kampfkünste

Teil von [module-combat.md](../module-combat.md).

## Kampfkünste im Spiel (#3708)

`engine/game/arts.h/.cpp` (`HeroArts`, gehört dem Kampf: `Combat::arts()`), Tests `tests/test_arts.cpp` (`combat_arts_*`). Ablauf, Zeitpunkte und Wirkungen sind aus OpenSacred `docs/re/arts.md`, `effects.md` und `sound.md` übernommen (dort am Code der GOG-Exe 2.28 gelesen, teils im Original gesehen; hier nicht selbst nachgeprüft, kein Code übernommen). Selbst an der Exe gelesen sind die Zahlen beider Kunsttabellen und die Bildnummern (`rules/art_tables.inc`, `hud/art_pieces.inc`).

Weitere Abschnitte in eigenen Dateien:

- [kampfkuenste/ablauf.md](kampfkuenste/ablauf.md): "Bedienung", "Ablauf", "Rules for all"
- [kampfkuenste/klassen.md](kampfkuenste/klassen.md): "Seraphim", "Seraphim: what the original does (SAC-6044)", "Flying blades (1054)", "The thrown weapon (1013)", "Andere Klassen", "Battle Mage and Dark Elf: what the original does (SAC-6045)", "Vampiress and Daemon: what the original does (SAC-6047)", "Wood Elf and Dwarf: what the original does (SAC-6046)", "The fires of the gun arts (1086, 1087)", "Back-breaker (1010)", "Flight of the Daemon (1094)", "Gerufene Kreaturen"
- [kampfkuenste/combos.md](kampfkuenste/combos.md): "Combos"

### What is still missing

As of 2026-12-23, card SAC-3708, checked against the code. The tests `combat_arts_*` and `combat_night_form` cover what is built, they do not prove that an art equals the original. The addresses come from OpenSacred `arts.md` and were not read again here.

| Missing | In the original | State here |
|---|---|---|
| Weapon arts and some spells of creatures | trappers, the black magician, ice elf and dryad arts, dragon breath, summons, shields | the spells and weapon arts are built, see [creature-spells.md](creature-spells.md) |
| Side effects of single arts | per class | columns "Fehlt" in the tables of [klassen.md](kampfkuenste/klassen.md) |

Already there, although older notes called it open: reading runes (`HeroCharacter::read_rune`), the page of the arts with dragging onto the bar (docs/module-hud.md), extra levels and regeneration from items and sets (`rules::apply_art_bonuses`, effects 813 and 814), experience for kills of summoned creatures, the fan of the multi arrow 1005, the night model of the Vampiress.

New heroes start only with the arts of the template whose bit 0 is clear (`HeroCharacter`, OpenSacred `arts.md` "The heroes' starting arts"): the Seraphim only with 1071, not with spell 18.
