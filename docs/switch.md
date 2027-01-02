# Nintendo Switch build

A homebrew target (devkitPro and libnx) in the same CMake project, with the same
platform layer, built for arm64 and packed as NROs.

- [Build](#build) and [files on the SD card](#files-on-the-sd-card)
- [How it fits the platform layer](#how-it-fits-the-platform-layer)
- [The game build](#the-game-build-gdlnro)
- [Frame pacing and the CPU clock](#frame-pacing-and-the-cpu-clock-gdlnro)
- [Movies](#movies-gdlnro)
- [The smoke test](#the-smoke-test) and [hardware checks](#hardware-checks)

Testing on a real console follows
[switch.md](switch.md).

## What builds

| File | From | What it is |
| --- | --- | --- |
| `build/switch/gdl.nro` | `src/platform/sdl/main.c`, `src/game/` | the game |
| `build/switch/src/platform/smoke/gdl_smoke.nro` | `src/platform/smoke/smoke.c` | a test of the platform layer, with no game files |

The same game build on a PC is pc64 ([pc64.md](pc64.md)). Use it to reproduce a
console run without a console. The platform tests also compile for the Switch,
but don't run there.

## Packages

devkitPro with the Switch group, plus:

```sh
dkp-pacman -S switch-dev switch-cmake switch-sdl2 switch-mesa switch-pkg-config
```

## Build

On Windows, from devkitPro's MSYS shell
(`C:\devkitPro\msys2\usr\bin\bash.exe -l`), with the native Python:

```sh
cmake -S ~/repos/gdl-port -B ~/repos/gdl-port/build/switch -G "Unix Makefiles" \
  -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_DEPENDS_USE_COMPILER=OFF -DPython3_EXECUTABLE=/c/path/to/python.exe
cmake --build ~/repos/gdl-port/build/switch --parallel 4
```

`CMAKE_DEPENDS_USE_COMPILER=OFF` is needed there because MSYS make trips over
the `C:/` paths in the depfiles. On Linux or a Mac, leave out that flag and the
Python path.

**In Docker,** with no devkitPro installed, from the checkout:

```sh
docker run --rm --user $(id -u):$(id -g) -e HOME=/tmp -v "$PWD:$PWD" -w "$PWD" \
  devkitpro/devkita64 sh -c 'cmake -S . -B build/switch -G "Unix Makefiles" \
  -DCMAKE_TOOLCHAIN_FILE=/opt/devkitpro/cmake/Switch.cmake -DCMAKE_BUILD_TYPE=Release \
  && cmake --build build/switch --parallel 4'
```

In a worktree, also mount the main checkout's `.git` folder at its path.

**In CI,** `tools/ci.py`'s `switch` step uses devkitPro if it finds it, or else
the same Docker image (pinned in `SWITCH_IMAGE`), and checks both NROs.
`--no-switch` skips it. The Mac runs this step for CI, with colima. The PC does
with `--all-hosts`.

## Files on the SD card

Everything is in `sdmc:/switch/gdl/`. nxlink and hbmenu don't make the folder,
so make it once.

| Path | What |
| --- | --- |
| `gdl.nro`, `gdl_smoke.nro` | the programs |
| `disc/` | the player's extracted game files |
| `*.iso` | or a disc image, under any name. One in another folder is picked on the start screen |
| `user/` | saves and `gdl.ini` |
| `hd-textures.gtp` | optional: the 2x HD pack ([hd-textures.md](hd-textures.md)) |
| `env.txt` | optional settings, one `GDL_NAME=value` per line, `#` for comments. It wins over the defaults |
| `gdl.log` | the log, unless started with `nxlink -s` |
| `previous-run.log` | the run before's log, for a problem report |
| `exit-state.txt` | `clean` after a normal exit. Missing means it crashed |
| `crash-YYYYMMDD-HHMMSS.txt` | crash reports (UTC). The newest 5 are kept |
| `missing.txt` | missing functions a stub caught: `0x<Xbox address> <name> <caller>` |
| `heap-exit.txt` | memory a run left locked ([below](#starting-again-from-the-homebrew-menu)) |
| `report-seen.txt`, `legacy-unbound-report-*.lur` | problem reports ([report.md](report.md)) |

Game files stay on the player's SD card. They are never in an NRO, in git or in
a release.

To name an address from a crash report:

```sh
aarch64-none-elf-addr2line -f -e build/switch/gdl.elf 0x<offset>
```

## How it fits the platform layer

Nothing above `src/platform/` knows it is on a Switch.

| Part | On the Switch |
| --- | --- |
| Window and GL | an EGL window and a GL 3.3 core context from Mesa's nouveau driver, so the renderer is the PC's |
| Screen | 1280x720 handheld, 1920x1080 docked. `platform.c` resizes the window when that changes |
| Audio | SDL's driver at 48 kHz stereo, which the mixer already makes |
| Start-up | `nx_init.c`, through libnx's `userAppInit` and `userAppExit`, so `main()` is the PC's |
| Floats | `-ffp-contract=off -fwrapv`, so the game's math matches the other platforms |
| Touch, motion | not used by the game |

The files named `nx_*.c` are in `src/platform/switch/`.

### Pads

A Joy-Con pair or a Pro Controller is an Xbox pad, through SDL and `pad.c`.

- switch-sdl2 opens all eight controller slots at start and sends no plug-in
  events. So `pad.c` counts ports 1 to 3 as plugged in only while libnx reports
  a controller there (`nx_pad.c`). Port 0 is always present.
- Single Joy-Con are held sideways, with their own mapping.
- **Minus and plus** held together on any pad open the system's controller
  screen (`gdl_nx_pad_setup`), to pair more controllers or split a pair. Not
  in a LAN or online game or its lobby: the game sends nothing while that
  screen is open, so the others would drop this console. In the game, holding
  both for two seconds leaves it.

### Face buttons: by position

The game sees the button in the Xbox button's place, not the one with its
letter:

| Xbox | Switch button | Where |
| --- | --- | --- |
| A | B | bottom |
| B | A | right |
| X | Y | left |
| Y | X | top |

The pictures follow, unless `glyphs = xbox` under `[controller]`:

- **Prompts:** `button_glyphs.c` finds the game's button pictures by a hash and
  swaps in the Switch button for that place.
- **Control Style:** `controller_picture.c` draws a Pro Controller under the
  game's own label lines.
- **Text:** START reads PLUS, since the game's fonts have no + sign
  (`src/platform/button_words.c`).

### HOME and sleep

`nx_applet.c` listens for focus, resume and docking changes. Out of focus, the
game pauses its sound, rumble and clock, and waits.

Started by title takeover, HOME freezes the game with no message at all. So
`platform.c` treats a gap of over a second between polls as a freeze and skips
the clock over it.

After sleep, a log that was going to nxlink carries on in `gdl.log`.

### Docking

SDL makes the window's EGL surface again at the new size, on the main thread.
The render thread has to let go of the GL context first, or it goes on drawing
into the old surface. `nx_applet.c`'s hook sees to that (`gdl_rt_release`), and
the next frame hands the context back.

### Rumble

`nx_rumble.c` sends the left (heavy) motor as a 160 Hz band and the right
(light) one as 320 Hz, to every actuator of the pad. The two are scaled down
together when they add up to more than an actuator can play.

### Crashes

`nx_crash.c` writes a report with the reason, registers, a backtrace and the
NRO's build id. Then Atmosphère writes its own.

## The game build (gdl.nro)

`gdl.nro` links every unit of the decomp that builds for aarch64 and calls
`GauntletMain` once the platform layer is up (`src/game/entry.c`). The `.cpp`
units build without exceptions or RTTI.

**Windows and XDK functions.** The platform layer defines them with a `gdl_`
prefix. For each one, `switch_stubs.py` writes a one-instruction jump from the
game's plain name.

**Missing functions.** A function with no C yet is a generated stub. The first
call logs it, adds it to `missing.txt`, and exits with code 70:

```
gdl: missing function _InitAnim (0x00014A80), called from 0x...
```

- `GDL_STUBS=continue` returns 0 instead, so one run can name several. A stub
  called over 100,000 times from one place still exits, as `spinning`.
- `build/ci-switch/switch-stubs/switch_stubs.json` lists every stub.
- `src/game/fakelib_folded.c` defines three functions the decomp's
  `fakelib.h` folds others onto. As stubs, they made the game loop at start.

**Starting in a level.** `GDL_START_WAVE=0x100` starts at A1 instead of the
Tower, and `0x200` at B1: the world is the high byte, the level the low one.
`GDL_NO_DAMAGE=1` goes with it.

**Exit.** Any thread still alive when an NRO exits brings up Atmosphère's error
screen. `gdl_platform_init` registers `gdl_platform_shutdown` with `atexit` to
close them.

### Starting again from the Homebrew Menu

The loader gives the next NRO the same memory. Pages the first run left locked,
such as the stack of a thread that was never joined, crash the second start.
Two things prevent it:

- **At exit,** the update threads are joined and libcurl's TLS is released. This
  is what fixed the crash.
- **At start,** `nx_heap.c` uses only the longest run of normal pages, as a
  safety net, and logs what it skipped.

At exit it also writes any page still locked to `heap-exit.txt`, with what kind
of memory it is.

**To test it,** use a build stamped `-DGDL_VERSION=99.0.0`, so the update check
runs but finds nothing. Set `GDL_START_SCREEN_SECS=<n>` in `env.txt` to quit
after n seconds, and start it twice in one Homebrew Menu session. Don't use
`GDL_FRAMES`: it skips the start screen and the check.

### The game's data from the XBE

Data the decomp has no C for (strings, tables, pointers) starts as empty stubs.
Before the game starts, `src/game/datafill.c` fills them from the player's
`default.xbe`:

- **The right file:** its SHA-1 must match `decomp/config/xbox/default.sha1`.
  Otherwise the game stops with code 71.
- **Plain data** keeps the Xbox's bytes.
- **Pointers** and arrays of pointers get 8-byte slots. Each 32-bit address
  becomes the address of the symbol it falls in, from the generated
  `datafill_table.c`. Every dimension of an array counts. When only the first
  did, players 3 and 4 overran the next stub.
- **Addresses with no symbol** point into a 12.5 MB copy of the Xbox's memory
  image, kept for the run.
- **Room:** stubs of plain data get at least 0x800 bytes, because the code casts
  some to bigger types.

Start-up logs how many addresses stayed as 32-bit values, and any stub whose
declarations disagree.

### Model files in the host layout

On the Xbox, `SetupModel` turns the offsets in a model's file (`OBJECTS.PS2`)
into pointers in place. With 8-byte pointers they don't fit, so
`src/game/model_expand.c` builds host copies of the three structs that hold
them. The field tables come from the decomp's headers
(`tools/scripts/gen_layouts.py`). Geometry and textures stay in the loaded file.

## Frame pacing and the CPU clock (gdl.nro)

**CPU clock.** The game runs the CPU at 1785 MHz, the system's own boost clock,
and puts the old one back at exit (`nx_cpu.c`). The system puts its own clock
back at HOME, so the game sets 1785 again when it comes back; the log says
`CPU clock 1785 MHz again (found 1020)`. A higher clock is left alone.
`cpu_boost = 0` under `[switch]`
(`GDL_NX_CPU_BOOST`) turns it off, and `GDL_NX_CPU_MHZ` sets another speed.

**Vsync** is on: each frame lasts two vblanks, a steady 30 fps, with a picture in
between for 60 ([frame-pacing.md](frame-pacing.md)).

A Switch swap doesn't wait for the vblank, so a thread does
(`nx_vsync.c`):

1. It waits on the display's vsync event and notes the time of each vblank.
2. Each frame starts at the vblank its picture is shown at.
3. The game's wait ends early enough for the slowest recent frame end, plus 3
   ms.
4. The frame end waits for the GPU before its swap, because the screen shows a
   picture only once the GPU is done.

**A scene too heavy for that** (the Tower at 60 fps) works differently from the
eighth late frame in 32 until the game changes its scene (a level, the Tower, the
shop), a frame takes a quarter of a second, or the scene has had room to spare for
about six seconds. Waiting for the GPU before each swap
adds its time to the render thread's, and starting each frame at a vblank still
to come rounds a slightly late one up to three. So in such a scene:

- The frame end waits for the GPU work of the frame before, and the GPU goes on
  with this one's while the next is drawn. The window's three pictures are shown
  in turn, each once the GPU is done with it.
- A late frame starts the next at the vblank just past.

Whether there is room again is measured: about once a second, if the render thread
has 6 ms to spare, it waits for this frame's GPU work too. Five in a row must fit,
and twice as many each time it starts again in the same scene. A pause menu can make
a level need this for a moment.

It costs up to about one refresh of input lag. The log says when it starts and
ends, and `GDL_VSYNC_BEHIND=0` leaves it out.

**A level too heavy even for that** (the secret level Cloud9, whose clouds take the
GPU too long for two pictures a frame) gets no pictures in between: once 128 frames of
play in a row average a quarter over their time, until the next level, the Tower or a
load. Menus, scripted cameras and loads don't count, and a long frame counts as a
little more than two. Never in LAN and online games. The log says "this level can't
keep up", and `GDL_SLOW_LEVEL=0` leaves it out.

The same can happen in any level where the player's own settings are too heavy, such
as a higher resolution. It then lasts until the next level too, even if the player
lowers the resolution in between.

**LAN and online games** keep their pace by the clock, 34 ms a frame, not by the vblanks.
A scene that just fits the GPU then loses whole refreshes waiting for one of the
window's three pictures, and slows every console. So a Switch that is 12 ms or more
behind, with the game waiting for its own render thread, leaves out the next picture in
between, never two in a row, until it has caught up. Waiting for another console, the
network or a load doesn't count. The log says how many of the last 600 frames that was,
and `GDL_NET_LATE=0` leaves it out (`=1` turns it on elsewhere).

A late frame never moves the next one, so the timing can't drift. On a Switch
OLED, handheld, A1 and D3 hold 33.33 ms a frame, with the worst at 33.55 ms.

**Graphics defaults** are 16x anisotropy and no MSAA. Measured handheld with four
bots in A1, 60 fps and the 2x HD pack:

| `anisotropy` | `msaa` | Pictures a second | Render thread a frame |
| --- | --- | --- | --- |
| 1 | 0 | 60.0 | 26.0 ms |
| 16 | 0 | 60.0 | 26.3 ms |
| 16 | 2 | 59.7 to 60.0 | 32.0 ms |
| 16 | 4 | 44.1 | 41.8 ms |

Docked play wasn't measured. MSAA stops at 2x and Resolution at 3x
([pc-settings.md](pc-settings.md#caps-per-device)).

**Measuring:**

- `GDL_FRAME_STATS=1` logs the time between frames every 600 frames, and a
  "frames shown" line for the pictures. `2` adds each frame over 50 ms and
  where the time went.
- nxlink passes only about 256 characters of arguments and drops the rest
  silently. Put the ones that matter first.

## Movies (gdl.nro)

The movies play through a static FFmpeg built with devkitA64
([movies.md](movies.md)). `movies = 0` under `[video]` skips them.

On a Switch OLED, handheld, the four movies tried dropped no pictures. Each
picture costs 1.2 to 1.5 ms of the 33 ms it has, and sound and picture stay
within 30 ms.

Not checked: docked, HOME during a movie, and a real button press to skip.

## The smoke test

`gdl_smoke` runs the whole platform layer with no game code and no game files. It
prints `gdl_smoke: PASS` or `gdl_smoke: FAIL (reason)` once, at frame 60. On the
PC it is the ctests `platform_smoke` and `platform_smoke_no_gl`.

| Part | What it does |
| --- | --- |
| Video | clears to blue, green and red, one second each, with a triangle, and reads the picture back |
| Pads | a square per port along the bottom: grey with no pad, yellow with one, white while A is held. The left stick moves it |
| Audio | a quiet tone, one second left, one second right |
| Screen and sleep | top right: cyan handheld, magenta docked, grey on the PC. The bar shows the screen's width, with a dot below per resume |
| Rumble | ZL and ZR drive the left and right motors, shown as two orange bars |
| Crash | minus and both stick clicks for one second, or `GDL_SMOKE_CRASH=<frame>` |
| Exit | plus and minus together, or `GDL_FRAMES` |

## Hardware checks

Send the smoke test from a computer to a launcher opened by title takeover (hold
R while starting a game). `sdmc:/switch/gdl/` must exist first:

```sh
nxlink -a <SWITCH_IP> -p gdl/gdl_smoke.nro -s build/switch/src/platform/smoke/gdl_smoke.nro
```

For the HOME and sleep checks, start it from hbmenu instead and read `gdl.log`
afterwards, because sleep drops the Wi-Fi. Those checks, docking and rumble need
a person at the console.

Results are from 2026-11-16, handheld, with no dock.

| # | Check | Pass when | Result |
| --- | --- | --- | --- |
| 1 | Starts, logs over nxlink | the log has `gdl: Switch start` and a GL 3.3 or later line | Pass |
| 2 | First picture | `gdl_smoke: PASS`, and the colours cycle with the triangle | Pass |
| 3 | Face buttons | bottom, right, left, top log `port 0 A`, `B`, `X`, `Y` | Pass |
| 4 | Audio | `audio: status 5`, and the tone changes sides | Pass |
| 5 | Exit | back to the launcher, and `exit-state.txt` says `clean` | Pass |
| 6 | Log with no nxlink | `gdl.log` has the same lines | Pass |
| 7 | Started from the Album | the log says `applet mode (small heap)` | Not run |
| 8 | Only real pads | one controller logs only `port 0 connected` | Pass. A second pad not tried |
| S1 | Screen at start | `screen handheld 1280x720`, cyan square | Pass |
| S2 | Dock and undock | the log and picture change to 1920x1080 and back, and the tone carries on | Not run |
| S3 | HOME and back | the log has a suspend and resume, or `frozen ... with no applet message`. The clock step is near 16667 us | Pass |
| S4 | Sleep and wake | the log has `woke from sleep`, picture and tone return, no crash | Not run |
| S5 | Rumble, Joy-Con attached | low buzz on ZL, high on ZR, both together on both | ZL and ZR pass. Both together felt like the low one only; the mix was changed since |
| S6 | Rumble, Joy-Con detached and Pro Controller | as S5 | Not run |
| S7 | Rumble over HOME | stops on HOME, starts again on return | Stops. The return needs a real pad held |
| S8 | Crash from the pad | the port's report names `crash_now`, its build id matches the ELF, and Atmosphère writes its own | Pass |
| S9 | Crash with nobody there | `GDL_SMOKE_CRASH=120` in `env.txt` gives the same | Pass |

If a crash writes no file, a debugger may be attached: it takes the crash
instead.

**The game itself** needs `gdl.nro` and the game files on the card. Start it from
hbmenu, or with `nxlink -s gdl.nro` to see the log live. Bring back `gdl.log`,
`missing.txt`, `exit-state.txt` and any `crash-*.txt`.
