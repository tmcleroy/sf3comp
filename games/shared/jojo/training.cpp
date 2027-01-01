// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy
//
// Training mode for the JoJo games: the toolkit's session (fight/session.h) told where the game keeps things (the game's
// facts, facts.h) and what each player does each frame, read from the players' records after the frame. Hit boxes as the
// game's own collision test reads them (its routine at 0x06136B30 in JoJo's Venture, the test at 0x06136CB8): a record
// points to its table of box sets (+0xCC), picked by the word at +0xAC, 16 bytes a set (word 0 the attack box's number,
// words 2, 3 and 4 the three hurt boxes', word 5 the body's); and to its table of boxes (+0xD4), 8 bytes a box: x,
// width, y and height, from the record's place (x across, y up from the floor), mirrored when its facing byte (+0x0D) is
// not 0. The Stands' records are tested the same way.
#include "training.h"

#include "facts.h"
#include "fight.h"
#include "game.h"
#include "session.h"
#include "state.h"
#include "system.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace cps3recomp {

namespace {
    using jojo::TheFacts;

    // In a record (JoJo's Venture's; Heritage for the Future's the same)
    constexpr uint32_t kFacing = 0x0D;   // byte: 0 facing left (the boxes as they are), else facing right (mirrored)
    constexpr uint32_t kStandOn = 0x36;  // byte (a player's): its Stand is out
    constexpr uint32_t kX = 0x5C, kY = 0x60; // signed words: in the stage, y up from the floor
    constexpr uint32_t kAnimation = 0x90; // long: the move's first animation frame (a frame record in the program)
    constexpr uint32_t kSet = 0xAC;      // word: the box set of this frame (its animation frame's word at +0x0C)
    constexpr uint32_t kFlags = 0xB0;    // byte: 0x80 standing free, 0x20 in a move (from its first frame to its last; in
                                         // Heritage for the Future not through the hit stop of its hit)
    constexpr uint32_t kMoving = 0xB2;   // byte: 1 from a move's first frame until its recovery
    constexpr uint32_t kPhase = 0xB9;    // byte: 0x0A in some moves' startup, 3 through their recovery, else 0
    constexpr uint32_t kSets = 0xCC;     // long: the box sets
    constexpr uint32_t kBoxes = 0xD4;    // long: the boxes
    constexpr uint32_t kGuarding = 0xE5; // byte: 0 while the reaction is to a guarded hit, 1 to a hit
    constexpr uint32_t kReaction = 0xE6; // byte: not 0 while reeling from a hit or a guarded one
    constexpr uint32_t kGauge = 0x110;   // long: the player's super gauge, 36 bytes a player (the record's +0x12 its number)
    // In the super gauge: the fill (a byte, 104 a level) and the levels (a byte): the game stops at 10 levels and the
    // fill at 104 (0x0613B3D8 in JoJo's Venture)
    constexpr uint32_t kGaugeFill = 0x1E, kGaugeLevels = 0x1F;
    constexpr uint8_t kFillLevel = 104, kMostLevels = 10;
    // ... and the rounds the player has won in this match (a byte: 0 again as the next match begins)
    constexpr uint32_t kGaugeWins = 0x1C;
    // The settings EEPROM's byte of the 2P max round (settings.cpp): 0, 1 or 2 for one, three or five rounds
    constexpr uint32_t kTwoPlayerRounds = 0x17;
    constexpr uint8_t kModeMatch = 3; // the mode byte (facts.h) while a match is fought

    struct State {
        uint16_t health[2] = {};
        uint8_t freeze[2] = {};
    } g;

    int16_t Signed16(uint32_t address) {
        return static_cast<int16_t>(Ram16(address));
    }
    uint32_t Player(int p) {
        return TheFacts().player[p];
    }
    bool InProgram(uint32_t address) {
        return address >= 0x06000000 && address < 0x07000000;
    }
    // A record's box set now (0: none)
    uint32_t SetOf(uint32_t base) {
        const uint32_t sets = Ram32(base + kSets);
        return InProgram(sets) && InProgram(Ram32(base + kBoxes)) ? sets + 16 * Ram16(base + kSet) : 0;
    }
    bool AttackOut(uint32_t base) {
        const uint32_t set = SetOf(base);
        return set && Peek16(set) != 0;
    }
    bool StandOut(int p) {
        return TheFacts().stand[p] && Ram8(Player(p) + kStandOn) != 0;
    }

    // A box of a record's, in the stage (none: number 0)
    bool StageBoxOf(uint32_t base, uint16_t number, fight::BoxKind kind, fight::StageBox &box) {
        if (number == 0) {
            return false;
        }
        const uint32_t at = Ram32(base + kBoxes) + 8u * number;
        const int bx = static_cast<int16_t>(Peek16(at)), w = Peek16(at + 2), by = static_cast<int16_t>(Peek16(at + 4)), h = Peek16(at + 6);
        if (w == 0 || h == 0 || w > 1000 || h > 1000) {
            return false;
        }
        const int x = Signed16(base + kX), y = Signed16(base + kY);
        const int left = Ram8(base + kFacing) == 0 ? x + bx : x - bx - w;
        box = {kind, left + w / 2, y + by + h / 2, w / 2, h / 2};
        return true;
    }
    void BoxesOf(uint32_t base, int player, std::vector<HudBox> &boxes) {
        const uint32_t set = SetOf(base);
        if (!set) {
            return;
        }
        const jojo::Facts &f = TheFacts();
        const int cameraX = Signed16(f.cameraX);
        // (the camera's height goes round in 512: Heritage for the Future's reads 252 and 764 by turns, at rest)
        const int cameraY = f.cameraY ? ((Ram16(f.cameraY) - f.cameraYRest + 256) & 511) - 256 : 0;
        struct One {
            uint32_t word;
            fight::BoxKind kind;
        };
        static const One kOrder[] = {{10, fight::BoxKind::Push}, {4, fight::BoxKind::Hurt}, {6, fight::BoxKind::Hurt},
                                     {8, fight::BoxKind::Hurt}, {0, fight::BoxKind::Attack}};
        for (const One &one : kOrder) {
            fight::StageBox box;
            if (StageBoxOf(base, Peek16(set + one.word), one.kind, box)) {
                HudBox shown = fight::ToPicture(box, cameraX, cameraY, f.floorLine);
                shown.kind = one.kind == fight::BoxKind::Attack ? kHudAttack : one.kind == fight::BoxKind::Push ? kHudPush : kHudHurt;
                shown.player = static_cast<int8_t>(player);
                boxes.push_back(shown);
            }
        }
    }

    void Hud(Machine &, std::vector<HudLine> &, std::vector<HudBox> &boxes) {
        if (!FeatureOn("hit_boxes")) {
            return;
        }
        for (int p = 0; p < 2; p++) {
            BoxesOf(Player(p), p, boxes);
            if (StandOut(p)) {
                BoxesOf(TheFacts().stand[p], p, boxes);
            }
        }
    }

    // After a frame: what each player did in it, for the session
    void ReadSteps() {
        const jojo::Facts &f = TheFacts();
        for (int p = 0; p < 2; p++) {
            const uint32_t base = Player(p);
            const uint8_t freeze = Ram8(base + TheFacts().freeze);
            const bool reeling = Ram8(base + kReaction) != 0;
            // (a hit or a guarded one: the hit stop starting on a player reeling)
            if (reeling && freeze != 0 && g.freeze[p] == 0) {
                session::Contact(p, Ram8(base + kGuarding) == 0);
            }
            g.freeze[p] = freeze;
            const uint16_t health = Ram16(f.health[p]);
            if (health < g.health[p]) {
                session::Hit(p, g.health[p] - health, Ram8(base + kGuarding) == 0);
            }
            g.health[p] = health;
        }
        for (int p = 0; p < 2; p++) {
            const uint32_t base = Player(p);
            fight::StepView view;
            const bool reeling = Ram8(base + kReaction) != 0;
            view.control = reeling ? fight::StepView::Reeling : fight::StepView::Own;
            view.frozen = Ram8(base + TheFacts().freeze) != 0;
            view.attacking = (Ram8(base + kFlags) & 0x20) != 0 || Ram8(base + kMoving) != 0 || Ram8(base + kPhase) != 0;
            view.jumping = Signed16(base + kY) > 0;
            view.attackOut = AttackOut(base) || (StandOut(p) && AttackOut(f.stand[p]));
            view.canAct = !reeling && !view.attacking && !view.jumping && !view.frozen;
            session::Step(p, view);
        }
    }
} // namespace

bool TrainingInRound() {
    const jojo::Facts &f = TheFacts();
    return f.roundStep && Ram8(f.roundStep) == 1 && (Ram8(f.joined) & 3) != 0;
}

void TrainingBeforeFrame(Machine &m) {
    const jojo::Facts &f = TheFacts();
    if (TrainingInRound()) {
        for (int p = 0; p < 2; p++) {
            // (nobody knocked out in a session: health back to full below a quarter)
            const uint16_t most = Ram16(f.health[p] + 2);
            if (session::NoKnockOut() && Ram16(f.health[p]) < most / 4) {
                SetRam16(f.health[p], most);
            }
            g.health[p] = Ram16(f.health[p]); // (as the cheats and this left it: only the frame's own damage is a hit)
        }
        if (session::NoClock() && f.clock) {
            SetRam8(f.clock, 99);
        }
        if (session::InSession() && FeatureOn("gauge_refill")) {
            for (int p = 0; p < 2; p++) {
                const uint32_t gauge = Ram32(Player(p) + kGauge);
                if (gauge >= 0x02000000 && gauge < 0x02080000) {
                    SetRam8(gauge + kGaugeLevels, kMostLevels);
                    SetRam8(gauge + kGaugeFill, kFillLevel);
                }
            }
        }
    }
    session::BeforeFrame(m);
}

void TrainingAfterFrame(Machine &m) {
    if (TrainingInRound()) {
        ReadSteps();
    }
    session::Frame(m);
}

void TrainingState(Archive &ar) {
    ar.Pod(g);
    session::State(ar);
}

// Online sets and win streaks (runtime/game.h): a match of the board's own between two people, from the rounds each
// has won (the gauge's byte, counted 1 and 2 at the two knock-outs of a two-round match in both games, 0 again as the
// next begins) against the rounds the board's 2P max round setting makes a match; not in training, against the
// computer or out of a match
static int MatchResult() {
    const jojo::Facts &f = TheFacts();
    Machine *m = TheMachine();
    if (!m || !f.mode || session::InSession() || Ram8(f.mode) != kModeMatch || (Ram8(f.joined) & 3) != 3) {
        return -1;
    }
    const uint8_t setting = m->eeprom.words[kTwoPlayerRounds / 4] >> ((3 - kTwoPlayerRounds % 4) * 8) & 0xFF;
    const int need = setting == 0 ? 1 : setting == 2 ? 3 : 2;
    for (int p = 0; p < 2; p++) {
        const uint32_t gauge = Ram32(Player(p) + kGauge);
        if (gauge >= 0x02000000 && gauge < 0x02080000 && Ram8(gauge + kGaugeWins) >= need) {
            return p + 1;
        }
    }
    return 0;
}

// What an object of the frame is, for the scene export's parts (Game::scenePart), by its palette: each side has 25 of its
// own, the fighter's, its Stand's and what they flash in (player 1's from 0x11, player 2's from 0x2A); from 0x43 the shadows
// and sparks; from 0x50 the stage's, and what a super puts in the stage's place. The panel is the text layer, not objects
int ScenePartOf(const uint32_t *words, bool guest) {
    const uint32_t palette = words[0] & 0x1FF;
    if (guest || (words[2] & 3) == 0) { // (a guest stage's, or a tilemap)
        return kPartStage;
    }
    if (palette >= 0x11 && palette < 0x2A) {
        return kPartPlayer1;
    }
    if (palette >= 0x2A && palette < 0x43) {
        return kPartPlayer2;
    }
    return palette >= 0x50 ? kPartStage : kPartOther;
}

void RegisterTraining(Game &game) {
    game.scenePart = ScenePartOf;
    const jojo::Facts &f = TheFacts();
    session::Description d;
    d.player[0] = f.player[0];
    d.player[1] = f.player[1];
    d.x = kX;
    d.credits = f.credits;
    d.fighting = TrainingInRound;
    d.healthOf = [](int p) -> unsigned { return Ram16(TheFacts().health[p]); };
    d.healthMost = [](int p) -> unsigned { return Ram16(TheFacts().health[p] + 2); };
    d.setHealth = [](int p, unsigned health) { SetRam16(TheFacts().health[p], static_cast<uint16_t>(health)); };
    // (not before the board's start-up is over: the byte is not cleared until then, and the session would take both players
    // to have come in at once)
    d.joined = [](int p) {
        const Machine *m = TheMachine();
        return m && m->frame >= TheFacts().opening && (Ram8(TheFacts().joined) >> p & 1) != 0;
    };
    d.chosen = [](int p) { return (Ram8(TheFacts().chosen) >> p & 1) != 0; };
    d.choosing = [] {
        const jojo::Facts &facts = TheFacts();
        return !TrainingInRound() && (Ram8(facts.joined) & 3) != 0 && (Ram8(facts.chosen) & 3) != 3;
    };
    d.facingLeft = [](int p) { return Ram8(Player(p) + kFacing) == 0; };
    d.hud = Hud;
    d.features.push_back({"hit_boxes", session::kPage, "Hit boxes",
                          "Each fighter's boxes over the picture, and its Stand's: blue where it can be hit, red where it hits, green "
                          "its body."});
    d.ownAids.push_back("hit_boxes");
    d.features.push_back({"gauge_refill", session::kPage, "Gauge refills", "Both players' super gauge kept full: its ten levels."});
    d.ownAids.push_back("gauge_refill");
    // The dummy's guard: player 1's move starting or able to hit, near enough; standing against an attack from the air
    d.guardView = [](Machine &, bool &inRange, bool &standing) {
        const fight::Doing one = session::Now(0);
        const int dx = std::abs(Signed16(Player(0) + kX) - Signed16(Player(1) + kX));
        inRange = (one == fight::Doing::Startup || one == fight::Doing::Active) && dx < 260;
        standing = Signed16(Player(0) + kY) > 0;
    };
    session::Register(d);
    game.matchResult = MatchResult;
}

} // namespace cps3recomp
