// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp).
//
// Run-ahead's cap at the game's own lag (port/auto_ahead.h, AheadFrames): the frames run are the choice's (or Auto's
// level) but never more than run-ahead can hide (Port::Hideable: the game's own lag less 1), a
// fixed choice runs as chosen and Auto at most 1 until the lag is known. No game data. Run by tools/ci_smoke.sh.
#include "../port/auto_ahead.h"

#include <cstdio>
#include <cstdlib>

namespace {

int failed = 0;

void Expect(int got, int want, const char *what, int choice, int level, int lag) {
    const bool ok = got == want;
    printf("%s: %s (choice %d, level %d, to hide %d: %d frames)\n", ok ? "ok" : "FAIL", what, choice, level, lag, got);
    failed += !ok;
}

} // namespace

int main() {
    using port::AheadFrames;
    const int off = 0, autoAhead = port::kRunAheadAuto, one = 2, two = 3, three = 4, unknown = -1;
    // (the last argument is what run-ahead can hide: the game's own lag less 1; -1 not known)
    // Off runs none, whatever can be hidden and the level
    for (int hideable = -1; hideable <= 5; hideable++) {
        Expect(AheadFrames(off, 3, hideable), 0, "Off runs none", off, 3, hideable);
    }
    // A fixed choice runs as chosen until the lag is known, then never more than can be hidden
    Expect(AheadFrames(three, 0, unknown), 3, "3 frames, lag not known: 3", three, 0, unknown);
    Expect(AheadFrames(two, 0, unknown), 2, "2 frames, lag not known: 2", two, 0, unknown);
    Expect(AheadFrames(three, 0, 1), 1, "3 frames on a game that answers in 2 (1 to hide) runs 1", three, 0, 1);
    Expect(AheadFrames(three, 0, 0), 0, "3 frames on a game that answers in 1: none", three, 0, 0);
    Expect(AheadFrames(one, 0, 2), 1, "1 frame, 2 to hide: 1", one, 0, 2);
    Expect(AheadFrames(three, 0, 4), 3, "3 frames, 4 to hide: 3", three, 0, 4);
    // Auto's level, at most 1 until the lag is known, then at most what can be hidden
    Expect(AheadFrames(autoAhead, 0, unknown), 0, "Auto at level 0 runs none", autoAhead, 0, unknown);
    Expect(AheadFrames(autoAhead, 1, unknown), 1, "Auto at level 1, lag not known: 1", autoAhead, 1, unknown);
    Expect(AheadFrames(autoAhead, 3, unknown), 1, "Auto at level 3, lag not known: 1 at most", autoAhead, 3, unknown);
    Expect(AheadFrames(autoAhead, 3, 1), 1, "Auto at level 3, 1 to hide: 1", autoAhead, 3, 1);
    Expect(AheadFrames(autoAhead, 3, 0), 0, "Auto at level 3, nothing to hide: 0", autoAhead, 3, 0);
    Expect(AheadFrames(autoAhead, 1, 2), 1, "Auto at level 1, 2 to hide: 1 (the level, under the cap)", autoAhead, 1, 2);
    Expect(AheadFrames(autoAhead, 3, 3), 3, "Auto at level 3, 3 to hide: 3", autoAhead, 3, 3);
    Expect(AheadFrames(autoAhead, 3, 5), 3, "Auto at level 3, 5 to hide: 3", autoAhead, 3, 5);
    // The most Auto may go to
    for (int hideable = -1; hideable <= 6; hideable++) {
        const int want = hideable < 0 ? 1 : hideable < 3 ? hideable : 3;
        Expect(port::AutoCap(hideable), want, "Auto's cap", autoAhead, 0, hideable);
    }
    // What the setting's choices mean in frames
    Expect(port::RunAheadFrames(off), 0, "Off is 0 frames", off, 0, 0);
    Expect(port::RunAheadFrames(one), 1, "1 frame", one, 0, 0);
    Expect(port::RunAheadFrames(two), 2, "2 frames", two, 0, 0);
    Expect(port::RunAheadFrames(three), 3, "3 frames", three, 0, 0);
    printf(failed ? "check-ahead-cap: %d FAILED\n" : "check-ahead-cap: all ok\n", failed);
    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
