// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp).
//
// A match replay's file (.s3r, replay.h) as far as its head: what it is of, when, how long. The one reader of it: the
// game lists its own from it (replay.cpp), and the launcher's Tools tab every game's, without linking the game's code.
// Header only, C++17.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <utility>
#include <vector>

namespace port {

constexpr char kReplayMagic[4] = {'S', '3', 'R', 'P'};
constexpr uint32_t kReplayFormat = 1;
constexpr const char *kReplayExtension = ".s3r";
constexpr size_t kReplayHeadMost = 16384; // (a head is never longer)

struct ReplayHead {
    std::string game, version, label;
    uint32_t stateVersion = 0;
    int64_t when = 0;
    uint32_t frames = 0, fought = 0;
    bool online = false;
    std::vector<std::pair<std::string, int>> features;
    uint32_t rawSize = 0, packedSize = 0; // (the body that follows: its size, and packed)
};

struct ReplayIn {
    const std::vector<uint8_t> &bytes;
    size_t at = 0;
    bool ok = true;
    explicit ReplayIn(const std::vector<uint8_t> &from) : bytes(from) {
    }
    bool Raw(void *p, size_t size) {
        if (!ok || size > bytes.size() - at) {
            ok = false;
            return false;
        }
        if (size) {
            memcpy(p, bytes.data() + at, size);
        }
        at += size;
        return true;
    }
    uint32_t U32() {
        uint8_t b[4] = {};
        Raw(b, 4);
        return b[0] | (b[1] << 8) | (b[2] << 16) | (static_cast<uint32_t>(b[3]) << 24);
    }
    uint16_t U16() {
        uint8_t b[2] = {};
        Raw(b, 2);
        return static_cast<uint16_t>(b[0] | (b[1] << 8));
    }
    std::string Text() {
        const uint32_t size = U32();
        if (!ok || size > bytes.size() - at) {
            ok = false;
            return {};
        }
        std::string text(reinterpret_cast<const char *>(bytes.data() + at), size);
        at += size;
        return text;
    }
};

// (false, and why: not a replay, or cut short. Leaves `in` where the packed body begins)
inline bool ReadReplayHead(ReplayIn &in, ReplayHead &head, std::string &error) {
    char magic[4] = {};
    in.Raw(magic, 4);
    if (!in.ok || memcmp(magic, kReplayMagic, 4) != 0 || in.U32() != kReplayFormat) {
        error = "not a replay this build reads";
        return false;
    }
    head = {};
    head.game = in.Text();
    head.version = in.Text();
    head.stateVersion = in.U32();
    const uint64_t low = in.U32(), high = in.U32();
    head.when = static_cast<int64_t>(low | (high << 32));
    head.frames = in.U32();
    head.fought = in.U32();
    head.online = in.U32() != 0;
    head.label = in.Text();
    const uint32_t features = in.U32();
    for (uint32_t n = 0; n < features && in.ok; n++) {
        std::string name = in.Text();
        head.features.push_back({std::move(name), static_cast<int>(in.U32())});
    }
    head.rawSize = in.U32();
    head.packedSize = in.U32();
    if (!in.ok) {
        error = "the replay's file is cut short";
    }
    return in.ok;
}

inline std::string ReplayLength(uint32_t frames) { // "1:35"
    const uint32_t seconds = frames / 60;
    char text[24];
    snprintf(text, sizeof(text), "%u:%02u", seconds / 60, seconds % 60);
    return text;
}

// "Dec 03 21:40  1:35  label": how a match is listed, in the game's menu and the launcher's Tools tab
inline std::string ReplayTitle(int64_t when_, uint32_t frames, const std::string &label) {
    char stamp[32] = "";
    const std::time_t when = static_cast<std::time_t>(when_);
    if (const std::tm *local = std::localtime(&when)) {
        std::strftime(stamp, sizeof(stamp), "%b %d %H:%M", local);
    }
    return std::string(stamp) + "  " + ReplayLength(frames) + (label.empty() ? "" : "  " + label);
}

} // namespace port
