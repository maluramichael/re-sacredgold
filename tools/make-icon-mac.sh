#!/bin/sh
# Draws app/macos/sacred.icns with the drawing of the Windows icon (tools/make_icon.py, own drawing, nothing from the
# game). Needs uv and iconutil (macOS). The .icns is committed, so the app build depends neither on this tool nor on
# the fonts of the machine.
#   tools/make-icon-mac.sh
set -eu
cd "$(dirname "$0")/.."
work=.local/sacred.iconset
uv run --no-project --with pillow python -I tools/make_icon.py --iconset "$work"
mkdir -p app/macos
iconutil -c icns "$work" -o app/macos/sacred.icns
echo "wrote app/macos/sacred.icns"
