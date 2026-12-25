# RE-SACREDGOLD

<!-- links:start -->
[![Support me on Ko-fi](https://malura.de/assets/badge/kofi.svg)](https://malura.de/go/kofi?ref=re-sacredgold)
[![Check out my page](https://malura.de/assets/badge/malura.svg)](https://malura.de/go/site?ref=re-sacredgold)
[![Join the Discord](https://malura.de/assets/badge/discord.svg)](https://malura.de/go/discord?ref=re-sacredgold)
[![License: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-blue)](LICENSE)
[![Listed on Decomp Buddy](https://decompbuddy.com/badge.svg)](https://decompbuddy.com/games/sacred-gold-re-sacredgold-pc-windows)
[![Listed on PlayPorted](https://playported.com/badge.svg)](https://playported.com/ports/3491-sacred-gold/)
<!-- links:end -->

A from-scratch engine for Sacred Gold, the action RPG by Ascaron (2004/2005, Sacred plus the Underworld add-on, patch level 2.28), written in C++17 for Windows XP and modern Windows. It reads the original game data of the GOG release and reimplements the game. It contains no code from the original executable, uses no hooks and loads none of the original DLLs (`granny.dll`, `mss32.dll`, `tincat2.dll` and the rest stay unused). On top of the original it gets an installer, a modern resolution mode (any resolution, widescreen, 4K) and mod support.

## Status

<!-- status:start -->
**Features: 103 of 103 (100 %). Script records with an effect: 2,203,278 of 2,203,278 (100 %). Script command types: 113 of 113.** Data 15/15, Graphics 20/20, Controls 3/3, Game 17/17, Rules 13/13, Interface 14/14, Sound 4/4, Movies 2/2, Extras 7/7, Multiplayer 8/8. As of 2026-12-23 19:47, details in [docs/progress.md](docs/progress.md).

The autopilot gets to step S10 of the plan (docs/plan.md, S0 to S10) in one run from program start, with player input only ([how](docs/durchspielen.md)).

![Progress](docs/progress.svg)
<!-- status:end -->

All notes (German), one line per file: [docs/README.md](docs/README.md).

Work started on 5 December 2026. Every major file format is read and checked against the full GOG 2.28 data set:

- **Archives and textures:** the shared PAK container and all 25,538 textures (ARGB4444 zlib and A8R8G8B8), decoded by the engine's own inflate in 15 seconds.
- **World:** all 6,050 sectors with their 64x64 cells and corner heights, 6.7 million floor overlays, one million static objects, 90,132 floor tiles and 16,255 object sprites assembled from atlas pieces. The world is drawn in the original's fixed oblique view: ground diamonds, overlays, animated water and lava, sprites and shadows.
- **Models and animations:** all 4,993 Granny 1.2b files (1,574 models, 3,423 motions) read without `granny.dll`: skeletons, meshes with bone weights, materials and animation curves, skinned on the CPU.
- **Game data:** all 23,123 strings of `global.res` with the original name hash, items with the weapon inheritance pass, creatures, weapons, motions, sound profiles, triggers, the balance tables and the eight hero templates.
- **Scripts:** the NetScript bytecode of all 20 script trees (2.2 million records in 113 types), a disassembler and an interpreter core. The start script of the Seraphim places 464 creatures and 2,005 objects and sets the start cell.
- **Sound:** all 6,598 entries of `sound.pak` (RIFF WAV with PCM and IMA ADPCM, and MP3 through the Windows ACM codec), a 32-voice software mixer over DirectSound 8, streamed music and the sound profiles.
- **Movies:** all ten WMV movies with sound, through DirectShow on Windows and the FFmpeg libraries on macOS and Linux, in the original's order (the start sequence was read from the executable).
- **Renderer:** Direct3D 9, loaded at run time, with a GDI fallback. Both paths give the same pixels; any resolution up to 3840x2160 and 21:9, window, borderless and exclusive full screen, switchable at run time with Alt+Enter.
- **Installer:** `re-sacredgold-setup.exe` finds the GOG installation, checks it by SHA256, installs for the current user without admin rights and uninstalls cleanly.
- **Mods:** mod folders with a load order and a `mod.ini` overlay whole files or single archive entries as loose files: textures (PNG and TGA through the engine's own readers), models, sounds, texts, table rows of items, weapons and creatures, and single NetScript functions through a small assembler that reads the disassembler's text back (all 18,768 functions of a script tree round-trip byte for byte). Conflicts are reported in the log. Mods can also bring game logic as Lua 5.4 scripts (embedded Lua, see [THIRD_PARTY.md](THIRD_PARTY.md)): sandboxed, with instruction and memory limits, deterministic, and not loaded in original mode. See [Modding](#modding).
- **Launcher and mod manager:** `re-sacredgold-launcher.exe`, built on the launcher that all re-* games share ([anvil](https://github.com/maluramichael/anvil)): every key of `sacred.ini` and every start switch of the engine, key bindings included, mods switched on and off, ordered and installed from .zip files, every conflict between the active mods with its winner, and Play. The setup puts it into the Start menu. See [docs/launcher.md](docs/launcher.md).

- **Playing:** the world runs on Direct3D 9 at 370 to 490 frames per second in 1080p (330 to 470 in 4K with the default zoom), sectors and textures stream in the background. The Seraphim starts in the chapel where the start script puts her and walks by left click with path finding; the camera follows.

- **Interface:** both TrueType fonts rendered sharp at any scale, widgets with the original graphics, main menu (Sacred and Underworld look), hero choice with all eight classes, loading screens, options saved to `sacred.ini`, credits. The interface is laid out in the original's 1024x768 and scaled to any resolution.

- **From the menu into the game:** `sacred.exe` plays the company logos, shows the main menu and the hero choice, loads with a real progress bar, plays the intro that the start script asks for (as the original does) and starts the chosen hero at the start cell of its own script tree; all eight classes in both campaigns. Esc opens the in-game menu, and a new game can be started from the menu again.
- **A populated world:** the script host connects the NetScript interpreter to the world. The Seraphim's start script places its 464 creatures and 2,005 objects, the sector functions around the hero add villagers, animals, monsters and the random fills (rabbits around the start), and they stand and walk about as animated Granny models: farm animals step aside, wild animals flee, guards stroll around their posts, scripted walks are followed. Chests, barrels, doors and furniture are placed as models; creatures inside a building only show while the hero is inside. 150 to 220 frames per second in 1080p with a dozen creatures on screen.
- **Interacting with the world:** the mouse picks creatures, chests and doors by the outline of their drawn models; the hero walks there and acts. Chests, barrels and other containers open with their lid animation and run their script's fill function: the items and gold land at the hero's feet and are picked up by a click. Talking to a creature runs its dialogue function from the scripts: a window with the speaker's name, the text from `global.res` and answer buttons, whose functions start and finish quests (accepted quests and their log lines show in the quest book, opened with L or the button in the bottom bar, as do the main quest items the scripts hand over). The tutorial tips and the welcome window of each class appear as in the original. Doors are script triggers: closed doors block the way until clicked. Cave and dungeon entrances work through the scripts' trigger areas and teleports, so the hero walks into the caves. Stepping onto a waypoint portal unlocks it and opens the list of unlocked destinations, and a fallen hero rises where the quests last moved his home (see [docs/module-interact.md](docs/module-interact.md), German).
- **Game interface:** the original's bar at the bottom (day and night disc, compass, weapon and combat art slots, buttons, potion belt), the portrait with its health ring and experience bar, the inventory (20 x 8 backpack with the hero template's items drawn from their 3D models, drag and drop, equipment slots per class with the original's requirements, right click equips), the statistics window with values from the rules, tooltips with names and values from `global.res` (a modern extra adds a comparison with the worn item in the same slot, green for better and red for worse, in the backpack, at merchants and on the ground; switch in the launcher and the in-game menu, off in original mode), a loot filter that dims or hides the ground names of unwanted loot (`loot_filter` with rules by quality, type and value in `sacred.ini`, launcher and in-game menu, hold X to show all names, off in original mode), and the game's own mouse cursor. I opens inventory, equipment and statistics together as in the original, C only the statistics, Esc closes windows before the in-game menu, Space drinks a healing potion. After a level up the plus beside the portrait opens the windows, where you spend attribute and skill points and learn new skills as in the original. Items from chests go into the backpack, gold into the purse. Each part stays anchored to its edge at any resolution (see [docs/module-hud.md](docs/module-hud.md), German).
- **Combat:** a left click on a monster or a wild animal makes the hero run up and strike with the attack motion of the weapon in her hand; the hit lands at the strike moment that `MOTIONS.PAK` gives for that motion and is resolved by the rules (hit chance, damage per type, resistances). Hostile creatures notice the hero within 800 units, come on, bite or strike back and flee when nearly dead; struck figures flinch, the dead play their death motion and lie for 20 seconds. With a bow or crossbow the hero shoots from where she stands; Ctrl+click shoots or strikes at once, without walking. Damage numbers rise above the heads (yellow for the hero's hits, red for hers), and health rings lie on the ground under the fighters, with a red rim on enemies, as in the original. Kills give experience by the original's formula and level the hero up, loot from the original's drop rules falls at the corpse and is picked up like any item on the ground. Health regenerates by the original's rates, and a dead hero lies five seconds, loses part of her gold and stands up at her home point. Fight sounds and footsteps come from the sound profiles, picked like the original (see [docs/module-combat.md](docs/module-combat.md), German).
- **Traders:** talking to a merchant opens the inventory and the trade window with its three pages (weapons, armour, miscellaneous). The stock is filled following the original's rules (not yet every detail), prices use the trading skill and charisma, you can buy, sell and buy back, and a saved game keeps the stock.
- **Waypoints:** stepping onto a portal unlocks it and opens the list of destinations, and a fallen hero rises at the home point the scripts set.
- **Rules:** character values and levels, hit chance and damage by damage type and resistance, experience for kills, creature values, item inheritance, loot and trade prices, checked against values from the sources (113 checks); the random numbers behave like the original's. The hero's values, equipment requirements, healing potions and combat use them in the game.
- **Multiplayer (first stage):** one player creates a session and hosts it, the others find it in the session browser (a list from a master server you can run yourself) or connect directly by IP and port. Everybody starts at the host's start point, sees the other heroes as animated models with their names above them, positions are sent 20 times a second over UDP and smoothed, and there is a chat. Our own protocol between engines of this project (not the original's), up to 16 players, time-outs and reconnecting. The host owns the monsters: joining players see the same ones, their hits are resolved by the host (within sanity limits) and a death counts for everybody. Monsters attack every player's hero, loot lies on the ground for everybody and the host decides who gets an item (gold and items go to the player who picks them up), experience of a kill is shared in the party by the original's formula, and the host keeps the sectors around every hero loaded. Quest counters and death functions stay with the host. See [Multiplayer](#multiplayer).
- **Test scripts:** `sacred.exe -script "await menu; +500:click campaign; +800:hero 1; +300:click start; await game; +3000:shot a.bmp; quit"` drives the whole session with clicks, keys and screenshots, reproducibly.

- **Original mode and oracle:** the settings `original_mode` (launcher tick box, `-original`) switches off the engine's own additions: 1024x768, the original's movies and menus. The original itself runs unseen on a hidden desktop with fixed inputs; its frames (start, menu, hero choice, loading, first scene) are the targets that the engine's frames are compared against pixel by pixel in the tests. Steps and state: [docs/plan.md](docs/plan.md) (German).

The world follows the game clock from daylight into a dark night. Combat arts work with the right mouse button (keys 6 to 0 pick the slot): all of the Seraphim's and part of the other classes', with simple effects (see [docs/module-combat.md](docs/module-combat.md), German). The world map (M or the map button) and the overview map (hold Tab) uncover the land as the hero walks, show the quest and compass markers, and are saved with the game. Dungeons are dark and lit by lamps and the hero. Rain, fog and snow come and go by the weather entries of the sectors, with the rain's sound; the Try tab of the launcher can force one. Scripts' particle effects are drawn (the red rings, the graves' smoke, the sparks of the statues, which heal the hero). A blacksmith fills and empties sockets and upgrades items; unique items, sets and runes take effect. Horse traders sell horses (click the horse, buy it, click it again to mount; H calls, mounts and dismounts), the hero rides at the horse's pace with its health and attack changes and is drawn on the saddle. Teleporter stones open their list when the hero steps on one; an option in the launcher (Controls tab) shows the activated stones on the world map instead, and a click travels (off in original mode). Next: spell effects. Saving and loading work (F9, F8 and the saves window), in the engine's own format. Saves of the original 2.28 (`Save/GAMEnn.PAK` in the game folder) appear in the saves window too and load the hero with level, experience, gold, attributes, skills, backpack, equipment, position, quest flags and script variables, plus the state of the world: killed creatures, emptied chests, items and gold on the ground, doors, the quest log and its compass target. Weather and statistics are not read. The engine never writes into the game's `Save` folder: a game that was started from such a save also gets a copy in the original's format in `save/original/` next to the exe (hero values, position, clock, quests and map are replaced in the file the game was loaded from, everything else is kept as it was; not yet tried in the original, switch in the launcher). Plan with 17 milestones and the current state: [docs/xp-build.md](docs/xp-build.md) (German). Each subsystem has its own notes in `docs/module-*.md`, with what is verified on the data and what is still a guess. How the code is layered and where things live: [docs/architecture.md](docs/architecture.md).

## Screenshots

All images are rendered by this engine from the original game files.

<!-- gallery:start -->
| | |
|---|---|
| ![The Seraphim fights three wolves on the square: damage numbers rise above the heads, yellow for her hits and red for the bites](docs/images/combat-fight.jpg)<br>The Seraphim fights three wolves on the square: damage numbers rise above the heads, yellow for her hits and red for the bites | ![A dead wolf lying at the end of its death motion, the gold it dropped with its name above it](docs/images/combat-loot.jpg)<br>A dead wolf lying at the end of its death motion, the gold it dropped with its name above it |
| ![Three wolves notice the hero and come on](docs/images/combat-wolves.jpg)<br>Three wolves notice the hero and come on | ![After three wolves and eight goblin warriors: level 2 in the statistics window (health 137), a magical two-hander dropped by a goblin on the ground](docs/images/combat-levelup.jpg)<br>After three wolves and eight goblin warriors: level 2 in the statistics window (health 137), a magical two-hander dropped by a goblin on the ground |
| ![Inventory, equipment and statistics at 1920x1080: the Seraphim's template items drawn from their models, a potion moved by drag and drop, its tooltip with price and effect](docs/images/hud-inventory-1920x1080.jpg)<br>Inventory, equipment and statistics at 1920x1080: the Seraphim's template items drawn from their models, a potion moved by drag and drop, its tooltip with price and effect | ![The statistics window alone (C) with attributes, health, attack, defence, damage, resistances and gold from the rules](docs/images/hud-character-1920x1080.jpg)<br>The statistics window alone (C) with attributes, health, attack, defence, damage, resistances and gold from the rules |
| ![The bar, portrait and health ring over the world](docs/images/hud-bar-1920x1080.jpg)<br>The bar, portrait and health ring over the world | ![The Dwarf at 2560x1080: backpack anchored left, equipment and statistics right, bar centred at the bottom](docs/images/hud-dwarf-2560x1080.jpg)<br>The Dwarf at 2560x1080: backpack anchored left, equipment and statistics right, bar centred at the bottom |
| ![A crop of the bar at 3840x2160, scaled from the original graphics](docs/images/hud-bar-3840x2160-crop.jpg)<br>A crop of the bar at 3840x2160, scaled from the original graphics | ![The Dark Elf's inventory at the original's 1024x768, laid out as in the original](docs/images/hud-inventory-darkelf-1024x768.jpg)<br>The Dark Elf's inventory at the original's 1024x768, laid out as in the original |
| ![The quest book with the first quest of the Seraphim](docs/images/hud-quest-book.jpg)<br>The quest book with the first quest of the Seraphim | ![DeMordrey's camp at night: the world follows the game clock, the interface stays bright](docs/images/game-night.jpg)<br>DeMordrey's camp at night: the world follows the game clock, the interface stays bright |
| ![A village near the start, filled by its sector's script: farmers, a pig, chickens and a citizen walking about](docs/images/game-session-village.jpg)<br>A village near the start, filled by its sector's script: farmers, a pig, chickens and a citizen walking about | ![The square in front of the chapel with the novices placed by the start script](docs/images/game-session-novices.jpg)<br>The square in front of the chapel with the novices placed by the start script |
| ![The session driven by a test script: hero choice from the main menu, Seraphim chosen](docs/images/game-session-hero-choice.jpg)<br>The session driven by a test script: hero choice from the main menu, Seraphim chosen | ![Loading screen with the real progress of the game session](docs/images/game-session-loading.jpg)<br>Loading screen with the real progress of the game session |
| ![The game starts in the chapel, a novice on the stairs, chests placed by the start script](docs/images/game-session-chapel-start.jpg)<br>The game starts in the chapel, a novice on the stairs, chests placed by the start script | ![Esc opens the in-game menu as the original draws it: options, save game, export, quit, continue](docs/images/game-esc-menu.jpg)<br>Esc opens the in-game menu as the original draws it: options, save game, export, quit, continue |
| ![The hero choice with the showcase equipment of the original's table: swords, wings, shields, staves](docs/images/menu-hero-choice-equipment.jpg)<br>The hero choice with the showcase equipment of the original's table: swords, wings, shields, staves | ![The options window with all six boxes of the original: sliders, tick boxes, choices](docs/images/menu-options-original-layout.jpg)<br>The options window with all six boxes of the original: sliders, tick boxes, choices |
| ![Underworld campaign: the character list](docs/images/menu-underworld-character-list.jpg)<br>Underworld campaign: the character list | ![The saves window laid out as the original's (quick save, list, Load, Save, Delete, Back)](docs/images/menu-saves-window.jpg)<br>The saves window laid out as the original's (quick save, list, Load, Save, Delete, Back) |
| ![The first scene in original mode, compared against the original run unseen under Wine: camera, window frame, font and colours of the dream window](docs/images/game-first-scene-original-mode.jpg)<br>The first scene in original mode, compared against the original run unseen under Wine: camera, window frame, font and colours of the dream window | ![Multiplayer, seen by the joining player: his Gladiator and the host's Battle Mage running at the host's start point, names above the heads, a chat line](docs/images/multiplayer-two-heroes.jpg)<br>Multiplayer, seen by the joining player: his Gladiator and the host's Battle Mage running at the host's start point, names above the heads, a chat line |
| ![The session browser with a session from a local master server: players, campaign, difficulty, ping](docs/images/multiplayer-session-browser.jpg)<br>The session browser with a session from a local master server: players, campaign, difficulty, ping | ![Creating a session: name, maximum players, campaign, difficulty](docs/images/multiplayer-create-session.jpg)<br>Creating a session: name, maximum players, campaign, difficulty |
| ![Back to the main menu and a second game: the Dwarf at his own start cell beside the crashed airship](docs/images/game-session-dwarf-start.jpg)<br>Back to the main menu and a second game: the Dwarf at his own start cell beside the crashed airship | ![The Seraphim in front of the monastery chapel, world and hero over Direct3D 9 at 1920x1080](docs/images/game-start-area.jpg)<br>The Seraphim in front of the monastery chapel, world and hero over Direct3D 9 at 1920x1080 |
| ![Click to walk: path finding over the cell grid, the camera follows](docs/images/game-hero-running.jpg)<br>Click to walk: path finding over the cell grid, the camera follows | ![The Wood Elf talks to the Dark Elf at her start: dialogue function from the scripts, text and answer button](docs/images/interact-dialog-elf.jpg)<br>The Wood Elf talks to the Dark Elf at her start: dialogue function from the scripts, text and answer button |
| ![The chest at the start opened by a click: lid up, its two items on the ground with their names](docs/images/interact-chest-loot.jpg)<br>The chest at the start opened by a click: lid up, its two items on the ground with their names | ![Into the cave by its entrance: the scripts' trigger area teleports the hero inside](docs/images/interact-cave.jpg)<br>Into the cave by its entrance: the scripts' trigger area teleports the hero inside |
| ![Main menu at 1920x1080 with the original fonts, animated water and menu music; the side margins are filled with a blurred copy](docs/images/ui-main-menu-1080p.jpg)<br>Main menu at 1920x1080 with the original fonts, animated water and menu music; the side margins are filled with a blurred copy | ![Hero choice in the Underworld look: all eight classes as animated models, dark until chosen as in the original, stats from the hero templates](docs/images/ui-hero-choice-underworld.jpg)<br>Hero choice in the Underworld look: all eight classes as animated models, dark until chosen as in the original, stats from the hero templates |
| ![The example mod from `mods-example/`: a hand-made evening sky replaces `UI_MAIN_SKY.TGA`, the first menu entry comes from the mod's text file](docs/images/mod-example.jpg)<br>The example mod from `mods-example/`: a hand-made evening sky replaces `UI_MAIN_SKY.TGA`, the first menu entry comes from the mod's text file | ![The launcher: the pages as tiles, the game found and checked, Play. The title picture is cut from the player's own game data at run time](docs/images/launcher.jpg)<br>The launcher: the pages as tiles, the game found and checked, Play. The title picture is cut from the player's own game data at run time |
| ![The Underworld main menu at 2560x1080](docs/images/ui-main-menu-underworld-21x9.jpg)<br>The Underworld main menu at 2560x1080 | ![Options: resolution, window mode, VSync, UI scale and music volume, applied without restart](docs/images/ui-options.jpg)<br>Options: resolution, window mode, VSync, UI scale and music volume, applied without restart |
| ![The game starts inside the chapel, where the start script puts the hero; roof and outer walls are hidden inside](docs/images/game-chapel.jpg)<br>The game starts inside the chapel, where the start script puts the hero; roof and outer walls are hidden inside | ![The hero sorted between the statics: a tree crown hides the body](docs/images/game-occlusion-tree.jpg)<br>The hero sorted between the statics: a tree crown hides the body |
| ![The hero on a bought horse: the horse runs, the rider sits on its `horse_bone` and plays the riding animation](docs/images/game-horse-ride.jpg)<br>The hero on a bought horse: the horse runs, the rider sits on its `horse_bone` and plays the riding animation | ![The horse trader's window with the hero's own horse: class, level, pace, riding skill, healing and selling price](docs/images/hud-horse-window.jpg)<br>The horse trader's window with the hero's own horse: class, level, pace, riding skill, healing and selling price |
| ![The Seraphim's start area: monastery, pond with pavilion and bridge, fields and garden](docs/images/world-start-area.jpg)<br>The Seraphim's start area: monastery, pond with pavilion and bridge, fields and garden | ![The monastery chapel, sprites assembled from atlas pieces, with shadows](docs/images/world-monastery.jpg)<br>The monastery chapel, sprites assembled from atlas pieces, with shadows |
| ![A harbour with animated water, boats and a smithy](docs/images/world-harbour.jpg)<br>A harbour with animated water, boats and a smithy | ![The pond near the monastery](docs/images/world-pond.jpg)<br>The pond near the monastery |
| ![A town in the south](docs/images/world-hedgenton.jpg)<br>A town in the south | ![The desert](docs/images/world-desert.jpg)<br>The desert |
| ![A lava cave with animated lava](docs/images/world-lava.jpg)<br>A lava cave with animated lava | ![Renderer test at 2560x1080 over Direct3D 9: sprites, textured triangles with depth, alpha and additive blending](docs/images/renderer-2560x1080.jpg)<br>Renderer test at 2560x1080 over Direct3D 9: sprites, textured triangles with depth, alpha and additive blending |
| ![The Seraphim mid-run, skinned on the CPU from the Granny file](docs/images/model-seraphim-running.jpg)<br>The Seraphim mid-run, skinned on the CPU from the Granny file | ![A dragon](docs/images/model-dragon.jpg)<br>A dragon |
| ![The Gladiator in an attack animation](docs/images/model-gladiator-attack.jpg)<br>The Gladiator in an attack animation | ![The Dwarf from Underworld](docs/images/model-dwarf.jpg)<br>The Dwarf from Underworld |
| ![A troll walking](docs/images/model-troll-walking.jpg)<br>A troll walking | ![A skeleton attacking](docs/images/model-skeleton-attack.jpg)<br>A skeleton attacking |
| ![The intro movie, played through DirectShow](docs/images/movie-intro.jpg)<br>The intro movie, played through DirectShow | ![Movie of the third act](docs/images/movie-act3.jpg)<br>Movie of the third act |
| ![Texture viewer: creature skins from `texture.pak`](docs/images/textures-creatures.jpg)<br>Texture viewer: creature skins from `texture.pak` | ![Atlas textures that the object sprites are cut from](docs/images/textures-mix-atlases.jpg)<br>Atlas textures that the object sprites are cut from |
| ![Item comparison in the tooltip: a war hammer in the backpack against the blade in the right hand, differences in green (better)](docs/images/hud-vergleich-besser.jpg)<br>Item comparison in the tooltip: a war hammer in the backpack against the blade in the right hand, differences in green (better) | ![A throwing dagger against the same blade, differences in red (worse); the value in brackets is the worn item's](docs/images/hud-vergleich-schlechter.jpg)<br>A throwing dagger against the same blade, differences in red (worse); the value in brackets is the worn item's |
| ![Loot filter: names of unwanted loot on the ground dimmed (two potions), wanted ones and gold in full strength](docs/images/hud-lootfilter-dim.jpg)<br>Loot filter: names of unwanted loot on the ground dimmed (two potions), wanted ones and gold in full strength | ![Achievement toast at the top of the screen right after the first kill](docs/images/erfolge-toast.jpg)<br>Achievement toast at the top of the screen right after the first kill |
| ![The list of achievements in the internal menu (F10, Game tab, Show achievements) after three kills: progress per achievement, the first one reached](docs/images/erfolge-liste.jpg)<br>The list of achievements in the internal menu (F10, Game tab, Show achievements) after three kills: progress per achievement, the first one reached | ![Shared chest for all heroes: a war hammer, a potion and a rune moved from the backpack into the chest window above it, the tooltip of the potion under the pointer](docs/images/hud-truhe.jpg)<br>Shared chest for all heroes: a war hammer, a potion and a rune moved from the backpack into the chest window above it, the tooltip of the potion under the pointer |
<!-- gallery:end -->

## Requirements

**To play:** Windows XP SP3 (32-bit) or any later Windows, 32 or 64 bit. DirectX 9 for the picture (Direct3D 9, with a software fallback if it is missing) and DirectSound for the sound. You need your own copy of Sacred Gold 2.28 (the GOG release); the engine reads its data files. The setup and every program in it are 32-bit builds with subsystem version 5.1, and CI checks the setup (including the embedded programs) against the exports of the XP SP3 system DLLs (`tools/xp_check.py`). That is a static check: nobody has run the setup on a real XP machine yet.

**To build:** Windows 10 or 11 with Visual Studio 2022, the v141_xp toolset and the Windows SDK 7.1A ("C++ Windows XP Support for VS 2017 (v141)"), CMake 3.20 or newer and PowerShell 7. Building on XP itself is not supported, the result runs there.

## Building

```
pwsh -File tools/build.ps1
```

This builds `sacred.exe`, `sacred_test.exe`, `re-sacredgold-launcher.exe` and `re-sacredgold-setup.exe` into `.local/bin` and runs the tests against the game data in `.local/game`. You need your own copy of Sacred Gold (the GOG release 2.28 is the tested one); no game files are part of this repository.

`pwsh -File tools/build-setup.ps1 [-Version 0.2.0]` builds the same way as the GitHub workflow (`.github/workflows/build.yml`): engine, launcher and setup, then the tests against an empty folder. Test cases that need the game data are skipped there; everything else has to pass. A tag `v*` (set with `tools/release.ps1`) makes the workflow attach `re-sacredgold-setup.exe` to a GitHub release.

**macOS (native, no Wine):** `brew install cmake sdl2 ffmpeg pkgconf`, then `sh tools/build-mac.sh -t` builds `sacred` and `sacred_test` into `.local/bin-mac` and runs the tests against `~/Games/sacred` (your own copy of the game data). Start with `.local/bin-mac/sacred -data ~/Games/sacred`. It draws with Metal on Apple Silicon; see [docs/macos.md](docs/macos.md).

**Linux (native, tried on Ubuntu 24.04):** install the packages, build with CMake and point the game at your own copy of the game data. The films need the five `libav*`/`libsw*` packages (FFmpeg 5.1 or newer) at build time; without them the game builds and skips every film.

```
sudo apt-get install -y clang cmake ninja-build git pkg-config libsdl2-dev libgl1-mesa-dev libfreetype-dev libfontconfig1-dev libpng-dev libavformat-dev libavcodec-dev libavutil-dev libswscale-dev libswresample-dev
cmake -S . -B .local/build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
cmake --build .local/build-linux
.local/build-linux/app/sacred -data "<path to Sacred Gold>"
```

Linux draws with the CPU renderer. The start logos are skipped by default, as on Windows.

`sacred.exe` starts the game: logos, main menu, hero choice, loading, intro and the game (left click walks, Esc opens the in-game menu):

```
sacred.exe -data "<path to Sacred Gold>"
```

Game options: `-host`, `-join <ip:port>`, `-master <host:port>` (see [Multiplayer](#multiplayer)), `-script "..."` (test script, commands in `engine/flow/script.h`), `-no-logos`, `-no-intro`, `-class <1..9>` (start a game at once, `-uw` for the Underworld campaign), `-look sacred` (menus of the first game instead of the Underworld look).

`-preview <name>` starts one of the viewers instead:

```
sacred.exe -data "<path to Sacred Gold>" -preview game
```

Viewers: `menu [-screen main|hero|loading|options] [-uw]`, `game [-cell x,y]` (the hero in the world, left click walks, mouse wheel zooms), `world [-sector X,Y] [-cell x,y]`, `model [-model <name>] [-motion <name>]`, `textures [-gallery <n>]`, `audio [-sound <n>] [-music <file>]`, `movie [-movie <name>]`, `gfx`, `help` lists them all. Common options: `-res 1920x1080`, `-renderer d3d9|metal|gdi`, `-fullscreen`, `-vsync 0|1`, `-shot out.bmp -shot-at 2`, `-background` (window behind all others, no focus, no sound).

## Try what is new

The launcher has a Workshop page with "Try a place": pick a spot and start playing right there, without menu and intro. `pwsh -File tools/try.ps1` does the same from a shell. The spots are listed in `tools/try.txt`.

The same page has cheats for getting further while testing: one hit kills, invulnerable, walk speed up to 5x (`-cheat-kill`, `-cheat-god`, `-cheat-speed`), and the Cheats, Teleporters and Developer tabs of the internal menu (`-cheat-menu`: heal, gold, items by type number, level and points, all combat arts, enemies off, kill all in sight, jumps to fixed places). They are off in original mode, and the autopilot never uses them. A game where a cheat was used is marked in its save, so later achievements can ignore it.

The internal menu opens on F10 in the running game (the key is configurable in the launcher, in the menu itself or with `-menukey`). It edits the settings of `sacred.ini` live: interface size, graphics, sound, game options. Original mode keeps it too, with these settings tabs only.

Achievements are another extra of the engine, never active in original mode: a small event bus reports kills (with creature type and level), hero deaths, level ups, solved quests, items picked up (with quality), regions entered and gold changes, and 30 achievements count them per hero (kept in the save, older saves load without them) with a toast at the top of the screen when one is reached. The list is in the internal menu (Game tab, "Show achievements"). The progress of all heroes on the machine is kept in `achievements.json` next to `sacred.ini`, written atomically; a game with a cheat is counted in its hero but not written there. Mods can add or replace achievements with an `achievements.ini` (counter, target, texts, a reward field that is not applied in single player). Switch in the launcher (Game tab), the internal menu or `achievements` in `sacred.ini`. Details: [docs/module-events.md](docs/module-events.md) (German). The Try tab has a line that gets the first one quickly.

The same bus feeds the session statistics (internal menu, Game tab, "Show session statistics": time played, kills, damage, gold and a log of the last 50 items picked up) and an optional damage meter at the top left (`damage_meter`, off by default, never in original mode). A small map at the top right (`minimap`, off by default, never in original mode, also in the launcher) shows the explored surroundings and the quest markers.

Keys can be rebound with two keys per action (internal menu, Controls and 2nd keys tabs, or `key_*` / `key2_*` in `sacred.ini`), and `quick_cast = 1` makes a combat art key cast at the pointer right away. Original mode always uses the default keys.

Auto-save is an extra of the engine, never active in original mode: every 5 minutes of active play time (1 to 60) the game saves into rotating slots (3 by default, GAME97 to GAME99 in the `save` folder, slots 90 to 99 are reserved for it), waits until a fight is over (3 seconds after it, 180 at most), and never touches the quick save or your own saves. Files are written to a temporary file first and then renamed, so a crash leaves no half-written save. F6 or the "Save now" row of the internal menu saves at once. Everything is switchable in the launcher (Game tab) and in the internal menu (Game tab): `modern_autosave`, `autosave_minutes`, `autosave_slots`, `autosave_wait_combat` in `sacred.ini`. It is separate from the original's "Autosave" option, which only saves at quest save points. The Try tab has a line that runs it with a one-minute interval (`-autosave-minutes 1`).

The shared chest is another extra, never active in original mode: one chest of 20 x 8 cells that all heroes of the account share, stored in `shared_chest.rsc` next to `sacred.ini` (its own small format with a checksum). Open it from the internal menu (F10, Game tab, "Open the shared chest", not during a fight): click an item in the backpack to put it in, click an item in the chest to take it out. A move writes the chest file first and then saves the hero when putting in, and saves the hero first and then rewrites the chest when taking out, so a crash can leave an item twice but never lose it; the save goes into the rotating auto-save slots. Switch: `shared_chest` in `sacred.ini`, launcher Game tab, internal menu. Details and limits in [docs/module-savegame.md](docs/module-savegame.md) (German). The Try tab has a line for it (`gemeinsame-truhe`).

## Autopilot

`sacred.exe -autopilot` plays the start of the game in one run, with nothing but what a player has: clicks, keys and menus. It goes through the logos and the main menu, picks the Seraphim, accepts the novice's task in the chapel, opens the chest, kills the seven robbers behind the abbey, picks up their loot, equips an item, saves, returns to the main menu and loads, walks back to report, goes on to the commander in the garrison, crosses the stone bridge, walks to Porto Vallum with the commander's letter, frees Wilbur from the orc fort and follows the main quest through Prince Valor, the road to Krähenfels, Baron DeMordrey, the Lindworm pass, Mascarell, the forest fortress, the desert fort Khorad-Nur and Braverock down into the sewers below the capital and the rebel camp. It reads the game state and the drawn models only to find what to click. The route is in `tests/playthrough/*.route`, the walkthroughs it follows in [docs/loesungsweg.md](docs/loesungsweg.md) (German).

```
pwsh -File tools/autopilot.ps1 -Build
pwsh -File tools/autopilot.ps1 -Record .local/video   # the run as a 1920x1080 MP4 with sound (needs ffmpeg)
sacred.exe -showcase [-showcase-window x,y,w,h] [-showcase-speed 1..128|max] [-showcase-sound] [-showcase-hold]
```

The first line runs it headless in about a quarter of an hour, the second shows the same run in a window that does not take the focus. Click into it, then `+` and `-` double or halve the speed (1x to 128x, then unlimited) and Esc closes it. Sound is only available at 1x. The only help it may use is invulnerability, switched on per route and counted each time it prevents a death; the routes beyond the garrison use it and the run counts 9 to 88 helps at the moment, depending on the random seed (median 57 over eight seeds; almost all where no healing potion was left; the list per section is in the German notes), the goal is zero. Where it ends today: the elements of air, fire, water and earth are taken and Shareefa offers the next step (quest 61); the rest of the main quest up to the credits is not played yet (details in [docs/durchspielen.md](docs/durchspielen.md), German). The same run is a test case, executed locally before a push and skipped on GitHub, which has no game data.

## Launcher and mod manager

![Launcher](docs/images/launcher.jpg)

`re-sacredgold-launcher.exe` sits next to the engine; the setup points the Start menu and desktop shortcuts at it (plus a "re-sacredgold (direct)" entry for the engine alone).

- **Mods:** every folder in `mods` is listed with name, version and author from its `mod.ini`. The check box switches a mod on or off, "Move up" and "Move down" set the order (the top one wins). Mods whose `min_engine` or Lua `api` is newer than the engine are shown in red. A `mod.ini` can name `requires = base>=1.2` and `incompatible = other` (folder names); the engine skips such a mod and the launcher says why. Below the list: the description of the selected mod and every conflict between the active mods (textures, models, sounds, texts, table cells, files and NetScript functions), worked out with the engine's own mod code.
- **Install .zip...** unpacks a mod with the launcher's own ZIP reader and the engine's inflate. Archives with `..`, absolute paths, drive letters or device names are refused as a whole before anything is written, and every entry is checked by CRC-32 first. "Open folder" opens the mods folder.
- **Display:** resolution (the monitor's modes or any typed size), window, borderless or exclusive full screen, renderer, UI scale and VSync, saved to the same `sacred.ini` the in-game options use.
- **Multiplayer:** master server (default `games.devnetik.de:26181`, empty for none), player name and host port, saved to `sacred.ini` as well.
- **Play** saves `mods/load_order.txt` (switched-off mods stay in it as `# folder` comments, which the engine skips), `sacred.ini` and `launcher.ini`, then starts the engine with `-data` and `-mods`. The launcher closes or stays open, as you choose.

The game folder comes from `-data`, the setup's uninstall entry or the GOG registry key, and is checked like in the setup. Details (German): [docs/launcher.md](docs/launcher.md).

![Icon](docs/images/icon.png)

Engine, launcher and setup carry their own icon, drawn by `tools/make-icon.ps1` (no assets from the game): a dark tile with a golden "S" and the red "re" badge that all re projects share, so you can tell at a glance that the new engine runs and not the original. The small sizes (16 and 24 px) show only "re". The shortcuts and the uninstall entry use it too.

## Multiplayer

Main menu, Multiplayer, opens the session browser. **Host:** "Create session" (name, maximum players, campaign, difficulty), then choose your hero; the session opens on UDP port 26180 and is listed at the master server if one is set. Players outside your network need that port forwarded to your PC (UDP 26180), unless the master server's hole punching gets them through. **Join:** pick a session and "Join", or "Connect directly" with `IP:port`, then choose your hero.

Without the menu: `sacred.exe -host -session "My game" -class 3` and `sacred.exe -join 192.0.2.10:26180 -class 2` (`-name`, `-port`, `-max-players`, `-master` as well).

The master server is set in `sacred.ini` next to `sacred.exe`. The default is a test master at `games.devnetik.de:26181` (no uptime promise); an empty value turns the list off, and the browser then only offers "Connect directly":

```
master_server = master.example.org:26181
player_name = Gast
net_port = 26180
```

**Running your own master server:** `re-sacredgold-master` is built with the project on Windows and builds alone on Linux with `make -C master_server ANVIL=<checkout of anvil at the tag in CMakeLists.txt>` (the container build does that), no other libraries needed. Start it with `re-sacredgold-master -port 26181` and open UDP 26181; it keeps no files, sessions expire 30 seconds after their last heartbeat, and requests are rate-limited per address. Protocol, limits and security notes (German): [docs/module-net.md](docs/module-net.md).

**Master server as a container:** the server only lists who is hosting and helps with hole punching; game traffic always goes directly between the players by IP, never through the server. `master_server/Dockerfile` builds a static binary into a minimal image on the shared game-master base (one file, about 0.2 MB on disk, no shell); the game-master server builds and runs it and opens only UDP 26181. Settings are environment variables (`SACRED_MASTER_PORT`, `SACRED_MASTER_MAX_SESSIONS`, and so on), logs go to stdout, and the image has a built-in health check (`re-sacredgold-master -health`). Details (German): [docs/module-net.md](docs/module-net.md), section "Als Container".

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
| `mod.ini` | name, version, author, description, minimum engine version, and for Lua mods `script = main.lua` and `api = 1` |
| the `script` file (Lua 5.4) | game logic: handlers for events such as `on_game_start` and `on_frame`, run in a sandbox with limits on instructions (2 million per call) and memory (48 MB); no files, no clock, no memory access |

`sacred.log` lists the active mods, what they replace and every conflict. `sacred.exe -preview mods -tree bin/NetScript -function <name>` writes a script function as text to start from. Try the example mod with `sacred.exe -mods mods-example -preview menu`. Full guide (German): [docs/mods.md](docs/mods.md); technical notes: [docs/module-mods.md](docs/module-mods.md).

## Layout

| Path | Contents |
|---|---|
| `engine/core` | bytes, files, inflate, images (TGA and PNG readers), log |
| `engine/assets` | PAK container, textures, virtual file system with mod overlay |
| `engine/mods` | load order, `mod.ini`, loose files replacing single archive entries, texts, table rows and script functions, Lua scripts of mods |
| [anvil](https://github.com/maluramichael/anvil) (`anvil::lua`, fetched by CMake on a fixed tag) | the game-independent Lua host (sandbox, limits, events, manifest), shared by all re-* projects |
| `third_party/lua` in anvil | Lua 5.4.9 source, unmodified ([THIRD_PARTY.md](THIRD_PARTY.md)) |
| `engine/world` | sectors, floor, statics, tiles, sprites, world drawing |
| `engine/flow` | the session from the logos through menu and loading into the game, test scripts, the autopilot |
| `engine/game`, `engine/scene` | game state (hero, walking, path finding, script host, creatures and objects, their behaviour) and drawing the world and its models over the renderer |
| `engine/ui` | fonts, widgets, main menu, hero choice, loading, options, session browser |
| `engine/net`, `master_server` | multiplayer: UDP transport, protocol, host and players, session browser; the master server (also for Linux) |
| `engine/model` | Granny 1.2b models and animations, skinning |
| `engine/gamedata` | texts and game tables, hero templates |
| `engine/script` | NetScript bytecode and interpreter |
| `engine/audio` | sound archive, decoders, mixer, DirectSound |
| `engine/video` | movies over DirectShow, on macOS and Linux over the FFmpeg libraries |
| `engine/gfx`, `engine/platform` | renderer (Direct3D 9, on macOS Metal, software), window |
| `app`, `launcher`, `setup`, `tests` | `sacred.exe`, the launcher with the mod manager, the installer, the test program |

## Sources

Format and behaviour knowledge comes from the projects listed in [docs/quellen.md](docs/quellen.md) (German), mainly zarcsis/OpenSacred, openheilig/research, Aytackydln/SacredEngineRemake and karolak6612/open-grn. They were read, not copied; every assumption names its source in the code and in the notes. Where sources disagree, the game data and the GOG executable (read in Ghidra) decide.

## License

Apache-2.0, see [LICENSE](LICENSE) and [NOTICE](NOTICE). Please credit Michael Malura ([malura.de](https://malura.de)) when you use this code. Sacred is a trademark of its owners; this project is not affiliated with them.

Bugs, questions, ideas: come to the [Discord](https://malura.de/go/discord?ref=re-sacredgold).

## More reverse engineering projects

| Project | Game | What it is |
|---|---|---|
| [re-evermore](https://github.com/maluramichael/re-evermore) | Secret of Evermore (SNES, 1995) | A new C++ engine that converts your own ROM once and then runs on its own data. |
| [secret-of-evermore-re](https://github.com/maluramichael/secret-of-evermore-re) | Secret of Evermore (SNES, 1995) | Reverse-engineering notes, labels and ROM extraction tools. |
| [re-gruntz](https://github.com/maluramichael/re-gruntz) | Gruntz (1999) | A from-scratch C++ engine that reads the original game data. |
| [re-silver](https://github.com/maluramichael/re-silver) | Silver (1999) | A from-scratch C++ engine that reads the original game data. |
| [re-nfsu](https://github.com/maluramichael/re-nfsu) | Need for Speed Underground (2003) | A from-scratch C++ engine that reads the original game data. |
| [re-stta](https://github.com/maluramichael/re-stta) | Starship Troopers: Terran Ascendancy (2000) | The game rebuilt function by function into a native executable. |
| [stta-community-patch](https://github.com/maluramichael/stta-community-patch) | Starship Troopers: Terran Ascendancy (2000) | Unofficial patch that restores missing menu texts and fixes the mouse and the startup crash. |
| [azeroth-survivors-re](https://github.com/maluramichael/azeroth-survivors-re) | World of Warcraft 1.12.1 | A survivors roguelite running on a from-scratch WoW 1.12.1 client engine (Rust + Bevy). |
| [dll-proxy-generator](https://github.com/maluramichael/dll-proxy-generator) | Any Windows game | A tool that creates a proxy DLL sitting between a game and the original DLL. |
