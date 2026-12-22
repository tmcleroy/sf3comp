// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp).
//
// The game with no window, for checks and pictures:
//   <game>-headless ROMSET [--frames N] [--shot FRAME:file.png]... [--shots EVERY:prefix] [--hold FIRST-LAST:BUTTONS]...
//                   [--hash] [--cpu native|free|interp] [--record-blocks FILE] [--stats] [--check N]
//   <game>-headless ROMSET --block-code LIST OUT
//                   the block database tools/recomp.py translates (address, code bytes) made from the tracked block
//                   list (games/<id>/block_addresses.txt: address, length in instructions) and this ROM set's code as
//                   the CPU reads it (deciphered at load): written to OUT (under work/: never committed), then stops
// BUTTONS: a list of coin1 coin2 start1 start2 service test, p1up p1down p1left p1right p1lp p1mp p1hp p1lk p1mk p1hk,
// and p2 alike, joined with +.
#include "game_cfg.h"
#include "machine.h"
#include "png_write.h"
#include "renderer.h"
#include "romset.h"
#include "pcm.h"
#include "recomp.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <zlib.h>

using namespace cps3recomp;

namespace {
    // (which word and bit each button is: MAME's CPS-3 inputs; a pressed button reads 0)
    struct Button {
        bool extra;
        uint32_t bit;
    };
    const std::map<std::string, Button> kButtons = {
        {"p1up", {false, 0x1}}, {"p1down", {false, 0x2}}, {"p1left", {false, 0x4}}, {"p1right", {false, 0x8}},
        {"p1lp", {false, 0x10}}, {"p1mp", {false, 0x20}}, {"p1hp", {false, 0x40}},
        {"p2up", {false, 0x100}}, {"p2down", {false, 0x200}}, {"p2left", {false, 0x400}}, {"p2right", {false, 0x800}},
        {"p2lp", {false, 0x1000}}, {"p2mp", {false, 0x2000}}, {"p2hp", {false, 0x4000}},
        {"service", {false, 0x10000}}, {"test", {false, 0x20000}}, {"coin1", {false, 0x1000000}}, {"coin2", {false, 0x2000000}},
        {"p2hk", {false, 0x4000000}}, {"start1", {false, 0x10000000}}, {"start2", {false, 0x20000000}},
        {"p1hk", {true, 0x20000}}, {"p1mk", {true, 0x40000}}, {"p1lk", {true, 0x80000}}, {"p2lk", {true, 0x100000}},
        {"p2mk", {true, 0x200000}},
    };
    struct Hold {
        uint64_t first, last;
        uint32_t inputs = 0, extra = 0;
    };
} // namespace

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s ROMSET [--frames N] [--shot FRAME:file.png] [--shots EVERY:prefix] [--hold FIRST-LAST:BUTTONS] [--hash]\n", argv[0]);
        return 1;
    }
    const char *romPath = argv[1];
    uint64_t frames = 600, shotsEvery = 0;
    std::string shotsPrefix, wavPath;
    std::map<uint64_t, std::string> shots;
    std::vector<Hold> holds;
    bool hash = false;
    // (--groups FRAME:prefix: at that frame, a picture of each group of the object list alone, for finding which
    // groups are the stage and which the fighters)
    uint64_t groupsAt = ~0ull, ramAt = ~0ull;
    struct Poke {
        uint32_t address;
        uint8_t value;
        uint64_t first = 0, last = ~0ull; // (the frames it is written before)
    };
    std::vector<Poke> pokes;
    std::string eepromPath, eepromOut;
    uint64_t traceFirst = 1, traceLast = 0;
    uint32_t traceLow = 0, traceHigh = 0;
    std::string tracePath;
    FILE *traceFile = nullptr;
    std::string ramPath; // (--dump-ram FRAME:file: main RAM after that frame)
    std::string groupsPrefix;
    std::string cpu = "native";
    Options recompOptions;
    std::string dumpDir;
    std::string blockList, blockCode;
    for (int i = 2; i < argc; i++) {
        const std::string a = argv[i];
        const char *v = i + 1 < argc ? argv[i + 1] : "";
        if (a == "--frames") {
            frames = strtoull(v, nullptr, 10);
            i++;
        } else if (a == "--shot") {
            const char *colon = strchr(v, ':');
            if (colon) {
                shots[strtoull(v, nullptr, 10)] = colon + 1;
            }
            i++;
        } else if (a == "--shots") {
            const char *colon = strchr(v, ':');
            if (colon) {
                shotsEvery = strtoull(v, nullptr, 10);
                shotsPrefix = colon + 1;
            }
            i++;
        } else if (a == "--wav") {
            wavPath = v;
            i++;
        } else if (a == "--hold") {
            Hold h;
            char names[512] = {};
            unsigned long long first = 0, last = 0;
            if (sscanf(v, "%llu-%llu:%511s", &first, &last, names) == 3) {
                h.first = first;
                h.last = last;
                for (char *name = strtok(names, "+"); name; name = strtok(nullptr, "+")) {
                    const auto it = kButtons.find(name);
                    if (it == kButtons.end()) {
                        fprintf(stderr, "no button %s\n", name);
                        return 1;
                    }
                    (it->second.extra ? h.extra : h.inputs) |= it->second.bit;
                }
                holds.push_back(h);
            }
            i++;
        } else if (a == "--block-code") {
            blockList = v;
            blockCode = i + 2 < argc ? argv[i + 2] : "";
            i += 2;
        } else if (a == "--dump") {
            dumpDir = v;
            i++;
        } else if (a == "--groups") {
            const char *colon = strchr(v, ':');
            if (colon) {
                groupsAt = strtoull(v, nullptr, 10);
                groupsPrefix = colon + 1;
            }
            i++;
        } else if (a == "--dump-ram") {
            const char *colon = strchr(v, ':');
            if (colon) {
                ramAt = strtoull(v, nullptr, 10);
                ramPath = colon + 1;
            }
            i++;
        } else if (a == "--trace") {
            // FIRST-LAST:LOW-HIGH:file (frames; hex offsets in main RAM): those bytes after each of those frames
            unsigned long long first = 0, last = 0;
            unsigned low = 0, high = 0;
            char path[1024] = {};
            if (sscanf(v, "%llu-%llu:%x-%x:%1023s", &first, &last, &low, &high, path) == 5) {
                traceFirst = first;
                traceLast = last;
                traceLow = low & 0x7FFFF;
                traceHigh = high & 0x7FFFF;
                tracePath = path;
            }
            i++;
        } else if (a == "--poke") {
            // [FIRST-LAST@]ADDR=BYTE[,...] (hex, main RAM offsets or 02xxxxxx): written before every frame, or before
            // those frames (decimal) only
            for (const char *at = v; *at;) {
                char *end;
                Poke poke;
                if (const char *atSign = strchr(at, '@'); atSign && (!strchr(at, ',') || atSign < strchr(at, ','))) {
                    poke.first = strtoull(at, &end, 10);
                    poke.last = *end == '-' ? strtoull(end + 1, nullptr, 10) : poke.first;
                    at = atSign + 1;
                }
                poke.address = static_cast<uint32_t>(strtoul(at, &end, 16)) & 0x7FFFF;
                if (*end != '=') {
                    break;
                }
                poke.value = static_cast<uint8_t>(strtoul(end + 1, &end, 16));
                pokes.push_back(poke);
                at = *end == ',' ? end + 1 : end;
            }
            i++;
        } else if (a == "--eeprom") {
            eepromPath = v; // (the settings EEPROM to start with: 128 bytes, its words big-endian)
            i++;
        } else if (a == "--eeprom-out") {
            eepromOut = v; // (the settings EEPROM as the run leaves it, the same way: what the test menu saved, say)
            i++;
        } else if (a == "--hash") {
            hash = true;
        } else if (a == "--cpu") {
            cpu = v;
            i++;
        } else if (a == "--record-blocks") {
            recompOptions.recordPath = v;
            i++;
        } else if (a == "--stats") {
            recompOptions.stats = true;
        } else if (a == "--check") {
            recompOptions.checkEvery = static_cast<unsigned>(strtoul(v, nullptr, 10));
            i++;
        }
    }
    if (cpu != "native" && cpu != "free" && cpu != "interp") {
        fprintf(stderr, "--cpu: native (the translated code; default), free (the interpreter run as the translation runs: its "
                        "reference) or interp (the interpreter alone, no dispatcher)\n");
        return 1;
    }
    recompOptions.mode = cpu == "free" ? Mode::Free : Mode::Native;

    RomList list;
    list.set = GAME_ROM_SET;
    list.parent = GAME_ROM_PARENT;
    list.bios = ParseRomFiles(GAME_BIOS);
    const char *simms[7] = {"", GAME_SIMM1, GAME_SIMM2, GAME_SIMM3, GAME_SIMM4, GAME_SIMM5, GAME_SIMM6};
    for (int s = 1; s <= 6; s++) {
        list.simm[s] = ParseRomFiles(simms[s]);
    }
    list.programEnciphered = std::string(GAME_PROGRAM_ENCIPHERED) != "0";
    RomSet rom;
    std::string error;
    const auto loadStart = std::chrono::steady_clock::now();
    if (!LoadRomSet(romPath, list, rom, error)) {
        fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    fprintf(stderr, "ROM set read in %.2f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - loadStart).count());

    if (!dumpDir.empty()) {
        // The deciphered program (bios.bin, program.bin: big-endian, as the CPU reads it), for disassembly. Derived
        // from the game: never committed.
        auto dump = [&](const char *name, const std::vector<uint32_t> &words) {
            FILE *f = fopen((dumpDir + "/" + name).c_str(), "wb");
            for (uint32_t w : words) {
                const uint8_t b[4] = {static_cast<uint8_t>(w >> 24), static_cast<uint8_t>(w >> 16), static_cast<uint8_t>(w >> 8), static_cast<uint8_t>(w)};
                fwrite(b, 1, 4, f);
            }
            fclose(f);
        };
        dump("bios.bin", rom.bios);
        dump("program.bin", rom.program);
        // (a set whose instructions alone are enciphered, 2nd Impact's: program.bin is what its data reads see, with
        // the instructions as stored; opcodes.bin what the CPU runs, with the data wrong)
        if (!rom.opcodes.empty()) {
            dump("opcodes.bin", rom.opcodes);
        }
    }
    if (!blockList.empty()) {
        // (each listed block's code read from the set's own program: the cartridge's ROM or the program SIMMs, as
        // instructions read them (2nd Impact: deciphered where its data is not). Only the ROMs: a block in main RAM
        // is not listed, its code being whatever the program put there)
        FILE *in = fopen(blockList.c_str(), "r");
        FILE *out = blockCode.empty() ? nullptr : fopen(blockCode.c_str(), "w");
        if (!in || !out) {
            fprintf(stderr, "--block-code: cannot read %s or write %s\n", blockList.c_str(), blockCode.c_str());
            return 1;
        }
        const std::vector<uint32_t> &program = rom.Opcodes();
        auto byteAt = [&](uint32_t address, uint8_t &b) {
            const std::vector<uint32_t> *words = nullptr;
            uint32_t offset = 0;
            if (address < rom.bios.size() * 4) {
                words = &rom.bios;
                offset = address;
            } else if (address >= 0x06000000 && address - 0x06000000 < program.size() * 4) {
                words = &program;
                offset = address - 0x06000000;
            }
            if (!words) {
                return false;
            }
            b = static_cast<uint8_t>((*words)[offset / 4] >> (24 - (offset % 4) * 8));
            return true;
        };
        fprintf(out, "# cps3recomp block database: address, code bytes (derived from the game: never commit)\n");
        char line[256];
        size_t count = 0, bad = 0;
        while (fgets(line, sizeof(line), in)) {
            unsigned address = 0, length = 0;
            if (line[0] == '#' || sscanf(line, "%x %u", &address, &length) != 2) {
                continue;
            }
            std::string hex;
            bool ok = length > 0 && !(address & 1);
            for (uint32_t k = 0; ok && k < length * 2; k++) {
                uint8_t b = 0;
                if (!(ok = byteAt(address + k, b))) {
                    break;
                }
                char two[3];
                snprintf(two, sizeof(two), "%02X", b);
                hex += two;
            }
            if (!ok) {
                fprintf(stderr, "--block-code: %08X (%u instructions) is not in the set's ROMs\n", address, length);
                bad++;
                continue;
            }
            fprintf(out, "%08X %s\n", address, hex.c_str());
            count++;
        }
        fclose(in);
        fclose(out);
        fprintf(stderr, "block code: %zu blocks read from the ROM set into %s\n", count, blockCode.c_str());
        return bad ? 1 : 0;
    }
    machine::Machine m(rom);
    m.Reset();
    if (!eepromPath.empty()) {
        if (FILE *f = fopen(eepromPath.c_str(), "rb")) {
            uint8_t b[128] = {};
            if (fread(b, 1, sizeof(b), f) == sizeof(b)) {
                for (int n = 0; n < 32; n++) {
                    m.eeprom[n] = (static_cast<uint32_t>(b[n * 4]) << 24) | (b[n * 4 + 1] << 16) | (b[n * 4 + 2] << 8) | b[n * 4 + 3];
                }
            }
            fclose(f);
        }
    }
    if (cpu != "interp") {
        Attach(m, recompOptions);
    }
    Renderer renderer;
    Pcm pcm(m);
    std::vector<int16_t> audio;
    std::vector<uint32_t> pixels;
    int width = 0, height = 0;
    const auto start = std::chrono::steady_clock::now();
    for (uint64_t frame = 0; frame < frames; frame++) {
        uint32_t inputs = 0, extra = 0;
        for (const Hold &h : holds) {
            if (frame >= h.first && frame <= h.last) {
                inputs |= h.inputs;
                extra |= h.extra;
            }
        }
        m.inputs = ~inputs;
        m.extra = ~extra;
        for (const Poke &p : pokes) {
            if (frame >= p.first && frame <= p.last) {
                m.mainRam[p.address] = p.value;
            }
        }
        m.RunFrame();
        if (getenv("CPS3RECOMP_TRACE_PC")) {
            fprintf(stderr, "frame %llu PC %08X PR %08X SR %03X pending %u/%u ext %u\n", static_cast<unsigned long long>(frame), m.Cpu().PC, m.Cpu().PR, m.Cpu().SR.u32,
                    m.Cpu().INTC.pending.level, m.Cpu().m_intrFlags.pending, m.Cpu().INTC.externalLevel);
        }
        pcm.EndFrame(wavPath.empty() ? nullptr : &audio);
        const bool shot = shots.count(frame) || (shotsEvery && frame % shotsEvery == 0);
        if (shot || hash) {
            renderer.Draw(m, pixels, width, height);
        }
        if (shot) {
            const std::string path = shots.count(frame) ? shots[frame] : shotsPrefix + std::to_string(frame) + ".png";
            WritePng(path.c_str(), pixels.data(), static_cast<uint32_t>(width), static_cast<uint32_t>(height));
        }
        if (frame >= traceFirst && frame <= traceLast && traceHigh >= traceLow) {
            if (!traceFile) {
                traceFile = fopen(tracePath.c_str(), "wb");
            }
            if (traceFile) {
                fwrite(m.mainRam + traceLow, 1, traceHigh - traceLow + 1, traceFile);
            }
        }
        if (frame == ramAt) {
            if (FILE *f = fopen(ramPath.c_str(), "wb")) {
                fwrite(m.mainRam, 1, 0x80000, f);
                fclose(f);
            }
            // (and beside it the settings EEPROM, its 32 words big-endian)
            if (FILE *f = fopen((ramPath + ".eeprom").c_str(), "wb")) {
                for (uint32_t w : m.eeprom) {
                    const uint8_t b[4] = {static_cast<uint8_t>(w >> 24), static_cast<uint8_t>(w >> 16), static_cast<uint8_t>(w >> 8), static_cast<uint8_t>(w)};
                    fwrite(b, 1, 4, f);
                }
                fclose(f);
            }
        }
        if (frame == groupsAt) {
            std::vector<uint16_t> groups(m.SpriteGroups(), m.SpriteGroups() + m.SpriteCount());
            std::sort(groups.begin(), groups.end());
            groups.erase(std::unique(groups.begin(), groups.end()), groups.end());
            static uint16_t only = 0;
            for (const uint16_t group : groups) {
                only = group;
                renderer.drawGroup = [](void *, uint16_t g, uint32_t) { return g == only; };
                renderer.text = false;
                std::vector<uint32_t> one;
                int w = 0, h = 0;
                renderer.Draw(m, one, w, h);
                const std::string path = groupsPrefix + std::to_string(group) + ".png";
                WritePng(path.c_str(), one.data(), static_cast<uint32_t>(w), static_cast<uint32_t>(h));
            }
            renderer.drawGroup = nullptr;
            renderer.text = true;
            fprintf(stderr, "groups at frame %llu: %zu\n", static_cast<unsigned long long>(frame), groups.size());
            for (const uint16_t group : groups) {
                const uint32_t head = m.SpriteRam(group * 4), position = m.SpriteRam(group * 4 + 1), settings = m.SpriteRam(group * 4 + 2);
                uint32_t count = 0, tilemaps = 0;
                std::string palettes; // (its objects' palettes and colour depths, the first word's low 9 bits and bit 9: 6 bits a pixel)
                for (uint32_t n = 0; n < m.SpriteCount(); n++) {
                    if (m.SpriteGroups()[n] == group) {
                        count++;
                        tilemaps += (m.SpriteList()[n * 4 + 2] & 3) == 0;
                        const uint32_t v1 = m.SpriteList()[n * 4];
                        char one[16];
                        snprintf(one, sizeof(one), " %03X%s", v1 & 0x1FF, (v1 >> 9) & 1 ? "/6" : "");
                        if (palettes.find(one) == std::string::npos) {
                            palettes += one;
                        }
                    }
                }
                fprintf(stderr, "group %3u: head %08X position %08X settings %08X scroll %u, %u objects (%u tilemap lines), palettes%s\n", group, head,
                        position, settings, head >> 28, count, tilemaps, palettes.c_str());
            }
        }
        if (hash) {
            const uint32_t crc = static_cast<uint32_t>(crc32(0, reinterpret_cast<const Bytef *>(pixels.data()), static_cast<uInt>(pixels.size() * 4)));
            const uint32_t ram = static_cast<uint32_t>(crc32(0, m.mainRam, 0x80000));
            printf("%llu %08x %08x\n", static_cast<unsigned long long>(frame), ram, crc);
        }
    }
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    fprintf(stderr, "%llu frames in %.2f s (%.1f fps), PC %08X\n", static_cast<unsigned long long>(frames), seconds, frames / seconds, m.Cpu().PC);
    if (!eepromOut.empty()) {
        if (FILE *f = fopen(eepromOut.c_str(), "wb")) {
            uint8_t b[128];
            for (int n = 0; n < 32; n++) {
                for (int k = 0; k < 4; k++) {
                    b[n * 4 + k] = static_cast<uint8_t>(m.eeprom[n] >> (24 - 8 * k));
                }
            }
            fwrite(b, 1, sizeof(b), f);
            fclose(f);
        }
    }
    if (!wavPath.empty()) {
        WriteWav(wavPath.c_str(), audio, Pcm::kRate);
    }
    if (!Finish()) {
        return 2; // (the check found differences)
    }
    return 0;
}
