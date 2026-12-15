#!/bin/sh
# Perfect Dark - Miyoo A30 (spruceOS), A30PORTS layout.
# Extract this folder into /mnt/SDCARD/Roms/A30PORTS/ so that this script and
# the Perfect Dark folder sit together; launch it from Games -> Ports.
GAME_DIR="$(CDPATH= cd -- "$(dirname "$0")" && pwd)/Perfect Dark"
cd "$GAME_DIR" || exit 1
export HOME="$GAME_DIR"
export LD_LIBRARY_PATH="/usr/miyoo/lib:/usr/miyoo/lib/sdl2:/usr/lib:$GAME_DIR/lib:$LD_LIBRARY_PATH"
export SDL_VIDEODRIVER=mali
export SDL_AUDIODRIVER=alsa
# the A30 stick daemon: d-pad mode while the game runs
killall -q -USR2 joystickinput 2>/dev/null
mkdir -p data
# keep the last two runs' logs beside the current one
[ -f data/console.1.log ] && mv -f data/console.1.log data/console.2.log
[ -f data/console.log ] && mv -f data/console.log data/console.1.log
./pd --basedir "$GAME_DIR" --savedir "$GAME_DIR/data" > data/console.log 2>&1
ret=$?
killall -q -USR1 joystickinput 2>/dev/null
exit $ret
