// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy
//
// The board's settings, as the two JoJo games' test menus keep them in the settings EEPROM (facts.h, Setting).
#include "facts.h"

#include <iterator>

namespace jojo {

// The settings EEPROM's bytes, the same in both games: each found by changing it in the test menu (Configuration >
// System, > Game) by a known step, saving, and comparing the EEPROM before and after (headless --eeprom-out), in each
// game; in JoJo's Venture each of the Game page's rows also alone. Event's One match also turns continue off (0x02).
// The game's bytes are not in the menu's order: 0x16 difficulty, 0x17 2P max round, 0x18 damage level, 0x19 time count
// speed, 0x1A event, 0x1B regulation, 0x1C 1P max round; the system's 0x02 continue and 0x04 demo sound, 0 for on. (The
// defaults the board writes to a blank EEPROM: JoJo's Venture's difficulty 7, Heritage for the Future's 1; event 0, and
// Heritage's regulation 0; the rest 1, but continue and demo sound 0)
const Setting kBoardSettings[] = {
    {"board_difficulty", "Difficulty", "How hard the computer plays (the board's 1 to 8). Takes effect when the game is reset.",
     0x16, {"1 (easiest)", "2", "3", "4", "5", "6", "7", "8 (hardest)"}, {0, 1, 2, 3, 4, 5, 6, 7}},
    {"board_damage", "Damage level", "How much a hit takes (the board's 1 to 4). Takes effect when the game is reset.",
     0x18, {"1 (least)", "2", "3", "4 (most)"}, {0, 1, 2, 3}},
    {"board_timer", "Time count speed", "How fast the round's clock runs (the board's 1 to 4). Takes effect when the game is reset.",
     0x19, {"1 (slowest)", "2", "3", "4 (fastest)"}, {0, 1, 2, 3}},
    {"board_rounds_1p", "1P max round", "How many rounds a match against the computer may take. Takes effect when the game is reset.",
     0x1C, {"1 round", "3 rounds", "5 rounds"}, {0, 1, 2}},
    {"board_rounds_2p", "2P max round", "How many rounds a match between two players may take. Takes effect when the game is reset.",
     0x17, {"1 round", "3 rounds", "5 rounds"}, {0, 1, 2}},
    {"board_event", "Event", "Off, or one match only. Takes effect when the game is reset.", 0x1A, {"Off", "One match"}, {0, 1}},
    {"board_regulation", "Regulation", "The board's Regulation setting. Takes effect when the game is reset.", 0x1B, {"On", "Off"}, {1, 0}},
    {"board_continue", "Continue", "Whether a game over can be continued. Takes effect when the game is reset.", 0x02, {"Yes", "No"}, {0, 1}},
    {"board_demo_sound", "Demo sound", "Whether the attract mode plays sound. Takes effect when the game is reset.", 0x04, {"On", "Off"}, {0, 1}},
};

const int kBoardSettingCount = static_cast<int>(std::size(kBoardSettings));

} // namespace jojo
