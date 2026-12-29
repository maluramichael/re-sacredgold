#!/bin/sh
# Legt Engine und Launcher in den Spielordner (Standard ~/Games/sacred, dort liegen schon PAK/, World/, bin/ der
# eigenen GOG-Fassung 2.28). Danach startet "sacred" ohne -data (docs/macos.md).
#   tools/install-mac.sh [spielordner]
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
dest=${1:-$HOME/Games/sacred}
[ -f "$dest/PAK/texture.pak" ] || { echo "Kein Spielordner: $dest (PAK/texture.pak fehlt)" >&2; exit 1; }
[ -x "$root/.local/bin-mac/sacred" ] || { echo "Erst bauen: sh tools/build-mac.sh" >&2; exit 1; }
cp "$root/.local/bin-mac/sacred" "$root/.local/bin-mac/re-sacredgold-launcher" "$dest/"
echo "Installiert: $dest/sacred"
echo "Start:  cd \"$dest\" && ./re-sacredgold-launcher   (ohne Launcher: ./sacred)"
