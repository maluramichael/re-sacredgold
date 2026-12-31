#!/bin/sh
# Builds "Sacred Gold.app" from the macOS build (tools/build-mac.sh): game, launcher, routes of the showcase, try list,
# licences and SDL inside (docs/macos.md). Modelled on re-gruntz tools/make-app-mac.sh.
#   tools/make-app-mac.sh [--install]    output .local/bin-mac/Sacred Gold.app, --install also puts it into /Applications
# The game data is not part of the app (it is not ours): the program looks next to the app, then in ~/Games/sacred.
# Signed ad hoc by default, which is enough on the Mac that built it. CODESIGN_IDENTITY="Developer ID Application: ..."
# signs with a certificate instead. FFmpeg (movies) is not packed: the program loads the one of Homebrew if it is there.
set -eu
cd "$(dirname "$0")/.."
identity="${CODESIGN_IDENTITY:--}"
bundle_id=de.malura.re-sacredgold
bin=.local/bin-mac
name="Sacred Gold"
app="$bin/$name.app"
programs="sacred re-sacredgold-launcher"
for p in $programs; do
  [ -x "$bin/$p" ] || { echo "no program at $bin/$p, build first: sh tools/build-mac.sh" >&2; exit 1; }
done
linked=$(otool -L "$bin/sacred" | awk '/libSDL2/ {print $1; exit}')
[ -n "$linked" ] || { echo "$bin/sacred does not link SDL2" >&2; exit 1; }
prefix=$(brew --prefix)
sdl2=$(realpath "$linked")
# SDL2 from Homebrew may be sdl2-compat, which loads SDL3 from its own folder at run time.
sdl3=""
case "$sdl2" in
  */sdl2-compat/*) sdl3=$(realpath "$prefix/lib/libSDL3.dylib") ;;
esac

rm -rf ".local/bin-mac/Sacred Gold.app"
macos="$app/Contents/MacOS"
frameworks="$app/Contents/Frameworks"
resources="$app/Contents/Resources"
mkdir -p "$macos" "$frameworks" "$resources/licenses"
for p in $programs; do cp "$bin/$p" "$macos/$p"; done
cp "$sdl2" "$frameworks/libSDL2-2.0.0.dylib"
cp "$(dirname "$(dirname "$sdl2")")/LICENSE.txt" "$resources/licenses/sdl2.txt"  # its folder in the Cellar
if [ -n "$sdl3" ]; then
  cp "$sdl3" "$frameworks/libSDL3.dylib"
  cp "$prefix/opt/sdl3/LICENSE.txt" "$resources/licenses/sdl3.txt"
fi
chmod u+w "$frameworks/"*.dylib
cp app/macos/sacred.icns "$resources/sacred.icns"
cp -R tests/playthrough "$resources/playthrough"
cp tools/try.txt "$resources/try.txt"
cp LICENSE NOTICE "$resources/licenses/"

version=$(git describe --tags --abbrev=0 2>/dev/null | sed 's/^v//')
build=$(git rev-list --count HEAD)
# The app needs the newest macOS that any of its binaries asks for (Homebrew builds for the system it runs on).
minos=$(for f in "$macos/"* "$frameworks/"*.dylib; do
  vtool -show-build "$f" | awk '/minos/ {print $2}'
done | sort -t . -k 1,1n -k 2,2n | tail -1)
cat > "$app/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>CFBundleName</key><string>$name</string>
	<key>CFBundleDisplayName</key><string>$name</string>
	<key>CFBundleIdentifier</key><string>$bundle_id</string>
	<key>CFBundleExecutable</key><string>sacred</string>
	<key>CFBundleIconFile</key><string>sacred</string>
	<key>CFBundlePackageType</key><string>APPL</string>
	<key>CFBundleShortVersionString</key><string>${version:-0}</string>
	<key>CFBundleVersion</key><string>$build</string>
	<key>LSMinimumSystemVersion</key><string>$minos</string>
	<key>LSApplicationCategoryType</key><string>public.app-category.role-playing-games</string>
	<key>NSHighResolutionCapable</key><true/>
	<key>NSLocalNetworkUsageDescription</key><string>Sacred Gold finds and joins games in your home network.</string>
</dict>
</plist>
PLIST
plutil -lint -s "$app/Contents/Info.plist"

# install_name_tool warns every time that it breaks the signature, codesign below repairs that.
name_tool() { install_name_tool "$@" 2>&1 | grep -v 'will invalidate the code signature' >&2 || true; }
for f in "$frameworks/"*.dylib; do name_tool -id "@rpath/$(basename "$f")" "$f"; done
for p in $programs; do
  old=$(otool -L "$macos/$p" | awk '/libSDL2/ {print $1; exit}')
  if [ -n "$old" ]; then name_tool -change "$old" "@rpath/libSDL2-2.0.0.dylib" "$macos/$p"; fi
done
# Search paths into Homebrew that the build left behind would win over the copies in the app: drop them all.
for f in "$macos/"* "$frameworks/"*.dylib; do
  for rp in $(otool -l "$f" | awk '/LC_RPATH/ {f=1} f && / path / {print $2; f=0}'); do
    name_tool -delete_rpath "$rp" "$f"
  done
done
for p in $programs; do name_tool -add_rpath "@executable_path/../Frameworks" "$macos/$p"; done
# Only FFmpeg stays outside, it is linked weakly.
if otool -L "$macos/"* "$frameworks/"*.dylib | grep "$prefix" | grep -v -E '/libav(codec|format|util)\.|/libsw(scale|resample)\.'; then
  echo "a library still points into $prefix (above)" >&2
  exit 1
fi
# arm64 starts nothing without a valid signature. Inner code first, the bundle last.
codesign --force --sign "$identity" "$frameworks/"*.dylib "$macos/re-sacredgold-launcher"
codesign --force --sign "$identity" "$app"
codesign --verify --strict --deep "$app"
echo "built $app"

if [ "${1:-}" = "--install" ]; then
  target="/Applications/$name.app"
  if [ -e "$target" ]; then
    old=$(plutil -extract CFBundleIdentifier raw "$target/Contents/Info.plist" 2>/dev/null || true)
    [ "$old" = "$bundle_id" ] || { echo "$target is another app ($old), not replaced" >&2; exit 1; }
  fi
  rsync -a --delete "$app/" "$target/"
  touch "$target"  # otherwise Finder and Dock keep the old icon
  codesign --verify --strict --deep "$target"
  echo "installed $target"
fi
