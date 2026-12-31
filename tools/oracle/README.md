# Oracle tools

These tools drive a bought copy of the original to compare it with the engine. Nothing of the original is in the repository.

- `native/hook.cpp` builds a DLL that is injected into the original `Sacred.exe` 2.28: it keeps the game off the screen, the mouse and the speakers, saves pictures from the game's back buffer and calls functions of the game.
- `native/run.py` starts a throwaway copy of the game on a hidden desktop, with time and memory limits.
- `scenarios/` and `native/*.txt` are lists of commands (click, key, wait, shot), one per line.
- `fight_count.py` and `masks.txt` evaluate the pictures and numbers of such runs.

How to compare: [docs/slice.md](../../docs/slice.md).
