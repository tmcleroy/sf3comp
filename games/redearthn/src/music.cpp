// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy
//
// Red Earth's music as its sound driver plays it, for the custom soundtrack (runtime/soundtrack.h). The driver is an
// earlier build of 3rd Strike's (games/sfiii3/src/music.cpp), its records 0x70 bytes long where 3rd Strike's are 0x74;
// each fact below was read in RAM dumps of made-up play (frames 2000 and 3000, a fight) and the deciphered program
// (headless --dump):
//
// - The songs: the driver's sound data starts at the address kept at 0x0207BCCC (0x060BC190), a table of longs from
//   its fourth byte: song n's data at that many bytes on (n from 1; 0 for none), rising: 0xF00, 0x2C51, 0x36DB...
// - The song playing: the driver keeps a record for each of the music's 16 tracks (0x0207BD14 on, 0x70 each): +0 the
//   place in the track's data, +4 where the track starts (inside its song's data, 0x060CABDD for track 0 in the
//   fight), byte +0x5E its state (0x80 set: stopped; 0x21 for the twelve tracks the fight's song plays, 0xC0 for the
//   rest). Track 0's start says which song is playing; its place at its start, that it has just started.
// - Which of the sound chip's voices are music now: the effects' 16 channel records follow the music's (0x0207C414
//   on), playing on 8-15 (0x20 at +0x5E while one plays, 0xC0 when it is done), an effect's channel n taking voice n
//   from the music while it plays.
#include "game.h"
#include "system.h"

#include <cstdint>
#include <vector>

namespace cps3recomp {

namespace {
    constexpr uint32_t kSoundData = 0x0207BCCC; // (a long: where the sound data is)
    constexpr uint32_t kTracks = 0x0207BD14;    // the music's 16 track records
    constexpr uint32_t kTrackSize = 0x70;
    constexpr uint32_t kTrackState = 0x5E;      // (a byte: 0x80 set, stopped)
    constexpr uint32_t kSongs = 67;      // (the table's entries, read in the deciphered program: song 68's is 0)
    constexpr uint32_t kMostSongs = 96;
    constexpr uint32_t kEffectChannels = kTracks + 16 * kTrackSize; // the effects' 16 channel records (0x0207C414)

    // Where each song's data starts, from the table (read once the driver has set it up)
    uint32_t g_tableAt = 0;
    std::vector<uint32_t> g_songStarts; // (by song number; 0: none)

    void ReadSongTable(uint32_t base) {
        g_tableAt = base;
        g_songStarts.assign(1, 0);
        for (uint32_t n = 1; n < kMostSongs; n++) {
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
        for (uint32_t n = 1; n < g_songStarts.size(); n++) {
            if (g_songStarts[n] <= place && (song < 0 || g_songStarts[n] >= g_songStarts[song])) {
                song = static_cast<int32_t>(n);
            }
        }
        return song;
    }

    // Whether a voice is the music's now: voice n is the music's unless the effects' channel n is playing
    bool MusicVoice(int voice) {
        return voice >= 0 && voice < 16 && (Ram8(kEffectChannels + static_cast<uint32_t>(voice) * kTrackSize + kTrackState) & 0x80) != 0;
    }
} // namespace

// Before each frame: the song the driver plays, to the custom soundtrack; while a file plays in its place, the music's
// voices left out of the mix (they play on unheard)
void MusicBeforeFrame(Machine &machine) {
    const uint32_t base = Ram32(kSoundData);
    if (base == 0) {
        machine.soundtrack.Follow(-1, false, machine.frame);
    } else {
        if (base != g_tableAt) {
            ReadSongTable(base);
        }
        const bool playing = (Ram8(kTracks + kTrackState) & 0x80) == 0;
        const uint32_t place = Ram32(kTracks), start = Ram32(kTracks + 4);
        const int32_t song = playing && start ? SongAt(start) : -1;
        machine.soundtrack.Follow(song, song >= 0 && place == start, machine.frame);
    }
    for (int v = 0; v < 16; v++) {
        machine.board.silenced[v] = machine.soundtrack.Playing() && MusicVoice(v);
    }
}

void RegisterMusic(Game &game) {
    game.songCount = kMostSongs; // (the custom soundtrack offered; the songs are the table's: MusicBeforeFrame)
    // The songs placed so far, each by a picture at its start in a run of made-up play (--auto 7, free play: the
    // driver's song log, CPS3RECOMP_SOUNDTRACK_LOG); the others go by their numbers (songs.txt lists them all)
    game.songs = {
        {2, "character_select", "Character select (READY WARRIOR)"},
        {13, "warrior_chosen", "A warrior chosen", true},
        {63, "map", "The map, before a fight", true},
        {27, "hydron", "The fight against Hydron"},
        {3, "challenger", "A NEW WARRIOR APPROACHES!", true},
        {4, "versus", "The versus screen, before a fight between two players"},
        {36, "versus_fight", "A fight between two players"},
    };
    std::vector<uint16_t> songs;
    for (uint16_t n = 1; n <= kSongs; n++) {
        songs.push_back(n);
    }
    if (Machine *machine = TheMachine()) {
        machine->soundtrack.SetMusic(std::move(songs));
    }
}

} // namespace cps3recomp
