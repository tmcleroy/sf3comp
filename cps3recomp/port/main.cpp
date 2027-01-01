// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp); from cps2recomp.
//
// The port's entry point: reads the ROM set, runs the game, shows and plays what it makes. (cps2recomp's, with the
// CPS-2's own parts taken out: its sound CPU and driver, the board timing, the custom soundtrack, extra sets.)
#include "../recomp-common/start_launcher.h"
#include "game_info.h"

#include "../runtime/game.h"
#include "../runtime/state.h"
#include "crash_log.h"
#include "hud.h"
#include "png_write.h"
#include "image_files.h"
#include "present.h"
#include "port.h"
#include "../runtime/model_panel.h"
#include "state_file.h"
#include "dreamcast.h"
#include "i18n.h"
#include "../runtime/recomp.h"
#include "../recomp-common/arcade_screen.h"
#include "../recomp-common/borderless.h"
#include "../recomp-common/folders.h"
#include "../recomp-common/menu_sdl.h"
#include "../recomp-common/menu_theme_file.h"
#include "../recomp-common/overlay_text.h"
#include "../recomp-common/own_shaders.h"
#include "../recomp-common/proxy.h"
#include "../recomp-common/settings.h"
#include "../recomp-common/shader_params.h"
#include "../recomp-common/state_slots.h"
#include "../recomp-common/text.h"

#include <SDL3/SDL_main.h> // (on Windows the game is a windowed program: its main is called from WinMain)

#include <zlib.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <iterator>
#include <random>
#include <set>
#include <sstream>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#endif

using namespace cps3recomp;

namespace port {

bool Movie::Load(const std::string &path) {
    FILE *f = fopen(path.c_str(), "r");
    if (!f) {
        return false;
    }
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        unsigned long long frame;
        unsigned p[4] = {};
        if (line[0] != '#' && sscanf(line, "%llu %x %x %x %x", &frame, &p[0], &p[1], &p[2], &p[3]) >= 3) {
            changes[frame] = {static_cast<uint16_t>(p[0]), static_cast<uint16_t>(p[1]), static_cast<uint16_t>(p[2]), static_cast<uint16_t>(p[3])};
        }
    }
    fclose(f);
    return true;
}

bool Movie::Save(const std::string &path) const {
    FILE *f = fopen(path.c_str(), "w");
    if (!f) {
        return false;
    }
    // (as many players as any line has a press for, and two at least: a two-player movie is as it always was)
    int players = 2;
    for (const auto &[frame, pads] : changes) {
        for (int n = 2; n < static_cast<int>(pads.size()); n++) {
            players = pads[n] ? std::max(players, n + 1) : players;
        }
    }
    fprintf(f, "# cps3recomp input movie: frame player1 player2%s%s (pressed bits, hex)\n", players > 2 ? " player3" : "", players > 3 ? " player4" : "");
    for (const auto &[frame, pads] : changes) {
        fprintf(f, "%llu", static_cast<unsigned long long>(frame));
        for (int n = 0; n < players; n++) {
            fprintf(f, " %04x", pads[n]);
        }
        fprintf(f, "\n");
    }
    fclose(f);
    return true;
}

namespace {
    constexpr uint32_t kStateVersion = 9; // (2: the colours made again from colour RAM, not kept; 3: the custom soundtrack's place;
                                          // 4: the native mixer's voices; 5: the team battle's super arts and online flag;
                                          // 6: the training's timed super arts; 7: the dummy's count down before recording;
                                          // 8: the same layout, the board's timing anew, so that a match kept before is not replayed;
                                          // 9: the online tag team battle's rounds)

    bool ReadFile(const std::string &path, std::vector<uint8_t> &data) {
        FILE *f = fopen(path.c_str(), "rb");
        if (!f) {
            return false;
        }
        fseek(f, 0, SEEK_END);
        data.resize(static_cast<size_t>(ftell(f)));
        fseek(f, 0, SEEK_SET);
        const bool ok = fread(data.data(), 1, data.size(), f) == data.size();
        fclose(f);
        return ok;
    }
    bool WriteFile(const std::string &path, const void *data, size_t size) {
        FILE *f = fopen(path.c_str(), "wb");
        if (!f) {
            return false;
        }
        const bool ok = fwrite(data, 1, size, f) == size;
        fclose(f);
        return ok;
    }
    // "FRAME:path"
    bool AtFrame(const std::string &spec, uint64_t frame, std::string &path) {
        const size_t colon = spec.find(':');
        if (spec.empty() || colon == std::string::npos || strtoull(spec.c_str(), nullptr, 10) != frame) {
            return false;
        }
        path = spec.substr(colon + 1);
        return true;
    }
    uint64_t Random(uint64_t &state) {
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        return state;
    }
} // namespace

// Every game's features that come from the port itself (after the game's own: RegisterGame), for the game and
// for the list the launcher asks for (--list-features)
void RegisterPortFeatures() {
    // (the Input latency page under Game: Run-ahead and Early frame, matching cps2recomp)
    TheGame().pages.push_back({kInputLatencyPage, "Game",
                               "Less input lag than the board, each its own way. The game plays the same with any of them."});
    // (run_ahead: Port::RunAhead)
    TheGame().features.push_back({"run_ahead", kInputLatencyPage, "Run-ahead",
                                  "Shows the game a frame or two further on than it is, so that what you press is seen sooner than "
                                  "on the board (input lag taken away). The game runs as it does without it; it takes two to four "
                                  "times the processor. Never more frames than the game's own lag less one (found in a fight; until "
                                  "then Auto runs 1 at most). Auto: as many as this machine has time for, from none to 3: fewer as "
                                  "soon as frames start coming late, more again once a few seconds show the next fits. Online too, "
                                  "each player's own: the other player's moves in the frames ahead are guessed, and put right as "
                                  "they come.",
                                  0, port::kRunAheadChoices, port::kRunAheadIds, port::kRunAheadNumbered});
    // (early_frame: frontend_sdl.cpp, the wait for the next frame)
    TheGame().features.push_back({"early_frame", kInputLatencyPage, "Early frame (experimental)",
                                  "A press or a release starts the game's next frame at once, instead of waiting for the "
                                  "board's next one: up to a frame (8 ms on average) taken off the input lag, beside what "
                                  "run-ahead takes. The frames after it keep the board's pace, so the game's speed is the "
                                  "same; the picture before the press is shown for less than a frame. What is pressed together, "
                                  "buttons and directions, is read together, as on the board. Online too, each player's own, "
                                  "where the input delay is 0. With VSync off only (with it on, the frame still waits for the "
                                  "screen).",
                                  0});
    // (one_frame_less: Port::LessFrames, run with run-ahead's frames in Port::RunAhead)
    TheGame().features.push_back({"one_frame_less", kInputLatencyPage, "One frame less (experimental)",
                                  "The board shows each frame's objects a frame after the game made them: it hands them over at the next "
                                  "vertical blank. On, that next picture is shown as soon as the frame ends, by running the board a frame "
                                  "on unseen, with the controls as they are held, and putting it back: a full frame (16.8 ms) less input "
                                  "lag, and the game runs exactly as without it. In a fight a press shows three frames on (two with this), "
                                  "so the picture is the board's next one; the little the game shows the very next frame (2nd Impact's "
                                  "gauges, a Start between fights) comes when the board shows it. It takes about twice the processor. With "
                                  "run-ahead, run-ahead's frames come after it. Online too, each player's own.",
                                  0});
    // (rewind, practice_point: Port::RewindTick, PracticeSet; docs/FEATURES.md)
    TheGame().features.push_back({"rewind", "Game", "Rewind",
                                  "Hold R (a gamepad's left trigger) and the game runs backwards, three times as fast as play, "
                                  "through its last half a minute or so, unheard; let go and play on from there. Kept as a "
                                  "state every few frames, about 150 megabytes of memory (more on another game's stage). With it "
                                  "on, the left trigger "
                                  "rewinds in place of the tag team battle's Tag. Not online.",
                                  0});
    // (rewind_countdown: Port::Tick, after rewind; the stored value is the choice's number, its seconds Port::kRewindCountSeconds)
    TheGame().features.push_back({"rewind_countdown", "Game", "Countdown after rewind",
                                  "When you let go of rewind, the game waits this long with a countdown over it before it goes "
                                  "on from there, so you are ready. Off: it goes on at once.",
                                  0, {"Off", "1 second", "3 seconds", "5 seconds"}});
    TheGame().features.push_back({"practice_point", "Game", "Practice point",
                                  "] (a gamepad's left shoulder held half a second) keeps the game as it is that instant; "
                                  "Backspace (the shoulder tapped) puts it back, at once and as often as you like; Backslash "
                                  "(the shoulder with the left trigger held) shows your last attempt from it again, the "
                                  "controls as you pressed them, until you press a button. Until a point is set, Backspace "
                                  "does what it does without it (training's Start over). Not online.",
                                  0});
    // (arcade_timing: machine/bus.h, the SH-2's timing as the board's; docs/TIMING.md)
    TheGame().features.push_back({"arcade_timing", "Game", "Arcade timing",
                             "The processor takes the time the board's makes it take: its memory's waits as the game sets the bus "
                             "up, its cache's misses and its pipeline's stalls, so the game does as much in a frame as the board's "
                             "processor does and slows down where the board does. Each memory's time is a real CPS-3 board's, as "
                             "Coin-Op Collection measured it. Off: every access "
                             "is instant. Training, the alternative modes and the viewers keep the "
                             "port's own readable code for the routines it has rewritten.",
                             kFeatureEnhanced});
    // (button_setup: frontend_sdl.cpp, recomp-common's button_panel.h)
    TheGame().commands.push_back({"button_setup", "Game", "Set up buttons",
                                  "A picture of an arcade stick's panel: press the button on your own stick or pad you want for "
                                  "each one as it lights up, so the buttons are set by where they are, whatever they are called "
                                  "or labelled. Then try them; Start keeps them. Kept as the launcher's Controllers page keeps them.",
                                  nullptr});
    // (socd: port/socd.h, in the window's reading of the controls, so online the other side gets them cleaned)
    TheGame().features.push_back({"socd", "Game", "SOCD cleaner",
                                  "What the game sees when you hold two opposite directions at once, as a hit box or a keyboard "
                                  "can (the board passes both on, and games do odd things with them). Neutral: up and down is "
                                  "neither, left and right is neither. Hit box: up and down is up, left and right is neither. "
                                  "4-way: as Neutral, and no diagonals, the direction pressed last winning. Your own: online "
                                  "the other player's choice is theirs.",
                                  0, {"Off", "Neutral (U+D=N, L+R=N)", "Hit box (U+D=U, L+R=N)", "4-way, no diagonals"}});
    // (rapid_fire: Port::RapidFire)
    TheGame().features.push_back({"rapid_fire", "Game", "Rapid fire",
                                  "A button held down is pressed again and again (fifteen times a second), for the first button or "
                                  "for all of them. The first press is seen at once, as without it.",
                                  0, {"Off", "First button", "Every button"}});
#ifndef __APPLE__
    // (touch_controls, touch_movement: port/touch.h; where there may be a touch screen: a phone, a handheld PC, a Steam
    // Deck; not a Mac)
    TheGame().features.push_back({"touch_controls", "Game", "Touch controls",
                                  "A stick, the six buttons, Coin, Start and the menu on a touch screen. On: shown on a phone "
                                  "until a gamepad or a key is used, and anywhere once the screen is touched; with nothing "
                                  "touched for a few seconds they are no longer drawn. Off: never shown, so a thumb on a "
                                  "handheld's screen does nothing. The in-game menu answers a tap either way.",
                                  0, {"On", "Off"}});
    TheGame().features.push_back({"touch_movement", "Game", "Touch movement",
                                  "Where the touch controls' stick is. Where the finger goes down: anywhere in the left half "
                                  "of the screen away from the buttons, the stick's middle under the finger. Fixed: where it "
                                  "is drawn.",
                                  0, {"Where the finger goes down", "Fixed"}});
#endif
    // (display_*: how the picture is fitted to the window, present.h; the first of each is how it always was)
    TheGame().features.push_back({"display_scaling", "Display", "Scaling",
                                  "Sharp: as large as fits, each pixel a crisp block. Whole pixels: every pixel the same whole "
                                  "number of the screen's pixels tall (a border round it). Smooth: softened all over.",
                                  kFeatureEnhanced, {"Sharp", "Whole pixels", "Smooth"}});
    TheGame().features.push_back({"display_shape", "Display", "Picture shape",
                                  "4:3: as the arcade's monitor showed it. Square pixels: each pixel as wide as it is tall, "
                                  "a little wider than 4:3. Fill: the whole window or screen, stretched to it.",
                                  0, {"4:3", "Square pixels", "Fill"}});
    // (display_bezel: bezel.h, issue #8; the window opens 16:9 with one)
    TheGame().features.push_back({"display_bezel", "Display", "Bezels",
                                  "What fills the window or screen beside a picture narrower than it (4:3 on a widescreen or "
                                  "ultrawide screen). With bezels the window opens 16:9 and the picture keeps its shape in the "
                                  "middle. Black or White, a pattern (Dusk, Carbon, Neon grid, Brushed metal), or Your own: the "
                                  "first .png or .bmp in the bezels folder beside the game's settings, as large as covers the "
                                  "screen, its middle in the middle (a 16:9 picture with a 4:3 hole suits a 16:9 screen).",
                                  0, std::vector<const char *>(std::begin(kBezelChoices), std::end(kBezelChoices))});
    // (side_art*: side_art.h, the game's own pictures beside the picture, made from the player's ROM set by this program
    // run again; not on Android, where it cannot be)
#ifndef __ANDROID__
    {
        static const SideArtPlan plan = ReadSideArtPlan(Port::SideArtLines());
        static const std::vector<std::string> names = SideArtNames(plan), nameIds = SideArtIds(plan);
        // (the first: the first two pictures game.cfg makes that are not a fighter's portrait, in every game its title
        // and a picture of its opening or attract mode; the last: its covers, recomp-common/game_covers.h)
        static const bool art = !plan.moments.empty();
        static const bool fighters = TheGame().fighterName && std::string(Port::SideArtLines()).find(kSideArtFighter) != std::string::npos;
        static std::vector<const char *> pictures, ids;
        if (pictures.empty()) {
            if (art) {
                pictures.push_back("Title and opening");
                ids.push_back("game");
            }
            if (fighters) {
                pictures.push_back("Follow the fighters");
                ids.push_back("follow");
            }
            for (size_t i = 0; i < names.size(); i++) {
                pictures.push_back(names[i].c_str());
                ids.push_back(nameIds[i].c_str());
            }
            pictures.insert(pictures.end(), {"Cover", "Two covers"});
            ids.insert(ids.end(), {"cover", "covers"});
        }
        TheGame().features.push_back({"side_art", "Display", "Side art",
                                      art ? "What fills the room a 4:3 picture leaves in a wide window (with widescreen on, only what is "
                                            "left beside its wider picture): the game's own pictures (its title, the art of its opening and "
                                            "its fighters' portraits), its cover, or a blur of the game itself. On: one each side. Split: one "
                                            "picture across both sides, its left half on the left and its right half on the right. The game's "
                                            "pictures are made from your ROM set on the launcher (Tools > Make side art), never while a game "
                                            "plays, and kept in the game's saves folder (side-art/); your own left.png, right.png or split.png "
                                            "there is shown instead. Covers are the launcher's (Tools > Covers). Over the bezel, where there is "
                                            "one. Blurred game: no pictures needed: each side shows the game's own picture as it plays, "
                                            "enlarged to cover the side, blurred and dimmed, in place of the bezels. With it on the window opens 16:9."
                                          : "What fills the room a 4:3 picture leaves in a wide window (with widescreen on, only what is left "
                                            "beside its wider picture): the game's cover, or a blur of the game itself. On: one each side. "
                                            "Split: one cover across both sides, its left half on the left and its right half on the right. "
                                            "Covers are the launcher's (Tools > Covers); your own left.png, right.png or split.png in side-art/ "
                                            "in the game's saves folder is shown instead. Over the bezel, where there is one. Blurred game: each "
                                            "side shows the game's own picture as it plays, enlarged to cover the side, blurred and dimmed, in "
                                            "place of the bezels. With it on the window opens 16:9.",
                                      0, {"Off", "On", "Split", "Blurred game"}});
        // (side_art_blur: how wide Blurred game's blur is, backdrop.h's BackdropDivisor; changed live, as Side art is)
        TheGame().features.push_back({"side_art_blur", "Display", "Side art blur",
                                      "With Side art on Blurred game: how blurred the sides are. Medium: the game still made "
                                      "out behind the blur. Light: half as blurred, the game plainer. Heavy: twice as "
                                      "blurred, its shapes soft.",
                                      0, {"Medium", "Light", "Heavy"}});
        TheGame().features.push_back({"side_art_size", "Display", "Side art size",
                                      "Fit: each picture whole, as large as fits, over a blurred copy of itself. Fill: made as large as "
                                      "fills the side, cut where it is larger.",
                                      0, {"Fit", "Fill"}});
        static const std::string about =
            std::string(art ? "Which pictures: Title and opening (the game's title on the left and a picture from its opening on the "
                              "right; Split: the title); " : "Which pictures: ") +
            (fighters ? "Follow the fighters: in a match, each player's fighter's portrait on their side (from character select), the "
                        "game's own between matches; " : "") +
            (art ? "one of them for both sides; " : "") +
            "Cover: the cover the launcher shows for the game, on both sides; or Two covers: its next cover on the right, where it has "
            "more than one.";
        TheGame().features.push_back({"side_art_picture", "Display", "Side art picture", about.c_str(), 0, pictures, ids});
        // (its folder, where the player's own left.png, right.png and split.png go: Port::SideArtFolder)
        TheGame().commands.push_back({"side_art_show_folder", "Display", "Show side art folder",
                                      "Opens side-art beside your saves in your file manager. Put your own left.png, right.png "
                                      "or split.png there to show it in place of the cover or the game's pictures: it shows as "
                                      "soon as it is there. "
                                              "It can be a PNG, JPG, GIF or BMP of any size; a tall one fits left and right best.",
                                      nullptr});
    }
#endif
    // (display_shader: Port::ShaderPreset, shading.h; the presets are in shaders/ beside the program, kShaderPresets.
    // librashader is in each release, tools/librashader.sh; on Android the presets are unpacked by GameActivity.java)
    TheGame().features.push_back({"display_shader", "Display", "Shader",
                                  "The picture drawn through one of RetroArch's shaders. CRT Geom: a curved arcade monitor. CRT "
                                  "Lottes and CRT Guest: flat monitors, sharp and bright. CRT Royale: the closest to a real "
                                  "monitor's glass and the slowest. CRT Light: lines and a faint mask, for a slow computer. "
                                  "Cathode (by Jeffrey Wilbur): a good slot-mask TV, which blends dithered shadows as one did. "
                                  "CRT DOS (by Retro Crisis, for a 4K screen): a sharp computer monitor, "
                                  "clean, dirty (softer, the colours bleeding) or with scanlines. "
                                  "Scanlines: the lines alone, light, strong, or dark (a black line between each two, best "
                                  "with Whole pixels). xBRZ and ScaleFX: the pixels' edges made smooth "
                                  "lines and curves. Your own: the first .slangp preset in the shaders folder beside the "
                                  "game's settings or in the one every game shares (the launcher's Open shaders folder), or "
                                  "the one chosen under Your own preset. The launcher chooses which of these the menu goes "
                                  "through. The picture's "
                                  "shape and size stay as set; the shader draws its pixels in place of Scaling.",
                                  kFeatureMenuChoices,
                                  {"Off", "CRT Geom", "CRT Lottes", "CRT Royale", "CRT Guest", "CRT Light",
                                   "Cathode", "CRT DOS: clean", "CRT DOS: dirty", "CRT DOS: scanlines", "Scanlines: light",
                                   "Scanlines: strong", "Scanlines: dark", "xBRZ", "ScaleFX", "Your own"},
                                  // (kept by name since OSSC's scanlines were taken out on 2026-11-26: a RetroArch preset
                                  // for that box's "Full" aspect, it drew the picture 4:3 with the sides smeared; a saved
                                  // OSSC is Off)
                                  {"off", "crt", "crt_lottes", "crt_royale", "crt_guest", "crt_light", "cathode", "crt_dos_clean", "crt_dos_dirty",
                                   "crt_dos_scanlines", "scanlines_light", "scanlines_strong", "scanlines_dark", "xbrz", "scalefx", "own"},
                                  {"off", "crt", "crt_lottes", "crt_royale", "crt_guest", "crt_light", "scanlines_light",
                                   "scanlines_strong", "", "scanlines_dark", "xbrz", "scalefx", "own"}});
    // (zoom: the camera, port/zoom.h, from the menu as well as the zoom's buttons; for this run only, as they are)
    if (Zoom::Possible()) {
        TheGame().features.push_back({"zoom", "Display", "Zoom",
                                      "The picture shown larger about a fighter, following it: player 1's or player 2's (1.5x; the "
                                      "zoom's buttons change the size), or both fighters', as close as keeps them both in the "
                                      "picture. Also the left stick's click held with a shoulder (with the right stick's: both), "
                                      "Left Shift with Q, E or W, or a touch screen's Zoom button (both).",
                                      kFeatureSession, {"Off", "Player 1", "Player 2", "Both fighters"}});
    }
    // (online play's readout, each player's own: Port::Shown)
    TheGame().features.push_back({"input_lag", "Display", "Input lag readout",
                                  "At the bottom of the picture: how many frames the game itself takes to show a press (found in a "
                                  "fight, by running the next frames with and without one), what run-ahead takes off that, the "
                                  "port's own time from the press to handing that frame to the screen, and the sum. Your screen's "
                                  "own delay comes on top of it. Not online."});
    // (Port::FrameShown; each player's own online, as the Display page is: netplay.cpp)
    TheGame().features.push_back({"fps_counter", "Display", "FPS counter",
                                  "The frames shown each second, in the top right corner: 59 or 60 at the board's full speed "
                                  "(its screen's 59.6). Fewer means this machine is not keeping up (run-ahead's frames, a heavy "
                                  "shader, a slow processor). Slow motion and fast forward count as shown; the speed itself is "
                                  "said at the bottom."});
    // (Port::FrameShown, recomp-common/frame_time.h)
    TheGame().features.push_back({"frame_time_graph", "Display", "Frame time graph",
                                  "In the top right corner: how long this machine works on each frame, in milliseconds, as bars "
                                  "against the time the board's screen gives one (the line, 16.8 ms): green with time to spare, "
                                  "yellow, then red where frames begin to drop. The FPS counter shows a frame once it is late; "
                                  "this shows how near it is. It is the processor's time: where the graphics chip is what falls "
                                  "behind, the late frame is marked red over the line."});
    TheGame().features.push_back({"online_ping", "Online", "Ping",
                                  "During an online match, the time a packet takes to the other player and back, at the bottom of "
                                  "the picture (\"PING 42 ms\").",
                                  kFeatureEnhanced});
    // (the network readout: Port::ShownOver)
    TheGame().features.push_back({"online_stats", "Online", "Network stats",
                                  "During an online match, at the bottom of the picture. Simple: the ping and JIT, how much it varies, "
                                  "in ms. Detailed adds the last second's rollbacks (the most frames one went back, and how many) "
                                  "and the input delay. Shown in place of Ping and Input delay.",
                                  kFeatureEnhanced, {"Off", "Simple", "Detailed"}});
    // (OverlaySize: the choices' sizes)
    TheGame().features.push_back({"overlay_text", "Display", "Overlay text",
                                  "The size of what the port writes over the game: online names, network stats, notices, chat and "
                                  "the FPS counter. A line that doesn't fit is drawn smaller. A match's code is as large as fits.",
                                  0, {"Medium", "Large", "Extra large", "Small"}});
    // (each player's own, said in the hello; the host gives the sides from both: Netplay::GiveSides)
    TheGame().features.push_back({"online_side", "Online", "Preferred side",
                                  "The side you play in an online match, hosting or joining. If only one player picks a "
                                  "side, they get it; if both pick the same one, it's chosen at random. With No preference "
                                  "on both, the host is player 1. The host can still Swap sides during the match.",
                                  0, {"No preference", "Player 1", "Player 2"}});
    // (the set's format: the host's, Netplay::BeginSet; a game that says who wins its matches, Game::matchResult)
    if (TheGame().matchResult) {
        TheGame().features.push_back({"online_first_to", "Online", "Set format",
                                      "The host chooses Casual, or a set of first to 3, 5 or 10 games, before connecting. Both "
                                      "players see the score at the top of the picture (in Casual, the games each has won). After "
                                      "both confirm the winner of a set, the result is shown briefly, then both return to the "
                                      "launcher. Offline play is unchanged.",
                                      0, {"Casual", "FT3", "FT5", "FT10"}});
    }
    if (TheGame().fighting) {
        TheGame().features.push_back({"match_replays", "Replays", "Keep my matches",
                                      "Every match you play, offline or online, is kept as a small file (the latest 40), and "
                                      "listed here to watch again: with the readouts and hit boxes if you like, stopped, a frame "
                                      "at a time or slowed, and to play on from any moment. Not in training.",
                                      kFeatureEnhanced});
    }
    // (the scene export: Port::SaveScene, SceneClip; scene.h, cps2recomp's)
    TheGame().pages.push_back({"Scene export", "Game",
                               "The picture taken apart: each of the board's layers by itself, as pictures with nothing where a "
                               "layer has nothing, for one frame or a few seconds."});
    TheGame().commands.push_back({"scene_save", "Scene export", "Save scene",
                                  "Saves the picture as it is now, and each of its layers by itself (the board's tilemaps, the objects between "
                                  "them, which hold the fighters, the panel and parts of stages, and its text layer) with nothing where the "
                                  "layer has nothing, in a folder of its own in exports/scenes beside your saves, with a scene.json of the "
                                  "layers' order, back to front. A fight on another game's stage has that stage's layers too. Also Shift+F12.",
                                  nullptr});
    TheGame().commands.push_back({"scene_clip", "Scene export", "Record clip",
                                  "Saves the same for each frame from now, for as long as Clip length says, each layer's frames in "
                                  "a folder of their own (this row again, or Ctrl+F12, stops sooner). The game goes on as it does.",
                                  nullptr});
    TheGame().features.push_back({"scene_clip_length", "Scene export", "Clip length", "How long Record clip records for.", 0,
                                  {"3 seconds", "5 seconds", "10 seconds"}});
    TheGame().commands.push_back({"scene_show_folder", "Scene export", "Show scenes folder",
                                  "Opens exports/scenes beside your saves, where Save scene and Record clip write, in your file "
                                  "manager.",
                                  nullptr});
    // (the Pictures page: Side art's pictures as files, Port::ExportPictures; where the game has side art and the
    // system can run this program again)
#if defined(GAME_SIDE_ART_LINES) && !defined(__ANDROID__)
    TheGame().pages.push_back({"Pictures", "Game", "The game's own pictures as PNG files, and the folder they go to."});
    TheGame().commands.push_back({"pictures_export", "Pictures", "Export pictures",
                                  "Writes the game's own pictures (its title, the art of its opening, each fighter's portrait from "
                                  "character select: Side art's) as PNG files, exactly as the board shows them, to exports/pictures "
                                  "beside your saves. The pictures are made on the launcher first (Tools > Make side art), never by the game as it plays.",
                                  nullptr});
    TheGame().commands.push_back({"pictures_show_folder", "Pictures", "Show pictures folder",
                                  "Opens exports/pictures beside your saves, where Export pictures writes, in your file manager.", nullptr});
#endif
    // (SVG beside the PNGs: cps2recomp's issue #368, image_files.h's WriteSvg)
    TheGame().features.push_back({"export_svg", "Game", "SVG pictures too",
                                  "Screenshots (F12) and Save scene also write SVG pictures beside their PNGs: each pixel a square, so they "
                                  "scale to any size exactly, in the Display page's shape. A scene's has each layer as a layer of its own "
                                  "(scene.svg), for drawing programs. Not for clips.",
                                  0});
    // (the video recording: Port::RecordVideo, video_record.h; cps2recomp's page, the same)
    TheGame().pages.push_back({"Video", "Game", "What you play and hear, recorded as an MP4 video that plays anywhere."});
    TheGame().commands.push_back({"video_record", "Video", "Record video",
                                  "Records the game as you play it, with its sound (the custom soundtrack's too), as an MP4 "
                                  "video in videos beside your saves, until this row again (Stop recording) or Alt+F12. "
                                  "The picture is as screenshots take it, readouts and all, without the lines at the bottom; "
                                  "the video's time is the game's: stopped or in this menu nothing is recorded, and slowed "
                                  "or sped up it plays at the game's own speed.",
                                  nullptr});
    TheGame().features.push_back({"video_size", "Video", "Video size",
                                  "How large Record video makes the picture: so many times the board's lines, each of its "
                                  "pixels a sharp block, in the shape the Display page shows it in.",
                                  0,
                                  {"3 times (672 lines)", "2 times (448 lines)", "4 times (896 lines)", "1080 lines"}});
    TheGame().commands.push_back({"video_replay_save", "Video", "Save replay",
                                  "Saves what was just played, as long as Replay length says, as a video in videos (as Record "
                                  "video's, its sound too): kept all the while, so it needs no recording started. Made beside "
                                  "the game in a few seconds, which goes on meanwhile. Also Alt+Shift+F12.",
                                  nullptr});
    TheGame().features.push_back({"video_replay", "Video", "Replay length",
                                  "How much of what was just played Save replay saves. Kept as a save state every second (what "
                                  "each has the same as the one before kept once) and the controls of every frame: 30 seconds of "
                                  "it is about 40 megabytes of memory, 60 on another game's stage. Not online.",
                                  0,
                                  {"30 seconds", "60 seconds", "10 seconds", "Off"}});
    TheGame().commands.push_back({"video_show_folder", "Video", "Show videos folder",
                                  "Opens videos beside your saves, where Record video writes, in your file manager.", nullptr});
    TheGame().commands.push_back({"online_host", "Online", "Host a match",
                                  "Others can join you online while you play on as you like (modes, the menu, save states): "
                                  "the match's code is at the bottom of the screen to give them, and with your name from the "
                                  "launcher's Online page it's in the lobby too. When someone joins, the game starts over "
                                  "for the match. This row again stops hosting.",
                                  nullptr});
    // (names: shown unless hidden, whatever the preset, so a switch that hides them)
    TheGame().features.push_back({"online_hide_names", "Online", "Hide names",
                                  "During an online match, each player's name is under their life bar, or beside the score at the "
                                  "top in a game that keeps one (the name each gave on the launcher's Online page): this hides them.",
                                  0});
    TheGame().features.push_back({"online_delay", "Online", "Input delay",
                                  "During an online match, how many frames each player's own controls are held back, at the bottom "
                                  "of the picture (\"DELAY 2\"): the host chooses it.",
                                  0});
    // (display_vsync: Presenter::SetVsync, issue #185)
    TheGame().features.push_back({"display_vsync", "Display", "VSync",
                                  "Each picture shown when the screen refreshes, so the picture never tears. The game keeps the "
                                  "board's pace (59.59 frames a second), so now and then a frame stays up for one more of the "
                                  "screen's refreshes (on a 60 Hz screen, about every three seconds), and the controls can be a "
                                  "frame later; on a screen slower than 60 Hz the game slows to it. Off: each picture shown as soon "
                                  "as it's made.",
                                  0});
#ifndef __ANDROID__
    // (display_borderless: frontend_sdl.cpp, GoFullScreen; issue #20)
    static const std::string borderlessText = recomp::sdl::BorderlessDescription("F11 and Alt+Enter", true);
    TheGame().features.push_back({recomp::sdl::kBorderlessFeature, "Display", recomp::sdl::kBorderlessName, borderlessText.c_str(), 0,
                                  std::vector<const char *>(std::begin(recomp::sdl::kBorderlessChoices),
                                                            std::end(recomp::sdl::kBorderlessChoices))});
#endif
    TheGame().features.push_back({"window_size", "Display", "Window size",
                                  "How large the window opens, in times the board's 224 lines (it can be made any size by "
                                  "dragging its edges; full screen is on the launcher's first page and F11).",
                                  0, {"3x", "2x", "4x", "5x", "6x", "1x"}});
    // (crt_output, crt_display: an arcade monitor or a TV of 15 kHz (frontend_sdl.cpp, recomp-common's arcade_screen.h),
    // set on the launcher (kFeatureLauncherOnly), so a mode the monitor may not take is never chosen in the menu while
    // playing. Everything else follows from them: full screen on that screen, a super resolution at the board's exact
    // rate made by Switchres on Windows (no modes to install; else one the system lists, else the desktop's own), the
    // frames synced to the screen, the menu compact)
    // (crt_picture: frontend_sdl.cpp, recomp-common's crt_picture.h; only where Switchres made the mode)
    TheGame().commands.push_back({"crt_picture", "Arcade monitor", "CRT picture",
                                  "The picture's size and place on the CRT, set on the CRT itself: a test grid in place of the "
                                  "game, the d-pad or the arrows moving it, the shoulders or Q and E making it narrower or wider "
                                  "(the mode's own timings, never scaled). Kept for every game on this computer. Only with the "
                                  "CRT output on, on Windows or Linux (X11).",
                                  nullptr});
    static const std::string crtOutput = recomp::sdl::CrtOutputDescription(ArcadeBoardPicture());
    TheGame().features.push_back({"crt_output", "Arcade monitor", "CRT output", crtOutput.c_str(), kFeatureLauncherOnly,
                                  {std::begin(recomp::sdl::kCrtOutputNames), std::end(recomp::sdl::kCrtOutputNames)}});
    TheGame().features.push_back({"crt_display", "Arcade monitor", "CRT screen", recomp::sdl::kCrtScreenDescription, kFeatureLauncherOnly,
                                  {std::begin(recomp::sdl::kCrtScreenNames), std::end(recomp::sdl::kCrtScreenNames)}});
    // (mono_sound: mono_sound.h, in the frontend; only what is heard, so it is each player's own online)
    TheGame().features.push_back({"mono_sound", "Sound", "Mono sound",
                                  "Left and right played together, the same in both ears, so that with one earbud in you hear everything (many "
                                  "games send some sounds to one side only). Off: stereo, as the board plays it.",
                                  0, {}});
    // (custom_soundtrack: soundtrack.h; for a game whose sources follow its music driver: runtime/soundtrack.h)
    if (TheGame().songCount) {
        static std::string about; // (the feature keeps a pointer to it)
        about = "Plays your own music files in place of the board's music; the sound effects and voices are "
                            "the board's. Files named for the game's songs (songs.txt in the folder lists them) replace "
                            "those songs; a folder of any other music plays as a playlist, one file after another. The "
                            "folder is chosen on the launcher's game page. Shuffled: the playlist in a random order.";
        std::vector<const char *> choices = {"Off", "On", "On, shuffled"};
        if (!TheGame().dreamcastMusic.empty()) {
            about += std::string(" Dreamcast arranged: the Dreamcast version's arranged music for the stages, from your own disc "
                                 "image of it (") + TheGame().dreamcastDisc +
                     ": a .cue or .gdi with its tracks, or the .zip or .7z of them) put beside the ROM set or in the soundtrack "
                     "folder; it is copied out once, the first time (a few seconds).";
            choices.push_back("Dreamcast arranged");
        }
        TheGame().features.push_back({"custom_soundtrack", "Sound", "Custom soundtrack", about.c_str(), kFeatureEnhanced, choices});
        TheGame().features.push_back({"custom_soundtrack_volume", "Sound", "Custom music volume",
                                      "How loud your own music plays beside the game's sound effects and voices, on top of any volume in "
                                      "soundtrack.ini.",
                                      recomp::kFeatureSlider, {"100%", "90%", "80%", "70%", "60%", "50%", "40%", "30%", "20%", "10%", "Off"}});
    }
}

Scaling DisplayScaling() {
    return static_cast<Scaling>(std::clamp(FeatureValue("display_scaling"), 0, 2));
}
Shape DisplayShape() {
    return static_cast<Shape>(std::clamp(FeatureValue("display_shape"), 0, 2));
}
Bezel DisplayBezel() {
    return static_cast<Bezel>(std::clamp(FeatureValue("display_bezel"), 0, static_cast<int>(std::size(kBezelChoices)) - 1));
}
bool BorderlessFullScreen() {
    return FeatureValue("display_borderless") == 1 && !ArcadeResolution();
}
recomp::sdl::ArcadeBoard ArcadeBoardPicture() {
    return {Video::kWidth, Video::kHeight, Machine::kFramesPerSecond};
}
recomp::sdl::ArcadeChoices ArcadeChosen() {
    recomp::sdl::ArcadeChoices choices;
    choices.mode = recomp::sdl::CrtMode(CrtOutput());
    choices.screen = DisplayScreen();
    choices.switchres = recomp::sdl::SwitchresBuilt() && CrtOutput() != 0;
    choices.monitor = recomp::sdl::CrtMonitorPreset(CrtOutput());
    choices.boardPace = false; // (synced to the screen in an arcade mode: at the board's rate where Switchres made it)
    return choices;
}
int CrtOutput() {
    return std::clamp(FeatureValue("crt_output"), 0, 2);
}
bool ArcadeResolution() {
    return CrtOutput() != 0;
}
int DisplayScreen() {
    return recomp::sdl::CrtScreen(FeatureValue("crt_display"), CrtOutput());
}
bool CompactMenuChosen() {
    return false; // (compact on the CRT itself, by itself)
}
int WindowSize() {
    static const int kTimes[] = {3, 2, 4, 5, 6, 1}; // (1x last: the choices are kept by their number)
    return kTimes[std::clamp(FeatureValue("window_size"), 0, static_cast<int>(std::size(kTimes)) - 1)];
}

bool Port::Init(std::string &error) {
    port::AddTranslations(); // (the port's words in the player's language: i18n.h)
    scene.SetWaiting(opt.headless || opt.unthrottled); // (not in real time: a clip's every frame written, none cut short)
    RomList list;
    list.set = GAME_ROM_SET;
    list.parent = GAME_ROM_PARENT;
    list.bios = ParseRomFiles(GAME_BIOS);
    const char *simms[7] = {"", GAME_SIMM1, GAME_SIMM2, GAME_SIMM3, GAME_SIMM4, GAME_SIMM5, GAME_SIMM6};
    for (int s = 1; s <= 6; s++) {
        list.simm[s] = ParseRomFiles(simms[s]);
    }
    list.programEnciphered = std::string(GAME_PROGRAM_ENCIPHERED) != "0";
    if (!LoadRomSet(opt.romPath, list, roms, error)) {
        return false;
    }
    machine = std::make_unique<Machine>(roms);
    machine->boardPicture = opt.board;
    SetRam(machine->ram());
    SetRomPath(opt.romPath);
    SetMachine(machine.get());
    RegisterGame();
    RegisterPortFeatures();
    menu.slotInfo = [this](int slot) { return recomp::slots::Read(StatePath(slot)); }; // (when, where, a picture: SaveState's)
    // (the custom soundtrack's "Dreamcast arranged" (its fourth choice) only with the Dreamcast's music there)
    if (!TheGame().dreamcastMusic.empty()) {
        menu.choiceAvailable = [this](const std::string &feature, int choice) {
            return feature != "custom_soundtrack" || choice != 3 || DreamcastThere();
        };
    }
    // The Display page's Your own preset, under the Shader (recomp-common/own_shaders.h): the presets in this game's
    // shaders folder and the one every game shares, found again each time the menu opens, so one put there while the
    // game runs is in the list; chosen by name ([shader] own in settings.ini), which chooses Your own too
    if (!opt.settingsPath.empty()) {
        recomp::Ini settings(opt.settingsPath);
        settings.load();
        ownShader = recomp::shaders::Chosen(settings); // (Your own's preset, by name)
    }
    if (opt.shader.empty()) {
        menu.extraRow = [this] {
            auto list = std::make_shared<recomp::shaders::Choices>(
                recomp::shaders::MakeChoices(recomp::shaders::Find(OwnShadersGame(), OwnShadersShared()), ownShader));
            Menu::ExtraRow row;
            row.after = "display_shader";
            row.title = recomp::shaders::kTitle;
            row.description = recomp::shaders::MenuDescription(OwnShadersShared(), OwnShadersGame());
            row.choices = list->labels;
            row.value = [this, list] { return list->IndexOf(ownShader); };
            row.setValue = [this, list](int at) {
                ownShader = list->NameAt(at);
                if (!opt.settingsPath.empty()) {
                    recomp::Ini settings(opt.settingsPath);
                    settings.load();
                    recomp::shaders::Choose(settings, ownShader);
                    settings.save();
                }
                if (FeatureValue("display_shader") != kYourOwnShaderChoice) {
                    SetFeatureValue("display_shader", kYourOwnShaderChoice);
                }
            };
            return row;
        };
    }
    // The Shader settings page's rows (recomp-common/shader_params.h): the shader drawing now's, made again when it changes
    // (Menu::Reconfigure, never from inside a menu callback: it replaces the function being run)
    menu.shaderRows = [this] {
        Menu::ShaderRows made;
        made.rows = recomp::shaders::RowsOf(shaderParameters);
        made.rows.resize(std::min(made.rows.size(), shaderValues.size()));
        auto rows = std::make_shared<std::vector<recomp::shaders::Row>>(made.rows);
        shaderRowsStale = false;
        made.value = [this, rows](size_t k) {
            return k < rows->size() && k < shaderValues.size() ? (*rows)[k].steps.IndexOf(shaderValues[k]) : 0;
        };
        made.setValue = [this, rows](size_t k, int v) {
            // (a row's value in the shader at once, and kept for it; none while the rows are for another shader)
            if (shaderRowsStale || k >= rows->size() || k >= shaderValues.size() || k >= shaderParameters.size() || !setShaderParameter) {
                return;
            }
            const recomp::shaders::Parameter &parameter = shaderParameters[k];
            shaderValues[k] = (*rows)[k].steps.ValueAt(v);
            setShaderParameter(parameter.name, shaderValues[k]);
            recomp::shaders::KeepValue(opt.settingsPath, shaderKey, parameter, shaderValues[k]);
        };
        return made;
    };
    if (TheGame().fighting) {
        menu.replaysPage = true;
        replay.folder = PlayerFolder().empty() ? "" : PlayerFolder() + "replays/"; // (online, the joining side's eepromPath goes)
        menu.onOpen = [this] {
            replayList = Replay::List(ReplayFolder());
            menu.replays.clear();
            if (replay.playing) {
                menu.replays.push_back({"Stop the replay", "Back to your own game, as it was when the replay began."});
            }
            for (const Replay::Entry &entry : replayList) {
                menu.replays.push_back({entry.title, entry.detail});
            }
        };
    }
    {
        // ("@NAME=VALUE" among the features: a run argument for the game's sources, game.h's RunArg)
        std::string kept, item;
        std::stringstream list(opt.features);
        while (std::getline(list, item, ',')) {
            if (!item.empty() && item[0] == '@') {
                const size_t equals = item.find('=');
                SetRunArg(item.substr(1, equals == std::string::npos ? std::string::npos : equals - 1),
                          equals == std::string::npos ? std::string() : item.substr(equals + 1));
            } else if (!item.empty()) {
                kept += (kept.empty() ? "" : ",") + item;
            }
        }
        opt.features = kept;
    }
    LoadFeatures(opt.settingsPath, opt.features);
    // (the menu's colours, its cog: one choice for the collection's games, kept beside the launcher's settings)
#ifdef __ANDROID__
    recomp::KeepTheme(opt.settingsPath); // (no desktop to show the themes' folder on)
#else
    recomp::KeepTheme(opt.settingsPath, recomp::sdl::OpenFolder);
#endif
    if (std::filesystem::path launcher = LauncherFolder(); !launcher.empty() && !opt.settingsPath.empty()) {
        // (the launcher's first-page switches, which the menu changes too: a collection's are in its own folder. Only
        // for the settings.ini the launcher gives, in the game's folder beside it: a check's own settings never
        // change the player's launcher)
        if (launcher.filename().empty()) {
            launcher = launcher.parent_path(); // (SDL's folder ends in a separator)
        }
        const bool collection = InCollection();
        const std::filesystem::path gameFolder = collection ? launcher.parent_path() / std::filesystem::u8path(recomp::FolderName(GAME_NAME)) : launcher;
        std::error_code error;
        if (std::filesystem::equivalent(TextPath(opt.settingsPath).parent_path(), gameFolder, error)) {
            SetLauncherSwitches(PathText(launcher / "launcher.ini"), collection ? "video." GAME_ID : "video");
        }
    }
    // The game's SH-2 code: translated (native), the interpreter run the same way block by block (free: the
    // translation's reference), or the interpreter an instruction at a time (interp)
    if (opt.cpu.empty()) {
        opt.cpu = "native";
    }
    if (opt.cpu != "native" && opt.cpu != "free" && opt.cpu != "interp") {
        error = "--cpu: native, free or interp";
        return false;
    }
    if (!opt.eepromPath.empty()) {
        std::vector<uint8_t> data;
        if (ReadFile(opt.eepromPath, data) && data.size() == Eeprom::kBytes) {
            memcpy(machine->eeprom.words, data.data(), data.size());
        }
    }
    machine->Reset();
    if (opt.cpu != "interp") {
        cps3recomp::Options recomp;
        recomp.mode = opt.cpu == "free" ? cps3recomp::Mode::Free : cps3recomp::Mode::Native;
        recomp.recordPath = opt.recordEntries;
        recomp.stats = opt.stats;
        cps3recomp::Attach(machine->board, recomp);
    }
    // (the native mixer is fed by the game's sound driver's rewrites and hooks: with none of them, the board's)
    machine->SetBoardSound(opt.board || opt.cpu == "interp" || getenv("CPS3RECOMP_NO_LIFTS") != nullptr || TheGame().boardSound);
    if (!opt.moviePlay.empty() && !playMovie.Load(opt.moviePlay)) {
        error = "cannot read the movie " + opt.moviePlay;
        return false;
    }
    if (!opt.hashLog.empty()) {
        hashFile = fopen(opt.hashLog.c_str(), "w");
    }
    autoState = opt.autoSeed * 0x9E3779B97F4A7C15ull + 0x1234567ull;
    rollbackTest.random = opt.rollbackTest * 0x9E3779B97F4A7C15ull + 0x89ABCDEull;
    return true;
}

// The Display page's Shader's presets, in the order of its choices after Off (the folders and files of RetroArch's
// slang-shaders, copied to shaders/ beside the program by tools/shaders.py), and before them what Your own is
namespace {
    const char *const kShaderPresets[] = {
        "crt/crt-geom-mini.slangp", "crt/crt-lottes.slangp", "crt/crt-royale.slangp", "crt/crt-guest-advanced-fast.slangp",
        "crt/zfast-crt.slangp",
        "cathode/cathode.slangp", "retro-crisis/crt-dos-clean.slangp", "retro-crisis/crt-dos-dirty.slangp",
        "retro-crisis/crt-dos-scanlines.slangp",
        "scanlines/scanline-fract.slangp", "pixel-art-scaling/sharp-bilinear-scanlines.slangp",
        "scanlines/integer-scaling-scanlines.slangp",
        "edge-smoothing/xbrz/xbrz-freescale-multipass.slangp", "edge-smoothing/scalefx/scalefx.slangp",
    };
    constexpr int kYourOwnShader = 1 + static_cast<int>(std::size(kShaderPresets));
    static_assert(kYourOwnShader == kYourOwnShaderChoice, "own_shader.h: the launcher's Your own is the Shader's last choice");
} // namespace

// Your own's folders (recomp-common/own_shaders.h): this game's, shaders/ beside settings.ini; and the one every game
// shares, shaders/ in the launcher's folder (RECOMP_SHADERS, as the launcher says; else found from the game's folder,
// a collection's launcher's folder beside it, as LauncherFolder names it)
std::filesystem::path Port::OwnShadersGame() const {
    return opt.settingsPath.empty() ? std::filesystem::path() : recomp::shaders::GameFolder(TextPath(opt.settingsPath).parent_path());
}

std::filesystem::path Port::OwnShadersShared() const {
    const std::filesystem::path game = opt.settingsPath.empty() ? std::filesystem::path() : TextPath(opt.settingsPath).parent_path();
    return recomp::shaders::SharedFolder(game, InCollection() ? kCollectionName : GAME_NAME);
}

// The shader drawing now (its parameters; none: nullptr), `preset` its file: its settings as the player kept them, set in it
void Port::ShaderLoaded(const std::vector<recomp::shaders::Parameter> *parameters, const std::string &preset) {
    shaderParameters.clear();
    shaderValues.clear();
    shaderRowsStale = true;
    if (!parameters) {
        return;
    }
    if (!opt.shader.empty()) {
        shaderKey = "file:" + recomp::shaders::Utf8(recomp::shaders::PathOf(opt.shader).filename());
    } else if (FeatureValue("display_shader") == kYourOwnShader) {
        shaderKey = "own:" + (ownShader.empty() ? recomp::shaders::Utf8(recomp::shaders::PathOf(preset).filename()) : ownShader);
    } else {
        shaderKey = recomp::shaders::Utf8(recomp::shaders::PathOf(preset).stem()); // (the built-in ones: "crt-lottes")
    }
    shaderParameters = *parameters;
    shaderValues = recomp::shaders::LoadValues(opt.settingsPath, shaderKey, shaderParameters);
    for (size_t i = 0; i < shaderParameters.size(); i++) {
        if (shaderValues[i] != shaderParameters[i].initial && setShaderParameter) {
            setShaderParameter(shaderParameters[i].name, shaderValues[i]);
        }
    }
}

std::string Port::ShaderPreset(std::string *why) const {
    if (why) {
        why->clear();
    }
    if (!opt.shader.empty()) {
        return opt.shader;
    }
    const int value = FeatureValue("display_shader");
    std::error_code error;
    if (value == kYourOwnShader) {
        // (the one chosen by name, or the first found: this game's own folder first, then the shared one)
        const std::vector<recomp::shaders::Preset> found = recomp::shaders::Find(OwnShadersGame(), OwnShadersShared());
        std::string problem;
        const recomp::shaders::Preset *preset = recomp::shaders::Pick(found, ownShader, problem);
        if (!preset && why) {
            *why = problem + " (" + recomp::shaders::Utf8(OwnShadersShared()) + ")";
        }
        return preset ? recomp::shaders::Utf8(preset->file) : "";
    }
    if (value < 1 || value >= kYourOwnShader) {
        return "";
    }
    // (beside the program, or in a macOS app its Resources; CPS3RECOMP_SHADERS for another folder)
    if (const char *folder = getenv("CPS3RECOMP_SHADERS")) {
        return PathText(TextPath(folder) / kShaderPresets[value - 1]);
    }
    const char *base = SDL_GetBasePath();
    const std::filesystem::path program = base ? TextPath(base) : std::filesystem::path(".");
    for (const std::filesystem::path &at : {program / "shaders", program / ".." / "Resources" / "shaders"}) {
        if (std::filesystem::exists(at / kShaderPresets[value - 1], error)) {
            return PathText(at / kShaderPresets[value - 1]);
        }
    }
    return PathText(program / "shaders" / kShaderPresets[value - 1]);
}

// Your own bezel's folder (bezel.h): "bezels" beside settings.ini
// Side art's pictures (side_art.h): side-art/ in the folder the saves are in (beside the program's own folder when
// there is none: a run of the program by itself)
const char *Port::SideArtLines() {
#ifdef GAME_SIDE_ART_LINES
    return GAME_SIDE_ART_LINES;
#else
    return "";
#endif
}
std::string Port::SideArtFolder() const {
    return PlayerFolder() + "side-art";
}

std::string Port::BezelFolder() const {
    return PathText(TextPath(opt.settingsPath).parent_path() / "bezels");
}

// The custom soundtrack's folder: the one the launcher chose, or "soundtrack" beside settings.ini
std::string Port::SoundtrackFolder() const {
    if (!opt.soundtrack.empty()) {
        return opt.soundtrack;
    }
    if (opt.settingsPath.empty()) {
        return "";
    }
    return PathText(TextPath(opt.settingsPath).parent_path() / "soundtrack");
}

// The Dreamcast version's music (Game::dreamcastMusic): its files in the folder "dreamcast" beside settings.ini, copied
// there from the player's disc image the first time (looked for in the soundtrack folder the launcher chose, beside the
// ROM set, and beside settings.ini), with a soundtrack.ini naming each song's file. Empty, and `note` saying why, when
// they are not there and no image had them.
std::string Port::DreamcastFolder(std::string &note) {
    if (opt.settingsPath.empty()) {
        return "";
    }
    const std::filesystem::path dir = TextPath(opt.settingsPath).parent_path() / "dreamcast";
    std::vector<std::string> files;
    std::string ini = "; Made by the custom soundtrack's \"Dreamcast arranged\": each song and its files, from the Dreamcast disc\n"
                      "volume = " + std::to_string(TheGame().dreamcastVolume) + "\n";
    bool all = true;
    std::error_code error;
    for (const cps3recomp::Game::DiscSong &one : TheGame().dreamcastMusic) {
        const std::string name = std::filesystem::path(one.file).filename().string();
        if (std::find(files.begin(), files.end(), one.file) == files.end()) {
            files.push_back(one.file);
            all = all && std::filesystem::exists(dir / name, error);
        }
        ini += std::string("[") + one.song + "]\nfile" + (one.variant ? std::to_string(one.variant) : std::string()) + " = " + name + "\n";
    }
    if (!all) {
        std::vector<std::string> places = {SoundtrackFolder()};
        places.push_back(FolderOfRomPath(RomPath()));
        places.push_back(PathText(TextPath(opt.settingsPath).parent_path()));
        // (the first disc image's trouble is the one told: a ROM set's zip, which holds no disc, is passed over)
        std::string why, which;
        for (const std::string &place : places) {
            for (const std::string &image : DiscImagesIn(place)) {
                std::string error_;
                if (CopyFromDisc(image, files, PathText(dir), error_)) {
                    fprintf(stderr, "dreamcast: the music copied from %s\n", image.c_str());
                    note = "Dreamcast music copied from " + PathText(TextPath(image).filename()) + ".";
                    all = true;
                    break;
                }
                fprintf(stderr, "dreamcast: %s: %s\n", image.c_str(), error_.c_str());
                if (which.empty() && LooksLikeDisc(image)) {
                    which = PathText(TextPath(image).filename());
                    why = error_;
                }
            }
            if (all) {
                break;
            }
        }
        if (!all) {
            const std::string folder = FolderOfRomPath(RomPath());
            note = which.empty() ? "Dreamcast music: no disc image (.cue, .gdi, .zip or .7z) found beside the ROM set, in " + folder +
                                       ". Playing the board's music."
                                 : "Dreamcast music: " + which + ": " + why + ". Playing the board's music.";
            fprintf(stderr, "dreamcast: no disc image with the music; looked in %s, %s and %s\n", places[0].c_str(), places[1].c_str(),
                    places[2].c_str());
            return "";
        }
    }
    std::vector<uint8_t> have;
    if (!ReadFile(PathText(dir / "soundtrack.ini"), have) || std::string(have.begin(), have.end()) != ini) {
        WriteFile(PathText(dir / "soundtrack.ini"), ini.data(), ini.size());
    }
    return PathText(dir);
}

// Whether the Dreamcast music can be had: copied already (every file of Game::dreamcastMusic in the folder), or a disc
// image where DreamcastFolder looks for one. The menu offers "Dreamcast arranged" only then (and the launcher, by
// the same look: launcher/src/description.cpp)
bool Port::DreamcastThere() {
    if (TheGame().dreamcastMusic.empty() || opt.settingsPath.empty()) {
        return false;
    }
    const std::filesystem::path dir = TextPath(opt.settingsPath).parent_path() / "dreamcast";
    std::error_code error;
    bool all = true;
    for (const cps3recomp::Game::DiscSong &one : TheGame().dreamcastMusic) {
        all = all && std::filesystem::exists(dir / std::filesystem::path(one.file).filename(), error);
    }
    return all || DiscImageIn(SoundtrackFolder()) || DiscImageIn(FolderOfRomPath(RomPath())) ||
           DiscImageIn(PathText(TextPath(opt.settingsPath).parent_path()));
}

// The feature switched on or off (in the menu, or at the start): the folder looked in again
void Port::SoundtrackFollow() {
    soundtrack.percent = TheGame().songCount ? 100 - 10 * std::clamp(FeatureValue("custom_soundtrack_volume"), 0, 10) : 100;
    const int value = TheGame().songCount ? FeatureValue("custom_soundtrack") : 0;
    if (value == soundtrackValue) {
        return;
    }
    soundtrackValue = value;
    soundtrackOn = value > 0;
    if (!soundtrackOn) {
        machine->soundtrack.Replace({});
        machine->soundtrack.state.song = -1; // (the board's music again, at once)
        return;
    }
    if (value == 3) {
        std::string note;
        const std::string folder = DreamcastFolder(note);
        if (folder.empty()) {
            menu.Note(note);
            soundtrackOn = false;
            machine->soundtrack.Replace({});
            machine->soundtrack.state.song = -1;
            return;
        }
        const int found = soundtrack.Open(folder, machine->soundtrack, false);
        if (!note.empty()) {
            menu.Note(note); // (copied just now: said once)
        }
        if (opt.stats || getenv("CPS3RECOMP_SOUNDTRACK_LOG")) {
            fprintf(stderr, "soundtrack: %d songs from the Dreamcast's, %s\n", found, folder.c_str());
        }
        return;
    }
    const std::string folder = SoundtrackFolder();
    if (folder.empty()) {
        return;
    }
    // (the folder that is the game's own is made, with the list of the songs' names in it)
    std::error_code error;
    const std::filesystem::path dir = TextPath(folder);
    if (opt.soundtrack.empty()) {
        std::filesystem::create_directories(dir, error);
    }
    if (std::filesystem::is_directory(dir, error)) {
        const std::string list = "The songs of " GAME_NAME " a custom soundtrack can play: name the file as the first column (or\n"
                                 "the number, the second), with .ogg, .flac, .mp3 or .wav; or name it in soundtrack.ini.\n"
                                 "(With no file named for a song, the folder's files play as a playlist instead.)\n\n" +
                                 SongList(machine->soundtrack);
        std::vector<uint8_t> have;
        if (!ReadFile(PathText(dir / "songs.txt"), have) || std::string(have.begin(), have.end()) != list) {
            WriteFile(PathText(dir / "songs.txt"), list.data(), list.size());
        }
    }
    const int found = soundtrack.Open(folder, machine->soundtrack, value == 2);
    if (opt.stats || getenv("CPS3RECOMP_SOUNDTRACK_LOG")) {
        fprintf(stderr, "soundtrack: %d %s from %s\n", found, soundtrack.IsPlaylist() ? "files as a playlist" : "songs", folder.c_str());
    }
}

// What the game's state comes to, for comparing runs: the CPU, its memory, the video and object memory, the
// registers and the picture
uint32_t Port::StateVersion() {
    return kStateVersion;
}

uint32_t Port::StateHash() const {
    Machine &m = *machine;
    uLong h = crc32(0, nullptr, 0);
    auto add = [&](const void *p, size_t size) { h = crc32(h, static_cast<const Bytef *>(p), static_cast<uInt>(size)); };
    if (opt.hashPicture) {
        add(m.Picture(), sizeof(uint32_t) * m.PictureWidth() * Video::kHeight);
        return static_cast<uint32_t>(h);
    }
    const machine::SH2 &cpu = m.board.Cpu();
    add(cpu.R.data(), sizeof(uint32_t) * 16);
    const uint32_t regs[] = {cpu.PC, cpu.PR, cpu.GBR, cpu.VBR, cpu.SR.u32, cpu.MAC.L, cpu.MAC.H};
    add(regs, sizeof(regs));
    add(m.ram(), 0x80000);
    if (!opt.hashNoPicture) {
        add(m.Picture(), sizeof(uint32_t) * m.PictureWidth() * Video::kHeight);
    }
    return static_cast<uint32_t>(h);
}

void Port::MenuAct(Menu::Action action) {
    std::string error;
    const std::string path = StatePath(menu.Slot());
    switch (action) {
    case Menu::Action::None: return;
    case Menu::Action::Coin:
        coinFrames = 6;
        menu.Close();
        return;
    case Menu::Action::Start2:
        start2Frames = 6;
        menu.Close();
        return;
    case Menu::Action::Test:
        testFrames = 6;
        menu.Close();
        return;
    case Menu::Action::ResetOptions:
        ResetFeatures();
        menu.SetFullSpeed();
        menu.Note("Every option is back as it first was.");
        return;
    case Menu::Action::Replay: {
        size_t which = menu.Replay();
        if (replay.playing && which-- == 0) {
            ReplayStop(true);
            menu.Close();
            return;
        }
        if (which < replayList.size() && ReplayPlay(replayList[which].path, error)) {
            menu.Close();
            return;
        }
        break;
    }
    case Menu::Action::Reset:
        ReplayEnd();
        ReplayStop(false);
        EndSessionFeatures();
        machine->Reset();
        menu.Close();
        return;
    case Menu::Action::Quit:
        KeepPicture(); // (before the menu goes: the game's picture, not the menu's)
        quit = true;
        menu.Close();
        return;
    case Menu::Action::OnlineCommand:
        OnlineCommand(menu.Command());
        return;
    case Menu::Action::Leave:
        menu.Close();
        LeaveOnline();
        return;
    case Menu::Action::Command: {
        if (menu.Command() < TheGame().commands.size() && !strcmp(TheGame().commands[menu.Command()].name, "button_setup")) {
            buttonSetupAsked = true; // (over the menu, which stays open: back to it after)
            return;
        }
        RunCommand(menu.Command());
        const auto &commands = TheGame().commands;
        if (menu.Command() < commands.size() && commands[menu.Command()].note) {
            menu.Note(commands[menu.Command()].note); // (the menu stays open on its page)
            return;
        }
        menu.Close();
        return;
    }
    case Menu::Action::Save:
        if (SaveState(path, error)) {
            menu.Close();
            return;
        }
        break;
    case Menu::Action::Load:
        ReplayEnd(); // (a match being kept ends here: the game goes another way)
        ReplayStop(false);
        if (LoadState(path, error)) {
            menu.Close();
            return;
        }
        error = "Nothing is kept in slot " + std::to_string(menu.Slot()) + ".";
        break;
    }
    menu.Note(error);
}

// A folder opened in the system's file manager (the Video page's Show videos folder), as cps2recomp's frontend does it
static void OpenFolder(const std::string &folder) {
    std::string url = "file://";
#ifdef _WIN32
    url += '/';
#endif
    for (const unsigned char c : folder) {
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/' || c == '-' ||
                           c == '_' || c == '.' || c == '~' || c == ':';
        if (plain) {
            url += static_cast<char>(c);
        } else if (c == '\\') {
            url += '/';
        } else {
            static const char kHex[] = "0123456789ABCDEF";
            url += '%';
            url += kHex[c >> 4];
            url += kHex[c & 15];
        }
    }
    SDL_OpenURL(url.c_str());
}

void Port::RunCommand(size_t index) {
    const auto &commands = TheGame().commands;
    if (index < commands.size() && !strcmp(commands[index].name, "online_host")) {
        HostFromMenu();
        return;
    }
    if (index < commands.size() && !strcmp(commands[index].name, "button_setup")) {
        buttonSetupAsked = !net;
        return;
    }
    if (index < commands.size() && !strcmp(commands[index].name, "crt_picture")) {
        if (recomp::sdl::SwitchresActive()) {
            crtPictureAsked = true;
        } else {
            menu.Note(recomp::i18n::Tr("Only with the CRT output on, in full screen on the CRT, on Windows or Linux (X11)."));
        }
        return;
    }
    if (index < commands.size() && !strcmp(commands[index].name, "scene_save")) {
        SaveScene();
        return;
    }
    if (index < commands.size() && !strcmp(commands[index].name, "scene_clip")) {
        SceneClip();
        return;
    }
    if (index < commands.size() && !strcmp(commands[index].name, "side_art_show_folder")) {
        const std::string folder = SideArtFolder();
        std::error_code error;
        std::filesystem::create_directories(std::filesystem::path(std::u8string(folder.begin(), folder.end())), error);
        OpenFolder(folder);
        sideArtWatch = true;
        sideArtOwnStamp = OwnSideArtStamp(folder);
        return;
    }
    if (index < commands.size() && !strcmp(commands[index].name, "scene_show_folder")) {
        const std::string folder = PlayerFolder() + "exports/scenes";
        std::error_code error;
        std::filesystem::create_directories(std::filesystem::path(std::u8string(folder.begin(), folder.end())), error);
        OpenFolder(folder);
        return;
    }
    if (index < commands.size() && !strcmp(commands[index].name, "pictures_export")) {
        ExportPictures();
        return;
    }
    if (index < commands.size() && !strcmp(commands[index].name, "pictures_show_folder")) {
        const std::string folder = PlayerFolder() + "exports/pictures";
        std::error_code error;
        std::filesystem::create_directories(std::filesystem::path(std::u8string(folder.begin(), folder.end())), error);
        OpenFolder(folder);
        return;
    }
    if (index < commands.size() && !strcmp(commands[index].name, "video_record")) {
        RecordVideo();
        return;
    }
    if (index < commands.size() && !strcmp(commands[index].name, "video_replay_save")) {
        SaveReplay();
        return;
    }
    if (index < commands.size() && !strcmp(commands[index].name, "video_show_folder")) {
        const std::string folder = PlayerFolder() + "videos";
        std::error_code error;
        std::filesystem::create_directories(std::filesystem::path(std::u8string(folder.begin(), folder.end())), error);
        OpenFolder(folder);
        return;
    }
    if (index < commands.size() && commands[index].run) {
        commands[index].run(*machine);
    }
}

void Port::Key(char key, unsigned n) {
    if (key == 'r') {
        // (F3, as in Fightcade and MAME: the game from the board's reset; online for both players at once)
        if (net) {
            OnlineResetGame();
        } else {
            MenuAct(Menu::Action::Reset);
        }
        return;
    }
    if (net && key != 'z' && key != 'm' && key != 'l' && key != 'y') {
        return; // (online: only the leave question, the zoom's, which does nothing: Zoom::Forbid, and F3)
    }
    switch (key) {
    case 'p':
        paused = !paused;
        steps = 0;
        break;
    case 'o': // (stops the game if it is running)
        if (paused) {
            steps++;
        }
        paused = true;
        break;
    case '-': menu.Faster(-1); break;
    case '=': menu.Faster(1); break;
    case 'h': hurry = !hurry; break; // (tests: the frontend sets it while F is held)
    case 's': Screenshot(); break; // (tests: F12, a screenshot, and its SVG with SVG pictures too)
    case 'l': // (tests: online, Esc: the match's menu, or the question whether to leave)
        if (net && (menu.IsOpen() || leaving)) {
            menu.Close();
            leaving = false;
        } else if (net) {
            OpenOnlineMenu();
        }
        break;
    case 'y': // (tests: ... the match left)
        if (net && (leaving || menu.OnlineOpen())) {
            menu.Close();
            LeaveOnline();
        }
        break;
    case 'z': // (tests: the zoom pressed for player n + 1; 2: for both)
        if (n == Zoom::kBoth) {
            zoom.Both();
        } else {
            zoom.Press(static_cast<int>(n));
        }
        break;
    case 'm': // (tests: the zoom's camera moved a step: 1 left, 2 right, 3 up, 4 down)
        zoom.Pan(n == 1 ? -1 : n == 2 ? 1 : 0, n == 3 ? -1 : n == 4 ? 1 : 0);
        break;
    case 'n':
        if (!MultiGame().empty() && NextGameAsked() < 0) {
            AskNextGame(static_cast<int64_t>(tick));
        }
        break;
    case ']': PracticeSet(); break;
    case 'w': rewindHeld = !rewindHeld; break; // (tests: the frontend sets it while R or the left trigger is held)
    case 'k':
        // (with a practice point set, Backspace and Backslash are its)
        if ((n == kKeyRestart && PracticeBack()) || (n == kKeyExtra && PracticeReplay())) {
            break;
        }
        if (n == kKeyRestart && ReplayRetry()) {
            break; // (a replay played on from: the moment it was taken over at, again)
        }
        for (size_t i = 0; i < TheGame().commands.size(); i++) {
            if (TheGame().commands[i].key == n && n != kKeyNone) {
                RunCommand(i);
            }
        }
        break;
    default: break;
    }
}

namespace {
constexpr uint64_t kNextGameWait = 150; // ticks (so stopped too)

// (hosting a player invited from the launcher's waiting room: whether they have been asked, or said no)
std::string InvitationLine(const Netplay &net) {
    return net.Invitation() == "declined" ? net.Invited() + " declined"
           : net.Invitation() == "away"   ? net.Invited() + " couldn't be invited"
                                          : "Invited " + net.Invited();
}
} // namespace

bool Port::Tick() {
    if (ProgramEnded() >= 0) {
        quit = true; // (the game's sources are done: runtime/game.h, EndProgram)
        return false;
    }
    // (tests: --keys TICK:KEY,...: keys pressed at those ticks; a digit after 'k' is the command key's number)
    for (size_t at = 0; at < opt.keys.size();) {
        const size_t colon = opt.keys.find(':', at);
        if (colon == std::string::npos) {
            break;
        }
        if (strtoull(opt.keys.c_str() + at, nullptr, 10) == tick && colon + 1 < opt.keys.size()) {
            const char key = opt.keys[colon + 1];
            const size_t end = std::min(opt.keys.find(',', colon), opt.keys.size());
            if (key == 'c') { // (c and a command's name)
                const std::string name = opt.keys.substr(colon + 2, end - colon - 2);
                for (size_t i = 0; i < TheGame().commands.size(); i++) {
                    if (name == TheGame().commands[i].name) {
                        RunCommand(i);
                    }
                }
            } else if (key == 'f') { // (f and NAME=N: a feature set)
                const std::string what = opt.keys.substr(colon + 2, end - colon - 2);
                const size_t eq = what.find('=');
                if (eq != std::string::npos) {
                    SetFeatureValue(what.substr(0, eq).c_str(), FeatureChoiceNamed(what.substr(0, eq), what.substr(eq + 1)));
                }
            } else {
                Key(key, key == 'k' || key == 'z' || key == 'm' ? static_cast<unsigned>(atoi(opt.keys.c_str() + colon + 2)) : 0);
            }
        }
        const size_t comma = opt.keys.find(',', colon);
        at = comma == std::string::npos ? opt.keys.size() : comma + 1;
    }
    tick++;
    if (opt.online && !net && !rejoin.empty()) {
        // (joining again: a moment between tries)
        SetHud({{0.5f, 0.36f, 0, rejoin}, {0.5f, 0.48f, 0, "Joining again in a moment"}, {0.5f, 0.6f, 0, "Esc: quit"}});
        if (tick >= againAt) {
            Again(rejoin);
        }
        return false;
    }
    if (net && connecting) {
        // (the other player not here yet: said on the screen, as the readout, over the board's black picture)
        std::string error;
        const int state = net->Waiting(*this, error);
        if (state == 0 && net->Hosting() && !net->Crossed().empty() && !net->Found()) {
            // (the invited player had invited this one to the same game at about the same moment: their match joined,
            // this one let go, so that the two don't both wait for the other)
            Netplay::Settings joining = opt.net;
            joining.hosting = false;
            joining.address = net->Crossed();
            joining.invite.clear();
            joining.from.clear();
            joining.inviteName.clear();
            joining.listed = false;
            joining.arcade = false;
            joining.renewCode.clear();
            joining.renewSecret.clear();
            opt.net = joining;
            net.reset(); // (the socket closed, and the service's question about the code no longer asked)
            if (!StartOnline(error)) {
                fprintf(stderr, "online: %s\n", error.c_str());
                quit = true;
                SetHud({});
            }
            return false;
        }
        if (state < 0) {
            if (!rejoin.empty()) {
                // (joining again: the host may not be back yet; tried every few seconds until Esc)
                fprintf(stderr, "online: %s\n", error.c_str());
                net.reset();
                againAt = tick + 180;
                return false;
            }
            if (hostedFromMenu) {
                SetHud({});
                BackToSolo(false);
                hostNote = "Stopped hosting: " + error;
                hostNoteUntil = tick + 300;
                return false;
            }
            net->ended = error;
            net->failed = true;
            quit = true;
            SetHud({});
            return false;
        }
        if (state == 0 && hostedFromMenu && !net->Found()) {
            // (the one who came went quiet before the match began: the player's own game again, still hosted)
            SetHud({});
            BackToSolo(true);
            return false;
        }
        if (state == 0 && net->Arcade()) {
            // (--net-arcade: the game played meanwhile, as offline but with the match's features, the wait said at
            // the bottom (Shown); until someone has come, who is then sent the game as it is, and it waits for them)
            SetHud({});
            if (net->Found() || leaving) {
                return false;
            }
            ArcadeFrame();
            return true;
        }
        if (state == 0) {
            // (short lines, each its own panel: one wider than the picture is not drawn; the dots padded so that the
            // line keeps its width; the code in green)
            static const char *const kDots[] = {"   ", ".  ", ".. ", "..."};
            std::vector<HudLine> lines;
            if (!rejoin.empty()) {
                lines.push_back({0.5f, 0, 0, rejoin});
            }
            lines.push_back({0.5f, 0, 0, net->waiting + kDots[(tick / 30) % 4]});
            if (!net->code.empty()) {
                lines.push_back({0.5f, 0, 0, "Match code " + net->code, 96, 230, 120});
                if (net->Listed()) {
                    lines.push_back({0.5f, 0, 0, "Listed in the lobby"});
                }
                if (!net->Invited().empty()) {
                    lines.push_back({0.5f, 0, 0, InvitationLine(*net)});
                }
            }
            lines.push_back({0.5f, 0, 0, rejoin.empty() ? "Esc: give up" : "Esc: quit"});
            for (size_t n = 0; n < lines.size(); n++) {
                lines[n].y = 0.5f + (static_cast<float>(n) - (lines.size() - 1) / 2.0f) * 0.1f;
            }
            SetHud(lines);
            return false;
        }
        SetHud({});
        Matched();
    }
    if (net) {
        // Online: a frame a tick when the other side's controls allow (and as fast as it goes while the game's
        // sources take it somewhere); no stopping, slowing or speeding up
        const bool ready = net->Ready(frame);
        HearChat();
        HearEvents();
        OnlineSetupFrame();
        if (!opt.netTyping.empty()) {
            typing = true;
            typed = opt.netTyping;
        }
        for (auto it = opt.netCommands.begin(); it != opt.netCommands.end();) {
            if (frame >= it->first) {
                net->Command(it->second);
                it = opt.netCommands.erase(it);
            } else {
                ++it;
            }
        }
        if (!opt.netSay.empty() && frame >= opt.netSayAt) {
            typed = opt.netSay;
            opt.netSay.clear();
            Say();
        }
        if (!ready) {
            if (!net->ended.empty()) {
                // (the other side gone: a window waits for them again; the host's leaving ends the joining side's)
                const bool again = !opt.headless && (net->Hosting() ? net->left || net->lost : net->lost);
                if (net->SetFinished()) {
                    quit = true; // (the set won and agreed: back to the launcher that started the game)
                } else if (hostedFromMenu) {
                    BackToSolo(again); // (the other side gone: still hosted, the player's own game again)
                } else if (again) {
                    Again(net->ended);
                } else {
                    quit = true;
                }
            }
            return false;
        }
        RunFrame();
        for (int n = 0; n < 120 && FastForward() && net->Ready(frame); n++) {
            machine->audio.clear();
            RunFrame();
        }
        return true;
    }
    // (the next game asked for: the game's sources have had their time to end it their own way)
    if (NextGameAsked() >= 0 && tick >= static_cast<uint64_t>(NextGameAsked()) + kNextGameWait) {
        EndProgram(kNextGame);
    }
    // Rewind held (port.h, Rewind): a kept state back each tick, whatever the speed; not while the game's sources take
    // it somewhere, nor stopped (there the left trigger steps on)
    const bool rewinding = rewindHeld && RewindOn() && !paused && !FastForward() && !menu.IsOpen();
    if (rewinding != rewind.was) {
        const bool letGo = !rewinding && rewind.was;
        rewind.was = rewinding;
        rewind.ticks = 0;
        if (!rewinding && shotSaid == recomp::i18n::Tr("REWINDING")) {
            shotTicks = 0; // (let go: the notice goes with it)
        }
        if (rewinding) {
            RewindCountdownDrop(); // (held again: it goes further back, and a new countdown starts when it is let go)
        } else if (letGo && rewind.went) {
            // Let go after it did go back (not when there was nothing to go back to): the countdown
            const int seconds = kRewindCountSeconds[std::clamp(FeatureValue("rewind_countdown"), 0, 3)];
            if (seconds > 0 && RewindOn() && !FastForward() && !paused && !menu.IsOpen()) {
                rewind.counting = true;
                rewind.until = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
                rewind.seen = std::chrono::steady_clock::now();
                rewind.countFrame = frame;
            }
        }
        if (!rewinding) {
            rewind.went = false;
        }
    }
    if (rewinding) {
        rewind.ticks++;
        if (rewind.ticks == 1 || rewind.ticks % 30 == 0) {
            Said("REWINDING");
        }
        const bool went = RewindTick();
        rewind.went = rewind.went || went;
        return went;
    }
    if (rewind.counting) {
        // The game waits, not a frame run nor a sound made, the rewound picture shown with the seconds left over it. It ends
        // with the time, or with anything that moved the game (a state loaded, the practice point, a reset: the frame is not
        // the one it was), stopped, or a gap in these ticks (the menu was open: it has its own way back)
        const auto now = std::chrono::steady_clock::now();
        if (now >= rewind.until || frame != rewind.countFrame || paused || !RewindOn() || menu.IsOpen() ||
            now - rewind.seen > std::chrono::milliseconds(250)) {
            RewindCountdownDrop();
            rewindResumed = true; // (the frontend starts the frame clock again, as after the menu)
        } else {
            rewind.seen = now;
            const int left = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(rewind.until - now).count() + 999) / 1000;
            SetHud({{0.5f, 0.5f, 0, std::string(recomp::i18n::Tr("RESUMING IN")) + " " + std::to_string(left)}});
            machine->audio.clear();
            return false;
        }
    }
    if (FastForward()) {
        // The game's sources are taking the game somewhere: as fast as it goes, a slice at a time
        // (no further than --frames asks)
        for (int n = 0; n < 120 && FastForward() && (opt.frames == 0 || frame < opt.frames); n++) {
            RunFrame();
            machine->audio.clear();
        }
        return true;
    }
    ReplayControls();
    // (a jump under way, for the loading screen: Port::Jumping)
    if (!replay.playing || replay.skip <= 0) {
        replay.jumpSince = {};
    } else if (replay.jumpSince == std::chrono::steady_clock::time_point{}) {
        replay.jumpSince = std::chrono::steady_clock::now();
    }
    if (replay.playing && replay.skip > 0) {
        // (on the way to a place in a replay: unheard, some frames a tick)
        for (int n = 0; n < Replay::kSkipATick && replay.skip > 0; n++) {
            replay.skip--;
            RunFrame();
            machine->audio.clear();
        }
        return true;
    }
    int frames = 1;
    if (paused) {
        if (steps == 0) {
            return false;
        }
        steps--;
    } else {
        const Menu::Rate rate = menu.GameRate();
        owed += rate.frames;
        frames = owed / rate.ticks;
        owed %= rate.ticks;
        if (frames == 0) {
            return false;
        }
    }
    if (hurry && !paused && !MultiGame().empty()) {
        // A Multi game run's fast forward: kHurry frames, unheard
        for (int n = 0; n < kHurry; n++) {
            RunFrame();
            machine->audio.clear();
        }
        return true;
    }
    // (faster than the board: those frames and all their sound, which the frontend plays faster by as much)
    for (int n = 0; n < frames; n++) {
        RunFrame();
    }
    return true;
}

int Port::Jumping() const {
    if (!replay.playing || replay.skip <= 0 || replay.jumpSince == std::chrono::steady_clock::time_point{}) {
        return 0;
    }
    return std::chrono::steady_clock::now() - replay.jumpSince > std::chrono::milliseconds(200) ? 2 : 1;
}

void Port::Shown(std::vector<uint32_t> &pixels, std::vector<SDL_Rect> *panels, bool notices) const {
    const Machine &m = *machine;
    pixels.assign(m.Picture(), m.Picture() + ShownWidth() * Video::kHeight);
    ShownOver(pixels, panels, notices);
}

namespace {
    // What drawing did to a picture, from what it made of an all black one and of an all white one: per pixel, its colour
    // over black and how much of what was under it it covers (NativeGpu::Overlay: drawn over the GPU's picture, the same
    // to within one in 255 of a colour where something translucent was drawn, the same elsewhere). False: nothing drawn
    bool Probe(const std::vector<uint32_t> &black, const std::vector<uint32_t> &white, std::vector<uint32_t> &overlay) {
        overlay.resize(black.size());
        bool any = false;
        for (size_t i = 0; i < black.size(); i++) {
            const uint32_t b = black[i] & 0xFFFFFFu, w = white[i] & 0xFFFFFFu;
            if (b == 0 && w == 0xFFFFFFu) {
                overlay[i] = 0;
                continue;
            }
            any = true;
            const int left = std::clamp(static_cast<int>((w >> 8) & 0xFF) - static_cast<int>((b >> 8) & 0xFF), 0, 255);
            overlay[i] = (static_cast<uint32_t>(255 - left) << 24) | b;
        }
        return any;
    }
    // The menu's picture from the game's (MenuPicture): 4:3, three times the lines, each pixel the nearest
    // (`wantWidth` x `wantHeight` given: that size instead, the screen's own pixels where the picture is shown on a
    // small screen, so that the menu's letters are drawn on them and not shrunk)
    void MenuSized(const std::vector<uint32_t> &shown, int across, std::vector<uint32_t> &pixels, uint32_t &width, uint32_t &height,
                   int wantWidth = 0, int wantHeight = 0) {
        height = Video::kHeight * 3;
        width = height * 4 / 3 * static_cast<uint32_t>(across) / Video::kWidth;
        if (wantWidth > 0 && wantHeight > 0) {
            width = static_cast<uint32_t>(wantWidth);
            height = static_cast<uint32_t>(wantHeight);
        }
        pixels.resize(static_cast<size_t>(width) * height);
        for (uint32_t y = 0; y < height; y++) {
            const uint32_t *from = &shown[static_cast<size_t>(y * Video::kHeight / height) * across];
            uint32_t *to = &pixels[static_cast<size_t>(y) * width];
            for (uint32_t x = 0; x < width; x++) {
                to[x] = from[x * across / width];
            }
        }
    }
} // namespace

bool Port::WindowedOverlay(std::vector<uint32_t> &overlay, Zoomed &zoomed) const {
    const int across = ShownWidth();
    zoomed.keep.clear();
    const bool isZoomed = zoom.View(across, Video::kHeight, zoomed.view);
    if (!isZoomed && ShownPlain()) {
        overlay.clear();
        return false;
    }
    const size_t n = static_cast<size_t>(across) * Video::kHeight;
    m_probeBlack.assign(n, 0);
    m_probeWhite.assign(n, 0x00FFFFFFu);
    ShownOver(m_probeBlack, isZoomed ? &zoomed.keep : nullptr);
    ShownOver(m_probeWhite, nullptr);
    if (!Probe(m_probeBlack, m_probeWhite, overlay) && !isZoomed) {
        overlay.clear();
    }
    return isZoomed;
}

void Port::MenuOverlay(std::vector<uint32_t> &overlay, uint32_t &width, uint32_t &height, int wantWidth, int wantHeight) const {
    MenuOverlay(overlay, width, height, wantWidth, wantHeight,
                [this](uint32_t *pixels, int w, int h) { menu.Draw(pixels, w, h); });
}

void Port::MenuOverlay(std::vector<uint32_t> &overlay, uint32_t &width, uint32_t &height, int wantWidth, int wantHeight,
                       const std::function<void(uint32_t *pixels, int width, int height)> &over) const {
    const int across = ShownWidth();
    const size_t n = static_cast<size_t>(across) * Video::kHeight;
    m_probeBlack.assign(n, 0);
    m_probeWhite.assign(n, 0x00FFFFFFu);
    ShownOver(m_probeBlack, nullptr);
    ShownOver(m_probeWhite, nullptr);
    std::vector<uint32_t> black, white;
    MenuSized(m_probeBlack, across, black, width, height, wantWidth, wantHeight);
    MenuSized(m_probeWhite, across, white, width, height, wantWidth, wantHeight);
    over(black.data(), static_cast<int>(width), static_cast<int>(height));
    over(white.data(), static_cast<int>(width), static_cast<int>(height));
    Probe(black, white, overlay);
}

bool Port::PanelOnPicture() const {
    return (opt.headless && !opt.windowShotEvery) || menu.Compact();
}

void Port::WindowShot(const std::string &path) const {
    std::vector<uint32_t> pixels;
    uint32_t width = 0, height = 0;
    constexpr int kTall = 1080;
    MenuPicture(pixels, width, height, kTall * 4 / 3 * ShownWidth() / Video::kWidth, kTall);
    if (!PanelOnPicture()) {
        DrawModelPanel(pixels.data(), static_cast<int>(width), static_cast<int>(height), false);
    }
    WritePng(path.c_str(), pixels.data(), width, height);
}

void Port::DrawModelPanel(uint32_t *px, int W, int H, bool crt) const {
    // (its rows' and buttons' words in the player's language; what the rows are at are the game's own names)
    model::Panel panel = model::ShownPanel();
    panel.title = recomp::Tr(panel.title);
    for (model::Panel::Row &row : panel.rows) {
        row.name = recomp::Tr(row.name);
    }
    for (model::Panel::Hint &hint : panel.hints) {
        hint.what = recomp::Tr(hint.what);
    }
    panel.Draw(px, W, H, crt);
}

void Port::ModelPanelOverlay(std::vector<uint32_t> &pixels, int width, int height, const SDL_FRect &where) const {
    pixels.assign(static_cast<size_t>(width) * height, 0);
    const int left = static_cast<int>(std::lround(where.x)), top = static_cast<int>(std::lround(where.y));
    const int across = static_cast<int>(std::lround(where.w)), down = static_cast<int>(std::lround(where.h));
    if (across <= 0 || down <= 0) {
        return;
    }
    // (over black and over white, the two telling each pixel's alpha)
    std::vector<uint32_t> black(static_cast<size_t>(across) * down, 0xFF000000u), white(black.size(), 0xFFFFFFFFu);
    DrawModelPanel(black.data(), across, down, false);
    DrawModelPanel(white.data(), across, down, false);
    for (int y = std::max(0, -top); y < std::min(down, height - top); y++) {
        for (int x = std::max(0, -left); x < std::min(across, width - left); x++) {
            const size_t from = static_cast<size_t>(y) * across + x;
            const uint32_t through = ((white[from] >> 8) & 0xFF) - ((black[from] >> 8) & 0xFF); // (how much of what is under shows)
            pixels[static_cast<size_t>(top + y) * width + left + x] = (255 - std::min(255u, through)) << 24 | (black[from] & 0xFFFFFFu);
        }
    }
}

// (Overlay text's sizes, in the order of its choices)
static recomp::overlay::Size OverlaySize() {
    using recomp::overlay::Size;
    static constexpr Size kSizes[] = {Size::Medium, Size::Large, Size::ExtraLarge, Size::Small};
    return kSizes[std::clamp(FeatureValue("overlay_text"), 0, 3)];
}

void Port::ShownOver(std::vector<uint32_t> &pixels, std::vector<SDL_Rect> *panels, bool notices) const {
    const int across = ShownWidth();
    DrawHud(pixels.data(), across, Video::kHeight, panels);
    if (notices && PanelOnPicture() && model::ShownPanel().Any()) {
        DrawModelPanel(pixels.data(), across, Video::kHeight, true);
        if (panels) {
            panels->push_back({0, 0, across, Video::kHeight});
        }
    }
    // A line at the bottom, in the middle (`up` pixels higher), in the Overlay text size or `least`, smaller where it does
    // not fit the picture, and then on more lines (a '\n' in it begins one, all in one size); `lit`, the part of it in
    // yellow. How much higher the next goes.
    namespace overlay = recomp::overlay;
    const overlay::Size chosen = OverlaySize();
    auto box = [&](float x, float y, overlay::Size size, recomp::text::Color colour, const std::string &text) {
        const recomp::text::Canvas canvas{pixels.data(), across, Video::kHeight};
        const int width = overlay::Width(text, size), tall = overlay::LineHeight(size);
        canvas.Fill(x - 3, y, static_cast<float>(width + 6), static_cast<float>(tall), {20, 22, 30, 200});
        overlay::Draw(canvas, x, y, size, colour, text);
        if (panels) {
            panels->push_back({static_cast<int>(x) - 3, static_cast<int>(y), width + 6, tall});
        }
    };
    auto status = [&](const std::string &text, int up, overlay::Size least = overlay::Size::Small, const std::string &lit = "") {
        const int room = across - 10;
        std::vector<std::string> parts, lines;
        std::istringstream in(text);
        overlay::Size size = std::max(chosen, least);
        for (std::string part; std::getline(in, part);) {
            size = overlay::Fitting(part, size, room);
            parts.push_back(part);
        }
        for (const std::string &part : parts) {
            for (std::string &line : overlay::Lines(part, size, room)) {
                lines.push_back(std::move(line));
            }
        }
        const int tall = overlay::LineHeight(size), height = static_cast<int>(lines.size()) * tall;
        if (!notices) {
            return height + 1; // (a video's picture: Port::VideoFrame)
        }
        int y = Video::kHeight - 1 - up - height;
        for (const std::string &line : lines) {
            const int x = (across - overlay::Width(line, size)) / 2;
            box(static_cast<float>(x), static_cast<float>(y), size, {255, 255, 255, 255}, line);
            if (const size_t from = lit.empty() ? std::string::npos : line.find(lit); from != std::string::npos) {
                const int before = from ? overlay::Width(line.substr(0, from), size) + 1 : 0;
                overlay::Draw({pixels.data(), across, Video::kHeight}, static_cast<float>(x + before), static_cast<float>(y), size, {255, 210, 80, 255}, lit);
            }
            y += tall;
        }
        return height + 1;
    };
    // (a match's code is read out or typed elsewhere: as large as fits)
    constexpr overlay::Size kCode = overlay::Size::ExtraLarge;
    // Stopped or fast-forwarded: said at the bottom all the while (stopped, with the frame's number, for counting
    // frames by stepping); slowed or sped up, for a few seconds after the speed changes (speedTicks)
    const bool hurried = hurry && !paused && !MultiGame().empty();
    const bool told = paused || hurried || (!menu.FullSpeed() && speedTicks > 0);
    // (how high the lines said so far reach: from above the super gauges in an online match)
    constexpr int kGauges = 18;
    int said = net && !connecting ? kGauges : 0;
    if (told) {
        char text[64];
        if (paused) {
            snprintf(text, sizeof(text), "STOPPED  frame %llu", static_cast<unsigned long long>(frame));
        } else if (hurried) {
            snprintf(text, sizeof(text), "FAST FORWARD x%d", kHurry);
        } else {
            const Menu::Rate rate = menu.GameRate();
            if (rate.frames < rate.ticks) {
                snprintf(text, sizeof(text), "SPEED %d/%d", rate.frames, rate.ticks);
            } else {
                snprintf(text, sizeof(text), "SPEED x%g", static_cast<double>(rate.frames) / rate.ticks);
            }
        }
        said += status(text, 0);
    }
    // (online: the ping and the input delay, as the Display page has them, or that the other side has gone quiet; and
    // above, until this side's player has pressed Start, that it lets them in)
    if (const std::string line = LagLine(); !line.empty()) {
        said += status(line, said);
    }
    for (int which = 0; which < 2; which++) {
        const std::string line = ReplayLine(which);
        if (!line.empty()) {
            said += status(line, said);
        }
    }
    // (hosting from the in-game menu, the game the player's own meanwhile: the match's code; or why it stopped)
    if (waitingHost) {
        const std::string code = waitingHost->code;
        if (!code.empty() && waitingHost->Listed()) {
            said += status("IN THE LOBBY", said);
        }
        said += status(code.empty() ? "HOSTING" : "HOSTING  CODE " + code, said, code.empty() ? overlay::Size::Small : kCode, code);
    } else if (tick < hostNoteUntil) {
        said += status(hostNote, said);
    }
    if (net && !connecting) {
        char text[64] = "";
        if (net->Silent() > 1000) {
            snprintf(text, sizeof(text), "WAITING FOR THE OTHER PLAYER");
        } else if (FeatureOn("online_ping") && FeatureOn("online_delay")) {
            snprintf(text, sizeof(text), "PING %d ms   DELAY %d", net->Ping(), net->Delay());
        } else if (FeatureOn("online_ping")) {
            snprintf(text, sizeof(text), "PING %d ms", net->Ping());
        } else if (FeatureOn("online_delay")) {
            snprintf(text, sizeof(text), "DELAY %d", net->Delay());
        }
        // (Network stats: the ping and its jitter on a line; Detailed adds the last second's rollbacks (the most frames one
        // went back, and how many) and, under it, the input delay (both players', the host's choice). In place of the
        // ping and the delay above)
        if (const int stats = net->Silent() <= 1000 ? FeatureValue("online_stats") : 0) {
            std::string lines = "PING " + std::to_string(net->Ping()) + "  JIT " + std::to_string(net->Jitter());
            if (stats > 1) {
                int count = 0, most = 0;
                net->Rollbacks(count, most);
                lines += "  ROLLBACK " + std::to_string(most) + "F x" + std::to_string(count) + "\nDELAY " + std::to_string(net->Delay());
            }
            said += status(lines, said);
            *text = 0;
        }
        if (*text) {
            said += status(text, said);
        }
        if (!cameIn) {
            said += status("PRESS START TO JOIN", said);
        }
        if (net->Set().Winner() >= 0) {
            const std::string who = net->Name(net->MachineAt(net->Set().Winner()));
            std::string result = (who.empty() ? "PLAYER " + std::to_string(net->Set().Winner() + 1) : who) + " WINS THE FT" +
                                 std::to_string(net->Set().Target()) + " SET";
            for (char &c : result) {
                c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
            }
            said += status(result, said);
            if (const int closing = net->SetClosingIn()) {
                const std::string countdown = "CLOSING IN " + std::to_string(closing) + "...";
                said += status(countdown, said);
            }
        }
    }
    // (--net-arcade: the host playing while it waits; the wait, and the match's code to give, at the bottom)
    if (net && connecting && net->Arcade()) {
        if (net->Found()) {
            said += status("A CHALLENGER IS COMING", said);
        } else {
            static const char *const kDots[] = {"   ", ".  ", ".. ", "..."};
            const std::string waiting = std::string("WAITING FOR A CHALLENGER") + kDots[(tick / 30) % 4];
            said += status(waiting, said);
            if (!net->code.empty()) {
                if (net->Listed()) {
                    said += status("IN THE LOBBY", said);
                }
                said += status("MATCH CODE " + net->code, said, kCode, net->code);
                if (!net->Invited().empty()) {
                    std::string invited = InvitationLine(*net);
                    for (char &c : invited) {
                        c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
                    }
                    said += status(invited, said);
                }
            }
        }
    }
    // (what the camera's zoom was set to, for a few seconds: above that if both are said)
    if (*zoom.Label()) {
        said += status(zoom.Label(), said);
    }
    if (shotTicks > 0) {
        said += status(shotSaid, said);
    }
    // (a video being recorded: how long so far, all the while, in the window only)
    if (recorder.Recording() && !shooting) {
        const int seconds = static_cast<int>(recorder.Seconds());
        char text[64];
        snprintf(text, sizeof(text), "%s  %d:%02d", recomp::i18n::Tr("RECORDING VIDEO"), seconds / 60, seconds % 60);
        said += status(text, said);
    }
    // (online: each player's name, and a win streak of two or more: at the top beside the score, or under their life bar)
    if (net && !connecting) {
        const recomp::text::Canvas canvas{pixels.data(), across, Video::kHeight};
        auto under = [&](int side, float y, const std::string &text, recomp::text::Color colour) {
            const int width = overlay::Width(text, chosen);
            box(static_cast<float>(side == 0 ? 10 : across - 10 - width), y, chosen, colour, text);
        };
        // (the score: a set's, or in Casual the games each side has won, in a game that says who wins its matches:
        // FirstTo::Counting; along the very top, with the players' names beside it, in the size chosen or the largest under
        // it that they fit in)
        const bool strip = net->Set().Counting();
        if (strip) {
            const std::string left = std::to_string(net->Set().Score(0));
            const std::string format = net->Set().Target() ? "FT" + std::to_string(net->Set().Target()) : "-";
            const std::string right = std::to_string(net->Set().Score(1));
            std::string names[2];
            if (!FeatureOn("online_hide_names")) {
                for (int side = 0; side < 2; side++) {
                    names[side] = net->Name(net->MachineAt(side));
                    if (names[side].empty()) {
                        names[side] = "Player " + std::to_string(side + 1);
                    }
                }
            }
            overlay::Size size = chosen;
            const auto wide = [&](const std::string &text) { return text.empty() ? 0 : overlay::Width(text, size); };
            const auto fits = [&] {
                return std::max(wide(names[0]) + wide(left), wide(names[1]) + wide(right)) <= (across - wide(format)) / 2 - 6 - 9 - 3;
            };
            while (size != overlay::Size::Small && !fits()) {
                size = static_cast<overlay::Size>(static_cast<int>(size) - 1);
            }
            const int centre = (across - wide(format)) / 2, leftAt = centre - 6 - wide(left), rightAt = centre + wide(format) + 6;
            int x0 = leftAt - 3, x1 = rightAt + wide(right) + 3, nameAt[2] = {};
            for (int side = 0; side < 2; side++) {
                if (!names[side].empty()) {
                    nameAt[side] = side == 0 ? leftAt - 9 - wide(names[side]) : rightAt + wide(right) + 9;
                    x0 = std::min(x0, nameAt[side] - 3);
                    x1 = std::max(x1, nameAt[side] + wide(names[side]) + 3);
                }
            }
            const int tall = overlay::LineHeight(size);
            canvas.Fill(static_cast<float>(x0), 0, static_cast<float>(x1 - x0), static_cast<float>(tall), {20, 22, 30, 200});
            const auto words = [&](int x, const std::string &text, recomp::text::Color colour) {
                overlay::Draw(canvas, static_cast<float>(x), 0, size, colour, text);
            };
            words(leftAt, left, {0, 220, 220, 255});
            words(centre, format, {255, 210, 80, 255});
            words(rightAt, right, {0, 220, 220, 255});
            for (int side = 0; side < 2; side++) {
                if (!names[side].empty()) {
                    words(nameAt[side], names[side], {255, 255, 255, 255});
                }
            }
            if (panels) {
                panels->push_back({x0, 0, x1 - x0, tall});
            }
        }
        // (each side's name under its life bar, where the score's strip hasn't it, and its win streak)
        for (int side = 0; side < 2; side++) {
            float y = 36.0f;
            const std::string name = net->Name(net->MachineAt(side));
            if (!strip && !FeatureOn("online_hide_names") && !name.empty()) {
                under(side, y, name, {255, 255, 255, 255});
                y += static_cast<float>(overlay::LineHeight(chosen));
            }
            if (streak[side] >= 2) {
                under(side, y, "STREAK " + std::to_string(streak[side]), {255, 210, 80, 255});
            }
        }
        // The chat: its lines at the left, above the super gauges and the lines in the middle, the newest lowest, and the
        // line being typed under them; one too long for the picture goes on to the next at a word
        const int chatTall = overlay::LineHeight(chosen), chatRoom = across - 26;
        float y = static_cast<float>(std::min(Video::kHeight - 37, Video::kHeight - 3 - said) - chatTall);
        auto line = [&](const std::string &text, recomp::text::Color colour) {
            const std::vector<std::string> lines =
                overlay::Lines(text, chosen, overlay::Width(text, chosen) <= chatRoom ? chatRoom : chatRoom - 2 * overlay::CharWidth(chosen));
            for (size_t n = lines.size(); n-- > 0;) {
                box(10, y, chosen, colour, (n ? "  " : "") + lines[n]);
                y -= static_cast<float>(chatTall);
            }
        };
        // (and under them, what the keys and buttons are: while a line is typed, and for a while as a match begins)
#ifdef __ANDROID__
        const char *open = "Chat: tap CHAT (or a gamepad's right stick click)", *keys = "Enter: send   CHAT or Back: cancel";
#else
        const char *open = "Chat: T, or a gamepad's right stick click", *keys = "Enter: send   Esc or right stick click: cancel";
#endif
        if (typing) {
            line(keys, {170, 170, 170, 255});
            line("Say: " + typed + ((tick / 20) % 2 ? "_" : " "), {255, 210, 80, 255});
        } else if (tick < chatHintUntil) {
            line(open, {170, 170, 170, 255});
        }
        for (auto it = chat.rbegin(); it != chat.rend(); ++it) {
            line(it->text, it->own ? recomp::text::Color{170, 200, 255, 255} : recomp::text::Color{255, 255, 255, 255});
        }
    }
    // (the FPS counter: in the top right corner, the frames handed to the screen a second)
    if (notices && FeatureOn("fps_counter")) {
        char text[16];
        snprintf(text, sizeof(text), "%.0f FPS", fps);
        box(static_cast<float>(across - 4 - overlay::Width(text, chosen)), 1, chosen, {255, 255, 255, 255}, text);
    }
    // (the Frame time graph, under it)
    if (notices && FeatureOn("frame_time_graph")) {
        using Graph = recomp::FrameTimeGraph;
        const int x = across - 2 - Graph::kSmallWidth, y = FeatureOn("fps_counter") ? 2 + overlay::LineHeight(chosen) : 2;
        frameTime.DrawSmall({pixels.data(), across, Video::kHeight}, static_cast<float>(x), static_cast<float>(y));
        if (panels) {
            panels->push_back({x, y, Graph::kSmallWidth, Graph::kSmallHeight});
        }
    }
    // (online: the match's menu (Port::OpenOnlineMenu), over the game, which goes on; the port's own, not the readout,
    // which the game's sources set every frame. Esc's question when there is no match to choose for (--net-arcade's
    // wait: whether to stop hosting, the game stopped meanwhile)
    if (net && menu.OnlineOpen() && menu.Compact()) { // (the window look: over it, frontend_sdl.cpp)
        if (!onlinePanel(pixels.data(), across, Video::kHeight)) {
            menu.Draw(pixels.data(), across, Video::kHeight);
        }
        if (panels) {
            panels->push_back({0, 0, across, Video::kHeight});
        }
    } else if (net && leaving) {
        const recomp::text::Canvas canvas{pixels.data(), across, Video::kHeight};
        const bool hosting = connecting;
        const char *question = hostedFromMenu ? "Leave the match?" : hosting ? "Stop hosting and quit?" : "Leave the match?";
        const char *confirm = hostedFromMenu ? "Confirm (A, Enter): play alone" : hosting ? "Confirm (A, Enter): quit" : "Confirm (A, Enter): leave";
        const struct {
            const char *text;
            recomp::text::Color colour;
        } lines[] = {{question, {255, 255, 255, 255}},
                     {confirm, {255, 130, 120, 255}},
                     {"Back (B, Backspace, Esc): stay", {255, 255, 255, 255}}};
        float y = Video::kHeight / 2.0f - 30;
        for (const auto &line : lines) {
            const float width = recomp::text::TextWidth(line.text, 1);
            const float x = (across - width) / 2;
            canvas.Fill(x - 6, y - 4, width + 12, 16, {20, 22, 30, 235});
            canvas.Text(x, y, 1, 0, line.colour, line.text);
            if (panels) {
                panels->push_back({static_cast<int>(x) - 6, static_cast<int>(y) - 4, static_cast<int>(width) + 13, 16});
            }
            y += 22;
        }
    }
}

bool Port::ShownPlain() const {
    // (each of what Shown adds, in its order: keep the two together)
    for (const HudLine &line : Hud()) {
        if (!line.text.empty()) {
            return false;
        }
    }
    if (PanelOnPicture() && model::ShownPanel().Any()) {
        return false;
    }
    if (!Boxes().empty() || replay.playing || FeatureOn("input_lag") || FeatureOn("fps_counter") || FeatureOn("frame_time_graph")) {
        return false;
    }
    const bool hurried = hurry && !paused && !MultiGame().empty();
    if (paused || hurried || (!menu.FullSpeed() && speedTicks > 0)) {
        return false;
    }
    if (waitingHost || tick < hostNoteUntil || net || *zoom.Label() || shotTicks > 0 || recorder.Recording()) {
        return false;
    }
    SDL_FRect view;
    return !zoom.View(ShownWidth(), Video::kHeight, view);
}

bool Port::Windowed(std::vector<uint32_t> &pixels, Zoomed &zoomed) {
    WindowedStep();
    return WindowedPicture(pixels, zoomed);
}

void Port::WindowedStep() {
    const int across = ShownWidth();
    zoom.Follow(across, Video::kHeight);
    const Menu::Rate rate = menu.GameRate();
    if (rate.frames != saidRate.frames || rate.ticks != saidRate.ticks) {
        saidRate = rate;
        speedTicks = kSpeedTicks;
    } else if (speedTicks > 0) {
        speedTicks--;
    }
    if (shotTicks > 0) {
        shotTicks--;
    }
}

bool Port::WindowedPicture(std::vector<uint32_t> &pixels, Zoomed &zoomed) {
    const int across = ShownWidth();
    zoomed.keep.clear();
    if (!zoom.View(across, Video::kHeight, zoomed.view)) {
        Shown(pixels);
        return false;
    }
    // (the game's own picture above, the one with the readout below)
    Shown(pixels, &zoomed.keep);
    const Machine &m = *machine;
    pixels.insert(pixels.begin(), m.Picture(), m.Picture() + across * Video::kHeight);
    return true;
}

void Port::MenuPicture(std::vector<uint32_t> &pixels, uint32_t &width, uint32_t &height, int wantWidth, int wantHeight) const {
    std::vector<uint32_t> shown;
    Shown(shown);
    MenuSized(shown, ShownWidth(), pixels, width, height, wantWidth, wantHeight);
}

std::string Port::PlayerFolder() const {
    const size_t slash = opt.eepromPath.find_last_of('/');
    return slash == std::string::npos ? "" : opt.eepromPath.substr(0, slash + 1);
}

std::string Port::StatePath(int slot) const {
    return PlayerFolder() + "state" + std::to_string(slot) + ".bin";
}

void Port::KeepPicture() {
    // (a run of a few seconds at least, in a window: not a test's, nor a start that went straight back out)
    if (opt.headless || frame < 600) {
        return;
    }
    const int ticks = shotTicks;
    shotTicks = 0;
    shooting = true;
    std::vector<uint32_t> shown;
    Shown(shown);
    shooting = false;
    shotTicks = ticks;
    const std::string path = PlayerFolder() + "picture.png";
    if (!WritePng(path.c_str(), shown.data(), static_cast<uint32_t>(ShownWidth()), Video::kHeight)) {
        fprintf(stderr, "picture: could not write %s\n", path.c_str());
    }
}

bool Port::Screenshot() {
    const std::string folder = PlayerFolder() + "screenshots/";
    SDL_CreateDirectory(folder.c_str());
    char stamp[32] = "";
    const std::time_t now = std::time(nullptr);
    if (const std::tm *local = std::localtime(&now)) {
        std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H.%M.%S", local);
    }
    // (another in the same second: a number after it)
    std::string name = std::string(GAME_ID " ") + stamp;
    for (int n = 2; std::filesystem::exists(std::filesystem::u8path(folder + name + ".png")); n++) {
        name = std::string(GAME_ID " ") + stamp + " " + std::to_string(n);
    }
    const int ticks = shotTicks;
    shotTicks = 0; // (not the last one's line in this one, nor the recording's)
    shooting = true;
    std::vector<uint32_t> shown;
    Shown(shown);
    shooting = false;
    shotTicks = ticks;
    const std::string path = folder + name + ".png";
    if (!WritePng(path.c_str(), shown.data(), static_cast<uint32_t>(ShownWidth()), Video::kHeight)) {
        fprintf(stderr, "screenshot: could not write %s\n", path.c_str());
        shotSaid = "SCREENSHOT NOT SAVED";
        shotTicks = kSpeedTicks;
        return false;
    }
    fprintf(stderr, "screenshot: %s\n", path.c_str());
    shotSaid = "SCREENSHOT SAVED  screenshots/" + name + ".png";
    if (FeatureOn("export_svg")) {
        // (the same as an SVG: the Game page's SVG pictures too)
        image_files::Picture picture;
        picture.width = ShownWidth();
        picture.height = Video::kHeight;
        picture.pixels.resize(shown.size());
        for (size_t n = 0; n < shown.size(); n++) {
            picture.pixels[n] = shown[n] | 0xFF000000u;
        }
        double width = 0, height = 0;
        port::SvgSize(picture.width, picture.height, width, height);
        if (image_files::WriteSvg(folder + name + ".svg", picture, width, height)) {
            shotSaid += " .svg";
        }
    }
    shotTicks = kSpeedTicks;
    return true;
}

// (the checks, CPS3RECOMP_VIDEO_SUMS=FILE: a line for each picture and its sound handed to a video, the live one's and
// the instant replay's, "live|replay FRAME PICTURE SOUND", the frame being the port's after it ran and the sums CRC-32s
// of the pixels and the samples: games/sfiii3/checkreplay.sh, the replay's frames against the play's)
static void VideoSum(const char *which, uint64_t frame, const std::vector<uint32_t> &pixels, const int16_t *sound, size_t soundFrames) {
    static FILE *file = getenv("CPS3RECOMP_VIDEO_SUMS") ? fopen(getenv("CPS3RECOMP_VIDEO_SUMS"), "w") : nullptr;
    if (!file) {
        return;
    }
    const unsigned long picture = crc32(0, reinterpret_cast<const Bytef *>(pixels.data()), static_cast<uInt>(pixels.size() * 4));
    const unsigned long heard = crc32(0, reinterpret_cast<const Bytef *>(sound), static_cast<uInt>(soundFrames * 4));
    fprintf(file, "%s %llu %08lx %08lx\n", which, static_cast<unsigned long long>(frame), picture, heard);
    fflush(file);
}

// (what the scene export says, in the language chosen: its words, then two spaces and the folder)
static std::string SaidOfScene(const std::string &said) {
    const size_t at = said.find("  ");
    return at == std::string::npos ? recomp::i18n::Tr(said) : recomp::i18n::Tr(said.substr(0, at)) + said.substr(at);
}

// The name a scene's folder is given: the game's and the time, as a screenshot's
static std::string SceneName() {
    char stamp[32] = "";
    const std::time_t now = std::time(nullptr);
    if (const std::tm *local = std::localtime(&now)) {
        std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H.%M.%S", local);
    }
    return std::string(GAME_ID " ") + stamp;
}

void Port::SaveScene() {
    // (with run-ahead, the picture shown is the last frame run ahead: the scene is taken there, the frames run again)
    static std::string said;
    const auto save = [](Port &port) { said = port.scene.Save(*port.machine, port.PlayerFolder() + "exports/scenes/", SceneName()); };
    if (ranAhead > 0) {
        RunAheadAgain(save);
    } else {
        save(*this);
    }
    shotSaid = SaidOfScene(said);
    shotTicks = kSpeedTicks;
}

void Port::SceneClip() {
    if (scene.Recording()) {
        scene.StopClip();
        shotSaid = recomp::i18n::Tr("SAVING SCENE CLIP...");
    } else {
        static const int kSeconds[] = {3, 5, 10};
        const int seconds = kSeconds[std::clamp(FeatureValue("scene_clip_length"), 0, 2)];
        shotSaid = SaidOfScene(scene.StartClip(PlayerFolder() + "exports/scenes/", SceneName() + " clip",
                                               static_cast<int>(std::lround(seconds * Machine::kFramesPerSecond))));
    }
    shotTicks = kSpeedTicks;
    menu.recordingClip = scene.Recording();
}

// The video's size, from the Video page's Video size: so many times the picture's lines (or 1080 lines), in its
// shape as the Display page has it (the whole window's: the board's monitor's); the widest picture the game makes
// (its widescreen), so that a picture as wide as that fills it and a narrower one has black beside it
static void VideoSize(int shown, int &width, int &height) {
    static const int kTimes[] = {3, 2, 4, 0};
    const int choice = std::clamp(FeatureValue("video_size"), 0, 3);
    const int columns = TheGame().widestPicture ? std::clamp(TheGame().widestPicture(), +Video::kWidth, +Video::kMaxWidth) : shown;
    const port::Shape shape = port::DisplayShape() == port::Shape::Fill ? port::Shape::Arcade : port::DisplayShape();
    const int lines = kTimes[choice] ? Video::kHeight * kTimes[choice] : 1080;
    VideoRecorder::SizeFor(port::PictureShape(columns, Video::kHeight, shape, 4.0f / 3.0f), lines, width, height);
}

bool Port::StartVideo(const std::string &path) {
    int width = 0, height = 0;
    VideoSize(ShownWidth(), width, height);
    std::string error;
    if (!recorder.Start(path, width, height, Machine::kFramesPerSecond, error)) {
        fprintf(stderr, "video: %s\n", error.c_str());
        return false;
    }
    fprintf(stderr, "video: recording %s (%d x %d)\n", path.c_str(), width, height);
    recorder.SetWaiting(opt.headless || opt.unthrottled); // (not in real time: no picture left out)
    videoFrame = frame;
    menu.recordingVideo = true;
    return true;
}

void Port::StopVideo() {
    if (!recorder.Recording()) {
        return;
    }
    const std::string path = recorder.Path();
    const double seconds = recorder.Seconds();
    const uint64_t dropped = recorder.Dropped();
    const bool saved = recorder.Stop();
    menu.recordingVideo = false;
    fprintf(stderr, "video: %s %s (%.1f s%s)\n", saved ? "saved" : "not saved", path.c_str(), seconds,
            dropped ? (", " + std::to_string(dropped) + " pictures left out").c_str() : "");
    const size_t slash = path.find_last_of('/');
    shotSaid = saved ? std::string(recomp::i18n::Tr("VIDEO SAVED")) + "  videos/" + (slash == std::string::npos ? path : path.substr(slash + 1))
                     : recomp::i18n::Tr("VIDEO NOT SAVED");
    shotTicks = kSpeedTicks;
}

void Port::RecordVideo() {
    if (recorder.Recording()) {
        StopVideo();
        return;
    }
    const std::string folder = PlayerFolder() + "videos/";
    std::error_code ignored;
    std::filesystem::create_directories(std::filesystem::path(std::u8string(folder.begin(), folder.end())), ignored);
    // (named as a screenshot is: the game and the time, a number after it for another in the same second)
    char stamp[32] = "";
    const std::time_t now = std::time(nullptr);
    if (const std::tm *local = std::localtime(&now)) {
        std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H.%M.%S", local);
    }
    const std::string base = std::string(GAME_ID " ") + stamp;
    std::string name = base;
    for (int n = 2; std::filesystem::exists(std::filesystem::u8path(folder + name + ".mp4")); n++) {
        name = base + " " + std::to_string(n);
    }
    if (!StartVideo(folder + name + ".mp4")) {
        shotSaid = recomp::i18n::Tr("VIDEO NOT SAVED");
        shotTicks = kSpeedTicks;
    }
}

void Port::VideoFrame(const int16_t *sound, size_t soundFrames, const float *music, size_t musicFrames, int musicRate) {
    if (!recorder.Recording()) {
        return;
    }
    // (the board's rate, 37286.93 a second, to the nearest whole for the converter: about 7 ms an hour off)
    recorder.Sound(sound, soundFrames, static_cast<int>(std::lround(Machine::kSampleRate)));
    if (music && musicFrames) {
        recorder.Music(music, musicFrames, musicRate);
    }
    const int frames = static_cast<int>(frame - videoFrame);
    if (frames <= 0) {
        return;
    }
    videoFrame = frame;
    static std::vector<uint32_t> pixels;
    Shown(pixels, nullptr, false);
    VideoSum("live", frame, pixels, sound, soundFrames);
    const int across = ShownWidth(), down = Video::kHeight;
    const port::Shape shape = port::DisplayShape() == port::Shape::Fill ? port::Shape::Arcade : port::DisplayShape();
    recorder.Picture(pixels.data(), across, down, port::PictureShape(across, down, shape, 4.0f / 3.0f), frames);
}

// The instant replay (port.h, Instant): how many seconds are kept (the Video page's Replay length; 0: none)
static int ReplaySeconds() {
    static const int kSeconds[] = {30, 60, 10, 0};
    return kSeconds[std::clamp(FeatureValue("video_replay"), 0, 3)];
}

void Port::ReplayKeep(const uint16_t *pressed) {
    const int seconds = ReplaySeconds();
    if (seconds == 0 || net) {
        instant.kept.clear();
        instant.inputs.clear();
        return;
    }
    constexpr uint64_t kEvery = 60; // (a state a second)
    if (instant.kept.empty() || frame % kEvery == 0) {
        static std::vector<uint8_t> state, stage;
        KeepState(state);
        machine->KeepStage(stage);
        const Instant::Kept *before = instant.kept.empty() ? nullptr : &instant.kept.back();
        Instant::Kept kept;
        kept.frame = frame;
        kept.state.From(state, before ? &before->state : nullptr);
        kept.stage.From(stage, before ? &before->stage : nullptr);
        if (instant.kept.empty()) {
            instant.inputs.clear();
            instant.inputsFrom = frame;
        }
        instant.kept.push_back(std::move(kept));
    }
    Instant::Input input;
    memcpy(input.players, pressed, sizeof(input.players));
    input.service = machine->serviceButton;
    input.test = machine->testSwitch;
    instant.inputs.push_back(input);
    // (the oldest kept that is still `seconds` back or less, and the controls from it on)
    const uint64_t span = static_cast<uint64_t>(seconds) * 60;
    while (instant.kept.size() > 1 && frame + 1 - instant.kept[1].frame >= span) {
        instant.kept.pop_front();
    }
    while (!instant.inputs.empty() && instant.inputsFrom < instant.kept.front().frame) {
        instant.inputs.pop_front();
        instant.inputsFrom++;
    }
}

// Rewind and the practice point (port.h): never online, nor in a match replay played (its own Backspace and seeking)
bool Port::RewindOn() const {
    return FeatureOn("rewind") && !net && !opt.rollbackTest && !replay.playing;
}
bool Port::PracticeOn() const {
    return FeatureOn("practice_point") && !net && !opt.rollbackTest && !replay.playing;
}

// The countdown after rewind ended or cancelled: the readout it put up goes
void Port::RewindCountdownDrop() {
    if (rewind.counting) {
        rewind.counting = false;
        SetHud({});
    }
}

void Port::Said(const char *what) {
    shotSaid = recomp::i18n::Tr(what);
    shotTicks = kSpeedTicks;
}

void Port::RewindKeep(const uint16_t *pressed) {
    if (!RewindOn()) {
        if (!rewind.ring.Empty()) {
            rewind.ring.Clear();
        }
        return;
    }
    if (frame % kRewindEvery != 0 && !rewind.ring.Empty()) {
        return;
    }
    static_assert(sizeof(StateRing::Input::players) == sizeof(uint16_t) * Machine::kMaxPlayers);
    StateRing::Input input;
    memcpy(input.players, pressed, sizeof(input.players));
    input.service = machine->serviceButton;
    input.test = machine->testSwitch;
    const auto began = std::chrono::steady_clock::now();
    static std::vector<uint8_t> state, stage;
    KeepState(state);
    machine->KeepStage(stage);
    rewind.ring.Push(frame, input, state, stage, kRewindMost, kRewindMostBytes);
    // (tests: CPS3RECOMP_REWIND_LOG, what it costs: every 10 seconds, the states kept, their memory, the last keep's time)
    if (static const bool log = getenv("CPS3RECOMP_REWIND_LOG") != nullptr; log && frame % 600 == 0) {
        fprintf(stderr, "rewind: frame %llu, %zu states, %.1f MB, keeping took %.3f ms\n", static_cast<unsigned long long>(frame),
                rewind.ring.Size(), rewind.ring.Bytes() / 1048576.0,
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
    }
}

// The frame count gone back (rewind, the practice point): what came after it is gone. The instant replay's states and
// controls are kept again from here, and a match being kept ends (as a save state loaded ends it)
void Port::GoneBack() {
    instant.kept.clear();
    instant.inputs.clear();
    ReplayEnd();
}

// The newest kept state put back and its frame run again with its controls (drawn, not heard), so the picture is the
// frame after it; the frame count goes back with it, and the practice attempt's controls past here go
bool Port::RewindTick() {
    StateRing::Kept kept;
    if (!rewind.ring.Pop(kept)) {
        Said("NO FURTHER BACK");
        return false;
    }
    static std::vector<uint8_t> state;
    kept.state.Into(state);
    PutBackState(state);
    kept.stage.Into(state);
    machine->RestoreStage(state);
    machine->serviceButton = kept.input.service;
    machine->testSwitch = kept.input.test;
    const size_t sound = machine->audio.size();
    Step(kept.input.players);
    machine->StepStage(); // (as RunFrame: the stage board, once a frame)
    machine->audio.resize(sound);
    frame = kept.frame + 1;
    GoneBack();
    if (!practice.state.empty()) {
        if (frame <= practice.frame) {
            practice.attempt.clear();
        } else if (practice.attempt.size() > frame - practice.frame) {
            practice.attempt.resize(static_cast<size_t>(frame - practice.frame));
        }
        practice.replaying = false;
    }
    return true;
}

void Port::PracticeSet() {
    if (!PracticeOn()) {
        return;
    }
    KeepState(practice.state);
    machine->KeepStage(practice.stage);
    practice.frame = frame;
    practice.attempt.clear();
    practice.last.clear();
    practice.replaying = false;
    Said("PRACTICE POINT SET");
}

bool Port::PracticeBack() {
    if (!PracticeOn() || practice.state.empty()) {
        return false;
    }
    PutBackState(practice.state);
    machine->RestoreStage(practice.stage);
    frame = practice.frame;
    if (!practice.attempt.empty()) {
        practice.last = std::move(practice.attempt);
    }
    practice.attempt.clear();
    practice.replaying = false;
    rewind.ring.DropFrom(frame);
    GoneBack();
    Said("BACK TO THE PRACTICE POINT");
    return true;
}

bool Port::PracticeReplay() {
    if (!PracticeOn() || practice.state.empty()) {
        return false;
    }
    if (!practice.replaying) {
        practice.replay = !practice.attempt.empty() ? practice.attempt : practice.last;
    }
    if (practice.replay.empty()) {
        Said("NOTHING TO REPLAY YET");
        return true;
    }
    PutBackState(practice.state);
    machine->RestoreStage(practice.stage);
    frame = practice.frame;
    practice.last = practice.replay;
    practice.attempt.clear();
    practice.replaying = true;
    practice.replayAt = 0;
    memcpy(practice.heldAtReplay, pad, sizeof(practice.heldAtReplay));
    rewind.ring.DropFrom(frame);
    GoneBack();
    Said("REPLAY: A BUTTON TAKES OVER");
    return true;
}

void Port::PracticeInput(uint16_t *pressed) {
    if (practice.state.empty() || replay.playing) {
        return;
    }
    if (!PracticeOn()) {
        practice = {};
        return;
    }
    if (practice.replaying) {
        // (a button pressed that was not held when the replay began: the player's again from here)
        bool taken = practice.replayAt >= practice.replay.size();
        for (int p = 0; p < Machine::kMaxPlayers && !taken; p++) {
            taken = (pad[p] & ~practice.heldAtReplay[p]) != 0;
        }
        for (int p = 0; p < Machine::kMaxPlayers; p++) {
            practice.heldAtReplay[p] &= pad[p]; // (let go, and pressed again, it counts)
        }
        if (taken) {
            practice.replaying = false;
        } else {
            const StateRing::Input &input = practice.replay[practice.replayAt++];
            memcpy(pressed, input.players, sizeof(input.players));
            machine->serviceButton = input.service;
            machine->testSwitch = input.test;
        }
    }
    constexpr size_t kMostFrames = 60 * 60 * 10; // (ten minutes of controls)
    if (practice.attempt.size() < kMostFrames) {
        StateRing::Input input;
        memcpy(input.players, pressed, sizeof(input.players));
        input.service = machine->serviceButton;
        input.test = machine->testSwitch;
        practice.attempt.push_back(input);
    }
}

void Port::SaveReplay() {
    if (instant.making) {
        shotSaid = recomp::i18n::Tr("A REPLAY IS STILL BEING SAVED");
        shotTicks = kSpeedTicks;
        return;
    }
    if (instant.kept.empty() || instant.inputs.size() < 2) {
        shotSaid = recomp::i18n::Tr(ReplaySeconds() ? "NOTHING TO REPLAY YET" : "REPLAY LENGTH IS OFF");
        shotTicks = kSpeedTicks;
        return;
    }
    const std::string folder = PlayerFolder() + "videos/";
    std::error_code ignored;
    std::filesystem::create_directories(std::filesystem::path(std::u8string(folder.begin(), folder.end())), ignored);
    char stamp[32] = "";
    const std::time_t now = std::time(nullptr);
    if (const std::tm *local = std::localtime(&now)) {
        std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H.%M.%S", local);
    }
    const std::string base = std::string(GAME_ID " ") + stamp + " replay";
    std::string name = base;
    for (int n = 2; std::filesystem::exists(std::filesystem::u8path(folder + name + ".mp4")); n++) {
        name = base + " " + std::to_string(n);
    }
    int width = 0, height = 0;
    VideoSize(ShownWidth(), width, height);
    std::string error;
    if (!instant.recorder.Start(folder + name + ".mp4", width, height, Machine::kFramesPerSecond, error)) {
        fprintf(stderr, "replay: %s\n", error.c_str());
        shotSaid = recomp::i18n::Tr("REPLAY NOT SAVED");
        shotTicks = kSpeedTicks;
        return;
    }
    instant.recorder.SetWaiting(opt.headless || opt.unthrottled);
    instant.from = instant.kept;
    instant.made.assign(instant.inputs.begin(), instant.inputs.end());
    instant.madeFrom = instant.inputsFrom;
    instant.at = instant.from.front().frame;
    instant.end = instant.madeFrom + instant.made.size();
    instant.from.front().state.Into(instant.state);
    instant.from.front().stage.Into(instant.stage);
    instant.from.pop_front();
    instant.making = true;
    instant.ticks = 0;
    instant.longest = instant.swapping = instant.total = 0;
    // (what the kept states hold: the blocks they share counted once)
    std::set<const void *> blocks;
    size_t bytes = 0;
    for (const Instant::Kept &kept : instant.kept) {
        for (const InstantState *one : {&kept.state, &kept.stage}) {
            for (const auto &block : one->blocks) {
                if (blocks.insert(block.get()).second) {
                    bytes += block->size();
                }
            }
        }
    }
    fprintf(stderr, "replay: %s, frames %llu to %llu (%zu states, %.1f MB kept)\n", (folder + name + ".mp4").c_str(),
            static_cast<unsigned long long>(instant.at), static_cast<unsigned long long>(instant.end), instant.kept.size(), bytes / 1048576.0);
    shotSaid = recomp::i18n::Tr("SAVING REPLAY...");
    shotTicks = 1 << 30; // (until it is saved)
}

void Port::ReplayMake(double budget) {
    if (!instant.making || instant.recorder.Busy()) {
        return;
    }
    if (!opt.headless && budget < instant.swapCost + instant.frameCost && ++instant.passed < 30) {
        return; // (not enough time to spare this tick: the game is not held up for it)
    }
    instant.passed = 0;
    // A few of its frames, while the encoder keeps up (and no more than a few milliseconds of this tick's time), with
    // the replay's machine and game (and stage board) in place of the port's, which are put back as they were: their
    // state, and what a state does not hold (the picture, the controls, the switches, the sound so far), as a spare's
    // are (runtime/spare.h). Its frames drawn on the CPU (Machine::gpuPicture off): the window shows the CPU's picture
    // on the ticks a replay is made in (a state put back leaves no GPU frame ready: Machine::Serialize)
    const auto began = std::chrono::steady_clock::now();
    static std::vector<uint8_t> live, liveStage;
    static std::vector<uint32_t> picture, shown;
    const size_t pixels = static_cast<size_t>(ShownWidth()) * Video::kHeight;
    const Machine &shownMachine = *machine;
    picture.assign(shownMachine.Picture(), shownMachine.Picture() + pixels);
    KeepState(live, true); // (in memory, as run-ahead's: its character RAM's pages kept once, Machine::Serialize)
    machine->KeepStage(liveStage);
    uint16_t held[Machine::kMaxPlayers];
    memcpy(held, machine->players, sizeof(held));
    const bool service = machine->serviceButton, testOn = machine->testSwitch, gpu = machine->gpuPicture;
    // (the play's sound so far put aside: each of the replay's frames runs with none before it, as the play's own do,
    // since a guest stage's sound is added to the end of what is there, Machine::StepStage, and could reach into it)
    static std::vector<int16_t> heard;
    heard.swap(machine->audio);
    SetRunningAhead(true); // (as run-ahead's frames: no records counted, no loading's resets: runtime/game.h)
    PutBackState(instant.state);
    machine->RestoreStage(instant.stage);
    machine->gpuPicture = false;
    const auto swapped = std::chrono::steady_clock::now();
    const int rate = static_cast<int>(std::lround(Machine::kSampleRate));
    using ms = std::chrono::duration<double, std::milli>;
    int frames = 0;
    for (int n = 0; n < 8 && instant.at < instant.end && !instant.recorder.Busy(); n++) {
        if (!instant.from.empty() && instant.from.front().frame == instant.at) {
            // (as it was then: what ran differently goes no further)
            static std::vector<uint8_t> then;
            instant.from.front().state.Into(then);
            PutBackState(then);
            instant.from.front().stage.Into(then);
            machine->RestoreStage(then);
            instant.from.pop_front();
        }
        const Instant::Input &input = instant.made[instant.at - instant.madeFrom];
        machine->serviceButton = input.service;
        machine->testSwitch = input.test;
        machine->audio.clear();
        const size_t before = 0;
        Step(input.players);
        machine->StepStage(); // (as RunFrame: the stage board, once a frame)
        instant.at++;
        instant.recorder.Sound(machine->audio.data() + before, (machine->audio.size() - before) / 2, rate);
        Shown(shown, nullptr, false);
        VideoSum("replay", instant.at, shown, machine->audio.data() + before, (machine->audio.size() - before) / 2);
        const int across = ShownWidth(), down = Video::kHeight;
        const port::Shape shape = port::DisplayShape() == port::Shape::Fill ? port::Shape::Arcade : port::DisplayShape();
        instant.recorder.Picture(shown.data(), across, down, port::PictureShape(across, down, shape, 4.0f / 3.0f), 1);
        frames++;
        // (another frame only if it and the swap back still fit: each as long as they have been lately)
        if (!opt.headless && ms(std::chrono::steady_clock::now() - began).count() + instant.frameCost + instant.swapCost / 2 > budget) {
            break;
        }
    }
    const auto ran = std::chrono::steady_clock::now();
    KeepState(instant.state);
    machine->KeepStage(instant.stage);
    PutBackState(live, true);
    machine->RestoreStage(liveStage);
    SetRunningAhead(false);
    {
        const auto done = std::chrono::steady_clock::now();
        const double swap = ms(swapped - began).count() + ms(done - ran).count();
        instant.swapCost = instant.swapCost * 0.8 + swap * 0.2;
        if (frames) {
            instant.frameCost = instant.frameCost * 0.8 + ms(ran - swapped).count() / frames * 0.2;
        }
        instant.ticks++;
        instant.longest = std::max(instant.longest, ms(done - began).count());
        instant.total += ms(done - began).count();
        instant.swapping = std::max(instant.swapping, swap);
    }
    machine->gpuPicture = gpu;
    memcpy(machine->Picture(), picture.data(), std::min(pixels, picture.size()) * sizeof(uint32_t));
    memcpy(machine->players, held, sizeof(held));
    machine->serviceButton = service;
    machine->testSwitch = testOn;
    machine->audio.swap(heard);
    heard.clear();
    if (instant.at < instant.end) {
        return;
    }
    const std::string path = instant.recorder.Path();
    const double seconds = instant.recorder.Seconds();
    const bool saved = instant.recorder.Stop();
    instant.making = false;
    instant.from.clear();
    instant.made.clear();
    instant.state.clear();
    instant.stage.clear();
    fprintf(stderr, "replay: %s %s (%.1f s; made in %d ticks of %.1f ms on average, the longest %.1f ms, its machines' swap at most %.1f ms)\n",
            saved ? "saved" : "not saved", path.c_str(), seconds, instant.ticks, instant.ticks ? instant.total / instant.ticks : 0.0,
            instant.longest, instant.swapping);
    const size_t slash = path.find_last_of('/');
    shotSaid = saved ? std::string(recomp::i18n::Tr("REPLAY SAVED")) + "  videos/" + (slash == std::string::npos ? path : path.substr(slash + 1))
                     : recomp::i18n::Tr("REPLAY NOT SAVED");
    shotTicks = kSpeedTicks;
}

bool Port::SaveState(const std::string &path, std::string &error) {
    std::vector<uint8_t> data;
    Archive ar(data, true);
    ar.Mark(0x43505332);
    uint32_t version = kStateVersion;
    ar.Pod(version);
    machine->Serialize(ar);
    if (TheGame().state) {
        TheGame().state(ar);
    }
    std::vector<uint8_t> packed;
    if (!PackState(data, packed) || !WriteFile(path, packed.data(), packed.size())) {
        error = "cannot write " + path;
        return false;
    }
    // (beside it, what the menu says of the slot: the two fighters, if a match is on, and the picture as the player sees it)
    if (!opt.headless) {
        const std::string where = TheGame().matchLabel ? TheGame().matchLabel() : std::string();
        const int ticks = shotTicks;
        shotTicks = 0; // (not a line said just now in the picture)
        shooting = true;
        std::vector<uint32_t> shown;
        Shown(shown);
        shooting = false;
        shotTicks = ticks;
        recomp::slots::Write(path, where, shown.data(), ShownWidth(), Video::kHeight, ShownWidth(), recomp::slots::Pixels::Abgr);
    }
    return true;
}

bool Port::LoadState(const std::string &path, std::string &error) {
    std::vector<uint8_t> data;
    if (!ReadFile(path, data) || !UnpackState(data)) {
        error = "cannot read " + path;
        return false;
    }
    Archive ar(data, false);
    ar.Mark(0x43505332);
    uint32_t version = 0;
    ar.Pod(version);
    const bool known = version == kStateVersion || version == 8 || version == 7 || version == 6 || version == 3; // (3: the native mixer put back from the chip;
                                                                                   // 6: only the dummy's count down missing)
    ar.version = version;
    if (ar.Ok() && known) {
        machine->Serialize(ar);
        if (TheGame().state) {
            TheGame().state(ar);
        }
        cps3recomp::StateLoaded();
    }
    if (!ar.Ok() || !known) {
        error = path + " is not a state this build wrote";
        machine->Reset();
        return false;
    }
    return true;
}

void Port::KeepState(std::vector<uint8_t> &data, bool inMemory) {
    data.clear();
    Archive ar(data, true);
    ar.inMemory = inMemory;
    machine->Serialize(ar);
    if (TheGame().state) {
        TheGame().state(ar);
    }
}

void Port::PutBackState(const std::vector<uint8_t> &data, bool inMemory) {
    std::vector<uint8_t> &from = const_cast<std::vector<uint8_t> &>(data); // (an Archive that reads does not change it)
    Archive ar(from, false);
    ar.inMemory = inMemory;
    machine->Serialize(ar);
    if (TheGame().state) {
        TheGame().state(ar);
    }
    cps3recomp::StateLoaded();
}

void Port::Step(const uint16_t *players) {
    const uint64_t from = NowNs();
    SoundtrackFollow();
    memcpy(machine->players, players, sizeof(machine->players));
    if (onlineReselect.boot >= 0) {
        OnlineReselectBoot(); // (both players on their way back to character select: the controls this does)
    }
    if (TheGame().beforeFrame) {
        model::PanelOnPicture() = PanelOnPicture();
        TheGame().beforeFrame(*machine);
    }
    machine->RunFrame();
    if (TheGame().frame) {
        TheGame().frame(*machine);
    }
    boardTime.ns += NowNs() - from; // (run-ahead's Auto: AutoAheadFrame)
    boardTime.count++;
}

// --rollback-test (port.h, RollbackTest): the frame run with the others' controls guessed where they have not
// come, then, as the others' controls come, the frames guessed wrong run again
void Port::RollbackFrame(const uint16_t *real) {
    RollbackTest &t = rollbackTest;
    using Clock = std::chrono::steady_clock;
    const auto seconds = [](Clock::time_point since) { return std::chrono::duration<double>(Clock::now() - since).count(); };
    const Clock::time_point began = Clock::now();
    const auto keep = [&](RollbackTest::Kept &k) {
        const Clock::time_point at = Clock::now();
        KeepState(k.state, true);
        k.sound = machine->audio.size();
        t.keepTime += seconds(at);
        t.keeps++;
        t.stateSize = k.state.size();
    };
    const auto step = [&](const Movie::Pads &used) {
        const Clock::time_point at = Clock::now();
        Step(used.data());
        t.stepTime += seconds(at);
        t.steps++;
    };
    const auto guessed = [&](const uint16_t *pads, uint64_t at) {
        Movie::Pads used;
        std::copy(pads, pads + Machine::kMaxPlayers, used.begin());
        if (at >= t.confirmed) {
            const Movie::Pads last = t.confirmed ? t.kept[(t.confirmed - 1) % RollbackTest::kKept].real : Movie::Pads{};
            std::copy(last.begin() + 1, last.end(), used.begin() + 1);
        }
        return used;
    };
    RollbackTest::Kept &now = t.kept[frame % RollbackTest::kKept];
    keep(now);
    std::copy(real, real + Machine::kMaxPlayers, now.real.begin());
    now.used = guessed(real, frame);
    step(now.used);
    now.hash = hashFile ? StateHash() : 0;
    // The others' controls come up to here (the lag changes now and then, and never takes back what has come)
    if (Random(t.random) % 20 == 0) {
        t.lag = static_cast<int>(Random(t.random) % (RollbackTest::kMostLag + 1));
    }
    if (opt.frames && frame + 1 >= opt.frames) {
        t.lag = 0; // (the run's last frame: everything has come, so that what it ends on can be compared)
    }
    const uint64_t upTo = std::max<uint64_t>(t.confirmed, frame + 1 >= static_cast<uint64_t>(t.lag) ? frame + 1 - t.lag : 0);
    uint64_t wrong = upTo;
    for (uint64_t at = t.confirmed; at < upTo; at++) {
        const RollbackTest::Kept &k = t.kept[at % RollbackTest::kKept];
        if (k.used != k.real) {
            wrong = at;
            break;
        }
    }
    // (the hash log has a frame once its controls are the real ones and it has been run with them)
    const auto logConfirmed = [&](uint64_t from) {
        for (uint64_t at = from; hashFile && at < upTo; at++) {
            fprintf(hashFile, "%llu %08x\n", static_cast<unsigned long long>(at + 1), t.kept[at % RollbackTest::kKept].hash);
        }
    };
    const uint64_t from = t.confirmed;
    t.confirmed = upTo;
    if (wrong == upTo) {
        logConfirmed(from);
        t.frameTimes.push_back(static_cast<float>(seconds(began)));
        return;
    }
    t.rollbacks++;
    t.rerun += frame + 1 - wrong;
    t.most = std::max<uint64_t>(t.most, frame + 1 - wrong);
    const Clock::time_point putting = Clock::now();
    PutBackState(t.kept[wrong % RollbackTest::kKept].state, true);
    t.putBackTime += seconds(putting);
    t.putBacks++;
    machine->audio.resize(t.kept[wrong % RollbackTest::kKept].sound);
    for (uint64_t at = wrong; at <= frame; at++) {
        RollbackTest::Kept &k = t.kept[at % RollbackTest::kKept];
        if (at != wrong) {
            keep(k);
        }
        k.used = guessed(k.real.data(), at);
        // (only the last frame's picture is seen; a hash log with the picture in it has them all drawn)
        machine->drawing = at == frame || (hashFile && !opt.hashNoPicture);
        step(k.used);
        k.hash = hashFile ? StateHash() : 0;
    }
    logConfirmed(from);
    t.frameTimes.push_back(static_cast<float>(seconds(began)));
}

// Run-ahead: after the frame, the frames after it are run with the controls as they are and the picture (and
// the readout) of the last is the one shown; then the machine and the game's sources are put back as they were
// after the frame, and its sound is the frame's own. So the game goes on exactly as without it, and the picture
// shows what a press does a frame or two sooner. Not done for a frame a spare machine ran in (runtime/spare.h).
// The frames: the setting's, or Auto's level, never past what run-ahead can hide once that is known (auto_ahead.h).
int Port::RunsAhead() const {
    return RunsAheadMay() ? AheadFrames(FeatureValue("run_ahead"), autoAhead.Level(), Hideable()) : 0;
}

// One frame less: the board's next frame run unseen for its picture, as run-ahead's frames are (before them). The board
// hands each frame's objects to the video at the next vertical blank (the vertical blank's interrupt starts the object
// DMA, about 530 cycles into the frame), so the picture the board shows after the next frame is made from what this
// frame left: the controls of the frame run unseen are not yet in it, and it is the board's next picture whatever they
// are (in a fight; the input lag search, LagMeasure, finds 3 frames without it, 2 with it).
int Port::LessFrames() const {
    return FeatureOn("one_frame_less") && RunsAheadMay() ? 1 : 0;
}

bool Port::RunsAheadMay() const {
    // (nor while stopped, stepped a frame at a time or slowed: there the frame shown is the frame)
    return !FastForward() && !hurry && !paused && menu.FullSpeed() && !rewind.was &&
           !(replay.playing && !replay.anyTaken()) &&
           !(TheGame().noRunAhead && TheGame().noRunAhead());
}

bool Port::EarlyMay() const {
    return RunsAheadMay() && !FeatureValue("rapid_fire") && !practice.replaying && !replay.playing && !opt.rollbackTest && !(net && connecting);
}

bool Port::EarlyAmend(const uint16_t *held) {
    if (!early.pending) {
        return false;
    }
    uint16_t players[Machine::kMaxPlayers];
    for (int p = 0; p < Machine::kMaxPlayers; p++) {
        players[p] = EarlyAmended(early.before[p], early.read[p], held[p]);
    }
    if (!memcmp(players, early.read, sizeof(players))) {
        return false;
    }
    memcpy(early.read, players, sizeof(players));
    early.again++;
    const size_t sound = machine->audio.size();
    if (net) {
        net->Amend(*this, players[0]);
        machine->audio.resize(sound);
        return true;
    }
    const uint64_t at = frame - 1;
    if (!opt.movieRecord.empty()) {
        std::copy(std::begin(players), std::end(players), recMovie.changes[at].begin());
        memcpy(lastRecorded, players, sizeof(players));
    }
    if (practice.attempt.size() > early.attempt) {
        memcpy(practice.attempt.back().players, players, sizeof(players));
    }
    if (instant.inputs.size() > early.instantInputs) {
        memcpy(instant.inputs.back().players, players, sizeof(players));
    }
    rewind.ring.SetNewestInput(at, players);
    PutBackState(early.state, true);
    Step(players);
    machine->audio.resize(sound);
    return true;
}

bool Port::EarlyAgain() {
    if (!EarlyAmend(pad)) {
        return false;
    }
    if (uint16_t shown[Machine::kMaxPlayers]; net) {
        if (net->ShownFrame(shown)) {
            memcpy(machine->players, shown, sizeof(shown));
            RunAhead();
        }
    } else {
        memcpy(machine->players, early.read, sizeof(early.read));
        RunAhead();
    }
    boardTime = {};
    return true;
}

void Port::EarlySettle() {
    early.pending = false;
    if (net) {
        net->SendHeld();
    }
}

// The frames run-ahead can hide: the game's own after the one a press first shows in (the input lag search's
// Port::Lag::game, less 1); -1 while it is not found
int Port::Hideable() const {
    return lag.game > 0 ? lag.game - 1 : -1;
}

// Run-ahead's Auto (auto_ahead.h), once a frame, from the work the frame took (`workNs`: the tick's, run-ahead's frames
// and the lag search's included; not the picture's drawing by the GPU or the wait). The board's frames are timed apart
// (boardTime: Step and each frame ahead); the rest of the frame's time is its other work. The level only changes while
// run-ahead may run. CPS3RECOMP_AHEAD_FORCE_CYCLE=N (a check's) sets the level by turns instead, 0, 3, 1, 0, 2, 3, 1, 2,
// every N ticks, whatever the time; CPS3RECOMP_AHEAD_LOG=1 says each change and why.
void Port::AutoAheadFrame(uint64_t workNs) {
    const BoardTime board = boardTime;
    boardTime = {};
    if (FeatureValue("run_ahead") != kRunAheadAuto) {
        autoWas = false;
        return;
    }
    if (!autoWas) {
        autoAhead.Reset();
        autoWas = true;
    }
    autoAhead.Cap(AutoCap(Hideable()));
    static const int cycle = getenv("CPS3RECOMP_AHEAD_FORCE_CYCLE") ? atoi(getenv("CPS3RECOMP_AHEAD_FORCE_CYCLE")) : 0;
    static const bool say = getenv("CPS3RECOMP_AHEAD_LOG") != nullptr;
    const double workMs = static_cast<double>(workNs) / 1e6, boardMs = static_cast<double>(board.ns) / 1e6;
    bool changed = false;
    if (cycle > 0) {
        static const int kCycle[] = {0, 3, 1, 0, 2, 3, 1, 2};
        changed = autoAhead.Force(kCycle[(tick / static_cast<uint64_t>(cycle)) % 8], workMs);
    } else if (RunsAheadMay()) {
        changed = autoAhead.Frame(workMs, std::max(0.0, workMs - boardMs), board.count ? boardMs / static_cast<double>(board.count) : -1);
    }
    if (changed && say) {
        fprintf(stderr, "run-ahead auto: frame %llu: %s\n", static_cast<unsigned long long>(frame), autoAhead.Why());
    }
}

void Port::LagMeasure() {
    // (searched for the readout, and for run-ahead's cap (Hideable); the readout is shown only when its row is on: LagLine)
    const bool readout = FeatureOn("input_lag");
    const bool on = (readout || FeatureOn("run_ahead")) && !replay.playing && !opt.rollbackTest && !(net && connecting);
    const bool less = FeatureOn("one_frame_less");
    if (on != lag.wasOn || less != lag.wasLess) {
        lag = {};
        lag.wasOn = on;
        lag.wasLess = less;
    }
    const Game &game = TheGame();
    if (!on || lag.tries >= Lag::kTries || frame < lag.nextAt || FastForward() || !game.fighting || !game.fighting()) {
        return;
    }
    if (!readout && !RunsAheadMay()) {
        return; // (for run-ahead alone: not where its frames may not be run and taken back)
    }
    lag.nextAt = frame + 240;
    static std::vector<uint8_t> kept;
    KeepState(kept, true);
    const size_t sound = machine->audio.size();
    uint16_t held[Machine::kMaxPlayers];
    memcpy(held, machine->players, sizeof(held));
    const bool gpu = machine->gpuPicture;
    machine->gpuPicture = false; // (the pictures compared are the CPU's)
    SetRunningAhead(true);
    uint32_t plain[Lag::kFrames] = {};
    int found = 0;
    for (int way = 0; way < 2 && !found; way++) {
        if (way) {
            PutBackState(kept, true);
        }
        for (int n = 0; n < Lag::kFrames; n++) {
            memset(machine->players, 0, sizeof(machine->players));
            machine->players[0] = way ? kPunch1 : 0;
            if (game.beforeFrame) {
                game.beforeFrame(*machine);
            }
            machine->RunFrame();
            if (game.frame) {
                game.frame(*machine);
            }
            const uint32_t picture = static_cast<uint32_t>(
                crc32(0, reinterpret_cast<const Bytef *>(machine->Picture()), static_cast<uInt>(sizeof(uint32_t) * machine->PictureWidth() * Video::kHeight)));
            if (!way) {
                plain[n] = picture;
            } else if (picture != plain[n]) {
                found = n + 1;
                break;
            }
        }
    }
    PutBackState(kept, true);
    SetRunningAhead(false);
    machine->gpuPicture = gpu;
    machine->audio.resize(sound);
    memcpy(machine->players, held, sizeof(held));
    if (found && less) {
        found = std::max(1, found - 1); // (the picture shown is the board's next frame's: One frame less, LessFrames)
    }
    if (found) {
        lag.game = lag.game ? std::min(lag.game, found) : found;
        lag.tries++;
        fprintf(stderr, "input lag: the game shows a press %d frames on (try %d; the least so far %d)\n", found, lag.tries, lag.game);
    }
}

void Port::LagPressed(uint64_t ns) {
    if (!lag.pressedAt && !menu.IsOpen()) {
        lag.pressedAt = ns;
    }
}

void Port::FrameShown(uint64_t ns, uint64_t workNs) {
    if (workNs) {
        // (Early frame starts a frame up to one before its turn, so the next comes late by the clock and is not: no gaps told)
        const double gapMs = frameTimeAt && !FeatureOn("early_frame") ? static_cast<double>(ns - frameTimeAt) / 1e6 : 0;
        frameTime.Frame(static_cast<double>(workNs) / 1e6, 1000.0 / Machine::kFramesPerSecond, gapMs);
        frameTimeAt = ns;
    } else {
        frameTime.Frame(0, 0);
        frameTimeAt = 0;
    }
    if (!fpsFrom || ns < fpsFrom) {
        fpsFrom = ns;
        fpsFrames = 0;
        return;
    }
    fpsFrames++;
    if (ns - fpsFrom >= 500000000ull) {
        fps = fpsFrames * 1e9 / static_cast<double>(ns - fpsFrom);
        fpsFrom = ns;
        fpsFrames = 0;
    }
}

void Port::LagShown(bool ran, uint64_t ns) {
    if (!lag.pressedAt || !ran) {
        return;
    }
    const double ms = static_cast<double>(ns - lag.pressedAt) / 1e6;
    lag.pressedAt = 0;
    if (ms < 0 || ms > 250) {
        return; // (a press while the game was stopped, or the like)
    }
    lag.portMs = lag.presses ? lag.portMs * 0.9 + ms * 0.1 : ms;
    lag.presses++;
}

std::string Port::LagLine() const {
    if (!FeatureOn("input_lag") || replay.playing) {
        return {};
    }
    const int ahead = RunsAhead();
    const bool autoOn = FeatureValue("run_ahead") == kRunAheadAuto;
    char text[96];
    if (!lag.game) {
        snprintf(text, sizeof(text), "INPUT LAG  GAME ? (IN A FIGHT)  PORT %.0f MS", lag.portMs);
        return autoOn ? std::string(text) + "  RUN-AHEAD AUTO -" + std::to_string(ahead) : std::string(text);
    }
    // (the frame the press is first in is the port's time; the game's other frames after it, less run-ahead's)
    const double frameMs = 1000.0 / 59.6;
    const int after = std::max(0, lag.game - 1 - ahead);
    const double port = lag.presses ? lag.portMs : frameMs;
    if (ahead || autoOn) { // (Auto: the level in use now, 0 too)
        snprintf(text, sizeof(text), "INPUT LAG  GAME %dF  RUN-AHEAD %s-%d  PORT %.0f MS  = %.0f MS", lag.game, autoOn ? "AUTO " : "", ahead, port,
                 after * frameMs + port);
    } else {
        snprintf(text, sizeof(text), "INPUT LAG  GAME %dF  PORT %.0f MS  = %.0f MS", lag.game, port, after * frameMs + port);
    }
    return text;
}

void Port::RunAhead(void (*shown)(Port &port)) {
    ranAhead = LessFrames() + RunsAhead();
    if (!ranAhead) {
        return;
    }
    memcpy(ranAheadWith, machine->players, sizeof(ranAheadWith));
    RunFramesAhead(ranAhead, ranAheadWith, shown);
}

// The frames ahead run again from the frame (the machine as it was put back, the same controls: the same frames, the
// same picture), for something to be taken of the frame shown
void Port::RunAheadAgain(void (*shown)(Port &port)) {
    const BoardTime were = boardTime; // (not the frame's own work: Auto's measure leaves them out)
    RunFramesAhead(ranAhead, ranAheadWith, shown);
    boardTime = were;
}

void Port::RunFramesAhead(int ahead, const uint16_t *players, void (*shown)(Port &port)) {
    static std::vector<uint8_t> kept;
    KeepState(kept, true);
    const size_t sound = machine->audio.size();
    uint16_t held[Machine::kMaxPlayers];
    memcpy(held, players, sizeof(held));
    uint16_t were[Machine::kMaxPlayers];
    memcpy(were, machine->players, sizeof(were));
    SetRunningAhead(true);
    for (int n = 0; n < ahead; n++) {
        memcpy(machine->players, held, sizeof(held));
        const uint64_t from = NowNs();
        if (TheGame().beforeFrame) {
            TheGame().beforeFrame(*machine);
        }
        machine->RunFrame();
        if (TheGame().frame) {
            TheGame().frame(*machine);
        }
        boardTime.ns += NowNs() - from;
        boardTime.count++;
    }
    if (shown) {
        shown(*this);
    }
    PutBackState(kept, true);
    SetRunningAhead(false);
    machine->audio.resize(sound);
    memcpy(machine->players, were, sizeof(were));
}

// Online: a match the set has counted (on a confirmed frame, Netplay::Frame): the winner's streak one more, the
// other's over
void Port::OnlineWon(int side) {
    streak[side]++;
    streak[1 - side] = 0;
    fprintf(stderr, "online: player %d won the match (%d in a row)\n", side + 1, streak[side]);
}

// ... and the host's Swap sides: the streaks were the other side's people's
void Port::OnlineSidesSwapped() {
    streak[0] = streak[1] = 0;
}

// Online play (netplay.h): the other side found and agreed with before the first frame; with a window, a step a tick
// (Tick), the wait shown on the screen, and without, here
// The chat's lines, each said for eight seconds, five at most (the oldest go first)
namespace {
    constexpr uint64_t kChatTicks = 8 * 60;
    constexpr size_t kChatLines = 5;
}

void Port::Say() {
    std::string line = typed;
    typing = false;
    typed.clear();
    if (!net || connecting) {
        return;
    }
    net->Say(line);
    const std::string name = net->Name(net->Local());
    if (line.find_first_not_of(' ') != std::string::npos) {
        chat.push_back({(name.empty() ? "You" : name) + ": " + line.substr(0, Netplay::kChatMost), tick + kChatTicks, true});
    }
}

void Port::HearChat() {
    const std::string name = net->Name(1 - net->Local());
    for (const std::string &line : net->TakeHeard()) {
        fprintf(stderr, "online: chat: %s: %s\n", name.empty() ? "(no name)" : name.c_str(), line.c_str());
        chat.push_back({(name.empty() ? "Them" : name) + ": " + line, tick + kChatTicks, false});
    }
    while (!chat.empty() && (chat.size() > kChatLines || chat.front().until <= tick)) {
        chat.pop_front();
    }
}

#ifdef _WIN32
static const char *const kExeSuffix = ".exe";
#else
static const char *const kExeSuffix = "";
#endif

// The launcher's player name ([online] name in its launcher.ini: the collection's, or the game's own launcher's),
// for a match hosted from the in-game menu
std::filesystem::path LauncherFolder() {
    const char *base = SDL_GetBasePath();
    if (!base) {
        return {};
    }
    const bool collection = InCollection();
    const std::string name = recomp::FolderName(collection ? kCollectionName : GAME_NAME);  // (as the launcher names it)
    std::filesystem::path folder = recomp::PortableFolder(base);
    if (!folder.empty()) {
        folder /= std::filesystem::u8path(name);
    } else if (char *pref = SDL_GetPrefPath("", name.c_str())) {
        folder = pref;
        SDL_free(pref);
    }
    return folder;
}

namespace {
    std::string LauncherName() {
        const std::filesystem::path folder = LauncherFolder();
        if (folder.empty()) {
            return "";
        }
        recomp::Ini prefs(folder / "launcher.ini");
        prefs.load();
        return prefs.get("online", "name");
    }
}

void Port::HostFromMenu() {
    menu.Close();
    if (waitingHost) {
        StopHosting(); // (the row again: Stop hosting)
        return;
    }
    if (net || opt.headless) {
        return;
    }
    Netplay::Settings settings = opt.net;
    settings.hosting = true;
    settings.solo = true;
    settings.arcade = false;
    settings.port = Netplay::kDefaultPort;
    settings.name = LauncherName();
    settings.widescreen = FeatureSetting("widescreen"); // (solo: Netplay reads it again when someone comes)
    settings.side = std::clamp(FeatureSetting("online_side"), 0, 2);
    settings.listed = !settings.name.empty();
    settings.renewCode.clear();
    settings.renewSecret.clear();
    waitingHost = std::make_unique<Netplay>(settings);
    std::string error;
    if (!waitingHost->Begin(*this, error)) {
        waitingHost.reset();
        fprintf(stderr, "online: %s\n", error.c_str());
        menu.Open(true);
        menu.Note(error);
        return;
    }
    opt.net = settings;
    hostedFromMenu = true;
    menu.hosting = true;
    fprintf(stderr, "online: hosting from the menu; playing alone until someone joins\n");
}

void Port::PumpHost() {
    menu.hosting = waitingHost != nullptr;
    if (!waitingHost) {
        return;
    }
    Netplay *host = waitingHost.get();
    std::string error;
    if (host->Waiting(*this, error) < 0 && waitingHost.get() == host) {
        fprintf(stderr, "online: stopped hosting: %s\n", error.c_str());
        hostNote = "Stopped hosting: " + error;
        hostNoteUntil = tick + 300;
        StopHosting();
    }
}

void Port::MatchComing() {
    fprintf(stderr, "online: someone joined: the match starts from the board's reset\n");
    ownFeatures.clear();
    for (const Feature &feature : TheGame().features) {
        ownFeatures[feature.name] = FeatureSetting(feature.name);
    }
    menu.Close();
    menu.SetFullSpeed();
    paused = false;
    steps = 0;
    typing = false;
    EndSessionFeatures();
    machine->Reset();
    machine->audio.clear();
    zoom.Forbid();
    net = std::move(waitingHost); // (Netplay::Waiting goes on, as the match's)
    menu.hosting = false;
    connecting = true;
    cameIn = false;
    frame = 0;
}

void Port::StopHosting() {
    waitingHost.reset();
    hostedFromMenu = false;
    menu.hosting = false;
    fprintf(stderr, "online: stopped hosting\n");
}

void Port::BackToSolo(bool stillHosting) {
    ReplayEnd();
    onlineReselect = {}; // (the way back to character select, if it was on its way: the match's, over)
    Netplay::Settings settings = opt.net;
    if (net) {
        if (!net->code.empty()) {
            settings.renewCode = net->code.substr(0, 3) + net->code.substr(4);
            settings.renewSecret = net->Secret();
        }
        if (!connecting) {
            net->Leave();
            net->Report(true);
        }
    }
    net.reset(); // (the socket closed: the port is free for hosting again)
    connecting = leaving = typing = false;
    rejoin.clear();
    chat.clear();
    for (const auto &[name, value] : ownFeatures) {
        SetFeatureForNow(name.c_str(), value);
    }
    ownFeatures.clear();
    zoom.Forbid(false);
    hostedFromMenu = false;
    if (!stillHosting) {
        fprintf(stderr, "online: playing alone again\n");
        return;
    }
    settings.invite.clear();
    settings.inviteName.clear();
    waitingHost = std::make_unique<Netplay>(settings);
    std::string error;
    if (!waitingHost->Begin(*this, error)) {
        waitingHost.reset();
        fprintf(stderr, "online: %s\n", error.c_str());
        return;
    }
    opt.net = settings;
    hostedFromMenu = true;
    fprintf(stderr, "online: playing alone again, still hosting\n");
}

namespace {
    // The modes played online (Game::startOnline), by number, and their names
    constexpr const char *kOnlineModes[] = {"Versus", "Ball battle", "Tag team battle"};
    const Feature *FindFeature(const std::string &name) {
        for (const Feature &feature : TheGame().features) {
            if (name == feature.name) {
                return &feature;
            }
        }
        return nullptr;
    }
    // A player's own rows on the Tag team battle page: the board's player 1's or player 2's (the host's side, or the
    // other's, unless the host has swapped the sides), and the host's team_size
    bool OwnRow(int player, int side, const std::string &row) {
        return row.rfind(side == 0 ? "team_1_" : "team_2_", 0) == 0 || (player == 0 && row == "team_size");
    }
    bool TagTeamOnline() {
        return TheGame().startOnline && FindFeature("team_size") && FindFeature("team_1_1");
    }
    // (the Ready row's place in Port::onlineRows: not one of the game's features)
    constexpr const char *kReadyRow = "#ready";
} // namespace

// The pause and the other player's Ready after the events of the frames before `before`: in each frame the host's
// (its setup, then its mode, which starts if it is Versus or the other player is ready, ending the pause and the
// Ready), then the other player's
Port::OnlineSetupState Port::OnlineSetupScan(uint64_t before) const {
    std::set<uint64_t> frames;
    for (const auto *log : {&onlineSetupLog, &onlineModeLog, &onlineReadyLog}) {
        for (auto it = log->begin(); it != log->end() && it->first < before; ++it) {
            frames.insert(it->first);
        }
    }
    OnlineSetupState state;
    uint64_t last = 0;
    const bool tag = TagTeamOnline();
    for (const uint64_t at : frames) {
        if (state.paused) {
            state.pausedFrames += at - last;
        }
        last = at;
        if (const auto setup = onlineSetupLog.find(at); setup != onlineSetupLog.end()) {
            state.paused = setup->second != 0;
        }
        if (const auto mode = onlineModeLog.find(at); mode != onlineModeLog.end() && (mode->second == 0 || !tag || state.ready)) {
            state.paused = state.ready = false;
        }
        if (const auto ready = onlineReadyLog.find(at); ready != onlineReadyLog.end()) {
            state.ready = ready->second != 0;
        }
    }
    if (state.paused && before > last) {
        state.pausedFrames += before - last;
    }
    return state;
}

bool Port::OnlinePausedAt(uint64_t at) const {
    return OnlineSetupScan(at + 1).paused;
}

uint64_t Port::OnlinePausedBefore(uint64_t at) const {
    return OnlineSetupScan(at).pausedFrames;
}

bool Port::OnlineOtherReady() const {
    return OnlineSetupScan(UINT64_MAX).ready;
}

// Each tick of a match, the host's side: its match menu open is the pause for both, and a Start that waits for the
// other player's Ready is sent once it has come (the menu closed gives it up)
void Port::OnlineSetupFrame() {
    if (!net || connecting || !net->Hosting() || !TheGame().startOnline) {
        return;
    }
    if (!menu.OnlineOpen()) {
        onlinePendingMode = -1;
    }
    if (onlinePendingMode >= 0 && OnlineOtherReady()) {
        const uint32_t seed = static_cast<uint32_t>(std::random_device()()) | 1;
        net->Command("mode=" + std::to_string(onlinePendingMode) + ":" + std::to_string(seed));
        onlinePendingMode = -1;
        menu.Close();
    }
    const bool want = menu.OnlineOpen();
    if (want != onlineSetupSent) {
        net->Command(want ? "setup=1" : "setup=0");
        onlineSetupSent = want;
    }
}

bool Port::OnlineReselectHere() const {
    return net && !connecting && TheGame().joined;
}

// The board started again for both players' character select: coins, then the Starts, until both are in (the players'
// own controls left out meanwhile). As training's way there (fight/session.cpp, Boot), but a frame of the match each,
// the same on both machines.
void Port::OnlineReselectBoot() {
    constexpr int32_t kMost = 4000; // (frames: given up after them)
    uint16_t &one = machine->players[0], &two = machine->players[1];
    one = two = 0;
    if ((TheGame().joined(0) && TheGame().joined(1)) || ++onlineReselect.boot > kMost) {
        fprintf(stderr, "online: %s after %d frames\n", onlineReselect.boot > kMost ? "not both at character select" : "both at character select",
                onlineReselect.boot);
        onlineReselect.boot = -1;
        return;
    }
    const bool press = onlineReselect.boot % 16 < 6;
    if (TheGame().credits && Ram8(TheGame().credits) < 2 && !FeatureOn("free_play")) {
        one = press ? kCoin : 0;
    } else if (!TheGame().joined(0)) {
        one = press ? kStart : 0;
    } else {
        two = press ? kStart : 0;
    }
}

void Port::OnlineEvent(int player, int side, const std::string &text, uint64_t at) {
    for (size_t from = 0; from < text.size();) {
        const size_t comma = std::min(text.find(',', from), text.size());
        const std::string item = text.substr(from, comma - from);
        from = comma + 1;
        const size_t eq = item.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string name = item.substr(0, eq);
        if (name == "reselect" && (player == 0 || player == 1) && OnlineReselectHere()) {
            onlineReselect.asked[player] = atoi(item.c_str() + eq + 1) != 0;
            if (onlineReselect.asked[0] && onlineReselect.asked[1]) {
                fprintf(stderr, "online: both asked to pick characters again: the board starts again at frame %llu\n",
                        static_cast<unsigned long long>(at));
                // (the mode ended, the board started again: Back to Versus's)
                if (!TheGame().startOnline || !TheGame().startOnline(*machine, 0, 1)) {
                    machine->Reset();
                }
                onlineReselect = {};
                onlineReselect.boot = 0;
            }
        } else if (name == "reset" && (player == 0 || player == 1) && OnlineReselectHere()) {
            // (either player's Reset game, F3 as in Fightcade: the board starts again for both at this frame, out of a
            // stuck game; any mode ends, as Back to Versus ends it, and each presses Start to come back in)
            fprintf(stderr, "online: player %d reset the game at frame %llu\n", player + 1, static_cast<unsigned long long>(at));
            onlineModeLog[at] = 0;
            if (!TheGame().startOnline || !TheGame().startOnline(*machine, 0, 1)) {
                machine->Reset();
            }
            onlineReselect = {};
        } else if (name == "setup" && player == 0) {
            onlineSetupLog[at] = atoi(item.c_str() + eq + 1) != 0;
        } else if (name == "ready" && player == 1) { // (the other player's: their Ready, Port::onlineReadyLog)
            onlineReadyLog[at] = atoi(item.c_str() + eq + 1) != 0;
            if (net && net->Local() == 1) {
                onlineReadyMine = -1; // (its event has run: the log says it now)
            }
        } else if (name == "mode" && player == 0 && TheGame().startOnline) {
            const int mode = atoi(item.c_str() + eq + 1);
            onlineModeLog[at] = mode;
            if (mode != 0 && TagTeamOnline() && !OnlineSetupScan(at).ready) {
                // (the other player not ready before this frame, on both sides alike: not started)
                fprintf(stderr, "online: mode %d not started at frame %llu: the other player is not ready\n", mode,
                        static_cast<unsigned long long>(at));
                continue;
            }
            const size_t colon = item.find(':', eq);
            const uint32_t seed = colon == std::string::npos ? 1 : static_cast<uint32_t>(strtoul(item.c_str() + colon + 1, nullptr, 10));
            // (each row as the events before this frame left it: a rollback back to here may have run later ones already)
            for (const auto &[row, log] : onlinePickLog) {
                auto it = log.upper_bound(at);
                const int value = it == log.begin() ? onlinePickBase[row] : std::prev(it)->second;
                SetFeatureForNow(row.c_str(), value);
            }
            TheGame().startOnline(*machine, mode, seed);
        } else if (OwnRow(player, side, name)) {
            const Feature *feature = FindFeature(name);
            const int value = atoi(item.c_str() + eq + 1);
            if (feature && value >= 0 && value < static_cast<int>(std::max<size_t>(feature->choices.size(), 2))) {
                if (!onlinePickBase.count(name)) {
                    onlinePickBase[name] = FeatureValue(feature->name);
                }
                onlinePickLog[name][at] = value;
                SetFeatureForNow(feature->name, value);
                if (player == 1 || name == "team_size") {
                    // (a fighter changed, or the host's team size, which changes the other player's team: not ready
                    // until said again)
                    onlineReadyLog[at] = 0;
                    if (player == 0 && net && net->Local() == 1) {
                        onlineReadyMine = -1; // (the log says it now)
                    }
                }
            }
        }
    }
}

void Port::OpenOnlineMenu(bool keep) {
    leaving = false;
    if (!net || connecting) {
        leaving = true; // (a host waiting: only Esc's question, Confirm leaves, Back stays)
        return;
    }
    const int me = net->Local();
    const int mySide = net->SideOf(me); // (the board's player this machine plays: the host's 1 unless swapped)
    Menu::Online online;
    onlineModes.clear();
    onlineMore.clear();
    onlineRows.clear();
    if (TagTeamOnline()) {
        const auto sizeIt = onlinePicks.find("team_size");
        const int sizeVal = sizeIt != onlinePicks.end() ? sizeIt->second : FeatureValue("team_size");
        onlineTeamSize = sizeVal;
        if (net->Hosting()) {
            // (the host's: the mode, a command that starts it for both, and Versus that ends it)
            onlineModes = {2, 0};
            online.commands.push_back({Menu::kOnlinePage, "Start Tag team battle",
                                       "Starts the tag team battle for both players once the other player has said Ready (until "
                                       "then it waits, the game paused), with your style and stage from before the match, and the "
                                       "team size, fighters and super arts below."});
            online.commands.push_back({Menu::kOnlinePage, "Back to Versus",
                                       "Ends the mode for both players: the board starts again, and each presses Start to come back in."});
            if (const Feature *found = FindFeature("team_size")) {
                onlineRows.push_back("team_size");
                online.features.push_back(
                    {Menu::kOnlinePage, "Tag team: fighters",
                     "How many fighters each team has in the tag team battle: 2 vs 2 or 3 vs 3.",
                     {found->choices.begin(), found->choices.end()}});
            }
        }
        const int size = sizeVal == 1 ? 3 : 2;
        static const char *const kOrder[3] = {"first", "second", "third"};
        for (int n = 0; n < size; n++) {
            const std::string row = "team_" + std::to_string(mySide + 1) + "_" + std::to_string(n + 1);
            for (const std::string &feature : {row, row + "_art"}) {
                const Feature *found = FindFeature(feature);
                if (!found) {
                    continue;
                }
                const bool art = feature.size() > row.size();
                onlineRows.push_back(feature);
                online.features.push_back(
                    {Menu::kOnlinePage, std::string("Tag team: your ") + kOrder[n] + (art ? ", super art" : ""),
                     art ? std::string("The super art your ") + kOrder[n] + " fighter takes: I, II or III, as character select lists them."
                         : std::string("Your team's ") + kOrder[n] + " fighter in the tag team battle: someone at random, or this one. "
                           "The other player sees your choice.",
                     {found->choices.begin(), found->choices.end()}});
            }
        }
        // The other player's Ready: theirs to say (the host's row shows it; the game is paused while the host's menu is open)
        onlineRows.push_back(kReadyRow);
        if (net->Hosting()) {
            online.features.push_back({Menu::kOnlinePage, "The other player",
                                       "Whether the other player has chosen their team and said Ready. Start waits for it. "
                                       "The game stands still for both while this menu is open.",
                                       {"Choosing", "Ready"}});
        } else {
            online.features.push_back({Menu::kOnlinePage, "Ready",
                                       "Say Ready once your fighters and super arts are chosen: the host can start the mode only "
                                       "then. Changing a fighter takes it back.",
                                       {"Not yet", "Ready"}});
        }
    }
    // (after the modes: the host's Swap sides, and either player's Pick characters again)
    if (net->Hosting()) {
        onlineMore.push_back("swap");
        online.commands.push_back({Menu::kOnlinePage, mySide == 0 ? "Swap sides (you play player 2)" : "Swap sides (you play player 1)",
                                   "Swaps who plays player 1 and player 2 now, without leaving the match: player 1 first. Each "
                                   "player keeps their own controller, and their fighters' picks are the side's. The set's score "
                                   "and the win streaks start again from 0-0."});
    }
    if (OnlineReselectHere()) {
        const bool mine = onlineReselect.asked[me] != 0, theirs = onlineReselect.asked[1 - me] != 0;
        onlineMore.push_back("reselect");
        online.commands.push_back({Menu::kOnlinePage,
                                   mine     ? "Pick characters again: asked (choose to take it back)"
                                   : theirs ? "Pick characters again: the other player asked, choose to agree"
                                            : "Pick characters again",
                                   "Both players back to the character select, the winner too: once the other player chooses this "
                                   "as well, the game starts again and both of you are put in to choose. The other player is told "
                                   "that you asked. The set's score stays as it is."});
    }
    if (OnlineResetHere()) {
        onlineMore.push_back("reset");
        online.commands.push_back({Menu::kOnlinePage, "Reset game",
                                   "The game starts again from the board's reset, for both players at once, as F3 does in "
                                   "Fightcade: for a game that got stuck. A mode running ends. The other player is told who "
                                   "reset it. F3 does this while playing."});
    }
    // (this player's own buttons, at any time: the panel over this menu, which stays open, as alone; frontend_sdl.cpp)
    for (const auto &command : TheGame().commands) {
        if (!strcmp(command.name, "button_setup")) {
            onlineMore.push_back("buttons");
            online.commands.push_back({Menu::kOnlinePage, command.title,
                                       std::string(recomp::Tr(command.description)) + " " +
                                           recomp::Tr("The match goes on for the other player meanwhile, unless a mode is running.")});
        }
    }
    online.value = [this](size_t row) {
        if (row >= onlineRows.size()) {
            return 0;
        }
        if (onlineRows[row] == kReadyRow) {
            return onlineReadyMine >= 0 ? onlineReadyMine : OnlineOtherReady() ? 1 : 0;
        }
        const auto it = onlinePicks.find(onlineRows[row]);
        return it != onlinePicks.end() ? it->second : FeatureValue(onlineRows[row].c_str());
    };
    online.setValue = [this](size_t row, int value) {
        if (row >= onlineRows.size() || !net) {
            return;
        }
        if (onlineRows[row] == kReadyRow) {
            if (!net->Hosting()) { // (the host's row only shows it)
                onlineReadyMine = value;
                net->Command(std::string("ready=") + (value ? "1" : "0"));
            }
            return;
        }
        onlinePicks[onlineRows[row]] = value;
        net->Command(onlineRows[row] + "=" + std::to_string(value));
        if (!net->Hosting()) {
            onlineReadyMine = 0; // (a fighter changed takes Ready back: OnlineEvent)
        }
    };
    online.leave = net->Hosting() && hostedFromMenu ? "Leave the match (play alone)" : "Leave the match";
    online.leaveDescription = net->Hosting() && hostedFromMenu ? "Ends the match for both: your own game comes back, still hosted."
                                                               : "Ends the match for both players.";
    menu.OpenOnline(std::move(online), keep);
}

bool Port::OnlineResetHere() const {
    return OnlineReselectHere(); // (a match is two players' alone)
}

void Port::OnlineResetGame() {
    if (OnlineResetHere()) net->Command("reset=1");
}

void Port::OnlineCommand(size_t index) {
    if (net && index >= onlineModes.size() && index - onlineModes.size() < onlineMore.size()) {
        const std::string &what = onlineMore[index - onlineModes.size()];
        if (what == "buttons") {
            buttonSetupAsked = true; // (the menu stays open under it)
            return;
        }
        if (what == "swap" && net->Hosting()) {
            net->Command(Netplay::kSwap);
        } else if (what == "reselect") {
            net->Command(onlineReselect.asked[net->Local()] ? "reselect=0" : "reselect=1");
        } else if (what == "reset") {
            OnlineResetGame();
        }
        menu.Close();
        return;
    }
    if (net && index < onlineModes.size() && onlineModes[index] != 0 && TagTeamOnline() && !OnlineOtherReady()) {
        // (the other player still choosing: started when they say Ready, the menu left open and the game paused)
        onlinePendingMode = onlineModes[index];
        chat.push_back({"Starts when the other player is ready", tick + 8 * 60, true});
        return;
    }
    if (net && index < onlineModes.size()) {
        const uint32_t seed = static_cast<uint32_t>(std::random_device()()) | 1;
        net->Command("mode=" + std::to_string(onlineModes[index]) + ":" + std::to_string(seed));
    }
    menu.Close();
}

void Port::LeaveQuestion(unsigned pressed) {
    if (pressed & recomp::kMenuConfirm) {
        LeaveOnline();
    } else if (pressed & recomp::kMenuBack) {
        leaving = false;
    }
}

// What the events that have come or been made say, on the screen as the chat's lines do: the host's mode, a player's
// fighters and super arts
void Port::HearEvents() {
    for (const auto &[player, text] : net->TakeEvents()) {
        if (text.rfind("hello,", 0) == 0) {
            continue; // (a player's own fighters as they came in with: not news)
        }
        const std::string name = net->Name(player);
        const std::string who = player == net->Local() ? "You" : name.empty() ? (player == 0 ? "The host" : "Player 2") : name;
        for (size_t at = 0; at < text.size();) {
            const size_t comma = std::min(text.find(',', at), text.size());
            const std::string item = text.substr(at, comma - at);
            at = comma + 1;
            const size_t eq = item.find('=');
            if (eq == std::string::npos) {
                continue;
            }
            const std::string row = item.substr(0, eq);
            const int value = atoi(item.c_str() + eq + 1);
            std::string said;
            if (row == "setup" && player == 0) {
                if (!net->Hosting()) {
                    if (value && !menu.IsOpen()) {
                        OpenOnlineMenu(); // (the other player's own picks, to choose while paused)
                    } else if (!value && menu.OnlineOpen()) {
                        menu.Close();
                    }
                    said = value ? "The host paused the game: choose your team, then Ready" : "The game goes on";
                }
            } else if (row == "reselect" && (player == 0 || player == 1) && OnlineReselectHere()) {
                const bool own = player == net->Local();
                said = value ? who + (own ? " asked" : " asks") + " to pick characters again" +
                                   (own ? " (when the other player agrees)" : ": Esc, Pick characters again to agree")
                             : who + " took back the ask to pick characters again";
            } else if (row == "reset" && (player == 0 || player == 1) && OnlineReselectHere()) {
                said = who + " reset the game";
            } else if (row == "swap" && player == 0) {
                // (said as it is made: the sides are the other way round from the event's frame on)
                said = who + " swapped the sides: you are player " + std::to_string(2 - net->SideOf(net->Local())) + " now";
            } else if (row == "ready" && player == 1) {
                said = who + (player == net->Local() ? (value ? " are ready" : " are choosing") : (value ? " is ready" : " is choosing"));
            } else if (row == "mode" && player == 0 && value >= 0 && value < 3) {
                said = who + (value == 0 ? " went back to Versus" : std::string(" started ") + kOnlineModes[value]);
            } else if (const Feature *feature = FindFeature(row); feature && OwnRow(player, net->SideOf(player), row) && value >= 0 &&
                                                                   value < static_cast<int>(feature->choices.size())) {
                if (row == "team_size") {
                    said = who + " set Tag team to " + feature->choices[value] + " vs " + feature->choices[value];
                } else {
                    const bool art = row.size() > 4 && row.compare(row.size() - 4, 4, "_art") == 0;
                    said = who + " picked " + (art ? "super art " : "") + feature->choices[value] + " (Tag team)";
                }
            }
            if (!said.empty()) {
                fprintf(stderr, "online: %s\n", said.c_str());
                chat.push_back({said, tick + kChatTicks, player == net->Local()});
            }
        }
    }
    if (menu.OnlineOpen() && TagTeamOnline()) {
        const auto sizeIt = onlinePicks.find("team_size");
        const int sizeVal = sizeIt != onlinePicks.end() ? sizeIt->second : FeatureValue("team_size");
        if (sizeVal != onlineTeamSize) {
            OpenOnlineMenu(true);
        }
    }
}

void Port::LeaveOnline() {
    leaving = false;
    if (hostedFromMenu) {
        BackToSolo(false);
    } else {
        quit = true;
    }
}

bool Port::StartOnline(std::string &error) {
    if (opt.rollbackTest || !opt.moviePlay.empty() || !opt.stateLoad.empty()) {
        error = "online play: not with --rollback-test, --movie or --state-load";
        return false;
    }
    // (what this machine says of itself to the other: its widescreen, and for an invitation the match's set)
    opt.net.widescreen = std::max(opt.net.widescreen, FeatureSetting("widescreen")); // (kept over a rematch that turned it off)
    opt.net.side = std::clamp(FeatureSetting("online_side"), 0, 2); // (the side wanted: the host gives them, Netplay::GiveSides)
    opt.net.set.clear();
    if (TheGame().matchResult) {
        if (const Feature *feature = FindFeature("online_first_to")) {
            const int chosen = FeatureSetting("online_first_to");
            if (chosen >= 0 && chosen < static_cast<int>(feature->choices.size())) {
                opt.net.set = feature->choices[static_cast<size_t>(chosen)];
            }
        }
    }
    net = std::make_unique<Netplay>(opt.net);
    zoom.Forbid(); // (both players see the whole picture, as the board shows it)
    if (opt.headless && !net->Arcade()) {
        if (!net->Connect(*this, error)) {
            net.reset();
            return false;
        }
        Matched();
        return true;
    }
    if (!net->Begin(*this, error)) {
        net.reset();
        return false;
    }
    connecting = true;
    return true;
}

void Port::Again(const std::string &why) {
    ReplayEnd();
    Netplay::Settings settings = opt.net;
    if (net && net->Hosting()) {
        // (the same code for them to come back with; and the game from the board's reset, which the other side is sent)
        if (!net->code.empty()) {
            settings.renewCode = net->code.substr(0, 3) + net->code.substr(4);
            settings.renewSecret = net->Secret();
        }
        // (the invited player is not invited again: they had the match, and know its code)
        settings.invite.clear();
        settings.inviteName.clear();
        opt.net = settings;
        EndSessionFeatures();
        machine->Reset();
        machine->audio.clear();
    }
    fprintf(stderr, "online: %s Waiting for the match again.\n", why.c_str());
    rejoin = why;
    cameIn = false;
    frame = 0;
    net.reset(); // (the socket closed: the host's port is free for the new one)
    net = std::make_unique<Netplay>(settings);
    connecting = true;
    std::string error;
    if (!net->Begin(*this, error)) {
        fprintf(stderr, "online: %s\n", error.c_str());
        net.reset();
        againAt = tick + 180;
    }
}

// --net-arcade: a frame of the host's own play while it waits, player 1's controls only (the other players' are the
// one who comes's); counted as the match's are, from the first frame of the play
void Port::ArcadeFrame() {
    for (int player = 1; player < Machine::kMaxPlayers; player++) {
        pad[player] = 0;
    }
    RunFrame();
}

void Port::Matched() {
    connecting = false;
    chatHintUntil = tick + kChatTicks;
    // (the host's player, playing while it waited, is in already; the joining side is told so in the welcome)
    cameIn = net->Arcade() && cameIn;
    otherIn = !net->Hosting() && net->HostIn();
    fprintf(stderr, "online: player 1 %s, player 2 %s\n", net->Name(0).empty() ? "(no name)" : net->Name(0).c_str(),
            net->Name(1).empty() ? "(no name)" : net->Name(1).c_str());
    if (net->Arcade()) {
        fprintf(stderr, "online: the match begins after %llu frames of the host's play\n", static_cast<unsigned long long>(frame));
    }
    streak[0] = streak[1] = 0;
    onlineReselect = {};
    net->BeginSet(); // (the host's features taken by both: online_first_to among them)
    // (widescreen turned off for the match: said, so that the 4:3 picture is not taken for a fault)
    if (net->WidescreenOff()) {
        chat.push_back({recomp::i18n::Tr("Widescreen is off for this match: it is on only when every player has it on."), tick + kChatTicks, false});
    }
    // (this player wanted a side and hasn't it: the other wanted it too, and the host picked at random, Netplay::GiveSides)
    if (const int wanted = net->SideWanted(); wanted && net->SidesByPreference() && net->SideOf(net->Local()) != wanted - 1) {
        chat.push_back({recomp::i18n::Tr(wanted == 1 ? "Both players wanted player 1, so the sides were picked at random: you're player 2."
                                                      : "Both players wanted player 2, so the sides were picked at random: you're player 1."),
                        tick + kChatTicks, false});
    }
    rejoin.clear();
    onlinePickLog.clear();
    onlinePickBase.clear();
    onlinePicks.clear();
    onlineSetupLog.clear();
    onlineModeLog.clear();
    onlineReadyLog.clear();
    onlineSetupSent = false;
    onlinePendingMode = -1;
    onlineReadyMine = -1;
    onlineTeamSize = -1;
    frame = 0; // (the match's frames count from its start, on both sides)
    ReplayStop(false);
    ReplayEnd();
    if (FeatureOn("match_replays")) {
        ReplayBegin(true);
        replay.made.label = "Online" + (net->Name(1 - net->Local()).empty() ? std::string() : " vs " + net->Name(1 - net->Local()));
        if (TheGame().matchLabel) {
            replay.made.label += "  " + TheGame().matchLabel();
        }
    }
    // (the hashes compared leave out the picture: frames run again are not drawn)
    opt.hashNoPicture = true;
    if (net->Local() != 0) {
        opt.eepromPath.clear(); // (the board settings are the host's, for this match: the player's own are left as they are)
    }
}

// The port's rapid fire: a button the player holds is the game's pressed for two frames and let go for two, from
// the frame it goes down (so the first press is not held back). Movies keep what the player held.
void Port::RapidFire() {
    const int choice = FeatureValue("rapid_fire");
    const uint16_t buttons = choice == 1 ? kPunch1 : choice == 2 ? (kPunch1 | kPunch2 | kPunch3 | kKick1 | kKick2 | kKick3) : 0;
    for (int player = 0; player < Machine::kMaxPlayers; player++) {
        for (int bit = 0; bit < 16; bit++) {
            const uint16_t mask = static_cast<uint16_t>(1u << bit);
            if (!(buttons & mask) || !(machine->players[player] & mask)) {
                rapidHeld[player][bit] = 0;
                continue;
            }
            if ((rapidHeld[player][bit]++ / 2) % 2) {
                machine->players[player] &= static_cast<uint16_t>(~mask);
            }
        }
    }
}

void Port::RunFrame() {
    port::TestCrashAt(frame); // (CPS3RECOMP_TEST_CRASH_AT_FRAME: crash_log.h)
    if (!opt.replayPlay.empty() && frame == 0 && !replay.playing) {
        std::string why;
        if (!ReplayPlay(opt.replayPlay, why)) {
            fprintf(stderr, "replay: %s\n", why.c_str());
        }
        opt.replayPlay.clear();
    }
    if (!opt.moviePlay.empty()) {
        // (the change at this frame or the last before it: the same as each change in turn, and right after the frame
        // count goes back, rewind's or the practice point's)
        auto it = playMovie.changes.upper_bound(frame);
        if (it != playMovie.changes.begin()) {
            --it;
            if (it->first == frame || frame != movieNext) {
                std::copy(it->second.begin(), it->second.end(), pad);
            }
        }
        movieNext = frame + 1;
    } else if (opt.autoPlay) {
        // Made-up play, to reach as much of the game as it can: coins and start buttons now and then, sticks
        // and buttons at random, held for random lengths of time. The same seed gives the same run.
        if (frame >= opt.autoFrom) {
            for (int p = 0; p < opt.autoPlayers; p++) {
                if (Random(autoState) % 8 == 0) {
                    uint16_t held = 0;
                    const uint64_t r = Random(autoState);
                    static const uint16_t kSticks[] = {0, kLeft, kRight, kUp, kDown, kLeft | kDown, kRight | kDown,
                                                       kLeft | kUp, kRight | kUp, 0, kRight, kLeft};
                    held |= kSticks[r % 12];
                    held |= static_cast<uint16_t>((r >> 8) & (r >> 16) & 0x3F0); // punches and kicks
                    if ((r >> 32) % 24 == 0) {
                        held |= kStart;
                    }
                    if ((r >> 40) % 96 == 0) {
                        held |= kCoin;
                    }
                    autoPad[p] = held;
                }
            }
            if (frame >= opt.autoUntil) {
                std::fill(std::begin(autoPad), std::end(autoPad), 0); // (the players idle from then on)
            }
            std::copy(std::begin(autoPad), std::end(autoPad), pad);
        }
    }
    if (!opt.movieRecord.empty() && !net && memcmp(pad, lastRecorded, sizeof(pad)) != 0) { // (online: Netplay records both players)
        std::copy(std::begin(pad), std::end(pad), recMovie.changes[frame].begin());
        memcpy(lastRecorded, pad, sizeof(pad));
    }
    // (tests: --menu FRAME:KEYS[:shot.png]: the menu opened at that frame and those buttons pressed in it:
    // u d l r, a for a button, b for Back, q and e for the tab before and after, x for an option's default, h for a
    // hotkey, k to give it F3 then, c to close the menu and press F3 in the game, which says what it did on stderr)
    if (!opt.menuTest.empty() && strtoull(opt.menuTest.c_str(), nullptr, 10) == frame) {
        const size_t first = opt.menuTest.find(':'), second = opt.menuTest.find(':', first + 1);
        const std::string keys =
            opt.menuTest.substr(first + 1, second == std::string::npos ? std::string::npos : second - first - 1);
        if (net && !connecting) {
            // (online: the match's menu, over the game, which goes on; it is left open, as the player would leave it, and
            // the picture written is the game's with it: Shown)
            menu.SetCompact(CompactMenuChosen());
            OpenOnlineMenu();
        } else {
            menu.Open(true);
        }
        for (const char key : keys) {
            if (key == 'k' || key == 'c') {
                SDL_Event f3{};
                f3.type = SDL_EVENT_KEY_DOWN;
                f3.key.scancode = SDL_SCANCODE_F3;
                if (key == 'k') {
                    menu.HotkeyListen(f3, [](recomp::Hotkey) { return std::string(); });
                } else {
                    menu.Close();
                    fprintf(stderr, "hotkey: %s\n", menu.HotkeyPress(f3).c_str());
                }
                continue;
            }
            MenuAct(key == 'h'   ? menu.Press(recomp::kMenuHotkey)
                    : key == 'b' ? menu.Press(recomp::kMenuBack)
                    : key == 'q' ? menu.Press(recomp::kMenuTabPrev)
                    : key == 'e' ? menu.Press(recomp::kMenuTabNext)
                    : key == 'x' ? menu.Press(recomp::kMenuDefault)
                                 : menu.Buttons(key == 'u' ? kUp : key == 'd' ? kDown : key == 'l' ? kLeft : key == 'r' ? kRight : key == 'a' ? kPunch1 : 0));
        }
        if (net && !connecting) {
            if (second != std::string::npos) {
                onlineShot = opt.menuTest.substr(second + 1);
            }
        } else if (second != std::string::npos && menu.IsOpen()) {
            std::vector<uint32_t> pixels;
            uint32_t width = 0, height = 0;
            // (CPS3RECOMP_MENU_SIZE=WxH: at that size, as on a screen of it; the menu compact as the Arcade monitor page says)
            int wantWidth = 0, wantHeight = 0;
            if (const char *size = getenv("CPS3RECOMP_MENU_SIZE")) {
                sscanf(size, "%dx%d", &wantWidth, &wantHeight);
            }
            menu.SetCompact(CompactMenuChosen() || (wantHeight > 0 && wantHeight < 2 * Video::kHeight && ArcadeResolution()));
            MenuPicture(pixels, width, height, wantWidth, wantHeight);
            menu.Draw(pixels.data(), static_cast<int>(width), static_cast<int>(height));
            WritePng(opt.menuTest.substr(second + 1).c_str(), pixels.data(), width, height);
        }
        if (!net || connecting) {
            menu.Close();
        }
    }
    memcpy(machine->players, pad, sizeof(pad));
    machine->gpuPicture = gpuPresent && !menu.IsOpen() && !opt.board; // (Machine::gpuPicture; --board: the board model's picture)
    RapidFire();
    if (coinFrames > 0) {
        coinFrames--;
        machine->players[0] |= kCoin;
    }
    if (start2Frames > 0) {
        start2Frames--;
        machine->players[1] |= kStart;
    }
    machine->serviceButton = service && !net;
    machine->testSwitch = !net && (test || testFrames > 0 || (frame >= opt.testFrom && frame < opt.testTo));
    if (testFrames > 0) {
        testFrames--;
    }
    uint16_t pressed[Machine::kMaxPlayers]; // (for run-ahead's frames)
    memcpy(pressed, machine->players, sizeof(pressed));

    std::string path, error;
    if (!net && AtFrame(opt.stateLoad, frame, path) && !LoadState(path, error)) {
        fprintf(stderr, "%s\n", error.c_str());
    }
    const bool earlyRun = early.started && EarlyMay();
    early.started = false;
    early.pending = false;
    if (net && connecting) {
        Step(pressed); // (--net-arcade: the host playing while it waits)
        cameIn = cameIn || (pressed[0] & kStart);
    } else if (net) {
        if (earlyRun) {
            memcpy(early.before, early.read, sizeof(early.before));
            memcpy(early.read, pressed, sizeof(early.read));
            early.pending = true;
        }
        net->Frame(*this, pressed[0], earlyRun); // (this side's player plays with player 1's controls)
        cameIn = cameIn || (pressed[0] & kStart);
        otherIn = otherIn || (machine->players[net->SideOf(1 - net->Local())] & kStart);
    } else if (opt.rollbackTest) {
        RollbackFrame(pressed);
    } else {
        if (earlyRun) {
            KeepState(early.state, true);
            memcpy(early.before, early.read, sizeof(early.before));
            memcpy(early.read, pressed, sizeof(early.read));
            early.attempt = practice.attempt.size();
            early.instantInputs = instant.inputs.size();
            early.pending = true;
        }
        PracticeInput(pressed); // (the practice point's replay, and its attempt's controls: port.h, Practice)
        ReplayBefore(pressed);
        ReplayKeep(pressed);    // (the instant replay's: the state now and then, the controls every frame)
        RewindKeep(pressed);    // (rewind's: a state every few frames)
        Step(pressed);
        ReplayAfter();
    }
    if (!earlyRun) {
        memcpy(early.before, early.read, sizeof(early.before));
        memcpy(early.read, pressed, sizeof(early.read));
    }
    machine->StepStage(); // (the stage board, if the game's sources have one: once a shown frame)
    frame++;
    // (for finding things out: --poke [FIRST-LAST@]ADDR=BYTE,... every frame, or in those frames only; --dump-ram FRAME:file)
    if (!opt.poke.empty()) {
        const char *at = opt.poke.c_str();
        while (*at) {
            char *end;
            uint64_t first = 0, last = ~0ull;
            if (const char *atSign = strchr(at, '@'); atSign && (!strchr(at, ',') || atSign < strchr(at, ','))) {
                first = strtoull(at, &end, 10);
                last = *end == '-' ? strtoull(end + 1, nullptr, 10) : first;
                at = atSign + 1;
            }
            const uint32_t address = static_cast<uint32_t>(strtoul(at, &end, 16));
            if (*end != '=') {
                break;
            }
            const uint8_t value = static_cast<uint8_t>(strtoul(end + 1, &end, 16));
            if (frame >= first && frame <= last) {
                SetRam8(address, value);
            }
            at = *end == ',' ? end + 1 : end;
        }
    }
    if (!opt.trace.empty()) {
        // LOW-HIGH:FILE (hex addresses): those bytes of work RAM after every frame, one frame after another
        static FILE *file = nullptr;
        static uint32_t low = 0, high = 0;
        if (!file) {
            const size_t dash = opt.trace.find('-'), colon = opt.trace.find(':');
            low = static_cast<uint32_t>(strtoul(opt.trace.c_str(), nullptr, 16)) & 0x7FFFF;
            high = static_cast<uint32_t>(strtoul(opt.trace.c_str() + dash + 1, nullptr, 16)) & 0x7FFFF;
            file = fopen(opt.trace.c_str() + colon + 1, "wb");
        }
        if (file && high >= low) {
            fwrite(machine->ram() + low, 1, high - low + 1, file);
            fflush(file);
        }
    }
    for (const std::string &dump : opt.dumpRam) {
        if (!AtFrame(dump, frame, path)) {
            continue;
        }
        WriteFile(path, machine->ram(), 0x80000);
        WriteFile(path + ".colours", machine->board.ColourRam(), 0x20000 * 2); // (the colour RAM's words, as this machine keeps them)
    }
    if (AtFrame(opt.stateSave, frame, path) && !SaveState(path, error)) {
        fprintf(stderr, "%s\n", error.c_str());
    }
    if (hashFile && !opt.rollbackTest && !net) { // (RollbackFrame and online play log a frame when it is confirmed)
        fprintf(hashFile, "%llu %08x\n", static_cast<unsigned long long>(frame), StateHash());
    }
    void (*const clipFrame)(Port &) = [](Port &port) { port.scene.Frame(*port.machine); };
    if (!net) {
        memcpy(machine->players, pressed, sizeof(pressed));
        LagMeasure();
        memcpy(machine->players, pressed, sizeof(pressed));
        // (the scene clip's frame: the picture shown, run-ahead's (taken at the last frame run ahead, before the machine
        // is put back) or not, and the records it was drawn from)
        RunAhead(scene.Recording() ? clipFrame : nullptr);
    } else if (uint16_t shown[Machine::kMaxPlayers]; !connecting && net->ShownFrame(shown)) {
        memcpy(machine->players, shown, sizeof(shown));
        LagMeasure();
        memcpy(machine->players, shown, sizeof(shown));
        RunAhead(scene.Recording() ? clipFrame : nullptr);
    } else {
        ranAhead = 0;
    }
    if (scene.Recording() && !ranAhead) {
        scene.Frame(*machine);
    }
    if (scene.Recording() || menu.recordingClip) {
        menu.recordingClip = scene.Recording();
    }
    // (what a clip written says, as a screenshot's line)
    if (std::string said; scene.TakeSaid(said)) {
        shotSaid = SaidOfScene(said);
        shotTicks = kSpeedTicks;
    }
    if (!onlineShot.empty()) {
        std::vector<uint32_t> shown;
        Shown(shown);
        if (net && menu.OnlineOpen() && !menu.Compact()) {
            // (the window look: the menu is drawn over the screen, not on the game's picture (frontend_sdl.cpp); here a 1080p
            // screen, the game's picture in its middle at 4:3, the menu over it)
            const int w = 1920, h = 1080, across = ShownWidth(), pw = h * across / Video::kHeight, left = (w - pw) / 2;
            std::vector<uint32_t> screen(static_cast<size_t>(w) * h, 0xFF000000u);
            for (int y = 0; y < h; y++) {
                for (int x = 0; x < pw; x++) {
                    screen[static_cast<size_t>(y) * w + left + x] = shown[static_cast<size_t>(y * Video::kHeight / h) * across + x * across / pw];
                }
            }
            menu.Draw(screen.data(), w, h);
            WritePng(onlineShot.c_str(), screen.data(), w, h);
        } else {
            WritePng(onlineShot.c_str(), shown.data(), static_cast<uint32_t>(ShownWidth()), Video::kHeight);
        }
        onlineShot.clear();
    }
    // (--make-side-art: each of this run's moments at its frame, the picture cut to its part: side_art.h)
    if (const auto [first, last] = sideArtAt.equal_range(frame); first != last) {
        std::vector<uint32_t> shown;
        Shown(shown);
        // (a moment's "layers": the scene export's layers it names laid over the backdrop, nothing else: side_art.h)
        SceneExport::Scene layered;
        const bool tookLayers = SceneExport::Take(*machine, layered);
        if (tookLayers && std::getenv("SIDE_ART_LAYERS")) { // (a dev aid: the layers each moment's frame has, for writing "layers")
            std::string names;
            for (const SceneExport::Layer &layer : layered.layers) {
                size_t drawn = 0;
                for (const uint32_t pixel : layer.pixels) {
                    drawn += pixel >> 24 ? 1 : 0;
                }
                names += " " + layer.name + "=" + std::to_string(drawn);
            }
            fprintf(stderr, "side art layers: frame %llu:%s%s\n", static_cast<unsigned long long>(frame), layered.whole ? " (whole)" : "", names.c_str());
        }
        for (auto it = first; it != last; ++it) {
            const SideArtMoment &m = sideArtPlan.moments[it->second];
            std::vector<uint32_t> own;
            if (m.Layered()) {
                bool any = false;
                if (tookLayers && !layered.whole && layered.width == ShownWidth() && layered.height == Video::kHeight) {
                    own.assign(static_cast<size_t>(layered.width) * layered.height, layered.backdrop | 0xFF000000u);
                    for (const SceneExport::Layer &layer : layered.layers) {
                        if (layer.empty || !SideArtLayerWanted(m.layers, layer.name)) {
                            continue;
                        }
                        any = true;
                        for (size_t i = 0; i < own.size(); i++) {
                            if (layer.pixels[i] >> 24) {
                                own[i] = layer.pixels[i];
                            }
                        }
                    }
                }
                if (!any) {
                    fprintf(stderr, "side art: %s: no layer of \"%s\" in the picture (frame %llu)\n", m.file.c_str(), m.layers.c_str(),
                            static_cast<unsigned long long>(frame));
                    continue;
                }
            }
            if (SaveSideArt(opt.sideArtOut, m, m.Layered() ? own : shown, ShownWidth(), Video::kHeight)) {
                sideArtSaved++;
            } else {
                fprintf(stderr, "side art: %s not written\n", m.file.c_str());
            }
        }
    }
    if (artScan && frame % 4 == 0) { // (--art-scan: art_scan.h gets the scene's layers back to front)
        SceneExport::Scene scene;
        if (SceneExport::Take(*machine, scene)) {
            std::vector<ArtScan::Layer> layers;
            for (const SceneExport::Layer &layer : scene.layers) {
                layers.push_back({layer.name, layer.pixels.data()});
            }
            artScan->Frame(frame, scene.width, scene.height, scene.backdrop, layers);
        }
    }
    // (debugging aid, CPS3RECOMP_SHOWN_LOG=FILE: a line per frame with a hash of the picture shown, run-ahead's and One
    // frame less's included: cps3recomp/tools/check_one_frame_less.sh)
    static FILE *const shownLog = getenv("CPS3RECOMP_SHOWN_LOG") ? fopen(getenv("CPS3RECOMP_SHOWN_LOG"), "w") : nullptr;
    if (shownLog) {
        std::vector<uint32_t> shown;
        Shown(shown);
        fprintf(shownLog, "%llu %08lx\n", static_cast<unsigned long long>(frame),
                crc32(0, reinterpret_cast<const Bytef *>(shown.data()), static_cast<uInt>(shown.size() * sizeof(uint32_t))));
    }
    if (opt.windowShotEvery && frame % opt.windowShotEvery == 0) {
        char shot[512];
        snprintf(shot, sizeof(shot), "%s%06llu.png", opt.windowShotPrefix.c_str(), static_cast<unsigned long long>(frame));
        WindowShot(shot);
    }
    if (opt.shotEvery && frame % opt.shotEvery == 0) {
        char shot[512];
        snprintf(shot, sizeof(shot), "%s%06llu.png", opt.shotPrefix.c_str(), static_cast<unsigned long long>(frame));
        std::vector<uint32_t> shown;
        Shown(shown);
        WritePng(shot, shown.data(), ShownWidth(), Video::kHeight);
    }
}

void Port::Finish() {
    ReplayEnd();
    if (net && !connecting) {
        net->Leave();
        net->Report(true);
    }
    if (hashFile) {
        fclose(hashFile);
    }
    autoAhead.Report(stderr);
    if (opt.rollbackTest) {
        const RollbackTest &t = rollbackTest;
        const auto ms = [](double total, uint64_t count) { return count ? 1000 * total / count : 0.0; };
        fprintf(stderr, "rollback test: %llu rollbacks, %llu frames run again, at most %llu at once\n",
                static_cast<unsigned long long>(t.rollbacks), static_cast<unsigned long long>(t.rerun),
                static_cast<unsigned long long>(t.most));
        std::vector<float> times = t.frameTimes;
        std::sort(times.begin(), times.end());
        const auto at = [&](double part) { return times.empty() ? 0.0 : 1000.0 * times[static_cast<size_t>(part * (times.size() - 1))]; };
        const size_t over = static_cast<size_t>(times.end() - std::upper_bound(times.begin(), times.end(), 1.0f / Machine::kFramesPerSecond));
        fprintf(stderr, "rollback test: a frame %.3f ms, keeping %.3f ms, putting back %.3f ms, state %zu bytes\n",
                ms(t.stepTime, t.steps), ms(t.keepTime, t.keeps), ms(t.putBackTime, t.putBacks), t.stateSize);
        fprintf(stderr, "rollback test: a frame with its rollback: half under %.2f ms, 99%% %.2f ms, 99.9%% %.2f ms, the worst %.2f ms; "
                        "%zu of %zu over a frame's time\n", at(0.5), at(0.99), at(0.999), at(1.0), over, times.size());
    }
    if (!opt.movieRecord.empty()) {
        recMovie.Save(opt.movieRecord);
    }
    if (!opt.eepromPath.empty()) {
        WriteFile(opt.eepromPath, machine->eeprom.words, Eeprom::kBytes);
    }
}

// The list --list-features writes (on Android the launcher asks the game's library for it: port/android.cpp)
std::string LauncherFeatureList() {
    RegisterGame();
    RegisterPortFeatures();
    std::vector<recomp::FeatureInfo> list = FeatureList();
    // (nor are the ones whose switch is on the launcher's first page: game.h, kFeatureFirstPage)
    list.erase(std::remove_if(list.begin(), list.end(), [](const recomp::FeatureInfo &f) { return f.flags & kFeatureFirstPage; }), list.end());
    // (what the launcher shows, all else being the in-game menu's alone: what has to be set before the game starts,
    // recomp-common settings.h's kFeatureLauncher: the window, the arcade monitor's mode, the set's format before hosting)
    static const char *const kInLauncher[] = {
        "window_size", "display_vsync", "display_borderless",                         // the window and how it is drawn
        "crt_output", "crt_display",                                                 // the arcade monitor's mode
        "online_first_to", "online_side",                                             // set before hosting or joining
        "overlay_text", "online_hide_names", "online_ping", "online_stats", "online_delay",           // how a match shows (the match's menu has none)
        // (set once: the in-game menu leaves them to the launcher, port/menu.cpp's InGameMenu)
        "socd", "arcade_timing", "skip_intro", "export_svg", "video_size", "video_replay", "scene_clip_length", "stages_preload",
        "match_replays",
    };
    for (recomp::FeatureInfo &f : list) {
        if (std::any_of(std::begin(kInLauncher), std::end(kInLauncher), [&f](const char *name) { return f.name == name; })) {
            f.flags |= recomp::kFeatureLauncher;
        }
    }
    return recomp::FeatureListText(list);
}

bool InCollection() {
#ifdef __ANDROID__
    return true; // (Android has only the collection's app)
#endif
    static const bool collection = [] {
        const char *base = SDL_GetBasePath();
        std::error_code missing;
        // (the collection's launcher beside it: also where a launcher of the game's own from an earlier version, before
        // the collection, was left by a download unpacked over the old one)
        return base && std::filesystem::exists(std::string(base) + kCollectionLauncher + kExeSuffix, missing);
    }();
    return collection;
}

} // namespace port

namespace {

void Usage() {
    fprintf(stderr,
            "%s\n"
            "  --rom PATH             the ROM set (%s): a folder with its files, or its zip\n"
            "  --rom2 PATH            (a game that reads another set too) that set: a folder or zip (else\n"
            "                         beside --rom, by the set's name)\n"
            "  --guest ID=PATH        (a game that shows another game's stages) that game's set: a folder or zip\n"
            "                         (else beside --rom, by the set's name)\n"
            "  --eeprom FILE          where the board's settings memory is kept\n"
            "  --cpu MODE             native (translated code), blocks (the interpreter run the same way),\n"
            "                         interp (the interpreter, an instruction at a time), check\n"
            "  --sound SIDE           driver (the sound program as ordinary code), z80 (the program itself),\n"
            "                         check (both, every write to the chip compared)\n"
            "  --sound-test SEED[:N]  every N frames (30) a command to the sound side: each song in turn, placed\n"
            "                         some made-up way, and the other commands (with --sound check)\n"
            "  --scale N              window size, times 224 lines (else the Display page's)\n"
            "  --zoom SIZE:PLAYER     the camera zoomed from the start: SIZE 1-4 (1.25x-2x), PLAYER 1 or 2 (3: both)\n"
            "  --fullscreen  --window (a window, after --fullscreen)  --mute  --unthrottled\n"
            "  --headless             no window, no sound, as fast as it goes\n"
            "  --frames N             stop after N frames\n"
            "  --shot-every N:PFX     write PFX<frame>.png every N frames\n"
            "  --window-shots N:PFX   (with --headless) the picture 1080 lines tall in the arcade's shape, the model viewer's\n"
            "                         panel on it as a window shows it, as PFX<frame>.png every N frames\n"
            "  --hash-log FILE        a line per frame with a hash of the game's state\n"
            "  --hash-picture         ... of the picture only (to compare runs whose timing is not the same)\n"
            "  --hash-no-picture      ... of all but the picture (--rollback-test then draws only the frames shown)\n"
            "  --hash-no-sound        ... and without the sound side, as online play's (to compare a match's --record)\n"
            "  --hash-game            ... without the Z80 and its own memory (to compare --sound driver and z80)\n"
"  --renderer sdl|gpu     how the picture gets to the window: SDL's GPU API unless said (or not there)\n"
"  --board                the whole board model: the picture drawn by its renderer, not from the native video\n"
"                         interface, and the sound mixed from the chip's registers (pcm.cpp), not by the native\n"
"                         mixer from the voices the game's sound driver hands over\n"
            "  --present-test F.png   (headless) the run's last picture drawn by the GPU path, no window, as the\n"
            "                         Display page has it (896x672 at 4:3)\n"
            "  --present-size WxH     ... in a window this big\n"
            "  --present-every N[:P]  (headless) every N frames the picture as the window draws it, zoom and all, to P000123.png\n"
                        "  --cpu-speed N          the 68000 N times as fast as the board's: the game is never short of time\n"
            "  --movie FILE           replay an input movie\n"
            "  --record FILE          record an input movie\n"
            "  --replay FILE          play a match replay (the Replays page's files) from the first frame; a movie's\n"
            "                         controls then work it (left, right, down, up, Start)\n"
            "  --auto SEED[:FROM[:N[:UNTIL]]] made-up input (from frame FROM; for N players, 2 unless said;\n"
            "                         none from frame UNTIL on: the players idle)\n"
            "  --rollback-test SEED   each frame run as online play's rollback would: the other players' controls late\n"
            "                         and guessed, and the frames guessed wrong run again (--hash-log must not change)\n"
            "  --host [PORT]          online play: wait for the other player (on UDP port PORT, 7845 unless said);\n"
            "                         the host is player 1, and its board settings and play features are the match's\n"
            "  --join ADDRESS[:PORT]  online play: go to the host at ADDRESS (player 2), or CODE: the match the host's\n"
            "                         code names (the online service says where the host is)\n"
            "  --net-service URL      the online service that gives hosts codes (online/), or off\n"
            "  --net-list             (hosting) the match in the lobby, the Online card's list of open matches\n"
            "  --net-name NAME        ... under this name; and either side's: shown to the other player\n"
            "  --net-say [FRAME:]TEXT (tests) TEXT said in the chat at FRAME of the match (120 unless said)\n"
            "  --net-command FRAME:TEXT (tests) an event of this side made at FRAME of the match (Netplay::Command), again for more\n"
            "  --net-typing TEXT      (pictures) TEXT shown as a chat line being typed, all through the match\n"
            "  --net-arcade           (hosting) the game played alone until the other player comes, who then challenges\n"
            "  --net-invite TO:FROM   (hosting) the player TO in the launcher's waiting room invited, from FROM (ids;\n"
            "                         --net-name the inviter's name)\n"
            "  --net-invite-name NAME ... TO's name, as the wait says it\n"
            "  --net-delay N          (hosting) frames each player's controls are held back, 2 unless said (0-8)\n"
            "  --net-fake MS[:JIT[:LOSS]]  (tests) each packet sent MS ms late, give or take JIT, LOSS in 100 lost\n"
            "  --test-switch FROM:TO  the operator's test switch held from frame FROM to TO\n"
            "  --music-test FRAMES    each piece of the game's music in turn on the board, FRAMES each (with the test\n"
            "                         switch held, say), and how long each made a sound for (to tell the ones that end)\n"
            "  --record-entries FILE  add the places reached by computed jumps to FILE (for tools/recomp.py)\n"
            "  --state-save F:FILE  --state-load F:FILE   at frame F\n"
            "  --features A,B         switch optional features on (--list-features lists them; -NAME: off; given\n"
            "                         more than once, all of them in order)\n"
            "  --settings FILE        settings.ini with the player's feature choices\n"
            "  --multi MODE:CHOICES   played as one of the launcher's Multi game page's games (endless:scroll:1,\n"
            "                         endless:shuffle:60); exit code 3 when it is the next game's turn\n"
            "  --shader FILE          draw through that RetroArch shader preset (.slangp), whatever the Display page says\n"
            "  --soundtrack DIR       the custom soundtrack's folder (its songs.txt names the files)\n"
            "  --soundtrack-dump FILE (with --headless) write what the custom soundtrack plays to a WAV file\n"
            "  --poke A=B,...         write byte B at RAM address A after every frame (hex)\n"
            "  --dump-ram F:FILE      write work RAM after frame F (and FILE.video, .objects, .regs); more than once\n"
            "  --check-rewrites       run every rewritten routine and its original, and report differences\n"
            "  --no-rewrites          run the game's own routines where the sources have rewrites\n"
            "  --trace LOW-HIGH:FILE  those bytes of work RAM after every frame, appended to FILE\n"
            "  --watch LOW[-HIGH]     report the 68000's writes to these addresses (hex), with who made them\n"
            "  --keys TICK:KEY,...    keys pressed at those ticks of the screen: p (stop/go), o (a frame on),\n"
            "                         - and = (speed), n and h (a Multi game run's next game, fast forward on/off), s (F12),\n"
            "                         k1.. (the game's command keys), cNAME (a command),\n"
            "                         fNAME=N (a feature set)\n"
            "  --stats                speed, at the end\n"
            "  --audio-dump FILE      write the sound to a WAV file\n"
            "  --record-video F.mp4   record the whole run as a video (the Video page's size), headless or not; with\n"
            "                         --movie, a movie's play as a video\n"
            "  --dump-program FILE    write the deciphered 68000 program and stop\n"
            "  --make-side-art DIR    (Side art) the run through game.cfg's side art moments, headless: their pictures\n"
            "                         written to DIR, and side-art.txt; --side-art-run N: only that run's (side_art.h)\n"
            "  --art-scan DIR         (developer) the run unseen from the power on (--frames N, 4000 by default; the attract show,\n"
            "                         free play off, unless --features says): candidate illustrations picked by art_scan.h,\n"
            "                         written to DIR as PNGs with index.txt\n"
            "  --make-side-art-here   the same into side-art/ beside the saves, unless made already (the launcher's)\n",
            GAME_NAME, GAME_ROM_SET);
}

bool ParseArgs(int argc, char **argv, port::Options &o) {
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        auto next = [&]() -> const char * { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--rom" || a == "--rom2" || a == "--guest") {
            o.romArgs.insert(o.romArgs.end(), {a, i + 1 < argc ? argv[i + 1] : ""}); // (for Side art's run: side_art.h)
        }
        if (a == "--rom") {
            o.romPath = next();
        } else if (a == "--rom2") {
            o.extraRomPath = next();
        } else if (a == "--make-side-art") {
            o.sideArtOut = next();
        } else if (a == "--art-scan") {
            o.artScanOut = next();
        } else if (a == "--make-side-art-here") {
            o.sideArtHere = true; // (the launcher's Make side art: into side-art/ beside the saves, unless made already)
        } else if (a == "--side-art-run") {
            o.sideArtRun = atoi(next());
        } else if (a == "--guest") {
            const std::string guest = next();
            if (const size_t equals = guest.find('='); equals != std::string::npos) {
                SetGuestRomPath(guest.substr(0, equals), guest.substr(equals + 1));
            }
        } else if (a == "--eeprom") {
            o.eepromPath = next();
        } else if (a == "--cpu") {
            o.cpu = next();
        } else if (a == "--music-test") {
            o.musicTest = std::max(1u, static_cast<unsigned>(strtoul(next(), nullptr, 10)));
        } else if (a == "--sound-test") {
            const std::string v = next();
            o.soundTest = strtoull(v.c_str(), nullptr, 10);
            if (const size_t colon = v.find(':'); colon != std::string::npos) {
                o.soundTestEvery = std::max(1u, static_cast<unsigned>(strtoul(v.c_str() + colon + 1, nullptr, 10)));
            }
        } else if (a == "--replay") {
            o.replayPlay = next();
        } else if (a == "--sound") {
            o.sound = next();
        } else if (a == "--scale") {
            o.scale = atoi(next());
        } else if (a == "--zoom") {
            const char *spec = next();
            o.zoom = atoi(spec);
            const char *colon = strchr(spec, ':');
            o.zoomPlayer = colon ? atoi(colon + 1) - 1 : 0;
        } else if (a == "--fullscreen") {
            o.fullscreen = true;
        } else if (a == "--window") {
            o.fullscreen = false; // (the Multi game page's, after what the game's own Play says)
        } else if (a == "--mute") {
            o.mute = true;
        } else if (a == "--unthrottled") {
            o.unthrottled = true;
        } else if (a == "--headless") {
            o.headless = true;
        } else if (a == "--frames") {
            o.frames = strtoull(next(), nullptr, 10);
        } else if (a == "--present-every") {
            const std::string v = next();
            const size_t colon = v.find(':');
            o.presentEvery = strtoull(v.c_str(), nullptr, 10);
            o.presentPrefix = colon == std::string::npos ? "present_" : v.substr(colon + 1);
        } else if (a == "--window-shots") {
            const std::string v = next();
            const size_t colon = v.find(':');
            o.windowShotEvery = strtoull(v.c_str(), nullptr, 10);
            o.windowShotPrefix = colon == std::string::npos ? "window_" : v.substr(colon + 1);
        } else if (a == "--shot-every") {
            const std::string v = next();
            const size_t colon = v.find(':');
            o.shotEvery = strtoull(v.c_str(), nullptr, 10);
            o.shotPrefix = colon == std::string::npos ? "shot_" : v.substr(colon + 1);
        } else if (a == "--hash-log") {
            o.hashLog = next();
        } else if (a == "--hash-no-sound") {
            o.hashNoSound = true;
        } else if (a == "--hash-no-picture") {
            o.hashNoPicture = true;
        } else if (a == "--hash-game") {
            o.hashGame = true;
        } else if (a == "--hash-picture") {
            o.hashPicture = true;
        } else if (a == "--renderer") {
            o.renderer = next();
        } else if (a == "--board") {
            o.board = true;
        } else if (a == "--present-test") {
            o.presentTest = next();
        } else if (a == "--present-size") {
            const std::string v = next();
            o.presentWidth = atoi(v.c_str());
            o.presentHeight = v.find('x') == std::string::npos ? 0 : atoi(v.c_str() + v.find('x') + 1);
        } else if (a == "--cpu-speed") {
            o.cpuSpeed = atoi(next());
        } else if (a == "--movie") {
            o.moviePlay = next();
        } else if (a == "--record") {
            o.movieRecord = next();
        } else if (a == "--auto") {
            const std::string v = next();
            const size_t colon = v.find(':');
            o.autoPlay = true;
            o.autoSeed = strtoull(v.c_str(), nullptr, 10);
            o.autoFrom = colon == std::string::npos ? 0 : strtoull(v.c_str() + colon + 1, nullptr, 10);
            const size_t second = colon == std::string::npos ? colon : v.find(':', colon + 1);
            o.autoPlayers = second == std::string::npos ? 2 : atoi(v.c_str() + second + 1);
            const size_t third = second == std::string::npos ? second : v.find(':', second + 1);
            o.autoUntil = third == std::string::npos ? ~0ull : strtoull(v.c_str() + third + 1, nullptr, 10);
        } else if (a == "--rollback-test") {
            o.rollbackTest = strtoull(next(), nullptr, 10) | 1;
        } else if (a == "--host") {
            o.online = o.net.hosting = true;
            if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') {
                o.net.port = atoi(next());
            }
        } else if (a == "--join") {
            o.online = true;
            o.net.address = next();
        } else if (a == "--net-list") {
            o.net.listed = true;
        } else if (a == "--net-arcade") {
            o.net.arcade = true;
        } else if (a == "--net-name") {
            o.net.name = next();
        } else if (a == "--net-command") {
            const std::string v = next();
            const size_t colon = v.find(':');
            if (colon != std::string::npos) {
                o.netCommands.push_back({strtoull(v.c_str(), nullptr, 10), v.substr(colon + 1)});
            }
        } else if (a == "--net-say") {
            o.netSay = next();
            const size_t colon = o.netSay.find(':');
            if (colon != std::string::npos && colon > 0 && o.netSay.find_first_not_of("0123456789") == colon) {
                o.netSayAt = strtoull(o.netSay.c_str(), nullptr, 10);
                o.netSay.erase(0, colon + 1);
            }
        } else if (a == "--net-typing") {
            o.netTyping = next();
        } else if (a == "--net-invite") {
            // (two waiting room ids: 12 hex digits each)
            const std::string v = next();
            const size_t colon = v.find(':');
            const auto id = [](const std::string &t) { return t.size() == 12 && t.find_first_not_of("0123456789abcdef") == std::string::npos; };
            if (colon != std::string::npos && id(v.substr(0, colon)) && id(v.substr(colon + 1))) {
                o.net.invite = v.substr(0, colon);
                o.net.from = v.substr(colon + 1);
            }
        } else if (a == "--net-invite-name") {
            o.net.inviteName = next();
        } else if (a == "--net-service") {
            o.net.service = next();
        } else if (a == "--net-delay") {
            o.net.delay = atoi(next());
        } else if (a == "--net-fake") {
            const std::string v = next();
            const size_t colon = v.find(':'), second = colon == std::string::npos ? colon : v.find(':', colon + 1);
            o.net.fakeLag = atoi(v.c_str());
            o.net.fakeJitter = colon == std::string::npos ? 0 : atoi(v.c_str() + colon + 1);
            o.net.fakeLoss = second == std::string::npos ? 0 : atoi(v.c_str() + second + 1);
        } else if (a == "--test-switch") {
            const std::string v = next();
            const size_t colon = v.find(':');
            o.testFrom = strtoull(v.c_str(), nullptr, 10);
            o.testTo = colon == std::string::npos ? ~0ull : strtoull(v.c_str() + colon + 1, nullptr, 10);
        } else if (a == "--record-entries") {
            o.recordEntries = next();
        } else if (a == "--state-save") {
            o.stateSave = next();
        } else if (a == "--state-load") {
            o.stateLoad = next();
        } else if (a == "--stats") {
            o.stats = true;
        } else if (a == "--list-features") {
            // For the launcher: one optional feature per line (recomp-common/settings.h; the ones that last a
            // session, switched in the game's menu only, are not in it)
            fputs(port::LauncherFeatureList().c_str(), stdout);
            exit(0);
        } else if (a == "--settings") {
            o.settingsPath = next();
        } else if (a == "--shader") {
            o.shader = next();
        } else if (a == "--soundtrack") {
            o.soundtrack = next();
        } else if (a == "--soundtrack-dump") {
            o.soundtrackDump = next();
        } else if (a == "--multi") {
            SetMultiGame(next());
        } else if (a == "--features") {
            // (given more than once, all of them, in order: what the launcher says, then what follows it)
            const std::string more = next();
            o.features = o.features.empty() ? more : o.features + "," + more;
        } else if (a == "--watch") {
            // LOW[-HIGH] (hex): who writes there; needs the interpreter, so the run is done block by block
            const std::string v = next();
            const size_t dash = v.find('-');
            o.watchLow = static_cast<uint32_t>(strtoul(v.c_str(), nullptr, 16));
            o.watchHigh = dash == std::string::npos ? o.watchLow : static_cast<uint32_t>(strtoul(v.c_str() + dash + 1, nullptr, 16));
            o.cpu = "blocks";
        } else if (a == "--check-rewrites") {
            o.checkRewrites = true;
        } else if (a == "--no-rewrites") {
            o.noRewrites = true;
        } else if (a == "--trace") {
            o.trace = next();
        } else if (a == "--dump-ram") {
            o.dumpRam.push_back(next());
        } else if (a == "--poke") {
            o.poke = next();
        } else if (a == "--keys") {
            o.keys = next();
        } else if (a == "--menu") {
            o.menuTest = next();
        } else if (a == "--audio-dump") {
            o.audioDump = next();
        } else if (a == "--record-video") {
            o.videoOut = next();
        } else if (a == "--dump-program") {
            o.dumpProgram = next();
        } else {
            Usage();
            return false;
        }
    }
    return true;
}


// --make-side-art FOLDER (side_art.h): the run is the moments': headless and silent, from the power on with the board
// as a new one has it and no settings of the player's, widescreen off, the moments' features and controls (a movie
// of them, written to the folder), up to the last moment's frame. Moments that need runs of their own: this program
// run again for each (--side-art-run N), one after another, and side-art.txt written when they all have. Returns
// the exit code where that is all (-1: the run goes on, as the options now say)
int StartSideArt(port::Port &p) {
    using namespace port;
    p.opt.sideArtRun = std::max(p.opt.sideArtRun, -1);
#ifdef GAME_SIDE_ART_LINES
    p.sideArtPlan = ReadSideArtPlan(GAME_SIDE_ART_LINES);
#endif
    const SideArtPlan &plan = p.sideArtPlan;
    if (plan.moments.empty()) {
        fprintf(stderr, "side art: none for this game (game.cfg has no side_art_1)\n");
        return 2;
    }
    if (p.opt.sideArtHere && SideArtMade(p.opt.sideArtOut, plan)) {
        printf("side art: made already in %s\n", p.opt.sideArtOut.c_str());
        return 0;
    }
    const std::vector<std::string> runs = plan.Runs();
    std::error_code e;
    std::filesystem::create_directories(TextPath(p.opt.sideArtOut), e);
    if (runs.size() > 1 && p.opt.sideArtRun < 0) {
        for (size_t r = 0; r < runs.size(); r++) {
            std::vector<std::string> args = {p.opt.self, "--make-side-art", p.opt.sideArtOut, "--side-art-run", std::to_string(r)};
            args.insert(args.end(), p.opt.romArgs.begin(), p.opt.romArgs.end());
            std::vector<const char *> list;
            for (const std::string &arg : args) {
                list.push_back(arg.c_str());
            }
            list.push_back(nullptr);
            SDL_Process *run = SDL_CreateProcess(list.data(), false);
            int code = 1;
            if (!run || !SDL_WaitProcess(run, true, &code) || code != 0) {
                fprintf(stderr, "side art: run %zu of %zu failed\n", r + 1, runs.size());
                if (run) {
                    SDL_DestroyProcess(run);
                }
                return 1;
            }
            SDL_DestroyProcess(run);
        }
        FinishSideArt(p.opt.sideArtOut, plan, 4.0 / 3.0 * Video::kHeight / Video::kWidth);
        printf("side art: %zu pictures in %zu runs in %s\n", plan.moments.size(), runs.size(), p.opt.sideArtOut.c_str());
        return 0;
    }
    const size_t run = p.opt.sideArtRun < 0 ? 0 : static_cast<size_t>(p.opt.sideArtRun);
    TheGame().sideArtRun = true;
    if (run >= runs.size()) {
        fprintf(stderr, "side art: there is no run %zu\n", run);
        return 2;
    }
    const SideArtMoment *first = nullptr;
    for (size_t i = 0; i < plan.moments.size(); i++) {
        if (plan.moments[i].Run() == runs[run]) {
            first = first ? first : &plan.moments[i];
            p.sideArtAt.emplace(plan.moments[i].frame, i);
            p.opt.frames = std::max(p.opt.frames, plan.moments[i].frame + 1);
        }
    }
    p.opt.headless = p.opt.mute = true;
    p.opt.settingsPath.clear();
    p.opt.eepromPath.clear();
    p.opt.features = "-widescreen" + (plan.features.empty() ? std::string() : "," + plan.features) +
                     (first->features.empty() ? std::string() : "," + first->features);
    // (the controls: FRAME:COUNT:BITS[:PLAYER], each held from FRAME for COUNT frames, as a movie's changes)
    struct Hold {
        uint64_t from, count;
        unsigned bits;
        int player;
    };
    std::vector<Hold> holds;
    std::set<uint64_t> edges = {0};
    std::stringstream presses(first->press);
    for (std::string press; presses >> press;) {
        unsigned long long from = 0, count = 1;
        unsigned bits = 0;
        int player = 1;
        if (sscanf(press.c_str(), "%llu:%llu:%i:%d", &from, &count, &bits, &player) >= 3) {
            holds.push_back({from, count, bits, std::clamp(player, 1, +Machine::kMaxPlayers) - 1});
            edges.insert({from, from + count});
        }
    }
    const std::string movie = PathText(TextPath(p.opt.sideArtOut) / ("press-" + std::to_string(run) + ".txt"));
    if (FILE *f = fopen(movie.c_str(), "w")) {
        for (const uint64_t at : edges) {
            unsigned pads[Machine::kMaxPlayers] = {};
            for (const Hold &h : holds) {
                if (at >= h.from && at < h.from + h.count) {
                    pads[h.player] |= h.bits;
                }
            }
            fprintf(f, "%llu %x %x %x %x\n", static_cast<unsigned long long>(at), pads[0], pads[1], pads[2], pads[3]);
        }
        fclose(f);
        p.opt.moviePlay = movie;
    }
    return -1;
}

// ... and its end: every picture of the run's written, or it failed (side-art.txt only for a whole set, so that the
// game tries again); a run of several only its pictures, the first run's caller writing side-art.txt
int EndSideArt(const port::Port &p) {
    using namespace port;
    std::error_code e;
    std::filesystem::remove(TextPath(p.opt.moviePlay), e);
    if (p.sideArtSaved != p.sideArtAt.size()) {
        fprintf(stderr, "side art: %zu of %zu pictures made\n", p.sideArtSaved, p.sideArtAt.size());
        return 1;
    }
    if (p.opt.sideArtRun >= 0) {
        printf("side art: run %d, %zu pictures\n", p.opt.sideArtRun, p.sideArtSaved);
        return 0;
    }
    // (a pixel's shape: the board's 384 x 224 shown 4:3)
    FinishSideArt(p.opt.sideArtOut, p.sideArtPlan, 4.0 / 3.0 * Video::kHeight / Video::kWidth);
    printf("side art: %zu pictures in %s\n", p.sideArtSaved, p.opt.sideArtOut.c_str());
    return 0;
}

// --art-scan FOLDER (art_scan.h): a run unseen like Side art's, whatever it shows picked by the scanner
void StartArtScan(port::Port &p) {
    p.opt.headless = p.opt.mute = true;
    p.opt.settingsPath.clear(); // (the board's settings memory stays what --eeprom says: pass your own)
    if (p.opt.features.empty()) {
        p.opt.features = "-widescreen,-free_play";
    }
    if (p.opt.frames == 0) {
        p.opt.frames = 4000;
    }
    port::ArtScan::Options scan;
    if (const char *hold = std::getenv("ART_SCAN_HOLD")) { // (frames a picture holds to be kept: 30 by default)
        scan.hold = std::max(2, atoi(hold));
    }
    p.artScan = std::make_unique<port::ArtScan>(p.opt.artScanOut, scan);
}

// A start that went wrong: said on the standard error, and, with a window wanted, in a message box too (a
// windowed program started by a double click has nowhere else to say it)
void SayFailed(const port::Options &opt, const std::string &error) {
    fprintf(stderr, "%s: %s\n", GAME_NAME, error.c_str());
    if (!opt.headless) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, GAME_NAME, error.c_str(), nullptr);
    }
}

} // namespace

int main(int argc, char **argv) {
#ifdef _WIN32
    // (a windowed program has no console: started from one, its output goes there, unless it was sent elsewhere)
    if (!GetStdHandle(STD_ERROR_HANDLE) && AttachConsole(ATTACH_PARENT_PROCESS)) {
        freopen("CONOUT$", "w", stdout);
        freopen("CONOUT$", "w", stderr);
    }
    recomp::UseSystemProxy();  // (Windows' proxy, for the curl that asks the online service: recomp-common/proxy.h)
    // (Bandicam's Vulkan layer, registered when it is installed and loaded into every Vulkan program even with
    // Bandicam closed, crashes as the GPU device is made (bdcamvk64.dll reads address 0; cps2recomp #446): the Vulkan
    // loader leaves it out. A player who sets the loader's list themselves keeps theirs)
    if (!getenv("VK_LOADER_LAYERS_DISABLE")) {
        _putenv_s("VK_LOADER_LAYERS_DISABLE", "*bandicam*,*bdcam*");
    }
#endif
#ifndef __ANDROID__
    port::KeepLogOnCrash(); // (the output written as it goes, so a crash keeps logs/game.log: port/crash_log.h)
#endif
#ifdef __ANDROID__
    port::StartOnAndroid();
#else
    if (recomp::StartLauncher(argc, GAME_ID, port::kCollectionLauncher)) {
        return 0;
    }
#endif
    port::Port p;
    if (!ParseArgs(argc, argv, p.opt)) {
        return 2;
    }
    p.opt.self = argv[0];
    if (p.opt.sideArtHere) {
        p.opt.sideArtOut = p.SideArtFolder(); // (the folder the game takes them from: Port::SideArtFolder)
    }
    if (!p.opt.artScanOut.empty()) {
        StartArtScan(p);
    }
    if (!p.opt.sideArtOut.empty()) {
        if (const int code = StartSideArt(p); code >= 0) {
            return code;
        }
    }
    std::string error;
    // (the native video interface kept: the picture is drawn from it, unless --board. In a window through SDL's GPU API
    // the GPU draws it (Presenter::ShowNative), unless --renderer sdl or CPS3RECOMP_NO_NATIVE_PRESENT=1; else the native
    // rasteriser on the CPU. The GPU path was off by default for a while on 2026-11-05: the Mac restarted three times
    // (its watchdog, WindowServer starved of the GPU) because headless and offscreen runs submitted their frames with
    // nothing waiting on them, up to 33 command buffers deep. Offscreen each frame is now waited for as it is submitted
    // (one on the GPU), a window's bounded by its swapchain (Presenter::Submit))
    cps3recomp::native::Keep(!p.opt.board);
    if (!p.Init(error)) {
        SayFailed(p.opt, argc == 1 ? error + "\n\nStart the game with its launcher (" GAME_ID "-launcher), which passes it your ROM set." : error);
        return 1;
    }
    if (!p.opt.dumpProgram.empty()) {
        // (the deciphered program, big-endian as the CPU reads it: the cartridge's ROM, then FILE.program the SIMMs')
        auto dump = [](const std::string &path, const std::vector<uint32_t> &words) {
            if (FILE *f = fopen(path.c_str(), "wb")) {
                for (uint32_t w : words) {
                    const uint8_t b[4] = {static_cast<uint8_t>(w >> 24), static_cast<uint8_t>(w >> 16), static_cast<uint8_t>(w >> 8), static_cast<uint8_t>(w)};
                    fwrite(b, 1, 4, f);
                }
                fclose(f);
            }
        };
        dump(p.opt.dumpProgram, p.roms.bios);
        dump(p.opt.dumpProgram + ".program", p.roms.program);
        return 0;
    }
    if (p.opt.online && !p.StartOnline(error)) {
        SayFailed(p.opt, error);
        return 1;
    }
    if (p.opt.zoom > 0) {
        p.zoom.Set(p.opt.zoom, std::clamp(p.opt.zoomPlayer, 0, +port::Zoom::kBoth));
    }
    int result = 0;
    const auto begin = std::chrono::steady_clock::now();
    // (--record-video: the whole run, from its first frame: Port::StartVideo, finished below)
    if (!p.opt.videoOut.empty() && !p.StartVideo(p.opt.videoOut)) {
        return 1;
    }
    if (p.opt.headless) {
        std::vector<int16_t> sound;
        std::vector<float> music, musicMade; // (--soundtrack-dump)
        int musicRate = 0;
        // A picture as the window draws it (--present-test, --present-every): through the GPU path, read back, written
        // to `path`; in a window --present-size big, or one the picture's shape at 3 times its lines
        auto present = [&](const std::string &path, const std::vector<uint32_t> &shown, const port::Zoomed *zoomed) {
            std::vector<uint32_t> drawn;
            std::string error;
            const int across = p.ShownWidth();
            const int outHeight = p.opt.presentHeight > 0 ? p.opt.presentHeight : 672;
            const int outWidth = p.opt.presentWidth > 0 ? p.opt.presentWidth
                                                        : static_cast<int>(std::lround(outHeight * port::PictureShape(across, Video::kHeight, port::DisplayShape(), 4.0f / 3.0f)));
            const SDL_FRect where = port::FitPicture(outWidth, outHeight, across, Video::kHeight, port::DisplayShape(), port::DisplayScaling());
            if (SDL_Init(SDL_INIT_VIDEO) &&
                port::Presenter::Render(shown.data(), across, Video::kHeight, outWidth, outHeight, where, port::DisplayScaling(), drawn, error, zoomed)) {
                WritePng(path.c_str(), drawn.data(), outWidth, outHeight);
                return true;
            }
            fprintf(stderr, "--present-test: %s\n", error.empty() ? SDL_GetError() : error.c_str());
            return false;
        };
        // (CPS3RECOMP_PRESENT_COMPARE=1 with --present-every N: the window's twin, with no window. Each frame is made for
        // the GPU and shown as the window shows it (ShowNative, what Shown puts over it as an overlay, the zoom), into a
        // presenter of its own; every Nth, the CPU's picture is shown the old way (Show) too, the two read back, compared
        // and written: P000123.png the GPU's, P000123-cpu.png the CPU's. Reported at the end)
        static const bool compare = getenv("CPS3RECOMP_PRESENT_COMPARE") != nullptr && p.opt.presentEvery;
        port::Presenter twin;
        int twinWidth = 0, twinHeight = 0;
        uint64_t twinFrames = 0, twinDifferent = 0, twinNative = 0, twinPixels = 0;
        int twinMost = 0;
        std::vector<uint32_t> twinOverlay, twinGpu, twinCpu;
        if (compare) {
            SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
            SDL_Init(SDL_INIT_VIDEO);
            twinHeight = p.opt.presentHeight > 0 ? p.opt.presentHeight : 672;
            twinWidth = p.opt.presentWidth > 0 ? p.opt.presentWidth : twinHeight * 16 / 9;
            std::string error;
            if (!twin.OpenOffscreen(twinWidth, twinHeight, false, error) || !twin.CanShowNative()) {
                fprintf(stderr, "present compare: %s\n", error.c_str());
                return 1;
            }
            twin.SetScaling(port::DisplayScaling());
            p.gpuPresent = true;
        }
        // (online: at the board's pace, as a window would be, unless --unthrottled)
        auto paced = std::chrono::steady_clock::now();
        while (!p.quit && (p.opt.frames == 0 || p.frame < p.opt.frames)) {
            const uint64_t workFrom = port::NowNs();
            const bool ran = p.Tick();
            if (ran) {
                p.AutoAheadFrame(port::NowNs() - workFrom);
            }
            p.ReplayMake(); // (the instant replay being made, if it is)
            if (p.net && !p.opt.unthrottled) {
                paced += std::chrono::nanoseconds(static_cast<int64_t>(1e9 / Machine::kFramesPerSecond));
                std::this_thread::sleep_until(paced);
            }
            if (!ran) {
                continue;
            }
            if (compare) {
                const SDL_FRect where = port::FitPicture(twinWidth, twinHeight, p.ShownWidth(), Video::kHeight, port::DisplayShape(), port::DisplayScaling());
                p.WindowedStep();
                port::Zoomed zoomed;
                const native::Frame *gpuFrame = p.machine->GpuFrame();
                bool shown = false;
                if (gpuFrame) {
                    const bool isZoomed = p.WindowedOverlay(twinOverlay, zoomed);
                    const port::NativeGpu::Overlay over = {twinOverlay.data(), p.ShownWidth(), Video::kHeight, isZoomed, p.frame};
                    // (CPS3RECOMP_TWIN_REPEAT=N: each frame shown N times, a program that draws far faster than the GPU: the
                    // GPU's queue measured, Presenter::Submit)
                    static const int repeat = std::max(1, getenv("CPS3RECOMP_TWIN_REPEAT") ? atoi(getenv("CPS3RECOMP_TWIN_REPEAT")) : 1);
                    for (int n = 0; n < repeat; n++) {
                        shown = twin.ShowNative(*gpuFrame, p.machine->GpuVideo(), p.machine->GpuText(), where, twinOverlay.empty() ? nullptr : &over,
                                                isZoomed ? &zoomed : nullptr);
                    }
                }
                twinNative += shown ? 1 : 0;
                if (p.frame % p.opt.presentEvery == 0) {
                    char path[512];
                    snprintf(path, sizeof(path), "%s%06llu", p.opt.presentPrefix.c_str(), static_cast<unsigned long long>(p.frame));
                    std::vector<uint32_t> cpuShown;
                    port::Zoomed cpuZoomed;
                    const bool cpuIsZoomed = p.WindowedPicture(cpuShown, cpuZoomed);
                    if (shown && twin.ReadOffscreen(twinGpu)) {
                        twin.Show(cpuShown.data(), p.ShownWidth(), Video::kHeight, where, cpuIsZoomed ? &cpuZoomed : nullptr);
                        if (twin.ReadOffscreen(twinCpu)) {
                            twinFrames++;
                            int most = 0;
                            uint64_t pixels = 0;
                            for (size_t i = 0; i < twinGpu.size(); i++) {
                                if (twinGpu[i] != twinCpu[i]) {
                                    pixels++;
                                    for (int shift = 0; shift < 24; shift += 8) {
                                        most = std::max(most, std::abs(static_cast<int>((twinGpu[i] >> shift) & 0xFF) - static_cast<int>((twinCpu[i] >> shift) & 0xFF)));
                                    }
                                }
                            }
                            twinPixels += pixels;
                            twinMost = std::max(twinMost, most);
                            if (pixels) {
                                twinDifferent++;
                                fprintf(stderr, "present compare, frame %llu: %llu pixels different, by at most %d\n", static_cast<unsigned long long>(p.frame),
                                        static_cast<unsigned long long>(pixels), most);
                            }
                            // (CPS3RECOMP_PRESENT_COMPARE_SHOTS=different: only the frames that differ written; none: none)
                            static const char *shots = getenv("CPS3RECOMP_PRESENT_COMPARE_SHOTS");
                            const bool write = !shots || (std::string(shots) == "different" && pixels != 0);
                            if (write) {
                                WritePng((std::string(path) + ".png").c_str(), twinGpu.data(), twinWidth, twinHeight);
                                WritePng((std::string(path) + "-cpu.png").c_str(), twinCpu.data(), twinWidth, twinHeight);
                            }
                        }
                    }
                }
            } else if (p.opt.presentEvery) {
                // (the window's picture made every frame, as the window would, so that the zoom eases as it does there)
                std::vector<uint32_t> shown;
                port::Zoomed zoomed;
                const bool isZoomed = p.Windowed(shown, zoomed);
                if (p.frame % p.opt.presentEvery == 0) {
                    char path[512];
                    snprintf(path, sizeof(path), "%s%06llu.png", p.opt.presentPrefix.c_str(), static_cast<unsigned long long>(p.frame));
                    present(path, shown, isZoomed ? &zoomed : nullptr);
                }
            }
            if (!p.opt.audioDump.empty()) {
                sound.insert(sound.end(), p.machine->audio.begin(), p.machine->audio.end());
            }
            bool musicFresh = false;
            if ((!p.opt.soundtrackDump.empty() || p.recorder.Recording()) && p.soundtrackOn) {
                p.soundtrack.Make(p.machine->soundtrack.state, !FastForward(), musicMade);
                musicFresh = true;
            }
            if (p.recorder.Recording()) {
                const std::vector<int16_t> &made = p.machine->audio;
                p.VideoFrame(made.data(), made.size() / 2, musicFresh ? musicMade.data() : nullptr, musicFresh ? musicMade.size() / 2 : 0,
                             p.soundtrack.Rate());
            }
            if (!p.opt.soundtrackDump.empty() && p.soundtrackOn) {
                // (silence where nothing plays, so that the file's time is the game's; at the first song's rate)
                musicRate = musicRate ? musicRate : (musicMade.empty() ? 0 : p.soundtrack.Rate());
                const size_t due = musicRate ? static_cast<size_t>(p.frame * (musicRate / Machine::kFramesPerSecond)) * 2 : 0;
                if (music.size() + musicMade.size() < due) {
                    music.resize(due - musicMade.size());
                }
                music.insert(music.end(), musicMade.begin(), musicMade.end());
            }
            p.machine->audio.clear();
        }
        if (compare) {
            fprintf(stderr, "cps3recomp: present compare: %llu frames shown by the GPU, %llu compared with the CPU's, %llu different (%llu pixels, by at most %d)\n",
                    static_cast<unsigned long long>(twinNative), static_cast<unsigned long long>(twinFrames), static_cast<unsigned long long>(twinDifferent),
                    static_cast<unsigned long long>(twinPixels), twinMost);
            twin.Close();
        }
        if (!p.opt.presentTest.empty()) {
            // (the picture the run ended on, through the GPU path and read back: what a window would show)
            std::vector<uint32_t> shown;
            port::Zoomed zoomed;
            const bool isZoomed = p.Windowed(shown, zoomed);
            if (!present(p.opt.presentTest, shown, isZoomed ? &zoomed : nullptr)) {
                result = 1;
            }
        }
        if (!p.opt.soundtrackDump.empty() && musicRate) {
            if (FILE *f = fopen(p.opt.soundtrackDump.c_str(), "wb")) {
                const uint32_t bytes = static_cast<uint32_t>(music.size() * 4), rate = static_cast<uint32_t>(musicRate);
                const uint32_t header[11] = {0x46464952, 36 + bytes, 0x45564157, 0x20746D66, 16,      0x00020003,
                                             rate,       rate * 8,   0x00200008, 0x61746164, bytes};
                fwrite(header, 4, 11, f);
                fwrite(music.data(), 4, music.size(), f);
                fclose(f);
            }
        }
        if (!p.opt.audioDump.empty()) {
            if (FILE *f = fopen(p.opt.audioDump.c_str(), "wb")) {
                const uint32_t bytes = static_cast<uint32_t>(sound.size() * 2), rate = static_cast<uint32_t>(Machine::kSampleRate);
                const uint32_t header[11] = {0x46464952, 36 + bytes, 0x45564157, 0x20746D66, 16,      0x00020001,
                                             rate,       rate * 4,   0x00100004, 0x61746164, bytes};
                fwrite(header, 4, 11, f);
                fwrite(sound.data(), 2, sound.size(), f);
                fclose(f);
            }
        }
    } else {
        result = port::RunWindowed(p);
    }
    while (p.instant.making) { // (a replay being made, finished: Port::ReplayMake)
        p.ReplayMake(1000);
    }
    p.StopVideo();
    if (p.opt.stats) {
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
        fprintf(stderr, "%llu frames in %.2f s: %.0f a second (cpu: %s)\n", static_cast<unsigned long long>(p.frame), seconds,
                p.frame / seconds, p.opt.cpu.c_str());
        if (p.tick != p.frame) { // (slowed, sped up or stopped: the screen's pictures, which were not the game's frames)
            fprintf(stderr, "in %llu ticks of the screen\n", static_cast<unsigned long long>(p.tick));
        }
    }
    if (p.artScan) {
        p.artScan->Finish();
        printf("art scan: %zu candidates in %s\n", p.artScan->Count(), p.opt.artScanOut.c_str());
    }
    if (!p.opt.sideArtOut.empty()) {
        cps3recomp::EndNativeGpu();
        return EndSideArt(p);
    }
    cps3recomp::EndNativeGpu();
    p.Finish();
    if (!cps3recomp::Finish()) {
        return 4;
    }
    if (p.net && !p.net->ended.empty()) {
        // (why the match ended, if it did before the player left it)
        if (p.net->failed) {
            SayFailed(p.opt, p.net->ended);
            return 5;
        }
        fprintf(stderr, "online: %s\n", p.net->ended.c_str());
        // (a finished set closes quietly: the launcher that started the game is still there, waiting for it)
        if (!p.opt.headless && !p.net->SetFinished()) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, GAME_NAME, p.net->ended.c_str(), nullptr);
        }
    }
    return ProgramEnded() >= 0 ? ProgramEnded() : result;
}
