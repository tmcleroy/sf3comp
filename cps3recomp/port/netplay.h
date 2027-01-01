// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp); from cps2recomp.
//
// Online play (issue #70): two copies of the game, one on each player's machine, each running the whole game with
// both players' controls. Each side sends the other its own player's controls, frame by frame, over UDP. A frame
// does not wait for the other side's: until they come they are guessed (as they last were), and when they come and
// a guess was wrong, the game is put back to that frame and the frames since are run again with the real ones
// (rollback, as --rollback-test tries it: port.h, RollbackTest). Neither side is ahead of the other's controls by
// more than kMostAhead frames: past that, it waits.
//
// --host [PORT] waits for the other player; --join ADDRESS[:PORT] goes to them. The host is player 1 (unless Preferred side says
// otherwise, or until it swaps the sides: Swap). Before the
// first frame the two make sure they are the same game, and the joining side takes the host's board settings
// (the settings memory) and the features that change play (Game and Board, and widescreen); the cheats and the rest of
// the alternative modes, training, run-ahead and the like stay off. Every so often each sends the other a hash of
// the game as it was at a frame both have the real controls for; if the two differ, the games have come apart
// (a desync), and the match stops, saying so.
#pragma once

#include "first_to.h"

#include <array>
#include <cstdint>
#include <deque>
#include <future>
#include <map>
#include <string>
#include <vector>

namespace port {

struct Port;

// A UDP socket, IPv6 and IPv4 both; the other side's address
struct NetAddress {
    std::array<uint8_t, 128> storage{}; // (a sockaddr_storage)
    int length = 0;
    // (an IPv4 address: as IPv4 too, for a socket that has no IPv6)
    std::array<uint8_t, 16> four{};
    bool hasFour = false;
    bool operator==(const NetAddress &other) const {
        return length == other.length && storage == other.storage;
    }
};
class UdpSocket {
public:
    ~UdpSocket();
    bool Open(int port, std::string &error); // (0: any port)
    int LocalPort() const; // (the port it was given)
    static bool Resolve(const std::string &host, int port, NetAddress &address, std::string &error, bool fourOnly = false);
    // "ADDRESS", "ADDRESS:PORT", an IPv6 address, or "[IPv6]:PORT": the address and the port (`port` unless said)
    static void Split(const std::string &text, std::string &host, int &port);
    void Send(const NetAddress &to, const uint8_t *data, size_t size);
    // A packet that has come (its size), or -1 for none yet
    int Receive(uint8_t *data, size_t size, NetAddress &from);

private:
    intptr_t handle = -1;
    bool six = false; // (IPv6, and IPv4 through it)
};

// Both players back to character select (a fighting game's match, Port::OnlineReselect): each asks ("reselect=1", or 0 to
// take it back); at the frame the second ask is run for, the board starts again and both are put in. Kept with the
// game's state in a rollback (Netplay::Kept), so frames run again run the asks again alike.
struct OnlineReselect {
    int32_t asked[2] = {0, 0}; // (by machine: 0 the host's)
    int32_t boot = -1;         // (frames since the board started again, while both are being put in; -1: not)
};

class Netplay {
public:
    static constexpr int kDefaultPort = 7845;
    // The packets' layout (2: the host's state sent at the start); two copies must have the same to play, and the
    // lobby shows only matches of this one (the launcher asks with it too)
    static constexpr int kProtocol = 12; // (3: the version said in the hello and to the service; 4: the welcome's flags;
                                        // 5: the welcome's program words, so two regions' sets play together;
                                        // 6: each player's name in the hello and the welcome, and the chat;
                                        // 7: events with the controls, for the modes played in a match: Command;
                                        // 8: the set's score agreed at its end (kSetDone), the host's Swap sides and
                                        // both players back to character select, as events;
                                        // 9: either player's Reset game, "reset", the board started again for both;
                                        // 10: the joining side's widescreen in its hello: the match is widescreen
                                        // only when both have it on;
                                        // 11: the board's timing and the voices' steps anew: the two must run alike;
                                        // 12: the tag team battle in rounds)
    // The number said to the introduction service for kProtocol, which lists a lobby's matches and a waiting room's
    // players by it: this toolkit's own (3000 and up), so that its lobby and waiting room are its games' alone and
    // not cps2recomp's (until 2026-11-12 the two shared cps2recomp's service; now this collection has its own, online/)
    static constexpr int kLobbyProtocol = 3000 + kProtocol;
    static constexpr int kMostAhead = 8;   // frames run on guessed controls at most
    static constexpr int kKept = 16;       // states kept (more than the most a rollback goes back)
    static constexpr int kInputs = 128;    // controls kept, each side's
    static constexpr int kHashEvery = 60;  // frames between the hashes compared
    static constexpr int kDefaultDelay = 2; // frames a player's own controls are held back (fewer rollbacks)
    // The introduction service (online/): a host gets a code from it, and a player joining by the code is told where
    // the host is, and the host where they are; the two then reach each other directly
    static constexpr const char *kService = "https://sf3comp-online.tmcleroy.workers.dev";

    // What --host, --join and the --net-* options asked for
    struct Settings {
        bool hosting = false;
        std::string address; // (joining: the host's)
        int port = kDefaultPort;
        int delay = kDefaultDelay;
        int widescreen = 0;  // (this machine's widescreen setting, 0 off: the match is widescreen only when both have it on)
        // (this player's side wanted, Preferred side: 0 none, 1 player 1, 2 player 2. One who wants a side gets it; both
        // wanting the same one, the host picks at random: Netplay::GiveSides)
        int side = 0;
        std::string set;     // (hosting: the match's set, as the Set format's choice says it, "Casual", "FT3"...: for an invitation)
        std::string service = kService; // (--net-service URL; "off": none, the host's address only)
        std::string renewCode, renewSecret; // (hosting again after the other player left: the code they know, kept)
        bool listed = false;  // (--net-list) the match in the lobby: on the Online card's list of open matches
        std::string name;     // (--net-name) ... under this name
        // (--net-invite TO:FROM, --net-invite-name NAME) hosting: a player in the launcher's waiting room (online/)
        // invited to the match, by their id, from this player's (named `name`); the invited player's name, as said
        std::string invite, from, inviteName;
        // (--net-arcade) hosting: the game played meanwhile, alone, as offline (with the match's features); the match
        // begins from the game as it is when the other player comes, who presses Start to challenge
        bool arcade = false;
        // (the in-game menu's Host a match) hosting while the game is the player's own, offline, features and all;
        // when someone comes the match begins from the board's reset with the match's (Port::MatchComing)
        bool solo = false;
        // (tests: each packet sent late by this many ms, give or take `jitter`, and this many in a hundred lost)
        int fakeLag = 0, fakeJitter = 0, fakeLoss = 0;
    };
    explicit Netplay(const Settings &settings) : settings(settings) {}
    // The socket, the other side found and agreed with (blocks until then; false and `error` if it did not go)
    bool Connect(Port &port, std::string &error);
    // ... or a step at a time, for a window that shows the wait: Begin, then Waiting each tick until it is not 0 (1:
    // the match is on; -1: it did not go, as `error` says)
    bool Begin(Port &port, std::string &error);
    int Waiting(Port &port, std::string &error);
    std::string waiting; // what is being waited for ("Waiting for the other player...")
    std::string code;    // (hosting) the match's code, once the service has given one, as said ("K7Q-M2X")
    const std::string &Secret() const {
        return secret;
    }
    bool Hosting() const {
        return settings.hosting;
    }
    bool Listed() const {
        return settings.listed;
    }
    // (hosting, --net-invite) the invited player, by name, and what came of it: "" (waiting for them), "declined", or
    // "away" (they couldn't be given it: gone from the waiting room)
    const std::string &Invited() const {
        return settings.inviteName;
    }
    const std::string &Invitation() const {
        return invitation;
    }
    // (hosting, --net-invite) the invited player had invited this one to the same game at about the same moment: the
    // code of their match, which this side joins instead of hosting its own (Port::Tick); "" otherwise
    const std::string &Crossed() const {
        return crossed;
    }
    // Whether widescreen was turned off for the match because the other player has it off (each must have it on for
    // the match to be widescreen: it changes where the fighters can go)
    bool WidescreenOff() const {
        return widescreenOff;
    }
    bool Arcade() const {
        return settings.hosting && settings.arcade;
    }
    // (hosting) someone has come, and is being sent the game: the game waits for them now
    bool Found() const {
        return found;
    }
    // (joining) the host's player has already pressed Start: the host was playing while it waited (--net-arcade)
    bool HostIn() const {
        return hostIn;
    }
    // The side this player wanted (Preferred side: 0 none, 1 player 1, 2 player 2), and whether the sides of this match
    // were given by what each wanted: the host's welcome says so (an older host, or one playing while it waited, gives
    // its own player 1)
    int SideWanted() const {
        return settings.side;
    }
    bool SidesByPreference() const {
        return sidesByPreference;
    }
    // The time a packet takes there and back (ms; the frame's wait for it to be read taken off), and how long since the
    // other side was last heard
    int Ping() const;
    int Delay() const {
        return delay;
    }
    // How steady the packets' time there and back is (ms: how far each differs from the usual, on average); and the
    // rollbacks of the last whole second: how many, and the most frames one went back (the network readout)
    int Jitter() const;
    void Rollbacks(int &count, int &most);
    uint64_t Silent() const;
    // This side's machine (0: the host's). Its player on the board is SideOf(Local()): the host's player 1 unless the
    // host has swapped the sides
    int Local() const {
        return local;
    }
    // Swap sides (the host's, from its match menu): both machines change sides at the frame its event is for, each
    // keeping its own controls; the set's score and the win streaks start again from it. The board's player a
    // machine plays at a frame (0: player 1), as the frame being run has it; and the machine at a board's player
    static constexpr const char *kSwap = "swap=1";
    int SideOf(int machine, uint64_t at) const;
    int SideOf(int machine) const {
        return SideOf(machine, current);
    }
    int MachineAt(int side) const {
        return SideOf(0) == side ? 0 : 1;
    }
    // Each tick: what has come in, sent again what has not been taken; false if the next frame must wait (the
    // other side's controls are too far behind, or this side is ahead of the other in time)
    bool Ready(uint64_t frame);
    // The frame, with this side's player's controls: rollback first if a guess was wrong, then the frame itself
    // (`hold`, Early frame's: its controls are not sent until SendHeld, Amend may change them until then)
    void Frame(Port &port, uint16_t controls, bool hold = false);
    void Amend(Port &port, uint16_t controls);
    void SendHeld();
    // Every player's controls as the newest shown frame ran with them (online run-ahead)
    bool ShownFrame(uint16_t *players) const;
    // The set (port/first_to.h): the host's online_first_to (Casual, FT3, FT5, FT10), counted on confirmed frames from
    // the game's matchResult, once both sides have the host's features; a set won ends the match once both sides
    // agree on its score (kSetDone), shown for ten seconds (kSetShownMs)
    void BeginSet();
    const FirstTo &Set() const {
        return set;
    }
    bool SetFinished() const {
        return setFinished;
    }
    // A set won and agreed on: the seconds left before the match closes (counted down on the screen, time for the
    // players to say their good games in the chat); 0 until then
    int SetClosingIn() const;
    static constexpr uint64_t kSetShownMs = 10000; // (how long the game stands still on the set's result)
    // Why the match is over ("" while it goes on); and whether that is a failure (a desync, the other side lost)
    std::string ended;
    bool failed = false;
    bool left = false, lost = false; // (... because the other side left, or went silent: a window waits for them again)
    // The match is over on this side: the other side is told
    void Leave();
    // A line on how it is going (ping, rollbacks), every few seconds, to stderr
    void Report(bool last = false);
    // The two players' names (--net-name; the other's from the hello or the welcome), by machine (0 the host's), as
    // the screen shows them: at most kNameMost letters ("" for none given)
    static constexpr size_t kNameMost = 16;
    std::string Name(int player) const;
    // The chat (issue #196): a line said to the other player, straight to them (never through the service), sent
    // again until they have it; and the lines that have come from them since this was last asked, in order
    static constexpr size_t kChatMost = 60;
    void Say(const std::string &text);
    std::vector<std::string> TakeHeard();
    // The modes played in a match (Port::OnlineEvent): an event of this side's player, run on both sides before the
    // frame its controls are for (sent with them, again until the other side has them), player 1's before player 2's;
    // a side that has run past it on guessed controls goes back to it, as for a wrong guess. And the events that have
    // come or been made since this was last asked (whose, and what), for the screen to say
    void Command(const std::string &text);
    std::vector<std::pair<int, std::string>> TakeEvents();

private:
    Settings settings;
    UdpSocket socket;
    // (the set: its counter, the other side's final score as it said it, and the agreement)
    FirstTo set;
    int peerTarget = 0, peerScore[2] = {};
    bool peerReady = false; // (joining: the host has the same final score and has said so)
    uint64_t setSent = 0, setAgreed = 0;
    bool setFinished = false;
    bool SetAgrees() const;
    void FinishSet();
    // (Swap sides: the frames whose host's event swaps them, all of them since the match began; the event's text has it)
    std::map<uint64_t, bool> swaps;
    void NoteSwap(int machine, uint64_t at, const std::string &text);
    // (the network readout: the jitter, and the rollbacks of the second counted and of the last whole one)
    double jitter = 0;
    uint64_t rollbackSecond = 0;
    int rollbackCount = 0, rollbackMost = 0, rollbackLastCount = 0, rollbackLastMost = 0;
    void RollbackSecond(uint64_t now);
    // (the handshake: the hello or the welcome, sent again until answered)
    std::vector<uint8_t> greeting;
    uint32_t build = 0;
    uint64_t began = 0, sent = 0;
    bool found = false; // (hosting: the other player has said hello)
    bool hostIn = false;
    bool sidesByPreference = false; // (SidesByPreference: the host's, or as its welcome said)
    bool firstSwapped = false;      // (the host plays player 2 from the first frame: the sides were given by preference)
    int theirSide = 0;              // (hosting: the side the joining player wants, from its hello)
    void GiveSides(int mine);       // (hosting: who plays which side, from both players' wishes)
    void Welcome(Port &port); // (hosting: the welcome, and the game as it is, for the one who has come)
    int joinPort = 0;
    void StartAt(int frames);
    // The game as the match begins: the host's, sent to the joining side in pieces (compressed), which it takes as
    // its own; so the two begin exactly alike, the first time and after a reconnect
    static constexpr size_t kChunk = 1024;
    std::vector<uint8_t> state;   // (compressed)
    size_t stateSize = 0;         // (as it was)
    uint32_t chunks = 0, chunksHad = 0; // its pieces, and how many the other side has (hosting) or this side has (joining)
    uint64_t chunkSent = 0;
    bool welcomed = false;        // (joining: the welcome has come, the state is coming)
    std::vector<bool> had;        // (joining: the pieces that have come)
    // The introduction (online/): this side's address as the internet sees it (asked of STUN servers, from the
    // socket the match uses), then the service asked for a code (hosting) or the host's addresses (joining by code),
    // then (hosting) asked until someone has joined; then each side sends to the other's addresses (a host's
    // packets open the way through its router for the other's hello)
    struct HttpAnswer {
        int status = 0; // (0: no answer)
        std::string body;
    };
    enum class Intro { Off, Stun, Asking, Polling, Done } intro = Intro::Off;
    std::string joinCode; // (joining by a code: it, as typed)
    std::future<std::vector<NetAddress>> stunLookup;
    std::vector<NetAddress> stunServers;
    std::array<uint8_t, 12> stunId{};
    uint64_t stunBegan = 0, stunSent = 0;
    std::string seenAs; // ("IP:PORT")
    std::future<HttpAnswer> asking;
    uint64_t askedAt = 0;
    uint64_t codeAt = 0; // (hosting: when the code was had, for how often it is asked about: Introduce)
    std::string secret;
    std::string invitation; // (hosting, --net-invite) what the service said came of it: Invitation()
    std::string crossed;    // (... "crossed": the code of the invited player's match to join instead: Crossed())
    bool widescreenOff = false; // (widescreen off for the match, the other player having it off: WidescreenOff)
    std::vector<NetAddress> candidates; // the other side's addresses
    uint64_t punchedAt = 0;
    bool Introduce(uint64_t now, std::string &error);
    bool TakeStun(const uint8_t *data, int size, const NetAddress &from);
    // (hosting, waiting: a STUN server asked every 15 seconds, or the router forgets the port the other player is told;
    // when the answer is another address, `moved`: the service is told it, with the same code)
    NetAddress seenBy; // (the server seenAs is from)
    bool keeping = false, moved = false;
    uint64_t joinedAt = 0; // (hosting: when the service said someone joined)
    void AskStun(uint64_t now);
    void KeepOpen(uint64_t now);
    void Renew(); // (the same code asked for again)
    // (joining by a code) the host's packet came from an address the service didn't say: a strict router gives each
    // place it sends to a port of its own, so this is the port that reaches the host from here. The hello goes there too
    size_t learned = 0;
    void Punched(const NetAddress &from);
    std::string Addresses() const; // (this side's, as JSON)
    NetAddress peer;
    int local = 0, remote = 1;
    int delay = kDefaultDelay;
    std::array<uint16_t, kInputs> localInput{}, remoteInput{};
    uint64_t localUpTo = 0;  // this side's controls are known for the frames before this
    uint64_t remoteUpTo = 0; // ... and the other side's (all of them before it)
    uint64_t remoteAck = 0;  // the other side has this side's controls for the frames before this
    uint64_t remoteFrame = 0; // the frame the other side was on, last heard
    struct Kept {
        std::vector<uint8_t> state; // the game before the frame
        uint16_t used = 0;          // the other side's controls it was run with
        uint32_t hash = 0;          // the game after it, last run (when hashed)
        FirstTo::Frame result;      // the match as the frame left it (Game::matchResult): counted once confirmed
        OnlineReselect reselect;    // (Port::onlineReselect as it was before the frame: put back with the game)
    };
    std::array<Kept, kKept> kept;
    uint64_t confirmed = 0;  // the frames before this were run with the other side's real controls
    uint64_t current = 0;    // the frame running now
    std::map<uint64_t, uint32_t> ourHashes, theirHashes;
    uint64_t lastHashFrame = 0; uint32_t lastHash = 0; // (ours, sent with every packet)
    // Keeping time with the other side: how far ahead of it this side is (frames, averaged), and its own idea
    double ahead = 0, theirAhead = 0;
    int waitTicks = 0;
    uint64_t waitedAt = UINT64_MAX;
    // (ping)
    uint32_t echo = 0;       // the other side's time on its last packet
    uint64_t echoAt = 0;     // ... and when it came, ours
    double ping = 0;
    uint64_t lastHeard = 0;  // (ms)
    // (for the report)
    uint64_t rollbacks = 0, rerun = 0, waits = 0, lastReport = 0, reportedRollbacks = 0;
    int mostRerun = 0;
    double worst = 0;  // the longest a frame took, its rollback with it (seconds)
    uint64_t over = 0; // ... and how many took longer than a frame's time

    // (tests: packets held back, and when they go)
    struct Late { uint64_t due; NetAddress to; std::vector<uint8_t> data; };
    std::deque<Late> late;
    uint64_t random = 0x2545F4914F6CDD1Dull;

    std::string theirName; // (the other player's, as it came)
    // (the chat: the lines said that the other side hasn't said it has, by number, and when they were last sent; the
    // number of lines heard, all before it, and those not taken yet)
    std::deque<std::pair<uint32_t, std::string>> unheard;
    uint32_t said = 0, heardUpTo = 0;
    uint64_t saidAt = 0;
    std::vector<std::string> heard;
    void SendChat(uint64_t now);
    // (events: each player's, by the frame they happen before; this side's waiting for its next frame; the earliest
    // frame an event came for that has been run already; those to say)
    std::map<uint64_t, std::string> events[2];
    std::vector<std::string> commanded;
    uint64_t eventFrom = UINT64_MAX;
    std::vector<std::pair<int, std::string>> eventNotices;

    bool holding = false;
    std::array<uint16_t, 4> shownWith{};
    bool shownRan = false;

    void Send(const std::vector<uint8_t> &packet);
    void SendTo(const NetAddress &to, const std::vector<uint8_t> &packet);
    void SendInputs();
    void Pump();
    void Take(const uint8_t *data, size_t size);
    void Run(Port &port, uint64_t at, bool drawing);
    void Compare();
};

} // namespace port
