#!/bin/sh
# Build an Apple TV .ipa without Xcode: clang + ld64.lld (LLVM 15 or newer) and zip.
#
#   tools/build_tvos_ipa.sh GAME_DIR [OUT.ipa]
#
# GAME_DIR is your own Sword of Aragon folder (the GOG install's game files); they are
# copied into the app as "game", so the .ipa is for your own Apple TV only. The binary is
# ad-hoc signed: a sideloading tool (atvloadly, Sideloadly, AltStore...) signs it with
# your Apple ID when it installs. No tvOS SDK is needed: the few system headers and link
# stubs the port uses are in platform/apple/darwin (see docs/APPLE_TV.md).
set -e
GAME=${1:?usage: $0 GAME_DIR [OUT.ipa]}
OUT=${2:-build-tvos/SwordOfAragon.ipa}
BUNDLE_ID=${SOA_BUNDLE_ID:-com.jcdoe98.swordofaragon}
VERSION=${SOA_VERSION:-1.0}
BUILD=${SOA_BUILD:-1}
CC=${CC:-clang}
LD=${LD64:-$(command -v ld64.lld || ls /usr/lib/llvm-*/bin/ld64.lld 2>/dev/null | tail -1)}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
W=$ROOT/build-tvos
[ -f "$GAME/SWORD.EXE" ] || { echo "no SWORD.EXE in $GAME" >&2; exit 1; }
[ -n "$LD" ] || { echo "ld64.lld not found (install lld)" >&2; exit 1; }

rm -rf "$W/obj" "$W/Payload"; mkdir -p "$W/obj"
RES=$($CC -print-resource-dir)
CFLAGS="--target=arm64-apple-tvos13.0 -std=c99 -O2 -nostdinc -isystem $RES/include
        -isystem $ROOT/platform/apple/darwin/include -I$ROOT/include -I$ROOT/src -I$ROOT/frontend"
for f in "$ROOT"/src/*.c "$ROOT"/frontend/fe.c "$ROOT"/frontend/battle_ui.c \
         "$ROOT"/frontend/units_ui.c "$ROOT"/frontend/tutorial.c "$ROOT"/frontend/modern.c "$ROOT"/frontend/gfx.c "$ROOT"/frontend/plat_tvos.c; do
    $CC $CFLAGS -c "$f" -o "$W/obj/$(basename "$f" .c).o"
done

APP=$W/Payload/SwordOfAragon.app
mkdir -p "$APP/game"
"$LD" -arch arm64 -platform_version tvos 13.0 17.0 -adhoc_codesign -dead_strip \
      -o "$APP/SwordOfAragon" "$W"/obj/*.o "$ROOT"/platform/apple/darwin/tbd/*.tbd
sed -e "s/@BUNDLE_ID@/$BUNDLE_ID/" -e "s/@VERSION@/$VERSION/" -e "s/@BUILD@/$BUILD/" \
    "$ROOT/platform/apple/tvos-Info.plist" > "$APP/Info.plist"
printf 'APPL????' > "$APP/PkgInfo"

# the game's own files only (not the manual, DOSBox or GOG's extras)
for f in "$GAME"/*; do
    case "$(basename "$f")" in
        *.pdf|*.jpg|DOSBOX|__redist|__support|goggame-*) ;;
        *) cp -R "$f" "$APP/game/" ;;
    esac
done

mkdir -p "$(dirname "$OUT")"; OUT=$(cd "$(dirname "$OUT")" && pwd)/$(basename "$OUT")
rm -f "$OUT"; (cd "$W" && zip -qry "$OUT" Payload)
echo "built $OUT"
