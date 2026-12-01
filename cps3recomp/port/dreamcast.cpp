// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp).
//
// Files from a Dreamcast disc image: dreamcast.h.
#include "dreamcast.h"

#include "archive.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>

namespace port {

namespace {
    // (a path as UTF-8 text and back, as port.h has them: the launcher builds this file too, without the port)
    std::string PathText(const std::filesystem::path &path) {
        const auto text = path.u8string();
        return std::string(text.begin(), text.end());
    }
    std::filesystem::path TextPath(const std::string &text) {
#if __cplusplus >= 202002L
        return std::filesystem::path(std::u8string(text.begin(), text.end()));
#else
        return std::filesystem::u8path(text); // (the launcher is C++17)
#endif
    }

    constexpr uint32_t kHighDensity = 45000; // (the high-density area's first sector: the file system's sector numbers count from 0)

    std::string Upper(std::string text) {
        for (char &c : text) {
            c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
        }
        return text;
    }
    std::string Lower(std::string text) {
        for (char &c : text) {
            c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
        }
        return text;
    }
    uint32_t Le32(const uint8_t *p) {
        return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24);
    }
    uint16_t Le16(const uint8_t *p) {
        return static_cast<uint16_t>(p[0] | (p[1] << 8));
    }

    // The bytes of a track's file: read where asked, in any order
    struct Bytes {
        virtual ~Bytes() = default;
        virtual bool ReadAt(uint64_t at, uint8_t *out, size_t size) = 0;
    };

    // ... a file on disk
    struct FileBytes : Bytes {
        std::ifstream file;
        explicit FileBytes(const std::filesystem::path &path) : file(path, std::ios::binary) {}
        bool ReadAt(uint64_t at, uint8_t *out, size_t size) override {
            file.clear();
            file.seekg(static_cast<std::streamoff>(at));
            file.read(reinterpret_cast<char *>(out), static_cast<std::streamsize>(size));
            return file.gcount() == static_cast<std::streamsize>(size);
        }
    };

    // An archive's (.zip or .7z, recomp-common's archive.h) list of files, and a file of it by its name (any case, folders
    // left off)
    struct Zip {
        std::shared_ptr<recomp::Archive> archive = std::make_shared<recomp::Archive>();
        bool Open(const std::filesystem::path &file) {
            return archive->Open(PathText(file)) && !archive->entries.empty();
        }
        const recomp::Archive::Entry *Find(const std::string &name) const {
            for (const recomp::Archive::Entry &e : archive->entries) {
                const size_t slash = e.name.find_last_of('/');
                if (Lower(slash == std::string::npos ? e.name : e.name.substr(slash + 1)) == Lower(name)) {
                    return &e;
                }
            }
            return nullptr;
        }
        bool ReadSmall(const recomp::Archive::Entry &e, std::string &text) const {
            std::vector<uint8_t> data;
            if (e.size >= (1u << 20) || !archive->Read(e, data)) {
                return false;
            }
            text.assign(data.begin(), data.end());
            return true;
        }
        std::unique_ptr<Bytes> Open(const recomp::Archive::Entry &e) const;
    };

    // ... a file packed in an archive: unpacked whole the first time it is read (the archive reader unpacks a file at a
    // time: a disc's data track, some hundreds of MB, is held in memory while the files are copied from it)
    struct ArchiveBytes : Bytes {
        std::shared_ptr<recomp::Archive> archive;
        recomp::Archive::Entry entry;
        std::vector<uint8_t> data;
        bool loaded = false;
        bool ReadAt(uint64_t where, uint8_t *out, size_t count) override {
            if (!loaded) {
                loaded = archive->Read(entry, data);
                archive->Forget();
                if (!loaded) {
                    return false;
                }
            }
            if (where + count > data.size()) {
                return false;
            }
            memcpy(out, data.data() + where, count);
            return true;
        }
    };

    std::unique_ptr<Bytes> Zip::Open(const recomp::Archive::Entry &e) const {
        auto bytes = std::make_unique<ArchiveBytes>();
        bytes->archive = archive;
        bytes->entry = e;
        return bytes;
    }

    // The high-density area's data track: its file's bytes, and how a sector is laid out in it
    struct Track {
        std::unique_ptr<Bytes> bytes;
        uint32_t sectorSize = 2352, dataAt = 16; // (2048-byte sectors: all data)
        bool Sector(uint32_t lba, uint8_t *out) const {
            if (lba < kHighDensity) {
                return false;
            }
            return bytes->ReadAt(static_cast<uint64_t>(lba - kHighDensity) * sectorSize + dataAt, out, 2048);
        }
    };

    std::string Unquote(std::string text) {
        const size_t from = text.find_first_not_of(" \t");
        text = from == std::string::npos ? "" : text.substr(from);
        if (!text.empty() && text[0] == '"') {
            const size_t end = text.find('"', 1);
            return text.substr(1, end == std::string::npos ? std::string::npos : end - 1);
        }
        return text.substr(0, text.find_first_of(" \t\r"));
    }

    // From a .cue's or .gdi's text: the high-density data track's file name and sector size
    bool TrackOf(const std::string &sheet, bool gdi, std::string &file, uint32_t &sectorSize) {
        std::istringstream lines(sheet);
        std::string line;
        if (gdi) {
            // ("3 45000 4 2352 track03.bin 0": its number, first sector, kind (4 data), sector size, file, offset)
            std::getline(lines, line);
            while (std::getline(lines, line)) {
                std::istringstream fields(line);
                unsigned number = 0, lba = 0, kind = 0, size = 0;
                if (!(fields >> number >> lba >> kind >> size)) {
                    continue;
                }
                std::string rest;
                std::getline(fields, rest);
                if (lba == kHighDensity && kind == 4) {
                    file = Unquote(rest);
                    sectorSize = size;
                    return !file.empty();
                }
            }
            return false;
        }
        // (a cue: the first data track after "REM HIGH-DENSITY AREA"; or, with no such remark, track 3)
        std::string lastFile;
        bool high = false, any = sheet.find("HIGH-DENSITY") != std::string::npos;
        while (std::getline(lines, line)) {
            const std::string upper = Upper(line);
            const size_t first = upper.find_first_not_of(" \t");
            const std::string word = first == std::string::npos ? "" : upper.substr(first);
            if (word.rfind("REM HIGH-DENSITY", 0) == 0) {
                high = true;
            } else if (word.rfind("FILE ", 0) == 0) {
                lastFile = Unquote(line.substr(line.find_first_of("Ff") + 4));
            } else if (word.rfind("TRACK ", 0) == 0) {
                unsigned number = 0;
                char mode[32] = {};
                if (sscanf(word.c_str(), "TRACK %u %31s", &number, mode) == 2 && strncmp(mode, "MODE1/", 6) == 0 &&
                    (any ? high : number == 3)) {
                    file = lastFile;
                    sectorSize = static_cast<uint32_t>(atoi(mode + 6));
                    return !file.empty();
                }
            }
        }
        return false;
    }

    bool OpenTrack(const std::filesystem::path &image, Track &track, std::string &error) {
        const std::string ending = Lower(PathText(image.extension()));
        std::string file;
        uint32_t sectorSize = 0;
        if (recomp::HasArchiveEnding(PathText(image))) {
            auto zip = std::make_shared<Zip>();
            if (!zip->Open(image)) {
                error = "not a .zip or .7z file this reads";
                return false;
            }
            for (const recomp::Archive::Entry &e : zip->archive->entries) {
                const std::string name = Lower(e.name);
                const bool gdi = name.size() > 4 && name.compare(name.size() - 4, 4, ".gdi") == 0;
                if (!gdi && !(name.size() > 4 && name.compare(name.size() - 4, 4, ".cue") == 0)) {
                    continue;
                }
                std::string sheet;
                if (zip->ReadSmall(e, sheet) && TrackOf(sheet, gdi, file, sectorSize)) {
                    const recomp::Archive::Entry *data = zip->Find(std::filesystem::path(file).filename().string());
                    if (!data) {
                        error = "the archive has not the track " + file;
                        return false;
                    }
                    track.bytes = zip->Open(*data);
                    break;
                }
            }
            if (!track.bytes) {
                error = error.empty() ? "it holds no disc image (.cue or .gdi)" : error;
                return false;
            }
        } else {
            std::ifstream sheetFile(image);
            std::stringstream sheet;
            sheet << sheetFile.rdbuf();
            if (!sheetFile || !TrackOf(sheet.str(), ending == ".gdi", file, sectorSize)) {
                error = "it names no Dreamcast data track (track 3, at sector 45000): not a Dreamcast disc's";
                return false;
            }
            const std::filesystem::path at = image.parent_path() / TextPath(file);
            std::error_code e;
            if (!std::filesystem::exists(at, e)) {
                error = "its track file " + file + " is not beside it: the track files have to be in the same folder";
                return false;
            }
            track.bytes = std::make_unique<FileBytes>(at);
        }
        if (sectorSize != 2352 && sectorSize != 2048) {
            error = "sectors of " + std::to_string(sectorSize) + " bytes";
            return false;
        }
        track.sectorSize = sectorSize;
        track.dataAt = sectorSize == 2352 ? 16 : 0;
        return true;
    }

    struct DiscEntry {
        uint32_t lba = 0, size = 0;
    };

    // The disc's files (ISO 9660), by their paths in capitals ("SOUND/27_C_AFR.ADX")
    bool ReadDirectory(const Track &track, uint32_t lba, uint32_t size, const std::string &prefix, std::map<std::string, DiscEntry> &files,
                       int depth) {
        if (depth > 8 || size > (16u << 20)) {
            return false;
        }
        std::vector<uint8_t> data((size + 2047) / 2048 * 2048);
        for (uint32_t n = 0; n < data.size() / 2048; n++) {
            if (!track.Sector(lba + n, &data[n * 2048])) {
                return false;
            }
        }
        for (size_t at = 0; at < size;) {
            const uint8_t length = data[at];
            if (length == 0) {
                at = (at / 2048 + 1) * 2048; // (records don't cross a sector: the rest of this one is empty)
                continue;
            }
            if (length < 34 || at + length > data.size()) {
                return false;
            }
            const uint8_t *r = &data[at];
            at += length;
            const uint8_t nameLength = r[32];
            if (33u + nameLength > length) {
                return false;
            }
            std::string name(reinterpret_cast<const char *>(r + 33), nameLength);
            if (name == std::string(1, '\0') || name == "\x01") {
                continue;
            }
            name = Upper(name.substr(0, name.find(';')));
            const DiscEntry e{Le32(r + 2), Le32(r + 10)};
            if (r[25] & 2) {
                if (!ReadDirectory(track, e.lba, e.size, prefix + name + "/", files, depth + 1)) {
                    return false;
                }
            } else {
                files[prefix + name] = e;
            }
        }
        return true;
    }
} // namespace

bool LooksLikeDisc(const std::string &image) {
    const std::filesystem::path path = TextPath(image);
    const std::string ending = Lower(PathText(path.extension()));
    if (ending == ".cue" || ending == ".gdi") {
        return true;
    }
    Zip zip;
    if (!zip.Open(path)) {
        return false;
    }
    for (const recomp::Archive::Entry &e : zip.archive->entries) {
        const std::string name = Lower(e.name);
        if (name.size() > 4 && (name.compare(name.size() - 4, 4, ".cue") == 0 || name.compare(name.size() - 4, 4, ".gdi") == 0)) {
            return true;
        }
    }
    return false;
}

std::string DiscPathText(const std::filesystem::path &path) {
    return PathText(path);
}
std::filesystem::path DiscTextPath(const std::string &text) {
    return TextPath(text);
}

bool DiscImageIn(const std::string &folder) {
    for (const std::string &image : DiscImagesIn(folder)) {
        if (LooksLikeDisc(image)) {
            return true;
        }
    }
    return false;
}

std::vector<std::string> DiscImagesIn(const std::string &folder) {
    std::vector<std::string> images;
    std::error_code error;
    for (std::filesystem::directory_iterator each(TextPath(folder), error); !error && each != std::filesystem::directory_iterator();
         each.increment(error)) {
        const std::string ending = Lower(PathText(each->path().extension()));
        if (ending == ".cue" || ending == ".gdi" || recomp::HasArchiveEnding(PathText(each->path().filename()))) {
            images.push_back(PathText(each->path()));
        }
    }
    std::sort(images.begin(), images.end());
    return images;
}

bool CopyFromDisc(const std::string &image, const std::vector<std::string> &files, const std::string &folder, std::string &error) {
    Track track;
    if (!OpenTrack(TextPath(image), track, error)) {
        return false;
    }
    // The volume's description (sector 16 of the area), and from it the root directory
    uint8_t pvd[2048];
    if (!track.Sector(kHighDensity + 16, pvd) || pvd[0] != 1 || memcmp(pvd + 1, "CD001", 5) != 0) {
        error = "no disc's file system on its high-density track";
        return false;
    }
    std::map<std::string, DiscEntry> all;
    if (!ReadDirectory(track, Le32(pvd + 156 + 2), Le32(pvd + 156 + 10), "", all, 0)) {
        error = "its file system could not be read";
        return false;
    }
    // The files asked for, in the order they are on the disc (a zip's track is unpacked once, going forward)
    std::vector<std::pair<std::string, DiscEntry>> wanted;
    for (const std::string &name : files) {
        const auto found = all.find(Upper(name));
        if (found == all.end()) {
            error = "no " + name + " on the disc: not this game's Dreamcast disc, or a converted image";
            return false;
        }
        wanted.emplace_back(name, found->second);
    }
    std::sort(wanted.begin(), wanted.end(), [](const auto &a, const auto &b) { return a.second.lba < b.second.lba; });
    std::error_code e;
    std::filesystem::create_directories(TextPath(folder), e);
    std::vector<uint8_t> sector(2048);
    for (const auto &[name, entry] : wanted) {
        const std::filesystem::path to = TextPath(folder) / std::filesystem::path(name).filename();
        std::filesystem::path part = to;
        part += ".part";
        {
            std::ofstream out(part, std::ios::binary | std::ios::trunc);
            for (uint32_t done = 0, n = 0; done < entry.size; n++) {
                if (!track.Sector(entry.lba + n, sector.data())) {
                    error = "its track ends inside " + name;
                    return false;
                }
                const uint32_t take = std::min<uint32_t>(2048, entry.size - done);
                out.write(reinterpret_cast<const char *>(sector.data()), take);
                done += take;
            }
            if (!out) {
                error = "could not write " + PathText(to);
                return false;
            }
        }
        std::filesystem::rename(part, to, e);
        if (e) {
            error = "could not write " + PathText(to);
            return false;
        }
    }
    return true;
}

} // namespace port
