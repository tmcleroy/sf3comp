// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of recomp-common: https://github.com/tmcleroy/recomp-common
#pragma once
// Covers: a tall picture (2:3) for each game's tile in the Library, with Filter & Sort > Pictures > Cover
// ([games] pictures=cover). None is shipped: a cover is the player's own PNG, put in the covers folder and named after
// the game's id ("vsav.png", and more to choose from as "vsav-2.png"), or one the launcher downloads for the player from where the port says
// (Collection::covers_url, a game's CollectionGame::cover_name: a collection of the games' flyers, say), kept in that
// folder's downloaded/. Their own comes first. A game with neither shows its other picture, whole.

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace launcher {

// The folder covers are kept in, in the player's folder (a collection's: its own)
std::filesystem::path covers_folder(const std::filesystem::path& player_folder);
// Where a cover downloaded for a game is kept: its first ("sf2.png"), and the others there are to choose from ("sf2-2.png")
std::filesystem::path downloaded_cover(const std::filesystem::path& covers, const std::string& id, int choice = 0);
// Where a cover of the player's own is: covers/<id>.png, and more of them <id>-2.png to <id>-9.png (kMostOwnCovers)
constexpr int kMostOwnCovers = 9;
std::filesystem::path own_cover(const std::filesystem::path& covers, const std::string& id, int choice = 0);
// Every cover of a game that is there, in the order its pane goes through them: the player's own, then the downloaded ones
// of the `count` it has at the place
std::vector<std::filesystem::path> covers_there(const std::filesystem::path& covers, const std::string& id, int count);
// Which of those (covers_there) is shown, for what launcher.ini's [covers] <id> says: a downloaded one's number, from 1, which
// gives way to the player's own; or the file chosen while there are own ones ("sf2-2.png", "downloaded/sf2.png"). Else the first.
size_t chosen_cover(const std::vector<std::filesystem::path>& there, const std::filesystem::path& covers, const std::string& id,
                    const std::string& choice);
// What launcher.ini is to say for the one at `at` to be shown
std::string cover_choice(const std::vector<std::filesystem::path>& there, const std::filesystem::path& covers, const std::string& id, size_t at);
// Every cover of a game there is, the one shown first and then the others, round (what the game itself is told of:
// src/game_covers.h); none: it has none
std::vector<std::filesystem::path> game_covers(const std::filesystem::path& covers, const std::string& id, const std::string& choice, int count);
// A game's covers' names at the place (CollectionGame::cover_name), several apart by "||", the first the one shown first
std::vector<std::string> cover_names(const std::string& list);
// A cover's address: the place's, and the game's file name there with ".png", as a URL takes it ("Final%20Fight%20(World).png");
// or, for a name that is a whole address (https://…/Named_Boxarts/Dolphin Blue), that one, its file's name encoded the same way
// (a game whose cover is in another thumbnail repository than the rest of its collection's), a .jpg or .jpeg kept as it is
std::string cover_url(const std::string& place, const std::string& name);
// A name as a URL's path takes it
std::string url_encoded(const std::string& text);

// What downloading a game's cover came to
enum class Downloaded { Got, NotFound, Failed };
// A JPEG made the PNG `to` (jpeg_to_png.h), false with the error when it could not be
using JpegToPng = std::function<bool(const std::filesystem::path& from, const std::filesystem::path& to, std::string& error)>;
// Downloads a cover from `url` as the PNG `to` (blocks: for another thread): a PNG kept as it is, a JPEG (some are, even
// named .png) made one by `to_png`. `error` says why, when it is not Got: NotFound for that cover alone (not there, not
// a PNG or JPEG, or a JPEG with no `to_png`), Failed when no answer came.
Downloaded download_cover(const std::string& url, const std::filesystem::path& to, std::string& error, const JpegToPng& to_png = nullptr);

}  // namespace launcher
