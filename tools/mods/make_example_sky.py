# Malt den Himmel des Beispiel-Mods (mods-example/beispiel/textures/UI_MAIN_SKY.png): Abendhimmel mit
# Farbverlauf, Sternen, Mondsichel und Wolkenbändern, 1024x256 wie UI_MAIN_SKY.TGA in texture.pak.
# Eigenes Bild, nur aus Rechenvorschriften, keine Spieldaten. Nur Standardbibliothek.
#   uv run --no-project python -I tools/mods/make_example_sky.py <ausgabe.png>
import math
import random
import struct
import sys
import zlib

W, H = 1024, 256


def lerp(a, b, t):
    return a + (b - a) * t


def mix(c1, c2, t):
    return tuple(lerp(x, y, t) for x, y in zip(c1, c2))


def noise(x, y, seed):
    # glatte Wertrauschen-Summe aus Sinuswellen, reicht für weiche Wolken
    v = 0.0
    amp = 1.0
    freq = 1.0
    for k in range(5):
        v += amp * math.sin(x * 0.011 * freq + seed * 1.7 + k) * math.sin(y * 0.045 * freq - seed + 2 * k)
        v += amp * 0.5 * math.sin((x + y * 0.6) * 0.023 * freq + k * 3.1)
        amp *= 0.5
        freq *= 2.1
    return v


def main(out):
    rnd = random.Random(15)
    top = (24, 16, 58)       # tiefes Violett
    mid = (142, 52, 96)      # Purpur
    low = (250, 150, 70)     # Orange am Horizont
    px = [[(0.0, 0.0, 0.0)] * W for _ in range(H)]
    for y in range(H):
        t = y / (H - 1)
        c = mix(top, mid, t / 0.6) if t < 0.6 else mix(mid, low, (t - 0.6) / 0.4)
        for x in range(W):
            px[y][x] = c
    # Sterne im oberen Teil
    for _ in range(420):
        x, y = rnd.randrange(W), rnd.randrange(int(H * 0.55))
        b = rnd.uniform(0.4, 1.0) * (1 - y / (H * 0.55))
        for dx, dy, f in ((0, 0, 1.0), (1, 0, 0.35), (-1, 0, 0.35), (0, 1, 0.35), (0, -1, 0.35)):
            xx, yy = (x + dx) % W, y + dy
            if 0 <= yy < H:
                r, g, bl = px[yy][xx]
                k = b * f
                px[yy][xx] = (lerp(r, 255, k), lerp(g, 250, k), lerp(bl, 225, k))
    # Mondsichel mit Schein
    mx, my, mr = 812, 70, 26
    for y in range(max(0, my - 90), min(H, my + 90)):
        for x in range(mx - 90, mx + 90):
            d = math.hypot(x - mx, y - my)
            d2 = math.hypot(x - mx - 11, y - my + 6)
            r, g, b = px[y][x]
            glow = max(0.0, 1 - d / 90) ** 2 * 0.35
            r, g, b = lerp(r, 255, glow), lerp(g, 230, glow), lerp(b, 190, glow)
            if d < mr and d2 > mr * 0.92:
                edge = min(1.0, (mr - d) / 1.5, (d2 - mr * 0.92) / 1.5)
                r, g, b = lerp(r, 255, edge), lerp(g, 246, edge), lerp(b, 214, edge)
            px[y][x] = (r, g, b)
    # Wolkenbänder, unten dichter und vom Horizont angestrahlt
    for y in range(H):
        t = y / (H - 1)
        for x in range(W):
            n = noise(x, y, 3.0)
            dens = max(0.0, n * 0.55 + (t - 0.45) * 1.4)
            dens = min(1.0, dens) * 0.75
            if dens <= 0:
                continue
            lit = mix((70, 40, 90), (255, 190, 140), min(1.0, t * 1.2))
            r, g, b = px[y][x]
            px[y][x] = (lerp(r, lit[0], dens), lerp(g, lit[1], dens), lerp(b, lit[2], dens))
    raw = bytearray()
    for y in range(H):
        raw.append(0)
        for x in range(W):
            r, g, b = px[y][x]
            raw += bytes((int(max(0, min(255, r))), int(max(0, min(255, g))), int(max(0, min(255, b))), 255))

    def chunk(t, d):
        c = struct.pack(">I", len(d)) + t + d
        return c + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")
    with open(out, "wb") as f:
        f.write(png)


if __name__ == "__main__":
    main(sys.argv[1])
