#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp).
"""Carries routine and table addresses from one revision of a game over to another, built again from nearly the same
source: every routine is somewhere else, so its branches to others and its literal pool differ, and nothing else does.

  revmap.py FUNCTIONS FROM_PROGRAM TO_PROGRAM ADDRESS[:SIZE]...

FUNCTIONS: the first one's routines (work/<game>/functions.tsv: tools/names.py fetch). PROGRAM: each one's deciphered
program at 06000000 (<game>-headless ROMSET --frames 1 --dump DIR: DIR/program.bin). Each routine is looked for by its
instructions, what moves with the program left out: the offsets of bra and bsr, and the pool's longs, whatever they
hold. A routine is taken only where exactly one place matches.

An address of a routine: its place in the other program. Any other (a table, a place inside a routine): for a place
inside a routine, the same place of its twin; for a table, what the twins' literals say (the same load of the same
routine's twin), with the votes for and against. With a SIZE: the hash of that many bytes there (runtime/lift.h). "none"
where nothing, or more than one place, matches: the revision changed it, or it is one of several the same.

A routine's place says that its code is the same, not that what it calls is.
"""
import bisect
import os
import re
import struct
import sys
from collections import Counter, defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from names import Names  # noqa: E402

BASE = 0x06000000


def fnv(data):
    h = 0xCBF29CE484222325
    for b in data:
        h = ((h ^ b) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def shape(program, start, size, loose):
    """A routine as a pattern of bytes, and the places of its literal loads. `loose`: its code before its first literal
    only, the literals' offsets left out too (a routine at another place in its four bytes has its pool two bytes nearer
    or further)."""
    out, loads, pool = [], [], set()
    end = size
    for off in range(0, size, 2):
        op = struct.unpack_from(">H", program, start - BASE + off)[0]
        if loose and off >= end:
            break
        if off in pool:
            out.append(b"..")
            continue
        kind = op >> 12
        if kind in (0xA, 0xB): # bra, bsr: where to
            out.append(b"[" + re.escape(bytes([kind << 4])) + b"-" + re.escape(bytes([(kind << 4) | 15])) + b"].")
            continue
        if kind == 0xD: # mov.l @(disp,pc)
            at = ((start + off) & ~3) + 4 + (op & 0xFF) * 4 - start
            loads.append(off)
            pool.update((at, at + 2))
            end = min(end, at)
        elif kind == 9: # mov.w @(disp,pc)
            end = min(end, off + 4 + (op & 0xFF) * 2)
        if loose and (kind in (9, 0xD) or op >> 8 == 0xC7):
            out.append(re.escape(bytes([op >> 8])) + b".")
            continue
        out.append(re.escape(struct.pack(">H", op)))
    return b"".join(out), loads


def literal(program, pc):
    """What the mov.l @(disp,pc) at `pc` loads."""
    op = struct.unpack_from(">H", program, pc - BASE)[0]
    at = (pc & ~3) + 4 + (op & 0xFF) * 4 - BASE
    return struct.unpack_from(">I", program, at)[0] if at + 4 <= len(program) else None


def main():
    args = sys.argv[1:]
    if len(args) < 4:
        sys.exit(__doc__)
    a, b = open(args[1], "rb").read(), open(args[2], "rb").read()
    table = Names(args[0])
    places, votes, moved = {}, defaultdict(Counter), set()
    starts = sorted(s for s in table.starts if s >= BASE)
    code_end = max(starts) - BASE + 0x40000
    for start in starts:
        size = table.routines[start][0]
        if size < 8:
            continue
        for loose in (False, True):
            pattern, loads = shape(a, start, size, loose)
            if len(pattern) < 24:
                continue
            find = re.compile(pattern, re.S)
            hits = [h for h in (m.start() for m in find.finditer(b, 0, code_end)) if h % 2 == 0]
            if not loose:
                hits = [h for h in hits if (h - (start - BASE)) % 4 == 0]
            if len(hits) == 1:
                break
        else:
            continue
        places[start] = BASE + hits[0]
        if loose:
            moved.add(start)
        for off in loads:
            x, y = literal(a, start + off), literal(b, BASE + hits[0] + off)
            if x is not None and y is not None:
                votes[x][y] += 1
    print("# %d of %d routines placed" % (len(places), len(starts)))
    for word in args[3:]:
        text, _, size = word.partition(":")
        address = int(text, 16)
        to, how = None, ""
        if address in places:
            to, how = places[address], "routine (by its code before its literals)" if address in moved else "routine"
        elif votes.get(address):
            (to, n), *others = votes[address].most_common()
            how = "literal, %d for, %d against" % (n, sum(c for _, c in others))
        else:
            k = bisect.bisect_right(starts, address) - 1
            if k >= 0 and address < starts[k] + table.routines[starts[k]][0] and starts[k] in places:
                to, how = places[starts[k]] + address - starts[k], "inside %08X" % starts[k]
        name = table.routines[address][1] if address in table.routines else ""
        if to is None:
            print("%08X none %s" % (address, name))
            continue
        line = "%08X %08X %s" % (address, to, how)
        if size:
            n = int(size, 0)
            line += " size 0x%X hash 0x%016Xull" % (n, fnv(b[to - BASE:to - BASE + n]))
        print(line, name)


if __name__ == "__main__":
    main()
