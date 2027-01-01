"""Autopilot without a window: plays the slice from program start in one run (docs/durchspielen.md). No window in front,
no sound, with a time limit from outside. Report, log and pictures are in --out (default .local/autopilot).

    uv run --no-project python -I tools/autopilot.py                     run with the built .local/bin/sacred.exe
    ... --build                  build first (the pre-push hook calls it so)
    ... --to 02_kapelle          stop after this section
    ... --seed 2                 another start value of the random numbers (the routes are written for 1)
    ... --class 2                another hero class (numbers as -class, routes from tests/playthrough/klasse2)
    ... --png <folder>           the pictures of the waypoints as PNG too
    ... --record <folder>        video of the run with sound (1920x1080, ffmpeg in the PATH) and a .txt with it
    ... --explore                exploration run with cheats (kill, speed 3x), no proof; drives
                                 tests/playthrough/erkundung too (with --class n: erkundung/klasse<n>)
    ... --if-data                without game data: skip quietly, exit 0. This is the pre-push gate: it stops after
                                 28_luft (about 10 min, 15 on a busy machine). The whole way takes longer and is
                                 opt-in: run without --if-data, or set SACRED_PLAY_ALL=1.
    ... --bin <folder>           folder of the program, for example a copy so that you can build meanwhile

Windows and macOS (tools/build-mac.sh, no --build there).
Exit 0: the run gets as far as noted (through, or to the line "gap" of the routes), else the exit code of the game.
"""
from __future__ import annotations

import argparse
import csv
import functools
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
import time
import zlib
from datetime import datetime, timedelta
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import machine
from machine import REPO, git

CHECK_S = 30  # between two looks at the time limit and the screen saver
# The git tree of the last passed run; tools/build.py notes it too after a full test run (tests/test_playthrough.cpp).
STAMP = REPO / ".local/autopilot-passed.txt"
# Where the pre-push gate (--if-data) stops. tools/build.py hands it to autopilot_playthrough, so that a passed full
# test run played the same way as the gate before it stands for it.
GATE_END = "28_luft"
# Files that go neither into sacred.exe nor into the routes: a passed run stays valid when only these changed.
UNRELATED = re.compile(r"^(docs|setup|launcher|master_server|\.github|\.githooks)/|\.md$|^tests/[^/]+\.(cpp|h)$|"
                       r"^progress/(verlauf\.csv|results\.json)$", re.I)
# What CMake globs or includes into sacred.exe, and the routes: a file there that git ignores still goes into the run.
SOURCES = ("app/", "cmake/", "engine/", "tests/", "third_party/")
# Read by sacred.exe and set by neither the gate nor tools/build.py, so they come from outside.
GAME_VARIABLES = ("SACRED_MENU_TEST", "SACRED_PERF_TEST")


class Awake:
    """Keeps screen saver and sleep away while the game runs.

    Windows hands out no Direct3D 9 device while the screen saver runs, not even for a run without a picture. Ending
    *.scr again and again is what works. Turning it off with SystemParametersInfo (not saved) fails in some
    environments (error 329, cause unknown), so nothing relies on it. A Mac would go to sleep during a long run.
    From re-nfsu tools/autopilot.py.
    """

    def __init__(self, pid: int):
        self.was_on = False
        if sys.platform == "win32":
            import winreg
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Control Panel\Desktop") as key:
                try:
                    self.was_on = winreg.QueryValueEx(key, "ScreenSaveActive")[0] == "1"
                except FileNotFoundError:
                    pass
        elif sys.platform == "darwin":
            subprocess.Popen(["caffeinate", "-dims", "-w", str(pid)])  # ends with the game
        self.keep()

    @staticmethod
    def _saver(on: bool) -> None:
        import ctypes
        ctypes.windll.user32.SystemParametersInfoW(0x11, int(on), None, 0)  # SPI_SETSCREENSAVEACTIVE

    @staticmethod
    def _programs() -> set[str]:
        out = subprocess.run(["tasklist", "/fo", "csv", "/nh"], capture_output=True, encoding="oem", errors="replace")
        return {row[0].lower() for row in csv.reader(out.stdout.splitlines()) if row}

    def keep(self) -> None:
        if sys.platform != "win32":
            return
        self._saver(False)
        for name in self._programs():
            if name.endswith(".scr"):
                subprocess.run(["taskkill", "/f", "/im", name], capture_output=True)

    def end(self) -> None:
        # If ffmpeg still runs, another run is recording and turns the screen saver on again itself.
        if sys.platform == "win32" and self.was_on and "ffmpeg.exe" not in self._programs():
            self._saver(True)


def play(command: list[str], folder: Path, limit_s: float) -> int | None:
    """Exit code of the game, None after the time limit."""
    if machine.WINDOWS:
        options = {**machine.hidden(), "creationflags": subprocess.BELOW_NORMAL_PRIORITY_CLASS}
    else:
        os.environ.setdefault("SDL_AUDIODRIVER", "dummy")
        options = {"preexec_fn": lambda: os.nice(10)}
    end = time.monotonic() + limit_s
    game = subprocess.Popen(command, cwd=folder, **options)
    awake = None
    try:
        awake = Awake(game.pid)
        while True:
            try:
                return game.wait(max(0.0, min(CHECK_S, end - time.monotonic())))
            except subprocess.TimeoutExpired:
                if time.monotonic() >= end:
                    return None
                awake.keep()
    finally:
        if game.poll() is None:
            game.kill()
            game.wait()
        if awake:
            awake.end()


def png(bmp: bytes) -> bytes:
    """An uncompressed 24 or 32 bit BMP, as the engine writes it, as PNG (standard library only)."""
    offset, = struct.unpack_from("<I", bmp, 10)
    width, height, _, bits, compression = struct.unpack_from("<iiHHI", bmp, 18)
    if bmp[:2] != b"BM" or bits not in (24, 32) or compression not in (0, 3) or width <= 0:
        raise ValueError(f"not an uncompressed 24 or 32 bit BMP ({width}x{height}, {bits} bit, {compression})")
    step, row = bits // 8, (width * bits + 31) // 32 * 4
    lines = []
    for y in range(abs(height)):
        start = offset + row * (abs(height) - 1 - y if height > 0 else y)  # positive height: bottom line first
        line = bmp[start:start + width * step]
        rgb = bytearray(width * 3)
        rgb[0::3], rgb[1::3], rgb[2::3] = line[2::step], line[1::step], line[0::step]
        lines.append(b"\0" + rgb)  # filter 0

    def chunk(kind: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    head = struct.pack(">IIBBBBB", width, abs(height), 8, 2, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) + chunk(b"IDAT", zlib.compress(b"".join(lines))) + chunk(
        b"IEND", b"")


def duration(seconds: float) -> str:
    """HH:MM:SS, str(timedelta) leaves out the leading zero of the hours."""
    return str(timedelta(seconds=int(seconds))).zfill(8)


def clean_tree() -> str:
    """The git tree of HEAD when the work tree holds exactly that: only a committed state can be noted as passed. Empty
    with uncommitted changes, with a file in SOURCES that git ignores (.gitignore, .git/info/exclude), with a tracked
    file git was told not to look at (update-index --assume-unchanged or --skip-worktree), and when git speaks about
    another work tree (GIT_DIR or GIT_WORK_TREE from outside)."""
    top = git("rev-parse", "--show-toplevel", repo=REPO)
    if not top or os.path.normcase(os.path.normpath(top)) != os.path.normcase(str(REPO)):
        return ""
    for line in git("status", "--porcelain", "--ignored=matching", repo=REPO).splitlines():
        if not line.startswith("!! ") or line[3:].strip('"').startswith(SOURCES):
            return ""
    if any(not line.startswith("H ") for line in git("ls-files", "-v", repo=REPO).splitlines()):
        return ""
    return git("rev-parse", "HEAD^{tree}", repo=REPO)


def changed_ns(path: Path) -> int:
    """When the file or folder was last written or had its times set, in ns from an epoch of its own (only to compare).
    Putting the old write time back (cp -p, mv from a backup, os.utime) moves it all the same: the POSIX ctime, on
    Windows the NTFS ChangeTime, which os.stat does not give."""
    if sys.platform != "win32":  # not machine.WINDOWS: the tests set that on every system
        return path.stat().st_ctime_ns
    import ctypes
    kernel, basic, invalid = _windows_files()
    info = basic()
    # FILE_READ_ATTRIBUTES, share everything, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS (folders too)
    handle = kernel.CreateFileW(str(path), 0x80, 7, None, 3, 0x02000000, None)
    if handle == invalid:
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        if not kernel.GetFileInformationByHandleEx(handle, 0, ctypes.byref(info), ctypes.sizeof(info)):
            raise ctypes.WinError(ctypes.get_last_error())
        return info.change * 100
    finally:
        kernel.CloseHandle(handle)


@functools.cache
def _windows_files():
    """kernel32 with the types changed_ns needs, FILE_BASIC_INFO and INVALID_HANDLE_VALUE, made once."""
    import ctypes
    from ctypes import wintypes

    class Basic(ctypes.Structure):  # FILE_BASIC_INFO
        _fields_ = [("creation", ctypes.c_longlong), ("access", ctypes.c_longlong), ("write", ctypes.c_longlong),
                    ("change", ctypes.c_longlong), ("attributes", wintypes.DWORD)]

    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateFileW.restype = wintypes.HANDLE
    kernel.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, wintypes.LPVOID, wintypes.DWORD,
                                   wintypes.DWORD, wintypes.HANDLE]
    kernel.GetFileInformationByHandleEx.argtypes = [wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD]
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    return kernel, Basic, wintypes.HANDLE(-1).value


def newest_write() -> int:
    """The last change (changed_ns) of a tracked file or of a folder above one. A file edited during a run and put back
    before its end, even with its old write time, or a file made and removed in a source folder leaves the git tree as
    it was, but moves this, so such a run is not noted as passed."""
    files = [REPO / name for name in git("ls-files", "-z", repo=REPO).split("\0") if name]
    newest = 0
    for path in {REPO, *files, *(folder for file in files for folder in file.parents if REPO in folder.parents)}:
        try:
            newest = max(newest, changed_ns(path))
        except OSError:  # deleted, then the tree is not clean anyway
            pass
    return newest


def inputs() -> str:
    """What the gate builds from or plays with besides the git tree, as one hash: this work tree, the CMake cache,
    compiler and fetched sources (anvil) of its build folder, the game data, sacred.ini beside the program and
    GAME_VARIABLES. A file counts with name, size and change time (changed_ns), so a copy, a reinstall or an update
    counts too. Empty without a build folder made for this work tree: one made for another builds that one's sources."""
    build = REPO / ".local/build"
    try:
        cache = (build / "CMakeCache.txt").read_text(encoding="utf-8", errors="replace")
        written = changed_ns(build / "CMakeCache.txt")  # an option set and set back during the run
    except OSError:
        return ""
    values = dict(re.findall(r"^(\w+):\w+=(.*?)\r?$", cache, re.M))  # CRLF on Windows
    if os.path.normcase(os.path.normpath(values.get("CMAKE_HOME_DIRECTORY", "-"))) != os.path.normcase(str(REPO)):
        return ""
    digest = hashlib.sha256(f"{REPO}\n{written}\n{cache}".encode())
    deep = [Path(values.get("FETCHCONTENT_SOURCE_DIR_ANVIL") or build / "_deps/anvil-src"), machine.game_folder()]
    shallow = [Path(values.get("CMAKE_GENERATOR_INSTANCE", "-")) / "VC/Auxiliary/Build"]  # the default tool versions
    for compiler in sorted(build.glob("CMakeFiles/*/CMakeCXXCompiler.cmake")):
        text = compiler.read_text(encoding="utf-8", errors="replace")
        digest.update(text.encode())
        shallow += [Path(found).parent for found in re.findall(r'^set\(CMAKE_CXX_COMPILER "(.+)"\)$', text, re.M)]
    for folder in deep + shallow:
        digest.update(listing(folder, folder in deep))
    ini = REPO / ".local/bin/sacred.ini"
    digest.update(ini.read_bytes() if ini.is_file() else b"no sacred.ini")
    digest.update(repr([os.environ.get(name) for name in GAME_VARIABLES]).encode())
    return digest.hexdigest()


def listing(folder: Path, deep: bool) -> bytes:
    """Name, size and change time of the folder and the files in it, with deep of all below it too (without .git)."""
    lines = [str(folder)]
    for top, folders, files in os.walk(folder):
        folders[:] = sorted(name for name in folders if name != ".git") if deep else []
        for path in [Path(top), *(Path(top, name) for name in sorted(files))]:
            try:
                lines.append(f"{path.relative_to(folder)} {path.stat().st_size} {changed_ns(path)}")
            except OSError:
                lines.append(f"{path.relative_to(folder)} gone")
    return "\n".join(lines).encode()


def note_passed(tree: str, key: str) -> None:
    """The pre-push gate (--if-data) skips this tree from now on, as long as its inputs() stay key."""
    STAMP.parent.mkdir(parents=True, exist_ok=True)
    STAMP.write_text(f"{tree}\n{key}\n", encoding="utf-8")


def passed_before(tree: str) -> bool:
    """A noted run stands for this tree: since then only UNRELATED files changed, and nothing else the gate reads."""
    try:
        noted, key = STAMP.read_text(encoding="utf-8-sig").split()
    except (OSError, ValueError):  # none, or from before the stamp held the inputs
        return False
    diff = subprocess.run(["git", "diff", "--name-only", noted, tree], cwd=REPO, capture_output=True, encoding="utf-8")
    return diff.returncode == 0 and unchanged(diff.stdout.splitlines()) and key == inputs()


def unchanged(changed: list[str]) -> bool:
    """None of the changed files can change what the run does."""
    return all(UNRELATED.search(name) for name in changed)


def explore_routes(routes: Path, out: Path, number: int) -> Path:
    """The routes of the proof run plus the sections it does not carry yet (tests/playthrough/erkundung, per class
    erkundung/klasse<n>): their names continue the count, in the exploration run they come after the others."""
    everything = out / "routes"
    sub = "" if number == 1 else f"klasse{number}"
    own = everything / sub
    own.mkdir(parents=True, exist_ok=True)
    for old in [*everything.glob("*.route"), *own.glob("*.route")]:
        old.unlink(missing_ok=True)
    for file in routes.glob("*.route"):
        shutil.copy2(file, everything)
    for folder in (routes / sub, routes / "erkundung" / sub):
        for file in folder.glob("*.route"):
            shutil.copy2(file, own)
    return everything


def options(argv: list[str] | None = None) -> argparse.Namespace:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter,
                                allow_abbrev=False)
    p.add_argument("--build", action="store_true")
    p.add_argument("--if-data", action="store_true")
    p.add_argument("--to", default="", metavar="SECTION")
    p.add_argument("--from", dest="start", default="", metavar="SECTION")
    p.add_argument("--out", type=Path, metavar="FOLDER")
    p.add_argument("--png", type=Path, metavar="FOLDER")
    p.add_argument("--timeout", type=int, default=10800, metavar="SECONDS")
    p.add_argument("--seed", type=int, default=1)
    p.add_argument("--class", dest="number", type=int, default=1)
    p.add_argument("--explore", action="store_true")
    p.add_argument("--record", type=Path, metavar="FOLDER")
    p.add_argument("--tempo", type=float, default=0)
    p.add_argument("--bin", type=Path, metavar="FOLDER")
    return p.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    o = options(argv)
    game = machine.game_folder()
    if not (game / "PAK/texture.pak").is_file():
        if o.if_data:
            print("autopilot: no game data, skipped")
            return 0
        sys.exit(f"no game data in {game}")
    # The same state does not run twice: a passed run with --build notes its git tree, the pre-push (--if-data) skips
    # it then, also when since then only files changed that go neither into sacred.exe nor into the routes (docs, setup,
    # launcher, master server, test cases, CI). With uncommitted changes it always runs.
    tree = clean_tree()
    gate = o.if_data and not o.to and not o.start and not os.environ.get("SACRED_PLAY_ALL")
    # The gate's own run, the one a stamp stands for.
    standard = gate and o.seed == 1 and o.number == 1 and not o.explore
    if standard and tree and passed_before(tree):
        print("autopilot: this state has passed already, skipped")
        return 0
    # Only a run with --build on a clean tree is noted, and only when it ends in the state it started from.
    written, key = (newest_write(), inputs()) if o.build and tree else (0, "")
    if o.build:
        machine.run(sys.executable, "-I", REPO / "tools/build.py", "--app-only", failure="build failed")

    out = (o.out or REPO / (".local/autopilot-explore" if o.explore else ".local/autopilot")).resolve()
    mac = sys.platform == "darwin" and not machine.WINDOWS  # the tests set WINDOWS on every system
    bin_ = o.bin.resolve() if o.bin else REPO / (".local/bin-mac" if mac else ".local/bin")
    program = bin_ / ("sacred.exe" if machine.WINDOWS else "sacred")
    if not program.is_file():
        sys.exit(f"{program} is missing, build first (docs/building.md)")
    os.environ["SACRED_BACKGROUND"] = "1"
    routes = REPO / "tests/playthrough"
    if o.explore:
        routes = explore_routes(routes, out, o.number)
    to = GATE_END if gate else o.to
    if to:
        os.environ["SACRED_PLAY_TO"] = to
    else:
        os.environ.pop("SACRED_PLAY_TO", None)
    command = [str(program), "-autopilot", "-data", str(game), "-routes", str(routes), "-autopilot-out", str(out)]
    if o.seed != 1:
        command += ["-autopilot-seed", str(o.seed)]
    if o.number != 1:
        command += ["-autopilot-class", str(o.number)]
    if o.explore:
        command += ["-cheat-kill", "-cheat-speed", "3"]
    if o.start:
        command += ["-autopilot-from", o.start]
    full = not (o.start or to or o.explore) and o.seed == 1 and o.number == 1
    length = REPO / ".local/autopilot-length.txt"
    limit, video, commit, rate = o.timeout, None, "", ""
    if o.record:
        # About one hour of video: tempo = length at 1x by 3600 s (one decimal), the last passed full run notes it.
        tempo = o.tempo
        if tempo < 1:
            if not length.is_file():
                sys.exit("autopilot: length unknown, first run without --record or give --tempo")
            tempo = max(1.0, round(float(length.read_text(encoding="utf-8-sig")) / 3600, 1))
        rate = f"{tempo:.1f}"
        commit = git("rev-parse", "--short", "HEAD")
        o.record.mkdir(parents=True, exist_ok=True)
        video = o.record.resolve() / f"{datetime.now():%Y%m%d}-re-sacredgold-{commit}.mp4"
        command += ["-showcase-record", str(video), "-showcase-speed", rate, "-showcase-nomusic"]
        limit = max(limit, 5400)

    begin = time.monotonic()
    code = play(command, bin_, limit)
    report = out / "autopilot.txt"
    lines = report.read_text(encoding="utf-8-sig", errors="replace").splitlines() if report.is_file() else []
    print(*lines, sep="\n")
    if o.png:
        o.png.mkdir(parents=True, exist_ok=True)
        for shot in sorted((out / "shots").glob("*.bmp")):
            (o.png / f"{shot.stem}.png").write_bytes(png(shot.read_bytes()))
    if code is None:
        sys.exit(f"autopilot: stopped after {limit} s")
    if video:
        if not video.is_file():
            sys.exit(f"autopilot: no video, see {bin_ / 'sacred.log'}")
        if code:  # a broken off run must not be named like a finished video
            video = video.replace(video.with_name(f"{video.stem}-abgebrochen.mp4"))
        seconds = float(subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0",
                                        str(video)], capture_output=True, encoding="utf-8", check=True).stdout)
        video.with_suffix(".txt").write_text("\n".join(
            [f"Commit: {commit}", f"Dauer: {duration(seconds)}, Tempo {rate}x",
             "Endpunkt und Hilfen (Bericht des Autopiloten):", *lines[-40:]]) + "\n", encoding="utf-8")
        print(f"autopilot: video {video}")
    print(f"autopilot: ended with code {machine.exit_code(code)} after {time.monotonic() - begin:.0f} s")
    own = routes_of(o.number)
    gap = any(re.search(r"^\s*gap\s", route.read_text(encoding="utf-8-sig", errors="replace"), re.M | re.I)
              for route in own.glob("*.route"))
    if code == 0 or (gap and code == 3):
        if o.build and (full or standard) and tree and key and written == newest_write() and key == inputs():
            note_passed(tree, key)
        if full and not video:
            log = out / "sacred.log"
            found = re.findall(r"(\d+) s Video in 1x", log.read_text(encoding="utf-8", errors="replace")) if log.is_file() \
                else []
            if found:
                length.write_text(found[-1] + "\n", encoding="utf-8")
        return 0
    return machine.exit_code(code) or 1


def routes_of(number: int) -> Path:
    return REPO / "tests/playthrough" / ("" if number == 1 else f"klasse{number}")


if __name__ == "__main__":
    sys.exit(main())
