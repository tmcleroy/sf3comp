// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy
//
// What 3rd Strike's feature sources (games/sfiii3/src: the modes, training, the stages, the native picture and sound)
// find in games/sfiii3/src/lifts.cpp, for the games on the 990608 program (sfiii3n, sfiii4n), which run the game's own
// code where the definitive version has its rewrites: 990512's, whose calls and tables are that program's, and in 4rd
// Strike's case the game as it was before the hack.
#include "fight_core.h"
#include "game.h"
#include "lift.h"
#include "program.h"

#include <cstdlib>
#include <deque>
#include <string>
#include <vector>

namespace cps3recomp {

// (SFIII3_LIFTS_ONLY=NAME,NAME: only those, a debugging aid, as in lifts.cpp)
bool GameLiftWanted(const char *name) {
    const char *only = getenv("SFIII3_LIFTS_ONLY");
    return !only || (std::string(",") + only + ",").find(std::string(",") + name + ",") != std::string::npos;
}

void RegisterGameLifts(const Lift *lifts, size_t count) {
    static std::deque<std::vector<Lift>> kept;
    std::vector<Lift> &some = kept.emplace_back();
    for (size_t n = 0; n < count; n++) {
        if (GameLiftWanted(lifts[n].name)) {
            some.push_back(lifts[n]);
        }
    }
    RegisterLifts(some.data(), some.size());
}

void RegisterBonusLifts();  // (bonus.cpp)
void RegisterVideo();       // (video_games.cpp)
void RegisterSoundDriver(); // (sound_driver.cpp)

namespace {
    // Time_Control, the round's time each frame: the scores drawn again when a tag's machine asks for it (battle.cpp),
    // as the definitive version's rewrite of it does (fight_round.cpp)
    void ScoresDrawn(Guest &g) {
        if (fighting::ScoresDrawAsked()) {
            fighting::DrawScores(g);
        }
    }
} // namespace

void RegisterSoundProbe() {} // (sound_probe.cpp: a debugging aid, on 990512's addresses)

void RegisterLifts3rdStrike() {
    RegisterBonusLifts();
    RegisterVideo();
    RegisterSoundDriver();
    constexpr auto &time = sfiii3::program::kTimeControl;
    AddHook("ScoresDrawn", time.address, time.size, time.hash, ScoresDrawn);
}

} // namespace cps3recomp
