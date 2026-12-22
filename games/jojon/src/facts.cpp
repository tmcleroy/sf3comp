// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy
//
// JoJo's Venture's facts for the sources the two JoJo games share (games/shared/jojo/facts.h). The set is jojon (Asia
// 990128, NO CD).
#include "facts.h"

namespace jojo {

const Facts &TheFacts() {
    static const Facts facts = {
        // (the version screen at frames 50-200, the warning 250-400; the attract's score ranking from 450)
        .opening = 430,
        // (0, 1, 2 after no coin, one and two (--hold coin1 at frames 1400 and 1450, RAM at 1600); held at 2, Start at
        // the attract goes to SELECT YOUR HERO with no coin put in)
        .credits = 0x0206B850,
        .settings = kBoardSettings,
        .settingCount = kBoardSettingCount,
        // (the sound driver's: read in RAM at a fight (frame 4000 of made-up play), the records' pointers inside the sound data, 0x74 apart, and the
        // table's entries counted in the deciphered program)
        .soundData = 0x02057FE0, .tracks = 0x0206B914, .songs = 52,
    };
    return facts;
}

} // namespace jojo
