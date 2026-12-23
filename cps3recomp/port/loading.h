// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of sf3comp.
//
// The loading screen: shown in place of the game while it is run, unseen and faster than play, to where something begins
// (the title, a training session, a mode's start, a jump in a recording). A word and a bar that goes round, as nothing
// says how long is left. In the menu's look (recomp-common/menu_look.h).
#pragma once

#include "../recomp-common/menu_look.h"
#include "../recomp-common/text.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace port {

// `words`: "Loading" in the player's language. `step`: counts up by one each time it is drawn (the bar's place)
inline void DrawLoading(uint32_t *pixels, int width, int height, bool crt, int step, const char *words = "Loading") {
    using namespace recomp::menu_look;
    const Canvas canvas{pixels, width, height};
    const Look look = crt ? CrtLook(width, height) : WindowLook(width, height);
    const float w = static_cast<float>(width), h = static_cast<float>(height), dot = look.dot;
    const float across = recomp::text::TextWidth(words, dot) - dot;
    canvas.Chars(std::round((w - across) / 2), std::round(h / 2 - 12 * dot), dot, words, std::strlen(words), look.textColor);
    const float bar = 60 * dot, part = 18 * dot, left = std::round((w - bar) / 2), top = std::round(h / 2 + 2 * dot), tall = 2 * dot;
    canvas.Fill(left, top, bar, tall, look.line);
    const float at = static_cast<float>(step % 13) * 6 * dot - part; // (in at the left, out at the right)
    const float x0 = std::max(at, 0.0f), x1 = std::min(at + part, bar);
    if (x1 > x0) {
        canvas.Fill(left + x0, top, x1 - x0, tall, look.accent);
    }
}

} // namespace port
