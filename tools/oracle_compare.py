# Vergleicht zwei Orakel-Läufe Bild für Bild (docs/slice.md): Anteil abweichender Pixel (Abstand > 24 in einem
# Kanal) und mittlere Abweichung je Prüfpunkt. Exitcode 1, wenn ein Bild über der Schwelle liegt.
#   uv run --no-project --with pillow python -I tools/oracle_compare.py .local/oracle/slice1a .local/oracle/slice1b [schwelle_prozent]
import sys
from pathlib import Path
from PIL import Image, ImageChops


def diff(a: Path, b: Path) -> tuple[float, float]:
    d = ImageChops.difference(Image.open(a).convert("RGB"), Image.open(b).convert("RGB"))
    raw = d.tobytes()
    n = len(raw) // 3
    bad = sum(1 for i in range(0, len(raw), 3) if max(raw[i], raw[i + 1], raw[i + 2]) > 24)
    return 100.0 * bad / n, sum(raw) / len(raw)


def main() -> int:
    sys.stdout.reconfigure(encoding="utf-8")
    a, b = Path(sys.argv[1]), Path(sys.argv[2])
    limit = float(sys.argv[3]) if len(sys.argv) > 3 else 1.0
    worst = 0
    for img in sorted(a.glob("p*.png")):
        other = b / img.name
        if not other.exists():
            print(f"{img.name}: fehlt in {b}")
            worst = 1
            continue
        pct, mean = diff(img, other)
        flag = "" if pct <= limit else "  über der Schwelle"
        print(f"{img.name}: {pct:6.2f} % Pixel, Mittel {mean:5.2f}{flag}")
        if pct > limit:
            worst = 1
    return worst


if __name__ == "__main__":
    sys.exit(main())
