#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2005-2026 Fosters
"""Tests for Pacifi3D, which play the game without a window or a player.

Needs Linux, and your own ROMs in roms/ for everything except "zip". Build with:

  cmake -B build-test -DPACIFI3D_TESTS=ON
  cmake --build build-test
"""

import argparse
import concurrent.futures
import os
import pathlib
import random
import re
import struct
import subprocess
import sys
import tempfile
import zlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
VIEWS = ["classic", "third", "first", "chase"]
STYLES = ["shaded", "shiny", "night", "neon", "flat"]
SCENE_LEVELS = {1: 2, 2: 5, 3: 9}       # the level after each cutscene
TIMEOUT = 110

# two coins, 5 lives and no extra life, as it was up to 0.4.1
OLD_SWITCHES = {"coins": "2", "lives": "5", "bonus": "none"}


class Failed(Exception):
    pass


def rom_sets():
    sets = sorted({p.stem for p in (ROOT / "roms").iterdir() if p.is_dir() or p.suffix == ".zip"})
    if not sets:
        sys.exit("There are no ROMs in roms/, which this test needs")
    # the usual ones first, as some tests only use one
    return sorted(sets, key=lambda name: ("puckman", "pacman", name).index(name))


def play(build, test, *arguments, settings=None, pictures=None, at=(), view=None, level=None, size="800x600"):
    """Run the game, and return what the driver found out and the pictures."""
    with tempfile.TemporaryDirectory(prefix="pacifi3d-") as home:
        folder = pathlib.Path(home, "Pacifi3D")
        folder.mkdir()
        lines = "".join(f"{name}={value}\n" for name, value in (settings or {}).items())
        (folder / "settings.txt").write_text(lines)
        env = dict(os.environ, XDG_DATA_HOME=home, TEST=test, TEST_SIZE=size,
                   SDL_VIDEODRIVER="offscreen", SDL_AUDIODRIVER="dummy",
                   LIBGL_ALWAYS_SOFTWARE="1", GALLIUM_DRIVER="llvmpipe", LP_NUM_THREADS="2",
                   LD_PRELOAD=str(ARGS.driver),
                   # the memory checker minds the driver being first, and the
                   # leaks of graphics drivers
                   ASAN_OPTIONS="verify_asan_link_order=0:detect_leaks=0",
                   UBSAN_OPTIONS="print_stacktrace=1")
        if view is not None:
            env["TEST_VIEW"] = str(VIEWS.index(view))
        if level is not None:
            env["TEST_LEVEL"] = str(level)
        if at:
            env["TEST_AT"] = ",".join(map(str, at))
            env["TEST_PICTURES"] = str(pathlib.Path(home, "pictures"))
        try:
            done = subprocess.run([build, *map(str, arguments)], cwd=ROOT, env=env, timeout=TIMEOUT,
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, errors="replace", text=True)
        except subprocess.TimeoutExpired:
            raise Failed(f"took more than {TIMEOUT} seconds")
        found = dict(re.findall(r"^TEST (\w+)=(.*)$", done.stdout, re.M))
        trouble = re.search(r"^.*(ERROR: AddressSanitizer|runtime error:).*$", done.stdout, re.M)
        if trouble or done.returncode != 0 or "gl_errors" not in found:
            reason = trouble.group(0) if trouble else f"exit code {done.returncode}"
            log = ROOT / "build-test" / "failed.txt"
            log.parent.mkdir(exist_ok=True)
            log.write_text(done.stdout)
            raise Failed(f"{reason} (see {log.relative_to(ROOT)})")
        if found["gl_errors"] != "0":
            raise Failed(f"{found['gl_errors']} OpenGL errors")
        if "gave_up" in found:
            raise Failed(f"nothing happened, {found['gave_up']}")
        return found, read_pictures(env["TEST_PICTURES"]) if at else {}


def read_pictures(path):
    data = pathlib.Path(path).read_bytes()
    pictures, start = {}, 0
    while start < len(data):
        frame, w, h = struct.unpack_from("3i", data, start)
        start += 12
        pictures[frame] = (w, h, data[start:start + w * h * 4])
        start += w * h * 4
    return pictures


def save_png(path, picture, halve=False):
    """OpenGL's rows are from the bottom. Halving smooths the edges."""
    w, h, pixels = picture
    stride, rows = w * 4, bytearray()
    for y in range(h - 1, 0 if halve else -1, -2 if halve else -1):
        a = pixels[y * stride:(y + 1) * stride]
        b = pixels[(y - 1) * stride:y * stride]
        row = bytearray((w // 2 if halve else w) * 3)
        for c in range(3):
            if halve:
                row[c::3] = bytes((i + j + k + l + 2) >> 2 for i, j, k, l in
                                  zip(a[c::8], a[c + 4::8], b[c::8], b[c + 4::8]))
            else:
                row[c::3] = a[c::4]
        rows += b"\0" + row
    if halve:
        w, h = w // 2, h // 2

    def chunk(name, body):
        return struct.pack(">I", len(body)) + name + body + struct.pack(">I", zlib.crc32(name + body))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b""))


def run_all(jobs):
    """Run (name, function) pairs a few at a time. Returns how many failed."""
    failed = 0
    with concurrent.futures.ThreadPoolExecutor(ARGS.jobs) as pool:
        waiting = {pool.submit(job): name for name, job in jobs}
        for done in concurrent.futures.as_completed(waiting):
            try:
                print(f"ok      {waiting[done]}{done.result() or ''}", flush=True)
            except Failed as problem:
                failed += 1
                print(f"FAILED  {waiting[done]}: {problem}", flush=True)
    return failed


def expect(found, **wanted):
    wrong = [f"{name} is {found.get(name)}, not {value}" for name, value in wanted.items()
             if found.get(name) != str(value)]
    if wrong:
        raise Failed(", ".join(wrong))


# --- the tests ---

def switches():
    """each arcade setting reaches the game, in every ROM set"""
    credits = {"1": "0,1,2", "2": "0,0,1", "half": "0,2,4", "free": "255,255,255"}
    bonuses = {"10000": "10", "15000": "15", "20000": "20", "none": "ff"}
    tables = {"normal": "0068", "hard": "007d"}

    def job(game, settings, **usual):
        choice = {"coins": "1", "lives": "3", "bonus": "10000", "difficulty": "normal", **settings, **usual}

        def check():
            found, _ = play(ARGS.build, "switches", game, settings=settings, view="classic", size="320x240")
            lives = int(choice["lives"])
            expect(found, credits=credits[choice["coins"]], lives=lives, bonus=bonuses[choice["bonus"]],
                   difficulty=tables[choice["difficulty"]], passed_10000=1,
                   lives_after=lives + (choice["bonus"] == "10000"))
        return f"{game} {settings or 'without settings'}", check

    choices = [{}] + [{"coins": c} for c in credits] + [{"lives": n} for n in "125"]
    choices += [{"bonus": b} for b in bonuses] + [{"difficulty": "hard"}, OLD_SWITCHES]
    sets = rom_sets()
    jobs = [job(sets[0], c) for c in choices]
    # not understood, so the usual ones are used
    jobs.append(job(sets[0], {"coins": "7", "lives": "x", "bonus": ""}, coins="1", lives="3", bonus="10000"))
    jobs += [job(game, {"coins": "half", "lives": "2", "difficulty": "hard"}) for game in sets[1:]]
    return run_all(jobs)


def cutscenes():
    """each cutscene plays and the game goes on, in every ROM set"""
    def job(game, scene, coins):
        def check():
            found, _ = play(ARGS.build, "cutscene", "--cutscene", scene, game,
                            settings={"coins": coins}, size="320x240")
            expect(found, scene=scene, level=SCENE_LEVELS[scene])
        return f"{game} cutscene {scene}, coins={coins}", check
    return run_all([job(g, s, "free" if (i + s) % 2 else "1")
                    for i, g in enumerate(rom_sets()) for s in SCENE_LEVELS])


def touch():
    """a touchscreen can do everything needed to play, in every ROM set"""
    def job(game):
        def check():
            found, _ = play(ARGS.build, "touch", game, size="320x240")
            # up, left, down, right and let go
            expect(found, coin=1, steered="1,2,8,4,0", still_steering=1, other_side=1,
                   two_fingers_steer=0, key=2, view=1, more_credits=0)
        return f"{game} touch", check
    return run_all([job(game) for game in rom_sets()])


def zip_():
    """good and damaged compressed data"""
    chance, records = random.Random(1), bytearray()
    for number in range(20000):
        size, colors, data = chance.randint(1, 3000), chance.randint(1, 256), bytearray()
        while len(data) < size:
            if len(data) > 40 and chance.random() < 0.5:
                data += data[-chance.randint(1, 40):] * chance.randint(1, 9)
            else:
                data += bytes(chance.randrange(colors) for _ in range(chance.randint(1, 60)))
        data = bytes(data[:size])
        packer = zlib.compressobj(chance.randint(0, 9), zlib.DEFLATED, -15, 8, chance.randint(0, 4))
        packed, good = bytearray(packer.compress(data) + packer.flush()), True
        if number % 2:
            if chance.random() < 0.5:
                del packed[chance.randrange(len(packed)):]
            else:
                for _ in range(chance.randint(1, 4)):
                    packed[chance.randrange(len(packed))] ^= 1 << chance.randrange(8)
            # zlib itself says whether it's still good, and what is in it
            unpacker = zlib.decompressobj(-15)
            try:
                result = unpacker.decompress(bytes(packed), size + 1)
            except zlib.error:
                result = b""
            good = unpacker.eof and len(result) == size
            data = result if good else data
        records += struct.pack("3I", size, len(packed), good) + data + packed
    with tempfile.NamedTemporaryFile() as file:
        file.write(records)
        file.flush()
        done = subprocess.run([ARGS.build.parent / "zipcheck", file.name], stdout=subprocess.PIPE, text=True)
    print(f"{'FAILED' if done.returncode else 'ok    '}  {done.stdout.strip() or 'stopped'}")
    return int(done.returncode != 0)


def build_revision(revision):
    """An older version to compare with, built in a folder of its own."""
    commit = subprocess.run(["git", "rev-parse", "--verify", "--short", revision + "^{commit}"],
                            cwd=ROOT, stdout=subprocess.PIPE, text=True)
    if commit.returncode:
        sys.exit(f"There is no version called {revision}")
    folder = ROOT / f"build-test-{commit.stdout.strip()}"
    if not (folder / "build" / "pacifi3d").exists():
        print(f"Building {revision}...", flush=True)
        (folder / "source").mkdir(parents=True, exist_ok=True)
        archive = subprocess.run(["git", "archive", revision], cwd=ROOT, stdout=subprocess.PIPE, check=True)
        subprocess.run(["tar", "x", "-C", folder / "source"], input=archive.stdout, check=True)
        for command in (["-S", folder / "source", "-B", folder / "build", "-DCMAKE_EXE_LINKER_FLAGS=-rdynamic"],
                        ["--build", folder / "build", "--parallel"]):
            subprocess.run(["cmake", *command], stdout=subprocess.DEVNULL, check=True)
    return folder / "build" / "pacifi3d"


def compare():
    """pictures are the same as those of another version"""
    old = build_revision(ARGS.revision)
    folder = ROOT / "build-test" / "different"
    allowed = ARGS.allow

    def job(name, test, *arguments, at, view, style="shaded"):
        def check():
            settings = dict(OLD_SWITCHES, style=style)
            before, after = (play(b, test, *arguments, settings=settings, at=at, view=view)[1] for b in (old, ARGS.build))
            most = 0
            for frame in at:
                a, b = before[frame][2], after[frame][2]
                if a == b:
                    continue
                count = sum(a[i:i + 3] != b[i:i + 3] for i in range(0, len(a), 4))
                most = max(most, count)
                if count > allowed:
                    folder.mkdir(parents=True, exist_ok=True)
                    stem = re.sub(r"\W+", "-", name)
                    save_png(folder / f"{stem}-{frame}-before.png", before[frame])
                    save_png(folder / f"{stem}-{frame}-after.png", after[frame])
            if most > allowed:
                raise Failed(f"up to {most} pixels are different (see {folder.relative_to(ROOT)})")
            return f", {most} pixels different" if most else ""
        return name, check

    sets = rom_sets()
    jobs = [job(f"{sets[0]} {v}", "play", sets[0], at=(100, 830, 1500), view=v) for v in VIEWS]
    jobs += [job(f"{sets[0]} chase {s}", "play", sets[0], at=(100, 350), view="chase", style=s) for s in STYLES[1:]]
    jobs += [job(f"{g} cutscene {1 + i % 3}", "watch", "--cutscene", 1 + i % 3, g, at=(200, 330), view="third")
             for i, g in enumerate(sets)]
    return run_all(jobs)


def capture():
    """keep pictures of a game, such as for the README"""
    folder = pathlib.Path(ARGS.folder)
    folder.mkdir(parents=True, exist_ok=True)
    arguments = ["--cutscene", ARGS.cutscene] if ARGS.cutscene else []

    def job(view, style):
        def check():
            _, pictures = play(ARGS.build, "watch" if ARGS.cutscene else "play", *arguments, ARGS.game or rom_sets()[0],
                               settings={"style": style}, at=ARGS.at, view=view, level=ARGS.level, size="1600x1200")
            for frame, picture in pictures.items():
                save_png(folder / f"{view}-{style}-{frame}.png", picture, halve=True)
        return f"{view} {style}", check
    return run_all([job(v, s) for v in ARGS.view for s in ARGS.style])


def everything():
    """zip, switches, touch and cutscenes"""
    return zip_() + switches() + touch() + cutscenes()


def main():
    global ARGS
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--build", type=pathlib.Path, default=ROOT / "build-test" / "pacifi3d", help="the game to test")
    parser.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) // 2), help="how many to run at once")
    tests = parser.add_subparsers(dest="test", required=True, metavar="test")
    for name, function in (("all", everything), ("zip", zip_), ("switches", switches), ("touch", touch),
                           ("cutscenes", cutscenes),
                           ("compare", compare), ("capture", capture)):
        test = tests.add_parser(name, help=function.__doc__, description=function.__doc__)
        test.set_defaults(function=function)
        if name == "compare":
            test.add_argument("revision", help="a branch, tag or commit to compare with, such as main")
            test.add_argument("--allow", type=int, default=0, metavar="PIXELS", help="don't mind this many in a picture")
        if name == "capture":
            test.add_argument("folder")
            test.add_argument("--game")
            test.add_argument("--cutscene", type=int, choices=SCENE_LEVELS)
            test.add_argument("--level", type=int, help="for its fruit, which is out at 2510")
            test.add_argument("--view", nargs="+", choices=VIEWS, default=["third"])
            test.add_argument("--style", nargs="+", choices=STYLES, default=["shaded"])
            test.add_argument("--at", nargs="+", type=int, default=[830], metavar="FRAME",
                              help="60 is about a second after the game begins")
    ARGS = parser.parse_args()
    ARGS.build = ARGS.build.resolve()
    ARGS.driver = ROOT / "build-test" / "libdriver.so"
    if getattr(ARGS, "at", None):
        ARGS.at = sorted(ARGS.at)
    if not ARGS.build.exists() or not ARGS.driver.exists():
        sys.exit(__doc__)
    failed = ARGS.function()
    print(f"\n{failed} failed" if failed else "\nAll good")
    sys.exit(failed != 0)


if __name__ == "__main__":
    main()
