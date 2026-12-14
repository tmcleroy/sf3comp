#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp).
"""The SH-2's bus against a real board's numbers (docs/TIMING.md, "How it was checked").

Coin-Op Collection measured a 95682A-2 main board with a test ROM of their own and published, probe by probe, how many
times a loop of 16 accesses goes round in a frame. Their ROM is not public: the loops here are written again from the
probes' names and the cycles a lap they come to, run by the port as its bench program (CPS3RECOMP_BENCH), and each
lap's cycles compared with the board's.

  cps3recomp/tools/timing/board_bench.py HEADLESS ROMSET [--limit PERCENT]
"""
import os
import struct
import subprocess
import sys
import tempfile

N = 1024  # passes of each loop
CODE, RAM, FLASH = 0x02070000, 0x02070000, 0x06F00000
STATUS = 0x0207FFF0

# The board's laps a frame, and the cycles a frame leaves a loop: the cached loop's lap is 19 cycles (16 NOPs, an add
# and a branch), which gives the frame less what the vertical blank's interrupt takes of it
NOP_LAPS = 21978.18
LEFT = 19 * NOP_LAPS


def loads(size, r=1):
    return {1: 0x6000, 2: 0x6001, 4: 0x6002}[size] | 4 << 8 | r << 4


def stores(size, r=1):
    return {1: 0x2000, 2: 0x2001, 4: 0x2002}[size] | r << 8 | 3 << 4


NOP = 0x0009
# (BCR1, WCR) as the game sets them, and as the "slow bus" probes must (they come to 8 states a bus cycle of work RAM
# and no idle cycles after it, the SIMMs as they were): area 1 with a long wait of 5
GAME, SLOW = (0x0020, 0xAA57), (0x00A0, 0xA25F)
# name, the board's laps a frame, where it runs, the pointer, the 16 operations, (WCR)
PROBES = [
    ("01 NOP cached", 21978.18, "ram", 0, [NOP] * 16),
    ("02 NOP through", 6526.23, "flash through", 0, [NOP] * 16),
    ("03 16 KB of NOPs", 14.56, "flash", 0, "sequence"),
    ("06 line fill", 9472.82, "ram", 0x06100000, "fill"),
    ("07 SIMM read", 4261.01, "ram", 0x26100000, [loads(4)] * 16),
    ("09 boot ROM read", 896.09, "ram", 0x20000100, [loads(4)] * 16),
    ("10 work RAM read", 2461.96, "ram", 0x22020000, [loads(4)] * 16),
    ("11 work RAM write", 3086.34, "ram", 0x22020000, [stores(4)] * 16),
    ("12 work RAM word read", 4084.85, "ram", 0x22020000, [loads(2)] * 16),
    ("13 work RAM byte read", 4083.52, "ram", 0x22020000, [loads(1)] * 16),
    ("14 work RAM byte write", 6172.70, "ram", 0x22020000, [stores(1)] * 16),
    ("16 char RAM read", 652.48, "ram", 0x24100000, [loads(4)] * 16),
    ("17 char RAM write", 652.48, "ram", 0x24100000, [stores(4)] * 16),
    ("18 sprite RAM read", 1188.96, "ram", 0x24010000, [loads(4)] * 16),
    ("19 sprite RAM write", 1304.95, "ram", 0x24010000, [stores(4)] * 16),
    ("20 colour RAM read", 1449.87, "ram", 0x24080000, [loads(4)] * 16),
    ("21 colour RAM write", 1609.74, "ram", 0x24080000, [stores(4)] * 16),
    ("22 graphics read", 2344.72, "ram", 0x24200000, [loads(2)] * 16),
    ("23 video register read", 5092.46, "ram", 0x240C000C, [loads(2)] * 16),
    ("24 video register write", 6524.74, "ram", 0x240C0000, [stores(2)] * 16),
    ("25 text RAM read", 1386.82, "ram", 0x25040000, [loads(2)] * 16),
    ("26 text RAM write", 1434.22, "ram", 0x25040000, [stores(2)] * 16),
    ("27 sound register read", 2491.26, "ram", 0x240E0000, [loads(2)] * 16),
    ("28 sound register write", 3736.90, "ram", 0x240E0000, [stores(2)] * 16),
    ("29 controls read", 5092.45, "ram", 0x25000000, [loads(2)] * 16),
    ("30 coin counter write", 6524.78, "ram", 0x25000008, [stores(2)] * 16),
    ("31 work RAM read, slow", 1523.30, "ram", 0x22020000, [loads(4)] * 16, SLOW),
    ("32 work RAM write, slow", 1630.43, "ram", 0x22020000, [stores(4)] * 16, SLOW),
    ("33 work RAM byte read, slow", 2858.81, "ram", 0x22020000, [loads(1)] * 16, SLOW),
]


class Program:
    """A few instructions put together by hand, with the literals after them"""

    def __init__(self, origin):
        self.origin, self.words, self.fixes = origin, [], []

    def op(self, *words):
        self.words += words

    def lit(self, rn, value):
        self.fixes.append((len(self.words), value & 0xFFFFFFFF))
        self.op(0xD000 | rn << 8)

    def align(self):
        while (self.origin + len(self.words) * 2) & 15:
            self.op(NOP)

    def image(self):
        while len(self.words) & 1:
            self.op(NOP)
        values = sorted({v for _, v in self.fixes})
        pool = len(self.words) * 2
        for at, v in self.fixes:
            disp = (pool + values.index(v) * 4 - (at * 2 + 4 & ~3)) // 4
            assert 0 <= disp < 256, "a literal too far"
            self.words[at] |= disp
        return struct.pack(">%dH" % len(self.words), *self.words) + b"".join(struct.pack(">I", v) for v in values)


def loop(p, ops):
    """`ops` (16 of them) N times: the last in the branch's slot, so that a lap is 18 instructions, 19 cycles of them"""
    top = len(p.words)
    p.op(*ops[:-1])
    p.op(0x4010 | 6 << 8)  # dt r6
    at = len(p.words)
    p.op(0x8F00 | ((top - (at + 2)) & 0xFF))  # bf/s top
    p.op(ops[-1])


def passes(probe):
    return 16 if probe[4] == "sequence" else N


def program(probe):
    name, _, where, pointer, ops = probe[:5]
    bcr1, wcr = probe[5] if len(probe) > 5 else GAME
    p = Program(CODE + 0x10)
    for address, value in ((0xFFFFFFE0, 0xA55A0000 | bcr1), (0xFFFFFFE4, 0xA55A00E8), (0xFFFFFFE8, 0xA55A0000 | wcr)):
        p.lit(1, address)
        p.lit(2, value)
        p.op(0x2122)
    p.lit(1, 0xFFFFFE92)  # the cache: on, emptied
    p.op(0xE211, 0x2120)
    p.op(0xE307)
    p.lit(14, STATUS)
    p.lit(1, pointer)
    p.lit(6, passes(probe))
    p.op(0xE001)
    flash = b""
    if where != "ram":
        p.lit(7, FLASH | (0x20000000 if where == "flash through" else 0))
        p.op(0x2E02)  # the status
        if ops == "sequence":  # 8 K instructions in a line, every line of the cache missed
            p.align()
            p.op(0x470B, NOP, 0x4610, 0x8BFB)  # jsr @r7; nop; dt r6; bf
        else:
            p.op(0x470B, NOP)
        f = Program(FLASH)
        if ops == "sequence":
            f.op(*[NOP] * 8190)
        else:
            loop(f, ops)
        f.op(0x000B, NOP)
        flash = f.image()
    else:
        p.op(0x2E02)
        p.align()
        if ops == "fill":  # a line of the SIMMs a lap
            ops = [0x6216] + [NOP] * 14 + [0x710C]  # mov.l @r1+,r2 ... add #12,r1
        loop(p, ops)
    p.op(0xE002, 0x2E02, 0xAFFE, NOP)
    body = bytes(16) + p.image()
    return body + bytes(0xF000 - len(body)) + flash


def run(binary, rom, probe, folder):
    path = os.path.join(folder, "bench.bin")
    with open(path, "wb") as f:
        f.write(program(probe))
    env = dict(os.environ, CPS3RECOMP_BENCH=path, CPS3RECOMP_BUS_TIMING="1")
    out = subprocess.run([binary, rom, "--cpu", "interp", "--frames", "6"], env=env, capture_output=True, text=True).stderr
    times = [int(line.split("cycle=")[1]) for line in out.splitlines() if line.startswith("STATUS")]
    return (times[1] - times[0]) / passes(probe) if len(times) > 1 else float("nan")


def main():
    args = sys.argv[1:]
    limit = float(args[args.index("--limit") + 1]) if "--limit" in args else 1.0
    binary, rom = args[0], args[1]
    off = []
    with tempfile.TemporaryDirectory() as folder:
        for probe in PROBES:
            board, port = LEFT / probe[1], run(binary, rom, probe, folder)
            # (laps a frame, the port's against the board's: faster is more)
            percent = (board / port - 1) * 100 if port == port else float("nan")
            off.append(abs(percent) if percent == percent else 1e9)
            print("%-28s board %7.2f cycles a lap, the port %7.2f  %+8.2f%%" % (probe[0], board, port, percent))
    within = sum(o <= limit for o in off)
    print("board bench: %d of %d within %g%%, %.2f%% off on average" % (within, len(off), limit, sum(off) / len(off)))
    sys.exit(0 if within == len(off) else 1)


if __name__ == "__main__":
    main()
