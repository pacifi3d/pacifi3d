#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2005-2026 Fosters
"""Lay out our C code as described in .clang-format.

Usage: format.py           change the files
       format.py --check   only say which need changing, and fail if any do

Code from elsewhere is left alone, see .clang-format-ignore. Versions of
clang-format differ a little, so everyone has to use the same one.
"""

import pathlib
import re
import shutil
import subprocess
import sys

VERSION = "23"      # and in .github/workflows/build.yml

ROOT = pathlib.Path(__file__).resolve().parent.parent


def main():
    if sys.argv[1:] not in ([], ["--check"]):
        sys.exit(__doc__)
    if not shutil.which("clang-format"):
        sys.exit(f"clang-format {VERSION} is needed. On Fedora it is in clang-tools-extra, "
                 "or use: pipx install clang-format")
    found = subprocess.run(["clang-format", "--version"], stdout=subprocess.PIPE, text=True, check=True).stdout
    if re.search(r"version (\d+)", found).group(1) != VERSION:
        sys.exit(f"clang-format {VERSION} is needed, but this is {found.strip()}")

    # new files too, but not ignored ones
    listed = subprocess.run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard", "*.c", "*.h"],
                            cwd=ROOT, stdout=subprocess.PIPE, text=True, check=True).stdout
    files = [name for name in listed.split("\0") if name and (ROOT / name).exists()]
    if not files:
        sys.exit("No files were found")

    options = ["--dry-run", "-Werror"] if sys.argv[1:] else ["-i"]
    result = subprocess.run(["clang-format", "--style=file", *options, *files], cwd=ROOT)
    if result.returncode and sys.argv[1:]:
        sys.exit("\nRun tools/format.py to put this right")
    sys.exit(result.returncode)


if __name__ == "__main__":
    main()
