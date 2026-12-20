# 64-bit Linux and the Steam Deck

The game build that `gdl.nro` and pc64's `gdl.exe` are (docs/pc64.md),
for x86-64 Linux with the host GCC or clang: the same decomp C units,
`switch_skip.txt`, `patches.txt`, generated stubs, data fill and
forwarders, over the PC's SDL2 + OpenGL 3.3 platform layer. The Steam Deck
(SteamOS 3, x86-64, 1280x800) is the first target; any recent x86-64
distribution should run the same build. The Mac build (arm64) starts from
the same groundwork.

| Build | Folder | The game code |
| --- | --- | --- |
| Linux (`gdl`, `-DGDL_GAME_C=ON` on Linux) | `build/linux` | The decomp's C only; stubs for the rest, as on the Switch and pc64 |

Nothing here changes the Windows or Switch builds: every Linux path is
behind `GDL_LINUX` in CMake, `--toolchain linux` in `switch_stubs.py`, or
`__linux__` in C.

## Build

Packages (Debian or Ubuntu names): `build-essential cmake ninja-build
python3 libsdl2-dev libgl-dev`, and `libc6-dev` for `libc.a` (the stub
generator reads glibc's archives so their names aren't stubbed). Python
also needs the `capstone` module (`pip install capstone`, or a venv and
`-DPython3_EXECUTABLE=<venv>/bin/python3`): the stub step's pdbmap reads
the original's code with it.

```sh
cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DGDL_GAME_C=ON -DGDL_DATA_AT_RUNTIME=ON
ninja -C build/linux
ctest --test-dir build/linux
```

`-DGDL_FFMPEG=OFF` builds without the movie decoder (every movie is
skipped). With it on, `tools/scripts/build_ffmpeg.py --target linux` builds
the pinned LGPL FFmpeg as shared libraries the first time. Its configure
line, which each library keeps, names the neutral prefix `/ffmpeg-linux`
(installed through `DESTDIR` into `build/ffmpeg/linux`), and
`package_linux.py` refuses a library that holds the builder's home path.

### Without sudo (WSL)

A WSL distribution without `ninja-build`, `libsdl2-dev` or `libgl-dev`
(and no password-less sudo to add them) still builds, from a build folder
in WSL's own filesystem (`/mnt/c` is much slower):

```sh
cmake -S /mnt/c/repos/gdl-port-wt/<worktree> -B ~/gdl-linux/build -G "Unix Makefiles" \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo -DGDL_GAME_C=ON -DGDL_DATA_AT_RUNTIME=ON \
  -DGDL_FETCH_SDL2=ON -DOpenGL_GL_PREFERENCE=LEGACY \
  -DOPENGL_gl_LIBRARY=/usr/lib/x86_64-linux-gnu/libGL.so.1 \
  -DOPENGL_glx_LIBRARY=/usr/lib/x86_64-linux-gnu/libGLX.so.0 \
  -DOPENGL_INCLUDE_DIR=/usr/include
make -C ~/gdl-linux/build -j8
```

`GDL_FETCH_SDL2=ON` builds SDL2 from source; the `OPENGL_*` cache
variables point CMake at the runtime libGL that Mesa installs (the port
has no GL headers of its own to find: it loads GL through SDL). SDL built
this way finds no X11 or Wayland headers, so it has only the dummy and
offscreen video drivers: headless runs, the state hash and ctest work, but
the game can't open a window, and without libcurl's headers it never
updates.

### A build for playing (the release's, the Steam Deck's)

`tools/scripts/linux_sysroot.py` gets the headers for X11, Wayland,
PipeWire, PulseAudio, ALSA and libcurl without sudo: `apt-get download`
fetches each Ubuntu package (nothing is installed) and `dpkg -x` unpacks it
into `~/gdl-linux/sysroot`. `--configure BUILD` then configures the game
with that sysroot, FFmpeg, `GDL_DATA_AT_RUNTIME=ON` and the `OPENGL_*`
paths above, and checks that SDL took X11, Wayland, PipeWire and PulseAudio.
`wayland-scanner` from the sysroot must be on `PATH` while it builds:

```sh
python3 tools/scripts/linux_sysroot.py --configure ~/gdl-linux/build-deck -- -DGDL_VERSION=0.9.0
PATH=~/gdl-linux/sysroot/usr/bin:$PATH cmake --build ~/gdl-linux/build-deck -j8
python3 tools/scripts/package_linux.py --build ~/gdl-linux/build-deck --out ~/gdl-linux/dist
```

It also passes `-DGDL_NET_BUILD=<port rev>/<decomp rev>`: the build id that
netplay compares (only the same build may join), which CMake otherwise takes
from git. WSL's git can't read a Windows worktree (its `.git` names a `C:/`
path), so the script asks Windows' `git.exe` then; a build left "unknown"
can't play with a PC or a Switch built from the same commit.

SDL loads X11, Wayland and the sound servers at run time, so the player's
system needs only its own libraries (SteamOS has them all). `gdl` and
`gdl-launcher` link the system's `libcurl.so.4` for updates; SteamOS's
exports the same `CURL_OPENSSL_4` symbols as Ubuntu's. For a release,
`tools/release.py --linux-tarball ~/gdl-linux/dist/legacy-unbound-linux-x86_64.tar.gz
--linux-dir ~/gdl-linux/build-deck` adds the tarball (docs/updater.md).

### Built in Docker (the Mac)

`tools/scripts/linux_docker.py` runs that same recipe in an Ubuntu 24.04
amd64 container, on any machine with Docker. On the Mac that is colima with
Rosetta (`brew install colima docker`, `colima start --vm-type vz
--vz-rosetta`), and that is where the release's tarball is built:

```sh
python3 tools/scripts/linux_docker.py build --version X     # the tarball
python3 tools/scripts/linux_docker.py check --fight-hash <hex> --screen-tour <hex>
```

`build` makes the image the first time (compilers, CMake, Ninja, git,
Mesa's software GL, a capstone venv), runs `linux_sysroot.py --configure`,
builds `gdl_gen` then the rest, and runs `package_linux.py`. The sysroot
and the build live in a Docker volume of the checkout's own (a Linux
filesystem; the Mac's is case-insensitive). The tarball is copied out to
`build/linux-docker/dist/`, and `CMakeCache.txt` with the unstripped `gdl`
and `gdl-launcher` to `build/linux-docker/linux-dir/` for `release.py
--linux-dir`. The checkout is mounted at its own path, so the netplay build
id is the same as a native build's, and everything runs as your user. It
takes the machine's heavy-job lock. On the Mac a first build takes about
6 minutes and a rebuild with nothing changed about 10 seconds;
`linux_docker.py clean` drops the volume (about 700 MB).

`check` runs CI's game checks on that build in the container with the
player's disc: the same fight (`fighthash.py`) and the screen tour, whose
digests must equal the ones the PC and the Mac post in their CI statuses
for the same commit (pass them to compare), then ci.py's
`livecopy_check` and `regroup_check`. Pictures are drawn with Mesa's
llvmpipe on SDL's offscreen driver.

## The folder build

```sh
cmake --build build/linux
python3 tools/scripts/package_linux.py --build build/linux
```

writes `build/dist/legacy-unbound-linux-x86_64/` and its `.tar.gz`:
`gdl`, `gdl-launcher`, `lib/` (FFmpeg's shared libraries with their
SONAME links; libSDL2 too when the build linked a shared one), the licence
texts and FFmpeg's source (`tools/release.py`'s list), and
`README-linux.txt`. The executables come from `cmake --install`, which
sets their RPATH to `$ORIGIN/lib` so the folder runs wherever it is
unpacked; Linux builds also map the build's paths away
(`-ffile-prefix-map`), and the script refuses a binary that still holds
the builder's home path. Like `release.py` it stages only its list: no
file from `assets/` or `orig/`, no game file (`.xbe`, `.iso`, disc data),
and only with `-DGDL_DATA_AT_RUNTIME=ON`. It warns when SDL was built
without X11 or Wayland. ctest's `package_linux_selftest` checks the list.

The player puts their own disc next to `gdl` (`disc/` with the extracted
files, or the image as `gdl.iso`). Names match in any case, as on Windows
and the Xbox: a disc copied from a PC often holds `Default.xbe`, which both
`gdl` and the launcher find (`src/platform/sdl/disc_find.c`, ctest
`platform_disc_find` and `launcher_disc_find`). On the Deck, `gdl` is added to Steam
as a non-Steam game (README.md); `gdl-launcher` works there too. The launcher finds `gdl` next to itself and
starts it in that folder, its output in `last-run.log` in the settings
folder (`launcher/launcher_core.c`).

Under gamescope (Game Mode, `XDG_CURRENT_DESKTOP=gamescope`) or on the
Deck's own screen (`SteamDeck=1`, which Steam sets), `gdl` starts in desktop
fullscreen at the display's size (1280x800 on the Deck) and logs
`gdl: gamescope: fullscreen at WxH`. Otherwise its default window there is
640x480, which gamescope only scales up. A width and height in `gdl.ini`, or
`GDL_FULLSCREEN` set either way, still wins, and nothing is written to
`gdl.ini` (`src/platform/sdl/gamescope.c`, ctest `platform_gamescope`).
`GAMESCOPE_WAYLAND_DISPLAY` isn't a sign of it: Steam keeps it in Desktop
Mode too.

## Run

As pc64, from a scratch folder (a headless run's run files land in
`gdl-user/` there):

```sh
GDL_HEADLESS=1 SDL_AUDIODRIVER=dummy GDL_DISC_DIR=<the disc folder> \
GDL_FIXED_CLOCK=1 GDL_FRAMES=600 GDL_LOG=gdl.log build/linux/gdl
```

The run files are pc64's (docs/pc64.md, "Run"): `GDL_LOG`,
`exit-state.txt`, `missing.txt`, `fatal.txt`, `crash-<UTC time>.txt`,
`GDL_WATCHDOG`, `GDL_LOW4G=0`. They go in the settings folder with
`gdl.ini`: `GDL_USER_DIR`, else `~/.local/share/gdl-port/gdl/`
(`$XDG_DATA_HOME/gdl-port/gdl/` when that is set), or `gdl-user/` in the
working folder for a headless run; the newest 5 crash and desync reports
are kept. A crash report gives each address as
`gdl+0x<offset>`; `addr2line -f -C -e build/linux/gdl 0x<offset>` names it.

## How it differs from pc64

- **Compiler flags** are the Switch's: `-ffp-contract=off -fwrapv
  -fsigned-char -fno-omit-frame-pointer`, so the game steps exactly as on
  the Switch and the PC (rollback crossplay, docs/determinism.md).
- **Stubs**: `switch_stubs.py link --toolchain linux` reads glibc, libm,
  libgcc and the C++ runtime's archives (following glibc's ld scripts, and
  counting its IFUNCs such as `memcpy` as defined). The forwarders are
  `jmp gdl_<name>@PLT`.
- **Crash report and run files**: `src/game/linux_crash.c` (a constructor
  before the game's own, signal handlers on their own stack).
- **Low 4 GB reserved** from `/proc/self/maps` with `MAP_FIXED_NOREPLACE`,
  as win_crash.c does, so a pointer cut to 32 bits faults as on the Switch.
- **Watchdog** on pthreads (watchdog.c), the MBEndFrame breadcrumb wrapped
  as on the Switch.
- **Rollback's page protection** (`GDL_WT_PROTECT=1`, netstate_wp.c):
  `mprotect` and a SIGSEGV handler (x86-64's page-fault error code says a
  write); other faults go on to the crash report. Off by default, as on the
  PC.

## Updates

A release build looks for a newer release from the start screen, as the
Switch's gdl.nro does, and from the launcher (docs/updater.md). Both take
the release's `legacy-unbound-linux-x86_64.tar.gz`: downloaded into
`update/` in the game's folder, checked against SHA256SUMS, unpacked with
the system's `tar`, every entry checked (only package_linux.py's names;
`lib/` only libraries and links to a library beside them), then `gdl`,
`gdl-launcher`, `lib/` and the licence texts swapped in, all put back if
one fails (src/update/update_linux.c). Nothing else in the folder is
touched: `disc/`, `gdl.iso` and anything the player keeps there stay as
they are, and saves and settings are in `~/.local/share/gdl-port/gdl/`.
A folder the game can't write (a system install) isn't updated from the
game. ctest `update_e2e_linux` runs it against the mock feed.

## The Steam Deck (2026-11-28)

On a Steam Deck (SteamOS, kernel 7.2, Mesa 26.1, radeonsi vangogh), the
folder build added to Steam as a non-Steam game:

- Game Mode, started through Steam (gamescope, Steam Input): fullscreen at
  1280x800, the controls as an Xbox pad on port 0 (Steam's virtual pad),
  sound through PipeWire's PulseAudio service at 48 kHz. Four scripted
  players in A1 (tools/scripts/four_players_a1_pad.txt, the movies off, the
  fixed clock) played at the game's pace with 7 to 8 ms of drawing a frame.
- Desktop Mode (KDE Plasma on Wayland): a window through Xwayland or
  Wayland, at the game's pace.
- The 11,300-frame state hash (lockstep_pad.txt) matches pc64's at main
  b173d5f, and the rollback simulator's hashes match a run without it.
- Not checked without hands on the Deck: the buttons themselves, sleep and
  wake during a game, a second pad, the keyboard, and saving in play.

### Parity with the PC (2026-11-28)

| Item | How it was checked on the Deck | Result |
| --- | --- | --- |
| Launcher | Started from a Steam shortcut in Game Mode (screenshot); `--cli screenshot all` (14 pages); `--cli set`/`get`; Play through `--cli play` from the shortcut | Renders; settings saved and read back; the game it starts is fullscreen and has the focus |
| Pad and remap | The game opened Steam Input's pad as port 0; `xapi_pad`, `xapi_pad_env`, `xapi_pad_remap` run on the Deck | Player 1, Xbox glyphs; remap written and honoured |
| Movies | Game Mode, gamescope screenshots mid-movie; a scripted START | Fullscreen, 0 pictures dropped; START skips them |
| HD textures | `--cli texpack fetch` and `build pc` on the Deck; a 2x pack in Game Mode | The upscaler (Real-ESRGAN's Linux build) runs on RADV, about 50 textures a minute (a full 4x pack: about 7 hours); the game loads a pack and draws from it |
| Fullscreen, aspect | Game Mode with aspect auto, 4:3 and stretch | 1280x800; each aspect as on the PC |
| LAN | The Deck hosting, a pc64 joining (headless), 3,000 frames | Same state hashes; rollback on, 0 stalls, 0 lost |
| Online | The relay, a pc64 hosting, the Deck joining, 3,000 frames | Same state hashes; no desync reported |
| Saves | A PC's save slots in a Deck user folder, loaded through the menus | Both listed; one loaded (a level-7 Dwarf); files unchanged |
| Updater | `--cli update apply` from a mock feed; the start screen's banner in Game Mode | Applied; the disc link, saves and the player's files kept |
| Package | The tarball unpacked into a fresh folder | Runs; licence texts and FFmpeg's source; no build paths |
| First run | A fresh user folder with `disc/`, then with `gdl.iso` | The data fill from either; `./gdl` and the launcher |
| Crash reports | `GDL_CRASH_TEST=60`, directly and from the launcher | `crash-*.txt` next to `gdl`; `addr2line` names each `gdl+` offset; the launcher returns 139 and keeps the report in `last-run.log` |

## Plan

1. First build: the game links and the tests pass on Linux (done).
2. First run on the Steam Deck with the owner's disc (done, above).
3. ci.py: a `linux` step (WSL on the PC, or the Deck over SSH) and the
   state hash against pc64 and the Switch (docs/statehash.md) for the same
   inputs; rollback runs in all modes with PC and Switch peers.
4. Updates (done, above). The launcher's settings and saves are already in
   `$XDG_DATA_HOME` (SDL's pref path).
5. Packaging: the folder as a `.tar.gz` (done: package_linux.py), a
   release asset (release.py), added to Steam as a non-Steam game. An
   AppImage later, if players ask. No game data in either.
