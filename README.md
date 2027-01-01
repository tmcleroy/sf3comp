# SF3comp

**[Join me on Discord](https://discord.gg/cyVJBEgvbE)**

[![CI](https://github.com/tmcleroy/sf3comp/actions/workflows/ci.yml/badge.svg)](https://github.com/tmcleroy/sf3comp/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/tmcleroy/sf3comp?include_prereleases)](https://github.com/tmcleroy/sf3comp/releases)
[![License: GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-blue)](LICENSE)

<img width="1561" height="1220" alt="sf3-logo-menu" src="https://github.com/user-attachments/assets/ec532429-2d1e-48b9-90e0-632ec7c45785" />





**SF3comp is an unofficial native port of Capcom's three Street Fighter III arcade games (CPS-3), New Generation, 2nd
Impact and 3rd Strike, in one app for macOS, Linux (Steam Deck and Steam Machine included), Windows and Android.** The games'
SH-2 programs are translated ahead of time into C++ and run natively on your machine.
All three get a full training mode, online play with rollback and widescreen. 3rd Strike also gets new modes and the
stages and music from New Generation and Second Impact.

**[Get started →](#getting-started)**

**No game files are included.** You need your own arcade ROM sets: `sfiii3nr1` (3rd Strike), `sfiiin` (New
Generation) and `sfiii2n` (2nd Impact), any of them; `sfiii3n` too for 3rd Strike's later revision, `sfiii4n` for 4rd Strike, `redearthn` for Red Earth, and `jojon` and `jojoban` for the two JoJo games ([what you need](#what-you-need)). This project cannot help you get them.

## What sf3comp does that I haven't found in any other 3rd Strike port
### I'm aware there are other 3rd strike decomp/recomp projects, this is what I believe makes mine unique
- **New Generation's, 2nd Impact's, Red Earth's and JoJo's stages and music, playable in 3rd Strike.** With those ROM sets beside 3rd Strike's, you can fight on any of their stages. They are drawn by those games' own stage code running beside 3rd Strike's, not converted into another engine.
  <img width="3584" height="1764" alt="sf3comp-all-stages" src="https://github.com/user-attachments/assets/16e71b6d-c4bf-48a9-a300-9d661f491c4b" />
- **It's based on the arcade version (CPS-3):**  The other native ports are either matching decomps meant to compile to the CPS-3 ROM (which is very cool) or built from the console versions that aren't played competitively.
- **Arcade code with a full console-like feature set:** Rollback online play, a full training mode (hit boxes, frame data and frame meter, a dummy that parries, record and replay) and save states, all on the arcade program itself, so there is no console behaviour to correct.

  https://github.com/user-attachments/assets/89200dbd-9bf8-4c74-ab92-0e046ec7acca

- **Checked against the original:** The translated code is compared with an interpreter block by block (registers, cycles and RAM), and each hand-written routine is compared call by call with the game's own code (registers, RAM and hardware writes).
- **Fully native picture and sound, from the game's own drawing and sound code:** No emulator runs and no video or sound chip is emulated: the game hands its frames and voices straight to the port's own renderer and mixer. The board's chips are modelled only as the reference the checks compare against.
- **Arcade timing:** the CPU slows down where the real board's bus, cache and pipeline do. 3rd Strike's work in a frame ends within 2% of a real CPS-3 board's on all 19 stages compared, against Coin-Op Collection's published measurements.
- **Modes the board never had:** tag team battle (including two against two for four players), ring out, and endless battle on stages that scroll one into the next.
- **The whole trilogy:** New Generation and 2nd Impact are fully playable in the same app, each with training mode, widescreen and rollback online. I recomped them to add their stages to 3rd strike and ended up making both games playable as well.
- **Red Earth** (Warzard), Capcom's first CPS-3 game, in the same app: a training mode for versus (hit boxes, frame data and frame meter, input display, combo damage, a dummy with record and replay), free play, its board settings, side art, a custom soundtrack and rollback online versus with sets.
- **JoJo's Venture and Heritage for the Future**, Capcom's CPS-3 JoJo games, in the same app: a training mode (hit boxes, frame data and frame meter, input display, combo damage, a dummy with record and replay, health and gauge refills), free play, their board settings, side art, a custom soundtrack and rollback online with sets.
- **Match replays:** every match is kept, and you can take control from any moment of a replay.




## Training mode

In all three games, from the in-game menu, a fight with no clock that nobody loses:

- **Hit boxes** (projectiles' too), **frame data** (startup, active, recovery, advantage) with a **frame meter** and a
  log to a file, an **input display**, and combo, damage, stun and parry readouts.
- **A dummy** that guards (always, after the first hit, or at random), **parries** and red-parries a share of your
  attacks, escapes throws, gets up quickly, mashes out of stun, **records and replays** what you show it, answers
  with the recording, or is played by the game's own computer at the level you choose.
- A **hit confirm drill**: the dummy guards at random and scores whether you went on only when the attack hit.
- In 3rd Strike, a **red parry drill**, and the **Evo Moment 37** scenario: Ken on a sliver of health against
  Chun-Li's super art, try after try, with your parries counted.
- Health and super art gauges refilled, any stage (the other games' too), and save states.
- **Rewind** through the last half a minute (hold R) and a **practice point** to go back to at once (`]` sets it,
  Backspace returns), in training or anywhere else offline.

## Online play

Two players on two machines, with **rollback**. Host from the launcher's Online page and give the other player the
match's code, or find each other in the lobby or the waiting room; nothing needs setting up on either router. The
match has the host's board settings. Any mix of macOS, Linux, the Steam Deck and Windows can play each other.

In a 3rd Strike match, Esc opens the in-game menu. The host's pauses the game for both players and opens the other
player's too: each picks their own team's fighters and their super arts, the other player says **Ready**, and the host
starts the **tag team battle** (or goes back to versus) from its Online match page.

In 3rd Strike the host can also choose a **set** (FT3, FT5 or FT10) under Host on the Online page: the **score** is at
the top, the win streaks under the life bars, and the set's winner is shown before both go back to the launcher. The
host can **swap sides** without leaving, and in every game both players can go **back to character select** together.

## Replays

Every match you play, offline or online, is kept as a small file and listed on the in-game menu's Replays page. A
replay is the game run again from the match's start with what both players held, so it can be stopped, stepped a
frame at a time, slowed, and watched with the hit boxes, the input display and the frame data on. Go back and forward
in it, and press Start at any moment to **take over a side and play on from there**; the restart key puts you back
at that moment to try again.

## 3rd Strike's other revision

The board had two releases a month apart. The definitive version is made from the first, 990512 (`sfiii3nr1`), the one
tournaments and Fightcade play. The later one, 990608 (`sfiii3n`), is in the launcher as a game of its own, with the
definitive version's training mode, alternative modes, widescreen, online play and replays, on its own stages only.

## 4rd Strike

**4rd Strike** (4rd Arrange Edition 2013, the fan rebalance of 3rd Strike; the set `sfiii4n`) is a game of its own in
the launcher too, with the same: training mode, alternative modes, widescreen, online play (its own waiting room,
apart from 3rd Strike's) and replays. It is made on the 990608 revision.

## The definitive version's stages (3rd Strike)

With New Generation's, 2nd Impact's, Red Earth's and JoJo's (Heritage for the Future) ROM sets beside 3rd Strike's,
a fight can be on any of their stages, or on each opponent's own (New Generation's and 2nd Impact's), with that game's
music: in arcade fights, training, the stage viewer and the modes. In the arcade game each opponent's stage can also
come from any of the three SF3 games at random. Their stages are drawn by their own games' code, run beside 3rd
Strike's. Red Earth's and JoJo's are drawn behind everything (nothing of them comes in front of the fighters).

## Alternative modes (3rd Strike, both revisions, and 4rd Strike)

The in-game menu's Modes tab has ways to play the board never had: **survival**, **endless battle** (the game plays
both fighters on stages that scroll or fade one into the next; touch the controls to take one over), **ring out**,
a **tag team battle** (tag your partner in, or two against two for four players), the **bonus games** straight
away, a **stage viewer**, a **model viewer** and a **colour editor** whose colours you then fight in. And **Gill**,
playable by either player.

## Everything else

- **Widescreen**: in New Generation and 2nd Impact, the board's own 16:9 mode (2nd Impact's test menu has it as Screen
  mode; New Generation has it hidden), with the life bars out at the corners. In 3rd Strike, whose wide mode is a
  leftover Capcom never adapted its life bars to,
  the stage drawn out to 16:9, or 16:9 played exactly as the board plays (its own walls).
- **Native picture and sound**: the game's drawing and sound code hands its frames and voices to the port's own
  renderer and mixer; the board's video and sound chips are modelled only as the reference the checks compare
  against. Sharp or smooth scaling, 4:3 or square pixels, RetroArch shaders, and a zoom that follows the fighters.
  A CRT of 15 kHz needs one setting (CRT output): the game goes full screen on it at the board's own 224 lines and
  exact 59.60 Hz, synced to it with a frame delay, and on Windows and Linux (X11) the mode is made as the game starts with Switchres,
  as GroovyMAME does, so on Windows CRT Emudriver is all it needs.
- **Side art**: the game's own pictures beside a 4:3 picture in a wide window, made from your ROM set on the launcher (Tools > Make side art; nothing from the game is shipped): its title and the art of its opening, or each player's fighter's portrait from
  character select while they fight. One each side or one split across both, whole or filling the side; or a live
  blur of the game itself, with nothing to make. **Export pictures** saves them all as PNG files.
- **Covers**: the launcher's Library as tall covers, each game's arcade flyers (a choice of them for 3rd Strike),
  downloaded for you from the libretro project's thumbnails; or your own pictures.
- **An in-game menu** (Esc or F1; on a gamepad Guide, or Start and Select together): save states (also from
  a key or gamepad button, each slot labelled), speed, the cheats, the board's own settings and test menu, every feature. Its colours are yours to change, by theme or one by one. Pure plays exactly as the board does;
  Enhanced (the default) adds free play, arcade timing, integer scaling and, in widescreen, invisible walls.
- **Scene export**: any moment of any game saved as its layers, each a see-through PNG (the board's tilemaps, the
  objects between them, the text layer; a guest stage's too), for a frame or a few seconds of them, and shown as 3D
  cut-outs in the scene diorama ([more](docs/FEATURES.md#scene-export)).
- **Video recording**: what you play and hear saved as an MP4 that plays anywhere, the pixels sharp at 3 times the
  board's size or more, the custom soundtrack too (Alt+F12, or the menu's **Capture** tab); and **instant
  replay**, the last 30 seconds saved after they happen (Alt+Shift+F12) ([more](docs/FEATURES.md#video-recording)).
- **Controls**: keyboard, gamepad or arcade stick, every button changeable per player, also from the in-game menu: press each direction and button as the panel shown asks (handy for a stick with no labels).
- **A custom soundtrack**: your own music in place of the board's, by song or as a playlist.
- **The Dreamcast version's arranged music** (3rd Strike): put your own disc image of the Dreamcast 3rd Strike (a .cue or
  .gdi with its tracks, or their .zip or .7z) beside the ROM set and choose Custom soundtrack → Dreamcast arranged; its
  arranged stage themes play in place of the board's ([docs/DREAMCAST_MUSIC.md](docs/DREAMCAST_MUSIC.md)).
- **Arcade timing** (on by default): the processor slows down where the real board does, checked against a real
  board's published measurements ([docs/TIMING.md](docs/TIMING.md)).
- **A PC that only plays**: the launcher can open with the computer, full screen, straight into a game, and restart or
  shut the computer down from the game's menu, so a stick is all it needs (the launcher's Start up card).
  Each game also starts by itself from a command or a frontend ([more](docs/CABINET.md)).
- **A launcher** that checks your ROM set, sets every feature and both players' controls, hosts and joins online
  matches, and adds the game to Steam.

<img width="1092" height="804" alt="image" src="https://github.com/user-attachments/assets/ca7ca2fe-ff78-4358-8af7-4ff47f7c5e09" />

## Getting started

1. Download the build for your system from the [releases page](https://github.com/tmcleroy/sf3comp/releases) and
   unpack it.
2. Open the launcher (`SF3comp.app`, `sf3comp-launcher`, `sf3comp-launcher.exe`, the SF3comp app), pick a game and choose its ROM set
   (or drop it on the launcher). With `sfiiin.zip`, `sfiii2n.zip`, `redearthn.zip` and `jojoban.zip` beside
   `sfiii3nr1.zip`, 3rd Strike has the other games' stages too. Your ROM sets are only ever read.
3. Press **Play**.

- **macOS:** the app isn't notarized: the first time, right-click it and choose Open.
- **Windows:** the programs aren't signed: if Windows says it protected your PC, press More info, then Run anyway.
- **Steam Deck and Steam Machine:** in Desktop Mode, unpack the Linux download somewhere it can stay, open
  `sf3comp-launcher`, choose your ROM sets, and press **Add to Steam**; the game is then in Game Mode under
  **Non-Steam**.
- **Android:** install `SF3comp-android.apk` (64-bit ARM, Android 9 or later) and add your ROM sets from the phone:
  they are copied into the app's folder. Touch controls are on the screen until you use a gamepad (the stick
  wherever your left thumb goes down, **3P** and **3K** for all three punches or kicks at once; they can be turned off); Back or the screen's Menu button opens the in-game
  menu, which answers a tap.

Settings, save states and the board's settings memory are kept in your user folder.

## What you need

- **`sfiii3nr1`**: Street Fighter III 3rd Strike: Fight for the Future (Japan 990512, NO CD), as a .zip or .7z or a folder of
  its files. The launcher checks every file and says which is missing or different. Other revisions don't work: the
  port is made from this one's program.
- **`sfiiin`**: New Generation (Asia 970204, NO CD), and **`sfiii2n`**: 2nd Impact (Asia 970930, NO CD). Each plays
  as a game of its own, and beside `sfiii3nr1` gives 3rd Strike its stages, as **`redearthn`** (Red Earth) and
  **`jojoban`** (JoJo's Heritage for the Future) do too.
- Optional: **`sfiii3n`** (3rd Strike, Japan 990608, NO CD) and **`sfiii4n`** (4rd Strike), each a game of its own.
- [`dat/sf3comp.dat`](dat/sf3comp.dat) (also included in every release download) lists these sets and the files the
  games read, with their sizes and checksums: use a ROM manager (**clrmamepro**, **ROMVault**) to check your sets or
  rebuild them from what you have. See [MAME's guide to ROM sets](https://docs.mamedev.org/usingmame/aboutromsets.html)
  for how split, merged and non-merged sets work and why files may be missing.
- macOS 13 or later (Apple silicon or Intel), Linux x86_64 or ARM64 (SteamOS included), Windows 10 or 11, 64-bit, or
  Android 9 or later on a 64-bit ARM phone or tablet.
- A gamepad or stick is recommended (six buttons).

The CPS-3's program is enciphered; the port works out each set's cipher key from the set itself when the game starts.
No key is in this repository or in a release.

**Status:** early (beta). The whole game plays, and its translated code is checked against an interpreter
instruction by instruction. Played on macOS, a Steam Machine and a Steam Deck (online between a Mac and a Deck).
The Windows build runs the game exactly as the Mac's (checked frame by frame) but has not yet been played on a
Windows PC. The Android app has been played in Android's emulator, not yet on a phone.

## How it works

The game's SH-2 code is translated ahead of time into C++ from your own ROM set and compiled into the program; what
the translation did not reach runs in an interpreter. The parts the features touch (the fight, the computer player,
the stages, the drawing and sound code) are rewritten by hand as readable C++, each checked call by call against the
game's own code. The board (memory map, cipher, DMA, settings memory) is code written for this project. The CPS-3
toolkit is in [`cps3recomp/`](cps3recomp/), the game's code in [`games/sfiii3/`](games/sfiii3/).

## Building from source

With CMake, Ninja, a C++20 compiler, Python 3, SDL 3 and zlib, and your own ROM sets:

```sh
bash cps3recomp/tools/translate.sh path/to/sfiii3nr1.zip 0    # once for each set: its code translated (work/, never committed)
sh cps3recomp/tools/collection.sh                             # the three games and the one launcher, in build/collection
./build/collection/sf3comp-launcher
```

[docs/BUILDING.md](docs/BUILDING.md) has the other games' stages, the release builds for each system and the checks;
[docs/RELEASING.md](docs/RELEASING.md) how a release is made.

## Feedback and contributing

Bug reports and pull requests are welcome: see [CONTRIBUTING.md](CONTRIBUTING.md) for the rules (above all: nothing
from the game, ever, and never a key). Security reports go by [SECURITY.md](SECURITY.md).

## Related projects

| Project | What |
| --- | --- |
| [MARE](https://github.com/tmcleroy/mare) | Native ports of Sega NAOMI, Atomiswave, ST-V and Model 2, Sony ZN, Taito G-Net and Namco System 11 and 12 arcade games, in one launcher |
| [cps2recomp](https://github.com/tmcleroy/cps2recomp) | The same kind of port for Capcom's CPS-2 games, whose frontend, training and online play this one shares |
| [satrecomp](https://github.com/tmcleroy/satrecomp) | The Sega Saturn toolkit, whose SH-2 translator and interpreter this one started from |
| [recomp-common](https://github.com/tmcleroy/recomp-common) | The in-game menu, settings and launcher these projects share |

## License and credits

[GPL-3.0-only](LICENSE). [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) has the notices in full.

- The program cipher and the board's drawing rules follow MAME's CPS-3 driver (BSD-3-Clause; the cipher is Andreas
  Naive's work); no MAME code is here.
- The arcade timing follows [jtcores](https://github.com/jotego/jtcores)' SH7604 model in jotego's CPS-3 core
  (GPL-3.0-or-later), and its memory and DMA times are a real board's, as
  [Coin-Op Collection](https://www.patreon.com/atrac17/posts/coin-op-present-178070412) (atrac17) measured them.
- Names for the game's routines come from the PlayStation 2 decompilation (crowded-street/3s-decomp); some of the
  training mode's memory addresses from Grouflon's [3rd_training_lua](https://github.com/Grouflon/3rd_training_lua).
  No code of either is here.
- The launcher's look comes from the launcher of [wiiparty-recomp](https://github.com/arelkair/wiiparty-recomp) by
  arelkair (GPL-3.0-or-later), in `cps3recomp/recomp-common/launcher/`.
- The programs use SDL 3 (zlib), Dear ImGui (MIT), the Inter font (SIL OFL 1.1) and librashader (MPL-2.0 or
  GPL-3.0); the release archives carry their licenses.
- The Windows and Linux programs make arcade-monitor modes with [Switchres](https://github.com/antonioginer/switchres) (Chris
  Kennedy, Antonio Giner, Alexandre Wodarczyk, Gil Delescluse; GPL-2.0-or-later), downloaded at build time.

The repository holds no game data and nothing derived from it.

This project is not affiliated with, endorsed by, or sponsored by Capcom. *Street Fighter* is a trademark of Capcom
Co., Ltd.; "CPS-3" is a name of Capcom's, used here only to say what the program works with.
