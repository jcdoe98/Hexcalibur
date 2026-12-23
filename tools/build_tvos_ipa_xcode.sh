#!/bin/sh
# Build the Apple TV .ipa on a Mac with Xcode's own clang and linker (no ld64.lld needed).
#
#   tools/build_tvos_ipa_xcode.sh GAME_DIR [OUT.ipa]
#
# GAME_DIR is your Sword of Aragon folder.
set -e
GAME=${1:?usage: $0 GAME_DIR [OUT.ipa]}
OUT=${2:-$HOME/Downloads/SwordOfAragon.ipa}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
W=$ROOT/build-tvos-xcode
[ -f "$GAME/SWORD.EXE" ] || { echo "no SWORD.EXE in $GAME" >&2; exit 1; }
rm -rf "$W"; mkdir -p "$W/obj"
RES=$(clang -print-resource-dir)
for f in "$ROOT"/src/*.c "$ROOT"/frontend/fe.c "$ROOT"/frontend/battle_ui.c "$ROOT"/frontend/units_ui.c "$ROOT"/frontend/tutorial.c \
         "$ROOT"/frontend/modern.c "$ROOT"/frontend/gfx.c "$ROOT"/frontend/plat_tvos.c; do
    clang --target=arm64-apple-tvos13.0 -std=c99 -O2 -nostdinc -isystem "$RES/include" \
          -isystem "$ROOT/platform/apple/darwin/include" -I"$ROOT/include" -I"$ROOT/src" -I"$ROOT/frontend" \
          -Wno-incompatible-sysroot -c "$f" -o "$W/obj/$(basename "$f" .c).o"
done
APP=$W/Payload/SwordOfAragon.app
mkdir -p "$APP"
xcrun --sdk appletvos clang --target=arm64-apple-tvos13.0 "$W"/obj/*.o \
    -framework UIKit -framework QuartzCore -framework CoreGraphics -framework Foundation \
    -framework AudioToolbox -framework AVFoundation \
    -Wl,-platform_version,tvos,13.0,17.0 -Wl,-dead_strip -o "$APP/SwordOfAragon" 2>&1 | grep -v "warning" || true
sed -e "s/@BUNDLE_ID@/com.jcdoe98.swordofaragon/" -e "s/@VERSION@/1.0/" -e "s/@BUILD@/2/" \
    "$ROOT/platform/apple/tvos-Info.plist" > "$APP/Info.plist"
printf 'APPL????' > "$APP/PkgInfo"
# the icon and top shelf banner (platform/apple/tvos-Assets.xcassets) -> Assets.car, plus their Info.plist keys
xcrun actool "$ROOT/platform/apple/tvos-Assets.xcassets" --compile "$APP" --platform appletvos \
    --minimum-deployment-target 13.0 --target-device tv --app-icon "App Icon & Top Shelf Image" \
    --output-partial-info-plist "$W/assets-info.plist" --output-format human-readable-text \
    | grep -i -E "error|warning" || true
/usr/libexec/PlistBuddy -c "Merge $W/assets-info.plist" "$APP/Info.plist" >/dev/null
mkdir -p "$APP/game"
for f in "$GAME"/*; do
    case "$(basename "$f")" in *.pdf|*.jpg|DOSBOX|__redist|__support|goggame-*) ;; *) cp -R "$f" "$APP/game/" ;; esac
done
codesign -f -s - "$APP" 2>/dev/null
rm -f "$OUT"; (cd "$W" && zip -qry "$OUT" Payload)
echo "built $OUT"
