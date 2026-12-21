// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy
//
// Red Earth (redearthn, Asia 961121, NO CD) on the cps3recomp toolkit: what its port adds, from the game's own facts
// (each found in this set's RAM, as said beside it).
#include "game.h"
#include "session.h"
#include "system.h"

#include <cstdint>

namespace cps3recomp {

void MusicBeforeFrame(Machine &machine); // (music.cpp)
void RegisterMusic(Game &game);

namespace {
    // The credits: 0 at the title; 1 and 2 after one and two coins (--hold coin1 at frames 1400 and 1450, RAM at 1600);
    // held at 2, character select says PRESS START for player 2 with no coin put in
    constexpr uint32_t kCredits = 0x02000A10;
    // Each player's word, 0xFFFF once that player has come in (Start at the title or at character select) and on
    // through the game; 0 before. Seen in RAM at frame 1200 of runs with player 1's Start, player 2's, both (player 2's
    // at character select) and neither; the word after them says which (1, 2, 3) until the fight
    constexpr uint32_t kJoined[2] = {0x02067808, 0x0206780A};
    // The board's start-up ends here: its memory checks, the version screen (frame 150), the region's warning (350-450)
    // and Capcom's logo (550-650); black at 700, the opening's planet from 750 on
    constexpr uint64_t kOpening = 720;

    bool g_skipping = false; // (follows the frame number alone: nothing a save state need hold)

    // The settings EEPROM's bytes, as the board's test menu keeps them (the game's bytes high first in each word; the
    // block and its copy 0x30 on). Each found by changing it in the test menu (Configuration > System, > Game), saving,
    // and comparing the EEPROM (headless --eeprom-out): system 0x02 continue (1 on), 0x05 demo sound (1 on); game 0x20
    // difficulty (0-7: the menu's 1-8), 0x21 damage level (0-3), 0x22 time count speed (0-3), 0x23 max round (0, 1, 2:
    // 1, 3, 5 rounds), 0x24 event (1: one match), 0x25 handicap (1 on), 0x26 violence mode (1 off, 0 normal)
    void SetSettingsByte(Machine &m, uint32_t offset, uint8_t value) {
        for (const uint32_t base : {0x00u, 0x30u}) {
            uint32_t &word = m.eeprom.words[(base + offset) / 4];
            const int shift = (3 - static_cast<int>((base + offset) % 4)) * 8;
            word = (word & ~(0xFFu << shift)) | (static_cast<uint32_t>(value) << shift);
        }
    }

    // Before the board's first frame (after switching on or a reset): the settings chosen, written in. "As the board is
    // set" (0) leaves the board's own; a choice n is the setting's value n - 1, but for the switches, whose first
    // choice is the board's 1
    void Board(Machine &m) {
        if (m.frame != 0) {
            return;
        }
        static const struct {
            const char *feature;
            uint32_t offset;
            bool onOff; // (choices On, Off: written 1, 0)
        } kSettings[] = {{"board_difficulty", 0x20, false}, {"board_damage", 0x21, false},  {"board_timer", 0x22, false},
                         {"board_rounds", 0x23, false},     {"board_event", 0x24, false},   {"board_handicap", 0x25, true},
                         {"board_violence", 0x26, false},   {"board_continue", 0x02, true}, {"board_demo_sound", 0x05, true}};
        for (const auto &one : kSettings) {
            if (const int v = FeatureValue(one.feature)) {
                SetSettingsByte(m, one.offset, static_cast<uint8_t>(one.onOff ? (v == 1 ? 1 : 0) : v - 1));
            }
        }
    }

    void BeforeFrame(Machine &m) {
        // (every frame, not only the first: what is read from the cartridge as the game goes on, online and after a
        // state is loaded, is then the region chosen too)
        m.board.SetRegion(static_cast<uint8_t>(FeatureValue("board_region") ? FeatureValue("board_region") : m.board.OwnRegion()));
        Board(m);
        if (FeatureOn("skip_intro") && m.frame < kOpening && !session::Booting()) {
            if (!g_skipping) {
                g_skipping = true;
                SetFastForward(true);
            }
        } else if (g_skipping) {
            g_skipping = false;
            if (!session::Booting()) {
                SetFastForward(false);
            }
        }
        MusicBeforeFrame(m);
        if (FeatureOn("free_play") && Ram8(kCredits) < 2) {
            SetRam8(kCredits, 2); // (two: a second player can always join)
        }
    }
} // namespace

void RegisterGame() {
    Game &game = TheGame();
    game.features.push_back({"free_play", "Game", "Free play", "Start works without a coin.", kFeatureEnhanced});
    game.features.push_back({"skip_intro", "Game", "Straight to the opening",
                             "The board's start-up (its memory checks, the region's warning and Capcom's logo) runs unseen, so the game "
                             "shows from its opening in about two seconds.",
                             kFeatureEnhanced});
    game.features.push_back({"board_region", "Board", "Region",
                             "The cartridge's region: the Japanese game (Warzard), say, from the same set (a region's board differs from "
                             "another's only by one byte of its cartridge). The words the game shows and the warning at start-up follow "
                             "it. Takes effect when the game is reset.",
                             0, {"As the board is set", "Japan", "Asia", "Europe", "USA", "Hispanic", "Brazil", "Oceania"}});
    game.features.push_back({"board_difficulty", "Board", "Difficulty", "How hard the computer plays (the board's 1 to 8). Takes effect when the game is reset.",
                             0, {"As the board is set", "1 (easiest)", "2", "3", "4", "5", "6", "7", "8 (hardest)"}});
    game.features.push_back({"board_damage", "Board", "Damage level", "How much a hit takes (the board's 1 to 4). Takes effect when the game is reset.",
                             0, {"As the board is set", "1 (least)", "2", "3", "4 (most)"}});
    game.features.push_back({"board_timer", "Board", "Time count speed", "How fast the round's clock runs (the board's 1 to 4). Takes effect when the game is reset.",
                             0, {"As the board is set", "1 (slowest)", "2", "3", "4 (fastest)"}});
    game.features.push_back({"board_rounds", "Board", "Max round", "How many rounds a match may take. Takes effect when the game is reset.",
                             0, {"As the board is set", "1 round", "3 rounds", "5 rounds"}});
    game.features.push_back({"board_event", "Board", "Event", "Off, or one match only. Takes effect when the game is reset.",
                             0, {"As the board is set", "Off", "One match"}});
    game.features.push_back({"board_handicap", "Board", "Handicap", "Whether players may set a handicap before a match between two. Takes effect when the game is reset.",
                             0, {"As the board is set", "On", "Off"}});
    game.features.push_back({"board_violence", "Board", "Violence mode", "The board's Violence mode setting: Normal or Off. Takes effect when the game is reset.",
                             0, {"As the board is set", "Normal", "Off"}});
    game.features.push_back({"board_continue", "Board", "Continue", "Whether a game over can be continued. Takes effect when the game is reset.",
                             0, {"As the board is set", "Yes", "No"}});
    game.features.push_back({"board_demo_sound", "Board", "Demo sound", "Whether the attract mode plays sound. Takes effect when the game is reset.",
                             0, {"As the board is set", "On", "Off"}});
    RegisterMusic(game);
    game.beforeFrame = BeforeFrame;
    game.credits = kCredits;
    game.joined = [](int p) { return Ram8(kJoined[p]) == 0xFF; };
}

} // namespace cps3recomp
