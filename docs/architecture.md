# Architecture

An unofficial fan-made engine in C++17 for Sacred Gold (patch 2.28) that reads the original game data. It runs on Windows XP to 11 (built with the `v141_xp` toolset) and on macOS and Linux (clang, SDL2 through [anvil](https://github.com/maluramichael/anvil); see [macos.md](macos.md) and [building.md](building.md)). No code from the original executable, no hooks, none of its DLLs. Notes per subsystem are in `docs/module-*.md` (German), with what is verified on the data and what is still a guess. Index of all docs: [README.md](README.md).

All notes, one line per file: [docs index](README.md) (mostly German).

## Build targets

| Target | Directory | Output |
|---|---|---|
| `sacred_engine` (static library) | `engine/` | everything reusable and testable |
| `sacred` | `app/` | the game: wires the engine to a window, input, the menus and the session |
| `sacred_test` | `tests/` | all tests; cases that need game data take the game folder as argument |
| launcher | `launcher/` | settings and mod manager, writes `sacred.ini` |
| setup | `setup/` | installer, checks the GOG installation by SHA256 |
| master server | `master_server/` | session list for multiplayer, also builds on Linux |

Sources are collected by glob, so a new file needs no project change. Warnings are errors (`/W4 /WX`).

## Layers

An arrow means "includes". Lower layers never include upper ones.

```
app          game_shell, world_control, menu_play, script_driver, save_play, net_play, interact_view, combat_view,
             autopilot_host, display, previews
  |
presentation hud, scene, ui, flow, coop
  |
play         interact, game, rules
  |
data         gamedata, world, script, model, assets, mods
  |
base         core, platform, gfx, audio, video, net, events
```

### Base

| Module | Contents |
|---|---|
| `core` | files, images, background mode (bytes, log, zlib and CRC-32 come from anvil) |
| `platform` | the window, keys, mouse (the only place with a window procedure) |
| `gfx` | renderer interface, Direct3D 9 (Windows), Metal (macOS), OpenGL 3.3 (Linux) and software back ends, viewport and UI scaling |
| `audio` | DirectSound device, mixer, WAV, MP3, streams |
| `video` | movies through DirectShow (macOS and Linux: FFmpeg libraries), movie table of the original |
| `net` | own UDP protocol, session list client (no dependency on the rest) |
| `events` | event bus (`events/events.h`, header only, standard library only): typed events that `game`, `interact` and the script host emit and that achievements listen to (`docs/module-events.md`) |

### Data

| Module | Contents |
|---|---|
| `assets` | PAK container, textures, texture numbering across archives, virtual file system with mod overlays, PE resources |
| `mods` | mod folders, load order, conflicts |
| `gamedata` | string table, items, creatures, weapons, motions, balance, hero templates, reader for the original's saves, sound archive, sound profiles, sound bank, sound and music names |
| `world` | sectors, cells, floor, statics, minimap data |
| `model` | Granny 1.2b reader, animation, skinning, software rasterizer, equipment rules (slots, sockets, class defaults) and attachment |
| `script` | NetScript bytecode: reader, disassembler, assembler, interpreter |

### Play (no rendering, no Windows headers where possible)

| Module | Contents |
|---|---|
| `rules` | character values, hit and damage, experience, loot, prices, random numbers as the original |
| `game` | session, hero, creature population, AI, combat, path finding (A* and the original's search), script host, saved state |
| `interact` | talking, containers, doors, ground items, quest log, and their part of the saved state |

### Presentation

| Module | Contents |
|---|---|
| `ui` | fonts, widgets built from the original's interface images, all menu screens (main menu, hero choice, options, saves window, in-game menu, loading), settings file |
| `scene` | world drawing: terrain, sprites, models of creatures, the hero's equipment, texture pages, streaming |
| `hud` | the bar, portrait, inventory, statistics, tooltips, mouse cursor |
| `flow` | session states (logos, menu, loading, movie, game, in-game menu), the sound of the session (`soundtrack`), test scripts, the autopilot (`autopilot`, `docs/durchspielen.md`), save files on disk, step names and bar fill of the loading screens (`loading_steps`) |
| `coop` | shared creatures, combat, loot and party experience between host and joining players, on top of `game`, `interact` and `net` |

## Data flow of a frame

1. `platform` delivers input; `app/game_shell` turns it into `UiInput` or the test script supplies it.
2. `flow` holds the state. Menus: `ui::Frontend` draws and returns events (`FrontendEvent`), the shell acts on them.
3. In game: `game::GameSession` advances (AI, combat, scripts), `interact` runs the hero's actions.
4. `scene` collects and draws the world, `hud` draws the interface on top, both through `gfx`.

## Data flow of a new game and of a load

New game: hero choice, `game::GameSession` loads in steps (data, script tree, start script, sectors), `interact` listens to the start script, `scene` preloads models. A load does the same with the seed and hero of the save, then writes the saved state over the fresh session (`interact::load_game`), without films. A save of the original (`Save/GAMEnn.PAK`) is read by `gamedata/original_save` and applied to a fresh session by `game/original_load`: hero, items, position, clock, quest state and creatures; `interact/original_world` then restores emptied chests, items on the ground, doors and the quest log. Weather, map and statistics are not read.

## Time and jumps

One time source, one place for jumps (re-playbook handbook, section 28).

- The main loop computes one `dt` per frame (`flow::frame_dt`: measured and capped at 0.1 s, or fixed 1/60 s with a test script or `-turbo`). Logic (`GameSession::update`, interaction, combat) and picture time (water) advance by that `dt` and never read a clock themselves. Picture time starts at 0 with every load; the age of cached models is a second sum of the same `dt` that keeps running across sessions, because the models outlive them. The network, key repeat and load budgets use the wall clock on purpose.
- Everything audible goes through `flow::Soundtrack`: music, jingles, voices, effects. The mixer runs on the sound card's clock and knows nothing about scenes.
- Every scene change is a `FlowRequest` of `SessionFlow`: new game, load, leaving the game, start and end (or skip) of a movie. `GameShell::handle_requests` hands each one to `Soundtrack::follow`: sounds of the old scene stop, a new or loaded game starts the area music from scratch, and a movie inside a game resumes the same track. Do not stop or start audio next to a state change; add the case there.
- In game the music follows the sector of the hero (`Soundtrack::update` with the logic `dt`): ambient loop and area music take turns with a 7 s crossfade, as the original does (`docs/module-audio.md`). The original does not save it, so neither do we; the `MUSI` section still records the last `PlayMusic`.
- Fast forward (`-turbo`) is silent while the game runs; the music state keeps advancing, and afterwards the track of that state plays.
- The showcase (`-showcase`) uses the same fixed step. Its speed (`flow::ShowcaseTempo`) only decides how long to wait after a frame and which frames to draw; above 1x it opens no sound.
- Movies run on their own clock for picture and sound: DirectShow graphs on Windows, the FFmpeg libraries on macOS and Linux (`engine/video/movie_player_libav.cpp`). Skipping closes the player.

`tests/test_timeline.cpp` covers the area music (turns, crossfade, sector change, script control), skip, load, scene change, 50 and 60 Hz and fast forward with a sound double that reports positions and volumes.

## Original mode

The engine's own additions (any resolution, extra options page, class values in the hero choice, A* path finding, skipping movies) can be switched off: setting `original_mode` or `-original`. Frames in this mode are compared against frames of the original (`tools/oracle/`, `docs/slice.md`), see `docs/plan.md`.

## Where to put new code

- Behaviour of the original goes into `game`, `rules` or `interact`, with the address in the executable or the data that shows it.
- Drawing of a window goes into `ui` (menus) or `hud` (in game), not into `app`.
- `app` only connects modules. A feature that needs its own state there gets its own class (`save_play`, `net_play`).
- Shared code moves down a layer instead of being copied.
- A path is UTF-8 everywhere in the engine, the launcher and the arguments (`process_argv`). The file functions are those of anvil (`re/file.h`), with short names for reading, writing and joining in `core/file.h`. Never use `std::fopen` or an `A` function of Windows: a `std::FILE*` comes from `open_file`, a call that needs the path itself takes `widen(path)` and the `W` function (both `core/open_file.h`). Outside Windows a path of the game data goes through `re::native_path` before an `re::` function that reads it, because anvil's plain functions keep the case as written.

## Known weak spots

- `app/game_shell.cpp` is smaller: the input frame (`input_frame.cpp`), the performance display (`PerformancePlay`), weather and particles (`WorldEffects`), the internal menu (`MenuPlay`), the test script driver (`ScriptDriver`) and clicks into the world (`WorldControl`) have their own places (cards SAC-7740 to SAC-7745). Still mixed there: the HUD windows, and loading and leaving a session.
- `ui/frontend.cpp` holds several screens in one file; saves and multiplayer already have their own files, the hero choice and options should follow.
- Two model drawing paths exist: `model::ModelInstance` (hero choice, previews, software rasterizer) and `scene::SceneModel` (world). They share skinning and the equipment rules, not the drawing itself.
