# Street Fighter III 3rd Strike: progress

## Native / emulated

- The board (`cps3recomp/machine`): own code, no emulator. SH-2 from satrecomp.
- The game's SH-2 code: translated ahead of time (`cps3recomp/tools/translate.sh`, 23,970 blocks from attract mode
  and nineteen seeds of made-up play; checks in `tools/check.sh`: interpreter and translation the same over 6000 frames
  of each, 3.56 M dispatches compared block by block, 0 different). 287 fps headless on a loaded machine (the
  interpreter: 15). Code not reached by the recording runs in the interpreter.
- Picture: the native video interface drawn by its CPU rasteriser (`cps3recomp/video/raster.cpp`), the board's video memories
  made from the interface (2026-11-05); the board model's renderer (`cps3recomp/video/renderer.cpp`, MAME's drawing rules) with
  `--board` and in the checks, the reference.
- Sound: own 16-voice mixer (`cps3recomp/sound/pcm.cpp`), not listened to yet.
- Frontend: cps2recomp's port/ (window, SDL_GPU presenter, shaders, menu, HUD, zoom, bindings, netplay, run-ahead,
  save states) on the board through `runtime/system.h`; recomp-common's launcher (`cps3recomp/launcher`).
- Not yet: Linux/Windows release builds (Linux on ARM and x86_64 compiles and matches the Mac's hashes), ring out and tag team,
  the model viewer and music player, the colour editor.

## Game facts

- Set `sfiii3nr1` (Japan 990512, NO CD: the Fightcade revision, the owner's choice on 2026-11-02; as MAME 0.264 lists it, non-merged). The 990608 `sfiii3n` also runs (only SIMM 1 differs). Program: cartridge ROM (BIOS, 512 KB) + SIMM 1-2 (16 MB, the game's code
  runs from 0x06000000). Graphics and samples: SIMM 3-6 (64 MB).
- Cipher keys: found from the set at load (`machine/crypt.cpp`), never stored.
- The BIOS checks each program SIMM's flash ID (04 / AD) with the SH-2's DMA from the cache-through mirror
  0x26000000; the DMA reads past the cipher.

- Widescreen (Game category: it changes play): 64 columns more each side (the renderer's margin: tilemaps drawn on,
  objects and the text layer moved over); in a fight the camera's ends (02026CF4/CF6 right, CF8/CFA left) are
  narrowed by 64 so the picture never shows past the stage. The stages' things the game left out past its 384 columns
  are drawn into the margins (range_x_check widened for the display entries; checkpopin.sh, every stage); the window
  takes the picture's shape when it is switched (Game::widestPicture; checkwide.sh).
  Invisible walls (widescreen_walls): the limits left as the game sets them, the world drawn off centre near a stage's
  end (Renderer::shift) and the text layer (the panel) centred: the state hash is the same as without widescreen.
- The board's game settings (Board page: difficulty, damage, timer speed, rounds against the computer and between
  two players, event, bonus games, continue, demo sound): the settings EEPROM's bytes 0x21-0x24, 0x25, 0x27, 0x02,
  0x05 (and their copy 0x30 on), found by changing them in the test menu and comparing the EEPROM (each word holds
  the game's bytes low first: until 2026-11-02 they were written one byte off, so difficulty set the damage); written before the board starts, so a reset takes a change; on a blank EEPROM (the first
  start) the game's defaults go over them, so they take from the next start.
- Straight to the opening (skip_intro, Enhanced): the first 760 frames (memory checks, region warning, Capcom's
  logo) fast-forwarded. Cheats: no damage, no stun (each player), one hit knocks out, infinite time.
- Play as Gill (Game page, host's online): the chosen character's byte (0x02011387/88) set to Gill's 0 while no
  match is on; Gill vs Gill in a training session and a one-player game as Gill seen in pictures.
- Fight music (Game page, host's online: it changes the driver's RAM): the game asks for a song with 0x061394D0
  (r4: song or effect, 16 callers); a stage song asked for (10-41, two a stage) is changed for the chosen stage's.
- Animations (model.cpp): a character's record holds ten lists of animations (+0x1AC on, each a list of longs, each an
  animation's address: Alex's 0x061DE53C on); an animation is cells of 16 bytes (the first word's high byte the
  frames shown, below 0x100 a command, 0xFAFF holds; the fourth the picture); the record's +0x200 is the animation
  playing, +0x204 its cell (in fours of bytes), +0x214 the frames left of it, +0x20C the step; 0x06089848 advances it.
  The model viewer (2026-12-24, neogecomp's) is worked from a panel (cps3recomp/runtime/model_panel.h, drawn by the port):
  an animation (A0..J159, the ones a character lacks passed over) played, stepped a frame at a time, or all in turn, and
  saved. A hook at the game's char_move (AnimationHook) has it find the viewer's frame, whatever the game has begun in the
  record meanwhile. checkmodel.sh runs every animation of every character (GAME=sfiii3n and sfiii4n too).
- Stage viewer (the Alternative modes' mode; the training page's own entry removed 2026-11-06): Machine::onlyStage draws
  the board's own stage objects and no text layer (or the stage board's picture alone). 3rd Strike's 20 stages and New
  Generation's and 2nd Impact's 28 (2026-11-08; checkviewer.sh).
- Survival, endless battle and team battle (games/sfiii3/src/battle.cpp, as cps2recomp's fight/battle.h): a board
  reset to character select for two players, that machine kept, and each next match made on a spare machine
  (runtime/spare.h, cps2recomp's) from it while the knock-out plays (six of its frames a frame, about 70 frames of
  the port's), then put in the port's place: no screens between fights. Characters by kChosen, the stage by kStage,
  the computer's sides by record byte 3, a match decided by kRoundsWon. Endless: no panel (the text layer not drawn),
  no clock, the loser replaced, a side a person's while they touch it. Survival: the player's character kept with
  its health (and a tenth back), a new opponent each time. Team: the loser's next on fresh, the winner with its
  health. Seen in pictures and logs; not hand-played.
- Play-test fixes (2026-11-06; `games/sfiii3/checkmodes.sh ROM BUILD`, headless, judged by modecheck.py, fails on the
  code before and passes after): the stage viewer's camera taken from the first frame its stage is shown (it followed
  the unseen fight's, held at the stage's middle and shuffling, until that fight's entrances were over: ~280 frames),
  its music the stage's own or none (another stage's was silent), Infinite its first choice; survival keeps player 1's
  super art gauge from one opponent to the next; ring out puts a win's 40 seconds on the computer's play time
  (Control_Time, 0x02011372: its level, as the arcade's Update_Level_Control does for a person's win) as each next
  opponent comes on; the modes' dice seeded from the time (the seed was the frame count of a machine just reset: 0,
  the same teams every time); the tag style's fights made before the first fight is seen, one for each pair of
  characters the teams can have on (both sides' next fights were made while the fight went on, three spare frames a
  frame each, four 8 MB states kept and put back for each: 6-20 ms more a frame at the round's start and after every
  tag; now 0 spare frames in a frame shown), and the spares' frames run several to a load (runtime/spare.h,
  RunSpareFrames); Parry the ball from the menu sets up the stun gauges as a match's set-up would (0x061186F2's work:
  the most stun was 0, so the first ball stunned); the model viewer and colour editor black until the round is on,
  the versus fight's intro not shown.
- Play-test fixes, the second (2026-11-06, Steam Machine; checkmodes.sh's view_*, edit_* and tag_* runs, each with a time
  limit, fail on the code before and pass after): the model viewer and colour editor hung the program, its picture
  black, with an animation chosen or "Play all" (the menu keeps both): the animation was put in the fighter's record in
  the entrances before the round (now from the round's first frame only), and only its address and frame were put in,
  not its frames' size (4 or 6 longs, in the two longs before it) nor the rest set_char_move_init sets, so a frame was
  read across its ends and the game's animation code ran into what is not code (illegal instructions), inside one frame
  for good (Guest::Call's inner dispatch has no limit). Now begun as the game begins one (model.cpp's BeginAnimation;
  what has no frames' size before it is passed over), and char_move (fight_boxes.cpp) stops for the frame after 4096
  commands (an animation of the viewer's whose commands begin another that begins it again went round for good). "Play
  all" from the first animation for 20000 frames on each of the 21 characters (400-1000 animations begun each): no hang,
  no illegal instruction. Tag team:
  the picture held over a tag's first frames (holdPicture) was set only in the tag-style fight's frame, so a tag as the
  round was decided (the computer's partner brought in as the clock ran out) held the picture for good: the game went on
  unseen (and the model viewer started after it stayed black). Now set every frame (ModesFrame).
- Second play-test's fixes (2026-11-06, the Steam Machine; each check written first and failing on ea48e7b, DEFINITIVE.md
  "The second play-test"): New Generation's stages jittered 2 pixels back and forth with the fighters standing still (its
  camera code takes its whole step; the stage alone's step was made for the others' 80 in 100); the training session's
  Stage row has New Generation's and 2nd Impact's stages (it never had: a choice past its list crashed the session); a
  stage board's stage (the guest stages, the modes' 3rd Strike stages) is composed with its pieces in front of the
  fighters over them (the list heads' priorities handed over; four buffers in the one frame, CPU and GPU, four passes in
  the two pictures). Checks: checkguests.sh (the jitter, the layers against each stage game's own match, the sessions),
  checkpictures.sh (3rd Strike's own stages: the jitter in training sessions and the endless battle's stage behind, the
  layers against its own fights), both run by checkstages.sh.
- The coin setting (test menu, system settings): EEPROM byte 0x01, 0-17 coins and credits, 18 FREE PLAY; the game's live copy
  of the system settings is at 0x02000004 in main RAM, the same in all five Street Fighter III programs. Free play writes
  18 there and nowhere else (`games/shared/sf3/free_play.h`).
- The board's sound (test menu, system settings, SOUND): EEPROM byte 0x07, 1 JAMMA (mono, the default) or 0 EXTERNAL
  (stereo), read at start-up into the driver's stereo byte 0x02079C5B. The port sets EXTERNAL (board_sound: Stereo) since
  2026-11-06: in JAMMA the driver gives every voice both sides, so the knock-out's boom (voices 10 and 11, one sample
  each side, keyed a sample apart) played twice on both, +6 dB, flanged, and clipping (198 samples in the first second
  of checkko.sh's knock-out; 1116 in 12000 frames of that game, 6 with EXTERNAL). The knock-out's timing is the game's
  (3sx's slowf.c and eff84's Time_Data): the message holds the game 90 frames (+1), then 93 frames of slow motion at a
  quarter, a third and half speed, counted by vertical blanks; the sound driver runs at every one, so the sound is not
  slowed. checkko.sh checks all that (and what the window's frontend plays, at 48 and 44.1 kHz) against --board.
- Credits: byte 02007CE0 (free_play keeps it at 2). Round clock: byte 02011377 (seconds; infinite_time).
- The DMA-done interrupt (level 10) drives the game's queue of character and palette DMAs (handler 060004D0 calls
  06138230: state word 0207603C, queues at 0207803C / 0207844C). Its timing matters: with the board's clock read
  stale inside a CPU slice the queue stuck and the fighters were never loaded.

- Training mode (games/sfiii3/src/training.cpp on cps3recomp/fight/session.cpp, cps2recomp's session without its
  modes and battles): the menu's Start (board reset, way to character select worked unseen, player 1 choosing for
  both), Start over (sides swapped or not), no clock, combo readout, input display, frame data and meter, health
  refills, the dummy (the toolkit's: stand, crouch, jump, guard, record, replay), hit boxes, full meter, a stun readout (taken / the most), a parry readout (parried on which frame of the window, the wrong
  window, too early or too late by so many: windows at 02026335.. per the training script; all four outcomes seen), a dummy that parries
  (it learns each of player 1's animations' frames until its attack comes out and taps 2 frames before, again no
  sooner than 18 frames on: 168 parries to 63 hits over three seeds of made-up play; misses are mostly throws and
  first sightings; projectiles parried as they come within three frames of their closing speed: 7 of 8 of Gill's
  fireballs), guards (standing against jump-ins and the overheads it has been hit by, moves within 280 and projectiles within 160), escapes throws, quick-stands, mashes out of stun (while its reaction is the stun's, routine_no 1/25, and the timer two bytes on from kStunMost not near its end), a stage
  choice (0x020154F5), the frame data log. Seen working
  in a made-up fight's pictures only. Frame data is read once a frame from the records (not the game's own steps)
  and checked on one move so far: Alex's standing LP reads startup 5, active 2, recovery 8, and the training script's
  recorded animation a444 has it hitting on frames 5-6 (a hit counts the frame after the box is out). Checked in bulk with
  `games/sfiii3/framecheck.py` (SFIII3_MOVES=1 logs each move; the reference is the training script's recorded
  animations, not in the repository): Alex's startups agree on every move recorded (123 of 123 in 12000 frames of
  made-up play, the recordings' first hit frame counted from 0 being startup less one; a hit registers on the step its
  box is out). Active differs when a move connects (the hit's freeze and the box taken away at the hit: the reference
  counts its own way); whiffs agree. Recovery and advantage are not checked against anything yet. "Nobody knocked
  out" puts health back to full below a quarter (no hook on the game's knock-out yet). The player records, boxes, camera and meter places are facts from Grouflon's 3rd_training_lua (no licence:
  facts only, no code), made for the 990512 set; life and positions checked on this 990608 set, the rest seen to
  work in a fight's pictures only.
- Training's drills (2026-11-10): the hit confirm drill (the toolkit's session: every game's), the red parry drill
  (training.cpp: a guarded hit opens a try, a parry before player 1 is free makes it) and the scenario "Evo Moment 37"
  (scenario.cpp: the character choice steered to Ken and Chun-Li with her second super art, player 2's controls the
  scenario's, player 1's health one point, the round started over after each try). Checked headless: the scenario's
  super comes out every try (17 hits when none is parried), scripted taps that parried one and two hits read as 1 and 2
  and then "hit after"; guarding the computer's strings without parrying read as 46 tries, none made. Not checked: a
  whole super parried, a red parry made (nobody has played them).
- Training's play-test fixes (2026-11-06; `games/sfiii3/checktraining.sh ROM BUILD`, headless, player 1's play scripted
  movies, judged by trainingcheck.py from SFIII3_TRAINING_LOG's frames, SFIII3_PARRIES and CPS3RECOMP_HUD_LOG's HUD
  lines; each check fails on the code before and passes after):
  - The combo readout counted every hit of a session as one combo: 3rd Strike takes a hit's damage the step after its
    contact, when the one hit already reads as reeling. A combo now goes on only while the player has not been free
    since the hit before (session.cpp).
  - The parry readout named grounded parries anti-air: a tap forward on the floor opens the forward window and the
    anti-air one (waza_flag[12]) together, and the last opened was named. A parry is named by the game's own reaction
    (31/32 high: forward, or anti-air against a jump's attack, jump_att_flag; 33 down; 34/35 in the air).
  - The dummy's parry and throw escape are shares, 100% down to 10% (Off and 100% keep the old settings' numbers 0 and
    1; dummy_tech's old "At random", 2, now reads 90%), thrown with the dummy's dice (in the session's state): 50% parried
    41 of 88 scripted attacks, escaped 25 of 47 throws.
  - Mashing out of stun went on after the stun, and its moves came out: the stun timer is mashed below 0 and left
    there (254). The dummy mashes only while its reaction is the stun's and stops a few timer counts before its end.
  - The computer's level (dummy_level, with Played by the game or Watch): its play time (Control_Time) held where the
    level of eight begins in the board difficulty's table (Level_08_Data); at 8 it took 1023 of player 1's health in
    6000 frames, at 1 603.
  - The input display shows nothing for neutral, and a button pressed with the stick in the middle as the button alone.
  - The frame data log stopped for good at the first move with no numbers (hit out of, or never able to hit): its start
    was left open. And a hit or guard takes the attack's boxes away, often the step they come out, so a move's active
    count went by when it met the other (2 LP: 2 and 6): a move's attack now counts as out on the step it met the other
    (its meoshi_hit_flag set, or the other hit by its record) and on through that animation frame. Every scripted move
    written, the same numbers for the same move hit or guarded; a note at the bottom of the screen says where the file
    is as each move is written.
  - The training page's Stage viewer removed (the Alternative modes' stage viewer is the mode).
- The third play-test's fixes (2026-11-07, the Steam Machine; each check written first, failing on 3bbe95e, passing after):
  - Stage viewer: "guest stages should be available in stage viewer mode. also in stage viewer Qs stage is dudleys". Its
    list was the characters' 21, Q's among them: Q has no stage of his own (the game meets him on the fight before's,
    0x02016D81 kept from the stage byte at 0x0609AEE8) and stage number 18 builds Dudley's stage (the head's routine word
    4, the same picture). Now 3rd Strike's 20 stages, then New Generation's 13 and 2nd Impact's 15 (made alone on the
    stage board as in a fight, their own music, none with None); Q's number passed over in the modes' turns and shuffles
    too; a viewer on one stage stays on it (it shuffled to another after the endless battle's "Shuffle every"). Infinite
    goes through 3rd Strike's stages only (the second board that scrolls the next one in is the same game's).
    checkviewer.sh: ground truth is each stage's own fight (training sessions on it, SFIII3_STAGE_PICTURES: its layers
    alone); stagecheck.py names each entry's stage by its colours (its own 0.79-0.97 of its colours shared, the next
    other at most 0.54) and hears its music. On 3bbe95e: Q's the same stage as Dudley's, 28 stages missing.
  - Widescreen switched in the in-game menu was letterboxed: the game gave the frontend no widest picture
    (Game::widestPicture, as the CPS-2 ports give it), so the window was made 4:3 at start-up and never took another
    shape. checkwide.sh works the real frontend's menu (CPS3RECOMP_MENU_SCRIPT) and reads back what the window was shown
    (CPS3RECOMP_WINDOW_SHOT; the GPU presenter offscreen at 1280x720 with CPS3RECOMP_WINDOW_OFFSCREEN, under the GPU lock)
    against a run started so, both ways, the opening and the stage viewer: on 3bbe95e the window stayed 896x672 with
    16:9 in it. The GPU and CPU presenters themselves gave the same picture switched as started (no presenter sizing at
    start-up found). Not reproduced: the Steam Machine's gamescope full screen (no access); the user's play-test is the
    test there.
  - Pop-in at the widescreen picture's edges: the stages' things (crates, sawhorses, signs, people: effects) are pushed for
    drawing by the display entries (disp_pos_trans_entry_r and kin, 0x060B65E0-0x060B6B00) only while range_x_check
    (0x060B6404) finds their place within 193 columns of their layer's middle, so in 16:9 each came on whole 64 columns
    inside the edge. With widescreen on, for those entries only, the range is 193 + 96 (widescreen.cpp, a lift on 3rd
    Strike's board and its stage boards); range_x_check's other callers and range_x_check3 (projectiles: play) keep the
    game's. New Generation's and 2nd Impact's own range checks keep things within 272 already. checkpopin.sh
    (SFIII3_POPIN_CHECK): the stage viewer over all 48 entries and training fights of made-up play on all 49 Stage rows,
    widescreen; a stage piece appearing or going whole in the margins, a tilemap cell going from nothing to something
    there, or an end column with nothing of the stage, beyond what the stage does between them (animation, things it
    brings on; and seen so in the picture). Without the widened range (3bbe95e's) 7 runs failed: the viewer on Dudley's
    stage 16 pop-ins, Chun-Li's 6, Ken's 4, Twelve's 3; fights on Dudley's 6, Chun-Li's 3, Remy's 3. With it, none. Allowed
    by name in popincheck.py: Elena's sky has nothing in its last 6 columns at the right end for a few frames at the top of
    a high jump (8 of 1688 frames: not put right); New Generation's Gill stage's lava sparks, its own effect, which the
    fight's camera keeps in the left margin (13, the same either way). Tilemap streaming: no column brought in late found.

## Gotchas

- Addresses 0x2xxxxxxx are the cache-through mirror of 0x0xxxxxxx: main RAM is reached at 0x22000000 too.
- Interrupts are levels 12 (vertical blank) and 10 (palette/character DMA done), auto-vectored, held until
  acknowledged at 05100000 / 05110000.

## Not checked by a person

- No one has seen it in a window, played it with a pad or keyboard, or heard it. Pictures and WAVs from headless runs
  only. The launcher's pictures were taken with no window.
- Online play: played between the Mac and the Steam Deck by the user (2026-11-02), it works. The launcher's Online
  page (recomp-common's single-game Online page, PR #48 there, merged with main for this copy).
- (old note) Online play compiles but has never been tried (its service is cps2recomp's; the lobby is keyed by `sfiii3`).
- The VS screen shows horizontal stripes: probably the game's wipe, not checked against the board.
- 2026-11-11: the tag team battle's and the endless battle's Stage rows have the guest stages (New Generation's and
  2nd Impact's, the menu Stage's list; battle.cpp GuestWanted -> stages.cpp StageForMode, before the menu Stage's StageChosen).
  checkguestmodes.sh: tag, knock-out and endless battles of made-up play each on a guest stage from their first
  fight, headless; nobody has played one in a window, and no tag battle on a guest stage has run to its end.

## Custom soundtrack

The CPS-2 ports' custom soundtrack (cps2recomp's port/soundtrack.* and decoders, unchanged but for names), fed by
3rd Strike's music driver as music.cpp reads it: the song table at the address kept at 0x02079C6C (49 songs, from
1), track 0's record (0x02078D0C: +0 its place, +4 its start, +0x5E bit 0x80 stopped) saying which song plays and
when it starts again. A file plays while its song does (the board's music voices left out, unheard: the game's state
is the same, checked by hash with and without, and over rollbacks); with no file named for a song, the folder plays
as a playlist through everything. Songs named from pictures at their starts and from a training session on each stage
(music.cpp; every stage's music is known, the endings' and a few others' not); songs.txt lists them. The stage byte
(0x020154F5, a character's number) gives training mode its stage choice.
Not listened to by a person: checked by the sound's loudness only (the music's voices silent under a file, the effects
heard, the file's tone in --soundtrack-dump).

## Priority: native video and sound (2026-11-04)

The user's decision: going native at the edges comes before more readable CPU code. The port should stop
modelling the CPS-3 board in its default build. The game's drawing and sound code is rewritten to hand a native
interface its frames (objects, tilemap lines, scrolls, palettes, the text layer) and its voices, instead of
writing the video and sound chips' registers and memories. The board model (machine/, video/renderer.cpp,
sound/pcm.cpp) stays only as the reference. Checks run the two side by side: the same interface decoded from the
board's memories against the one the rewrites hand over, every frame, then pixels and samples. The interface and
the checks: cps3recomp/docs/NATIVE.md; this game's routines, read-backs, timing and plan: games/sfiii3/NATIVE.md.
Done, level (a), all the same in checknative.sh over attract mode, a one-player game, a versus game and a training
session (12000 frames each): the palette (src/video_palette.cpp), the frame registers (src/video_registers.cpp), the
textures (the character DMA's lists and transfers, src/video_palette.cpp and video_textures.cpp, made by the native
loader), the object lists' heads (src/video_lists.cpp) and the objects made from them (native::FlattenObjects). With the
arcade timing too (2026-11-05): the hand-off rewrites are run dry before the game's own code, charged nothing, and hand
over the same (runtime/lift.h's DryRun, src/video_forms.cpp's native forms of what they call; NATIVE.md, "Arcade
timing"): `CHECKNATIVE_ARCADE=1 checknative.sh` all the same, the state hashes the same with the dry runs and without.
Guest stages (2026-11-05): New Generation's and 2nd Impact's hand-offs are 3rd Strike's routines on their own places
(src/video.h, video_games.cpp), run dry on the stage board into its own interface; the picture made from the two
interfaces' layers is the board models' (checknative.sh's stage runs, CPU; each producer's part on the GPU).
Later that day: no match is played behind a borrowed stage any more. The stage board runs only the guest's stage code
(its game task's modes replaced: the stage built, then each frame its stage's frame and effects; its tune by the game's
own routine), and its stage layers are drawn with 3rd Strike's as one frame by one renderer, CPU or GPU (DEFINITIVE.md,
"The way"). Checked against the match's stage given the same inputs, frame for frame: New Generation's 13 stages all the
same, 2nd Impact's 12 of 15 (Ryu's and Dudley's one frame each, Yang's far layer 2 columns off on 127 of 3644 frames;
DEFINITIVE.md).
2026-11-06, after the first play-test: that check handed the stage alone the match's own camera words, so it missed what
the play-test found (black parts, far layers scrolling by themselves, no camera up, New Generation's Gill stage drawn
small after a stage chosen mid-fight, 3rd Strike's music under the stage's). The stage alone's camera now goes as a
match's does (its fighters' places for its camera code given, its camera held and shaken as 3rd Strike's, nothing given
in its own entrance), 3rd Strike's music voices are told from its driver's channels, and checkguests.sh (in
checkstages.sh) checks every stage against its own game's match in play and in play with stages chosen mid-fight.
Sound, level (c), done: the driver's voice step, set-up, all-off and resume rewritten (src/sound_driver.cpp) to hand
voice events (key on and off, the sample, looping, pitch, volume) to a native mixer (cps3recomp/sound/native_sound.h);
checksound.sh compares the mixer's samples with pcm.cpp's, voice by voice, every frame of the same four runs (12000 frames each:
7.5 million samples a side a run, 0 different; the voices against the chip's registers, 0 different; the rewrites against the game's code, 381056 calls a run, 0 different). A deliberate mistake (the pitch handed over one off) was found at its first frame, voice and sample. Nobody has listened to the native mixer (it is only compared with pcm.cpp, which nobody has listened to
closely either); it is kept only in check runs, the default build still mixes with pcm.cpp. Next:
the rasteriser's pixel check (b) passes for the plain picture (video/raster.cpp: draw list of quads and tilemap lines,
the same pixels as renderer.cpp's every frame, widescreen too). SDL_GPU (2026-11-05): the window's picture is now drawn
by the GPU from the interface (port/native_gpu.cpp's compute passes, then the presenter's render pass, one command
buffer, no CPU wait) for every frame drawn the plain way with nothing put over it; the CPU's renderer runs then only if
its picture is asked for. About half the CPU time for the picture, the picture done no later, no frame of queueing
added (the numbers: cps3recomp/docs/NATIVE.md); checknative.sh checks the GPU's pixels as the presenter shows them.
The HUD, status lines, online names, zoom and menu are put over it on the GPU too (a third compute pass, from what the
port draws over a black and a white picture). It was off by default for a few hours on 2026-11-05 (the Mac mini
restarted three times: headless and offscreen GPU runs never waited on their frames, up to 33 command buffers queued,
and WindowServer got no GPU time); each offscreen frame is now waited for as it is submitted (one on the GPU, as
cps2recomp does), a window's bounded by its swapchain, and it is on by default again in a window
(CPS3RECOMP_NO_NATIVE_PRESENT=1 or `--renderer sdl` leave the picture to the CPU's rasteriser, `--board` to the board
model). Checked on the Steam Deck under Vulkan validation and on a MacBook Air; not yet played in a window.
Next: the features' object choices. Wanted features this makes possible, both asked for by the user: GPU rendering (SDL_GPU drawing
the interface's objects and layers, not a software renderer's picture handed over), and the guest stages drawn as
layers through the same interface (DEFINITIVE.md item 10). The readable work below stops at the move code and boxes that are done; the rest waits.

## Readable code: what gets rewritten

Before rewriting a routine, read it in the byte-matching decompilations of the three programs (the same sets as
ours; `cps3recomp/docs/READABLE.md`, "Read the decompilations first": how to find a routine by address or name with
`cps3recomp/tools/names.py`, where each part of the game is in their files, and the behaviours a rewrite must keep).
Names and understanding only, no code. With complete readable source published there, rewriting for readability's
own sake has no point left: rewrites are for what a feature or the native path has to change.

The user's decision (2026-11-04): rewrite what features need, not the whole program for its own sake. About 645
routines are readable (about a quarter of the code seen running; measured from the block database with routine
starts taken from direct calls).

Done: the computer player, the round, the match and its end, damage, the hit tests and decisions, input and the
command reader, the score and the clock, the stage camera, zoom, per-stage code and stage choice, the bonus games.

Done 2026-11-04 (items 1 and 2 of the order below): the characters' move code down to the shared layer
(fight_moves.cpp: player_mv_4000 0x06119A6C, check_hit_stop, select_hit_stop, look_after_timers, check_lever_data,
process_attack and check_cg_cancel_data (the cancels: where a move's recovery may end), process_catch, Player_normal
and its flags, Player_attack (the dispatch: below 16 the shared normal moves, plpat_lv_00; from 16 the character's own
specials, super arts and command throws, plxx_extra_attack_table), Attack_00000 and Attack_01000), and the animations
and boxes (fight_boxes.cpp: char_move 0x06089848, check_cgd_patdat and check_cgd_patdat2, set_new_attnum (the frame's
attack), set_jugde_area 0x0608C4A4 (each box pointer: the character's table of that kind plus the frame's box set's
index), set_char_move_init, set_char_move_init2, exset_char_move_init, char_move_z, _wca, _index, _cmhs,
setup_comm_back, setup_comm_abbak, the sound's filter). sfiii3.h names the record's fields they set (routines, hit
stop, animation, frame's cancels, box set, box pointers, attack). Not written again: the characters' own steps
(Normal_*, Player_damage's reactions, the plxx tables' specials), the animations' 125 commands (decode_chcmd, run as
the game's code), Attack_02000 on. Not met in the checks' runs: exset_char_move_init, check_cgd_patdat2,
char_move_cmhs (their callers: a hurt step 0x0612388A, jumping_cg_type_check 0x0611BFA2, a hit stop's end with
hsjp_ok).

Still to rewrite, in this order (each because a feature reads or changes it):

1. (done, above) The characters' move code.
2. (done, above) Hit boxes and hurt boxes.
3. Projectiles and the effects that hit (they share the hit tests; frame data for fireballs).
4. The parts of drawing and the screens that the modes change: the HUD, the select screen, the versus and win screens.

Left as translated code on purpose, unless a feature comes to need it: the sound driver's side in the game,
boot, the board test and service screens, decompression and loading, the attract demo's own steps, the
endings and the staff roll, and the drawing routines no mode touches.

## Next

1. Frame data: recovery and advantage against published data (startups agree with the recorded animations; active
   on a hit differs by the hit's freeze). The dummy: guard from the boxes (attackInRange), the parry's remaining misses (SFIII3_PARRY_MISSES).
2. Hooks in the translated code: the knock-out (so a session's "nobody knocked out" stops putting health back at a
   quarter), the round's steps.
3. The definitive version (DEFINITIVE.md): the stage
   rule checked on every stage, a proper menu of stages by name, the stage board's own effects and announcer.
4. Custom soundtrack: the songs not placed yet (songs.txt's unnamed ones: the endings, say).
5. Translation coverage: more recorded play (every character, supers, the endings).
6. Widescreen on every stage and screen; the objects the game culls at its 384 columns; invisible walls (play as on
   the board in 16:9, the CPS-2 ports' widescreen_walls: needs the HUD's objects told from the world's).
7. Linux / Windows builds (cps2recomp's and fighting_vipers' tools/release as the model), then the other devices.
   Linux on 64-bit ARM (gold) and on x86_64 compile and link in Docker (cps2recomp's build images), and their
   1500-frame --auto 7 hash is the Mac's (c476e974); Windows not tried, no release scripts yet.
8. The colour editor: done (colours.cpp, model.cpp): each fighter's palettes come by palette DMA from the
   graphics SIMMs as its match begins (player 1's to colours 0x000-0x1FF and a copy at 0x200, player 2's to 0x400 and
   0x600); a custom colour is given for the graphics word it is read from (Machine::paletteColour), kept per
   character in palettes/<Name>.txt. Not yet: a library of saved sets, colours per colour button named.
9. The alternative modes10. Team battle's tag style: done in a first form (battle.cpp: each side's next fighter's fight made on a spare, the
   other side's record, the camera, clock and rounds carried over on a tag; the newcomer where its partner was). Not
   yet as cps2recomp's: the jump off and the jump in, the call; a person's partner in co-op/2v2.
11. The alternative modes (: cps2recomp's fight/alternative and battle,
   3000 lines tied to the CPS-2 games' memory), a music player and model viewer, the colour editor, the board's other settings.

## Decisions for the user

- Which 3S revision: this port is on sfiii3nr1 (990512, the owner's choice: the Fightcade set). Fightcade and the training scripts use
  sfiii3nr1 (990512).
- 3SX (crowded-street/3sx) is a native 3S port built on the PS2 decompilation; this project goes on separately from
  the arcade program (the NG / 2I content is arcade-only).
- Online play uses cps2recomp's online service (lobby keyed by game id `sfiii3`).
