# 64-bit Linux and the Steam Deck

The Linux build is the same game build as the Switch and 64-bit Windows
([pc64.md](pc64.md)), for x86-64 with GCC or clang, over SDL2 and OpenGL 3.3.
The Steam Deck is the main target. The release is built on Ubuntu 24.04 and
needs glibc 2.38 or newer. So it runs on Ubuntu 24.04, Debian 13, SteamOS or
anything newer, but not on Ubuntu 22.04 or Debian 12.

Linux-only code is behind `GDL_LINUX` in CMake, `--toolchain linux` in
`switch_stubs.py`, or `__linux__` in C.

Which build do you want?

| For | Use |
| --- | --- |
| Working on the code | [Build](#build) |
| Headless tests in WSL, with no sudo | [Without sudo](#without-sudo-wsl) |
| Playing, or a release | [A build for playing](#a-build-for-playing-the-releases-the-steam-decks) |
| A release from a Mac | [Built in Docker](#built-in-docker-the-mac) |

## Build

Install these (Debian or Ubuntu names):

```sh
sudo apt install build-essential cmake ninja-build python3 libsdl2-dev libgl-dev libc6-dev
```

Python also needs `capstone`: `pip install capstone`, or a venv and
`-DPython3_EXECUTABLE=<venv>/bin/python3`.

```sh
cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DGDL_GAME_C=ON -DGDL_DATA_AT_RUNTIME=ON
ninja -C build/linux
ctest --test-dir build/linux
```

The first build also builds FFmpeg, as shared LGPL libraries
(`build_ffmpeg.py --target linux`). `-DGDL_FFMPEG=OFF` builds without movies.

### Without sudo (WSL)

This builds with what WSL already has. Use a build folder in WSL's own
filesystem, since `/mnt/c` is much slower:

```sh
cmake -S /mnt/c/repos/gdl-port-wt/<worktree> -B ~/gdl-linux/build -G "Unix Makefiles" \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo -DGDL_GAME_C=ON -DGDL_DATA_AT_RUNTIME=ON \
  -DGDL_FETCH_SDL2=ON -DOpenGL_GL_PREFERENCE=LEGACY \
  -DOPENGL_gl_LIBRARY=/usr/lib/x86_64-linux-gnu/libGL.so.1 \
  -DOPENGL_glx_LIBRARY=/usr/lib/x86_64-linux-gnu/libGLX.so.0 \
  -DOPENGL_INCLUDE_DIR=/usr/include
make -C ~/gdl-linux/build -j8
```

It can't open a window or update, since SDL finds no X11 or Wayland headers and
there is no libcurl. Headless runs, state hashes and ctest all work.

### A build for playing (the release's, the Steam Deck's)

`linux_sysroot.py` downloads the missing headers (X11, Wayland, sound and
libcurl) and unpacks them into `~/gdl-linux/sysroot`. It installs nothing and
needs no sudo:

```sh
python3 tools/scripts/linux_sysroot.py --configure ~/gdl-linux/build-deck -- -DGDL_VERSION=0.9.0
PATH=~/gdl-linux/sysroot/usr/bin:$PATH cmake --build ~/gdl-linux/build-deck -j8
python3 tools/scripts/package_linux.py --build ~/gdl-linux/build-deck --out ~/gdl-linux/dist
```

- `--configure` checks that SDL found X11, Wayland, PipeWire and PulseAudio.
- The `PATH` is for `wayland-scanner`.
- It also sets the build id that netplay compares (`GDL_NET_BUILD`), because
  WSL's git can't read a Windows worktree. A build with an "unknown" id can't
  play with others.
- The player's system needs its own X11, Wayland and sound libraries, and
  `libcurl.so.4`, without which `gdl` and `gdl-launcher` don't start. SteamOS
  has them all.

To add the tarball to a release, pass `release.py` `--linux-tarball <the
.tar.gz>` and `--linux-dir ~/gdl-linux/build-deck` ([updater.md](updater.md)).

### Built in Docker (the Mac)

`linux_docker.py` runs the same recipe in an Ubuntu 24.04 container, on any
machine with Docker. The release's tarball is built this way on the Mac, using
colima with Rosetta:

```sh
brew install colima docker
colima start --vm-type vz --vz-rosetta
python3 tools/scripts/linux_docker.py build --version X
python3 tools/scripts/linux_docker.py check --fight-hash <hex> --screen-tour <hex>
```

- **`build`** puts the tarball in `build/linux-docker/dist/`, and the unstripped
  executables for `release.py --linux-dir` in `build/linux-docker/linux-dir/`.
  The first build takes about 6 minutes.
- **`check`** runs CI's game checks on that build with your disc. The fight and
  screen tour digests must equal the ones the PC and the Mac post for the same
  commit. It also runs `livecopy_check` and `regroup_check`.
- **`clean`** removes the Docker volume that holds the build (about 700 MB).

It takes the machine's heavy-job lock.

## The folder build

```sh
cmake --build build/linux
python3 tools/scripts/package_linux.py --build build/linux
```

This writes `build/dist/legacy-unbound-linux-x86_64/` and its `.tar.gz`: `gdl`,
`gdl-launcher`, `lib/` with FFmpeg's libraries, the licence texts, FFmpeg's
source and `README-linux.txt`. It runs wherever it is unpacked.

The script stages only its list, with no game files, and needs
`-DGDL_DATA_AT_RUNTIME=ON`. It refuses a binary that holds the builder's home
path, and warns when SDL was built without X11 or Wayland (ctest
`package_linux_selftest`).

**The disc.** The player picks an image, or keeps one or a `disc/` folder next
to `gdl`. File names match in any case, as on Windows and the Xbox, so
`Default.xbe` works (`src/platform/sdl/disc_find.c`).

**Fullscreen on the Deck.** `gdl` starts fullscreen at the display's size in
Game Mode (`XDG_CURRENT_DESKTOP=gamescope`) or on the Deck's own screen
(`SteamDeck=1`). A size in `gdl.ini` or `GDL_FULLSCREEN` still wins
(`src/platform/sdl/gamescope.c`). The launcher does the same in Game Mode; on
the desktop it stays a window.

## Run

From a scratch folder, since a headless run writes to `gdl-user/` there:

```sh
GDL_HEADLESS=1 SDL_AUDIODRIVER=dummy GDL_DISC_DIR=<the disc folder> \
GDL_FIXED_CLOCK=1 GDL_FRAMES=600 GDL_LOG=gdl.log build/linux/gdl
```

The run files are pc64's ([pc64.md](pc64.md), "Run"). For a player they are in
`~/.local/share/gdl-port/gdl/` (or under `$XDG_DATA_HOME`), with the newest 5
crash and desync reports. To name an address in a crash report:

```sh
addr2line -f -C -e build/linux/gdl 0x<offset>
```

## How it differs from pc64

- **Compiler flags** are the Switch's (`-ffp-contract=off -fwrapv -fsigned-char
  -fno-omit-frame-pointer`), so the game steps the same on every platform
  ([determinism.md](determinism.md)).
- **Stubs:** `switch_stubs.py link --toolchain linux` reads glibc's and the C++
  runtime's archives, so their names aren't stubbed.
- **Crash report:** `src/game/linux_crash.c`.
- **Low 4 GB:** reserved at start with `MAP_FIXED_NOREPLACE`, so a pointer cut
  to 32 bits faults as on the Switch.
- **Watchdog:** on pthreads (watchdog.c).
- **Rollback's page protection** (`GDL_WT_PROTECT=1`, off by default):
  `mprotect` and a SIGSEGV handler.

## Updates

A release build looks for updates from the start screen and the launcher. It
downloads the tarball into `.legacy-unbound-update/` in the game's folder, checks
it, then swaps in only the names `package_linux.py` ships
(`src/update/update_linux.c`). If one fails, everything is put back. The player's
disc, saves and other files aren't touched.

A folder the game can't write to isn't updated. ctest `update_e2e_linux` tests
it against a mock feed. [updater.md](updater.md) has the rest.

## What has been checked on a Steam Deck

On SteamOS with the folder build added to Steam, 2026-11-28:

| | How |
| --- | --- |
| Game Mode | fullscreen at 1280x800, controls as an Xbox pad, sound. Four scripted players ran at full speed, with 7 to 8 ms of drawing a frame |
| Desktop Mode | a window at full speed |
| Same game as the PC | an 11,300-frame state hash matches pc64's |
| Launcher | every page, settings and Play from Game Mode |
| Pads | Steam Input's pad as player 1, and remapping |
| Movies | fullscreen with no pictures dropped. START skips them |
| HD textures | the upscaler runs, at about 7 hours for a full 4x pack |
| LAN and online | games with a PC, with the same state hashes |
| Saves | a PC's saves listed and loaded |
| Updater | applied from a mock feed, with saves and the disc kept |
| First run | an extracted disc, an image beside `gdl`, and one picked elsewhere |
| Crash reports | written and named, from `gdl` and from the launcher |

Not checked by a person holding the Deck: the buttons themselves, sleep and
wake during a game, a second pad, the keyboard, and saving in play.

## Plan

- `ci.py` has no `linux` step yet. Run `linux_docker.py check` instead.
- There is no AppImage. I may add one if players ask.
