# For coding agents

re-sacredgold is an unofficial fan-made engine for Sacred Gold (2004/2005, Sacred plus the Underworld add-on, patch level 2.28), written from scratch in C++17. It reads the data files of the player's own copy and has to behave like the original game. It runs on Windows XP and modern Windows, with CMake, Visual Studio 2022, toolset v141_xp and a static runtime. On top of the original it gets an installer, a modern resolution mode (any resolution, widescreen, 4K) and mod support. People read [CONTRIBUTING.md](CONTRIBUTING.md); this file is the short version for you, plus what you would otherwise search for.

The reference is the GOG `Sacred.exe` 2.28, md5 `b35c68aa71b2df1f99ba7e8232fb1013`, PE timestamp `0x452F85C7`, without copy protection ([docs/exe.md](docs/exe.md)). The original program is only a source of knowledge about behaviour and formulas (read in Ghidra): no code from it, no hooks, no original DLLs in the engine.

## Hard limits

- Everything checked in is public, the history too: no credentials, tokens, serial numbers (`serials.txt` in the GOG folder), machine names, local paths or internal addresses. Private things go below `.local/`, into `CLAUDE.local.md` or are covered by `.gitignore`. Check `git status` before every commit.
- Never check in game files, programs, DLLs, memory dumps, Ghidra projects or archives (`*.gpr`, `*.rep`, `*.gar`) or decompiler output, also not renamed or translated line by line. Your user may decompile their own copy and you may read the result to understand the behaviour. Then write down in words what it does, and write new code from that, in the structure of this engine. Name the address as the source.
- Other people's code is read, never copied. Keep what is proven apart from what is a guess; only proven names go into `symbols.txt`. Names from sacred-bild, sacred-sdk and OpenSacred ([docs/quellen.md](docs/quellen.md)) are applied only locally, not put into the repository; mind their licences (GPL-3.0, MIT, Apache-2.0).
- Never download the game or ask for a download. Without game data, work with the tests that need none.
- Do not invent how the original behaves. Look in `docs/`, measure, or ask your user.
- Do not claim a test, a level or a screenshot you did not run. Say what is untested.
- Do not open issues or pull requests without your user having read them.
- History is a straight line: no merge commits (rebase branches first), no snapshots. The one exception is a contributor's pull request: its commits keep their SHAs, and if `master` moved on, `master` is merged into the pull request's branch.

## Build and test

| Command | What it does |
|---|---|
| `uv run --no-project python -I tools/build.py [--no-test]` | builds `sacred.exe` and `sacred_test.exe` into `.local/bin` and runs the tests against `.local/game`; a linked work tree uses the game data of the main one |
| `.local/bin/sacred_test.exe <game folder> [filter]` | one group of tests |
| `uv run --no-project python -I tools/affected.py [--run]` | lists the cases your change can break, each with its reason; `--run` builds and runs them (`--explain <case>`, `--full`; how it chooses: the head of [tools/affected.py](tools/affected.py)) |
| `.local/bin/sacred.exe -shot <file.bmp> -shot-at <s>` | takes a picture and ends |
| `uv run --no-project python -I tools/check.py` | format, lint of the changed files, tests with AddressSanitizer |
| `uv run --no-project python -I tools/check_files.py` | refuses game files, programs and decompiled code |

Game data: your user's own GOG installation 2.28, unpacked with `innoextract` into `.local/game` (ignored by git). Tests that need it skip themselves without it, so "passed" with many skipped cases says little: report the number of skipped cases. Details and macOS/Linux: [docs/building.md](docs/building.md).

Run Python only as `uv run --no-project python -I <tool>`.

## Where things are

[docs/architecture.md](docs/architecture.md) has the layers and the folders, the work order of the opening slice is [docs/plan.md](docs/plan.md), [docs/xp-build.md](docs/xp-build.md) lists the foundations, what works and what is missing in [docs/progress.md](docs/progress.md), one file per subsystem in `docs/module-*.md` (German), the index in [docs/README.md](docs/README.md). Sources from other projects are cloned below `_extern/` (ignored by git), read only.

| Tool | For |
|---|---|
| `tools/autopilot.py` | plays the game from the start with mouse and keys only ([docs/durchspielen.md](docs/durchspielen.md)); `--from <section>` starts from a snapshot |
| `tools/progress.py --record` / `--check` | takes the last full test run into `progress/results.json` / checks the chart, `docs/progress.md` and the block in the README (pre-push and CI) |
| `tools/shots.py` | takes the gallery again, list in `docs/images/shots.txt`; `--check` is run before a push and in CI |
| `tools/sauber.py [--gate\|--update]` | layers, duplicates, file size, names and complexity. `--gate` runs before a push and fails when a file gets worse than `.sauber-basis.json` or a new file has findings; it compares with `origin/master`, checks a changed header through the `.cpp` that include it, and stops at a file only the other platform compiles (check it there, then name it in `SAUBER_CHECKED_ELSEWHERE`); after removing findings run `--update` and commit the baseline. Not in CI |
| `tools/anvil_bump.py --to latest --cmd "uv run --no-project python -I tools/build.py"` | moves the fixed tag of [anvil](https://github.com/maluramichael/anvil) (log, test frame, Lua host, menu, lobby core), which CMake fetches. The container of the master server clones the same tag (`master_server/Dockerfile`, build context `master_server engine/net CMakeLists.txt`) |
| `tools/oracle/native/` | runs the original on an invisible desktop, silent, with time and memory limits, as the oracle: `uv run --no-project python -I tools/oracle/native/build.py`, then `uv run --no-project python -I tools/oracle/native/run.py <throwaway copy> <output> --from <GOG installation> --scenario <file>`. `hook.dll` saves pictures and calls functions of the game (commands in `hook.cpp`). Example `7622-*.txt`, result in [docs/abweichungen.md](docs/abweichungen.md) section 5; checkpoints in [docs/slice.md](docs/slice.md) |

Hooks and `re-history` are in `.githooks/`.

## Code quality

Write simple, direct code that reads from top to bottom, and leave every place you work in a little cleaner than you found it. Read these two before larger work, they hold for all our game engines: [50 C++ mistakes and how to avoid them](https://github.com/maluramichael/anvil/blob/master/docs/cpp-rules.md) and [clean code](https://github.com/maluramichael/anvil/blob/master/docs/clean-code.md) (structure, managers, ECS, call chains, comments). What this file says about this project goes first.

- Search before you write: use or extend the helper that exists. The same logic or value in two places becomes one, when both change for the same reason.
- Do not let huge files and functions grow. Put new code into a file of its own and move out the part you work on, by topic.
- Every resource has one owner that frees it. No `new`, `delete` or `malloc`, a raw pointer never owns, every member has a value where it is declared.
- Game files, saves and network data are untrusted: check sizes, counts, offsets and nesting before you allocate, index or loop. Broken data throws an exception that names the file, it never crashes.
- No chains like `a->b()->c()->d()`: pass in what is needed. Name a class after what it does, not `Manager`, `Helper` or `Util`.
- A variable earns its line when it names something new, is used more than once or is expensive. No leftovers in the diff.
- A comment says only what the code cannot: a trap, a reason, the source of a fact, an oddity of the original. Never what the next line does. Comments get old, so read the code itself, and change or delete the comment together with the code.
- A clean-up changes no behaviour and gets its own commit. Anything larger or elsewhere: tell your user and suggest a pull request of its own.
- Changed a lot? Run the tests of the modules you changed and of those that use them, and compare with the state before. A test that passed before and fails now is yours to fix, not to adapt or skip. Try `uv run --no-project python -I tools/sauber.py` too, it lists long files, duplicates and wrong layers. It is a hint: old findings elsewhere can stay.
- Everything others see is in English: code, names, comments, commits, branches, issues, pull requests, reviews, messages to other developers and their agents. What you talk about with your own user is up to you.

## Conventions the compiler does not tell you

- The original behaviour is the default or stays selectable. An improvement is an option.
- Keep `README.md` and `docs/images/` current with what the engine does.
- Every player setting gets a launcher control. Developer switches stay available through the launcher's `-set -<switch>=<value>` pass-through and are listed in `kNoControl` in `tests/test_launcher.cpp`.
- Results per subsystem go into Markdown in `docs/`, every statement with address and evidence, without em dashes. Older notes are in German; new text is in English.
- `symbols.txt`: one line per symbol, `Name 0xADDRESS f|l` (f function, l place or variable), format as in re-nfsu.
- Windows XP has to keep working: 32 bit, no newer imports.
- Never name a variable `near` or `far` (`windows.h`, and clang on Linux and macOS rejects them; `tools/sauber.py --gate` stops new ones), and do not capture a local `constexpr` in a lambda that is compiled by MSVC (error C3493).
- Code, comments, commit messages and new documentation in English. `docs/progress.*` and the status block in the README are generated, do not edit them.
- One topic per pull request. Clean-up of the code you touch belongs to it as its own commit, other clean-up does not ([Code quality](#code-quality)). Fill in the template, with screenshots when something can be seen.

## graphify

If `graphify-out/graph.json` exists, this project has a knowledge graph with its hubs, communities and relations across files.

- For questions about the code first run `graphify query "<question>"`; `graphify path "<A>" "<B>"` for a relation, `graphify explain "<concept>"` for one concept. They return a small part of the graph, usually much less than `GRAPH_REPORT.md` or a text search.
- `graphify-out/wiki/index.md`, if there, for browsing. Read `graphify-out/GRAPH_REPORT.md` only for a review of the whole architecture or when those are not enough.
- After changing code run `graphify update .` (parser only, no cost).
