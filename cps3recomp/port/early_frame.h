// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp); from cps2recomp.
//
// Early frame (the Game page's Input latency): a press starts the next frame at once, before the board's own read of
// the controls. What is meant together lands a few milliseconds apart, though: two buttons (EX moves, throw LP+LK,
// universal overhead MP+MK, taunt HP+HK), or a fireball's button and its last forward. So until the board would have
// read the controls, that frame is put back and run again with what has come since, and shown in place of the one
// before (Port::EarlyAmend). A frame with a button's change in it then has what the board would have read, directions
// and all. A direction after a direction, with no button, is not added: each has its own frame, so a motion is never
// shortened.
#pragma once

#include <cstdint>

namespace port {

// The buttons and the directions (runtime/system.h: kPunch1 to kKick3, kRight to kUp) a frame is run again for
inline constexpr uint16_t kEarlyButtons = 0x3f0, kEarlyDirections = 0xf;

// A player's controls for a frame run early with `read` (the frame before it with `before`), now that `held` is held:
// `read` itself where there is nothing to run it again for. A button the frame had that is let go again is a tap, which
// the next frame ends.
inline constexpr uint16_t EarlyAmended(uint16_t before, uint16_t read, uint16_t held) {
    const uint16_t had = static_cast<uint16_t>((before ^ read) & kEarlyButtons);
    const uint16_t since = static_cast<uint16_t>((read ^ held) & (kEarlyButtons | kEarlyDirections));
    return (had || (since & kEarlyButtons)) && !(had & since) ? static_cast<uint16_t>(read ^ since) : read;
}

// ... every player's, 16 bits each (frontend_sdl.cpp, controlsHeld)
template <uint16_t (*Rule)(uint16_t, uint16_t, uint16_t) = EarlyAmended>
constexpr uint64_t EarlyAmendedAll(uint64_t before, uint64_t read, uint64_t held) {
    uint64_t all = 0;
    for (int at = 0; at < 64; at += 16) {
        all |= static_cast<uint64_t>(Rule(static_cast<uint16_t>(before >> at), static_cast<uint16_t>(read >> at),
                                          static_cast<uint16_t>(held >> at))) << at;
    }
    return all;
}

// What a look at the controls, in the wait for the next frame, says to do
enum class EarlyStep { Wait, Again, Start };

// The last frame's controls (`read`, the frame's before it `before`) and those held now. `pending`: the last frame can
// be run again, until the first look that is `due` (the board would have read its controls by now, and the next frame
// may start), and for that one too. `may`: a frame can be run again now, without which none is started early.
template <uint16_t (*Rule)(uint16_t, uint16_t, uint16_t) = EarlyAmended>
constexpr EarlyStep EarlyLook(uint64_t before, uint64_t read, uint64_t held, bool pending, bool due, bool may) {
    if (pending && EarlyAmendedAll<Rule>(before, read, held) != read) {
        return EarlyStep::Again;
    }
    return due && may && held != read ? EarlyStep::Start : EarlyStep::Wait;
}

} // namespace port
