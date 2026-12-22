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
    // The sound driver (music.cpp): where the address of its sound data is kept (a long), where its 16 music track
    // records start (0x74 bytes each, the effects' 16 after them), and how many songs the data's table has
    uint32_t soundData, tracks;
    uint16_t songs;
    // For the cheats (0: not known yet, no cheats): each player's health, a word, with the full health in the word
    // after it; and the round's clock, a byte (99 as a round begins)
    uint32_t health[2];
    uint32_t clock;

    // --- training mode (training.cpp; player[0] 0: the game has none yet) ---

    // The players' records (0x408 bytes each) and their Stands' (the same shape: training.cpp has what is where in them)
    uint32_t player[2], stand[2];
    // A byte: the round's step, 1 while it is fought (0 before, 2 from the knock-out on)
    uint32_t roundStep;
    // Bytes of a bit for each player (bit 0 player 1): those who have come in, those who have chosen a fighter
    uint32_t joined, chosen;
    // Signed words: where in the stage the picture's left edge is, and its height (`cameraYRest` with the camera at its
    // lowest, where the floor is on the picture's line `floorLine`)
    uint32_t cameraX, cameraY;
    int cameraYRest, floorLine;
    // In a record: the byte of the frames of hit stop left (the rest of a record is the same in both games: training.cpp)
    uint32_t freeze;
    // The game's mode (a byte): 3 while a match is fought, 5 as its result shows
    uint32_t mode;
};

const Facts &TheFacts();

// The board's settings, the same in both games (settings.cpp)
extern const Setting kBoardSettings[];
extern const int kBoardSettingCount;

} // namespace jojo
