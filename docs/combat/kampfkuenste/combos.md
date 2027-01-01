# Kampfkünste: Combos

Teil von [kampfkuenste.md](../kampfkuenste.md).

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

**Choices of the engine.** `assumption:` the runner takes its hostiles from 1000 units around the hero, the original from the hero's own list, whose range was not read. The original maps art ids for the other form of a hero (`0x552370`), which is not implemented. A combo on the bar is saved like the rest of the bar ("Saving").
