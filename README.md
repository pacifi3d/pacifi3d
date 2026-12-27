# Pacifi3D

Pacifi3D is a proof-of-concept Pac-Man emulator originally written in 2004/2005 using SDL 1.2 and OpenGL. It replaces the original 2D Pac-Man sprites and tiles with 3D-rendered OpenGL graphics, allowing you to switch between third-person, first-person, chase, and classic views.

| Third Person View | First Person View |
| :---: | :---: |
| ![Third Person View](doc/screen1.jpg) | ![First Person View](doc/screen2.jpg) |

| Chase View | Classic View |
| :---: | :---: |
| ![Chase View](doc/screen3.jpg) | ![Classic View](doc/screen4.jpg) |

## How It Works

Pac-Man draws graphics by instructing the hardware to draw a sprite or tile at a specified position in a given color. Pacifi3D replaces the 2D video emulation of a standard Pac-Man emulator with code that renders an equivalent 3D model at that position.

Once the scene is transformed into 3D, the camera can also be placed at the player's position to play Pac-Man from a first-person perspective.

## Usage

1. Build `pacifi3d` (see [Building](#building)) or obtain a binary for your system.
2. Place arcade ROMs in `roms/` — either zipped (e.g., `roms/puckman.zip`) or unzipped inside subdirectories named after each game (e.g., `roms/puckman/`). Files are verified by CRC-32 and can fall back to matching CRCs regardless of filename. See [roms/rom.txt](roms/rom.txt) for details.
3. Run the executable:

```sh
./pacifi3d [game]
```

By default, Pacifi3D attempts to load `puckman`.

> **Note:** Pacifi3D requires real arcade ROMs to function. ROMs are **not** included in this repository.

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
| `F1` | Cycle between camera views |
| `F2` | Reset Pac-Man |
| `F3` | Toggle sound |
| `F11` | Toggle fullscreen |
| `F12` | Save numbered screen capture (`snapXXXX.bmp`) |
| `Escape` | Quit |
| Mouse click & drag | Tilt the maze in third-person view |

## Building

Pacifi3D requires CMake (3.16+), a C compiler, the SDL3 development libraries (e.g., `SDL3-devel` / `libsdl3-dev`), and OpenGL.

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

To create a release archive:

```sh
cd build && cpack
```

To cross-compile for 64-bit Windows from Fedora Linux (MinGW-w64):

```sh
sudo dnf install mingw64-gcc mingw64-SDL3 mingw64-filesystem
cmake -B build-win64 -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake
cmake --build build-win64
```

See [COMPILING](COMPILING) for platform-specific notes and runtime DLL details.

### Running under WSL

The Linux build runs under WSL 2, but the Windows build is recommended for the best performance and sound. It can be started directly from a WSL shell:

```sh
./build-win64/pacifi3d.exe
```

For the Linux build, check that OpenGL is using your graphics card with `glxinfo -B` (from `glx-utils` on Fedora or `mesa-utils` on Debian/Ubuntu). The renderer should start with `D3D12`. If it says `llvmpipe`, everything is being drawn by the CPU and the game may run slowly. Updating your graphics driver in Windows and then running `wsl --shutdown` may fix this.

## To Do

- [ ] Pupils on the ghost eyes
- [ ] Face on the scared ghost
- [ ] The big Pac-Man on cutscenes
- [ ] 3D fruit models
- [ ] Make ~~controls~~ joystick rotate with Pac-Man in first-person view
- [x] Fix sound glitches
- [x] Zipped ROM support
- [x] CRC ROM checking

## Credits

- **Pacifi3D** — Fosters (c) 2005
- **Pac-Man emulation code** — [MAMEdev](http://www.mame.net)
- **Z80 emulator** — [Marat Fayzullin](http://fms.komkon.org/)
- **SDL library** — [Sam Lantinga et al.](http://www.libsdl.org)
- **Pac-Man** — (c) 1980 [Namco Limited](http://www.namco.com)
