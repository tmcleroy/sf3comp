// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of recomp-common: https://github.com/tmcleroy/recomp-common
// The Tools tab's card that makes the games' folders (FolderChoice::make_discs: a soundtrack each, say) from a folder of the
// player's discs, all in one go (Collection::disc_scan_argument): which discs are there, which game takes which, what is
// missing, and each game's folder made, one game at a time.
#include "app.h"

#include <algorithm>
#include <fstream>
#include <sstream>

#include "layout.h"
#include "ui.h"

using recomp::i18n::Tr;
using recomp::i18n::TrFormat;
using ui::Font;
using ui::Kind;
using ui::px;

namespace {

constexpr const char* kSection = "discs";  // (launcher.ini: folder, prefer)

std::vector<std::string> lines_of(const std::filesystem::path& file) {
    std::vector<std::string> lines;
    std::ifstream in(file, std::ios::binary);
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (in.eof()) {
            break;  // (a line still being written)
        }
        if (!line.empty()) {
            lines.push_back(line);
        }
    }
    return lines;
}

std::vector<std::string> parts_of(const std::string& line) {
    std::vector<std::string> parts;
    std::stringstream in(line);
    for (std::string part; std::getline(in, part, '\t');) {
        parts.push_back(part);
    }
    return parts;
}

}  // namespace

// The games that take a disc and have their own file, in the sidebar's order, each with its folder's place in `folders`
std::vector<std::pair<size_t, int>> App::disc_games() const {
    std::vector<std::pair<size_t, int>> list;
    for (size_t which : order_) {
        const Slot& one = *slots_[which];
        if (!one.has_program() || one.checking || !one.file.usable()) {
            continue;
        }
        for (size_t n = 0; n < one.about->folders.size(); n++) {
            if (!one.about->folders[n].make_discs.empty()) {
                list.push_back({which, static_cast<int>(n)});
                break;
            }
        }
    }
    return list;
}

// The disc a game's folder would be made from: the system the player prefers first, then the game's own order; nullptr: none there
const launcher::MakeDisc* App::disc_for(const launcher::FolderChoice& folder) const {
    const std::string prefer = prefs_.get(kSection, "prefer");
    const launcher::MakeDisc* best = nullptr;
    for (const launcher::MakeDisc& disc : folder.make_discs) {
        if (!discs_.found.count(disc.name)) {
            continue;
        }
        if (prefer == disc.system) {
            return &disc;
        }
        if (!best) {
            best = &disc;
        }
    }
    return best;
}

void App::set_disc_folder(const std::string& folder) {
    prefs_.set(kSection, "folder", folder);
    prefs_.save();
    disc_scan_start();
}

void App::choose_disc_folder() {
    if (ui::gamepad_in_use()) {  // (the system's folder dialog wants a mouse or a keyboard)
        open_browser(static_cast<size_t>(-1), true);
        browse_discs_ = true;
        return;
    }
    const std::string start = prefs_.get(kSection, "folder");
    SDL_ShowOpenFolderDialog(
        [](void* self, const char* const* files, int) {
            if (files && files[0]) {
                App* app = static_cast<App*>(self);
                std::lock_guard<std::mutex> lock(app->mutex_);
                app->picked_discs_ = files[0];
            }
            wake_window();
        },
        this, window_, start.empty() ? nullptr : start.c_str(), false);
}

// The folder looked in by any one of the games' programs, which know every game's discs
void App::disc_scan_start() {
    Discs& d = discs_;
    const std::string folder = prefs_.get(kSection, "folder");
    if (folder.empty() || d.scan || d.making || !d.waiting.empty()) {
        return;
    }
    d = Discs{};
    const auto games = disc_games();
    if (games.empty()) {
        d.said = Tr("Set up a game first.");
        return;
    }
    const Slot& one = *slots_[games.front().first];
    std::error_code error;
    std::filesystem::create_directories(one.folder / "logs", error);
    d.log = one.folder / "logs" / "discs.log";
    std::filesystem::remove(d.log, error);
    auto scan = std::make_unique<GameProcess>();
    std::string message;
    if (!scan->start(one.program(), {collection_->disc_scan_argument, folder}, one.folder, message, d.log)) {
        d.said = message;
        return;
    }
    d.said = Tr("Looking…");
    d.scan = std::move(scan);
}

void App::disc_make_start() {
    Discs& d = discs_;
    if (d.scan || d.making || !d.waiting.empty()) {
        return;
    }
    d.failed.clear();
    d.made = 0;
    for (const auto& [which, choice] : disc_games()) {
        const Slot& one = *slots_[which];
        const launcher::FolderChoice& folder = one.about->folders[static_cast<size_t>(choice)];
        if (prefs_.get(one.file_section, folder.key).empty() && disc_for(folder)) {  // (one the player has is never replaced)
            d.waiting.push_back({which, choice});
        }
    }
    d.total = static_cast<int>(d.waiting.size());
}

// Each frame: the look's lines read a few times a second, the folder being made waited for, and the next begun
void App::disc_step() {
    Discs& d = discs_;
    std::string picked;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        picked.swap(picked_discs_);
    }
    if (!picked.empty()) {
        set_disc_folder(picked);
    }
    if (d.scan) {
        const bool ended = !d.scan->running();
        const uint64_t now = SDL_GetTicks();
        if (!ended && now - d.looked < 250) {
            return;
        }
        d.looked = now;
        d.found.clear();
        d.bad.clear();
        for (const std::string& line : lines_of(d.log)) {
            const std::vector<std::string> parts = parts_of(line);
            if (parts.size() == 4 && parts[0] == "look") {
                d.said = TrFormat("Looking… {} of {}: {}", {parts[1], parts[2], parts[3]});
            } else if (parts.size() == 3 && parts[0] == "disc") {
                d.found.emplace(parts[1], parts[2]);
            } else if (parts.size() == 3 && parts[0] == "bad") {
                d.bad.push_back(std::filesystem::u8path(parts[1]).filename().u8string() + ": " + parts[2]);
            } else {
                d.last = line;
            }
        }
        if (ended) {
            const int code = d.scan->exit_code();
            d.scan.reset();
            d.scanned = code == 0;
            d.said = code == 0 ? std::string() : d.last.empty() ? std::string(Tr("The folder can't be read.")) : d.last;
        }
        return;
    }
    if (d.making) {
        if (d.making->running()) {
            return;
        }
        Slot& one = *slots_[d.which];
        const launcher::FolderChoice& folder = one.about->folders[static_cast<size_t>(d.choice)];
        const int code = d.making->exit_code();
        d.making.reset();
        if (code == 0) {
            d.made++;
            if (prefs_.get(one.file_section, folder.key).empty()) {  // (not one the player chose meanwhile)
                set_folder_choice(d.which, d.choice, (one.folder / std::filesystem::u8path(folder.make_folder)).u8string());
            }
        } else {
            const std::vector<std::string> lines = lines_of(d.log);
            d.failed[d.which] = lines.empty() ? TrFormat("It could not be made (the game ended with {}).", {std::to_string(code)}) : lines.back();
        }
    }
    while (!d.making && !d.waiting.empty()) {
        const auto [which, choice] = d.waiting.front();
        d.waiting.erase(d.waiting.begin());
        Slot& one = *slots_[which];
        const launcher::FolderChoice& folder = one.about->folders[static_cast<size_t>(choice)];
        const launcher::MakeDisc* disc = disc_for(folder);
        if (!disc || !prefs_.get(one.file_section, folder.key).empty() || (folder_make_.game && folder_make_.which == which)) {
            d.total--;
            continue;
        }
        d.which = which;
        d.choice = choice;
        d.log = one.folder / "logs" / "make.log";
        std::error_code error;
        std::filesystem::create_directories(one.folder / "logs", error);
        std::filesystem::remove(d.log, error);
        std::vector<std::string> arguments = game_arguments(one);
        arguments.insert(arguments.end(), {folder.make_argument, discs_.found.at(disc->name),
                                           (one.folder / std::filesystem::u8path(folder.make_folder)).u8string()});
        auto game = std::make_unique<GameProcess>();
        std::string message;
        if (game->start(one.program(), arguments, one.folder, message, d.log)) {
            d.making = std::move(game);
        } else {
            d.failed[which] = message;
        }
    }
}

void App::discs_card(float width) {
#ifndef __ANDROID__
    if (!collection_->disc_scan_argument) {
        return;
    }
    Discs& d = discs_;
    const ui::Palette& p = ui::palette();
    const std::string folder = prefs_.get(kSection, "folder");
    const auto games = disc_games();
    const bool busy = d.scan || d.making || !d.waiting.empty();
    ui::gap(24);
    ui::text(collection_->disc_title, Font::Semibold, ui::size::kDetail, p.secondary);
    ui::gap(10);
    layout::Card card(width);
    // The folder
    std::string detail = folder.empty() ? std::string(Tr(collection_->disc_detail)) : ui::fit_start(folder, Font::Regular, ui::size::kDetail, width - px(330));
    if (!d.said.empty()) {
        detail += "\n" + d.said;
    }
    layout::row(width, "Disc folder", detail.c_str(), folder.empty() ? 130.0f : 250.0f, 36.0f, [&] {
        if (!folder.empty()) {
            if (ui::button("Scan", Kind::Secondary, 110.0f, !busy)) {
                disc_scan_start();
            }
            ImGui::SameLine(0.0f, px(10));
        }
        if (ui::button("Choose…", Kind::Secondary, 130.0f, !busy)) {
            choose_disc_folder();
        }
    });
    // Which disc, for the games more than one has (every system those games have)
    std::vector<std::string> systems = {""}, labels = {Tr("Best for each game")};
    for (const launcher::CollectionGame& game : collection_->games) {
        for (const launcher::FolderChoice& one : game.description.folders) {
            for (const launcher::MakeDisc& disc : one.make_discs) {
                if (one.make_discs.size() > 1 && std::find(systems.begin(), systems.end(), disc.system) == systems.end()) {
                    systems.push_back(disc.system);
                    labels.push_back(disc.system);
                }
            }
        }
    }
    if (systems.size() > 2) {
        layout::inset_separator(width);
        const auto at = std::find(systems.begin(), systems.end(), prefs_.get(kSection, "prefer"));
        int index = at == systems.end() ? 0 : static_cast<int>(at - systems.begin());
        layout::row(width, "Prefer", "For games with more than one disc.", 210.0f, 36.0f, [&] {
            if (ui::dropdown("##disc-prefer", labels, index, 210.0f)) {
                prefs_.set(kSection, "prefer", systems[static_cast<size_t>(index)]);
                prefs_.save();
            }
        });
    }
    if (d.scanned) {
        int ready = 0, done = 0, missing = 0;
        for (const auto& [which, choice] : games) {
            const Slot& one = *slots_[which];
            const launcher::FolderChoice& its = one.about->folders[static_cast<size_t>(choice)];
            (!prefs_.get(one.file_section, its.key).empty() ? done : disc_for(its) ? ready : missing)++;
        }
        layout::inset_separator(width);
        std::string count = TrFormat("{} ready, {} missing a disc, {} done", {std::to_string(ready), std::to_string(missing), std::to_string(done)});
        const int ended = d.made + static_cast<int>(d.failed.size());
        if (busy) {
            count = TrFormat("{} of {} games", {std::to_string(ended), std::to_string(d.total)});
            if (d.making) {
                count += " · " + slots_[d.which]->name;
            }
        } else {
            if (!d.failed.empty()) {
                count += "\n" + TrFormat("Not made: {}", {std::to_string(d.failed.size())});
            }
            for (const std::string& bad : d.bad) {
                count += "\n" + bad;
            }
        }
        layout::row_more(
            width, "Games", count.c_str(), 270.0f, 36.0f,
            [&] {
                if (ui::button(d.list ? "Hide list" : "Show list", Kind::Secondary, 110.0f)) {
                    d.list = !d.list;
                }
                ImGui::SameLine(0.0f, px(10));
                if (busy) {
                    if (ui::button(d.waiting.empty() ? "Finishing..." : "Stop", Kind::Secondary, 150.0f, !d.waiting.empty())) {
                        d.total -= static_cast<int>(d.waiting.size());
                        d.waiting.clear();  // (the one being made finishes)
                    }
                } else if (ui::button("Extract all", Kind::Primary, 150.0f, ready > 0)) {
                    disc_make_start();
                }
            },
            [&](float text_width) {
                if (busy) {
                    ui::gap(8);
                    ui::progress_bar(ImHashStr("disc-progress"), d.total ? static_cast<float>(ended) / static_cast<float>(d.total) : 0.0f,
                                     text_width / ui::scale(), 6.0f);
                }
            });
        for (const auto& [which, choice] : games) {
            if (!d.list) {
                break;
            }
            const Slot& one = *slots_[which];
            const launcher::FolderChoice& its = one.about->folders[static_cast<size_t>(choice)];
            const launcher::MakeDisc* disc = disc_for(its);
            std::string state;
            if (d.making && d.which == which) {
                state = Tr("Making it…");
            } else if (!prefs_.get(one.file_section, its.key).empty()) {
                state = Tr("Done");
            } else if (const auto why = d.failed.find(which); why != d.failed.end()) {
                state = TrFormat("Not made: {}", {why->second});
            } else if (disc) {
                state = TrFormat("Ready: {}", {disc->system});
            } else {
                for (const launcher::MakeDisc& wanted : its.make_discs) {
                    state += state.empty() ? TrFormat("Missing: {} ({})", {wanted.name, wanted.system})
                                           : "\n" + TrFormat("or {} ({})", {wanted.name, wanted.system});
                }
            }
            layout::inset_separator(width);
            layout::row(width, one.name.c_str(), state.c_str(), 0.0f, 0.0f, [] {});
        }
    }
    card.end();
#else
    (void)width;
#endif
}
