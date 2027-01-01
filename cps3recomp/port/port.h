// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp); from cps2recomp.
//
// Shared between the port's entry point (main.cpp) and its window (frontend_sdl.cpp).
#pragma once

#include "../recomp-common/frame_time.h"
#include "auto_ahead.h"
#include "early_frame.h"
#include "system.h"
#include "menu.h"
#include "netplay.h"
#include "own_shader.h"
#include "bezel.h"
#include "art_scan.h"
#include "side_art.h"
#include "present.h"
#include "replay.h"
#include "rewind.h"
#include "soundtrack.h"
#include "video_record.h"
#include "scene.h"
#include "zoom.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace recomp::sdl {
struct ArcadeBoard;
struct ArcadeChoices;
} // namespace recomp::sdl

namespace port {

// A path as UTF-8 text (as the rest of the port keeps paths), and back
inline std::string PathText(const std::filesystem::path &path) {
    const auto text = path.u8string();
    return std::string(text.begin(), text.end());
}
inline std::filesystem::path TextPath(const std::string &text) {
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

struct Options {
    std::string romPath = "rom";
    std::string extraRomPath;  // --rom2: the extra set (game.cfg's extra_set), if the game has one (default: beside --rom)
    std::string eepromPath;    // the board's settings memory (created when missing)
    std::string moviePlay;     // input movie to replay
    std::string sideArtOut;    // --make-side-art FOLDER: the run through game.cfg's side art moments, headless (side_art.h)
    bool sideArtHere = false;  // --make-side-art-here: the launcher's Make side art, into the saves folder's side-art/
    std::string artScanOut;    // --art-scan FOLDER: the run unseen, its candidate illustrations picked and written (art_scan.h)
    int sideArtRun = -1;       // --side-art-run N: only the moments of that run of theirs (side_art.h, SideArtPlan::Runs)
    std::string self;          // this program, as it was started (Side art runs it again: side_art.h)
    std::vector<std::string> romArgs; // the ROM sets' arguments as given (--rom, --rom2, --guest: Side art's run is given them)
    std::string movieRecord;   // input movie to write
    std::string replayPlay;    // --replay FILE: a match replay (replay.h) played from the first frame
    std::string shotPrefix;    // PNG prefix for --shot-every
    std::string hashLog;       // per-frame state hash log
    std::string recordEntries; // entries file to add to (tools/recomp.py reads it)
    std::string dumpProgram;   // write the deciphered program here and stop
    std::string audioDump;     // WAV file of the sound (headless)
    std::string videoOut;      // --record-video FILE.mp4: the whole run recorded as a video (video_record.h), as the Video page's Record video does
    std::string soundtrack;    // --soundtrack DIR: the custom soundtrack's folder (soundtrack.h; default: beside settings.ini)
    std::string soundtrackDump; // --soundtrack-dump FILE: WAV file of what the custom soundtrack plays (headless)
    std::string settingsPath;  // settings.ini with the player's feature choices
    std::string features;      // --features A,B,-C
    std::string menuTest;      // --menu FRAME:KEYS[:shot.png]
    std::string keys;          // --keys TICK:KEY,TICK:KEY...
    std::vector<std::string> dumpRam; // --dump-ram FRAME:file (as many as given)
    std::string poke;                 // --poke ADDR=BYTE,...
    uint32_t watchLow = 1, watchHigh = 0; // --watch LOW[-HIGH]
    std::string trace;         // --trace LOW-HIGH:file
    bool checkRewrites = false, noRewrites = false;
    std::string cpu;           // native | blocks | interp | check (default: native when there is translated code)
    std::string sound;         // driver | z80 | check (default: driver when the game's sound program is a known one)
    std::string stateSave, stateLoad; // FRAME:path
    uint64_t frames = 0;       // stop after this many (0: run on)
    uint64_t windowShotEvery = 0;
    std::string windowShotPrefix;
    uint64_t shotEvery = 0;
    uint64_t autoSeed = 0;     // --auto: made-up input from this seed
    uint64_t soundTest = 0;    // --sound-test SEED[:EVERY]: every song and command sent to the sound side
    unsigned musicTest = 0;    // --music-test FRAMES: each piece of music on the board in turn
    unsigned soundTestEvery = 30;
    uint64_t autoFrom = 0;     // ... from this frame on
    int autoPlayers = 2;       // ... for this many players
    uint64_t autoUntil = ~0ull; // ... until this frame (then no buttons held: the players idle)
    uint64_t testFrom = 0, testTo = 0; // --test-switch FROM:TO: the operator's test switch held over these frames
    bool autoPlay = false;
    bool headless = false, mute = false, unthrottled = false, fullscreen = false, stats = false;
    bool hashPicture = false; // --hash-log hashes the picture only
    bool hashNoPicture = false; // --hash-no-picture: the state hash without the picture
    bool hashNoSound = false;   // --hash-no-sound: ... without the sound side (as online play's)
    bool hashGame = false;     // --hash-game: the state hash without the Z80 and its own memory (to compare --sound driver and z80)
    int cpuSpeed = 1;         // --cpu-speed
    std::string renderer;     // --renderer sdl|gpu (gpu unless said)
    bool board = false; // --board: the whole board model: the picture by its renderer (renderer.cpp), not from the native
                        // interface, and the sound by its mixer (pcm.cpp), not the native mixer
    std::string shader;       // --shader FILE.slangp: that shader preset, whatever the Display page's Shader says (shading.h)
    std::string presentTest;  // --present-test FILE.png: the last picture drawn by the GPU path with no window
    int presentWidth = 0, presentHeight = 0; // --present-size WxH: the window it is drawn in
    uint64_t presentEvery = 0;  // --present-every N:PREFIX: ... every N frames (the zoom followed every frame)
    std::string presentPrefix;
    int scale = 0;            // --scale: the window this many times the board's lines (0: the Display page's)
    int zoom = 0, zoomPlayer = 0; // --zoom SIZE:PLAYER: the camera's zoom from the start (zoom.h; SIZE 0-4, PLAYER 1 or 2, 3 both)
    uint64_t rollbackTest = 0;  // --rollback-test SEED: each frame run as online play's rollback would (RollbackTest)
    bool online = false;        // --host or --join: online play (netplay.h), as `net` says
    Netplay::Settings net;
    std::string netSay;         // --net-say [FRAME:]TEXT: (tests) the line said in the chat at FRAME of the match (120)
    uint64_t netSayAt = 120;
    // --net-command FRAME:TEXT, again for more: (tests) an event this side makes at FRAME of the match (Netplay::Command:
    // "team_2_1=6" a fighter, "ready=1", "mode=2:7" the tag team battle with seed 7)
    std::vector<std::pair<uint64_t, std::string>> netCommands;
    std::string netTyping;      // --net-typing TEXT: (pictures) a line shown as being typed, all through the match
};

// Recorded input: what the players hold, at the frames where it changes
// (each line: the frame, then each player's; two players unless a movie has more)
struct Movie {
    using Pads = std::array<uint16_t, cps3recomp::Machine::kMaxPlayers>;
    std::map<uint64_t, Pads> changes;
    bool Load(const std::string &path);
    bool Save(const std::string &path) const;
};

// --rollback-test: what online play's rollback does to the game (issue #70), with no network. Player 1's controls
// are this side's; the others' come from the other side late, by a lag that changes at random (0 to kMostLag
// frames). Until they come they are guessed (as last known: what rollback sessions guess), and when they come
// and a guess was wrong, the machine and the game's sources are put back to that frame and the frames since are
// run again. A run with it must go exactly as one without (--hash-log the same on every frame): anything the
// game keeps outside its save state, or that a frame run twice does twice, shows up as a difference.
struct RollbackTest {
    static constexpr int kMostLag = 8;
    static constexpr int kKept = 16; // (frames kept: more than the most a rollback goes back)
    struct Kept {
        std::vector<uint8_t> state; // the machine and the game's sources before the frame
        size_t sound = 0;           // the machine's sound before it
        Movie::Pads used{}, real{}; // the controls it was run with, and the real ones
        uint32_t hash = 0;          // (--hash-log: the state after it, as last run)
    };
    std::array<Kept, kKept> kept;
    uint64_t random = 0;
    uint64_t confirmed = 0; // the frames before this have had the others' real controls
    int lag = 0;
    uint64_t rollbacks = 0, rerun = 0, most = 0; // (for the report at the end)
    // (and what it cost: the frames, the keeping and the putting back, in seconds and how many)
    double stepTime = 0, keepTime = 0, putBackTime = 0;
    std::vector<float> frameTimes; // (each frame's, its rollback's frames and keeping included)
    uint64_t steps = 0, keeps = 0, putBacks = 0;
    size_t stateSize = 0;
};

struct Port {
    Options opt;
    cps3recomp::RomSet roms;
    std::unique_ptr<cps3recomp::Machine> machine;
    uint64_t frame = 0;       // frames run
    uint16_t pad[cps3recomp::Machine::kMaxPlayers] = {}; // what the players hold (cps3recomp::Button bits), set by the window
    bool service = false, test = false;
    Movie playMovie, recMovie;
    // (--make-side-art: game.cfg's moments, the frames of this run's, and how many of their pictures were written)
    SideArtPlan sideArtPlan;
    std::multimap<uint64_t, size_t> sideArtAt;
    size_t sideArtSaved = 0;
    std::unique_ptr<ArtScan> artScan; // (--art-scan: looked at every few frames, in Port::Tick's frame hook)
    // The Display page's Side art (side_art.h): its pictures, made only by the launcher, and the folder
    SideArt sideArt;
    bool sideArtTried = false, sideArtSay = false; // (looked for; to be said why nothing, or not the player's, is shown)
    int sideArtAsked = -1; // (Cover and Split as they were when that was last looked at)
    // (after Show side art folder: the player's own pictures looked at every 30th time, shown as soon as one is put there)
    bool sideArtWatch = false;
    unsigned sideArtWatchPolls = 0;
    std::string sideArtOwnStamp;
    static const char *SideArtLines(); // (game.cfg's side_art lines; "": the game has no pictures, only its cover)
    std::string SideArtFolder() const; // (side-art/ beside the saves)
    void SideArtFrame(); // (a picture's time, with Side art on: loaded, chosen; frontend_sdl.cpp)
    void ExportPictures(); // (the Pictures page's Export pictures: where the launcher made them)
    uint64_t movieNext = 0; // (the frame the movie played last was before)
    uint16_t lastRecorded[cps3recomp::Machine::kMaxPlayers] = {0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF};
    FILE *hashFile = nullptr;
    uint64_t autoState = 0;
    uint16_t autoPad[cps3recomp::Machine::kMaxPlayers] = {};
    Menu menu;
    // Stopping, slowing and speeding up the game: a tick is one picture of the screen; the game runs a frame in
    // every tick, or so many frames in so many ticks (menu.GameRate()), or while stopped only when asked to step
    uint64_t tick = 0;
    int owed = 0;         // the game's frames due, in ticks of the rate (whole frames run at once)
    bool paused = false;
    int steps = 0;        // frames to go on by while stopped
    // In a Multi game run (runtime/game.h, MultiGame): held, the game runs kHurry frames a tick, unheard
    static constexpr int kHurry = 4;
    bool hurry = false;
    // The speed is said at the bottom for a while after it changes (as the zoom's label), not all the while it is not
    // full: the rate said last, and the screen's ticks it is said for yet
    static constexpr int kSpeedTicks = 150; // (two and a half seconds)
    Menu::Rate saidRate{1, 1};
    int speedTicks = 0;
    // F12 (issue #31): the picture as shown, readout and all (not the zoom's), saved as a PNG in the player's folder's
    // screenshots/; where it went is said at the bottom for a while
    bool Screenshot();
    // The picture as it is, for the launcher's tile of the game (picture.png in the game's folder): on quitting
    void KeepPicture();
    std::string shotSaid;
    // (online: that panel drawn over the game in place of the match's menu, if it is open: frontend_sdl.cpp's)
    std::function<bool(uint32_t *pixels, int w, int h)> onlinePanel = [](uint32_t *, int, int) { return false; };
    bool buttonSetupAsked = false; // (the menu's Set up buttons: frontend_sdl.cpp opens it over the menu, recomp-common's button_panel.h)
    bool crtPictureAsked = false; // (the menu's CRT picture: frontend_sdl.cpp opens it, recomp-common's crt_picture.h)
    int shotTicks = 0;
    // The scene export (scene.h, cps2recomp's issue #366): Shift+F12 or the Scene export page's Save scene, the picture and
    // each of its layers by itself; Ctrl+F12 or Record clip, the same for each frame of a few seconds
    SceneExport scene;
    void SaveScene();
    void SceneClip();
    // The video recording (video_record.h, cps2recomp's issue #376): Alt+F12 or the Video page's Record video, what is
    // played and heard as an MP4 in the player's folder's videos/, until either again; or --record-video's file, the
    // whole run
    VideoRecorder recorder;
    uint64_t videoFrame = 0; // (the frame the last picture handed to it was of)
    bool shooting = false;   // (a screenshot being taken: the window's line about the recording not in it)
    void RecordVideo();      // (starts or stops)
    bool StartVideo(const std::string &path);
    void StopVideo();
    // Each frame run while recording: its sound (the game's, as heard; and the custom soundtrack's, at its rate) and the
    // picture as screenshots take it, without the port's notices at the bottom
    void VideoFrame(const int16_t *sound, size_t soundFrames, const float *music, size_t musicFrames, int musicRate);
    // The instant replay (cps2recomp's, video_record.h): the last seconds of play (the Video page's Replay length) kept
    // as states a second apart and every frame's controls; Save replay (Alt+Shift+F12) plays them again into a video, a
    // few frames in each tick beside the game, which goes on as it does. At each kept state the replay is put back to
    // it, so that whatever a frame run again does differently (a save state loaded, the board reset) lasts a second at
    // most. A CPS-3 state is about 10 MB (its 8 MB of character RAM), so the kept states share their unchanged 64 KB
    // blocks with the one before (InstantState, rewind.h): about a megabyte a second. A guest stage's board (Machine::KeepStage),
    // which a save state does not hold, is kept beside each state, and stepped in the replay as RunFrame steps it.
    // (Not `replay`: that is the match replays', replay.h.)
    using InstantState = BlockState;
    struct Instant {
        struct Kept {
            uint64_t frame = 0; // (the state before this frame ran)
            InstantState state, stage;
        };
        struct Input {
            uint16_t players[cps3recomp::Machine::kMaxPlayers] = {};
            bool service = false, test = false;
        };
        std::deque<Kept> kept;    // (the oldest first)
        std::deque<Input> inputs; // (every frame's since the oldest kept)
        uint64_t inputsFrom = 0;  // (the frame inputs.front() is of)
        // Being made: the states and controls taken when it was asked for, the replay's own machine and game as a
        // state between ticks (and its stage board's), its next frame and the frame it ends before
        bool making = false;
        std::deque<Kept> from;
        std::vector<Input> made;
        uint64_t madeFrom = 0, at = 0, end = 0;
        std::vector<uint8_t> state, stage;
        int ticks = 0;                    // (the ticks it was made in, and their longest: said when it is saved)
        double longest = 0, swapping = 0, total = 0; // (ms; swapping: the longest the machines' swap took, of a tick)
        // (ms, as they have been lately: a tick's swap of the machines, and one of its frames, which decide whether the
        // time a tick has to spare is enough; and the ticks passed over for want of it in a row)
        double swapCost = 4, frameCost = 2;
        int passed = 0;
        VideoRecorder recorder;
    } instant;
    void ReplayKeep(const uint16_t *pressed); // (each frame, before it runs)
    void SaveReplay();
    // Rewind and the practice point (docs/FEATURES.md), the Game page's switches, never online nor in a match replay
    // played. Rewind: while rewindHeld (R, or a gamepad's left trigger, held), a kept state back each tick, three
    // frames, shown and unheard; let go, the game plays on from there. The states are kept every kRewindEvery frames
    // before they run, for about half a minute, sharing their unchanged blocks (rewind.h, StateRing). The practice
    // point: ']' (a gamepad's left shoulder held) keeps the game as it is; then Backspace (the shoulder tapped) puts it
    // back, and Backslash (the shoulder with the left trigger held) shows the last attempt from it again, the controls
    // as they were pressed, until a button is pressed.
    static constexpr int kRewindEvery = 3;
    static constexpr size_t kRewindMost = 600, kRewindMostBytes = size_t{384} << 20;
    struct Rewind {
        StateRing ring;
        bool was = false; // (rewinding the tick before)
        int ticks = 0;    // (how long it has been held, for the notice)
        bool went = false; // (it went back at least once this hold: only then is there a countdown)
        // The countdown after rewind (feature rewind_countdown): host-side only, in no state nor replay; until when, the last
        // tick it was seen in (a gap means the menu was open) and the frame it began at (another one: the game was moved)
        bool counting = false;
        std::chrono::steady_clock::time_point until, seen;
        uint64_t countFrame = 0;
    } rewind;
    static constexpr int kRewindCountSeconds[4] = {0, 1, 3, 5}; // (the feature's choices: Off, 1, 3, 5 seconds)
    bool rewindResumed = false;                                 // (the countdown just ended: the frame clock starts again)
    void RewindCountdownDrop();
    bool rewindHeld = false; // (set by the window each tick; tests: 'w' switches it)
    bool RewindOn() const;
    void RewindKeep(const uint16_t *pressed); // (each frame, before it runs)
    bool RewindTick();                        // (a tick while held: false if there was nothing to go back to)
    struct Practice {
        std::vector<uint8_t> state, stage; // (none: no point set)
        uint64_t frame = 0;
        std::vector<StateRing::Input> attempt, last, replay; // (since the point; the attempt before; being replayed)
        bool replaying = false;
        size_t replayAt = 0;
        uint16_t heldAtReplay[cps3recomp::Machine::kMaxPlayers] = {};
    } practice;
    bool PracticeOn() const;
    void PracticeSet();
    bool PracticeBack();                   // (false: no point set)
    bool PracticeReplay();                 // (false: no point set)
    void PracticeInput(uint16_t *pressed); // (each frame, before it runs: the replay's controls, and the attempt kept)
    void GoneBack();                       // (the frame count gone back: what came after it forgotten)
    void Said(const char *what);           // (a few seconds at the bottom of the picture)
    // Each tick: frames of the replay being made, in about `budget` ms (the time the window's tick has to spare, as
    // the frontend reckons it: none at all is taken when that is less than a swap and a frame, but for one tick in 30
    // so that it ends; headless: 8 frames a tick, whatever they take)
    void ReplayMake(double budget = 4);
    // One tick; true if the game ran (so that there is a new picture and sound)
    bool Tick();
    // A replay's jump under way: 0 none, 1 the last picture stays up, 2 long enough for the loading screen
    int Jumping() const;
    // The keys that work while playing: 'p' stops and starts, 'o' goes on by a frame, '-' and '=' change the
    // speed, 'k' does the game's command with the key `n` (runtime/game.h, kKeyRestart...), 'n' asks a
    // Multi game run for its next game ('h': its fast forward on and off, for tests; 'z' the zoom pressed for player
    // `n` + 1, 'm' its camera moved a step, `n` 1-4 left, right, up, down, for tests; 'r' Reset game, F3: online for both players)
    void Key(char key, unsigned n = 0);
    void RunCommand(size_t index);
    // (rapid fire: how long each player has held each button)
    uint32_t rapidHeld[cps3recomp::Machine::kMaxPlayers][16] = {};
    void RapidFire();
    // The custom soundtrack (soundtrack.h): its files, played while the port's custom_soundtrack feature is on
    SoundtrackPlayer soundtrack;
    bool soundtrackOn = false;
    int soundtrackValue = 0; // (the feature's choice: 1 on, 2 on with the playlist shuffled, 3 the Dreamcast's: DreamcastFolder)
    std::string DreamcastFolder(std::string &note); // (its music copied from the player's disc image, once: dreamcast.h)
    bool DreamcastThere();                          // (... copied already, or a disc image where it is looked for)
    std::string SoundtrackFolder() const;
    void SoundtrackFollow(); // (each frame: the feature switched on or off in the menu)
    int coinFrames = 0;   // frames left of the menu's coin
    int start2Frames = 0; // ... and of its press of player 2's Start
    int testFrames = 0;   // ... and of its press of the test switch

    // What the menu asked for (it is closed if that went well)
    void MenuAct(Menu::Action action);
    bool quit = false; // the player chose the menu's "Quit game": the frontend stops
    // The game's picture at the size the menu is drawn at (4:3, three times the lines; or `wantWidth` x `wantHeight`)
    void MenuPicture(std::vector<uint32_t> &pixels, uint32_t &width, uint32_t &height, int wantWidth = 0, int wantHeight = 0) const;
    // The picture with the readout over it (runtime/game.h, SetHud), as the window and screenshots show it; and
    // where on it the readout's panels went (none: not asked)
    // (`notices`: the port's lines at the bottom too, as the window has them: the speed, the zoom, a screenshot saved...)
    void Shown(std::vector<uint32_t> &pixels, std::vector<SDL_Rect> *panels = nullptr, bool notices = true) const;
    // The camera's zoom (zoom.h), the window's: a gamepad's left stick held and a shoulder pressed
    Zoom zoom;
    // The picture for the window, a step of the zoom on: as Shown, or zoomed (true), as `zoomed` says (present.h)
    bool Windowed(std::vector<uint32_t> &pixels, Zoomed &zoomed);
    // ... in two: the zoom's step and the readout's counts on (once a shown frame), then the picture made
    void WindowedStep();
    bool WindowedPicture(std::vector<uint32_t> &pixels, Zoomed &zoomed);
    // Whether Shown would add nothing to the machine's picture and the window would show it unzoomed: no readout, no
    // line at the bottom, nothing online. Then the GPU may draw the picture from the native interface
    // (Presenter::ShowNative) in place of the CPU's
    bool ShownPlain() const;
    // ... and what Shown would put over the picture, as an overlay the GPU puts over its own (NativeGpu::Overlay: empty
    // when nothing); zoomed (true), as Windowed zooms (the overlay rawAbove)
    bool WindowedOverlay(std::vector<uint32_t> &overlay, Zoomed &zoomed) const;
    // ... and the menu's picture's (MenuPicture with the menu drawn over it), the menu's picture's size
    void MenuOverlay(std::vector<uint32_t> &overlay, uint32_t &width, uint32_t &height, int wantWidth = 0, int wantHeight = 0) const;
    // ... with `over` drawn in the menu's place (Set up buttons: recomp-common's button_panel.h)
    void MenuOverlay(std::vector<uint32_t> &overlay, uint32_t &width, uint32_t &height, int wantWidth, int wantHeight,
                     const std::function<void(uint32_t *pixels, int width, int height)> &over) const;
    // The model viewer's panel (runtime/model_panel.h) over a picture of this size; and as an overlay of `width` x `height` with
    // the picture at `where` (each colour multiplied by its alpha: Presenter::SetOverlay). It is drawn on the board's own
    // picture (ShownOver) where the menu is, and with no window (its pictures); else over the window, at the screen's size
    bool PanelOnPicture() const;
    void WindowShot(const std::string &path) const; // (--window-shots)
    void DrawModelPanel(uint32_t *px, int W, int H, bool crt) const;
    void ModelPanelOverlay(std::vector<uint32_t> &pixels, int width, int height, const SDL_FRect &where) const;
    // What Shown puts over a picture (the readout, the lines at the bottom, online's names and chat)
    void ShownOver(std::vector<uint32_t> &pixels, std::vector<SDL_Rect> *panels = nullptr, bool notices = true) const;
    mutable std::vector<uint32_t> m_probeBlack, m_probeWhite;
    // Set by the frontend: the picture goes to the window through SDL's GPU API with the native video's renderer
    // (Presenter::CanShowNative): each frame is then made for the GPU (Machine::gpuPicture) unless the menu is open
    bool gpuPresent = false;
    // How many pixels a line of it has (the machine's picture: wider when the game's sources ask)
    int ShownWidth() const {
        return machine->PictureWidth();
    }
    std::string StatePath(int slot) const;
    static uint32_t StateVersion(); // (a state's, as this build writes it)
    // Match replays (replay.h): a match kept as it is played (ReplayBefore and ReplayAfter around each of the port's
    // own frames; online, ReplayBegin as the match starts and ReplayConfirmed for each frame that has both sides' real
    // controls), ended and written (ReplayEnd); one played back (ReplayPlay; ReplayBefore then gives the frame its
    // controls), gone about in (ReplaySeek, ReplayControls each tick, ReplayRetry for the restart key) and stopped
    // (ReplayStop: the player's own game back as it was, or not). ReplayLine: what the bottom of the screen says.
    Replay replay;
    std::string ReplayFolder() const;
    void ReplayBegin(bool online);
    void ReplayEnd(bool keep = true);
    void ReplayConfirmed(uint64_t at, const uint16_t *pads);
    void ReplayBefore(uint16_t *pressed);
    void ReplayAfter();
    bool ReplayPlay(const std::string &path, std::string &error);
    void ReplayStop(bool putBack);
    void ReplaySeek(int64_t to);
    bool ReplayRetry();
    void ReplayControls();
    std::string ReplayLine(int which) const;
    std::vector<Replay::Entry> replayList; // (as the menu last listed them)
    // The input lag readout (the port's input_lag feature), in three parts. The game's: how many frames after a press
    // the picture first shows it, found in a fight by running the next frames both ways from one state (nothing held,
    // and player 1's light punch held: the first frame whose picture is not the same), the least of the tries (a
    // fighter that cannot move answers nothing). Run-ahead's frames off that. The port's: from a key or button going
    // down (the event's own time) to the frame that has it handed to the screen, the window's to say (LagPressed,
    // LagShown). What the screen itself adds is not known here.
    struct Lag {
        static constexpr int kFrames = 10, kTries = 3;
        int game = 0, tries = 0;   // (0: not found yet)
        uint64_t nextAt = 0;
        bool wasOn = false;
        bool wasLess = false;      // (One frame less when it was searched: the frames counted are the shown pictures')
        uint64_t pressedAt = 0;    // ns; 0: no press waiting to be shown
        double portMs = 0;
        int presses = 0;
    } lag;
    void LagMeasure();
    void LagPressed(uint64_t ns);
    void LagShown(bool ran, uint64_t ns);
    std::string LagLine() const;
    std::string PlayerFolder() const; // (the one settings.ini and the saves are in, with a slash; "" if none)

    bool Init(std::string &error);
    // The shader preset to draw with (shading.h): --shader's, or the Display page's Shader's; "" for none (and for Your
    // own with no preset to draw with, `why`, for the player)
    std::string ShaderPreset(std::string *why = nullptr) const;
    // The Shader's Your own (own_shader.h, recomp-common/own_shaders.h): the preset chosen by its name, settings.ini's
    // [shader] own ("": the first found), which the launcher and the menu's Your own preset row choose; the folders it is
    // looked for in, this game's own (beside settings.ini) and the one every game shares (the launcher's); and why the
    // preset could not be drawn, for the frontend to tell the player (over the picture and in the menu)
    std::string ownShader;
    std::filesystem::path OwnShadersGame() const;
    std::filesystem::path OwnShadersShared() const;
    std::string shaderProblem;
    // The shader's own settings (the menu's Shader settings page, recomp-common/shader_params.h): kept for each shader in
    // the launcher's shader_settings.ini, the same in every game,
    // by its key (the Shader's choice, "crt-lottes"; Your own's preset, "own:" and its name; --shader's file,
    // "file:" and its name). The frontend gives each shader loaded (ShaderLoaded; none: nullptr, the presenter closed) and
    // the way to set a value in it (setShaderParameter); the menu's rows are made from them. shaderRowsStale: the rows to
    // be made again for another shader, once the menu has done with what it is doing (never from inside its callbacks)
    void ShaderLoaded(const std::vector<recomp::shaders::Parameter> *parameters, const std::string &preset);
    std::function<void(const std::string &, float)> setShaderParameter;
    bool shaderRowsStale = false;
    std::vector<recomp::shaders::Parameter> shaderParameters;
    std::vector<float> shaderValues; // (each one's value now, in shaderParameters' order)
    std::string shaderKey;
    // The FPS counter (the Display page's fps_counter): the frames handed to the screen each second, counted over the
    // last half second (FrameShown: the frontend's, as each is)
    // `workNs`: this machine's work on it, from the frame's top to the picture's handing over, without the waits (0: a
    // frame not to count, stopped, slowed or fast forward): the Frame time graph's (frame_time_graph)
    void FrameShown(uint64_t ns, uint64_t workNs);
    recomp::FrameTimeGraph frameTime;
    uint64_t frameTimeAt = 0; // (when the last frame counted was shown)
    double fps = 0;
    uint64_t fpsFrom = 0;
    unsigned fpsFrames = 0;
    // Your own bezel's folder (bezel.h)
    std::string BezelFolder() const;
    // One frame: input (window, movie or made up), the machine, the per-frame outputs
    void RunFrame();
    // The frame itself, with these controls: what makes the next frame from the last (all that online play runs
    // again in a rollback)
    void Step(const uint16_t *players);
    // The machine and the game's sources, kept in memory and put back (run-ahead's and rollback's)
    void KeepState(std::vector<uint8_t> &data, bool inMemory = false);
    void PutBackState(const std::vector<uint8_t> &data, bool inMemory = false);
    RollbackTest rollbackTest;
    void RollbackFrame(const uint16_t *real);
    // Online play (netplay.h): the other side found before the first frame, and each frame run through it
    std::unique_ptr<Netplay> net;
    bool connecting = false; // (the other side not found yet: a window shows the wait)
    bool leaving = false;    // (online, waiting: Esc asked whether to leave; said on the screen until answered)
    bool cameIn = false;
    // (this side's player has pressed Start in the match: "PRESS START TO JOIN" is said until then)
    bool otherIn = false;
    // Online: each side's win streak (matches won in a row, the other player's against them), by the board's player:
    // the matches the set counts (Netplay::Set, from Game::matchResult on confirmed frames), said under the life bars
    // from two on. Each player's machine counts the same, both running the same game. Started again when the host
    // swaps the sides.
    int streak[2] = {};
    void OnlineWon(int side);
    void OnlineSidesSwapped();
    // Online: the chat (issue #196). Each line is said on the picture for a while (`until`, a tick), the newest
    // lowest; and the line this side's player is typing, while they type one (the frontend's: Enter sends it, Esc
    // puts it away; the keyboard is the chat's meanwhile, not the game's)
    struct ChatLine {
        std::string text;
        uint64_t until;
        bool own;
    };
    std::deque<ChatLine> chat;
    bool typing = false;
    std::string typed;
    uint64_t chatHintUntil = 0; // (how to chat, said under the chat for a while as a match begins)
    void Say();       // (the typed line: sent, and said with the rest)
    void HearChat();  // (the other side's lines that have come)
    bool StartOnline(std::string &error);
    // The in-game menu's Online page (issue #196): a match hosted while the game goes on as the player's own, offline
    // (its modes, cheats, the menu, save states, pause: all as without it), `waitingHost` listening meanwhile (PumpHost:
    // every tick, and while the menu is open), listed in the lobby under the launcher's name if the player has one.
    // When someone comes (MatchComing, from Netplay::Waiting) the game starts from the board's reset with the match's
    // features, for both players alike. The menu's row again stops hosting (StopHosting). After the match the player's
    // own game and features are back (BackToSolo): still hosted with the same code when the other player left, not
    // when this one did.
    // Early frame (early_frame.h): a frame started by a press, kept so that it can be run again with what arrives
    // before the board would have read the controls
    struct Early {
        bool started = false, pending = false;
        uint16_t before[cps3recomp::Machine::kMaxPlayers] = {}, read[cps3recomp::Machine::kMaxPlayers] = {};
        std::vector<uint8_t> state;
        size_t attempt = 0, instantInputs = 0;
        uint64_t again = 0;
    } early;
    bool EarlyMay() const;
    bool EarlyAmend(const uint16_t *held);
    bool EarlyAgain();
    void EarlySettle();

    std::unique_ptr<Netplay> waitingHost;
    void HostFromMenu();
    void PumpHost();
    void MatchComing();
    void StopHosting();
    void BackToSolo(bool stillHosting);
    bool hostedFromMenu = false;
    std::map<std::string, int> ownFeatures; // (as they were before the match's: put back by BackToSolo)
    std::string hostNote;                   // (why the hosting stopped, said for a few seconds: until hostNoteUntil)
    uint64_t hostNoteUntil = 0;
    // Esc's question answered yes: the match left, and the game with it unless it was hosted from the menu
    void LeaveOnline();
    // Online, the modes played in a match (Netplay::Command): an event of `player`'s, run on both sides before frame
    // `at`: "mode=N:SEED" (the host's: Game::startOnline) and "row=value" (a player's own fighters and their super arts on
    // the Tag team battle page: player 1's rows the host's, player 2's the other's), commas between. A mode starts with
    // each row as the events before its frame left it (onlinePickLog: a rollback may have run a later pick already)
    // (`player`: the sender's machine, 0 the host's; `side`: the board's player that machine plays at that frame, whose
    // fighters' rows it picks: Swap sides moves them)
    void OnlineEvent(int player, int side, const std::string &text, uint64_t at);
    // Both players back to character select (netplay.h, OnlineReselect): the asks, and the board's way there after
    // them (Step), kept with the game's state in a rollback (Netplay::Kept)
    OnlineReselect onlineReselect;
    bool OnlineReselectHere() const;
    // Reset game in a match of two (the match menu's row, F3): either player's, at once for both ("reset=1"), the board
    // started again at the event's frame, any mode ended (OnlineEvent)
    bool OnlineResetHere() const;
    void OnlineResetGame();
    void OnlineReselectBoot();
    std::map<std::string, std::map<uint64_t, int>> onlinePickLog;
    std::map<std::string, int> onlinePickBase; // (each row as it was before its first event)
    // The host's pause for choosing: while the host's match menu is open the game stands still for both ("setup=1",
    // the host's event; "setup=0" when it closes), and the other player's opens by itself. The other player says
    // "ready=1" when their fighters are chosen (a pick of theirs after it takes it back); a mode other than Versus starts
    // only with the other player ready at its frame (the host's Start waits for it: onlinePendingMode). By frame, as the
    // picks are, so that a rollback runs them again alike; the paused frames are left out of match replays.
    // Only the events themselves are kept (a rollback runs them again alike); what they make of the pause and Ready is
    // worked out from them (OnlineSetupScan), a mode's start being the same at its frame on both sides.
    std::map<uint64_t, int> onlineSetupLog; // (the host's "setup": frame, value)
    std::map<uint64_t, int> onlineModeLog;  // (the host's "mode": frame, mode)
    std::map<uint64_t, int> onlineReadyLog; // (the other player's Ready as their frame's events leave it: a pick, 0)
    struct OnlineSetupState {
        bool paused = false, ready = false;
        uint64_t pausedFrames = 0; // (how many frames before were paused)
    };
    OnlineSetupState OnlineSetupScan(uint64_t before) const; // (the events of the frames before `before`)
    bool OnlinePausedAt(uint64_t at) const;
    uint64_t OnlinePausedBefore(uint64_t at) const;
    bool OnlineOtherReady() const; // (the other player's Ready, as the frames run so far have it)
    bool onlineSetupSent = false;                   // (the host: what it last said)
    int onlinePendingMode = -1;                     // (the host: a Start waiting for the other player's Ready)
    int onlineReadyMine = -1;                       // (the other player: Ready as chosen, before its event has run)
    void OnlineSetupFrame();                        // (each tick of a match: the host's pause and its Start)
    // Esc in a match: the match's own menu (Menu::OpenOnline), drawn over the game, which goes on: the host's modes to
    // start (OnlineCommand), this player's own picks for them (onlinePicks, sent as events), leaving. Watching, or a
    // host waiting, Esc asks only whether to leave (`leaving`, answered by LeaveQuestion)
    void OpenOnlineMenu(bool keep = false);
    void OnlineCommand(size_t index);
    void LeaveQuestion(unsigned pressed);
    std::vector<int> onlineModes;           // (the menu's commands' modes, in its order)
    std::vector<std::string> onlineMore;    // (and the commands after them: "swap", "reselect", "reset")
    std::vector<std::string> onlineRows;    // (the menu's features' rows: the game's features they stand for)
    std::map<std::string, int> onlinePicks; // (this player's picks as chosen, before their events have run)
    int onlineTeamSize = -1;                // (team_size value the open online menu was built with)
    void HearEvents();
    std::string onlineShot; // (tests, --menu online: the picture with the match's menu, written once the frame is drawn)
    void Matched();
    void ArcadeFrame(); // (--net-arcade: the host's own play while it waits for the other player)
    // A window's match that ended with the other side gone: the host waits for them to come back (the same code, or
    // its address), the joining side goes to the host again; the game starts over from the board's reset, the host's
    // sent whole to the other (Netplay's state). `rejoin` says why, while it is waited for.
    void Again(const std::string &why);
    std::string rejoin;
    uint64_t againAt = 0; // (joining: the tick to try again at)
    // `shown`: called at the last frame run ahead, the one shown, before the machine is put back (the scene export's:
    // the picture and what it was drawn from are that frame's there)
    void RunAhead(void (*shown)(Port &port) = nullptr);
    int RunsAhead() const;     // (the frames RunAhead runs ahead now: 0 when it does not)
    int LessFrames() const;    // (... and before them, One frame less's: 1 when on, else 0)
    bool RunsAheadMay() const; // (nothing stops run-ahead: not paused, slowed, fast-forwarded, online, a mode that forbids it...)
    // Run-ahead's choice, Auto's level, and the game's own lag as the cap (auto_ahead.h). AutoAheadFrame, once a frame, is
    // told how long the frame's work took and chooses Auto's level for the frames from the next on.
    int Hideable() const; // (the frames run-ahead can hide: -1 while the game's own lag is not found)
    void AutoAheadFrame(uint64_t workNs);
    AutoAhead autoAhead{1000.0 / cps3recomp::Machine::kFramesPerSecond};
    bool autoWas = false;
    struct BoardTime {
        uint64_t ns = 0, count = 0; // (the board frames run since AutoAheadFrame was last called: the game's and those ahead)
    } boardTime;
    // How many frames the last frame ran ahead (0: none), and the controls it ran them with: so that a scene saved
    // between frames (from the menu, paused) is taken of the frame shown, the same frames run again (RunAheadAgain)
    int ranAhead = 0;
    uint16_t ranAheadWith[cps3recomp::Machine::kMaxPlayers] = {};
    void RunAheadAgain(void (*shown)(Port &port));
    void RunFramesAhead(int ahead, const uint16_t *held, void (*shown)(Port &port));
    void Finish();
    uint32_t StateHash() const;
    bool SaveState(const std::string &path, std::string &error);
    bool LoadState(const std::string &path, std::string &error);
};

int RunWindowed(Port &port);
// The collection: one launcher for every game (launcher/CMakeLists.txt, COLLECTION), its program beside the games'
// and the name of its folder (its launcher.ini; each game keeps its own folder, named by the game). The repository's
// collection.cfg names them (the top CMakeLists.txt passes them on)
inline constexpr const char *kCollectionExe = RECOMP_COLLECTION_EXE;
inline constexpr const char *kCollectionLauncher = RECOMP_COLLECTION_EXE "-launcher";
inline constexpr const char *kCollectionName = RECOMP_COLLECTION_NAME;
// The game is one of the collection's (its launcher is beside it)
bool InCollection();
// The optional features as the launcher lists them (--list-features)
std::string LauncherFeatureList();
// The launcher's own folder (launcher.ini's), the collection's or the game's; empty if there is none
std::filesystem::path LauncherFolder();
#ifdef __ANDROID__
// Android (port/android.cpp): the game's folder and log, which its activity says, before anything else
void StartOnAndroid();
#endif

// The Display page's choices (the port's display_* and window_size features): how the picture is fitted to
// the window, and how many times the board's lines the window opens
Scaling DisplayScaling();
Shape DisplayShape();
// The size an SVG of the board's pixels is shown at (image_files.h, WriteSvg; cps2recomp's issue #368): three times its
// rows tall, its pixels as the Display page shows them (on the board's 4:3 screen narrower than tall; or square)
inline void SvgSize(int columns, int rows, double &width, double &height) {
    height = rows * 3.0;
    width = columns * 3.0 * (DisplayShape() == Shape::SquarePixels ? 1.0 : (4.0 / 3.0) / (384.0 / 224.0));
}
int WindowSize();
// The Display page's Bezels (bezel.h), and its Full screen as: true for a borderless window as large as the screen in
// place of full screen (never with the arcade monitor's resolution)
Bezel DisplayBezel();
bool BorderlessFullScreen();
// The Arcade monitor page (recomp-common's arcade_sdl.h and arcade_screen.h): the board as it sees it (384 x 224 at
// 59.6 Hz), the player's choices now, the CRT output (0 off, 1 TV, 2 arcade monitor), whether it is on (never a
// borderless window then), the screen (0: the main one, 1..3: the others in the system's order; Auto looks for the
// CRT) and whether the menu is compact because the player chose it (never: on the CRT itself, by itself)
recomp::sdl::ArcadeBoard ArcadeBoardPicture();
recomp::sdl::ArcadeChoices ArcadeChosen();
int CrtOutput();
bool ArcadeResolution();
int DisplayScreen();
bool CompactMenuChosen();

} // namespace port
