#!/bin/sh
# Builds re-sacredgold natively on Linux with SDL2 (docs/building.md), the counterpart of tools/build-mac.sh.
#   tools/build-linux.sh [-t] [-i]   builds engine, launcher and tests in .local/build-linux, programs in .local/bin-linux;
#                                    -t then runs sacred_test, -i copies engine and launcher into the game folder
# Game folder for test and installation: SACRED_GAME_DIR, else ~/Games/sacred. JOBS: compilers at once (default: all).
# ANVIL_DIR=<path> takes a local checkout of anvil instead of the tag in CMakeLists.txt.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
build="$root/.local/build-linux"
bin="$root/.local/bin-linux"
# clang is what the CI builds with.
if [ -z "${CXX:-}" ] && command -v clang++ > /dev/null; then export CC=clang CXX=clang++; fi
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_RUNTIME_OUTPUT_DIRECTORY="$bin" \
  ${ANVIL_DIR:+"-DFETCHCONTENT_SOURCE_DIR_ANVIL=$ANVIL_DIR"}
cmake --build "$build" --parallel "${JOBS:-$(nproc)}" --target sacred re_sacredgold_launcher sacred_test
cp "$root/tools/try.txt" "$bin/"  # the launcher reads the places to try beside itself
game="${SACRED_GAME_DIR:-$HOME/Games/sacred}"
for opt in "$@"; do
  case "$opt" in
    -t) SACRED_BACKGROUND=1 SDL_AUDIODRIVER=dummy "$bin/sacred_test" "$game" ;;
    -i)
      [ -d "$game" ] || { echo "no game folder: $game" >&2; exit 1; }
      # A program that runs keeps its old file.
      cp --remove-destination "$bin/sacred" "$bin/re-sacredgold-launcher" "$game/"
      echo "installed: $game/re-sacredgold-launcher" ;;
    *) echo "unknown option $opt (-t, -i)" >&2; exit 2 ;;
  esac
done
