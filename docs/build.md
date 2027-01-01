# Building Legacy Unbound

How to build Legacy Unbound from source on Windows and for the Switch. To
install and play, start with the [README](../README.md). For other platforms, see
[linux.md](linux.md), [macos.md](macos.md) and [android.md](android.md).

You need your own copy of the US Xbox disc. No game files are in this repository,
and nothing made from yours is ever committed or shared. The programs are named
`gdl`, for Gauntlet Dark Legacy.

- [Which build do I want?](#which-build-do-i-want)
- [Get the code](#get-the-code)
- [Extract your game files](#extract-your-game-files)
- [The game's data from your default.xbe](#the-games-data-from-your-defaultxbe)
- [Build for Windows](#build-for-windows)
- [Build for the Switch](#build-for-the-switch)
- [Other builds](#other-builds)
- [Layout](#layout)
- [Contributing](#contributing)

## Which build do I want?

| You want to | Build | Output |
| --- | --- | --- |
| Play on Windows | pc64 (64-bit, `-DGDL_GAME_C=ON`) | `build\pc64\RelWithDebInfo\gdl.exe` and `build\pc64\gdl-launcher.exe` |
| Play on a Switch | Switch | `build/switch/gdl.nro` |
| Compare with the original game's code | Win32 boot path (32-bit) | `build\w32\boot\gdlboot.exe` |

`gdl.exe` and `gdl.nro` are the same game: the decomp's C code
([decomp/](../decomp/)) over this port's platform layer. If the game reaches a
function the decomp doesn't have yet, a stub logs it and the game stops
([switch.md](switch.md#the-game-build-gdlnro)).

The Win32 boot path runs the original x86 code for every function the decomp
hasn't matched ([boot.md](boot.md)). It is the reference build that `tools/ci.py`
tests, and the one `play.bat` starts.

## Get the code

```sh
git clone https://github.com/trailerparktycoon/Legacy-Unbound.git
cd Legacy-Unbound
```

`decomp/` holds the decompilation the port builds from; the build only
reads it, and nothing in it needs building first.

## Extract your game files

You need an image (`.iso`) of your own **Gauntlet Dark Legacy (USA) Xbox** disc.
The game checks that it is the right release.

1. Install Python 3.9 or later.
2. In the repository, extract the disc (about 900 MB):

   ```sh
   pip install capstone
   python tools/scripts/extract_xiso.py --iso "path/to/your disc.iso" --out assets/disc
   ```

3. Copy `default.xbe` to where the build looks for it:

   ```powershell
   New-Item -ItemType Directory -Force assets\xbox
   Copy-Item assets\disc\default.xbe assets\xbox\
   ```

To use a copy somewhere else, pass `-DGDL_XBE=<full path>` or set the `GDL_XBE`
environment variable. Git ignores `assets/`.

## The game's data from your default.xbe

The original game has tables of numbers and pointers. Their values aren't in this
source or in the releases. The game fills them from your own `default.xbe` each
time it starts, in under a second, and writes nothing out.

You don't need to do anything for it. [data-at-runtime.md](data-at-runtime.md)
explains how it works.

## Build for Windows

### Prerequisites

- Windows 10 or 11.
- **Visual Studio 2022** (Community is fine) with the **Desktop development
  with C++** workload: MSVC v143 and the bundled CMake (3.20 or later).
- **Git**, and **Python 3.9+** with `capstone` (see above).
- An internet connection for the first configure, which downloads SDL2.

### Build the game (pc64)

In the repository, from a **Developer PowerShell for VS 2022** (not Git Bash,
which breaks MSBuild's `/m`):

```powershell
cmake -S . -B build/pc64 -G "Visual Studio 17 2022" -A x64 -DGDL_GAME_C=ON
cmake --build build/pc64 --config RelWithDebInfo --target gdl gdl_launcher -- /m:4
```

The first build takes a few minutes. It makes the game,
`build\pc64\RelWithDebInfo\gdl.exe`, and the launcher,
`build\pc64\gdl-launcher.exe`.

### Play

```powershell
$env:GDL_DISC_DIR = "C:\path\to\gdl-port\assets\disc"
C:\path\to\gdl-port\build\pc64\RelWithDebInfo\gdl.exe
```

Settings, saves, logs and crash reports are in `%APPDATA%\gdl-port\gdl\`.

- [pc-settings.md](pc-settings.md): every setting
- [pc64.md](pc64.md): headless runs, crash reports and debugging
- [launcher.md](launcher.md) and [hd-textures.md](hd-textures.md): the launcher

### The Win32 boot path

```powershell
cmake -S . -B build/w32 -G "Visual Studio 17 2022" -A Win32
cmake --build build/w32 --config RelWithDebInfo
```

That makes `build\w32\boot\gdlboot.exe` and `build\w32\gdl-launcher.exe`. If
configure prints `gdl: boot target skipped`, it didn't find `default.xbe` or
capstone.

Run the tests, which open no window:

```powershell
ctest --test-dir build/w32 -C RelWithDebInfo
```

To play it, double-click `play.bat`
([pc-settings.md](pc-settings.md#playing)).

## Build for the Switch

### Prerequisites

- **devkitPro** with the Switch tools: on Windows, devkitPro's installer
  with Switch development ticked; on Linux or macOS, their pacman setup.
  Then, from devkitPro's shell:

  ```sh
  dkp-pacman -S switch-dev switch-cmake switch-sdl2 switch-mesa switch-pkg-config
  ```

- Python 3.9+ with `capstone`.

### Build

On Windows, open devkitPro's MSYS shell (`C:\devkitPro\msys2\usr\bin\bash.exe -l`
in a default install), go to the repository (for example
`cd /c/path/to/gdl-port`), and point CMake at your normal Windows Python:

```sh
cmake -S . -B build/switch -G "Unix Makefiles" \
  -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_DEPENDS_USE_COMPILER=OFF -DPython3_EXECUTABLE=/c/path/to/python.exe
cmake --build build/switch --parallel 4
```

That makes the game, `build/switch/gdl.nro`, and a platform test worth running
once on a new console, `build/switch/src/platform/smoke/gdl_smoke.nro`.

On Linux or a Mac, leave out `-DCMAKE_DEPENDS_USE_COMPILER=OFF` and the Python
path. [switch.md](switch.md#build) also has a Docker command that needs no
devkitPro.

### Install

1. Copy `gdl.nro` to `/switch/gdl/` on the SD card.
2. Copy your game files to `/switch/gdl/disc/`, or your disc image to
   `/switch/gdl/`.
3. Hold R while starting any installed game to open the homebrew launcher, then
   start it. From the Album it gets too little memory to run.

[switch.md](switch.md#files-on-the-sd-card) lists every file in that folder.

## Other builds

| Build | Configure with | Doc |
| --- | --- | --- |
| Linux and the Steam Deck | `-DGDL_GAME_C=ON -DGDL_DATA_AT_RUNTIME=ON` | [linux.md](linux.md) |
| Mac | the same, with `-DGDL_FETCH_SDL2=ON` | [macos.md](macos.md) |
| Android | `tools/scripts/android.py build` | [android.md](android.md) |
| Functional C on the boot path | `-DGDL_FUNCTIONAL_C=ON` | [functional-c-experiment.md](functional-c-experiment.md) |
| Another gdl-decomp checkout | `-DGDL_DECOMP_DIR=<path>` | `CMakeLists.txt` |
| A release | `-DGDL_VERSION=<version>` | [updater.md](updater.md#releasing) |

To test without a window, see [autorun.md](autorun.md).
[architecture.md](architecture.md) explains the layers, and
[README.md](README.md) lists every page.

## Layout

| Path | Contents | Tracked |
|---|---|---|
| `decomp/` | gdl-decomp submodule | pinned commit |
| `src/game/` | Port game layer (the decomp's C on the Switch and pc64) | yes |
| `src/platform/` | SDL2 platform layer, GL renderer, XDK replacements, boot path, Switch | yes |
| `launcher/` | The PC launcher | yes |
| `include/` | Shared headers | yes |
| `tools/scripts/` | Build generators and helper scripts | yes |
| `tools/` | `ci.py` and the hooks; downloaded tool binaries are not tracked | partly |
| `docs/` | Design notes | yes |
| `assets/` | Your extracted game files | no |
| `build/` | Build output | no |

## Contributing

Issues and pull requests are both welcome:
[CONTRIBUTING.md](../CONTRIBUTING.md) says how to report a problem, which
changes I take, how an accepted pull request lands, and the rules for
anything you build or share. To build it yourself, follow this page
(Windows and the Switch) or [linux.md](linux.md).

Once per clone, enable the hooks that keep personal details and game files
out of commits:

```sh
sh tools/hooks/install.sh
```

Before every push run the local CI gate; it must print `PASS`:

```sh
python tools/ci.py
```

It runs the steps your changes need. On Windows that is the Win32 reference
build in `build/ci-Win32` with its headless tests, then pc64, which
`--no-pc64` skips. It finds Visual Studio's CMake itself; set `CMAKE` to use
another. The Switch build runs with the Mac's steps; with devkitPro on
Windows, `--all-hosts` adds it. The full log is `build/ci.log`.

**If you don't have everything it checks with**, it fails and names what is
missing: your extracted disc in `assets/disc`, `default.xbe`,
Python's `capstone`, Go, the movies' FFmpeg or, on a Mac, the Android SDK.
To run it without them:

```sh
python tools/ci.py --allow-missing
```

That leaves out the checks that need them. It prints `PASS` when the rest
passes, then `not recorded as a pass` with what it went without. That is
enough for a pull request: copy that line into it, and I run the missing
checks myself.
