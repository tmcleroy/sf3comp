// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of recomp-common: https://github.com/tmcleroy/recomp-common
//
// The CRT launcher's picture (crt_launcher.cpp): the games in a list with the chosen one's picture, drawn at a CRT's own
// 240 lines in the in-game menu's CRT colours and the Jersey 10 letters. Wide: the list at the left, the picture at the
// right. Tall (a monitor on its side): the picture over the list. Nothing here knows of the launcher or of SDL, so that a
// port with a front of its own can fill a Model and draw it, and the tests can look at the pixels.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace launcher::crt {

// Where the picture goes on a screen of `width` x `height` pixels, and the size it is drawn at: `w` x `h` as the player sees
// it (upright), made `turn` degrees clockwise and stretched over the area. A CRT's few lines are filled edge to edge
// whatever the columns (a super resolution's 2560); a screen of more lines has a 4:3 area in its middle.
struct Fit {
    int x = 0, y = 0, width = 0, height = 0; // the area on the screen
    int w = 0, h = 0;                        // the picture's pixels, upright
    int turn = 0;
};
Fit fit_screen(int width, int height, int turn);

// How far the picture stays from each edge of the screen, in its own pixels: what a tube hides differs from one to the next.
// Kept as steps from the usual ones (usual_edges), by the monitor's own edges, so that they stay put when the picture is turned.
struct Edges {
    int top = 0, right = 0, bottom = 0, left = 0;
    bool operator==(const Edges& o) const { return top == o.top && right == o.right && bottom == o.bottom && left == o.left; }
};
Edges usual_edges(int w, int h);                // (of an upright picture of that size)
Edges turned_edges(const Edges& edges, int turn); // the monitor's edges as the player of a picture turned `turn` has them (-turn: back)
// The picture made wider or higher, or moved, by a step each (its `edges` upright); false, and nothing changed, at the limits
constexpr int kMostEdge = 48;
bool change_edges(Edges& edges, int w, int h, int wider, int higher, int across, int down);

struct Picture {
    std::vector<uint32_t> pixels; // as SDL_PIXELFORMAT_RGBA32
    int w = 0, h = 0;
    double aspect = 1; // a pixel's width over its height
    uint64_t serial = 0; // (another number for other pixels: what is made of them is kept)
};

struct MenuLine {
    std::string label, value; // (a value: left and right change it)
    bool danger = false;
};

struct Model {
    std::string title;              // the launcher's name
    std::vector<std::string> names; // the games
    size_t chosen = 0;
    std::string version;            // the chosen one's, "" for none
    bool versions = false;          // it has several (the arrows)
    std::string note;               // "Playing", why it did not start; in the version's place
    const Picture* picture = nullptr;
    bool single = false;            // one game: its picture large, and no list
    std::string empty;              // said when there are no games
    std::string play, menu, page;   // the foot's words
    std::vector<MenuLine> lines;    // the menu over it, while it is open
    size_t line = 0;
    bool menu_open = false;
    Edges edges;                    // steps from the usual ones, upright
    bool sizing = false;            // the edges being set: a line round the picture
};

class View {
public:
    View();
    ~View();
    // `seconds`: since the chosen game last changed (a name too long for its row scrolls)
    void draw(const Model& model, double seconds, uint32_t* pixels, int w, int h);
    // How many rows the list last drawn had (a page)
    int rows() const { return rows_; }

private:
    struct Letters;
    std::unique_ptr<Letters> letters_;
    std::vector<uint32_t> scaled_;
    uint64_t scaled_serial_ = 0;
    int scaled_w_ = 0, scaled_h_ = 0;
    int rows_ = 1;
};

}  // namespace launcher::crt
