#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2005-2026 Fosters
"""Fail if any Pac-Man ROMs are about to be distributed.

Usage: check-no-roms.py <file, archive or directory>...
       check-no-roms.py --git        every file ever committed

Files are recognised by content, using the CRCs in src/rom.c, so renaming them
or putting them inside other archives makes no difference. Nothing except
rom.txt is allowed in a roms directory either.
"""
import io
import os
import re
import subprocess
import sys
import tarfile
import zipfile
import zlib

SOURCE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "rom.c")


def known_crcs():
    with open(SOURCE, encoding="utf-8", errors="replace") as f:
        crcs = {int(c, 16) for c in re.findall(r"rom_load\s*\([^;]*0x([0-9a-fA-F]{8})\s*\)", f.read())}
    if len(crcs) < 16:
        sys.exit("error: could not read the ROM CRCs from src/rom.c")
    return crcs


CRCS = known_crcs()
problems = []
checked = 0


def open_zip(name, data):
    if not zipfile.is_zipfile(io.BytesIO(data)):
        return None
    try:
        return zipfile.ZipFile(io.BytesIO(data))
    except zipfile.BadZipFile:
        # Older versions of Python take any file with a ZIP's end marker in it for
        # one, such as our own program, which looks for that marker
        if data.startswith(b"PK"):
            problems.append(f"{name}: is a damaged ZIP file, so can't be checked")
        return None


def check(name, data):
    global checked
    checked += 1
    if zlib.crc32(data) in CRCS:
        problems.append(f"{name}: is a ROM")
    parts = re.split(r"[/\\:]+", name.lower())
    if "roms" in parts[:-1] and parts[-1] not in ("rom.txt", ""):
        problems.append(f"{name}: only rom.txt belongs in roms/")
    archive = open_zip(name, data)
    if archive:
        with archive as z:
            for info in z.infolist():
                if info.is_dir():
                    continue
                if info.CRC in CRCS:
                    problems.append(f"{name}:{info.filename}: is a ROM")
                check(f"{name}:{info.filename}", z.read(info))
        return
    try:
        with tarfile.open(fileobj=io.BytesIO(data)) as t:
            for member in t:
                if member.isfile():
                    check(f"{name}:{member.name}", t.extractfile(member).read())
    except tarfile.TarError:
        pass


def check_path(path):
    if os.path.isdir(path):
        for folder, _, files in os.walk(path):
            for f in files:
                check_path(os.path.join(folder, f))
    else:
        with open(path, "rb") as f:
            check(path, f.read())


def check_git():
    listing = subprocess.run(["git", "rev-list", "--objects", "--all"],
                             check=True, capture_output=True, text=True).stdout
    for line in listing.splitlines():
        sha, _, path = line.partition(" ")
        if not path:
            continue
        kind = subprocess.run(["git", "cat-file", "-t", sha], check=True, capture_output=True, text=True).stdout
        if kind.strip() == "blob":
            check(path, subprocess.run(["git", "cat-file", "blob", sha], check=True, capture_output=True).stdout)


if len(sys.argv) < 2:
    sys.exit(__doc__)
for arg in sys.argv[1:]:
    if arg == "--git":
        check_git()
    elif os.path.exists(arg):
        check_path(arg)
    else:
        sys.exit(f"error: {arg} does not exist")

if problems:
    print("ROMs must not be distributed:", *sorted(set(problems)), sep="\n  ")
    sys.exit(1)
if checked == 0:
    sys.exit("error: nothing was checked")
print(f"No ROMs found ({checked} files checked)")
