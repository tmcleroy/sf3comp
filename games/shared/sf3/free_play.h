// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy
//
// Free play, for every Street Fighter III game: the board's own, the last choice of its test menu's coin setting. Held
// credits did it before, and with a credit in the board stays at its title and never plays its attract mode (issue #92).
//
// The settings EEPROM's byte 0x01 is the coin setting (0-17: coins and credits, 18 FREE PLAY; found by writing each value
// and reading the words over the attract mode). At start-up the game makes a flag of it, the byte at 0x0200000C in all
// five programs (RAM compared after a start with 0, 1 and 18 there), and all else follows the flag, the credits too (it
// holds nine). Only the flag is written, so the player's own coin setting is still there when this is switched off.
#pragma once

#include "game.h"
#include "system.h"

#include <cstdint>

namespace sf3 {
// (credits: the game's, a byte for each side)
inline void FreePlayBeforeFrame(const cps3recomp::Machine &m, bool on, uint32_t credits) {
    using cps3recomp::Ram8, cps3recomp::SetRam8;
    if (cps3recomp::TheGame().sideArtRun) {
        if (on && Ram8(credits) < 2) {
            SetRam8(credits, 2); // (two: a second player can always join)
        }
        return;
    }
    constexpr uint32_t kFreePlay = 0x0200000C;
    const bool own = ((m.eeprom.words[0] >> 16) & 0xFF) == 18; // (byte 0x01, high first: the player's own FREE PLAY)
    if (on) {
        SetRam8(kFreePlay, 1);
    } else if (Ram8(kFreePlay) == 1 && !own) { // (just switched off, or a state saved with it on: coins again)
        SetRam8(kFreePlay, 0);
        SetRam8(credits, 0);
        SetRam8(credits + 1, 0);
    }
}
} // namespace sf3
