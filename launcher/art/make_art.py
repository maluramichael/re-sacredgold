# icon.png is the large frame of app/sacred.ico. The other pictures here (title.png, lettering.png, spine.png) are
# composed from the art of the game (docs/launcher.md). Run after a change of the icon:
#   uv run --no-project --with pillow launcher/art/make_art.py
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent

source = Image.open(HERE.parents[1] / "app" / "sacred.ico")
source.size = max(source.info["sizes"])
source.convert("RGBA").resize((64, 64), Image.LANCZOS).save(HERE / "icon.png", optimize=True)
