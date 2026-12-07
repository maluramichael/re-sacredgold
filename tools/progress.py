"""Fortschritt der Engine messen und festhalten.

Grundlage ist der letzte volle Lauf von sacred_test (.local/bin/test-results.json: Ergebnis je Fall und
Fortschrittszahlen) und die Liste der Spielfunktionen progress/features.txt (je Funktion die Testfälle, die sie
nachweisen). Eine Funktion zählt nur, wenn alle ihre Fälle bestanden haben.

Schreibt:
- progress/verlauf.csv: eine Zeile je geänderten Stand (Zeit, Commit, Zahlen, Quelle gemessen/rekonstruiert)
- docs/progress.svg: Kurve über die Zeit
- docs/progress.md: Tabelle je Bereich
- README.md: Block zwischen <!-- status:start --> und <!-- status:end -->

Aufruf:
  uv run --no-project python -I tools/progress.py            Zahlen aus test-results.json übernehmen
  uv run --no-project python -I tools/progress.py --run      vorher sacred_test im Hintergrundmodus laufen lassen
  uv run --no-project python -I tools/progress.py --backfill frühere Stände aus der Git-History rekonstruieren
"""

from __future__ import annotations

import argparse
import csv
import io
import json
import os
import re
import subprocess
import sys
from datetime import datetime
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
FEATURES = REPO / "progress" / "features.txt"
HISTORY = REPO / "progress" / "verlauf.csv"
RESULTS = REPO / ".local" / "bin" / "test-results.json"
HEADER = ["zeit", "commit", "funktionen", "funktionen_gesamt", "skript", "skript_gesamt", "quelle"]
# Schlüssel der Fortschrittszahl (tests: progress("script_host", ...)) für die Skript-Datensätze, die der Host ausführt.
SCRIPT_KEY = "script_host"
# Alle Datensätze aller 20 Skriptbäume (docs/module-script.md, test script_parse_all).
SCRIPT_TOTAL = 2203278


def parse_features(text: str) -> list[tuple[str, str, list[str]]]:
    out = []
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        area, name, tests = (p.strip() for p in line.split("|"))
        out.append((area, name, [] if tests == "-" else [t.strip() for t in tests.split(",")]))
    return out


def git(*args: str) -> str:
    return subprocess.run(["git", *args], cwd=REPO, capture_output=True, text=True, encoding="utf-8").stdout


def load_history() -> list[dict]:
    if not HISTORY.exists():
        return []
    with HISTORY.open(encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def save_history(rows: list[dict]) -> None:
    HISTORY.parent.mkdir(exist_ok=True)
    rows.sort(key=lambda r: r["zeit"])
    buf = io.StringIO()
    w = csv.DictWriter(buf, fieldnames=HEADER, lineterminator="\n")
    w.writeheader()
    w.writerows(rows)
    HISTORY.write_text(buf.getvalue(), encoding="utf-8", newline="\n")


def run_tests() -> None:
    exe = REPO / ".local" / "bin" / "sacred_test.exe"
    env = dict(os.environ, SACRED_BACKGROUND="1")
    r = subprocess.run([str(exe), str(REPO / ".local" / "game")], cwd=REPO, env=env, capture_output=True, text=True,
                       encoding="utf-8", errors="replace")
    print(r.stdout.strip().splitlines()[-2] if r.stdout.strip() else "sacred_test ohne Ausgabe")


def measure(features, results: dict) -> dict:
    cases = results.get("cases", {})
    areas: dict[str, list] = {}
    for area, name, tests in features:
        done = bool(tests) and all(cases.get(t) is True for t in tests)
        areas.setdefault(area, []).append((name, done, tests))
    prog = results.get("progress", {})
    script = prog.get(SCRIPT_KEY, [0, SCRIPT_TOTAL])
    types = prog.get("script_types", [0, 113])
    return {"areas": areas, "script": script, "types": types, "autopilot": prog.get("autopilot_step")}


def svg(rows: list[dict]) -> str:
    """Anteil erledigter Funktionen und ausgeführter Skript-Datensätze über die Zeit, y-Achse 0 bis 100 %."""
    w, h, l, r, t, u = 720, 260, 44, 16, 16, 30
    ts = [datetime.fromisoformat(x["zeit"]).timestamp() for x in rows]
    t0, t1 = ts[0], max(ts[-1], ts[0] + 1)
    px = lambda s: l + (s - t0) / (t1 - t0) * (w - l - r)
    py = lambda p: t + (100 - p) / 100 * (h - t - u)

    def line(key: str, total: str, color: str, measured_only: bool = False) -> str:
        # Skriptzahlen gibt es erst seit dem Messfall progress_script_host: frühere Stände (0) nicht zeichnen.
        sel = [(s, x) for s, x in zip(ts, rows) if not measured_only or int(x[key]) > 0]
        pts = " ".join(f"{px(s):.1f},{py(100 * int(x[key]) / max(1, int(x[total]))):.1f}" for s, x in sel)
        dots = "".join(f'<circle cx="{px(s):.1f}" cy="{py(100 * int(x[key]) / max(1, int(x[total]))):.1f}" r="2.5" '
                       f'fill="{color}"/>' for s, x in sel)
        return f'<polyline fill="none" stroke="{color}" stroke-width="2" points="{pts}"/>{dots}'

    grid = "".join(
        f'<line x1="{l}" x2="{w - r}" y1="{py(p)}" y2="{py(p)}" stroke="#ddd"/>'
        f'<text x="{l - 6}" y="{py(p) + 4}" text-anchor="end">{p} %</text>'
        for p in (0, 25, 50, 75, 100)
    )
    first = rows[0]["zeit"][:16].replace("T", " ")
    last = rows[-1]["zeit"][:16].replace("T", " ")
    return (
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" font-family="sans-serif" font-size="11" '
        f'fill="#555"><rect width="{w}" height="{h}" fill="#fff"/>{grid}'
        f'{line("funktionen", "funktionen_gesamt", "#2a6fdb")}{line("skript", "skript_gesamt", "#e07b00", True)}'
        f'<text x="{l}" y="{h - 9}">{first}</text><text x="{w - r}" y="{h - 9}" text-anchor="end">{last}</text>'
        f'<text x="{l + 150}" y="{h - 9}" fill="#2a6fdb">game features with a passing test</text>'
        f'<text x="{l + 370}" y="{h - 9}" fill="#e07b00">script records with an effect</text>'
        "</svg>\n"
    )


def pct(a: int, b: int) -> str:
    return f"{100 * a / b:.0f} %" if b else "-"


def autopilot_line(m: dict, doc: str) -> str:
    """Wie weit der Autopilot in einem Lauf kommt (Messfall autopilot_playthrough)."""
    a = m.get("autopilot")
    if not a:
        return ""
    return (f"The autopilot gets to step S{a[0]} of the plan (docs/plan.md, S0 to S{a[1]}) in one run from program "
            f"start, with player input only ([how]({doc})).")


def write_outputs(m: dict, rows: list[dict]) -> None:
    areas = m["areas"]
    done = sum(d for v in areas.values() for _, d, _ in v)
    total = sum(len(v) for v in areas.values())
    s_done, s_total = m["script"]
    (REPO / "docs" / "progress.svg").write_text(svg(rows), encoding="utf-8", newline="\n")

    md = ["# Progress", "",
          f"Generated by `tools/progress.py` from the last full test run. A feature counts as done only when all of "
          f"its test cases pass (list: `progress/features.txt`). History: `progress/verlauf.csv`.", "",
          f"**Features: {done} of {total} ({pct(done, total)}). Script records with an effect in the game: "
          f"{s_done:,} of {s_total:,} ({pct(s_done, s_total)}), script command types: {m['types'][0]} of "
          f"{m['types'][1]}.**", "",
          "Script records count when the interpreter handles their type itself (flow, variables, calls, tables) or "
          "the script host carries it out in a test session; flow records are a large share of all records, so the "
          "command types are the stricter number.", "", autopilot_line(m, "durchspielen.md"), "",
          "![Progress](progress.svg)", "",
          "| Area | Done | Features |", "|---|---|---|"]
    for area, items in areas.items():
        d = sum(x for _, x, _ in items)
        names = ", ".join(("**" + n + "**") if ok else n for n, ok, _ in items)
        md.append(f"| {area} | {d} of {len(items)} | {names} |")
    md += ["", "Bold: done, with a passing test. Plain: open."]
    (REPO / "docs" / "progress.md").write_text("\n".join(md) + "\n", encoding="utf-8", newline="\n")

    by_area = ", ".join(f"{a} {sum(x for _, x, _ in v)}/{len(v)}" for a, v in areas.items())
    block = (f"**Features: {done} of {total} ({pct(done, total)}). Script records with an effect in the game: "
             f"{pct(s_done, s_total)} ({m['types'][0]} of {m['types'][1]} command types).** {by_area}. As of {rows[-1]['zeit'][:16].replace('T', ' ')}, details in "
             f"[docs/progress.md](docs/progress.md).\n\n{autopilot_line(m, 'docs/durchspielen.md')}\n\n"
             "![Progress](docs/progress.svg)")
    readme = REPO / "README.md"
    text = readme.read_text(encoding="utf-8")
    if "<!-- status:start -->" not in text:
        text = text.replace("## Status\n", "## Status\n\n<!-- status:start -->\n<!-- status:end -->\n", 1)
    text = re.sub(r"(<!-- status:start -->\n).*?(<!-- status:end -->)", lambda x: x[1] + block + "\n" + x[2], text,
                  flags=re.S)
    readme.write_text(text, encoding="utf-8", newline="\n")


def backfill(features) -> list[dict]:
    """Frühere Stände: an jedem Zusammenführen auf master die Testfälle, die es damals gab. Jeder Merge wurde nur
    mit bestandenem sacred_test gepusht, also gilt ein vorhandener Fall als bestanden (Quelle "rekonstruiert")."""
    rows = []
    log = git("log", "--first-parent", "--format=%H %cI %s", "master").splitlines()
    for line in reversed(log):
        sha, when, subject = line.split(" ", 2)
        if not (subject.startswith("Zusammenführen") or subject.startswith("Engine-Gerüst")):
            continue
        names = set()
        for path in git("ls-tree", "--name-only", sha, "tests/").split():
            if path.endswith(".cpp"):
                names |= set(re.findall(r"SACRED_TEST\((\w+)\)", git("show", f"{sha}:{path}")))
        res = {"cases": {n: True for n in names}}
        m = measure(features, res)
        d = sum(x for v in m["areas"].values() for _, x, _ in v)
        tot = sum(len(v) for v in m["areas"].values())
        rows.append({"zeit": when[:16] + when[19:], "commit": sha[:7], "funktionen": d, "funktionen_gesamt": tot,
                     "skript": 0, "skript_gesamt": SCRIPT_TOTAL, "quelle": "rekonstruiert"})
    return rows


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--run", action="store_true")
    ap.add_argument("--backfill", action="store_true")
    a = ap.parse_args()
    features = parse_features(FEATURES.read_text(encoding="utf-8"))
    rows = [r for r in load_history() if r["quelle"] != "rekonstruiert"] if a.backfill else load_history()
    if a.backfill:
        rows += backfill(features)
    if a.run:
        run_tests()
    if not RESULTS.exists():
        print("keine test-results.json: erst sacred_test ohne Filter laufen lassen (oder --run)")
        return 1
    results = json.loads(RESULTS.read_text(encoding="utf-8"))
    if results.get("failures", 1):
        print(f"letzter Lauf mit {results.get('failures')} Fehlern, Stand wird trotzdem gemessen")
    m = measure(features, results)
    d = sum(x for v in m["areas"].values() for _, x, _ in v)
    tot = sum(len(v) for v in m["areas"].values())
    head = git("rev-parse", "--short", "HEAD").strip()
    now = datetime.now().astimezone().isoformat(timespec="minutes")
    new = {"zeit": now, "commit": head, "funktionen": d, "funktionen_gesamt": tot, "skript": m["script"][0],
           "skript_gesamt": m["script"][1], "quelle": "gemessen"}
    key = ("funktionen", "funktionen_gesamt", "skript", "skript_gesamt")
    if not rows or any(str(rows[-1][k]) != str(new[k]) for k in key) or rows[-1]["quelle"] != "gemessen":
        rows.append(new)
    save_history(rows)
    rows = load_history()
    write_outputs(m, rows)
    print(f"Funktionen {d} von {tot}, Skript {m['script'][0]} von {m['script'][1]}; {len(rows)} Stände im Verlauf")
    return 0


if __name__ == "__main__":
    sys.exit(main())
