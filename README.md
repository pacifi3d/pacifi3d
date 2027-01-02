# Pacifi3D

Pacifi3D is a proof-of-concept Pac-Man emulator that replaces the original 2D Pac-Man sprites and tiles with 3D-rendered OpenGL graphics, allowing you to switch between third-person, first-person, chase, and classic views.

**[Play in your browser](https://pacifi3d.github.io/pacifi3d/)** with your own ROMs, or [download it](https://github.com/pacifi3d/pacifi3d/releases) for Windows, Linux, macOS and Android.

| Third Person View | First Person View |
| :---: | :---: |
| ![Third person view](doc/third-person.png) | ![First person view](doc/first-person.png) |

| Chase View | Classic View |
| :---: | :---: |
| ![Chase view](doc/chase.png) | ![Classic view](doc/classic.png) |

| Night Lighting | Neon Lighting |
| :---: | :---: |
| ![Chase view with night lighting](doc/night.png) | ![Third person view with neon lighting](doc/neon.png) |

## How It Works

Pac-Man draws graphics by instructing the hardware to draw a sprite or tile at a specified position in a given color. Pacifi3D replaces the 2D video emulation of a standard Pac-Man emulator with code that renders an equivalent 3D model at that position.

Once the scene is transformed into 3D, the camera can also be placed at the player's position to play Pac-Man from a first-person perspective.

## Usage

1. Download Pacifi3D for Windows, Linux or macOS (or [Android](#android)) from the [releases page](https://github.com/pacifi3d/pacifi3d/releases) and unzip it, or [build it yourself](#building). Nobody has reported playing the macOS version yet. macOS will block it at first, as Apple hasn't checked it: try to open it, then choose Open Anyway in System Settings, under Privacy & Security.
2. Place arcade ROMs in `roms/` — either zipped (e.g., `roms/puckman.zip`) or unzipped inside subdirectories named after each game (e.g., `roms/puckman/`). Files are verified by CRC-32 and can fall back to matching CRCs regardless of filename. See [roms/rom.txt](roms/rom.txt) for details. On macOS, use `~/Library/Application Support/Pacifi3D/roms/`.
3. Run the executable:

```sh
./pacifi3d [game]
```

By default, Pacifi3D attempts to load `puckman`.

> **Note:** Pacifi3D requires real arcade ROMs to function. ROMs are **not** included in this repository.

### In a browser

Play at <https://pacifi3d.github.io/pacifi3d/>, without installing anything. It needs a browser with WebGL 2, as all recent ones have, and plays with a keyboard, a gamepad or [touch](#touch). Choose the zip files of your ROMs the first time. They and the settings stay in that browser's own storage, and aren't sent anywhere. The [arcade settings](#arcade-settings) can't be changed there yet.

It can also be added to a phone's home screen, where it opens like an app without the browser around it. It still needs to be online to start.

- **Android:** in Chrome's menu, choose Add to home screen, then Install.
- **iPhone and iPad:** in Safari, press Share, then Add to Home Screen. Choose your ROMs again the first time you open it from there, as it doesn't share Safari's storage.

### Android

The app is for phones and tablets with Android 8 or newer. It is on the [releases page](https://github.com/pacifi3d/pacifi3d/releases) as an `.apk` file, from version 0.5.0. Open it on the phone, and allow your browser or file manager to install apps when Android asks. Newer versions install over the one before and keep your ROMs and settings. It can also be [built](COMPILING). It plays with [touch](#touch) or a gamepad.

The first time, the app asks for your ROMs. Copy the zip files to the phone, such as to its Downloads, and choose them. Press and hold to choose more than one, as some sets also need `puckman.zip`. The app keeps its own copy, which other apps can't see and which isn't included in Android's backups. To choose different ones, clear the app's storage in Android's settings.

Going back or to the home screen pauses the game. To read the licenses, press and hold the app's icon and choose Licenses.

### Supported ROM Sets

Pacifi3D currently supports the following MAME Pac-Man sets:

- `puckman` (default)
- `puckmana`
- `puckmanf`
- `pacman`
- `pacmanf`
- `puckmod`
- `pacmod`
- `hangly`
- `hangly2`
- `hangly3`
- `newpuckx`

## Controls

| Input | Action |
| --- | --- |
| Arrow keys / Gamepad d-pad or left stick | Move Pac-Man |
| `1` / `2` / Gamepad Start | Start game |
| `5` / `6` / Gamepad Back | Add coin |
| `F1` / Gamepad Y | Cycle between camera views |
| `F2` | Reset Pac-Man |
| `F3` / Gamepad B | Toggle sound |
| `F4` / Gamepad X | Cycle between lighting styles: shaded, shiny, night, neon, and flat as in 2005 |
| `F11` / `Alt`+`Enter` / Maximize button | Toggle fullscreen |
| `F12` | Save numbered screen capture (`snapXXXX.png`, or `.bmp` if built with SDL older than 3.4) |
| `Escape` | Leave fullscreen |
| `Alt`+`F4` / Close button | Quit |
| Mouse click & drag / Gamepad right stick | Tilt the maze in third-person view |

### Touch

| Touch | Action |
| --- | --- |
| Joystick | Move Pac-Man. It shows while playing, at the bottom left, or in the middle when the phone is upright. The button with two arrows moves it to the right or back. Using a gamepad or keyboard hides it |
| Tap | Add a coin, or start the game if there is a credit |
| Drag with two fingers | Tilt the maze in third-person view |
| Buttons at the top | Camera view, lighting, sound, the side the joystick is on, and fullscreen where there is a choice. They show for a few seconds after a tap |

The view, lighting style, fullscreen, the tilt of the maze and the joystick's side are remembered for next time. To go back to how they were at first, delete `settings.txt`:

- **Windows:** `%APPDATA%\Pacifi3D\settings.txt`
- **Linux:** `~/.local/share/Pacifi3D/settings.txt`
- **macOS:** `~/Library/Application Support/Pacifi3D/settings.txt`
- **Android:** clear the app's storage in Android's settings, which also removes the ROMs

### Arcade settings

Like a real machine, the number of coins and lives can be changed, though not on Android yet. Close the game, then add or change these lines in `settings.txt`. If there is no such file yet, make one there.

| Setting | Choices | Usually |
| --- | --- | --- |
| `coins` | Coins for each credit: `1`, `2`, `half` (two credits for a coin) or `free` | `1` |
| `lives` | `1`, `2`, `3` or `5` | `3` |
| `bonus` | Score for an extra life: `10000`, `15000`, `20000` or `none` | `10000` |
| `difficulty` | `normal` or `hard` | `normal` |

For example, `lives=5`.

### Command line

Use `--help` to see what can be given on the command line. To go straight to one of the cutscenes between levels, use `--cutscene 1`, `2` or `3`. The game carries on from there afterwards. Cutscenes and title screens are always shown in third person or classic view.

## Building

Pacifi3D requires CMake (3.16+), a C compiler, and the SDL3 development libraries (e.g., `SDL3-devel` / `libsdl3-dev`). Running it needs a graphics driver with OpenGL 3.3 or OpenGL ES 3.0.

```sh
cmake -B build
cmake --build build
```

The compiled executable will be placed at `build/pacifi3d` (or `build/Pacifi3D.app` on macOS).

For a debug build:

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
```

To create an archive with everything needed to run the game, except ROMs:

```sh
cd build && cpack
```

Add `-DPACIFI3D_BUNDLED_SDL=ON` to the first command to download SDL3 and build it into the executable, instead of using an installed copy.

To cross-compile for 64-bit Windows from Fedora Linux (MinGW-w64):

```sh
sudo dnf install mingw64-gcc mingw64-SDL3 mingw64-filesystem
cmake -B build-win64 -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake
cmake --build build-win64
```

See [COMPILING](COMPILING) for the packages to install on Fedora, Debian and Ubuntu, including those for the tests, for how to build the Android app and the web version, and for notes on each platform.

### Running under WSL

The Linux build runs under WSL 2, but the Windows build is recommended for the best performance and sound. It can be started directly from a WSL shell:

```sh
./build-win64/pacifi3d.exe
```

For the Linux build, check that OpenGL is using your graphics card with `glxinfo -B` (from `glx-utils` on Fedora or `mesa-utils` on Debian/Ubuntu). The renderer should start with `D3D12`. If it says `llvmpipe`, everything is being drawn by the CPU and the game may run slowly. Updating your graphics driver in Windows and then running `wsl --shutdown` may fix this.

### Testing

The [tests](tests/README.md) play the game without a window, and can compare its pictures with those of another version.

### Releases

GitHub Actions builds the Windows, Linux, Android and web versions for every pull request and every change to `main`. Changes to `main` are also published on the web page. To make a release:

1. Set the version in `CMakeLists.txt`, describe the changes in `WHATSNEW`, and merge to `main`.
2. Tag it with the same version and push the tag, e.g. `git tag v0.5.0 && git push origin v0.5.0`.
3. Try the downloads on the draft release that appears on GitHub, then publish it.

The Android app in releases is signed with our own key, as Android only installs an update which has the same signature. The key and its password are the repository secrets `ANDROID_KEYSTORE` (a PKCS #12 file, in base64) and `ANDROID_KEYSTORE_PASSWORD`. **Keep a copy of both elsewhere,** as GitHub doesn't show them again and there can be no updates without them.

For pull requests and `main`, the app listed under Artifacts on the run's page is only for testing. It is called Pacifi3D Test and can be on the same phone as a release, with its own ROMs and settings. Each has a different signature, so the test app before must be uninstalled first. Running the workflow by hand, as below, makes a signed one.

The Mac version is only built when asked for: on GitHub, go to Actions → Build → Run workflow and choose a branch or tag. Its zip is then listed under Artifacts on that run's page, and can be added to a release by hand, with its line in `SHA256SUMS.txt`.

ROMs must never be committed or released. Each build runs `tools/check-no-roms.py` over the git history and the finished packages, and stops if it recognises one.

## To Do

- [x] Pupils on the ghost eyes
- [x] Face on the scared ghost
- [x] The big Pac-Man on cutscenes
- [x] 3D fruit models
- [x] Make controls rotate with Pac-Man in first-person view
- [x] Fix sound glitches
- [x] Zipped ROM support
- [x] CRC ROM checking

## License

Copyright (C) 2005-2026 Fosters

Pacifi3D is free software: you can redistribute it and/or modify it under the terms of the [GNU General Public License](LICENSE) as published by the Free Software Foundation, either version 2 of the License, or (at your option) any later version. It comes without any warranty. The source code is at <https://github.com/pacifi3d/pacifi3d>.

jgz80 and puff, in `src/jgz80` and `src/puff`, keep their own licenses, which are compatible with it.

This doesn't cover Pac-Man itself. Its name, characters and ROMs belong to Bandai Namco Entertainment, who have nothing to do with this project. Versions up to 0.4.1 are not under this license either, as they contain code from others which had its own terms.

## Credits

- **Pacifi3D** — Fosters (c) 2005
- **ROM names and checksums** — [MAME](https://www.mamedev.org)
- **Z80 emulator** — [jgz80](https://github.com/carmiker/jgz80) by Nicolas Allemand, Rupert Carmichael and rofl0r, under the [MIT license](src/jgz80/LICENSE)
- **ZIP decompression** — [puff](https://github.com/madler/zlib/tree/master/contrib/puff) by Mark Adler, from zlib, under the zlib license
- **SDL library** — [Sam Lantinga et al.](https://www.libsdl.org)
- **Web version** — built with [Emscripten](https://emscripten.org), under the MIT license, and its C library [musl](https://musl.libc.org), also MIT
- **Gradle wrapper** — [Gradle](https://gradle.org), which builds the Android app, under the Apache License 2.0. It isn't part of the app
- **Pac-Man** — (c) 1980 Namco Limited, now [Bandai Namco Entertainment](https://www.bandainamcoent.com)

Versions up to 0.4.1 used sound and video code from MAME, and Marat Fayzullin's Z80 emulator.
