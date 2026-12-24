// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy
//
// The model viewer (the Alternative modes page, as the other ports have it): a character alone on a stage, or on a plain
// colour, at a size chosen, moved with player 1's controls or going through any of its animations, a frame at a time if
// wanted; and saved as pictures. It is worked from a panel on the picture (runtime/model_panel.h). It is a training
// session (fight/session.h) with its character written through the choice (kChosen), the stage chosen (kStage), the
// panel (the text layer) not drawn, player 2's fighter not drawn (its objects' palettes 0x10-0x17; player 1's are
// 0x08-0x0F: seen by leaving each range out), and player 1's drawn by itself over the stage, at its size.
// The colour editor is the same with a panel of its own, the whole picture zoomed about the character's feet.
#include "game.h"
#include "lift.h"
#include "program.h"
#include "session.h"
#include "sfiii3.h"
#include "state.h"
#include "system.h"

#include "../../../cps3recomp/port/image_files.h"
#include "../../../cps3recomp/runtime/model_panel.h"
#include "../../../cps3recomp/recomp-common/text.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <map>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace cps3recomp {

bool ModelViewerOn();

namespace {
    const char *const kCharacters[] = {"Gill", "Alex", "Ryu", "Yun", "Dudley", "Necro", "Hugo", "Ibuki", "Elena", "Oro", "Yang",
                                       "Ken", "Sean", "Urien", "Akuma", "Akuma (red)", "Chun-Li", "Makoto", "Q", "Twelve", "Remy"};
    constexpr int kCount = static_cast<int>(std::size(kCharacters));
    const double kSizes[] = {1, 1.5, 2, 3, 4, 6, 8, 12, 16, 25, 0.25, 0.5, 0.75};
    // The plain backgrounds, after the stages (the green for a video editor's key), as the board's backdrop: 0x01BBGGRR
    const uint32_t kPlain[] = {0x01FFFFFFu, 0x01000000u, 0x01808080u, 0x0100B140u};
    const char *const kPlainNames[] = {"White", "Black", "Grey", "Green"};
    constexpr int kPlainCount = static_cast<int>(std::size(kPlain));
    struct State {
        bool on = false;
        bool editing = false;        // the colour editor (the viewer with its panel)
        bool fast = false;           // on its way to the round, at speed
        bool arrived = false;        // ... and there
        int named = -1;              // the animation whose name is shown, and since when
        uint32_t namedAt = 0;
        uint32_t cellSince = 0;      // when the animation's cell last changed (one held 3 seconds is its end)
        int character = 0, background = 0; // (the menu's when it started: another chosen while viewing goes to it)
        uint32_t session = 0;        // the session it runs in
        int16_t holdX = 0;           // (an animation shown: where the character is held, so that it plays in place)
        uint64_t zoomed = ~0ull;     // the machine's frame whose picture was last zoomed (zoomed once only)
        // (the colour editor: its row; the set (restarting the viewer with it chosen), player 1's line (0-7: colour RAM
        // line * 64) and colour (1-63))
        int row = 6, set = 0, line = 0, colour = 1; // (row 6: the Colour row)
        uint16_t before = 0, held = 0; // player 1's controls the frame before, and the direction held and for how long
        int heldFor = 0;
        uint32_t frames = 0;
        int unsaved = -1;            // frames since the last change not yet written (-1: none)
        int blink = 0;               // frames the colour chosen still blinks for
        uint16_t blinkWas = 0;       // ... its own colour, put back
        bool blinking = false;
        int copied = -1;             // a colour copied with LP (-1: none)
        // The character's saved sets, the one being tried on the Load row (0: none), the colours from before it
        std::vector<std::string> saved;
        int loading = 0;
        bool trying = false;
        std::map<uint32_t, uint16_t> kept;
        int deleteFor = 0, randomFor = 0;
        bool canUndo = false;        // (the colours from before the last random ones, for HK)
        std::map<uint32_t, uint16_t> undo;
        std::string said;            // a message, and frames it is still shown for
        int saidFor = 0;
        uint32_t tick = 0;           // (slow motion: frames counted)
        // (the animation shown: the menu's choice it was made from, the animation, and when it last ended)
        int choice = 0;
        uint32_t target = 0, endedAt = 0;
        bool ended = false;
        uint16_t lastCell = 0;
    } v;
    // The animations: each character's record holds ten lists of them (+0x1AC on, a long each: the lists' addresses);
    // a list is longs, each an animation's address, as many as point near the list (found from 3rd Strike's records and
    // program: Alex's lists 0x061DE53C on). An animation is cells of 16 bytes: the first word's high byte the frames the
    // cell is shown for (below 0x100: a command instead; 0xFAFF holds it), the fourth the picture. The record's +0x200 is
    // the animation playing, +0x204 the cell (in fours of bytes), +0x214 the frames left of it (0x06089848 advances it).
    constexpr int kLists = 10, kMostInList = 160;
    constexpr uint32_t kAnimation = 0x200, kCell = 0x204, kCellLeft = 0x214, kCellType = 0x215, kFacing = 0x0A, kPicture = 0x21A, kCellCancel = 0x221, kCellCancels = 0x230;
    constexpr uint32_t kAfterHitStopOk = 0x45C;
    constexpr int kBeside = 120;           // how far right of the character the viewer keeps player 2 (not seen)
    constexpr uint32_t kNamedFor = 120;    // frames an animation's name is shown for after it changes (the CPS-2 ports' viewer's)
    constexpr uint32_t kLongestFrame = 180; // frames a frame is held before it counts as the animation's end
    int ListCount(uint32_t list) {
        int n = 0;
        for (; n < kMostInList; n++) {
            const uint32_t at = Peek32(list + 4 * static_cast<uint32_t>(n));
            if (at < 0x06000000u || at >= 0x07000000u || at + 0x40000u < list || at > list + 0x40000u) {
                break;
            }
        }
        return n;
    }
    uint32_t AnimationOf(int choice) {
        if (choice <= 0) {
            return 0;
        }
        const int list = (choice - 1) / kMostInList, n = (choice - 1) % kMostInList;
        const uint32_t at = Ram32(sfiii3::kPlayer[0] + 0x1AC + 4 * static_cast<uint32_t>(list));
        if (list >= kLists || at < 0x06000000u || n >= ListCount(at)) {
            return 0;
        }
        const uint32_t animation = Peek32(at + 4 * static_cast<uint32_t>(n));
        // (an animation has its frames' size before it, 4 or 6 longs: what is not one is passed over)
        const uint16_t size = Peek16(animation - 8);
        return size == 4 || size == 6 ? animation : 0;
    }
    // An animation begun as the game begins one (set_char_move_init, 0x060890E0: fight_boxes.cpp's SetMove): its list
    // and index noted, the frame's longs cleared, the two longs before it (its frames' size, 4 or 6 longs, the pose and
    // the kind of move...) put in the record, the frame before its first, shown a frame (the game's char_move takes up
    // the first). Only the animation and its frame were put in once: an animation whose frames are another size than
    // the last one's (or a next frame left from the last) was read across its frames' ends, and the game's animation
    // code ran on what is not code.
    constexpr uint32_t kRoutine = 0x206, kIndex = 0x208, kFrameSize = 0x20C, kFrameData = 0x214, kNextFrame = 0x22A;
    constexpr uint32_t kLastPicture = 0x234, kComeBackFrame = 0x22C, kBeganAs = 0xAC, kHitsMade = 0x17A, kHitsMade2 = 0x188;
    void BeginAnimation(uint32_t base, int choice, uint32_t animation) {
        const uint32_t list = static_cast<uint32_t>((choice - 1) / kMostInList), index = static_cast<uint32_t>((choice - 1) % kMostInList);
        SetRam16(base + kRoutine, static_cast<uint16_t>(list));
        SetRam16(base + kIndex, static_cast<uint16_t>(index));
        SetRam32(base + kAnimation, animation);
        for (uint32_t n = 0; n < 24; n += 4) {
            SetRam32(base + kFrameData + n, 0);
        }
        SetRam32(base + kFrameSize, Peek32(animation - 8));
        SetRam32(base + kFrameSize + 4, Peek32(animation - 4));
        SetRam16(base + kCell, static_cast<uint16_t>(-static_cast<int16_t>(Ram16(base + kFrameSize))));
        SetRam8(base + kCellLeft, 1);
        SetRam8(base + kNextFrame, 0);
        SetRam16(base + kLastPicture, 0);
        SetRam16(base + kComeBackFrame, 0);
        SetRam16(base + kBeganAs, static_cast<uint16_t>(list));
        SetRam16(base + kBeganAs + 2, static_cast<uint16_t>(index));
        SetRam16(base + kBeganAs + 4, 1);
        SetRam16(base + kHitsMade, 0);
        SetRam16(base + kHitsMade2, 0);
    }
    // The colour editor's panel (as cps2recomp's fight/colour_editor.cpp has it)
    enum Row { kRowCharacter, kRowBackground, kRowSize, kRowAnimation, kRowSet, kRowLine, kRowColour, kRowRed, kRowGreen, kRowBlue,
               kRowRandom, kRowSave, kRowLoad, kRows };
    constexpr const char *kRowNames[kRows] = {"Character", "Background", "Size", "Animation", "Set", "Line", "Colour",
                                              "Red", "Green", "Blue", "Random colours", "Save set", "Load"};
    // 3rd Strike's seven sets of a character's colours, by the button that chooses them (character select's colour byte,
    // 0-6: LP to HK seen; the seventh the game's own other)
    constexpr const char *kSetNames[] = {"LP", "MP", "HP", "LK", "MK", "HK", "Extra"};
    constexpr int kSets = 7, kLines = 8, kInLine = 64; // (player 1's colours: eight lines of 64, colour 0 of each not seen)
    constexpr int kHeldFirst = 20, kHeldEvery = 8, kHeldEveryLevel = 3; // frames a direction is held before it repeats
    constexpr int kBlinkFor = 48, kBlinkEvery = 6; // frames the colour chosen blinks for, and how fast
    constexpr int kSaveAfter = 45;                 // frames after the last change that the file is written
    constexpr int kSaidFor = 120;                  // frames a message is shown for
    constexpr int kPanelWidth = 140, kShift = 72;  // the panel's width, and how far left the character goes

    int16_t Signed16(uint32_t at) {
        return static_cast<int16_t>(Ram16(at));
    }
    bool Plain() {
        return FeatureValue("model_background") >= kCount;
    }
    // Player 2's fighter (and, on a plain colour, the stage) not drawn
    bool Hidden(const machine::Machine &board, uint32_t object) {
        const uint32_t *list = board.SpriteList();
        const bool tilemap = (list[object * 4 + 2] & 3) == 0;
        const uint32_t palette = list[object * 4] & 0x1FF;
        if (Plain() && (tilemap || palette >= 0x80)) {
            return true;
        }
        if (!tilemap && palette >= 0x10 && palette <= 0x17) {
            return true;
        }
        // (player 2's shadow: the blended objects of palette 0 under its fighter, between its objects' ends)
        if (!tilemap && palette == 0 && ((list[object * 4] >> 10) & 1)) {
            int left = 0x7FFF, right = -0x7FFF;
            for (uint32_t n = 0; n < std::min<uint32_t>(board.SpriteCount(), 0x200); n++) {
                const uint32_t p = list[n * 4] & 0x1FF;
                if ((list[n * 4 + 2] & 3) != 0 && p >= 0x10 && p <= 0x17) {
                    const int x = static_cast<int>((list[n * 4 + 1] >> 16) & 0x3FF);
                    left = std::min(left, x);
                    right = std::max(right, x + static_cast<int>(((list[n * 4 + 2] >> 16) & 0x7F) + 1));
                }
            }
            const int x = static_cast<int>((list[object * 4 + 1] >> 16) & 0x3FF);
            return left <= right && x >= left - 48 && x <= right + 16;
        }
        return false;
    }
    // Nothing drawn: the way to the round (character select, the versus screen, the entrances and the round's banners,
    // run at speed) is not shown, the picture black until the character is on its stage, framed (Veiled)
    bool HideAll(const machine::Machine &, uint32_t) {
        return true;
    }
    // Player 1's fighter (its objects' palettes 0x08-0x0F)
    bool Front(const machine::Machine &board, uint32_t object) {
        const uint32_t *list = board.SpriteList();
        const uint32_t palette = list[object * 4] & 0x1FF;
        return (list[object * 4 + 2] & 3) != 0 && palette >= 0x08 && palette <= 0x0F;
    }
    // Everything but the stage: the viewer's picture before the character is drawn over it, its shadow too (it would stay
    // where the character stands, at its own size)
    bool NotStage(const machine::Machine &board, uint32_t object) {
        const uint32_t *list = board.SpriteList();
        const bool tilemap = (list[object * 4 + 2] & 3) == 0;
        return Hidden(board, object) || Front(board, object) || (!tilemap && (list[object * 4] & 0x1FF) == 0 && ((list[object * 4] >> 10) & 1));
    }
    void ForgetViewer(bool again);
    void Begin(Machine &machine, bool again) {
        session::StartSession(machine);
        v = {};
        ForgetViewer(again);
        v.on = true;
        v.session = session::Starts(); // (another session started after it, training's: the viewer is over)
        v.character = FeatureValue("model_character");
        v.background = FeatureValue("model_background");
    }
    void Start(Machine &machine) {
        Begin(machine, false);
    }
    void StartEditor(Machine &machine) {
        Start(machine);
        v.editing = true;
    }
    // (the editor started again, as it is: another set or character)
    void RestartEditor(Machine &machine) {
        const int set = v.set, row = v.row, line = v.line, colour = v.colour, copied = v.copied;
        StartEditor(machine);
        v.set = set;
        v.row = row;
        v.line = line;
        v.colour = colour;
        v.copied = copied;
    }
} // namespace

// (colours.cpp)
std::string CharacterName(int number);
bool ColourWord(uint32_t index, uint32_t &word);
void SetCustomColour(Machine &m, const std::string &character, uint32_t index, uint16_t colour);
void SaveCustomColours(const std::string &character);
void ForgetCustomColours(const std::string &character);
void ForceCustomColours(bool on);
bool GameColourAt(uint32_t index, uint16_t &colour);
std::vector<std::string> SavedSets(const std::string &character);
bool SaveSet(const std::string &character, const std::map<uint32_t, uint16_t> &colours, std::string &saved);
bool ReadSavedSet(const std::string &character, const std::string &saved, std::map<uint32_t, uint16_t> &colours);
bool RemoveSavedSet(const std::string &character, const std::string &saved);

namespace {
    // (shown so only while the character is on its stage: the choice and the rest as they are)
    bool Showing() {
        const uint8_t state = Ram8(sfiii3::kMatchState);
        return v.on && session::InSession() && (Ram8(sfiii3::kLocked[0]) == 0xFF || Ram8(sfiii3::kLocked[1]) == 0xFF) && state >= 1 &&
               state <= 8;
    }
    // (... and the round on: the character framed, the viewer's own doings (animations, the editor's) on its record)
    bool Framed() {
        return Showing() && v.arrived;
    }
    std::string Character() {
        return CharacterName(Ram16(sfiii3::kPlayer[0] + 0x3C0));
    }
    uint32_t Index() {
        return static_cast<uint32_t>(v.line * 64 + v.colour);
    }
    void StopBlink(Machine &m) {
        if (v.blinking) {
            m.board.WriteColour(Index(), v.blinkWas);
            m.board.WriteColour(Index() + 0x200, v.blinkWas);
            v.blinking = false;
        }
    }
    // The editor's animation chosen played over and over (each time it ends, or holds, after the repeat's wait); the ones a
    // character has not got passed over in the direction the choice moved
    void Animate(Machine &m) {
        const char *name = "colours_animation";
        int choice = FeatureValue(name);
        if (choice > 0 && !AnimationOf(choice)) {
            const int way = choice >= v.choice ? 1 : -1;
            int next = choice;
            for (int n = 0; n < kLists * kMostInList && next > 0 && !AnimationOf(next); n++) {
                next += way;
                if (next > kLists * kMostInList) {
                    next = 1;
                }
            }
            choice = AnimationOf(next) ? next : 0;
            SetFeatureValue(name, choice);
        }
        v.choice = choice;
        const uint32_t base = sfiii3::kPlayer[0];
        const uint32_t animation = AnimationOf(choice);
        if (!animation) {
            v.target = 0;
            return;
        }
        m.players[0] = 0; // (the animation plays; the controls are not the character's)
        const bool startNow = animation != v.target;
        // (in place, as the CPS-2 ports' viewer shows them: a dash or a jump does not take the character, or the camera, away)
        if (startNow && v.target == 0 && v.holdX == 0) {
            v.holdX = static_cast<int16_t>(Ram16(base + sfiii3::kX));
        }
        SetRam16(base + sfiii3::kX, static_cast<uint16_t>(v.holdX));
        SetRam16(base + sfiii3::kY, 0);
        // (over: the game has gone on to another, it holds (a cell of 0xFF frames), or it has come round to its start (one
        // that repeats by itself))
        const uint16_t cell = Ram16(base + kCell);
        if (cell != v.lastCell || startNow) {
            v.cellSince = v.frames;
        }
        // (a frame held longer than kLongestFrame is the animation's end too: a knock-out's last, say, which lies there)
        const bool over = Ram32(base + kAnimation) != animation || Ram8(base + kCellLeft) >= 0xF0 || static_cast<int16_t>(cell) < static_cast<int16_t>(v.lastCell) ||
                          v.frames - v.cellSince > kLongestFrame;
        v.lastCell = cell;
        if (!startNow && over && !v.ended) {
            v.ended = true;
            v.endedAt = v.frames;
        }
        static const int kRepeat[] = {0, 60, 120, 180, 240, 300};
        const uint32_t wait = static_cast<uint32_t>(kRepeat[std::clamp(FeatureValue("model_repeat"), 0, 5)]);
        if (getenv("SFIII3_MODEL_LOG") && (startNow || v.frames % 30 == 0)) { // (debugging aid)
            fprintf(stderr, "model: frame %u choice %d animation %08X (it plays %08X, cell %u, left %u)%s\n", v.frames, choice, animation,
                    Ram32(base + kAnimation), Ram16(base + kCell), Ram8(base + kCellLeft), startNow ? " new" : "");
        }
        if (startNow || (v.ended && v.frames - v.endedAt >= wait)) {
            BeginAnimation(base, choice, animation);
            v.target = animation;
            v.ended = false;
            v.lastCell = Ram16(base + kCell); // (the frame before its first)
        }
    }

    // --- the colour editor (cps2recomp's fight/colour_editor.cpp, on 3rd Strike's colours) ---

    std::string Fit(std::string text, size_t most) {
        return text.size() <= most ? text : text.substr(0, most - 2) + "..";
    }
    constexpr size_t kValueMost = 15, kLineMost = 21; // characters: beside a row's name, and a whole line
    void Say(std::string text) {
        v.said = Fit(std::move(text), kLineMost);
        v.saidFor = kSaidFor;
    }
    std::string ShortName(const std::string &saved, size_t most) {
        const std::string prefix = Character() + " ";
        const bool own = saved.size() > prefix.size() && saved.compare(0, prefix.size(), prefix) == 0;
        return Fit(own ? saved.substr(prefix.size()) : saved, most);
    }
    // Player 1's colours that are the character's (their graphics word known): its set as it is now
    bool Known(uint32_t index) {
        uint32_t word;
        return ColourWord(index, word);
    }
    uint16_t ColourAt(Machine &m, uint32_t index) {
        return v.blinking && index == Index() ? v.blinkWas : static_cast<uint16_t>(m.board.ColourRam()[index] & 0x7FFF);
    }
    uint16_t GameColour(Machine &m, uint32_t index) {
        uint16_t colour;
        return GameColourAt(index, colour) ? colour : ColourAt(m, index);
    }
    void Put(Machine &m, uint32_t index, uint16_t colour) {
        if (Known(index)) {
            SetCustomColour(m, Character(), index, static_cast<uint16_t>(colour & 0x7FFF));
        }
    }
    void Change(Machine &m, uint16_t colour) {
        if (colour == ColourAt(m, Index())) {
            return;
        }
        StopBlink(m);
        Put(m, Index(), colour);
        v.unsaved = 0;
        v.canUndo = false;
    }
    void Save() {
        if (v.unsaved < 0) {
            return;
        }
        v.unsaved = -1;
        SaveCustomColours(Character());
        Say("Saved " + Character());
    }
    // The set's colours now (every one that is the character's), and put back
    std::map<uint32_t, uint16_t> SetNow(Machine &m) {
        std::map<uint32_t, uint16_t> colours;
        for (uint32_t index = 0; index < kLines * kInLine; index++) {
            if (index % kInLine && Known(index)) {
                colours[index] = ColourAt(m, index);
            }
        }
        return colours;
    }
    void PutSet(Machine &m, const std::map<uint32_t, uint16_t> &colours) {
        StopBlink(m);
        for (const auto &[index, colour] : colours) {
            Put(m, index, colour);
        }
    }
    void PutBack(Machine &m) {
        if (v.trying) {
            PutSet(m, v.kept);
            v.trying = false;
        }
        v.loading = 0;
    }
    void Try(Machine &m, int choice) {
        PutBack(m);
        v.loading = choice;
        if (!choice) {
            return;
        }
        v.kept = SetNow(m);
        std::map<uint32_t, uint16_t> colours;
        if (!ReadSavedSet(Character(), v.saved[static_cast<size_t>(choice - 1)], colours)) {
            Say("Cannot read it");
            return;
        }
        v.trying = true;
        PutSet(m, colours);
    }
    void Load() {
        if (!v.trying) {
            return;
        }
        v.trying = false; // (kept)
        v.unsaved = 0;
        Say("Loaded " + ShortName(v.saved[static_cast<size_t>(v.loading - 1)], kLineMost - 7));
    }
    void Delete(Machine &m) {
        if (!v.loading) {
            return;
        }
        if (v.deleteFor <= 0) {
            v.deleteFor = 90;
            Say("MK again: delete");
            return;
        }
        const std::string name = v.saved[static_cast<size_t>(v.loading - 1)];
        PutBack(m);
        v.deleteFor = 0;
        Say(RemoveSavedSet(Character(), name) ? "Deleted " + ShortName(name, kLineMost - 8) : std::string("Not deleted"));
        v.saved = SavedSets(Character());
    }
    // Every colour of the set that is seen at random (any of the board's 32 levels of each of red, green and blue)
    void Randomise(Machine &m) {
        PutBack(m);
        static std::mt19937 random(std::random_device{}());
        std::uniform_int_distribution<int> level(0, 0x7FFF);
        v.undo = SetNow(m);
        std::map<uint32_t, uint16_t> colours = v.undo;
        for (auto &[index, colour] : colours) {
            colour = static_cast<uint16_t>(level(random));
        }
        PutSet(m, colours);
        v.unsaved = 0;
        v.canUndo = true;
        Say("Random: HK undoes it");
    }
    void AskRandom(Machine &m) {
        if (v.randomFor > 0) {
            v.randomFor = 0;
            Randomise(m);
        } else {
            v.randomFor = 90;
            Say("Again: random colours");
        }
    }
    void Undo(Machine &m) {
        if (!v.canUndo) {
            return;
        }
        PutSet(m, v.undo);
        v.canUndo = false;
        v.unsaved = 0;
        Say("Random colours undone");
    }
    void ResetSet(Machine &m) {
        if (!v.editing || !Framed()) {
            return;
        }
        PutBack(m);
        std::map<uint32_t, uint16_t> colours = SetNow(m);
        for (auto &[index, colour] : colours) {
            colour = GameColour(m, index);
        }
        PutSet(m, colours);
        v.unsaved = 0;
    }
    void RandomCommand(Machine &m) {
        if (v.editing && Framed()) {
            Randomise(m);
        }
    }
    void ResetCharacter(Machine &m) {
        if (!v.editing || !Framed()) {
            return;
        }
        PutBack(m);
        ForgetCustomColours(Character()); // (every set's: the file removed)
        v.unsaved = -1;
        RestartEditor(m); // (the game's colours again, from the start of a fight)
    }
    int StepChoice(const char *name, int count, int by) {
        const int value = (std::clamp(FeatureValue(name), 0, count - 1) + by + count) % count;
        SetFeatureValue(name, value);
        return value;
    }
    int AnimationStep(int choice, int by) {
        int next = choice;
        for (int n = 0; n < kLists * kMostInList + 1; n++) {
            next += by;
            if (next > kLists * kMostInList) {
                next = 0;
            } else if (next < 0) {
                next = kLists * kMostInList;
            }
            if (next == 0 || AnimationOf(next)) {
                return next;
            }
        }
        return 0;
    }
    // Left or right on a row
    void Step(Machine &m, int by) {
        switch (v.row) {
        case kRowCharacter:
            Save();
            StepChoice("model_character", kCount, by); // (the viewer goes to the new one)
            break;
        case kRowBackground: StepChoice("model_background", kCount + kPlainCount, by); break;
        case kRowSize: StepChoice("model_size", static_cast<int>(std::size(kSizes)), by); break;
        case kRowAnimation: SetFeatureValue("colours_animation", AnimationStep(FeatureValue("colours_animation"), by)); break;
        case kRowSet:
            Save();
            v.set = (v.set + by + kSets) % kSets;
            RestartEditor(m); // (the character chosen again with that set)
            break;
        case kRowLine:
            StopBlink(m);
            v.line = (v.line + by + kLines) % kLines;
            v.blink = kBlinkFor;
            break;
        case kRowColour:
            StopBlink(m);
            v.colour = (v.colour - 1 + by + (kInLine - 1)) % (kInLine - 1) + 1;
            v.blink = kBlinkFor;
            break;
        case kRowRandom: AskRandom(m); break;
        case kRowSave: {
            std::string name;
            Say(SaveSet(Character(), SetNow(m), name) ? "Saved as " + ShortName(name, kLineMost - 9) : std::string("Not saved: no folder"));
            break;
        }
        case kRowLoad:
            if (v.saved.empty()) {
                Say("None saved yet");
            } else {
                Try(m, (v.loading + by + static_cast<int>(v.saved.size()) + 1) % (static_cast<int>(v.saved.size()) + 1));
            }
            break;
        default: {
            const int shift = 5 * (v.row - kRowRed);
            const uint16_t c = ColourAt(m, Index());
            const int level = std::clamp(((c >> shift) & 31) + by, 0, 31);
            Change(m, static_cast<uint16_t>((c & ~(31 << shift)) | (level << shift)));
            break;
        }
        }
    }

    // The panel worked with player 1's controls: up and down a row, left and right its value (held: again and again),
    // the buttons as cps2recomp's editor has them (LP copy, MP paste, HP the game's colour, HK undo random; on the Load
    // row LP loads and MK deletes)
    void Editor(Machine &m) {
        const uint16_t now = m.players[0];
        m.players[0] = 0; // (the character stands; the controls are the panel's)
        const uint16_t pressed = static_cast<uint16_t>(now & ~v.before);
        v.before = now;
        const uint16_t direction = now & (kUp | kDown | kLeft | kRight);
        v.heldFor = direction && direction == v.held ? v.heldFor + 1 : 0;
        v.held = direction;
        const int every = v.row >= kRowRed && v.row <= kRowBlue ? kHeldEveryLevel : kHeldEvery;
        const bool acts = v.heldFor == 0 || (v.heldFor >= kHeldFirst && (v.heldFor - kHeldFirst) % every == 0);
        if (direction && acts) {
            if (direction & (kUp | kDown)) {
                if (v.row == kRowLoad) {
                    if (v.trying) {
                        Say("Put back");
                    }
                    PutBack(m);
                }
                v.row = (v.row + (direction & kUp ? kRows - 1 : 1)) % kRows;
                if (v.row == kRowLoad) {
                    v.saved = SavedSets(Character());
                    v.loading = 0;
                }
            } else {
                Step(m, direction & kRight ? 1 : -1);
                if (!v.on || !v.arrived) {
                    return; // (started again)
                }
            }
        }
        v.deleteFor = std::max(v.deleteFor - 1, 0);
        v.randomFor = v.row == kRowRandom ? std::max(v.randomFor - 1, 0) : 0;
        if (v.row == kRowLoad) {
            if (pressed & kPunch1) {
                Load();
            } else if (pressed & kKick2) {
                Delete(m);
            }
        } else if (pressed & kPunch1) {
            v.copied = ColourAt(m, Index());
            Say("Copied");
        } else if ((pressed & kPunch2) && v.copied >= 0) {
            Change(m, static_cast<uint16_t>(v.copied));
        } else if (pressed & kPunch3) {
            Change(m, GameColour(m, Index()));
        } else if ((pressed & kKick1) && v.row == kRowRandom) {
            AskRandom(m);
        } else if (pressed & kKick3) {
            Undo(m);
        }
        if (v.unsaved >= 0 && ++v.unsaved >= kSaveAfter) {
            Save();
        }
        v.saidFor = std::max(v.saidFor - 1, 0);
        // (the colour chosen blinks white and black for a moment, so that it is found on the character)
        StopBlink(m);
        if (v.blink > 0) {
            v.blink--;
            if ((v.blink / kBlinkEvery) % 2 == 1) {
                v.blinkWas = static_cast<uint16_t>(m.board.ColourRam()[Index()]);
                const uint16_t flash = ((v.blink / (2 * kBlinkEvery)) % 2) ? 0x0000 : 0x7FFF;
                m.board.WriteColour(Index(), flash);
                m.board.WriteColour(Index() + 0x200, flash);
                v.blinking = true;
            }
        }
    }

    // The panel over the right of the picture (the board's colours: 15 bits, red the lowest five)
    recomp::text::Color Shown(uint16_t c) {
        return {static_cast<uint8_t>((c & 31) * 255 / 31), static_cast<uint8_t>(((c >> 5) & 31) * 255 / 31),
                static_cast<uint8_t>(((c >> 10) & 31) * 255 / 31), 255};
    }
    void DrawPanel(Machine &m) {
        using recomp::text::Color;
        const int width = m.PictureWidth(), height = Video::kHeight;
        const recomp::text::Canvas canvas{m.Picture(), width, height};
        const Color white{255, 255, 255, 255}, dim{150, 150, 170, 255}, black{0, 0, 0, 255};
        const int x = width - kPanelWidth - 4, right = width - 10;
        int y = 6;
        canvas.Fill(static_cast<float>(x), 4, kPanelWidth, static_cast<float>(height - 8), {18, 20, 30, 235});
        auto text = [&](int at, int row, const char *str, Color c, int align) {
            const float w = recomp::text::TextWidth(str, 1);
            canvas.Text(align < 0 ? static_cast<float>(at) : static_cast<float>(at) - w, static_cast<float>(row), 1, 0, c, str);
        };
        text(x + 6, y + 2, "COLOUR EDITOR", white, -1);
        y += 13;
        const uint16_t colour = ColourAt(m, Index());
        for (int row = 0; row < kRows; row++) {
            const bool chosen = row == v.row;
            if (chosen) {
                canvas.Fill(static_cast<float>(x + 2), static_cast<float>(y - 1), kPanelWidth - 4, 10, {64, 70, 110, 255});
            }
            text(x + 6, y, kRowNames[row], chosen ? white : dim, -1);
            std::string value;
            switch (row) {
            case kRowCharacter: value = Character(); break;
            case kRowBackground: {
                const int background = FeatureValue("model_background");
                value = background >= kCount ? kPlainNames[std::min(background - kCount, kPlainCount - 1)] : Fit(kCharacters[background] + std::string("'s"), kValueMost);
                break;
            }
            case kRowSize: {
                char size[16];
                snprintf(size, sizeof(size), "%gx", kSizes[std::clamp(FeatureValue("model_size"), 0, static_cast<int>(std::size(kSizes)) - 1)]);
                value = size;
                break;
            }
            case kRowAnimation: {
                const int choice = FeatureValue("colours_animation");
                char name[16];
                snprintf(name, sizeof(name), "%c%d", 'A' + (choice - 1) / kMostInList, (choice - 1) % kMostInList);
                value = choice <= 0 ? "Standing" : name;
                break;
            }
            case kRowSet: value = kSetNames[v.set]; break;
            case kRowLine: value = std::to_string(v.line + 1); break;
            case kRowColour: value = std::to_string(v.colour) + (Known(Index()) ? "" : " (not its)"); break;
            case kRowRandom:
            case kRowSave: value = chosen ? "< >" : ""; break;
            case kRowLoad:
                value = v.loading ? ShortName(v.saved[static_cast<size_t>(v.loading - 1)], kValueMost) : !chosen ? "" : v.saved.empty() ? "none saved" : "< >";
                break;
            default: {
                // a bar of 32 levels, and the level
                const int part = row - kRowRed, level = (colour >> (5 * part)) & 31;
                const Color fill = part == 0 ? Color{230, 60, 60, 255} : part == 1 ? Color{60, 200, 80, 255} : Color{70, 110, 240, 255};
                const int barX = x + 52;
                canvas.Fill(static_cast<float>(barX), static_cast<float>(y + 1), 64, 6, {50, 52, 64, 255});
                canvas.Fill(static_cast<float>(barX), static_cast<float>(y + 1), static_cast<float>(2 * (level + 1)), 6, fill);
                value = std::to_string(level);
                break;
            }
            }
            text(right, y, value.c_str(), chosen ? white : dim, 1);
            y += 10;
        }
        // The line's colours (two rows of 32), the one chosen marked
        y += 3;
        for (int n = 0; n < kInLine; n++) {
            const int sx = x + 6 + (n % 32) * 4, sy = y + (n / 32) * 8;
            const bool here = n == v.colour;
            canvas.Fill(static_cast<float>(sx), static_cast<float>(sy), 4, 7, Shown(ColourAt(m, static_cast<uint32_t>(v.line * kInLine + n))));
            if (here) {
                canvas.Fill(static_cast<float>(sx), static_cast<float>(sy + 7), 4, 1, white);
                canvas.Fill(static_cast<float>(sx), static_cast<float>(sy - 1), 4, 1, white);
            }
        }
        y += 18;
        // The colour chosen, large, with its value and the game's (and the one copied with LP)
        canvas.Fill(static_cast<float>(x + 6), static_cast<float>(y), 26, 18, Shown(colour));
        char hex[16];
        snprintf(hex, sizeof(hex), "#%02X%02X%02X", (colour & 31) * 255 / 31, ((colour >> 5) & 31) * 255 / 31, ((colour >> 10) & 31) * 255 / 31);
        text(x + 38, y + 1, hex, white, -1);
        text(x + 38, y + 11, "game", dim, -1);
        canvas.Fill(static_cast<float>(x + 64), static_cast<float>(y + 11), 10, 8, Shown(GameColour(m, Index())));
        if (v.copied >= 0) {
            text(x + 80, y + 11, "copy", dim, -1);
            canvas.Fill(static_cast<float>(x + 106), static_cast<float>(y + 11), 10, 8, Shown(static_cast<uint16_t>(v.copied)));
        }
        y += 22;
        const char *const help[] = {"Arrows: choose/change", "LP copy  MP paste",
                                    v.canUndo ? "HK undo random" : v.row == kRowRandom ? "LK twice: random" : "HP game's colour"};
        const char *const loadHelp[] = {"Left/Right: try one", "LP load it  MK delete", "Up/Down: put it back"};
        const char *const *lines = v.row == kRowLoad ? loadHelp : help;
        for (int n = 0; n < 2; n++) {
            text(x + 6, y + 10 * n, lines[n], dim, -1);
        }
        if (v.saidFor > 0) {
            text(x + 6, y + 20, v.said.c_str(), white, -1);
        } else if (v.unsaved >= 0) {
            text(x + 6, y + 20, "Saving...", dim, -1);
        } else {
            text(x + 6, y + 20, lines[2], dim, -1);
        }
    }
} // namespace

// --- The viewer ---
// (neogecomp's, by way of cps2recomp's model/model.cpp: a panel worked with player 1's controls, the animation gone
// through by the viewer itself, a frame at a time if wanted, and saved as pictures)
namespace {
    constexpr int kFramesASecond = 60;
    constexpr int kSettledFor = 24;                    // frames a character or stage chosen is left alone before it is gone to
    constexpr int kFasterAfter = 90, kFasterEvery = 3; // a direction held for longer still
    constexpr int kHintFor = 4 * kFramesASecond, kSavedFor = 4 * kFramesASecond;
    constexpr int kHeldFrame = kFramesASecond;         // frames a frame the game holds for good is shown for
    constexpr int kMostFrames = 256, kMostSteps = 4096;
    constexpr int kSettleFrames = 3;                   // frames each frame is shown for before its picture is taken
    constexpr int kSheetAcross = 8;
    constexpr int kPanelShift = 44, kPictureShift = 96, kPanStep = 3; // (as cps2recomp's)
    constexpr int kExportSizes[] = {1, 2, 3, 4, 6, 8, 12, 16};
    constexpr int kSlowBy[] = {1, 2, 4, 8}, kRepeat[] = {0, 60, 120, 180, 240, 300};
    constexpr uint32_t kKey = 0x030201;                // a colour the board has not got (its levels are 8 apart): nothing drawn

    template<size_t N> int Pick(const int (&from)[N], int value) {
        return from[std::clamp(value, 0, static_cast<int>(N) - 1)];
    }

    struct AnimationFrame {
        int choice;    // the animation it is in (another's, where the one shown goes on into it)
        int cell;      // its place there, in longs
        int time;      // frames it is shown for
        uint32_t at;   // its address
    };
    struct Viewer {
        int choice = 0; // the animation shown (0: standing)
        std::vector<AnimationFrame> frames;
        int from = 0, frame = 0, left = 0, held = 0; // where it goes on from after its last; shown; its time left; the last's hold
        std::vector<int> all;                        // every animation the character has
        int standing = 0;                            // the one it stood in before the first
        int named = 0, changedFor = 0;
        int background = 0; // the background shown (a plain colour needs no other stage)
        int exportWanted = 0, saving = -1, settle = 0; // (1: the picture, 2: the animation; the frame being taken, and for how long yet)
        std::string said;
        int saidFor = 0;
        std::vector<uint32_t> model; // the character by itself, as last drawn (kKey: nothing), and where it stood
        int width = 0, anchorX = 0, anchorY = 0;
        bool seen = false;
        uint32_t placed = 0; // the frame last put in the character's record
    } w;
    enum ViewerRow { kViewCharacter, kViewBackground, kViewSize, kViewAnimation, kViewFrame, kViewAll, kViewSpeed, kViewRepeat, kViewPicture,
                     kViewSave, kViewRows };
    // What the player does with the panel, kept as the viewer begins again with another character
    struct Ui {
        bool playing = false, paused = false, hidden = false; // (playing: the controls are the character's)
        int row = kViewAnimation;
        int panX = 0, panY = 0;
        uint32_t before = ~0u, way = 0;
        int wayFor = 0, hintFor = 0;
    } ui;

    // The animation's frames, as the game's char_move goes through them: a cell's first word is the frames it is shown
    // for (its high byte) or, below 0x100, a command. What the commands do was seen from the game running them: 1 and 2
    // go back to the start; 3 and 4 on to an animation (its list, its place there, the frame from 1); 5 the same, to come
    // back at 6; 12 and 13 go round what is between them so many times; 49 and 50 so many frames on or back; 25 and 69
    // leave it for a place noted before. The others (sounds, speeds, tests of the lever and of the fight) go on to the
    // next cell: a test is taken as failed, as it is with nobody playing.
    std::vector<AnimationFrame> FramesOf(int choice, int &from) {
        std::vector<AnimationFrame> frames;
        from = 0;
        struct Place {
            int choice, cell;
        };
        std::vector<Place> back;
        struct Round {
            int choice, cell, left;
        };
        std::vector<Round> rounds;
        const auto animationOf = [](int c) {
            const uint32_t list = Ram32(sfiii3::kPlayer[0] + 0x1AC + 4 * static_cast<uint32_t>((c - 1) / kMostInList));
            return Peek32(list + 4 * static_cast<uint32_t>((c - 1) % kMostInList));
        };
        int cell = 0;
        uint32_t animation = AnimationOf(choice);
        int size = animation ? Peek16(animation - 8) : 0;
        for (int steps = 0; animation && steps < kMostSteps && static_cast<int>(frames.size()) < kMostFrames; steps++) {
            const uint32_t at = animation + static_cast<uint32_t>(cell) * 4;
            const uint16_t word = Peek16(at);
            if (word >= 0x100) {
                const auto seen = rounds.empty() && back.empty() ? std::find_if(frames.begin(), frames.end(), [&](const AnimationFrame &s) { return s.at == at; }) : frames.end();
                if (seen != frames.end()) {
                    from = static_cast<int>(seen - frames.begin()); // (round again, from there)
                    break;
                }
                static const bool quick = getenv("SFIII3_REPORT_MODEL") != nullptr; // (the check: only as long as it takes to be seen)
                const int time = quick ? std::min(word >> 8, 3) : word >> 8;
                const bool holds = word >= 0xF000;
                frames.push_back({choice, cell, holds && !quick ? kHeldFrame : time, at});
                if (holds) {
                    break; // (held for good)
                }
                cell += size;
                continue;
            }
            const int a = Peek16(at + 2), b = Peek16(at + 4), c = Peek16(at + 6);
            const auto go = [&](int list, int index, int frame) {
                const int to = list * kMostInList + index + 1;
                const uint32_t lists = list < kLists ? Ram32(sfiii3::kPlayer[0] + 0x1AC + 4 * static_cast<uint32_t>(list)) : 0;
                if (lists < 0x06000000u || index >= ListCount(lists)) {
                    return false;
                }
                choice = to;
                animation = animationOf(to);
                size = Peek16(animation - 8);
                cell = std::max(frame - 1, 0) * size;
                return size == 2 || size == 4 || size == 6;
            };
            bool on = true;
            switch (word) {
            case 1:
            case 2:
            case 25:
            case 69: on = false; break;
            case 3:
            case 4: on = go(a, b, c); break;
            case 5:
                back.push_back({choice, cell + size});
                on = back.size() < 8 && go(a, b, c);
                break;
            case 6:
                if (back.empty()) {
                    on = false;
                    break;
                }
                choice = back.back().choice;
                cell = back.back().cell;
                back.pop_back();
                animation = animationOf(choice);
                size = Peek16(animation - 8);
                break;
            case 12:
                cell += size;
                rounds.push_back({choice, cell, c - 1});
                break;
            case 13:
                if (!rounds.empty() && rounds.back().choice == choice && rounds.back().left-- > 0) {
                    cell = rounds.back().cell;
                } else {
                    if (!rounds.empty()) {
                        rounds.pop_back();
                    }
                    cell += size;
                }
                break;
            case 49: cell += c * size; break;
            case 50:
                cell -= c * size;
                on = cell >= 0;
                break;
            default: cell += size; break;
            }
            if (!on) {
                break;
            }
        }
        return frames;
    }

    // An animation is one of the character's if it has frames
    int NextAnimation(int choice, int by) {
        if (w.all.empty()) {
            return 0;
        }
        const auto at = std::lower_bound(w.all.begin(), w.all.end(), choice);
        if (by > 0) {
            const auto next = at != w.all.end() && *at == choice ? at + 1 : at;
            return next == w.all.end() ? w.all.front() : *next;
        }
        return at == w.all.begin() ? w.all.back() : *(at - 1);
    }
    std::string AnimationName(int choice) {
        return std::string(1, static_cast<char>('A' + (choice - 1) / kMostInList)) + std::to_string((choice - 1) % kMostInList);
    }
    int SlowBy() {
        return Pick(kSlowBy, FeatureValue("model_speed"));
    }
    // (for this run only, as the panel changes them many times a second: nothing is written)
    void SetChoice(const char *name, int value) {
        SetFeatureForNow(name, value);
    }

    void Take(int choice) {
        const uint32_t base = sfiii3::kPlayer[0];
        if (!w.choice && !w.standing) {
            w.standing = static_cast<int16_t>(Ram16(base + kRoutine)) * kMostInList + static_cast<int16_t>(Ram16(base + kIndex)) + 1;
        }
        const bool was = w.choice != 0;
        w.frames.clear();
        w.frame = w.from = w.left = w.held = 0;
        w.choice = 0;
        if (choice) {
            w.frames = FramesOf(choice, w.from);
        }
        if (!w.frames.empty()) {
            w.choice = choice;
            w.left = w.frames[0].time;
            w.named = static_cast<int>(kNamedFor);
        } else if (const uint32_t standing = was ? AnimationOf(w.standing) : 0) {
            BeginAnimation(base, w.standing, standing); // (back to standing)
        }
    }
    // The frame put in the character's record, if it is not the one there: the one before it as if just over, so that the
    // game's char_move takes it up, with all that comes with it; and then held there
    void PutFrame() {
        const uint32_t base = sfiii3::kPlayer[0];
        // (in place, and facing right: a dash or a jump does not take the character, or the camera, away, and a throw does not
        // turn it round, where it would have player 2's palettes; nor is it cancelled into anything)
        SetRam8(base + kFacing, 1);
        SetRam16(base + sfiii3::kX, static_cast<uint16_t>(v.holdX));
        SetRam16(base + sfiii3::kY, 0);
        SetRam8(base + kCellType, 0);
        SetRam8(base + kCellCancel, 0);
        SetRam16(base + kCellCancels, 0);
    }
    // The game's own char_move, about to go on a frame with an animation: with the character shown, the viewer's frame is what
    // it finds. One not there yet is put before it, to be taken up now; one that is, is kept (its time never up). So whatever
    // the game has done with the record since (another animation begun in it, a light attack sent back to its start), the
    // frame shown is the viewer's. A hook, and not in the rewrites, which do not run with the arcade timing on.
    void AnimationHook(Guest &g) {
        const uint32_t base = sfiii3::kPlayer[0];
        if (g.R(4) != base || !w.choice || !v.arrived || v.editing || !ModelViewerOn()) {
            return;
        }
        const AnimationFrame &shown = w.frames[static_cast<size_t>(w.frame)];
        const uint32_t animation = Peek32(Ram32(base + 0x1AC + 4 * static_cast<uint32_t>((shown.choice - 1) / kMostInList)) +
                                          4 * static_cast<uint32_t>((shown.choice - 1) % kMostInList));
        const bool here = Ram32(base + kAnimation) == animation;
        SetRam8(base + kNextFrame, 0);
        SetRam8(base + kAfterHitStopOk, 0); // (the animation a move goes on with after its hit's stop)
        if (here && w.placed == shown.at && static_cast<int16_t>(Ram16(base + kCell)) == shown.cell) {
            SetRam8(base + kCellLeft, 2);
            return;
        }
        if (!here) {
            BeginAnimation(base, shown.choice, animation);
        }
        w.placed = shown.at;
        SetRam16(base + kCell, static_cast<uint16_t>(shown.cell - static_cast<int16_t>(Ram16(base + kFrameSize))));
        SetRam8(base + kCellLeft, 1);
    }
    // Player 2's fighter, kept unseen beside the character, is met by nothing of the character's (an attack that hit it would
    // stop them both). Lifts of their own beside the rewrites' own test for it (fight_hits.cpp), as with the arcade timing on
    // the rewrites do not run. (false: the game's own test)
    bool Unmet(Guest &g) {
        if ((g.R(4) != sfiii3::kPlayer[1] && g.R(5) != sfiii3::kPlayer[1]) || !ModelViewerOn()) {
            return false;
        }
        g.R(0) = 0;
        g.Return(20);
        return true;
    }
    void ShowAnimation(Machine &m, bool ahead) {
        const bool all = FeatureOn("model_all") && !ui.playing;
        const int slowBy = SlowBy();
        if (w.saving >= 0) {
            w.frame = w.saving; // (being saved: a frame after another, each until its picture is taken)
        } else if (!ahead) {
            int choice = ui.playing ? 0 : std::clamp(FeatureValue("model_animation"), 0, kLists * kMostInList);
            // (one the character has not got: the next it has; "Play all" with nothing chosen: the first)
            if (choice ? !std::binary_search(w.all.begin(), w.all.end(), choice) : all) {
                choice = NextAnimation(choice, 1);
                SetChoice("model_animation", choice);
            }
            if (choice != w.choice) {
                Take(choice);
                w.left *= slowBy;
            } else if (w.choice && !ui.paused) {
                const auto go = [&](int frame) {
                    w.frame = frame;
                    w.left = w.frames[static_cast<size_t>(frame)].time * slowBy;
                };
                w.left = std::min(w.left, w.frames[static_cast<size_t>(w.frame)].time * slowBy); // (made faster in its middle)
                const int wait = Pick(kRepeat, FeatureValue("model_repeat"));
                const auto over = [&] {
                    if (all) {
                        choice = NextAnimation(choice, 1);
                        SetChoice("model_animation", choice);
                        Take(choice);
                        w.left *= slowBy;
                    } else {
                        go(wait ? 0 : w.from);
                    }
                };
                if (w.held > 0) {
                    if (--w.held == 0) {
                        over();
                    }
                } else if (--w.left <= 0) {
                    if (w.frame + 1 < static_cast<int>(w.frames.size())) {
                        go(w.frame + 1);
                    } else if (wait) {
                        w.held = wait;
                    } else {
                        over();
                    }
                }
            }
        }
        if (w.choice) {
            PutFrame();
            m.players[0] = 0; // (the controls would start moves of the game's own)
        }
    }

    // --- the panel ---
    int ChoiceCount(const char *name) {
        for (const Feature &feature : TheGame().features) {
            if (!strcmp(feature.name, name)) {
                return feature.choices.empty() ? 2 : static_cast<int>(feature.choices.size());
            }
        }
        return 1;
    }
    std::string ChoiceName(const char *name) {
        const int value = FeatureValue(name);
        for (const Feature &feature : TheGame().features) {
            if (!strcmp(feature.name, name) && !feature.choices.empty()) {
                return feature.choices[static_cast<size_t>(std::clamp(value, 0, static_cast<int>(feature.choices.size()) - 1))];
            }
        }
        return value ? "On" : "Off";
    }
    void Turn(const char *name, int by) {
        const int count = ChoiceCount(name);
        SetChoice(name, ((FeatureValue(name) + by) % count + count) % count);
    }
    // The size chosen, by its place from the smallest, and another
    void TurnSize(int by) {
        const auto place = [](double size) { return static_cast<int>(std::count_if(std::begin(kSizes), std::end(kSizes), [&](double s) { return s < size; })); };
        const int count = static_cast<int>(std::size(kSizes));
        const int wanted = std::clamp(place(kSizes[std::clamp(FeatureValue("model_size"), 0, count - 1)]) + by, 0, count - 1);
        for (int n = 0; n < count; n++) {
            if (place(kSizes[n]) == wanted) {
                SetChoice("model_size", n);
            }
        }
    }
    void ChangeRow(int row, int by) {
        switch (row) {
        case kViewCharacter: Turn("model_character", by); break;
        case kViewBackground: Turn("model_background", by); break;
        case kViewSize: TurnSize(by); break;
        case kViewAnimation:
            // (standing is before the first and after the last)
            if (!w.all.empty()) {
                const int count = static_cast<int>(w.all.size()) + 1;
                const int now = w.choice ? static_cast<int>(std::lower_bound(w.all.begin(), w.all.end(), w.choice) - w.all.begin()) + 1 : 0;
                const int next = ((now + by) % count + count) % count;
                SetChoice("model_animation", next ? w.all[static_cast<size_t>(next) - 1] : 0);
            }
            break;
        case kViewFrame:
            if (w.choice) {
                const int count = static_cast<int>(w.frames.size());
                ui.paused = true;
                w.held = 0;
                w.frame = ((w.frame + by) % count + count) % count;
                w.left = w.frames[static_cast<size_t>(w.frame)].time * SlowBy();
            }
            break;
        case kViewAll: Turn("model_all", by); break;
        case kViewSpeed: Turn("model_speed", by); break;
        case kViewRepeat: Turn("model_repeat", by); break;
        default: break;
        }
    }
    void Centre() {
        const int middle = (Signed16(sfiii3::kCameraLeft[0]) + Signed16(sfiii3::kCameraRight[0])) / 2;
        SetRam16(sfiii3::kPlayer[0] + sfiii3::kX, static_cast<uint16_t>(middle - kBeside / 2));
        v.holdX = static_cast<int16_t>(middle - kBeside / 2);
    }

    // Player 1's controls, a frame of them: the panel's, or none of them while the character is being played
    void Steer(Machine &m) {
        const uint32_t held = m.players[0], pressed = held & ~ui.before;
        ui.before = held;
        ui.hintFor = std::max(ui.hintFor - 1, 0);
        m.players[0] &= static_cast<uint16_t>(~kStart); // (never the game's)
        if (w.saving >= 0) {
            return;
        }
        if (pressed & kStart) {
            ui.playing = !ui.playing;
            ui.paused = false;
            ui.hintFor = kHintFor;
            m.players[0] = 0;
            if (!ui.playing) {
                v.holdX = Signed16(sfiii3::kPlayer[0] + sfiii3::kX); // (shown where it was left)
            }
        }
        if (ui.playing) {
            return;
        }
        const uint32_t stick = held & (kUp | kDown | kLeft | kRight);
        if (held & kPunch2) {
            // (held: the stick moves the view)
            const int most = static_cast<int>(120 * kSizes[std::clamp(FeatureValue("model_size"), 0, static_cast<int>(std::size(kSizes)) - 1)]);
            ui.panX = std::clamp(ui.panX + (stick & kRight ? -kPanStep : stick & kLeft ? kPanStep : 0), -most, most);
            ui.panY = std::clamp(ui.panY + (stick & kDown ? -kPanStep : stick & kUp ? kPanStep : 0), -most, most);
            ui.way = stick;
            ui.wayFor = 0;
            return;
        }
        if (pressed & kKick1) {
            ui.hidden = !ui.hidden;
            ui.hintFor = kHintFor;
        }
        if (pressed & kPunch3) {
            ui.panX = ui.panY = 0;
            Centre();
        }
        const bool shown = !ui.hidden;
        if (pressed & kPunch1) {
            if (shown && ui.row == kViewPicture) {
                w.exportWanted = 1;
            } else if (shown && ui.row == kViewSave) {
                w.exportWanted = 2;
            } else if (w.choice) {
                ui.paused = !ui.paused;
            }
        }
        // (one direction at a time: at a press, and again while held, faster after a while)
        const bool one = stick == kUp || stick == kDown || stick == kLeft || stick == kRight;
        const bool fresh = one && stick != ui.way;
        ui.wayFor = one && !fresh ? ui.wayFor + 1 : 0;
        ui.way = stick;
        const int every = ui.wayFor >= kFasterAfter ? kFasterEvery : kHeldEvery;
        if (!fresh && !(one && ui.wayFor >= kHeldFirst && (ui.wayFor - kHeldFirst) % every == 0)) {
            return;
        }
        const int across = stick == kRight ? 1 : stick == kLeft ? -1 : 0, down = stick == kDown ? 1 : stick == kUp ? -1 : 0;
        if (!shown) {
            ChangeRow(across ? (ui.paused ? kViewFrame : kViewAnimation) : kViewSize, across ? across : -down);
        } else if (across) {
            ChangeRow(ui.row, across);
        } else {
            do { // (past the rows with nothing to change just now)
                ui.row = (ui.row + down + kViewRows) % kViewRows;
            } while (!w.choice && (ui.row == kViewFrame || ui.row == kViewSave));
        }
    }

    void MakePanel() {
        model::Panel p;
        p.shown = !ui.playing && !ui.hidden;
        if (w.saidFor > 0) {
            p.note = w.said;
        }
        if (ui.playing) {
            if (ui.hintFor) {
                p.hints = {{"START", "Back to the viewer"}};
            }
        } else if (!p.shown) {
            if (ui.hintFor) {
                p.hints = {{"LK", "Panel"}, {"<>", ui.paused ? "Frame" : "Animation"}, {"^v", "Size"}, {"LP", ui.paused ? "Play" : "Pause"}};
            }
            if (w.named > 0 && w.choice && p.note.empty()) {
                p.note = AnimationName(w.choice);
            }
        } else {
            const bool save = ui.row == kViewPicture || ui.row == kViewSave;
            p.hints = {{"LP", save ? "Save" : ui.paused ? "Play" : "Pause"}, {"MP+stick", "Move"}, {"HP", "Centre"}, {"LK", "Hide"}, {"START", "Control them"}};
            p.title = "Model viewer";
            std::string frame = "-";
            if (w.choice) {
                frame = std::to_string(w.frame + 1) + "/" + std::to_string(w.frames.size()) + "  " +
                        std::to_string(w.frames[static_cast<size_t>(w.frame)].time) + "f" + (ui.paused ? "  Paused" : "");
                for (const AnimationFrame &f : w.frames) {
                    p.times.push_back(f.time);
                }
                p.frame = w.frame;
                p.paused = ui.paused;
            }
            p.chosen = ui.row;
            p.rows.resize(kViewRows);
            const int place = static_cast<int>(std::lower_bound(w.all.begin(), w.all.end(), w.choice) - w.all.begin()) + 1;
            p.rows[kViewCharacter] = {"Character", ChoiceName("model_character")};
            p.rows[kViewBackground] = {"Background", ChoiceName("model_background")};
            p.rows[kViewSize] = {"Size", ChoiceName("model_size")};
            p.rows[kViewAnimation] = {"Animation", w.choice ? AnimationName(w.choice) + "  " + std::to_string(place) + "/" + std::to_string(w.all.size()) : "Standing", false, true};
            p.rows[kViewFrame] = {"Frame", frame, !w.choice};
            p.rows[kViewAll] = {"Play all", ChoiceName("model_all")};
            p.rows[kViewSpeed] = {"Speed", ChoiceName("model_speed")};
            p.rows[kViewRepeat] = {"Repeat after", ChoiceName("model_repeat")};
            p.rows[kViewPicture] = {"Save picture", "", false, true};
            p.rows[kViewSave] = {"Save animation", "", !w.choice};
            for (const auto &[row, choice] : {std::pair{kViewCharacter, "model_character"}, {kViewBackground, "model_background"}, {kViewSize, "model_size"},
                                              {kViewAnimation, "model_animation"}, {kViewAll, "model_all"}, {kViewSpeed, "model_speed"},
                                              {kViewRepeat, "model_repeat"}}) {
                p.rows[static_cast<size_t>(row)].changed = FeatureValue(choice) != 0;
            }
            p.rows[kViewFrame].changed = w.choice && ui.paused;
        }
        model::ShownPanel() = std::move(p);
    }

    // --- the exports: the picture shown, or every frame of the animation, as files in the player's folder ---
    struct Taken {
        std::vector<uint32_t> pixels;
        int anchorX, anchorY, time;
        uint32_t at;
    };
    std::vector<Taken> g_taken;
    std::mutex g_sayLock;
    std::string g_toSay;
    bool g_saying = false;
    std::atomic<bool> g_writing{false}; // (an export's files are being written)
    void SaySaved(const std::string &text) {
        const std::lock_guard<std::mutex> lock(g_sayLock);
        g_toSay = text;
        g_saying = true;
        fprintf(stderr, "model viewer: %s\n", text.c_str());
    }
    void TakeSaid() {
        const std::lock_guard<std::mutex> lock(g_sayLock);
        if (g_saying) {
            w.said = g_toSay;
            w.saidFor = g_writing ? 1 << 30 : kSavedFor; // ("saving" stays until it is done)
            g_saying = false;
        }
    }
    std::string ExportFolder() {
        const std::string &settings = SettingsPath();
        const size_t slash = settings.find_last_of("/\\");
        return (slash == std::string::npos ? "" : settings.substr(0, slash + 1)) + "exports/";
    }
    std::filesystem::path PathOf(const std::string &text) {
        return std::filesystem::path(std::u8string(text.begin(), text.end()));
    }
    std::string ExportName() {
        return std::string(kCharacters[std::clamp(v.character, 0, kCount - 1)]) + (w.choice ? " " + AnimationName(w.choice) : "");
    }
    // A name of its own under exports/ ("name", or "name 2" and on if there is one already)
    std::string NewName(const std::string &name, const char *ending) {
        std::error_code error;
        std::string file = name;
        for (int n = 2; std::filesystem::exists(PathOf(ExportFolder() + file + ending), error); n++) {
            file = name + " " + std::to_string(n);
        }
        return file;
    }
    // Frames taken as pictures of one size, the character standing in the same place in each: as small as holds them all
    std::vector<image_files::Picture> Cut(const std::vector<Taken> &taken, int width, int &anchorX, int &anchorY) {
        const int height = Video::kHeight;
        int left = 1 << 20, top = 1 << 20, right = -(1 << 20), bottom = -(1 << 20); // (from the anchor)
        for (const Taken &one : taken) {
            for (int y = 0; y < height; y++) {
                for (int x = 0; x < width; x++) {
                    if (one.pixels[static_cast<size_t>(y) * width + x] != kKey) {
                        left = std::min(left, x - one.anchorX);
                        right = std::max(right, x - one.anchorX);
                        top = std::min(top, y - one.anchorY);
                        bottom = std::max(bottom, y - one.anchorY);
                    }
                }
            }
        }
        std::vector<image_files::Picture> pictures;
        if (right < left) {
            return pictures; // (nothing drawn in any of them)
        }
        anchorX = -left;
        anchorY = -top;
        for (const Taken &one : taken) {
            image_files::Picture picture;
            picture.width = right - left + 1;
            picture.height = bottom - top + 1;
            picture.pixels.assign(static_cast<size_t>(picture.width) * picture.height, 0);
            for (int y = 0; y < picture.height; y++) {
                const int fromY = y + top + one.anchorY;
                for (int x = 0; x < picture.width; x++) {
                    const int fromX = x + left + one.anchorX;
                    if (fromX < 0 || fromX >= width || fromY < 0 || fromY >= height) {
                        continue;
                    }
                    if (const uint32_t pixel = one.pixels[static_cast<size_t>(fromY) * width + fromX]; pixel != kKey) {
                        picture.pixels[static_cast<size_t>(y) * picture.width + x] = (pixel & 0xFFFFFFu) | 0xFF000000u;
                    }
                }
            }
            pictures.push_back(std::move(picture));
        }
        return pictures;
    }
    int ExportSize() {
        return Pick(kExportSizes, FeatureValue("model_export_size"));
    }
    void ExportPicture() {
        int anchorX = 0, anchorY = 0;
        const std::vector<image_files::Picture> pictures = Cut({{w.model, w.anchorX, w.anchorY, 1, 0}}, w.width, anchorX, anchorY);
        if (pictures.empty()) {
            SaySaved("NOTHING TO SAVE: THE CHARACTER IS NOT SHOWN");
            return;
        }
        std::error_code error;
        std::filesystem::create_directories(PathOf(ExportFolder()), error);
        const std::string file = NewName(ExportName(), ".png"), path = ExportFolder() + file;
        const int size = ExportSize();
        bool ok = image_files::WritePng(path + ".png", pictures[0], size);
        const bool svg = FeatureOn("export_svg"); // (the Game page's SVG pictures too)
        if (svg) {
            ok = image_files::WriteSvg(path + ".svg", pictures[0], pictures[0].width * size, pictures[0].height * size) && ok;
        }
        SaySaved(ok ? "SAVED  exports/" + file + (svg ? ".png .svg" : ".png") : "NOT SAVED");
    }
    // The frames taken, written on a thread of their own: at the larger sizes they take a while, and the viewer goes on
    void ExportAnimation() {
        int anchorX = 0, anchorY = 0;
        std::vector<image_files::Picture> pictures = Cut(g_taken, w.width, anchorX, anchorY);
        if (pictures.empty()) {
            SaySaved("NOTHING TO SAVE: THE CHARACTER IS NOT DRAWN IN IT");
            return;
        }
        const std::string name = ExportName(), folderName = NewName(name, ""), folder = ExportFolder() + folderName + "/";
        std::error_code error;
        std::filesystem::create_directories(PathOf(folder), error);
        if (error) {
            SaySaved("NOT SAVED: NO FOLDER");
            return;
        }
        // (the animated files play at the viewer's speed; the frames' own times, in animation.json, stay the game's)
        const int slowBy = SlowBy(), size = ExportSize(), count = static_cast<int>(pictures.size());
        std::vector<int> times;
        std::string list;
        for (size_t n = 0; n < pictures.size(); n++) {
            times.push_back(g_taken[n].time * slowBy);
            char line[160];
            snprintf(line, sizeof(line), "%s    {\"file\": \"frame %02d.png\", \"time\": %d, \"address\": \"0x%08X\"}", n ? ",\n" : "", static_cast<int>(n),
                     g_taken[n].time, g_taken[n].at);
            list += line;
        }
        g_taken.clear();
        const int across = std::min(count, kSheetAcross), wide = pictures[0].width, tall = pictures[0].height;
        image_files::Picture sheet;
        sheet.width = wide * across;
        sheet.height = tall * ((count + kSheetAcross - 1) / kSheetAcross);
        sheet.pixels.assign(static_cast<size_t>(sheet.width) * sheet.height, 0);
        for (int n = 0; n < count; n++) {
            for (int y = 0; y < tall; y++) {
                std::copy_n(&pictures[static_cast<size_t>(n)].pixels[static_cast<size_t>(y) * wide], wide,
                            &sheet.pixels[static_cast<size_t>(n / kSheetAcross * tall + y) * sheet.width + n % kSheetAcross * wide]);
            }
        }
        char head[384];
        snprintf(head, sizeof(head),
                 "  \"frames per second\": 60,\n  \"animated files slowed by\": %d,\n  \"scale\": %d,\n  \"width\": %d,\n  \"height\": %d,\n"
                 "  \"anchor\": {\"x\": %d, \"y\": %d},\n  \"sheet columns\": %d,\n  \"frames\": [\n",
                 slowBy, size, wide * size, tall * size, anchorX * size, anchorY * size, across);
        const std::string json = "{\n  \"character\": \"" + std::string(kCharacters[std::clamp(v.character, 0, kCount - 1)]) + "\",\n  \"animation\": \"" +
                                 AnimationName(w.choice) + "\",\n" + head + list + "\n  ]\n}\n";
        const bool svg = FeatureOn("export_svg");
        g_writing = true;
        SaySaved("SAVING " + std::to_string(count) + " FRAMES...");
        std::thread([folder, folderName, name, size, json, times, count, svg, pictures = std::move(pictures), sheet = std::move(sheet)] {
            bool ok = true;
            const auto write = [&](const std::string &file, const image_files::Picture &picture) {
                ok = image_files::WritePng(folder + file + ".png", picture, size) && ok;
                if (svg) {
                    ok = image_files::WriteSvg(folder + file + ".svg", picture, picture.width * size, picture.height * size) && ok;
                }
            };
            for (int n = 0; n < count; n++) {
                char file[32];
                snprintf(file, sizeof(file), "frame %02d", n);
                write(file, pictures[static_cast<size_t>(n)]);
            }
            write("sheet", sheet);
            ok = image_files::WriteApng(folder + name + ".png", pictures, times, size) && ok;
            ok = image_files::WriteGif(folder + name + ".gif", pictures, times, size) && ok;
            ok = image_files::WriteAll(folder + "animation.json", std::vector<uint8_t>(json.begin(), json.end())) && ok;
            g_writing = false;
            SaySaved(ok ? "SAVED " + std::to_string(count) + " FRAMES  exports/" + folderName + "/" : "NOT ALL SAVED  exports/" + folderName + "/");
        }).detach();
    }

    // --- the check's words (games/sfiii3/checkmodel.sh: SFIII3_REPORT_MODEL=1), as cps2recomp's: each animation as it is
    // left, the frames it was shown for and how many had nothing drawn; "round" once Play all is back at its first, and an
    // animation is then saved and the run over; "lost" if the session went away under the viewer ---
    enum class Reporting { Not, Shown, Round, Saving, Over } g_reporting = Reporting::Not;
    void ReportLost() {
        if (g_reporting != Reporting::Not && g_reporting != Reporting::Over) {
            printf("model: lost\n");
            fflush(stdout);
            g_reporting = Reporting::Over;
            EndProgram(1);
        }
    }
    void Report() {
        static const bool report = getenv("SFIII3_REPORT_MODEL") != nullptr;
        static int first = 0, shown = 0, frames = 0, empty = 0;
        if (!report || g_reporting == Reporting::Over) {
            return;
        }
        if (g_reporting == Reporting::Not) {
            g_reporting = Reporting::Shown;
            printf("model: characters %d\n", kCount);
        }
        // (the picture the game itself has in the record: the frame shown's, or the viewer has lost hold of it)
        const uint32_t base = sfiii3::kPlayer[0];
        if (w.choice && Ram16(base + kPicture) != Peek16(w.frames[static_cast<size_t>(w.frame)].at + 6)) {
            printf("model: astray %s frame %d (picture %04X, not %04X)\n", AnimationName(w.choice).c_str(), w.frame, Ram16(base + kPicture),
                   Peek16(w.frames[static_cast<size_t>(w.frame)].at + 6));
        }
        frames++;
        empty += !w.seen;
        if (w.choice != shown) {
            if (shown) {
                printf("model: %s %d %d\n", AnimationName(shown).c_str(), frames, empty);
                if (g_reporting == Reporting::Shown && w.choice == first) {
                    printf("model: round\n");
                    g_reporting = Reporting::Round;
                }
            }
            first = first ? first : w.choice;
            shown = w.choice;
            frames = empty = 0;
        }
        if (g_reporting == Reporting::Round && w.seen && frames > kSettleFrames) {
            w.exportWanted = 2;
            g_reporting = Reporting::Saving;
        } else if (g_reporting == Reporting::Saving && !w.exportWanted && w.saving < 0 && w.saidFor > 0 && !w.said.starts_with("SAVING")) {
            fflush(stdout);
            g_reporting = Reporting::Over;
            EndProgram(0);
        }
    }

    // --- a frame ---
    void ViewerBeforeFrame(Machine &m) {
        const bool ahead = RunningAhead();
        if (w.all.empty()) {
            for (int choice = 1; choice <= kLists * kMostInList; choice++) {
                int from;
                if (AnimationOf(choice) && !FramesOf(choice, from).empty()) {
                    w.all.push_back(choice);
                }
            }
        }
        if (!ahead) {
            Steer(m);
        }
        if (!ui.playing) {
            m.players[0] = 0; // (the controls are the panel's)
        }
        if (w.exportWanted == 2 && w.saving < 0 && !ahead) {
            w.exportWanted = 0;
            if (g_writing) {
                SaySaved("STILL SAVING THE LAST ONE");
            } else if (!w.choice) {
                SaySaved("CHOOSE AN ANIMATION TO SAVE (STANDING IS THE GAME'S OWN)");
            } else {
                g_taken.clear();
                w.saving = 0;
                w.settle = kSettleFrames;
            }
        }
        ShowAnimation(m, ahead);
        // (the animations are slowed by their frames' times, and the panel goes on at its own speed; the game is slowed
        // while the character is played)
        SetSlowMotion(ui.playing ? SlowBy() : 1);
        if (!ahead) {
            w.named = std::max(w.named - 1, 0);
            w.saidFor = std::max(w.saidFor - 1, 0);
            TakeSaid();
            MakePanel();
        }
    }

    // The picture made: the stage (or a plain colour) as the board drew it with no fighters, and the character over all of
    // it, by itself, at the size wanted
    void Compose(Machine &m) {
        const int width = m.PictureWidth(), height = Video::kHeight;
        const uint32_t base = sfiii3::kPlayer[0];
        m.DrawObjectsOnly(Front, 0x01000000u | kKey, w.model);
        w.width = width;
        w.seen = std::any_of(w.model.begin(), w.model.end(), [](uint32_t pixel) { return pixel != kKey; });
        w.anchorX = Signed16(base + sfiii3::kX) - Signed16(sfiii3::kCameraX) + width / 2;
        w.anchorY = height - (Signed16(base + sfiii3::kY) - Signed16(sfiii3::kCameraY)) - 23;
        const int quarters = static_cast<int>(4 * kSizes[std::clamp(FeatureValue("model_size"), 0, static_cast<int>(std::size(kSizes)) - 1)]);
        // (its feet stay where they are for the smaller sizes; for the larger ones a place in its middle is put in the
        // middle of the picture, so that it is not all legs)
        const bool large = quarters > 8;
        const int fromX = w.anchorX, fromY = w.anchorY - (large ? 55 : 0);
        const bool panel = !ui.playing && !ui.hidden;
        const int toX = width / 2 + ui.panX + (!panel ? 0 : model::PanelOnPicture() ? kPictureShift : quarters > 4 ? kPanelShift : 0);
        const int toY = (large ? height / 2 : w.anchorY) + ui.panY;
        const auto back = [quarters](int to, int about, int from) { // (rounded down, for places left of or above `about` too)
            const int n = (to - about) * 4 + 2;
            return from + (n >= 0 ? n / quarters : -((-n + quarters - 1) / quarters));
        };
        uint32_t *picture = m.Picture();
        for (int y = 0; y < height; y++) {
            const int sourceY = back(y, toY, fromY);
            if (sourceY < 0 || sourceY >= height) {
                continue;
            }
            for (int x = 0; x < width; x++) {
                const int sourceX = back(x, toX, fromX);
                if (sourceX >= 0 && sourceX < width) {
                    if (const uint32_t pixel = w.model[static_cast<size_t>(sourceY) * width + sourceX]; pixel != kKey) {
                        picture[static_cast<size_t>(y) * width + x] = pixel;
                    }
                }
            }
        }
    }
    void ViewerAfterFrame(Machine &m) {
        if (!m.drawing || m.frame == v.zoomed) {
            return; // (once for a picture the machine made)
        }
        v.zoomed = m.frame;
        Compose(m);
        if (RunningAhead()) {
            return;
        }
        if (w.saving >= 0 && --w.settle <= 0) {
            const AnimationFrame &shown = w.frames[static_cast<size_t>(w.saving)];
            g_taken.push_back({w.model, w.anchorX, w.anchorY, shown.time, shown.at});
            w.settle = kSettleFrames;
            if (++w.saving >= static_cast<int>(w.frames.size())) {
                w.saving = -1;
                ExportAnimation();
            }
        } else if (w.exportWanted == 1) {
            w.exportWanted = 0;
            ExportPicture();
        }
        Report();
    }
} // namespace

namespace {
    void ForgetViewer(bool again) {
        w = {};
        w.background = FeatureValue("model_background");
        if (!again) {
            ui = {};
        }
        ui.before = ~0u; // (what is held as it begins is let go first)
        model::ShownPanel() = {};
    }
} // namespace

bool ModelViewerOn() {
    return v.on && session::InSession();
}

// The viewer (and the colour editor) on its way to the round: shown black, the intro of a versus fight not seen
bool ModelVeiled() {
    return ModelViewerOn() && !v.arrived;
}

void ModelBeforeFrame(Machine &m) {
    if (v.on && (!session::InSession() || session::Starts() != v.session)) {
        v.on = false; // (the board reset, or another session started: training's)
        v.editing = false;
        ForgetViewer(false);
        ReportLost();
    }
    v.frames++;
    ForceCustomColours(v.on && v.editing);
    if (!v.on) {
        SetSlowMotion(1);
        if (v.fast) {
            v.fast = false;
            SetFastForward(false);
        }
    }
    const bool on = Showing();
    m.hidePanel = m.hidePanel || on;
    m.hideObject = !on ? nullptr : v.editing || !v.arrived ? Hidden : NotStage;
    const int background = FeatureValue("model_background");
    m.backdrop = on && Plain() ? kPlain[std::min(background - kCount, kPlainCount - 1)] : 0;
    if (ModelVeiled()) {
        m.hideObject = HideAll;
        m.hidePanel = true;
        m.backdrop = 0x01000000u;
    }
    if (!ModelViewerOn()) {
        return;
    }
    // (another character or stage chosen while viewing: the viewer goes there, once the panel has left the choice alone for a
    // moment; a plain colour needs no other stage)
    const bool another = FeatureValue("model_character") != v.character || (background != v.background && (v.editing || !Plain()));
    w.changedFor = another ? w.changedFor + 1 : 0;
    if (v.arrived && w.changedFor > (v.editing ? 0 : kSettledFor)) {
        const bool editing = v.editing;
        Begin(m, true);
        v.editing = editing;
        return;
    }
    // (the character and the stage, written through the choice; player 2 whatever, it is not seen)
    const bool locked = Ram8(sfiii3::kLocked[0]) == 0xFF || Ram8(sfiii3::kLocked[1]) == 0xFF;
    if (!locked) {
        SetRam8(sfiii3::kChosen[0], static_cast<uint8_t>(std::clamp(FeatureValue("model_character"), 0, kCount - 1)));
        if (v.editing && Ram8(sfiii3::kSelectState[0]) >= 4) {
            SetRam8(sfiii3::kSelectColour[0], static_cast<uint8_t>(v.set)); // (the colour editor's set)
        }
        SetRam8(sfiii3::kStage, static_cast<uint8_t>(std::min(background, kCount - 1)));
    }
    if (on) {
        m.players[1] = 0; // (player 2's fighter is not seen: nobody plays it)
    }
    // (on its way to the round, as the CPS-2 ports' viewer goes: the character the menu's, chosen for both players, the
    // screens before the round pressed through, unseen and at speed)
    if (!on && !session::Booting()) {
        const bool press = v.frames % 12 < 3;
        for (int p = 0; p < 2; p++) {
            const uint8_t state = Ram8(sfiii3::kSelectState[p]);
            m.players[p] = state == 0 ? (press ? kStart : 0) : (press ? kPunch1 : 0);
        }
    }
    if (on && Ram8(sfiii3::kMatchState) == 2) {
        if (!v.arrived) {
            Centre(); // (the character put in the middle of the stage, so that the camera has the stage all round it)
        }
        v.arrived = true; // (the round is on: the entrances and its banners were run at speed)
    }
    // (what the viewer does to the fighters, from the round's first frame only: in the entrances before it (the round's
    // state 1, Showing already) the records are not yet the fight's, and an animation put in one then (it played none)
    // sent the game's animation code into what is not code: the board's CPU ran on through garbage, inside one frame of
    // the port's, for good. The program hung, its picture black: "Animation" and "Play all" (the menu's own choices,
    // kept from the last time) did it, as the way to the round now runs at speed)
    const bool framed = on && v.arrived;
    if (framed) {
        // (player 2, not seen, kept a little to player 1's right: the camera, which keeps both in the picture, follows player
        // 1, and the two never overlap (overlapping, the game swaps their palettes, by which player 2's is left out))
        SetRam16(sfiii3::kPlayer[1] + sfiii3::kX, static_cast<uint16_t>(static_cast<int16_t>(Ram16(sfiii3::kPlayer[0] + sfiii3::kX)) + kBeside));
    }
    {
        const bool fast = !v.arrived && !session::Booting();
        if (fast != v.fast) {
            v.fast = fast;
            SetFastForward(fast);
        }
    }
    if (framed && v.editing) {
        Editor(m);
    }
    if (framed && !v.editing) {
        ViewerBeforeFrame(m);
        return;
    }
    if (framed && v.on && v.arrived) {
        Animate(m); // (not after the editor started the viewer again: a set or a character changed)
    }
    // (slow motion: the port runs the game slower while the character is shown, as its own speed does)
    const int speed = FeatureValue("model_speed");
    SetSlowMotion(framed && speed > 0 ? 1 << speed : 1);
}

// The editor's panel, at the right of the picture; the animation's name at the bottom
void ModelHud(std::vector<HudLine> &lines, std::vector<HudBox> &boxes) {
    // (the animation's name at the top, for a while after it changes, as the CPS-2 ports' viewer has it)
    if (v.choice != v.named) {
        v.named = v.choice;
        v.namedAt = v.frames;
    }
    if (Framed() && v.editing && v.choice > 0 && v.frames - v.namedAt < kNamedFor) {
        char name[16];
        snprintf(name, sizeof(name), "%c%d", 'A' + (v.choice - 1) / kMostInList, (v.choice - 1) % kMostInList);
        lines.push_back({0.5f, 0.04f, 0, name});
    }
}

namespace {
    void Zoom(Machine &m);
}

// After the frame: the character drawn over the stage, or the colour editor's picture zoomed
void ModelAfterFrame(Machine &m) {
    if (ModelVeiled() && m.drawing) {
        // (black whatever drew it: a stage board's stage composed under it too)
        uint32_t *picture = m.Picture();
        std::fill(picture, picture + static_cast<size_t>(m.PictureWidth()) * Video::kHeight, 0u);
        return;
    }
    if (!Showing() || !v.arrived) {
        return; // (not till the round is on: the entrances and banners run unseen before it)
    }
    if (v.editing) {
        Zoom(m);
        DrawPanel(m); // (the colour editor's panel over the right of the picture)
        return;
    }
    ViewerAfterFrame(m);
}

namespace {
    // The colour editor's picture zoomed about the character's feet (moved left, out from under its panel); once
    // for a picture the machine made (a frame not drawn, or run again in slow motion, leaves the zoomed one as it is)
    void Zoom(Machine &m) {
    if (!m.drawing || m.frame == v.zoomed) {
        return;
    }
    v.zoomed = m.frame;
    const double size = kSizes[std::clamp(FeatureValue("model_size"), 0, static_cast<int>(std::size(kSizes)) - 1)];
    if (size == 1 && !Plain()) {
        return; // (on a stage, at its own size: as the game shows it; on plain white or black, moved to the middle)
    }
    const int width = m.PictureWidth(), height = Video::kHeight;
    const uint32_t base = sfiii3::kPlayer[0];
    const int cx = Signed16(base + sfiii3::kX) - Signed16(sfiii3::kCameraX) + width / 2;
    const int feet = height - (Signed16(base + sfiii3::kY) - Signed16(sfiii3::kCameraY)) - 23;
    // (the character in the middle; up to 1.5 times, its feet kept a little above the bottom, larger its body's middle,
    // about 55 above its feet, at the picture's)
    const double anchorX = width / 2.0 - (v.editing ? kShift : 0), anchorY = size <= 1.5 ? height - 16.0 : height / 2.0;
    const int point = size <= 1.5 ? feet : feet - 55;
    static std::vector<uint32_t> from;
    from.assign(m.Picture(), m.Picture() + static_cast<size_t>(width) * height);
    const uint32_t fill = m.backdrop ? m.backdrop & 0xFFFFFF : 0;
    uint32_t *to = m.Picture();
    for (int y = 0; y < height; y++) {
        const int sy = static_cast<int>(point + (y - anchorY) / size);
        for (int x = 0; x < width; x++) {
            const int sx = static_cast<int>(cx + (x - anchorX) / size);
            to[static_cast<size_t>(y) * width + x] = sx >= 0 && sx < width && sy >= 0 && sy < height ? from[static_cast<size_t>(sy) * width + sx] : fill;
        }
    }
    }
} // namespace

namespace {
    // The menu's "Reset options": every choice of the viewer's page back to what it is when nothing is chosen, the menu
    // left open on the page (Command::note). While viewing, the character and the stage are what is being viewed and
    // stay as they are (another of either would start the round again); the rest is applied as it is shown (the size,
    // standing, full speed).
    void ResetChoices(Machine &) {
        const bool viewing = ModelViewerOn();
        for (const char *choice : {"model_character", "model_background", "model_size", "model_animation", "model_speed", "model_repeat",
                                   "model_all", "model_export_size"}) {
            if (viewing && (!strcmp(choice, "model_character") || !strcmp(choice, "model_background"))) {
                continue;
            }
            SetFeatureValue(choice, 0);
        }
        ui.panX = ui.panY = 0;
    }
} // namespace

void RegisterModel(Game &game) {
    constexpr auto &move = sfiii3::program::kCharMove;
    AddHook("ModelAnimation", move.address, move.size, move.hash, AnimationHook);
    constexpr auto &after = sfiii3::program::kCharMoveAfterHit;
    AddHook("ModelAnimationAfterHit", after.address, after.size, after.hash, AnimationHook);
    constexpr auto &boxes = sfiii3::program::kBoxesMeet, &bodies = sfiii3::program::kBodiesMeet;
    static const Lift kUnmet[] = {{"ModelUnmet", boxes.address, boxes.size, boxes.hash, Unmet},
                                  {"ModelBodiesUnmet", bodies.address, bodies.size, bodies.hash, Unmet}};
    RegisterLifts(kUnmet, std::size(kUnmet));
    static const char *const kPage = "Model viewer";
    game.commands.push_back({"model_start", kPage, "Start",
                             "Shows the character chosen below alone, on a stage or a plain colour, with a panel worked with player 1's "
                             "controls. Start hands them to the character (every move works) and takes them back. Reset ends it.",
                             Start});
    game.commands.push_back({"model_reset", kPage, "Reset options",
                             "Every choice on this page back to what it is when nothing is chosen (while viewing, the character and "
                             "stage stay), shown at once; the menu stays open.",
                             ResetChoices, kKeyNone, "The viewer's options are back as they first were."});
    game.features.push_back({"model_character", kPage, "Character", "Who is shown. Changing it while viewing goes to the new one.", kFeatureMenuChoices | kFeatureSession,
                             {std::begin(kCharacters), std::end(kCharacters)}});
    static std::vector<std::string> names;
    if (names.empty()) {
        for (const char *name : kCharacters) {
            names.push_back(std::string(name) + "'s stage");
        }
    }
    std::vector<const char *> backgrounds;
    for (const std::string &name : names) {
        backgrounds.push_back(name.c_str());
    }
    backgrounds.insert(backgrounds.end(), std::begin(kPlainNames), std::end(kPlainNames));
    game.features.push_back({"model_background", kPage, "Background",
                             "What is behind the character: one of the stages, or a plain colour (green to cut it out of a video).",
                             kFeatureMenuChoices | kFeatureSession, backgrounds});
    game.features.push_back({"model_size", kPage, "Size", "How large the character is drawn.", kFeatureSession,
                             {"1x", "1.5x", "2x", "3x", "4x", "6x", "8x", "12x", "16x", "25x", "0.25x", "0.5x", "0.75x"}});
    static std::vector<std::string> animations;
    if (animations.empty()) {
        animations.push_back("Standing");
        for (int list = 0; list < kLists; list++) {
            for (int n = 0; n < kMostInList; n++) {
                animations.push_back(std::string(1, static_cast<char>('A' + list)) + std::to_string(n));
            }
        }
    }
    std::vector<const char *> choices;
    for (const std::string &one : animations) {
        choices.push_back(one.c_str());
    }
    game.features.push_back({"model_animation", kPage, "Animation",
                             "What the character does: stands as in a fight, or goes through one of its animations over and over. They are "
                             "named by the character's ten lists of them and a number (B12); the ones a character has not got are "
                             "passed over.",
                             kFeatureMenuChoices | kFeatureSession, choices});
    game.features.push_back({"model_speed", kPage, "Speed", "How fast the character moves. The panel's Frame row goes through an animation a frame at a time.",
                             kFeatureSession, {"Full", "1/2", "1/4", "1/8"}});
    game.features.push_back({"model_repeat", kPage, "Repeat after", "How long an animation's end is held before it starts again.", kFeatureSession,
                             {"At once", "1 second", "2 seconds", "3 seconds", "4 seconds", "5 seconds"}});
    game.features.push_back({"model_all", kPage, "Play all",
                             "Goes through all of the character's animations, one after another: each shown once (and its end held for "
                             "\"Repeat after\"), then the next.",
                             kFeatureSession});
    game.commands.push_back({"model_save_picture", kPage, "Save picture",
                             "While viewing: the character as it is shown now, by itself on nothing, as a PNG in the exports folder beside "
                             "your saves.",
                             [](Machine &) { w.exportWanted = Framed() && !v.editing ? 1 : 0; }});
    game.commands.push_back({"model_save_animation", kPage, "Save animation",
                             "While viewing: every frame of the animation shown, by itself on nothing, in a folder of its own in the "
                             "exports folder: a PNG each, a sheet of them, an animated PNG and a GIF, and their times.",
                             [](Machine &) { w.exportWanted = Framed() && !v.editing ? 2 : 0; }});
    game.features.push_back({"model_export_size", kPage, "Saved size", "How large the saved pictures are.", 0,
                             {"1x", "2x", "3x", "4x", "6x", "8x", "12x", "16x"}});

    game.commands.push_back({"colours_start", "Colour editor", "Start",
                             "The model viewer's character with a panel worked with player 1's controls. Changes are saved to the "
                             "palettes folder and used in every fight. Reset ends it.",
                             StartEditor});
    game.features.push_back({"colours_animation", "Colour editor", "Animation",
                             "What the character does in the editor: stands, or goes through one of its animations (as in the model "
                             "viewer). The panel has this row too.",
                             kFeatureMenuChoices, choices});
    game.commands.push_back({"colours_reset_set", "Colour editor", "Game's colours for this set",
                             "While editing: every colour of the set being edited back to the game's.", ResetSet});
    game.commands.push_back({"colours_random", "Colour editor", "Random colours for this set",
                             "While editing: every colour of the set being edited at random (the panel's Random row does it too, "
                             "pressed twice: LK, left or right). HK puts back the colours from before, until the next change; \"Game's "
                             "colours for this set\" puts back the game's.",
                             RandomCommand});
    game.commands.push_back({"colours_reset_character", "Colour editor", "Game's colours for this character",
                             "While editing: every set of the character being edited back to the game's colours.", ResetCharacter});
}

} // namespace cps3recomp
