// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp). Sets are read through recomp-common's archive.h (.zip or .7z).
#include "romset.h"

#include <sys/stat.h>
#include <zlib.h>

#include "archive.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace cps3recomp {

std::vector<RomFile> ParseRomFiles(const char *text) {
    std::vector<RomFile> files;
    std::istringstream in(text ? text : "");
    std::string item;
    while (in >> item) {
        const size_t colon = item.find(':');
        RomFile file;
        file.name = item.substr(0, colon);
        if (colon != std::string::npos) {
            file.crc = static_cast<uint32_t>(strtoul(item.c_str() + colon + 1, nullptr, 16));
        }
        files.push_back(file);
    }
    return files;
}

namespace {
    bool ReadWhole(const std::string &path, std::vector<uint8_t> &data) {
        FILE *f = fopen(path.c_str(), "rb");
        if (!f) {
            return false;
        }
        fseek(f, 0, SEEK_END);
        const long size = ftell(f);
        fseek(f, 0, SEEK_SET);
        data.resize(size > 0 ? static_cast<size_t>(size) : 0);
        const size_t got = fread(data.data(), 1, data.size(), f);
        fclose(f);
        return got == data.size();
    }

    // Where the set's files are looked for: archives first (by checksum), then loose files in a folder (by name)
    struct Places {
        std::vector<recomp::Archive> zips;
        std::string folder;
    };

    bool ReadFile(const Places &places, const RomFile &file, std::vector<uint8_t> &data, std::string &error) {
        for (const recomp::Archive &zip : places.zips) {
            for (const recomp::Archive::Entry &e : zip.entries) {
                const size_t slash = e.name.find_last_of('/');
                const std::string base = slash == std::string::npos ? e.name : e.name.substr(slash + 1);
                if ((file.crc && e.hasCrc) ? e.crc == file.crc : ((!file.crc || !e.hasCrc) && base == file.name)) {
                    if (zip.Read(e, data) &&
                        (!file.crc || static_cast<uint32_t>(crc32(0, data.data(), static_cast<uInt>(data.size()))) == file.crc)) {
                        return true;
                    }
                    error = "could not unpack " + e.name + " from " + zip.path;
                    return false;
                }
            }
        }
        if (places.folder.empty()) {
            error = "the set has no " + file.name;
            return false;
        }
        const std::string path = places.folder + "/" + file.name;
        if (!ReadWhole(path, data)) {
            error = "missing file: " + path;
            return false;
        }
        const uint32_t crc = static_cast<uint32_t>(crc32(0, data.data(), static_cast<uInt>(data.size())));
        if (file.crc && crc != file.crc) {
            char text[200];
            snprintf(text, sizeof(text), "%s is not the file this port is made from (CRC32 %08x, expected %08x)", file.name.c_str(), crc,
                     file.crc);
            error = text;
            return false;
        }
        return true;
    }
} // namespace

bool LoadRomSet(const std::string &path, const RomList &list, RomSet &set, std::string &error) {
    Places places;
    {
        struct stat info;
        if (stat(path.c_str(), &info) != 0) {
            error = "there is no " + path;
            return false;
        }
        std::vector<std::string> zips;
        std::string beside;
        if (S_ISDIR(info.st_mode)) {
            places.folder = path;
            beside = path;
        } else {
            zips.push_back(path);
            const size_t slash = path.find_last_of('/');
            beside = slash == std::string::npos ? "." : path.substr(0, slash);
        }
        for (const std::string &name : {list.set, list.parent}) {
            for (const std::string &at : recomp::ArchivePaths(beside, name)) {
                if (!name.empty() && at != path && stat(at.c_str(), &info) == 0) {
                    zips.push_back(at);
                    break; // (the .zip first; a .7z only where there is none)
                }
            }
        }
        for (size_t n = 0; n < zips.size(); n++) {
            recomp::Archive zip;
            if (zip.Open(zips[n])) {
                places.zips.push_back(std::move(zip));
            } else if (n == 0 && places.folder.empty()) {
                error = path + " is not a .zip or .7z file";
                return false;
            }
        }
    }

    std::vector<uint8_t> data;
    // The cartridge's ROM: 32-bit words, high byte first
    if (list.bios.empty() || !ReadFile(places, list.bios[0], data, error)) {
        return false;
    }
    set.biosRaw.assign(0x80000 / 4, 0xFFFFFFFF);
    for (size_t i = 0; i < set.biosRaw.size() && i * 4 + 3 < data.size(); i++) {
        set.biosRaw[i] = (static_cast<uint32_t>(data[i * 4]) << 24) | (data[i * 4 + 1] << 16) | (data[i * 4 + 2] << 8) | data[i * 4 + 3];
    }

    // The SIMMs' chips
    for (int simm = 1; simm <= 6; simm++) {
        for (size_t chip = 0; chip < list.simm[simm].size() && chip < 8; chip++) {
            if (!ReadFile(places, list.simm[simm][chip], set.chips[simm][chip], error)) {
                return false;
            }
        }
    }

    // The program SIMMs: four chips side by side make 32-bit words, the first chip's byte highest
    set.programRaw.assign(0x1000000 / 4, 0xFFFFFFFF);
    for (int simm = 1; simm <= 2; simm++) {
        if (list.simm[simm].size() < 4) {
            continue;
        }
        const size_t base = (simm - 1) * 0x800000 / 4;
        const size_t words = std::min<size_t>(set.chips[simm][0].size(), 0x800000 / 4);
        for (size_t i = 0; i < words; i++) {
            set.programRaw[base + i] = (static_cast<uint32_t>(set.chips[simm][0][i]) << 24) | (set.chips[simm][1][i] << 16) |
                                       (set.chips[simm][2][i] << 8) | set.chips[simm][3][i];
        }
    }

    // The keys, from the program itself (crypt.h); the cartridge's ROM has the same
    // (the cartridge's ROM has the same keys as the program: both are used, where both are enciphered)
    std::vector<CipherRegion> regions = {{set.biosRaw.data(), set.biosRaw.size(), 0x00000000}};
    if (list.programEnciphered) {
        regions.push_back({set.programRaw.data(), set.programRaw.size(), 0x06000000});
    }
    if (!RecoverKeys(regions, set.key, error)) {
        return false;
    }
    set.programEnciphered = list.programEnciphered;
    set.bios = set.biosRaw;
    Decipher(set.bios.data(), set.bios.size(), 0, set.key);
    set.program = set.programRaw;
    if (list.programEnciphered) {
        Decipher(set.program.data(), set.program.size(), 0x06000000, set.key);
        set.opcodes.clear();
    } else {
        set.opcodes = set.programRaw;
        Decipher(set.opcodes.data(), set.opcodes.size(), 0x06000000, set.key);
    }

    // The graphics SIMMs, pairs of chips one after the other; the video reads a pair's two chips byte by byte in turn.
    // A SIMM missing ends them (MAME's copy_from_nvram).
    set.graphics.assign(0x5000000, 0);
    size_t at = 0;
    for (int simm = 3; simm <= 6; simm++) {
        bool complete = true;
        for (size_t pair = 0; pair + 1 < 8; pair += 2) {
            if (pair + 1 >= list.simm[simm].size()) {
                complete = false;
                break;
            }
            const std::vector<uint8_t> &a = set.chips[simm][pair], &b = set.chips[simm][pair + 1];
            for (size_t i = 0; i < 0x200000 && i < a.size() && i < b.size(); i++) {
                set.graphics[at + i * 2] = a[i];
                set.graphics[at + i * 2 + 1] = b[i];
            }
            at += 0x400000;
        }
        if (!complete) {
            break;
        }
    }
    return true;
}

} // namespace cps3recomp
