#!/bin/bash
# The pictures behind the title screen, drawn by the game itself (WSL, after `make pc`):
#   tools/title_art.sh          writes build/title/0.ppm ..; then on Windows
#   py -3.13 tools\gen_title.py    turns them into src/title_art.c
# Run both again when the game's look changes.
cd "$(dirname "$0")/.." || exit 1
S=build/shot O=build/title
mkdir -p $O; rm -f $O/*.ppm
export SHOT_BARE=1 SHOT_FOLK=24
$S view 777 $O/0.ppm 456.5 40 136.5 42 -7 1 &              # by the mesas in autumn, day
$S view 777 $O/1.ppm -55.5 39 8.5 42 -5 1 &                # in the snow
SHOT_TIME=316 $S view 4242 $O/2.ppm -374.5 39 -58.5 42 -5 1 &   # red roofs at dusk
wait
