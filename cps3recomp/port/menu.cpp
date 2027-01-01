// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp); from cps2recomp.
//
// The in-game menu (menu.h): the shared menu told what a CPS-2 game's is made of.
#include "menu.h"

#include <cstring>

#include "../recomp-common/menu_layout.h"
#include "../recomp-common/icon.h"
#include "../../assets/icon/icon_png.h"
#include "../recomp-common/menu_sdl.h"
#include "../recomp-common/settings.h"
#include "../runtime/system.h"
#include "../runtime/game.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <iterator>
#include <memory>
#include <string>

namespace port {

namespace {
    // What the in-game menu leaves out, to keep it to what a player changes while playing (as cps2recomp's, the user's
    // playtest 2026-11-29): the settings that are set once, on the launcher (port/main.cpp's kInLauncher lists them so it
    // shows them), and the online match's own (its menu, Port::OpenOnlineMenu, has those).
    bool InGameMenu(const cps3recomp::Feature &feature) {
        const std::string name = feature.name, category = feature.category;
        if (category == recomp::layout::kBoard || category == "Arcade monitor") {
            return false; // (the board's operator settings: the launcher's Board card; the CRT: its Settings)
        }
        if (category == "Online") {
            return name == "online_first_to" || name == "online_side"; // (beside Host a match; the rest: the launcher and the match's menu)
        }
        for (const char *one : {"socd", "arcade_timing", "skip_intro", "export_svg", "window_size", "display_vsync", "display_borderless",
                                "video_size", "video_replay", "scene_clip_length", "stages_preload", "match_replays", "touch_movement", "training_mode"}) {
            if (name == one) {
                return false;
            }
        }
        return true;
    }
    // A best score (Survival's, Ring out's): shown, never set in the menu; only beating it changes it
    bool ReadOnly(const char *name) {
        const size_t n = strlen(name);
        return n > 5 && !strcmp(name + n - 5, "_best");
    }
    // The order a tab's rows come in: those most often changed first (the rest after them, as the game lists them)
    int MenuRank(const char *name) {
        static const char *const kOrder[] = {
            "free_play", "run_ahead", "early_frame", "one_frame_less", "rewind", "rewind_countdown", "practice_point", "rapid_fire", "play_as_gill",       // Game
            "display_shader", "display_shape", "display_scaling", "widescreen", "widescreen_walls", "zoom",
            "display_bezel", "input_lag", "fps_counter", "frame_time_graph", "overlay_text",                                                                         // Display
            "custom_soundtrack", "custom_soundtrack_volume", "fight_music", "mono_sound",                                                                   // Sound
            "hit_boxes", "frame_data", "frame_meter", "input_display", "damage_readout", "health_refill", "gauge_refill",
            "parry_readout", "stun_readout", "red_parry_drill", "hit_confirm_drill", "restart_at", "frame_log",                                                                         // Training
        };
        for (size_t i = 0; i < std::size(kOrder); i++) {
            if (!strcmp(name, kOrder[i])) {
                return static_cast<int>(i);
            }
        }
        return static_cast<int>(std::size(kOrder));
    }

    // The page under Display for the bezels and Side art
    constexpr const char *kBezelsPage = "Bezels and side art";
    // The first page's own rows
    enum { kCoin = 1, kStart2, kTest, kLeave };
    // The save states' slots (the Slot row, F6 / F7: 1 to 99, around; slots 1-9 the same files as before, Port::StatePath)
    constexpr int kSlots = 99;
} // namespace

void Menu::OpenOnline(Online online, bool keep) {
    m_menu.Close();
    recomp::MenuConfig config;
    // The tabbed menu, as the game's own (its CRT look: drawn on the game's own picture, at the board's size): the command
    // row (Back, Mute, leaving the match, Resume), then a tab for the match (its modes, this player's own picks)
    config.bar = {{recomp::MenuRow::Mute}, {recomp::MenuRow::Action, kLeave, online.leave, online.leaveDescription}};
    config.groups = {{{recomp::MenuRow::Page, 0, kOnlinePage}}, {{recomp::MenuRow::Resume}}}; // (not shown when tabbed)
    config.pages.push_back({kOnlinePage, "", "The match's modes and your own picks for them.", false});
    config.tabs.push_back({"Match", {kOnlinePage}});
    config.features = std::move(online.features);
    config.commands = std::move(online.commands);
    config.value = std::move(online.value);
    config.setValue = std::move(online.setValue);
    config.muted = [this] { return muted; };
    config.setMuted = [this](bool to) { muted = to; };
    config.confirmName = "Enter or A";
    config.closeName = "Esc";
    config.tabsName = recomp::sdl::kTabsName;
    config.backName = recomp::sdl::kBackName;
    if (keep && m_online && m_onlineMenu.IsOpen()) {
        m_onlineMenu.Configure(std::move(config));
        return;
    }
    m_onlineMenu = recomp::Menu();
    m_onlineMenu.SetCompact(m_menu.Compact()); // (the CRT look on a CRT or where chosen: drawn on the game's own picture then)
    m_onlineMenu.Configure(std::move(config));
    m_onlineMenu.Open();
    m_online = true;
}

void Menu::Open(bool withStates) {
    m_online = false;
    m_onlineMenu.Close();
    if (onOpen) {
        onOpen();
    }
    Configure(withStates);
    m_menu.Open();
    if (!m_waiting.empty()) {
        m_menu.Note(m_waiting);
        m_waiting.clear();
    }
}

void Menu::Configure(bool withStates) {
    m_withStates = withStates;
    const cps3recomp::Game &game = cps3recomp::TheGame();
    recomp::MenuConfig config;
    // The standard layout (recomp-common/menu_layout.h, cps2recomp's), as tabs: the command row (Back, Save state, Load
    // state, Slot, Reset game, Quit game, Resume) and the tabs Game, Display, Sound, Online, Training, Modes, Stage, Cheats
    // and Capture. Under Game: the speed, Mute, the Board page and the board's own rows.
    // (the game's pages first, so that their words are what the rows say: Standard keeps them and places the pages)
    std::vector<std::string> modes;
    for (const cps3recomp::Page &page : game.pages) {
        // (such pages are ways of running the game: their rows do not count features that are on)
        config.pages.push_back({page.name, page.parent, page.description, false});
        const std::string name = page.name;
        if (page.top && !*page.parent && name != recomp::layout::kStage && name != recomp::layout::kModes) {
            modes.push_back(name); // (another of the game's ways to play: beside Alternative modes)
        }
    }
    recomp::layout::Rows rows;
    if (replaysPage) {
        rows.heads.push_back("Replays");
        config.pages.push_back({"Replays", "", "Your matches, kept as you play them, to watch again and to play on from.", false});
    }
    rows.heads.push_back(recomp::layout::kStage);
    rows.modes = std::move(modes);
    rows.states = withStates;
    config.pages.push_back({"Arcade monitor", recomp::layout::kDisplay, "A CRT at the board's own resolution: set on the launcher."});
    // (what fills the window beside the picture, a page of its own under Display: the features keep their names and their
    // Display category in the settings; only the menu's page for them is this one)
    config.pages.push_back({kBezelsPage, recomp::layout::kDisplay, "What fills the window beside the picture: bezels, the game's own pictures, or a blur of the game.", false});
    // (the shader's own settings, a page under Display; with no shader it has no rows, and is not there)
    config.pages.push_back({recomp::shaders::kParametersPage, recomp::layout::kDisplay, recomp::shaders::kParametersPageSharedDescription, false});
    rows.actions = {
        {recomp::MenuRow::Action, kCoin, recomp::layout::kInsertCoin, "Puts a coin in the first slot."},
        {recomp::MenuRow::Action, kStart2, recomp::layout::kPlayer2Joins,
         "Presses player 2's Start: with a coin in (or free play), a second player to practise against."},
        {recomp::MenuRow::Action, kTest, recomp::layout::kTestMenu,
         "The game's own operator menu (the board's test switch, F2): its settings, such as difficulty and rounds. "
         "Its Exit row goes back."},
    };
    rows.resetOptionsDescription = "Puts every option back as it first was (the launcher's Enhanced preset), and the speed to full. The "
                                   "game's own settings (its Test menu) and the controls stay as they are.";
    rows.resetDescription = "Starts the board again, as if switched off and on.";
    recomp::layout::Tabbed(config, rows);
    // (the menu's rows are the game's features the in-game menu keeps, InGameMenu, most often changed first, MenuRank, the
    // port's own row under one of them, extraRow; `of` maps a row back to the game's feature, SIZE_MAX for the extra one)
    ExtraRow extra = extraRow ? extraRow() : ExtraRow{};
    const size_t base = config.features.size();
    auto of = std::make_shared<std::vector<size_t>>();
    for (size_t i = 0; i < game.features.size(); i++) {
        if (InGameMenu(game.features[i])) {
            of->push_back(i);
        }
    }
    std::stable_sort(of->begin(), of->end(), [&game](size_t a, size_t b) { return MenuRank(game.features[a].name) < MenuRank(game.features[b].name); });
    size_t extraAt = SIZE_MAX;
    for (size_t at = 0; at < of->size() && !extra.after.empty(); at++) {
        if (extra.after == game.features[(*of)[at]].name) {
            of->insert(of->begin() + static_cast<std::ptrdiff_t>(at + 1), SIZE_MAX);
            extraAt = base + at + 1;
            break;
        }
    }
    m_ids.assign(base, "");
    for (const size_t i : *of) {
        if (i == SIZE_MAX) {
            m_ids.push_back("");
            config.features.push_back(recomp::MenuFeature{game.features[(*of)[extraAt - base - 1]].category, extra.title, extra.description, extra.choices});
            continue;
        }
        const cps3recomp::Feature &feature = game.features[i];
        m_ids.push_back(feature.name);
        const bool beside = !strcmp(feature.name, "display_bezel") || !strncmp(feature.name, "side_art", 8);
        config.features.push_back({beside ? kBezelsPage : feature.category, feature.title, feature.description, {feature.choices.begin(), feature.choices.end()},
                                   false, (feature.flags & recomp::kFeatureSlider) != 0});
    }
    // (the shader's settings rows, after all the game's: a row from `shaderAt` on is theirs)
    const size_t shaderAt = config.features.size();
    ShaderRows shader = shaderRows ? shaderRows() : ShaderRows{};
    auto shaderSteps = std::make_shared<std::vector<recomp::shaders::Row>>(std::move(shader.rows));
    for (const recomp::shaders::Row &row : *shaderSteps) {
        m_ids.push_back("");
        config.features.push_back({recomp::shaders::kParametersPage, row.title, row.description, row.steps.labels});
    }
    // (a row's feature, by its place in the game's: SIZE_MAX for a row that is none)
    const auto featureOf = [of, base](size_t row) { return row >= base && row - base < of->size() ? (*of)[row - base] : SIZE_MAX; };
    for (const cps3recomp::Command &command : game.commands) {
        if (hosting && !strcmp(command.name, "online_host")) {
            config.commands.push_back({command.category, "Stop hosting",
                                       "Others can no longer join: the match's code stops working. Your game goes on as it is."});
            continue;
        }
        if (recordingClip && !strcmp(command.name, "scene_clip")) {
            config.commands.push_back({command.category, "Stop recording", "Ends the clip being recorded here; its frames so far are kept."});
            continue;
        }
        if (recordingVideo && !strcmp(command.name, "video_record")) {
            config.commands.push_back({command.category, "Stop recording video", "Ends the video being recorded and saves it."});
            continue;
        }
        config.commands.push_back({command.category, command.title, command.description});
    }
    // (the replays' rows: commands after the game's, Press tells them by their place)
    for (const ReplayRow &row : replays) {
        config.commands.push_back({"Replays", row.title, row.detail});
    }
    config.value = [extraAt, featureOf, get = extra.value, shaderAt, shaderValue = shader.value](size_t at) {
        if (at >= shaderAt) {
            return shaderValue ? shaderValue(at - shaderAt) : 0;
        }
        const size_t feature = featureOf(at);
        if (at == extraAt) {
            return get ? get() : 0;
        }
        return feature == SIZE_MAX ? 0 : cps3recomp::FeatureSetting(cps3recomp::TheGame().features[feature].name);
    };
    config.setValue = [extraAt, featureOf, set = extra.setValue, shaderAt, shaderSet = shader.setValue](size_t at, int value) {
        if (at >= shaderAt) {
            if (shaderSet) {
                shaderSet(at - shaderAt, value);
            }
            return;
        }
        if (at == extraAt) {
            if (set) {
                set(value);
            }
            return;
        }
        const size_t feature = featureOf(at);
        if (feature == SIZE_MAX || ReadOnly(cps3recomp::TheGame().features[feature].name)) {
            return;
        }
        cps3recomp::SetFeatureValue(cps3recomp::TheGame().features[feature].name, value);
    };
    // (of a long choice, those the launcher leaves in the menu: settings.ini's [menu], recomp-common/settings.h)
    {
        recomp::Ini settings(cps3recomp::SettingsPath());
        settings.load();
        std::vector<std::vector<bool>> offered;
        for (const recomp::FeatureInfo &info : cps3recomp::FeatureList()) {
            offered.push_back(recomp::MenuChoices(settings, info));
            if (info.flags & cps3recomp::kFeatureLauncherOnly) {
                // (none but the one chosen and off, which the menu always offers: the row can only be put back to off)
                offered.back().assign(std::max<size_t>(info.choices.size(), 2), false);
            }
            if (choiceAvailable) {
                for (size_t choice = 1; choice < offered.back().size(); choice++) {
                    if (offered.back()[choice] && !choiceAvailable(info.name, static_cast<int>(choice))) {
                        offered.back()[choice] = false;
                    }
                }
            }
        }
        config.offered = [offered, extraAt, featureOf, shaderAt](size_t at, int choice) {
            if (at >= shaderAt) {
                return true;
            }
            const size_t feature = featureOf(at);
            if (at == extraAt) {
                return true;
            }
            if (feature < offered.size() && ReadOnly(cps3recomp::TheGame().features[feature].name)) {
                return false; // (only the one it is: Left and Right pass it by)
            }
            return feature >= offered.size() || choice < 0 || choice >= static_cast<int>(offered[feature].size()) ||
                   offered[feature][static_cast<size_t>(choice)];
        };
    }
    // (an option's default, which X puts back and against which a row shows as changed: as the launcher's Enhanced
    // preset has it, as Reset all options puts it)
    {
        const std::vector<recomp::FeatureInfo> list = cps3recomp::FeatureList();
        recomp::Ini preset("");
        recomp::SetPreset(preset, list, "enhanced");
        std::vector<int> defaults = recomp::FeatureValues(preset, list);
        config.defaultValue = [defaults = std::move(defaults), featureOf, shaderAt, shaderSteps](size_t row) {
            if (row >= shaderAt) {
                // (a Shader settings row: the shader's own value)
                return row - shaderAt < shaderSteps->size() ? (*shaderSteps)[row - shaderAt].steps.initial : 0;
            }
            const size_t feature = featureOf(row);
            return feature < defaults.size() ? defaults[feature] : 0;
        };
    }
    config.tabsName = recomp::sdl::kTabsName;
    config.backName = recomp::sdl::kBackName;
    recomp::layout::Speeds(config);
    config.slots = kSlots;
    config.slotInfo = [this](int slot) { return slotInfo ? slotInfo(slot) : recomp::MenuSlotInfo{}; }; // (what a slot holds)
    config.speedDescription = "Left/Right: slow motion, or faster than the board. While playing, P (or a click of the right stick) stops "
                              "the game and starts it again; O (or, once stopped, the left trigger) goes on by one frame; - and = change "
                              "the speed.";
    config.muted = [this] { return muted; };
    config.setMuted = [this](bool to) { muted = to; };
    config.confirmName = "Enter or A";
    config.closeName = "Esc";
    // (the icon at the command row's left: assets/icon)
    static const recomp::MenuIcon icon = recomp::sdl::MenuIconOf(kIconPng, kIconPngSize);
    config.icon = icon;
    // (each option's hotkey, shown on its row: H or Y there gives it one; off for now, kHotkeys)
    LoadHotkeys();
    if (kHotkeys) {
        config.hotkey = [this](size_t feature) { return feature < m_ids.size() && !m_ids[feature].empty() ? m_hotkeys.Of(m_ids[feature]).Name() : std::string(); };
        config.hotkeyName = recomp::sdl::kHotkeyName;
    }
    m_menu.Configure(std::move(config));
    m_configured = true;
}

void Menu::LoadHotkeys() {
    recomp::Ini settings(cps3recomp::SettingsPath());
    settings.load();
    m_hotkeys.Load(settings.get("menu", "hotkeys"));
    m_hotkeysLoaded = true;
}

bool Menu::HotkeyListen(const SDL_Event &event, const std::function<std::string(recomp::Hotkey)> &taken) {
    if (!kHotkeys) {
        return false;
    }
    if (m_online || !m_menu.IsOpen()) {
        return false;
    }
    bool changed = false;
    const bool answered = recomp::sdl::HotkeyListen(event, m_menu, m_hotkeys, m_ids, taken, changed);
    if (changed) {
        recomp::Ini settings(cps3recomp::SettingsPath());
        settings.load();
        settings.set("menu", "hotkeys", m_hotkeys.Save());
        settings.save();
    }
    return answered;
}

std::string Menu::HotkeyPress(const SDL_Event &event) {
    if (!kHotkeys) {
        return "";
    }
    if (!m_hotkeysLoaded) {
        LoadHotkeys(); // (before the menu is first opened: those kept from before)
    }
    if (IsOpen() || m_hotkeys.Find(recomp::sdl::HotkeyOf(event)).empty()) {
        return "";
    }
    if (!m_configured) {
        Configure(m_withStates); // (the menu's options, for Step, before it is first opened)
    }
    return recomp::sdl::HotkeyPress(event, m_menu, m_hotkeys, m_ids);
}

Menu::Menu() {
    // (so that - and = work before the menu is first opened)
    recomp::MenuConfig config;
    recomp::layout::Speeds(config);
    config.slots = kSlots; // (and F6 / F7 go through them all)
    config.slotInfo = [this](int slot) { return slotInfo ? slotInfo(slot) : recomp::MenuSlotInfo{}; };
    m_menu.Configure(std::move(config));
}

Menu::Rate Menu::GameRate() const {
    const recomp::layout::Speed speed = recomp::layout::SpeedOf(m_menu.Speed());
    // (the slower of the player's choice and what the game's sources ask for: runtime/game.h)
    const int slowBy = cps3recomp::SlowMotion();
    if (slowBy > 1 && speed.frames * slowBy > speed.ticks) {
        return {1, slowBy};
    }
    return {speed.frames, speed.ticks};
}

void Menu::SetFullSpeed() {
    m_menu.SetSpeed(recomp::layout::kFull);
}

void Menu::Faster(int by) {
    m_menu.SetSpeed(m_menu.Speed() + by);
}

Menu::Action Menu::Buttons(uint16_t pressed) {
    unsigned buttons = 0;
    buttons |= (pressed & cps3recomp::kUp) ? recomp::kMenuUp : 0;
    buttons |= (pressed & cps3recomp::kDown) ? recomp::kMenuDown : 0;
    buttons |= (pressed & cps3recomp::kLeft) ? recomp::kMenuLeft : 0;
    buttons |= (pressed & cps3recomp::kRight) ? recomp::kMenuRight : 0;
    if (pressed & (cps3recomp::kPunch1 | cps3recomp::kPunch2 | cps3recomp::kPunch3 | cps3recomp::kKick1 | cps3recomp::kKick2 |
                   cps3recomp::kKick3 | cps3recomp::kStart)) {
        buttons |= recomp::kMenuConfirm;
    }
    // (a press of something else, a coin button say, still takes the note away, as it always did)
    if (pressed && !buttons && IsOpen()) {
        Shown().Note("");
    }
    return Press(buttons);
}

Menu::Action Menu::Press(unsigned buttons) {
    return Take(Shown().Buttons(buttons));
}

Menu::Action Menu::Take(const recomp::Menu::Chosen &chosen) {
    switch (chosen.kind) {
    case recomp::Menu::Chosen::Save: return Action::Save;
    case recomp::Menu::Chosen::Load: return Action::Load;
    case recomp::Menu::Chosen::Quit: return Action::Quit;
    case recomp::Menu::Chosen::Reset: return Action::Reset;
    case recomp::Menu::Chosen::ResetOptions: return Action::ResetOptions;
    case recomp::Menu::Chosen::Command:
        m_command = static_cast<size_t>(chosen.id);
        if (m_online) {
            return Action::OnlineCommand;
        }
        if (m_command >= cps3recomp::TheGame().commands.size()) {
            m_replay = m_command - cps3recomp::TheGame().commands.size();
            return Action::Replay;
        }
        return Action::Command;
    case recomp::Menu::Chosen::Action:
        return chosen.id == kLeave ? Action::Leave : chosen.id == kCoin ? Action::Coin : chosen.id == kStart2 ? Action::Start2 : chosen.id == kTest ? Action::Test : Action::None;
    default: return Action::None;
    }
}

} // namespace port
