"""Release: puts the tag v<version> on the current state of master and pushes it (all push addresses of origin).

    uv run --no-project python -I tools/release.py --version 0.3.0 [--dry-run]

.github/workflows/build.yml does the rest: it builds the setup from exactly this state and makes the GitHub release.
Its text is the warning box of README.md and below it tools/release-notes.md (English); the workflow gets it with
--notes <file>, which only writes the text. --dry-run prints it.
Refuses a dirty work tree, a commit that is not origin/master, a tag that exists and a docs/testing.md that does not
name the version. Expects origin with all push addresses (handbook 15).
"""
from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import machine
from machine import REPO, git, run


def github_repo(urls: str) -> str:
    """"owner/name" of the first GitHub address, "" without one."""
    for url in urls.splitlines():
        if found := re.search(r"github\.com[:/](.+?)(\.git)?$", url, re.I):
            return found[1]
    return ""


def warning_box(readme: str, repo: str) -> str:
    """The "> [!WARNING]" block of the README, its relative links made absolute: a release page has no files beside it."""
    found = re.search(r"^> \[!WARNING\]\n(?:>.*(?:\n|\Z))+", readme, re.M)
    if not found:
        sys.exit("README.md has no warning box (> [!WARNING])")
    return re.sub(r"\]\((?![a-z]+:)(#?)", lambda m: f"](https://github.com/{repo}/blob/master/{'README.md#' if m[1] else ''}",
                  found[0]).rstrip()


def release_text(repo: str, root: Path = REPO) -> str:
    box = warning_box((root / "README.md").read_text(encoding="utf-8"), repo)
    return f"{box}\n\n{(root / 'tools/release-notes.md').read_text(encoding='utf-8')}"


def check_testing_guide(version: str, root: Path = REPO) -> None:
    text = (root / "docs/testing.md").read_text(encoding="utf-8")
    if not re.search(rf"(?<![\d.]){re.escape(version)}(?!\.?\d)", text):
        sys.exit(f"docs/testing.md does not name {version}: update how far you can play there and in the box of README.md")


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--version", required=True)
    p.add_argument("--dry-run", action="store_true")
    p.add_argument("--notes", type=Path, metavar="FILE", help="only write the text of the release to FILE")
    o = p.parse_args(argv)
    tag = f"v{o.version}"
    if not re.fullmatch(r"\d+\.\d+\.\d+", o.version):
        sys.exit("give a version like 0.3.0")
    repo = github_repo(git("remote", "get-url", "--push", "--all", "origin"))
    if not repo:
        sys.exit("origin has no GitHub push address (handbook 15)")
    text = release_text(repo)
    if o.notes:
        o.notes.write_text(text, encoding="utf-8")
        return
    if git("status", "--porcelain", "--untracked-files=no"):
        sys.exit("work tree not clean: commit first")
    run("git", "fetch", "-q", "origin")
    if git("rev-parse", "HEAD") != git("rev-parse", "origin/master"):
        sys.exit("HEAD is not origin/master: push or pull first")
    if git("tag", "-l", tag):
        sys.exit(f"tag {tag} exists")
    check_testing_guide(o.version)
    if o.dry_run:
        print(f"dry run: would put {tag} on {git('rev-parse', '--short', 'HEAD')} and push it to origin ({repo}), with this text:\n")
        print(text)
        return
    run("git", "tag", "-a", tag, "-m", f"{machine.main_worktree().name} {o.version}")
    run("git", "push", "origin", tag, failure=f"tag {tag} not pushed")
    print(f"pushed {tag}; GitHub now builds the setup and makes the release:")
    print(f"  gh run list -R {repo} --workflow build.yml --limit 1")
    print(f"  https://github.com/{repo}/releases/tag/{tag}")


if __name__ == "__main__":
    main()
