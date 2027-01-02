#!/bin/sh
# Baut re-sacredgold nativ auf macOS (Apple Silicon oder Intel) mit clang und SDL2 (docs/macos.md).
#   tools/build-mac.sh [-t] [-a]     baut nach .local/build-mac, Ergebnis in .local/bin-mac; -t läuft danach sacred_test,
#                                    -a packt "Sacred Gold.app" (tools/make-app-mac.sh)
# CMAKE_BUILD_PARALLEL_LEVEL=<n> limits the build jobs (default: all cores).
# Spieldaten für den Test: Umgebungsvariable SACRED_GAME_DIR oder ~/Games/sacred.
# anvil (gemeinsamer Code) kommt per FetchContent auf dem Tag aus CMakeLists.txt; ANVIL_DIR=<pfad> nimmt stattdessen einen
# lokalen Checkout (FETCHCONTENT_SOURCE_DIR_ANVIL).
# Voraussetzung: brew install cmake sdl2 ffmpeg pkgconf (cmake 3.20, SDL2 2.0.16, FFmpeg 5.1 oder neuer). Ohne ffmpeg und
# pkgconf baut es auch, das Spiel überspringt dann die Filme.
set -eu
cd "$(dirname "$0")/.."
root=$(pwd)
build="$root/.local/build-mac"
bin="$PWD/.local/bin-mac"  # absolute: cmake would put a relative one below each target
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_RUNTIME_OUTPUT_DIRECTORY="$bin" \
  ${ANVIL_DIR:+"-DFETCHCONTENT_SOURCE_DIR_ANVIL=$ANVIL_DIR"}
cmake --build "$build" --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-$(sysctl -n hw.ncpu)}"
game=${SACRED_GAME_DIR:-$HOME/Games/sacred}
for opt in "$@"; do
  case "$opt" in
    -t) SACRED_BACKGROUND=1 "$bin/sacred_test" "$game" ;;
    -a) sh "$root/tools/make-app-mac.sh" ;;
  esac
done
