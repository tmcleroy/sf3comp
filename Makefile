# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of sf3comp.
# The everyday commands, the same in every recomp port (cps2recomp's, spelunkomp's, neogecomp's), over
# the scripts in cps3recomp/tools/ and tools/ (docs/BUILDING.md). A game's program is built with its translated code
# when work/<id>/gen holds it (make translate: made from your own ROM set), and without it otherwise: then it runs the
# game in the SH-2 interpreter.
#
#   make [GAME=<id>]          one game's program and its headless runner, build/<id>/<id> (sfiii3 unless named)
#   make games                every game's program, all built in one folder (build/games), each in build/<id>/
#   make launcher             the collection's launcher alone, beside the programs already built in build/collection
#   make collection           every game and the launcher together in build/collection (cps3recomp/tools/collection.sh)
#   make app                  the macOS app with every game (cps3recomp/tools/make_app.sh --collection)
#   make translate GAME=<id>  the game's code translated from its set into work/<id>/gen (cps3recomp/tools/translate.sh;
#                             FRAMES=0: no recording run, the committed block list as it is)
#   make check GAME=<id>      the translated code against the interpreter (cps3recomp/tools/check.sh); without GAME:
#                             audit, check-common and smoke, what CI checks, no game needed
#   make check-online GAME=<id>   online play between two copies on this machine (cps3recomp/tools/check_online.sh)
#   make check-rewind GAME=<id>   rewind and the practice point change nothing (cps3recomp/tools/check_rewind.sh)
#   make check-dummy [GAME=<id>]  the training dummy: what it records comes back the same, frame by frame
#                             (tools/check_dummy.py; without GAME every game built in build/<id>/)
#   make check-common         the copy of recomp-common is as recomp-common gave it (sync-common.sh --check)
#   make check-catalog        every game's catalog entry (games/<id>/game.toml) as recomp-common's checker wants it
#   make audit                nothing from a game, no keys, no personal paths, the license lines (tools/audit.sh)
#   make smoke                every program and the launcher built with no game, and started (tools/ci_smoke.sh)
# ROM: the game's set (ROMS/<its rom_set>.zip unless given; ROMS: ../cps3-roms unless given).
# (make check with GAME= given checks that game; without, the checks that need no game)
GAME_GIVEN := $(filter command line environment,$(origin GAME))
GAME ?= sfiii3
BUILD_TYPE ?= Release
CMAKE_FLAGS ?=
ROMS ?= ../cps3-roms
ROM ?= $(ROMS)/$(shell python3 cps3recomp/tools/gamecfg.py rom_set $(GAME)).zip
FRAMES ?= 0
GAMES := $(shell python3 cps3recomp/tools/gamecfg.py --games)

# ccache, where there is one (NO_CCACHE=1: not): one cache for every tree of this repository, on this machine and on
# the fleet worker alike (~/.cache/sf3comp/ccache/dev; the releases' are beside it, one a system: tools/release/lib.sh),
# so a build after a change compiles only what the change touched, even in a new worktree. (cps2recomp's layout)
CCACHE_ARGS := $(if $(NO_CCACHE),,$(if $(shell command -v ccache 2>/dev/null),-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache))
ifneq ($(CCACHE_ARGS),)
export CCACHE_DIR ?= $(HOME)/.cache/sf3comp/ccache/dev
export CCACHE_BASEDIR ?= $(CURDIR)
export CCACHE_MAXSIZE ?= 4G
else
CCACHE_ARGS := -UCMAKE_C_COMPILER_LAUNCHER -UCMAKE_CXX_COMPILER_LAUNCHER
endif

.PHONY: all game games launcher collection app translate check check-online check-rewind check-dummy check-dummy-self check-common check-catalog audit smoke

all: game

game:
	cmake -S . -B build/$(GAME) -G Ninja -DGAME=$(GAME) -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) $(CCACHE_ARGS) $(CMAKE_FLAGS)
	ninja -C build/$(GAME) $(GAME) $(GAME)-headless

games:
	cmake -S . -B build/games -G Ninja -DGAME=$(GAME) -DGAMES="$(GAMES)" -DGAMES_OUT=$(CURDIR)/build -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) $(CCACHE_ARGS) $(CMAKE_FLAGS)
	ninja -C build/games $(GAMES)

launcher:
	SKIP_GAMES=1 sh cps3recomp/tools/collection.sh $(CCACHE_ARGS) $(CMAKE_FLAGS)

collection:
	sh cps3recomp/tools/collection.sh $(CCACHE_ARGS) $(CMAKE_FLAGS)

app: collection
	sh cps3recomp/tools/make_app.sh --collection

translate:
	GAME=$(GAME) bash cps3recomp/tools/translate.sh $(ROM) $(FRAMES)

ifneq ($(GAME_GIVEN),)
check: game
	GAME=$(GAME) bash cps3recomp/tools/check.sh $(ROM)
else
check: audit check-common check-catalog check-dummy-self smoke
endif

check-online: game
	GAME=$(GAME) ROM=$(ROM) bash cps3recomp/tools/check_online.sh

check-rewind: game
	GAME=$(GAME) bash cps3recomp/tools/check_rewind.sh $(ROM)

ifneq ($(GAME_GIVEN),)
check-dummy: game
	@python3 tools/check_dummy.py $(GAME) --rom "$(ROM)" --program build/$(GAME)/$(GAME)
else
check-dummy:
	@python3 tools/check_dummy.py --roms "$(ROMS)"
endif

# (what judges it, on made-up frames)
check-dummy-self:
	@python3 tools/check_dummy.py --self-test

check-common:
	@bash cps3recomp/tools/sync-common.sh --check

check-catalog:
	@python3 cps3recomp/recomp-common/launcher/catalog/check_manifest.py --require .

audit:
	@tools/audit.sh

smoke:
	@tools/ci_smoke.sh
