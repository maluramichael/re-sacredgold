# Launcher

`re-sacredgold-launcher` (`.exe` on Windows) is the window a player sees before the game: choose the game folder, change settings, manage mods, press Play. It is built on the launcher of [anvil](https://github.com/maluramichael/anvil) (`anvil::launcher_ui`, tag in `CMakeLists.txt`), which every re-* game shares. Window, pages, search, key capture, mod list, zip install and ini handling live there and are described in anvil's `docs/launcher.md`. This repo holds only what is specific to Sacred Gold.

![Front page of the launcher with the game found](images/launcher.jpg)

| File | What |
|---|---|
| `launcher/sacred.cpp` | name, theme, title picture, game folder search and check, `sacred.ini` values as the engine reads them, command line, try list, mod conflicts |
| `launcher/controls.cpp` | every setting and switch, one line each |
| `launcher/sacred.h` | the two classes `Launcher` and `View` |
| `launcher/main.cpp` | `WinMain`, outside Windows `main` |
| `launcher/art/` | title picture, lettering, spine and icon |

It runs on Windows XP and later (v141_xp, static runtime, subsystem 5.01) and on Linux with SDL2 ([building.md](building.md#linux)). The macOS build makes it from the same code (`tools/build-mac.sh`, `tools/install-mac.sh`, [macos.md](macos.md)).

Outside Windows it offers no exclusive full screen and no Direct3D renderer, and recording to MP4 is greyed because it needs Direct3D 9. There is no setup and no registry: the game folder is `-data`, `game_dir` or the launcher's own folder.

## Pages

| Page | What is on it |
|---|---|
| Front | game folder and its state, "Close the launcher when the game starts", Play |
| Game | original mode, intro, explored map, violence, the engine's extras, saving, loot names |
| Picture | resolution, window mode, renderer, VSync, interface size, map opacity, detail |
| Sound | volumes, device |
| Controls | pick-up, targeting, waystones, quick cast, menu key, the 30 key bindings |
| Online | player name, master server, port, anonymous match report (off, with an example), connection |
| Mods | load order with checkboxes, conflicts, install from .zip, mods folder |
| Workshop | try a place, start straight into the game, multiplayer without the menu, cheats, engine switches, test runs, autopilot, showcase. Shows the command line |

Title picture (start page, edge to edge), lettering and DVD spine (settings pages) are composed from the game's own art and built into the program: they show with and without a game folder. The icon comes from `app/sacred.ico` (`make_art.py`).

## Game folder

First hit wins: `-data`, `game_dir` in `launcher.ini`, `SacredDir` of the setup's uninstall entry, the GOG registry, the launcher's folder, `..\game`. The check is `setup::check_game_dir` (files and SHA-256): a missing file blocks Play, an unknown version only warns.

## Settings and switches

- **`sacred.ini`** (beside the exe, shared with the engine): all 75 keys have a control. The launcher reads each value through the engine's `parse_settings`, so it shows what the game will use. Saving rewrites only the lines that changed; comments, order and unknown keys stay.
- **Switches**: the settings page writes the key instead of `-res`, `-fullscreen`, `-exclusive`, `-vsync`, `-renderer`, `-original`, `-skipintro`, `-master`, `-name`, `-port`, `-menukey`, `-loot-filter` and `-matchreport`. `-data` and `-mods` are always passed. All other switches are on the Workshop page. `-preview`, `-ini` and `-menulang` go into "More switches".
- **`launcher.ini`** (beside the exe): `game_dir`, `close_on_play`, `mods_dir`, `args` and one `switch.<name>` per set Workshop field. The file of the old launcher is read as it is.
- **For one start only**, not remembered: screenshot, shot time, quit time, background, autopilot, showcase recording. "Background" is only offered with a quit time, so that no invisible game keeps running.
- **Original mode** greys everything that would change the original and leaves those switches off the command line.

## Mods

The list, the order and the zip install are anvil's. Its `load_order.txt` is the one the engine reads: an active mod is a line, a switched-off one is `# folder` at its place. A mod that needs a newer engine or Lua API is marked and does not load.

Conflicts come from the engine's own `ModSet`, so they are the ones the game will have: textures, table cells, texts, and NetScript functions (the `.nsa` files are assembled with the engine's assembler). Missing `requires` and `incompatible` mods are listed beside them.

## Try a place

The Workshop page reads `try.txt` beside the launcher (`tools/try.txt`, copied by `tools/build.py`; installed copies have none). "Try it" saves, then starts a new game at that place without menu and intro, with the ticked cheats and without the other Workshop switches.

## Command line

```
re-sacredgold-launcher.exe [-data DIR] [-mods DIR] [-background] [-tab PAGE|n] [-select ROW]
                           [-set ID=VALUE] [-install MOD.zip] [-ini FILE] [-shot PICTURE.png] [-size WxH]
                           [-scale N] [-quit [SECONDS]] [-save] [-play] [-dump FILE]
```

`-dump` writes the arguments of Play into a file; it writes the ini files only together with `-save`. In background mode (`-background` or `SACRED_BACKGROUND=1`) no window takes the focus, no box is shown, the player's ini files are neither read nor written (only one named with `-ini`), and `-play` waits for the engine and returns its exit code.

## Tests

`tests/test_launcher.cpp` covers this game's part; the window and the shared logic are tested in anvil.

| Case | Checks |
|---|---|
| `launcher_switches` | every switch `app/*.cpp` reads has a control or a named exception |
| `launcher_ini_keys` | every key of `sacred.ini` has a control with the engine's default, values and limits |
| `launcher_ini_roundtrip` | hand-written and old files survive reading and saving |
| `launcher_command_line` | switches arrive as typed, original mode, refused values, remembered and one-time switches |
| `launcher_try_list` | `tools/try.txt` uses known switches; "Try it" |
| `launcher_mod_rules` | the upper mod wins, too new mods stay out, missing requirements are named |
| `launcher_program` | the built exe, unattended: ini, command line, screenshot |

## Open

- Deleting mods from the launcher, several mods in one .zip, dropping a .zip on the window.
- Not tried: a visible window on a Linux desktop, the folder dialog there, and the window on a Mac.
- Not tried on a Windows XP machine.
