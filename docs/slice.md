# Oracle and checkpoints of slice 1

The oracle is the original itself: `Sacred.exe` of the GOG release 2.28 (md5 `b35c68aa71b2df1f99ba7e8232fb1013`) gets fixed inputs and saves pictures at fixed checkpoints. The engine is compared against them at the same points. The game runs natively under Windows on a hidden desktop: no window, no focus, no sound.

## Setup

| Part | Where | What it does |
|---|---|---|
| Runner | `tools/oracle/native/run.py` | copies the GOG installation into a throwaway folder (`--from`), writes `Settings.cfg` for 1024x768, starts the game on a hidden desktop with a memory and time limit, turns the pictures into PNG |
| Hook | `tools/oracle/native/hook.cpp`, `blend.h`, `build.py` | 32-bit DLL in the game process: plays the scenario, saves the frames the game shows |
| Scenarios | `tools/oracle/scenarios/*.txt` | the inputs and checkpoints |
| Comparison | `tools/oracle_compare.py`, `tools/oracle/masks.txt` | per checkpoint the share of pixels that differ by more than 24 in a channel, and the mean difference, outside the masks; limit 1 %, burst pictures (`-NNN`) are only listed |

Build the hook once, then run one scenario per fresh game copy and record into `.local/oracle-native/<name>/` next to the game folder of the tests (`.local/game`). `sacred_test` reads `$SACRED_ORACLE` if set, otherwise `<game>/../oracle-native/` and, for files that are not there, the older recordings in `<game>/../oracle/`:

```
uv run --no-project python -I tools/oracle/native/build.py
uv run --no-project python -I tools/oracle/native/run.py <new folder> .local/oracle-native/<name> --from <installed GOG game> --scenario tools/oracle/scenarios/<file>.txt
```

| Scenario | Output name | Options | What it records |
|---|---|---|---|
| `slice1.txt` | `slice1a` | `--movies --seconds 900` | program start to the chapel, `p01` to `p09` |
| `logo-skip.txt` | `logo-skip` | `--movies` | held Escape and held click during the logo films |
| `s6.txt` | `s6-gog` | `--seconds 300` | the chapel at rest and a walk out of it |
| `menus.txt` | `menus` | | Extras, credits, multiplayer, load game, options |
| `heroes.txt` | `heroes` | `--no-heroes --seconds 400` | hero choice of both campaigns, name field |
| `saves.txt` | `s7` | `--seconds 400` | Esc menu and save windows; writes `saves/GAME01.PAK` and `s7-live/menu-load-filled.png` next to the output folder |
| `save-state.txt` | `s7-laden` | `--seconds 300` | saves with a known state: `saves/GAME00-hand.PAK`, `saves/GAME00-gelaufen.PAK` |
| `save-world.txt` | | | saves with a known world state; later steps are appended to `<output>/cmd.txt` by hand |
| `save-gold.txt` | `s7-gold` | `--put GAME00-tuer.PAK Save/GAME01.PAK --seconds 300` | sells and buys at a merchant; pictures and saves with 52, 252 and 121 gold |
| `stroke-walk.txt` | `stroke-walk` | `--seconds 500` | a click on the ground 150 to 750 ms after the click on a goblin: blows in `stroke.txt`, action and place per frame in `try-<ms>.txt` |
| `walk-to-and-fro.txt` | `walk-to-and-fro` | `--seconds 500` | the hero at the place where he turns round at a way point, five runs at 60 frames per second, one line per frame in `log.txt` |
| `s8-laufen.txt` | `s8-laufen` | `--seconds 400` | the walk of `tools/play/s8-laufen.txt`: the hero in every frame in `s8-trace.txt`, ten pictures `s8-e1` to `s8-h2`. Two runs (30.12.2026) have the hero at the same place in all 2330 lines, only the time of his idle motions differs |
| `s9-kampf.txt` | `s9-kampf` | `--seconds 1800` | 104 goblin warriors killed by a new Seraphim, every blow and the items on the ground in `s9-kampf.txt`; count with `tools/oracle/fight_count.py`, result in [module-combat.md](module-combat.md) "Counted fights" |
| `save-load-engine.txt`, `save-resave.txt` | | `--put <file> Save/GAME01.PAK` | does the original read a save the engine wrote? |

Sacred runs only once at a time: a second instance exits at once, so scenarios run one after another. Saves and pictures are game data and stay out of the repo.

Scenario commands: `move x y`, `click [x y [hold_ms]]`, `rclick [x y [hold_ms]]`, `down [x y]` and `up` (hold the left button while other commands run), `key <virtual key> [hold_ms]`, `keydown <virtual key>` and `keyup <virtual key>`, `type <text>`, `sleep <ms>`, `shot <name>`, `burst <name> <count> <pause_ms>`, `copy <file in the game> <name in the output folder>`, `quit`. The hook has more commands for reading and changing the game's state, listed at the top of `hook.cpp`. `walk <x> <y>` orders a run to a point on the ground, `clock <n>` lets the game count exactly 1/n s per frame however slow the software device is, and `trace <ms>` (after `clock`) logs place, way point, frame of the last search and world tick of the hero in every frame.

`trace <name> <count> <pause ms>` writes the hero into `<name>.txt` while the next commands run: `count` lines, one per `pause ms` of the game's time (`0xCD7A60`) and at most one per frame, in the line format of the engine's trace (`app/walk_trace.cpp`). `p` is the place in world units, a cell is 53.6656 of them, so cell and place within the cell are both in it. The engine writes a line only when something changed, the hook writes every one. Lines with a `#` name the inputs and pictures in between. `quit` waits until the trace is complete. Use it together with `clock 60` and `wait <ms>`, which waits for that much time of the game (`sleep` waits for real time): at the end of a `wait` the game stands until the next command has done its input, and `clock` starts right after a tick of the world, so every run sees the inputs in the same frames. Keep inputs away from the ticks (every 6 frames), at the edge one counts a tick earlier or later from run to run. Without `clock` there are only as many lines per second as the software device draws frames, 2 to 11. Names for `shot`, `copy` and `trace` may point into a sibling folder (`..\saves\GAME01.PAK`).

Three commands count fights (`tools/oracle/native/fight.h`). `stats <name>` writes the hero (health, attack, defence, the damage range of the statistics window, experience, place) and the foe he struck last (the same, with type and level) into `<name>.txt`, once at the call and again after every blow; without a name it stops. A `blow` line before them says who struck whom, the damage, the health before it and the seconds the hero has been in combat stance since his last death (survival bonus). It comes from the one call of the strike routine `0x56B130` (at `0x532047`), which the hook leads through itself, so misses are counted too: damage 0. `ground <name>` writes the items within 12 cells of the hero. `fight <type> <name> [<kills>]` kills the nearest creatures of a type the way a player does, with the left button held on them, and writes `stats` during the fight and `ground` after every kill. After two seconds without a blow it aims and presses anew. It keeps the hero's health full and sets the share of experience on Bronze to 0 (`0xAD4C14`), so that a kill gives 1 point and he stays on his level. Setting the points back instead kills him: the game keeps them twice. No test reads this recording. `run Sector51039Init` lets the game's own script place four more goblin warriors before the chapel, on levels it rolls itself.

## What the hidden desktop needs

- **Ground transitions.** Without a visible screen the game gets the software device of Direct3D 7 (RGB). It draws the two-stage draw of the ground transitions (stage 1 takes the colour of stage 0 and the alpha of its own texture) as plain white triangles. `blend.h` rasterizes exactly these triangles itself.
- **Half a pixel.** The same device picks other texels than the Wine pictures show where texels lie exactly on pixels. The hook moves the vertices of point sampled draws by -0.5 when they are alpha tested (world sprites) or have z = 0 (menu frames); without this the chapel stands one pixel off the ground. The ground itself (z above 0) stays.
- **Films.** Without an audio renderer DirectShow refuses the film's sound and Sacred skips every film. The hook swaps `CLSID_DSoundRender` for the null renderer in `CoCreateInstance`.
- **`COMPAT_VIDEO`.** With this entry in `Settings.cfg` the film loop (`0x6A0EA0`) presents through its own surface and the hook sees no film. The recorded films therefore show the other placement of the original, shifted up (`docs/module-video.md`, "Placement of the film"). The test `intro_film_vs_oracle` compares the 15 pictures of the intro burst with the engine (0 to 1 permille). The game writes the entry back when it exits; `run.py --movies` removes it before each run.
- **Draw functions.** Direct3D writes the function table of its device anew while the game runs, which takes the hook out: white ground transitions in the pictures (seen in `s7-gold`, recorded before) and with `clock` 3 instead of 60 frames per second. The hook looks before every frame and puts itself back in.
- **Keys.** The game turns `WM_KEYDOWN` into characters itself, so the hook sends no `WM_CHAR` for Backspace, Return and Escape.
- **Speed of the intro.** The intro film runs slower than real time (143 s of film take more than 200 s), so `slice1.txt` skips it with Escape after the burst.

The original DLLs are neither replaced nor patched on disk; the hook changes function tables in memory only.

## Checkpoints (`slice1.txt`)

Seraphim, Ancaria campaign, difficulty Bronze, the name as offered ("Seraphim"). The mouse rests at (1000, 600) for still pictures.

| Checkpoint | Input before it | What to see | Covers |
|---|---|---|---|
| `p01-start-000` to `-054` | program start, one picture a second | black, the ASCARON film, the OEM film ("Strategy First"), the loading screen, the main menu | S1 |
| `p02-menu` | wait | main menu of the addon view, version "2.28 ASE" at the bottom right | S2 |
| `p03-heldenwahl` | click (512, 288) "Ancaria Campaign" | hero choice: eight figures, all dark | S3, S4 |
| `p04-seraphim` | click (215, 380) | Seraphim lit and moving, name field, difficulty, "Start Game" | S4 |
| `p05-laden-000` to `-009` | click (600, 714) "Start Game", every 0.5 s | loading screen with step names | S5 |
| `p05-intro-000` to `-014` | every 10 s | intro film with bars | S5 |
| `p06-traum` | Escape, wait | first game scene: window "The Dream..." | S6 |
| `p07-tipp` | click (370, 625) "OK" | tip "Welcome to Ancaria!" | S6 |
| `p08-erste-schritte` | click (350, 462) "OK" | tip "Introduction - First Steps" | S6 |
| `p09-kapelle` | click (350, 448) "OK" | the chapel without windows | S6 |

## Reproducibility

Two runs of `slice1.txt` one after another, compared with `tools/oracle_compare.py` (25.12.2026):

| Checkpoints | Differing pixels |
|---|---|
| `p02-menu` (2 masks) | 0.00 % |
| `p03-heldenwahl` | 0.44 % |
| `p04-seraphim` | 1.2 to 2.4 %, over the limit: the idle motion of the figures is caught at another phase |
| `p05-laden-000` to `-009` | 0.00 to 0.59 % |
| `p06-traum` to `p09-kapelle` | 0.07 to 0.49 % |

Burst pictures of films drift by fractions of a second between runs and are only listed. In one run the intro stopped after 20 s and the game stayed on the loading screen, so `p06` to `p09` showed the loading screen; the next run was fine.

## Engine against these pictures

The picture tests of `sacred_test` read the native recordings in `.local/oracle-native` next to the game data (or `$SACRED_ORACLE`), and fall back to the older Wine recordings in `.local/oracle` only for files that are not recorded natively (`tests/oracle_path.h`). Five cases fit only the native recordings, because the older ones show another moment: `ui_startup_loading`, `ui_newgame_loading`, `ui_newgame_loading_phases`, `scene_chapel` and `hud_stats_inventory`. Without the native file they print `skipped <case>: native recording missing` instead of comparing with the older one. Record all scenarios of the table above into `.local/oracle-native/<name>`, then:

```
.local/bin/sacred_test.exe <game> vs_oracle
```

Result on 28.12.2026 with recordings made only by `tools/oracle/native/run.py`: all checks pass, except that the ten walk checks (`walk_pictures`, traces of `s8-walk`) are skipped because their traces are not ported. What had failed on 25.12.2026 and how it was settled:

| Tests | What differed | Cause and fix |
|---|---|---|
| `ui_startup_loading`, `ui_newgame_loading`, `ui_newgame_loading_phases` | another loading step at the same picture number | The native game loads fast, so the burst `p05-laden` catches other steps than the Wine run: `-000` and `-001` "Mixloader", `-002` and `-003` "Initgame" at 45 and 77 px fill, `-004` "Scripts" at 755 px. The tests name these frames. The start burst has "TypeManager" (10 px) at `p01-start-036`; the "Ready" frame at full fill falls between two shots a second apart. After a new recording check the assignment by eye. |
| `scene_chapel`, `flow_population`, `flow_scene_actors` | the novice stands in the middle of the chapel | A real difference between the runs, not the sound setting: natively she starts at cell 3239,2525 outside (floor 0), walks the straight line through the door and ends at 3237,2514 on floor 1 (hook command `find 679`, three runs). In the Wine runs she stayed in the door at 3238,2518. The engine searched again after 2.5 s with the goal on the floor she stood on (outside, so no way) and stopped in the door; the goal now counts as floor 1 when the target cell lies in the house (`CreatureBrain` re-search). The "?!" above her bobs, its phase differs between runs, so the floor area next to it is cut out. |
| `ui_hero_frame`, `ui_options` (seams) | one pixel lines of the window frames | the software device rounds a one pixel seam to the neighbouring pixel; the tests take the best shift of one pixel |
| `ui_hero_choice` (4 heroes, 61 to 66 per mille, limit 60), `ui_campaign_screens` (31 and 33, limit 25) | figures and water | the figures stand in another phase of their idle motion in every run, the water moves, the "<empty>" labels fade: two native runs of `slice1.txt` differ by 12 to 24 per mille (Reproducibility above). The limits are 70 and 35, above the measured values. |
| `hud_stats_inventory` | defense 26, the test expects 30 | the numbers in the test were read from the Wine picture; the native picture shows 32/26 like the engine |

The reader tests of the saves (`original_save_*`, `original_world`) keep their fixtures in `.local/oracle/saves`: they expect the calendar minute, the position and the name of the wings of the older saves to the digit, and a native run saves at another moment and rolls another item name. Those are no picture tests and stay as they are.

The intro stall (the intro stopped after 20 s and the game stayed on the loading screen) did not occur in this recording of `slice1.txt`; it is still not understood.

## Open points

- **Limit of the oracle.** The pictures come from the software device of Direct3D 7 plus the two corrections above, not from a graphics driver. Filtering and rounding may differ from the original on real hardware.
- **Sound** is not recorded: the game runs with `nosound` and the hook blocks the sound APIs.
- **Walk recordings.** The scenario `s8-laufen.txt` records the walk natively, but the walk picture test still reads the older `s8-walk` runs and runs only where those files exist.
