// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy
//
// The fighting modes of the Alternative modes page, as cps2recomp's fight/battle.h has them: each a match set up
// (who fights, where, which side the game itself plays), watched, and followed by the next, made ready on a spare
// machine (runtime/spare.h) while the last one's knock-out plays, and put in its place, with no screens between.
//
//   Survival        the player against one opponent after another, with the health left from the fight before
//                   (and a tenth back); over at the first knock-down, with the count of opponents beaten.
//   Endless battle  two fighters the game plays, with no panel and no clock; the one knocked down is replaced. A
//                   person takes a fighter over by touching the controls, and gives it back by leaving them alone.
//   Ring out        the player against one opponent after another, with no health: a stage's ends are open to a
//                   fighter knocked back, and whoever goes over one is thrown out and loses; the next opponent
//                   comes on (the opponents rung out are the score). Over when the player is rung out.
//   Team battle     two teams of two or three, chosen on the menu: one fighter of each side at a time, the one
//                   knocked down out and the next of that side in, with full health; the winner stays on with
//                   the health it has left. Over when a side has nobody left. Side 2 is a person or the game.
//
// How (3rd Strike's facts, sfiii3.h): a mode starts with the board reset and taken to character select for two players
// (as a training session is: fight/session.h); the machine there is kept, and every later match is a spare begun from
// it: each side's character written through the choice (kChosen), the stage (kStage), the buttons pressed now and then
// until its round is fought; the computer plays a side by its record's byte 3. A round decided (a side's rounds won
// going up, kRoundsWon) is the match's end: the next is made then, and takes the machine's place a moment later.
#include "fight.h"
#include "fight_core.h"
#include "game.h"
#include "lift.h"
#include "program.h"
#include "session.h"
#include "sfiii3.h"
#include "recomp.h"
#include "spare.h"
#include "state.h"
#include "system.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <map>
#include <vector>

namespace cps3recomp {

// (stages.cpp: 3rd Strike's own stages drawn behind the fighters from the stage board)
void StageBehind(int stage);
void StageBehindGuest(int choice);
std::vector<const char *> GuestStageNames();
void StageForMode(int choice);
void StageBehindCamera(int x);
int StageBehindFollow();
bool StageBehindEnds(int &left, int &right);
bool StageBehindShown();
void StageBehindNext(int stage);
bool StageBehindNextReady();
void StageBehindSwitch(Machine &machine);
void StageBehindOnlyMusic(bool on);
void StageBehindNextBeside(Machine &machine, int stage);
void StageBehindNextCamera(int x);
bool StageBehindNextEnds(int &left, int &right);
void StageBehindSlide(Machine &machine, int columns, int gain);
void StageBehindSlideSwitch(Machine &machine);
void StageBehindNoSecond(Machine &machine);
bool StageBehindNextBesideReady();
void StageBehindBlend(Machine &machine, int part);

namespace {
    constexpr const char *kTeamPage = "Tag team battle";
    constexpr float kLabelY = 0.20f, kTeamLinesY = 0.235f; // (under the bars and names: who is on, and the others of the side)
    const char *const kCharacters[] = {"Gill", "Alex", "Ryu", "Yun", "Dudley", "Necro", "Hugo", "Ibuki", "Elena", "Oro", "Yang",
                                       "Ken", "Sean", "Urien", "Akuma", "Akuma (red)", "Chun-Li", "Makoto", "Q", "Twelve", "Remy"};
    constexpr int kCharacterCount = static_cast<int>(std::size(kCharacters));
    constexpr int kMost = 3;              // fighters a team
    constexpr uint32_t kTakenFor = 600;   // frames a person keeps an endless battle's fighter after letting go
    constexpr int kSpareFramesAFrame = 6; // the next match's machine, run so many frames a frame on its way
    constexpr uint32_t kShownFor = 240;   // frames of the knock-out (and the end's line) before the next is put on
    constexpr int kShuffleMinutes[] = {1, 2, 3, 5, 10}; // (endless, shuffled) minutes on a stage before it fades into another
    constexpr int kFadeFor = 75;                        //   frames of fading out (and as many in: scrolling, Fade)
    constexpr int kBlend = 150;                         // (endless, shuffled) frames one stage takes to fade into the next
    constexpr int kScrollSpeeds[] = {64, 128, 256};     // (endless, scrolling) 256ths of a pixel a frame
    constexpr int32_t kViewerStick = 384;               // (the stage viewer) ... with the stick held
    enum { kStageScroll, kStageShuffle };               // (endless_stage's first two choices; then the stages)
    enum { kTuneOwn, kTuneNone };                       // (viewer_music's: the stage's own, or none)
    // The stage viewer's stages after Infinite: 3rd Strike's by their stage numbers (as its characters are numbered),
    // then New Generation's and 2nd Impact's (stages.cpp's choices, GuestStageNames, from 1). Q has no stage of his own:
    // the game meets him on the stage of the fight before (0x02016D81, kept from the stage byte at 0x0609AEE8), and
    // its stage number 18 builds Dudley's stage (the stage's head's routine word, +0x4A, 4; the same picture). Until
    // 2026-11-08 the viewer's list was the characters' (Q's among them: Dudley's stage shown, the play-test's "Qs stage
    // is dudleys"), and had none of the guest stages
    constexpr uint8_t kQ = 18;
    constexpr uint8_t kViewerOwn[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 19, 20};
    constexpr int kViewerOwnCount = static_cast<int>(std::size(kViewerOwn));
    // The computer's level in the one-player game goes by its play time (Control_Time, a word of seconds: fight_round.cpp,
    // computer_entry.cpp), which a person's win puts 40 seconds on (Update_Level_Control, fight_match.cpp) as far as its
    // limit (Limit_Time)
    constexpr uint32_t kPlayTime = 0x02011372, kMostPlayTime = 0x02016AD4;
    constexpr int kPlayTimeAWin = 40;
    constexpr uint32_t kKnockedFor = 50;  // (ring out) frames after a hit that a fighter counts as knocked about
    // The ring out (cps2recomp's fight/battle.cpp and Alpha 2's player.cpp: the same numbers)
    constexpr int kFallFor = 56;          // frames the one out is seen flung out and falling
    constexpr int32_t kFlungAcross = 192, kFlungUp = 1536, kPull = 104; // (256ths of a pixel a frame: away, up; taken off up)
    constexpr int kGoneBelow = 400;       // how far under the floor one falling stops
    constexpr int kDropJump = 8;          // the frame of the way down at which the winner jumps off the old stage
    constexpr int kJumpTaken = 80;        // ... and the frames after it by which a jump is over
    constexpr int kDropInside = 48;       // the winner is kept at least this far inside the picture's edges
    constexpr int kDropFollow = 4;        // the camera goes a quarter of the way to where it follows the winner a frame
    constexpr int kDropMost = 400;        // frames after which the way down is over, landed or not
    constexpr int kHalfWidth = 24;        // about half a fighter's width
    constexpr int32_t kDropPull = 128;    // (the winner seen falling: 256ths of a pixel a frame taken on each frame, as its jump's)
    // The winner's objects (player 1's: their palettes 0x08-0x0F, as the model viewer tells them)
    bool WinnerObject(const machine::Machine &board, uint32_t object) {
        const uint32_t *list = board.SpriteList();
        const uint32_t palette = list[object * 4] & 0x1FF;
        return (list[object * 4 + 2] & 3) != 0 && palette >= 0x08 && palette <= 0x0F;
    }

    enum Mode : uint8_t { kNone, kSurvival, kEndless, kTeam, kRingOut };

    struct State {
        Mode mode = kNone;
        bool started = false;       // the first match is on (the one the boot led to)
        uint32_t frames = 0, random = 0x2545F491u;
        uint8_t want[2] = {};       // the characters of the next match (the first's: what the choice took)
        uint8_t wantArt[2] = {0xFF, 0xFF}; // ... and their super arts (0-2; 0xFF: as the character select's cursor has it)
        uint8_t health[2] = {};     // health carried into the next match (0: full)
        uint8_t wins[2] = {};       // rounds won at the last frame (a round decided: one goes up)
        bool decided = false;       // the match on is decided: the next being made
        uint32_t decidedAt = 0;
        uint32_t touched[2] = {};   // (endless) when a person last worked each side
        uint8_t stage = 0;          // the stage behind (endless, shuffled or scrolling)
        uint8_t nextStage = 0;      // ... the one to come
        uint32_t onStageFor = 0;    // frames fought on it
        // (the stage viewer: an endless battle unseen, only the stage behind it drawn) its camera's middle in 256ths of
        // a pixel, which way it goes by itself, Infinite (every stage in turn), and the menu's stage it was started for
        bool viewer = false;
        int32_t camera = 0;
        int8_t direction = 1;
        bool infinite = false;
        int8_t viewed = -1;
        int8_t guest = 0;           // (the viewer on another game's stage: stages.cpp's choice, from 1; 0 3rd Strike's)
        uint8_t tune = 0;           // (the viewer's music: kTuneOwn or kTuneNone)
        int fade = 0;               // the fade between two stages: 0 none, 1-kFadeFor out, then in
        int32_t scroll = 0;         // (scrolling) the camera's middle, in 256ths of a pixel
        bool scrolled = false;      // ... across to its right end
        int32_t slide = 0;          // ... and the next stage come in from the right since (256ths of a pixel; continuous)
        int blend = 0;              // (shuffled) frames of the next stage fading in (of kBlend)
        // team
        uint8_t member[2][kMost] = {};
        uint8_t memberArt[2][kMost] = {}; // (each one's super art, 0-2: the team rows' "super art")
        bool online = false;        // (started by an online match's event, the same on both machines: StartOnline)
        uint8_t size = 2;
        uint8_t next[2] = {};
        // survival, team: over
        bool over = false;
        int8_t winner = -1;
        uint32_t overAt = 0;
        uint16_t won = 0; // (survival, ring out) opponents beaten
        // (survival) the player's super art gauge carried into the next match (its full bars and the next one's fill), put
        // back the frame after the match is on (as a tag's is: PanelFrame); and that frame (0: none to put back)
        uint8_t meterCount = 0, meterFill = 0;
        uint32_t meterAt = 0;
        // (ring out) the computer's play time (the one-player game's Control_Time, by which its level goes) for the next
        // match, as the next opponent comes on: as the arcade's, 40 seconds more for each opponent beaten, and the
        // seconds fought (the next match's machine, made from character select, had only those)
        uint16_t playTime = 0;
        // (ring out) the hits each side has taken at the last frame, the frame it was last hit, rung out this match
        uint16_t hits[2] = {};
        uint32_t hitAt[2] = {};
        bool out[2] = {};
        int drop = 0;           // (ring out) frames into the way down (0: none)
        int8_t jumper = -1;     // (ring out) the winner, who jumps off the old stage and comes down onto the next
        // (ring out, as the CPS-2 ports have it: 0 fighting; 1 the one out flung over the end, falling; 2 the way down, the
        // winner jumping off and handed to the next match at the top of its jump, the camera following it down)
        // (survival, ring out: the player's colours and super art as chosen at character select, every later match's too;
        // 0xFF: not yet known)
        uint8_t colour = 0xFF, art = 0xFF;
        uint8_t ring = 0;
        int8_t outWho = -1, outSide = 0;
        int32_t fx = 0, fy = 0, vx = 0, vy = 0; // (the one out: where, and its speeds, in 256ths of a pixel)
        uint16_t since = 0;
        int8_t dropStage = -1;               // (the next match's stage)
        bool handed = false;                 // (the winner is in the next match)
        int16_t apexX = 0, ringY = 0, handedY = 0, cameraY = 0;
        int32_t raise = 0;                   // (how far above the next stage the camera is held, 256ths of a pixel)
        // (ring out: the computer's coach, cps2recomp's: its plan, for how long and at most, which way a throw sends,
        // in the air on the way, frames to its next look; and how long each fighter has been free, or knocked about)
        uint8_t plan = 0;
        int16_t planFor = 0, planMost = 0, think = 0;
        int8_t planWay = 1;
        bool planAir = false;
        uint16_t ringFree[2] = {}, ringBusy[2] = {};
        int16_t jumpX = 0;      // ... where in the picture it was as it went (columns from the picture's middle)
        // (team battle, the tag style) each fighter's health while it rests (0: down), the stage fought on, when each side
        // may tag again, the characters each side's tag spare was made for, and the computer's last look
        bool tagStyle = false;
        bool preparing = false;     // (the tag style: the tags' fights being made before the first fight: PrepareTags)
        uint8_t kept[2][kMost] = {};
        uint8_t stageNow = 0;
        uint32_t tagCool[2] = {};
        uint32_t taggedAt = 0;      // (the frame of the last tag)
        uint16_t rest = 0;
        bool startWas[4] = {};
        // (the tag's movements: the one on jumps back and off the picture, the next jumps in from that end)
        uint8_t move[2] = {};       // 0 none, 1 leaving, 2 coming, 3 knocked out (lying, the next to come in)
        uint16_t moveFor[2] = {};
        int8_t from[2] = {};        // the end it left by (-1 the left)
        bool jumped[2] = {};
        uint16_t hitsAt[2] = {};    // (hits taken as it began to leave: hit on the way, the tag is off)
        int8_t panelFor = -1;       // (a tag's side, its panel to put back the next frame: PanelFrame)
        uint8_t scores[0x20] = {};
        uint8_t gauge[0x2C] = {};
        uint8_t teamCount = 0, teamFill = 0; // (the tagging side's gauge: bars, and the fill of the next)
        uint16_t landedAt[2] = {};
        uint16_t freeFor[2] = {};   // (the computer's tags) frames each fighter has been free to act
        uint16_t busyFor[2] = {};   // ... and not free (reeling, knocked down, in a move)  // (knocked out) the frame of the move it landed (0: not yet)
        bool attacked[2] = {};      // (coming) its jump attack made
        int16_t lastY[2] = {};      // (coming) its height at the last frame
    } b;
    // (the online tag team battle's rounds: each a whole fight of the teams, everybody back in it, as many to win as
    // the board has between two people. Saved after the rest, from state version 9 on)
    struct TeamRounds {
        uint8_t won[2] = {};
        bool next = false;          // the round is over and the match not: the next being made on g_next
        uint8_t meterCount[2] = {}, meterFill[2] = {}; // (the tag style: the teams' gauges, kept as the board keeps them)
        uint32_t meterAt = 0;       // ... to put back the frame after this one (0: none)
        uint32_t shownFrom = 0;     // the frame its round began (its name shown for a while; 0: the first)
    } g_rounds;
    static_assert(std::is_trivially_copyable_v<TeamRounds>);
    constexpr uint32_t kRoundNameFor = 120; // frames a round's name is shown
    // (the tag style) the fights a tag can put on, made ready: one for each pair of characters the teams can have on at
    // once (side 1's, side 2's), on the stage fought on, its round on. Made before the first fight is shown, unseen
    // (PrepareTags), so that no frame of the fight has a spare's work in it: made while the fight went on, both sides'
    // next fights at three frames a frame each, frames took 6-20 ms of it at the round's start and after every tag.
    // Kept by the pair, not in the mode's save states (what is missing is made again, as it is needed: MakeTagSpares)
    struct Pair {
        uint8_t one = 0, two = 0, stage = 0xFF;
        uint8_t oneArt = 0xFF, twoArt = 0xFF; // (their super arts: State::wantArt)
        Spare spare;
    };
    std::vector<Pair> g_pairs;
    constexpr int kPrepareFrames = 120; // (the pairs' fights' frames a frame while they are made, unseen)
    std::vector<uint8_t> g_atChoice; // the machine at character select, both players in: where each match begins
    Spare g_next;

    uint32_t Next() {
        b.random ^= b.random << 13;
        b.random ^= b.random >> 17;
        b.random ^= b.random << 5;
        return b.random;
    }
    uint8_t RandomCharacter() {
        return static_cast<uint8_t>(Next() % kCharacterCount);
    }
    bool Locked() {
        return Ram8(sfiii3::kLocked[0]) == 0xFF || Ram8(sfiii3::kLocked[1]) == 0xFF;
    }
    bool Fought() {
        return Locked() && Ram8(sfiii3::kMatchState) == 2;
    }
    // (the tag team's people: co-op, players 1 and 2 are side 1's fighters in turn; 2 vs 2, players 1 and 3 side 1's and
    // 2 and 4 side 2's. Which of the port's controllers plays a side's fighter on now; -1: the usual one)
    int PeopleStyle() {
        return b.mode == kTeam && b.tagStyle ? FeatureValue("tag_team") : 0;
    }
    int PadOf(int side, int member) {
        switch (PeopleStyle()) {
        case 1: return side == 0 ? member % 2 : -1;
        case 2: return side == 0 ? (member % 2 ? 2 : 0) : (member % 2 ? 3 : 1);
        default: return -1;
        }
    }
    bool Person(int p) {
        if (b.mode == kTeam && PeopleStyle() == 1) {
            return p == 0; // (co-op: side 2 the computer's)
        }
        if (b.mode == kTeam && PeopleStyle() == 2) {
            return true;
        }
        switch (b.mode) {
        case kEndless: return b.touched[p] && b.frames - b.touched[p] < kTakenFor;
        case kSurvival:
        case kRingOut: return p == 0;
        case kTeam: return p == 0 || FeatureValue("team_opponent") == 1;
        default: return true;
        }
    }
    int Choice(const char *name) {
        const int value = FeatureValue(name);
        return value > 0 ? value - 1 : -1;
    }
    // The stage of the next match: endless's one stage, or (shuffled, scrolling: a stage drawn behind) the game's
    int StageWanted() {
        if (b.mode == kTeam) {
            const int chosen = FeatureValue("team_stage"); // (0: random, the game's own choice each match; past 3rd Strike's
            return chosen > 0 && chosen <= kCharacterCount ? chosen - 1 : -1; // own, another game's: GuestWanted)
        }
        if (b.mode != kEndless) {
            return -1;
        }
        if (b.viewer) {
            // (the unseen fight's: the one shown)
            return b.infinite ? 0 : b.stage;
        }
        const int choice = FeatureValue("endless_stage");
        return choice <= kStageShuffle || choice - 2 >= kCharacterCount ? -1 : choice - 2;
    }
    // ... and another game's stage (the Stage rows' choices after 3rd Strike's: GuestStageNames' from 1), drawn in place
    // of 3rd Strike's as a training session's is (stages.cpp, StageForMode); 0 none
    int GuestWanted() {
        int choice = 0;
        if (b.mode == kTeam) {
            choice = FeatureValue("team_stage") - kCharacterCount;
        } else if (b.mode == kEndless && !b.viewer) {
            choice = FeatureValue("endless_stage") - 2 - kCharacterCount + 1;
        }
        return choice > 0 && choice <= static_cast<int>(GuestStageNames().size()) ? choice : 0;
    }
    bool Behind() {
        return b.mode == kEndless && (b.viewer || FeatureValue("endless_stage") <= kStageShuffle);
    }
    bool Scrolling() { // (the stages going by, one after another)
        return b.viewer ? b.infinite : FeatureValue("endless_stage") == kStageScroll;
    }
    uint8_t AnotherStage(uint8_t not1) {
        uint8_t stage = not1;
        for (int n = 0; n < 8 && (stage == not1 || stage == kQ); n++) { // (Q's number: Dudley's stage)
            stage = static_cast<uint8_t>(Next() % kCharacterCount);
        }
        return stage;
    }

    // A machine on its way through character select to its round, as the mode wants it: true once its round is fought
    bool ToRound(Machine &m, uint32_t frames, bool choosePlayerOne) {
        SetRam8(sfiii3::kCredits, std::max<uint8_t>(Ram8(sfiii3::kCredits), 2));
        const bool press = frames % 16 < 3;
        if (StageWanted() >= 0) {
            SetRam8(sfiii3::kStage, static_cast<uint8_t>(StageWanted()));
        }
        if (b.mode == kTeam && b.tagStyle) {
            SetRam8(sfiii3::kStage, b.stageNow); // (a tag's fight: on the stage fought on)
        }
        for (int p = 0; p < 2; p++) {
            const uint8_t state = Ram8(sfiii3::kSelectState[p]);
            if (state == 0) {
                m.players[p] = press ? kStart : 0;
            } else if (!Locked() && state >= 2 && (p == 1 || choosePlayerOne)) {
                SetRam8(sfiii3::kChosen[p], b.want[p]);
                m.players[p] = state < 5 && press ? kPunch1 : 0;
                // (a team's fighter's super art as its row has it: the cursor moved down to it, as survival's below)
                if (b.mode == kTeam && b.wantArt[p] < 3 && state == 4 && Ram8(sfiii3::kSelectArt[p]) != b.wantArt[p]) {
                    m.players[p] = press ? kDown : 0;
                }
                if (p == 0 && b.colour != 0xFF && (b.mode == kSurvival || b.mode == kRingOut)) {
                    // (the player's character as it chose it: its super art (the cursor moved down to it), its colours)
                    if (state == 4 && Ram8(sfiii3::kSelectArt[0]) != b.art) {
                        m.players[0] = press ? kDown : 0;
                    }
                    if (state >= 4) {
                        SetRam8(sfiii3::kSelectColour[0], b.colour);
                    }
                }
            }
        }
        if (!Locked()) {
            // (the versus screen and the rest: a press now and then)
            if (!m.players[0] && choosePlayerOne) {
                m.players[0] = press ? kPunch1 : 0;
            }
            if (!m.players[1]) {
                m.players[1] = press ? kPunch1 : 0;
            }
        }
        return Fought();
    }

    // The modes' dice's seed: the time (the machine's own frame count is no use: the board is reset as a mode starts, so
    // it was 0 every time, and Random chose the same characters every time). SFIII3_BATTLE_SEED gives one (the checks)
    uint32_t Seed(uint64_t frame) {
        if (const char *given = getenv("SFIII3_BATTLE_SEED")) {
            return static_cast<uint32_t>(strtoul(given, nullptr, 0)) | 1u;
        }
        const uint64_t now = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()) ^
                             static_cast<uint64_t>(std::chrono::system_clock::now().time_since_epoch().count());
        uint64_t mixed = (now ^ (frame << 32) ^ session::Starts()) * 0x9E3779B97F4A7C15ull;
        mixed ^= mixed >> 29;
        return static_cast<uint32_t>(mixed ^ (mixed >> 32)) | 1u;
    }
    uint32_t g_onlineSeed = 0; // (StartOnline's: both machines' dice the same, for the Begin it makes)
    void Begin(Machine &machine, Mode mode) {
        const uint64_t frame = machine.frame; // (before the reset)
        session::StartSession(machine); // (the board reset, the way to character select for two players)
        SetFeature("training_mode", false);
        b = {};
        g_rounds = {};
        b.mode = mode;
        b.random = g_onlineSeed ? g_onlineSeed : Seed(frame);
        b.online = g_onlineSeed != 0;
        g_onlineSeed = 0;
        g_atChoice.clear();
        g_next.Clear();
        g_pairs.clear();
        StageBehind(-1);
    }
    // The stage viewer: an endless battle of the game's fighters, unseen, with the chosen stage behind it on the stage
    // board, the only thing drawn; its camera taken across with the stick or by itself
    void StartViewer(Machine &machine) {
        Begin(machine, kEndless);
        b.viewer = true;
        b.viewed = static_cast<int8_t>(FeatureValue("viewer_stage"));
        const int guests = static_cast<int>(GuestStageNames().size());
        b.infinite = b.viewed <= 0 || b.viewed > kViewerOwnCount + guests; // (Infinite the first choice, then the stages)
        b.guest = !b.infinite && b.viewed > kViewerOwnCount ? static_cast<int8_t>(b.viewed - kViewerOwnCount) : 0;
        b.stage = b.infinite || b.guest ? 0 : kViewerOwn[b.viewed - 1];
        b.nextStage = b.stage;
        b.tune = FeatureValue("viewer_music") == kTuneNone ? kTuneNone : kTuneOwn; // (taken as the viewer starts; a tune of the old list: its own)
        if (b.guest) {
            StageBehindGuest(b.guest); // (its own music, as in a fight on it)
        } else {
            StageBehind(b.stage);
        }
        b.want[0] = RandomCharacter();
        b.want[1] = RandomCharacter();
    }
    void StartSurvival(Machine &machine) {
        Begin(machine, kSurvival);
        b.want[1] = RandomCharacter();
    }
    void StartRingOut(Machine &machine) {
        Begin(machine, kRingOut);
        b.want[1] = RandomCharacter();
    }
    void StartEndless(Machine &machine) {
        Begin(machine, kEndless);
        b.stage = Scrolling() ? 0 : static_cast<uint8_t>(Next() % kCharacterCount);
        if (const char *given = getenv("SFIII3_BATTLE_STAGE")) {
            b.stage = static_cast<uint8_t>(std::clamp(atoi(given), 0, kCharacterCount - 1)); // (the checks: the stage behind chosen)
        }
        b.nextStage = b.stage; // (none to come yet)
        if (Behind()) {
            StageBehind(b.stage);
        }
        for (int p = 0; p < 2; p++) {
            const int chosen = Choice(p == 0 ? "endless_one" : "endless_two");
            b.want[p] = chosen >= 0 ? static_cast<uint8_t>(chosen) : RandomCharacter();
        }
    }
    void LogTeams();
    bool g_rematch = false; // (RematchOnline's StartTeam: its teams put in after, and logged then)
    void StartTeam(Machine &machine) {
        Begin(machine, kTeam);
        b.size = static_cast<uint8_t>(FeatureValue("team_size") == 1 ? 3 : 2);
        static const char *const kNames[2][kMost] = {{"team_1_1", "team_1_2", "team_1_3"}, {"team_2_1", "team_2_2", "team_2_3"}};
        for (int side = 0; side < 2; side++) {
            for (int n = 0; n < kMost; n++) {
                b.memberArt[side][n] = static_cast<uint8_t>(std::clamp(FeatureValue((std::string(kNames[side][n]) + "_art").c_str()), 0, 2));
                const int chosen = Choice(kNames[side][n]);
                if (chosen >= 0) {
                    b.member[side][n] = static_cast<uint8_t>(chosen);
                    continue;
                }
                // (someone at random: not one already on this side; one chosen twice by name is the player's choice)
                uint8_t pick;
                bool taken;
                do {
                    pick = RandomCharacter();
                    taken = false;
                    for (int k = 0; k < n; k++) taken = taken || b.member[side][k] == pick;
                } while (taken);
                b.member[side][n] = pick;
            }
            b.want[side] = b.member[side][0];
            b.wantArt[side] = b.memberArt[side][0];
            for (int n = 0; n < kMost; n++) {
                b.kept[side][n] = n < b.size ? sfiii3::kFullLife : 0;
            }
        }
        b.tagStyle = FeatureValue("team_style") == 0; // (the tag style first: what a team battle is unless chosen)
        if (b.tagStyle) {
            // (the stage of every fight, the first's too, known now: the tags' fights are made on it before the first)
            const int chosen = FeatureValue("team_stage");
            b.stageNow = static_cast<uint8_t>(chosen > 0 && chosen <= kCharacterCount ? chosen - 1 : Next() % kCharacterCount);
            b.preparing = !getenv("SFIII3_TAG_NO_PREPARE"); // (debugging aid: the fights made only as they are needed)
        }
        if (!g_rematch) {
            LogTeams();
        }
    }
    // Online, a tag team battle's match won (its rounds: TeamWins): the next one at once, the same teams on both machines
    // (their fighters, super arts, size and style as the last one had them), as the next game of the set; new dice from
    // the last ones, so both machines make the same. (The board was started again before, which lost the mode: the players were back at
    // character select with no tag team battle, from a round's end as they saw it.) "Pick characters again" or the
    // host's menu leaves it.
    void RematchOnline(Machine &machine) {
        const State last = b;
        g_onlineSeed = Next() | 1;
        g_rematch = true;
        StartTeam(machine);
        g_rematch = false;
        b.size = last.size;
        b.tagStyle = last.tagStyle;
        b.preparing = last.preparing;
        for (int side = 0; side < 2; side++) {
            for (int n = 0; n < kMost; n++) {
                b.member[side][n] = last.member[side][n];
                b.memberArt[side][n] = last.memberArt[side][n];
                b.kept[side][n] = n < b.size ? sfiii3::kFullLife : 0;
            }
            b.want[side] = b.member[side][0];
            b.wantArt[side] = b.memberArt[side][0];
        }
        if (getenv("SFIII3_BATTLE_LOG")) { // (debugging aid)
            fprintf(stderr, "battle: online, the next tag team battle at machine frame %llu\n", static_cast<unsigned long long>(machine.frame));
        }
        LogTeams();
    }
    void LogTeams() {
        if (getenv("SFIII3_BATTLE_LOG")) { // (debugging aid; checkmodes.sh reads it)
            fprintf(stderr, "battle: teams of %d: %s, %s, %s against %s, %s, %s\n", b.size, kCharacters[b.member[0][0]], kCharacters[b.member[0][1]],
                    kCharacters[b.member[0][2]], kCharacters[b.member[1][0]], kCharacters[b.member[1][1]], kCharacters[b.member[1][2]]);
        }
    }

    // (the tag style) a side's next fighter still standing, after the one on (-1: none)
    int NextUp(int side) {
        for (int k = 1; k < b.size; k++) {
            const int n = (b.next[side] + k) % b.size;
            if (b.kept[side][n] > 0) {
                return n;
            }
        }
        return -1;
    }

    // Rounds to win a match between two people, as the board is set (Battle_Number's second byte: rounds to win, less one)
    int RoundsToWin() {
        constexpr uint32_t kRounds = 0x02016D7D;
        return std::clamp(Ram8(kRounds + 1) + 1, 1, 4);
    }
    // A team with nobody left: the battle is over; online that is a round, and unless it wins the match the next is made
    // on the spare from character select, both teams whole again and their first fighters on
    void TeamWins(int winner) {
        b.over = true;
        b.winner = static_cast<int8_t>(winner);
        b.overAt = b.frames;
        if (!b.online) {
            return;
        }
        g_rounds.won[winner]++;
        g_rounds.next = g_rounds.won[winner] < RoundsToWin();
        if (getenv("SFIII3_BATTLE_LOG")) { // (check_online_team.sh reads it)
            fprintf(stderr, "battle: online, team %d wins round %d: %d-%d of %d%s\n", winner + 1, g_rounds.won[0] + g_rounds.won[1],
                    g_rounds.won[0], g_rounds.won[1], RoundsToWin(), g_rounds.next ? "" : ", and the match");
        }
        if (!g_rounds.next) {
            return;
        }
        for (int side = 0; side < 2; side++) {
            g_rounds.meterCount[side] = Ram8(sfiii3::kMeterCount[side]);
            g_rounds.meterFill[side] = Ram8(sfiii3::kGauge[side]);
            for (int n = 0; n < kMost; n++) {
                b.kept[side][n] = n < b.size ? sfiii3::kFullLife : 0;
            }
            b.next[side] = 0;
            b.health[side] = 0;
            b.want[side] = b.member[side][0];
            b.wantArt[side] = b.memberArt[side][0];
        }
        g_next.Clear();
        g_next.state = g_atChoice;
    }

    void PlayTimeAfter();
    // The match on decided: who goes on, and the next match begun on the spare
    void Decided(int winner) {
        const int loser = 1 - winner;
        if (getenv("SFIII3_BATTLE_LOG")) { // (debugging aid)
            fprintf(stderr, "battle: frame %u, side %d wins (%u to %u), the next: %d %d\n", b.frames, winner + 1, Ram8(sfiii3::kRoundsWon[0]),
                    Ram8(sfiii3::kRoundsWon[1]), b.want[0], b.want[1]);
        }
        b.decided = true;
        b.decidedAt = b.frames;
        const uint8_t left = Ram8(sfiii3::kPlayer[winner] + sfiii3::kLife);
        b.health[winner] = left > 0 && left <= sfiii3::kFullLife ? left : 0;
        b.health[loser] = 0;
        b.want[winner] = static_cast<uint8_t>(Ram16(sfiii3::kPlayer[winner] + 0x3C0) % kCharacterCount);
        switch (b.mode) {
        case kEndless: {
            const int chosen = Choice(loser == 0 ? "endless_one" : "endless_two");
            b.want[loser] = chosen >= 0 ? static_cast<uint8_t>(chosen) : RandomCharacter();
            b.health[winner] = 0; // (both fresh: the next pair's fight)

            break;
        }
        case kTeam:
            if (b.tagStyle) {
                // (a time over: one round decides it, the team with more health in all the winner, as TimeOver gave the
                // game's time over)
                if (Ram8(sfiii3::kPlayer[loser] + sfiii3::kKnockedOut) == 0) {
                    TeamWins(winner);
                    return;
                }
                // (the one knocked out is down; the side's next standing comes on with the health it rested with)
                b.kept[loser][b.next[loser]] = 0;
                b.kept[winner][b.next[winner]] = b.health[winner] ? b.health[winner] : sfiii3::kFullLife;
                const int next = NextUp(loser);
                if (next < 0) {
                    TeamWins(winner);
                    return;
                }
                b.next[loser] = static_cast<uint8_t>(next);
                b.health[loser] = b.kept[loser][next];
                b.want[loser] = b.member[loser][next];
                b.wantArt[loser] = b.memberArt[loser][next];
                break;
            }
            if (++b.next[loser] >= b.size) {
                TeamWins(winner);
                return;
            }
            b.want[loser] = b.member[loser][b.next[loser]];
            b.wantArt[loser] = b.memberArt[loser][b.next[loser]];
            // (the winner stays on with what it has left and a little back, as survival gives: a tenth)
            b.health[winner] = static_cast<uint8_t>(std::min<int>(sfiii3::kFullLife, (b.health[winner] ? b.health[winner] : sfiii3::kFullLife) +
                                                                                       sfiii3::kFullLife / 10));
            break;
        case kRingOut:
            if (loser == 0) {
                b.over = true;
                b.winner = 1;
                b.overAt = b.frames;
                return;
            }
            b.jumper = static_cast<int8_t>(winner);
            b.won++;
            if (b.won > FeatureValue("ringout_best") && !RunningAhead()) {
                SetFeatureValue("ringout_best", std::min<int>(b.won, 99));
            }
            b.health[0] = 0;
            b.want[1] = RandomCharacter();
            // (the super art gauge kept into the next, as survival keeps it)
            b.meterCount = Ram8(sfiii3::kMeterCount[0]);
            b.meterFill = Ram8(sfiii3::kGauge[0]);
            break;
        case kSurvival:
            if (loser == 0) {
                b.over = true;
                b.winner = 1;
                b.overAt = b.frames;
                return;
            }
            b.won++;
            if (b.won > FeatureValue("survival_best") && !RunningAhead()) {
                SetFeatureValue("survival_best", std::min<int>(b.won, 99));
            }
            b.health[0] = static_cast<uint8_t>(std::min<int>(sfiii3::kFullLife, (b.health[0] ? b.health[0] : sfiii3::kFullLife) + sfiii3::kFullLife / 10));
            b.want[1] = RandomCharacter();
            // (and the super art gauge as it is, kept into the next: each match is begun from character select, where
            // it is empty)
            b.meterCount = Ram8(sfiii3::kMeterCount[0]);
            b.meterFill = Ram8(sfiii3::kGauge[0]);
            break;
        default: break;
        }
        g_next.Clear();
        g_next.state = g_atChoice;
    }

    // The machine as a match begins on it: the carried health, the computer's sides
    void MatchBegins() {
        for (int p = 0; p < 2; p++) {
            b.out[p] = false;
            b.hits[p] = Ram16(sfiii3::kPlayer[p] + sfiii3::kHitCount);
            b.hitAt[p] = 0;
            if (b.health[p] > 0 && b.health[p] < sfiii3::kFullLife) {
                SetRam8(sfiii3::kPlayer[p] + sfiii3::kLife, b.health[p]);
            }
            b.wins[p] = Ram8(sfiii3::kRoundsWon[p]);
        }
        b.stageNow = Ram8(sfiii3::kStage);
        if (b.mode == kSurvival && b.started && b.won > 0) {
            b.meterAt = b.frames; // (the gauge put back the next frame: MeterFrame)
        }
        if (b.mode == kRingOut) {
            // (the next match made ready while this one is fought: the player's character against someone new, on another
            // stage)
            b.ring = 0;
            b.outWho = -1;
            b.handed = false;
            b.want[1] = RandomCharacter();
            b.dropStage = static_cast<int8_t>(AnotherStage(b.stageNow));
            g_next.Clear();
            g_next.state = g_atChoice;
        }
    }

    // (ring out) The play time for the next match, an opponent rung out, as it comes on: what it is now and a win's (the
    // arcade's Update_Level_Control), no more than its limit
    void PlayTimeAfter() {
        const int most = static_cast<int16_t>(Ram16(kMostPlayTime));
        const int now = static_cast<int16_t>(Ram16(kPlayTime)) + kPlayTimeAWin;
        b.playTime = static_cast<uint16_t>(std::max(0, most > 0 ? std::min(now, most) : now));
        if (getenv("SFIII3_BATTLE_LOG")) { // (checkmodes.sh reads it)
            fprintf(stderr, "battle: frame %u, ring outs %u: the computer's play time %d next (now %d, at most %d)\n", b.frames, b.won,
                    b.playTime, static_cast<int16_t>(Ram16(kPlayTime)), most);
        }
    }
    // The online team battle's next round on, in the machine of the last one's end
    void NextRound(Machine &m) {
        Promote(m, g_next);
        g_rounds.next = false;
        g_rounds.shownFrom = b.frames;
        g_rounds.meterAt = b.tagStyle ? b.frames : 0; // (knocked out for good, each fight begins with empty gauges)
        b.over = b.decided = false;
        b.winner = -1;
        b.taggedAt = 0;
        b.panelFor = -1;
        for (int side = 0; side < 2; side++) {
            b.move[side] = 0;
            b.moveFor[side] = b.landedAt[side] = b.freeFor[side] = b.busyFor[side] = 0;
            b.jumped[side] = b.attacked[side] = false;
            b.tagCool[side] = b.frames + 30;
        }
        MatchBegins();
        if (getenv("SFIII3_BATTLE_LOG")) {
            fprintf(stderr, "battle: frame %u, online, round %d on: %s against %s\n", b.frames, g_rounds.won[0] + g_rounds.won[1] + 1,
                    kCharacters[b.want[0] % kCharacterCount], kCharacters[b.want[1] % kCharacterCount]);
        }
    }
    // ... and the teams' gauges put back the frame after, as MeterFrame's
    void RoundMeterFrame() {
        if (!g_rounds.meterAt || b.frames == g_rounds.meterAt) {
            return;
        }
        g_rounds.meterAt = 0;
        for (int p = 0; p < 2; p++) {
            const uint8_t most = Ram8(sfiii3::kMaxMeterCount[p]), count = std::min(g_rounds.meterCount[p], most);
            SetRam8(sfiii3::kMeterCount[p], count);
            SetRam8(sfiii3::kGauge[p], count < most ? std::min(g_rounds.meterFill[p], Ram8(sfiii3::kMaxGauge[p])) : 0);
            SetRam8(sfiii3::kMeterUpdate[p], 1);
        }
    }
    // (survival, ring out) The player's gauge carried over, the frame after the next match is on: no more than its super art's
    // bars, and the game told to draw it again
    void MeterFrame() {
        if (!b.meterAt || b.frames == b.meterAt) {
            return;
        }
        b.meterAt = 0;
        const uint8_t most = Ram8(sfiii3::kMaxMeterCount[0]);
        const uint8_t count = std::min(b.meterCount, most);
        SetRam8(sfiii3::kMeterCount[0], count);
        SetRam8(sfiii3::kGauge[0], count < most ? std::min(b.meterFill, Ram8(sfiii3::kMaxGauge[0])) : 0);
        SetRam8(sfiii3::kMeterUpdate[0], 1);
        if (getenv("SFIII3_BATTLE_LOG")) { // (checkmodes.sh reads it)
            fprintf(stderr, "battle: frame %u, gauge carried over: %u bars and %u (kept %u and %u)\n", b.frames, Ram8(sfiii3::kMeterCount[0]),
                    Ram8(sfiii3::kGauge[0]), b.meterCount, b.meterFill);
        }
    }

    // --- the ring out's ends: a fighter knocked about (reeling from a hit, guarding one, thrown) at an end of the stage
    // where the camera is at that end is not kept in, and once past the picture's edge it is out ---
    int16_t Word(uint32_t at) {
        return static_cast<int16_t>(Ram16(at));
    }
    bool KnockedAbout(int p) {
        const uint32_t base = sfiii3::kPlayer[p];
        const bool reeling = b.hitAt[p] && b.frames - b.hitAt[p] < kKnockedFor && Ram8(base + sfiii3::kAttacking) == 0 &&
                             ((Ram16(base + sfiii3::kBusy) & 0xFF) != 0 || Word(base + sfiii3::kY) > 0);
        return reeling || Ram8(base + sfiii3::kBlocking) != 0 || Ram8(base + sfiii3::kThrown) != 0;
    }
    // The end of the stage a player is at, where the camera is at it too (-1 the left, 1 the right; 0 neither)
    int OpenEnd(int p) {
        const int camera = Word(sfiii3::kCameraX), x = Word(sfiii3::kPlayer[p] + sfiii3::kX);
        if (x < camera && camera <= Word(sfiii3::kCameraLeft[0]) + 1) {
            return -1;
        }
        if (x > camera && camera >= Word(sfiii3::kCameraRight[0]) - 1) {
            return 1;
        }
        return 0;
    }
    // ... and the picture's edge on that side, in the stage (its middle is the camera's; widescreen's columns too)
    int PictureEdge(int side) {
        const Machine *m = TheMachine();
        const int half = 192 + (m ? m->WideMargin() : 0);
        return Word(sfiii3::kCameraX) + side * half;
    }
    bool RingOutOpen(int p) {
        return b.mode == kRingOut && b.started && Fought() && (b.outWho == p || (b.ring == 0 && KnockedAbout(p) && OpenEnd(p) != 0));
    }
} // namespace

// The walls (0x0611DFB8: a player's record in r4, the wall in r5, which side in r6; it puts the player back inside
// the wall, notes that it is against it (+0x3C9, +0x3CA) and by how much it went over (+0x3D6), and returns 0 in r0
// when it did nothing). In a ring out a fighter knocked back (hit within kKnockedFor frames) is let through.
namespace {
    bool WallLift(Guest &g) {
        // (a tag: the one leaving flies off through its wall, the one coming in comes through it)
        if (b.mode == kTeam && b.tagStyle && b.started && Fought()) {
            for (int p = 0; p < 2; p++) {
                if (g.R(4) == sfiii3::kPlayer[p] && (b.move[p] == 1 || b.move[p] == 2)) {
                    g.R(0) = 0;
                    g.Return(40);
                    return true;
                }
            }
            return false;
        }
        if (b.mode != kRingOut || !b.started || !Fought() || InSpare()) {
            return false; // (and never for a spare's machine, on its way to its round)
        }
        for (int p = 0; p < 2; p++) {
            if (g.R(4) == sfiii3::kPlayer[p] && RingOutOpen(p)) {
                g.R(0) = 0;
                g.Return(40);
                return true;
            }
        }
        return false;
    }
    // The round's knock-out (0x06117D28: each player's record's byte +0x3FD says it is knocked out; one or both, and the
    // round is over). In the tag style a fighter knocked out whose team has another standing is not the round's end:
    // it lies there, and the next one comes in (TagFrame).
    bool KnockOutLift(Guest &g) {
        if (b.mode != kTeam || !b.tagStyle || !b.started || b.decided || !Fought()) {
            return false;
        }
        bool any = false;
        for (int p = 0; p < 2; p++) {
            if (Ram8(sfiii3::kPlayer[p] + sfiii3::kKnockedOut) != 0) {
                if (NextUp(p) < 0) {
                    return false; // (the team's last: the game's knock-out)
                }
                any = true;
            }
        }
        if (!any) {
            return false;
        }
        g.Return(20);
        return true;
    }
    const Lift kWallLift[] = {{"Wall (let go in a ring out)", sfiii3::program::kWall.address, sfiii3::program::kWall.size, sfiii3::program::kWall.hash, WallLift},
                              {"Knock-out (not the end in a tag)", sfiii3::program::kKnockOut.address, sfiii3::program::kKnockOut.size, sfiii3::program::kKnockOut.hash, KnockOutLift}};
} // namespace

// The endless battle's stage behind its fighters: shuffled (fought on for its minutes, then faded into another made
// ready beside it), or scrolling (its camera carried across it at the speed chosen, then the next in order faded in)
namespace {
    void StageBehindFrame(Machine &m) {
        const bool scrolling = Scrolling();
        int left = 0, right = 0;
        const bool shown = StageBehindShown() && StageBehindEnds(left, right);
        if (getenv("SFIII3_BATTLE_LOG") && b.frames % 600 == 0) {
            fprintf(stderr, "behind: frame %u stage %d next %d shown %d ends %d-%d for %u fade %d ready %d\n", b.frames, b.stage, b.nextStage, shown,
                    left, right, b.onStageFor, b.fade, StageBehindNextReady());
        }
        if (b.viewer && shown && b.fade == 0) {
            // (the viewer: with the stick, or by itself from end to end and back; Infinite, onwards)
            const int scroll = std::clamp(FeatureValue("viewer_scroll"), 0, 3);
            const uint16_t stick = (m.players[0] | m.players[1]) & (kLeft | kRight);
            const int32_t byStick = stick == kRight ? kViewerStick : stick == kLeft ? -kViewerStick : 0;
            if (b.camera == 0) {
                b.camera = (scrolling ? left : (left + right) / 2) * 256;
            }
            if (scroll == 0) {
                b.camera += byStick;
            } else {
                b.camera += (scrolling ? 1 : b.direction) * kScrollSpeeds[scroll - 1];
            }
            if (b.camera >= right * 256) {
                b.camera = right * 256;
                b.direction = -1;
                b.scrolled = scrolling;
            } else if (b.camera <= left * 256) {
                b.camera = left * 256;
                b.direction = 1;
            }
            StageBehindCamera(b.camera / 256);
        } else if (scrolling && shown && b.fade == 0) {
            const int speed = kScrollSpeeds[std::clamp(FeatureValue("endless_scroll"), 0, 2)];
            if (b.scroll == 0) {
                b.scroll = left * 256;
            }
            b.scroll += speed;
            if (b.scroll >= right * 256) {
                b.scroll = right * 256;
                b.scrolled = true;
            }
            StageBehindCamera(b.scroll / 256);
        }
        if (shown && b.fade == 0) {
            b.onStageFor++;
        }
        // (the next stage begun: shuffled, after the minutes on this one, less the time to make it; scrolling, at once:
        // continuous, on the second stage board beside this one, to come in from the right as this one goes out)
        const uint32_t minutes = static_cast<uint32_t>(kShuffleMinutes[std::clamp(FeatureValue("endless_shuffle"), 0, 4)]);
        const bool continuous = scrolling && (b.viewer || FeatureValue("endless_between") == 0);
        const bool due = scrolling ? b.scrolled : b.onStageFor >= minutes * 3600;
        // (the viewer on one stage stays on it: it went on to another after the endless battle's Shuffle every, a minute
        // unless set otherwise)
        if (b.viewer && !scrolling) {
            return;
        }
        if (shown && b.nextStage == b.stage && (scrolling || b.onStageFor + 600 >= minutes * 3600)) {
            // (in turn, Q's stage number passed over: Dudley's stage again)
            b.nextStage = scrolling ? static_cast<uint8_t>((b.stage + 1 + (b.stage + 1 == kQ)) % kCharacterCount) : AnotherStage(b.stage);
            if (continuous) {
                StageBehindNextBeside(m, b.nextStage);
            } else if (!scrolling) {
                StageBehindNextBeside(m, b.nextStage); // (shuffled: beside, following the fight, to fade into)
                StageBehindNextCamera(StageBehindFollow());
            } else {
                StageBehindNext(b.nextStage);
            }
        }
        if (!scrolling && b.fade == 0) {
            // (shuffled, as the CPS-2 ports have it: the next stage fades in over this one, the fight going on over both)
            if (due && b.nextStage != b.stage && StageBehindNextBesideReady()) {
                b.blend = std::min(b.blend + 1, kBlend);
                StageBehindBlend(m, b.blend * 256 / kBlend);
                if (b.blend >= kBlend) {
                    StageBehindSlideSwitch(m);
                    b.stage = b.nextStage;
                    b.onStageFor = 0;
                    b.blend = 0;
                    StageBehindCamera(StageBehindFollow());
                }
            }
            return;
        }
        if (getenv("SFIII3_SCROLL_LOG")) { // (debugging aid)
            fprintf(stderr, "scroll %u %d %d %d\n", b.frames, b.stage, b.scroll / 256, b.slide / 256);
        }
        if (continuous && b.fade == 0) {
            // (across this stage, then this one out to the left and the next in from the right, its camera at its left
            // end; once it is all there, it is the stage)
            int nextLeft = 0, nextRight = 0;
            if (due && b.nextStage != b.stage && StageBehindNextEnds(nextLeft, nextRight)) {
                const int width = std::max(m.PictureWidth(), 1);
                const int speed = b.viewer ? kScrollSpeeds[std::clamp(FeatureValue("viewer_scroll"), 1, 3) - 1] :
                                             kScrollSpeeds[std::clamp(FeatureValue("endless_scroll"), 0, 2)];
                StageBehindNextCamera(nextLeft);
                b.slide = std::min(b.slide + speed, width * 256);
                const int columns = b.slide / 256;
                StageBehindSlide(m, columns, columns * 256 / width);
                if (columns >= width) {
                    StageBehindSlideSwitch(m);
                    b.stage = b.nextStage;
                    b.onStageFor = 0;
                    b.slide = 0;
                    b.scroll = nextLeft * 256;
                    b.camera = nextLeft * 256;
                    b.scrolled = false;
                    StageBehindCamera(nextLeft);
                }
            }
            return;
        }
        // (the fade: this stage out to black, the next one put in its place, and in from black)
        if (b.fade == 0 && due && b.nextStage != b.stage && StageBehindNextReady()) {
            b.fade = 1;
        }
        if (b.fade > 0) {
            if (b.fade == kFadeFor) {
                StageBehindSwitch(m);
                b.stage = b.nextStage;
                b.onStageFor = 0;
                b.scroll = 0;
                b.camera = 0;
                b.scrolled = false;
                StageBehindCamera(scrolling ? left : StageBehindFollow());
            }
            m.stageDarken = (b.fade <= kFadeFor ? b.fade : 2 * kFadeFor - b.fade) * 256 / kFadeFor;
            if (++b.fade > 2 * kFadeFor) {
                b.fade = 0;
                m.stageDarken = 0;
            }
        }
    }
} // namespace

// After the frame (its picture made): nothing now (the ring out's way down is drawn by the machine: Machine::dropRaise)
void BattleAfterFrame(Machine &) {
}

// The tag style: each side's next fighter's fight is made ready on a spare machine (that fighter against the one on
// the other side, on this stage), a few frames each frame; a tag (Start, or the computer's choice, when the side's
// fighter can act) puts it in the port's machine's place, and carries over from the machine it replaces what of the fight
// goes on: the other side's fighter's record (where it is, what it is doing, its health and meter), the camera, the
// clock and the rounds; the one tagged in comes on where its partner was, with the health it rested with.
namespace {
    constexpr uint32_t kClockShown = 0x02028679;           // (the panel's copy of the clock, found as the one other byte that
                                                          // follows it)
    constexpr uint32_t kRecordSize = 0x498;               // (a player's record: the second is that far on)
    constexpr uint32_t kCameraBlock = 0x02026CA0, kCameraBlockSize = 0x60;
    constexpr uint32_t kScores = 0x020113A0, kScoresSize = 0x20; // (the players' scores, and their shown copies)
    constexpr uint32_t kGauge = 0x020695A0, kGaugeSize = 0x2C;   // (each player's super gauge: its fill at +0x15, its stock at +0x1F)
    constexpr uint32_t kClockDigits = 0x020133F3;
    constexpr uint32_t kRecordOwn = 0x240, kRecordOwnSize = 0x10; // (a player's record: bytes each machine has its own of)
    constexpr uint32_t kClockFrames = 0x02011378; // (a word: frames to the clock's next tick, which comes at 0)
    constexpr uint32_t kTagHold = 4;  // frames the picture before a tag is kept (the new machine's first are wrong)
    constexpr uint32_t kTagCool = 90;                     // frames after a tag before the side may tag again
    constexpr int kTagSpareFrames = 3;                    // the tag spares' frames a frame each, on their way

    // Something thrown is on the screen (the game's object list 3, from the index at 0x02068A96 + 6, records 0x800
    // bytes apart from 0x02028990, the next's index at +0x1C; one with a hurt box list at +0x2A0 is in use)
    bool Projectiles() {
        int16_t index = static_cast<int16_t>(Ram16(0x02068A96 + 3 * 2));
        for (int n = 0; n < 30 && index >= 0; n++) {
            const uint32_t at = 0x02028990u + (static_cast<uint32_t>(index) << 11);
            if (Ram32(at + 0x2A0) != 0) {
                return true;
            }
            index = static_cast<int16_t>(Ram16(at + 0x1C));
        }
        return false;
    }
    bool CanAct(int side) {
        const uint32_t base = sfiii3::kPlayer[side];
        return (Ram16(base + sfiii3::kBusy) & 0xFF) == 0 && Ram8(base + sfiii3::kFreeze) == 0 && Ram8(base + sfiii3::kAttacking) == 0 &&
               static_cast<int16_t>(Ram16(base + sfiii3::kY)) <= 0 && Ram8(base + sfiii3::kThrown) == 0;
    }
    // The fight of side 1's `one` against side 2's `two` on the stage fought on (made ready or not)
    Pair &PairFor(uint8_t one, uint8_t oneArt, uint8_t two, uint8_t twoArt) {
        for (Pair &pair : g_pairs) {
            if (pair.one == one && pair.two == two && pair.oneArt == oneArt && pair.twoArt == twoArt && pair.stage == b.stageNow) {
                return pair;
            }
        }
        Pair &pair = g_pairs.emplace_back();
        pair.one = one;
        pair.two = two;
        pair.oneArt = oneArt;
        pair.twoArt = twoArt;
        pair.stage = b.stageNow;
        pair.spare.state = g_atChoice;
        return pair;
    }
    // ... the fight a side's tag puts on: its next one against the other side's on now
    Pair &TagPair(int side, int next) {
        return side == 0 ? PairFor(b.member[0][next], b.memberArt[0][next], b.want[1], b.wantArt[1])
                         : PairFor(b.want[0], b.wantArt[0], b.member[1][next], b.memberArt[1][next]);
    }
    // ... made `frames` frames further on its way (the spare loaded once for them)
    void MakePair(Machine &m, Pair &pair, int frames) {
        if (pair.spare.ready || g_atChoice.empty()) {
            return;
        }
        const uint8_t was[2] = {b.want[0], b.want[1]}, wasArt[2] = {b.wantArt[0], b.wantArt[1]};
        b.want[0] = pair.one;
        b.want[1] = pair.two;
        b.wantArt[0] = pair.oneArt;
        b.wantArt[1] = pair.twoArt;
        Spare &spare = pair.spare;
        RunSpareFrames(m, spare, frames, [&spare](Machine &machine) {
            spare.ready = ToRound(machine, static_cast<uint32_t>(spare.frames), true);
        });
        b.want[0] = was[0];
        b.want[1] = was[1];
        b.wantArt[0] = wasArt[0];
        b.wantArt[1] = wasArt[1];
    }
    // Before the first fight: every pair's fight made, unseen and at speed (true while some are still to be made)
    bool PrepareTags(Machine &m) {
        for (int one = 0; one < b.size; one++) {
            for (int two = 0; two < b.size; two++) {
                Pair &pair = PairFor(b.member[0][one], b.memberArt[0][one], b.member[1][two], b.memberArt[1][two]);
                if (!pair.spare.ready) {
                    MakePair(m, pair, kPrepareFrames);
                    return true;
                }
            }
        }
        return false;
    }
    // Each frame of the fight: the fights the next tags would put on, should one not be made yet (a save state put
    // back, say)
    void MakeTagSpares(Machine &m) {
        for (int side = 0; side < 2; side++) {
            const int next = NextUp(side);
            if (next >= 0) {
                MakePair(m, TagPair(side, next), kTagSpareFrames);
            }
        }
    }
    // The panel after a tag: the game draws its numbers on the text layer only as they change, so the promoted
    // machine's shows its own (99 on the clock, no score, an empty gauge). The clock is put a second higher, about to
    // tick, so that it is drawn at once; the gauges are put back the frame after (PanelFrame: the staying side's, and
    // the team's carried over to the one come in) and the game told to draw them again (kMeterUpdate); the scores are
    // the replaced machine's again, and drawn again that frame (fight_score.cpp: the game itself draws them only as
    // points are scored). (The text
    // layers themselves cannot be mixed: each machine draws characters into codes of its own choosing, and later
    // draws over the other's.)
    void PanelFrame() {
        if (b.panelFor < 0 || b.frames == b.taggedAt) {
            return;
        }
        for (uint32_t n = 0; n < kScoresSize; n++) {
            SetRam8(kScores + n, b.scores[n]);
        }
        fighting::AskScoresDrawn(); // (and drawn again: the game draws them only as points are scored)
        const int side = b.panelFor, other = 1 - side;
        for (uint32_t n = 0; n < kGaugeSize; n++) {
            SetRam8(kGauge + other * kGaugeSize + n, b.gauge[n]);
        }
        // (the team's gauge carried over to the one come in, as far as its own super art's goes)
        SetRam8(sfiii3::kMeterCount[side], std::min(b.teamCount, Ram8(sfiii3::kMaxMeterCount[side])));
        SetRam8(sfiii3::kGauge[side], Ram8(sfiii3::kMeterCount[side]) < Ram8(sfiii3::kMaxMeterCount[side]) ?
                                          std::min(b.teamFill, Ram8(sfiii3::kMaxGauge[side])) : 0);
        for (const int p : {side, other}) {
            SetRam8(sfiii3::kMeterUpdate[p], 1); // (the gauges drawn again)
        }
        b.panelFor = -1;
    }
    void Tag(Machine &m, int side) {
        const int next = NextUp(side);
        if (next < 0) {
            return;
        }
        if (b.online) {
            // (online: the pairs are kept apart from the save state a rollback puts back, so one machine may have a pair's
            // fight made when the other has not yet; the tag must happen on both alike, so the fight is finished now, as
            // the other machine's is, the same fight from the same machine at character select)
            Pair &pair = TagPair(side, next);
            for (int n = 0; n < 100 && !pair.spare.ready; n++) {
                MakePair(m, pair, kPrepareFrames);
            }
        }
        if (!TagPair(side, next).spare.ready) {
            return;
        }
        const int other = 1 - side;
        // (what goes on: kept from the machine being replaced)
        std::vector<uint8_t> record(kRecordSize), camera(kCameraBlockSize);
        for (uint32_t n = 0; n < kRecordSize; n++) {
            record[n] = Ram8(sfiii3::kPlayer[other] + n);
        }
        for (uint32_t n = 0; n < kCameraBlockSize; n++) {
            camera[n] = Ram8(kCameraBlock + n);
        }
        const uint8_t clock = Ram8(sfiii3::kClock), won[2] = {Ram8(sfiii3::kRoundsWon[0]), Ram8(sfiii3::kRoundsWon[1])};
        const uint16_t x = Ram16(sfiii3::kPlayer[side] + sfiii3::kX);
        const uint8_t health = Ram8(sfiii3::kPlayer[side] + sfiii3::kLife);
        b.kept[side][b.next[side]] = b.move[side] == 3 ? 0 : health > 0 && health <= sfiii3::kFullLife ? health : 1; // (0: down)
        // (the scores, and the super gauge of the one staying on, put back the frame after: PanelFrame. Found by
        // comparing the two machines at a tag)
        for (uint32_t n = 0; n < kScoresSize; n++) {
            b.scores[n] = Ram8(kScores + n);
        }
        for (uint32_t n = 0; n < kGaugeSize; n++) {
            b.gauge[n] = Ram8(kGauge + other * kGaugeSize + n);
        }
        b.teamCount = Ram8(sfiii3::kMeterCount[side]);
        b.teamFill = Ram8(sfiii3::kGauge[side]);
        b.panelFor = static_cast<int8_t>(side);
        {
            // (a copy of the pair's fight put on: the pair kept for the next time)
            Spare spare;
            spare.state = TagPair(side, next).spare.state;
            Promote(m, spare);
        }
        // (but for its bytes at +0x240 to +0x24F, the machine's own: copied from another machine some of them hang the
        // game, its main loop stopped, as tags in 2 vs 2 showed)
        for (uint32_t n = 0; n < kRecordSize; n++) {
            if (n >= kRecordOwn && n < kRecordOwn + kRecordOwnSize) {
                continue;
            }
            SetRam8(sfiii3::kPlayer[other] + n, record[n]);
        }
        for (uint32_t n = 0; n < kCameraBlockSize; n++) {
            SetRam8(kCameraBlock + n, camera[n]);
        }
        // (a second higher, about to tick: the panel draws the clock as it ticks)
        const uint8_t higher = static_cast<uint8_t>(std::min(clock + 1, 99));
        SetRam8(sfiii3::kClock, higher);
        SetRam8(kClockShown, higher); // (the game's clock's other copy, and the panel's in decimal digits)
        SetRam8(kClockDigits, static_cast<uint8_t>((higher / 10 % 10) << 4 | higher % 10));
        SetRam16(kClockFrames, 0);
        SetRam8(sfiii3::kRoundsWon[0], won[0]);
        SetRam8(sfiii3::kRoundsWon[1], won[1]);
        (void)x;
        SetRam8(sfiii3::kPlayer[side] + sfiii3::kLife, b.kept[side][next]);
        b.next[side] = static_cast<uint8_t>(next);
        b.want[side] = b.member[side][next];
        b.wantArt[side] = b.memberArt[side][next];
        b.tagCool[side] = b.frames + kTagCool;
        b.taggedAt = b.frames;
        b.wins[0] = won[0];
        b.wins[1] = won[1];
        if (getenv("SFIII3_BATTLE_LOG")) {
            fprintf(stderr, "battle: frame %u (the machine's %llu), side %d tags in %s (health %u)\n", b.frames, static_cast<unsigned long long>(m.frame), side + 1, kCharacters[b.want[side] % kCharacterCount],
                    b.kept[side][next]);
        }
    }
    // Each frame of a tag-style fight: the spares made ready, a tag asked for (Start on a person's side; the game's side
    // when its fighter is low and a partner has more), the resting ones' health coming back
    int16_t X(int side) {
        return static_cast<int16_t>(Ram16(sfiii3::kPlayer[side] + sfiii3::kX));
    }
    bool InAir(int side) {
        return static_cast<int16_t>(Ram16(sfiii3::kPlayer[side] + sfiii3::kY)) > 0;
    }
    int Camera() {
        return static_cast<int16_t>(Ram16(sfiii3::kCameraX));
    }
    constexpr int kOffBy = 240;      // beyond the camera's middle a fighter is off the picture (192 a side and more)
    constexpr int kLeaveSpeed = 9;   // pixels a frame, flying off
    constexpr int kLeaveMost = 50;   // frames, at most, of leaving
    constexpr int kComeMost = 120;   // frames, at most, of coming in
    constexpr int kComeSteps = 34;   // about the frames a jump in takes, for its speed across
    // How well the computer plays, 0 to 7: the team battle's own choice, or the board's
    constexpr uint32_t kDifficulty = 0x0206AC64; // (the game's difficulty, 0-7: written from the settings at start-up)
    int Skill() {
        return std::clamp<int>(Ram8(kDifficulty), 0, 7);
    }
    int Between(int easiest, int hardest) {
        return easiest + (hardest - easiest) * Skill() / 7;
    }
    // The computer's side tags as a person would: when the one on is low and a partner has more, and then at a good
    // moment (the other knocked down or reeling, or far off) more than at another, never in the middle of a combo
    // (free for a while), and more or less often by its difficulty
    bool ComputerTags(int side, int next) {
        const int health = Ram8(sfiii3::kPlayer[side] + sfiii3::kLife);
        if (health >= sfiii3::kFullLife * Between(30, 45) / 100 || b.kept[side][next] < health + 30 || b.freeFor[side] < 8) {
            return false;
        }
        const bool moment = b.busyFor[1 - side] >= 20 || std::abs(X(0) - X(1)) >= 200;
        return static_cast<int>(Next() % 1000) < (moment ? Between(40, 200) : Between(2, 12));
    }
    // A time over: the team with more health in all wins (the fighters on given the order of the teams' sums, as the
    // clock runs out, so that the game's own time over says it)
    void TimeOver() {
        if (Ram8(sfiii3::kClock) != 1 || Ram16(kClockFrames) > 1) {
            return;
        }
        int sum[2] = {};
        for (int side = 0; side < 2; side++) {
            sum[side] = Ram8(sfiii3::kPlayer[side] + sfiii3::kLife);
            for (int n = 0; n < b.size; n++) {
                sum[side] += n == b.next[side] ? 0 : b.kept[side][n];
            }
        }
        if (getenv("SFIII3_BATTLE_LOG")) {
            fprintf(stderr, "battle: frame %u, time over coming: health in all %d %d, on %u %u\n", b.frames, sum[0], sum[1],
                    Ram8(sfiii3::kPlayer[0] + sfiii3::kLife), Ram8(sfiii3::kPlayer[1] + sfiii3::kLife));
        }
        if (sum[0] == sum[1]) {
            return;
        }
        const int winner = sum[0] > sum[1] ? 0 : 1;
        const uint32_t w = sfiii3::kPlayer[winner] + sfiii3::kLife, l = sfiii3::kPlayer[1 - winner] + sfiii3::kLife;
        if (Ram8(w) <= Ram8(l)) {
            if (Ram8(l) < sfiii3::kFullLife) {
                SetRam8(w, static_cast<uint8_t>(Ram8(l) + 1));
            } else {
                SetRam8(l, static_cast<uint8_t>(Ram8(w) - 1 > 0 ? Ram8(w) - 1 : 1));
                SetRam8(w, std::max<uint8_t>(Ram8(w), static_cast<uint8_t>(Ram8(l) + 1)));
            }
        }
    }
    // The other fighter free (not attacking, frozen by a hit, in the air or thrown) and nothing thrown on the screen:
    // a swap at any other time takes what the other is in the middle of over to the next machine, which breaks it
    bool Quiet(int side) {
        const uint32_t them = sfiii3::kPlayer[side];
        return Ram8(them + sfiii3::kAttacking) == 0 && Ram8(them + sfiii3::kFreeze) == 0 && !InAir(side) && Ram8(them + sfiii3::kThrown) == 0 &&
               !Projectiles();
    }
    constexpr int kLieFor = 120;   // frames the one knocked out is seen lying, from landing
    constexpr int kDownMost = 240; // frames, at most, from the knock-out to the next one coming in (and the other quiet)
    constexpr int kStillUp = 20;   // frames after which one knocked out but never in the air is taken to be lying
    // The next one on, swapped in now, off the picture at the end the last one left by (or nearer to), on the floor, to
    // jump in
    void BringIn(Machine &m, int side) {
        const uint32_t base = sfiii3::kPlayer[side];
        b.from[side] = static_cast<int8_t>(X(side) < Camera() ? -1 : 1);
        Tag(m, side);
        SetRam16(base + sfiii3::kX, static_cast<uint16_t>(Camera() + b.from[side] * kOffBy));
        SetRam16(base + sfiii3::kY, 0);
        b.move[side] = 2;
        b.moveFor[side] = 0;
        b.jumped[side] = b.attacked[side] = false;
        b.lastY[side] = 0;
    }
    // Each frame of a tag-style fight: the spares made ready; a tag asked for (Start on a person's side, or its partner's
    // Start in co-op and 2 vs 2; the game's side when its fighter is low and a partner has more) and its movements; the
    // resting ones' health coming back
    void TagFrame(Machine &m, const uint16_t raw[4]) {
        MakeTagSpares(m);
        PanelFrame();
        if (!Fought()) {
            return;
        }
        if (getenv("SFIII3_TAG_LOG") && (b.move[0] || b.move[1] || b.frames % 120 == 0)) { // (debugging aid)
            fprintf(stderr, "tag: frame %u fr %u %u cam %d thrown %d att %u %u moves %d %d (%u %u) state %u clock %u x %d %d y %d %d busy %04X %04X\n", b.frames, Ram8(sfiii3::kPlayer[0] + sfiii3::kFreeze), Ram8(sfiii3::kPlayer[1] + sfiii3::kFreeze), Camera(), Projectiles() ? 1 : 0, Ram8(sfiii3::kPlayer[0] + sfiii3::kAttacking), Ram8(sfiii3::kPlayer[1] + sfiii3::kAttacking), b.move[0], b.move[1],
                    b.moveFor[0], b.moveFor[1], Ram8(sfiii3::kMatchState), Ram8(sfiii3::kClock), X(0), X(1),
                    static_cast<int16_t>(Ram16(sfiii3::kPlayer[0] + sfiii3::kY)), static_cast<int16_t>(Ram16(sfiii3::kPlayer[1] + sfiii3::kY)),
                    Ram16(sfiii3::kPlayer[0] + sfiii3::kBusy), Ram16(sfiii3::kPlayer[1] + sfiii3::kBusy));
        }
        TimeOver();
        for (int side = 0; side < 2; side++) {
            const bool free = CanAct(side);
            b.freeFor[side] = free ? static_cast<uint16_t>(std::min(b.freeFor[side] + 1, 60000)) : 0;
            b.busyFor[side] = free ? 0 : static_cast<uint16_t>(std::min(b.busyFor[side] + 1, 60000));
        }
        for (int side = 0; side < 2; side++) {
            const int other = 1 - side;
            const int toward = X(other) < X(side) ? -1 : 1;
            const uint32_t base = sfiii3::kPlayer[side];
            // (a person's controls for the fighter on: in co-op and 2 vs 2, the one whose fighter it is)
            const int pad = PadOf(side, b.next[side]);
            if (pad >= 0 && b.move[side] == 0) {
                m.players[side] = raw[pad];
            }
            switch (b.move[side]) {
            case 0: {
                const int next = NextUp(side);
                if (next >= 0 && Ram8(base + sfiii3::kKnockedOut) != 0) {
                    b.move[side] = 3; // (its bar emptied, and a partner standing: KnockOutLift)
                    b.moveFor[side] = 0;
                    b.landedAt[side] = 0;
                    b.jumped[side] = false;
                    break;
                }
                if (next < 0 || b.frames < b.tagCool[side] || !CanAct(side)) {
                    break;
                }
                // (asked: Start of the one on, or of the partner whose fighter is next)
                bool pressed = false;
                for (int p = 0; p < 4; p++) {
                    const bool start = (raw[p] & (kStart | kTag)) != 0; // (Start, or a gamepad's left trigger)
                    const bool mine = PeopleStyle() ? (p == PadOf(side, b.next[side]) || p == PadOf(side, next)) : p == side;
                    if (mine && start && !b.startWas[p]) {
                        pressed = true;
                    }
                }
                const bool computerTags = !Person(side) && ComputerTags(side, next);
                if ((Person(side) && pressed) || computerTags) {
                    b.move[side] = 1;
                    b.moveFor[side] = 0;
                    b.hitsAt[side] = Ram16(base + sfiii3::kHitCount);
                }
                break;
            }
            case 1: { // leaving: a jump back, then off the picture at speed
                SetRam8(base + 3, 1); // (its controls are these for the jump, the computer's side too)
                const int away = -toward;
                const uint16_t f = b.moveFor[side]++;
                m.players[side] = f < 3 ? static_cast<uint16_t>(kUp | (away < 0 ? kLeft : kRight)) : 0;
                if (Ram16(base + sfiii3::kHitCount) != b.hitsAt[side] || (f == 8 && !InAir(side))) {
                    b.move[side] = 0; // (hit on the way, or it did not jump: the tag is off)
                    b.tagCool[side] = b.frames + 30;
                    break;
                }
                if (f > 3 && InAir(side) && std::abs(X(side) - Camera()) <= kOffBy) {
                    SetRam16(base + sfiii3::kX, static_cast<uint16_t>(X(side) + away * kLeaveSpeed));
                }
                // (swapped once it is off the picture and the other fighter is free, with nothing of its own on the
                // screen: what the other is in the middle of goes over to the next machine with its record)
                const bool gone = std::abs(X(side) - Camera()) > kOffBy || f > kLeaveMost;
                if (gone && !Quiet(other)) {
                    SetRam16(base + sfiii3::kY, static_cast<uint16_t>(std::max<int>(InAir(side) ? static_cast<int16_t>(Ram16(base + sfiii3::kY)) : 1, 1)));
                    break; // (held off the picture until then)
                }
                if (gone) {
                    BringIn(m, side);
                    return; // (one swap a frame)
                }
                break;
            }
            case 3: { // knocked out: thrown up by the knock-out, then lying a while; the next one comes in after
                m.players[side] = 0;
                const bool air = InAir(side);
                const uint16_t f = b.moveFor[side]++;
                if (air) {
                    b.jumped[side] = true;
                } else if ((b.jumped[side] || f > kStillUp) && !b.landedAt[side]) {
                    b.landedAt[side] = f ? f : 1;
                }
                const bool lain = (b.landedAt[side] && f - b.landedAt[side] >= kLieFor) || f >= kDownMost;
                if (lain && Quiet(other)) {
                    BringIn(m, side);
                    return;
                }
                break;
            }
            case 2: { // coming: a jump in from that end, across fast enough to land by the other
                SetRam8(base + 3, 1);
                b.moveFor[side]++;
                const bool air = InAir(side);
                m.players[side] = 0;
                if (!b.jumped[side]) {
                    m.players[side] = static_cast<uint16_t>(kUp | (toward < 0 ? kLeft : kRight));
                    b.jumped[side] = air;
                } else if (air) {
                    const int distance = std::abs(X(other) - X(side)) - 60; // (landing about that far from the other)
                    if (distance > 0) {
                        SetRam16(base + sfiii3::kX, static_cast<uint16_t>(X(side) + toward * std::min(distance, std::clamp(distance / kComeSteps * 2, 3, 12))));
                    }
                    // (the jump attack, on the way down: a heavy kick, which can hit)
                    const int16_t y = static_cast<int16_t>(Ram16(base + sfiii3::kY));
                    if (!b.attacked[side] && y < b.lastY[side]) {
                        m.players[side] = kKick3;
                        b.attacked[side] = true;
                    }
                    b.lastY[side] = y;
                }
                if ((b.jumped[side] && !air) || b.moveFor[side] > kComeMost) {
                    b.move[side] = 0;
                    b.tagCool[side] = b.frames + kTagCool;
                    if (!Person(side)) {
                        SetRam8(base + 3, 0); // (the computer plays it again)
                    }
                }
                break;
            }
            default: break;
            }
        }
        for (int p = 0; p < 4; p++) {
            b.startWas[p] = (raw[p] & (kStart | kTag)) != 0;
        }
        // (a resting fighter gets back only the health that comes back by itself, as the CPS-2 ports have it: 3rd Strike's
        // health has none such, so it keeps what it had)
    }
} // namespace

// Another mode started (attract mode): this one over
void EndBattle() {
    if (b.mode != kNone) {
        b.mode = kNone;
        StageBehind(-1);
    }
}

bool BattleOn() {
    return b.mode != kNone;
}

// Online, the tag team battle's result for the set's score (Game::matchResult): 0 while it is fought, then the winning
// player's number (1 or 2) while the match's end is shown; -1 in any other mode
int OnlineBattleResult() {
    if (b.mode != kTeam || !b.online) {
        return -1;
    }
    return b.over && !g_rounds.next && b.winner >= 0 ? b.winner + 1 : 0; // (a round that is not the match's last: still fought)
}

// The ring out's frame (before the port's machine's): the next match made ready; a fighter past the picture's edge at
// an open end out, flung over it and falling; then the way down: the winner jumps off the old stage, and at the top of
// its jump is put in the next match as high above its stage as it was above the old one and more, the camera held that
// far up and following it down as it falls, the old stage going up and out as the next comes up from below
// (Machine::dropRaise). True while the ring out has the machine (the rest of the battle's frame not run).
namespace {
    // --- the ring out's coach (cps2recomp's fight/battle.cpp: Think, Follow): a side the game plays is given a plan now
    // and then, as a person would play a ring out (get out of the way of its own end, push the other over its end, go
    // round to the better side), its controls the coach's until the plan is done; the rest of the time the game plays it.
    // The difficulty says how soon it sees a chance and how often it takes one. ---
    enum Plan : uint8_t { kPlay, kWalk, kJumpOver, kSweep, kThrow };
    constexpr int kNearEnd = 150;   // pixels from one's own end at which a fighter is to get out
    constexpr int kAtTheEnd = 100;  // pixels from the other's end at which that one can be knocked over it
    constexpr int kClose = 50;      // pixels between the two at which a throw reaches
    constexpr int kOver = 110;      //   and over which a jump is too short to go over the other
    constexpr int kPlanMost = 120;  // frames, at most, of a plan
    constexpr int kDownFrames = 20; // frames knocked about after which the other is taken to be down
    bool Chance(int perMille) {
        return static_cast<int>(Next() % 1000) < perMille;
    }
    int Toward(int side) {
        return X(1 - side) >= X(side) ? 1 : -1;
    }
    uint16_t Stick(int way) {
        return way > 0 ? kRight : kLeft;
    }
    // How far a fighter's back is from the end of the stage behind it (the walls: 164 beyond the camera's limits)
    int Back(int side) {
        const int left = Word(sfiii3::kCameraLeft[0]) - 164 + kHalfWidth, right = Word(sfiii3::kCameraRight[0]) + 164 - kHalfWidth;
        return Toward(side) > 0 ? X(side) - left : right - X(side);
    }
    int StageWidth() {
        return Word(sfiii3::kCameraRight[0]) - Word(sfiii3::kCameraLeft[0]) + 328;
    }
    void SetPlan(Plan plan, int most, int way = 1) {
        if (getenv("SFIII3_BATTLE_LOG")) { // (debugging aid)
            static const char *const kNames[] = {"play", "walk", "jump over", "sweep", "throw"};
            fprintf(stderr, "coach: frame %u %s back %d other %d distance %d\n", b.frames, kNames[plan], Back(1), Back(0), std::abs(X(0) - X(1)));
        }
        b.plan = plan;
        b.planFor = 0;
        b.planMost = static_cast<int16_t>(most);
        b.planWay = static_cast<int8_t>(way);
        b.planAir = false;
    }
    void Think(int side) {
        if (--b.think > 0 || !CanAct(side) || InAir(side)) {
            return;
        }
        const int other = 1 - side;
        const int mine = Back(side), theirs = Back(other), distance = std::abs(X(0) - X(1));
        const bool near = mine < kNearEnd && mine < theirs;
        b.think = static_cast<int16_t>(near ? Between(10, 3) + static_cast<int>(Next() % 3) : Between(24, 8) + static_cast<int>(Next() % 8));
        if (Ram8(sfiii3::kPlayer[other] + sfiii3::kAttacking) != 0) {
            return; // (never into an attack coming: the game's play guards it, or answers it)
        }
        const bool down = b.ringBusy[other] >= kDownFrames;
        const bool recovering = !KnockedAbout(other) && !CanAct(other) && !InAir(other);
        const bool standing = CanAct(other);
        const int opening = down || recovering ? Between(400, 900) : standing ? Between(100, 300) : 0;
        if (near) {
            // (out: a throw over one's head, a jump over, or a walk out of the end's way)
            if (distance < kClose && !down && Chance(opening)) {
                SetPlan(kThrow, kPlanMost, 1);
            } else if (distance < kOver && Chance(opening)) {
                SetPlan(kJumpOver, kPlanMost);
            } else if (distance >= kOver && Chance(Between(300, 700))) {
                SetPlan(kWalk, 24);
            }
        } else if (theirs < kAtTheEnd && distance < kClose && !down && Chance(opening)) {
            SetPlan(kThrow, kPlanMost, -1);
        } else if (theirs < kAtTheEnd && distance < 100 && recovering && Chance(opening)) {
            SetPlan(kSweep, kPlanMost);
        } else if (theirs < mine && distance > 90 && !down && Chance(Between(250, 600))) {
            SetPlan(kWalk, 16 + static_cast<int>(Next() % 16));
        } else if (mine < theirs && mine < StageWidth() / 3 && distance < kOver && Chance(opening / 2)) {
            SetPlan(kJumpOver, kPlanMost);
        }
    }
    // A frame of the plan: its controls (3rd Strike's throw is light punch and light kick, its sweep down and hard kick)
    uint16_t Follow(int side) {
        const int f = b.planFor++;
        const uint16_t toward = Stick(Toward(side));
        const bool air = InAir(side);
        b.planAir = b.planAir || air;
        bool done = f >= b.planMost || (f > 3 && KnockedAbout(side));
        uint16_t panel = 0;
        switch (b.plan) {
        case kWalk:
            panel = toward;
            done = done || std::abs(X(0) - X(1)) < 70 || Ram8(sfiii3::kPlayer[1 - side] + sfiii3::kAttacking) != 0;
            break;
        case kJumpOver:
            panel = f < 3 ? static_cast<uint16_t>(kUp | toward) : 0;
            done = done || (b.planAir && !air && CanAct(side)) || (f > 8 && !b.planAir);
            break;
        case kSweep:
            panel = f == 2 ? static_cast<uint16_t>(kDown | kKick3) : f < 10 ? static_cast<uint16_t>(kDown) : 0;
            done = done || (f > 12 && CanAct(side));
            break;
        case kThrow: {
            const uint16_t way = b.planWay > 0 ? toward : Stick(-Toward(side));
            panel = f == 1 ? static_cast<uint16_t>(way | kPunch1 | kKick1) : f < 1 ? way : 0;
            done = done || (f > 6 && CanAct(side));
            break;
        }
        default: break;
        }
        if (done) {
            b.plan = kPlay;
            b.think = static_cast<int16_t>(Between(24, 8));
        }
        return panel;
    }
    // Before the frame of a ring out's fight: each fighter watched, and the computer's side coached
    void RingOutCoach(Machine &m) {
        for (int side = 0; side < 2; side++) {
            const bool own = !KnockedAbout(side);
            b.ringFree[side] = own ? static_cast<uint16_t>(b.ringFree[side] + 1) : 0;
            b.ringBusy[side] = own ? 0 : static_cast<uint16_t>(b.ringBusy[side] + 1);
        }
        const int side = 1; // (the computer's: player 2)
        if (Person(side) || getenv("SFIII3_NO_COACH")) {
            return;
        }
        if (b.plan == kPlay) {
            Think(side);
        }
        if (b.plan != kPlay) {
            m.players[side] = Follow(side);
            SetRam8(sfiii3::kPlayer[side] + 3, 1); // (its controls the coach's this frame, not the game's play)
        }
    }

    bool RingOutFrame(Machine &m) {
        // (the next match: two frames a frame while this one is fought, four while one falls)
        if (!g_next.ready && !g_next.state.empty()) {
            RunSpareFrames(m, g_next, b.ring == 1 ? 4 : 2, [](Machine &spare) {
                SetRam8(sfiii3::kStage, static_cast<uint8_t>(b.dropStage));
                g_next.ready = ToRound(spare, static_cast<uint32_t>(g_next.frames), true);
            });
        }
        const int height = Video::kHeight;
        switch (b.ring) {
        case 0: {
            if (!Fought()) {
                return false;
            }
            RingOutCoach(m);
            for (int p = 0; p < 2; p++) {
                const int end = KnockedAbout(p) ? OpenEnd(p) : 0;
                const int x = Word(sfiii3::kPlayer[p] + sfiii3::kX);
                if (end && (end < 0 ? x - kHalfWidth < PictureEdge(-1) : x + kHalfWidth > PictureEdge(1))) {
                    b.ring = 1;
                    b.outWho = static_cast<int8_t>(p);
                    b.outSide = static_cast<int8_t>(end);
                    b.since = 0;
                    b.fx = x * 256;
                    b.fy = Word(sfiii3::kPlayer[p] + sfiii3::kY) * 256;
                    b.vx = end * kFlungAcross;
                    b.vy = kFlungUp;
                    if (p == 1) {
                        b.won++;
                        if (b.won > FeatureValue("ringout_best") && !RunningAhead()) {
                            SetFeatureValue("ringout_best", std::min<int>(b.won, 99));
                        }
                        // (the player's super art gauge as it is, kept into the next match: MeterFrame)
                        b.meterCount = Ram8(sfiii3::kMeterCount[0]);
                        b.meterFill = Ram8(sfiii3::kGauge[0]);
                    }
                    if (getenv("SFIII3_BATTLE_LOG")) {
                        fprintf(stderr, "battle: frame %u (machine %llu), side %d rung out over the %s end at %d\n", b.frames, static_cast<unsigned long long>(m.frame), p + 1, end < 0 ? "left" : "right", x);
                    }
                    break;
                }
            }
            return false;
        }
        case 1: {
            // (flung up and away, then falling through the floor: held in hit freeze, moved here)
            const uint32_t base = sfiii3::kPlayer[b.outWho];
            if (b.fy > -kGoneBelow * 256) {
                b.fx += b.vx;
                b.fy += b.vy;
                b.vy -= kPull;
            }
            SetRam16(base + sfiii3::kX, static_cast<uint16_t>(b.fx / 256));
            SetRam16(base + sfiii3::kY, static_cast<uint16_t>(b.fy / 256));
            SetRam8(base + sfiii3::kFreeze, 3);

            if (++b.since >= kFallFor) {
                if (b.outWho == 0) {
                    b.over = true; // (the player out: the run is over)
                    b.winner = 1;
                    b.overAt = b.frames;
                    return true;
                }
                b.ring = 2;
                b.since = 0;
                b.handed = false;
            }
            return false;
        }
        default: break;
        }
        // The way down
        b.since++;

        const uint32_t winner = sfiii3::kPlayer[0];
        if (!b.handed) {
            // (on the old stage: the one out still falling; the winner jumps at kDropJump, once the next match is ready)
            const uint32_t out = sfiii3::kPlayer[b.outWho];
            b.fx += b.vx;
            b.fy = std::max(b.fy + b.vy, -kGoneBelow * 256);
            b.vy -= kPull;
            SetRam16(out + sfiii3::kX, static_cast<uint16_t>(b.fx / 256));
            SetRam16(out + sfiii3::kY, static_cast<uint16_t>(b.fy / 256));
            SetRam8(out + sfiii3::kFreeze, 3);
            // (waits for it, and for the winner to be free to jump: one still in the move that did it, or landing, did not
            // take the jump, which was asked for once, and the way down never went on)
            if (!g_next.ready || (b.since == kDropJump && !CanAct(0))) {
                b.since = std::min<uint16_t>(b.since, kDropJump - 1);
                m.players[0] = 0;
                return false;
            }
            const int y = Word(winner + sfiii3::kY);
            if (b.since > kDropJump + kJumpTaken && y <= 0) {
                b.since = kDropJump - 1; // (no jump came of it: asked for again, the next match's winner down again too)
                m.players[0] = 0;
                return false;
            }
            m.players[0] = b.since >= kDropJump && b.since < kDropJump + 3 ? kUp : 0;
            SetRam8(winner + 3, 1);
            if (b.since >= kDropJump) {
                // (the next match's winner jumps with it, frame for frame: handed over at the top, it is in the same jump
                // there, which the game goes on with and lands)
                const bool up = b.since < kDropJump + 3;
                RunSpare(m, g_next, [up](Machine &spare) {
                    spare.players[0] = up ? kUp : 0;
                    spare.players[1] = 0;
                    SetRam8(sfiii3::kPlayer[0] + 3, 1);
                    SetRam8(sfiii3::kPlayer[1] + 3, 1);
                });
            }
            if (b.since > kDropJump + 4 && y > 0 && y <= b.ringY) {
                // (the top of its jump: handed to the next match, where it is in the picture, a picture's height up)
                const int across = std::clamp(Word(winner + sfiii3::kX) - PictureEdge(-1), kDropInside, m.PictureWidth() - kDropInside);
                m.DrawStageOnly(m.dropOld);
                PlayTimeAfter();
                b.meterCount = Ram8(sfiii3::kMeterCount[0]); // (the gauge as it is at the hand-over: it fills on the way)
                b.meterFill = Ram8(sfiii3::kGauge[0]);
                Promote(m, g_next);
                SetRam16(kPlayTime, b.playTime); // (the next opponent as good as the ring outs so far make it)
                b.meterAt = b.frames; // (and the player's super art gauge as it was, put back the next frame: MeterFrame)
                b.handed = true;
                b.apexX = static_cast<int16_t>(across);
                b.handedY = static_cast<int16_t>(Word(winner + sfiii3::kY)); // (its own jump's top there)
                b.fy = (b.handedY + height) * 256; // (how high it is seen: as high above the next stage as it was above the old)
                b.vy = 0;
                SetRam16(winner + sfiii3::kX, static_cast<uint16_t>(PictureEdge(-1) + across));
                b.raise = height * 256;
                m.dropRaise = height;
                m.dropLift = height;
                m.dropLifted = WinnerObject;
                return true;
            }
            b.ringY = static_cast<int16_t>(y);
            return false;
        }
        // (in the next match: nobody plays (the winner falls by the game's own jump), the camera held where its fighters
        // stand and followed down as the winner falls)
        m.players[0] = m.players[1] = 0;
        SetRam8(sfiii3::kPlayer[1] + 3, 1);
        // (the winner held at the top of its jump there, seen falling from higher up, as the game's jump falls: at the
        // top of its own jump it is let go, and the game's jump lands it)
        if (b.fy > b.handedY * 256) {
            b.vy += kDropPull;
            b.fy = std::max(b.fy - b.vy, b.handedY * 256);
            SetRam8(winner + sfiii3::kFreeze, 2);
            SetRam16(winner + sfiii3::kY, static_cast<uint16_t>(b.handedY));
        }
        const int y = Word(winner + sfiii3::kY);
        const int seen = b.fy > b.handedY * 256 ? b.fy / 256 : y; // (let go: where the game has it)
        m.dropLift = std::max(seen - y, 0);
        const int fallen = b.handedY + height - seen;
        const int32_t follow = std::clamp(height - fallen, 0, height) * 256;
        b.raise += (follow - b.raise) / kDropFollow;
        if (std::abs(follow - b.raise) < 256) {
            b.raise = follow;
        }
        m.dropRaise = b.raise / 256;
        if ((y <= 0 && b.raise == 0 && m.dropLift == 0) || b.since >= kDropMost) {
            m.dropRaise = -1;
            m.dropLift = 0;
            m.dropLifted = nullptr;
            m.dropOld.clear();
            MatchBegins(); // (the fight on the next stage, and the match after it begun)
        }
        return true;
    }
} // namespace

namespace {
// (at speed while the tags' fights are made; and no longer once that is over, however it ends)
void PreparingFast() {
    static bool fast = false;
    const bool want = b.mode == kTeam && b.preparing && !session::Booting();
    if (want != fast) {
        fast = want;
        SetFastForward(want);
    }
}
void ModesFrame(Machine &m) {
    PreparingFast();
    m.hidePanel = false;
    // (the picture before a tag held over the new machine's first frames, and never longer, however this frame goes on:
    // set only by the tag-style fight's frame, it stayed held, the picture frozen for good, when the round was decided,
    // the battle won or the mode left within those frames: a computer's partner brought in as the clock ran out)
    m.holdPicture = b.mode == kTeam && b.tagStyle && b.taggedAt && b.frames - b.taggedAt < kTagHold;
    {
        // (the team battle's CPU difficulty, the board's again once the mode is over)
        static int was = -1;
        const int chosen = b.mode == kTeam ? FeatureValue("team_difficulty") : 0;
        if (chosen > 0) {
            if (was < 0) {
                was = Ram8(kDifficulty);
            }
            SetRam8(kDifficulty, static_cast<uint8_t>(chosen - 1));
        } else if (was >= 0) {
            SetRam8(kDifficulty, static_cast<uint8_t>(was));
            was = -1;
        }
    }
    if (b.mode != kNone && session::InSession()) {
        b.mode = kNone; // (a training session started: the mode is over)
        StageBehind(-1);
    }
    StageForMode(b.mode != kNone ? GuestWanted() : 0);
    if (b.mode == kNone || session::Booting()) {
        return;
    }
    b.frames++;
    SetRam8(sfiii3::kCredits, std::max<uint8_t>(Ram8(sfiii3::kCredits), 2));
    if (b.mode == kEndless) {
        m.hidePanel = true; // (no bars, no clock: the game's panel is its text layer)
    }
    StageBehindOnlyMusic(b.viewer);
    if (b.viewer) {
        m.onlyStage = true; // (with the stage board's stage composed: that alone)
        if (FeatureValue("viewer_stage") != b.viewed) {
            StartViewer(m); // (another stage chosen in the menu: the viewer goes there)
            return;
        }
        if (b.tune == kTuneNone) {
            // (no music: nothing heard, the stage board's nor this board's; after StagesBeforeFrame's choice of voices)
            m.stageSound = false;
            m.board.silenced.fill(true);
        }
    }
    {
        // (the viewer on its way to its stage: run unseen, at speed)
        static bool fast = false;
        const bool want = b.viewer && !StageBehindShown();
        if (want != fast) {
            fast = want;
            SetFastForward(want);
        }
    }
    if ((b.mode == kEndless || b.mode == kRingOut) && Ram8(sfiii3::kClock) > 0 && Ram8(sfiii3::kClock) < 99) {
        SetRam8(sfiii3::kClock, 99); // (no clock: a round is ended by a knock-out, or a ring out)
    }
    // (the viewer's from the first frame its stage is shown: the stage board's fight is on before the unseen one's
    // entrances are over, and until then its camera followed theirs, held at the stage's middle, and could not be moved)
    if (Behind() && (b.started || b.viewer)) {
        StageBehindFrame(m);
    }
    if (b.over) {
        // (the battle won or the run over: said for a while, nobody fighting on; then the mode ends and the menu opens
        // on the page it was started from, for another, the board going on as it is underneath. Online the next tag
        // team battle starts instead, the same frame on both sides (RematchOnline): left alone, the 2P match underneath
        // would go on to a round 2 with the fighters last on, and its winner into arcade mode past the opponent select)
        for (int p = 0; p < Machine::kMaxPlayers; p++) {
            m.players[p] = 0;
        }
        if (g_rounds.next) {
            // (online, a round of the match: the next one put on in its place, with no way back through the board's reset)
            if (!g_next.ready) {
                RunSpareFrames(m, g_next, kSpareFramesAFrame, [](Machine &spare) {
                    g_next.ready = ToRound(spare, static_cast<uint32_t>(g_next.frames), true);
                });
            }
            if (g_next.ready && b.frames - b.overAt >= kShownFor) {
                NextRound(m);
            }
            return;
        }
        if (b.frames - b.overAt > kShownFor + 60) {
            b.mode = kNone;
            StageBehind(-1);
            SetHud({});
            if (b.online) {
                RematchOnline(m);
                return;
            }
            AskMenu();
        }
        return;
    }
    // (the tag style: the tags' fights made, from the machine at character select, before the first fight is seen: at
    // speed and unseen, the machine going on to it meanwhile)
    {
        if (b.mode == kTeam && b.preparing && !g_atChoice.empty()) {
            const auto at = std::chrono::steady_clock::now();
            b.preparing = PrepareTags(m);
            static double spent = 0;
            spent += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - at).count();
            if (!b.preparing && getenv("SFIII3_BATTLE_LOG")) {
                fprintf(stderr, "battle: frame %u, the tags' %zu fights made (%.0f ms)\n", b.frames, g_pairs.size(), spent);
                spent = 0;
            }
        }
        PreparingFast();
    }
    // The first match: the machine at character select kept (where every later match begins), the choice made
    if (!b.started) {
        if (g_atChoice.empty() && Ram8(sfiii3::kSelectState[0]) == 2 && Ram8(sfiii3::kSelectState[1]) == 2) {
            KeepMachine(m, g_atChoice);
        }
        if (g_atChoice.empty()) {
            return;
        }
        // (in survival player 1 chooses its own character, and keeps it)
        const uint16_t mine = m.players[0];
        const bool chooses = b.mode == kSurvival || b.mode == kRingOut;

        const bool fought = ToRound(m, b.frames, !chooses);
        if (chooses) {
            m.players[0] = mine;
        }
        if (fought) {
            b.started = true;
            b.colour = Ram8(sfiii3::kSelectColour[0]);
            b.art = Ram8(sfiii3::kSelectArt[0]);
            if (getenv("SFIII3_BATTLE_LOG")) { // (debugging aid)
                fprintf(stderr, "battle: chose colours %u, super art %u\n", b.colour, b.art);
            }
            if (chooses) {
                b.want[0] = static_cast<uint8_t>(Ram16(sfiii3::kPlayer[0] + 0x3C0) % kCharacterCount);
            }
            MatchBegins();
        }
        return;
    }
    const uint16_t raw[4] = {m.players[0], m.players[1], m.players[2], m.players[3]};
    // A person takes an endless battle's fighter by touching its controls
    for (int p = 0; p < 2; p++) {
        if (b.mode == kEndless && !b.viewer && (m.players[p] & (fight::kSticks | fight::kButtons))) {
            b.touched[p] = b.frames;
        }
        if (Locked()) {
            SetRam8(sfiii3::kPlayer[p] + 3, Person(p) ? 1 : 0); // (0: the computer plays it)
        }
        if (!Person(p)) {
            m.players[p] = 0;
        }
    }
    // Ring out: no health lost; a fighter knocked about at an open end goes over it (WallLift), and once past the
    // picture's edge is out: flung over the end, falling (RingOutFrame)
    if (b.mode == kSurvival || b.mode == kRingOut) {
        MeterFrame(); // (before the ring out's own frame, which returns early on the way down to the next stage)
    }
    if (b.mode == kRingOut && Locked()) {
        for (int p = 0; p < 2; p++) {
            const uint32_t base = sfiii3::kPlayer[p];
            const uint16_t hits = Ram16(base + sfiii3::kHitCount);
            if (hits != b.hits[p]) {
                b.hits[p] = hits;
                b.hitAt[p] = b.frames;
            }
            SetRam8(base + sfiii3::kLife, sfiii3::kFullLife);
        }
        if (RingOutFrame(m)) {
            return;
        }
    }
    if (b.mode == kTeam) {
        RoundMeterFrame();
        // (SFIII3_BATTLE_LIFE=N, for check_online_team.sh: nobody on has more health than that. Here, in the frame, so
        // that a frame run again online has it alike: --poke is put in outside it)
        static const int most = getenv("SFIII3_BATTLE_LIFE") ? atoi(getenv("SFIII3_BATTLE_LIFE")) : 0;
        for (int p = 0; p < 2 && most > 0 && Fought() && !b.decided; p++) {
            const uint8_t life = Ram8(sfiii3::kPlayer[p] + sfiii3::kLife);
            if (life > most && life <= sfiii3::kFullLife) {
                SetRam8(sfiii3::kPlayer[p] + sfiii3::kLife, static_cast<uint8_t>(most));
            }
        }
    }
    if (b.mode == kTeam && b.tagStyle && !b.decided) {
        TagFrame(m, raw);
        // (the picture before the tag kept over its first frames, whose sprites the new machine has not yet made; and
        // from the frame of the tag itself: ModesFrame's own is from before it)
        m.holdPicture = b.taggedAt && b.frames - b.taggedAt < kTagHold;
        for (int p = 0; p < Machine::kMaxPlayers; p++) {
            if ((p >= 2 || Person(p)) && Fought()) {
                m.players[p] = static_cast<uint16_t>(m.players[p] & ~kStart); // (Start is the tag's, not the game's)
            }
        }
    }
    // A round decided: the match is
    if (!b.decided && Locked()) {
        for (int p = 0; p < 2; p++) {
            if (Ram8(sfiii3::kRoundsWon[p]) > b.wins[p]) {
                Decided(p);
                break;
            }
        }
    }
    // The next match made ready on the spare, a few frames a frame, and put in this one's place when its knock-out
    // has played
    if (b.decided && !b.over) {
        if (!g_next.ready) {
            RunSpareFrames(m, g_next, kSpareFramesAFrame, [](Machine &spare) {
                g_next.ready = ToRound(spare, static_cast<uint32_t>(g_next.frames), true);
            });
        }
        const uint32_t shown = kShownFor;
        if (g_next.ready && b.frames - b.decidedAt >= shown) {
            if (getenv("SFIII3_BATTLE_LOG")) {
                fprintf(stderr, "battle: frame %u, the next match on (its machine run %d frames), %d %d\n", b.frames, g_next.frames, b.want[0], b.want[1]);
            }
            if (b.mode == kRingOut) {
                PlayTimeAfter();
            }
            Promote(m, g_next);
            if (b.mode == kRingOut) {
                SetRam16(kPlayTime, b.playTime);
                if (b.won > 0) {
                    b.meterAt = b.frames; // (the player's gauge kept, as survival keeps it: MeterFrame)
                }
            }
            b.decided = false;
            MatchBegins();
        }
    }
}

} // namespace

void BattleBeforeFrame(Machine &m) {
    // (SFIII3_BATTLE_TIMES=1: the time the modes' own work takes each frame, the spares' frames among it, every frame
    // over 2 ms told, and a summary at each 600th: checkmodes.sh reads it)
    static const bool timed = getenv("SFIII3_BATTLE_TIMES") != nullptr;
    if (!timed) {
        ModesFrame(m);
        return;
    }
    static double most = 0, total = 0, mostFrame = 0;
    static uint32_t counted = 0, over = 0;
    static std::chrono::steady_clock::time_point last{};
    const auto at = std::chrono::steady_clock::now();
    // (and the whole frame before this one, the machine's own and the port's: from the last call to this, unthrottled
    // headless, not counted while at speed)
    const double frame = last.time_since_epoch().count() ? std::chrono::duration<double, std::milli>(at - last).count() : 0;
    const bool fastBefore = FastForward();
    const uint64_t sparesBefore = SpareFramesRun();
    static uint64_t sparesShown = 0;
    ModesFrame(m);
    const auto end = std::chrono::steady_clock::now();
    last = end;
    const double ms = std::chrono::duration<double, std::milli>(end - at).count();
    if (b.mode == kNone || session::Booting() || fastBefore || FastForward()) {
        return;
    }
    mostFrame = std::max(mostFrame, frame);
    sparesShown += SpareFramesRun() - sparesBefore; // (spares' frames run in a frame shown)
    if (frame > 12.0) {
        fprintf(stderr, "battle frame time: frame %u, %.2f ms\n", b.frames, frame);
    }
    most = std::max(most, ms);
    total += ms;
    counted++;
    if (ms > 2.0) {
        over++;
        int made = 0;
        for (const Pair &pair : g_pairs) {
            made += pair.spare.ready;
        }
        fprintf(stderr, "battle time: frame %u, %.2f ms (tag fights made %d of %zu, next %d)\n", b.frames, ms, made, g_pairs.size(),
                !g_next.state.empty() && !g_next.ready);
    }
    if (counted % 600 == 0) {
        fprintf(stderr, "battle times: %u frames, %.3f ms on average, %.2f the most, %u over 2 ms; whole frames %.2f ms at most; %llu spare frames in them\n",
                counted, total / counted, most, over, mostFrame, static_cast<unsigned long long>(sparesShown));
    }
}

// What the modes show over the picture, as the CPS-2 ports' (cps2recomp's fight/battle.cpp) show it: the score at the
// top all the while (survival, the ring out), the count at the end; under each team's bars who of it is still to come
// (the tag style: the others, with their health), and the labels of who is on (the tag-team modes)
void BattleHud(Machine &m, std::vector<HudLine> &lines) {
    char text[64];
    // (the ends of the bars' part of the picture: a wide one's bars stay in the board's middle)
    const float width = static_cast<float>(std::max(m.PictureWidth(), 1));
    const float barsLeft = (static_cast<float>(m.WideMargin()) + 0.02f * 384.0f) / width, barsRight = 1.0f - barsLeft;
    switch (b.mode) {
    case kSurvival:
    case kRingOut: {
        const bool ring = b.mode == kRingOut;
        if (!b.over) {
            snprintf(text, sizeof(text), ring ? "Ring outs: %u" : "Beaten: %u", b.won);
            lines.push_back({0.5f, 0.21f, 0, text});
            break;
        }
        lines.push_back({0.5f, 0.36f, 0, ring ? "RING OUT" : "SURVIVAL OVER"});
        snprintf(text, sizeof(text), ring ? "Ring outs: %u" : "Opponents beaten: %u", b.won);
        lines.push_back({0.5f, 0.46f, 0, text});
        snprintf(text, sizeof(text), "Best: %d", std::max<int>(b.won, FeatureValue(ring ? "ringout_best" : "survival_best")));
        lines.push_back({0.5f, 0.54f, 0, text});
        break;
    }
    case kTeam:
        if (b.online && RoundsToWin() > 1) {
            // (the match's rounds: the count all the while, and the name of the one begun)
            snprintf(text, sizeof(text), "Rounds: %d - %d", g_rounds.won[0], g_rounds.won[1]);
            lines.push_back({0.5f, 0.21f, 0, text});
            if (!b.over && g_rounds.shownFrom && b.frames - g_rounds.shownFrom < kRoundNameFor) {
                const bool last = g_rounds.won[0] == RoundsToWin() - 1 && g_rounds.won[1] == RoundsToWin() - 1;
                snprintf(text, sizeof(text), "ROUND %d", g_rounds.won[0] + g_rounds.won[1] + 1);
                lines.push_back({0.5f, 0.36f, 0, last ? "FINAL ROUND" : text});
            }
        }
        if (b.over) {
            const bool people = FeatureValue("team_opponent") == 1 || PeopleStyle();
            lines.push_back({0.5f, 0.26f, 0, b.winner < 0 ? "DRAW" : b.winner == 0 ? (people ? "TEAM 1 WINS" : "YOUR TEAM WINS") :
                                                                               (people ? "TEAM 2 WINS" : "CPU TEAM WINS")});
            break;
        }
        for (int side = 0; side < 2; side++) {
            std::string line;
            for (int n = 0; n < b.size; n++) {
                const char *name = kCharacters[b.member[side][n] % kCharacterCount];
                if (b.tagStyle) {
                    if (n == b.next[side]) {
                        continue;
                    }
                    char health[16];
                    if (b.kept[side][n] > 0) {
                        snprintf(health, sizeof(health), " %d%%", std::max(1, b.kept[side][n] * 100 / sfiii3::kFullLife));
                    } else {
                        snprintf(health, sizeof(health), " down");
                    }
                    line += std::string(line.empty() ? "" : "  ") + name + health;
                } else if (n > b.next[side]) {
                    line += std::string(line.empty() ? "Next: " : ", ") + name;
                }
            }
            if (!line.empty()) {
                lines.push_back({side == 0 ? barsLeft : barsRight, kTeamLinesY, side == 0 ? -1 : 1, line});
            }
            if (PadOf(side, b.next[side]) >= 0) {
                lines.push_back({side == 0 ? barsLeft : barsRight, kLabelY, side == 0 ? -1 : 1, "P" + std::to_string(PadOf(side, b.next[side]) + 1)});
            }
        }
        break;
    default: break; // (endless: nothing over it)
    }
}

// ... and once the round is decided, the game past its fight: the mode's result, while it is said
void BattleEndHud(Machine &m, std::vector<HudLine> &lines) {
    if (b.over) {
        BattleHud(m, lines);
    }
}

void BattleState(Archive &ar) {
    ar.Mark(0x4241544C); // BATL
    ar.Pod(b);
    ar.Vec(g_atChoice);
    ar.Vec(g_next.state);
    ar.Pod(g_next.ready);
    ar.Pod(g_next.frames);
    if (ar.version == 0 || ar.version >= 9) { // (0: this build's own)
        ar.Pod(g_rounds);
    } else {
        g_rounds = {}; // (a state from before the online rounds)
    }
}

void RegisterBattle(Game &game) {
    std::vector<const char *> fighters = {"Random"};
    for (const char *name : kCharacters) {
        fighters.push_back(name);
    }
    // (records kept with the features; the numbers are their choices)
    static std::vector<std::string> numbers;
    if (numbers.empty()) {
        numbers.reserve(100);
        for (int n = 0; n < 100; n++) {
            numbers.push_back(std::to_string(n));
        }
    }
    std::vector<const char *> counts;
    for (const std::string &number : numbers) {
        counts.push_back(number.c_str());
    }

    game.commands.push_back({"survival_start", "Survival", "Start",
                             "Choose a character; then one opponent after another, each on a knock-down. Your health is what the "
                             "fight before left you, and a little back. Over the first time you go down.",
                             StartSurvival});
    game.features.push_back({"survival_best", "Survival", "Best", "The most opponents beaten in one survival. (Left puts it back.)",
                             kFeatureOwn, counts});

    game.commands.push_back({"ringout_start", "Ring out", "Start",
                             "Choose a character. Nobody loses health: the ends of a stage are open, and a fighter knocked over "
                             "one falls. Knock your opponent out and you jump down to the next stage; over when you fall. The ring outs so "
                             "far are shown at the top.",
                             StartRingOut});
    game.features.push_back({"ringout_best", "Ring out", "Best", "The most ring outs in one go. (Left puts it back.)",
                             kFeatureOwn, counts});
    RegisterLifts(kWallLift, std::size(kWallLift));

    game.commands.push_back({"endless_start", "Endless battle", "Start",
                             "Two fighters played by the game: no bars, no clock, and the one knocked down is replaced. Press "
                             "anything to take a fighter over; ten idle seconds give it back.",
                             StartEndless});
    game.features.push_back({"endless_one", "Endless battle", "Fighter 1", "Who is on player 1's side: someone new each time, or always the same.",
                             kFeatureMenuChoices, fighters});
    game.features.push_back({"endless_two", "Endless battle", "Fighter 2", "Who is on player 2's side: someone new each time, or always the same.",
                             kFeatureMenuChoices, fighters});
    static std::vector<std::string> stageNames;
    if (stageNames.empty()) {
        for (const char *name : kCharacters) {
            stageNames.push_back(std::string(name) + "'s");
        }
    }
    std::vector<const char *> stages = {"Scroll", "Shuffle"};
    for (const std::string &name : stageNames) {
        stages.push_back(name.c_str());
    }
    for (const char *name : GuestStageNames()) { // (then New Generation's and 2nd Impact's, as training's Stage row has them)
        stages.push_back(name);
    }
    game.features.push_back({"endless_stage", "Endless battle", "Stages",
                             "Where they fight. Scroll: the stages go by, one after another, and the fighters are carried along. "
                             "Shuffle: a stage that fades into another every so often. Or one stage: 3rd Strike's, or New "
                             "Generation's or 2nd Impact's (their sets beside this one's, sfiiin and sfiii2n, .zip or .7z).",
                             kFeatureMenuChoices, stages});
    game.features.push_back({"endless_shuffle", "Endless battle", "Shuffle every", "Shuffle: how long they fight on a stage before it fades "
                             "into another.", 0, {"1 minute", "2 minutes", "3 minutes", "5 minutes", "10 minutes"}});
    game.features.push_back({"endless_scroll", "Endless battle", "Scroll speed", "Scroll: how fast the stages go by.", 0, {"Slow", "Medium", "Fast"}});
    game.features.push_back({"endless_between", "Endless battle", "Between stages",
                             "Scroll: how one stage gives way to the next. Continuous: the next comes in from the right as the one "
                             "crossed goes out to the left, with no break. Fade: the one crossed fades out, and the next fades in.",
                             0, {"Continuous", "Fade"}});

    game.commands.push_back({"viewer_start", "Stage viewer", "Start", "A stage with nobody on it and no panel, to look at and listen to.",
                             StartViewer});
    {
        static std::vector<const char *> viewerStages;
        viewerStages.assign(1, "Infinite");
        for (const uint8_t stage : kViewerOwn) {
            viewerStages.push_back(stageNames[stage].c_str());
        }
        for (const char *name : GuestStageNames()) {
            viewerStages.push_back(name);
        }
        game.features.push_back({"viewer_stage", "Stage viewer", "Stage",
                                 "Infinite: every one of 3rd Strike's stages in turn, each scrolling to its end and fading into the "
                                 "next, with its own tune. Or one stage: 3rd Strike's, or New Generation's or 2nd Impact's (their sets "
                                 "beside this one's, sfiiin and sfiii2n, .zip or .7z). Changing it while viewing goes to the new one.",
                                 kFeatureMenuChoices, viewerStages});
        game.features.push_back({"viewer_scroll", "Stage viewer", "Scrolling",
                                 "How the viewer moves across the stage: with the stick, or by itself from one end to the other and "
                                 "back (Infinite: always onwards).",
                                 0, {"With the stick", "Slow", "Medium", "Fast"}});
        // (another stage's tune is not offered: the stage board's own music is what is heard, and the unseen fight's
        // played on another stage was silent, its music's voices not told from its effects')
        game.features.push_back({"viewer_music", "Stage viewer", "Music",
                                 "The stage's own tune (Infinite: each stage's), or none. Taken when the viewer is started.", 0,
                                 {"The stage's own", "None"}});
    }
    game.commands.push_back({"team_start", kTeamPage, "Start",
                             "Each side's fighters come on one at a time, in the order below. The one knocked down is out, and "
                             "the next of that side comes on with full health; the winner stays on with the health it has left, "
                             "and a little back. Over when a side has nobody left.",
                             StartTeam});
    game.features.push_back({"team_style", kTeamPage, "Style",
                             "Tag: each fighter has its own health; the left trigger (or Start) tags the next one in whenever "
                             "yours can act, and when a fighter's health runs out the next comes in. Resting fighters keep the "
                             "health they had. The match is over when a team has nobody left. Knock-out: one fighter of each team "
                             "at a time, the next coming on when one is knocked out.",
                             0, {"Tag", "Knock-out"}});
    game.features.push_back({"team_size", kTeamPage, "Fighters", "How many fighters each team has.", 0, {"2", "3"}});
    game.features.push_back({"team_opponent", kTeamPage, "Team 2",
                             "Who plays the second team: the CPU (the game), or player 2. (With \"Tag team\" below, that says who plays.)",
                             0, {"CPU", "Player 2"}});
    game.features.push_back({"team_difficulty", kTeamPage, "CPU difficulty",
                             "How well the CPU's team fights, 1 (easiest) to 8 (hardest), or as the board is set (the Board page).", 0,
                             {"As the board is set", "1 (easiest)", "2", "3", "4", "5", "6", "7", "8 (hardest)"}});
    {
        static std::vector<const char *> teamStages = {"Random"};
        teamStages.insert(teamStages.end(), stages.begin() + 2, stages.end());
        game.features.push_back({"team_stage", kTeamPage, "Stage", "Where the teams fight, from the first fight to the last: "
                                 "3rd Strike's, or New Generation's or 2nd Impact's (their sets beside this one's, sfiiin and sfiii2n, .zip or .7z).",
                                 kFeatureMenuChoices, teamStages});
    }
    static const char *const kOrder[kMost] = {"first", "second", "third"};
    static std::string titles[2][kMost], helps[2][kMost], artNames[2][kMost], artTitles[2][kMost], artHelps[2][kMost];
    static const char *const kNames[2][kMost] = {{"team_1_1", "team_1_2", "team_1_3"}, {"team_2_1", "team_2_2", "team_2_3"}};
    for (int side = 0; side < 2; side++) {
        for (int n = 0; n < kMost; n++) {
            titles[side][n] = "Team " + std::to_string(side + 1) + ", " + kOrder[n];
            helps[side][n] = std::string("Team ") + std::to_string(side + 1) + "'s " + kOrder[n] + " fighter on" +
                             (n == 2 ? " (with three fighters a team)" : "") + ": someone at random, or this one.";
            game.features.push_back({kNames[side][n], kTeamPage, titles[side][n].c_str(), helps[side][n].c_str(),
                                     kFeatureMenuChoices, fighters});
            artNames[side][n] = std::string(kNames[side][n]) + "_art";
            artTitles[side][n] = titles[side][n] + ": super art";
            artHelps[side][n] = std::string("The super art Team ") + std::to_string(side + 1) + "'s " + kOrder[n] +
                                " fighter takes at character select: I, II or III, as listed there for that character.";
            game.features.push_back({artNames[side][n].c_str(), kTeamPage, artTitles[side][n].c_str(), artHelps[side][n].c_str(), 0,
                                     {"I", "II", "III"}});
        }
    }
    game.features.push_back({"tag_team", kTeamPage, "Tag team",
                             "In the team battle, each fighter of a team played by a person of its own. Co-op: players 1 and 2 are one team "
                             "against the computer's. 2 vs 2: players 1 and 3 against players 2 and 4. A team's panel is whoever's fighter is on "
                             "(in a team of three, the third is the first person's again), and in the tag style the partner tags in with "
                             "their left trigger. The labels under the bars say who is on.",
                             0, {"Off", "Co-op vs. computer", "2 vs 2"}});
}

// Online (port/netplay.h, Port::OnlineEvent): a mode started on both machines before the same frame, with the same dice:
// 0 Versus (the mode ended, the board started again), 2 the tag team battle; both teams people's, the stage 3rd Strike's
// own (another game's is drawn by a machine of that game's, which a joining player may not have)
bool StartBattleOnline(Machine &machine, int mode, uint32_t seed) {
    if (mode == 0) {
        EndBattle();
        machine.Reset();
        return true;
    }
    if (mode != 2) {
        return false;
    }
    SetFeatureForNow("team_opponent", 1);
    SetFeatureForNow("tag_team", 0);
    if (FeatureValue("team_stage") > kCharacterCount) {
        SetFeatureForNow("team_stage", 0);
    }
    g_onlineSeed = seed | 1;
    StartTeam(machine);
    return true;
}

// The fighter a player is in the match as (Game::fighterName, the Display page's Side art), by the name of the
// portraits the side art makes at character select: from the match's loading (its state 1, at the VS screen, the
// records' characters set) to its end, with a side locked in (one against the computer: only that side's lock is 0xFF)
const char *FighterName(int player) {
    const unsigned one = Ram16(sfiii3::kPlayer[player & 1] + 0x3C0);
    if ((Ram8(sfiii3::kLocked[0]) != 0xFF && Ram8(sfiii3::kLocked[1]) != 0xFF) || Ram8(sfiii3::kMatchState) == 0 ||
        one >= static_cast<unsigned>(kCharacterCount)) {
        return nullptr;
    }
    return kCharacters[one];
}

// What a replay's row says of a match (Game::matchLabel): the two characters on, by their records
std::string MatchLabel() {
    const unsigned one = Ram16(sfiii3::kPlayer[0] + 0x3C0), two = Ram16(sfiii3::kPlayer[1] + 0x3C0);
    if (one >= static_cast<unsigned>(kCharacterCount) || two >= static_cast<unsigned>(kCharacterCount)) {
        return {};
    }
    return std::string(kCharacters[one]) + " vs " + kCharacters[two];
}

} // namespace cps3recomp
