# RE-SACREDGOLD

<!-- links:start -->
[![Support me on Ko-fi](https://malura.de/assets/badge/kofi.svg)](https://malura.de/go/kofi?ref=re-sacredgold)
[![Check out my page](https://malura.de/assets/badge/malura.svg)](https://malura.de/go/site?ref=re-sacredgold)
<!-- links:end -->

A from-scratch engine for Sacred Gold, the action RPG by Ascaron (2004/2005, Sacred plus the Underworld add-on, patch level 2.28), written in C++17 for Windows XP and modern Windows. It reads the original game data of the GOG release and reimplements the game. It contains no code from the original executable, uses no hooks and loads none of the original DLLs (`granny.dll`, `mss32.dll`, `tincat2.dll` and the rest stay unused). On top of the original it gets an installer, a modern resolution mode (any resolution, widescreen, 4K) and mod support.

## Status

<!-- status:start -->
**Features: 49 of 84 (58 %). Script records run in the game: 0 %.** Data 15/15, Graphics 8/16, Game 4/15, Rules 8/11, Interface 5/13, Sound 2/4, Movies 1/2, Extras 6/8. As of 2026-12-05 17:02, details in [docs/progress.md](docs/progress.md).

![Progress](docs/progress.svg)
<!-- status:end -->

Work started on 5 December 2026. Every major file format is read and checked against the full GOG 2.28 data set:

- **Archives and textures:** the shared PAK container and all 25,538 textures (ARGB4444 zlib and A8R8G8B8), decoded by the engine's own inflate in 15 seconds.
- **World:** all 6,050 sectors with their 64x64 cells and corner heights, 6.7 million floor overlays, one million static objects, 90,132 floor tiles and 16,255 object sprites assembled from atlas pieces. The world is drawn in the original's fixed oblique view: ground diamonds, overlays, animated water and lava, sprites and shadows.
- **Models and animations:** all 4,993 Granny 1.2b files (1,574 models, 3,423 motions) read without `granny.dll`: skeletons, meshes with bone weights, materials and animation curves, skinned on the CPU.
- **Game data:** all 23,123 strings of `global.res` with the original name hash, items with the weapon inheritance pass, creatures, weapons, motions, sound profiles, triggers, the balance tables and the eight hero templates.
- **Scripts:** the NetScript bytecode of all 20 script trees (2.2 million records in 113 types), a disassembler and an interpreter core. The start script of the Seraphim places 464 creatures and 2,005 objects and sets the start cell.
- **Sound:** all 6,598 entries of `sound.pak` (RIFF WAV with PCM and IMA ADPCM, and MP3 through the Windows ACM codec), a 32-voice software mixer over DirectSound 8, streamed music and the sound profiles.
- **Movies:** all ten WMV movies through DirectShow with sound, in the original's order (the start sequence was read from the executable).
- **Renderer:** Direct3D 9, loaded at run time, with a GDI fallback. Both paths give the same pixels; any resolution up to 3840x2160 and 21:9, window, borderless and exclusive full screen, switchable at run time with Alt+Enter.
- **Installer:** `re-sacredgold-setup.exe` finds the GOG installation, checks it by SHA256, installs for the current user without admin rights and uninstalls cleanly.
- **Mods:** mod folders with a load order and a `mod.ini` overlay whole files or single archive entries as loose files: textures (PNG and TGA through the engine's own readers), models, sounds, texts, table rows of items, weapons and creatures, and single NetScript functions through a small assembler that reads the disassembler's text back (all 18,768 functions of a script tree round-trip byte for byte). Conflicts are reported in the log. See [Modding](#modding).

- **Playing:** the world runs on Direct3D 9 at 370 to 490 frames per second in 1080p (330 to 470 in 4K with the default zoom), sectors and textures stream in the background. The Seraphim starts in the chapel where the start script puts her and walks by left click with path finding; the camera follows.

- **Interface:** both TrueType fonts rendered sharp at any scale, widgets with the original graphics, main menu (Sacred and Underworld look), hero choice with all eight classes, loading screens, options saved to `sacred.ini`, credits. The interface is laid out in the original's 1024x768 and scaled to any resolution.

Next: walking into the game from the hero choice, script host (creatures and objects from the start script), combat and items. Plan with 17 milestones and the current state: [docs/xp-build.md](docs/xp-build.md) (German). Each subsystem has its own notes in `docs/module-*.md`, with what is verified on the data and what is still a guess.

## Screenshots

All images are rendered by this engine from the original game files.

| | |
|---|---|
| ![Hero in the start area](docs/images/game-start-area.png) | ![Hero running](docs/images/game-hero-running.png) |
| The Seraphim in front of the monastery chapel, world and hero over Direct3D 9 at 1920x1080 | Click to walk: path finding over the cell grid, the camera follows |
| ![Main menu](docs/images/ui-main-menu-1080p.png) | ![Hero choice](docs/images/ui-hero-choice-underworld.png) |
| Main menu at 1920x1080 with the original fonts, animated water and menu music; the side margins are filled with a blurred copy | Hero choice in the Underworld look: all eight classes as animated models, dark until chosen as in the original, stats from the hero templates |
| ![Main menu with the example mod](docs/images/mod-example.png) | |
| The example mod from `mods-example/`: a hand-made evening sky replaces `UI_MAIN_SKY.TGA`, the first menu entry comes from the mod's text file | |
| ![Underworld menu at 21:9](docs/images/ui-main-menu-underworld-21x9.png) | ![Options](docs/images/ui-options.png) |
| The Underworld main menu at 2560x1080 | Options: resolution, window mode, VSync, UI scale and music volume, applied without restart |
| ![Inside the chapel](docs/images/game-chapel.png) | ![Occlusion](docs/images/game-occlusion-tree.png) |
| The game starts inside the chapel, where the start script puts the hero; roof and outer walls are hidden inside | The hero sorted between the statics: a tree crown hides the body |
| ![Start area](docs/images/world-start-area.png) | ![Monastery](docs/images/world-monastery.png) |
| The Seraphim's start area: monastery, pond with pavilion and bridge, fields and garden | The monastery chapel, sprites assembled from atlas pieces, with shadows |
| ![Harbour](docs/images/world-harbour.png) | ![Pond](docs/images/world-pond.png) |
| A harbour with animated water, boats and a smithy | The pond near the monastery |
| ![Town](docs/images/world-hedgenton.png) | ![Desert](docs/images/world-desert.png) |
| A town in the south | The desert |
| ![Lava](docs/images/world-lava.png) | ![Renderer at 21:9](docs/images/renderer-2560x1080.png) |
| A lava cave with animated lava | Renderer test at 2560x1080 over Direct3D 9: sprites, textured triangles with depth, alpha and additive blending |
| ![Seraphim running](docs/images/model-seraphim-running.png) | ![Dragon](docs/images/model-dragon.png) |
| The Seraphim mid-run, skinned on the CPU from the Granny file | A dragon |
| ![Gladiator attacking](docs/images/model-gladiator-attack.png) | ![Dwarf](docs/images/model-dwarf.png) |
| The Gladiator in an attack animation | The Dwarf from Underworld |
| ![Troll walking](docs/images/model-troll-walking.png) | ![Skeleton attacking](docs/images/model-skeleton-attack.png) |
| A troll walking | A skeleton attacking |
| ![Intro movie](docs/images/movie-intro.png) | ![Act movie](docs/images/movie-act3.png) |
| The intro movie, played through DirectShow | Movie of the third act |
| ![Creature textures](docs/images/textures-creatures.png) | ![Atlas textures](docs/images/textures-mix-atlases.png) |
| Texture viewer: creature skins from `texture.pak` | Atlas textures that the object sprites are cut from |

## Building

Requires Visual Studio 2022 with the v141 toolset and "C++ Windows XP Support for VS 2017 (v141)".

```
pwsh -File tools/build.ps1
```

This builds `sacred.exe`, `sacred_test.exe` and `re-sacredgold-setup.exe` into `.local/bin` and runs the tests against the game data in `.local/game`. You need your own copy of Sacred Gold (the GOG release 2.28 is the tested one); no game files are part of this repository.

Until the game loop is complete, `sacred.exe` starts one of the viewers:

```
sacred.exe -data "<path to Sacred Gold>" -preview game
```

Viewers: `menu [-screen main|hero|loading|options] [-uw]`, `game [-cell x,y]` (the hero in the world, left click walks, mouse wheel zooms), `world [-sector X,Y] [-cell x,y]`, `model [-model <name>] [-motion <name>]`, `textures [-gallery <n>]`, `audio [-sound <n>] [-music <file>]`, `movie [-movie <name>]`, `gfx`, `help` lists them all. Common options: `-res 1920x1080`, `-renderer d3d9|gdi`, `-fullscreen`, `-vsync 0|1`, `-shot out.bmp -shot-at 2`, `-background` (window behind all others, no focus, no sound).

## Modding

Put a `mods` folder next to `sacred.exe` (or pass `-mods <folder>`), one subfolder per mod, and list the subfolders in `mods/load_order.txt`; the top line wins. A mod folder mirrors the game folder for whole files and takes loose files for single entries:

| In the mod | Replaces |
|---|---|
| `textures/<NAME>.png` or `.tga` | the texture `<NAME>` in `texture.pak` |
| `models/<NAME>.grn` | the model or motion `<NAME>` in `models.pak` |
| `sounds/<number>.wav` or `.mp3` | that sound in `sound.pak` |
| `text/us.txt` with `key=text` | strings in `global.res` |
| `tables/Items.csv`, `Weapon.csv`, `Creature.csv` | single cells of those tables, columns by field name |
| `netscript/<script folder>/*.nsa` | single NetScript functions by name, in the disassembler's text form |
| `mod.ini` | name, version, author, description, minimum engine version |

`sacred.log` lists the active mods, what they replace and every conflict. `sacred.exe -preview mods -tree bin/NetScript -function <name>` writes a script function as text to start from. Try the example mod with `sacred.exe -mods mods-example -preview menu`. Full guide (German): [docs/mods.md](docs/mods.md); technical notes: [docs/module-mods.md](docs/module-mods.md).

## Layout

| Path | Contents |
|---|---|
| `engine/core` | bytes, files, inflate, images (TGA and PNG readers), log |
| `engine/assets` | PAK container, textures, virtual file system with mod overlay |
| `engine/mods` | load order, `mod.ini`, loose files replacing single archive entries, texts, table rows and script functions |
| `engine/world` | sectors, floor, statics, tiles, sprites, world drawing |
| `engine/game`, `engine/scene` | game state (hero, walking, path finding) and drawing the world over the renderer |
| `engine/ui` | fonts, widgets, main menu, hero choice, loading, options |
| `engine/model` | Granny 1.2b models and animations, skinning |
| `engine/gamedata` | texts and game tables, hero templates |
| `engine/script` | NetScript bytecode and interpreter |
| `engine/audio` | sound archive, decoders, mixer, DirectSound |
| `engine/video` | movies over DirectShow |
| `engine/gfx`, `engine/platform` | renderer (Direct3D 9, GDI), window |
| `app`, `setup`, `tests` | `sacred.exe`, the installer, the test program |

## Sources

Format and behaviour knowledge comes from the projects listed in [docs/quellen.md](docs/quellen.md) (German), mainly zarcsis/OpenSacred, openheilig/research, Aytackydln/SacredEngineRemake and karolak6612/open-grn. They were read, not copied; every assumption names its source in the code and in the notes. Where sources disagree, the game data and the GOG executable (read in Ghidra) decide.

## License

MIT, see [LICENSE](LICENSE). Sacred is a trademark of its owners; this project is not affiliated with them.
