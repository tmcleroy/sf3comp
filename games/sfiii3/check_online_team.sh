#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of sf3comp.
#
# The online tag team battle in rounds, between two copies of the game on this machine (as check_online.sh runs them:
# late and lost packets, made-up play), in both styles at once, everybody's health held low so that the rounds go by
# quickly. In each: a team with nobody left wins a round and not the match, the next round comes on with both teams' first
# fighters and without the board started again (it was: players saw the whole thing restart after the first round),
# the match is won by the board's two rounds, counts once in the set, and only then does the next match begin; and
# both sides' state hashes are the same throughout.
#
#   games/sfiii3/check_online_team.sh ROM [BUILD]     (BUILD: build/sfiii3; FRAMES: 4500, 75 seconds at the
#   board's pace; SEEDS: the made-up play's, HOST:JOIN, 11:12; WORK: where the logs go, work/sfiii3/online-team; SHOTS=N: a picture every N frames there too)
set -u
rom=${1:?usage: check_online_team.sh ROM [BUILD]}
exe=${2:-build/sfiii3}/sfiii3
frames=${FRAMES:-4500}
seeds=${SEEDS:-11:12}
out=${WORK:-work/sfiii3/online-team}
base=$((8900 + RANDOM % 900))
export SFIII3_BATTLE_LOG=1 SFIII3_BATTLE_LIFE=${LIFE:-2}

pair() { # NAME STYLE PORT
    local d=$out/$1
    rm -rf "$d"; mkdir -p "$d"
    side() { # host | join, then its arguments
        local n=$1; shift
        : > "$d/$n.ini"
        "$exe" --rom "$rom" --headless --frames "$frames" --settings "$d/$n.ini" --eeprom "$d/$n.eeprom" --hash-log "$d/$n.txt" \
            ${SHOTS:+--shot-every "$SHOTS:$d/$n-"} --net-fake 30:10:2 --net-service off "$@" 2> "$d/$n.err"
    }
    side host --auto ${seeds%:*}:0:1 --features "team_style=$2,team_1_1=3,team_1_2=4,team_2_1=7,team_2_2=17" --host "$3" \
        --net-command "400:mode=2:7" &
    sleep 1
    side join --auto ${seeds#*:}:0:1 --join "127.0.0.1:$3" --net-command "200:ready=1"
    wait
}
judge() { # NAME
    python3 - "$out/$1" "$1" <<'PY'
import re, sys
folder, name = sys.argv[1:]
bad = []
logs = {}
for side in ("host", "join"):
    text = open(f"{folder}/{side}.err", errors="replace").read()
    logs[side] = text
    # (a frame run again after a rollback says its line again: each kept once)
    lines = []
    for line in text.splitlines():
        if line.startswith("battle: ") and re.search(r"wins round|round \d on|the next tag team battle", line) and (not lines or lines[-1] != line):
            lines.append(line)
    rounds = [re.search(r"team (\d) wins round (\d): (\d)-(\d) of (\d)(, and the match)?", l) for l in lines]
    if not any(rounds):
        bad.append(f"{side}: no round won")
    for i, m in enumerate(rounds):
        if not m or i + 1 >= len(lines):
            continue
        most, need, ended = max(int(m[3]), int(m[4])), int(m[5]), bool(m[6])
        if ended != (most == need):
            bad.append(f"{side}: {lines[i]}")
        want = "the next tag team battle" if ended else f"round {int(m[2]) + 1} on: Ryu against Ibuki"
        if want not in lines[i + 1]:
            bad.append(f"{side}: after '{lines[i]}' came '{lines[i + 1]}'")
    if not any(m and m[6] for m in rounds):
        bad.append(f"{side}: no match won")
    matches = sum(1 for m in rounds if m and m[6])
    counted = len(re.findall(r"^online: player \d won the match", text, re.M))
    if not matches - 1 <= counted <= matches: # (the last perhaps not yet confirmed as the run ends)
        bad.append(f"{side}: {matches} matches won, {counted} counted in the set")
a, b = (open(f"{folder}/{side}.txt").read().splitlines() for side in ("host", "join"))
n = min(len(a), len(b))
if n < 3000 or a[:n] != b[:n]:
    bad.append(f"the two sides' {n} hashes differ" if n >= 3000 else f"only {n} frames played together")
for line in bad:
    print(f"FAILED: {name}: {line}")
if not bad:
    print(f"ok: {name}: rounds, then the match, the same {n} frames on both sides")
sys.exit(bool(bad))
PY
}
pair tag 0 "$base" & one=$!
pair knockout 1 $((base + 1)) & two=$!
wait $one $two
status=0
judge tag || status=1
judge knockout || status=1
exit $status
