#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp).
"""3rd Strike's own speed, stage by stage, against a CPS-3 board's.

Coin-Op Collection's CPS-3 Test ROM (its section 9) has Ryu fight Ken on each stage, both players holding up, and over 600
frames takes the passes the game's scheduler has to spare in a frame and when the frame's work ends, on a 95682A-2 main
board. This plays the same fight here (the interpreter, with the arcade timing) and compares. The board's numbers were
read off the article's chart, which is small: its last digit may be wrong.

  tools/timing/stage_speed.py HEADLESS ROMSET [--limit PERCENT] [--stages 0,1,...] [--jobs N]

The test's own code takes some of the board's time (its routine in the vertical blank, its count each pass), so the port
is expected a little quicker: about 1% less work a frame. Exits 1 if any stage's work is further off than the limit.
"""
import argparse
import concurrent.futures
import os
import re
import subprocess
import sys

# stage: (its place in the game's list, the board's spare passes a frame, the end of its work in ticks of 8 cycles)
BOARD = {
    "Gill": (0, 201.07, 30968), "Alex": (1, 191.94, 31917), "Ryu": (2, 198.19, 31266), "Yun": (3, 196.48, 31447),
    "Dudley": (4, 192.28, 31887), "Necro": (5, 203.84, 30756), "Hugo": (6, 191.82, 31937), "Ibuki": (7, 188.57, 32279),
    "Elena": (8, 178.70, 33307), "Oro": (9, 193.13, 31798), "Yang": (10, 201.43, 30895), "Ken": (11, 196.39, 31455),
    "Sean": (12, 195.36, 31561), "Urien": (13, 208.35, 30295), "Gouki": (14, 201.24, 30948), "Chun-Li": (16, 173.19, 34003),
    "Makoto": (17, 175.32, 33676), "Twelve": (19, 177.37, 33462), "Remy": (20, 173.75, 33835),
}
FIRST, COUNT = 1930, 600  # (the fight's frames measured)
PASSES = "02007F0C"       # the scheduler's passes this frame (3rd Strike, 990512)


def run(headless, romset, stage):
    holds = ["900-905:coin1", "930-935:coin1", "960-965:coin2", "990-995:coin2", "1030-1035:start1"]
    holds += [f"{t}-{t + 5}:start2" for t in (1060, 1100, 1140, 1180, 1220)]
    holds += [f"{t}-{t + 5}:p1lp+p2lp" for t in range(1290, 1700, 80)]
    holds += ["1900-9999:p1up+p2up"]
    command = [headless, romset, "--cpu", "interp", "--frames", str(FIRST + COUNT + 10)]
    for h in holds:
        command += ["--hold", h]
    command += ["--poke", f"11387=2,11388=b,154F5={stage:x}"]  # (Ryu, Ken, the stage)
    env = dict(os.environ, CPS3RECOMP_SPEED_LOG=PASSES, CPS3RECOMP_BUS_TIMING="1")
    text = subprocess.run(command, env=env, stderr=subprocess.PIPE, stdout=subprocess.DEVNULL, text=True, check=True).stderr
    rows = [tuple(map(int, m)) for m in re.findall(r"^SPEED (\d+) (\d+) (\d+) \d+$", text, re.M)]
    rows = [r for r in rows if FIRST <= r[0] < FIRST + COUNT]
    if len(rows) < COUNT * 9 // 10:
        raise RuntimeError(f"stage {stage}: {len(rows)} of {COUNT} frames counted")
    return sum(r[2] for r in rows) / len(rows), sum(r[1] for r in rows) / len(rows) / 8


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("headless")
    p.add_argument("romset")
    p.add_argument("--limit", type=float, default=2.0)
    p.add_argument("--stages", help="places in the game's list, by commas (default: all of the board's)")
    p.add_argument("--jobs", type=int, default=4)
    a = p.parse_args()
    wanted = {int(s) for s in a.stages.split(",")} if a.stages else None
    stages = {n: b for n, b in BOARD.items() if wanted is None or b[0] in wanted}
    far = 0
    print("stage     passes: board    port            work (ticks): board    port")
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as pool:
        results = {n: pool.submit(run, a.headless, a.romset, b[0]) for n, b in stages.items()}
        for name, (_, passes, work) in stages.items():
            got, ended = results[name].result()
            off = 100 * (ended / work - 1)
            far += abs(off) > a.limit
            print(f"{name:8s}       {passes:7.2f} {got:7.2f} {100 * (got / passes - 1):+6.2f}%              {work:6d}  {ended:6.0f} {off:+6.2f}%")
    print(f"{len(stages) - far} of {len(stages)} stages' work within {a.limit:g}% of the board's")
    return far > 0


if __name__ == "__main__":
    sys.exit(main())
