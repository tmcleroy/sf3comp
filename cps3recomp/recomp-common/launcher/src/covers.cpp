// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of recomp-common: https://github.com/tmcleroy/recomp-common
#include "covers.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <fstream>

#include "run_program.h"

namespace launcher {

std::filesystem::path covers_folder(const std::filesystem::path& player_folder) {
    return player_folder / "covers";
}

std::filesystem::path downloaded_cover(const std::filesystem::path& covers, const std::string& id, int choice) {
    return covers / "downloaded" / (choice > 0 ? id + "-" + std::to_string(choice + 1) + ".png" : id + ".png");
}

std::filesystem::path own_cover(const std::filesystem::path& covers, const std::string& id, int choice) {
    return covers / (choice > 0 ? id + "-" + std::to_string(choice + 1) + ".png" : id + ".png");
}

std::vector<std::filesystem::path> covers_there(const std::filesystem::path& covers, const std::string& id, int count) {
    std::vector<std::filesystem::path> files;
    std::error_code error;
    const auto add = [&](const std::filesystem::path& one) {
        if (std::filesystem::is_regular_file(one, error)) {
            files.push_back(one);
        }
    };
    for (int n = 0; n < kMostOwnCovers; n++) {
        add(own_cover(covers, id, n));  // (a number left out is passed over)
    }
    for (int n = 0; n < count; n++) {
        add(downloaded_cover(covers, id, n));
    }
    return files;
}

size_t chosen_cover(const std::vector<std::filesystem::path>& there, const std::filesystem::path& covers, const std::string& id,
                    const std::string& choice) {
    if (there.empty() || choice.empty()) {
        return 0;
    }
    std::filesystem::path wanted;
    if (choice.find_first_not_of("0123456789") == std::string::npos) {
        if (there.front().parent_path() == covers) {
            return 0;  // (chosen before the player had their own)
        }
        wanted = downloaded_cover(covers, id, std::atoi(choice.c_str()) - 1);
    } else {
        wanted = covers / std::filesystem::u8path(choice);
    }
    const auto found = std::find(there.begin(), there.end(), wanted);
    return found == there.end() ? 0 : static_cast<size_t>(found - there.begin());
}

std::string cover_choice(const std::vector<std::filesystem::path>& there, const std::filesystem::path& covers, const std::string& id, size_t at) {
    if (at >= there.size()) {
        return "";
    }
    const std::string file = there[at].filename().u8string();
    if (there[at].parent_path() == covers) {
        return file;
    }
    if (there.front().parent_path() == covers) {
        return "downloaded/" + file;
    }
    int n = 0;  // (there[at] is one of those up to its own place or, where some are not there, past it)
    while (n < 1000 && downloaded_cover(covers, id, n) != there[at]) {
        n++;
    }
    return std::to_string(n + 1);
}

std::vector<std::filesystem::path> game_covers(const std::filesystem::path& covers, const std::string& id, const std::string& choice, int count) {
    std::vector<std::filesystem::path> files = covers_there(covers, id, count);
    std::rotate(files.begin(), files.begin() + static_cast<std::ptrdiff_t>(chosen_cover(files, covers, id, choice)), files.end());
    return files;
}

std::vector<std::string> cover_names(const std::string& list) {
    std::vector<std::string> names;
    for (size_t at = 0; at <= list.size();) {
        size_t end = list.find("||", at);
        if (end == std::string::npos) {
            end = list.size();
        }
        std::string one = list.substr(at, end - at);
        one.erase(0, one.find_first_not_of(" \t"));
        one.erase(one.find_last_not_of(" \t") + 1);
        if (!one.empty()) {
            names.push_back(one);
        }
        at = end + 2;
    }
    return names;
}

std::string url_encoded(const std::string& text) {
    static const char* const kHex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : text) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += kHex[c >> 4];
            out += kHex[c & 15];
        }
    }
    return out;
}

std::string cover_url(const std::string& place, const std::string& name) {
    // (a cover named by its whole address, another thumbnail repository's than the collection's: that address's folder
    // and its file's name, which is encoded as any other)
    for (const char* scheme : {"https://", "http://", "file://"}) {
        if (name.rfind(scheme, 0) == 0) {
            const size_t slash = name.find_last_of('/');
            std::string file = name.substr(slash + 1);
            std::string ending = ".png";
            for (const char* one : {".png", ".jpg", ".jpeg"}) {
                const size_t length = std::strlen(one);
                if (file.size() > length && file.compare(file.size() - length, length, one) == 0) {
                    ending = one;
                    file.resize(file.size() - length);
                    break;
                }
            }
            return name.substr(0, slash + 1) + url_encoded(file) + ending;
        }
    }
    return place + (place.empty() || place.back() == '/' ? "" : "/") + url_encoded(name) + ".png";
}

Downloaded download_cover(const std::string& url, const std::filesystem::path& to, std::string& error, const JpegToPng& to_png) {
    std::error_code fs_error;
    std::filesystem::create_directories(to.parent_path(), fs_error);
    std::filesystem::path part = to;
    part += ".part";
    std::string status;
    const int code = run_program(curl_program(), {"-sS", "-L", "--max-time", "60", "-o", part.u8string(), "-w", "%{http_code}", url}, &status);
    int http = std::atoi(status.c_str());
    if (code == 0 && http == 0 && url.rfind("file://", 0) == 0) {
        http = 200;  // (a file, as the tests give: no HTTP status)
    }
    // (a PNG, or a JPEG made one: what the tile and the games load must be a PNG)
    char magic[8] = {};
    std::ifstream(part, std::ios::binary).read(magic, sizeof magic);
    const bool png = std::memcmp(magic, "\x89PNG\r\n\x1a\n", 8) == 0;
    const bool jpeg = std::memcmp(magic, "\xFF\xD8\xFF", 3) == 0 && to_png;
    if (code != 0 || http != 200 || !(png || jpeg)) {
        std::filesystem::remove(part, fs_error);
        if (code == 0 && (http == 404 || http == 200)) {
            error = http == 404 ? "not there" : "not a PNG or JPEG";  // (one game's: the others are still downloaded)
            return Downloaded::NotFound;
        }
        error = code != 0 ? "no answer" : "the answer was " + std::to_string(http);
        return Downloaded::Failed;
    }
    if (jpeg) {
        std::filesystem::path made = to;
        made += ".made";
        const bool made_one = to_png(part, made, error);
        std::filesystem::remove(part, fs_error);
        if (!made_one) {
            std::filesystem::remove(made, fs_error);
            return Downloaded::NotFound;
        }
        part = made;
    }
    std::filesystem::rename(part, to, fs_error);
    if (fs_error) {
        error = "it could not be kept: " + fs_error.message();
        return Downloaded::Failed;
    }
    return Downloaded::Got;
}

}  // namespace launcher
