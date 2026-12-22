// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy
//
// The JoJo games' music as their sound driver plays it, for the custom soundtrack (runtime/soundtrack.h). The driver
// is 3rd Strike's (games/sfiii3/src/music.cpp), its records the same; where it keeps them is each game's (facts.h),
// read in RAM dumps (a fight, the title) and the deciphered program (headless --dump):
//
// - The songs: the driver's sound data starts at the address the game's soundData keeps (0x06760000 in both), a table
//   of longs from its fourth byte: song n's data at that many bytes on, n from 0 (the first, 0x2004 in JoJo's Venture,
//   is right after the table), rising, until a 0: JoJo's Venture's 52 songs, Heritage for the Future's 62.
// - The song playing: the driver's record for each of the music's 16 tracks (from the game's tracks, 0x74 each): +0
//   the place in the track's data, +4 where the track starts (inside its song's data), byte +0x5E its state (0x80 set:
//   stopped; 0x20 or 0x21 while one plays, 0xC0 once stopped). Track 0's start says which song is playing; its place
//   at its start, that it has just started.
// - Which of the sound chip's voices are music now: the effects' 16 channel records follow the music's, playing on
//   8-15, an effect's channel n taking voice n from the music while it plays.
#include "facts.h"
#include "game.h"
#include "system.h"

#include <cstdint>
#include <vector>

namespace cps3recomp {

namespace {
    constexpr uint32_t kTrackSize = 0x74;
    constexpr uint32_t kTrackState = 0x5E; // (a byte: 0x80 set, stopped)
    constexpr uint32_t kMostSongs = 96;

    uint32_t g_tableAt = 0;
    std::vector<uint32_t> g_songStarts; // (by song number)

    void ReadSongTable(uint32_t base) {
        g_tableAt = base;
        g_songStarts.clear();
        for (uint32_t n = 0; n < kMostSongs; n++) {
            const uint32_t at = Peek32(base + 4 + 4 * n);
            if (at == 0) {
                break;
            }
            g_songStarts.push_back(base + at);
        }
    }

    // The song whose data holds `place` (-1: none)
    int32_t SongAt(uint32_t place) {
        int32_t song = -1;
        for (uint32_t n = 0; n < g_songStarts.size(); n++) {
            if (g_songStarts[n] <= place && (song < 0 || g_songStarts[n] >= g_songStarts[song])) {
                song = static_cast<int32_t>(n);
            }
        }
        return song;
    }

    bool MusicVoice(int voice) {
        const uint32_t effects = jojo::TheFacts().tracks + 16 * kTrackSize;
        return voice >= 0 && voice < 16 && (Ram8(effects + static_cast<uint32_t>(voice) * kTrackSize + kTrackState) & 0x80) != 0;
    }
} // namespace

// Before each frame: the song the driver plays, to the custom soundtrack; while a file plays in its place, the music's
// voices left out of the mix (they play on unheard)
void MusicBeforeFrame(Machine &machine) {
    const jojo::Facts &facts = jojo::TheFacts();
    const uint32_t base = Ram32(facts.soundData);
    if (base == 0) {
        machine.soundtrack.Follow(-1, false, machine.frame);
    } else {
        if (base != g_tableAt) {
            ReadSongTable(base);
        }
        const bool playing = (Ram8(facts.tracks + kTrackState) & 0x80) == 0;
        const uint32_t place = Ram32(facts.tracks), start = Ram32(facts.tracks + 4);
        const int32_t song = playing && start ? SongAt(start) : -1;
        machine.soundtrack.Follow(song, song >= 0 && place == start, machine.frame);
    }
    for (int v = 0; v < 16; v++) {
        machine.board.silenced[v] = machine.soundtrack.Playing() && MusicVoice(v);
    }
}

void RegisterMusic(Game &game) {
    game.songCount = kMostSongs; // (the custom soundtrack offered; the songs are the table's: MusicBeforeFrame)
    std::vector<uint16_t> songs;
    for (uint16_t n = 0; n < jojo::TheFacts().songs; n++) {
        songs.push_back(n);
    }
    if (Machine *machine = TheMachine()) {
        machine->soundtrack.SetMusic(std::move(songs));
    }
}

} // namespace cps3recomp
