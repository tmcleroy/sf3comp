# Street Fighter III 3rd Strike, the 990608 revision (sfiii3n)

The board's later release, as a game of its own in the collection. The definitive version (games/sfiii3) is made from
990512 (sfiii3nr1) and stays so: its sources name that program's routines address by address.

## What the two programs are to each other

Of the set's files only the program's first SIMM differs. The program was built again: 2.5 million of its words
differ from 990512's, nearly all of them addresses (every routine is somewhere else), in 684 stretches from the
first kilobyte on. The memory is laid out the same: of the 1,533 places in memory that a routine of 990512 and the
same routine here both name, 1,527 are the same address (the six others are tables that moved with the code).

So what reads and writes the game's memory carries over unchanged, and what names code or a table does not.

## The definitive version's sources here

This game and 4rd Strike compile the definitive version's own sources (`sources_of = sfiii3 ...` in game.cfg): the
modes, the training mode, widescreen, the native picture and sound, the music. What those name in the program (the
routines they hook or rewrite, with their hashes, and the tables) is in a `program.h` of each program:
`games/sfiii3/program.h` for 990512 and `games/shared/990608/program.h` for these two, every address and hash of which
is the same in both. `games/shared/990608/lifts.cpp` registers the rewrites.

Found with `cps3recomp/tools/revmap.py`: it compares the two programs' routines instruction by instruction with branch
targets and literal pools left out (7,965 of 10,120 routines placed; a comparison of bytes placed 434), and places a
table by the literals of the routines that name it. The routine that ends the select screen (`Exit_3rd`) has its
instructions in another order here, with the same result.

Not here: the other games' stages (New Generation's and 2nd Impact's code would be in each of these programs too), and
990512's readable rewrites of the fight, the computer player and the stages, which the game's own code runs instead.

A save state from 0.3.0 and before has another training mode's state after the board's: only the board's is taken
(`kStateMark`).

## Checks

- Translated code: 16,600 blocks; a run of made-up play (`--auto 7`, 4000 frames) ran 99.67% of its block runs
  translated.
- Rollback (`--rollback-test 3`) and run-ahead 2: the same hashes as a plain run over 4000 frames.
- The shared training check (`games/shared/sf3/checktraining.sh sfiii3n`, the cursors' own characters: Alex against
  Alex): the session's clock, health refill, start over in both corners, the stage chosen, the dummy's stances, guard
  (21 of 22 guarded), record and replay, quick stand (60 frames down for 70), stun mashing, the computer's play, the
  input display, the stun readout, frame data and its log, and the dummy's parries (85 of 86 at 100%, 37 of 78 at 50%,
  none at 0%) all pass: the facts carried over hold. Four of its judgements fail on the script, which was written for
  the older games' Ryu: Alex's crouching light kicks do not combo, its motion makes no super art of his (the gauge
  itself read full on every frame), too little damage was done to try a knock-out, and the feature list has the
  throw escape, which the check expects only of 2nd Impact. Not checked: the throw escape itself, a super art made.
- With the definitive version's sources: `GAME=sfiii3n games/sfiii3/checkmodes.sh` (every mode), `checktraining.sh`,
  `checknative.sh` (CHECKNATIVE_NO_GPU=1: the GPU's picture not compared here) and `checksound.sh` all pass, and the same
  for 4rd Strike; `check_online` too. (checkko.sh, checksound.sh's last part, plays in real time: on a busy Mac 4rd Strike's failed some
  runs on the frontend's timing and passed others; its sound against the board model's was the same in all.) Mid-fight save states made by 0.3.0 load and play on.
