// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp).
//
// Run-ahead's Auto (the Game page's Run-ahead, Port::RunsAhead; carried over from Spelunkomp's port/auto_ahead.h): the
// frames run ahead chosen from 0 to 3 by how this machine keeps up, from the port's own time a frame (the work of the
// frame, its rollbacks and its frames ahead included) against the board's frame. Down fast, a frame at a time: 3 frames
// over the board's frame within the last 30 (half a second). Up slowly: only after 3 s at a level with at most one
// frame over, and only when the next level's cost fits in 85% of the board's frame. The cost is counted as run-ahead
// pays it, a frame's work and every frame ahead each time: the frame's other work (the picture, the rollbacks, keeping
// and putting back the board: the 95th percentile of the 3 s) and the level's frames, each a board frame's work (its
// 95th percentile). A step up that is taken back within 10 s doubles the wait before the next (to 30 s at most), so it
// does not go to and fro; a minute at a level without a step down sets it back to 3 s. The level is only what is shown:
// the board runs the same frames, sound and state at any.
//
// The cap (new here): run-ahead past the frames it can hide (the game's own after the one a press first shows in) only
// skips the first frames of what a press does, so the frames run are never more than
// that, once the input lag search (Port::Lag::game) has found the game's, and Auto runs at most 1 until it has
// (AheadFrames, AutoCap).
//
// Why these numbers: they are Spelunkomp's, from a Steam Deck. A heavy stretch there is 64 to 96 frames over the
// board's frame in a row, against single frames over now and then in light play (0.7% of a light game's frames); 3 in
// 30 is a stretch begun, not a stray frame, and costs at most 3 late frames a level before stepping down. A frame's
// time within a minute's play varies by 1.6 to 2x between the median and the 95th percentile, and a heavy stretch
// arrives within a frame or two; the 95th percentile of 3 s and 15% kept spare is the step up's margin. They have not
// been measured on this port yet. Offline only: online play has run-ahead off (port/netplay.cpp, Shared).
#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace port {

// The Run-ahead setting's choices: Off, Auto, then 1 to 3 frames. Kept by name (ids off, auto, 1 to 3), so a file's old
// numbers (0 to 2: Off and the frames) keep their meaning, and Auto is written with no number, which an older build
// reads as its default, Off.
inline const std::vector<const char *> kRunAheadChoices = {"Off", "Auto", "1 frame", "2 frames", "3 frames"};
inline const std::vector<const char *> kRunAheadIds = {"off", "auto", "1", "2", "3"};
// ... what an older build's numbers meant (0: Off, 1: 1 frame, 2: 2 frames; a 3 it never offered)
inline const std::vector<const char *> kRunAheadNumbered = {"off", "1", "2", "3"};
// The value a feature has is its choice's place: Auto is 1
inline constexpr int kRunAheadAuto = 1;
// ... and the frames ahead a choice that is not Auto sets
inline constexpr int RunAheadFrames(int choice) {
    return choice >= 2 ? choice - 1 : 0;
}
// The most frames Auto runs ahead until the game's own lag is known
inline constexpr int kAutoUntilKnown = 1;
// The frames run-ahead can hide (`hideable`, Port::Hideable): the game's own frames after the one a press first shows in
// (Port::Lag::game less 1), -1 while the lag is not found yet. Run that far ahead, a
// press shows in the very next picture; further, the first frames of what it does would never be shown at all (the
// picture jumps past them)
// The most frames Auto may run ahead: what can be hidden where that is known, else kAutoUntilKnown
inline constexpr int AutoCap(int hideable) {
    return hideable >= 0 ? (hideable < 3 ? hideable : 3) : kAutoUntilKnown;
}
// The frames run ahead for a choice of the setting (Off, Auto, 1 to 3 frames: the feature's value), Auto's level now and
// what can be hidden (-1: not known yet). Never past what can be hidden; a fixed choice runs as chosen until that is known
inline constexpr int AheadFrames(int choice, int autoLevel, int hideable) {
    if (choice == kRunAheadAuto) {
        const int cap = AutoCap(hideable);
        return autoLevel < cap ? autoLevel : cap;
    }
    const int chosen = RunAheadFrames(choice);
    return hideable >= 0 && hideable < chosen ? hideable : chosen;
}

// The host's clock in ns: Auto's times
inline uint64_t NowNs() {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

class AutoAhead {
public:
    static constexpr int kMost = 3;          // the most frames ahead Auto chooses
    static constexpr int kDownWindow = 30;   // frames looked at for a step down (half a second)
    static constexpr int kDownLate = 3;      // ... and the frames over the board's frame in them that step down
    static constexpr int kUpWindow = 180;    // frames at a level before a step up (3 s): the window it is judged on
    static constexpr int kUpLateMost = 1;    // ... the most frames over the board's frame in it
    static constexpr double kFit = 0.85;     // the share of the board's frame the next level's cost must fit in
    static constexpr int kHoldMost = 1800;   // the longest wait before a step up (30 s), doubled from kUpWindow
    static constexpr int kTakenBack = 600;   // a step down this soon after a step up (10 s) doubles the wait
    static constexpr int kSettled = 3600;    // a minute at a level with no step down: the wait back to kUpWindow

    explicit AutoAhead(double frameMs)
        : m_frameMs(frameMs) {}
    // Back to the start: no frames ahead, nothing measured (Auto just chosen)
    void Reset() {
        m_level = 0;
        m_hold = kUpWindow;
        m_sinceUp = kTakenBack + 1;
        Clear();
    }
    int Level() const { return m_level; }
    // The most frames Auto may be at (AutoCap, from the game's own lag): a level past it is taken off at once, and none is
    // stepped up to past it
    void Cap(int most) { m_cap = std::min(std::max(most, 0), kMost); }
    int Capped() const { return m_cap; }
    // A frame shown, at the board's pace: `hostMs`, the port's time for it; `otherMs`, the part of that not
    // running the board's frames (the picture, a rollback's frames, keeping and putting back); `boardMs`, the time a board
    // frame took in it (its own and each ahead; < 0: none run). True when the level changes (Why says how)
    bool Frame(double hostMs, double otherMs, double boardMs) {
        const bool late = hostMs > m_frameMs;
        if (m_level > m_cap) {
            snprintf(m_why, sizeof m_why, "%d -> %d: the game's own lag is %d frames", m_level, m_cap, m_cap);
            m_downs++;
            m_level = m_cap;
            m_hold = kUpWindow;
            Clear();
            return true;
        }
        Count(late);
        Sample &s = m_ring[m_at % kUpWindow];
        s = {late, static_cast<float>(otherMs), static_cast<float>(boardMs)};
        m_at++;
        m_seen++;
        m_sinceUp++;
        if (m_seen >= kSettled) {
            m_hold = kUpWindow; // (settled: steps up are tried as soon as ever again)
        }
        const int recent = LateIn(kDownWindow);
        if (m_level > 0 && recent >= kDownLate) {
            snprintf(m_why, sizeof m_why, "%d -> %d: %d frames over %.1f ms of the last %d", m_level, m_level - 1, recent, m_frameMs,
                     kDownWindow);
            if (m_sinceUp <= kTakenBack) {
                m_hold = std::min(m_hold * 2, kHoldMost); // (a step up taken back: wait longer before the next)
            }
            m_level--;
            m_downs++;
            Clear();
            return true;
        }
        if (m_level < m_cap && m_seen >= m_hold && LateIn(kUpWindow) <= kUpLateMost) {
            std::vector<float> other, board;
            for (int i = 1; i <= std::min(kUpWindow, m_seen); i++) {
                const Sample &x = m_ring[(m_at - i) % kUpWindow];
                other.push_back(x.other);
                if (x.board >= 0) {
                    board.push_back(x.board);
                }
            }
            if (board.empty()) {
                return false;
            }
            const double o = P95(other), b = P95(board), cost = o + (m_level + 2) * b;
            if (cost <= kFit * m_frameMs) {
                snprintf(m_why, sizeof m_why, "%d -> %d: %.1f ms + %d x %.1f = %.1f ms, within %.0f%% of %.1f", m_level, m_level + 1, o,
                         m_level + 2, b, cost, kFit * 100, m_frameMs);
                m_level++;
                m_ups++;
                m_sinceUp = 0;
                Clear();
                return true;
            }
        }
        return false;
    }
    // The level set from outside (CPS3RECOMP_AHEAD_FORCE_CYCLE, a check's: every few frames another), the frame counted
    bool Force(int level, double hostMs) {
        Count(hostMs > m_frameMs);
        if (level == m_level) {
            return false;
        }
        snprintf(m_why, sizeof m_why, "%d -> %d: forced", m_level, level);
        (level > m_level ? m_ups : m_downs)++;
        m_level = level;
        return true;
    }
    const char *Why() const { return m_why; }
    // What it did, for the end of the run: frames at each level, those over the board's frame, the changes
    void Report(FILE *out) const {
        uint64_t all = 0;
        for (int i = 0; i <= kMost; i++) {
            all += m_frames[i];
        }
        if (!all) {
            return;
        }
        fprintf(out, "run-ahead auto: %llu frames: ", static_cast<unsigned long long>(all));
        for (int i = 0; i <= kMost; i++) {
            fprintf(out, "%s%d ahead %llu (%.1f%%, %llu over %.1f ms)", i ? ", " : "", i, static_cast<unsigned long long>(m_frames[i]),
                    100.0 * static_cast<double>(m_frames[i]) / static_cast<double>(all), static_cast<unsigned long long>(m_over[i]), m_frameMs);
        }
        fprintf(out, "; %llu changes (%llu up, %llu down)\n", static_cast<unsigned long long>(m_ups + m_downs),
                static_cast<unsigned long long>(m_ups), static_cast<unsigned long long>(m_downs));
    }
    uint64_t FramesAt(int level) const { return m_frames[level]; }
    uint64_t Ups() const { return m_ups; }
    uint64_t Downs() const { return m_downs; }
    int Hold() const { return m_hold; }

private:
    struct Sample {
        bool late;
        float other, board;
    };
    void Count(bool late) {
        m_frames[m_level]++;
        m_over[m_level] += late;
    }
    // (the frames over the board's frame among the last `n` at this level)
    int LateIn(int n) const {
        int late = 0;
        for (int i = 1; i <= std::min(n, m_seen); i++) {
            late += m_ring[(m_at - i) % kUpWindow].late;
        }
        return late;
    }
    // (the windows emptied: a new level is judged on its own frames)
    void Clear() {
        m_seen = 0;
    }
    // (the 95th percentile)
    static double P95(std::vector<float> &v) {
        const size_t at = std::min(v.size() - 1, v.size() * 95 / 100);
        std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(at), v.end());
        return v[at];
    }

    double m_frameMs;
    int m_level = 0, m_cap = kMost;
    int m_hold = kUpWindow;
    Sample m_ring[kUpWindow] = {};
    uint64_t m_at = 0;
    int m_seen = 0, m_sinceUp = kTakenBack + 1;
    uint64_t m_frames[kMost + 1] = {}, m_over[kMost + 1] = {}, m_ups = 0, m_downs = 0;
    char m_why[160] = {};
};

} // namespace port
