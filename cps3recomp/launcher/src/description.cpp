// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp); its shape is cps2recomp's.
//
// What cps3recomp tells the launcher the recomp ports share (recomp-common/launcher/src/launcher.h): the words for a
// ROM set, the check of the player's (read, checked by checksum and its cipher's keys found, as the game does), what
// the game is started with, the buttons that can be chosen. A game's own launcher is told about that game through
// LAUNCHER_* definitions (from games/<id>/game.cfg); the collection's (LAUNCHER_COLLECTION) about every game, from
// the table games.h that tools/gamecfg.py --collection writes from them all.

#include "archive.h"
#include "launcher.h"
#include "../../../assets/icon/icon_png.h"

#include "../../machine/romset.h"
#include "../../port/bindings.h"
#include "../../port/dreamcast.h"
#include "../../port/netplay.h"
#include "../../port/own_shader.h"
#include "../../port/replay_head.h"

#include <algorithm>
#include <chrono>
#include <map>
#include <deque>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

namespace {

// A game, as its game.cfg tells it (the collection's table, games.h, has them in this order: tools/gamecfg.py,
// COLLECTION_KEYS)
struct GameInfo {
    const char *id, *name, *rom_set, *rom_parent, *rom_name;
    // The set's files (machine/romset.h): the cartridge's program ROM, the SIMMs, and whether the SIMMs' program is
    // read through the cipher ("0": not)
    const char *bios, *simm1, *simm2, *simm3, *simm4, *simm5, *simm6, *program_enciphered;
    // What a launcher of the game's own says of the other sets it uses beside its own (game.cfg's
    // launcher_extra_sets: a game whose stages come from other games' sets, say; empty: none)
    const char *extra_sets_words;
    // Other games whose sets it can use beside its own (game.cfg's guests: their ids; empty: none). In a collection,
    // the set chosen for each is given to it (--guest ID=PATH); else the game looks for it beside its own. None is
    // needed to play.
    const char *guests;
    // Features whose switch is on the first page, under "Full screen" (game.cfg's `display`): name|Title|What it
    // says, with || between two of them (the game leaves these out of the list it gives for the Features page:
    // runtime/game.h, kFeatureFirstPage)
    const char *display;
    // The game's name on the collection launcher's pages, when it is not `name` (game.cfg's launcher_name; empty:
    // `name`). Its folder stays `name`'s: a player's settings and saves from before are still its own.
    const char *launcher_name;
    // The game's covers for the Library (Pictures > Cover): flyers' file names in libretro's MAME thumbnails, at the
    // collection's covers_url (game.cfg's cover lines, || between them; empty: none, the title screen instead)
    const char *cover;
    // The Library's Genre filter and its sorts by date (game.cfg's genre, and released: the board's own year,
    // YYYY[-MM[-DD]]; empty: not known)
    const char *genre, *released;
    // The game it is another version of (game.cfg's version_of: another revision of its program; empty: none): in that game's
    // tile, in its Version list. Or the game it is a mod of (mod_of: a community change of its set), with the mod's maker and
    // page (mod_author, mod_url), listed under that game's tile in the same way. One or the other (launcher::CollectionGame)
    const char *version_of, *mod_of, *mod_author, *mod_url;
};

// (the words made for each game, kept for as long as the launcher runs: the descriptions point into them)
const char* keep(std::string text) {
    static std::deque<std::string> kept;
    kept.push_back(std::move(text));
    return kept.back().c_str();
}

#ifdef LAUNCHER_COLLECTION
const GameInfo* game_of_id(const std::string& id);
// The ids in a list of them (game.cfg's guests)
std::vector<std::string> ids_in(const char* list) {
    std::vector<std::string> ids;
    std::string id;
    for (const char* p = list ? list : "";; p++) {
        if (*p == ' ' || *p == '\0') {
            if (!id.empty()) {
                ids.push_back(id);
            }
            id.clear();
            if (!*p) {
                break;
            }
        } else {
            id += *p;
        }
    }
    return ids;
}
#endif

struct FeatureSwitch {
    std::string name, title, detail;
};
std::vector<FeatureSwitch> feature_switches(const std::string& all) {
    std::vector<FeatureSwitch> list;
    for (size_t at = 0; at < all.size();) {
        const size_t end = std::min(all.find("||", at), all.size());
        const std::string one = all.substr(at, end - at);
        const size_t first = one.find('|'), second = first == std::string::npos ? first : one.find('|', first + 1);
        auto trim = [](std::string text) {
            text.erase(0, text.find_first_not_of(' '));
            text.erase(text.find_last_not_of(' ') + 1);
            return text;
        };
        if (second != std::string::npos && !trim(one.substr(0, first)).empty()) {
            list.push_back({trim(one.substr(0, first)), trim(one.substr(first + 1, second - first - 1)), trim(one.substr(second + 1))});
        }
        at = end + 2;
    }
    return list;
}

cps3recomp::RomList rom_list(const GameInfo& game) {
    cps3recomp::RomList list;
    list.set = game.rom_set;
    list.parent = game.rom_parent;
    list.bios = cps3recomp::ParseRomFiles(game.bios);
    const char* simms[7] = {"", game.simm1, game.simm2, game.simm3, game.simm4, game.simm5, game.simm6};
    for (int s = 1; s <= 6; s++) {
        list.simm[s] = cps3recomp::ParseRomFiles(simms[s]);
    }
    list.programEnciphered = std::string(game.program_enciphered) != "0";
    return list;
}

// A ROM set: its zip (with its parent's zip beside it, if the files are kept split) or a folder of its files.
// Every file is checked against the checksums the port was made from, and the program's cipher is worked out, as
// the game itself does when it starts. The launcher only ever reads it: never copies, moves or changes it.
launcher::FileCheck check_rom_set(const GameInfo& game, const std::string& path) {
    launcher::FileCheck check;
    std::error_code error;
    if (path.empty() || !std::filesystem::exists(path, error)) {
        check.message = "It isn't there any more.";
        return check;
    }
    cps3recomp::RomSet set;
    std::string message;
    if (cps3recomp::LoadRomSet(path, rom_list(game), set, message)) {
        check.result = launcher::FileCheck::Result::Good;
        check.message = game.rom_name;
    } else {
        check.message = "Not usable: " + message + ". This port needs the set " + game.rom_set + " (" + game.rom_name +
                        "). Other versions of the game will not work.";
    }
    return check;
}

// Where in a folder of ROM sets this game's may be: its .zip or .7z or a folder of its files, by the set's name (and its
// parent's)
std::vector<std::filesystem::path> rom_set_candidates(const GameInfo& game, const std::filesystem::path& folder) {
    std::vector<std::filesystem::path> list;
    for (const std::string name : {game.rom_set, game.rom_parent}) {
        if (!name.empty()) {
            for (const std::string& at : recomp::ArchivePaths(port::DiscPathText(folder), name)) {
                list.push_back(std::filesystem::u8path(at));
            }
            list.push_back(folder / name);
        }
    }
    return list;
}

// A set in a "rom" folder beside the launcher or above it (an unpacked release with the sets put in rom/, or a build
// inside the source tree): the set's zip or a folder of its files there, or rom/ itself
std::string rom_set_nearby(const GameInfo& game, const std::filesystem::path& program_folder) {
    std::filesystem::path folder = program_folder;
    std::error_code error;
    for (int up = 0; up < 8 && !folder.empty(); up++, folder = folder.parent_path()) {
        const std::filesystem::path rom = folder / "rom";
        if (std::filesystem::is_directory(rom, error)) {
            std::vector<std::filesystem::path> tries = rom_set_candidates(game, rom);
            tries.push_back(rom);
            for (const std::filesystem::path& one : tries) {
                if (std::filesystem::exists(one, error) && check_rom_set(game, one.u8string()).usable()) {
                    return one.u8string();
                }
            }
        }
        if (folder == folder.parent_path()) {
            break;
        }
    }
    return {};
}

// What a launcher is told about one game
launcher::Description describe_game(const GameInfo& game) {
    launcher::Description d;
    d.original = "in the arcade";
    d.file_heading = "ROM SET";
#ifdef __ANDROID__
    // (Android: the set is copied into the app's folder; the screen's controls have a Menu button, and Back opens it)
    std::string intro = std::string("Choose your own copy of the game: the arcade ROM set ") + game.rom_set + " (" + game.rom_name +
                        "). Only this version works. It is copied into the app's folder.";
#else
    std::string intro = std::string("Choose your own copy of the game: the arcade ROM set ") + game.rom_set + " (" + game.rom_name +
                        "). Only this version works. It stays where it is: the launcher only reads it.";
#endif
#ifdef LAUNCHER_COLLECTION
    // (a game that uses other games' sets: the ones chosen on those games' pages are given to it)
    {
        std::string others;
        const std::vector<std::string> ids = ids_in(game.guests);
        for (size_t n = 0; n < ids.size(); n++) {
            if (const GameInfo* other = game_of_id(ids[n])) {
                others += std::string(others.empty() ? "" : n + 1 == ids.size() ? " or " : ", ") + other->name + "'s (" + other->rom_set + ")";
            }
        }
        if (!others.empty()) {
            intro += "\n\nWith " + others + " ROM set chosen on its own page too (or beside this one), it can show that game's stages: the "
                     "menu's Stage.";
        }
    }
#else
    intro += game.extra_sets_words;
#endif
#ifdef __ANDROID__
    intro += "\n\nWhile playing, Back or the screen's Menu button, or Guide (or Start and Select together) on a gamepad, "
             "opens the in-game menu: save states, speed, and every feature.";
    d.file_intro = keep(intro);
    d.file_empty = keep(std::string("None chosen. Choose ") + game.rom_set + " (.zip or .7z).");
#else
    intro += "\n\nWhile playing, Esc or F1 on the keyboard, or Guide (or Start and Select together) on a gamepad, opens the "
             "in-game menu: save states, speed, and every feature.";
    d.file_intro = keep(intro);
    d.file_empty = keep(std::string("None chosen. Drop ") + game.rom_set + " (.zip or .7z) or its folder here, or choose the file.");
#endif
    d.file_not_set_up = "The game isn't set up yet. Open the launcher (without --play) once to choose your ROM set.";
    d.file_filter = {"ROM set (zip or 7z)", "zip;7z"};
    d.file_key = "rom";
    d.check = [game](const std::string& path) { return check_rom_set(game, path); };
    // (the custom soundtrack's "Dreamcast arranged", its fourth choice (a game with Game::dreamcastMusic: port/main.cpp),
    // only with the Dreamcast's music there: copied already into the game's folder (its soundtrack.ini is written once
    // every file is: Port::DreamcastFolder), or a disc image beside the ROM set or in the game's folder, where the game
    // looks for one (Port::DreamcastThere). Asked while drawing: looked again every two seconds at most)
    d.choice_shown = [](const std::string& feature, int choice, const std::string& file, const std::filesystem::path& folder) {
        if (feature != "custom_soundtrack" || choice != 3) {
            return true;
        }
        struct Seen {
            std::chrono::steady_clock::time_point at;
            bool there = false;
        };
        static std::map<std::string, Seen> seen;
        const std::string key = file + "|" + folder.string();
        const auto now = std::chrono::steady_clock::now();
        const auto known = seen.find(key);
        if (known != seen.end() && now - known->second.at < std::chrono::seconds(2)) {
            return known->second.there;
        }
        std::error_code error;
        const bool there = std::filesystem::is_regular_file(folder / "dreamcast" / "soundtrack.ini", error) ||
                           (!file.empty() && port::DiscImageIn(port::FolderOfRomPath(file))) ||
                           port::DiscImageIn(port::DiscPathText(folder));
        seen[key] = {now, there};
        return there;
    };
    d.check_on_thread = true; // (reading 80 MB and finding the cipher's keys takes a moment)
    d.find_nearby = [game](const std::filesystem::path& folder) { return rom_set_nearby(game, folder); };
    d.candidates = [game](const std::filesystem::path& folder) { return rom_set_candidates(game, folder); };
#ifdef __ANDROID__
    // (Android: no first-page switches. Full screen is all a phone has, and the features game.cfg puts beside it are
    // on the Features page there, the game's settings.ini keeping them: runtime/game.h, kFeatureFirstPage)
    const std::vector<FeatureSwitch> switches;
#else
    const std::vector<FeatureSwitch> switches = feature_switches(game.display);
#endif
    const std::string guests = game.guests ? game.guests : "";
    d.arguments = [switches, guests](const launcher::Launch& launch) {
        std::vector<std::string> args = {"--rom", launch.file, "--eeprom", (launch.folder / "saves" / "eeprom.bin").string(),
                                         "--settings", (launch.folder / "settings.ini").string()};
#ifdef LAUNCHER_COLLECTION
        for (const std::string& id : ids_in(guests.c_str())) {
            const std::string file = launch.file_of && game_of_id(id) ? launch.file_of(id.c_str()) : "";
            if (!file.empty()) {
                args.push_back("--guest");
                args.push_back(id + "=" + file);
            }
        }
#else
        (void)guests;
#endif
        if (launch.on("fullscreen")) {
            args.push_back("--fullscreen");
        }
        // (each first-page feature on or off as its switch is: said every time, so that the switch decides)
        std::string features;
        for (const FeatureSwitch& one : switches) {
            features += (features.empty() ? "" : ",") + std::string(launch.on(one.name.c_str()) ? "" : "-") + one.name;
        }
        if (!features.empty()) {
            args.push_back("--features");
            args.push_back(features);
        }
        return args;
    };
    d.saves_folder = true;
    // (the custom soundtrack's files: port/soundtrack.h)
    d.folders = {{"soundtrack", "Custom soundtrack",
                  "Your own music, played in place of the board's music while the Custom soundtrack feature is on: a folder of music "
                  "plays as a playlist, or files named as the songs.txt the game writes there replace those songs. None chosen: the "
                  "soundtrack folder in the game's own folder.",
                  "--soundtrack"}};
    d.online = {"--host", "--join", 7845, true,
                "Two players, each on their own machine with the game, anywhere: one hosts and gives the other the code their game "
                "shows; the other joins with it. Each presses Start to come in. The match has the host's settings and the "
                "features that change play."};
    d.online.lobby = keep(std::string(port::Netplay::kService) + "/v1/lobby/" + game.id + "?protocol=" + std::to_string(port::Netplay::kLobbyProtocol));
    d.online.list_argument = "--net-list";
    d.online.name_argument = "--net-name";
    d.online.arcade_argument = "--net-arcade";
    d.online.delay_argument = "--net-delay";
    d.online.delay_default = port::Netplay::kDefaultDelay;
    d.online.invite_argument = "--net-invite";
    d.online.invite_name_argument = "--net-invite-name";
#ifndef LAUNCHER_COLLECTION
    // (the waiting room: the players whose Online page is open, to invite to a match; a collection's is its own)
    static const std::string room = std::string(port::Netplay::kService) + "/v1/room";
    d.online.room = room.c_str();
    d.online.room_protocol = port::Netplay::kLobbyProtocol;
    d.online.game = game.id;
    d.online_page = true; // (hosting, joining, the lobby and the waiting room on a page of their own, after Game)
#endif
#ifndef __ANDROID__
#ifdef LAUNCHER_COLLECTION
    constexpr bool kOneForAll = true;  // (a collection's Full screen is one for every game: Toggle::global)
#else
    constexpr bool kOneForAll = false;  // (a one-game app keeps it where it always had it)
#endif
    d.display = {{"fullscreen", "Full screen", "F11 switches while playing.", false, nullptr, kOneForAll}};  // (a window unless asked)
#endif
    for (const FeatureSwitch& one : switches) {
        d.display.push_back({keep(one.name), keep(one.title), keep(one.detail), false, nullptr});
    }
    d.bindings = port::MakeBoundTable(2, "", false).table;
    // (the Shader's Your own: the player's presets, in the shaders folder every game shares, beside launcher.ini; the
    // Features page's Your own preset and Shaders folder rows under the Shader. port/own_shader.h)
    d.own_shaders = {"display_shader", port::kYourOwnShaderChoice};
    d.controls_heading = "WHILE PLAYING";
    d.controls = {{"Keys", "Esc, F1, a gamepad's Guide, or Start and Select together: the in-game menu (save states, coin, quit; Menu "
                           "button, above: which gamepad buttons)   "
                           "P / O: stop, one frame on   - / =: speed   F3: reset the game (online: for both players)   F5 / F9: save and load a state   F6 / F7: slot   F2: operator's "
                           "test switch   F11: full screen. On a gamepad: right stick's click stops the game and starts it again, left "
                           "trigger goes on a frame while it is stopped. (A key or button given to the game above does only that.)"}};
    // (the launcher shows only what is set before a game starts: port/main.cpp's LauncherFeatureList marks them;
    // everything else is the in-game menu's)
    d.launcher_features_only = true;
    d.icon_png = kIconPng; // (assets/icon: the window's, and beside the name in the top bar)
    d.icon_png_size = kIconPngSize;
    d.board_category = "Board"; // (the board's own settings: a card on each game's page, not the in-game menu's)
    d.features_name = "Settings";
    d.layout = launcher::Description::Layout::Tabs;
    return d;
}

}  // namespace

#ifdef LAUNCHER_COLLECTION

#include "games.h"

namespace {
// The collection's game of this id
const GameInfo* game_of_id(const std::string& id) {
    for (const GameInfo& game : kGames) {
        if (id == game.id) {
            return &game;
        }
    }
    return nullptr;
}

// The matches a game kept (port/replay.h), for the Tools tab: a game's id, this version and the file's head are all
// there is to tell by here (the state's version is the game program's own, port/main.cpp, and not in this launcher)
std::vector<launcher::SavedReplay> KeptReplays(const std::filesystem::path& saves) {
    std::vector<launcher::SavedReplay> list;
    std::error_code error;
    for (std::filesystem::directory_iterator it(saves / "replays", error), end; !error && it != end; it.increment(error)) {
        if (it->path().extension() != port::kReplayExtension) {
            continue;
        }
        std::ifstream in(it->path(), std::ios::binary);
        std::vector<uint8_t> bytes(port::kReplayHeadMost);
        in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        bytes.resize(static_cast<size_t>(in.gcount()));
        port::ReplayIn from(bytes);
        port::ReplayHead head;
        std::string why;
        if (!port::ReadReplayHead(from, head, why)) {
            continue;
        }
        launcher::SavedReplay one;
        one.path = it->path();
        one.when = head.when;
        one.playable = game_of_id(head.game) != nullptr && head.version == LAUNCHER_VERSION;
        one.detail = port::ReplayTitle(head.when, head.frames, head.label);
        if (!one.playable) {
            one.detail += "\nKept by version " + head.version + ": only the version that kept a match can play it again.";
        }
        list.push_back(std::move(one));
    }
    return list;
}
}  // namespace

const launcher::Collection& launcher::describe_collection() {
    static const Collection about = [] {
        Collection c;
        c.subtitle = LAUNCHER_COLLECTION_SUBTITLE;
        // (a set's name for the words below: the first game's, the one the collection is led by)
        static const std::string example = kGames[0].rom_set;
#ifdef __ANDROID__
        // (Android: the sets are chosen with the system's picker and copied into the app's folder: recomp-common's
        // launcher, App::choose_folder)
        c.intro = "Each game needs your own copy of it: its arcade ROM set. Add the sets from your phone or a drive: they are copied "
                  "into the app's folder.\n\n"
                  "While playing, Back or the screen's Menu button, or Guide (or Start and Select together) on a gamepad, "
                  "opens the in-game menu.";
        c.find_title = "Add your sets";
        static const std::string detail = "Choose the ROM sets, as many as you like at once, by the set's name (" + example + ".zip or " + example +
                                          ".7z, say). Each goes to its game.";
        c.find_detail = detail.c_str();
#else
        c.intro = "Each game needs your own copy of it: its arcade ROM set. Show the launcher the folder you keep them in, or drop a set "
                  "(or the folder) on this window. The sets stay where they are: the launcher only reads them.\n\n"
                  "While playing, Esc or F1 on the keyboard, or Guide (or Start and Select together) on a gamepad, "
                  "opens the in-game menu.";
        c.find_title = "Look in a folder";
        static const std::string detail = "Finds each game's ROM set in a folder of them, and in the folders inside it, by the set's name (" + example +
                                          ".zip or .7z, say).";
        c.find_detail = detail.c_str();
#endif
        for (const GameInfo& game : kGames) {
            // (each game's folder is named by its name, as its own launcher's was: what a player had before the
            // collection, its settings, saves and the ROM set chosen, is still its own)
            c.games.push_back({game.id, *game.launcher_name ? game.launcher_name : game.name, game.id, "", describe_game(game), nullptr, game.name});
            // (the Library's Genre filter and its sorts by date: the boards' own years, game.cfg's genre and released)
            c.games.back().genre = *game.genre ? game.genre : nullptr;
            c.games.back().cover_name = *game.cover ? game.cover : nullptr;
            c.games.back().released = *game.released ? game.released : nullptr;
            c.games.back().version_of = *game.version_of ? game.version_of : nullptr;
            c.games.back().mod_of = *game.mod_of ? game.mod_of : nullptr;
            c.games.back().mod_author = *game.mod_author ? game.mod_author : nullptr;
            c.games.back().mod_url = *game.mod_url ? game.mod_url : nullptr;
        }
        // (the Library's link above its filters: the source)
        c.repo_url = "https://github.com/tmcleroy/sf3comp";
        c.repo_title = "Source on GitHub";
        // (the Library's covers, Pictures > Cover: each game's arcade flyers, downloaded by the player's launcher from
        // the libretro project's thumbnails the first time; none is in this repository or its releases)
        c.covers_url = "https://raw.githubusercontent.com/libretro-thumbnails/MAME/master/Named_Boxarts/";
        c.covers_from = "the libretro project's arcade flyers";
        // (the keys and buttons every game shares: the three have the same six buttons)
        c.bindings = port::MakeBoundTable(2, "", true).table;
        // (online play's lobby, every game's: Netplay::kService, kLobbyProtocol, so this collection's own)
        static const std::string lobby = std::string(port::Netplay::kService) + "/v1/lobby?protocol=" + std::to_string(port::Netplay::kLobbyProtocol);
        c.lobby = lobby.c_str();
        static const std::string lookup = std::string(port::Netplay::kService) + "/v1/code/";
        c.code_lookup = lookup.c_str();
        // (the waiting room: the players whose Online page is open, to invite to a match)
        static const std::string room = std::string(port::Netplay::kService) + "/v1/room";
        c.room = room.c_str();
        c.room_protocol = port::Netplay::kLobbyProtocol;
        c.file_name = "ROM set";
#ifndef __ANDROID__
        c.title_picture = "side-art/title.png"; // (made by Make side art, below: the Library's pictures may be the titles)
#endif
        // (the scene diorama, tools/diorama/diorama.html, cps2recomp's: shipped beside the games, opened in the browser; a
        // row only where the file is, recomp-common's Collection::tools)
        c.tools = {{"Scene diorama",
                    "Opens the scenes you save in the games (Game > Scene export) in your browser as 3D cut-outs, to turn, pull apart "
                    "and photograph.",
                    "Open diorama", "diorama.html"},
                   // (side art, every game's at once: port/side_art.h; each game run unseen, --make-side-art-here)
                   {"Side art",
                    "Makes every game's side art (its title, fighters and the like, for Display > Side art and Export pictures) from "
                    "your ROM sets now, two games at a time, instead of the first time each is played. A game whose pictures are "
                    "made already is passed over. The titles can be the Library's pictures too: Filter & Sort > Pictures > Title "
                    "screen.",
                    "Make side art", nullptr, {"--make-side-art-here"}, 2, 2}};
        // (the Tools tab's lists, every game's: the saved scenes, each opened in the diorama, and the matches kept, played again
        // by --replay. No video export: the games' --record-video is a window's recording, not an unseen export with progress)
        c.scene_viewer = "diorama.html";
        c.scenes_hint = "Save one in a game: the in-game menu's Capture tab has Save scene and Record clip. They open in "
                        "your browser as 3D cut-outs, to turn, pull apart and photograph.";
        c.replays = KeptReplays;
        c.replay_argument = "--replay";
        c.replays_hint = "Turn on Keep my matches (the in-game menu's Replays page) and play a match: it's kept when it's over.";
        c.online_features = "Online"; // (the ping and the input delay on the screen: port/main.cpp)
        c.online_host_features = "online_first_to"; // (the set's format, under Host: Netplay::BeginSet)
        c.online_intro = "Play someone on another machine: join a match a player is hosting, or host one in any of your games for others to "
                         "join, or invite someone from the waiting room. No code is needed for a match in the list.";
        // (where the players talk: the README's Discord link, at the top of the Online page)
        c.community_url = "https://discord.gg/cyVJBEgvbE";
        c.community_title = "Join us on Discord";
        c.community_detail = "Find players for a match, tell us what to fix or add, and hear about new versions first.";
        c.community_button = "Open Discord";
        return c;
    }();
    return about;
}

#else

// (a game whose sources use other sets beside its own says so: game.cfg's launcher_extra_sets)
#ifndef LAUNCHER_EXTRA_SETS_WORDS
#define LAUNCHER_EXTRA_SETS_WORDS ""
#endif
#ifndef LAUNCHER_DISPLAY_SWITCHES
#define LAUNCHER_DISPLAY_SWITCHES ""
#endif

const launcher::Description& launcher::describe() {
    static const Description about = describe_game({LAUNCHER_GAME_EXE, LAUNCHER_GAME_NAME, LAUNCHER_ROM_SET, LAUNCHER_ROM_PARENT, LAUNCHER_ROM_NAME,
                                                    LAUNCHER_ROM_BIOS, LAUNCHER_ROM_SIMM1, LAUNCHER_ROM_SIMM2, LAUNCHER_ROM_SIMM3, LAUNCHER_ROM_SIMM4,
                                                    LAUNCHER_ROM_SIMM5, LAUNCHER_ROM_SIMM6, LAUNCHER_PROGRAM_ENCIPHERED, LAUNCHER_EXTRA_SETS_WORDS, "",
                                                    LAUNCHER_DISPLAY_SWITCHES, ""});
    return about;
}

#endif
