# Tests

These play the real game, without a window, on Linux. There is also a [viewer](#viewer) for the models. All but `zip` need your own ROMs in `roms/`, and use every set they find there. [COMPILING](../COMPILING) lists the packages to install.

```sh
cmake -B build-test -DPACIFI3D_TESTS=ON
cmake --build build-test
tests/run.py all
```

| Test | What it checks | Takes about |
| --- | --- | --- |
| `zip` | 20,000 good and damaged pieces of compressed data give what zlib gives | 5 seconds |
| `switches` | Coins, lives, extra life and difficulty in `settings.txt` reach the game | 5 seconds |
| `touch` | A touchscreen can insert a coin, start, steer and press buttons | 5 seconds |
| `cutscenes` | All three play, and the game goes on afterwards | 1 minute |
| `all` | The four above | 1 minute |
| `compare main` | Pictures are the same as those of another branch, tag or commit | 1 minute |
| `capture folder` | Nothing, but keeps pictures of a game to look at | |

`compare` builds the other version in `build-test-<commit>`, and puts pictures that differ in `build-test/different`. Changing the order that things are drawn in can change a few pixels where walls meet, which `--allow 20` accepts. Versions from before `--cutscene` was added are too old for it.

The README's pictures were made in a similar way to this:

```sh
tests/run.py capture pictures --view third chase classic --at 2510
tests/run.py capture pictures --view chase --style night --at 2510
```

`--level 9` shows the fruit of that level, which is out at 2510. The rest of the game is still the first level.

## Viewer

`viewer` shows any tile or sprite, both as the original picture and in 3D. Drag to turn and tilt it, and use the wheel to zoom. The rest of the keys are listed in its window.

```sh
build-test/viewer                               # or give it the name of another ROM set
build-test/viewer --sprite 6 --style shiny
build-test/viewer --tile 209 --tilt -30 --snap  # saves a picture and quits
```

It also works on Windows. Under WSL use that one, as it is faster:

```sh
cmake -B build-win64 -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake -DPACIFI3D_TESTS=ON
cmake --build build-win64
./build-win64/viewer.exe
```

## Memory mistakes

This build stops at the first one. On Fedora it needs `libasan` and `libubsan`:

```sh
cmake -B build-asan -DPACIFI3D_TESTS=ON -DPACIFI3D_SANITIZE=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build-asan
tests/run.py --build build-asan/pacifi3d all
```

## How it works

`driver.c` is loaded in front of SDL, in place of the functions that wait and that show each frame. It presses keys, saves pictures and reads the game's memory. For `compare` and `capture` it also plays, by going to the nearest dot and keeping away from ghosts. It does the same thing every time, so pictures can be compared.
