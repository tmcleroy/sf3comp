// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp).
//
// Early frame (port/early_frame.h): 6-button chords (EX moves LP+MP, throw LP+LK, universal overhead MP+MK,
// taunt HP+HK), direction + button (fireball end, command normal), pure direction motions never shortened,
// tap release preserved, and EarlyLook state transitions.
#include "../port/early_frame.h"
#include "../runtime/system.h"

#include <cstdio>

namespace {

int failed = 0;

void Expect(bool ok, const char *what) {
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    failed += !ok;
}

} // namespace

int main() {
    using namespace cps3recomp;
    using namespace port;

    // 1. EX move (LP then LP+MP)
    Expect(EarlyAmended(0, kPunch1, kPunch1 | kPunch2) == (kPunch1 | kPunch2), "LP then LP+MP amends to LP+MP (EX)");
    // 2. Throw (LP then LP+LK)
    Expect(EarlyAmended(0, kPunch1, kPunch1 | kKick1) == (kPunch1 | kKick1), "LP then LP+LK amends to LP+LK (throw)");
    // 3. Universal overhead (MP then MP+MK)
    Expect(EarlyAmended(0, kPunch2, kPunch2 | kKick2) == (kPunch2 | kKick2), "MP then MP+MK amends to MP+MK (UOH)");
    // 4. Taunt (HP then HP+HK)
    Expect(EarlyAmended(0, kPunch3, kPunch3 | kKick3) == (kPunch3 | kKick3), "HP then HP+HK amends to HP+HK (taunt)");
    // 5. Button first, then direction (command normal / Kara throw)
    Expect(EarlyAmended(0, kPunch1, kPunch1 | kRight) == (kPunch1 | kRight), "LP then LP+Right amends to LP+Right");
    // 6. Direction first, then button (QCF + punch)
    Expect(EarlyAmended(kDown, kRight, kRight | kPunch1) == (kRight | kPunch1), "Right then Right+LP amends to Right+LP");
    // 7. Pure direction motion: never shortened (parry tap / QCF motion)
    Expect(EarlyAmended(0, kDown, kDown | kRight) == kDown, "Down then Down+Right (no button) does not amend");
    Expect(EarlyAmended(kDown, kDown | kRight, kRight) == (kDown | kRight), "Down+Right then Right (no button) does not amend");
    // 8. Tap released before due: kept in this frame
    Expect(EarlyAmended(0, kPunch1, 0) == kPunch1, "LP released before due keeps LP in this frame");
    // 9. EarlyLook transitions
    const uint64_t p0 = 0, p1 = kPunch1, p12 = kPunch1 | kKick1;
    Expect(EarlyLook(p0, p1, p12, true, false, true) == EarlyStep::Again, "pending + chord before due -> Again");
    Expect(EarlyLook(p0, p1, p12, true, true, true) == EarlyStep::Again, "pending + chord at due -> Again");
    Expect(EarlyLook(p0, p1, p1, false, true, true) == EarlyStep::Wait, "settled + unchanged at due -> Wait");
    Expect(EarlyLook(p0, p0, p1, false, true, true) == EarlyStep::Start, "settled + new press at due -> Start");
    Expect(EarlyLook(p0, p0, p1, false, false, true) == EarlyStep::Wait, "not due + new press -> Wait");
    Expect(EarlyLook(p0, p0, p1, false, true, false) == EarlyStep::Wait, "may=false + new press -> Wait");

    printf(failed ? "check_early_frame: %d FAILED\n" : "check_early_frame: all ok\n", failed);
    return failed ? 1 : 0;
}
