"""Plays an input script offscreen in time lapse (commands: head of engine/flow/script.h), for example to reach a state,
save it (save N) and load it directly later (--load N). No window in front, no sound. Pictures and saves go below .local
(shots/, bin/save/).

    uv run --no-project python -I tools/play.py tools/play/kapelle.txt
    uv run --no-project python -I tools/play.py tools/play/kampf.txt --load 6 [--turbo 16] [--extra -tp 3234,2530]

--extra takes everything after it, so it comes last.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import machine
from machine import REPO


def main(argv: list[str] | None = None) -> int:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter,
                                allow_abbrev=False)
    p.add_argument("script", type=Path)
    p.add_argument("--load", type=int, default=-1, metavar="SLOT")
    p.add_argument("--turbo", type=int, default=16)
    p.add_argument("--timeout", type=int, default=600, metavar="SECONDS")
    p.add_argument("--extra", nargs=argparse.REMAINDER, default=[], help="more switches of the engine")
    o = p.parse_args(argv)
    if not o.script.is_file():
        sys.exit(f"no script {o.script}")
    bin_ = REPO / (".local/bin-mac" if sys.platform == "darwin" else ".local/bin")
    program = bin_ / ("sacred.exe" if machine.WINDOWS else "sacred")
    if not program.is_file():
        sys.exit(f"{program} is missing, build first (docs/building.md)")
    (REPO / ".local/shots").mkdir(parents=True, exist_ok=True)
    os.environ["SACRED_BACKGROUND"] = "1"
    command = [str(program), "-data", str(machine.game_folder()), "-mute", "-res", "1024x768", "-original", "-skipintro",
               "-ini", "../shots/play.ini", "-turbo", str(o.turbo), "-script", f"@{o.script.resolve()}"]
    if o.load >= 0:
        command += ["-load", str(o.load)]
    begin = time.monotonic()
    try:
        code = subprocess.run([*command, *o.extra], cwd=bin_, timeout=o.timeout, **machine.hidden()).returncode
    except subprocess.TimeoutExpired:
        sys.exit(f"stopped after {o.timeout} s (does the script wait for something that never comes?)")
    print(f"ended with code {machine.exit_code(code)} after {time.monotonic() - begin:.0f} s")
    return machine.exit_code(code)


if __name__ == "__main__":
    sys.exit(main())
