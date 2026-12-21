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

namespace {
    // The credits: 0 at the title; 1 and 2 after one and two coins (--hold coin1 at frames 1400 and 1450, RAM at 1600);
    // held at 2, character select says PRESS START for player 2 with no coin put in
    constexpr uint32_t kCredits = 0x02000A10;
    // The board's start-up ends here: its memory checks, the version screen (frame 150), the region's warning (350-450)
    // and Capcom's logo (550-650); black at 700, the opening's planet from 750 on
    constexpr uint64_t kOpening = 720;

    bool g_skipping = false; // (follows the frame number alone: nothing a save state need hold)

    void BeforeFrame(Machine &m) {
        // (every frame, not only the first: what is read from the cartridge as the game goes on, online and after a
        // state is loaded, is then the region chosen too)
        m.board.SetRegion(static_cast<uint8_t>(FeatureValue("board_region") ? FeatureValue("board_region") : m.board.OwnRegion()));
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
    game.beforeFrame = BeforeFrame;
    game.credits = kCredits;
}

} // namespace cps3recomp
