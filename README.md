# My PortMaster games

Your own PortMaster source: push to `main`, GitHub builds the
games for ARM64 and publishes them, and your handheld installs them from inside
PortMaster. The repository must be **public**, or the handheld cannot download.

## One-time setup

1. Push this folder to a public GitHub repository.
2. Wait for the **Release games** run under the repository's Actions tab.
3. From the newest release, download `030_mygames.source.json`.
4. Copy it into `PortMaster/config/` on the handheld (often
   `/roms/ports/PortMaster/config/`; on ArkOS it can be
   `/opt/system/Tools/PortMaster/config/`; put it where the other
   `*.source.json` files are).
5. Restart PortMaster. Your games are listed with the others.

PortMaster rechecks sources when it starts, at most once an hour. A game shows
"update available" when its zip changes.

## Add a game

Copy `ports/wallball` to `ports/<name>` (lowercase letters and digits), then:

- rename the `.sh` script and fix the names inside it,
- update `port.json` (`name`, `items`, title, description) and `gameinfo.xml`,
- replace `screenshot.png` (640x480),
- put your C code in `src/`. It is linked against SDL2 and `-lm`.

Data files go in an `assets/` folder beside `src/`; the game starts with its own
folder as the working directory. For other languages or libraries, change the
compile step in `tools/build_repo.py`.

## Test on a PC (Linux or WSL, needs libsdl2-dev)

    git clone https://github.com/PortsMaster/PortMaster-GUI ../PortMaster-GUI
    sh tools/test_with_portmaster.sh ../PortMaster-GUI
