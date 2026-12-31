"""Refuses content of the original program in this repository: inline assembly (machine code copied from the exe),
a tool or the setup that writes a file named like one of the original, and pictures that are not our own artwork.
Player report "report_no_original_content" (re-playbook, chapter "Player reports").

    uv run --no-project python -I tools/check_original_content.py
"""
import re
import subprocess
import sys
from pathlib import Path, PurePosixPath

sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_files import COMMENT, SOURCE

REPO = Path(__file__).resolve().parent.parent
# Made by hand or generated for this project (mods-example: tools/mods/make_example_sky.py). docs/images holds the banner
# and pictures of our engine.
OWN_ARTWORK = {
    "app/sacred.ico",
    "launcher/art/icon.png",
    "launcher/art/lettering.png",
    "launcher/art/spine.png",
    "launcher/art/title.png",
    "mods-example/beispiel/textures/UI_MAIN_SKY.png",
}
PICTURES = {".png", ".jpg", ".jpeg", ".ico", ".bmp", ".gif", ".tga", ".dds"}
ASSEMBLY = re.compile(rb"\b__asm(?:__)?\b|\b_asm\b|\basm\s*(?:volatile\s*)?[({]")
# Our engine is sacred.exe, the original Sacred.exe. Settings.cfg is the player's settings, not a file of the game.
ORIGINAL_NAME = re.compile(rb"Sacred\.exe|(?i:gameserver\.exe|tincat2\.dll|global\.res|balance\.bin|world2?\.bin|"
                           rb"[\w%]+\.(?:pak|wldx|keyx))\b")
# ponytail: a write call and the name on one line; a name built in another line is not seen.
WRITE = re.compile(rb"""open\([^)]*\)?[^)]*,\s*["'][wax]b?\+?["']|\bwrite_(?:text|bytes|file)|\bshutil\.(?:copy|move)"""
                   rb"""|\b(?:CopyFile|MoveFile)\w*\(|\bofstream\b|fopen\w*\([^;]*,\s*L?"[wa]|GENERIC_WRITE""")


def problem(path: str, data: bytes) -> str:
    """What is wrong with a tracked file, "" when nothing is."""
    if path.startswith("third_party/"):
        return ""
    p = PurePosixPath(path)
    suffix = p.suffix.lower()
    if suffix in PICTURES:
        ours = path in OWN_ARTWORK or path.startswith("docs/")
        return "" if ours else "a picture that is not listed as own artwork"
    if suffix in SOURCE | {".asm", ".s"} and ASSEMBLY.search(COMMENT.sub(b"", data)):
        return "inline assembly"
    if path.startswith(("setup/", "tools/")) and not p.name.startswith("test_"):
        for line in data.splitlines():
            if WRITE.search(line) and (found := ORIGINAL_NAME.search(line)):
                return f"writes a file named like one of the original ({found[0].decode()})"
    return ""


def main() -> int:
    listed = subprocess.run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"], cwd=REPO,
                            capture_output=True, check=True).stdout.decode()
    bad = 0
    for path in filter(None, listed.split("\0")):
        file = REPO / path
        if file.is_file() and (reason := problem(path, file.read_bytes())):
            print(f"{path}: {reason}")
            bad += 1
    print(f"original content: {bad} files refused")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
