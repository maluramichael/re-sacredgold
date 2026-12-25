# Oracle and checkpoints of slice 1

The oracle is the original itself: `Sacred.exe` of the GOG release 2.28 (md5 `b35c68aa71b2df1f99ba7e8232fb1013`) gets fixed inputs and saves pictures at fixed checkpoints. The engine is compared against them at the same points. The game runs natively under Windows on a hidden desktop: no window, no focus, no sound.

## Setup

| Part | Where | What it does |
|---|---|---|
| Runner | `tools/oracle/native/run.py` | copies the GOG installation into a throwaway folder (`--from`), writes `Settings.cfg` for 1024x768, starts the game on a hidden desktop with a memory and time limit, turns the pictures into PNG |
| Hook | `tools/oracle/native/hook.cpp`, `blend.h`, `build.ps1` | 32-bit DLL in the game process: plays the scenario, saves the frames the game shows |
| Scenarios | `tools/oracle/scenarios/*.txt` | the inputs and checkpoints |
| Comparison | `tools/oracle_compare.py`, `tools/oracle/masks.txt` | per checkpoint the share of pixels that differ by more than 24 in a channel, and the mean difference, outside the masks; limit 1 %, burst pictures (`-NNN`) are only listed |

Build the hook once, then run one scenario per fresh game copy and record into `.local/oracle-native/<name>/` next to the game folder of the tests (`.local/game`). `sacred_test` reads `$SACRED_ORACLE` if set, otherwise `<game>/../oracle-native/` and, for files that are not there, the older recordings in `<game>/../oracle/`:

```
pwsh -File tools/oracle/native/build.ps1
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
| `save-load-engine.txt`, `save-resave.txt` | | `--put <file> Save/GAME01.PAK` | does the original read a save the engine wrote? |

Sacred runs only once at a time: a second instance exits at once, so scenarios run one after another. Saves and pictures are game data and stay out of the repo.

Scenario commands: `move x y`, `click [x y [hold_ms]]`, `rclick [x y [hold_ms]]`, `key <virtual key> [hold_ms]`, `type <text>`, `sleep <ms>`, `shot <name>`, `burst <name> <count> <pause_ms>`, `copy <file in the game> <name in the output folder>`, `quit`. The hook has more commands for reading and changing the game's state, listed at the top of `hook.cpp`. Names for `shot` and `copy` may point into a sibling folder (`..\saves\GAME01.PAK`).

## What the hidden desktop needs

- **Ground transitions.** Without a visible screen the game gets the software device of Direct3D 7 (RGB). It draws the two-stage draw of the ground transitions (stage 1 takes the colour of stage 0 and the alpha of its own texture) as plain white triangles. `blend.h` rasterizes exactly these triangles itself.
- **Half a pixel.** The same device picks other texels than the Wine pictures show where texels lie exactly on pixels. The hook moves the vertices of point sampled draws by -0.5 when they are alpha tested (world sprites) or have z = 0 (menu frames); without this the chapel stands one pixel off the ground. The ground itself (z above 0) stays.
- **Films.** Without an audio renderer DirectShow refuses the film's sound and Sacred skips every film. The hook swaps `CLSID_DSoundRender` for the null renderer in `CoCreateInstance`.
- **`COMPAT_VIDEO`.** With this entry in `Settings.cfg` the film loop (`0x6A0EA0`) presents through its own surface and the hook sees no film. The game writes the entry back when it exits; `run.py --movies` removes it before each run.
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

The picture tests of `sacred_test` still read the older recordings in `<game>/../oracle`, taken under Wine before the native runner existed: keep that folder, record into `.local/oracle-native/<name>` and compare with `SACRED_ORACLE`:

```
SACRED_ORACLE=<repo>/.local/oracle-native .local/bin/sacred_test.exe <game> vs_oracle
```

Result on 25.12.2026: the three loaded saves (world matches to 0 or 1 pixel, the known camera shift aside), the load menus and most menu texts pass, 20 checks fail:

| Tests | What differs | Cause |
|---|---|---|
| `ui_startup_loading`, `ui_newgame_loading`, `ui_newgame_loading_phases` | another loading step at the same picture number | timing: the step "Scripts" at 95 % shows no new frame here |
| `scene_chapel` (3 areas of 14) | the novice stands in the middle of the chapel | in native runs she does not walk to the door; not the sound setting, cause unknown |
| `ui_hero_frame`, `ui_options` (seams), `ui_submenus` (Multiplayer "Back") | one pixel lines of the window frames, one text offset | the software device |
| `ui_hero_choice` (4 heroes, 62 to 69 per mille, limit 60), `ui_campaign_screens` (36 to 38, limit 25) | figures and water | not analysed |
| `hud_stats_inventory` | defense 26, the test expects 30 | the numbers in the test are read from the Wine picture; the native picture itself shows 32/26 like the engine |

## Open points

- **Limit of the oracle.** The pictures come from the software device of Direct3D 7 plus the two corrections above, not from a graphics driver. Filtering and rounding may differ from the original on real hardware.
- **Sound** is not recorded: the game runs with `nosound` and the hook blocks the sound APIs.
- **Walk recordings.** The traces of the old `s8-walk` runs (hero, camera and cells per frame) were read from outside the process and are not ported; the walk picture test runs only where those files exist.
