// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp); from cps2recomp.
//
// What a game's own sources (games/<id>/src) tell the port: optional features the player can switch (cheats
// and the like), what to do around every frame, and their own state for save states.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <string>
#include <vector>

#include "../recomp-common/settings.h"

namespace cps3recomp {

class Archive; // (state.h)
class Machine; // (runtime/system.h)

// An optional feature. The launcher lists them (--list-features) and writes the player's choices to
// settings.ini, section [features]; the in-game menu shows them all.
struct Feature {
    const char *name;        // as in settings.ini and --features
    const char *category;    // heading in the launcher
    const char *title;
    const char *description;
    unsigned flags = 0;      // kFeatureEnhanced, kFeatureExclusive
    // For a feature that is a choice of several things rather than on or off: their names, the first being
    // the one that means off (FeatureValue gives the number of the one chosen)
    std::vector<const char *> choices = {};
    // Kept by name (recomp-common/settings.h, FeatureInfo::ids): a stable name for each choice, so one can be taken
    // out or moved without a saved choice changing meaning; and what the old numbers meant ("" for one gone). Empty:
    // by number.
    std::vector<const char *> ids = {};
    std::vector<const char *> numbered = {};
};
enum : unsigned {
    kFeatureEnhanced = 2,  // on in the launcher's "Enhanced" preset
    kFeatureExclusive = 4, // only one of its category at a time
    kFeatureSession = 8,   // for this run only: not kept in settings.ini, and off again when the board is reset
    // Its switch is on the launcher's first page, with "Full screen" (the game's game.cfg names it there:
    // `display`), and not on the Features page: the launcher says at every start whether it is on
    // (--features NAME or -NAME), which goes before what settings.ini has. The in-game menu still has it.
    // On Android none is: the launcher there has no first-page switches (a phone's one screen is always full), so
    // the feature is on the Features page with the rest, kept in settings.ini as the in-game menu sets it (a tester,
    // 2026-11-26: "Wide-screen ... doesn't save if you set it within the game", "is not in the features menu")
#ifdef __ANDROID__
    kFeatureFirstPage = 0,
#else
    kFeatureFirstPage = 16,
#endif
    // A training aid (hit boxes, frame data, the dummy...): it works only while a training session is on
    // (Game::inTraining); elsewhere it reads as off (FeatureValue), though the menu and settings.ini keep it
    kFeatureTraining = 32,
    // The game's own: the collection's launcher shows it on the game's page and never sets it for another game that
    // has a feature of the same name (a record, a number that means something else in each game)
    kFeatureOwn = 64,
    // A long choice whose list in the in-game menu the player may make shorter on the launcher (recomp-common/settings.h:
    // MenuChoices, settings.ini's [menu]): the menu goes past the choices left out
    kFeatureMenuChoices = 128,
    // Set on the launcher: the in-game menu shows it and can only put it back to its first choice (off). For a
    // monitor's resolution, where a mode the monitor cannot take, chosen while playing, could harm it
    kFeatureLauncherOnly = 256,
};

// Something the game's sources can do when the player asks (a row of the in-game menu, and a key if it has
// one): starting a training session, putting the players back where they began and the like.
struct Command {
    const char *name;
    const char *category;    // the menu page it is on ("": the first page)
    const char *title;
    const char *description;
    void (*run)(Machine &machine);
    unsigned key = 0;        // kKeyNone, or the key that does it while playing
    // Set: the in-game menu stays open on its page after it, saying this (a command that only changes the page's
    // choices); not set: the menu closes and the game goes on
    const char *note = nullptr;
};
enum : unsigned {
    kKeyNone,
    kKeyRestart, // Backspace; a gamepad's left shoulder
    kKeyExtra,   // Backslash; a gamepad's left trigger held with the left shoulder
};

// More about a page of the in-game menu than its name (a page is a category of features and commands), for
// the pages that need it: a page under another page, or at the head of the menu.
// The Game page's page of the ways to less input lag than the board (run-ahead, early frame)
inline constexpr const char *kInputLatencyPage = "Input latency";

struct Page {
    const char *name;        // the category
    const char *parent;      // the page its row is on ("": the first page)
    const char *description; // what its row says
    bool top = false;        // on the first page: before everything else, not among the other pages
};

// A piece of the game's music, for a custom soundtrack (port/soundtrack.h): the player's file for it is named
// `name` (or the number, in hexadecimal)
struct Song {
    uint16_t number;     // as the game asks for it
    const char *name;    // ryu_stage
    const char *title;   // what it is, for the list the player reads
    bool once = false;   // the board plays it once (a fanfare): so is the file, unless the player says otherwise
};

struct Game {
    std::vector<Feature> features;
    std::vector<Command> commands;
    std::vector<Page> pages;
    void (*beforeFrame)(Machine &machine) = nullptr; // with the players' input set, before the game runs a frame
    void (*frame)(Machine &machine) = nullptr;       // after every frame the game ran
    void (*state)(Archive &ar) = nullptr;            // the game sources' own state, for save states
    // For a game whose sources can ask for a wider picture (video.h, Video::wide): how many columns the
    // widest will have with the player's choices as they are, so that the window starts in its shape
    int (*widestPicture)() = nullptr;
    // The sound heard is the board's mixer's (the chip's registers as the game's code writes them), not the native
    // mixer's: for a game with no sound driver of its own feeding that one (which would be silent)
    bool boardSound = false;
    // For the port's camera (its zoom, port/zoom.h): where to look to see player `player`'s fighter (0: player 1's
    // side), in the picture's pixels; false when there is none to look at now (no fight on). Not given: no zoom.
    bool (*focus)(int player, int &x, int &y) = nullptr;
    // ... how far above the feet that place is, and how tall a fighter stands from its feet, so that the camera keeping
    // both in the picture shows them whole
    int focusLift = 44, focusTall = 120;
    // Not to run ahead now (the port's run-ahead): a mode whose own workings a save state does not wholly hold,
    // so that frames run and taken back would change it. Not given: run-ahead whenever it is on.
    bool (*noRunAhead)() = nullptr;
    // A training session is on (the game's own idea of one): the training aids (kFeatureTraining) work only then.
    // Not given: they work everywhere.
    bool (*inTraining)() = nullptr;
    // A round is being fought now (the port's match replays begin with one and end a while after the last). Not
    // given: no replays are kept.
    bool (*fighting)() = nullptr;
    // ... and what a replay's row says of the match, asked as it begins ("Ken vs Chun-Li"). Not given: its time alone.
    std::string (*matchLabel)() = nullptr;
    // ... and the fighter player `player` (0: player 1) is in the match now, by the name the side art's portraits have
    // (port/side_art.h: "Fighter: Ryu"); nullptr: none (no match on). Not given: Side art never follows the fighters.
    const char *(*fighterName)(int player) = nullptr;
    // Online (port/netplay.h, Netplay::Command): a mode started for both players, on both machines before the same frame,
    // with the same dice (`seed`): 0 Versus (the mode ended, the board started again), 2 the tag team battle (its page's
    // rows as the host has them, the players' own fighters as their events set them). False: not this game's. Not
    // given: only Versus online.
    bool (*startOnline)(Machine &machine, int mode, uint32_t seed) = nullptr;
    // Online, the set's score and the win streaks (port/first_to.h, counted on the frames both machines have the real
    // controls for): the match between two people now: -1 none (not a fight, one against the computer, or a mode of
    // the sources' own), 0 one being fought, 1 or 2 that player has won it. Not given: no score, no sets.
    int (*matchResult)() = nullptr;
    // Online, both players back to character select (Port::OnlineReselect): the board started again (startOnline's
    // Versus, or the board's reset), then coins (to `credits`, a byte, two) and Starts until both players have come in (joined). Not given:
    // no such choice.
    bool (*joined)(int player) = nullptr;
    uint32_t credits = 0;
    // Set by the port in a run for the launcher's side art, whose pictures are taken at frames written down with free play
    // as it was: credits held in, the title at once
    bool sideArtRun = false;
    // With the board's timing (the port's arcade_timing feature) the game's own code runs in place of the readable
    // rewrites, whose time is only what their originals' takes without the board's waits: unless this says the
    // rewrites are needed now (training mode, a mode of the sources' own, widescreen, a cheat that works inside
    // one). Not given: never (the game's own code throughout).
    bool (*rewritesNeeded)() = nullptr;
    // For a custom soundtrack (machine/soundtrack.h): where the sound program's table of songs has song 0's entry,
    // and how many entries it has (0: no custom soundtrack); and the names of the music, where they are known.
    // musicBelow: for a sound program whose songs' data do not tell music from effects (machine/soundtrack.h), the
    // songs below it are the music (0: told by their data)
    uint32_t songTable = 0, songCount = 0, musicBelow = 0;
    std::vector<Song> songs;
    // A custom soundtrack's song may have other files for other moments (soundtrack.ini's file2, file3...: the
    // Dreamcast's own music for a fight's third round, say): which one a song is to play now that it starts (0: its
    // file). Not given: always its file.
    int (*songVariant)(uint16_t song) = nullptr;
    // The music of the game's Dreamcast version, for the custom soundtrack's "Dreamcast arranged" (port/dreamcast.h):
    // each song (by its name in `songs`), the file on that disc that plays in its place ("SOUND/01_A_NYC.ADX") and
    // which of the song's files it is (0 its file, else songVariant's number); the volume they play at, in percent (the
    // disc's music is mastered louder than the board plays its own); and what the player's disc image is called, for
    // what the menu says. Empty: no such choice.
    struct DiscSong {
        const char *song, *file;
        int variant = 0;
    };
    std::vector<DiscSong> dreamcastMusic;
    int dreamcastVolume = 100;
    const char *dreamcastDisc = "";    // For the scene export's parts of a fight (port/scene.h): what an object of the frame is (ScenePart), from its words
    // (native::Object::words); `guest`: an object of a guest stage's board (Video::objects of the stage's game). Asked
    // only while a round is fought (`fighting`). Not given: no parts.
    int (*scenePart)(const uint32_t *words, bool guest) = nullptr;
};
enum ScenePart : int { kPartOther, kPartStage, kPartPlayer1, kPartPlayer2, kPartPanel };
Game &TheGame();
// The game's sources fill it in (games/<id>/src; runtime/no_game.cpp when a game has none)
void RegisterGame();

// The features as the launcher and the settings rules know them (recomp-common/settings.h): --list-features
// prints recomp::FeatureListText of this
std::vector<recomp::FeatureInfo> FeatureList();

// The player's choices: from settings.ini ([features]: preset = pure | enhanced | custom, then name = 0 | 1),
// then `list` (comma-separated names, each on; "-name": off). Call after RegisterGame.
void LoadFeatures(const std::string &settingsPath, const std::string &list);
// Where the launcher keeps its first-page switches (kFeatureFirstPage): its launcher.ini and the section, "video",
// or a collection's "video.<id>" in the collection's own launcher.ini (not beside settings.ini). Changed in the
// in-game menu, the switch is set there too. Not said: launcher.ini beside settings.ini, "video".
void SetLauncherSwitches(const std::string &launcherIni, const std::string &section);
// Where settings.ini is (empty: none): a game's sources keep files of their own beside it
const std::string &SettingsPath();
bool FeatureOn(const char *name);
// Changes one and writes settings.ini as the launcher would (recomp::SetFeature: preset = custom, the rest of
// the file as it was)
void SetFeature(const char *name, bool on);
// For a feature with choices: which is chosen (0: the first, which is off), and choosing
int FeatureValue(const char *name);
// A developer's run argument (--features "@NAME=VALUE": not a feature: nothing in a menu or settings.ini), as Side art's runs give
// a game what its moment needs ("@ending=2"); "" when not given
std::string RunArg(const char *name);
void SetRunArg(const std::string &name, const std::string &value);
// A choice as text, among a feature's ids (Feature::ids): the id's place; text that is no id (or no ids): its number
inline int ChoiceOfText(const std::vector<const char *> &ids, const std::string &text) {
    const auto id = std::find_if(ids.begin(), ids.end(), [&](const char *each) { return text == each; });
    return id != ids.end() ? static_cast<int>(id - ids.begin()) : atoi(text.c_str());
}
// A feature's choice as --features has it (NAME=text): one of its ids where it has them, else the choice's number
int FeatureChoiceNamed(const std::string &name, const std::string &text);
void SetFeatureValue(const char *name, int value);
// ... for this run only, settings.ini left as it is (online play: the host's choices, port/netplay.h)
void SetFeatureForNow(const char *name, int value);
// Every feature back as the launcher's default preset (Enhanced) has it, and settings.ini so (the menu's Reset all
// options)
void ResetFeatures();
// What the player has chosen for a feature, whether it works now or not (the menu shows this; FeatureValue gives
// 0 for a training aid outside a training session)
int FeatureSetting(const char *name);
// A match replay is being watched (port/replay.h): the training aids that only show things (the readouts, the input
// display, frame data and its meter, hit boxes) work then too, as the player has them set
void SetWatching(bool on);
bool Watching();
// The game's sources mark features of theirs as training aids (kFeatureTraining), by name
void TrainingAids(std::initializer_list<const char *> names);
// ... and as their own (kFeatureOwn), by name
void OwnFeatures(std::initializer_list<const char *> names);
// The board is being reset from the menu: the features that last a session go off
void EndSessionFeatures();

// The game's sources can ask for the game to run as fast as it goes, unseen and unheard (through a start-up
// they are working the controls for, say); the window does that while this is set
void SetFastForward(bool on);
// The in-game menu opened by the game's sources (a mode over, to start another from its page: the menu opens on the
// page it was last left on); the frontend takes the ask
void AskMenu();
bool TakeMenuAsk();
bool FastForward();
// Run-ahead (the port's "run_ahead" feature) is running frames that will be taken back: the game's sources skip
// what must happen once (writing a file, say). Also set while the frame before them is put back.
bool RunningAhead();
void SetRunningAhead(bool on);
// ... and for it to run slowly: a frame of the game in every `by` pictures of the screen (1: as it is). The
// slower of this and the speed the player chose in the menu is the speed the game runs at.
void SetSlowMotion(int by);
int SlowMotion();

// The launcher's Multi game page starts each game it plays in turn with --multi MODE:CHOICES (fight/battle.h has
// "endless"): what this one was started with ("": none). When the game's sources are done with it, they end the
// program with kNextGame, and the launcher starts the next game; any other ending (the player quit) stops it.
constexpr int kNextGame = 3;
void SetMultiGame(const std::string &spec);
const std::string &MultiGame();
// The game's sources end the program, with this exit code: the window closes after the frame
void EndProgram(int code);
int ProgramEnded(); // (-1: not asked)
// In a Multi game run the player can ask for the next game (N, a gamepad's left shoulder): the game's sources
// end it their own way (the endless battle fades out); if they have not within a couple of seconds, the port
// ends it. (-1: not asked; else the port's tick it was asked on)
void AskNextGame(int64_t tick);
int64_t NextGameAsked();

// The readout: lines of text the game's sources want shown over the picture while it plays (a training
// display and the like). The port draws each as a small panel.
struct HudLine {
    float x, y;       // where, as parts of the picture's width and height (0-1)
    int align;        // -1: the text starts at x; 0: is centred on it; 1: ends at it
    std::string text;
    uint8_t r = 255, g = 255, b = 255; // (its colour: white unless said)
    bool operator==(const HudLine &) const = default;
};
void SetHud(std::vector<HudLine> lines);
const std::vector<HudLine> &Hud();
uint64_t HudSerial(); // (goes up when the lines change)

// Rectangles the game's sources want drawn over the picture (hit boxes and the like): an outline and a fill
// (faint unless said: `fill` is how solid, 255 at most), in the picture's own pixels (they may reach past its
// edges)
struct HudBox {
    int x, y, width, height;
    uint8_t r, g, b;
    uint8_t fill = 56;
    // (a hit box's: what it is and whose, for the scene export, port/scene.h, which keeps the hit boxes apart from the rest
    // of the readout; kHudDrawn for anything else drawn)
    uint8_t kind = 0;    // (HudBoxKind)
    bool thrown = false; // (it belongs to something thrown)
    int8_t player = -1;  // (0 or 1; -1 not known)
    bool operator==(const HudBox &) const = default;
};
enum HudBoxKind : uint8_t { kHudDrawn, kHudHurt, kHudAttack, kHudPush, kHudThrow, kHudThrowable };
void SetBoxes(std::vector<HudBox> boxes);
const std::vector<HudBox> &Boxes();

// The player's ROM set (a zip or a folder), for game sources that read other sets beside it; and the machine
void SetRomPath(const std::string &path);
const std::string &RomPath();
// Another game's set the player has chosen (the collection's launcher says them: --guest ID=PATH), by that game's id;
// empty: none said, and a game source that reads it looks beside the player's own set
void SetGuestRomPath(const std::string &id, const std::string &path);
const std::string &GuestRomPath(const std::string &id);
void SetMachine(Machine *machine);
Machine *TheMachine();

// Main RAM as the game's sources see it: by the SH-2's address (02000000-0207FFFF). Values are big-endian.
void SetRam(uint8_t *ram);
uint8_t *Ram(uint32_t address);
inline uint8_t Ram8(uint32_t address) {
    return *Ram(address);
}
inline uint16_t Ram16(uint32_t address) {
    const uint8_t *p = Ram(address);
    return static_cast<uint16_t>((p[0] << 8) | p[1]);
}
inline uint32_t Ram32(uint32_t address) {
    const uint8_t *p = Ram(address);
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) | (static_cast<uint32_t>(p[2]) << 8) | p[3];
}
inline void SetRam8(uint32_t address, uint8_t value) {
    *Ram(address) = value;
}
inline void SetRam16(uint32_t address, uint16_t value) {
    uint8_t *p = Ram(address);
    p[0] = static_cast<uint8_t>(value >> 8);
    p[1] = static_cast<uint8_t>(value);
}
inline void SetRam32(uint32_t address, uint32_t value) {
    uint8_t *p = Ram(address);
    p[0] = static_cast<uint8_t>(value >> 24);
    p[1] = static_cast<uint8_t>(value >> 16);
    p[2] = static_cast<uint8_t>(value >> 8);
    p[3] = static_cast<uint8_t>(value);
}

} // namespace cps3recomp
