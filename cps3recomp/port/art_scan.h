// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp); cps2recomp takes this header unchanged.
//
// The art scanner (a developer's tool: --art-scan FOLDER): a game run unseen picks its candidate illustrations itself,
// instead of someone looking at hundreds of frames. It knows nothing of the board it scans: the caller gives it, each
// frame it wants looked at, the frame's number and its layers back to front, and it
//   - lays the layers over the backdrop, leaving out the text layers (names starting with one of Options::skip),
//   - finds each shot: a run of looks with no cut, in which the picture may move a little or fade (a cut, or another
//     picture taking over slowly, ends it), and from each shot that lasted Options::hold frames (about half a second) keeps
//     the look that is changing least (the latest of equals): the plateau of a fade, the end of a scroll, the held picture,
//   - drops one that is near-black, nearly flat (a plain colour with a little on it), or a near-duplicate of any kept
//     (a 64-bit difference hash of its brightness, so the same screen in another fighter's palette is the same screen),
//   - keeps at most Options::most,
// and writes each kept picture as NNNN-fFRAME.png and, last, index.txt: a line a picture, tab separated: the file, the
// frame, why it was kept ("held": nothing moved; "shot"), the layers that have something in them (joined by +, the text layer's too),
// and the bounding box of what is not the backdrop (x y w h).
//
// A layer's pixels are RGBA as 32 bits, red in the low byte and alpha (0: nothing there) in the top byte, as the scene
// export has them. Use:
//   port::ArtScan scan(folder);                         // once
//   scan.Frame(frame, w, h, backdrop, {{"tilemap1", p}, {"objects-0", q}, {"text", t}});   // each frame to look at
//   scan.Finish();                                      // at the end: the index
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>
#include <zlib.h>

namespace port {

class ArtScan {
public:
    struct Layer {
        std::string name;
        const uint32_t *pixels = nullptr; // (w x h, as the scan's frames)
    };
    struct Options {
        int hold = 30;                        // (frames a picture holds still to be kept; the moment it reaches that)
        int most = 80;                        // (the pictures kept at most)
        int duplicate = 8;                    // (a hash this near (of 64 bits) any kept one is the same picture)
        std::vector<std::string> skip = {"text"}; // (layers by the start of their name, left out of the picture)
        double still = 1.5;                   // (the mean brightness change, of 255, under which two looks are the same)
        double slow = 25;                     // (... and a shot's: a cut is more)
        double drift = 6;                     // (a look this far from a shot's best is another picture)
    };

    explicit ArtScan(const std::string &folder) : m_folder(folder) {
        std::error_code e;
        std::filesystem::create_directories(m_folder, e);
    }
    ArtScan(const std::string &folder, const Options &options) : m_options(options), m_folder(folder) {
        std::error_code e;
        std::filesystem::create_directories(m_folder, e);
    }

    // A frame to look at (every few frames is enough: `hold` counts frames by their numbers, not by calls)
    void Frame(uint64_t frame, int w, int h, uint32_t backdrop, const std::vector<Layer> &layers) {
        if (w <= 0 || h <= 0) {
            return;
        }
        std::vector<uint32_t> picture(static_cast<size_t>(w) * h, backdrop | 0xFF000000u);
        std::string used;
        for (const Layer &layer : layers) {
            bool any = false, skipped = false;
            for (const std::string &s : m_options.skip) {
                skipped = skipped || layer.name.rfind(s, 0) == 0;
            }
            for (size_t i = 0; layer.pixels && i < picture.size(); i++) {
                if (layer.pixels[i] >> 24) {
                    any = true;
                    if (!skipped) {
                        picture[i] = layer.pixels[i] | 0xFF000000u;
                    }
                }
            }
            if (any) {
                used += (used.empty() ? "" : "+") + layer.name;
            }
        }
        const std::vector<uint8_t> look = Look(picture, w, h);
        const double change = m_look.size() == look.size() ? Difference(m_look, look) : 1e9;
        m_look = look;
        if (std::getenv("ART_SCAN_LOG")) {
            fprintf(stderr, "art scan: frame %llu change %.2f\n", static_cast<unsigned long long>(frame), change);
        }
        // A shot is a run of looks each within `slow` of the last (a picture that moves a little, a blinking light, a fade, is
        // still one; a cut ends it), and a picture taking over slowly (a crossfade, a scroll) ends it too: when a look is
        // `drift` from the best one so far. Once a shot has lasted `hold` frames, the look of it that changed least from
        // the one before (the plateau of a fade, the end of a scroll; the latest of equals) is the candidate, kept when the
        // shot ends.
        if (change > m_options.slow) {
            Commit();
            m_shotSince = -1;
            return;
        }
        if (m_shotSince >= 0 && m_pending.has && Difference(m_pending.look, look) > m_options.drift) {
            Commit();
            m_shotSince = -1;
        }
        if (m_shotSince < 0) {
            m_shotSince = static_cast<int64_t>(frame);
        }
        // (a look's worth: the less it is changing, the better: a fade's end, not its start)
        const double score = -change;
        if (static_cast<int64_t>(frame) - m_shotSince >= m_options.hold && score >= m_pending.score) {
            m_pending = {true, frame, w, h, backdrop, picture, used, look, change, score};
        }
    }

    // The index, last
    bool Finish() {
        Commit();
        FILE *f = fopen((m_folder / "index.txt").string().c_str(), "w");
        if (!f) {
            return false;
        }
        for (const Kept &k : m_kept) {
            fprintf(f, "%s\t%llu\t%s\t%s\t%d %d %d %d\n", k.file.c_str(), static_cast<unsigned long long>(k.frame), k.why.c_str(),
                    k.layers.c_str(), k.x, k.y, k.w, k.h);
        }
        return fclose(f) == 0;
    }
    size_t Count() const {
        return m_kept.size();
    }

private:
    struct Kept {
        std::string file, why, layers;
        uint64_t frame = 0, hash = 0;
        int x = 0, y = 0, w = 0, h = 0;
    };
    struct Pending {
        bool has = false;
        uint64_t frame = 0;
        int w = 0, h = 0;
        uint32_t backdrop = 0;
        std::vector<uint32_t> picture;
        std::string used;
        std::vector<uint8_t> look;
        double change = 0, score = -1e9;
    } m_pending;
    void Commit() {
        if (m_pending.has) {
            Consider(m_pending.frame, m_pending.w, m_pending.h, m_pending.backdrop, m_pending.picture, m_pending.used,
                     m_pending.change <= m_options.still ? "held" : "shot");
        }
        m_pending.has = false;
    }
    Options m_options;
    std::filesystem::path m_folder;
    std::vector<Kept> m_kept;
    std::vector<uint8_t> m_look;
    int64_t m_shotSince = -1;

    static uint32_t Grey(uint32_t p) {
        return ((p & 0xFF) * 77 + ((p >> 8) & 0xFF) * 150 + ((p >> 16) & 0xFF) * 29) >> 8;
    }
    // The picture as 3 colours of a 48 x 28 grid (a mean of its cells), to tell whether it changed
    static std::vector<uint8_t> Look(const std::vector<uint32_t> &p, int w, int h) {
        constexpr int gw = 48, gh = 28;
        std::vector<uint8_t> out(gw * gh * 3);
        for (int gy = 0; gy < gh; gy++) {
            for (int gx = 0; gx < gw; gx++) {
                const int x0 = gx * w / gw, x1 = std::max(x0 + 1, (gx + 1) * w / gw), y0 = gy * h / gh, y1 = std::max(y0 + 1, (gy + 1) * h / gh);
                uint32_t sum[3] = {0, 0, 0}, n = 0;
                for (int y = y0; y < y1 && y < h; y++) {
                    for (int x = x0; x < x1 && x < w; x++, n++) {
                        const uint32_t c = p[static_cast<size_t>(y) * w + x];
                        sum[0] += c & 0xFF;
                        sum[1] += (c >> 8) & 0xFF;
                        sum[2] += (c >> 16) & 0xFF;
                    }
                }
                for (int k = 0; k < 3; k++) {
                    out[(gy * gw + gx) * 3 + k] = static_cast<uint8_t>(n ? sum[k] / n : 0);
                }
            }
        }
        return out;
    }
    static double Difference(const std::vector<uint8_t> &a, const std::vector<uint8_t> &b) {
        uint64_t sum = 0;
        for (size_t i = 0; i < a.size(); i++) {
            sum += static_cast<uint64_t>(std::abs(static_cast<int>(a[i]) - static_cast<int>(b[i])));
        }
        return static_cast<double>(sum) / a.size();
    }
    // A difference hash of the brightness: 9 x 8 cells' means, each bit "this cell is brighter than the next to its right"
    static uint64_t Hash(const std::vector<uint32_t> &p, int w, int bx, int by, int bw, int bh) { // (of the box)
        double cell[8][9] = {};
        for (int gy = 0; gy < 8; gy++) {
            for (int gx = 0; gx < 9; gx++) {
                const int x0 = bx + gx * bw / 9, x1 = std::max(x0 + 1, bx + (gx + 1) * bw / 9), y0 = by + gy * bh / 8, y1 = std::max(y0 + 1, by + (gy + 1) * bh / 8);
                double sum = 0;
                int n = 0;
                for (int y = y0; y < y1 && y < by + bh; y++) {
                    for (int x = x0; x < x1 && x < bx + bw; x++, n++) {
                        sum += Grey(p[static_cast<size_t>(y) * w + x]);
                    }
                }
                cell[gy][gx] = n ? sum / n : 0;
            }
        }
        uint64_t hash = 0;
        for (int gy = 0; gy < 8; gy++) {
            for (int gx = 0; gx < 8; gx++) {
                hash = hash << 1 | (cell[gy][gx] > cell[gy][gx + 1] + 1.0 ? 1u : 0u);
            }
        }
        return hash;
    }

    void Consider(uint64_t frame, int w, int h, uint32_t backdrop, const std::vector<uint32_t> &p, const std::string &used, const char *why) {
        if (static_cast<int>(m_kept.size()) >= m_options.most) {
            return;
        }
        // (near-black: the mean brightness; nearly flat: one colour, to 4 bits a channel, over 93% of it)
        double bright = 0;
        std::vector<uint32_t> bins(4096, 0);
        int x0 = w, y0 = h, x1 = -1, y1 = -1;
        const uint32_t bg = backdrop & 0xFFFFFF;
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                const uint32_t c = p[static_cast<size_t>(y) * w + x];
                bright += Grey(c);
                bins[((c & 0xF0) >> 4) | ((c >> 8) & 0xF0) | ((c >> 16 & 0xF0) << 4)]++;
                if ((c & 0xFFFFFF) != bg) {
                    x0 = std::min(x0, x);
                    y0 = std::min(y0, y);
                    x1 = std::max(x1, x);
                    y1 = std::max(y1, y);
                }
            }
        }
        const double total = static_cast<double>(w) * h;
        if (bright / total < 8 || x1 < 0 || *std::max_element(bins.begin(), bins.end()) > 0.93 * total) {
            return;
        }
        const uint64_t hash = Hash(p, w, x0, y0, x1 - x0 + 1, y1 - y0 + 1);
        for (const Kept &k : m_kept) {
            if (__builtin_popcountll(k.hash ^ hash) <= m_options.duplicate) {
                return;
            }
        }
        Kept k;
        char name[64];
        snprintf(name, sizeof(name), "%04zu-f%llu.png", m_kept.size() + 1, static_cast<unsigned long long>(frame));
        k.file = name;
        k.frame = frame;
        k.why = why;
        k.layers = used;
        k.hash = hash;
        k.x = x0;
        k.y = y0;
        k.w = x1 - x0 + 1;
        k.h = y1 - y0 + 1;
        if (WritePicture((m_folder / k.file).string(), p, w, h)) {
            m_kept.push_back(k);
        }
    }

    static bool WritePicture(const std::string &path, const std::vector<uint32_t> &p, int w, int h) {
        std::vector<uint8_t> raw(static_cast<size_t>(w * 3 + 1) * h);
        for (int y = 0; y < h; y++) {
            uint8_t *row = raw.data() + static_cast<size_t>(y) * (w * 3 + 1);
            row[0] = 0;
            for (int x = 0; x < w; x++) {
                const uint32_t c = p[static_cast<size_t>(y) * w + x];
                row[1 + x * 3] = static_cast<uint8_t>(c);
                row[2 + x * 3] = static_cast<uint8_t>(c >> 8);
                row[3 + x * 3] = static_cast<uint8_t>(c >> 16);
            }
        }
        uLongf size = compressBound(raw.size());
        std::vector<uint8_t> z(size);
        compress2(z.data(), &size, raw.data(), raw.size(), 6);
        FILE *f = fopen(path.c_str(), "wb");
        if (!f) {
            return false;
        }
        const uint8_t signature[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
        fwrite(signature, 1, 8, f);
        const auto put32 = [&](uint32_t v) {
            const uint8_t b[4] = {static_cast<uint8_t>(v >> 24), static_cast<uint8_t>(v >> 16), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v)};
            fwrite(b, 1, 4, f);
        };
        const auto chunk = [&](const char *type, const uint8_t *data, uint32_t n) {
            put32(n);
            fwrite(type, 1, 4, f);
            uLong crc = crc32(0, reinterpret_cast<const Bytef *>(type), 4);
            if (n) {
                fwrite(data, 1, n, f);
                crc = crc32(crc, data, n);
            }
            put32(static_cast<uint32_t>(crc));
        };
        const uint8_t header[13] = {static_cast<uint8_t>(w >> 24), static_cast<uint8_t>(w >> 16), static_cast<uint8_t>(w >> 8), static_cast<uint8_t>(w),
                                    static_cast<uint8_t>(h >> 24), static_cast<uint8_t>(h >> 16), static_cast<uint8_t>(h >> 8), static_cast<uint8_t>(h),
                                    8, 2, 0, 0, 0};
        chunk("IHDR", header, 13);
        chunk("IDAT", z.data(), static_cast<uint32_t>(size));
        chunk("IEND", nullptr, 0);
        const bool ok = !ferror(f);
        return fclose(f) == 0 && ok;
    }
};

} // namespace port
