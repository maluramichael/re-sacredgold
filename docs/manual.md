# Manual

re-sacredgold is an unofficial fan-made engine for Sacred Gold. It brings no game files, you play with your own copy of the game.

## Install

1. Download `re-sacredgold-setup.exe` from the [latest release](https://github.com/maluramichael/re-sacredgold/releases/latest).
2. Run it. It finds your installed copy of Sacred Gold 2.28 or asks for the folder, checks the files and installs for your user without admin rights.
3. Start "re-sacredgold" from the Start menu and press Play.

**You need** Windows XP SP3 (32-bit) or any later Windows, DirectX 9 (there is a software fallback for the picture) and your own copy of Sacred Gold, patch level 2.28. The digital release is the tested one. Setup and programs are 32-bit builds and are checked against the exports of the XP system libraries; nobody has run them on a real XP machine yet.

The engine reads your game folder and never writes into its `Save` folder. macOS and Linux have no release: build it yourself, launcher included ([building.md](building.md)).

## Launcher

`re-sacredgold-launcher` sits next to the engine. On Windows the setup points the shortcuts at it and adds "re-sacredgold (direct)" for the engine alone. Its pages hold every setting of `sacred.ini` and every start switch, key bindings included.

- **Play** saves the mod order, `sacred.ini` and `launcher.ini` and starts the game.
- **Picture:** size (a monitor mode or any typed width and height), windowed, borderless or exclusive full screen, renderer, interface size, VSync. In `sacred.ini`, the exclusive mode is `window = fullscreen`. Alt+Enter switches while the game runs.
- **Game:** the Cheats check unlocks the Cheats tab of the in-game menu for testing.

Details (German): [launcher.md](launcher.md).

## In the game

| Key | Action |
|---|---|
| Left click | walk, talk, pick up, open, attack. Ctrl+click strikes or shoots from where you stand |
| Right click, 6 to 0 | use a combat art, pick its slot |
| Space | drink a healing potion, the smallest that covers the missing health |
| Q, W, E, R | potion against undead, of the mentors, antidote, concentration |
| B | healing potion for a hurt companion |
| F1 to F5 | on the combat arts page over an art: bind the key to it; then it puts the art into the chosen slot (with the page closed F1 to F4) |
| A | collect the loot nearby |
| Right click on a potion | drink it from the backpack |
| I, C | inventory with equipment and statistics, statistics only |
| L, M, hold Tab | quest book, world map, overview map |
| H | call, mount and leave the horse |
| P, O, S | pause, options, save window |
| Keypad + and - | zoom |
| F6, F9, F8 | save now, save and load |
| F10 | menu of the engine: settings, saves, statistics, achievements, shared chest; in the main menu and in the game, the game stands still meanwhile |
| Esc | close windows, then the game menu |

**Keys of the original:** original mode uses them, and **Key layout** in the launcher (Controls) or in F10 chooses them for the normal game. Different there: F combat arts, C combos, H help screens, F6 a sixth bound art, Shift+Space concentration, Ctrl+X and Ctrl+Z quick load and save, Ctrl+B a picture into the folder `Capture`, Ctrl+F the frame rate. The horse has no key then: click it to mount, Shift and a click to dismount, and set a key if you want to call it. Keys you changed yourself stay.

Two keys per action can be set in the menu (F10, Controls), in the launcher or as `key_*` and `key2_*` in `sacred.ini`.

Open **F10 → Saves** while playing to quick save or quick load the same slot as F9 and F8. **Save now** uses the next rotating auto-save slot, like F6. Change the window mode under **F10 → Picture** to apply and save it for your next start.

## Extras of the engine

All of them are off in original mode (`-original` or the tick box in the launcher): 1024x768, the original's films and menus, the original's keys.

- **Item comparison** in the tooltip: green is better, red is worse than what you wear.
- **Loot filter:** dims or hides the names of unwanted loot by quality, type and value (`loot_filter`); hold X to see all names.
- **Auto-save:** every 5 minutes of active play (1 to 60) into rotating slots of each hero (3 by default, everything from slot 90 up is reserved for it). It waits until a fight is over and never touches your own saves. A save that fails shows why. Keys in `sacred.ini`: `modern_autosave`, `autosave_minutes`, `autosave_slots`, `autosave_wait_combat`. The original's "Autosave" option is separate and saves at quest save points only.
- **Achievements:** 30 of them, counted per hero, with a message at the top of the screen. The progress of all heroes is in `achievements.json` next to `sacred.ini`. A game with a cheat is not written there. Details: [module-events.md](module-events.md) (German).
- **Session statistics**, an optional damage meter (`damage_meter`) and a small map at the top right (`minimap`).
- **Shared chest:** one chest of 20 x 8 cells for all your heroes (`shared_chest`), opened from F10, not during a fight. A crash can leave an item twice but never loses it.
- **Quick cast** (`quick_cast = 1`): a combat art key casts at the pointer at once.
- **Teleporter map:** instead of the stones' list, activated stones are shown on the world map and a click travels (launcher, Controls).
- **Cheats** for testing: one hit kills, invulnerable, faster walking (`-cheat-kill`, `-cheat-god`, `-cheat-speed`). The launcher’s **Cheats** checkbox also gives access to gold, items, levels and teleporting in F10. A game where a cheat was used is marked in its save.
- **Teleporter into every place** (for testers): enable Cheats on the Game page of the launcher, press F10 and use the teleporter rows in Cheats. Choose *Where* (waystones, areas of the world, caves and dungeons), the *Place* (left and right, or type its number), what the hero has after the jump (as carried, as in a new game, everything) and *Jump*. The list is read from your game data. From the main menu a new hero of the chosen class is made. After a jump the game writes no auto-save; F9 and the save window still work.

## Saves

The engine saves in its own format. Saves of the original 2.28 (`Save/GAMEnn.PAK`) appear in the saves window too and load the hero with level, experience, gold, attributes, skills, backpack, equipment, position and quests, and the world with killed creatures, emptied chests, items on the ground, doors and the quest log. Weather and statistics are not read.

A game loaded from an original save also gets a copy in the original's format in `save/original/` next to the program. That copy has not been tried in the original.

## Multiplayer

The multiplayer of the engine only talks to other copies of this engine, not to the original. Up to 16 players.

- **Host:** Multiplayer, "Create session", then choose your hero. The session uses UDP port 26180 and is listed at the master server if one is set. Players outside your network need that port forwarded, unless hole punching gets them through.
- **Join:** pick a session and "Join", or "Connect directly" with `IP:port`.
- **Without the menu:** `sacred.exe -host -session "My game" -class 3` and `sacred.exe -join 192.0.2.10:26180 -class 2` (also `-name`, `-port`, `-max-players`, `-master`).

In `sacred.ini`:

```
master_server = master.example.org:26181
player_name = Gast
net_port = 26180
```

The default master server is a test server without an uptime promise. An empty value turns the list off. To run your own, see [building.md](building.md#master-server).

### Anonymous match report

**Off by default.** With the tick box on the page Online of the launcher (`match_report = 1` in `sacred.ini`), the host sends one small record to the master server when a network game ends. We do this only to find problems: connections that break off, high ping, a version or a system that fails. No advertising, no profiles of players, not passed on. This is all of it:

```
game: sacred
game version: 0.19.0
mode: ancaria
players: 4
duration: 7 min
average ping: 45 ms
worst ping (95 %): 90 ms
lost packets: 1 %
ended: finished
system: Windows
report format: 1
```

No names, no addresses, no chat, no time of day. The master server sees the sender's address, as with every packet, but does not store it with the record. It only adds the numbers up. Players who join send nothing, a host nobody joined sends nothing. Each record that goes out is also in `sacred.log`. [What we collect and why](https://games.devnetik.de/match-report)

## Mods

Put each mod into a folder below `mods` next to `sacred.exe` (or pass `-mods <folder>`). The launcher lists them with their conflicts, switches them on and off, orders them (the top one wins) and installs them from `.zip` files. Archives with unsafe paths are refused as a whole.

| In the mod | Replaces |
|---|---|
| `textures/<NAME>.png` or `.tga` | the texture `<NAME>` in `texture.pak` |
| `models/<NAME>.grn` | the model or motion `<NAME>` in `models.pak` |
| `sounds/<number>.wav` or `.mp3` | that sound in `sound.pak` |
| `text/us.txt` with `key=text` | strings in `global.res` |
| `tables/Items.csv`, `Weapon.csv`, `Creature.csv` | single cells of those tables |
| `netscript/<script folder>/*.nsa` | single script functions by name |
| `mod.ini` | name, version, author, description, minimum engine version, `requires`, `incompatible` |
| a Lua 5.4 script named in `mod.ini` | game logic in a sandbox with limits on instructions and memory, without files or clock |

`sacred.log` lists the active mods, what they replace and every conflict. Try the example with `sacred.exe -mods mods-example -preview menu`. Full guide (German): [mods.md](mods.md).

## When something is wrong

`sacred.log` next to the program says what happened. If the program folder is read only (Program Files), `sacred.ini`, `sacred.log`, achievements and saves are in `%APPDATA%\re-sacredgold` instead (macOS: `~/Library/Application Support/re-sacredgold`, Linux: `~/.config/re-sacredgold`). [Open an issue](https://github.com/maluramichael/re-sacredgold/issues/new/choose) or come to the [Discord](https://malura.de/go/discord?ref=re-sacredgold).
