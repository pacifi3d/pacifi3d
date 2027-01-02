# Pacifi3D

A Pac-Man emulator from 2005, in C, which draws the original game's tiles and
sprites as 3D models. See [README.md](README.md) for what it does and
[COMPILING](COMPILING) for how to build it.

## Rules

- **Never commit or release ROMs.** `roms/` is ignored by git, except for
  `rom.txt`. Before pushing run `python3 tools/check-no-roms.py --git`, and give
  it any package that is to be released.
- **Graphics work only from the video hardware:** tiles, sprites, palette and
  their positions. Don't look at Pac-Man's own variables in memory, so that it
  works with the other versions of the game. For example, a cutscene is noticed
  by there being no maze. `--cutscene` is an exception, as it isn't drawing.
- **It runs the original game.** Walls keep the color the game gives them, and
  nothing changes how it plays. The arcade board's switches are in
  `settings.txt`.
- **GPL, version 2 or later.** Code from elsewhere needs a compatible license.
  Keep it unchanged in a folder of its own with its license, note the version in
  `CMakeLists.txt`, and credit it in the README. Each of our own source files
  starts with the SPDX line and copyright. The old Z80, sound and video code
  from versions up to 0.4.1 must not come back.
- **OpenGL 3.3 and OpenGL ES 3.0 both work**, the second for Android.
  Only `src/render.c` calls OpenGL.
- **Calculate in double precision.** Only what is given to OpenGL is `float`, as
  OpenGL ES has nothing else.
- **Older systems matter.** Check for newer SDL features when compiling, such as
  `SDL_VERSION_ATLEAST(3,4,0)` for saving PNGs.

## Working on it

- One pull request for each change, from its own branch. `main` is protected.
- Ask before committing, pushing, opening pull requests or tagging. The owner
  merges, and publishes releases.
- No compiler warnings, from GCC, MinGW or Microsoft's compiler. Only GitHub has
  the last one, so look at the log of the pull request's Windows build.
- Run `tools/format.py` before committing. GitHub turns down code that isn't laid
  out as `.clang-format` says.
- Update `README.md`, and `WHATSNEW` for what players would notice.
- Under WSL, play the Windows build, as the Linux one is slow there:

```sh
cmake -B build-win64 -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake
cmake --build build-win64
./build-win64/pacifi3d.exe
```

The Android app needs the tools listed in [COMPILING](COMPILING):

```sh
cd android && ./gradlew assembleDebug
```

So does the web version, in `web/`. The browser calls the game once for each
frame, so nothing in it may wait:

```sh
source ~/emsdk/emsdk_env.sh
emcmake cmake -B build-web && cmake --build build-web && cmake --install build-web
```

## Testing

[tests/README.md](tests/README.md) describes the tests, which play the game
without a window:

```sh
cmake -B build-test -DPACIFI3D_TESTS=ON
cmake --build build-test
tests/run.py all              # ZIP files, arcade switches and cutscenes
tests/run.py compare main     # are the pictures still the same?
```

Run `all` for any change to the program, and `compare` for changes to drawing.
Look at captured pictures too when something is meant to look different.

## Plans

The Android app in `android/` and the web version both play with touch, in `src/touch.c`, or a
gamepad. Next: arcade settings for both, as neither has a `settings.txt` to change.

Not started, and to be discussed first: Ms. Pac-Man and saved states.
