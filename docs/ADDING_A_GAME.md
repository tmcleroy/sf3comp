# Adding a game

How a CPS-3 game is added to sf3comp as `games/<id>/`. The games here are the examples: `games/sfiiin` is the
smallest (a `game.cfg`, a catalog entry, a block list and one source file of facts), `games/sfiii3` the largest.
`git log --stat -- games/<id>` shows each game's commits in order: read the first ones of the game nearest yours
before you start. `jojon`, `jojoban` and `redearthn` came in as a `game.cfg` and a `game.toml` first, then their
sources.

Read [CONTRIBUTING.md](../CONTRIBUTING.md) first. Its rules hold without exception: nothing from the game goes into
the repository (no ROM data, no cipher key, no translated code, no dumps), and nothing outside `games/` knows one game's
addresses. You need your own ROM set for the game; this project cannot help you get one.

## 1. The folder

`games/<id>/` is named by the ROM set (`sfiiin`, `jojon`). The build finds a game by its `game.cfg`
(`cps3recomp/tools/gamecfg.py`), so a folder with one is a game. It holds:

- `game.cfg`: the game's settings (step 2).
- `game.toml`: its catalog entry (step 5).
- `block_addresses.txt`: the blocks of its code that get translated (step 4).
- `src/`: its own sources. Every `.cpp` in it is compiled into the game's program. Each starts with the licence and
  copyright lines the others have (the audit fails on one without).
- Its notes (`PROGRESS.md`) and checks, if it has any.

Copy the game nearest yours and change it. Games that share an engine share sources too (step 3).

## 2. game.cfg

`key = value` lines, `#` for comments. A key given twice adds to the first (`cover`, `side_art_N`). Read by
`cps3recomp/tools/gamecfg.py`, CMake (`CMakeLists.txt`) and the translate script. Compare `games/sfiiin/game.cfg`
with `games/sfiii3/game.cfg` and `games/jojon/game.cfg`.

- Names: `name`, `title`, `id` (the folder's name), `app_id` (the program's identity: `io.github.tmcleroy.sf3comp.<word>`,
  one of its own: online play keeps a waiting room for each), `disclaimer`.
- The ROM set: `rom_set` (the set's name), `rom_parent` (the set it is a clone of), `rom_name` (its full name, with the
  date: the collection's order falls back on it), and the files' names and CRC-32s, `name:crc` pairs in a line each:
  `bios` (the cartridge's program ROM) and `simm1` to `simm6` (the flash chips; leave a key empty for a chip the set
  has none of). `program_enciphered = 1` when the program is read through the cartridge's cipher. The cipher's keys are
  never written down: they are worked out from the player's own set when the game starts.
- The launcher: `genre`, `released` (`YYYY[-MM[-DD]]`), `display` (the first page's switch: `id|Label|text`),
  `cover` (a line for each cover picture's name), `launcher_name`, `launcher_extra_sets` (the text for sets the game can
  use besides its own), and `collection_order` (a number: the lowest is first; without it the games come in the date of
  their sets).
- Sources: `shared_sources` (step 3).
- Translation: `translate_prefix` (step 4), `names_source` (a table of routine names, fetched to `work/` and never
  committed: `cps3recomp/tools/names.py fetch`), `apart` (addresses of rewritten routines that the code branches to as
  well as calls).
- Stages: `stage_games` (other games whose translated code this game's program links in, for their stages) and
  `guests` (the games whose sets the launcher offers on this game's page).
- Side art: `side_art_features`, `side_art_press`, `side_art_1`, `side_art_2` ...: moments of a run, each a picture
  made from the player's own set. Their format is explained in the comments of `games/sfiiin/game.cfg`.

Every key the launcher needs is carried by `cps3recomp/tools/gamecfg.py --collection` (its `COLLECTION_KEYS`); a new
key a tool should read is added there, not guessed.

## 3. Shared sources

The Street Fighter III games, the two JoJo games and the 990608 revisions each share an engine with one folder of
sources: `games/shared/sf3`, `games/shared/jojo`, `games/shared/990608`. A game names its folder in `shared_sources`
and then gives only what is its own:

- `games/shared/sf3/facts.h` and `games/shared/jojo/facts.h` list what the shared sources must know of each game:
  the variables' addresses, the frame the opening begins at, the characters and so on. A game's `src/facts.cpp` fills
  them in (see `games/sfiiin/src/facts.cpp`). Say in a comment how each address was found and checked.
  `cps3recomp/tools/crossmap.py` carries an address over from a related game by the routines' names.
- `sources_of = <game> <name> ...` takes named files from another game's `src/` (as `games/sfiii4n/game.cfg` does).
- A game with an engine of its own writes its sources in `src/` (`games/redearthn/src`, `games/sfiii3/src`) through the
  toolkit's hooks: `cps3recomp/runtime/game.h` and `cps3recomp/runtime/lift.h`. The toolkit's `cps3recomp/fight/`
  has the fighting games' training mode and sessions.

A change to a shared source touches every game that uses it: check them all.

## 4. Translating its code

The game's SH-2 code is translated ahead of time into C++ that is never committed. [cps3recomp/docs/VERIFYING.md](../cps3recomp/docs/VERIFYING.md)
says how and what each CPU mode is.

```sh
GAME=<id> bash cps3recomp/tools/translate.sh path/to/<set>.zip 0     # the committed block list, as it is
bash cps3recomp/tools/translate.sh path/to/<set>.zip                 # first records more blocks (a few minutes)
GAME=<id> bash cps3recomp/tools/check.sh path/to/<set>.zip 6000 1500 # the translation against the interpreter
```

- The record runs attract mode and made-up play (`cps3recomp/tools/madeup_input.py`) and adds the blocks it finds to
  `games/<id>/block_addresses.txt`: each block's address and length, no code. Commit that file; `tools/audit.sh`
  checks it holds nothing else. The code and the block database go to `work/<id>/` and are never committed.
- If `GAME` is not given the first game in the collection is used: always give it.
- `translate_prefix = NAME INDEX-BASE` names this game's translated code when another game links it in (`stage_games`),
  with a number base no other game uses (`sfiiin 10000`, `sfiii2n 20000`, `redearthn 30000`, `jojoban 40000`); `translate_prefix = none` when no other
  game does. `games/sfiii3/game.cfg` shows the other end: `stage_games = sfiiin sfiii2n redearthn jojoban`.
- Without translated code a game still runs, in the interpreter, at a fraction of the speed.
- The checks say block by block where the translation differs from the interpreter. Zero differences is the bar.

## 5. The launcher's table and the catalog

The launcher's table of games is made from the `game.cfg` files: `python3 cps3recomp/tools/gamecfg.py --collection OUT GAME...`
writes it, and the launcher's CMake (`cps3recomp/launcher/CMakeLists.txt`) runs that for you when
`cps3recomp/tools/collection.sh` builds the collection. Nothing to edit: a game
shows in the launcher when its program is beside it. To see the table's order, `python3 cps3recomp/tools/gamecfg.py --games`.

The catalog entry is `games/<id>/game.toml`, in the format `cps3recomp/recomp-common/launcher/catalog/README.md`
explains. Copy `games/sfiiin/game.toml`. Its `features` list takes words from the `[feature]` table of
`cps3recomp/recomp-common/launcher/catalog/vocab.toml` (`online`, `rollback`, `training`, `widescreen`, `soundtrack`,
`side-art`, `replays`, `modes`, `hit-boxes`, `colour-editor`, `model-viewer`, `stages`, `guest-stages`, `crt`,
`save-states`): list only what the game really has, and add to the list as features land. Check it:

```sh
python3 cps3recomp/recomp-common/launcher/catalog/check_manifest.py --require .
```

`--require` fails on a game with a `game.cfg` and no `game.toml`. CI runs it. The check also compares `game.toml` with
`game.cfg` where both say the same thing.

## 6. The ROM managers' list

`dat/sf3comp.dat` lists every set the games play and each file's size, CRC-32 and SHA-1. It is made from the
`game.cfg` files by `tools/romdat.py`, and `python3 tools/romdat.py --check` (CI runs it, needing no ROM set) fails
when the list and the games differ. After adding a game, run `python3 tools/romdat.py` (see its header for `--roms`)
and commit the new list.

## 7. Build, check and docs

- A build with no game's code: `tools/ci_smoke.sh`, and `tools/audit.sh` for the files. Both need no ROM set.
- A build of your game: [BUILDING.md](BUILDING.md) (`cmake -S . -B build/<id> -G Ninja -DGAME=<id>`). The collection
  build, `cps3recomp/tools/collection.sh`, picks the game up from `games/`.
- **`make check-dummy GAME=<id>`, once the game has a training mode**: the dummy records and replays the same moves, pass
  after pass, from either side, and after Start over. The training mode is not finished until it says ok; mend the
  game's facts or `cps3recomp/fight/`, not the check.
- The checks of [CONTRIBUTING.md](../CONTRIBUTING.md) that apply to the change (translated code against the
  interpreter, online play with rollback, the same movie giving the same hashes with every feature off). Say in the
  pull request which ran.
- Docs: add the game to the README (the list of sets under "what you need", the games' list), `docs/BUILDING.md`
  (its translate line), `docs/RELEASING.md`, `docs/CABINET.md` (its id in the table of game ids),
  `tools/release/notes.sh` (the release notes name the sets), `docs/FEATURES.md` when its feature set differs from the
  others', and `CHANGELOG.md` under Unreleased. `git show --stat 572680f` is a game's commit with all of these.
- Every change to how the game plays, looks or is controlled is an optional feature, off in the Pure preset.
