# The Vampiress's night form

As of 2026-12-23, cards SAC-3872, SAC-5742 and SAC-5949. Read in the GOG exe 2.28 unless a line says otherwise; the running original was not started for this. Code: `engine/game/arts_night_form.cpp`, tests `combat_night_form`, `combat_night_model` and `combat_arts_vampiress`.

Short version: the guides that say the vampire form loses health by day are right. She can change at any time, but outdoors by day the sun burns her, and the skill Vampirism lowers the loss.

## Changing form

- Art 1022 turns creature type 6 into type 7 (bit `0x2000`), art 1023 or the end of the time turns it back (`0x557040`).
- The night form lasts `24 + 6 L` s, twice that outside the day (`0x5128C3`), and with six pieces of set 42 another `1.4 D` times (`0x5128D6`, D is the factor of the difficulty).
- Each change, in either direction, puts the day arts 1022, 1024, 1026, 1028 and 1073 to 1076 back to their full waiting time (`0x557336` to `0x55792B`).
- The base attributes come from `Creature.pak` record 7 in the night form and 6 in the day form (`0x55796A` to `0x5579E2`). Attack speed, cast rate and pace lose 15 before their bounds (`0x57CA2E`), the pace stays at 100 or more (`0x57D299`).
- The change into the night form plays sound 2079 (`0x513D65`), the way back has none. Ring and sound 2085 belong only to the form running out by itself (`0x587ED0`).
- Raised dead (1034) fall when she returns to the day form (`0x5307A6`; found by OpenSacred, not read again here).
- The bar has a row for each form. `Creature_ChangeForm` calls `0x5D9240` (night, local player, 1), which sets or clears bit 1 of the inventory's `+0x1162`; every read and write of a bar record adds that bit to `2 s` (`0x5D9460`, `0x5D94C0`, `0x5D96C0`). The selected slot (`+0xD5A`) is one for both rows: with the local player the change selects it again in the new row (`0x5D9860`).
- A new hero gets her first art in slot 0 of the day row (`0x60D9F0` calls `0x55FC00`); the night row stays empty until the player fills it. The engine fills empty slots instead (`fill_art_bar`, see [abweichungen.md](../abweichungen.md)), in each row only with arts that form can use.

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

## Model, claws and equipment

`Creature_ChangeForm` (`0x557040`) only swaps the type at `+0x10` between 6 and 7 and the bit `0x2000` at `+0x14`. Everything else follows from those two:

- **Model:** `VLADY_N` with its own motions. The running motion goes on at the same point.
- **Claws:** the function that picks the slot for standing, walking, running, stance and attack sets the weapon class to 0 while the bit is set (`0x5467C9`): slots 1, 27, 40, 14 and 79 onwards. The rider does the same (`0x588404`).
- **Damage:** the weapon class query itself (`0x546F80`) knows no form. The character values (`0x5796A0`) and the weapon skill (`0x578ED0`) use it, so damage, bonuses and skill of the equipped weapon keep counting. Guides say the same.
- **Bow:** she does not shoot in the night form and strikes from close up (`0x4E03AD`), and the cursor shows no shot (`0x612614`).
- **Reach:** the size table (`0x4DBC60`) has no entry for type 7, so 130 applies whatever she holds.
- **Hair:** the default piece in slot 0 (`0x426580`, 4028 for type 6) has no entry for type 7, the night model has its own hair.
- **Worn pieces:** they are drawn in mode `0xC` (`0x44B859`, `0x40C320`): texture times `GRN_SHADETEXTURE04` times 2 times a pulsing gray of `(1.75 - 0.25 sin(0.004 ms)) * 127.9`, unlit and added to the picture (ONE, ONE). Dark armour turns into a copper sheen, light parts glow. Only the default pieces (`Items.pak` flag `0x2000000`, `0x426550`) are exempt.

Code: `Combat::hero_type`, `Combat::update_weapon`, `ActorScene::hero_model`, `hero_outfit` for class 7, `compose_shimmer`. Test `combat_night_model`.

## Look of the change

Taken from gameplay footage of the original, not from the exe: red balls of light with tails that turn yellow circle her for the first half of the motion and close in, then a column of fire rises off her and ends in sparks. The code is `HeroArts::add_change_comets` and the entry for 1022 and 1023 in `engine/scene/art_fx.cpp`.

## Assumed

- What hangs in her hands or on her back is not drawn: footage shows no sword or shield, the place in the exe was not found.
- Number, size, colour and path of the balls of light are estimated by eye. No footage of the way back was found, it uses the same column of fire without the balls.
- The swing sounds like bare hands, the hit like the equipped weapon.
- "Fights" (query `0x11` in the exe) is a swing, an art in progress or the 2 s after a fight here.
- Colour and size of the smoke are estimated, the original places object 856, variant 9.

## In a multiplayer game

The original's network was not read, this is our own design (SAC-5949). The other players see her model, shimmering pieces, empty hands, the motions of weapon class 0 and the change with its balls of light, fire and sounds.

- Every state of a hero on the wire carries the present creature type and the clock of the change (into the night, back, time over), see [protokoll.md](../net/protokoll.md). Whoever joins later therefore sees the right form with the first state, without the effect of a change that is over.
- What she wears travels as a message of its own, `HeroLook`. The other heroes are drawn with their equipment by it, in the day form and for every class.
- The effect is not sent: `coop::RemoteForms` derives it from the clock with the same functions her own engine uses (`engine/game/form_change.h`). A form that changes without a clock (her death, a gap in the connection) changes silently.
- Only class 6 can be shown as type 7, whatever a player sends. The host uses the present type for the reach of creatures against her.

Test `net_night_form` (host, player and a third who joins later), `net_form_wire`, `net_shown_type`.
