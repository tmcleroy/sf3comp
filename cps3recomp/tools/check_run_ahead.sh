#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp); from cps2recomp's tools/check_run_ahead.sh.
#
# Run-ahead (port/main.cpp, Port::RunAhead; port/auto_ahead.h) only changes what is shown: the game runs exactly as
# without it. Made-up play is recorded as a movie and run straight; then again with run-ahead on, and every frame's
# state hash (the picture's too: it is taken before the frames ahead) must be the same as the straight run's:
#   1. 3 frames, never past the game's own lag once the input lag search has found it in a fight;
#   2. Auto, its level forced through every change (CPS3RECOMP_AHEAD_FORCE_CYCLE: 0, 3, 1, 0, 2, 3, 1, 2, every 7 ticks);
#   3. Auto as it chooses, by the time the frames take here.
# A difference is something run-ahead leaves changed that the state does not hold. The lag found is printed.
#
#   cps3recomp/tools/check_run_ahead.sh ROMSET [FRAMES]   (from the top of the repository, after a build; GAME=<id>, the first game unless said)
set -eu
ROM=${1:?usage: check_run_ahead.sh ROMSET [FRAMES]}
frames=${2:-6000}
GAME=${GAME:-$(python3 "$(dirname "$0")/gamecfg.py" --first)}
TOP=$(cd "$(dirname "$0")/../.." && pwd)
BIN=${BIN:-$TOP/build/$GAME/$GAME}
work=${OUT:-$TOP/work/$GAME/check} # (OUT=DIR: its files there)
mkdir -p "$work"
: > "$work/ahead-settings.ini"
run() { # name, then the program's arguments
    name=$1; shift
    rm -f "$work/ahead-eeprom.bin"
    "$BIN" --rom "$ROM" --headless --frames "$frames" --settings "$work/ahead-settings.ini" \
        --eeprom "$work/ahead-eeprom.bin" --hash-log "$work/$name.txt" "$@" 2> "$work/$name.err" || {
        echo "FAILED: the $name run stopped"; cat "$work/$name.err"; exit 1; }
}
status=0
same() { # what, run
    if cmp -s "$work/ahead-straight.txt" "$work/$2.txt"; then
        echo "ok: $1: every frame's state the same over $frames frames"
    else
        echo "FAILED: $1: first difference at frame $(diff "$work/ahead-straight.txt" "$work/$2.txt" | grep '^<' | head -1 | cut -d' ' -f2)"
        status=1
    fi
}
movie="$work/ahead-movie.txt"
run ahead-record --auto "11:0:2" --record "$movie"
run ahead-straight --movie "$movie"
run ahead-three --movie "$movie" --features run_ahead=3
same "run-ahead 3 frames" ahead-three
(CPS3RECOMP_AHEAD_FORCE_CYCLE=7 CPS3RECOMP_AHEAD_LOG=1; export CPS3RECOMP_AHEAD_FORCE_CYCLE CPS3RECOMP_AHEAD_LOG
 run ahead-cycle --movie "$movie" --features run_ahead=auto)
same "Auto through every level" ahead-cycle
run ahead-auto --movie "$movie" --features run_ahead=auto
same "Auto as it chooses" ahead-auto
grep -h "input lag:" "$work/ahead-three.err" || echo "note: the game's own lag was not found in this run (no fight?)"
grep -h "run-ahead auto: [0-9]* frames" "$work/ahead-cycle.err" "$work/ahead-auto.err" || true
exit $status
