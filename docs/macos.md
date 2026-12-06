# macOS on Apple Silicon

The game build that `gdl.nro`, pc64's `gdl.exe` and Linux's `gdl` are
(docs/pc64.md, docs/linux.md), for arm64 macOS with Apple clang: the same
decomp C units, `switch_skip.txt`, `patches.txt`, generated stubs, data
fill and forwarders, over the SDL2 + OpenGL platform layer (a 3.3 core,
forward-compatible request, which macOS answers with GL 4.1 on Metal).
Apple Silicon only; no Metal renderer; ad-hoc signed, no Developer ID.

| Build | Folder | The game code |
| --- | --- | --- |
| macOS (`gdl`, `-DGDL_GAME_C=ON` on an arm64 Mac) | `build/mac` | The decomp's C only; stubs for the rest, as on the Switch, pc64 and Linux |

Every Mac path is behind `GDL_MACOS` in CMake, `--toolchain darwin` in
`switch_stubs.py`, `macho` in `gamedata_sections.py`, or `__APPLE__` in C;
the Windows, Switch and Linux builds are unchanged.

## Build

The Command Line Tools (Apple clang, the macOS SDK), Ninja and Python 3
with the `capstone` module. CMake needn't be installed system-wide: a venv
with `pip install cmake capstone` does, with
`-DPython3_EXECUTABLE=<venv>/bin/python3`. SDL2 is built from source.

```sh
cmake -S . -B build/mac -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DGDL_GAME_C=ON -DGDL_DATA_AT_RUNTIME=ON -DGDL_FETCH_SDL2=ON
ninja -C build/mac
SDL_VIDEODRIVER=offscreen ctest --test-dir build/mac
```

The movies' FFmpeg is `build_ffmpeg.py --target macos` (CMake runs it the
first time): the pinned LGPL release with the same minimal configure as the
other targets, as arm64 dylibs for macOS 13 or newer, named
`@rpath/lib*.dylib`. gdl finds them in `lib/` next to itself
(`@executable_path/lib`, where `cmake --install` puts them) or, in the
build tree, where build_ffmpeg.py installed them. No Homebrew FFmpeg.
A Mac has no `ffmpeg` program for movie_decode's test clip, so CMake also
builds `--target tool`: the same release as a static `ffmpeg` with only
the WMV1/WMA v2 encoders, the ASF muxer and lavfi's sources, used through
`GDL_TEST_FFMPEG` and never shipped. `-DGDL_FFMPEG=OFF` builds without
movies.

`tools/ci.py` on a Mac runs the shared steps (guard, lint, unit tests,
generator, data units, the host build with SDL fetched, its ctest) and a
`mac` step: the game build in `build/ci-mac`, its ctest, with the disc a
headless 600-frame run (offscreen video) that must end as pc64's does,
and package_macos.py's app, signed ad hoc and verified, and
update_e2e_mac.py on that app (headless). `--no-mac` skips
it; `CMAKE=<venv>/bin/cmake` points ci.py at a cmake not on PATH.

## On screen

Three things differ from the PC in a window (measured in A1 on a 120 Hz
MacBook Pro screen):

- Apple's GL shows nothing (a black window) for a swap made while a
  framebuffer object is bound for drawing; Windows and Mesa drivers show
  the window's framebuffer whatever is bound. The present leaves the
  game's own framebuffer bound, so each swap binds the window's around it
  (`gdl_gl_swap_begin` and `gdl_gl_swap_end`, gl.c). A bound read
  framebuffer and the window's alpha don't matter (checked with a bare
  SDL2 program clearing the window red).
- Apple's GL (4.1 over Metal) has no buffer storage and waits for the GPU
  in each `BufferSubData`: 19 ms of draws a frame, which left no time for
  the frame in between (29.2 pictures a second). Vertices stream through
  unsynchronized maps instead, as on the Switch (`GDL_GFX_STREAM=map`, the
  Mac's default): 0.6 ms.
- Vsync is on by default (`vsync = 1`; version 6 of gdl.ini turns an older
  Mac file's 0 into 1): at 120 Hz a frame is four vblanks and each picture
  two, against about 54 pictures a second without.
- Frames are paced by the display's vblanks, as on the Switch: a
  CVDisplayLink (mac_vsync.c) stamps each one on the clock with its own
  time, and gives the refresh (8.3 ms at 120 Hz) for timer.c's vblank grid.
  A Mac swap waits for its vblank, unlike the Switch's, so a frame starts
  at the vblank nearest its frame end's swap, not the next one on. Timed
  from the swaps' returns instead, a held frame swapped just past its
  vblank cost the frame two more (50 ms), 10 to 20 frames in 600 in A1.
  Paced, A1's frames are 33.33 ms (worst 35 ms) and a settled stretch shows
  60.0 pictures a second, none late; the pictures still missing elsewhere
  are frames the interpolation makes no frame in between for (camera
  moves), in the same places with the old pacing.
- In a 1200x900 window (2560x1920 internally, 4x MSAA) the GPU takes about
  7 ms a frame, and without a render thread the held frame's swap holds
  the game's thread until its vblank, half way through the frame: the
  game's drawing and the GPU then have 16.7 ms, and a busy frame misses
  (50 ms frames, and held frames never shown, so no frame in between
  after them; 50 to 180 pictures in 600 in the first minutes of A1, where
  a headless run makes all but 0 to 37 frames in between).
  The render thread moves the GL work and the swaps to their own thread:
  frames 33.33 ms with none at 50 ms. The lead stays 3 ms there (timer.c).
- So a Mac's defaults are the render thread on (`[video] render_thread =
  1`, `GDL_RENDER_THREAD`; off by default on Windows and Linux) and an
  internal resolution of 3x (`scale = 3`, 1920x1440; the PC's default 0
  fits the window, 4x in a 1200x900 Retina one), with 4x MSAA as before.
  gdl.ini version 7 turns an older Mac file's `scale = 0`, the old default
  written out, into 3 once; a file without `render_thread` takes the
  default. The launcher recommends 3x on a Mac ("FOR THIS PC").

### Fullscreen and resizing

- Two fullscreens: **F11** and **Option+Return** (Alt+Enter) are SDL's
  desktop fullscreen, as on the PC; **Cmd+Ctrl+F**, the green button and
  the Window menu's item are the Mac's own, a Space of its own, which SDL
  doesn't flag. The game takes the window's state after each resize
  (`styleMask`'s full-screen bit, platform.c), so either way the pointer
  hides and the next toggle of either kind leaves it; F11 in the Mac's own
  fullscreen leaves it with the window's `toggleFullScreen:`. Cmd+Ctrl+F
  reaches the game only while SDL's fullscreen greys the menu item out,
  and then leaves it.
- A resize with the render thread hung the game for good: the render
  thread's swap after a resize updates the GL context on the main thread
  (SDL's `dispatch_sync`), while the main thread waited for the render
  thread's frame. Any fullscreen toggle or a drag of the window's edge did
  it. `SDL_HINT_MAC_OPENGL_ASYNC_DISPATCH` makes that update asynchronous.
- On a 14-inch MacBook Pro (3456x2234 Retina, notch): a 960x720 window
  draws 1920x1440; fullscreen is 3456x2168, below the notch (headless:
  the whole 3456x2234), auto widescreen 764 wide; back in the window,
  1920x1440 and 4:3 again.
- `GDL_FULLSCREEN_TEST=<secs>:<key|mac>,...` switches fullscreen at those
  times since start, `key` as an F11 press and `mac` as the green button,
  for checking it in a window without sending keys (macOS gives
  synthetic keys only to apps with Accessibility access).

## Run

As on Linux, from a scratch folder (a headless run's run files land in
`gdl-user/` there):

```sh
GDL_HEADLESS=1 SDL_AUDIODRIVER=dummy GDL_DISC_DIR=<the disc folder> \
GDL_FIXED_CLOCK=1 GDL_FRAMES=600 GDL_LOG=gdl.log build/mac/gdl
```

A headless run makes a hidden window for its GL context (GL 4.1 on Metal)
and renders for real, so `GDL_SHOT` captures work; it runs as a background
app (SDL's `SDL_HINT_MAC_BACKGROUND_APP`, set by platform.c when headless):
no focus, no Dock icon, no window on screen. `SDL_VIDEODRIVER=offscreen`
makes no window at all, and no GL, which is enough for runs that don't
draw (state hashes, netstate tests). The run files are pc64's and
Linux's (`GDL_LOG`, `exit-state.txt`, `missing.txt`, `fatal.txt`,
`crash-<UTC time>.txt`, `GDL_WATCHDOG`), in the settings folder
(`~/Library/Application Support/gdl-port/gdl/`) with `gdl.ini`; the
newest 5 crash and desync reports are kept. A crash report gives each
address as `gdl+0x<offset>`; `atos -o build/mac/gdl -l 0x100000000
0x<0x100000000 + offset>` names it. Use the build's own `gdl`: the app's
is stripped of local symbols. The app's game runs in the settings
folder, so a player's reports are in
`~/Library/Application Support/gdl-port/gdl/`. `GDL_CRASH_TEST=N` writes
to address 8 after frame N, as on the PC: SIGSEGV with ESR 0x92000046
and FAR 8, x0-x28, the frame-pointer chain and the backtrace, each
named by atos (`on_frame`, `gdl_platform_end_frame`, `GauntletMain`).

## The app

```sh
python3 tools/scripts/package_macos.py --build build/mac
```

writes `build/dist/Legacy Unbound.app` and `build/dist/legacy-unbound-macos-arm64.zip`
(`ditto -c -k --norsrc --keepParent`, the updater's asset). `--norsrc`
leaves out resource forks and extended attributes, so the zip has no
AppleDouble `._` entries and no `__MACOSX/`: a plain `unzip` would drop
those into the bundle and break its signature. The script checks the zip's
entries, then unzips it with `/usr/bin/unzip` into a temporary folder and
runs `codesign --verify --deep --strict` on that app; tools/release.py
refuses a Mac zip with `._` or `__MACOSX/` entries.

| In the app | What |
| --- | --- |
| `Contents/Info.plist` | `io.github.trailerparktycoon.legacy-unbound`, the build's version (0.0.0 for dev), `LSMinimumSystemVersion` 13.0, `LSApplicationCategoryType` public.app-category.games, `NSLocalNetworkUsageDescription` (macOS asks before LAN play), `CFBundleURLTypes` claiming `legacy-unbound:` invite links (docs/online.md) |
| `Contents/MacOS/gdl-launcher` | the app's executable |
| `Contents/MacOS/gdl` | the game, which the launcher starts |
| `Contents/Frameworks/` | FFmpeg's dylibs under their install names (`libavcodec.61.dylib`, ...), real files, no links |
| `Contents/Resources/` | `app.icns` (from `launcher/app.ico`'s PNGs), the licence texts (tools/release.py's list, SDL2's), FFmpeg's source tarball, `README-macos.txt` |

The executables get one RPATH, `@executable_path/../Frameworks`, and are
stripped of local symbols and their debug map (which names the builder's
object files); FFmpeg is configured with a neutral prefix for the same
reason (its libraries keep their configure line). The script refuses a
binary holding the builder's home path, and stages only its list: nothing
from `assets/` or `orig/`, no game file (ctest's `package_macos_selftest`
checks the list). Every binary is signed ad hoc (`codesign --sign -`),
inside out, then the bundle, and `codesign --verify --deep --strict` must
pass. Not notarized: see "The first open" below.

The player's disc goes next to the app, never inside it (that would break
its signature): `disc/` or `gdl.iso` in the same folder as
`Legacy Unbound.app`.

## The first open (Gatekeeper)

Checked on macOS 26.7 with the release zip as a browser leaves it: the
zip given Safari's `com.apple.quarantine` (`0083;<time>;Safari;<uuid>`)
and unzipped with ditto, so the app and every file in it carry it.

- `spctl --assess --type execute -vv` says `rejected`; `syspolicy_check
  distribution` flags the ad-hoc signature (a warning) and the missing
  notarization ticket (fatal). So macOS refuses the first open.
- Since macOS 15, right-click > Open no longer gets past that. The player
  double-clicks the app, clicks Done on "Not Opened", then System Settings
  > Privacy & Security > Security: Open Anyway, Open Anyway again and
  their password. On macOS 13 and 14 right-click > Open still works.
- `xattr -dr com.apple.quarantine <app>` instead: no prompt, and the app
  runs from its own folder (checked).
- **App Translocation**: a quarantined app that the Finder hasn't moved is
  run from a read-only copy under a random `/AppTranslocation/` folder.
  There it can't see the disc beside it, and its updates can't rename it.
  So the steps (README-macos.txt, README.md) have the player drag the app
  into the game's folder in the Finder before the first open, and the
  launcher says so if it finds itself translocated ("Move the app first";
  `GDL_FAKE_TRANSLOCATED=1` shows it).

Only a Developer ID signature and notarization would make the first open
a plain double-click.

## The launcher

- `lc_exe_dir` is the executable's folder (`_NSGetExecutablePath`): in the
  app, SDL's base path would be `Contents/Resources`.
- The game is `gdl` next to the launcher, in a build folder and in the
  app's `Contents/MacOS`. The disc is looked for next to the app
  (`lc_app_bundle`'s folder), or next to the launcher outside one.
- Play starts gdl with `posix_spawn`, its output in `last-run.log` in the
  settings folder, as on Linux. In the app the game runs in the settings
  folder (its run files land there too; nothing is written inside the
  bundle).
- **HD textures**: Make HD textures fetches Real-ESRGAN's macOS build
  (`realesrgan-ncnn-vulkan-20220424-macos.zip`, universal, MoltenVK
  inside) with `/usr/bin/curl` and ditto, and sets its execute bit (the
  zip doesn't keep it); 4x-UltraSharp as on the PC. In the app it goes to
  `upscaler/` in the settings folder, never into the bundle (that breaks
  the signature, an update replaces it, and a translocated app is
  read-only).
- It calls the machine a Mac ("Fan-made Mac port", "THIS MAC" on the HD
  textures page), and the game's save screens say "Mac HardDisk" and
  "your Mac" (button_words.c).
- Its borderless window draws the Mac's own controls: close, minimise
  and zoom as the three lights at the top left, their glyphs shown while
  the pointer is over them, and Cmd+Q, Cmd+W and Cmd+M. The screenshot
  test's `home-caption` state shows them hovered.

## Updates

A release carries the Mac app as one asset, `legacy-unbound-macos-arm64.zip`
(launcher/lc_update.h, `LC_MAC_ASSET`), listed in SHA256SUMS like the
rest. HTTP is the SDK's libcurl (`GDL_HAVE_CURL`). `update apply`
downloads and checks the zip into `.legacy-unbound-update/` beside the app
(the same volume), unpacks it with ditto, then renames the running app to
`Legacy Unbound.app.old` and the new one into its place, putting the old
one back on any failure; the bundle is renamed, never written into, so
its signature stays whole. The GUI then starts the new app's launcher
(`posix_spawn`), and its first start removes the `.old` app and any
staging left behind. A build folder never updates ("updates are for the
app").

`tools/release.py --version X --mac-zip build/dist/legacy-unbound-macos-arm64.zip`
stages the zip beside the PC's and the Switch's files, with its
SHA256SUMS line. It checks the zip first: only `Legacy Unbound.app/`, no
game file type inside, the Info.plist at version X and both executables
carrying `GDL_VERSION=X` (package a build configured with
`-DGDL_VERSION=X`). It is the one `.zip` the allow-list takes.

`tools/scripts/update_e2e_mac.py --app "build/dist/Legacy Unbound.app"
--work scratch/upd-e2e` runs the updater against
`tools/update_mock_server.py` on localhost, headless: a dev build never
asks; check sees v1.1.0; a bad hash changes nothing and leaves nothing;
notify mode only names the page; apply swaps in the 1.1.0 app with a
valid signature, the old one aside; the next start removes it; no token
is sent.
With `--gui` it drives the launcher's window instead (a few seconds on
screen): `GDL_UPDATE_TEST_APPLY=1` stands in for clicking Update, and the
window's own restart must start the new app's launcher, which removes the
`.old` app. Its output goes to a file, not a pipe: the new launcher
inherits it.

## How it differs from Linux

- **Compiler flags** are the Switch's: `-ffp-contract=off -fwrapv
  -fsigned-char -fno-omit-frame-pointer`. Apple clang has no
  `-fpermissive`, so gdl_game turns the same mismatches (implicit
  declarations and ints, pointer and int conversions) back into warnings
  one by one. `_FORTIFY_SOURCE=0`: the SDK otherwise makes `sprintf`,
  `strncpy` and the rest macros, which break the game's prototypes.
- **Stubs**: `switch_stubs.py link --toolchain darwin` drops Mach-O's
  leading underscore from `nm`'s names, and takes what libSystem, libc++
  and libc++abi export from the SDK's `.tbd` stubs (every document in
  them) and `libclang_rt.osx.a`. The forwarders are Mach-O arm64
  (`.globl _x` / `_x: b _gdl_x`). Stubs are weak, so a real definition
  wins without `--allow-multiple-definition`. datafill_table.c names the C
  library's functions through asm labels (`gdl_ds_exit` for `_exit`):
  clang won't declare a builtin as `char[]`.
  `--override` names the libraries gdl links ahead of the stubs
  (gdl_movie_play's `PlayVQMovie`, the statehash library's `gdl_wt_mark`):
  GNU ld takes theirs first, but Apple's would keep the weak stub (one
  stub needed loads stubs.c's whole object, and then nothing is left
  for those libraries to supply). Their names get no stub in gdl, and a
  placeholder in forward_check.c for gdl_game_link.
- **One definition per name**: Apple's linker stops on a duplicate, and
  the decomp defines some names in several units (adstream's helpers,
  vsprintf's `cvt`). `tools/scripts/macho_first_wins.py` marks every
  definition after the first weak in libgdl_game.a, so the first in
  archive order wins, as GNU ld's `--allow-multiple-definition` does.
- **Whole archive**: `-force_load` in place of `--whole-archive`.
- **No `--wrap`** in Apple's linker: the node-tree trace
  (`GDL_TRACE_MBTREE`), the watchdog's MBEndFrame breadcrumb and
  `GDL_WRITE_TRACK` are off (the last stops the configure). The watchdog
  itself runs.
- **Game sections for rollback**: `gamedata_sections.py macho` renames
  `__DATA,__data` to `__gdl_data`, and `__bss` and `__common` (clang's
  external zero-initialised data) to `__gdl_bss`, in the objects' section
  headers in place; the sound engine's and texture manager's go to
  `__gdl_side_data` / `__gdl_side_bss`. netstate.c finds them with
  `getsectiondata`.
- **Crash report**: `src/game/mac_crash.c`, linux_crash.c with arm64
  registers (pc, lr, x0-x28, fp, sp, ESR and FAR) and the frame-pointer
  chain. Nothing to reserve below 4 GB: an arm64 executable's
  `__PAGEZERO` is the whole low 4 GB, so a pointer cut to 32 bits faults.
- **Rollback's page protection** (`GDL_WT_PROTECT=1`, netstate_wp.c):
  `mprotect` with the kernel's 16 KB pages (`getpagesize`), each one
  logged as four of the undo log's 4 KB pages, and a handler for SIGBUS
  (what macOS raises for a store to a read-only page) and SIGSEGV that
  takes a data abort with WnR set (ESR EC 0x24/0x25, bit 6). Off by
  default, as on the PC.
- **x87math's test** compares acos(0.3) with the host libm within 1 ulp:
  Apple's is 1 ulp from glibc's. The bit-exact checks are as they were.

## Parity checks (2026-11-28)

On a 14-inch MacBook Pro (M5 Pro, macOS 26.7), against what the PC does:

| | Result |
| --- | --- |
| Widescreen | 4:3, 16:9 and 21:9 in A1 (headless, Retina sizes 1920x1440, 2560x1440, 3360x1440): Hor+, the HUD 4:3 and centred |
| Fullscreen | on and off with F11, the green button and Cmd+Ctrl+F's path, back to the same window, in a window (`GDL_FULLSCREEN_TEST`); fixed: the resize hang, the green button's state |
| Saves | a new game saved from Manage Character > Save to slot 0 (`U/000000000030/Game.xsv`, 10,888 bytes: signature and player), quit, then New/Load > Load lists "A" and loads the Sorceress |
| Data at runtime | the packaged app's gdl with an empty user folder: 7,214 values from the disc's default.xbe into 202 units, clean exit; package_macos.py and release.py refuse a build without `GDL_DATA_AT_RUNTIME` |
| Crash report | `GDL_CRASH_TEST`: above |
| HD textures | a 2x pack from the disc (`texpack build switch`) with a stand-in upscaler (a 4x nearest-neighbour resize, not Real-ESRGAN): 22,065 textures, 691.5 MB, 1 min 59 s, 290 MB at most; in A1 252 from the pack, decoded from BC7 to RGBA8 (Apple's GL has none), 31 MB on the GPU, +55 MB resident; the 3 not in it are the pixel fonts the picks leave out |
| Updates | update_e2e_mac.py, both ways (`--cli` and `--gui`): PASS |
| Online | the public server takes a Mac host (no version error); host and joiner on one Mac, direct and relayed only (`GDL_NET_RELAY_ONLY`): MATCH, 3,000 frames; paced and relayed, round trip 58 ms, 2 rollbacks, no desync; a windowed host 58.7 pictures a second (two per 34 ms frame) |
| Gatekeeper | above |

netrun.py's and lobbyrun.py's one-console reference run differs from the
session at frame 803 (the RNG seed first), LAN and online alike, where
host and joiners always match. The PC's does the same at this commit, so
it isn't the Mac's (it isn't the render thread, vsync or the relay
either).

## Plan

1. First build (this change): the game links, ctest passes, and a
   headless run starts up to the disc check.
2. A run with the owner's disc: boot, title, a level, headless first, then
   a window at GL 4.1; the state hash against pc64, the Switch and Linux
   (docs/statehash.md) for the same inputs.
3. Movies: `build_ffmpeg.py --target macos` (done, above).
4. Packaging: the ad-hoc signed app and its zip (done, above), as an extra
   beta build. No game data in it.
