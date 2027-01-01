# Third-party code

The engine itself is original code (see `LICENSE` and `NOTICE`). The following third-party source is embedded.

## Lua 5.4.9

| | |
|---|---|
| Used for | Lua scripts of mods (anvil `anvil::lua`, `engine/mods/mod_scripts`, [docs/module-mods.md](docs/module-mods.md)) |
| Version | 5.4.9 (the last release of Lua 5.4, no further 5.4 releases are planned) |
| Source | `https://www.lua.org/ftp/lua-5.4.9.tar.gz`, official source tarball from lua.org |
| SHA-256 | `2335b6c582a52654f94612bf10d2f4672805d05329aa6568b1d8cd9e5c6fb8e6`, equal to the checksum published at `https://www.lua.org/ftp/` (checked when it was embedded) |
| License | MIT, Copyright (C) 1994-2026 Lua.org, PUC-Rio. Full text in `third_party/lua/LICENSE` and at the end of `third_party/lua/lua.h` in the anvil checkout |
| Location | `third_party/lua/` in [anvil](https://github.com/maluramichael/anvil) (Apache-2.0, same author), fetched by CMake on a fixed tag (`FetchContent_Declare(anvil ...)` in `CMakeLists.txt`) |

The Lua sources are byte-identical to the tarball's `src/` directory. Nothing in them is edited. What differs from a stock build:

- **Files left out:** `lua.c`, `luac.c` (programs), `linit.c` (the host opens its own set of libraries), `liolib.c`, `loslib.c`, `loadlib.c`, `ldblib.c`, `lua.hpp`. The `io`, `os`, `package` and `debug` libraries are not even linked, so a mod cannot reach them.
- **Configuration without editing:** `third_party/lua/re_lua_user.h` in anvil, included through `LUA_USER_H`, fixes two sources of randomness (the string hash seed in `lstate.c` and the pivot of `table.sort` in `ltablib.c`) so that a mod behaves the same on every run.
- **Warnings:** the project builds with `/W4 /WX`. Lua is compiled without warnings (`/w`, in anvil's `third_party/lua/CMakeLists.txt`) and only Lua: with `/W4` the stock 5.4.9 sources report C4244, C4701, C4310 and C4702 (unreachable code, which `/WX` of a newer MSVC turns into an error). The engine's own code, including the host in `common/` (`re_lua_host`), stays at `/W4 /WX`. `third_party/` is outside the folders that `tools/check.py` formats and lints.
- **Sandbox of the embedded Lua:** `setmetatable` is wrapped so that `__gc` is refused (Lua runs finalizers with the debug hook off, so no instruction limit applies there); `load` is wrapped to text mode; the libraries listed above are not opened. Details in [docs/module-mods.md](docs/module-mods.md).
- **License notice:** the MIT notice is part of `NOTICE`, which the setup installs next to the game as `NOTICE.txt`.
- **Build:** pure C, built by the same CMake project as the engine with the toolset `v141_xp` (static runtime, 32 bit). It adds no imports to `sacred.exe` beyond the C runtime that is linked statically.

## stb_truetype 1.28

| | |
|---|---|
| Used for | Game fonts and loading-bar text on macOS and Linux |
| Source | Sean Barrett's [stb](https://github.com/nothings/stb), commit `21866938dc8288aec83f31bb02e655a0d3847cd7` |
| License | Public domain option. Full text in `third_party/stb/stb_truetype.h` in anvil |
| Location | `third_party/stb/` in [anvil](https://github.com/maluramichael/anvil), fetched by CMake on the pinned tag |
