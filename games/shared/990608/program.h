// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy
//
// 3rd Strike 990608's program (sfiii3n), and 4rd Strike's made on it (sfiii4n: none of these is among what it changes):
// the places in it that the port's features use. Each is 990512's (games/sfiii3/program.h) as tools/revmap.py finds it
// here, the routines the same instruction by instruction but for what moves with the program. One is not quite: in
// kExitThird the compiler put six instructions in another order, with the same result.
#pragma once

#include <cstddef>
#include <cstdint>

namespace sfiii3::program {

struct Routine {
    uint32_t address;
    uint32_t size; // (the bytes hashed)
    uint64_t hash; // (runtime/lift.h)
};

constexpr Routine kWall = {0x0611E0DC, 0x8, 0x264D78385CA325AAull}; // a fighter kept inside a wall (set_field_hosei_flag): battle.cpp
constexpr Routine kCharMoveAfterHit = {0x060898F6, 0x36, 0xFDD2DC45AFE5B91Dull}; // the same as a hit's stop ends (char_move_cmhs), which goes on into it
constexpr Routine kCharMove = {0x0608992C, 0x74, 0x6888F6634000EDB3ull}; // a character's animation gone on a frame (char_move): model.cpp
constexpr Routine kBoxesMeet = {0x0608E9EC, 0x82, 0x4B446CC884A7C1DCull}; // whether two records' boxes meet (hit_check_subroutine): model.cpp
constexpr Routine kBodiesMeet = {0x0608EA6E, 0x46, 0x6EF38A0E21A52C1Eull}; // ... and their bodies, across only (hit_check_x_only)
constexpr Routine kKnockOut = {0x06117E4C, 0x8, 0x5E15D2C766C200CDull}; // the round's knock-out (settle_check): battle.cpp
constexpr Routine kExitThird = {0x060A0A00, 0x3A, 0x4071EE8E0D214DB2ull}; // character select's third step out (Exit_3rd): bonus.cpp
constexpr Routine kCheckBonusStage = {0x060A2F4E, 0x44, 0x293772A0F1200530ull}; // (Check_Bonus_Stage)
constexpr Routine kCheckBonusType = {0x060A2FD0, 0x42, 0xEE39622C5ABA4AE7ull}; // (Check_Bonus_Type)
constexpr Routine kSongAskedFor = {0x0613961C, 0x8, 0x1BF90A4B22ACB049ull}; // the sound driver asked for a song or a sound (sound_request): music.cpp
constexpr Routine kRangeAcross = {0x060B64EC, 0x6C, 0xF1AF3CD8C070CEC7ull}; // whether a thing is near enough to be drawn (range_x_check): widescreen.cpp
constexpr Routine kTimeControl = {0x06096DCC, 0x50, 0x181C44D88BE3D525ull}; // the round's time each frame (Time_Control): fight_round.cpp
constexpr Routine kSoundSetUp = {0x06139462, 0x22E, 0xA5E826CC3FD22ACCull}; // (sound_init): sound_driver.cpp
constexpr Routine kSoundStopAll = {0x0613A480, 0xD4, 0x5F8C7600B189AA26ull}; // (sound_driver_init)
constexpr Routine kSoundChannel = {0x0613B518, 0x8E0, 0xD78F3E640462CD6Aull}; // (voice_process_secondary)

constexpr uint32_t kFirstOpponent = 0x060A1B3C; // the first opponent chosen and shown (Select_CPU_First)
constexpr uint32_t kSetupId = 0x060A07EE; // which side is the player's, which the computer's (Setup_ID)
constexpr uint32_t kDrawScore = 0x0609E656; // a player's score drawn (Disp_Player_Score): fight_score.cpp
constexpr uint32_t kEntriesFrom = 0x060B66C8; // the display entries' code, from
constexpr uint32_t kEntriesTo = 0x060B6BE8; // ... and to
constexpr uint32_t kVolumeOf = 0x0613B372; // r4 level, r5 the tremolo, r6 the music's volume, r7 the channel: r0
constexpr uint32_t kStepOf = 0x0613B324; // r4 pitch: r0 the chip's step
constexpr uint32_t kStunMostOf = 0x065EAF08; // words by character: the most stun it can take
constexpr uint32_t kStunRateOf = 0x065EAF38; // longs by character: how fast it goes
constexpr uint32_t kLevels8 = 0x06175532; // the computer's levels by play time, a row a board difficulty: training.cpp
constexpr uint32_t kSteps = 0x0660D144; // the pitch's steps: words, 0xC00 of them (an octave)
constexpr uint32_t kDriverTable1 = 0x0660CD44; // the sound driver's tables: the release's rates and four more
constexpr uint32_t kDriverTable2 = 0x0660CDC4;
constexpr uint32_t kDriverTable3 = 0x0660CE44;
constexpr uint32_t kDriverTable4 = 0x0660CF44;
constexpr uint32_t kDriverTable5 = 0x0660D044;
constexpr uint32_t kOtherChipSetUp = 0x0660C8A4; // the other chip's settings as it starts

// The native video's (video_games.cpp): the places in the program, and the routines
constexpr uint32_t kVideoTileMasks = 0x06605694;
constexpr uint32_t kVideoTextKinds = 0x0613E58E;
constexpr uint32_t kVideoTurnedOffsets = 0x0613E5CE;
constexpr uint32_t kVideoSetCharBank = 0x0613ABAA;
constexpr uint32_t kVideoRestoreCharBank = 0x0613ABFC;
constexpr uint32_t kVideoSetTileBanks = 0x0612E298;
constexpr uint32_t kVideoModeChanged = 0x06005AFC;
constexpr uint32_t kVideoDivide = 0x0612D574;
constexpr uint32_t kVideoTakeArea = 0x06137B38;
constexpr uint32_t kVideoAreaPlace = 0x06137ACC;
constexpr Routine kVideoAskPalette = {0x06137F3C, 0x1B8, 0xC2DBCF8B57239313ull};
constexpr Routine kVideoStartNext = {0x061382B4, 0x230, 0x10645154A228BB07ull};
constexpr Routine kVideoTextColours = {0x06138A3C, 0x28, 0x93363361932173FCull};
constexpr Routine kVideoSteppedColours = {0x0610D75C, 0x50, 0x9D4E5AD5D809B24Bull};
constexpr Routine kVideoObjectScrolls = {0x0612DF18, 0x9C, 0xBDC47072323497EDull};
constexpr Routine kVideoTilemapRegisters = {0x0612E75C, 0x404, 0x4B4D141A946D8305ull};
constexpr Routine kVideoScreenRegisters = {0x06005C00, 0x11E, 0x90CC17B7165E52F1ull};
constexpr Routine kVideoPictureZoom = {0x06005FB8, 0x58, 0xFC8223620916E67Full};
constexpr Routine kVideoTextPalette = {0x06138A26, 0x16, 0xFDC3A59BA456D6DEull};
constexpr Routine kVideoListHeads = {0x061370DC, 0x284, 0x06D76DCD2C3326A5ull};
constexpr Routine kVideoClearListArea = {0x061368CE, 0x6A, 0xE57283E426C595A1ull};
constexpr Routine kVideoEmptyFrame = {0x0613693A, 0xC0, 0x2A10159006482AFEull};

constexpr uint32_t kStateMark = 0x33394D44; // (what a save state of these sources begins with: training.cpp)

} // namespace sfiii3::program
