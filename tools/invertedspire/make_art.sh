#!/bin/sh
# Re-render the 3D art into the game's assets (Linux or WSL: python3 and gcc).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
python3 -B "$HERE/scene.py" > "$W/scene.txt"
gcc -O2 -o "$W/studio" "$HERE/studio.c" -lm
"$W/studio" "$W/scene.txt" "$HERE/../../ports/invertedspire/assets/art.bin"
