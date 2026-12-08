// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of recomp-common: https://github.com/tmcleroy/recomp-common
//
// "Set up buttons" in the game, at any time from its menu: an arcade panel drawn as the menu draws (arrow keys for the
// lever, two rows of three buttons LP MP HP over LK MK HK, Coin and Start) over the stopped game, one lit at a time, and the player presses whatever button on
// their own stick or pad they want for it. What matters is where the button is on their panel, not what the stick's
// maker printed on it (or didn't): a player sets "Light punch" by pressing the top left button, not by finding out
// which of a pad's names that button is.
//
// It sets the game's own actions (the port's bindings: settings.ini's [gamepadN] and [keyboardN], as the launcher's
// Controllers page does), on the gamepad's inputs as SDL already knows them: a stick SDL can't read right at all wants
// the launcher's controller-level Set up buttons first (pad_setup.h). Steps:
//
//   Pick     "Press any button on the controller to set up": the gamepad pressed is the player's whose gamepad it is
//            (the port's playerOf); a keyboard's 1 to 4 sets up that player's keys
//   Buttons  each of the port's steps in turn, its button lit on the panel; any button or trigger (a key) is taken for
//            it. One already taken in this setup skips the step (it stays as it was, unless that was the button now
//            taken). A keyboard is asked for the directions too; a gamepad's are its d-pad and stick, the lever.
//   Test     the panel lights what is pressed, the lever too: Start keeps it all, Coin sets them up again
//
// Esc, a gamepad's Guide button, or its Start and Select together leave at any time with nothing changed. The port opens it from a menu command,
// gives it every event while it is open (none go to the game, which doesn't run), draws it over the game's picture
// each frame and, on Done, puts Given() into its bindings (ApplyButtonSetup) and settings.ini. Header only, SDL 3.
#pragma once

#include <SDL3/SDL.h>

#include "i18n.h"
#include "menu_look.h"
#include "text.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace recomp::sdl {

// Where a step's button is on the panel
enum class PanelPlace { Button, Start, Coin, Up, Down, Left, Right };

// One thing to press for: the port's action (its place in the port's table), what it is called, the few letters on its
// button, and where the button is (Button: `slot` 0 to 5, the top row 0 1 2 left to right, the bottom row 3 4 5)
struct ButtonStep {
    int action = 0;
    std::string title; // "Light punch" (as shown, through the port's Tr)
    std::string label; // "LP"
    PanelPlace place = PanelPlace::Button;
    int slot = 0;
};

// An input: a gamepad's button or trigger (button, axis as the port's PadInput) or a key
struct PanelInput {
    int button = -1;
    int axis = -1;
    SDL_Scancode key = SDL_SCANCODE_UNKNOWN;
    bool Any() const { return button >= 0 || axis >= 0 || key != SDL_SCANCODE_UNKNOWN; }
    bool operator==(const PanelInput &other) const { return button == other.button && axis == other.axis && key == other.key; }
    bool operator!=(const PanelInput &other) const { return !(*this == other); }
};

// What was set: the step's action and its input now
struct ButtonGiven {
    int action;
    PanelInput input;
};

constexpr int kPanelTriggerPressed = 16000; // (bindings.h's kTriggerPressed: a trigger past halfway is pressed)

class ButtonSetup {
public:
    enum class Result { Open, Done, Cancelled };
    enum class Stage { Pick, Buttons, Test };

    // `steps`: the buttons in the order asked, then Start and Coin (any can be left out), and, for a keyboard, the four
    // directions (PanelPlace Up..Right, asked first). `players`: how many the game has. `playerOf`: whose a gamepad is
    // (0 to 3; -1 nobody's). `current`: what an action is now for a player, on a gamepad (true) or the keyboard.
    void Start(std::vector<ButtonStep> steps, int players, std::function<int(SDL_JoystickID)> playerOf,
               std::function<PanelInput(int player, bool gamepad, int action)> current) {
        m_steps = std::move(steps);
        m_players = std::clamp(players, 1, 4);
        m_playerOf = std::move(playerOf);
        m_current = std::move(current);
        m_open = true;
        m_stage = Stage::Pick;
        m_note.clear();
        m_held = PanelInput();
        m_pad = 0;
        m_player = 0;
        m_gamepad = false;
    }
    bool IsOpen() const { return m_open; }
    Stage stage() const { return m_stage; }
    int Player() const { return m_player; }
    bool Gamepad() const { return m_gamepad; }
    SDL_JoystickID Pad() const { return m_pad; }
    // The step being asked for (Buttons), its place in the steps
    int Step() const { return m_step; }
    const std::vector<ButtonStep> &Steps() const { return m_steps; }
    // What the steps' actions are now (those this setup didn't reach or skipped: as they were)
    std::vector<ButtonGiven> Given() const {
        std::vector<ButtonGiven> given;
        for (size_t i = 0; i < m_steps.size(); i++) {
            if (Asked(static_cast<int>(i))) {
                given.push_back({m_steps[i].action, m_now[i]});
            }
        }
        return given;
    }
    // ... of those, the ones this setup changed
    std::vector<ButtonGiven> Changed() const {
        std::vector<ButtonGiven> changed;
        for (size_t i = 0; i < m_steps.size(); i++) {
            if (Asked(static_cast<int>(i)) && m_now[i] != m_was[i]) {
                changed.push_back({m_steps[i].action, m_now[i]});
            }
        }
        return changed;
    }

    // An event while it is open (every one is its own; the port gives the game none). Done: Given() is to be kept.
    Result Event(const SDL_Event &ev) {
        if (!m_open) {
            return Result::Open;
        }
        PanelInput input;
        bool down = false, up = false;
        SDL_JoystickID from = 0;
        switch (ev.type) {
        case SDL_EVENT_KEY_DOWN:
            if (ev.key.repeat) {
                return Result::Open;
            }
            if (ev.key.scancode == SDL_SCANCODE_ESCAPE || ev.key.scancode == SDL_SCANCODE_AC_BACK) {
                return Close(Result::Cancelled);
            }
            input.key = ev.key.scancode;
            down = true;
            break;
        case SDL_EVENT_KEY_UP:
            input.key = ev.key.scancode;
            up = true;
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_GUIDE) {
                return Close(Result::Cancelled);
            }
            // (Start and Select together, as they open the menu: where Steam takes Guide, a Steam Deck's way out)
            if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_START || ev.gbutton.button == SDL_GAMEPAD_BUTTON_BACK) {
                SDL_Gamepad *pad = SDL_GetGamepadFromID(ev.gbutton.which);
                const SDL_GamepadButton other = ev.gbutton.button == SDL_GAMEPAD_BUTTON_START ? SDL_GAMEPAD_BUTTON_BACK : SDL_GAMEPAD_BUTTON_START;
                if (pad && SDL_GetGamepadButton(pad, other)) {
                    return Close(Result::Cancelled);
                }
            }
            input.button = ev.gbutton.button;
            from = ev.gbutton.which;
            down = true;
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            input.button = ev.gbutton.button;
            from = ev.gbutton.which;
            up = true;
            break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            if (ev.gaxis.axis != SDL_GAMEPAD_AXIS_LEFT_TRIGGER && ev.gaxis.axis != SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
                return Result::Open; // (the sticks are the lever's)
            }
            input.axis = ev.gaxis.axis;
            from = ev.gaxis.which;
            down = ev.gaxis.value >= kPanelTriggerPressed;
            up = ev.gaxis.value < kPanelTriggerPressed / 2;
            if (down && m_held == input) {
                return Result::Open; // (still held: one press)
            }
            break;
        default:
            return Result::Open;
        }
        if (up) {
            if (m_held == input) {
                m_held = PanelInput();
            }
            return Result::Open;
        }
        if (!down) {
            return Result::Open;
        }
        switch (m_stage) {
        case Stage::Pick:
            return Pick(input, from);
        case Stage::Buttons:
            return Press(input, from);
        case Stage::Test:
            return Try(input, from);
        }
        return Result::Open;
    }

    // Over a picture of 32-bit pixels (red in the low byte), the game's as it was: the panel and what to do, in the
    // in-game menu's look (`crt`: its CRT look, the menu's Compact(); `font`: the menu's, nullptr the dot font). Drawn
    // each frame while open (trying them, what is held lights up); `ticks` SDL_GetTicks().
    void Draw(uint32_t *pixels, int width, int height, uint64_t ticks, bool crt = false, const MenuFont *font = nullptr) const;

private:
    // (a step this setup asks for: a gamepad isn't asked for the directions)
    bool Asked(int step) const {
        if (step < 0 || step >= static_cast<int>(m_steps.size())) {
            return false;
        }
        const PanelPlace place = m_steps[static_cast<size_t>(step)].place;
        const bool direction = place == PanelPlace::Up || place == PanelPlace::Down || place == PanelPlace::Left || place == PanelPlace::Right;
        return !(direction && m_gamepad);
    }
    Result Close(Result result) {
        m_open = false;
        return result;
    }
    bool Ours(const PanelInput &input, SDL_JoystickID from) const {
        return m_gamepad ? (input.key == SDL_SCANCODE_UNKNOWN && from == m_pad) : input.key != SDL_SCANCODE_UNKNOWN;
    }
    void Begin() {
        m_now.assign(m_steps.size(), PanelInput());
        for (size_t i = 0; i < m_steps.size(); i++) {
            m_now[i] = m_current ? m_current(m_player, m_gamepad, m_steps[i].action) : PanelInput();
        }
        m_was = m_now;
        m_taken.assign(m_steps.size(), false);
        m_stage = Stage::Buttons;
        m_step = -1;
        Next();
    }
    void Next() {
        do {
            m_step++;
        } while (m_step < static_cast<int>(m_steps.size()) && !Asked(m_step));
        if (m_step >= static_cast<int>(m_steps.size())) {
            m_stage = Stage::Test;
        }
    }
    Result Pick(const PanelInput &input, SDL_JoystickID from) {
        if (input.key != SDL_SCANCODE_UNKNOWN) {
            const int player = input.key >= SDL_SCANCODE_1 && input.key <= SDL_SCANCODE_4 ? input.key - SDL_SCANCODE_1 : -1;
            if (player < 0 || player >= m_players) {
                return Result::Open;
            }
            m_gamepad = false;
            m_player = player;
        } else {
            const int player = m_playerOf ? m_playerOf(from) : 0;
            if (player < 0 || player >= m_players) {
                m_note = i18n::Tr("That controller plays for nobody: choose its player on the launcher's Controllers page.");
                return Result::Open;
            }
            m_gamepad = true;
            m_pad = from;
            m_player = player;
        }
        m_held = input; // (let go before it counts for the first button)
        m_note.clear();
        Begin();
        return Result::Open;
    }
    Result Press(const PanelInput &input, SDL_JoystickID from) {
        if (!Ours(input, from) || m_held == input) {
            return Result::Open;
        }
        if (input.button >= SDL_GAMEPAD_BUTTON_DPAD_UP && input.button <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT) {
            return Result::Open; // (the lever)
        }
        m_held = input;
        for (size_t i = 0; i < m_steps.size(); i++) {
            if (m_taken[i] && m_now[i] == input) {
                m_note = i18n::TrFormat("Skipped {1}: that button is {2}.", {i18n::Tr(m_steps[static_cast<size_t>(m_step)].title),
                                                                             i18n::Tr(m_steps[i].title)});
                Next();
                return Result::Open;
            }
        }
        m_note.clear();
        m_now[static_cast<size_t>(m_step)] = input;
        m_taken[static_cast<size_t>(m_step)] = true;
        // (a step skipped earlier that had this input: it no longer has, as the game will see it)
        for (size_t i = 0; i < m_steps.size(); i++) {
            if (static_cast<int>(i) != m_step && !m_taken[i] && m_now[i] == input) {
                m_now[i] = PanelInput();
            }
        }
        Next();
        return Result::Open;
    }
    Result Try(const PanelInput &input, SDL_JoystickID from) {
        if (!Ours(input, from)) {
            return Result::Open;
        }
        int start = -1, coin = -1;
        for (size_t i = 0; i < m_steps.size(); i++) {
            start = m_steps[i].place == PanelPlace::Start && m_now[i].Any() ? static_cast<int>(i) : start;
            coin = m_steps[i].place == PanelPlace::Coin && m_now[i].Any() ? static_cast<int>(i) : coin;
        }
        // (with no Start: the gamepad's own, or Enter)
        const bool keep = start >= 0 ? m_now[static_cast<size_t>(start)] == input
                                     : input.button == SDL_GAMEPAD_BUTTON_START || input.key == SDL_SCANCODE_RETURN;
        if (keep || input.key == SDL_SCANCODE_RETURN || input.key == SDL_SCANCODE_KP_ENTER) {
            return Close(Result::Done);
        }
        if (coin >= 0 && m_now[static_cast<size_t>(coin)] == input) {
            m_held = input;
            const std::vector<PanelInput> was = m_was;
            Begin();
            m_was = was; // (Changed() is against what the game had)
            return Result::Open;
        }
        return Result::Open;
    }
    // Whether the step's input (Test), or the lever's way, is held now
    bool Held(size_t step) const;
    bool LeverHeld(PanelPlace way) const;

    std::vector<ButtonStep> m_steps;
    int m_players = 2;
    std::function<int(SDL_JoystickID)> m_playerOf;
    std::function<PanelInput(int, bool, int)> m_current;
    bool m_open = false;
    Stage m_stage = Stage::Pick;
    int m_step = 0;
    int m_player = 0;
    bool m_gamepad = false;
    SDL_JoystickID m_pad = 0;
    std::vector<PanelInput> m_now, m_was;
    std::vector<bool> m_taken;
    PanelInput m_held; // (pressed last, until let go: a press, not a hold, is taken)
    std::string m_note; // (translated)
};

// The setup's inputs into the port's bindings (recomp-common/launcher/src/bindings.h's Bindings and BindTable, as
// templates here so this header needs neither): each given action's input for the player, and any other action of the
// player's (on the keyboard: of any player's) that had one of those inputs loses it, as a button does one thing.
// Returns each (player, action) changed, for the port to write to settings.ini.
template <typename Bindings, typename Table>
std::vector<std::pair<int, int>> ApplyButtonSetup(Bindings &b, const Table &table, int player, bool gamepad,
                                                  const std::vector<ButtonGiven> &given) {
    std::vector<std::pair<int, int>> changed;
    auto padOf = [&](int p, int action) { return PanelInput{b.pad[p][action].button, b.pad[p][action].axis, SDL_SCANCODE_UNKNOWN}; };
    auto keyOf = [&](int p, int action) { return PanelInput{-1, -1, b.key[p][action]}; };
    auto set = [&](int p, int action, const PanelInput &input) {
        if (gamepad) {
            if (padOf(p, action) == PanelInput{input.button, input.axis, SDL_SCANCODE_UNKNOWN}) {
                return;
            }
            b.pad[p][action].button = input.button;
            b.pad[p][action].axis = input.axis;
        } else {
            if (b.key[p][action] == input.key) {
                return;
            }
            b.key[p][action] = input.key;
        }
        changed.emplace_back(p, action);
    };
    for (const ButtonGiven &g : given) {
        if (g.action >= 0 && g.action < table.count) {
            set(player, g.action, gamepad ? PanelInput{g.input.button, g.input.axis, SDL_SCANCODE_UNKNOWN} : PanelInput{-1, -1, g.input.key});
        }
    }
    for (int p = 0; p < table.players; p++) {
        if (gamepad && p != player) {
            continue;
        }
        for (int action = 0; action < table.count; action++) {
            const bool mine = p == player && std::any_of(given.begin(), given.end(), [&](const ButtonGiven &g) { return g.action == action; });
            if (mine) {
                continue;
            }
            const PanelInput now = gamepad ? padOf(p, action) : keyOf(p, action);
            if (!now.Any()) {
                continue;
            }
            for (const ButtonGiven &g : given) {
                const PanelInput theirs = gamepad ? PanelInput{g.input.button, g.input.axis, SDL_SCANCODE_UNKNOWN} : PanelInput{-1, -1, g.input.key};
                if (theirs.Any() && theirs == now) {
                    set(p, action, PanelInput());
                    break;
                }
            }
        }
    }
    return changed;
}

// The usual steps of a six-button game: its buttons (`names`, up to six: the top row's three then the bottom row's,
// "Light punch" and so on for a fighting game, LP and so on on the buttons), Start and Coin, and a keyboard's four
// directions; `actions` each one's place in the port's table (directions, the six buttons, Start, Coin: -1 left out)
inline std::vector<ButtonStep> SixButtonSteps(const std::vector<std::string> &names, const std::vector<std::string> &labels,
                                              const int (&directions)[4], const std::vector<int> &buttons, int start, int coin) {
    std::vector<ButtonStep> steps;
    const PanelPlace ways[4] = {PanelPlace::Up, PanelPlace::Down, PanelPlace::Left, PanelPlace::Right};
    const char *wayNames[4] = {"Up", "Down", "Left", "Right"};
    for (int i = 0; i < 4; i++) {
        if (directions[i] >= 0) {
            steps.push_back({directions[i], wayNames[i], "", ways[i], 0});
        }
    }
    for (size_t i = 0; i < buttons.size() && i < 6; i++) {
        if (buttons[i] >= 0) {
            steps.push_back({buttons[i], i < names.size() ? names[i] : "", i < labels.size() ? labels[i] : "", PanelPlace::Button,
                             static_cast<int>(i)});
        }
    }
    if (start >= 0) {
        steps.push_back({start, "Start", "START", PanelPlace::Start, 0});
    }
    if (coin >= 0) {
        steps.push_back({coin, "Coin", "COIN", PanelPlace::Coin, 0});
    }
    return steps;
}

// ---- drawing ---------------------------------------------------------------------------------

namespace panel_draw {

// A filled triangle pointing up, down, left or right, inside the square of side `size` centred on (cx, cy)
inline void Arrow(const text::Canvas &canvas, float cx, float cy, float size, PanelPlace way, text::Color c) {
    const float h = std::round(size * 0.5f), half = std::round(size * 0.5f);
    const bool across = way == PanelPlace::Left || way == PanelPlace::Right;
    for (int i = 0; i < static_cast<int>(h); i++) {
        // (row i from the point: its half-width grows to `half` at the base)
        const float reach = std::round(half * (i + 1) / h);
        const bool back = way == PanelPlace::Down || way == PanelPlace::Right;
        const float at = std::round((back ? cy + h / 2 - 1 - i : cy - h / 2 + i));
        const float atX = std::round((back ? cx + h / 2 - 1 - i : cx - h / 2 + i));
        if (across) {
            canvas.Fill(atX, std::round(cy - reach), 1, 2 * reach, c);
        } else {
            canvas.Fill(std::round(cx - reach), at, 2 * reach, 1, c);
        }
    }
}

} // namespace panel_draw

inline bool ButtonSetup::Held(size_t step) const {
    if (step >= m_now.size()) {
        return false;
    }
    const PanelInput &input = m_now[step];
    if (m_gamepad) {
        SDL_Gamepad *pad = SDL_GetGamepadFromID(m_pad);
        if (!pad) {
            return false;
        }
        return input.button >= 0 ? SDL_GetGamepadButton(pad, static_cast<SDL_GamepadButton>(input.button))
               : input.axis >= 0 ? SDL_GetGamepadAxis(pad, static_cast<SDL_GamepadAxis>(input.axis)) >= kPanelTriggerPressed
                                 : false;
    }
    int count = 0;
    const bool *keys = SDL_GetKeyboardState(&count);
    return input.key != SDL_SCANCODE_UNKNOWN && keys && static_cast<int>(input.key) < count && keys[input.key];
}

inline bool ButtonSetup::LeverHeld(PanelPlace way) const {
    if (!m_gamepad) {
        for (size_t i = 0; i < m_steps.size(); i++) {
            if (m_steps[i].place == way && Held(i)) {
                return true;
            }
        }
        return false;
    }
    SDL_Gamepad *pad = SDL_GetGamepadFromID(m_pad);
    if (!pad) {
        return false;
    }
    const int x = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX), y = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
    constexpr int kStick = 16000;
    switch (way) {
    case PanelPlace::Up: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP) || y < -kStick;
    case PanelPlace::Down: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN) || y > kStick;
    case PanelPlace::Left: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT) || x < -kStick;
    case PanelPlace::Right: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || x > kStick;
    default: return false;
    }
}

inline void ButtonSetup::Draw(uint32_t *pixels, int width, int height, uint64_t ticks, bool crt, const MenuFont *font) const {
    using namespace menu_look;
    (void)ticks;
    const text::Canvas canvas{pixels, width, height};
    const Look look = crt ? CrtLook(width, height) : WindowLook(width, height);
    const Type type{canvas, crt ? nullptr : font};
    const float u = look.u;
    const auto words = [crt](std::string s) { return crt ? Capitals(std::move(s)) : s; };
    const float dot = look.dot, small = look.small, big = crt ? 2 * u : std::max(2.0f, std::round(3 * u));
    const auto centred = [&](float x, float y, float d, text::Color c, const std::string &s) {
        type.Draw(std::round(x - type.Width(s, d) / 2), std::round(y), d, c, s);
    };
    const float line = text::kLineHeight;

    // The card, as the menu's: the window look's a rounded card over the darkened game, the CRT look's the screen
    float px, py, pw, ph;
    if (crt) {
        px = std::round(width * 0.03f);
        py = std::round(height * 0.035f);
        pw = width - 2 * px;
        ph = height - 2 * py;
    } else {
        pw = std::min(width - 32 * u, 900 * u);
        ph = std::min(height - 48 * u, 560 * u);
        px = std::round((width - pw) / 2);
        py = std::round((height - ph) / 2);
    }
    canvas.Fill(0, 0, static_cast<float>(width), static_cast<float>(height), look.shade);
    if (crt) {
        canvas.Fill(px, py, pw, ph, look.panel);
    } else {
        FillRound(canvas, px, py, pw, ph, 14 * u, look.panel);
    }
    const float edge = crt ? 6 * u : 28 * u;

    // The heading row: what this is, and whose
    const float barH = look.barHeight;
    if (crt) {
        canvas.Fill(px, py, pw, barH, look.strip);
    }
    const float headY = std::round(py + (barH - 7 * dot) / 2);
    type.Draw(px + edge, headY, dot, look.textColor, words(i18n::Tr("Set up buttons")));
    if (m_stage != Stage::Pick) {
        const std::string who = words(i18n::TrFormat("Player {}: {}", {std::to_string(m_player + 1), i18n::Tr(m_gamepad ? "gamepad" : "keyboard")}));
        type.Draw(px + pw - edge - type.Width(who, dot), headY, dot, look.dim, who);
    }
    canvas.Fill(px + (crt ? 0 : edge), py + barH, pw - (crt ? 0 : 2 * edge), std::max(1.0f, std::round(u)), look.line);

    // What to press: the action asked for large, in the accent colour
    std::string lead, ask;
    switch (m_stage) {
    case Stage::Pick:
        ask = i18n::Tr("Press any button on the controller to set up");
        break;
    case Stage::Buttons:
        if (m_step >= 0 && m_step < static_cast<int>(m_steps.size())) {
            lead = i18n::Tr("Press the button for");
            ask = i18n::Tr(m_steps[static_cast<size_t>(m_step)].title);
        }
        break;
    case Stage::Test:
        ask = i18n::Tr("Try them: what you press lights up");
        break;
    }
    float y = py + barH + (crt ? 6 * u : 26 * u);
    if (!lead.empty()) {
        centred(px + pw / 2, y, small, look.dim, words(lead));
        y += line * small + (crt ? 2 * u : 6 * u);
    }
    const bool asking = m_stage == Stage::Buttons;
    const float askDot = type.Width(words(ask), big) <= pw - 2 * edge ? big : dot;
    centred(px + pw / 2, y, askDot, asking ? look.accent : look.textColor, words(ask));
    y += 7 * askDot + (crt ? 8 * u : 30 * u);

    // The panel: the four directions as a cross of arrow keys, the six buttons in two rows of three (punches over
    // kicks, as a stick's are), Coin and Start small under them. Each key lights in the accent colour while asked for
    // (and, trying them, while held); one set in this setup shows its letters in the accent colour; one still to come is
    // dim.
    const float key = crt ? 20 * u : 64 * u, gap = crt ? 3 * u : 10 * u, wide = crt ? 26 * u : 84 * u;
    const float crossW = 3 * key + 2 * gap, buttonsW = 3 * wide + 2 * gap, between = crt ? 18 * u : 70 * u;
    const float groupW = crossW + between + buttonsW;
    const float gx = std::round(px + (pw - groupW) / 2), gy = std::round(y);
    const float bx0 = gx + crossW + between;
    const float rowsTop = gy + (crossW - (2 * key + gap)) / 2; // (the buttons' rows level with the cross's middle)
    const float pillH = crt ? 11 * u : 34 * u, pillW = crt ? 34 * u : 110 * u;
    const float pillY = gy + crossW + (crt ? 5 * u : 18 * u);
    const float ring = std::max(1.0f, std::round(crt ? u : 2 * u)), corner = crt ? 0 : 8 * u;

    struct Spot {
        float x, y, w, h;
    };
    const auto spotOf = [&](PanelPlace place, int slot, Spot &spot) {
        switch (place) {
        case PanelPlace::Up: spot = {gx + key + gap, gy, key, key}; return true;
        case PanelPlace::Down: spot = {gx + key + gap, gy + 2 * (key + gap), key, key}; return true;
        case PanelPlace::Left: spot = {gx, gy + key + gap, key, key}; return true;
        case PanelPlace::Right: spot = {gx + 2 * (key + gap), gy + key + gap, key, key}; return true;
        case PanelPlace::Button: spot = {bx0 + (slot % 3) * (wide + gap), rowsTop + (slot / 3) * (key + gap), wide, key}; return true;
        case PanelPlace::Coin: spot = {std::round(px + pw / 2 - gap / 2 - pillW), pillY, pillW, pillH}; return true;
        case PanelPlace::Start: spot = {std::round(px + pw / 2 + gap / 2), pillY, pillW, pillH}; return true;
        }
        return false;
    };
    enum class Lit { Plain, Waiting, Set, Asked, Held };
    const auto drawKey = [&](const Spot &k, Lit lit, PanelPlace place, const std::string &label, const std::string &under) {
        text::Color fill = look.strip, edgeC = look.line, ink = look.textColor;
        switch (lit) {
        case Lit::Plain: break;
        case Lit::Waiting: ink = look.dim; break;
        case Lit::Set: ink = look.accent; edgeC = look.accent; break;
        case Lit::Asked:
        case Lit::Held: fill = look.accent; edgeC = look.accent; ink = look.onAccent; break;
        }
        if (crt) {
            canvas.Fill(k.x, k.y, k.w, k.h, fill);
            if (lit != Lit::Asked && lit != Lit::Held) {
                Ring(canvas, k.x, k.y, k.w, k.h, ring, edgeC);
            }
        } else {
            FillRound(canvas, k.x, k.y, k.w, k.h, corner, edgeC);
            FillRound(canvas, k.x + ring, k.y + ring, k.w - 2 * ring, k.h - 2 * ring, std::max(0.0f, corner - ring), fill);
        }
        const float cx = k.x + k.w / 2, cy = k.y + k.h / 2;
        if (place == PanelPlace::Up || place == PanelPlace::Down || place == PanelPlace::Left || place == PanelPlace::Right) {
            panel_draw::Arrow(canvas, cx, cy, k.h * 0.42f, place, ink);
        } else {
            const float d = place == PanelPlace::Button && under.empty() ? (crt ? u : big) : small;
            const float room = k.w - 4 * ring;
            const std::string shown = type.Width(label, d) <= room ? label : type.Fit(label, small, room);
            const float dd = type.Width(label, d) <= room ? d : small;
            // (a keyboard's key under the letters, in the key: "LP" over "Z")
            const float space = crt ? u : 4 * u, tall = 7 * dd + (under.empty() ? 0 : space + 7 * small);
            centred(cx, std::round(cy - tall / 2), dd, ink, shown);
            if (!under.empty()) {
                centred(cx, std::round(cy - tall / 2 + 7 * dd + space), small, lit == Lit::Asked || lit == Lit::Held ? ink : look.dim,
                        type.Fit(under, small, room));
            }
        }
    };
    // (every place first, plain: a game with fewer buttons still shows the panel whole, the ones it lacks blank)
    bool shown[7][6] = {};
    for (size_t i = 0; i < m_steps.size(); i++) {
        const ButtonStep &step = m_steps[i];
        Spot k{};
        if (!spotOf(step.place, step.slot, k)) {
            continue;
        }
        shown[static_cast<int>(step.place)][step.place == PanelPlace::Button ? std::clamp(step.slot, 0, 5) : 0] = true;
        const bool now = m_stage == Stage::Buttons && static_cast<int>(i) == m_step;
        const bool held = m_stage == Stage::Test && Held(i);
        const bool set = m_stage != Stage::Pick && i < m_taken.size() && m_taken[i];
        Lit lit = Lit::Plain;
        if (now) {
            lit = Lit::Asked;
        } else if (held) {
            lit = Lit::Held;
        } else if (set) {
            lit = Lit::Set;
        } else if (m_stage == Stage::Buttons && static_cast<int>(i) > m_step) {
            lit = Lit::Waiting;
        }
        std::string under;
        if (!m_gamepad && m_stage != Stage::Pick && i < m_now.size() && m_now[i].key != SDL_SCANCODE_UNKNOWN &&
            step.place == PanelPlace::Button) {
            const char *name = SDL_GetScancodeName(m_now[i].key);
            under = name ? words(name) : "";
        }
        drawKey(k, lit, step.place, step.place == PanelPlace::Start || step.place == PanelPlace::Coin ? words(i18n::Tr(step.title)) : step.label, under);
    }
    // (a gamepad isn't asked for its directions: its d-pad and stick are the lever, lit while held when trying them)
    const PanelPlace ways[4] = {PanelPlace::Up, PanelPlace::Down, PanelPlace::Left, PanelPlace::Right};
    for (PanelPlace way : ways) {
        if (shown[static_cast<int>(way)][0] && !m_gamepad) {
            continue;
        }
        Spot k{};
        spotOf(way, 0, k);
        drawKey(k, m_stage == Stage::Test && LeverHeld(way) ? Lit::Held : Lit::Plain, way, "", "");
    }
    for (int slot = 0; slot < 6; slot++) {
        if (!shown[static_cast<int>(PanelPlace::Button)][slot]) {
            Spot k{};
            spotOf(PanelPlace::Button, slot, k);
            if (crt) {
                Ring(canvas, k.x, k.y, k.w, k.h, ring, look.line);
            } else {
                FillRound(canvas, k.x, k.y, k.w, k.h, corner, look.line);
                FillRound(canvas, k.x + ring, k.y + ring, k.w - 2 * ring, k.h - 2 * ring, std::max(0.0f, corner - ring), look.panel);
            }
        }
    }

    // The foot: a note (what just happened), then what else can be pressed
    std::string help[2];
    switch (m_stage) {
    case Stage::Pick:
        help[0] = m_players > 2    ? i18n::TrFormat("Keyboard: 1 to {} for that player's keys", {std::to_string(m_players)})
                  : m_players == 2 ? i18n::Tr("Keyboard: 1 or 2 for that player's keys")
                                   : i18n::Tr("Keyboard: 1 for its keys");
        help[1] = i18n::Tr("Esc, Guide or Start+Select: leave");
        break;
    case Stage::Buttons:
        help[0] = i18n::Tr("A button already set skips this one");
        help[1] = i18n::Tr("Esc, Guide or Start+Select: leave, nothing changed");
        break;
    case Stage::Test:
        help[0] = i18n::Tr("Start: keep them   Coin: set them up again");
        help[1] = i18n::Tr("Esc, Guide or Start+Select: leave, nothing changed");
        break;
    }
    const float footLines = 2 + (m_note.empty() ? 0 : 1);
    float fy = py + ph - (crt ? 4 * u : 22 * u) - footLines * line * small - (footLines - 1) * (crt ? u : 4 * u);
    canvas.Fill(px + (crt ? 0 : edge), std::round(fy - (crt ? 4 * u : 14 * u)), pw - (crt ? 0 : 2 * edge), std::max(1.0f, std::round(u)), look.line);
    if (!m_note.empty()) {
        centred(px + pw / 2, fy, small, look.accent, type.Fit(words(m_note), small, pw - 2 * edge));
        fy += line * small + (crt ? u : 4 * u);
    }
    for (const std::string &h : help) {
        centred(px + pw / 2, fy, small, look.dim, type.Fit(words(h), small, pw - 2 * edge));
        fy += line * small + (crt ? u : 4 * u);
    }
}

} // namespace recomp::sdl
