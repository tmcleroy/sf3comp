// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp).
//
// The Run-ahead row's settings, kept by name since Auto came right after Off (port/auto_ahead.h): a file from before
// (run_ahead = 0 to 2) reads as it meant, every choice written and read back is itself, an older build (which knows only
// the numbers) reads each as it meant and Auto as Off, and --features' name=N and name=id give the choice the old number
// and the id meant. No game data. Run by tools/ci_smoke.sh.
#include "../port/auto_ahead.h"
#include "../recomp-common/settings.h"
#include "../runtime/game.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

int failed = 0;

void Expect(bool ok, const std::string &what) {
    printf("%s: %s\n", ok ? "ok" : "FAIL", what.c_str());
    failed += !ok;
}

std::filesystem::path TempFile() {
    return std::filesystem::temp_directory_path() / "cps3recomp-run-ahead-settings-test.ini";
}

// (a settings file with these lines under [features], read again)
recomp::Ini File(const std::string &lines) {
    std::ofstream(TempFile()) << "[features]\n" << lines;
    recomp::Ini ini(TempFile());
    ini.load();
    return ini;
}

} // namespace

int main() {
    // (the row as the port makes it, in the list the launcher and the menu read)
    cps3recomp::Feature feature{"run_ahead", "Game", "Run-ahead", "", 0, port::kRunAheadChoices, port::kRunAheadIds, port::kRunAheadNumbered};
    recomp::FeatureInfo row{feature.name, feature.category, feature.title, feature.description, feature.flags, {}};
    row.choices.assign(feature.choices.begin(), feature.choices.end());
    row.ids.assign(feature.ids.begin(), feature.ids.end());
    row.numbered.assign(feature.numbered.begin(), feature.numbered.end());
    const std::vector<recomp::FeatureInfo> all = {row};
    const size_t at = 0;
    Expect(row.choices.size() == 5 && row.choices[1] == "Auto", "Off, Auto, 1, 2 and 3 frames: Auto right after Off");
    // (an older build: the same row with no ids, by number, with the choices it had)
    recomp::FeatureInfo older = row;
    older.ids.clear();
    older.numbered.clear();
    older.choices = {"Off", "1 frame", "2 frames"};
    const std::vector<recomp::FeatureInfo> olderAll = {older};

    // A file from before the ids: its numbers mean the frames they meant
    for (int number = 0; number <= 2; number++) {
        recomp::Ini ini = File("preset = custom\nrun_ahead = " + std::to_string(number) + "\n");
        const int choice = recomp::FeatureValues(ini, all)[at];
        Expect(choice != port::kRunAheadAuto && port::RunAheadFrames(choice) == number,
               "an old run_ahead = " + std::to_string(number) + " reads as " + std::to_string(number) + " frames");
    }
    // Each choice written (as the menu and the launcher write it) and read back: itself, here and in an older build
    for (int choice = 0; choice < static_cast<int>(row.choices.size()); choice++) {
        recomp::Ini ini = File("preset = custom\n");
        recomp::SetFeature(ini, all, at, choice);
        ini.save();
        recomp::Ini again(TempFile());
        again.load();
        Expect(recomp::FeatureValues(again, all)[at] == choice, "\"" + row.choices[choice] + "\" written and read back");
        const int frames = choice == port::kRunAheadAuto ? 0 : port::RunAheadFrames(choice);
        const int olderWants = frames <= 2 ? frames : 0; // (an older build has no 3 frames)
        Expect(recomp::FeatureValues(again, olderAll)[0] == olderWants,
               "\"" + row.choices[choice] + "\" read by an older build as " + std::to_string(olderWants) + " frames (run_ahead = \"" +
                   again.get("features", "run_ahead") + "\", run_ahead_id = " + again.get("features", "run_ahead_id") + ")");
    }
    // --features name=N and name=id (runtime/game.cpp: an id first, else the number as a choice's place)
    auto forced = [&](const std::string &text) { return cps3recomp::ChoiceOfText(feature.ids, text); };
    Expect(forced("0") == 0 && forced("1") == 2 && forced("2") == 3 && forced("3") == 4 && forced("auto") == port::kRunAheadAuto &&
               forced("off") == 0,
           "--features run_ahead=0, 1, 2, 3, auto and off: Off, 1 frame, 2 frames, 3 frames, Auto, Off");
    std::filesystem::remove(TempFile());
    printf(failed ? "check-run-ahead-settings: %d FAILED\n" : "check-run-ahead-settings: all ok\n", failed);
    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
