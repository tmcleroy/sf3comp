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
    };
    return facts;
}

} // namespace jojo
