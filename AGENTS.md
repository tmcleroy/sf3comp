# Notes for agents

- Adding a game: [docs/ADDING_A_GAME.md](docs/ADDING_A_GAME.md), step by step: the game's folder, its `game.cfg`,
  its translated code, the launcher's table and the catalog entry.
- The rules: [CONTRIBUTING.md](CONTRIBUTING.md). Nothing from a game goes into the repository (no ROM data, graphics,
  sounds, EEPROM, save states, translated code or block database), no cipher key or number derived from one, no
  emulator's or decompilation's code, no leaked material, and never a pointer to where ROM sets can be found.
  `tools/audit.sh` checks the files.
- The toolkit (`cps3recomp/`) names no game: no addresses or special cases of one. What a game needs goes in its
  `game.cfg` or its own `games/<id>/src`. `cps3recomp/recomp-common/` is a copy of another repository and is never
  changed here.
- Building: [docs/BUILDING.md](docs/BUILDING.md). Releases: [docs/RELEASING.md](docs/RELEASING.md). There is no
  Makefile: CMake, and the scripts in `tools/` and `cps3recomp/tools/`.
- Every change to how a game plays, looks or is controlled is an optional feature, off in the Pure preset. Nothing may
  add input lag.
- With no ROM sets, run `tools/audit.sh` and `tools/ci_smoke.sh`. Say in a pull request which checks ran.
