#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy
#
# The model viewer (src/model.cpp): each character reached and run through every animation it has, one after another,
# until the list comes round to its first; then an animation saved whole. It fails if the round is lost on the way, if the
# list never comes round, if the game's record is not at the frame the viewer shows, if animations have nothing drawn
# (more than EMPTY of them, 12: some are only sounds and effects), or if nothing is saved.
#
#   games/sfiii3/checkmodel.sh ROM [BUILD [CHARACTERS]]     (BUILD: build/$GAME; GAME: sfiii3, or sfiii3n or sfiii4n)
#
# CHARACTERS: how many (21, all). FIRST=n: from character n on. JOBS=n: n at a time (3). FRAMES=n: where a run is given
# up (90000; it ends by itself once the list has come round).
ROM=${1:?usage: checkmodel.sh ROM [BUILD [CHARACTERS]]}
GAME=${GAME:-sfiii3}
BUILD=${2:-build/$GAME}
COUNT=${3:-21}
FIRST=${FIRST:-0}
FRAMES=${FRAMES:-90000}
case $ROM in /*) ;; *) ROM=$PWD/$ROM ;; esac
case $BUILD in /*) ;; *) BUILD=$PWD/$BUILD ;; esac
[ -x "$BUILD/$GAME" ] || { echo "checkmodel.sh: no program at $BUILD/$GAME"; exit 2; }
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
one() {
    mkdir -p "$out/$1"
    SFIII3_REPORT_MODEL=1 nice -n 10 "$BUILD/$GAME" --rom "$ROM" --headless --frames "$FRAMES" --settings "$out/$1/settings.ini" \
        --eeprom "$out/$1/eeprom.bin" --features "skip_intro=1,free_play=1,model_character=$1,model_background=21,model_all=1" \
        --keys 30:cmodel_start > "$out/$1.log" 2> "$out/$1.err"
}
bad=0
say() {
    log="$out/$1.log"
    said=$(awk '/^model: [A-Z][0-9]/{n++; if ($3 > 4 && $4 >= $3) {empty++; names = names " " $2}} END {print n + 0, empty + 0 names}' "$log")
    count=${said%% *} rest=${said#* }
    empty=${rest%% *}
    astray=$(grep '^model: astray' "$log" | cut -d' ' -f3 | sort | uniq -c | awk '$1 > 2 {print $2}' | tr '\n' ' ')
    saved=$(find "$out/$1" -name animation.json | wc -l | tr -d ' ')
    why=
    if grep -q '^model: lost' "$log"; then
        why="; the round was lost"
    elif ! grep -q '^model: round' "$log"; then
        why="; the list did not come round in $FRAMES frames"
    fi
    [ "$count" -ge 50 ] || why="$why; few animations"
    [ "$empty" -le "${EMPTY:-12}" ] || why="$why; nothing drawn in $empty:${rest#"$empty"}"
    [ -z "$astray" ] || why="$why; not at the frame shown in: $astray"
    { grep -q 'model viewer: SAVED' "$out/$1.err" && [ "$saved" = 1 ]; } || why="$why; not saved"
    if [ -z "$why" ]; then
        echo "$GAME character $1: ok ($count animations, $empty with nothing drawn)"
    else
        echo "$GAME character $1: FAIL ($count animations: ${why#; })"; bad=1
    fi
}
c=$FIRST
while [ "$c" -lt "$COUNT" ]; do
    n=0 these=
    while [ "$n" -lt "${JOBS:-3}" ] && [ "$c" -lt "$COUNT" ]; do
        one "$c" & these="$these $c" c=$((c + 1)) n=$((n + 1))
    done
    wait
    for t in $these; do say "$t"; done
done
exit $bad
