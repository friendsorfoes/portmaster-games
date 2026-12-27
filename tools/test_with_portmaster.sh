#!/bin/sh
# Build the repo, serve it locally and install it with PortMaster's own code.
# Usage (Linux/WSL): sh tools/test_with_portmaster.sh /path/to/PortMaster-GUI
set -e
GUI=$(cd "$1" && pwd)
cd "$(dirname "$0")/.."
python3 tools/build_repo.py --base-url http://127.0.0.1:8765
T=$(mktemp -d)
mkdir -p "$T/tools/PortMaster/config" "$T/ports" "$T/scripts"
cp -r "$GUI/PortMaster/." "$T/tools/PortMaster/"
sed -i 's/\r$//' "$T"/tools/PortMaster/*.txt   # a Windows checkout adds CRs
# skip first-run setup so only this source is added. show_all: this PC is x86_64,
# and PortMaster would otherwise hide the aarch64 games.
echo '{"version": 2, "first-run": false, "show_all": true}' > "$T/tools/PortMaster/config/config.json"
cp dist/030_mygames.source.json "$T/tools/PortMaster/config/"
python3 -m http.server 8765 --bind 127.0.0.1 -d dist >"$T/http.log" 2>&1 &
SERVER=$!
trap 'kill $SERVER' EXIT
sleep 1
export HM_TOOLS_DIR="$T/tools" HM_PORTS_DIR="$T/ports" HM_SCRIPTS_DIR="$T/scripts"
hm() { python3 "$T/tools/PortMaster/harbourmaster" --no-colour "$@"; }
echo "== list";    hm list | tee "$T/list.log"
grep -qi wallball "$T/list.log" || echo "FAIL: not listed"
echo "== install"; hm install wallball.zip
echo "== files";   find "$T/ports" "$T/scripts" -type f | sed "s|$T/||" | sort
echo "== images";  find "$T/tools/PortMaster/config" -name '*.png' | sed "s|$T/||"
echo "== requests"; grep -o '"GET [^"]*" [0-9]*' "$T/http.log"
echo "== run installed game"
chmod +x "$T/ports/wallball/wallball.aarch64"   # the launch script does this
SDL_VIDEODRIVER=dummy GAME_MAX_FRAMES=120 GAME_SCREENSHOT="$PWD/build/shot.bmp" "$T/ports/wallball/wallball.aarch64"
echo "game exit=$?"; ls -l build/shot.bmp
