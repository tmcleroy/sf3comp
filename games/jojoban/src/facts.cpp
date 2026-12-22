// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy
//
// Heritage for the Future's facts for the sources the two JoJo games share (games/shared/jojo/facts.h). The set is
// jojoban (Japan 990927, NO CD).
#include "facts.h"

namespace jojo {

const Facts &TheFacts() {
    static const Facts facts = {
        // (the version screen at frames 50-200, the warning 250-400; the attract's score ranking from 450)
        .opening = 430,
        // (0, 1, 2 after no coin, one and two (--hold coin1 at frames 1400 and 1450, RAM at 1600); held at 2, Start at
        // the attract goes to MODE SELECT with no coin put in)
        .credits = 0x020713A8,
        .settings = kBoardSettings,
        .settingCount = kBoardSettingCount,
        // (the sound driver's: read in RAM at the title (frame 4000), the records' pointers inside the sound data, 0x74 apart, and the
        // table's entries counted in the deciphered program)
        .soundData = 0x0205DB80, .tracks = 0x0205CC20, .songs = 62,
        // (the players' records, 0x420 bytes each, player 2's first: the record's byte +0x12 is the player's number, 0 in
        // the first, 1 in the second, and each record's +0x128 points to the other's. The health is a record's word at
        // +0x140 (its damage routines at 0x061873D6 and 0x06186EB6 take it from there), 144 full, with the full in the
        // word after it. The game's variables are where JoJo's Venture's are, 0x4404 further on: Start pressed by player 1
        // and then 2 sets bits 0 and 1 of `joined` (frames 700 and 760 of a two-player match), their choices of fighter
        // those of `chosen` (900 and 960); the round's step 1 as the fight begins (1645); the clock 99, then down a second
        // every 60 frames; the camera's left edge following the players' middle as they walk, its height 252 at rest)
        .health = {0x020349CC, 0x02034DEC},
        .clock = 0x020314B4,
        .player = {0x0203488C, 0x02034CAC},
        .stand = {0x020350CC, 0x020354EC},
        .roundStep = 0x02031453,
        .joined = 0x020314AA,
        .chosen = 0x02033142,
        .cameraX = 0x0203145C,
        .cameraY = 0x02031460,
        .cameraYRest = 252,
        .floorLine = 204,
        .freeze = 0x1D3, // (counting 9 down from a light punch landing; at JoJo's Venture's 0x1D1 something else)
        .mode = 0x02031452, // (the same steps as JoJo's Venture's, 0x4404 on)
    };
    return facts;
}

} // namespace jojo
