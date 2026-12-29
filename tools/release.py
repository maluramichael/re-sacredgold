"""Release: puts the tag v<version> on the current state of master and pushes it (all push addresses of origin).

    uv run --no-project python -I tools/release.py --version 0.3.0 [--dry-run]

.github/workflows/build.yml does the rest: it builds the setup from exactly this state and makes the GitHub release,
with tools/release-notes.md (English) as its text, else GitHub writes it from the commits.
Refuses a dirty work tree, a commit that is not origin/master and a tag that exists. Expects origin with all push
addresses (handbook 15).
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


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--version", required=True)
    p.add_argument("--dry-run", action="store_true")
    o = p.parse_args(argv)
    tag = f"v{o.version}"
    if not re.fullmatch(r"\d+\.\d+\.\d+", o.version):
        sys.exit("give a version like 0.3.0")
    if git("status", "--porcelain", "--untracked-files=no"):
        sys.exit("work tree not clean: commit first")
    run("git", "fetch", "-q", "origin")
    if git("rev-parse", "HEAD") != git("rev-parse", "origin/master"):
        sys.exit("HEAD is not origin/master: push or pull first")
    if git("tag", "-l", tag):
        sys.exit(f"tag {tag} exists")
    repo = github_repo(git("remote", "get-url", "--push", "--all", "origin"))
    if not repo:
        sys.exit("origin has no GitHub push address (handbook 15)")
    if o.dry_run:
        print(f"dry run: would put {tag} on {git('rev-parse', '--short', 'HEAD')} and push it to origin ({repo})")
        return
    run("git", "tag", "-a", tag, "-m", f"{machine.main_worktree().name} {o.version}")
    run("git", "push", "origin", tag, failure=f"tag {tag} not pushed")
    print(f"pushed {tag}; GitHub now builds the setup and makes the release:")
    print(f"  gh run list -R {repo} --workflow build.yml --limit 1")
    print(f"  https://github.com/{repo}/releases/tag/{tag}")


if __name__ == "__main__":
    main()
