# The launcher's own pictures, drawn from shapes so that the repository holds nothing of the game. title.png is the
# front of the box while there is no game folder; icon.png is the large frame of app/sacred.ico. Run after a change:
#   uv run --no-project --with pillow launcher/art/make_art.py
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

HERE = Path(__file__).resolve().parent
SCALE = 2  # drawn twice as large and scaled down, for smooth edges
W, H = 700, 1100
TOP, LOW = (18, 8, 6), (92, 34, 18)
GOLD, PALE, STEEL, SHADE = (230, 181, 74), (255, 236, 180), (188, 190, 196), (104, 104, 112)


def pts(*points):
    return [(x * SCALE, y * SCALE) for x, y in points]


def ring(draw, cx, cy, radius, width, colour):
    box = [(cx - radius) * SCALE, (cy - radius) * SCALE, (cx + radius) * SCALE, (cy + radius) * SCALE]
    draw.ellipse(box, outline=colour, width=width * SCALE)


def title():
    ramp = Image.linear_gradient("L").resize((W * SCALE, H * SCALE))
    image = Image.composite(Image.new("RGB", ramp.size, LOW), Image.new("RGB", ramp.size, TOP), ramp)
    # a warm light behind the sword
    glow = Image.new("L", image.size, 0)
    ImageDraw.Draw(glow).ellipse(pts((90, 260), (610, 900)), fill=150)
    glow = glow.filter(ImageFilter.GaussianBlur(90 * SCALE))
    image.paste(Image.new("RGB", image.size, GOLD), (0, 0), glow)
    draw = ImageDraw.Draw(image)
    ring(draw, W / 2, 560, 215, 9, GOLD)
    ring(draw, W / 2, 560, 188, 2, PALE)
    # the sword, point down: blade in two faces, guard, grip, pommel
    draw.polygon(pts((318, 420), (350, 420), (350, 990), (318, 930)), fill=STEEL)
    draw.polygon(pts((350, 420), (382, 420), (382, 930), (350, 990)), fill=SHADE)
    draw.polygon(pts((235, 392), (465, 392), (492, 366), (486, 424), (408, 436), (292, 436), (214, 424), (208, 366)),
                 fill=GOLD)
    draw.rectangle(pts((330, 260), (370, 392)), fill=(70, 36, 22))
    for y in range(272, 390, 24):
        draw.line(pts((330, y + 16), (370, y)), fill=GOLD, width=4 * SCALE)
    draw.ellipse(pts((318, 214), (382, 278)), fill=GOLD)
    draw.ellipse(pts((338, 234), (362, 258)), fill=(142, 31, 27))
    image.resize((W, H), Image.LANCZOS).save(HERE / "title.png", optimize=True)


def icon():
    source = Image.open(HERE.parents[1] / "app" / "sacred.ico")
    source.size = max(source.info["sizes"])
    source.convert("RGBA").resize((64, 64), Image.LANCZOS).save(HERE / "icon.png", optimize=True)


title()
icon()
