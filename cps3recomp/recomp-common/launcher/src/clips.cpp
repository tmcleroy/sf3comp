// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of recomp-common: https://github.com/tmcleroy/recomp-common
#include "clips.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

#include "preview.h"
#include "scene_page.h"

// (stb_image_write's JPEG writer alone, and stb_image's reader: jpeg_to_png.cpp has its implementation)
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include "stb_image_write.h"
#include "stb_image.h"

namespace launcher::clips {

namespace {

void put32(std::vector<uint8_t>& out, uint32_t value) {
    for (int i = 0; i < 4; i++) {
        out.push_back(static_cast<uint8_t>(value >> (8 * i)));
    }
}

uint32_t get32(const uint8_t* at) {
    return static_cast<uint32_t>(at[0]) | static_cast<uint32_t>(at[1]) << 8 | static_cast<uint32_t>(at[2]) << 16 |
           static_cast<uint32_t>(at[3]) << 24;
}

void put_jpeg(std::vector<uint8_t>& file, const uint8_t* rgb, int w, int h, int quality) {
    std::vector<uint8_t> jpeg;
    stbi_write_jpg_to_func([](void* context, void* data, int size) {
        auto* into = static_cast<std::vector<uint8_t>*>(context);
        into->insert(into->end(), static_cast<uint8_t*>(data), static_cast<uint8_t*>(data) + size);
    }, &jpeg, w, h, 3, rgb, quality);
    put32(file, static_cast<uint32_t>(jpeg.size()));
    file.insert(file.end(), jpeg.begin(), jpeg.end());
}

// The count of frames put in, and the file written beside, then put in place: a video half written is never one
bool write_whole(std::vector<uint8_t>& file, int count, const std::filesystem::path& out, std::string& why) {
    for (int i = 0; i < 4; i++) {
        file[4 + i] = static_cast<uint8_t>(static_cast<uint32_t>(count) >> (8 * i));
    }
    std::filesystem::path part = out;
    part += ".part";
    std::error_code error;
    {
        std::ofstream write(part, std::ios::binary);
        write.write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size()));
        write.close();
        if (!write) {
            why = "it could not be written";
            std::filesystem::remove(part, error);
            return false;
        }
    }
    std::filesystem::rename(part, out, error);
    if (error) {
        why = error.message();
        std::error_code ignored;
        std::filesystem::remove(part, ignored);
        return false;
    }
    return true;
}

}  // namespace

bool make(const std::filesystem::path& program, const std::vector<std::string>& arguments, const std::filesystem::path& folder,
          const std::filesystem::path& out, std::atomic<bool>& stop, std::atomic<int>& progress, std::string& why) {
    progress = 0;
    SDL_Process* process = start_with_output(program, arguments, folder);
    if (!process) {
        why = SDL_GetError();
        return false;
    }
    SDL_IOStream* output = SDL_GetProcessOutput(process);
    std::vector<uint8_t> file = {'R', 'C', 'C', 'L'};
    put32(file, 0);  // (the count, written at the end)
    put32(file, kFps);
    std::vector<uint32_t> pixels;
    std::vector<uint8_t> rgb;
    uint32_t w = 0, h = 0;
    int count = 0;
    bool ok = true;
    for (int at = 0; at < kTo; at++) {
        if (stop || !read_frame(output, pixels, w, h)) {
            ok = false;
            why = stop ? "stopped" : at == 0 ? "the game sent no picture" : "the game ended early";
            break;
        }
        progress = at + 1;
        if (at < kFrom) {
            continue;
        }
        rgb.resize(static_cast<size_t>(w) * h * 3);
        for (size_t i = 0; i < pixels.size(); i++) {
            rgb[i * 3] = static_cast<uint8_t>(pixels[i]);
            rgb[i * 3 + 1] = static_cast<uint8_t>(pixels[i] >> 8);
            rgb[i * 3 + 2] = static_cast<uint8_t>(pixels[i] >> 16);
        }
        put_jpeg(file, rgb.data(), static_cast<int>(w), static_cast<int>(h), 72);
        count++;
    }
    SDL_KillProcess(process, true);
    int code = 0;
    SDL_WaitProcess(process, true, &code);
    SDL_DestroyProcess(process);
    if (!ok || count == 0) {
        return false;
    }
    return write_whole(file, count, out, why);
}

bool make_from_scene(const std::filesystem::path& scene, const std::filesystem::path& out, std::atomic<bool>& stop, std::string& why) {
    std::string json(4096, '\0');
    {
        std::ifstream in(scene / "scene.json", std::ios::binary);
        in.read(json.data(), static_cast<std::streamsize>(json.size()));
        json.resize(static_cast<size_t>(in.gcount()));
    }
    const double rate = std::atof(recomp::scenes::detail::Value(json, "fps").c_str());
    const double fps = rate > 1 && rate < 1000 ? rate : 60;
    // (about thirty a second, as the others: every second one of a board's sixty)
    const int step = std::max(1, static_cast<int>(std::lround(fps / kFps)));
    double aspect = std::atof(recomp::scenes::detail::Value(json, "pixelAspect").c_str());  // (0: not said)
    std::vector<uint8_t> file = {'R', 'C', 'C', 'L'};
    put32(file, 0);  // (the count, written at the end)
    put32(file, static_cast<uint32_t>(std::clamp(std::lround(fps / step), 1L, 120L)));
    std::vector<uint8_t> rgb;
    int count = 0;
    for (int at = 1;; at += step) {
        if (stop) {
            why = "stopped";
            return false;
        }
        char name[24];
        std::snprintf(name, sizeof name, "%04d.png", at);
        const auto path = (scene / "picture" / name).u8string();
        SDL_Surface* read = SDL_LoadPNG(reinterpret_cast<const char*>(path.c_str()));
        SDL_Surface* surface = read ? SDL_ConvertSurface(read, SDL_PIXELFORMAT_RGB24) : nullptr;
        SDL_DestroySurface(read);
        if (!surface) {
            break;  // (past the last)
        }
        if (!(aspect > 0.2 && aspect < 5)) {
            // (a clip that doesn't say is of a board of 384 x 224 on a 4:3 monitor, standing or on its side)
            aspect = surface->w >= surface->h ? 7.0 / 9.0 : 9.0 / 7.0;
        }
        // Square pixels, as the launcher shows them: the side that is short of them made longer
        const int w = aspect > 1 ? static_cast<int>(std::lround(surface->w * aspect)) : surface->w;
        const int h = aspect < 1 ? static_cast<int>(std::lround(surface->h / aspect)) : surface->h;
        if (w != surface->w || h != surface->h) {
            SDL_Surface* square = SDL_ScaleSurface(surface, w, h, SDL_SCALEMODE_LINEAR);
            SDL_DestroySurface(surface);
            surface = square;
            if (!surface) {
                why = SDL_GetError();
                return false;
            }
        }
        rgb.resize(static_cast<size_t>(w) * h * 3);
        for (int y = 0; y < h; y++) {
            std::memcpy(rgb.data() + static_cast<size_t>(y) * w * 3, static_cast<const uint8_t*>(surface->pixels) + static_cast<size_t>(y) * surface->pitch,
                        static_cast<size_t>(w) * 3);
        }
        SDL_DestroySurface(surface);
        put_jpeg(file, rgb.data(), w, h, 85);
        count++;
    }
    if (!count) {
        why = "the clip's pictures can't be read";
        return false;
    }
    const auto from = scene.filename().u8string();
    file.insert(file.end(), from.begin(), from.end());
    put32(file, static_cast<uint32_t>(from.size()));
    for (const char c : {'R', 'C', 'C', 'S'}) {
        file.push_back(static_cast<uint8_t>(c));
    }
    return write_whole(file, count, out, why);
}

std::string made_from(const std::filesystem::path& video) {
    std::ifstream in(video, std::ios::binary | std::ios::ate);
    const std::streamoff size = in ? static_cast<std::streamoff>(in.tellg()) : 0;
    uint8_t end[8];
    if (size < 20 || !in.seekg(size - 8) || !in.read(reinterpret_cast<char*>(end), 8) || std::memcmp(end + 4, "RCCS", 4) != 0) {
        return "";
    }
    const uint32_t length = get32(end);
    if (length > 1024 || static_cast<std::streamoff>(length) > size - 20) {
        return "";
    }
    std::string name(length, '\0');
    return in.seekg(size - 8 - static_cast<std::streamoff>(length)) && in.read(name.data(), length) ? name : "";
}

bool Player::open(const std::filesystem::path& path) {
    close();
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    data_.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    if (data_.size() < 12 || std::memcmp(data_.data(), "RCCL", 4) != 0) {
        data_.clear();
        return false;
    }
    const uint32_t count = get32(data_.data() + 4);
    fps_ = static_cast<int>(get32(data_.data() + 8));
    fps_ = fps_ > 0 && fps_ <= 120 ? fps_ : kFps;
    size_t at = 12;
    for (uint32_t i = 0; i < count && at + 4 <= data_.size(); i++) {
        const size_t size = get32(data_.data() + at);
        at += 4;
        if (at + size > data_.size()) {
            break;
        }
        frames_.push_back({at, size});
        at += size;
    }
    if (frames_.empty()) {
        data_.clear();
        return false;
    }
    path_ = path;
    return true;
}

void Player::close() {
    if (texture_) {
        SDL_DestroyTexture(texture_);
        texture_ = nullptr;
    }
    data_.clear();
    frames_.clear();
    path_.clear();
    shown_ = -1;
    w_ = h_ = 0;
}

SDL_Texture* Player::frame(SDL_Renderer* renderer, Uint64 ms, int& w, int& h) {
    if (frames_.empty()) {
        return nullptr;
    }
    const int index = static_cast<int>((ms * static_cast<Uint64>(fps_) / 1000) % frames_.size());
    if (index != shown_) {
        int fw = 0, fh = 0, channels = 0;
        const auto& [at, size] = frames_[static_cast<size_t>(index)];
        if (uint8_t* rgba = stbi_load_from_memory(data_.data() + at, static_cast<int>(size), &fw, &fh, &channels, 4)) {
            if (!texture_ || fw != w_ || fh != h_) {
                if (texture_) {
                    SDL_DestroyTexture(texture_);
                }
                texture_ = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, fw, fh);
                if (texture_) {
                    SDL_SetTextureScaleMode(texture_, SDL_SCALEMODE_NEAREST);
                }
                w_ = fw;
                h_ = fh;
            }
            if (texture_) {
                SDL_UpdateTexture(texture_, nullptr, rgba, fw * 4);
            }
            stbi_image_free(rgba);
        }
        shown_ = index;
    }
    w = w_;
    h = h_;
    return texture_;
}

}  // namespace launcher::clips
