# Building

How to build re-sacredgold, an unofficial fan-made engine for Sacred Gold, from source.

## Requirements

**Windows:** Windows 10 or 11, Visual Studio 2022 with the `v141_xp` toolset ("C++ Windows XP Support for VS 2017 (v141)") and the Windows SDK 7.1A, CMake 3.20 or newer and [uv](https://docs.astral.sh/uv/). Building on XP itself is not supported, the result runs there.

**Game data:** your own copy of Sacred Gold, patch level 2.28, unpacked into `.local/game` (ignored by git). The digital release is the tested one; `innoextract` unpacks its installer. Tests that need the data skip themselves without it.

## Build and test (Windows)

```
uv run --no-project python -I tools/build.py
```

This builds `sacred.exe`, `sacred_test.exe`, `re-sacredgold-launcher.exe`, `re-sacredgold-setup.exe` and `re-sacredgold-master.exe` into `.local/bin` and runs the tests against `.local/game`. A linked work tree uses the game data of the main one. `--no-test` only builds. A full run includes the autopilot and takes more than an hour.

| Command | What it does |
|---|---|
| `.local/bin/sacred_test.exe <game folder> [filter]` | one group of tests |
| `uv run --no-project python -I tools/build_setup.py [--version 0.2.0]` | builds the way the GitHub workflow does: engine, launcher and setup, then the tests against an empty folder |
| `uv run --no-project python -I tools/check.py` | format, lint of the changed files, tests with AddressSanitizer, Linux build in WSL |
| `uv run --no-project python -I tools/check_files.py` | refuses game files, programs and decompiler output |

A tag `v*`, set with `tools/release.py`, makes the workflow attach the setup to a GitHub release. The text of the release is the warning box of the README on top of `tools/release-notes.md`; `--dry-run` prints it. Before the tag, `docs/testing.md` has to name the new version.

## macOS

```
brew install cmake sdl2 ffmpeg pkgconf
sh tools/build-mac.sh -t
.local/bin-mac/sacred -data ~/Games/sacred
```

`-t` runs the tests against `~/Games/sacred`, your own copy of the game data. `-a` packs `Sacred Gold.app`, which takes the game data from the folder it lies in or from `~/Games/sacred`. It draws with Metal on Apple Silicon. See [macos.md](macos.md).

## Linux

Engine and launcher build natively with SDL2. Tried on Ubuntu 24.04 and Arch Linux. The films need the `libav*` and `libsw*` packages (FFmpeg 5.1 or newer) at build time; without them the game builds and skips every film.

```
sudo apt-get install -y clang cmake ninja-build git pkg-config libsdl2-dev libgl1-mesa-dev libfreetype-dev libfontconfig1-dev libpng-dev libavformat-dev libavcodec-dev libavutil-dev libswscale-dev libswresample-dev
sh tools/build-linux.sh -t                    # builds into .local/bin-linux and runs the tests
sh tools/build-linux.sh -i                    # copies engine and launcher into the game folder
~/Games/sacred/re-sacredgold-launcher         # the launcher, Play starts the game
~/Games/sacred/sacred                         # the game without the launcher
```

The game folder is your own installation (`PAK`, `World`, `bin`, `scripts`, ...), by default `~/Games/sacred`; `SACRED_GAME_DIR` names another one for `-t` and `-i`. Upper and lower case of the file names does not matter. The launcher takes the game data beside itself. Its Browse button opens the folder dialog of `zenity` or `kdialog`; without either, type the folder.

Linux draws with OpenGL 3.3. Without it, or with `-renderer gdi`, the CPU renderer draws; the log names the renderer and the reason. How it works: [module-gfx.md](module-gfx.md), "OpenGL on Linux".

Pictures per second in the start area (`-preview game -vsync 0`, hidden window, a `glFinish` after every picture added for the measurement, so that the graphics card is part of the time, 30 December 2026):

| Size | CPU renderer (before) | OpenGL, GeForce RTX 3090 | OpenGL on the processor (llvmpipe) |
|---|---|---|---|
| 1280x720 | 15 | 220 to 320 | 70 |
| 1920x1080 | 6 | 100 to 230 | 28 |
| 3840x2160 | 2 | 120 to 130 | 10 |

Measured on a Ryzen 9 5950X in WSL (Ubuntu 24.04, Mesa 25.2.8), where OpenGL reaches the card through Direct3D 12. Showing the picture in a window is not part of it. Not tried: the drivers of a real Linux system (NVIDIA, AMD, Intel) and a window on a real desktop.

Tried on an Arch Linux PC without a visible window (SDL's offscreen driver): the build, the launcher tests with game data, the launcher finds the data beside it, and Play starts the game with the chosen settings. Not tried: a window on a real desktop (X11 or Wayland), mouse and keyboard there, sound output and the folder dialog. There is no package and no entry in the menu of the desktop.

## Command line

```
sacred.exe -data "<path to Sacred Gold>"
```

Without further options the game starts with logos, main menu, hero choice, loading and intro.

| Option | What it does |
|---|---|
| `-class <1..9>` `[-uw]` | starts a game at once, `-uw` in the Underworld campaign |
| `-no-logos`, `-no-intro` | skips the films at the start |
| `-look sacred` | menus of the first game instead of the Underworld look |
| `-original` | original mode: 1024x768, the original's films and menus, no extras |
| `-host`, `-join <ip:port>`, `-master <host:port>` | multiplayer, see the [manual](manual.md#multiplayer) |
| `-res 1920x1080`, `-renderer d3d9\|metal\|gdi`, `-fullscreen`, `-vsync 0\|1` | picture |
| `-shot out.bmp -shot-at 2` | takes a picture after that many seconds and ends |
| `-background` | window behind all others, no focus, no sound |
| `-script "..."` | test script that drives the session with clicks, keys and pictures (commands in `engine/flow/script.h`) |

Unattended runs (`-shot`, `-quit`, `-script` without `-script-input`, `-background`, the autopilot) neither read nor write `sacred.ini`, so a picture or a test does not depend on what was last set in the options. `-ini <file>` names a file to use in such a run.

`-preview <name>` starts a viewer instead: `menu [-screen main|hero|loading|options] [-uw]`, `game [-cell x,y]`, `world [-sector X,Y] [-cell x,y]`, `model [-model <name>] [-motion <name>]`, `textures [-gallery <n>]`, `audio [-sound <n>] [-music <file>]`, `movie [-movie <name>]`, `gfx`. `-preview help` lists them all.

An example script:

```
sacred.exe -script "await menu; +500:click campaign; +800:hero 1; +300:click start; await game; +3000:shot a.bmp; quit"
```

## Autopilot

`sacred.exe -autopilot` plays the game with nothing but what a player has: clicks, keys and menus. It reads the game state and the drawn models only to find what to click. The routes are in `tests/playthrough/`, how it works and how far it gets in [durchspielen.md](durchspielen.md) (German).

```
uv run --no-project python -I tools/autopilot.py --build
uv run --no-project python -I tools/autopilot.py --record .local/video
sacred.exe -showcase [-showcase-window x,y,w,h] [-showcase-speed 1..128|max] [-showcase-sound] [-showcase-hold]
```

The first line runs it headless, the second records the run as a video with sound (needs ffmpeg), the third shows it in a window that does not take the focus: click into it, then `+` and `-` double or halve the speed and Esc closes it. The only help it may use is invulnerability, switched on per route and counted each time it prevents a death. CI has no game data and skips the run.

## Master server

`re-sacredgold-master` only lists who is hosting and helps with hole punching; game traffic always goes directly between the players. It is built with the project on Windows and builds alone on Linux:

```
make -C master_server ANVIL=<checkout of anvil at the tag in CMakeLists.txt>
re-sacredgold-master -port 26181
```

Open UDP 26181. It keeps no files, sessions expire 30 seconds after their last heartbeat, requests are rate-limited per address. `master_server/Dockerfile` builds a static binary into a minimal image; settings are environment variables (`SACRED_MASTER_PORT`, `SACRED_MASTER_MAX_SESSIONS` and so on) and the image has a health check. Protocol and limits: [module-net.md](module-net.md) (German).

## Layout

Layers and rules are in [architecture.md](architecture.md).

| Path | Contents |
|---|---|
| `engine/core` | files, images |
| `engine/assets` | PAK container, textures, virtual file system with mod overlay |
| `engine/mods` | load order, `mod.ini`, loose files replacing single archive entries |
| `engine/world` | sectors, floor, statics, tiles, sprites, world drawing |
| `engine/flow` | the session from the logos into the game, test scripts, the autopilot |
| `engine/game`, `engine/scene` | game state and behaviour, Lua scripts of mods, drawing of the world and its models |
| `engine/ui` | fonts, widgets, menus, loading, options, session browser |
| `engine/net`, `master_server` | multiplayer: transport, protocol, host and players; the master server |
| `engine/model` | Granny 1.2b models and animations, skinning |
| `engine/gamedata` | texts and game tables, hero templates |
| `engine/script` | NetScript bytecode and interpreter |
| `engine/audio` | sound archive, decoders, mixer, DirectSound |
| `engine/video` | films over DirectShow, on macOS and Linux over the FFmpeg libraries |
| `engine/gfx`, `engine/platform` | renderer (Direct3D 9, Metal, software), window |
| `app`, `launcher`, `setup`, `tests` | the game, the launcher with the mod manager, the installer, the test program |

The game-independent parts (log, test frame, Lua host, menu, lobby core, launcher base) come from [anvil](https://github.com/maluramichael/anvil), which CMake fetches on a fixed tag.
