"""Counts the fights recorded by the hook's "fight" command (tools/oracle/scenarios/s9-kampf.txt, docs/slice.md).

    uv run --no-project python -I tools/oracle/fight_count.py <recording>/s9-kampf.txt [<another recording> ...]

Prints per level of the foe: hits and misses of both sides, damage per hit, blows, seconds and drops per kill, each mean
with its 99 % confidence range (Wilson for shares, normal for means). The seconds between two blows are those of two on the
same foe, one after the other and up to 2 s apart (longer is a walk after a foe that ran away). The seconds of a kill are
the waits before every blow on that foe but the first, "in the chain" only those between two such blows. A drop is an
item that was not on the ground before the kill.
"""
from __future__ import annotations

import collections
import math
import sys
from dataclasses import dataclass, field
from pathlib import Path

Z99 = 2.5758


@dataclass
class Count:
    blows: list[int] = field(default_factory=list)  # damage per blow of the hero, 0 for a miss
    taken: list[int] = field(default_factory=list)  # the same for the foe's blows on the hero
    per_kill: list[int] = field(default_factory=list)
    seconds: list[float] = field(default_factory=list)
    chained: list[float] = field(default_factory=list)  # the same without the ways and the changes between foes
    gaps: list[float] = field(default_factory=list)  # seconds between two blows of the hero on the same foe
    drops: list[int] = field(default_factory=list)
    types: collections.Counter = field(default_factory=collections.Counter)

    def add(self, other: Count) -> None:
        for name in ("blows", "taken", "per_kill", "seconds", "chained", "gaps", "drops"):
            getattr(self, name).extend(getattr(other, name))
        self.types.update(other.types)


def fields(words: list[str]) -> dict[str, str]:
    return dict(w.split("=", 1) for w in words if "=" in w)


def read(path: Path) -> dict[int, Count]:
    """Counts per level of the foe. A foe the hero has not killed counts only with the blows."""
    counts: dict[int, Count] = collections.defaultdict(Count)
    level: dict[str, int] = {}
    struck: dict[str, list[tuple[float, bool]]] = {}  # per foe the wait before each blow but the first; in the chain?
    last = ("", 0.0)  # foe and time of the hero's last blow
    open_blows: list[tuple[dict[str, str], float]] = []
    dead: list[str] = []
    ground: set[str] = set()
    items: dict[str, str] = {}
    for line in path.read_text().splitlines():
        words = line.split()
        f = fields(words)
        if words[0] == "blow":
            open_blows.append((f, float(words[1]) / 1000))
        elif words[0] == "foe":
            level[f["id"]] = int(f["level"])
            for blow, at in open_blows:  # the level is in the line after the blow
                by_hero = blow["from"] == "1"
                count = counts[level[f["id"]]]
                damage = int(blow["damage"])
                (count.blows if by_hero else count.taken).append(damage)
                if by_hero:
                    if f["id"] in struck:
                        wait = at - last[1]
                        chained = f["id"] == last[0] and wait <= 2
                        struck[f["id"]].append((wait, chained))
                        if chained:
                            count.gaps.append(wait)
                    else:
                        struck[f["id"]] = []
                    last = (f["id"], at)
                    if damage >= int(blow["hp"]):
                        dead.append(f["id"])
            open_blows.clear()
        elif words[0] == "ground":
            items = {}
        elif words[0] == "item":
            items[f["id"]] = f"{f['kind']} {f['type']}"
        elif words[0] == "end":
            new = {k: v for k, v in items.items() if k not in ground}
            ground |= set(items)
            for i, foe in enumerate(dead):  # one foe dies between two looks at the ground
                count, waits = counts[level[foe]], struck.pop(foe)  # the game gives the number to a new one
                count.per_kill.append(len(waits) + 1)
                count.seconds.append(sum(wait for wait, _ in waits))
                count.chained.append(sum(wait for wait, chained in waits if chained))
                count.drops.append(len(new) if i == 0 else 0)
                count.types.update(new.values() if i == 0 else ())
            dead.clear()
    return counts


def share(hits: int, n: int) -> str:
    p, z2 = hits / n, Z99 * Z99
    mid = (p + z2 / (2 * n)) / (1 + z2 / n)
    half = Z99 * math.sqrt(p * (1 - p) / n + z2 / (4 * n * n)) / (1 + z2 / n)
    return f"{hits} of {n} = {100 * p:.1f} % ({100 * (mid - half):.1f} to {100 * (mid + half):.1f})"


def mean(values: list) -> str:
    n = len(values)
    if n < 2:
        return f"n = {n}"
    m = sum(values) / n
    half = Z99 * math.sqrt(sum((v - m) ** 2 for v in values) / (n - 1) / n)
    return f"{m:.3f} ({m - half:.3f} to {m + half:.3f}), smallest {min(values):.4g}, largest {max(values):.4g}, n = {n}"


def show(title: str, c: Count) -> None:
    print(f"## {title}: {len(c.per_kill)} kills")
    for who, blows in (("hero on foe", c.blows), ("foe on hero", c.taken)):
        hits = [d for d in blows if d]
        if blows:
            print(f"{who}, hits: {share(len(hits), len(blows))}")
            print(f"{who}, damage per hit: {mean(hits)}")
    print(f"blows per kill: {mean(c.per_kill)}")
    print(f"seconds per kill: {mean(c.seconds)}")
    print(f"seconds per kill, in the chain: {mean(c.chained)}")
    print(f"seconds between two blows: {mean(c.gaps)}")
    print(f"drops per kill: {mean(c.drops)}")
    print(f"kills with a drop: {share(sum(d > 0 for d in c.drops), len(c.drops))}" if c.drops else "no kill")
    print("dropped:", ", ".join(f"{n} x {t}" for t, n in sorted(c.types.items())), "\n")


def main() -> None:
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    levels: dict[int, Count] = collections.defaultdict(Count)
    for name in sys.argv[1:]:
        for level, count in read(Path(name)).items():
            levels[level].add(count)
    total = Count()
    for level, count in sorted(levels.items()):
        show(f"foe of level {level}", count)
        total.add(count)
    show("all", total)


if __name__ == "__main__":
    main()
