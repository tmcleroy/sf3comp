// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of recomp-common: https://github.com/tmcleroy/recomp-common
#pragma once
// A second place for a collection's programs, looked in for one that isn't beside the launcher: for a port that installs games
// one at a time and can't add them to its own folder (a Mac app's signature lists every program in it). The port sets it
// before the App is made; empty, as it is unless set: only the launcher's own folder.

#include <filesystem>

namespace launcher {

inline std::filesystem::path& more_programs() {
    static std::filesystem::path folder;
    return folder;
}

}  // namespace launcher
