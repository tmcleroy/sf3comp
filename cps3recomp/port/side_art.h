// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp); from spelunkomp's port/side_art.h.
//
// The Display page's Side art: the game's own pictures (its title, the art of character select, each fighter's
// portrait) in the space a 4:3 picture leaves at its sides in a wide window, one each side, over a blurred, darkened
// copy of themselves that fills the side. Nothing is shipped: each picture is made from the player's own ROM set, by
// the game program run again headless (--make-side-art FOLDER) through moments game.cfg names, each a frame of a run
// from the power on:
//
//   side_art_1 = Title | 1480 | 0 0 384 224        (its name, the frame, then the part kept: x y width height, in
//                                                   the board's 384 x 224; none: all of it)
//   side_art_2 = Fighter: Ryu | 2210 | 8 32 160 192 | | 1700:4:0x10    (then, if it needs them, the features of a
//                                                   run of its own, as side_art_features names them, and that run's
//                                                   controls, as side_art_press ("none": no controls). The moments
//                                                   that need the same are made in one run, each set of them in a run
//                                                   of its own)
//   side_art_3 = Gill | 2295 | layers tilemap1+tilemap2 0 0 384 180   (or "layers NAMES" then the part: only the
//                                                   scene export's layers named are drawn (port/scene.h: tilemap1-4,
//                                                   objects-N, text), so that text, a timer or a cursor on another
//                                                   layer never lands on the picture)
//   side_art_features = skip_intro                 (the features every run has, as --features names them; free
//                                                   play always, widescreen never)
//   side_art_press = 1600:4:0x8000 1700:4:0x10    (the controls held, FRAME:COUNT:BITS[:PLAYER]: the bits as
//                                                   port.h's buttons, cps3recomp::Button)
//
// A moment named "Fighter: NAME" is that fighter's portrait (NAME as the game's sources name the character:
// Game::fighterName): Side art picture's "Follow the fighters" shows player 1's fighter's on the left and player 2's
// on the right while they fight. Its "Cover" shows the game's cover instead, the launcher's
// (recomp-common/game_covers.h: its arcade flyers, downloaded for the player, or the player's own): the one the
// Library shows, on both sides, or with "Two covers" the next one on the right; they are only read where they are. The
// pictures go to the game's folder (side-art/: <name>.png, and side-art.txt, which says which game.cfg's moments they
// were made for and each one's pixel shape). A player's own left.png or right.png there is shown in that side's place
// instead of what was made, and split.png for Split. Painted into the backdrop under the picture (the bezel's:
// bezel.h, present.h SetBackdrop), over the bezel where there is one; never over the picture, never read by or written
// to the board.
#pragma once

#include <SDL3/SDL.h>

#include "game_covers.h"
#include "png_write.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace port {

constexpr int kSideArtMost = 128; // (side_art_1 to side_art_128)
inline constexpr const char *kSideArtFighter = "Fighter: ";

struct SideArtMoment {
    std::string name, file;      // (file: the name made safe, "fighter--ryu.png")
    std::string features, press; // (its run's, beside side_art_features: the 4th and 5th fields)
    std::string Run() const {    // (moments with the same are made in one run)
        return features + "\n" + press;
    }
    uint64_t frame = 0;
    int x = 0, y = 0, w = 0, h = 0; // (w 0: the whole picture)
    // (layers: the scene export's layers drawn alone, back to front over the backdrop, joined by +: "tilemap1+tilemap2"
    // ("tilemap" alone is all four, "objects" all objects-N: a name ending in * is a prefix); none: the picture as shown.
    // "!" before a name leaves that layer out of the others named: "tilemap*+objects*+!text")
    std::string layers;
    bool Layered() const {
        return !layers.empty();
    }
    bool Fighter() const {
        return name.rfind(kSideArtFighter, 0) == 0;
    }
};

struct SideArtPlan {
    std::vector<SideArtMoment> moments;
    std::string features, press;
    std::string Key() const { // (what the pictures were made from: they are made again when it changes)
        std::string key = "1|" + features + "|" + press;
        for (const SideArtMoment &m : moments) {
            key += "|" + m.name + ":" + std::to_string(m.frame) + ":" + std::to_string(m.x) + "," + std::to_string(m.y) + "," +
                   std::to_string(m.w) + "," + std::to_string(m.h) + ":" + m.features + ":" + m.press +
                   (m.Layered() ? ":layers " + m.layers : std::string());
        }
        return key;
    }
    // The runs the moments need, in the order of their first moments
    std::vector<std::string> Runs() const {
        std::vector<std::string> runs;
        for (const SideArtMoment &m : moments) {
            if (std::find(runs.begin(), runs.end(), m.Run()) == runs.end()) {
                runs.push_back(m.Run());
            }
        }
        return runs;
    }
};

inline std::string SideArtTrim(const std::string &s) {
    const size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

// game.cfg's moments, from its side_art lines ("key = value", a line each: tools/gamecfg.py's GAME_SIDE_ART_LINES;
// none: the game has no side art)
inline SideArtPlan ReadSideArtPlan(const char *lines) {
    SideArtPlan plan;
    std::vector<std::string> numbered(kSideArtMost + 1);
    std::stringstream in(lines ? lines : "");
    for (std::string line; std::getline(in, line);) {
        const size_t equals = line.find('=');
        if (equals == std::string::npos) {
            continue;
        }
        const std::string key = SideArtTrim(line.substr(0, equals)), value = SideArtTrim(line.substr(equals + 1));
        if (key == "side_art_features") {
            plan.features = value;
        } else if (key == "side_art_press") {
            plan.press = value;
        } else if (key.rfind("side_art_", 0) == 0) {
            const int n = atoi(key.c_str() + 9);
            if (n >= 1 && n <= kSideArtMost) {
                numbered[n] = value;
            }
        }
    }
    for (int n = 1; n <= kSideArtMost; n++) {
        if (numbered[n].empty()) {
            continue;
        }
        std::vector<std::string> fields;
        std::stringstream fieldsIn(numbered[n]);
        for (std::string f; std::getline(fieldsIn, f, '|');) {
            fields.push_back(SideArtTrim(f));
        }
        if (fields.size() < 2 || fields[0].empty()) {
            continue;
        }
        SideArtMoment m;
        m.name = fields[0];
        m.frame = strtoull(fields[1].c_str(), nullptr, 0);
        if (fields.size() > 2) {
            std::string part = fields[2];
            if (part.rfind("layers", 0) == 0) { // ("layers NAMES [X Y W H]")
                part = SideArtTrim(part.substr(6));
                const size_t space = part.find_first_of(" \t");
                m.layers = part.substr(0, space);
                part = space == std::string::npos ? std::string() : SideArtTrim(part.substr(space));
            }
            sscanf(part.c_str(), "%d %d %d %d", &m.x, &m.y, &m.w, &m.h);
        }
        if (fields.size() > 3) {
            m.features = fields[3];
        }
        if (fields.size() > 4) {
            m.press = fields[4];
        }
        for (char c : m.name) {
            m.file += std::isalnum(static_cast<unsigned char>(c)) ? static_cast<char>(std::tolower(static_cast<unsigned char>(c))) : '-';
        }
        m.file += ".png";
        plan.moments.push_back(m);
    }
    for (SideArtMoment &m : plan.moments) {
        m.press = m.press == "none" ? std::string() : m.press.empty() ? plan.press : m.press;
    }
    return plan;
}

// The plan's names for the Side art picture row: the moments' that are not a fighter's portrait
inline std::vector<std::string> SideArtNames(const SideArtPlan &plan) {
    std::vector<std::string> names;
    for (const SideArtMoment &m : plan.moments) {
        if (!m.Fighter()) {
            names.push_back(m.name);
        }
    }
    return names;
}

// ... and the ids the choice is kept by, in the same order ("picture-title", "picture-fighter--ryu")
inline std::vector<std::string> SideArtIds(const SideArtPlan &plan) {
    std::vector<std::string> ids;
    for (const bool fighter : {false, true}) {
        for (const SideArtMoment &m : plan.moments) {
            if (m.Fighter() == fighter) {
                ids.push_back("picture-" + m.file.substr(0, m.file.size() - 4));
            }
        }
    }
    return ids;
}

inline std::filesystem::path SideArtPath(const std::string &folder) {
    return std::filesystem::path(std::u8string(folder.begin(), folder.end()));
}

// The player's own pictures as they are now (left.png, right.png, split.png: each one's time, or none), to see one
// put in the folder or changed after Show side art folder opened it, and show it at once
inline std::string OwnSideArtStamp(const std::string &folder) {
    std::string stamp;
    for (const char *name : {"left.png", "right.png", "split.png"}) {
        std::error_code e;
        const auto when = std::filesystem::last_write_time(SideArtPath(folder) / name, e);
        stamp += e ? std::string("-") : std::to_string(static_cast<long long>(when.time_since_epoch().count()));
        stamp += ' ';
    }
    return stamp;
}

// Whether the folder has pictures made for this plan (side-art.txt's first line its key)
inline bool SideArtMade(const std::string &folder, const SideArtPlan &plan) {
    std::ifstream in(SideArtPath(folder) / "side-art.txt");
    std::string key;
    return std::getline(in, key) && key == plan.Key();
}

// Whether a layer (its scene export name) is drawn for a moment's layers: some name of the list matches it (exactly, or
// as a prefix where the name ends in *, and "tilemap" or "objects" alone as "tilemap*" and "objects*") and no "!" one
inline bool SideArtLayerWanted(const std::string &spec, std::string layer) {
    if (const size_t number = layer.find('#'); number != std::string::npos) {
        layer.resize(number); // ("objects-1#2": a name twice)
    }
    bool wanted = false;
    std::stringstream in(spec);
    for (std::string name; std::getline(in, name, '+');) {
        const bool leave = !name.empty() && name[0] == '!';
        if (leave) {
            name.erase(0, 1);
        }
        if (name == "tilemap" || name == "objects") {
            name += "*";
        }
        const bool prefix = !name.empty() && name.back() == '*';
        if (prefix ? layer.rfind(name.substr(0, name.size() - 1), 0) == 0 : layer == name) {
            if (leave) {
                return false;
            }
            wanted = true;
        }
    }
    return wanted;
}

// A moment's picture (the board's, w x h, red in the low byte) cut to its part and written
inline bool SaveSideArt(const std::string &folder, const SideArtMoment &m, const std::vector<uint32_t> &picture, int w, int h) {
    const int x0 = std::clamp(m.x, 0, w), y0 = std::clamp(m.y, 0, h);
    const int cw = m.w > 0 ? std::min(m.w, w - x0) : w - x0, ch = m.h > 0 ? std::min(m.h, h - y0) : h - y0;
    if (cw <= 0 || ch <= 0 || picture.size() < static_cast<size_t>(w) * h) {
        return false;
    }
    std::vector<uint32_t> cut(static_cast<size_t>(cw) * ch);
    for (int y = 0; y < ch; y++) {
        for (int x = 0; x < cw; x++) {
            cut[static_cast<size_t>(y) * cw + x] = picture[static_cast<size_t>(y0 + y) * w + x0 + x] | 0xFF000000u;
        }
    }
    std::error_code e;
    std::filesystem::create_directories(SideArtPath(folder), e);
    const std::string path = (SideArtPath(folder) / m.file).string();
    return WritePng(path.c_str(), cut.data(), static_cast<uint32_t>(cw), static_cast<uint32_t>(ch));
}

// side-art.txt, written last: the plan's key, then each picture made and its pixel shape
inline void FinishSideArt(const std::string &folder, const SideArtPlan &plan, double pixelAspect) {
    std::ofstream out(SideArtPath(folder) / "side-art.txt");
    out << plan.Key() << "\n";
    for (const SideArtMoment &m : plan.moments) {
        out << m.file << " " << pixelAspect << "\n";
    }
}

// Export pictures (the Game page's Pictures page): each picture made for the plan copied to `out` as "<game> <name>.png",
// a name that is a file name everywhere ("Fighter: Chun-Li" as "Fighter Chun-Li"); the number copied, or -1 with none
inline int ExportSideArt(const std::string &folder, const SideArtPlan &plan, const std::string &out, const std::string &game) {
    std::error_code e;
    const std::filesystem::path to = SideArtPath(out);
    std::filesystem::create_directories(to, e);
    int copied = 0;
    for (const SideArtMoment &m : plan.moments) {
        std::string name;
        for (const char c : game + " " + m.name) {
            const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == ' ';
            if (ok && !(c == ' ' && (name.empty() || name.back() == ' '))) {
                name += c;
            }
        }
        e.clear();
        std::filesystem::copy_file(SideArtPath(folder) / m.file, to / std::filesystem::u8path(name + ".png"),
                                   std::filesystem::copy_options::overwrite_existing, e);
        copied += e ? 0 : 1;
    }
    return copied ? copied : -1;
}

class SideArt {
public:
    // How they are shown (the features: main.cpp): `split` one picture cut in two, its left half on the left and its
    // right half on the right, each against the game's picture (else one each side); `fill` each made as large as
    // fills its side, cut where it is larger (else all of it, as large as fits, over a blurred copy); `pick` -1 the
    // game's own order (the first on the left, the second on the right; split: the first), else that made picture
    // for both sides; `left` and `right`: a fighter's name for that side's portrait (Follow the fighters), "" none;
    // `cover`: 1 the game's cover on both sides, 2 its next on the right (0, or a game that has none: as without it)
    void Choose(bool split, bool fill, int pick, const std::string &left, const std::string &right, int cover = 0) {
        const int l = Named(left), r = Named(right);
        if (split != m_split || fill != m_fill || pick != m_pick || l != m_fighter[0] || r != m_fighter[1] || cover != m_cover) {
            m_split = split;
            m_fill = fill;
            m_pick = pick;
            m_cover = cover;
            m_fighter[0] = l;
            m_fighter[1] = r;
            m_changed = true;
        }
    }

    // The pictures in the folder: those made, in game.cfg's order, and the player's own (left.png, right.png,
    // split.png), and its covers (the first two); false: none
    bool Load(const std::string &folder) {
        m_made.clear();
        m_names.clear();
        m_left = m_right = m_whole = Art{};
        m_covers.clear();
        for (const std::filesystem::path &file : recomp::covers::Given()) {
            Art a;
            if (m_covers.size() < 2 && Read(file, 1, a)) {
                m_covers.push_back(std::move(a));
            }
        }
        std::ifstream in(SideArtPath(folder) / "side-art.txt");
        std::string line;
        if (std::getline(in, line)) {
            while (std::getline(in, line)) {
                std::stringstream words(line);
                std::string file;
                double aspect = 1;
                if (words >> file >> aspect) {
                    // (kept in game.cfg's order even where one could not be read: the choices are by number)
                    Art a;
                    Read(SideArtPath(folder) / file, aspect, a);
                    m_made.push_back(std::move(a));
                    m_names.push_back(file);
                }
            }
        }
        Read(SideArtPath(folder) / "left.png", 1, m_left);
        Read(SideArtPath(folder) / "right.png", 1, m_right);
        Read(SideArtPath(folder) / "split.png", 1, m_whole);
        m_changed = true;
        return Any();
    }
    bool Any() const {
        return std::any_of(m_made.begin(), m_made.end(), [](const Art &a) { return !a.pixels.empty(); }) || !m_left.pixels.empty() ||
               !m_right.pixels.empty() || !m_whole.pixels.empty() || HasCover();
    }
    bool HasCover() const {
        return !m_covers.empty();
    }
    void Clear() {
        m_made.clear();
        m_names.clear();
        m_left = m_right = m_whole = Art{};
        m_covers.clear();
        m_changed = true;
    }
    // Something changed since the last Paint (the choices, the pictures): the backdrop to be made again
    bool Changed() const {
        return m_changed;
    }

    // Paints the sides of `out` (`width` x `height`, the backdrop: red in the low byte, opaque) beside the picture,
    // which is columns `left` to `right` of it; false: nothing painted (no room, no pictures)
    bool Paint(std::vector<uint32_t> &out, int width, int height, int left, int right) {
        m_changed = false;
        if (out.size() < static_cast<size_t>(width) * height) {
            return false;
        }
        m_width = width;
        m_height = height;
        const int least = std::max(8, height / 12); // (a side narrower than this: none there)
        const Art *picked = m_pick >= 0 ? Made(static_cast<size_t>(m_pick)) : nullptr;
        const Art *l = nullptr, *r = nullptr, *own[2] = {nullptr, nullptr};
        // (the covers: chosen, or in place of the game's pictures where none is made)
        const Art *cover = m_covers.empty() ? nullptr : &m_covers.front(), *other = m_cover == 2 && cover ? &m_covers.back() : cover;
        const bool covers = cover && (m_cover || (!FirstMade(0) && m_left.pixels.empty() && m_right.pixels.empty()));
        if (m_split) {
            l = r = !m_whole.pixels.empty() ? &m_whole : picked ? picked : covers ? cover : FirstMade(0);
        } else {
            own[0] = m_fighter[0] >= 0 ? Made(static_cast<size_t>(m_fighter[0])) : nullptr;
            own[1] = m_fighter[1] >= 0 ? Made(static_cast<size_t>(m_fighter[1])) : nullptr;
            l = !m_left.pixels.empty() ? &m_left : own[0] ? own[0] : picked ? picked : covers ? cover : FirstMade(0);
            r = !m_right.pixels.empty() ? &m_right : own[1] ? own[1] : picked ? picked : covers ? other : FirstMade(1) ? FirstMade(1) : l;
        }
        const bool drawLeft = l && left >= least, drawRight = r && width - right >= least;
        if (!drawLeft && !drawRight) {
            return false;
        }
        if (m_split) {
            // (one picture across both sides, its halves against the game's picture: as large as both sides allow,
            // the narrower side's room deciding, so that the halves are the same size)
            const int room = std::min(drawLeft ? left : width - right, drawRight ? width - right : left);
            if (drawLeft) {
                Panel(out, *l, 0, left, 0.0, 0.5, +1, room);
            }
            if (drawRight) {
                Panel(out, *r, right, width, 0.5, 1.0, -1, room);
            }
        } else {
            if (drawLeft) {
                Panel(out, *l, 0, left, 0.0, 1.0, 0, left);
            }
            if (drawRight) {
                // (player 2's fighter's portrait turned to face the picture, as the game shows player 2's)
                Panel(out, *r, right, width, 0.0, 1.0, 0, width - right, r == own[1] && m_right.pixels.empty());
            }
        }
        return true;
    }

private:
    struct Art {
        std::vector<uint32_t> pixels;
        int w = 0, h = 0;
        double aspect = 1; // (a pixel's width over its height)
    };
    std::vector<Art> m_made;
    std::vector<std::string> m_names; // (each made picture's file, "fighter--ryu.png")
    Art m_left, m_right, m_whole;     // (the player's own)
    int m_cover = 0; // (Choose's)
    std::vector<Art> m_covers;        // (the game's covers: the Library's, then the next, where there are two)
    bool m_split = false, m_fill = false, m_changed = true;
    int m_pick = -1, m_fighter[2] = {-1, -1};
    int m_width = 0, m_height = 0;

    const Art *Made(size_t i) const {
        return i < m_made.size() && !m_made[i].pixels.empty() ? &m_made[i] : nullptr;
    }
    // (the game's order: its pictures other than the fighters' portraits, the `n`th of them)
    const Art *FirstMade(size_t n) const {
        for (size_t i = 0; i < m_made.size(); i++) {
            if (m_names[i].rfind("fighter-", 0) != 0 && !m_made[i].pixels.empty() && n-- == 0) {
                return &m_made[i];
            }
        }
        return nullptr;
    }
    // (a fighter's portrait's place among the made pictures, by the fighter's name; -1: none)
    int Named(const std::string &fighter) const {
        if (fighter.empty()) {
            return -1;
        }
        // (a fighter's other form, "Akuma (red)", has the portrait of the fighter)
        std::string file = "fighter--";
        for (char c : fighter.substr(0, fighter.find(" ("))) {
            file += std::isalnum(static_cast<unsigned char>(c)) ? static_cast<char>(std::tolower(static_cast<unsigned char>(c))) : '-';
        }
        file += ".png";
        for (size_t i = 0; i < m_names.size(); i++) {
            if (m_names[i] == file && !m_made[i].pixels.empty()) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    static bool Read(const std::filesystem::path &path, double aspect, Art &art) {
        std::error_code e;
        if (!std::filesystem::is_regular_file(path, e)) {
            return false;
        }
        SDL_Surface *loaded = SDL_LoadPNG(path.string().c_str());
        if (!loaded) {
            return false;
        }
        SDL_Surface *rgba = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_ABGR8888); // (red in the low byte)
        SDL_DestroySurface(loaded);
        if (!rgba) {
            return false;
        }
        art.w = rgba->w;
        art.h = rgba->h;
        art.aspect = aspect > 0.1 && aspect < 10 ? aspect : 1;
        art.pixels.resize(static_cast<size_t>(art.w) * art.h);
        for (int y = 0; y < art.h; y++) {
            const auto *row = reinterpret_cast<const uint32_t *>(static_cast<const uint8_t *>(rgba->pixels) + static_cast<size_t>(y) * rgba->pitch);
            std::copy(row, row + art.w, art.pixels.begin() + static_cast<std::ptrdiff_t>(y) * art.w);
        }
        SDL_DestroySurface(rgba);
        return art.w > 0 && art.h > 0;
    }

    // (a picture's colour at a place in it, 0 to 1 across and down, smoothed between its four nearest pixels)
    static uint32_t Sample(const Art &a, double u, double v) {
        const double fx = std::clamp(u * a.w - 0.5, 0.0, a.w - 1.0), fy = std::clamp(v * a.h - 0.5, 0.0, a.h - 1.0);
        const int x0 = static_cast<int>(fx), y0 = static_cast<int>(fy);
        const int x1 = std::min(x0 + 1, a.w - 1), y1 = std::min(y0 + 1, a.h - 1);
        const double tx = fx - x0, ty = fy - y0;
        const uint32_t c00 = a.pixels[static_cast<size_t>(y0) * a.w + x0], c10 = a.pixels[static_cast<size_t>(y0) * a.w + x1];
        const uint32_t c01 = a.pixels[static_cast<size_t>(y1) * a.w + x0], c11 = a.pixels[static_cast<size_t>(y1) * a.w + x1];
        uint32_t out = 0xFF000000u;
        for (int sh = 0; sh < 24; sh += 8) {
            const double top = ((c00 >> sh) & 0xFF) * (1 - tx) + ((c10 >> sh) & 0xFF) * tx;
            const double bottom = ((c01 >> sh) & 0xFF) * (1 - tx) + ((c11 >> sh) & 0xFF) * tx;
            out |= static_cast<uint32_t>(std::lround(top * (1 - ty) + bottom * ty)) << sh;
        }
        return out;
    }

    // One side, columns x0 to x1 of the backdrop, given the part u0 to u1 of the picture across (all of it, or a half
    // for split). Fit: first the part made small and large again (blurred), darkened, filling the side; then the part
    // whole, as large as fits (with a margin, none for split), centred, or against the game's picture (`toward`: +1 the
    // side's right edge, -1 its left). Fill: the part as large as fills the side, cut at the far edges. Its pixels
    // kept square-edged when it is made 2x or more and that is near the size wanted. `room`: the width the scale is
    // worked out for (split: the narrower side's, so that both halves are the same size); `mirror`: turned left for right
    void Panel(std::vector<uint32_t> &out, const Art &art, int x0, int x1, double u0, double u1, int toward, int room, bool mirror = false) const {
        const int pw = x1 - x0, ph = m_height;
        const double partW = art.w * art.aspect * (u1 - u0), partH = art.h; // (the part's shape as the screen shows it)
        const int margin = m_fill || toward != 0 ? 0 : std::max(2, room / 16);
        const double want = m_fill ? std::max(room / partW, ph / partH) : std::min((room - 2.0 * margin) / partW, (ph - 2.0 * margin) / partH);
        if (want <= 0) {
            return;
        }
        // (one shown at half its size or less, a cover: made half as large first, as often as that takes, to be smooth)
        Art less;
        for (double s = want; s <= 0.5 && (less.pixels.empty() ? art.w > 1 && art.h > 1 : less.w > 1 && less.h > 1); s *= 2) {
            if (less.pixels.empty()) {
                less = art;
            }
            recomp::covers::Halve(less.pixels, less.w, less.h);
        }
        const Art &a = less.pixels.empty() ? art : less;
        const double whole = std::floor(want);
        const bool sharp = whole >= 2 && (m_fill ? want / (whole + 1) >= 0.8 : whole / want >= 0.8);
        const double scale = !sharp ? want : m_fill ? whole + 1 : whole;
        const int dw = static_cast<int>(std::lround(partW * scale)), dh = static_cast<int>(std::lround(partH * scale));
        const int dx = toward > 0 ? x1 - dw : toward < 0 ? x0 : x0 + (pw - dw) / 2, dy = (ph - dh) / 2;
        if (dw < pw || dh < ph) {
            // (the fill behind where the part does not cover the side: the part cut to the side's shape, 1/12 of its
            // size, smoothed up and darkened to 30%)
            Art small;
            const double cover = std::max(pw / partW, ph / partH);
            small.w = std::max(2, pw / 12);
            small.h = std::max(2, ph / 12);
            small.pixels.resize(static_cast<size_t>(small.w) * small.h);
            for (int y = 0; y < small.h; y++) {
                for (int x = 0; x < small.w; x++) {
                    const double sx0 = ((x + 0.5) / small.w * pw - pw / 2.0) / (partW * cover) + 0.5, sx = mirror ? 1 - sx0 : sx0;
                    const double sy = ((y + 0.5) / small.h * ph - ph / 2.0) / (partH * cover) + 0.5;
                    uint32_t r = 0, g = 0, b = 0;
                    for (int k = 0; k < 9; k++) {
                        const double u = u0 + std::clamp(sx + ((k % 3) - 1) * 0.02, 0.0, 1.0) * (u1 - u0);
                        const uint32_t c = Sample(a, u, sy + ((k / 3) - 1) * 0.02);
                        r += c & 0xFF;
                        g += (c >> 8) & 0xFF;
                        b += (c >> 16) & 0xFF;
                    }
                    small.pixels[static_cast<size_t>(y) * small.w + x] = 0xFF000000u | (b / 9 * 3 / 10) << 16 | (g / 9 * 3 / 10) << 8 | (r / 9 * 3 / 10);
                }
            }
            for (int y = 0; y < ph; y++) {
                for (int x = 0; x < pw; x++) {
                    out[static_cast<size_t>(y) * m_width + x0 + x] = Sample(small, (x + 0.5) / pw, (y + 0.5) / ph);
                }
            }
        }
        // (the part, only where it is in the side)
        for (int y = std::max(0, dy); y < std::min(ph, dy + dh); y++) {
            for (int x = std::max(x0, dx); x < std::min(x1, dx + dw); x++) {
                const double across = (x - dx + 0.5) / dw;
                const double u = u0 + (mirror ? 1 - across : across) * (u1 - u0), v = (y - dy + 0.5) / dh;
                uint32_t c;
                if (sharp) {
                    const int ax = std::min(a.w - 1, static_cast<int>(u * a.w)), ay = std::min(a.h - 1, static_cast<int>(v * a.h));
                    c = a.pixels[static_cast<size_t>(ay) * a.w + ax] | 0xFF000000u;
                } else {
                    c = Sample(a, u, v);
                }
                out[static_cast<size_t>(y) * m_width + x] = c;
            }
        }
    }
};

} // namespace port
