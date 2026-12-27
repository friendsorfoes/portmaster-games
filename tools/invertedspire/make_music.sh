#!/bin/sh
# Compose, mix and pack the soundtrack (Linux or WSL: python3 and gcc).
#   SOUNDFONT=/path/to/FluidR3_GM.sf2 sh make_music.sh [previewdir]
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
: "${SOUNDFONT:?set SOUNDFONT to FluidR3_GM.sf2}"
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
python3 -B "$HERE/compose.py" "$W"
gcc -O3 -o "$W/mix" "$HERE/mix.c" -lm
gcc -O3 -o "$W/pack" "$HERE/pack_music.c" -lm
i=0
for name in title threshold drowned amber choir ossuary furnace; do
    "$W/mix" "$W/job$i.bin" "$W/$i.bed" "$W/$i.band" "$W/$i.rush"
    if [ -n "$1" ]; then
        python3 -I -c 'import array,sys,wave
a=array.array("h",open(sys.argv[1],"rb").read()); b=array.array("h",open(sys.argv[2],"rb").read())
w=wave.open(sys.argv[3],"wb"); w.setnchannels(2); w.setsampwidth(2); w.setframerate(44100)
w.writeframes(array.array("h",(max(-32767,min(32767,x+y)) for x,y in zip(a,b))).tobytes())' "$W/$i.bed" "$W/$i.band" "$1/${i}_$name.wav"
    fi
    i=$((i+1))
done
mkdir -p "$HERE/../../ports/invertedspire/assets/music"
rm -f "$HERE/../../ports/invertedspire/assets/music/"*
"$W/pack" "$W" "$HERE/../../ports/invertedspire/assets/music"
