"""Builds sacred.exe, sacred_test.exe, setup, launcher and master server (Release, Win32, v141_xp) to .local/bin and
runs the tests.

    uv run --no-project python -I tools/build.py [--no-test] [--app-only] [--game <folder>] [--version 0.1.0]

--version sets the version number in the setup (docs/installer.md), without it the last one stays. --app-only builds
only sacred.exe and runs no tests (tools/autopilot.py --build needs nothing else).
Windows only, needs Visual Studio 2022 with "MSVC v141 x86/x64 (14.16)" and "C++ Windows XP Support for VS 2017 (v141)".
macOS: tools/build-mac.sh.
"""
from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import autopilot
import check_names
import machine
from machine import REPO, run

LOCK = "Global\\re-sacredgold-build"  # one build with its tests at a time, over all work trees; tools/check.py too
EXES = ("app/Release/sacred.exe", "tests/Release/sacred_test.exe", "setup/Release/re-sacredgold-setup.exe",
        "launcher/Release/re-sacredgold-launcher.exe", "master_server/Release/re-sacredgold-master.exe")


def build(o: argparse.Namespace) -> None:
    folder, bin_ = REPO / ".local/build", REPO / ".local/bin"
    if not (folder / "CMakeCache.txt").is_file():
        run("cmake", "-S", REPO, "-B", folder, "-G", "Visual Studio 17 2022", "-A", "Win32", "-T", "v141_xp",
            failure="CMake configuration failed")
    if o.version and subprocess.run(["cmake", "-S", str(REPO), "-B", str(folder), f"-DSACRED_VERSION={o.version}"],
                                    stdout=subprocess.DEVNULL).returncode:
        sys.exit("CMake configuration failed")
    target = ["--target", "sacred"] if o.app_only else []
    run("cmake", "--build", folder, "--config", "Release", *target, "--", "/m:4", "/nologo", "/v:minimal",
        "/p:XPDeprecationWarning=false", failure="build failed")

    bin_.mkdir(parents=True, exist_ok=True)
    exes = EXES[:1] if o.app_only else EXES
    for exe in exes:
        try:
            shutil.copy2(folder / exe, bin_)
        except PermissionError:  # running, for example through the link of tools/desktop_link.py
            sys.exit(f"{Path(exe).name} is running and locked: close launcher and game, then build again")
    print(f"built: {', '.join(str(bin_ / Path(exe).name) for exe in exes)}")


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--no-test", action="store_true")
    p.add_argument("--app-only", action="store_true")
    p.add_argument("--game", type=Path, metavar="FOLDER")
    p.add_argument("--version")
    o = p.parse_args(argv)
    if not machine.WINDOWS:
        sys.exit("tools/build.py builds for Windows and runs there, on macOS use tools/build-mac.sh")
    machine.below_normal()
    game = o.game.resolve() if o.game else machine.game_folder()
    # No time limit: a build that waits is better than one that gives up in the pre-push hook.
    with machine.mutex((LOCK,), 1 << 30, f"build lock {LOCK} still taken"):
        check_names.main()  # the same type name in two modules breaks the One Definition Rule silently
        tree, written, key = autopilot.clean_tree(), autopilot.newest_write(), autopilot.inputs()
        build(o)
        if not (o.no_test or o.app_only):
            os.environ["SACRED_BACKGROUND"] = "1"  # engine/core/background.h: minimised, no focus, no sound
            # autopilot_playthrough alone takes over an hour, the default limit of a case is 30 minutes.
            os.environ.setdefault("SACRED_TEST_TIMEOUT_S", "12000")
            play_to_gate_end()
            run(bin_test(), game, failure="sacred_test failed")
            note_playthrough(tree, written, key, game)


def note_playthrough(tree: str, written: int, key: str, game: Path) -> None:
    """A passed full run holds autopilot_playthrough (tests/test_playthrough.cpp), the same run as the pre-push gate of
    tools/autopilot.py --if-data: the same sacred.exe, routes, game folder, seed and end. The gate then skips this tree
    instead of playing it again for about nine minutes. tree, written and key are taken before the build."""
    if not tree or not key or tree != autopilot.clean_tree() or written != autopilot.newest_write() or \
            key != autopilot.inputs() or \
            game != machine.game_folder() or \
            os.environ.get("SACRED_PLAY_TO", autopilot.GATE_END) != autopilot.GATE_END:
        return
    if playthrough_passed(bin_test().with_name("test-results.json")):
        autopilot.note_passed(tree, key)


def play_to_gate_end() -> None:
    """autopilot_playthrough stops where the gate does (autopilot.GATE_END), also when the gate moves on and the default
    of the case does not. SACRED_PLAY_ALL and an end of your own still win, note_playthrough skips the latter."""
    if not os.environ.get("SACRED_PLAY_ALL"):
        os.environ.setdefault("SACRED_PLAY_TO", autopilot.GATE_END)


def playthrough_passed(results: Path) -> bool:
    """The run wrote these results without failures, and autopilot_playthrough ran and passed (not skipped)."""
    try:
        found = json.loads(results.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return False
    return found.get("failures") == 0 and found.get("cases", {}).get("autopilot_playthrough") is True


def bin_test() -> Path:
    return REPO / ".local/bin/sacred_test.exe"


if __name__ == "__main__":
    main()
