// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp).
//
// Run-ahead's Auto (port/auto_ahead.h) on made-up frame times: up a level after 3 s when the next fits, not when it
// does not, down at once on a stretch of late frames, not for a stray one, a step up taken back waits longer before the
// next, and never past the cap (the game's own lag). No game data. Run by tools/ci_smoke.sh.
#include "../port/auto_ahead.h"

#include <cstdio>
#include <cstdlib>

namespace {

int failed = 0;

void Expect(bool ok, const char *what) {
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    failed += !ok;
}

// (n frames of `host` ms, `board` ms of it a board frame's work, the rest the frame's other work)
void Run(port::AutoAhead &a, int n, double host, double board) {
    for (int i = 0; i < n; i++) {
        a.Frame(host, host - board, board);
    }
}

} // namespace

int main() {
    constexpr double kFrame = 16.78; // (the board's frame: 59.59 Hz)
    constexpr int kMost = port::AutoAhead::kMost;
    {
        // (a fast machine: 1 ms of other work, 2 of a board frame: 1 + 2x2, 1 + 3x2 and 1 + 4x2 fit in 14.2)
        port::AutoAhead a(kFrame);
        a.Reset();
        Run(a, 179, 3, 2);
        Expect(a.Level() == 0, "no step up before 3 s");
        Run(a, 1, 3, 2);
        Expect(a.Level() == 1, "up to 1 after 3 s, the next fitting");
        Run(a, 180, 5, 2);
        Expect(a.Level() == 2, "up to 2 after 3 s more");
        Run(a, 180, 7, 2);
        Expect(a.Level() == 3, "up to 3 after 3 s more");
        Run(a, 1000, 9, 2);
        Expect(a.Level() == kMost, "never past the most");
        // (a heavy stretch: frames over the board's frame)
        Run(a, 2, 20, 9);
        Expect(a.Level() == 3, "two late frames: still 3");
        Run(a, 1, 20, 9);
        Expect(a.Level() == 2, "the third in half a second: down to 2");
        Run(a, 6, 20, 9);
        Expect(a.Level() == 0, "three more each: down to 0");
        Run(a, 400, 15, 9);
        Expect(a.Level() == 0, "heavy, under the board's frame: 1 + 2x9 does not fit, stays at 0");
        Expect(a.Ups() == 3 && a.Downs() == 3, "three up, three down");
    }
    {
        // (stray late frames, one every 40 frames: no step down)
        port::AutoAhead a(kFrame);
        a.Reset();
        Run(a, 540, 3, 2);
        Expect(a.Level() == 3, "at 3");
        for (int i = 0; i < 40; i++) {
            Run(a, 39, 4, 2);
            Run(a, 1, 25, 2);
        }
        Expect(a.Level() == 3, "a late frame every 40: stays at 3");
    }
    {
        // (6 ms a board frame: 1 + 2x6 = 13 fits, 1 + 3x6 = 19 does not)
        port::AutoAhead a(kFrame);
        a.Reset();
        Run(a, 2000, 7, 6);
        Expect(a.Level() == 1, "6 ms a board frame: 1, never 2");
    }
    {
        // (a step up taken back within 10 s: the next waits twice as long, and again)
        port::AutoAhead a(kFrame);
        a.Reset();
        Run(a, 180, 3, 2);
        Expect(a.Level() == 1 && a.Hold() == 180, "up to 1");
        Run(a, 3, 20, 9);
        Expect(a.Level() == 0 && a.Hold() == 360, "taken back: the wait 6 s");
        Run(a, 359, 3, 2);
        Expect(a.Level() == 0, "not up before 6 s");
        Run(a, 1, 3, 2);
        Expect(a.Level() == 1, "up after 6 s");
        Run(a, 3, 20, 9);
        Expect(a.Hold() == 720, "taken back again: 12 s");
        for (int i = 0; i < 10; i++) {
            Run(a, a.Hold(), 3, 2);
            Run(a, 3, 20, 9);
        }
        Expect(a.Hold() == port::AutoAhead::kHoldMost, "the wait at most 30 s");
        Run(a, 3600, 3, 2);
        Expect(a.Level() == 2, "back up once nothing is late");
        Run(a, 7200, 3, 2);
        Expect(a.Hold() == 180, "a minute settled: the wait back to 3 s");
    }
    {
        // (the frame's own time over the board's while the board frames are cheap: the frame's other work, the GPU say)
        port::AutoAhead a(kFrame);
        a.Reset();
        Run(a, 1000, 13, 2);
        Expect(a.Level() == 0, "11 ms of other work: 11 + 2x2 does not fit, stays at 0");
    }
    {
        // (online: a rollback's frames are in the frame's other work, so a stretch of them stops a step up and steps down)
        port::AutoAhead a(kFrame);
        a.Reset();
        Run(a, 180, 3, 2);
        Expect(a.Level() == 1, "up to 1 with no rollbacks");
        for (int i = 0; i < 400; i++) {
            a.Frame(i % 2 ? 18 : 3, i % 2 ? 14 : 1, 2); // (every other frame runs 6 more frames again: 18 ms, 14 of other work)
        }
        Expect(a.Level() == 0, "rollbacks making frames late step it down");
        Run(a, 400, 11, 2); // (rollbacks every frame, 9 ms of other work: 9 + 2x2 = 13 fits in 14.2)
        Expect(a.Level() == 1, "a steady cost that fits steps up again");
    }
    {
        // (the cap: what run-ahead can hide, the game's own lag less 1; Auto never up past it, and at once down to it when it
        // is found lower)
        port::AutoAhead a(kFrame);
        a.Reset();
        a.Cap(port::AutoCap(-1));
        Expect(a.Capped() == 1, "the game's lag not found: at most 1");
        Run(a, 1500, 3, 2);
        Expect(a.Level() == 1, "unknown lag: stays at 1 on a fast machine");
        a.Cap(port::AutoCap(3));
        Run(a, 360, 3, 2);
        Expect(a.Level() == 3, "3 to hide (a lag of 4): up to 3");
        a.Cap(port::AutoCap(2));
        const bool changed = a.Frame(3, 1, 2);
        Expect(changed && a.Level() == 2, "less to hide than the level: down to it at once");
        Run(a, 1500, 3, 2);
        Expect(a.Level() == 2, "never past 2 to hide");
        a.Cap(port::AutoCap(40));
        Expect(a.Capped() == kMost, "more than 3 to hide caps at 3");
    }
    printf(failed ? "check-auto-ahead: %d FAILED\n" : "check-auto-ahead: all ok\n", failed);
    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
