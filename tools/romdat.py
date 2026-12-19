#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of sf3comp.
#
# Writes dat/sf3comp.dat: a ROM manager's list (Logiqx XML, as clrmamepro and ROMVault read it) of every ROM set the
# games play and of each file in it the port reads, with its size, CRC32 and SHA-1. games/<id>/game.cfg gives each set
# (rom_set, rom_parent) and the names and CRCs of its files (bios, simm1 to simm6: the cartridge's program ROM and the
# SIMMs' flash chips, the "NO CD" sets; the port reads no CD image, so there is no disk entry). The sizes and SHA-1s
# come from the list as it is (a file it has already), else from MAME's own list (`mame -listxml`), else from the files
# themselves in a folder of ROM sets (4rd Strike is not in MAME). A clone names its parent (cloneof, romof), and a file
# it shares with the parent names the parent's file (merge), as MAME's list does; but a NO CD set shares no file with its
# CD parent, so it is a set of its own here, and the parent is left out (it would be a set of no files).
#   tools/romdat.py [--roms FOLDER]             write dat/sf3comp.dat (FOLDER: where 4rd Strike's set is, ../cps3-roms)
#   tools/romdat.py --out PATH [--version VER]  write the dat for VER (default: VERSION) to PATH, needing no MAME or ROMs
#   tools/romdat.py --check                     only say whether it is as the games list their sets, needing no MAME and no set (CI)
import glob
import hashlib
import os
import re
import subprocess
import sys
import xml.etree.ElementTree as ET
import zipfile
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
sys.path.insert(0, os.path.join(ROOT, "cps3recomp", "tools"))
import gamecfg  # noqa: E402

OUT = os.path.join(ROOT, "dat", "sf3comp.dat")
HOME = "https://github.com/tmcleroy/sf3comp"


def files(text):
    """game.cfg's "name:crc name:crc ..." as (name, crc) pairs"""
    out = []
    for word in text.split():
        name, _, crc = word.partition(":")
        out.append((name, crc.lower().zfill(8)))
    return out


def sets():
    """Every set the games play: name -> {description, parent, author, files: [(name, crc)]}"""
    found = {}
    for path in sorted(glob.glob(os.path.join(ROOT, "games", "*", "game.cfg"))):
        cfg = gamecfg.load(os.path.basename(os.path.dirname(path)))
        listed = files(" ".join(cfg.get(key, "") for key in ("bios", "simm1", "simm2", "simm3", "simm4", "simm5", "simm6")))
        one = found.setdefault(cfg["rom_set"], {"description": cfg.get("rom_name", cfg.get("name", "")),
                                                "parent": cfg.get("rom_parent", ""), "author": "", "files": []})
        for name, crc in listed:
            if any(f[0] == name and f[1] != crc for f in one["files"]):
                sys.exit("romdat.py: set %s has two files %s with different CRCs" % (cfg["rom_set"], name))
            if (name, crc) not in one["files"]:
                one["files"].append((name, crc))
    return found


def mame(names):
    """MAME's list of these sets (and their parents): name -> {cloneof, description, year, manufacturer, roms: {crc: attrs}}"""
    out = {}
    try:
        # (only the names MAME has: it stops at one it does not)
        have = {line.split()[0] for line in subprocess.run(["mame", "-listfull"], capture_output=True, text=True).stdout.splitlines()[1:]
                if line.strip()}
        names = sorted(name for name in names if name in have)
        text = subprocess.run(["mame", "-listxml"] + names, capture_output=True, text=True).stdout if names else ""
    except OSError:
        return out
    if "<machine" not in text:
        return out
    for machine in ET.fromstring(text).iter("machine"):
        if machine.get("isdevice") == "yes":
            continue
        out[machine.get("name")] = {
            "cloneof": machine.get("cloneof", ""),
            "description": machine.findtext("description", ""),
            "year": machine.findtext("year", ""),
            "manufacturer": machine.findtext("manufacturer", ""),
            "roms": [dict(rom.attrib) for rom in machine.iter("rom") if rom.get("crc")],
        }
    return out


def scan(folder, wanted):
    """The size and SHA-1 of each file with a CRC wanted, from the zips and folders of ROM sets under the folder"""
    out = {}

    def take(data):
        crc = "%08x" % zlib.crc32(data)
        if crc in wanted and crc not in out:
            out[crc] = (str(len(data)), hashlib.sha1(data).hexdigest())

    for top, dirs, names in os.walk(folder):
        dirs[:] = [d for d in dirs if not d.startswith(".")]
        for name in names:
            path = os.path.join(top, name)
            if name.endswith(".zip"):
                try:
                    with zipfile.ZipFile(path) as z:
                        for info in z.infolist():
                            if "%08x" % info.CRC in wanted and "%08x" % info.CRC not in out:
                                take(z.read(info))
                except (zipfile.BadZipFile, OSError):
                    pass
            elif os.path.getsize(path) <= 64 << 20 and not name.endswith((".7z", ".chd", ".txt", ".md")):
                with open(path, "rb") as f:
                    take(f.read())
    return out


def known():
    """The list as it is, as mame() gives MAME's: what a set has already (its parent, description, year and maker, and its
    files' sizes and SHA-1s), for the sets MAME is not asked of"""
    out = {}
    if os.path.exists(OUT):
        for game in ET.parse(OUT).getroot().iter("game"):
            out[game.get("name")] = {
                "cloneof": game.get("cloneof", ""),
                "description": game.findtext("description", ""),
                "year": game.findtext("year", ""),
                "manufacturer": game.findtext("manufacturer", ""),
                "roms": [dict(rom.attrib) for rom in game.iter("rom")],
            }
    return out


def esc(text):
    return text.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace('"', "&quot;")


def default_version():
    with open(os.path.join(ROOT, "VERSION"), encoding="utf-8") as f:
        return f.read().strip()


def build(check, roms, version):
    found = sets()
    listed = {} if check else mame(set(found) | {s["parent"] for s in found.values() if s["parent"]})
    # (and the parents MAME names that game.cfg does not)
    more = {m["cloneof"] for m in listed.values() if m["cloneof"] and m["cloneof"] not in listed}
    if more:
        listed.update(mame(more))
    # (the sets MAME did not give, as the list has them from before)
    for name, machine in known().items():
        listed.setdefault(name, machine)
    hashes = {}
    # (the parents the list names that the games do not play: their files that the clones share, as MAME has them)
    parents = {}
    for name, one in found.items():
        parent = listed.get(name, {}).get("cloneof") or one["parent"]
        if parent == name:
            parent = ""
        one["parent"] = parent
        if parent and parent not in found:
            parents.setdefault(parent, [])
    for name, one in found.items():
        for attrs in listed.get(name, {}).get("roms", []):
            hashes.setdefault(attrs["crc"], (attrs.get("size"), attrs.get("sha1")))
    for parent in parents:
        machine = listed.get(parent)
        clones = [one for one in found.values() if one["parent"] == parent]
        if not machine:
            # (a parent the list left out before, as its clones share none of its files: their entries name no parent)
            if all(name in listed and not listed[name]["cloneof"] for name, one in found.items() if one["parent"] == parent):
                for one in clones:
                    one["parent"] = ""
                continue
            sys.exit("romdat.py: %s, a parent set, is not in MAME's list or the list as it is: run with MAME" % parent)
        shared = {crc for one in clones for _, crc in one["files"]}
        files = [(attrs["name"], attrs["crc"]) for attrs in machine["roms"] if attrs["crc"] in shared]
        if not files:
            # (a NO CD set shares no file with its CD parent: it is a set of its own, the parent left out, so a ROM manager
            # keeps it in its own zip, as the port reads it, and lists no empty set)
            for one in clones:
                one["parent"] = ""
            continue
        found[parent] = {"description": machine["description"], "parent": "", "author": "", "files": files}
        for attrs in machine["roms"]:
            hashes.setdefault(attrs["crc"], (attrs.get("size"), attrs.get("sha1")))
    # (a file is named as MAME names it in that set, where game.cfg's name is another: the port finds a file by its CRC,
    # and a ROM manager should not rename a set's files that MAME reads)
    # (several files of a set may have one CRC: a name of the CRC's not taken already)
    for name, one in found.items():
        named = {}
        for attrs in listed.get(name, {}).get("roms", []):
            named.setdefault(attrs["crc"], []).append(attrs["name"])
        cfg_names = {file for file, _ in one["files"]}
        taken, files_ = set(), []
        for file, crc in one["files"]:
            if file not in named.get(crc, [file]):
                file = next((other for other in named[crc] if other not in taken and other not in cfg_names), file)
            taken.add(file)
            files_.append((file, crc))
        one["files"] = files_
    missing = {crc for one in found.values() for _, crc in one["files"] if crc not in hashes}
    if missing and not check:
        for crc, value in scan(roms, missing).items():
            hashes[crc] = value
        missing -= set(hashes)
    if missing:
        sets_ = sorted({name for name, one in found.items() for _, crc in one["files"] if crc in missing})
        sys.exit("romdat.py: no size or SHA-1 for %d files (sets %s): run tools/romdat.py with MAME, and 4rd Strike's set in "
                 "--roms FOLDER" % (len(missing), ", ".join(sets_)))

    lines = ['<?xml version="1.0" encoding="UTF-8"?>',
             '<!DOCTYPE datafile PUBLIC "-//Logiqx//DTD ROM Management Datafile//EN" "http://www.logiqx.com/Dats/datafile.dtd">',
             "<!-- Made by tools/romdat.py from games/*/game.cfg: change that, not this. -->",
             "<datafile>", "\t<header>", "\t\t<name>sf3comp</name>",
             "\t\t<description>sf3comp: the ROM sets its games play, and the files it reads of each</description>",
             "\t\t<version>%s</version>" % esc(version),
             "\t\t<author>tmcleroy</author>",
             "\t\t<homepage>%s</homepage>" % HOME, "\t\t<url>%s</url>" % HOME, "\t</header>"]
    for name in sorted(found):
        one = found[name]
        machine = listed.get(name, {})
        parent = one["parent"]
        head = '\t<game name="%s"' % esc(name)
        if parent:
            head += ' cloneof="%s" romof="%s"' % (esc(parent), esc(parent))
        lines.append(head + ">")
        lines.append("\t\t<description>%s</description>" % esc(machine.get("description") or one["description"]))
        year = machine.get("year", "")
        maker = machine.get("manufacturer") or one["author"]
        if year:
            lines.append("\t\t<year>%s</year>" % esc(year))
        if maker:
            lines.append("\t\t<manufacturer>%s</manufacturer>" % esc(maker))
        # (a file the parent has too, by its CRC: named as the parent's is, merge)
        theirs = found.get(parent, {}).get("files", []) if parent else []
        for file, crc in one["files"]:
            size, sha1 = hashes[crc]
            rom = '\t\t<rom name="%s"' % esc(file)
            same = [f for f, c in theirs if c == crc]
            if same:
                rom += ' merge="%s"' % esc(file if file in same else same[0])
            lines.append(rom + ' size="%s" crc="%s" sha1="%s"/>' % (size, crc, sha1))
        lines.append("\t</game>")
    lines.append("</datafile>")
    return "\n".join(lines) + "\n", len(found)


def main():
    args = sys.argv[1:]
    check = "--check" in args
    roms = os.path.join(ROOT, "..", "cps3-roms")
    if "--roms" in args:
        roms = args[args.index("--roms") + 1]
    out = args[args.index("--out") + 1] if "--out" in args else None
    version = args[args.index("--version") + 1] if "--version" in args else default_version()
    text, count = build(check or bool(out), roms, version)
    if out:
        parent = os.path.dirname(os.path.abspath(out))
        if parent:
            os.makedirs(parent, exist_ok=True)
        with open(out, "w", encoding="utf-8") as f:
            f.write(text)
        return
    if check:
        try:
            with open(OUT, encoding="utf-8") as f:
                same = f.read() == text
        except OSError:
            same = False
        if not same:
            sys.exit("romdat.py: dat/sf3comp.dat is not as the games list their sets: run tools/romdat.py")
        print("romdat.py: dat/sf3comp.dat is as the games list their sets")
        return
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", encoding="utf-8") as f:
        f.write(text)
    print("romdat.py: wrote dat/sf3comp.dat, %d sets" % count)


main()
