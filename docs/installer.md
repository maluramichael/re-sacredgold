# Windows installer

Run `re-sacredgold-setup.exe` and select your installed copy of Sacred Gold. The installer first looks for the folder from the last installation, then for the GOG registry value `path` under `HKLM\SOFTWARE\GOG.com\Games\1207658688` in the 32-bit view. You can also browse for the folder.

The installer and [launcher](launcher.md) use the same [folder check](../setup/game_check.cpp). It requires `PAK\texture.pak`, `World\sectors.wldx` and either `scripts\us\global.res` or `scripts\de\global.res`. It compares the SHA-256 hashes of `Sacred.exe` and the selected `global.res` with GOG 2.28 (build 17769, English and German). For other hashes it shows the values and asks before installing.

## Installation and updates

The default destination is `%LOCALAPPDATA%\Programs\re-sacredgold`. Updates reuse the previous folder. Choose a writable folder separate from the original game. Installation needs no administrator rights. Windows may warn about the unsigned executable.

The [setup specification](../setup/setup.cpp) uses Anvil's installer. The [build](../setup/CMakeLists.txt) packs the engine, launcher, `LICENSE.txt` and `NOTICE.txt` as resources 2000 through 2003. It includes the project icon from `app/sacred.ico` and no game data. Setup installs those four files and a copy of itself for removal.

- The Start menu entry `re-sacredgold` and optional desktop shortcut open the launcher. It reads `SacredDir` from `HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\re-sacredgold`. The same key holds the Apps entry and `InstallLocation`.
- The Start menu entry `re-sacredgold (direct)` runs `re-sacredgold.exe -data "<game folder>"`.
- Uninstall from Apps or the setup window. This removes the installed files, shortcuts, Apps entry and `sacred.log`. It keeps `save\`, `mods\`, `sacred.ini`, `launcher.ini`, `achievements.json`, `shared_chest.rsc` and other player files. The original game stays untouched.

## Silent mode

```text
re-sacredgold-setup.exe /S /game "E:\Games\Sacred Gold" /desktop
re-sacredgold-setup.exe /S /uninstall
```

Use absolute paths. `/dir <folder>` selects the install destination. `/desktop` creates the desktop shortcut. `/force` accepts an unknown edition only when the required files exist. The log is `%TEMP%\re-sacredgold-setup.log`.

| Exit code | Result |
|---|---|
| 0 | Installation, update or removal succeeded |
| 1 | Setup failed, for example because a switch lacked its value |
| 2 | Unknown edition without `/force` |
| 3 | Missing game folder or data |

For an isolated test add `/testroot <folder>` to **every** command, including uninstall. Programs go under `app\`, links under `startmenu\` and `desktop\`, and the Apps entry under a separate test key for that folder. A custom `/dir` must lie inside the test root. Older releases such as 0.19.0 ignore this switch.

## Checks

Build with `uv run --no-project python -I tools/build.py --no-test`. Run `sacred_test.exe <game folder> setup_roundtrip` on Windows for silent installation, repair and removal. The `game_check_` cases cover missing files, an unknown edition and a real GOG installation on all platforms. Anvil tests the hash algorithm and the running uninstaller's self-removal.
