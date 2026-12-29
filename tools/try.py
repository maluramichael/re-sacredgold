"""Tries what was just built: starts the game at the spot it is about, without menu and intro, with real mouse and
keyboard. The spots are in tools/try.txt, one line per new feature. Without a name you get the list.

    uv run --no-project python -I tools/try.py                  list, then type a number or a name
    uv run --no-project python -I tools/try.py questbuch        starts it
    uv run --no-project python -I tools/try.py nacht --shot     unseen: a picture to .local/shots after some seconds, then ends
    uv run --no-project python -I tools/try.py koop             multiplayer alone: host and guest in two windows
    uv run --no-project python -I tools/try.py alle             all spots at once, each in its window
    uv run --no-project python -I tools/try.py zuschauen [--count 4] [--speed 4]
                                       so many autopilots side by side as tiles, each with its own seed, without focus
                                       and sound; Esc or X ends one

--card 3751 also puts the picture into ~/.claude/screenshots/re-sacredgold/<card>/. Windows.
"""
from __future__ import annotations

import argparse
import math
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import machine
from machine import REPO

# "close": presses away the film of act one, the greeting and the help windows at the start of the game.
CLOSE = "await movie; +700:skip; await game; +1500:key enter; +900:key enter; +900:key enter; +900:key enter"
BIN = REPO / ".local/bin"
SHOT_LIMIT_S = 120


def spots(text: str) -> dict[str, tuple[str, list[str], str]]:
    """Name to description, switches and script, from tools/try.txt (the launcher reads it too)."""
    found = {}
    for line in text.splitlines():
        if line.strip() and not line.startswith("#"):
            name, about, switches, *more = line.split("|")
            found[name] = (about, switches.split(), f"{CLOSE}; {more[0]}" if more and more[0] else CLOSE)
    return found


def choose(known: dict) -> str:
    for number, (name, (about, _, _)) in enumerate(known.items(), 1):
        print(f"{number}  {name:<10} {about}")
    print("   koop       multiplayer: host and guest in two windows")
    print("   alle       all at once")
    print("   zuschauen  four autopilots side by side")
    pick = input("number or name: ").strip()
    return list(known)[int(pick) - 1] if pick.isdigit() and 0 < int(pick) <= len(known) else pick


def start_spot(name: str, spot: tuple, game: Path, shot: bool, card: str) -> None:
    _, switches, script = spot
    file = REPO / f".local/shots/try-{name}.bmp"
    if shot:
        os.environ["SACRED_BACKGROUND"] = "1"
        file.parent.mkdir(parents=True, exist_ok=True)
        script += f"; +3000:shot {file.as_posix()}; +500:quit"
    else:
        os.environ.pop("SACRED_BACKGROUND", None)
    hero = [] if "-class" in switches else ["-class", "1"]  # a line with its own -class wins
    command = [str(BIN / "sacred.exe"), *hero, "-skipintro", "-data", str(game), "-script", script, "-script-input",
               "-realtime", *switches]
    process = subprocess.Popen(command, cwd=BIN)
    if not shot:
        return
    try:
        code = process.wait(SHOT_LIMIT_S)
    except subprocess.TimeoutExpired:
        process.kill()
        sys.exit(f"try: stopped after {SHOT_LIMIT_S} s")
    print(f"picture: {file} (code {machine.exit_code(code)})")
    if card:  # keep the evidence per card
        keep = Path.home() / ".claude/screenshots/re-sacredgold" / card
        keep.mkdir(parents=True, exist_ok=True)
        shutil.copy2(file, keep)


def coop(game: Path) -> None:
    """One copy of the program per process, else both share sacred.ini and sacred.log. Only 127.0.0.1, no master."""
    os.environ.pop("SACRED_BACKGROUND", None)
    seats = {"host": ["-host", "-class", "1", "-name", "Gastgeber", "-cheat-god"],
             "gast": ["-join", "127.0.0.1:26180", "-class", "2", "-name", "Gast"]}
    for seat, switches in seats.items():
        folder = REPO / ".local/koop" / seat
        folder.mkdir(parents=True, exist_ok=True)
        shutil.copy2(BIN / "sacred.exe", folder)
        (folder / "sacred.ini").write_text("window = windowed\nmaster_server =\n", encoding="utf-8")
        subprocess.Popen([str(folder / "sacred.exe"), *switches, "-bind", "127.0.0.1", "-res", "960x720", "-skipintro",
                          "-no-logos", "-tp", "2976,2784", "-data", str(game)], cwd=folder)
        if seat == "host":
            time.sleep(3)  # the port has to be open


def tiles(count: int, width: int, height: int) -> list[str]:
    """"x,y,w,h" of each tile over the primary screen, the task bar stays free."""
    cols = math.ceil(math.sqrt(count))
    w, h = round(width / cols), round((height - 80) / math.ceil(count / cols))
    return [f"{n % cols * w},{n // cols * h},{w},{h}" for n in range(count)]


def watch(game: Path, count: int, speed: str) -> None:
    import ctypes
    user = ctypes.windll.user32
    user.SetProcessDPIAware()  # tiles in real pixels
    for n, window in enumerate(tiles(count, user.GetSystemMetrics(0), user.GetSystemMetrics(1)), 1):
        subprocess.Popen([str(BIN / "sacred.exe"), "-showcase", "-showcase-window", window, "-showcase-speed", speed,
                          "-autopilot-seed", str(n), "-data", str(game), "-routes", str(REPO / "tests/playthrough"),
                          "-autopilot-out", str(REPO / f".local/showcase-{n}")], cwd=BIN)


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("name", nargs="?")
    p.add_argument("--shot", action="store_true")
    p.add_argument("--count", type=int, default=4)
    p.add_argument("--speed", default="4")
    p.add_argument("--card", default="")
    o = p.parse_args(argv)
    if not machine.WINDOWS:
        sys.exit("tools/try.py is for Windows: it starts .local/bin/sacred.exe")
    known = spots((REPO / "tools/try.txt").read_text(encoding="utf-8-sig"))
    name = o.name or choose(known)
    if name not in (*known, "koop", "alle", "zuschauen"):
        sys.exit(f"unknown: {name} (there are: {', '.join(known)}, koop, alle, zuschauen)")
    if not (BIN / "sacred.exe").is_file():
        sys.exit(f"{BIN / 'sacred.exe'} is missing, build first: tools/build.py")
    game = machine.game_folder()
    if name == "koop":
        coop(game)
    elif name == "zuschauen":
        watch(game, o.count, o.speed)
    else:
        for spot in known if name == "alle" else [name]:
            start_spot(spot, known[spot], game, o.shot, o.card)


if __name__ == "__main__":
    main()
