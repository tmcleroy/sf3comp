// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of recomp-common: https://github.com/tmcleroy/recomp-common
#include "crt_view.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "menu.h"
#include "menu_look.h"
#include "text.h"

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace launcher::crt {

namespace {

using recomp::menu_look::Capitals;
using recomp::menu_look::CrtLook;
using recomp::menu_look::Look;
using recomp::text::Canvas;
using recomp::text::Color;

constexpr unsigned char kJersey[] = {
#include "overlay_font_retro.inc"
};
constexpr float kDot = 1.0f / 75;  // (the letters' dots are 75 of the font's units: a pixel each)
constexpr int kCapital = 10;       // (a capital's height)
constexpr int kRow = kCapital + 4, kBar = kCapital + 7;
constexpr int kLowLines = 576;     // (a screen of this many lines or fewer is a CRT's: 480i, 576i)

}  // namespace

Fit fit_screen(int width, int height, int turn) {
    Fit fit;
    fit.turn = ((turn % 360) + 360) % 360 / 90 * 90;
    width = std::max(width, 1);
    height = std::max(height, 1);
    // (a desktop itself taller than wide is a monitor on its side already: 3:4)
    const bool upended = height > width;
    fit.width = width;
    fit.height = height;
    if (height > kLowLines || upended) {
        const double shape = upended ? 3.0 / 4 : 4.0 / 3;
        if (width > height * shape) {
            fit.width = static_cast<int>(std::lround(height * shape));
        } else {
            fit.height = static_cast<int>(std::lround(width / shape));
        }
        fit.x = (width - fit.width) / 2;
        fit.y = (height - fit.height) / 2;
    }
    // (whole screen lines for each of the picture's; the columns as near 320 as whole ones come, or as wide as the lines
    // are high on a screen whose pixels are square)
    const bool square = height > kLowLines || upended;
    const int step = std::max(1, fit.height / (upended ? 320 : 240));
    const int down = fit.height / step;
    // (a medium resolution monitor's 384 lines or so are too few to halve: as many more columns, or it would be taller than wide)
    const double columns = down > 300 ? down * 4 / 3.0 : 320;
    const int across = fit.width / (square ? step : std::max(1, static_cast<int>(std::lround(fit.width / columns))));
    const bool quarter = fit.turn % 180 != 0;
    fit.w = quarter ? down : across;
    fit.h = quarter ? across : down;
    return fit;
}

Edges usual_edges(int w, int h) {
    // (more at the monitor's own left and right, which are the top and bottom of one on its side)
    return h > w ? Edges{14, 10, 14, 10} : Edges{10, 14, 10, 14};
}

Edges turned_edges(const Edges& edges, int turn) {
    // (turned to the right, the picture's top is at the monitor's right edge)
    const int from[4] = {edges.top, edges.right, edges.bottom, edges.left};
    const int by = ((turn % 360) + 360) % 360 / 90;
    return {from[by % 4], from[(1 + by) % 4], from[(2 + by) % 4], from[(3 + by) % 4]};
}

bool change_edges(Edges& edges, int w, int h, int wider, int higher, int across, int down) {
    const Edges usual = usual_edges(w, h);
    const Edges to{edges.top - higher + down, edges.right - wider - across, edges.bottom - higher - down, edges.left - wider + across};
    const auto good = [](int step, int from) { return from + step >= 0 && from + step <= kMostEdge; };
    if (!good(to.top, usual.top) || !good(to.right, usual.right) || !good(to.bottom, usual.bottom) || !good(to.left, usual.left)) {
        return false;
    }
    edges = to;
    return true;
}

// The letters: each drawn once, its dots a pixel each. A Hangul syllable is the dot font's
struct View::Letters {
    struct Glyph {
        std::vector<unsigned char> dots;
        int w = 0, h = 0, x = 0, y = 0, advance = 0;
    };
    stbtt_fontinfo font{};
    bool good = false;
    std::map<uint32_t, Glyph> glyphs;

    Letters() { good = stbtt_InitFont(&font, kJersey, 0) != 0; }
    const Glyph& of(uint32_t code) {
        auto found = glyphs.find(code);
        if (found != glyphs.end()) {
            return found->second;
        }
        Glyph glyph;
        const int index = good ? stbtt_FindGlyphIndex(&font, static_cast<int>(code)) : 0;
        if (good && (index != 0 || code == '?')) {
            int advance = 0, left = 0;
            stbtt_GetGlyphHMetrics(&font, index, &advance, &left);
            glyph.advance = static_cast<int>(std::lround(static_cast<float>(advance) * kDot));
            if (unsigned char* made = stbtt_GetGlyphBitmap(&font, kDot, kDot, index, &glyph.w, &glyph.h, &glyph.x, &glyph.y)) {
                glyph.dots.assign(made, made + static_cast<size_t>(glyph.w) * static_cast<size_t>(glyph.h));
                stbtt_FreeBitmap(made, nullptr);
            } else {
                glyph.w = glyph.h = 0;
            }
        } else if (code != '?') {
            glyph = of('?');
        }
        return glyphs.emplace(code, std::move(glyph)).first->second;
    }
    int width(const std::string& text) {
        int width = 0;
        for (size_t at = 0, bytes = 0; at < text.size(); at += bytes) {
            const uint32_t code = recomp::text::Decode(text.data() + at, text.size() - at, bytes);
            width += recomp::text::Hangul(code) ? 8 : of(code).advance;
        }
        return width;
    }
    // `y`: the capitals' top. Nothing is drawn left of `from` or from `to` on
    void draw(const Canvas& canvas, int x, int y, const std::string& text, Color color, int from = 0, int to = 1 << 20) {
        from = std::max(from, 0);
        to = std::min(to, canvas.width);
        for (size_t at = 0, bytes = 0; at < text.size() && x < to; at += bytes) {
            const uint32_t code = recomp::text::Decode(text.data() + at, text.size() - at, bytes);
            if (recomp::text::Hangul(code)) {
                if (x >= from && x + 7 <= to) {
                    canvas.Syllable(static_cast<float>(x), static_cast<float>(y + 2), 1, code, color);
                }
                x += 8;
                continue;
            }
            const Glyph& glyph = of(code);
            for (int row = 0; row < glyph.h; row++) {
                for (int column = 0; column < glyph.w; column++) {
                    const int px = x + glyph.x + column, py = y + kCapital + glyph.y + row;
                    if (px >= from && px < to && glyph.dots[static_cast<size_t>(row) * static_cast<size_t>(glyph.w) + static_cast<size_t>(column)] > 127) {
                        canvas.Fill(static_cast<float>(px), static_cast<float>(py), 1, 1, color);
                    }
                }
            }
            x += glyph.advance;
        }
    }
    // Cut short with ".." to fit
    std::string cut(std::string text, int room) {
        if (width(text) <= room) {
            return text;
        }
        while (!text.empty() && width(text + "..") > room) {
            size_t end = text.size() - 1;
            while (end && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) {
                end--;
            }
            text.resize(end);
        }
        while (!text.empty() && text.back() == ' ') {
            text.pop_back();
        }
        return text + "..";
    }
    // Cut before its last words, those kept: for names the same up to where they are cut ("Game II..Black Label")
    std::string cut_middle(const std::string& text, int room) {
        std::string end;
        for (size_t space = text.rfind(' '); space != std::string::npos && space > 0; space = text.rfind(' ', space - 1)) {
            const std::string words = text.substr(space + 1);
            if (width(words) > room * 11 / 20) {
                break;
            }
            end = words;
        }
        return end.empty() ? cut(text, room) : cut(text, room - width(end)) + end;
    }
    // In lines of at most `room`, broken at spaces; the last of `most` cut short
    std::vector<std::string> wrap(const std::string& text, int room, size_t most) {
        std::vector<std::string> lines;
        std::string line;
        for (size_t at = 0; at < text.size();) {
            size_t end = text.find(' ', at);
            end = end == std::string::npos ? text.size() : end;
            const std::string longer = line.empty() ? text.substr(at, end - at) : line + " " + text.substr(at, end - at);
            if (!line.empty() && width(longer) > room) {
                if (lines.size() + 1 >= most) {
                    line += " " + text.substr(at);
                    break;
                }
                lines.push_back(line);
                line = text.substr(at, end - at);
            } else {
                line = longer;
            }
            at = end + 1;
        }
        if (!line.empty() && most > 0) {
            lines.push_back(line);
        }
        for (std::string& one : lines) {
            one = cut(one, room);
        }
        return lines;
    }
    // Within `room`, going to its end and back to its start when it is longer
    void scrolled(const Canvas& canvas, int x, int y, int room, const std::string& text, Color color, double seconds) {
        const int over = width(text) - room;
        int shift = 0;
        if (over > 0) {
            constexpr double kRest = 1.2, kSpeed = 30;
            const double cycle = 2 * kRest + over / kSpeed;
            shift = static_cast<int>(std::clamp((std::fmod(std::max(seconds, 0.0), cycle) - kRest) * kSpeed, 0.0, static_cast<double>(over)));
        }
        draw(canvas, x - shift, y, text, color, x, x + room);
    }
};

View::View() : letters_(std::make_unique<Letters>()) {}
View::~View() = default;

void View::draw(const Model& model, double seconds, uint32_t* pixels, int w, int h) {
    if (w <= 0 || h <= 0) {
        return;
    }
    std::fill(pixels, pixels + static_cast<size_t>(w) * static_cast<size_t>(h), 0xFF000000u);
    const Canvas canvas{pixels, w, h};
    const Look look = CrtLook(w, h);
    Letters& letters = *letters_;
    const auto box = [&](int x, int y, int bw, int bh, Color color) {
        canvas.Fill(static_cast<float>(x), static_cast<float>(y), static_cast<float>(bw), static_cast<float>(bh), color);
    };
    // (the edges a CRT hides)
    const bool tall = h > w;
    const Edges usual = usual_edges(w, h);
    const int left = usual.left + model.edges.left, right = w - usual.right - model.edges.right;
    const int top = usual.top + model.edges.top, bottom = h - usual.bottom - model.edges.bottom;
    box(left, top, right - left, bottom - top, look.panel);

    const size_t count = model.names.size();
    const size_t chosen = count ? std::min(model.chosen, count - 1) : 0;
    box(left, top, right - left, kBar, look.strip);
    const std::string place = model.single || !count ? "" : std::to_string(chosen + 1) + "/" + std::to_string(count);
    const int place_w = letters.width(place);
    letters.draw(canvas, left + 5, top + 4, letters.cut(Capitals(model.title), right - left - 18 - place_w), look.textColor);
    letters.draw(canvas, right - 5 - place_w, top + 4, place, look.dim);

    const int foot = bottom - kBar;
    box(left, foot, right - left, kBar, look.strip);
    {
        const std::string play = count ? "A: " + Capitals(model.play) : "", menu = "B: " + Capitals(model.menu);
        const std::string page = "LB/RB: " + Capitals(model.page);
        int x = left + 5;
        letters.draw(canvas, x, foot + 4, play, look.dim);
        x += play.empty() ? 0 : letters.width(play) + 12;
        const int page_w = letters.width(page);
        if (!model.single && count && x + letters.width(menu) + 12 + page_w <= right - 5) {
            letters.draw(canvas, x, foot + 4, menu, look.dim);
            letters.draw(canvas, right - 5 - page_w, foot + 4, page, look.dim);
        } else {
            letters.draw(canvas, right - 5 - letters.width(menu), foot + 4, menu, look.dim);
        }
    }

    const int y0 = top + kBar + 5, y1 = foot - 4;
    const int in_left = left + 5, in_right = right - 5;
    rows_ = 1;

    // The version, or the note in its place, in lines from `y`; what it took
    const auto said = [&](int x, int y, int room, size_t most) {
        if (!model.note.empty()) {
            const std::vector<std::string> lines = letters.wrap(Capitals(model.note), room, most);
            for (const std::string& line : lines) {
                letters.draw(canvas, x + (room - letters.width(line)) / 2, y, line, look.danger);
                y += kRow;
            }
            return;
        }
        const std::string version = Capitals(model.version);
        if (version.empty()) {
            return;
        }
        const int arrow = letters.width("<");
        const int inside = model.versions ? room - 2 * arrow - 8 : room;
        const int x0 = x + (room - inside) / 2;
        const int width = letters.width(version);
        letters.scrolled(canvas, width < inside ? x0 + (inside - width) / 2 : x0, y, inside, version, look.value, seconds);
        if (model.versions) {
            letters.draw(canvas, x, y, "<", look.accent);
            letters.draw(canvas, x + room - letters.width(">"), y, ">", look.accent);
        }
    };
    // The picture, whole and in its own shape, in the middle of a box; a frame alone while there is none
    const auto picture = [&](int x, int y, int bw, int bh) {
        const Picture* one = model.picture;
        if (!one || one->w <= 0 || one->h <= 0) {
            box(x, y, bw, bh, look.line);
            box(x + 1, y + 1, bw - 2, bh - 2, look.strip);
            return;
        }
        // (the shape of one of these pixels: the whole picture is 4:3, or 3:4 on its side)
        const double pixel = (tall ? 3.0 / 4 : 4.0 / 3) / (static_cast<double>(w) / h);
        // (the box is a pixel larger each way: the line round it)
        const double shape = one->w * one->aspect / one->h / pixel;
        int pw = bw - 2, ph = static_cast<int>(std::lround(pw / shape));
        if (ph > bh - 2) {
            ph = bh - 2;
            pw = static_cast<int>(std::lround(ph * shape));
        }
        pw = std::max(pw, 1);
        ph = std::max(ph, 1);
        const int px = x + (bw - pw) / 2, py = y + (bh - ph) / 2;
        if (scaled_serial_ != one->serial || scaled_w_ != pw || scaled_h_ != ph || scaled_.empty()) {
            scaled_serial_ = one->serial;
            scaled_w_ = pw;
            scaled_h_ = ph;
            scaled_.assign(static_cast<size_t>(pw) * static_cast<size_t>(ph), 0xFF000000u);
            // (each pixel the average of what it covers: one line in three of a picture would leave its letters in pieces)
            for (int row = 0; row < ph; row++) {
                const double top_y = static_cast<double>(row) * one->h / ph, low_y = static_cast<double>(row + 1) * one->h / ph;
                for (int column = 0; column < pw; column++) {
                    const double left_x = static_cast<double>(column) * one->w / pw, far_x = static_cast<double>(column + 1) * one->w / pw;
                    double sum[3] = {}, area = 0;
                    for (int sy = static_cast<int>(top_y); sy < one->h && sy < low_y; sy++) {
                        const double high = std::min<double>(low_y, sy + 1) - std::max<double>(top_y, sy);
                        for (int sx = static_cast<int>(left_x); sx < one->w && sx < far_x; sx++) {
                            const double part = high * (std::min<double>(far_x, sx + 1) - std::max<double>(left_x, sx));
                            const uint32_t color = one->pixels[static_cast<size_t>(sy) * static_cast<size_t>(one->w) + static_cast<size_t>(sx)];
                            for (int c = 0; c < 3; c++) {
                                sum[c] += part * ((color >> (8 * c)) & 0xFF);
                            }
                            area += part;
                        }
                    }
                    uint32_t made = 0xFF000000u;
                    for (int c = 0; c < 3 && area > 0; c++) {
                        made |= static_cast<uint32_t>(std::clamp(sum[c] / area + 0.5, 0.0, 255.0)) << (8 * c);
                    }
                    scaled_[static_cast<size_t>(row) * static_cast<size_t>(pw) + static_cast<size_t>(column)] = made;
                }
            }
        }
        box(px - 1, py - 1, pw + 2, ph + 2, look.line);
        for (int row = 0; row < ph; row++) {
            for (int column = 0; column < pw; column++) {
                if (px + column >= 0 && px + column < w && py + row >= 0 && py + row < h) {
                    pixels[static_cast<size_t>(py + row) * static_cast<size_t>(w) + static_cast<size_t>(px + column)] =
                        scaled_[static_cast<size_t>(row) * static_cast<size_t>(pw) + static_cast<size_t>(column)];
                }
            }
        }
    };
    const auto list = [&](int x, int y, int room, int height) {
        const int rows = std::max(1, height / kRow);
        rows_ = rows;
        const int total = static_cast<int>(count), at = static_cast<int>(chosen);
        const int first = std::clamp(at - rows / 2, 0, std::max(0, total - rows));
        const bool bar = total > rows;
        const int names = bar ? room - 6 : room;
        for (int i = 0; i < rows && first + i < total; i++) {
            const bool on = first + i == at;
            const int row = y + i * kRow;
            const std::string name = Capitals(model.names[static_cast<size_t>(first + i)]);
            if (on) {
                box(x, row, names, kRow, look.focusFill);
                letters.scrolled(canvas, x + 4, row + 2, names - 8, name, look.onAccent, seconds);
            } else {
                std::string shown = letters.cut(name, names - 8);
                const auto same = [&](int other) {
                    return other >= 0 && other < total && letters.cut(Capitals(model.names[static_cast<size_t>(other)]), names - 8) == shown;
                };
                if (shown != name && (same(first + i - 1) || same(first + i + 1))) {
                    shown = letters.cut_middle(name, names - 8);
                }
                letters.draw(canvas, x + 4, row + 2, shown, look.textColor);
            }
        }
        if (bar) {
            const int height_all = rows * kRow, size = std::max(8, height_all * rows / total);
            box(x + room - 3, y, 3, height_all, look.strip);
            box(x + room - 3, y + (height_all - size) * first / (total - rows), 3, size, look.line);
        }
    };

    if (!count) {
        const std::vector<std::string> lines = letters.wrap(Capitals(model.empty), in_right - in_left - 8, static_cast<size_t>(std::max(1, (y1 - y0) / kRow)));
        int y = y0 + (y1 - y0 - static_cast<int>(lines.size()) * kRow) / 2;
        for (const std::string& line : lines) {
            letters.draw(canvas, (left + right - letters.width(line)) / 2, y, line, look.textColor);
            y += kRow;
        }
    } else if (model.single) {
        const bool words = !model.note.empty() || !model.version.empty();
        const int low = words ? 2 * kRow + 4 : 0;
        picture(in_left, y0, in_right - in_left, y1 - y0 - low);
        said(in_left, y1 - low + 6, in_right - in_left, 2);
    } else if (!tall) {
        const int pane = (in_right - in_left) * 40 / 100;
        const int px = in_right - pane;
        list(in_left, y0, px - in_left - 7, y1 - y0);
        // (a box of the picture's own shape, up to a little over half of the height: the words are under it)
        const double shape = model.picture && model.picture->h > 0 ? model.picture->w * model.picture->aspect / model.picture->h : 4.0 / 3;
        const int high = std::min((y1 - y0) * 58 / 100, static_cast<int>(std::lround(pane / shape)));
        picture(px, y0, pane, high);
        int y = y0 + high + 6;
        const size_t room = static_cast<size_t>(std::max(1, (y1 - y) / kRow));
        const std::vector<std::string> name = letters.wrap(Capitals(model.names[chosen]), pane, room > 1 ? room - 1 : 1);
        for (const std::string& line : name) {
            letters.draw(canvas, px, y, line, look.strong);
            y += kRow;
        }
        if (name.size() < room) {
            said(px, y + 2, pane, room - name.size());
        }
    } else {
        const int high = (y1 - y0) * 52 / 100;
        picture(in_left, y0, in_right - in_left, high);
        said(in_left + 4, y0 + high + 6, in_right - in_left - 8, 1);
        const int line = y0 + high + 6 + kCapital + 5;
        box(in_left, line, in_right - in_left, 1, look.line);
        list(in_left, line + 4, in_right - in_left, y1 - line - 4);
    }

    if (model.menu_open && !model.lines.empty()) {
        if (model.sizing) {
            box(left, top, right - left, 1, look.strong);
            box(left, bottom - 1, right - left, 1, look.strong);
            box(left, top, 1, bottom - top, look.strong);
            box(right - 1, top, 1, bottom - top, look.strong);
        } else {
            Color shade = look.shade;
            shade.a = 150;
            box(0, 0, w, h, shade);
        }
        const int room = std::min(right - left - 12, 230);
        const int high = static_cast<int>(model.lines.size()) * kRow + 12;
        const int x = (left + right - room) / 2, y = (top + bottom - high) / 2;
        box(x - 1, y - 1, room + 2, high + 2, look.line);
        box(x, y, room, high, look.panel);
        for (size_t i = 0; i < model.lines.size(); i++) {
            const MenuLine& one = model.lines[i];
            const bool on = i == model.line;
            const int row = y + 6 + static_cast<int>(i) * kRow;
            if (on) {
                box(x + 5, row, room - 10, kRow, look.focusFill);
            }
            const std::string value = one.value.empty() ? "" : "< " + Capitals(one.value) + " >";
            const int value_w = letters.width(value);
            letters.draw(canvas, x + 10, row + 2, letters.cut(Capitals(one.label), room - 26 - value_w),
                         on ? look.onAccent : one.danger ? look.danger : look.textColor);
            letters.draw(canvas, x + room - 10 - value_w, row + 2, value, on ? look.onAccent : look.value);
        }
    }
}

}  // namespace launcher::crt
