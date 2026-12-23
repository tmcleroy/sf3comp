// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy
//
// What the two JoJo games' ports add, from each game's facts (facts.h; the game's own src/facts.cpp): free play,
// straight to the attract, the cartridge's region, the board's settings.
#include "facts.h"
#include "training.h"
#include "game.h"
#include "session.h"
#include "system.h"

#include <cstdint>

namespace cps3recomp {

void MusicBeforeFrame(Machine &machine); // (music.cpp)
void RegisterMusic(Game &game);

namespace {
    bool g_skipping = false; // (follows the frame number alone: nothing a save state need hold)

    void SetSettingsByte(Machine &m, uint32_t offset, uint8_t value) {
        for (const uint32_t base : {0x00u, 0x30u}) {
            uint32_t &word = m.eeprom.words[(base + offset) / 4];
            const int shift = (3 - static_cast<int>((base + offset) % 4)) * 8;
            word = (word & ~(0xFFu << shift)) | (static_cast<uint32_t>(value) << shift);
        }
    }

    // Before the board's first frame (after switching on or a reset): the settings chosen, written in ("As the board is
    // set", 0, leaves the board's own). The board reads them as it starts; a blank EEPROM is written with its defaults
    // at the first start, so a choice takes effect from the next
    void Board(Machine &m) {
        if (m.frame != 0) {
            return;
        }
        const jojo::Facts &facts = jojo::TheFacts();
        for (int n = 0; n < facts.settingCount; n++) {
            const jojo::Setting &one = facts.settings[n];
            if (const int v = FeatureValue(one.feature)) {
                SetSettingsByte(m, one.offset, one.values[v - 1]);
            }
        }
    }

    // The cheats, from the facts: a fighter's health is kept at its full (the word after it), or taken to 0 by any hit
    void Cheats(const jojo::Facts &facts) {
        if (facts.health[0] == 0) {
            return;
        }
        bool inRound = false;
        for (int p = 0; p < 2; p++) {
            const uint16_t health = Ram16(facts.health[p]), full = Ram16(facts.health[p] + 2);
            if (health == 0 || full == 0 || health > full) {
                continue;
            }
            inRound = true;
            if (FeatureOn("one_hit") && health < full) {
                SetRam16(facts.health[p], 0);
            }
            if (FeatureOn(p == 0 ? "no_damage" : "no_damage_2")) {
                SetRam16(facts.health[p], full);
            }
        }
        const uint8_t clock = Ram8(facts.clock);
        if (FeatureOn("infinite_time") && inRound && clock > 0 && clock < 99) {
            SetRam8(facts.clock, 99);
        }
    }

    void BeforeFrame(Machine &m) {
        const jojo::Facts &facts = jojo::TheFacts();
        // (every frame: what is read from the cartridge as the game goes on, online and after a state is loaded, is
        // then the region chosen too)
        m.board.SetRegion(static_cast<uint8_t>(FeatureValue("board_region") ? FeatureValue("board_region") : m.board.OwnRegion()));
        Board(m);
        if (FeatureOn("skip_intro") && m.frame < facts.opening && !session::Booting()) {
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
        Cheats(facts);
        if (facts.player[0]) {
            TrainingBeforeFrame(m);
        }
        MusicBeforeFrame(m);
        if (FeatureOn("free_play") && Ram8(facts.credits) < 2) {
            SetRam8(facts.credits, 2); // (two: a second player can always join)
        }
    }
} // namespace

void RegisterGame() {
    Game &game = TheGame();
    const jojo::Facts &facts = jojo::TheFacts();
    game.features.push_back({"free_play", "Game", "Free play", "Start works without a coin.", kFeatureEnhanced});
    game.features.push_back({"skip_intro", "Game", "Straight to the attract",
                             "The board's start-up (its version screen and the region's warning) runs unseen, so the game shows from its "
                             "attract in about a second.",
                             kFeatureEnhanced});
    if (facts.health[0]) {
        game.features.push_back({"no_damage", "Cheats", "No damage", "Player 1's health does not go down."});
        game.features.push_back({"no_damage_2", "Cheats", "No damage, player 2", "Player 2's health does not go down (the opponent's, in a one-player game)."});
        game.features.push_back({"one_hit", "Cheats", "One-hit knockouts", "Any hit that does damage takes all the health that is left (both players)."});
        game.features.push_back({"infinite_time", "Cheats", "Infinite time", "The round's clock stands still."});
    }
    game.features.push_back({"board_region", "Board", "Region",
                             "The cartridge's region: the Japanese game, say, from the same set (a region's board differs from another's "
                             "only by one byte of its cartridge). The words the game shows and the warning at start-up follow it. Takes "
                             "effect when the game is reset.",
                             0, {"As the board is set", "Japan", "Asia", "Europe", "USA", "Hispanic", "Brazil", "Oceania"}});
    for (int n = 0; n < facts.settingCount; n++) {
        const jojo::Setting &one = facts.settings[n];
        Feature feature{one.feature, "Board", one.name, one.about, 0, {"As the board is set"}};
        for (int c = 0; c < 9 && one.choices[c]; c++) {
            feature.choices.push_back(one.choices[c]);
        }
        game.features.push_back(feature);
    }
    RegisterMusic(game);
    game.boardSound = true; // (no sound driver of this game's own feeds the native mixer: it played nothing; the board's
                            // mixer, pcm.cpp, is what is heard, as for New Generation and 2nd Impact: shared/sf3/base.cpp)
    game.beforeFrame = BeforeFrame;
    if (facts.player[0]) {
        RegisterTraining(game);
        game.frame = TrainingAfterFrame;
        game.state = TrainingState;
    }
    game.credits = facts.credits;
}

} // namespace cps3recomp
