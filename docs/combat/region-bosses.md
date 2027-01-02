# Region bosses

Read in the exe (SAC-9334). Code: `engine/game/region_kills`, `engine/game/combat_regions.cpp`, tests `region_kills_*`.

- **Regions:** table 7 of `Balance.bin` (64 bytes a row, in memory at `0xAAAD28`) names 9 regions with up to 16 areas each and the kills they start with: South core 7500, North core 7500, swamp 5500, desert 8500, north 6500, lava 5500, Shaddar'Nur 3500, upper and lower Underworld 7500 each. Area 16 stands in the desert and in the north, the first row wins.
- **What counts:** each kill by the hero or one of his own (`0x5348D1` to `0x534A5C`, `0x5364C7`) is written into his statistics (`0x424250`), which lowers the counter of the region the dead creature lies in by one (`0x423CB0`). Creature type 71 does not count (`0x47`).
- **Final battle:** the first time the counter is below 1000 (and not 0) the line `UI_REGION_FINALBATTLE` appears, or `UI_REGION_ANCARIA` when all nine regions have called. Event `0x1A` then runs the script function `RegionCounterZero<n>` (`0x6197C6`), n from the last field of the row. So South core needs 6501 kills.
- **The scripts** set up quest 5080 + n: six creatures (twelve for region 8) at a fixed place, a compass target, and the end of the quest when the group is dead.
- **Start values:** the counters are filled when the statistics object is made (`0x425290`), and it dies with the engine object (`0x60D540`). No save section holds them.

**Deviation:** our save keeps the counters (section `RKIL`), otherwise hardly anybody would ever see a boss. In the original mode the save is not read (`SessionConfig::region_kills_forget`). In a network game the exe does not count in `0x424250` but takes the value from the server (message `0x69`, `0x7DC260`); here the host counts the kills of all players. Which kills the original server counts has not been read. The window that shows "region (left/all)" (`0x6C6C50`, `UI_REGION_REGION`) is missing.
