<div align="center">

<img src="docs/images/banner.jpg" alt="Sacred Gold, unofficial fan-made engine written in C++" width="100%">

# re-sacredgold

<!-- links:start -->
[![Support me on Ko-fi](https://malura.de/assets/badge/kofi.svg)](https://malura.de/go/kofi?ref=re-sacredgold) [![Check out my page](https://malura.de/assets/badge/malura.svg)](https://malura.de/go/site?ref=re-sacredgold) [![Join the Discord](https://malura.de/assets/badge/discord.svg)](https://malura.de/go/discord?ref=re-sacredgold)
<!-- links:end -->
[![License: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-blue.svg)](LICENSE) [![Listed on Decomp Buddy](https://decompbuddy.com/badge.svg)](https://decompbuddy.com/games/sacred-gold-re-sacredgold-pc-windows) [![Listed on PlayPorted](https://playported.com/badge.svg)](https://playported.com/ports/3491-sacred-gold/)

**An unofficial fan-made engine for Sacred Gold (2005), open source and written from scratch in C++.**

Built by fans of the game, with no connection to the original developers or publishers.

Eight heroes, the land of Ancaria and an underworld below it.<br>
Bring your own copy of the game, the engine does the rest.

**[Download](https://github.com/maluramichael/re-sacredgold/releases/latest)** · [Manual](docs/manual.md) · [Help test](docs/testing.md) · [Build it](docs/building.md) · [Progress](docs/progress.md) · [Roadmap](https://github.com/maluramichael/re-games) · [All our games](https://games.devnetik.de)

</div>

> [!NOTE]
> **This is an unofficial fan project.** It is not affiliated with or endorsed by the original developers or publishers. All game names and trademarks belong to their owners.
>
> The engine is new C++ code, written from scratch. This repository contains no game files: the engine reads your own copy of the game.

> [!WARNING]
> **Brand new and barely tested.** We are pushing hard to get this playable, so expect bugs, crashes and things that feel wrong.
>
> **How far can you play?** With the Seraphim to the credits of the main quest, proven by an automated run with mouse and keys. Other classes and the Underworld campaign are less tested.
>
> **Testers and helpers wanted.** Do you remember how Sacred felt? Play an hour next to the original and tell us what is off: the weight of a fight, walking speed, health and damage, combat arts, quests, or the texts and speech in your language. You need your copy of the game, no code. [How to help with testing](docs/testing.md), or come and say hi on [Discord](https://malura.de/go/discord?ref=re-sacredgold).

## What you get

- **The original game from your own copy**: both campaigns, all eight classes, the world, quests, combat, loot, traders, horses and the smith. No code of the original program and none of its libraries.
- **Saves of the original load**, with the hero, the quests and the state of the world.
- **Modern screens**: any resolution up to 4K and 21:9, window, borderless or full screen, Alt+Enter at any time.
- **Performance display**: frame rate and latency in a corner, off by default, Ctrl+F11 switches between small, detailed and off.
- **Extras that stay out of the way**: auto-save, loot filter, item comparison, achievements and a shared chest, all off in original mode.
- **Linux on the graphics card**: OpenGL 3.3. In the start area at 1920x1080 it drew 100 to 230 pictures per second on a GeForce RTX 3090, the CPU renderer 6 ([how it was measured](docs/building.md#linux): in WSL, with a hidden window).
- **Multiplayer** between copies of this engine, up to 16 players.
- **Mods**: replace textures, models, sounds, texts, table values and script functions, or add logic in Lua.
- **A launcher** with a control for every setting. No admin rights needed.

## Status

<!-- status:start -->
**104 of 104 known features tested.** As of 30 Dec 2026, details in [docs/progress.md](docs/progress.md).

<p align="center">
<picture>
<source media="(prefers-color-scheme: dark)" srcset="docs/progress-dark.svg">
<img src="docs/progress.svg" alt="104 of 104 known features tested" width="100%">
</picture>
</p>
<!-- status:end -->

Take these numbers with a grain of salt. "Known" is our own list of what the game can do, and we have surely missed things. "Tested" means an automated test passes, not that it feels like the original. Found something that is not on the list? Tell us.

Still missing: nobody has played the whole game through by hand yet, and no Windows XP machine has tried it.

## Your ideas wanted

This is our own engine, so we can build whatever we want. Tell us what you would love to see, on [Discord](https://malura.de/go/discord?ref=re-sacredgold) or as an [issue](https://github.com/maluramichael/re-sacredgold/issues/new/choose). No idea is too weird.

The goal: as close to the original as we can get, with cool extras you can switch on if you like, and everything open to extend. What we are aiming for:

- **Mods**: change and extend the game without touching the engine.
- **Modern systems**: today's screens, controls and hardware.
- **Quality of life**: the small things you always missed back then.
- **Runs everywhere**: from Windows XP up to current Windows, plus Linux (OpenGL 3.3) and macOS.

## Screenshots

<!-- gallery:start -->
<table>
<tr>
<td width="50%"><img src="docs/images/combat-fight.jpg" alt="The Seraphim fights three wolves, with damage numbers above the heads"><br>The Seraphim fights three wolves, with damage numbers above the heads</td>
<td width="50%"><img src="docs/images/hud-inventory-1920x1080.jpg" alt="Inventory, equipment and statistics at 1920x1080: the Seraphim&#x27;s template items drawn from their models, a potion moved by drag and drop, its tooltip with price and effect"><br>Inventory, equipment and statistics at 1920x1080: the Seraphim&#x27;s template items drawn from their models, a potion moved by drag and drop, its tooltip with price and effect</td>
</tr>
<tr>
<td width="50%"><img src="docs/images/game-night.jpg" alt="DeMordrey&#x27;s camp at night: the world follows the game clock, the interface stays bright"><br>DeMordrey&#x27;s camp at night: the world follows the game clock, the interface stays bright</td>
<td width="50%"><img src="docs/images/interact-dialog-elf.jpg" alt="The Wood Elf talks to the Dark Elf at her start: dialogue function from the scripts, text and answer button"><br>The Wood Elf talks to the Dark Elf at her start: dialogue function from the scripts, text and answer button</td>
</tr>
<tr>
<td width="50%"><img src="docs/images/menu-hero-choice-equipment.jpg" alt="The hero choice with the showcase equipment of the original&#x27;s table: swords, wings, shields, staves"><br>The hero choice with the showcase equipment of the original&#x27;s table: swords, wings, shields, staves</td>
<td width="50%"><img src="docs/images/world-harbour.jpg" alt="A harbour with animated water, boats and a smithy"><br>A harbour with animated water, boats and a smithy</td>
</tr>
<tr>
<td width="50%"><img src="docs/images/world-lava.jpg" alt="A lava cave with animated lava"><br>A lava cave with animated lava</td>
<td width="50%"><img src="docs/images/launcher.jpg" alt="The launcher: every setting, the game found and checked, Play"><br>The launcher: every setting, the game found and checked, Play</td>
</tr>
</table>
<!-- gallery:end -->

The pictures are from the engine and its launcher and show data of the original game.

## Get started

1. Download `re-sacredgold-setup.exe` from the [latest release](https://github.com/maluramichael/re-sacredgold/releases/latest).
2. Run it and point it to your installed Sacred Gold, patch level 2.28 (the digital release is the tested one).
3. Start re-sacredgold and press Play.

- **Windows:** made for Windows XP and later, 64 bit Windows 10 and 11 work. Windows SmartScreen may warn about the unsigned file: "More info", then "Run anyway".
- **Linux and macOS:** engine and launcher run natively, built from source ([Linux](docs/building.md#linux), [macOS](docs/building.md#macos)). There is no download for them and the setup is Windows only.
- **Editions:** the GOG release 2.28 is tested. Other editions start with a warning, the German retail folder (texts under `scripts/de/`) is accepted ([details](docs/editions.md)).
- **Something wrong?** [Open an issue](https://github.com/maluramichael/re-sacredgold/issues/new/choose) or tell us on [Discord](https://malura.de/go/discord?ref=re-sacredgold), and attach `sacred.log` from the folder of the program (macOS app: the game folder; read-only program folder: `%APPDATA%\re-sacredgold`): it names version, system and edition.

Everything else is in the [manual](docs/manual.md).

## Documentation

| Document | What is in it |
|---|---|
| [Manual](docs/manual.md) | setup, launcher, keys, extras, saves, multiplayer, mods |
| [Building](docs/building.md) | tools, command line, tests, autopilot, master server, folders |
| [Help test](docs/testing.md) | what to play and what to report |
| [Architecture](docs/architecture.md), [Progress](docs/progress.md) | how the engine is built, what works |
| [All notes](docs/README.md) | file formats and subsystems (German) |
| [Sources](docs/quellen.md) | other projects the knowledge comes from, read and not copied (German) |

## Contributors

Playing a while and writing down what is off counts as much as code. Everyone who helps gets a place here.

AI tools are welcome, for code, texts and research. The same rules hold as without them: you have run it, you can explain it, and the code is written for this engine, not pasted from a decompiler.

<!-- contributors: one <td> per person, GitHub login and what they did (code, testing, translation, research). Ask first. -->
<table>
<tr>
<td align="center"><a href="https://github.com/maluramichael"><img src="https://github.com/maluramichael.png?size=96" width="72" height="72" alt="maluramichael"><br><sub><b>maluramichael</b></sub></a><br><sub>code</sub></td>
<td align="center"><a href="docs/testing.md"><b>You?</b></a><br><sub>testing, code,<br>translation</sub></td>
</tr>
</table>

## More games

Sacred Gold is one of the classics we write fan engines for. You can find all of them on [games.devnetik.de](https://games.devnetik.de). The [roadmap](https://github.com/maluramichael/re-games) shows what works in which game and what is planned.

## Legal

This repository contains no code from the original programs and no game files; the banner, the launcher pictures and the screenshots show artwork of the original game. Sacred and its trademarks belong to their respective rights holders. This project is not affiliated with or endorsed by them.

Licensed under Apache-2.0, see [LICENSE](LICENSE) and [NOTICE](NOTICE); please credit Michael Malura ([malura.de](https://malura.de)) when you use this code. Built on [anvil](https://github.com/maluramichael/anvil) and Lua, see [THIRD_PARTY.md](THIRD_PARTY.md). How to contribute: [CONTRIBUTING.md](CONTRIBUTING.md).
