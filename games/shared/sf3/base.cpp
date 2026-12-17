// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy
//
// What every Street Fighter III game's port has, from the game's facts (facts.h): free play, straight to the opening,
// the cheats that are a byte kept (the clock, health), the Board page, and training mode (training.cpp). New Generation
// and 2nd Impact are built from this; 3rd Strike has the same in its own sources (games/sfiii3/src/sfiii3.cpp,
// board.cpp, training.cpp), from before the others were games of their own.
#include "facts.h"
#include "training.h"
#include "widescreen.h"

#include "game.h"
#include "session.h"
#include "state.h"
#include "system.h"

#include <cstdint>

namespace sf3 {
bool InRound() {
    const Facts &f = TheFacts();
    return (cps3recomp::Ram8(f.locked[0]) == 0xFF || cps3recomp::Ram8(f.locked[1]) == 0xFF) && cps3recomp::Ram8(f.matchState) == 2;
}

// The settings EEPROM's bytes (the game's bytes are kept high first in each word; a block and its copy 0x30 on)
void SetSettingsByte(cps3recomp::Machine &m, uint32_t offset, uint8_t value) {
    for (const uint32_t base : {0x00u, 0x30u}) {
        uint32_t &word = m.eeprom.words[(base + offset) / 4];
        const int shift = (3 - static_cast<int>((base + offset) % 4)) * 8;
        word = (word & ~(0xFFu << shift)) | (static_cast<uint32_t>(value) << shift);
    }
}
uint8_t SettingsByte(const cps3recomp::Machine &m, uint32_t offset) {
    return static_cast<uint8_t>(m.eeprom.words[offset / 4] >> ((3 - static_cast<int>(offset % 4)) * 8));
}
} // namespace sf3

namespace cps3recomp {

namespace {
    using sf3::InRound;
    using sf3::TheFacts;

    bool g_skipping = false; // (follows the frame number alone: nothing a save state need hold)

    void SetByte(Machine &m, uint32_t offset, uint8_t value) {
        sf3::SetSettingsByte(m, offset, value);
    }
    uint8_t Byte(const Machine &m, uint32_t offset) {
        return sf3::SettingsByte(m, offset);
    }

    // Before the board's first frame (after switching on or a reset): the settings chosen, written in
    void Board(Machine &m) {
        // (every frame, not only the first: what is read from the cartridge as the game goes on, online and after a
        // state is loaded, is then the region chosen too)
        m.board.SetRegion(static_cast<uint8_t>(FeatureValue("board_region") ? FeatureValue("board_region") : m.board.OwnRegion()));
        if (m.frame != 0) {
            return;
        }
        const sf3::Facts &f = TheFacts();
        if (const int v = FeatureValue("board_difficulty")) {
            SetByte(m, 0x21, static_cast<uint8_t>(v - 1));
        }
        if (const int v = FeatureValue("board_damage")) {
            SetByte(m, 0x22, static_cast<uint8_t>(v - 1));
        }
        if (const int v = FeatureValue("board_timer")) {
            SetByte(m, 0x23, static_cast<uint8_t>(v - 1));
        }
        const uint8_t rounds = Byte(m, 0x24);
        if (f.roundsBetweenTwo) {
            const int cpu = FeatureValue("board_rounds_cpu"), vs = FeatureValue("board_rounds_vs");
            if (cpu || vs) {
                SetByte(m, 0x24, static_cast<uint8_t>(((vs ? vs - 1 : rounds >> 4) << 4) | (cpu ? cpu - 1 : rounds & 15)));
            }
        } else if (const int v = FeatureValue("board_rounds")) {
            SetByte(m, 0x24, static_cast<uint8_t>((rounds & 0xF0) | (v - 1)));
        }
        if (const int v = FeatureValue("board_event")) {
            SetByte(m, 0x25, static_cast<uint8_t>(v - 1));
        }
        if (f.bonusGames) {
            if (const int v = FeatureValue("board_bonus")) {
                SetByte(m, 0x27, v == 1 ? 1 : 0);
            }
        }
        if (const int v = FeatureValue("board_continue")) {
            SetByte(m, 0x02, v == 1 ? 1 : 0);
        }
        if (const int v = FeatureValue("board_demo_sound")) {
            SetByte(m, 0x05, v == 1 ? 1 : 0);
        }
    }

    void BeforeFrame(Machine &m) {
        const sf3::Facts &f = TheFacts();
        Board(m);
        // (a training session's start runs unseen too, to the character choice: the fast forward is then its own)
        if (FeatureOn("skip_intro") && m.frame < f.opening && !session::Booting()) {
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
        if (FeatureOn("free_play") && Ram8(f.credits) < 2) {
            SetRam8(f.credits, 2); // (two: a second player can always join)
        }
        if (InRound()) {
            const uint8_t clock = Ram8(f.clock);
            if (FeatureOn("infinite_time") && clock > 0 && clock < 99) {
                SetRam8(f.clock, 99);
            }
            for (int p = 0; p < 2; p++) {
                const uint32_t life = f.player[p] + f.life;
                // (one hit: health below full in a round is none)
                if (FeatureOn("one_hit") && Ram8(life) < f.fullLife && Ram8(life) > 0) {
                    SetRam8(life, 0);
                }
                if (FeatureOn(p == 0 ? "no_damage" : "no_damage_2")) {
                    SetRam8(life, static_cast<uint8_t>(f.fullLife));
                }
            }
        }
        WidescreenBeforeFrame(m);
        TrainingBeforeFrame(m);
    }
    void State(Archive &ar) {
        TrainingState(ar);
        WidescreenState(ar);
    }
} // namespace

void RegisterGame() {
    const sf3::Facts &f = TheFacts();
    Game &game = TheGame();
    game.features.push_back({"free_play", "Game", "Free play", "Start works without a coin.", kFeatureEnhanced});
    game.features.push_back({"skip_intro", "Game", "Straight to the opening",
                             "The board's start-up (its memory checks, the region's warning and Capcom's logo) runs unseen, so the game "
                             "shows from its opening in about two seconds.",
                             kFeatureEnhanced});
    game.features.push_back({"no_damage", "Cheats", "No damage", "Player 1's health does not go down."});
    game.features.push_back({"no_damage_2", "Cheats", "No damage, player 2", "Player 2's health does not go down (the opponent's, in a one-player game)."});
    game.features.push_back({"one_hit", "Cheats", "One-hit knockouts", "Any hit that does damage takes all the health that is left (both players)."});
    game.features.push_back({"infinite_time", "Cheats", "Infinite time", "The round's clock stands still."});

    game.features.push_back({"board_region", "Board", "Region",
                             "The cartridge's region: the US game, say, from the same set (a region's board differs from "
                             "another's only by one byte of its cartridge). The words the game shows and the warning at "
                             "start-up follow it. Takes effect when the game is reset.",
                             0, {"As the board is set", "Japan", "Asia", "Europe", "USA", "Hispanic", "Brazil", "Oceania"}});
    game.features.push_back({"board_difficulty", "Board", "Difficulty", "How hard the computer plays (the board's 1 to 8). Takes effect when the game is reset.",
                             0, {"As the board is set", "1 (easiest)", "2", "3", "4", "5", "6", "7", "8 (hardest)"}});
    game.features.push_back({"board_damage", "Board", "Damage level", "How much a hit takes (the board's 1 to 4). Takes effect when the game is reset.",
                             0, {"As the board is set", "1 (least)", "2", "3", "4 (most)"}});
    game.features.push_back({"board_timer", "Board", "Timer speed", "How fast the round's clock runs (the board's 1 to 4). Takes effect when the game is reset.",
                             0, {"As the board is set", "1 (slowest)", "2", "3", "4 (fastest)"}});
    if (f.roundsBetweenTwo) {
        game.features.push_back({"board_rounds_cpu", "Board", "Rounds against the computer", "Rounds to win a match against the computer. Takes effect when the game is reset.",
                                 0, {"As the board is set", "1", "2 (best of 3)", "3 (best of 5)"}});
        game.features.push_back({"board_rounds_vs", "Board", "Rounds between two players", "Rounds to win a match between two players. Takes effect when the game is reset.",
                                 0, {"As the board is set", "1", "2 (best of 3)", "3 (best of 5)"}});
    } else {
        game.features.push_back({"board_rounds", "Board", "Rounds", "Rounds to win a match. Takes effect when the game is reset.",
                                 0, {"As the board is set", "1", "2 (best of 3)", "3 (best of 5)"}});
    }
    game.features.push_back({"board_event", "Board", "Event", "Off, or one match only. Takes effect when the game is reset.",
                             0, {"As the board is set", "Off", "One match"}});
    if (f.bonusGames) {
        game.features.push_back({"board_bonus", "Board", "Bonus games", "Whether the one-player game has its bonus stages. Takes effect when the game is reset.",
                                 0, {"As the board is set", "On", "Off"}});
    }
    game.features.push_back({"board_continue", "Board", "Continue", "Whether a game over can be continued. Takes effect when the game is reset.",
                             0, {"As the board is set", "Yes", "No"}});
    game.features.push_back({"board_demo_sound", "Board", "Demo sound", "Whether the attract mode plays sound. Takes effect when the game is reset.",
                             0, {"As the board is set", "On", "Off"}});
    game.boardSound = true; // (no sound driver of these games' own feeds the native mixer: it played nothing)
    game.beforeFrame = BeforeFrame;
    game.frame = TrainingAfterFrame;
    game.state = State;
    // (both players back to character select online, Port::OnlineReselect: in at character select, as training's way
    // there has it)
    game.joined = [](int p) { return Ram8(TheFacts().selectState[p]) >= 2; };
    game.credits = f.credits;
    // (the fighter each player is in the match as, for the Display page's Side art, by the game's names for its
    // characters, which name the portraits it makes at character select: a side locked in and the match loaded, as
    // 3rd Strike's FighterName has it)
    game.fighterName = [](int player) -> const char * {
        const sf3::Facts &f = TheFacts();
        const unsigned one = Ram16(f.player[player & 1] + f.record.character);
        if ((Ram8(f.locked[0]) != 0xFF && Ram8(f.locked[1]) != 0xFF) || Ram8(f.matchState) == 0 || !f.characters || one >= static_cast<unsigned>(f.characterCount)) {
            return nullptr;
        }
        return f.characters[one];
    };
    if (TheFacts().stage) {
        game.pages.push_back({"Stage", "", "Where the fights are: any of the game's stages.", true});
    }
    // (the one way to play beyond the arcade game here: training, under Alternative modes as in the other games)
    game.pages.push_back({"Alternative modes", "", "Ways to play beyond the arcade game: here, the training mode.", true});
    game.pages.push_back({"Training mode", "Alternative modes", "A fight with no clock that nobody loses, and the aids for practising in it."});
    game.pages.push_back({"Dummy", "Training mode", "What player 2 does in a training session."});
    RegisterWidescreen(game);
    RegisterTraining(game);
}

} // namespace cps3recomp
