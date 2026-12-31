# Editions and needed files

The tested edition is the GOG release 2.28. Another edition starts with a warning in setup and launcher (`GameState::Unknown`, hashes in `setup/game_check.cpp`). The German retail edition keeps its texts under `scripts/de/`, setup, launcher and engine accept it. It has not been tried with a real retail installation.

`sacred.log` (beside the program) names the edition on every start: the name, or `unknown` with the hashes of `Sacred.exe` and `global.res`. Send that line with a report.

## Calls of `Vfs::require`

The message of a needed file that is missing is `Spieldatei fehlt: <file> (Spielverzeichnis <folder>)`. Optional means the caller goes on without the file and writes a log line.

| Caller | File | Needed or optional |
|---|---|---|
| `engine/assets/vfs.h`, `vfs.cpp` | declaration and definition of `require` | not a call |
| `app/game_shell.cpp` `GameShell` | `PAK/texture.pak` | needed |
| `app/game_shell.cpp` `GameShell` | `PAK/models.pak` | needed |
| `app/preview_game.cpp` | `PAK/models.pak` | needed (developer view) |
| `app/preview_gfx.cpp` | `PAK/texture.pak` | needed (developer view) |
| `app/preview_model.cpp` | `PAK/models.pak`, `PAK/texture.pak` | needed (developer view) |
| `app/preview_textures.cpp` | `PAK/texture.pak` | needed (developer view) |
| `app/preview_ui.cpp` | `PAK/texture.pak`, `PAK/models.pak` | needed (developer view) |
| `engine/flow/teleport.cpp` | `World/sectors.keyx`, `World/sectors.wldx` | needed |
| `engine/game/combat.cpp` | `PAK/models.pak` | needed |
| `engine/game/sector_store.cpp` | `World/sectors.keyx`, `World/sectors.wldx`, `World/Static.PAK`, `World/Floor.PAK` | needed |
| `engine/game/start.cpp` | `Templates/HeroNN.ptx`, `PAK/Creature.pak`, `bin/Balance.bin` | needed |
| `engine/gamedata/gamedata.cpp` `read_rel` | the tables below `bin/` | needed |
| `engine/gamedata/gamedata.cpp` `GameData::load` | `scripts/us/global.res` or `scripts/de/global.res` | needed |
| `engine/gamedata/gamedata.cpp` `GameData::load` | `PAK/Items.pak`, `PAK/Weapon.pak`, `PAK/Creature.pak`, `PAK/MOTIONS.PAK`, `PAK/sndProfiles.pak`, `World/Triggers.PAK` | needed (`PAK/ItemsNN.pak` are optional, read with `find`) |
| `engine/gamedata/sound_bank.cpp` | `PAK/sound.pak`, `PAK/sndProfiles.pak` | `sound.pak` optional: `GameShell::open_audio` logs it and the game runs silent |
| `engine/scene/streamer.cpp` | `World/sectors.keyx`, `World/sectors.wldx`, `World/Static.PAK`, `World/Floor.PAK`, `PAK/texture.pak` | needed |
| `engine/ui/frontend_assets.cpp` | `PAK/loading0.bmp`, `loading1.bmp`, `LoadingUW00.bmp`, `LoadingUW01.bmp`, `loadgame.bmp` | optional: logged, the loading screen has no picture |
| `engine/world/world.cpp` | `World/sectors.keyx`, `World/sectors.wldx`, `World/Static.PAK`, `World/Floor.PAK`, `PAK/tiles.pak`, `PAK/mixed.pak`, `PAK/Items.pak`, `PAK/texture.pak` | needed |

No file that is needed today is known to be missing in an edition. When a player reports one, it becomes optional at its caller.
