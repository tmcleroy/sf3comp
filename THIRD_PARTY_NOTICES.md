# Third-party notices

sf3comp is licensed under the GNU General Public License v3.0 (see `LICENSE`). Most of it was written for this
project. What follows is everything that was not; the licences of all of it are compatible with the GPL-3.0.

## In this repository

### MAME's CPS-3 driver (facts and drawing rules, BSD-3-Clause)

No MAME code is here, but some of the board's code follows MAME's CPS-3 driver (`src/mame/capcom/cps3.cpp`,
`cps3_a.cpp`, by David Haywood, Andreas Naive, Tomasz Slanina and ElSemi; BSD-3-Clause) closely enough to be
credited to it: the program cipher (`cps3recomp/machine/crypt.cpp`: Andreas Naive's algorithm), how the video chip
draws its objects, tilemaps and text layer (`cps3recomp/video/renderer.cpp`; its colour fade formula also in
`cps3recomp/video/native.h`), how the sound chip's voices step
through their samples (`cps3recomp/sound/pcm.cpp`), and the memory map and DMAs (`cps3recomp/machine/machine.cpp`).
The cipher's keys are worked out from the player's own ROM set when the game starts; none are in this repository.

```
Copyright (c) David Haywood, Andreas Naive, Tomasz Slanina, ElSemi
All rights reserved.

Redistribution and use in source and binary forms, with or without modification, are permitted provided that the
following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this list of conditions and the following
   disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the
   following disclaimer in the documentation and/or other materials provided with the distribution.
3. Neither the name of the copyright holder nor the names of its contributors may be used to endorse or promote
   products derived from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES,
INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

### This author's other projects (GPL-3.0)

The SH-2 interpreter and recompiler (`cps3recomp/machine/sh2*`, `cps3recomp/tools/recomp.py`, `sh2emit.py`,
`cps3recomp/runtime/`) come from [satrecomp](https://github.com/tmcleroy/satrecomp); the port's frontend, menu
adapter, HUD, netplay, save states, custom soundtrack and fight aids (`cps3recomp/port/`, `cps3recomp/fight/`) from
[cps2recomp](https://github.com/tmcleroy/cps2recomp). `cps3recomp/recomp-common/` is a copy of
[recomp-common](https://github.com/tmcleroy/recomp-common) (the in-game menu, the settings rules and the launcher),
made by `cps3recomp/tools/sync-common.sh` and never changed here; its launcher descends from
[wiiparty-recomp](https://github.com/arelkair/wiiparty-recomp)'s by arelkair (GPL-3.0-or-later), and its own
`THIRD_PARTY_NOTICES.md` has the table, file by file.

### The LZMA SDK (public domain)

`cps3recomp/recomp-common/lzma/` is Igor Pavlov's [LZMA SDK](https://www.7-zip.org/sdk.html) (the 7z archive decoder:
LZMA, LZMA2, PPMd, BCJ and Delta filters), as he publishes it, put in the public domain by him. It reads the ROM sets
kept as `.7z`, through recomp-common's `archive.h`. Zip files are read with zlib.

### Sound file decoders (public domain, or MIT / MIT-0)

| File | Project | Licence |
| --- | --- | --- |
| `cps3recomp/third_party/stb_vorbis.c` | [stb](https://github.com/nothings/stb) `stb_vorbis` 1.22, by Sean Barrett | Public domain, or MIT |
| `cps3recomp/third_party/dr_flac.h` | [dr_libs](https://github.com/mackron/dr_libs) `dr_flac` 0.13.4, by David Reid | Public domain, or MIT No Attribution |
| `cps3recomp/third_party/dr_mp3.h` | dr_libs `dr_mp3` 0.7.4, by David Reid, after minimp3 by lieff | Public domain, or MIT No Attribution |
| `cps3recomp/third_party/dr_wav.h` | dr_libs `dr_wav` 0.14.6, by David Reid | Public domain, or MIT No Attribution |

`cps3recomp/third_party/librashader.h` is librashader's C header (MIT).

### Video encoders (CC0)

The video recording (`cps3recomp/port/video_record.cpp`, the Video page's Record video) makes H.264 with minih264 and
writes the MP4 file with minimp4, both single files by Lieff, compiled by `cps3recomp/port/encoders.c` and
`encoders_mp4.c` (cps2recomp's copies). Both are dedicated to the public domain (CC0 1.0); the statements are at the
top of each file, and the release archives carry them in `licenses/video-encoders.txt`. The sound is AAC from FAAC,
downloaded at build time (below).

| File | Project | Licence |
| --- | --- | --- |
| `cps3recomp/third_party/minih264e.h` | [minih264](https://github.com/lieff/minih264) (commit 207dee3), with three changes marked in it: on macOS its byte order from `<machine/endian.h>`, ARM64's `vqtbl2_u8` for the `vtbl2q_u8` that does not exist, and a colour description in its sequence header (`H264E_VUI_BT709`: BT.709, limited range) | CC0 1.0 |
| `cps3recomp/third_party/minimp4.h` | [minimp4](https://github.com/lieff/minimp4) (commit 65fab0a), unchanged | CC0 1.0 |

### Country flags (MIT)

`cps3recomp/recomp-common/launcher/flags.png` (compiled into the launcher) holds every ISO country's flag from
[flag-icons](https://github.com/lipis/flag-icons) 7.2.3, Copyright (c) 2013 Panayiotis Lipiridis, MIT License;
`cps3recomp/recomp-common/launcher/src/countries.h` has their names from it. A release carries the license as
`licenses/flag-icons-MIT.txt`.

### jtcores' SH7604 model (GPL-3.0-or-later)

The arcade timing feature's rules (`cps3recomp/machine/bus.h`, `cps3recomp/machine/sh2_pipeline.h`) are the SH7604's
as the SH7604 model in [jtcores](https://github.com/jotego/jtcores) (jotego's CPS-3 core; its CPU from the MiSTer
Saturn core) applies them. The table in `sh2_pipeline.h` (which registers each kind of instruction reads and loads)
was made by running that model's decoder over every opcode (`cps3recomp/tools/timing/dump.sv` and `kinds.py`, which
run against a copy of jtcores the developer fetches); no code of jtcores is in this repository. GPL-3.0-or-later is
compatible with this project's GPL-3.0.

### Coin-Op Collection's measurements of a CPS-3 board (facts only)

What each of the board's memories, chips and DMAs takes (`cps3recomp/machine/bus.cpp`, `cps3recomp/machine/machine.cpp`),
where the picture's zoom counts its lines from (`cps3recomp/video/raster.h`) and how far a voice steps
(`cps3recomp/sound/native_sound.h`) were written here from what **Coin-Op Collection** (atrac17) measured on a 95682A-2
main board with their CPS-3 Test ROM and published in
[their CPS-3 article](https://www.patreon.com/atrac17/posts/coin-op-present-178070412). The loops in
`cps3recomp/tools/timing/board_bench.py` were written here from its descriptions, and the numbers it and `stage_speed.py`
compare with are the article's. None of their files, code or test ROM is in this repository or in a release. They have
not endorsed this project, and mistakes in it are its own.

### The icon's letters (SIL Open Font License 1.1)

`assets/icon/icon.py` draws the icon's letters from the outlines of two open-licence fonts, kept in `assets/icon/fonts/`
with their licences: [Cinzel](https://github.com/NDISCOVER/Cinzel) (the III, its Black weight; Copyright 2020 The
Cinzel Project Authors) and [Rubik Mono One](https://github.com/googlefonts/rubik) (COMP; Copyright 2015 The Rubik
Project Authors). The fonts are used only to draw the icon; no program loads them.

### Facts about 3rd Strike

Names for the game's routines and variables in comments (`Player_move`, `Com_Pl.c` and the like) are the PlayStation 2
version's, as the decompilation [crowded-street/3s-decomp](https://github.com/crowded-street/3s-decomp) (AGPL-3.0)
has them: names and understanding only, no code of it is here.

Some of the places in 3rd Strike's memory the training mode reads (the players' records, their boxes, the
parry windows, the stun gauge) were taken as facts from Grouflon's
[3rd_training_lua](https://github.com/Grouflon/3rd_training_lua) (which has no licence): no code of it is here.

## Downloaded at build time

| Component | Licence | Used for |
| --- | --- | --- |
| [SDL 3](https://libsdl.org) 3.4.16 | zlib | Window, input, audio, GPU (game and launcher) |
| [Dear ImGui](https://github.com/ocornut/imgui) 1.92.9b | MIT | The launcher's interface |
| [Inter](https://rsms.me/inter/) 4.1 | SIL Open Font License 1.1 | The launcher's font |
| [FAAC](https://github.com/knik0/faac) 2.2 | LGPL-2.1-or-later. Copyright (C) 2001 Menno Bakker, (C) 2002-2017 Krzysztof Nikiel, and its other authors (its `AUTHORS`) | The video recording's sound (AAC), compiled into every game's program from its release's sources (its `libfaac/`, but for the SSE2 quantizer) with `cps3recomp/port/faac_config.h` |
| [Switchres](https://github.com/antonioginer/switchres) 2.2.2 | GPL-2.0-or-later (used here under GPL-3.0). Copyright 2010-2021 Chris Kennedy, Antonio Giner, Alexandre Wodarczyk, Gil Delescluse | The Windows and Linux games' Arcade monitor modes made at the board's exact rate (`cps3recomp/recomp-common/arcade_screen.h`): its common sources and that system's, as published, compiled into the program |
| [stb](https://github.com/nothings/stb) `stb_image` 2.34 (its JPEG, BMP and GIF readers, downloaded: `recomp-common/own_pictures.cmake`), by Sean Barrett | Public domain, or MIT |
| [zlib](https://zlib.net) | zlib | Reading a ROM set's zip, screenshots |
| [librashader](https://github.com/SnowflakePowered/librashader) 0.12.1 | MPL-2.0 or GPL-3.0 (used under GPL-3.0) | The Display page's shaders |
| [slang-shaders](https://github.com/libretro/slang-shaders) | each file its own, stated at its top; CRT DOS (`shaders/retro-crisis/`): presets by [Retro Crisis](https://github.com/RetroCrisis/Retro-Crisis-GDV-NTSC) (2026.09.27) GPL-3.0, their paths changed, drawing with guest(r) and Dr. Venom's NTSC CRT Guest, GPL-2.0-or-later, whose three NTSC passes say only that they are based on Themaister's NTSC shader | The shader presets |
| [Cathode](https://github.com/jeff-strutb/nativeshvc), nativeshvc 6.43.1 (commit `4bd8899`) | **AGPL-3.0**. Copyright (C) 2026 Jeffrey Wilbur. Its license and notice are beside it (`LICENSE`, `NOTICE`) and go with every build | The Shader's Cathode: `cps3recomp/shaders/cathode/`, its CRT made into a slang preset (`cathode.slangp` says what changed). Shader files read as the game runs, not compiled into any program; the GPL-3.0's section 13 allows the two together |

The release archives carry these licence texts in `licenses/`, and `SOURCE.txt` points to this version's source.

## What is not included

Nothing from any game or board is in this repository: no ROM or part of one, no key, no graphics, sound or text,
nothing made from a game's ROMs. Code translated from a game is made on the machine of someone who has its ROM set,
and is never part of this repository; a release's program does hold it, and whether a release is given to others is
the owner's decision.

### Korean fonts

The launcher uses [Gowun Dodum](https://github.com/yangheeryu/Gowun-Dodum), copyright 2021 The Gowun Dodum Project Authors.
The in-game menu uses the Hangul syllables from [Galmuri7](https://github.com/quiple/galmuri), copyright 2019–2025 Lee Minseo.
Both fonts use the SIL Open Font License 1.1. See `cps3recomp/recomp-common/launcher/GowunDodum-OFL.txt` and `cps3recomp/recomp-common/Galmuri-OFL.txt`.
