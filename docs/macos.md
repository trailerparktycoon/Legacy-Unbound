# macOS on Apple Silicon

The Mac build is the same game build as the Switch, 64-bit Windows and Linux
([pc64.md](pc64.md), [linux.md](linux.md)), for arm64 macOS with Apple clang.
It draws with OpenGL 4.1, which macOS runs on Metal.

- Apple Silicon only. There is no Metal renderer.
- The app is signed ad hoc, with no Developer ID, so it isn't notarized.
- Mac-only code is behind `GDL_MACOS` in CMake, `--toolchain darwin` in
  `switch_stubs.py`, `macho` in `gamedata_sections.py`, or `__APPLE__` in C.

## Build

You need the Command Line Tools, Ninja, CMake, and Python 3 with `capstone`. A
venv works for the last two: `pip install cmake capstone`, then pass
`-DPython3_EXECUTABLE=<venv>/bin/python3`. SDL2 is built from source.

```sh
cmake -S . -B build/mac -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DGDL_GAME_C=ON -DGDL_DATA_AT_RUNTIME=ON -DGDL_FETCH_SDL2=ON
ninja -C build/mac
SDL_VIDEODRIVER=offscreen ctest --test-dir build/mac
```

**FFmpeg.** CMake runs `build_ffmpeg.py --target macos` the first time. It
builds the pinned LGPL release as dylibs for macOS 13 or newer; Homebrew's isn't
used. CMake also builds a small `ffmpeg` program (`--target tool`) that makes a
test clip and is never shipped. `-DGDL_FFMPEG=OFF` builds without movies.

**CI.** On a Mac, `tools/ci.py` runs the shared steps and a `mac` step: the game
build in `build/ci-mac`, its ctest, a 600-frame headless run with the disc, the
packaged app and its updater. `--no-mac` skips it. Set `CMAKE=<path>` if cmake
isn't on PATH.

## Run

From a scratch folder, since a headless run writes to `gdl-user/` there:

```sh
GDL_HEADLESS=1 SDL_AUDIODRIVER=dummy GDL_DISC_DIR=<the disc folder> \
GDL_FIXED_CLOCK=1 GDL_FRAMES=600 GDL_LOG=gdl.log build/mac/gdl
```

- **Headless runs** draw for real into a hidden window, so `GDL_SHOT` works.
  They take no focus and show no Dock icon.
- **`SDL_VIDEODRIVER=offscreen`** makes no window and no GL. That is enough for
  runs that don't draw, such as state hashes.
- **Run files** (`GDL_LOG`, `exit-state.txt`, `crash-*.txt` and the rest) are
  pc64's. For a player they are in
  `~/Library/Application Support/gdl-port/gdl/`, with the newest 5 crash and
  desync reports.

**Reading a crash report.** Each address is `gdl+0x<offset>`. Name it with the
build's own `gdl`, since the app's is stripped:

```sh
atos -o build/mac/gdl -l 0x100000000 0x<0x100000000 + offset>
```

`GDL_CRASH_TEST=N` crashes on purpose after frame N, to check the report.

## On screen

What differs from the PC, and why:

- **Swaps:** Apple's GL shows a black window if a framebuffer object is bound
  for drawing at the swap. Each swap binds the window's own around it
  (`gdl_gl_swap_begin` and `gdl_gl_swap_end`, gl.c).
- **Vertices:** Apple's GL waits for the GPU in every `BufferSubData`, which
  took 19 ms a frame. Vertices stream through unsynchronized maps instead
  (`GDL_GFX_STREAM=map`, the Mac's default), which takes 0.6 ms.
- **Frame pacing:** frames follow the display's vblanks, as on the Switch. A
  CVDisplayLink (`mac_vsync.c`) times each one. A Mac swap waits for its vblank,
  so a frame starts at the vblank nearest its swap.
- **Render thread:** without one, the swap of the picture in between holds the
  game for half a frame, and busy frames miss.

So a Mac's defaults are vsync on, the render thread on and an internal
resolution of 3x (1920x1440). With them A1 runs at a steady 60 pictures a
second on a 120 Hz MacBook Pro.

### Fullscreen and resizing

There are two kinds of fullscreen:

- **F11** and **Option+Return** use SDL's, as on the PC.
- **Cmd+Ctrl+F**, the green button and the Window menu use the Mac's own, in a
  Space of its own.

SDL doesn't know about the second kind, so the game reads the window's state
after each resize (platform.c). Either way the pointer hides, and the next
toggle of either kind leaves fullscreen. The picture stays below the notch.

`SDL_HINT_MAC_OPENGL_ASYNC_DISPATCH` is set because a resize with the render
thread otherwise hangs: each thread waits for the other.

`GDL_FULLSCREEN_TEST=<secs>:<key|mac>,...` switches at those times without
sending keys: `key` as F11, `mac` as the green button.

## The app

```sh
python3 tools/scripts/package_macos.py --build build/mac
```

This writes `build/dist/Legacy Unbound.app` and
`build/dist/legacy-unbound-macos-arm64.zip`.

| In the app | What |
| --- | --- |
| `Contents/Info.plist` | the bundle id, version, macOS 13.0 minimum, the local network prompt, and the `legacy-unbound:` invite links ([online.md](online.md)) |
| `Contents/MacOS/gdl-launcher` | the app's executable |
| `Contents/MacOS/gdl` | the game, which the launcher starts |
| `Contents/Frameworks/` | FFmpeg's dylibs, as real files with no links |
| `Contents/Resources/` | the icon, licence texts, FFmpeg's source and `README-macos.txt` |

The script checks what it makes:

- It stages only its list, with no game files (ctest `package_macos_selftest`).
- It strips local symbols and refuses a binary that holds the builder's home
  path.
- It signs every binary ad hoc, inside out, then the bundle.
- It zips without resource forks, since a plain `unzip` would put those in the
  bundle and break the signature. Then it unzips the result and verifies the
  signature again.

**The disc** can be anywhere except inside the app, which would break the
signature. A `disc/` folder or an image beside the app is found without asking.

## The first open (Gatekeeper)

macOS refuses the first open of a downloaded copy, because the app isn't
notarized. The player's steps are in the [README](../README.md#play-on-a-mac).

- **macOS 15 and later:** right-click > Open no longer works. It takes **Open
  Anyway** in System Settings > Privacy & Security.
- **macOS 13 and 14:** right-click > Open still works.
- **For testing:** `xattr -dr com.apple.quarantine <app>` skips the prompt.

**App Translocation.** macOS runs a quarantined app that the Finder hasn't moved
from a read-only copy in a random folder. There it can't see a disc beside it or
update itself. So the steps have the player drag the app to its own folder
first, and the launcher says "Move the app first" if it finds itself there.
`GDL_FAKE_TRANSLOCATED=1` shows that message.

## The launcher

- It finds its own folder with `_NSGetExecutablePath` (`lc_exe_dir`), since
  SDL's base path would be `Contents/Resources`.
- Play starts `gdl` from beside it. In the app, the game runs in the settings
  folder, so nothing is written inside the bundle.
- **HD textures** uses Real-ESRGAN's macOS build, downloaded to `upscaler/` in
  the settings folder.
- Its window draws the Mac's own close, minimise and zoom buttons, and takes
  Cmd+Q, Cmd+W and Cmd+M.

## Updates

The Mac's release asset is `legacy-unbound-macos-arm64.zip`. An update:

1. Downloads and checks the zip in `.legacy-unbound-update/` beside the app.
2. Unpacks it with ditto.
3. Renames the running app to `Legacy Unbound.app.old` and moves the new one
   into its place. Any failure puts the old one back.
4. Starts the new launcher, which removes the `.old` app and the leftovers.

The bundle is only ever renamed, never written into, so its signature stays
whole. A build folder never updates.

`tools/release.py --version X --mac-zip <zip>` stages the zip for a release. It
checks the version, the contents and that no game file is inside. Build with
`-DGDL_VERSION=X` first.

To test the updater against a local mock server:

```sh
python3 tools/scripts/update_e2e_mac.py --app "build/dist/Legacy Unbound.app" --work scratch/upd-e2e
```

`--gui` drives the launcher's window instead, for a few seconds on screen.

## How it differs from Linux

- **Compiler:** the flags are the Switch's (`-ffp-contract=off -fwrapv
  -fsigned-char -fno-omit-frame-pointer`). Apple clang has no `-fpermissive`, so
  the same mismatches are turned back into warnings one by one.
  `_FORTIFY_SOURCE=0` keeps the SDK from turning `sprintf` and others into
  macros.
- **Stubs:** `switch_stubs.py link --toolchain darwin` handles Mach-O names and
  reads the SDK's `.tbd` files. Stubs are weak, so a real definition wins.
  `--override` names the libraries gdl links ahead of them, which Apple's linker
  would otherwise skip.
- **Duplicate names:** Apple's linker stops on them, and the decomp has some.
  `macho_first_wins.py` marks every definition after the first weak.
- **Whole archive:** `-force_load` instead of `--whole-archive`.
- **No `--wrap`:** `GDL_TRACE_MBTREE`, `GDL_WRITE_TRACK` and the watchdog's
  MBEndFrame breadcrumb aren't available. The watchdog itself runs.
- **Rollback's sections:** `gamedata_sections.py macho` renames the game's data
  sections in the object files, and netstate.c finds them with
  `getsectiondata`.
- **Rollback's page protection** (`GDL_WT_PROTECT=1`, off by default): the
  kernel's pages are 16 KB, so each is logged as four of 4 KB. macOS raises
  SIGBUS for the write.
- **Crash report:** `src/game/mac_crash.c`. The low 4 GB is never mapped on
  arm64, so a pointer cut to 32 bits faults by itself.
- **x87 math test:** acos(0.3) may differ from the host's by 1 ulp, since
  Apple's library does from glibc's.

## What has been checked

On a 14-inch MacBook Pro (M5 Pro, macOS 26.7), 2026-11-28, against the PC. All
of these passed:

| | How |
| --- | --- |
| Widescreen | 4:3, 16:9 and 21:9 in A1 |
| Fullscreen | F11, the green button and Cmd+Ctrl+F, on and off |
| Saves | a new character saved, then loaded after a restart |
| Data at runtime | the packaged app with an empty user folder |
| HD textures | a full 2x pack built and loaded, with a stand-in for the upscaler |
| Updates | `update_e2e_mac.py`, with and without `--gui` |
| Online | direct and relayed games on the public server, with matching state hashes |
| Gatekeeper | the release zip, quarantined as Safari does it |
