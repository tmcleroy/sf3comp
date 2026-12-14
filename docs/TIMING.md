# The board's timing

The CPS-3's SH-2 does not run every instruction in one cycle: its memory takes time, its cache misses, and its
pipeline stalls. The port's **arcade timing** (the Game page's "Arcade timing", on by default)
charges the processor that time, so the game does as much work in a frame as the board's processor does. With it
off every access is instant, as the port has always run it, and the game gets through about twice the board's work
in a frame.

## What is charged

The processor's rules are the SH7604's, as [jtcores](https://github.com/jotego/jtcores)' SH7604 model (jotego's CPS-3
core, GPL-3.0-or-later, its CPU from the Saturn core) applies them; what each memory and chip takes is a real board's, as
[Coin-Op Collection measured it](https://www.patreon.com/atrac17/posts/coin-op-present-178070412) on a 95682A-2 main
board. No code of either is in this repository.

- **The bus** (`machine/bus.h`). An external access is bus cycles of 2 states, its area's waits and one state more, as
  the game sets up the bus state controller at start-up (3rd Strike: one wait for main RAM, the video and the SIMMs;
  area 0, the BIOS, a long wait); a 16-bit area takes two bus cycles for a long. After every read come the idle cycles
  the game asks for (two). A read waits for all of its bus cycles, a write holds the pipeline only until its own begins,
  and fetches are asked for ahead of their instructions.
- **The board's answers** (`kDevices` in `machine/bus.cpp`). Each chip holds the processor for a time of its own: from 3
  cycles a 16-bit piece (the video registers, the controls) to 20 (character RAM). Main RAM's refresh is charged as its
  average.
- **The video DMAs** (`machine/machine.cpp`). The object list's takes about 20 cycles an object, up to the 1024th, and
  the processor waits if it reads sprite RAM meanwhile. The character DMA's time is set by its writes: about 10 cycles
  for 4 bytes copied, 13.5 for 4 unpacked. The colour DMA goes on only in the lines' horizontal blanks, about 82 colours
  in each. A character and a colour DMA that overlap end with one interrupt.
- **The cache** (the same file). 64 entries of 4 ways of 16 bytes, its pseudo-LRU, a read miss filling the line a
  long at a time; writes go through to the bus. Its tags are part of the save state.
- **The pipeline** (`machine/sh2_pipeline.h`). One cycle when the instruction before accessed memory and this one's
  fetch falls due at the same time, or when the one before loaded a register this one reads. What each kind of
  instruction reads and loads is the model's own decoder's, dumped for every opcode (`tools/timing/`).

The interpreter charges these as it runs; the translated code charges the same in its memory and fetch macros
(`runtime/block_native.h`), so the two still run alike cycle for cycle (`tools/check.sh` with
`CPS3RECOMP_BUS_TIMING=1`). Idle and countdown loops are run pass by pass with it on, not counted at once.

The port's own code takes none of the board's time: a hook or a lift is charged nothing, and with arcade timing the
game's own code runs in place of the readable rewrites, except in a training session or a mode of the port's own
(`Game::rewritesNeeded`), where the rewrites are charged what they say.

## Against a board

Coin-Op Collection's CPS-3 Test ROM times small loops on the board, one for each kind of access, and publishes the
passes each makes. `cps3recomp/tools/timing/board_bench.py` makes 29 of those loops again and runs them here: 26 are
within 1% of the board's (3 were before these numbers). The other three are kinds of access the game does not make:
code run past the cache (+1.5%), and main RAM with the waits set slower (-3.2% and -5.9%).

Its other test is 3rd Strike itself: Ryu against Ken, both players holding up, on each stage, the mean over 600 frames
of when the game's work ends and of the passes its scheduler has to spare. `cps3recomp/tools/timing/stage_speed.py`
plays the same fight:

| | the game's work in a frame, against the board's | spare passes |
| --- | --- | --- |
| Before (the core's numbers) | about 25% less | 47% to 59% more |
| Now, all 19 stages compared | 0.5% to 1.6% less | 2.0% to 3.3% more |

The difference left is much the same on every stage, and the test ROM's own routine is in the board's numbers and not in
the port's. The board's numbers were read off the article's charts, whose print is small.

## The pipeline, against a core

This came first, and the pipeline's and the cache's rules still rest on it. The numbers below are of the port with the
core's memory times, before the board's were known; the core is quicker than a board.

The reference is the CPS-3 core simulated with Verilator (jtframe's `jtsim`), with a few local changes kept out of
this repository: every write the SH-2 makes to main RAM logged, so that main RAM can be rebuilt at each vertical
blank; counts of its cycles held by the bus, split by the pipeline, and held by the FPGA's own memory; and, while
the FPGA's memory holds the CPU up (which a board's memory would not), the board's video time held too. The port
logs main RAM at each vertical blank the same way (`CPS3RECOMP_VBLANK_LOG`; `CPS3RECOMP_VBLANK_DUMP` writes it out
at a frame, `CPS3RECOMP_POKE` sets a word at a frame's start to keep the two in step).

From power-on, through the board's start-up and the attract mode:

| | the port reaches the core's frame 400 at its | the game's own spare-time count (attract mode) |
| --- | --- | --- |
| Arcade timing off | frame 386 (14 frames sooner) | 848 |
| The bus and the cache | frame 400 | 535 |
| ... and the pipeline (per access) | frame 400 | 503 (the core: 504) |
| ... when the bus and cache are free (now) | frame 401 | **505** (the core: 504) |

At its frame 400 the port's main RAM is the core's but for the stacks and a few values the start-up measures. The
per-access model's total came out right with its single accesses wrong; the present one also matches the core on a
bench of 30 small loops (each kind of access, and writes, reads and fetches against each other) to a tenth of a
cycle a pass, all but the BIOS's memory-test loop (a write and a read of the same address), which the port runs
about a sixth faster. The port's boot loses a frame against the core's in its loading screens.

A fight (the core run with a cabinet script, `fight.py` in the harness: a coin, Start, the first character, then
player 1 walking in and attacking on a fixed pattern against the computer; the port replaying the same as a movie).
The two stay in step only while the game's dice agree: on the frame the coin goes in the game rolls them until the
frame ends (37 times on the core, 39 on the port), and from then on the computer plays differently. With the dice set
to the core's after that frame, the fight ran in step for some 520 frames, until another roll that the timing
decides, and its spare-time count was within about one of the core's each frame:

| | spare-time count, a fight frame on average (the core: 315.3) |
| --- | --- |
| Arcade timing off | 716 (two different fights) |
| Arcade timing on | **316.2** |

The port's boot reaches the core's character select two frames later than the core.

## What it does not do

- **Where a refresh falls** is not known to the cycle: main RAM's is charged as an average.
- **The video DMAs' times are fitted** to the article's counts, whose unit it does not give: 1.28 microseconds fits them
  all. The colour DMA's for a whole 4096 colours could not be read for certain.
- **The character DMA's unpacking** is charged by what it writes; its reads from the SIMMs take nothing.
- **The on-chip peripherals** answer at once.
- The board's own timing-decided values (the dice rolled until a frame ends, the start-up's measurements) come out as a
  board's only while the two agree to the cycle; they do not stay so.

## The picture and the sound, from the same measurements

- **The zoom's origin.** The board counts a zoomed picture's lines from 19 above the first one shown, so a close-up sits
  lower than MAME's rule puts it (57 lines at four times). The article's photo of Red Earth on a board shows it, and
  3rd Strike's own routine for closing on a point adds lines down and none across. (The article's picture of 3rd
  Strike's attract mode, from a simulation, has the old origin; the board's photo was followed.)
- **A voice's step** is its pitch and one more; at pitch 0 it stays where it is, silent.
- The text layer's registers read as FF00H.

Not done: the text layer turned with the picture when the board's settings flip the screen, the tiles dropped from a
line with too many objects, and the analog output's filter and clipping.
