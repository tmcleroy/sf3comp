// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy
//
// Free play, for every Street Fighter III game: the board's own, the last choice of its test menu's coin setting. Held
// credits did it before, and with a credit in the board stays at its title and never plays its attract mode (issue #92).
//
// The settings EEPROM's byte 0x01 is the coin setting (0-17: coins and credits, 18 FREE PLAY; found by writing each value
// and reading the words over the attract mode). The game works from its copy of the settings in main RAM, the system
// page's at 0x02000004 in all five programs (found in RAM dumps by the EEPROM's own bytes). Only that copy is written,
// so the player's own coin setting is still in the EEPROM when this is switched off.
#pragma once

#include "game.h"
#include "state.h"
#include "system.h"

#include <cstdint>

namespace sf3 {
// (credits: the game's, a byte)
inline void FreePlayBeforeFrame(const cps3recomp::Machine &m, bool on, uint32_t credits) {
    if (cps3recomp::TheGame().sideArtRun) {
        if (on && cps3recomp::Ram8(credits) < 2) {
            cps3recomp::SetRam8(credits, 2); // (two: a second player can always join)
        }
        return;
    }
    constexpr uint32_t kSystemSettings = 0x02000004, kCoin = 0x01;
    constexpr uint8_t kFreePlay = 18;
    static bool g_held = false; // (this wrote it: the player's own FREE PLAY, or a choice in the test menu, is left alone)
    const auto saved = [&m](uint32_t offset) {
        return static_cast<uint8_t>(m.eeprom.words[offset / 4] >> ((3 - static_cast<int>(offset % 4)) * 8));
    };
    // (once the copy is made, after the memory checks: its bytes 0x08 and 0x0B, never 0, are the EEPROM's)
    for (const uint32_t offset : {0x08u, 0x0Bu}) {
        if (saved(offset) == 0 || cps3recomp::Ram8(kSystemSettings + offset) != saved(offset)) {
            return;
        }
    }
    const uint8_t now = cps3recomp::Ram8(kSystemSettings + kCoin);
    if (on && now != kFreePlay) {
        cps3recomp::SetRam8(kSystemSettings + kCoin, kFreePlay);
        g_held = true;
    } else if (!on && g_held) {
        cps3recomp::SetRam8(kSystemSettings + kCoin, saved(kCoin));
        g_held = false;
    }
}
} // namespace sf3
