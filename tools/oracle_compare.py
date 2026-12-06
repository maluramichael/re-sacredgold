# Vergleicht zwei Bildreihen Prüfpunkt für Prüfpunkt (docs/slice.md), z. B. zwei Orakel-Läufe oder später Engine gegen
# Orakel: Anteil abweichender Pixel (Abstand > 24 in einem Kanal) und mittlere Abweichung, ohne die Bereiche aus
# tools/oracle/masks.txt. Exitcode 1, wenn ein Prüfpunkt über der Schwelle liegt oder fehlt. Einzelbilder einer Serie
# (Name endet auf -NNN) werden nur angezeigt: sie fallen je nach Takt vor oder hinter einen Wechsel.
#   uv run --no-project --with pillow python -I tools/oracle_compare.py <ordner_a> <ordner_b> [schwelle_prozent]
import re
import sys
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw

MASKS = Path(__file__).parent / "oracle" / "masks.txt"


def load_masks() -> dict[str, list[tuple[int, int, int, int]]]:
    masks: dict[str, list[tuple[int, int, int, int]]] = {}
    for line in MASKS.read_text(encoding="utf-8").splitlines():
        line = line.split("#", 1)[0].split()
        if line:
            name, x, y, w, h = line[0], *map(int, line[1:5])
            masks.setdefault(name, []).append((x, y, x + w, y + h))
    return masks


def diff(a: Path, b: Path, rects: list[tuple[int, int, int, int]]) -> tuple[float, float]:
    d = ImageChops.difference(Image.open(a).convert("RGB"), Image.open(b).convert("RGB"))
    draw = ImageDraw.Draw(d)
    for r in rects:
        draw.rectangle((r[0], r[1], r[2] - 1, r[3] - 1), fill=(0, 0, 0))
    masked = sum((r[2] - r[0]) * (r[3] - r[1]) for r in rects)  # Rechtecke überlappen in masks.txt nicht
    raw = d.tobytes()
    n = len(raw) // 3 - masked
    bad = sum(1 for i in range(0, len(raw), 3) if max(raw[i], raw[i + 1], raw[i + 2]) > 24)
    return 100.0 * bad / n, sum(raw) / (3 * n)


def main() -> int:
    sys.stdout.reconfigure(encoding="utf-8")
    a, b = Path(sys.argv[1]), Path(sys.argv[2])
    limit = float(sys.argv[3]) if len(sys.argv) > 3 else 1.0
    masks = load_masks()
    worst = 0
    for img in sorted(a.glob("p*.png")):
        other = b / img.name
        if not other.exists():
            print(f"{img.name}: fehlt in {b}")
            worst = 1
            continue
        point = img.stem
        burst = re.search(r"-\d{3}$", point) is not None
        rects = masks.get(point, [])
        pct, mean = diff(img, other, rects)
        over = pct > limit and not burst
        note = "  über der Schwelle" if over else ("  (Serie, nur Anzeige)" if burst and pct > limit else "")
        mask = f", {len(rects)} Masken" if rects else ""
        print(f"{img.name}: {pct:6.2f} % Pixel, Mittel {mean:5.2f}{mask}{note}")
        worst |= over
    return int(worst)


if __name__ == "__main__":
    sys.exit(main())
