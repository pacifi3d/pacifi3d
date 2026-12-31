# Tests

These play the real game, without a window, on Linux. All but `zip` need your own ROMs in `roms/`, and use every set they find there.

```sh
cmake -B build-test -DPACIFI3D_TESTS=ON
cmake --build build-test
tests/run.py all
```

| Test | What it checks | Takes about |
| --- | --- | --- |
| `zip` | 20,000 good and damaged pieces of compressed data give what zlib gives | 5 seconds |
| `switches` | Coins, lives, extra life and difficulty in `settings.txt` reach the game | 5 seconds |
| `cutscenes` | All three play, and the game goes on afterwards | 1 minute |
| `all` | The three above | 1 minute |
| `compare main` | Pictures are the same as those of another branch, tag or commit | 1 minute |
| `capture folder` | Nothing, but keeps pictures of a game to look at | |

`compare` builds the other version in `build-test-<commit>`, and puts pictures that differ in `build-test/different`. Changing the order that things are drawn in can change a few pixels where walls meet, which `--allow 20` accepts. Versions from before `--cutscene` was added are too old for it.

The README's pictures were made in a similar way to this:

```sh
tests/run.py capture pictures --view third chase classic --at 2510
tests/run.py capture pictures --view chase --style night --at 2510
```

`--level 9` shows the fruit of that level, which is out at 2510. The rest of the game is still the first level.

## Memory mistakes

This build stops at the first one. It needs `libasan` and `libubsan` on Fedora:

```sh
cmake -B build-asan -DPACIFI3D_TESTS=ON -DPACIFI3D_SANITIZE=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build-asan
tests/run.py --build build-asan/pacifi3d all
```

## How it works

`driver.c` is loaded in front of SDL, in place of the functions that wait and that show each frame. It presses keys, saves pictures and reads the game's memory. For `compare` and `capture` it also plays, by going to the nearest dot and keeping away from ghosts. It does the same thing every time, so pictures can be compared.
