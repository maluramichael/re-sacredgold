# The Vampiress's night form

As of 2026-12-22, card SAC-3872. Read in the GOG exe 2.28 unless a line says otherwise; the running original was not started for this. Code: `engine/game/arts_night_form.cpp`, tests `combat_night_form` and `combat_arts_vampiress`.

Short version: the guides that say the vampire form loses health by day are right. She can change at any time, but outdoors by day the sun burns her, and the skill Vampirism lowers the loss.

## Changing form

- Art 1022 turns creature type 6 into type 7 (bit `0x2000`), art 1023 or the end of the time turns it back (`0x557040`).
- The night form lasts `24 + 6 L` s, twice that outside the day (`0x5128C3`), and with six pieces of set 42 another `1.4 D` times (`0x5128D6`, D is the factor of the difficulty).
- Each change, in either direction, puts the day arts 1022, 1024, 1026, 1028 and 1073 to 1076 back to their full waiting time (`0x557336` to `0x55792B`).
- The base attributes come from `Creature.pak` record 7 in the night form and 6 in the day form (`0x55796A` to `0x5579E2`). Attack speed, cast rate and pace lose 15 before their bounds (`0x57CA2E`), the pace stays at 100 or more (`0x57D299`).
- The change into the night form plays sound 2079 (`0x513D65`), the way back has none. Ring and sound 2085 belong only to the form running out by itself (`0x587ED0`).
- Raised dead (1034) fall when she returns to the day form (`0x5307A6`; found by OpenSacred, not read again here).

## Sun

`0x560A16` to `0x560DAD`, every 4 s while the night form lasts. She burns if all of this holds:

- it is day: after 05:20 and before 20:20 (`0x41BA60`),
- she is on the ground floor and the sector is no dungeon (`0x63D260`),
- `f = L / (L + S)` is above 0.03, with L the level of art 1022 in play and S the level of the skill Vampirism with its bonuses.

The loss is `floor(floor(H / 5) * f * f)` of her current health H, at least 1 and never the last point. No resistance and no knockdown apply. A red number and dark smoke show it.

| L | S | loss at 133 health |
|---|---|---|
| 1 | 0 | 26 |
| 1 | 1 | 6 |
| 1 | 3 | 1 |

OpenSacred measured 6 of 133 at L 1, S 1 in the running original, which matches.

## Bloodlust

A value x per creature (`+0x584`), used on each strike that lands (`0x56DB08` to `0x56DBAC`), after the critical hit:

- Night form, not in the sun: if x is at most 90, `x = (x + 10) * 1.1`. The strike then gains `floor(x * d) / 65`, so up to about 2.7 times the damage d.
- Night form in the sun, or day form: x becomes 0, no bonus.
- x falls by 5 per second, by 1 while she fights (`0x537DEC`).

## Assumed

- "Fights" (query `0x11` in the exe) is a swing, an art in progress or the 2 s after a fight here.
- Colour and size of the smoke are estimated, the original places object 856, variant 9.

## Not built

The model of the night form and its claws (weapon class 0): she keeps the look and the weapons of the day form.
