# Features

Every feature is a switch of its own, in the in-game menu (the launcher's Settings page has only what is set before a game starts: the window and the arcade monitor). **Pure** plays exactly
as the board does; **Enhanced** (the default) adds free play and straight-to-the-title. `sfiii3 --list-features`
prints them all with their descriptions. Online, the host's choices of the ones that change play are the match's.

| Group | Features |
| --- | --- |
| Game | Widescreen (stage drawn out, or the board's own walls), Gill playable, free play, straight to the title, fight music from any stage, the definitive version's stages (New Generation's and 2nd Impact's, with their sets) and load ahead, arcade timing, run-ahead, rewind and a practice point, rapid fire |
| Cheats | No damage, no stun (each player), one hit knocks out, full super art gauge, infinite time |
| Training mode | Stage, hit boxes, input display, frame data and its log, frame meter, combo, damage, stun and parry readouts, health and gauge refill, start over |
| Dummy | Stand, crouch or jump; guard (always, after a hit, at random) and what it does after; parries, escapes throws, gets up quickly, mashes out of stun, reversals; record and replay (slots); played by the game at a chosen level |
| Alternative modes | Survival, endless battle, ring out, tag team battle (tag, knock-out, co-op and 2 vs 2), bonus games, stage viewer, model viewer, colour editor, attract mode |
| Board | Difficulty, damage, timer speed, rounds, event, bonus games, continue, demo sound, sound output (stereo or the cabinet's mono); the board's test menu |
| Display | Scaling, picture shape (4:3 or square pixels), a Bezels and side art page (bezels, side art: the game's own pictures, or a blur of the game, beside the picture: below), RetroArch shaders (and your own presets, from one shaders folder every game shares, chosen by name), zoom on a fighter or both, vsync, window size |
| Sound | Custom soundtrack (your own files, by song or as a playlist); Custom music volume |
| Screenshots | F12, as PNG; SVG pictures too |
| Pictures | Export pictures (the game's own pictures, Side art's, as PNG files), show the pictures folder |
| Scene export | Save scene (Shift+F12), record clip (Ctrl+F12) and its length, show the scenes folder |
| Video | Record video (Alt+F12), video size, save replay (Alt+Shift+F12) and its length, show the videos folder |
| Online | Ping and input delay shown, names hidden |
| Display | Input lag readout, FPS counter, Frame time graph, Overlay text |
| Replays | Keep my matches (the Replays page lists them to watch and to play on from) |

The table is the definitive version's (3rd Strike, 990512). 3rd Strike 990608 and 4rd Strike have
all of it but the other games' stages. New Generation and 2nd Impact have the shared part of it: free play, straight to the title, the board's settings,
cheats, training mode and the dummy, widescreen, online play, replays, run-ahead, rewind and the practice point, and the
input lag readout.

How each part works and what it was checked against: [games/sfiii3/PROGRESS.md](../games/sfiii3/PROGRESS.md),
[games/sfiii3/DEFINITIVE.md](../games/sfiii3/DEFINITIVE.md) (the stages), [docs/TIMING.md](TIMING.md) (arcade timing).

## Run-ahead

`run_ahead` (`Port::RunAhead`, `cps3recomp/port/auto_ahead.h`; as cps2recomp's) is Off, Auto, 1, 2 or 3 frames, Off by
default, and off online. It is kept by name (`run_ahead_id`), so a saved `run_ahead = 2` is still 2 frames and an older
build reads Auto as Off; `--features run_ahead=N` is N frames and `run_ahead=auto` is Auto.

- **Never past the game's own lag.** A press first shows some frames after it; run one fewer than that ahead, it shows in
  the very next picture, and further ahead its first frames would be skipped. The input lag search finds the number in a
  fight (it runs whenever run-ahead or the readout is on). Until then Auto runs 1 at most and a fixed choice as chosen.
- **Auto** goes by the port's time for a frame against the board's (16.8 ms). Down a level at once when 3 of the last 30
  frames are over it; up a level after 3 s with at most 1 over, when the next level's cost fits in 85% of it. A step up
  taken back within 10 s doubles the wait before the next (30 s at most). The thresholds are Spelunkomp's, from a Steam
  Deck.
- The input lag readout says `RUN-AHEAD AUTO -N`, N being the frames run now. `CPS3RECOMP_AHEAD_LOG=1` says each change.
- Checks: `tools/ci_smoke.sh` runs the controller, the cap and the setting on made-up numbers;
  `cps3recomp/tools/check_run_ahead.sh ROMSET [FRAMES]` compares every frame's hash with run-ahead on and off.

## One frame less

`one_frame_less` (`Port::LessFrames`, run in `Port::RunAhead` before run-ahead's frames; as cps2recomp's and
neogecomp's) is on the Input latency page, off by default, each player's own online, and left out of replays' settings.

- **Why there is a frame.** The game finishes a frame's object lists in sprite RAM, and its vertical blank interrupt
  starts the object DMA about 530 cycles into the next frame (`CPS3RECOMP_TRACE_DMA`); the board draws the picture
  from that list at that frame's end. So every finished frame waits a frame before it is drawn.
- **What it does.** As each shown frame ends, the board is kept, run a frame on with the controls as they are held (its
  sound dropped), and its picture shown; then it is put back, as run-ahead's frames are (it is run-ahead's code, a frame
  before run-ahead's own). In a fight a press first shows three frames on in all three games, so the frame run unseen
  is the board's next picture, pixel for pixel. What a game shows the very next frame (a Start on the screens between
  fights; a few pixels of 2nd Impact's gauges after some presses) is a guess there, and comes when the board shows it.
  The input lag search counts the frames shown (2, not 3), so run-ahead's cap is one less with it on, and the two
  together never pass the game's lag.
- **Not** while run-ahead may not run (paused, slowed, fast forward, a mode with a spare machine, the menu open).
- Check: `cps3recomp/tools/check_one_frame_less.sh ROMSET [FRAMES]` (`GAME=`): the state hash the same with it on and
  off, and every picture shown with it on the next frame's with it off, but where the controls changed that frame.

## Rewind and the practice point

Two switches on the Game tab of the in-game menu, off unless chosen, in every game
and never online, nor while a match replay plays (its own Backspace and seeking are its); as cps2recomp's.

| Switch | Keys (gamepad) | What it does |
| --- | --- | --- |
| Practice point | `]` sets it (the left shoulder held half a second), Backspace goes back (the shoulder tapped), Backslash replays (the shoulder with the left trigger held) | The game as it is that instant, kept in memory and put back at once, as often as you like. Replay shows your last attempt from the point again, the controls as you pressed them, until you press a button |
| Rewind | hold R (the left trigger) | The game runs backwards, three times as fast as play, through its last half a minute or so, without sound; let go and play on from there |

Until a practice point is set, Backspace (the left shoulder) is training's Start over, as before. With rewind on, the
left trigger rewinds while the game runs (stopped, it still goes on a frame at a time), in place of the tag team
battle's Tag (Start still does it).

**Rewind** keeps the game's state (a save state's, `Port::KeepState`, and a guest stage's board's beside it) every 3
frames, before the frame runs, with that frame's controls, in a ring of at most 600 (`cps3recomp/port/rewind.h`,
`StateRing`). Each state shares the blocks that are the same as the one before it, as the instant replay's do
(`BlockState`, which is `Port::InstantState`), in blocks of 4 KB rather than 64: so half a minute of a fight is
about 140 MB (on a New Generation or 2nd Impact stage, whose board is kept too, about 230 MB; 384 MB at
most), and keeping one takes 1 to 2 ms. Held, each tick puts the newest back and runs its frame
again with its controls, drawn and unheard, so the game goes back three frames a tick; the frame count goes back with
it, the instant replay's states start again from there, and a match being kept for the Replays page ends there, as
a save state loaded ends it. **The practice point** is one state kept by `]`, put back by Backspace, and the controls
of every frame since, which Backslash plays again from the point until a button is pressed that was not held when it
began.

`--keys TICK:]`, `TICK:k1` and `TICK:k2` press them in a headless run, and `TICK:w` holds rewind down (again: lets
it go); a movie (`--movie`) follows the frame count back. `cps3recomp/tools/check_rewind.sh ROMSET [FRAMES]` checks
that the game comes out as it would without them: on and unused, every frame's hash the same; a point set and gone
back to 300 frames later, rewind held 60 ticks, both with run-ahead at 2, and the point's replay, each ending on the
straight run's hash. `CPS3RECOMP_REWIND_LOG=1` says every 10 seconds how many states are kept, their memory and what
keeping one took.

## Side art

The Display page's **Side art** fills the room a 4:3 picture leaves in a wide window (or beside widescreen's wider
picture, on a screen wider still) with the game's own pictures: the title and the art of the opening, and each
fighter's portrait from character select. None of it is shipped. The pictures are made only by the launcher's **Tools > Make side art** (every game's at
once, `--make-side-art-here`); a game never makes art as it plays, not for Export pictures either: until they are made,
a notice says to make them on the launcher. Each game program runs itself again unseen and unheard for a few seconds
(`--make-side-art FOLDER`), from the power on through moments that
`game.cfg` names (`side_art_N = name | frame | x y width height | features | controls`, with `side_art_features` and
`side_art_press` for every run; a moment can draw only some of the scene export's layers, `layers NAMES [X Y W H]` (names joined by +: tilemap1-4, objects-N, text, a trailing * a prefix, a leading ! leaving one out; `SIDE_ART_LAYERS=1` prints each moment's layers); the attract show's pictures in a run without free play, the portraits in one that
walks the cursor through character select), and keeps the pictures in `side-art/` beside the game's saves. They are
made again by the launcher when `game.cfg`'s moments change (pictures made for an older list are shown until then).

| Row | Choices |
| --- | --- |
| Side art | Off, On (one picture each side), Split (one picture's left half on the left, its right half on the right), Blurred game (the game's own picture, live, enlarged, blurred and dimmed: no pictures to make, below) |
| Side art blur | (Blurred game) Medium, Light (half as blurred), Heavy (twice as blurred) |
| Side art size | Fit (whole, over a blurred, darkened copy that fills the side), Fill (as large as fills the side) |
| Side art picture | Title and opening (the title on the left, a picture of the opening on the right: 3rd Strike's Gill, 2nd Impact's Hugo, New Generation's Alex); Follow the fighters (in a match, player 1's fighter's portrait on the left and player 2's, turned to face the picture, on the right; the game's own between matches); one picture by name for both sides; Cover (the launcher's cover of the game, downloaded or your own, on both sides) or Two covers (its next cover on the right) |

3rd Strike also makes a few pictures from each character's arcade ending ("Ending: Alex"...): a run of its own for each,
`--features "@ending=N"` (a `@NAME=VALUE` among the features is a run argument for the game's sources, not a feature),
that chooses the character and wins the last match unseen; the pictures are the art band of the ending's letterbox,
without its caption.

**Export pictures** (Game > Pictures) writes the same pictures as PNG files, exactly as the board shows them, to
`exports/pictures` beside the saves, as "<game> <name>.png" ("Street Fighter III 3rd Strike Fighter Chun-Li.png"),
making them first, in the same unseen run, where they are not made yet; **Show pictures folder** opens that folder.
For tests, `--keys TICK:cpictures_export` chooses it.

**Blurred game** needs none of that: each side shows the game's own picture as it plays, enlarged to cover the window,
blurred and dimmed to 55%, under the picture and never over it. The crop is half way between covering and stretching, so
a wider window still shows the action. It is drawn on the graphics card, in every way the picture is shown: SDL's GPU API
(the picture made a quarter of its size, halved with linear filtering to the size Side art blur blurs at, 1/8 for
Medium, 1/4 for Light, 1/16 for Heavy, four small separable 9-tap passes there, the taps a texel apart, then one stretch over the window), OpenGL under a RetroArch shader (the same passes, from the picture before the shader), and
SDL's renderer (linear halvings). Nothing is read back and no pixel is blurred on the processor, so it adds no input lag.
It takes the bezels' place (the bezels are not drawn while it is on), and only fills what lies outside the picture, with
widescreen and zoom as with the other choices. The Bezels and Side art rows are on their own page under Display.

Your own `left`, `right` or `split` in `side-art/` (a PNG, JPG, GIF or BMP) is shown in place of what was made. Side art is
painted over the bezel, where there is one, and with it on the window opens 16:9. Not on Android, where the game
cannot run itself again. Each game's moments: 3rd Strike (and its later set) the title, 12 pictures
from the opening (Gill, Akuma, Dudley, Sean, the handshake, Elena, Remy, Urien, Twelve, Yun, Yang, Chun-Li) and all 19
fighters' portraits; 4rd Strike the same but Chun-Li's, and 20 of its 21 portraits (Gill's among them; not the one it
names SUV); New Generation the title, 11 pictures from the opening (Alex, Gill, Ryu, Ibuki, Dudley...), the demo's VS
screen, the ranking screens' Alex and Ken and 10 portraits (Yang shares Yun's place at character select: none of his
own); 2nd Impact the title, Hugo three times from the opening, two demos' VS screens, the ranking screens' Alex and
Ken and 13 portraits.

**Finding new pictures** (a developer's tool): `--art-scan FOLDER` runs the game unseen from the power on (`--frames N`,
4000 by default; the attract show, free play off, unless `--features` says; pass your own `--eeprom`) and picks candidate
illustrations itself (`cps3recomp/port/art_scan.h`, which knows nothing of the board: it gets each frame's layers). It
looks at every 4th frame without the text layer, finds each shot (no cut; a picture may move a little or fade, a slow
crossfade starts another), and from each that lasted half a second keeps the look that changed least (the plateau of a
fade); it drops near-black, nearly flat and near-duplicate ones (a small brightness hash against everything kept).
`ART_SCAN_HOLD=N` makes the half second N frames. It writes each as `NNNN-fFRAME.png` and `index.txt`: file, frame, why, the
layers with something in them, and the bounding box of what is not the backdrop. `ART_SCAN_LOG=1` prints each look's change.

## Screenshots

F12 saves the picture as the window shows it, at the board's size (384 by 224, wider in widescreen), with the readouts
on it but not the camera's zoom, to `screenshots/` in the game's folder, as `<game> <date> <time>.png`. Where it went is
said at the bottom for a few seconds.

**SVG pictures too** (the Game page's `export_svg`, cps2recomp's) writes an SVG beside each screenshot's PNG, and a
scene's `scene.svg` (below). Each of the
board's pixels is a square of the SVG's grid, so it scales to any size exactly: what a row has of a colour side by side is
one rectangle, made taller where the rows below have the same, each colour's rectangles one path, and the picture's
commonest colour one rectangle behind it all (`image_files::WriteSvg`, cps2recomp's `model/image_files.h`). It is shown
three times the board's lines, its pixels in the Display page's shape (`port::SvgSize`), and drawn with
`shape-rendering="crispEdges"`. Drawn, it is the PNG pixel for pixel.

## Video recording

The in-game menu's **Capture** tab, every game (`cps3recomp/port/video_record.h`, cps2recomp's). **Record video**
(Alt+F12) records what is played and heard as an MP4 in `videos/` in the game's folder, as `<game> <date> <time>.mp4`,
until the row (now **Stop recording video**) or Alt+F12 again; quitting the game finishes it too. The picture is as
screenshots (F12) take it, readouts and all, without the port's lines at the bottom (the speed, the zoom's label, what
was saved: the window says **RECORDING VIDEO** and the time all the while, the video doesn't). The sound is the board's
as heard and the custom soundtrack's, mixed at 48 kHz.

The picture is made larger with each of the board's pixels a sharp block (only the edges between blocks blended, as
the Display page's Sharp scaling does), in the shape the Display page shows it in (4:3, or square pixels); **Video
size** chooses 3 times the board's lines (672, the default), 2, 4 or 1080 lines. The size is the game's widest picture's
(its widescreen), fixed for the file: a narrower picture has black beside it. The video's time is the game's: a frame
for each of the board's frames run, so stopped or in the menu nothing is recorded and slowed or sped up it plays at the
board's speed.

It is H.264 (Constrained Baseline, BT.709 said in the stream, a key frame every two seconds) and AAC-LC at 48 kHz, which
every player, browser and phone plays: minih264 and minimp4 in `cps3recomp/third_party/`, FAAC downloaded at build
time. The encoding is done on a thread of its own: should it fall behind (a slow machine at a large size), a picture is
left out and the one before shown longer, the sound all kept, rather than the game held up. `--record-video FILE.mp4`
records a whole run, from its first frame to its last, headless or not; headless (or `--unthrottled`) nothing is left
out, the game waiting for the encoder instead, so `--movie M.txt --headless --record-video M.mp4` makes a movie's play
into a video faster than it plays.

**Save replay** (Alt+Shift+F12, the same page) saves what was just played as a video, with no recording started: the
last 30 seconds, or 60 or 10 (**Replay length**; Off keeps nothing). All the while the port keeps the game's state once a
second and every frame's controls (`Port::ReplayKeep`, before each frame runs). A CPS-3 state is about 10 MB, most of
it the board's 8 MB of character RAM, and little of it changes in a second: each state kept shares its unchanged 64 KB
blocks with the one before (`Port::InstantState`), so 30 seconds is about 36 MB. On a New Generation or 2nd Impact
stage the stage board, which a save state does not hold, is kept beside each state the same way (about 60 MB).

Asked for, the frames are run again from the oldest state with those controls, in place of the port's own machine and
game, which are put back as they were after each tick (as run-ahead's frames are; the picture, the controls and the
switches kept by hand, as for a spare), and the stage board stepped as play steps it (`Port::ReplayMake`). They are run
in the time the window's tick has to spare before its next frame, a little over half of it, and only when that is more
than a swap of the machines and a frame have been taking, so that the game goes on at its speed; on a fast machine a
30-second replay is made in a few seconds. At each state kept the replay is put back to it, so that anything a frame
run again does differently lasts a second at most. `games/sfiii3/checkreplay.sh` checks it: on 3rd Strike's own stage
and on a guest stage, every picture and every frame's sound of the replay is the one the play had, and the play with a
replay made is the play without one. The custom soundtrack is not in it (its player is the port's, not the game's),
and online play keeps nothing.

## Scene export

The picture taken apart (`cps3recomp/port/scene.h`, cps2recomp's, with the same files and `scene.json`; the in-game
menu's **Capture** tab (Scene export), every game). **Save scene** (Shift+F12) writes a folder in `exports/scenes/` beside
the saves: `picture.png`, the picture as the board drew it, and each of its layers by itself, with nothing where the
layer has nothing. A CPS-3 has no fixed layers: its picture is the frame's object list drawn in its order, with the
board's four tilemaps among the objects, and the text layer over all of it. So each run of the list that is one
tilemap's lines is a layer (`tilemap1` to `tilemap4`; in widescreen `tilemap1-ends` and so on, a far layer's ends filled
in the added columns), each run of objects between them another (`objects-0` on: how many tilemap runs are behind
them; the objects hold the fighters, the panel and parts of stages), and the text layer `text`. A fight on New
Generation's or 2nd Impact's stage has that stage's layers too (`stage-...`), behind the game's, and its pieces in front
of the fighters in front of them. `scene.json` lists the layers back to front; laid over each other on the backdrop
colour in that order they make `picture.png` again.

Each layer is the frame drawn again from its records (`native::Rasteriser::Split`, from the frame the picture was drawn
from: `Machine::ShownFrame`), whole, what the layers in front of it cover too. The board's shadows and highlights are
blends: they darken or lighten what is already drawn under them. Each is in the layer it falls on (every layer is drawn
with every blend of the frame, as the board would draw them over it), so that the layers put back together make the
picture exactly, and a fighter's shadow stays on the floor in the diorama rather than floating as a layer of its own.
Every scene is put back together as it is taken and checked against the picture: one the layers do not make again, or
one the game made of more than one picture (a stage fading or sliding in, the ring out's way down), is saved whole, as
the one layer `whole`. **Record clip** (Ctrl+F12) does the same for every frame of 3, 5 or 10 seconds (**Clip length**),
each layer's frames in a folder of their own (`objects-0/0001.png`...), with each frame's layers in `scene.json`; the
files are written by threads beside the game. With **SVG pictures too** (Game page), a scene also has `scene.svg`: the
backdrop and each layer back to front, each a group (an Inkscape layer).

In a round (every game), a scene and each frame of a clip are split by what is in them as well (`parts` in
`scene.json`, cps2recomp's): `part-stage-behind`, `part-other` (shadows, sparks, projectiles, the round's banners),
`part-player1` and `part-player2` (in front the one the picture shows in front where they are over each other), `part-stage-front` (a stage's pieces in front of the
fighters: Remy's stage's bollard) and `part-panel` (the text layer: the life bars, the timer, the meters). A fighter is
told by its objects (6 bits a pixel, a palette below 0x20, not a blend), and whose by its palette: the palette DMA puts
player 1's at colours 0x000-0x3FF and player 2's from 0x400. Each part is whole where another covers it, and laid over
each other they too make the picture (but where a spark or a projectile is in front of a fighter, or the two fighters are drawn among each other's,
a throw's: the parts' order is fixed, `part-other` behind the players, one player over the other). A saved scene also has each object by itself (`entries` in `scene.json`, their
pictures side by side in `entries.png`, and `entry-map.png`, which object is in front at each pixel): a CPS-3 object is
a tile or a few, so an object here is a head of the board's list, all its tiles (a fighter's whole picture, a tree), drawn by itself
with any shadow that falls on it, as its layer has it.
In a training session with hit boxes or a readout on, `overlay-boxes.png` and `overlay-hud.png` hold what the port
draws over the picture, and `scene.json` lists the hit boxes, each with its player. The diorama shows the parts by
default, lets you pick out an object, and puts each player's hit boxes just in front of them.

`games/sfiii3/checkscene.sh` checks it: at the title and in a fight, on 3rd Strike's own stage and on New Generation's,
in 4:3 and widescreen, headless and through the window's GPU path, every scene's layers and a clip's every frame put
back together make the picture pixel for pixel, and so do a fight's parts (`part-other` behind the players or in
front of them, either player in front); with run-ahead too; each object by itself is its layer where it
is in front; and a training session's scenes have the overlays and both players' hit boxes.

**The scene diorama** (`tools/diorama/diorama.html`, cps2recomp's, unchanged) shows what these save as cut-outs at their
own depths: the launcher's **Open diorama** (Games page, Tools) opens it in the browser, as does opening the file
itself; then open a saved folder (or drop it on the page). Turn it, pull the layers apart, hide or solo them, take a
photo or record a video, save it as a 3D model (glTF). It loads three.js from jsDelivr; nothing leaves the browser.
