// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp).
//
// The native interface's picture (docs/NATIVE.md), drawn on the CPU: the reference for a GPU renderer and the one the
// pixel check (level b) compares with renderer.cpp's from the board. Drawn as a GPU would: the frame's objects made
// into a draw list of quads (a 16x16 tile at a place and a drawn size, its palette row, flips, blend) and tilemap lines
// (a line of one of the four tilemaps at a line of the buffer), in the board's order, rasterised into a buffer of
// colour numbers, which is then resolved through the palette (with the picture's zoom) and the text layer put over it.
// The drawing rules are MAME's CPS-3 driver's (BSD-3-Clause), as renderer.cpp has them; the data is the interface's.
#pragma once

#include "native.h"

#include <array>
#include <cstdint>
#include <vector>

namespace cps3recomp::native {

// One thing to draw, in the board's order
struct DrawItem {
    enum Kind : uint8_t { kQuad, kLine } kind = kQuad;
    // a quad: the tile (in Textures), its palette row (colour, by granularity 64 or 256 colours), place and drawn size
    // (scale 16.16), flips and blend
    uint32_t tile = 0, colour = 0, scaleX = 0, scaleY = 0;
    int16_t x = 0, y = 0;
    bool granularity64 = false, flipX = false, flipY = false, blend = false;
    // a line: which tilemap, at which line of the buffer
    uint8_t tilemap = 0;
    int16_t line = 0;
    uint16_t group = 0; // (the main list's head it came from)
    uint8_t priority = kNoPriority; // (its head's priority: Object::priority)
    uint16_t object = 0; // (the object it came from: its place in the objects it was made from)
};

// The picture's size and zoom as the frame's registers set them
struct Screen {
    int width = 384, height = 224;
    uint32_t zoomX = 0x40, zoomY = 0x40;
    int clipRight = 383, clipBottom = 223; // (the buffer's part drawn into, zoomed)
    // The zoom's origin: the board counts the picture's lines from kZoomLines above the first one shown, so that a
    // zoomed picture's line y is the unzoomed one's (y + 19) * zoom - 19 (measured on a board by Coin-Op Collection).
    // The buffer's first row is the first of those lines, whole: what is drawn goes `lead` rows down in it (or up), and
    // the picture's line y is the buffer's row (y * zoom + `startY`) >> 16 (startY the part of a row left over)
    static constexpr int kZoomLines = 19;
    int lead = 0;
    uint32_t startY = 0;
    uint32_t StepX() const {
        return (zoomX << 16) / 0x40;
    }
    uint32_t StepY() const {
        return (zoomY << 16) / 0x40;
    }
};
Screen ScreenOf(const FrameRegisters &r);

// The frame's draw list from its objects
void BuildDrawList(const std::vector<Object> &objects, const FrameRegisters &r, const Screen &screen, std::vector<DrawItem> &out);

// A tile as it is rasterised (a GPU's work item): the buffer's pixels it covers (sx..ex, sy..ey, clipped), the steps through
// its 16x16 texels (16.16: the index at sx, sy and the step per pixel, negative when flipped), its first texel's place
// in the textures, and what it writes: mode 0 its texel | base (the colour's row), 1 a blend (texel & 15 into bits
// 13-16), 2 a blend (texel & 1 into bit 15, and base); and whose it is and which buffer it goes into (`producer`: 0 the
// game's, 1 a guest stage's, 2 a guest stage's in front of the game's fighters, 3 the game's in front of that: Frame::bands)
struct Tile {
    int32_t sx = 0, sy = 0, ex = 0, ey = 0, xBase = 0, yIndex = 0, dx = 0, dy = 0, source = 0, base = 0, mode = 0, producer = 0;
};
// The frame made ready to draw: its draw list and tiles in the board's order, the picture's size, the buffer's part
// drawn into, the text layer's settings
struct Frame {
    Screen screen;
    std::vector<DrawItem> items;
    std::vector<Tile> tiles;
    int width = 0, height = 0, bufferWidth = 0, bufferHeight = 0, margin = 0;
    int textScrollY = 0;
    uint32_t textPalette = 0;
    // A guest producer's layers under the game's (a stage from another game, docs/NATIVE.md "Guest stages"): its tiles
    // in `tiles` too (Tile::producer 1), drawn into a buffer of their own, its picture's zoom (`guestScreen`), its
    // palette and textures (`guestVideo`). The picture is the guest's, with the game's drawn over it as one picture over
    // another (Rasteriser::overlay's rule: where the game drew nothing the guest's shows, and a blend of the game's over
    // nothing of its own scales the guest's colour by as much as it does the game's)
    bool guest = false;
    Screen guestScreen;
    int guestBufferWidth = 0, guestBufferHeight = 0;
    const Video *guestVideo = nullptr;
    // The guest's pieces in front of the game's fighters (a stage's pieces that its own game draws over its fighters):
    // `front` is the frontmost priority of the game's fighters (ListHead::priority: a lower number is drawn later, over;
    // 0: none). A guest's objects with a lower priority than it are drawn over the game's layers but those of a lower
    // priority again (the game's things in front of its fighters: its banners, its effects), which are drawn over them:
    // four buffers, the guest's (1), the game's (0), the guest's in front (2), the game's in front (3), each over the
    // last as one picture over another. `bands` says the guest has such pieces this frame (else the game's are all in
    // its one buffer, as without). The game's things in front of them are those of a lower priority than the guest's
    // frontmost piece (`frontPiece`): the game's of a priority between that and its fighters' (its projectiles, its
    // sparks) stay under the pieces, as the guest's own game draws them
    int front = 0, frontPiece = 0;
    bool bands = false;
    std::vector<uint8_t> tilePriority; // (the game's tiles' priorities, as `tiles`: for AddGuest)
    // What each of `tiles` was made from, as `tiles` (the guest's too): a tilemap's line (the tilemap, 0-3), an object
    // (kFromObject), or a tilemap's end filled in widescreen's added columns (SetFillEnds: kFromFill + the tilemap).
    // Not the GPU's: for the scene export's layers (Rasteriser::Split)
    static constexpr uint8_t kFromObject = 4, kFromFill = 0x10;
    std::vector<uint8_t> tileFrom;
    // ... and which object, as `tiles`: its place in its board's objects (Video::objects; the guest's, for a guest's
    // tile), a tilemap's line's the object that put it there; kNoObject: none (a filled end). For the scene export too
    static constexpr uint16_t kNoObject = 0xFFFF;
    std::vector<uint16_t> tileObject;
};
// Which of a frame's objects are drawn (none: all): a rule on each object, with its context. For a frame made of two
// producers' layers (a guest stage's under the game's: docs/NATIVE.md), each producer's part.
using KeepObject = bool (*)(const void *context, const Object &o, uint32_t index); // (index: its place in the frame's objects)
// (widescreen: `margin` columns more on each side, the world `shift` further left, as Renderer's)
// (`shiftY`: the objects drawn so many rows lower, as Renderer's)
// (`front`: Frame::front, for a guest's layers to be added)
void BuildFrame(const Video &v, const uint8_t *spriteRam, int margin, int shift, Frame &f, KeepObject keep = nullptr, const void *keepContext = nullptr,
                int shiftY = 0, int front = 0);
// Widescreen's added columns filled where a tilemap's layer ends within them (a far layer whose art is only as wide as
// the board's picture needs): the layer's own tiles again, mirrored about its end, under everything the frame draws.
// Off unless asked (a game whose stages need it: games/shared/sf3/widescreen.cpp); every frame built after has it
void SetFillEnds(bool on);
// Whether an object of this priority is in front of the fighters whose frontmost priority is `front` (Frame::front)
inline bool InFront(uint8_t priority, int front) {
    return priority != kNoPriority && static_cast<int>(priority) < front;
}
// ... and a guest producer's layers added under them (Frame::guest): its objects that `keep` says are its stage, with the
// same margin (and no shift: its own camera is put where the game's is); false (and none added) when its picture is not
// the game's size
bool AddGuest(const Video &guest, const uint8_t *guestSpriteRam, Frame &f, KeepObject keep, const void *keepContext);
// The blend's scales of a palette's 16 banks against its first (Rasteriser::Blended's, all of them): three a bank, red
// first, in 256ths (a GPU draws a game's blend over a guest's colour with them)
void BlendScales(const uint16_t *colours, uint32_t scales[16][3]);

// The picture (0x00BBGGRR) from the interface: the draw list, the textures and palette, the tilemaps and line scroll
// tables in sprite RAM (the game's own memory, 512 KB big-endian) and the text layer's map and characters (SS RAM, the
// game's memory: 32 KB, a byte per two of the board's addresses)
class Rasteriser {
public:
    void Draw(const Video &v, const uint8_t *spriteRam, const uint8_t *ssRam, std::vector<uint32_t> &pixels, int &width, int &height);
    // One picture of two producers: a guest's stage (its objects that `guestKeep` says are its stage) under this frame's
    // layers (`keep`'s choice), drawn as one frame (Frame::guest), the same pixels as the guest's picture drawn and this
    // one drawn over it (overlay). With no guest (null), Draw
    void DrawWithGuest(const Video *guest, const uint8_t *guestSpriteRam, KeepObject guestKeep, const void *guestContext, const Video &v,
                       const uint8_t *spriteRam, const uint8_t *ssRam, std::vector<uint32_t> &pixels, int &width, int &height);
    // Widescreen (as Renderer's): columns added on each side, the tilemaps drawn on into them, the objects and the text
    // layer moved over; and the world (objects, tilemaps) drawn `shift` columns further left than centred
    int margin = 0, shift = 0;
    // The objects drawn (KeepObject), and whether the text layer is
    KeepObject keep = nullptr;
    const void *keepContext = nullptr;
    bool text = true;
    // Drawn over the picture already in `pixels` (when it is of this frame's size), as Renderer's overlay: where this
    // frame drew nothing the picture shows; a blend of this frame's over nothing of its own makes the picture's colour
    // as much darker or lighter as that blend makes this producer's colours (the palette's bank against its first, on
    // the whole). So a guest stage's picture with the game's layers over it, as the board model composes it.
    bool overlay = false;
    // The objects drawn so many rows lower (the ring out's way down), and where nothing is drawn this colour (0x01BBGGRR:
    // the top byte says it is set; 0: the board's), as Renderer's
    int shiftY = 0;
    uint32_t backdrop = 0;
    // With a guest: the frontmost priority of this frame's fighters (Frame::front; 0, none: the guest all under)
    int front = 0;
    // A frame made ready before (BuildFrame, AddGuest) drawn from the given interface (and its guest's, Frame::guestVideo)
    // and SS RAM, with this rasteriser's text and overlay settings
    void DrawFrame(const Frame &f, const Video &v, const uint8_t *ssRam, std::vector<uint32_t> &pixels, int &width, int &height);
    // The last frame drawn, made ready (for a GPU to draw the same)
    const Frame &LastFrame() const {
        return m_frame;
    }
    // A frame's picture in layers (the scene export, port/scene.h), each tile in the layer `layerOf` says (all of one
    // producer's, Tile::producer), so that the layers laid over each other on `backdrop`, those of the guest's buffer
    // (1) first, then the game's (0), the guest's in front (2) and the game's in front (3), each producer's in their
    // order, and then the text layer (when this rasteriser draws it), make the picture DrawFrame makes, pixel for pixel.
    // Each layer is whole (what the others cover too) and has a pixel where one of its own tiles drew one: a blend's
    // shadow or highlight is in the layer it falls on (each layer is drawn with every blend of its producer's buffer,
    // and with those of the buffers over it where they fall on nothing of their own's), and a blend over nothing at all
    // of the bottom buffer's is its own layer's pixel, as the picture has it. Pixels 0x00BBGGRR with 0xFF in the top byte
    // where the layer has one (0: none); `text` the text layer's, the same.
    void Split(const Frame &f, const Video &v, const uint8_t *ssRam, const std::vector<int> &layerOf, int layers,
               std::vector<std::vector<uint32_t>> &out, std::vector<uint32_t> &textLayer, uint32_t &backdropColour);
    // The tiles whose `groupOf` is `group` drawn by themselves (all of one producer's), as if nothing else were drawn
    // but the blends of their producer's other tiles where they fall on them (a shadow on what it falls on, as Split's):
    // the picture's pixels where they drew one (0xFF in the top byte; 0 elsewhere), through their producer's palette and
    // zoom, and the box they are in (right < left: nothing). For the scene export's objects each by itself
    void Alone(const Frame &f, const Video &v, const std::vector<int> &groupOf, int group, std::vector<uint32_t> &out, int &left, int &top, int &right,
               int &bottom);
    // Which group's tile (`groupOf`, -1 for none of them: not drawn) is in front at each of the picture's pixels, of
    // those groups' tiles alone drawn as the picture draws them (a later tile over an earlier, the producers in
    // Rasteriser::Split's order): 1 + the group, 0 where none drew a pixel (a blend's pixel is not one)
    void InFront(const Frame &f, const Video &v, const std::vector<int> &groupOf, std::vector<uint32_t> &out);

private:
    static constexpr int kBufferWidth = 1024, kBufferHeight = 448;
    std::vector<uint32_t> m_buffer, m_guestBuffer, m_guestFrontBuffer, m_frontBuffer; // (by Tile::producer: 0, 1, 2, 3)
    Frame m_frame;
    void Rasterise(const Frame &f, const uint8_t *textures, const uint8_t *guestTextures);
    void Resolve(const Frame &f, const uint16_t *colours, std::vector<uint32_t> &pixels, int width, int height, bool over);
    void Text(const Frame &f, const uint16_t *colours, const uint8_t *ss, std::vector<uint32_t> &pixels, int width, int height);
    // (a buffer over the picture in `pixels`, through a palette, at a zoom: as one picture over another)
    void Over(const std::vector<uint32_t> &buffer, const Screen &screen, const uint16_t *colours, int scales, std::vector<uint32_t> &pixels, int width,
              int height);
    std::array<bool, 16> m_blendKnown[2]{};
    uint32_t m_blendScale[2][16][3] = {};
    // (the blend's scales of `colours`' banks, kept for the frame: 0 the game's palette, 1 a guest's)
    uint32_t Blended(const uint16_t *colours, uint32_t bank, uint32_t pixel, int scales = 0);
};

} // namespace cps3recomp::native
