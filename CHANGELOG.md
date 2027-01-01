# Changelog

## Unreleased

- **Online Tag team battle is played in rounds** (3rd Strike), in both styles: when a team has nobody left it wins the
  round, and the next one begins with both teams whole again, up to the board's rounds between two players (two to win).
  It was a match by itself, and the board started again after it. The rounds won are shown at the top. Online, both
  players need this version.
- **How a mode ended is shown again** (3rd Strike): which team won, and survival's and ring out's results, were never
  seen, as the text over the picture went when the last round was decided.
- **Set up buttons asks whose controller first**: it shows the player and the controller's name before the buttons, and waits
  for a button on it again. A button on another controller chooses that one.
- **Menu button can be Off** (Controllers page): no gamepad button opens the in-game menu, Start and Select together included.
  Esc, F1 and a key or button given to Open the menu still do.
- **CRT launcher**: with CRT output on, the launcher opens on the CRT as a 240p list of the games, for a stick and buttons alone.
  Start up's CRT launcher switch turns it off.
- **Cathode shader** (Shader): Jeffrey Wilbur's slot-mask TV from [nativeshvc](https://github.com/jeff-strutb/nativeshvc). Scanlines
  widen as they brighten, colors keep their brightness, and dithered shadows turn see-through.
- **CRT output on Linux** (X11: a CRT on Batocera, say): the game makes its own mode at the board's exact rate as it starts, as on
  Windows, and puts the desktop back at the end. CRT picture works there too. Before, it only took a mode the system listed.
- **Launcher: IP addresses are hidden** on the Online page until you turn on **Show IP addresses**.
- **SOCD cleaner online is each player's own**: a player who joined got the host's choice in place of theirs, so it was off
  unless the host had it on. The player who joins needs this version; the host doesn't.
- **Your own side art can be a JPG, GIF or BMP**, not only a PNG: `left`, `right` or `split` in the game's side-art folder (Side art >
  Show side art folder), of any size. A picture that is there and not shown now says why: another kind of file, another name,
  or one for Split while it is On. With your own picture shown, nothing is said of a missing cover any more.
- **Side art on Windows with an accent in your user name**: covers, your own pictures and the ones the launcher makes were not
  read or not written.
- **Shader settings are the same in every game**: what you change under Display > Shader settings is kept for that shader in
  the whole collection, and no longer has to be set again in each game. Settings you had already made are taken from the
  first game you play with that shader.
- **The online text is larger, and you choose its size**: names, the score, network stats, notices and chat, and the FPS counter, were in tiny
  letters. **Overlay text** (Display) has Small, Medium (the usual), Large and Extra large, all made of the game's own
  pixels, so they read on a CRT too, each letter with a dark outline.
- **Network stats take up less room**: Simple is one line at the bottom, the ping and how much it varies (JIT). Detailed adds
  the rollbacks and the input delay.
- **The in-game menu in your own colours**: a cog beside Resume opens eight themes and every colour of the menu, each set on
  a colour wheel or typed as red, green and blue or hex. **Export theme** writes them to a JSON file, which works in any of
  these ports; to import one, put it in the `menu_themes` folder or drop it on the open menu. All the games share the choice.
- **New Generation and 2nd Impact start with Widescreen and Arcade timing both on** (issue #125): the screen stayed black,
  the board started again every second. Found and traced by marvin-jung.
- **Window size 1x** (Display, issue #55): the board's own 224 lines, for a program that enlarges the window itself.
- **Android TV**: the app is listed among a TV's apps, with a picture of its own.
- **Scene export: JoJo and Red Earth fights in parts**, as the Street Fighter III games' are: the stage, each fighter
  (with their Stand, weapon and magic), shadows and sparks, and the health bars, each a layer of its own.
- **A better model viewer**: it is worked from a panel beside the character, with your controller. Step through an animation
  a frame at a time (each with how long the game shows it), move the view, hide the panel, and save the picture or the
  whole animation (PNGs, a sheet, an animated PNG and a GIF). Start hands you the character, and Start again gives the panel
  back. White, black, grey and green backgrounds, sizes up to 25x, and the viewer starts afresh each time.
- **Model viewer**: with the arcade timing on, and in 3rd Strike 990608 and 4rd Strike, attacks and throws no longer meet the
  other player, kept unseen beside the character, which stopped an animation in the middle.
- **CRT DOS shaders** (Shader): three of Retro Crisis' presets, a sharp computer monitor made for a 4K screen: clean, dirty
  (softer, the colours bleeding) and with scanlines.
- **Mono sound** (Sound): left and right played together, the same in both ears, so that with one earbud in nothing is
  missed. Recordings stay stereo.
- **A Linux ARM64 download**: `SF3comp-linux-arm64.tar.gz`, for ARM boards and handhelds that run Linux.
- Opening a game executable without arguments uses the launcher’s saved ROM path and settings. If the set is missing, the launcher opens that game’s setup page.

- **The sticks can be given to any action**: each way of the right stick, and of the left one, in the launcher's
  Controllers page and in the game's own Set up buttons. The right stick was not heard at all. A way of the left stick
  given to something does that alone, so a stick can be turned a quarter for a screen held upright.
- **Set up buttons in the launcher keeps the right stick**, which a layout saved before has not got (Reset to default, or
  set it up again).
- **The training dummy's Record and Replay are tested by a machine now**, in every fighting game: a
  recording is made, replayed several times over and from both sides, and has to be the same moves frame by frame.
- **Free play is the board's own** in the Street Fighter III games (issue #92): the attract mode plays again, with FREE PLAY
  over it. Credits held in did it before, and with a credit in the board stays at its title. The coin setting of the
  game's test menu is kept, for when Free play is switched off.

## 1.0.0

**The rest of Capcom's CPS-3 library: Red Earth and both JoJo games join the collection.** Online, both players need
this version.

- **Red Earth** (Warzard), Capcom's first CPS-3 game: free play, straight to the opening, its region, a Board page for
  every test-menu setting, side art, a custom soundtrack, cheats (no damage, one-hit knockouts, infinite time) and online
  versus with rollback, run-ahead and save states. Its training mode is for versus: hit boxes, frame data and frame
  meter, input display, combo damage and a dummy with record and replay. Needs the `redearthn` set.
- **JoJo's Venture and JoJo's Bizarre Adventure: Heritage for the Future**: free play, their regions, Board pages, side
  art, a custom soundtrack, online with rollback, and a training mode (hit boxes, frame data and frame meter, input
  display, combo damage, a dummy with record and replay, health and gauge refills). JoJo's Venture also has cheats.
  Need the `jojon` and `jojoban` sets.
- **Red Earth's and JoJo's stages in 3rd Strike**: Stage choice has Red Earth's nine fight stages and 21 places from
  Heritage for the Future, each with its own music, in training, the arcade game, the stage viewer and the modes. They
  are drawn by those games' own code, translated as New Generation's and 2nd Impact's is, so reaching one does not
  slow the game, and need the `redearthn` or `jojoban` set beside 3rd Strike's. Their layers stay together, their
  ground goes by under the fighters as 3rd Strike's does, and their camera goes up with 3rd Strike's (Red Earth's to 42
  lines, JoJo's to 32, as far as those games go). Nothing of them comes in front of the fighters. They
  reach their fight in under a second and a half.
- **3rd Strike's own stages change at once**: one chosen in the Stage menu during a fight or a training session is
  drawn straight away, as the other games' stages are, instead of only from the next fight.
- **Frame time graph** (Display, off by default): how long this machine works on each frame, as bars against the board's
  own frame time, in the top right corner: green with time to spare, yellow, then red at the line where frames begin to
  drop, so how close a game is to that shows while it still runs at full speed.
- **A loading screen** while the game is run unseen to where something begins (straight to the title, a training session or
  another mode's start, a long jump in a replay), in place of the game seen racing there.
- **A red close button in the launcher**, always at its top right: with a gamepad, Right along the tabs gets to it. It was
  there only in full screen, and not in Steam's game mode, so a gamepad alone could not close the launcher.
- **Custom music volume** (Sound): how loud a custom soundtrack plays beside the game's effects and voices, from 100% down to
  off, changed as you play and kept for each game. It is on top of any `volume` in `soundtrack.ini`.
- **Saves and settings from before stay**: the launcher's step that moves each game's earlier folder into the
  collection's own looked in the wrong place, so a game would have begun anew. It now finds it, and where the game has
  been played since, the two are joined: nothing is written over, and a file both have is kept in `earlier/`.
- **Smaller save states**: they are compressed on disk; ones saved before still load.
- **Show side art folder**: a Display row opens the folder for your own `left.png`, `right.png` and `split.png`, which
  show as soon as they are put there or changed (not on Android).
- **The launcher**: a Text and UI scale (75% to 300%), an Extra small card size for phones and handhelds, Big Picture
  mode, a Tate/Yoko filter, Date added and Date released sorts, covers downloaded when missing, Reset filters first in
  Filter & Sort, and a Library that opens and scrolls faster with many games.
- **A ROM set DAT in every download** (`sf3comp.dat`, for clrmamepro or ROMVault) to check your sets against.
- **Tools tab: Saved scenes and Replays**: every game's saved scenes and clips open in the diorama from the launcher, and the
  matches kept (Keep my matches) are listed to watch again.

## 0.5.0-beta.1

**The US game and every other region, a frame less input lag, arcade timing measured on a real board, a preferred side
online, and the shader's own settings while you play.** Online, both players need this version.

- **The US game, and every other region**: the Board page's new **Region** row (Japan, Asia, Europe, USA, Hispanic,
  Brazil, Oceania) makes the board the cartridge of that region, in all five games, from the same ROM sets. A region's
  board differs from another's only by one byte of its cartridge, so USA is the US game: its start-up warning, its
  screens and its words. Takes effect when the game is reset.
- **One frame less (experimental)**: Game > Input latency has the option cps2recomp's fighting games have. The board
  shows each frame's sprites a frame after the game made them; on, that picture is shown a frame sooner, a full frame
  (16.8 ms) less input lag, and the game plays exactly the same. It takes about twice the processor. Works with
  run-ahead and Early frame, and online, each player's own.
- **Preferred side online**: the Online page's **Preferred side** (No preference, Player 1, Player 2) picks the side you
  play, hosting or joining. A player with a preference gets it; both wanting the same side, it is picked at random and
  the chat says so; neither, the host is player 1 as before. The host can still Swap sides.
- **Shader settings while playing**: Display > Shader settings lists the shader's own settings (scanline strength, mask,
  curve, brightness and the rest, as its maker named them) and changes the picture as you step them. Each shader keeps
  its own, and Default puts a row back to the shader's value.
- **Quit to launcher, one key or button**: the launcher's Controllers page has a new row for it, empty until you give it
  one. Pressed, the game quits at once and the launcher is back, as the menu's Quit game does.
- **Save states from a key or gamepad button, and what each slot holds**: Save state, Load state and the slot before and
  after are rows on the launcher's Controllers page (empty until you give them one; F5, F9, F6 and F7 as before).
  Changing slot says what it holds (the two fighters, when, a small picture), and the menu shows the same with Save, Load
  and Slot. Not in an online match.
- **The mouse pointer hides while it is still**: two seconds after it last moved, in the game; it comes back as soon as
  the mouse moves, and stays while the menu, the button setup or the CRT picture adjustment is open.
- **Arcade timing is a real board's.** Each memory, chip and DMA now takes the time Coin-Op Collection measured on a CPS-3
  board. The game's work in a frame is within 2% of the board's on every 3rd Strike stage they measured; before, the port
  got through it about 25% too soon, so heavy moments slowed down less than they should.
- **Close-ups sit where the board puts them**: a zoomed picture is a little lower than before (up to 57 lines in the
  tightest attract mode close-ups).
- **Music and effects are in tune with the board's**: every voice played a hair flat.
- **Covers as side art**: two more choices on the Side art picture row (Display > Bezels and side art)
  (recomp-common #189). **Cover** shows the cover the launcher shows for the game on both sides of the picture, and **Two
  covers** its next cover on the right. The covers are the ones the launcher downloads (Tools > Covers), or your own; a
  game downloads nothing itself.
- **Launcher: messages from the developer**: news about the port (online play being down, say) in a strip like the new
  version's, with Dismiss until the launcher is next opened, or for good with "Do not show again". Read from GitHub when
  the launcher opens, with the update check, and switched off with it.
- **Set up buttons during an online match**: the match's own menu (Esc) has it now, on its Match tab. It changes only
  your own buttons, at once, and the match goes on meanwhile (a tag team battle waits).
- **Countdown after rewind**: a Game option after Rewind (Off, 1, 3 or 5 seconds). Let go of rewind and the game waits
  with "RESUMING IN N" over the rewound picture before it goes on; holding rewind again cancels it. Off by default, never
  online.
- **Launcher: the window shows at once**, with "Loading games…" while the games are asked what they have. On Windows,
  where Defender scans each program the first time it runs, it could take half a minute to show.

### Fixed

- **The launcher flickered on variable refresh (VRR) screens**: it slowed to 4 frames a second while the mouse was still
  and sped up when it moved. It now draws at the screen's rate while it is the front window.

- **A black window with a shader on, once the picture or the menu grew past a size**, on PCs whose graphics driver
  forces antialiasing (an override in the NVIDIA control panel): the picture is now drawn to the window, never copied,
  which such a window refuses at any size but its own.

## 0.4.0-beta.1

**Less input lag, online and off, the alternative modes in every 3rd Strike, buttons set up from inside the game, and
online matches that are easier to start and keep going.** Online, both players need this version.

- **Early frame (experimental)** (Game > Input latency, off by default): the next frame starts as soon as you press or
  let go, up to one frame sooner, offline and online. Buttons pressed together (EX moves, throws, the overhead, the taunt)
  still count as together, and stick motions are never shortened.
- **Run-ahead works online**, each player with their own setting, and so does the input lag readout. Both are with Early
  frame on the new page Game > **Input latency**.
- **Set up buttons from the in-game menu** (Game > Set up buttons): a picture of an arcade panel lights each button in
  turn, and you press the one you want for it on your own stick, pad or keyboard. It works at once and is saved. Not during
  an online match.
- **Shoulder buttons change tabs** (the launcher's Controllers page, on by default): off, LB and RB no longer change tabs
  in the launcher and the in-game menu, for sticks whose game buttons are wired as LB and RB.
- **Online: Reset game** (the online match menu, or F3) starts the game again for both players, and the chat says who
  did it. F3 resets the game offline too.
- **The launcher can show covers**: Filter & Sort > Pictures > **Cover** shows each game's arcade flyer, downloaded the
  first time. 3rd Strike has three to choose from, and a picture of your own (`covers/<game>.png`) comes first.
- **The launcher's tiles are laid out anew**: larger names, the version as a badge, and a star to click for a favorite.
  The search for a setting is at the top of Settings, and clicking a game you share with a player in the waiting room
  chooses it for the invitation.
- **Look in a folder also looks in the folders inside it**, for ROM sets sorted into folders.
- **The launcher rests** when nothing on it changes and while a game runs, where it kept the graphics card busy.
- **Training and Cheats have Reset all**, and menu text too long for its place scrolls.
- **Android: choosing a Custom soundtrack folder in the launcher no longer closes the app.** The launcher's Choose…
  now opens the system's folder picker, and the games play the music in the folder you pick.
- **Online: two players inviting each other at the same moment now connect.** The second invitation is not given: that
  game joins the first one's match instead of hosting its own and waiting.
- **Online: an invitation says its set** (Casual, FT3, FT5 or FT10), so the invited player sees it before accepting.
- **Online: widescreen only when both players have it on.** Otherwise the match is 4:3 for both, and the chat says so.
- **Online: the lobby and the waiting room show ping**: each open match in the lobby, and each player in the waiting
  room, shows "Ping ~38 ms", a guess from how far apart you are, so you can pick whom to join or invite.
- **Dreamcast arranged is offered again with the disc beside the ROM sets** when the launcher keeps a folder of sets
  (as Android's app does, in its roms folder): the game and the launcher looked for the disc in the folder above it.
- **The launcher says whose a setting is**: a game's pane in the Library has a THIS GAME ONLY box (Favorite, Cover,
  ROM set, board and more), and the Settings page says at the top that it is for every game.
- **Full screen is one setting for every game** in the collection, as in CPS-2 Recomp: switched on for
  one game, every game starts full screen. It starts as the game played last had it.
- **Online: a won FT3/FT5/FT10 set stays on the screen for ten seconds** before the game closes, with CLOSING IN 10...
  counted down under the winner, so the players have time to say good games in the chat. It was two seconds.
- **A ROM manager's list of every set** ([`dat/sf3comp.dat`](dat/sf3comp.dat)): clrmamepro or ROMVault can check your
  sets against what the games read (each file's size, CRC32 and SHA-1) or rebuild them.
- **Online tag team battle: the next one starts with the same teams.** When a team wins, the next tag team battle starts
  at once on both sides with the same fighters and super arts, and the win counts in the set's score (FT3, FT5, FT10 end
  the match as in versus). Until now the board started again at character select and the tag team battle was gone.
  Pick characters again, or the host's match menu, leaves it.
- **Start up** (the launcher's Settings tab): open the launcher with the computer, open it full screen, and start a game
  full screen as soon as it opens (while the launcher is full screen it has a close button); quitting the game comes back to the launcher. With Restart and shut down on, the
  game's menu has a System tab with Restart the computer and Shut down the computer, in red, each asking for a second
  press, and the launcher has the same buttons.
- **Card size** (the launcher's Filter & Sort): Small, as the game cards were, Medium or Large.
- **Touch controls: 3P and 3K buttons**, all three punches or all three kicks at once, above the punches,
  for EX moves with one finger.
- **Run-ahead: Auto, and never past the game's own lag.** Game > Run-ahead is Off, Auto, 1, 2 or 3 frames (Off stays
  the default, and a saved 1 or 2 frames is kept). Auto picks 0 to 3 frames as this machine keeps up: fewer as soon as
  frames start coming late, more again once a few seconds show the next fits. Run-ahead never runs more frames than it
  can hide, so none of what a press does is skipped; the game's own lag is found in a fight, and until then Auto runs 1
  at most. The input lag readout shows `RUN-AHEAD AUTO -N`.
- **Run-ahead and online rollback copy less memory**: graphics memory put back once was copied three times every frame
  from then on, whether it changed or not.
- **3rd Strike 990608 and 4rd Strike: the alternative modes** (the in-game menu's Modes tab, until now only in the
  definitive version): survival, endless battle, ring out, tag team battle, the bonus games, stage viewer, model viewer,
  colour editor and attract mode, and Gill playable. They also get the definitive version's training mode (red parry drill
  and Evo Moment 37 included), native picture and sound, and the choice of a fight's music. The other games' stages are
  still only in the definitive version. Save states from 0.3.0 still load. Online, both players need this version.
- **Ring out: the next opponent always comes.** When the winner was still in a move as it was to jump down to the next
  stage, the jump was missed and the mode stayed there for good.

## 0.3.0-beta.1

**Online sets with the score on the screen, rewind and a practice point in every game, the in-game menu in tabs and a
new launcher, the games' own art beside the picture, and CRTs with one setting.** Online, both players need this
version.

- **Online: fewer matches that connect only when the other player hosts.** A player joining a host on a strict network now
  answers the address the host is really heard from. A host that has waited a while stays reachable, and its code works
  again after someone joined but couldn't connect.
- **The launcher's tiles can show the games' title screens**: Filter & Sort > Pictures > **Title screen** puts each game's
  title (made with its side art) on its tile in place of its last screen; a game whose title has not been made keeps the
  picture it had. Last screen is as before.
- **3rd Strike: the arcade endings as side art**: Side art's pictures include 50 pictures from each character's arcade ending
  ("Ending: Alex" and so on, 2 to 5 each, 19 characters), after the existing ones, so a saved choice keeps its picture. Each
  character's ending is made in a run of its own (chooses the character, wins the last match unseen), so making side art for
  3rd Strike takes about 40 seconds longer, once.
- **`--art-scan FOLDER`** (developer): a game run unseen picks candidate illustrations itself (held or settled pictures without
  text, no near-black, flat or duplicate ones) and writes them with an index, for finding side art.
- **Side art from the board's layers**: a side art moment can draw only some of the scene export's layers,
  `| layers NAMES [X Y W H]` in `game.cfg` (tilemap1-4, objects-N, text; a name ending in `*` is a prefix, `!` leaves one
  out), so text on its own layer never lands on a picture. 3rd Strike, its later set and 4rd Strike use it for the title
  and the opening's pictures, and get one more picture of the opening, the fire. New Generation's
  and 2nd Impact's versus pictures are cut above the move boxes, 2nd Impact's ranking pictures to the fighter; New
  Generation gains a sketch from its opening and loses its ranking pictures (the title runs behind the fighters).
- **Side art is made only by the launcher** (Tools > Make side art, every game's at once), never by a game as it plays,
  not for Export pictures either, so turning Side art on costs nothing while playing. Until a game's pictures are made,
  a notice says where to make them. Blurred game needs no pictures.
- **ROM sets as .7z**: the ROM sets (and the other games' sets beside 3rd Strike's, for their stages) can be kept as `.7z` as well as `.zip`, as MAME and FinalBurn Neo read them; so can the Dreamcast disc image for its music. Nothing is unpacked to disk.
- **Android: no crackle in the sound**: the game's sound buffer is now a whole number of the device's own blocks, at
  least 10 ms, where it was a fixed 256 frames, no multiple of those (often 192 or 240), which made a steady crackle
  every half second or so on a Retroid Pocket 5. Other systems are unchanged.
- **Side art: more pictures, none cut off**: 2nd Impact, New Generation, 3rd Strike and 4rd Strike make more of the
  game's own art (the opening's sketches and close-ups, the demo's VS screen, the ranking screens' fighters), up to 32
  a game, and each fighter's portrait for Follow the fighters is cut wider and taller, so faces like Ken's and Ibuki's
  are no longer cut at the right. Pictures made before are made again the next time the game starts.
- **Side art: Blurred game.** A new choice for Side art in every game, with no pictures to make: each side shows the
  game's own picture as it plays, enlarged to cover the side, blurred and dimmed, never over the picture, in place of the
  bezels. It is drawn by the graphics card (the picture made smaller in a few tiny passes, then stretched over the
  window) in every way the picture is shown, under a CRT shader too, so there is no added lag. **Side art blur**,
  beside it, sets how blurred: Medium (the default), Light (half as much) or Heavy (twice), changed as you choose it.
- **Side art picture's first choice is now "Title and opening"** (it was "As the game has them"): the game's title on
  the left and a picture from its opening on the right, as before; only the name says so now.
- **Bezels and side art in their own page** (in the menu, under Display): the Bezels and Side art rows moved out of the
  Display list into a page of their own. The settings are the same, so yours still apply.
- **CRTs with one setting, nothing to install** (cps2recomp's): the Arcade monitor page's options (Full screen
  resolution, Screen, Make the mode at the board's rate, Monitor, Keep the board's pace, Compact menu) are now two,
  **CRT output** (Off, TV, Arcade monitor) and **CRT screen** (Auto finds the CRT by its low-resolution desktop). On
  Windows the game makes its own mode with Switchres as it starts, a super resolution of the board's lines, 2560 x 224,
  at exactly 59.60 Hz, as GroovyMAME does, so CRT Emudriver with EDID emulation is all it needs: no VMMaker modes. It always goes
  full screen on the CRT, synced to the screen with a frame delay, the menu compact. Set it again on the launcher: the
  old options are not carried over.
- **CRT picture** (in the menu, Display > Arcade monitor; Windows, with the CRT output on): the picture's size and place
  on the CRT, set on the CRT itself with a test grid in place of the game, as GroovyMAME's geometry does. Kept for every
  game on the computer, the other recomp ports too.
- **Training: when recordings start** (cps2recomp's): **Dummy → Recording starts** can count down one or three seconds
  before Record keeps anything, with your controls already working player 2 so you can put it in place. **Dummy →
  Replays start** chooses whether Replay and the answer with the recording begin at the first press (as before, for an
  answer on the first frame) or as recorded, with the wait before it kept.
- **Bezels and Side art on the Steam Deck and Steam Machine**: in Game Mode each game now starts full screen, so the
  screen's own shape leaves room beside the picture. Before, Game Mode scaled the 4:3 window with bars of its own and
  the bezels and Side art had nowhere to go.
- **Make side art for every game at once** (launcher, Tools): each game's side art made from your ROM sets now, two
  games at a time with a progress bar. Games already made are passed over.
- **Clear keyboard** (the launcher's Controllers page): one click leaves every key of a player not set, their gamepad as
  it is, so typing in the chat throws no punches.
- **SOCD cleaner**: what the game sees when two opposite directions are held at once, with Fightcade's choices: Off (as
  the board), Neutral, Hit box (up + down is up) or 4-way.
- **An icon**: III over COMP in fire colours, a gold outline and a deep arcade-logo drop. On macOS, Windows, Linux and
  Android, on each game's window, beside the name in the launcher and at the left of the in-game menu's top row.
- **The in-game menu in tabs** (cps2recomp's, #493 there): Back, Save state, Load state, Slot, Reset game, Quit game and
  Resume stay in a row at the top; every option is under one of nine tabs, the same in every game: Game, Display, Sound,
  Online, Training, Modes, Stage, Cheats and Capture. LB/RB (or Q/E) change tab, X (or Delete) puts an option back as
  the Enhanced preset has it, and the mouse reaches everything. An option changed from that preset is marked. On an
  arcade monitor the menu is still drawn at the board's own resolution, one tab at a time.
- **The in-game menu keeps what you change while playing** (cps2recomp's): the shader, picture shape and scaling,
  run-ahead, rewind, free play, the training readouts and each mode's own rows come first, most changed first. What is
  set once is on the launcher now (SOCD cleaner, Arcade timing, Straight to the opening, Load ahead, Keep my matches,
  the capture sizes, the window and VSync, the board's own settings on each game's Board card, the online names and
  readouts). The best scores are shown, not set. Hotkeys for options are off for now.
- **Training**: the old Training session switch is gone from the menu (Start and Reset already turn a session on and off).
- **The online match's menu is the tabbed menu too**, in the window look over the game (the CRT look at the board's own
  size, as the game's menu has it).
- The menu on a stood-up (vertical) picture fits: its top row no longer runs into itself.
- **The launcher shows only what is set before a game starts** (cps2recomp's, #494 and #495): the window, VSync, the
  arcade monitor's mode and the set's format before hosting, on its Settings page (once Features). Everything else is
  in the in-game menu. The launcher has tabs along the top, and the games as a grid of pictures, each the last screen
  you quit it on.
- **Side art** (Display page): the game's own pictures beside a 4:3 picture in a wide window, off unless chosen. Made
  from your ROM set by the launcher (Tools > Make side art) and kept beside the game's saves; nothing from the game is shipped. The title and the opening's art (Gill, Akuma, the handshake...), or
  with **Follow the fighters** each player's fighter's portrait from character select on their side while they fight.
  One each side or one split across both; whole over a blurred copy, or filling the side; your own left.png,
  right.png or split.png shown instead. Over the bezel where there is one. Not on Android.
- **Export pictures** (Game > Pictures): the same pictures written as PNG files to exports/pictures beside the saves
  ("Street Fighter III 3rd Strike Fighter Chun-Li.png"), once the launcher has made them; **Show pictures folder**
  opens it. Not on Android.
- **Timed super arts with the gauge kept full**: Yun's and Yang's 3rd (Genei-jin, Sei'ei-enbu), Oro's 1st and 3rd,
  Makoto's, Q's and Twelve's 3rd now last their whole time with training's **Gauge refills** or the **Full gauge**
  cheat on. Refilling the bar the moment the art began had ended it at once; the gauge is left to run down now and
  filled again once it is empty (as 3rd_training_lua does).
- **Rewind and a practice point** (cps2recomp's, #443 there): two switches on the Game page (and the launcher's
  Features page), off unless chosen, never online, in every game of the collection. Hold R (a gamepad's left trigger)
  and the game runs backwards through its last half a minute, unheard; `]` (the left shoulder held half a second) keeps
  the game as it is, Backspace (the shoulder tapped) puts it back at once and Backslash (the shoulder with the left
  trigger held) replays the last attempt from it until a button is pressed. Until a point is set, Backspace is
  training's Start over as before. The states share their unchanged blocks, as the instant replay's do, so half a
  minute is about 140 MB (about 230 MB on a guest stage). `cps3recomp/tools/check_rewind.sh` checks that the game comes out frame for frame as a run
  that simply played on.
- **Online sets in 3rd Strike, and the score on the screen** (from cps2recomp #438): the host chooses **Set format**
  under Host on the launcher's Online page (Casual, FT3, FT5, FT10; `online_first_to`, the host's for both). The
  strip at the top shows the names and the games each has won, in Casual too; the first to the target wins the set,
  and once both machines agree on the final score it is shown for two seconds and both go back to the launcher. The
  **win streaks** now count too (they had no match results until now), from the same games. Counted on the frames
  both machines have the real controls for, from the match's records (two people, and a player with the board's
  number of rounds); not in training or the tag team battle.
- **Online → Network stats** (on in Enhanced): at the right under the life bar, in small letters, the ping and its jitter, the input
  delay, and the last second's rollbacks (how many, the most frames one went back).
- **Online, Swap sides** (from cps2recomp #472): the host was always player 1; its match menu now has **Swap sides**.
  Both machines change on the same frame without leaving, each keeping its own controller; the set's score and the
  win streaks start again, and the tag team battle's fighter picks go with the side. Only the host can: the other
  player asks in the chat.
- **Online, Pick characters again** (from cps2recomp #456): after a match only the loser's continue could change
  characters. Either player chooses **Pick characters again** on the match menu; once the other chooses it too, the
  board starts again on the same frame for both and both are put in at character select (every game). The set's
  score stays. The asks and the way back are kept with the game in a rollback.
- Online protocol 8 (the set's final score agreed, Swap sides and Pick characters again): both players need this
  version. The service (`online/`) renews a match's lobby entry every 3 seconds (was 10) and forgets a waiting room
  player 15 seconds after their last check-in (was 30), as the launcher now checks in every 3 to 10 seconds.
- The launcher's Online page: **Set format** under Host, and its introduction says no code is needed for a listed match.
- **Fix: the games crashed at start on Windows PCs with Bandicam installed**, even with it closed: its Vulkan
  capture layer, which Windows loads into every Vulkan program, crashed as the game made its GPU device. The games
  now leave Bandicam's layer out (OBS capture and the other overlays still work; cps2recomp #446).
- **A crash leaves its log.** A game's output reached `logs/game.log` only in blocks, so a crash lost it and the
  launcher's report pointed at an empty log. It is now written as it goes, and on Windows a crash adds where it
  happened and the calls that led there (the build's unstripped programs, kept in `build/release-windows/symbols/`,
  and `tools/release/crash_where.sh` name them). `CPS3RECOMP_TEST_CRASH_AT_FRAME=N` crashes a game on purpose to try it.
- **Windows: fewer antivirus false alarms** (cps2recomp #433). Every program now says what it is (name, version,
  publisher and a manifest, in its Properties), the games' online play makes its requests itself (WinHTTP, as the
  launcher already did) instead of starting a hidden `curl.exe`, and the release build signs the programs when it is
  given a certificate (docs/RELEASING.md); without one, nothing is signed, as before.
- **Touch controls: turn them off, the stick where the thumb goes down, the menu answers a finger** (#53, from
  spelunkomp's #40 and #41). **Touch controls** (Game page; Android, Windows, Linux) **Off**: never shown, so a thumb
  on a handheld PC's or a Steam Deck's screen no longer brings them up mid-match. **Touch movement**: the stick's
  middle is where the finger goes down, anywhere in the left half of the screen away from the buttons (the new
  default), or **Fixed** where it is drawn. The open **in-game menu takes a finger** whether the touch controls are
  on or off: tap a row to choose it and do what a click does, slide up or down to move a row at a time; a finger on
  the controls' own buttons is still theirs. A laptop's or a Mac's touchpad no longer counts as a touch screen.
- **Widescreen set in the in-game menu stays set** in the collection: the menu wrote it to the game's own folder's
  launcher.ini, and the collection's launcher, which keeps it in its own, turned it back at the next start.
- **Android: Widescreen is on the Features page** with the other features, kept as the in-game menu sets it; the
  launcher's Display card (Full screen, which a phone always is) is gone there.
- **Scanlines: OSSC is gone from the Shader choices**: a RetroArch preset made for that box's "Full" aspect, it drew
  the picture 4:3 with the sides smeared (widescreen most of all). The Shader is now kept by name in settings.ini, so
  the other choices stay as chosen; a saved OSSC is Off.
- **Which controller is which player** (the launcher's Controllers page, recomp-common's `[controllers]`): each
  connected gamepad is Automatic, Player 1-4 or Not used, and the game hands out its gamepads that way (again when
  one comes or goes), in place of the first one connected always being player 1's. A Steam Deck's own controls can
  be Not used, so two pads plugged into it play each other. Nothing chosen: as before. The Start + Back menu chord
  comes only from a player's gamepad.
- **Arcade monitor: synced to the screen**: the game runs one frame per refresh of the CRT, so none is shown twice or
  torn, and on Windows a **frame delay** reads each frame's controls as late before the refresh as it can. The mode is
  made with [Switchres](https://github.com/antonioginer/switchres) (GroovyMAME's). The game's log says the mode and the
  rate measured. Online, the Arcade monitor page is now each player's own, as the Display page is (a match turned it
  off, which took full screen out of the arcade resolution).
- **The Discord link at the top of the launcher's Online page** ("Join us on Discord"), as cps2recomp has it.
- recomp-common synced to eac7765 (recomp-common#88 merged: the arcade monitor's Switchres modes, screen sync and
  frame delay, `arcade_screen.h`; and the launcher's Discord link for a game of its own, #87).
- **The input lag readout in a smaller font** (recomp-common's `kSmallFont`), so it covers less of the picture.
- recomp-common synced to 641c65d (the smaller font, Windows requests with WinHTTP, the arcade monitor's modes header,
  the menu's compact layout and Reset all options' question).
- **Online Tag team battle: both players choose while the game is paused**: the host's Esc menu now pauses the game
  for both players and opens the other player's, so each chooses their fighters and super arts there. The other
  player then says **Ready**, and the host's **Start Tag team battle** waits until they have (changing a fighter
  takes Ready back). The other player no longer has to choose their team before the host starts.
- **Online Tag team battle: 2 vs 2 or 3 vs 3 from the match's menu**: the host's Online match page has **Tag team:
  fighters**, which both players see change (and which takes the other player's Ready back). When the battle is
  won, the board now starts again for both, as Back to Versus does: it no longer went on into a round 2 with the
  fighters last on, and its winner into arcade mode past the first opponent select (#56).
- **FPS counter** (Display page, off by default): the frames shown each second, in the top right corner. 59 or 60 at
  the board's full speed (its screen's 59.6); fewer means this machine isn't keeping up (run-ahead, a heavy shader, a slow processor). Each
  player's own online.
- **99 save-state slots** (were 9): the menu's Slot row and F6/F7 go from 1 to 99, around both ways. States already
  saved in slots 1-9 load as before.
- **Your own shaders: one folder for every game, the preset chosen by name.** The launcher makes a `shaders` folder in
  its own folder (beside launcher.ini; updates leave it alone), and its Features page has **Your own preset** and the
  **Shaders folder** (with Open shaders folder) under Shader; the in-game menu's Display page has Your own preset too,
  listed again each time it opens. Every `.slangp` there or in a folder there is listed, so a RetroArch shader pack
  goes in whole. The choice is kept by name (`[shader] own` in settings.ini); choosing one chooses Your own. A game's
  own `shaders` folder beside its settings still works and comes first. A preset that won't load says why in the menu
  and in the log.
- **The left stick's click no longer opens the menu** unless you ask for it: a gamepad's Guide, or Start and Select
  together, open it now. The launcher's Controllers page has a **Menu button** setting: Guide, left-stick click or
  Start+Select; Guide or Start+Select (the default); or Start+Select only. Start and Select together always open it
  (Steam often takes Guide on a Steam Deck). The left stick's click held with a shoulder still zooms. Esc and F1 are
  unchanged.

## 0.2.0-beta.2

**4rd Strike joins the collection, 3rd Strike's Tag team battle can be played online, the game can record video
and save the last 30 seconds as a replay, scenes export as layers for the diorama, and the in-game menu has the
other recomp ports' layout and the mouse.** Pre-release, as 0.2.0-beta.1 was.

- **Scene export with run-ahead**: with Run-ahead on, a saved scene and a clip were kept whole (one layer, the
  picture) in a fight: the layers were drawn from the frame the game goes back to, not the frame shown. They are now
  taken of the frame shown, and come apart as without it. A fight's parts also put in front the player the picture
  has in front where the two are over each other (a throw's, say), not the one whose sprites the board drew last.
- **Tag team battle online** (3rd Strike): in a match, Esc opens the in-game menu over the running game (it goes on for
  both players; your fighter stands still while it is open). Its **Online match** page has the host's **Start Tag team
  battle** and **Back to Versus**, and each player's own team: the fighters and their **super arts**. Both teams are
  people, the stage one of 3rd Strike's; the rest of the Tag team battle page (style, fighters a team, stage) is the
  host's. The page's first fighter, second and third now have a **super art** row each offline too (I, II or III).
- **Scene export: parts, objects, overlays** (cps2recomp's): in a round, a scene and a clip's frames are also split by
  what is in them: the stage behind, each player, the stage in front, the panel and the rest; a saved scene has each
  object by itself (`entries.png`, `entry-map.png`); in training, the hit boxes and the readout are overlays of their
  own, the boxes listed with their player. The diorama shows them as cps2recomp's do.
- **The in-game menu laid out as in the other recomp ports** (recomp-common's standard layout): Online, Display,
  Game, Replays and Stage first; then Alternative modes. In New Generation, 2nd Impact, 3rd Strike 990608 and 4rd
  Strike, Training mode (and Dummy under it) is now under Alternative modes, as in 3rd Strike. Some words as the
  other ports have them: Scaling's **Whole pixels** (was Integer), the Board page's **As the board is set** (was As
  the board has it), the endless battle's **Stages**. Settings already chosen stay as they are.
- **The mouse in the in-game menu**: pointing at a row chooses it, a click does what Enter does, the right button goes
  back a page and the wheel goes up and down. The keypad's Enter confirms too.
- **Scene export** (cps2recomp's, every game): the Game page's **Scene export**. **Save scene** (Shift+F12) saves the
  picture and each of its layers by itself as a see-through PNG (the board's tilemaps, the objects between them, the
  text layer; New Generation's or 2nd Impact's stage's layers too, in a fight on one), with a `scene.json` of their
  order, in `exports/scenes/` beside your saves; **Record clip** (Ctrl+F12) the same for each frame of 3, 5 or 10
  seconds. Shadows are in the layer they fall on, so the layers put back together make the picture exactly. With SVG
  pictures too, a scene's `scene.svg` has each layer as a layer of its own. The **scene diorama**
  (`tools/diorama/diorama.html`, cps2recomp's) shows them as 3D cut-outs: open it from the launcher's Games page
  (Tools) or as a file.
- **SVG pictures** (cps2recomp's): the Game page's **SVG pictures too** writes an SVG beside each screenshot's PNG
  (F12): each pixel a square, so it scales to any size exactly, in the Display page's shape. Drawn, it is its PNG
  pixel for pixel.
- **Instant replay** (cps2recomp's, every game): the Video page's **Save replay** (Alt+Shift+F12) saves the last 30
  seconds just played as a video, with no recording started (**Replay length**: 30, 60 or 10 seconds, or off). The
  game keeps a state every second and every frame's controls, and plays them again into the video beside the game,
  in the time each frame has to spare, so the game goes on at its speed.
- **Video recording** (cps2recomp's, every game): the in-game menu's **Game > Video** page. **Record video** (Alt+F12)
  records what you play and hear as an MP4 (H.264 and AAC, which plays anywhere) in `videos/` beside your saves, until
  you stop it: the picture as screenshots take it, larger (3 times the board's lines unless **Video size** says 2, 4
  or 1080 lines) with each pixel a sharp block, in the Display page's shape; the board's sound and the custom
  soundtrack's. Stopped or in the menu nothing is recorded; slowed or sped up it plays at the board's speed.
  `--record-video FILE.mp4` records a whole run, and with `--movie` and `--headless` makes a movie into a video.
- **Each game's files on its page**: every game's page in the launcher has a **This game's files** card with that
  game's folder (its settings, saves, save states and logs) and a **Show** button that opens it.
- **Dreamcast arranged can only be chosen with the disc**: the launcher's Custom soundtrack dropdown and the in-game
  menu offer it only once a Dreamcast disc image is beside the ROM set (or in the game's folder), or its music has
  been copied already.
- **4rd Strike** (4rd Arrange Edition 2013, `sfiii4n`; issues #9, #23) as a game of its own in the launcher, with
  training mode, widescreen, online play in its own waiting room, and replays. The hack patches 990608's program in
  place (two routines and the characters' data), so it has that revision's facts and translated code.
- **Widescreen in New Generation and 2nd Impact is the board's own**: the 16:9 mode both games have (2nd Impact's
  test menu calls it Screen mode; New Generation's leaves the row out). The picture is 495 columns, the life bars,
  faces and gauges are laid out at the corners, and the stages' ends are the game's own, so the corners are no longer
  reached sooner and there are no invisible walls to choose. Switched in the in-game menu, the game starts again, as
  the board does when the setting changes. 3rd Strike keeps its widescreen: its own wide mode leaves the panel laid
  out for 4:3. (Issue #18)
- **Dreamcast arranged music, fixed** (player reports): each round now has its own Dreamcast version (rounds 1, 2 and
  3, as the Dreamcast plays them); only the round-3 version played before, for every round. And it plays at the
  arcade music's loudness (it was about three times louder than the sound effects and the board's music). The first
  start after updating copies the other rounds' files from the disc image, which has to be beside the ROM set still.
- The custom soundtrack: a song in soundtrack.ini may name other files for other moments (`file2`, `file3`...), as
  the game's sources choose them (3rd Strike: `file3` for a stage's song in round 3 and later).
- **Bezels** (Display page; issue #8): something beside a 4:3 picture on a wider window or screen, off unless chosen.
  With bezels the window opens 16:9 and the picture keeps its shape in the middle; full screen they fill whatever is
  left beside it, ultrawide screens too. Black, White, four patterns drawn by the game itself (Dusk, Carbon, Neon
  grid, Brushed metal), or **Your own**: the first .png or .bmp in a `bezels` folder beside the game's settings,
  scaled to cover the screen with its middle in the middle. Under shaders too.
- **Borderless full screen** (Display → **Full screen as**; issue #20): **Borderless window** makes full screen a
  window with no edges as large as the screen instead, for what needs the game in a window (NVIDIA RTX HDR, overlays,
  recorders, quick switching to other windows). The launcher's Full screen, F11 and Alt+Enter all follow it. Not with
  the Arcade monitor's 384 x 224, which always takes the screen over.
- Dreamcast arranged music: when it can't be copied, the in-game menu says why the next time it opens (which disc
  image, and what was wrong: most often its track files missing beside the .cue or .gdi), and says so when it was.
  docs/DREAMCAST_MUSIC.md no longer says guest stages play their own music with it: they play the arrangement too.

## 0.2.0-beta.1

- **Dreamcast arranged music** (3rd Strike; issue #28): Custom soundtrack has a fourth choice, **Dreamcast arranged**.
  With your own image of the Dreamcast 3rd Strike disc beside the ROM set (or in the soundtrack folder): a Redump .cue
  with its tracks, a .gdi, or the .zip of either, as downloaded. The first time, its arranged stage themes are copied
  out (about 60 MB, a few seconds) into a dreamcast folder beside the settings, and from then on they play in place of
  the board's stage music, each looping as it does on the Dreamcast. The other music stays the board's.
- The custom soundtrack plays **ADX** files too (CRI's ADPCM, with their own loop points).
- **Held arrows in the in-game menu**: holding Up, Down, Left or Right goes on through the rows and choices, faster
  after a second (a long choice, the stages say, no longer needs a press for each).
- **Country flags in the waiting room**: choose **Your country** on the Online page (none unless you do) and the
  others in the waiting room see your flag and country beside your name, as you see theirs. Needs the online service
  deployed with it (`online/`); an older service just doesn't pass countries on.
- **Input delay for hosting**: the launcher's Online page has an **Input delay** choice (0 to 8 frames, 2 unless chosen)
  under Host, for the matches you host and the invitations you send; the other player gets the same.
- **Arcade monitor** (its own section on the launcher's Features page; in the menu, under Display): **Full screen
  resolution → 384 x 224** switches the screen to the board's own resolution (an arcade monitor's modeline from CRT
  Emudriver, or a custom resolution) and fills it pixel for pixel. Only that exact mode is used, at the refresh nearest
  59.6 Hz; if the screen doesn't list it, full screen stays at the desktop's resolution. **Screen** chooses which
  monitor the game opens and goes full screen on. Both are set on the launcher: the in-game menu can only turn them back
  off, so a wrong mode is never sent to the monitor while playing. **Compact menu**: the in-game menu in small letters
  with its rows close together, about ten rows at 224 lines with none running into the next (on by itself at
  384 x 224). The menu is also drawn on the screen's own pixels wherever the picture is under 672 lines, so its
  letters are no longer shrunk. (Issue #15)
- **Android**: SF3comp-android.apk, the launcher and every game in one app for 64-bit ARM phones and tablets
  (Android 9 and later), as CPS-2 Recomp's. Add the ROM sets from the phone with the system's picker (they are copied
  into the app's folder); the screen has touch controls until a gamepad is used, Back or the screen's Menu button
  opens the in-game menu, the Display page's shaders work, and online play reaches the same service. (Issue #14)
- **Opponent's stage, any game** (3rd Strike, Stage page, on in the Enhanced preset): in the arcade game, with Stage
  at the game's choice, each fight is on the opponent's own stage from 3rd Strike, New Generation or 2nd Impact, one
  of them at random (fighting Akuma: his stage from 3rd Strike or 2nd Impact). Only the games whose sets are there
  are drawn from; with 3rd Strike's set alone nothing changes. (Issue #7)

## 0.1.0-beta.3

The three Street Fighter III games in one app, and online play through its own service.

- **Online play has its own service** (`online/`, sf3comp-online), no longer cps2recomp's: codes, the lobby and the
  waiting room are this collection's alone, with a stats page for whoever runs it. Both players need this build or
  later; an older one still finds only the old service's lobby.
- **Stage on the menu's first page**, in every game: one choice of where the next fight is, in the arcade game,
  training and the modes that have no stage of their own to say (3rd Strike: its own stages and the other games').
  It replaces the Training page's Stage row and the Display page's "Stages (experiment)". Online, the host's choice.
- **Guest stages in the modes** (3rd Strike): the tag team battle's and the endless battle's Stage rows have New
  Generation's and 2nd Impact's stages too, as training's Stage row has them (they had 3rd Strike's only).
- **New defaults** (the Enhanced preset, and Reset all options): arcade timing, invisible walls in widescreen, and
  Scaling's whole-pixel choice, now called Integer. A player whose settings already say otherwise keeps them.
- Widescreen: the black screen before a round (and the striped wipes either side of it) left the added columns at the
  left uncovered. The text layer, which the game fills for them, now wraps into those columns as it does on the board.
- **3rd Strike's later revision (990608, `sfiii3n`)** as a game of its own in the launcher, with training mode,
  widescreen, online play and replays. The definitive version stays the 990512 one.
- **Input lag readout** (Display page): the frames the game itself takes to show a press (measured in a fight),
  what run-ahead takes off, the port's own time from the press to handing the frame to the screen, and the sum.
- **Training scenario: Evo Moment 37** (3rd Strike): Ken with a sliver of health against Chun-Li's super art, every
  try by itself; the readout counts the parries and says where a try ended.
- **Red parry drill** (3rd Strike): a score of the strings you guarded and then parried out of.
- **Hit confirm drill** (training, all three games): the dummy guards at random and each attack that touches it is
  judged by what you did next (gone on after a hit, held back after a guarded one), with a running score.
- **Match replays.** Every match, offline or online, is kept (the latest 40) and listed on the in-game menu's Replays
  page: watched again with the readouts and hit boxes, stopped, stepped, slowed, gone back and forward in, and played
  on from any moment with Start (the restart key goes back to that moment). In all three games.
- **SF3comp: the three Street Fighter III games in one app.** New Generation and 2nd Impact play as games of their own
  beside 3rd Strike, picked in one launcher (`SF3comp.app`, `sf3comp-launcher`), each with training mode, widescreen
  and online play with rollback. 3rd Strike's settings, saves and ROM set carry over from the single-game launcher.
  Where a far background layer's art ends short of the wider picture at a stage's end, its own end is shown again,
  mirrored. Hit boxes sit on the fighters' pictures (they were a frame early).
- The launcher finds ROM sets in a `rom` folder beside it, and shows 3rd Strike as "Street Fighter III 3rd Strike
  Definitive" (its folder of settings and saves is the one it had).
- Board page: each setting now sets its own (Difficulty set the damage level and Damage level the difficulty, Timer
  speed did nothing, and the rounds, Event and Bonus games were crossed).
- Stage viewer: New Generation's and 2nd Impact's stages, each with its own music; "Q's" gone (Q has no stage of his
  own: it showed Dudley's). On one stage it stays on it.
- Widescreen: switched in the in-game menu, the window takes the 16:9 shape as it does when started so (it stayed 4:3,
  the picture letterboxed in it); the stages' things no longer pop in 64 columns inside the picture's edges.

- The open source project: a new README, CONTRIBUTING, CODE_OF_CONDUCT and SECURITY, issue and pull request
  templates, the files' audit (tools/audit.sh), CI on macOS, Linux and Windows (the programs built with no
  translated code and started with no window: tools/ci_smoke.sh), and a release workflow that drafts a release from
  a tag (docs/RELEASING.md).
- Sound in stereo: the board set to its EXTERNAL (stereo) output, not JAMMA (mono), its default. In mono the knock-out's
  boom, made of one voice for each side, played twice on both, twice as loud, flanged and clipping. The Board page's
  Sound row picks mono again.
- Readable code: the fighters' moves (the step in a fight, the hit stop, where a move may be cancelled, the dispatch
  into normal moves, specials, super arts and throws) and the animations' frames and boxes are written again as C++,
  each checked against the game's own code on every call.
- Bonus games: straight from character select to the bonus stage, as the game itself goes there after a won match
  ("BONUS STAGE", the versus screen, the stage), with no match fought unseen first.
- Guest stages: the camera follows 3rd Strike's across and up on every stage (it followed on some only as the fighters
  neared the picture's edges, on 2nd Impact's Elena stage not at all), Oro's entrance from the sky included, and on
  both Necro stages and the widest ones it is no longer a few columns to one side. Widescreen fills on New
  Generation's stages (a strip showed past their ends).

## 0.1.0-beta.2

- Guest stages (New Generation's and 2nd Impact's): ROUND 1 and FIGHT! shown over them (they were hidden), the
  opponent's stage there from the round's first frame with "load ahead" off (3rd Strike's own stage showed first), no
  camera pan at a round's start. Tag team battle: the incoming fighter's score is shown at once (it read 00 until the
  next points).
- Readable code: the computer player (how it chooses a plan, answers, guards, parries, gets up, and plays its plans),
  the stage's camera and the versus stage choice, and the fight's score, clock, round end and hit test are written
  again as C++, each checked against the game's own code on every call (checklifts.sh).
- Bonus games (Alternative modes): Crush the Car or Parry the Ball, straight from the menu with the character chosen at
  character select; the menu again when it is over.
- The alternative modes made as the CPS-2 ports have them. Ring out: a fighter knocked about at an open end goes over
  it and falls, and the winner jumps down onto the next stage, the camera following it. Endless battle: the stages
  scroll by with no break (or fade, as a choice). Tag team battle (so named; tag the default; rested fighters keep
  their health). Attract mode with free play on. The stage viewer with only music. The model viewer straight to its
  character, with Reset options and the animation's name at the top. The colour editor's panel: any character, set,
  line and colour, random colours, a library of saved sets.
- The zoom on a fighter works (it had nothing to follow). Custom colours are always on. The endless battle's scroll
  never stops at a stage's end; the model viewer keeps its character in place with nothing else drawn; a mode that is
  over opens the menu on its page instead of starting the board again.
- The menu in the CPS-2 ports' order and words (Alpha 2's, row by row). Endless battle's shuffle fades one stage into
  the next. In a ring out the computer plays the mode: out of its own corner, pushing you to yours. Training's hit
  boxes in widescreen were drawn 64 columns left of the fighters.
- Arcade timing (the Game page, off unless chosen): the processor takes the board's time, its memory's waits, its
  cache's misses and its pipeline's stalls, so the game slows down where the board does. Checked against jotego's
  CPS-3 core simulated: the start-up, the attract mode and a fight, frame by frame.

## 0.1.0-beta.1

The first version: 3rd Strike (sfiii3nr1, Japan 990512) as translated code on the port's own CPS-3 machine.

- The launcher (game page, Online page, features, controllers) and the in-game menu, save states, free play, the
  CPS-2 ports' display options and shaders, widescreen (or 16:9 played as on the board, with invisible walls).
- Training mode: hit boxes (projectiles too), input display, frame meter, frame data and its log, damage, stun and
  parry readouts; a dummy that guards, parries, escapes throws, quick-stands, mashes out of stun, records and replays,
  or is played by the game; a stage choice; start over in a corner.
  The dummy's While guarding: a red parry.
- Alternative modes: attract mode (everything, the intro only, or the fights only), a stage viewer (any stage, scrolled
  with the stick or by itself, any tune; Infinite: every stage in turn), survival, endless battle (shuffled or
  scrolling stages), ring out, team battle (knock-out or tag: tag in with the left trigger, a jump-in attack, the
  knocked-out lying a while, the team's gauge carried over, a time over to the team with more health; co-op and 2 vs
  2; CPU difficulty and stage), a model viewer (every animation, the stage's front pieces in front or behind), the
  colour editor and custom colours; play as Gill; full gauge cheats.
- Readable rewrites of the round's clock and the damage formula, checked call by call against the game's code.
- Online play with rollback (a code, the lobby, the waiting room).
- A custom soundtrack (by song or as a playlist), and any stage's music for a fight.
- The definitive version's stages: New Generation's and 2nd Impact's, one chosen or each opponent's own, with their
  music (their sets beside 3rd Strike's).
