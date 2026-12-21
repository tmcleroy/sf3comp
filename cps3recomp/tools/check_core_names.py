#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp).
"""Whether the toolkit names no game: what a game is lives in games/<id>/ (its game.cfg, its src/) and the collection's
in collection.cfg, so that the toolkit takes any CPS-3 game as it is (and moves into MAMR's boards/cps3 as it is).

Looks through the toolkit's code (cps3recomp/, not its docs/, nor recomp-common/ and third_party/, which are copies of
others') for each game's id, ROM set and name (from games/*/game.cfg) and the collection's name and program
(collection.cfg), and through the top CMakeLists.txt (the repository's, so the collection's name may be there) for the
games'. Comments and copyright lines may name them (where a fact was first seen, say); code may not. Prints each place
and fails when there is one.

  check_core_names.py        (from anywhere: the repository is this file's)
"""

import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "cps3recomp", "tools"))
import gamecfg  # noqa: E402

COLLECTION = "the collection's "
SKIP_DIRS = {"docs", "recomp-common", "third_party", "__pycache__"}
C_LIKE = {".c", ".cpp", ".h", ".hpp", ".mm", ".java", ".kt"}
HASH_COMMENTS = {".sh", ".py", ".cmake", ".txt", ".toml", ".cfg", ".yml", ".yaml"}


def names():
    """What may not be named in code: (pattern, what it is)."""
    found = []
    for game in gamecfg.games():
        cfg = gamecfg.load(game)
        for word in {game, cfg.get("rom_set", ""), cfg.get("rom_parent", "")} - {""}:
            found.append((re.compile(r"(?<![A-Za-z0-9_])%s(?![A-Za-z0-9])" % re.escape(word), re.I), "%s's id or set" % game))
        for key in ("name", "title"):
            if cfg.get(key):
                found.append((re.compile(re.escape(cfg[key]), re.I), "%s's %s" % (game, key)))
    app = gamecfg.read(os.path.join(ROOT, "collection.cfg"))
    for key in ("name", "exe", "app_id"):
        if app.get(key):
            found.append((re.compile(r"(?<![A-Za-z0-9_])%s(?![A-Za-z0-9])" % re.escape(app[key]), re.I), COLLECTION + key))
    return found


def code_lines(path):
    """The file's lines with their comments taken out (as near as a check needs: // and /* */ in C-like files, # in
    the others; a comment marker inside a string is taken for one, which only ever hides code, never adds it)."""
    ending = os.path.splitext(path)[1].lower()
    base = os.path.basename(path)
    try:
        text = open(path, encoding="utf-8", errors="replace").read()
    except OSError:
        return []
    if ending in C_LIKE:
        text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
        return [re.sub(r"//.*", "", line) for line in text.split("\n")]
    if ending in HASH_COMMENTS or base in ("CMakeLists.txt",) or text.startswith("#!"):
        lines = []
        in_doc = False
        for line in text.split("\n"):
            stripped = line.strip()
            if ending == ".py" and stripped.startswith('"""'):
                # (a docstring: words, as a comment is)
                if not (stripped.count('"""') >= 2 and len(stripped) > 3):
                    in_doc = not in_doc
                lines.append("")
                continue
            if in_doc:
                lines.append("")
                continue
            lines.append(re.sub(r"(^|\s)#.*", "", line))
        return lines
    return []


def main():
    found = names()
    places = [os.path.join(ROOT, "CMakeLists.txt")]
    for top, dirs, files in os.walk(os.path.join(ROOT, "cps3recomp")):
        dirs[:] = sorted(d for d in dirs if d not in SKIP_DIRS)
        places += [os.path.join(top, f) for f in sorted(files)]
    bad = 0
    for path in places:
        top = os.path.dirname(path) == ROOT
        for number, line in enumerate(code_lines(path), 1):
            if "Copyright" in line:
                continue
            for pattern, what in found:
                if top and what.startswith(COLLECTION):
                    continue
                if pattern.search(line):
                    print("%s:%d: names %s: %s" % (os.path.relpath(path, ROOT), number, what, line.strip()[:160]))
                    bad += 1
                    break
    if bad:
        print("check_core_names: %d line(s) of the toolkit name a game: its facts belong in games/<id>/" % bad)
        sys.exit(1)
    print("check_core_names: the toolkit names no game")


if __name__ == "__main__":
    main()
