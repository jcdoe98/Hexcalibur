#!/bin/sh
# Fetch SDL2's source next to the project, for builds that compile SDL along with the
# game (tvOS, iOS). Usage: tools/fetch_sdl.sh [tag]   (default: the 2.30 release line)
set -e
TAG=${1:-release-2.30.x}
DEST=$(dirname "$0")/../third_party/SDL
if [ -d "$DEST/.git" ]; then
    echo "SDL is already in $DEST"
else
    mkdir -p "$(dirname "$DEST")"
    git clone --depth 1 --branch "$TAG" https://github.com/libsdl-org/SDL.git "$DEST"
fi
