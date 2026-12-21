#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp); as neogecomp's tools/check_one_frame_less.sh.
#
# One frame less (port/main.cpp, Port::LessFrames; docs/FEATURES.md) only changes what is shown. Made-up play into the
# fights is recorded as a movie and run with it off and on:
#   1. every frame's state hash must be the same (the game runs as without it);
#   2. every picture shown with it on must be the one shown a frame later with it off (the board's next picture). The
#      frame run unseen has the controls as they are held, so where they change the next frame and the game shows
#      something of that at once (a Start on the screens between fights; a few pixels of 2nd Impact's gauges) the
#      picture is a guess, never later than the board's: those are counted apart. Any other difference fails.
# The input lag search's numbers are printed for both (3 and 2 frames in 3rd Strike), from two runs more with its
# readout on (drawn in the picture, it is left out of the two above).
#
#   cps3recomp/tools/check_one_frame_less.sh ROMSET [FRAMES]   (from the top of the repository, after a build; GAME=<id>, the first game unless said)
set -eu
ROM=${1:?usage: check_one_frame_less.sh ROMSET [FRAMES]}
frames=${2:-3600}
GAME=${GAME:-$(python3 "$(dirname "$0")/gamecfg.py" --first)}
TOP=$(cd "$(dirname "$0")/../.." && pwd)
BIN=${BIN:-$TOP/build/$GAME/$GAME}
work=${OUT:-$TOP/work/$GAME/check} # (OUT=DIR: its files there)
mkdir -p "$work"
run() { # name, then the program's arguments
    name=$1; shift
    rm -f "$work/less-eeprom.bin"
    : > "$work/less-settings.ini"
    CPS3RECOMP_SHOWN_LOG="$work/less-$name-shown.txt" "$BIN" --rom "$ROM" --headless --frames "$frames" \
        --settings "$work/less-settings.ini" --eeprom "$work/less-eeprom.bin" --hash-log "$work/less-$name.txt" "$@" \
        2> "$work/less-$name.err" || { echo "FAILED: the $name run stopped"; cat "$work/less-$name.err"; exit 1; }
}
movie="$work/less-movie.txt"
run record --auto "11:0:2" --record "$movie"
run off --movie "$movie"
run on --movie "$movie" --features one_frame_less
# (the input lag search apart: its readout is drawn in the picture, and says another number with it on)
run lag-off --movie "$movie" --features input_lag
run lag-on --movie "$movie" --features input_lag,one_frame_less
status=0
if cmp -s "$work/less-off.txt" "$work/less-on.txt"; then
    echo "ok: every frame's state the same over $frames frames"
else
    echo "FAILED: the state differs first at frame $(diff "$work/less-off.txt" "$work/less-on.txt" | grep '^<' | head -1 | cut -d' ' -f2)"
    status=1
fi
# (frame N's picture with it on against frame N+1's with it off; a difference where the controls changed at N, by the
# movie, is a guess)
awk 'FILENAME == ARGV[1] { if ($1 ~ /^[0-9]+$/) moved[$1] = 1; next }
     FILENAME == ARGV[2] { off[$1] = $2; next }
     ($1 + 1) in off { n++; if ($2 != off[$1 + 1]) { if ($1 in moved) guess++; else { bad++; list = list " " $1 } } }
     END { printf "%d %d %d%s\n", n, guess, bad, list }' "$movie" "$work/less-off-shown.txt" "$work/less-on-shown.txt" > "$work/less-pictures.txt"
read -r compared guessed bad list < "$work/less-pictures.txt" || true
if [ "${bad:-0}" = 0 ]; then
    echo "ok: $((compared - guessed)) of $compared pictures the board's next; $guessed guessed (the controls changed)"
else
    echo "FAILED: $bad of $compared pictures are not the board's next, the controls unchanged (frames$list)" | cut -c1-400
    status=1
fi
for side in off on; do
    printf '%s: ' "$side"
    grep -h "input lag:" "$work/less-lag-$side.err" | tail -1 || echo "the game's own lag was not found (no fight?)"
done
exit $status
