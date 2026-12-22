#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp); its shape is cps2recomp's tools/collection.sh.
#
# The collection: one launcher for every game in games/ (recomp-common's launcher with LAUNCHER_COLLECTION;
# launcher/src/description.cpp), in build/collection/ with each game's program beside it. The games are built first,
# all in one folder (build/games, `cmake -DGAMES="<ids>"`: what they all have compiled once, each program in
# build/<id>/ with its translated code from work/<id>/gen, or none), then the launcher. Run from the repository's top;
# arguments are given to every CMake configure. The collection's name, app id and the like are the repository's
# collection.cfg.
#   B=folder           where the launcher and the programs go (build/collection)
#   GB=folder          where the games are built (GB/games) and their programs go (GB/<id>/: build)
#   SKIP_GAMES=1       build no game: take the programs that are in GB as they are (one that is not there is left
#                      out; the launcher still lists it, and says its program is missing)
#   UPDATE_REPO=owner/name   the launcher updates itself from that repository's releases (none unless said)
#   VERSION=x.y.z      the launcher's version (the file VERSION's unless said)
set -eu
B=${B:-build/collection}
GB=${GB:-build}
ids=$(python3 cps3recomp/tools/gamecfg.py --games)
app() { python3 cps3recomp/tools/gamecfg.py --app "$1"; }
games=""
mkdir -p "$B"
if [ -z "${SKIP_GAMES:-}" ]; then
    # (one folder for every game, GB/games, so what they all have is compiled once; each program in GB/<id>/)
    mkdir -p "$GB"
    cmake -S . -B "$GB/games" -G Ninja -DCMAKE_BUILD_TYPE=Release -DGAMES="$(echo $ids)" -DGAMES_OUT="$(cd "$GB" && pwd)" "$@" \
        | grep "$(app exe):" || true
    cmake --build "$GB/games" --target $ids
fi
for id in $ids; do
    games="$games${games:+;}$id"
    for exe in "$GB/$id/$id" "$GB/$id/$id.exe"; do
        if [ -f "$exe" ]; then
            # (only when it changed: the app is made again when a program is newer than its copy there)
            cmp -s "$exe" "$B/$(basename "$exe")" || cp -p "$exe" "$B/"
            echo "$id: $exe"
        fi
    done
done
cmake -S cps3recomp/launcher -B "$B/launcher" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_RUNTIME_OUTPUT_DIRECTORY="$(cd "$B" && pwd)" \
    -DCOLLECTION=ON -DGAMES="$games" -DGAME_NAME="$(app name)" -DGAME_EXE="$(app exe)" -DAPP_ID="$(app app_id)" \
    -DHOME_ENV="$(app home_env)" -DDISCLAIMER="$(app disclaimer)" -DCOLLECTION_SUBTITLE="$(app subtitle)" -DGAME_VERSION="${VERSION:-}" \
    -DUPDATE_REPO="${UPDATE_REPO:-}" "$@" > /dev/null
cmake --build "$B/launcher" --target launcher
echo "built $B/$(app exe)-launcher ($ids)"
