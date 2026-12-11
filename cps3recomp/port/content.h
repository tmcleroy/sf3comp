// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps3recomp (sf3comp); from satrecomp
//
// Android: a folder the player chose with the system's picker (the launcher's Choose… for the custom soundtrack) is
// a tree of content:// documents, not a path. The game's activity (android/, GameActivity.java, TreeFiles.java) lists
// it and hands out a descriptor for a document, which is read here. Elsewhere there are no such folders (IsUri is
// false for every path and the rest finds nothing).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace port::content {

// A tree or document of the system's (content://...), not a path
inline bool IsUri(const std::string &text) {
    return text.rfind("content://", 0) == 0;
}

struct Entry {
    int level;        // 0 in the tree itself, 1 in a folder of it, ...
    std::string name; // as the player sees it ("14.ogg")
    bool directory;
    std::string uri;  // the document's
};

// The tree's files and folders down to `depth` folders (the tree's own: 0), a folder's contents after it
std::vector<Entry> List(const std::string &tree, int depth);
// A document's bytes, all of them (empty: it cannot be read)
std::vector<uint8_t> Read(const std::string &document);
// A descriptor to read the document from, the caller's to close (-1: it cannot be opened). Read from it as it is:
// its path ("/proc/self/fd/<n>") opened again goes back through the storage's own checks, which refuse the app
int OpenDescriptor(const std::string &document);

} // namespace port::content
