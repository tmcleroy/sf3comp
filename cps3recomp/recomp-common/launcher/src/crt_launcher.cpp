// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of recomp-common: https://github.com/tmcleroy/recomp-common
//
// The CRT launcher: the games on a CRT at its own 240 lines, worked with a stick and buttons alone. What the launcher opens
// on when CRT output is on (the games' crt_output feature), full screen on the CRT (crt_display), in the mode its desktop is
// in; and what Big Picture's button opens then. It is Big Picture (big_picture.cpp) with another face: the same games,
// versions and last game shown, and Esc in a game started from here comes back here.
//
//   Up and down     a game; held, they go on. LB and RB, Page Up and Page Down: a page of them
//   Left and right  its version
//   A, Start, Enter play it
//   B, Back, Esc    the menu: which way up the screen stands, the picture's size and place, the launcher's other pages, Quit
//
// A port of one game has its picture alone, and the same buttons.
//
// launcher.ini: [crt] launcher=0 opens on the usual pages though CRT output is on; [crt] turn=90, 180, 270: the picture's top
// to the right, down or left, for a monitor on its side; [crt] edges=TOP RIGHT BOTTOM LEFT: the steps each of the monitor's
// edges is in from the usual (Picture size, set on the CRT).
#include "app.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <sstream>

#include "arcade_sdl.h"
#include "covers.h"
#include "i18n.h"
#include "menu_turn.h"
#include "startup.h"
#include "ui.h"

using recomp::Tr;

namespace {

constexpr Uint64 kPictureAfter = 130;  // ms a game is shown before its picture is read (none while the list goes by)

enum class Line { Turn, Size, Full, Restart, Shutdown, Quit, Back };

// The Picture size page's lines
enum { kWidth, kHeight, kAcross, kDown, kSizeReset, kSizeBack, kSizeLines };

}  // namespace

// A feature's number as the games' settings have it, read from the files: the features themselves may still be being asked
// of the programs. The first game that has it on
int App::crt_setting(const char* name) const {
    for (const auto& one : slots_) {
        if (const int value = std::atoi(one->settings.get("features", name).c_str()); value > 0) {
            return value;
        }
    }
    return 0;
}

bool App::crt_output_on() const {
#ifdef __ANDROID__
    return false;
#else
    return crt_setting("crt_output") > 0;
#endif
}

bool App::crt_launcher_wanted() const {
    return crt_output_on() && prefs_.get("crt", "launcher") != "0";
}

void App::open_crt_launcher() {
    if (big_picture_.on) {
        return;
    }
    big_picture_.on = big_picture_.crt = true;
    big_picture_.was_full_screen = !interactive_ || (SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN) != 0;
    big_picture_.held = 0;
    big_picture_.id = prefs_.get("big_picture", "game");
    big_picture_.chosen_at = SDL_GetTicks();
    crt_.menu = false;
    if (interactive_) {
        // (a CRT's desktop may have fewer lines than the window's least)
        SDL_GetWindowMinimumSize(window_, &crt_.least_w, &crt_.least_h);
        SDL_SetWindowMinimumSize(window_, 0, 0);
        const int output = crt_setting("crt_output");
        const SDL_DisplayID display = recomp::sdl::ChosenDisplay(recomp::sdl::CrtScreen(crt_setting("crt_display"), output));
        if (display && display != SDL_GetDisplayForWindow(window_)) {
            // (a full screen window is moved by being a window first)
            SDL_SetWindowFullscreen(window_, false);
            SDL_SyncWindow(window_);
            SDL_SetWindowPosition(window_, SDL_WINDOWPOS_CENTERED_DISPLAY(display), SDL_WINDOWPOS_CENTERED_DISPLAY(display));
            SDL_SyncWindow(window_);
        }
        SDL_SetWindowFullscreen(window_, true);
        const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(display);
        SDL_Log("CRT launcher: on %s, %dx%d", SDL_GetDisplayName(display), mode ? mode->w : 0, mode ? mode->h : 0);
    }
    ImGui::ClearActiveID();
}

void App::crt_close() {
    crt_.menu = false;
    if (crt_.texture) {
        SDL_DestroyTexture(crt_.texture);
        crt_.texture = nullptr;
    }
    crt_.texture_w = crt_.texture_h = 0;
    if (interactive_) {
        SDL_SetWindowMinimumSize(window_, crt_.least_w, crt_.least_h);
    }
}

int App::crt_turn() const {
    return recomp::turn::Normal(std::atoi(prefs_.get("crt", "turn").c_str()));
}

// (the monitor's; one written by hand past the limits is as none)
launcher::crt::Edges App::crt_edges() const {
    launcher::crt::Edges edges;
    std::istringstream in(prefs_.get("crt", "edges"));
    if (!(in >> edges.top >> edges.right >> edges.bottom >> edges.left)) {
        return {};
    }
    for (const int step : {edges.top, edges.right, edges.bottom, edges.left}) {
        if (step < -10 || step > launcher::crt::kMostEdge - 10) {
            return {};
        }
    }
    return edges;
}

// Picture size: left and right change the line's number, a step for each press or while held
void App::crt_size_action(int action) {
    using namespace launcher::crt;
    const auto keep = [&](const Edges& edges) {
        prefs_.set("crt", "edges", edges == Edges{} ? "" : std::to_string(edges.top) + " " + std::to_string(edges.right) + " " +
                                                               std::to_string(edges.bottom) + " " + std::to_string(edges.left));
        prefs_.save();
    };
    const auto back = [&] {
        crt_.sizing = false;
        crt_.line = static_cast<size_t>(Line::Size);
    };
    switch (action) {
        case kBigUp: crt_.line = (crt_.line + kSizeLines - 1) % kSizeLines; break;
        case kBigDown: crt_.line = (crt_.line + 1) % kSizeLines; break;
        case kBigLeft:
        case kBigRight: {
            const int by = action == kBigLeft ? -1 : 1;
            const auto on = [&](size_t line) { return crt_.line == line ? by : 0; };
            Edges edges = turned_edges(crt_edges(), crt_turn());
            if (change_edges(edges, crt_.fit_w, crt_.fit_h, on(kWidth), on(kHeight), on(kAcross), on(kDown))) {
                keep(turned_edges(edges, -crt_turn()));
            }
            break;
        }
        case kBigPlay:
            if (crt_.line == kSizeReset) {
                keep({});
            } else if (crt_.line == kSizeBack) {
                back();
            }
            break;
        case kBigVersion: back(); break;
        default: break;
    }
}

std::vector<App::BigPictureGame> App::crt_games() const {
    std::vector<BigPictureGame> games = big_picture_games();
    // (a list of names is looked through by its letters, whatever order the Library is in)
    const auto lower = [](std::string text) {
        std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return c < 128 ? static_cast<char>(std::tolower(c)) : static_cast<char>(c); });
        return text;
    };
    std::stable_sort(games.begin(), games.end(),
                     [&](const BigPictureGame& a, const BigPictureGame& b) { return lower(slots_[a.base]->name) < lower(slots_[b.base]->name); });
    return games;
}

// (`round`: past the last is the first; a page stops at the ends)
void App::crt_move(int by, bool round) {
    const std::vector<BigPictureGame> games = crt_games();
    if (games.size() < 2 || by == 0) {
        return;
    }
    const long count = static_cast<long>(games.size());
    const long to = static_cast<long>(big_picture_place(games)) + by;
    big_picture_.id = slots_[games[static_cast<size_t>(round ? (to % count + count) % count : std::clamp(to, 0L, count - 1))].base]->id;
    big_picture_.chosen_at = SDL_GetTicks();
    prefs_.set("big_picture", "game", big_picture_.id);
    prefs_.save();
}

void App::crt_play() {
    const std::vector<BigPictureGame> games = crt_games();
    if (games.empty() || any_running()) {
        return;
    }
    const size_t which = big_picture_version(games[big_picture_place(games)]);
    if (can_play(which)) {
        play(which, {}, true);
    }
}

// The menu's lines, as they are now, and what each is
static std::vector<Line> crt_lines(bool power) {
    std::vector<Line> lines = {Line::Turn, Line::Size, Line::Full};
    if (power) {
        lines.insert(lines.end(), {Line::Restart, Line::Shutdown});
    }
    lines.insert(lines.end(), {Line::Quit, Line::Back});
    return lines;
}

void App::crt_menu_action(int action) {
    if (crt_.sizing) {
        crt_size_action(action);
        return;
    }
    const std::vector<Line> lines = crt_lines(prefs_.get("launcher", "power_menu") == "1");
    const size_t count = lines.size();
    crt_.line = std::min(crt_.line, count - 1);
    const Line line = lines[crt_.line];
    const int armed = crt_.armed;
    crt_.armed = -1;
    const auto turn = [&](int by) {
        prefs_.set("crt", "turn", std::to_string(recomp::turn::Normal(crt_turn() + by)));
        prefs_.save();
    };
    switch (action) {
        case kBigUp: crt_.line = (crt_.line + count - 1) % count; return;
        case kBigDown: crt_.line = (crt_.line + 1) % count; return;
        case kBigLeft:
        case kBigRight:
            if (line == Line::Turn) {
                turn(action == kBigLeft ? -90 : 90);
            }
            return;
        case kBigVersion: crt_.menu = false; return;
        case kBigPlay: break;
        default: return;
    }
    switch (line) {
        case Line::Turn: turn(90); break;
        case Line::Size:
            crt_.sizing = true;
            crt_.line = 0;
            break;
        case Line::Full: close_big_picture(); break;
        case Line::Restart:
        case Line::Shutdown:
            // (a second press does it, as everywhere)
            if (armed != static_cast<int>(crt_.line)) {
                crt_.armed = static_cast<int>(crt_.line);
            } else if (interactive_) {
                startup_error_.clear();
                launcher::power(line == Line::Restart ? launcher::Power::Restart : launcher::Power::Shutdown, startup_error_);
            }
            break;
        case Line::Quit: {
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            SDL_PushEvent(&quit);
            break;
        }
        case Line::Back: crt_.menu = false; break;
    }
}

// (the game a player is in has the buttons: nothing here moves behind it)
void App::crt_action(int action) {
    if (interactive_ && any_running()) {
        return;
    }
    if (crt_.menu) {
        crt_menu_action(action);
        return;
    }
    switch (action) {
        case kBigUp: crt_move(-1, true); break;
        case kBigDown: crt_move(1, true); break;
        case kBigPageUp: crt_move(-crt_.view.rows(), false); break;
        case kBigPageDown: crt_move(crt_.view.rows(), false); break;
        case kBigLeft:
        case kBigRight: big_picture_move(0, action == kBigLeft ? -1 : 1); break;
        case kBigPlay: crt_play(); break;
        case kBigVersion:
            crt_.menu = true;
            crt_.sizing = false;
            crt_.line = 0;
            crt_.armed = -1;
            break;
        default: break;
    }
}

bool App::crt_event(const SDL_Event& event) {
    int action = -1;
    if (event.type == SDL_EVENT_KEY_DOWN) {
        const SDL_Scancode key = event.key.scancode;
        if ((key == SDL_SCANCODE_RETURN && (event.key.mod & SDL_KMOD_ALT)) || key == SDL_SCANCODE_F11) {
            return true;  // (always full screen)
        }
        switch (key) {
            case SDL_SCANCODE_LEFT: action = kBigLeft; break;
            case SDL_SCANCODE_RIGHT: action = kBigRight; break;
            case SDL_SCANCODE_UP: action = kBigUp; break;
            case SDL_SCANCODE_DOWN: action = kBigDown; break;
            case SDL_SCANCODE_PAGEUP: action = kBigPageUp; break;
            case SDL_SCANCODE_PAGEDOWN: action = kBigPageDown; break;
            case SDL_SCANCODE_RETURN:
            case SDL_SCANCODE_KP_ENTER:
            case SDL_SCANCODE_SPACE: action = kBigPlay; break;
            case SDL_SCANCODE_ESCAPE:
            case SDL_SCANCODE_BACKSPACE:
            case SDL_SCANCODE_AC_BACK: action = kBigVersion; break;
            default: action = big_picture_action(key, -1); break;
        }
        if (event.key.repeat && (action == kBigPlay || action == kBigVersion)) {
            return true;
        }
    } else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        switch (event.gbutton.button) {
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
            case SDL_GAMEPAD_BUTTON_DPAD_UP:
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return true;  // (looked at as held, each frame: big_picture_pads)
            case SDL_GAMEPAD_BUTTON_SOUTH:
            case SDL_GAMEPAD_BUTTON_START: action = kBigPlay; break;
            case SDL_GAMEPAD_BUTTON_EAST:
            case SDL_GAMEPAD_BUTTON_BACK:
            case SDL_GAMEPAD_BUTTON_GUIDE: action = kBigVersion; break;
            case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: action = kBigPageUp; break;
            case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: action = kBigPageDown; break;
            default: action = big_picture_action(SDL_SCANCODE_UNKNOWN, event.gbutton.button); break;
        }
        if (action == kBigLeft || action == kBigRight || action == kBigUp || action == kBigDown) {
            return true;  // (held: as the d-pad)
        }
    } else {
        return event.type == SDL_EVENT_KEY_UP || event.type == SDL_EVENT_TEXT_INPUT || event.type == SDL_EVENT_MOUSE_WHEEL;
    }
    crt_action(action);
    return true;
}

// The chosen game's picture: its last screen, its newest screenshot or its title, as Big Picture's; else its cover
const launcher::crt::Picture* App::crt_picture(size_t which) {
    const Uint64 now = SDL_GetTicks();
    if (crt_.picture_for != which || now - crt_.picture_looked > 3000) {
        if (crt_.picture_for != which) {
            crt_.picture = {};
            crt_.picture_file.clear();
        }
        if (interactive_ && now - big_picture_.chosen_at < kPictureAfter) {
            return nullptr;
        }
        crt_.picture_for = which;
        crt_.picture_looked = now;
        double aspect = 1;
        std::filesystem::path file = big_picture_screen_file(which);
        const bool screen = !file.empty();
        if (!screen) {
            file = big_picture_title_file(which);
            aspect = file.empty() ? 1 : title_aspect(file);
        }
        for (size_t one = which; file.empty() && collection_ && one != std::string::npos; one = mod_base(one)) {
            file = shown_cover(*slots_[one]);
        }
        std::error_code error;
        const auto time = file.empty() ? std::filesystem::file_time_type{} : std::filesystem::last_write_time(file, error);
        if (file != crt_.picture_file || time != crt_.picture_time) {
            crt_.picture_file = file;
            crt_.picture_time = time;
            crt_.picture = {};
            SDL_Surface* read = file.empty() ? nullptr : load_screen(file, screen ? slots_[which]->upright_turn : 0);
            SDL_Surface* surface = read ? SDL_ConvertSurface(read, SDL_PIXELFORMAT_RGBA32) : nullptr;
            SDL_DestroySurface(read);
            if (surface) {
                crt_.picture.w = surface->w;
                crt_.picture.h = surface->h;
                crt_.picture.aspect = aspect;
                crt_.picture.serial = ++crt_.serial;
                crt_.picture.pixels.resize(static_cast<size_t>(surface->w) * static_cast<size_t>(surface->h));
                for (int y = 0; y < surface->h; y++) {
                    std::memcpy(crt_.picture.pixels.data() + static_cast<size_t>(y) * static_cast<size_t>(surface->w),
                                static_cast<const Uint8*>(surface->pixels) + static_cast<size_t>(y) * static_cast<size_t>(surface->pitch),
                                static_cast<size_t>(surface->w) * 4);
                }
                SDL_DestroySurface(surface);
            }
        }
    }
    return crt_.picture.pixels.empty() ? nullptr : &crt_.picture;
}

void App::crt_frame() {
    big_picture_pads();
    if (!big_picture_.on) {
        return;  // (left from its menu)
    }
    launcher::crt::Model model;
    model.title = LAUNCHER_GAME_NAME;
    model.single = !collection_;
    model.play = Tr("Play");
    model.menu = Tr("Menu");
    model.page = Tr("Page");
    const std::vector<BigPictureGame> games = crt_games();
    if (games.empty()) {
        const bool checking = std::any_of(slots_.begin(), slots_.end(), [](const auto& one) { return one->checking.load(); });
        model.empty = checking ? Tr("Loading games…") : Tr("No games are set up yet. Choose their files in the full launcher.");
    } else {
        for (const BigPictureGame& game : games) {
            model.names.push_back(collection_ ? big_picture_name(game) : std::string(LAUNCHER_GAME_NAME));
        }
        // (two games of one name once their versions' words are off it: each its own whole one)
        const std::vector<std::string> names = model.names;
        for (size_t i = 0; i < names.size(); i++) {
            if (std::count(names.begin(), names.end(), names[i]) > 1) {
                model.names[i] = slots_[games[i].base]->name;
            }
        }
        model.chosen = big_picture_place(games);
        const BigPictureGame& game = games[model.chosen];
        const size_t which = big_picture_version(game);
        const Slot& one = *slots_[which];
        model.versions = game.versions.size() > 1;
        if (model.versions) {
            model.version = which == game.base ? big_picture_base_label(game) : short_name(which);
            if (const std::string& name = model.version; name.size() > 2 && name.front() == '(' && name.find(')') == name.size() - 1) {
                model.version = name.substr(1, name.size() - 2);  // ("Japan" of "(Japan)")
            }
        }
        if (one.game.running()) {
            model.note = Tr("Playing");
        } else if (!one.play_error.empty()) {
            model.note = Tr(one.play_error);
        } else if (!one.stopped_log.empty()) {
            model.note = Tr("The game stopped with an error.");
        }
        model.picture = crt_picture(which);
    }
    model.edges = launcher::crt::turned_edges(crt_edges(), crt_turn());
    if (crt_.menu && crt_.sizing) {
        const launcher::crt::Edges& e = model.edges;
        const auto number = [](int steps) { return (steps > 0 ? "+" : "") + std::to_string(steps); };
        model.lines = {{Tr("Width"), number(-(e.left + e.right) / 2)},     {Tr("Height"), number(-(e.top + e.bottom) / 2)},
                       {Tr("Left / right"), number((e.left - e.right) / 2)}, {Tr("Up / down"), number((e.top - e.bottom) / 2)},
                       {Tr("Reset"), ""},                                   {Tr("Back"), ""}};
        model.menu_open = model.sizing = true;
        model.line = crt_.line;
    } else if (crt_.menu) {
        const std::vector<Line> lines = crt_lines(prefs_.get("launcher", "power_menu") == "1");
        crt_.line = std::min(crt_.line, lines.size() - 1);
        for (size_t i = 0; i < lines.size(); i++) {
            const bool armed = crt_.armed == static_cast<int>(i);
            switch (lines[i]) {
                case Line::Turn: model.lines.push_back({Tr("Screen"), Tr(recomp::turn::Choices()[static_cast<size_t>(crt_turn() / 90 + 1)])}); break;
                case Line::Size: model.lines.push_back({Tr("Picture size"), ""}); break;
                case Line::Full: model.lines.push_back({Tr("Full launcher"), ""}); break;
                case Line::Restart: model.lines.push_back({Tr(armed ? "Press again: restart" : "Restart"), "", true}); break;
                case Line::Shutdown: model.lines.push_back({Tr(armed ? "Press again: shut down" : "Shut down"), "", true}); break;
                case Line::Quit: model.lines.push_back({Tr("Quit"), "", true}); break;
                case Line::Back: model.lines.push_back({Tr("Back"), ""}); break;
            }
        }
        model.menu_open = true;
        model.line = crt_.line;
    }

    ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImVec2 density = ImGui::GetIO().DisplayFramebufferScale;
    const float sx = std::max(density.x, 0.01f), sy = std::max(density.y, 0.01f);
    const launcher::crt::Fit fit = launcher::crt::fit_screen(static_cast<int>(std::lround(viewport->Size.x * sx)),
                                                             static_cast<int>(std::lround(viewport->Size.y * sy)), crt_turn());
    crt_.fit_w = fit.w;
    crt_.fit_h = fit.h;
    const size_t size = static_cast<size_t>(fit.w) * static_cast<size_t>(fit.h);
    crt_.upright.resize(size);
    crt_.turned.resize(size);
    crt_.view.draw(model, static_cast<double>(SDL_GetTicks() - big_picture_.chosen_at) / 1000, crt_.upright.data(), fit.w, fit.h);
    recomp::turn::TurnPixels(crt_.upright.data(), fit.w, fit.h, fit.turn, crt_.turned.data());
    int tw = 0, th = 0;
    recomp::turn::TurnedSize(fit.turn, fit.w, fit.h, tw, th);
    if (!crt_.texture || crt_.texture_w != tw || crt_.texture_h != th) {
        if (crt_.texture) {
            SDL_DestroyTexture(crt_.texture);
        }
        crt_.texture = SDL_CreateTexture(SDL_GetRenderer(window_), SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, tw, th);
        crt_.texture_w = tw;
        crt_.texture_h = th;
        if (crt_.texture) {
            SDL_SetTextureScaleMode(crt_.texture, SDL_SCALEMODE_NEAREST);
        }
    }
    ImGui::SetMouseCursor(ImGuiMouseCursor_None);
    ImDrawList* list = ImGui::GetBackgroundDrawList(viewport);
    list->AddRectFilled(viewport->Pos, viewport->Pos + viewport->Size, IM_COL32(0, 0, 0, 255));
    if (crt_.texture) {
        SDL_UpdateTexture(crt_.texture, nullptr, crt_.turned.data(), tw * 4);
        const ImVec2 at = viewport->Pos + ImVec2(static_cast<float>(fit.x) / sx, static_cast<float>(fit.y) / sy);
        list->AddImage(ImTextureRef(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(crt_.texture))), at,
                       at + ImVec2(static_cast<float>(fit.width) / sx, static_cast<float>(fit.height) / sy));
    }
    ui::request_frames(2);  // (held directions repeat, and long names scroll)
}
