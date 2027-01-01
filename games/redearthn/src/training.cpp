// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy
//
// Red Earth's training mode, for versus (a match between two players: the bosses of its one-player game are not in
// it), through the toolkit's fight session (fight/session.h), the same one the SF3 and JoJo games use. Every fact here
// was found in this set (redearthn) by tracing RAM through a two-player match of Leo against Mai Ling (player 1
// walking in, jabbing and jumping, player 2 standing or holding back), and the boxes from the game's own collision
// code, as said beside each.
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
    // The two fighters' records, 0x280 bytes each: player 1's x word (+0x0C) found by walking it right, the other's
    // 0x280 on; each record's long at +0x40 points to the other's
    constexpr uint32_t kPlayer[2] = {0x0206A784, 0x0206AA04};
    // In a record
    constexpr uint32_t kReeling = 0x09;   // byte: 1 while reeling from a hit or a guarded one
    constexpr uint32_t kX = 0x0C, kY = 0x10; // signed words: in the stage, y up from the floor (0 to 97 in a jump)
    constexpr uint32_t kCharacter = 0x4A; // word: the character (its boxes' and box lists' block)
    // word: bit 0x1000 set facing right (the boxes' x as they are; clear, mirrored), 0x0800 the same for y. Read by the
    // collision test 0x06031284
    constexpr uint32_t kFlip = 0x62;
    // byte: the boxes are scaled (the collision test's: x by the byte at +0x68, y by +0x69, over 64)
    constexpr uint32_t kScaled = 0x66, kScaleX = 0x68, kScaleY = 0x69;
    constexpr uint32_t kList = 0x88;      // word: this frame's box list (its frame record's word +8)
    // byte: the attack's number while its boxes can hit (its frame record's byte +0x0C: a jab's 1 and 2 on the frames it
    // hit on), 0 else: its list names attack boxes from the move's first frame on
    constexpr uint32_t kAttacking = 0x8C;
    constexpr uint32_t kFree = 0xAA;      // byte: 2 standing free, 1 in the air, 0 in a move or reeling
    constexpr uint32_t kFreeze = 0xB8;    // byte: frames of hit stop left (10 from a jab landing, on both)
    constexpr uint32_t kHealth = 0xBC;    // word: the health (0x0206A840 the cheats' player 1's)
    constexpr uint32_t kGuard = 0xC7;     // byte: 2 guarding (from the guard's start to the end of its reeling), else 0
    constexpr uint32_t kWins = 0x152;     // byte: the rounds this player has won in this match (0 again at the next)
    // A character's box lists: 16 bytes each, 512 a character, from the long at kListBase (the routine 0x06032058); a
    // list's eight words are box numbers, of the kinds 0 to 7: 0, 1 and 2 the hurt boxes (head, body, legs: the three
    // tests of 0x06030E60 against the attacker's), 3 the body (the push), 6 and 7 the attack boxes
    constexpr uint32_t kListBase = 0x020029EC;
    // A character's boxes (0x06032072): 0x4000 bytes a character, 128 boxes of 16 bytes a kind; a box's words +0 and +2
    // the centre's x and y from the fighter's, its bytes +4 and +5 the half width and half height
    constexpr uint32_t kBoxes = 0x06768000;
    // The game's variables (traced through the same match)
    constexpr uint32_t kCredits = 0x02000A10;
    constexpr uint32_t kJoinedBits = 0x020606EA; // byte: bit 0 player 1 has come in (Start), bit 1 player 2
    constexpr uint32_t kScene = 0x020606DB;      // byte: 3 at character select with both in, 2 the fight
    constexpr uint32_t kRound = 0x020606DF;      // byte: 4 while a round is fought, 5 from its knock-out
    constexpr uint8_t kFighting = 4, kSelect = 3;
    // A byte each, 12 apart: 1 once that player has chosen a fighter (frames 1200 and 1260 of the run), 0 before
    constexpr uint32_t kChosen = 0x02017A33;
    constexpr uint32_t kClock = 0x02060700; // word of BCD: 0x0099 as a round between two players begins
    // The clock's frames to its next second, a word counted down each frame and set again from kTick's (46) as the
    // second goes (the routine 0x06039A8A): holding it holds the clock as it shows
    constexpr uint32_t kTickLeft = 0x0206A76C, kTick = 0x0206B4CA;
    constexpr uint32_t kCameraX = 0x02051C54; // signed word: the picture's left edge in the stage (the middle less 192)
    constexpr uint32_t kCameraY = 0x02051C5C; // signed word: the camera's height, 0 at rest, up to 20 in a jump
    constexpr int kFloorLine = 208;           // the picture's line of the floor (y 0) with the camera at rest
    // The settings EEPROM's byte of the max round (redearth.cpp): 0, 1 or 2 for one, three or five rounds
    constexpr uint32_t kRoundsSetting = 0x23;
    constexpr uint64_t kOpening = 720; // (redearth.cpp: the board's start-up over)

    struct State {
        uint16_t health[2] = {};
        uint16_t full[2] = {}; // each one's health as the round began (it grows with the level)
        uint8_t freeze[2] = {};
    } g;

    int16_t Signed16(uint32_t address) {
        return static_cast<int16_t>(Ram16(address));
    }
    bool InProgram(uint32_t address) {
        return address >= 0x06000000 && address < 0x07000000;
    }
    // A record's box list now (0: none)
    uint32_t ListOf(uint32_t base) {
        const uint32_t lists = Ram32(kListBase);
        const int character = Signed16(base + kCharacter);
        if (!InProgram(lists) || character < 0 || character > 31) {
            return 0;
        }
        return lists + (static_cast<uint32_t>(character) * 512 + Ram16(base + kList)) * 16;
    }
    bool AttackOut(uint32_t base) {
        const uint32_t list = ListOf(base);
        return list && Ram8(base + kAttacking) != 0 && (Peek16(list + 12) != 0 || Peek16(list + 14) != 0);
    }

    // A box of a record's, in the stage, as the collision test places it (none: number 0)
    bool StageBoxOf(uint32_t base, int kind, uint16_t number, fight::BoxKind as, fight::StageBox &box) {
        if (number == 0 || number >= 128) {
            return false;
        }
        const uint32_t at = kBoxes + static_cast<uint32_t>(Signed16(base + kCharacter)) * 0x4000 + (kind * 128u + number) * 16;
        int bx = static_cast<int16_t>(Peek16(at)), by = static_cast<int16_t>(Peek16(at + 2));
        const uint16_t size = Peek16(at + 4);
        int hw = size >> 8, hh = size & 0xFF;
        if (hw == 0 && hh == 0) {
            return false;
        }
        const uint16_t flip = Ram16(base + kFlip);
        bx = flip & 0x1000 ? bx : -bx;
        by = flip & 0x0800 ? -by : by;
        if (Ram8(base + kScaled)) {
            const int sx = Ram8(base + kScaleX), sy = Ram8(base + kScaleY);
            bx = bx * sx >> 6, hw = hw * sx >> 6, by = by * sy >> 6, hh = hh * sy >> 6;
        }
        box = {as, Signed16(base + kX) + bx, Signed16(base + kY) + by, hw, hh};
        return true;
    }
    void BoxesOf(uint32_t base, int player, std::vector<HudBox> &boxes) {
        const uint32_t list = ListOf(base);
        if (!list) {
            return;
        }
        const int cameraX = Signed16(kCameraX), cameraY = Signed16(kCameraY);
        struct One {
            int kind;
            fight::BoxKind as;
        };
        static const One kOrder[] = {{3, fight::BoxKind::Push}, {0, fight::BoxKind::Hurt}, {1, fight::BoxKind::Hurt},
                                     {2, fight::BoxKind::Hurt}, {6, fight::BoxKind::Attack}, {7, fight::BoxKind::Attack}};
        for (const One &one : kOrder) {
            fight::StageBox box;
            if (one.as == fight::BoxKind::Attack && Ram8(base + kAttacking) == 0) {
                continue;
            }
            if (StageBoxOf(base, one.kind, Peek16(list + 2u * one.kind), one.as, box)) {
                HudBox shown = fight::ToPicture(box, cameraX, cameraY, kFloorLine);
                shown.kind = one.as == fight::BoxKind::Attack ? kHudAttack : one.as == fight::BoxKind::Push ? kHudPush : kHudHurt;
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
            BoxesOf(kPlayer[p], p, boxes);
        }
    }

    bool Versus() {
        return (Ram8(kJoinedBits) & 3) == 3;
    }
    bool InRound() {
        return Ram8(kRound) == kFighting && (Ram8(kJoinedBits) & 3) != 0;
    }

    // After a frame: what each player did in it, for the session
    void ReadSteps() {
        for (int p = 0; p < 2; p++) {
            const uint32_t base = kPlayer[p];
            const uint8_t freeze = Ram8(base + kFreeze);
            const bool reeling = Ram8(base + kReeling) != 0;
            const bool guarded = Ram8(base + kGuard) != 0;
            // (a hit or a guarded one: the hit stop starting on a player reeling)
            if (reeling && freeze != 0 && g.freeze[p] == 0) {
                session::Contact(p, guarded);
            }
            g.freeze[p] = freeze;
            const uint16_t health = Ram16(base + kHealth);
            if (health < g.health[p]) {
                session::Hit(p, g.health[p] - health, guarded);
            }
            g.health[p] = health;
        }
        for (int p = 0; p < 2; p++) {
            const uint32_t base = kPlayer[p];
            fight::StepView view;
            const bool reeling = Ram8(base + kReeling) != 0;
            view.control = reeling ? fight::StepView::Reeling : fight::StepView::Own;
            view.frozen = Ram8(base + kFreeze) != 0;
            view.jumping = Signed16(base + kY) > 0;
            view.attacking = !reeling && Ram8(base + kFree) == 0;
            view.attackOut = AttackOut(base);
            view.canAct = !reeling && !view.attacking && !view.jumping && !view.frozen;
            session::Step(p, view);
        }
    }

    // Online sets and win streaks (runtime/game.h): a match between two people, from the rounds each has won against
    // the rounds the board's max round setting makes a match; not in training, against the computer or between rounds
    int MatchResult() {
        Machine *m = TheMachine();
        if (!m || session::InSession() || !Versus() || (Ram8(kRound) != kFighting && Ram8(kRound) != kFighting + 1)) {
            return -1;
        }
        const uint8_t setting = m->eeprom.words[kRoundsSetting / 4] >> ((3 - kRoundsSetting % 4) * 8) & 0xFF;
        const int need = setting == 0 ? 1 : setting == 2 ? 3 : 2;
        for (int p = 0; p < 2; p++) {
            if (Ram8(kPlayer[p] + kWins) >= need) {
                return p + 1;
            }
        }
        return 0;
    }
} // namespace

void RedEarthTrainingBeforeFrame(Machine &m) {
    if (InRound()) {
        for (int p = 0; p < 2; p++) {
            const uint32_t health = kPlayer[p] + kHealth;
            g.full[p] = std::max(g.full[p], Ram16(health));
            // (nobody knocked out in a session: health back to full below a quarter)
            if (session::NoKnockOut() && Ram16(health) < g.full[p] / 4) {
                SetRam16(health, g.full[p]);
            }
            g.health[p] = Ram16(health); // (as the cheats and this left it: only the frame's own damage is a hit)
        }
        if (session::NoClock()) {
            SetRam16(kClock, 0x0099);
            SetRam16(kTickLeft, Ram16(kTick));
        }
    } else if (Ram8(kRound) != kFighting + 1) {
        g.full[0] = g.full[1] = 0; // (between rounds: the next one's health is its own)
    }
    session::BeforeFrame(m);
}

void RedEarthTrainingAfterFrame(Machine &m) {
    if (InRound()) {
        ReadSteps();
    }
    session::Frame(m);
}

void RedEarthTrainingState(Archive &ar) {
    ar.Pod(g);
    session::State(ar);
}

// What an object of the frame is, for the scene export's parts (Game::scenePart), by its palette: each side has 100 of its
// own, the fighter's, its weapon's and magic's and what they flash in (player 1's from 0x0B8, player 2's from 0x11C); below
// 0x40 the shadows and sparks, and from there the stage's. The panel is the text layer, not objects
int ScenePartOf(const uint32_t *words, bool guest) {
    const uint32_t palette = words[0] & 0x1FF;
    if (guest || (words[2] & 3) == 0) { // (a guest stage's, or a tilemap)
        return kPartStage;
    }
    if (palette >= 0x0B8 && palette < 0x11C) {
        return kPartPlayer1;
    }
    if (palette >= 0x11C && palette < 0x180) {
        return kPartPlayer2;
    }
    return palette >= 0x40 && palette < 0x0B8 ? kPartStage : kPartOther;
}

void RegisterRedEarthTraining(Game &game) {
    game.scenePart = ScenePartOf;
    session::Description d;
    d.player[0] = kPlayer[0];
    d.player[1] = kPlayer[1];
    d.x = kX;
    d.credits = kCredits;
    d.fighting = InRound;
    d.healthOf = [](int p) -> unsigned { return Ram16(kPlayer[p] + kHealth); };
    d.healthMost = [](int p) -> unsigned { return std::max(g.full[p], Ram16(kPlayer[p] + kHealth)); };
    d.setHealth = [](int p, unsigned health) { SetRam16(kPlayer[p] + kHealth, static_cast<uint16_t>(health)); };
    // (not before the board's start-up is over, when the byte is not yet cleared)
    d.joined = [](int p) {
        const Machine *m = TheMachine();
        return m && m->frame >= kOpening && (Ram8(kJoinedBits) >> p & 1) != 0;
    };
    d.chosen = [](int p) { return Ram8(kChosen + 12u * p) != 0; };
    d.choosing = [] { return Ram8(kScene) == kSelect && !InRound(); };
    d.facingLeft = [](int p) { return (Ram16(kPlayer[p] + kFlip) & 0x1000) == 0; };
    d.hud = Hud;
    d.features.push_back({"hit_boxes", session::kPage, "Hit boxes",
                          "Each fighter's boxes over the picture: blue where it can be hit, red where it hits, green its body."});
    d.ownAids.push_back("hit_boxes");
    // The dummy's guard: player 1's move starting or able to hit, near enough; standing against an attack from the air
    d.guardView = [](Machine &, bool &inRange, bool &standing) {
        const fight::Doing one = session::Now(0);
        const int dx = std::abs(Signed16(kPlayer[0] + kX) - Signed16(kPlayer[1] + kX));
        inRange = (one == fight::Doing::Startup || one == fight::Doing::Active) && dx < 260;
        standing = Signed16(kPlayer[0] + kY) > 0;
    };
    session::Register(d);
    game.matchResult = MatchResult;
}

} // namespace cps3recomp
