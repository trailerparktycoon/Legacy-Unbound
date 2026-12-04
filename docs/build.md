# Building Legacy Unbound

How to build Legacy Unbound from source on Windows and for the Nintendo
Switch, the other builds, how the code is laid out, and how to contribute.
To install and play, start with the [README](../README.md).

No game code, executables, debug symbols or assets are in this repository.
You supply your own legally obtained copy of the US Xbox disc; the build and
the game read it from your machine, and nothing made from it is ever
committed or shared. The program files are still named `gdl` (for
Gauntlet Dark Legacy) for now.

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
([decomp/](../decomp/)) over this port's platform layer. Where the game
reaches a function the decomp doesn't have yet, a stub logs it and the game
stops (or carries on, with `GDL_STUBS=continue`); see
[switch.md](switch.md#the-game-build-gdlnro). Options > Graphics, button
remapping and LAN play are in these two builds.

The Win32 boot path runs the game's own x86 code for every function the
decomp hasn't matched ([boot.md](boot.md)). It is the reference build that
`tools/ci.py` tests, and what `play.bat` starts. The launcher's **Play**
starts `gdl.exe` when it's next to the launcher, and falls back to
`gdlboot.exe`.

## Get the code

```sh
git clone https://github.com/trailerparktycoon/Legacy-Unbound.git
cd Legacy-Unbound
```

`decomp/` holds the decompilation the port builds from; the build only
reads it, and nothing in it needs building first.

## Extract your game files

You need an image (`.iso`) of your own **Gauntlet Dark Legacy (USA) Xbox**
disc. It must be the release the decomp was made from: the game checks
`default.xbe` against the SHA-1 in `decomp/config/xbox/default.sha1`.

Install Python 3.9 or later, then, in the repository:

```sh
pip install capstone
python tools/scripts/extract_xiso.py --iso "path/to/your disc.iso" --out assets/disc
```

`assets/disc` now holds the disc's files (`default.xbe`, `levels/`, ...),
about 900 MB. The builds also need `default.xbe` where configure looks for
it, so copy it once:

```powershell
New-Item -ItemType Directory -Force assets\xbox
Copy-Item assets\disc\default.xbe assets\xbox\
```

(`-DGDL_XBE=<full path>` on the configure line, or the `GDL_XBE`
environment variable, points the build at another copy.) `assets/` is
ignored by git; keep your game files there or anywhere else outside the
tracked tree.

## The game's data from your default.xbe

The game's code comes with tables of numbers and pointers (`.data` and
`.rdata`) that are part of the original game. Neither this source nor the
release downloads hold their values: the tables are built with zeros in
place of every value, and the game fills them from your own `default.xbe`
each time it starts, after checking it is the US release. That takes under
a second, and nothing is written out. The released `gdl.exe` and `gdl.nro`
are built this way too.

Nothing needs doing for it. A checkout whose `decomp/` has no `src/rdata`
(this public one) builds the game this way by default
(`-DGDL_DATA_AT_RUNTIME=ON`); the tables' layouts, without their values,
are in `datarun/` and `decomp/config/xbox/data_recipes/`. The details,
and the checks that every value lands where the original had it, are in
[data-at-runtime.md](data-at-runtime.md).

## Build for Windows

### Prerequisites

- Windows 10 or 11.
- **Visual Studio 2022** (Community is fine) with the **Desktop development
  with C++** workload: MSVC v143 and the bundled CMake (3.20 or later).
- **Git**, and **Python 3.9+** with `capstone` (see above).
- An internet connection on the first configure: SDL2 is downloaded and
  built into the build folder unless CMake finds an installed one.

### Build the game (pc64)

From PowerShell (a **Developer PowerShell for VS 2022** puts CMake on
`PATH`; Git Bash mangles MSBuild's `/m`), in the repository:

```powershell
cmake -S . -B build/pc64 -G "Visual Studio 17 2022" -A x64 -DGDL_GAME_C=ON
cmake --build build/pc64 --config RelWithDebInfo --target gdl gdl_launcher -- /m:4
```

The first build takes a few minutes (SDL2 and about 800 decomp units);
after that a changed unit relinks in seconds. That makes
`build\pc64\RelWithDebInfo\gdl.exe`, the game, and
`build\pc64\gdl-launcher.exe`, the launcher.

### Play

```powershell
$env:GDL_DISC_DIR = "C:\path\to\gdl-port\assets\disc"
C:\path\to\gdl-port\build\pc64\RelWithDebInfo\gdl.exe
```

Run it from a folder of your choice. Any crash report and the other run
files land in the settings folder, `%APPDATA%\gdl-port\gdl\`, where Report
a problem finds them (docs/report.md). Alt+Enter or F11 toggles fullscreen; close the
window to quit. Settings and saves live in `%APPDATA%\gdl-port\gdl\`.
Every setting is in [pc-settings.md](pc-settings.md), and running and
debugging pc64 (headless runs, crash reports, AddressSanitizer) is in
[pc64.md](pc64.md).

The launcher edits the settings and builds HD textures
([launcher.md](launcher.md), [hd-textures.md](hd-textures.md)).

### The Win32 boot path

```powershell
cmake -S . -B build/w32 -G "Visual Studio 17 2022" -A Win32
cmake --build build/w32 --config RelWithDebInfo
```

That builds `gdlboot.exe` (in `build\w32\boot\`) and `gdl-launcher.exe`
(in `build\w32\`). If configure prints `gdl: boot target skipped`, it
didn't find `default.xbe` or capstone; recheck the extract step. Run the
headless tests (no window opens) with:

```powershell
ctest --test-dir build/w32 -C RelWithDebInfo
```

Then double-click `play.bat` in the repository. It finds `assets\disc` and
`build\w32\boot\gdlboot.exe` (or `build\ci-Win32\...`) by itself; set
`GDL_DISC_DIR` or `GDL_EXE` first to use others.

## Build for the Switch

### Prerequisites

- **devkitPro** with the Switch tools: on Windows, devkitPro's installer
  with Switch development ticked; on Linux or macOS, their pacman setup.
  Then, from devkitPro's shell:

  ```sh
  dkp-pacman -S switch-dev switch-cmake switch-sdl2 switch-mesa switch-pkg-config
  ```

- Python 3.9+ with `capstone`.

The versions known to work are in [switch.md](switch.md#packages).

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

That makes `build/switch/gdl.nro`, the game, and
`build/switch/src/platform/smoke/gdl_smoke.nro`, a platform test (screen,
pads, audio) worth booting once on a new console. On Linux or macOS drop
`-DCMAKE_DEPENDS_USE_COMPILER=OFF` and the Python path; Ninja works too.

### Install

Copy `gdl.nro` to `/switch/gdl/` on the SD card, and your game files to
`/switch/gdl/disc/` (or your disc image to `/switch/gdl/gdl.iso`). Start it
from hbmenu or Sphaira opened by **title takeover** (hold R while starting
any installed game); opened from the Album, it only gets a small applet
heap and won't run. It writes `gdl.log`, `exit-state.txt`, any crash
reports and `user/` (saves and `user/gdl.ini`) in the same folder. Every
file there, the optional `env.txt` of settings and sending a build over the
network with `nxlink` are in
[switch.md](switch.md#files-on-the-sd-card).

## Other builds

These are for development, except the Linux one, which is released too;
each has its own build folder and doc.

| Build | Configure | Doc |
| --- | --- | --- |
| Linux and the Steam Deck (`gdl`, `gdl-launcher`, a `.tar.gz`) | `-DGDL_GAME_C=ON -DGDL_DATA_AT_RUNTIME=ON` on Linux or WSL; `tools/scripts/linux_sysroot.py --configure` for a playable one without sudo | [linux.md](linux.md) |
| `gdlrc.nro`: the game's x86 recompiled to C, on the Switch | `-DGDL_RECOMP=ON` on the Switch line | [recomp.md](recomp.md) |
| `gdlrc.exe`: the recompiled game on 64-bit Windows | `-A x64 -DGDL_RECOMP=ON`, target `gdlrc` | [recomp.md](recomp.md#64-bit-windows-gdlrcexe) |
| Win32 boot path with the recompiled C | `-A Win32 -DGDL_RECOMP=ON` | [recomp.md](recomp.md#on-the-win32-boot-path) |
| Functional C on the boot path | `-DGDL_FUNCTIONAL_C=ON` | [functional-c-experiment.md](functional-c-experiment.md) |
| Against another gdl-decomp checkout | `-DGDL_DECOMP_DIR=<path>` | `CMakeLists.txt` |
| A release (version, update mode, `tools/release.py`) | `-DGDL_VERSION=<version>` on the pc64, Switch and Linux lines | [updater.md](updater.md#releasing) |

`gdlrc.nro` and `gdlrc.exe` are made from your own `default.xbe`, so they
contain game code: keep them on your PC and SD card, and never share them.

Headless runs, level warps and pad recordings for testing are in
[autorun.md](autorun.md). LAN play's settings and how it works are in
[netplay.md](netplay.md). The plan and the layers are in
[architecture.md](architecture.md), and [README.md](README.md) lists the
rest.

## Layout

| Path | Contents | Tracked |
|---|---|---|
| `decomp/` | gdl-decomp submodule | pinned commit |
| `src/game/` | Port game layer (the decomp's C on the Switch and pc64) | yes |
| `src/platform/` | SDL2 platform layer, GL renderer, XDK replacements, boot path, Switch | yes |
| `src/recomp/` | The recompiled build (`gdlrc`) | yes |
| `launcher/` | The PC launcher | yes |
| `include/` | Shared headers | yes |
| `tools/scripts/` | Build generators and helper scripts | yes |
| `tools/` | `ci.py` and the hooks; downloaded tool binaries are not tracked | partly |
| `docs/` | Design notes | yes |
| `assets/` | Your extracted game files | no |
| `build/` | Build output | no |

## Contributing

For now the project takes issues, not pull requests:
[CONTRIBUTING.md](../CONTRIBUTING.md) says how to report a problem and the
rules for anything you build or share. To build it yourself, follow this page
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

On Windows it builds the Win32 reference build in `build/ci-Win32` and runs
its headless tests, then the Switch build (when devkitPro is installed) and
pc64; `--no-switch` and `--no-pc64` skip those. It finds Visual Studio's
CMake itself; set `CMAKE` to use another. The full log is `build/ci.log`.
