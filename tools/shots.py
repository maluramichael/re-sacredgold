"""Takes the gallery pictures of the README and writes the gallery.

    uv run --no-project --with pillow python -I tools/shots.py [--only a,b] [--copy <folder>]   needs the game data
    uv run --no-project python -I tools/shots.py --check        gallery fits docs/images/shots.txt, all pictures there
    uv run --no-project python -I tools/shots.py --readme       writes only the gallery, takes no pictures

Template: re-playbook/templates/tools/shots.py (handbook 21). docs/images/shots.txt, one line each:
    name | caption (English) | arguments of the engine | remark (optional)
    menu   | Main menu               | -preview menu -shot-at 4
Own to re-sacredgold: in the arguments {shot} is the picture file (the line takes it itself, with "shot {shot}" in its
-script) and {repo} the repository; the arguments "-" mean that the call is not known, the picture is kept as it is;
lines below "# not in the README" are checked and taken but not shown in the gallery.
Every picture: engine in background mode (no window, no focus, no sound), fixed size, from its own frame buffer, saved
as docs/images/<name>.jpg. The engine must be deterministic then: the same scene gives the same picture.
The gallery stands between <!-- gallery:start --> and <!-- gallery:end --> in the README, two columns.
"""
import argparse
import html
import os
import re
import shlex
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent

# Project
EXE = {"win32": ".local/bin/sacred.exe", "darwin": ".local/bin-mac/sacred"}  # below the repo, by sys.platform
BACKGROUND_ENV = "SACRED_BACKGROUND"  # background mode (handbook 18)
FIXED = ["-res", "1280x720", "-mute"]  # for every picture
DATA = "-data"  # switch of the game folder
SHOT = "-shot"  # switch of the picture file (BMP)
LIMIT_S = 120  # per picture
WIDTH = 1280  # of the JPEG files
PIXEL = False  # pixel art: nearest neighbour

IMAGES = REPO / "docs/images"
README = REPO / "README.md"
BLOCK = re.compile(r"<!-- gallery:start -->.*?<!-- gallery:end -->", re.S)
HIDDEN = "# not in the README"


def read_list(text: str) -> list[tuple[str, str, list[str]]]:
    shots = []
    for line in text.splitlines():
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        name, caption, args = (part.strip() for part in (line + "||").split("|")[:3])
        if not re.fullmatch(r"[a-z0-9-]+", name):
            raise SystemExit(f"shots.txt: name '{name}' may only have a-z, 0-9 and -")
        shots.append((name, caption, [] if args == "-" else shlex.split(args)))
    return shots


def gallery(shots) -> str:
    """HTML: a Markdown table always has a header row, GitHub shows it as an empty line above the pictures."""
    rows = ["<table>"]
    for i in range(0, len(shots), 2):
        rows.append("<tr>")
        for name, caption, _ in shots[i:i + 2]:
            text = html.escape(caption, quote=True)
            rows.append(f'<td width="50%"><img src="docs/images/{name}.jpg" alt="{text}"><br>{text}</td>')
        rows.append("</tr>")
    return "\n".join([*rows, "</table>"])


def shown(text: str):
    """The pictures of the README: the lines above HIDDEN."""
    return read_list(text.split(HIDDEN)[0])


def with_gallery(text: str, shots) -> str:
    block = f"<!-- gallery:start -->\n{gallery(shots)}\n<!-- gallery:end -->"
    if BLOCK.search(text):
        return BLOCK.sub(lambda _: block, text)
    return f"{text.rstrip()}\n\n## Screenshots\n\n{block}\n"


def write_readme(shots) -> None:
    README.write_bytes(with_gallery(README.read_text(encoding="utf-8"), shots).encode())


def check(shots, visible) -> int:
    bad = [f"missing: docs/images/{name}.jpg" for name, _, _ in shots if not (IMAGES / f"{name}.jpg").is_file()]
    text = README.read_text(encoding="utf-8")
    if with_gallery(text, visible) != text:
        bad.append("the gallery in README.md does not fit docs/images/shots.txt: tools/shots.py --readme")
    print("\n".join(bad) if bad else f"gallery fits ({len(shots)} pictures)")
    return 1 if bad else 0


def game_folder() -> Path:
    # In a worktree the game data lie in the main work tree.
    git = subprocess.run(["git", "-C", str(REPO), "rev-parse", "--path-format=absolute", "--git-common-dir"],
                         capture_output=True, text=True, check=True)
    return Path(git.stdout.strip()).parent / ".local/game"


def take(shots, copy: Path | None) -> list[str]:
    from PIL import Image
    if sys.platform not in EXE:
        raise SystemExit(f"no engine for {sys.platform} in EXE")
    exe, data = REPO / EXE[sys.platform], Path(os.environ.get("GAME_DIR") or game_folder())
    for path in (exe, data):
        if not path.exists():
            raise SystemExit(f"not there: {path}")
    stamp, failed = time.strftime("%Y%m%d-%H%M%S"), []
    # The raw pictures stay as evidence, nobody deletes them.
    keep = Path.home() / ".claude/screenshots" / REPO.name / "gallery" / stamp
    keep.mkdir(parents=True, exist_ok=True)
    for name, _, args in shots:
        if not args:
            print(f"{name}: kept, its call is not known")
            continue
        raw = keep / f"{name}.bmp"
        line = [a.replace("{shot}", raw.as_posix()).replace("{repo}", REPO.as_posix()) for a in args]
        tail = [] if any("{shot}" in a for a in args) else [SHOT, str(raw)]
        fixed = ["-mute"] if "-res" in args else FIXED  # a line's own size wins
        try:
            code = subprocess.run([str(exe), DATA, str(data), *fixed, *line, *tail], cwd=exe.parent,
                                  env={**os.environ, BACKGROUND_ENV: "1"}, timeout=LIMIT_S,
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode
        except subprocess.TimeoutExpired:
            code = f"stopped after {LIMIT_S} s"
        if not raw.is_file():
            print(f"{name}: no picture ({code})")
            failed.append(name)
            continue
        with Image.open(raw) as source:
            size = (WIDTH, round(source.height * WIDTH / source.width))
            small = source.convert("RGB").resize(size, Image.NEAREST if PIXEL else Image.LANCZOS)
        small.save(IMAGES / f"{name}.jpg", quality=88)
        if copy:
            copy.mkdir(parents=True, exist_ok=True)
            small.save(copy / f"{stamp}-{name}.jpg", quality=88)
        print(f"{name}: docs/images/{name}.jpg")
    return failed


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--readme", action="store_true")
    parser.add_argument("--only", default="")
    parser.add_argument("--copy", type=Path)
    options = parser.parse_args()
    text = (IMAGES / "shots.txt").read_text(encoding="utf-8")
    shots, visible = read_list(text), shown(text)
    if options.check:
        return check(shots, visible)
    failed = []
    if not options.readme:
        only = [n for n in options.only.split(",") if n]
        unknown = set(only) - {name for name, _, _ in shots}
        if unknown:
            raise SystemExit(f"not in shots.txt: {', '.join(sorted(unknown))}")
        failed = take([s for s in shots if not only or s[0] in only], options.copy)
    write_readme(visible)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
