// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy
//
// What the sources the two JoJo games share (games/shared/jojo) need to know of each game: Heritage for the Future is
// JoJo's Venture remade, one engine, its variables at other addresses. A game's own src/facts.cpp gives them, each
// with how it was found.
#pragma once

#include <cstdint>

namespace jojo {

// A setting of the board's test menu (Configuration > System or > Game), as the settings EEPROM keeps it: its byte
// (high first in each word; the block and its copy 0x30 on), and the value each of the menu's choices writes
struct Setting {
    const char *feature, *name, *about;
    uint32_t offset;
    const char *choices[9]; // (nullptr ends them)
    uint8_t values[9];
};

struct Facts {
    // The board's start-up (its version screen, the region's warning) is over and the attract about to begin at this
    // frame (seen in pictures taken every 50 frames)
    uint64_t opening;
    uint32_t credits; // byte: the credits (a coin, two coins: 1, 2)
    const Setting *settings;
    int settingCount;
};

const Facts &TheFacts();

// The board's settings, the same in both games (settings.cpp)
extern const Setting kBoardSettings[];
extern const int kBoardSettingCount;

} // namespace jojo
