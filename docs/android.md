# Android

The game build that `gdl.nro`, pc64's `gdl.exe`, Linux's and the Mac's
`gdl` are (docs/pc64.md, docs/linux.md, docs/macos.md), for arm64 Android:
the same decomp C units, stubs, data fill and forwarders, over the SDL2
platform layer with OpenGL ES 3.2, as `libmain.so` in an APK. Controller
first; touch controls aren't there yet.

| | |
| --- | --- |
| Package | `org.legacyunbound.game` |
| ABI | arm64-v8a only |
| Android | 7.0 (API 24) or newer, OpenGL ES 3.2 (`glEsVersion 0x00030002`) |
| APK | about 6.4 MB (debug, `libmain.so` 4.8 MB, `libSDL2.so` 1.4 MB) |
| SDL2 | release-2.32.10, `libSDL2.so`, its own `SDLActivity` Java |
| Pages | linked for 16 KB pages (`-z max-page-size=16384`), loads on 4 KB ones |
| Signing | the release key for releases (below), Gradle's debug key otherwise |

Every Android path is behind `GDL_ANDROID` in CMake (set when the NDK's
toolchain file sets `ANDROID`), `--toolchain android` in
`switch_stubs.py`, or `__ANDROID__` and `GDL_GLES` in C; the Windows,
Switch, Linux and Mac builds are unchanged.

## Not yet on Android

- Touch controls.
- Starting again after a netplay session (`net_title.c`): the game closes
  instead.

## Release builds

`android.py build --release --version 1.2.3` builds the players' APK,
`app-release.apk`: `versionName` 1.2.3, `versionCode` 10203 (each release
installs over the one before), `GDL_VERSION` in `libmain.so`, and signed
with the release key, or refused. The key is outside every repository:
`GDL_ANDROID_KEYSTORE` names the keystore and
`GDL_ANDROID_KEYSTORE_PASSWORD_FILE` a file holding only its password (alias
`legacy-unbound`, RSA 4096, PKCS12). On the Mac they are
`~/legacy-unbound-keys/android-release.jks` and `.password` beside it, both
mode 600. Losing the key means a new app that can't update the old one:
keep a backup of both files offline. Debug builds use Gradle's debug key.

The APK carries the licence texts in `assets/licences/` (release.py's list,
and SDL2's); FFmpeg's source goes in the release beside it. release.py
checks the APK: its name, `libmain.so` of the version, arm64 only, the
licence texts, no game file, and the data scan of `libmain.so`.

## Updates and changing the disc

The app updates itself from the releases (docs/updater.md, "Android"). Checked
on the RG552 against `tools/update_mock_server.py` (debug builds 1.2.3 and
1.2.4, the feed through `adb reverse`; debug builds allow plain HTTP to
127.0.0.1 only, `src/debug`): the offer, the download through the feed's
redirect, the SHA256SUMS check and Android's "allow installs from this app"
prompt. The install itself waits on that setting, which is the player's to
turn on.

A long press on the app's icon has **Change game files** (shortcuts.xml),
which asks again. A picked image then wins over a copied folder; a newly
copied folder replaces the old one and forgets the image.

## Movies

`build_ffmpeg.py --target android --ndk <NDK>` (CMake runs it the first
time, with the NDK it builds with): the pinned LGPL release with the same
decoders-only configure as the other targets, as shared libraries for API
24 linked for 16 KB pages. configure's android target names them
`libavcodec.so` and so on, unversioned, as Android loads them; they go
beside `libmain.so` and into the APK's `lib/arm64-v8a` (about 1.9 MB). On
the RG552 the Midway logo played with one picture dropped, 0.8 ms decoding
and 1.3 ms converting a picture, sound and picture within 32 ms. A build
tree configured before this has `GDL_FFMPEG=OFF` in its cache: delete
`android/app/.cxx` once.

## Run files and crashes

In the app's internal files folder, with `gdl.ini` (`adb shell run-as
org.legacyunbound.game ls files`): `gdl.log` (or `GDL_LOG`),
`exit-state.txt` ("clean" at a normal exit), `missing.txt`, `fatal.txt`,
and `crash-<UTC time>.txt` for a fatal signal on any thread
(android_crash.c): the signal, the address, the registers, the frame
records and the unwinder's call chain, each address as `gdl+0x<offset>` in
`libmain.so`. `llvm-addr2line -f -C -e` the unstripped `libmain.so` in
`android/app/build/intermediates/cxx/` names them (GDL_CRASH_TEST=N
checked on the RG552: `gdl_platform_end_frame`, `GauntletMain`,
`gdl_game_main`, `SDL_main`). Android's own handler runs after it, so
the tombstone and the logcat backtrace are there as for any app.

At exit, libc ran every library's static destructors while Android's own
UI threads still ran, and one aborted on a mutex they had destroyed
(`FORTIFY: pthread_mutex_lock called on a destroyed mutex`, SIGABRT in
`hwuiTask0`), logged as a crash on every Quit. main.c's first exit handler
now ends the process with `_exit` once the game's own handlers have run
(its files written); the exit status isn't kept.

## Build

The Android SDK with platform-tools, NDK r27 or newer and
`platforms;android-35`; JDK 17; CMake and Ninja on PATH (the host's, not
the SDK's); Python with `capstone` for the generators.

```sh
brew install --cask temurin@17 android-commandlinetools
export ANDROID_HOME=/opt/homebrew/share/android-commandlinetools
yes | sdkmanager --licenses
sdkmanager "platform-tools" "platforms;android-35" "build-tools;35.0.0" \
  "ndk;27.2.12479018" "emulator" "system-images;android-35;google_apis;arm64-v8a"
avdmanager create avd -n gdl35 -k "system-images;android-35;google_apis;arm64-v8a" -d pixel_6

python3 tools/scripts/android.py build --python <venv>/bin/python3
```

`android.py build` writes `android/local.properties`, fetches Gradle
(pinned, SHA-256 checked) into `build/gradle` unless `gradle` is on PATH,
and runs `assembleDebug` in `android/`. Gradle clones SDL2's pinned tag
into `android/build/` once; CMake builds `libSDL2.so` from that checkout
and Gradle compiles its Java, so the two always match. The APK is
`android/app/build/outputs/apk/debug/app-debug.apk`.

## Renderer: OpenGL ES 3.2 (3.0 and 3.1 where that's all there is)

`GDL_GLES` (Android only) switches the desktop GL 3.3 core renderer to
ES 3.2 at compile time. Every function and constant in `gdl_gl.h` exists
in ES 3.2 with the same number, so the differences are few:

- The context: ES 3.2 and 8-bit color (platform.c).
- `glDepthRange` and `glClearDepth` take floats in ES (`glDepthRangef`,
  `glClearDepthf`): the loader puts shims taking doubles in the table
  (glload.c).
- Shaders: `#version 320 es` and `highp` defaults for floats, ints and
  samplers (d3d_shader.c); the generated GLSL is otherwise the same.
- `glReadPixels`: ES only promises RGBA bytes, so the window read and
  `GDL_SHOT` read RGBA and pack to RGB (gl.c, entry.c).
- Below ES 3.2 (the emulator: ES 3.0 on a Mac's GPU, 3.1 with SwiftShader)
  the context falls back to 3.0 and the shaders say `#version 300 es` or
  `310 es`. `glDrawElementsBaseVertex` comes only from
  `GL_OES/EXT_draw_elements_base_vertex` there, else the indices are
  rebased on the CPU: EGL returns a pointer for any name, so the core
  name "loaded" on ES 3.0 and drew nothing at all (a black screen with no
  GL error). `GL_CLAMP_TO_BORDER` without the extension clamps to the edge.
  The manifest still asks for ES 3.2; the fallback is for the emulator.
- GL errors are logged at frame end, the first 20 (`gdl: GL error`).
- Already handled at run time: no `GL_ARB_buffer_storage` (ES's is the EXT
  one), so vertices stream through `glMapBufferRange` as on the Mac; BC7
  falls back to the CPU decode where `GL_COMPRESSED_RGBA_BPTC_UNORM` is
  refused; anisotropic filtering only with the extension.

## The disc and the files

| Where | What |
| --- | --- |
| `Android/data/org.legacyunbound.game/files/disc` (external) | the player's extracted disc, or `gdl.iso` beside it; adb can write here |
| the app's internal files folder | `gdl.ini`, saves, generated data (SDL's pref path), the run files (`gdl.log`, `exit-state.txt`, ...): the game's working folder |

The app starts in DiscActivity, which looks for the game files there and
otherwise asks for them with Android's own picker (a pad drives both: the
D-pad moves, A picks):

- **Disc image**: an `.iso` anywhere on the device, used where it is. The
  app keeps Android's permission to it (`takePersistableUriPermission`)
  and opens it at each start; it must be a file on the device (a cloud
  folder's stream can't be read at random places) and an Xbox image (the
  XDVDFS magic, checked before the game starts). The game reads it through
  the descriptor: `GDL_DISC_IMAGE=fd:N`, each handle a `funopen` FILE of
  its own reading with `pread` (xiso.c).
- **Folder**: the extracted disc's folder, copied once into `disc/`
  (through `disc.part`, so a copy cut short is never taken for the disc);
  it must hold `default.xbe`.

Files read out of an image go through temporary files (file.c's
`temp_file`): in `TMPDIR`, the app's cache folder, since Android 9's
`tmpfile()` only tries `/data/local/tmp`. That also fixed the button-word
copies of the game's text files, which had silently failed.

Checked on the RG552 with a test image and folder holding only
`default.xbe`: both picked with the D-pad and A, the data filled from the
image through its descriptor, the folder copied and found.

For development, adb is quicker:

```sh
python3 tools/scripts/android.py install
python3 tools/scripts/android.py push-disc          # assets/disc, or --disc <folder>
adb shell run-as org.legacyunbound.game cat files/gdl.log
```

## Test runs

The intent's `env` extra sets the game's settings before it starts, as
environment variables do on the PC (GameActivity.java):

```sh
adb shell am start -n org.legacyunbound.game/.GameActivity \
  --es env "GDL_FIXED_CLOCK=1;GDL_FRAMES=600"
```

`android.py run` does that, waits for the game to stop and copies its run
files back. The statehash check of docs/statehash.md:

```sh
python3 tools/scripts/android.py run --out build/android-run --push tools/scripts/lockstep_pad.txt \
  --env GDL_HEADLESS=1 --env SDL_AUDIODRIVER=dummy --env GDL_FIXED_CLOCK=1 \
  --env 'GDL_PAD_SCRIPT=$EXT/lockstep_pad.txt' --env GDL_STUBS=continue \
  --env GDL_START_WAVE=0x100 --env GDL_STATEHASH=statehash.txt --env GDL_FRAMES=11300
python3 tools/scripts/statehash_diff.py build/android-run/statehash.txt <pc64 run>/statehash.txt
```

## Phones and handhelds

Android handhelds (Anbernic, Retroid, AYN, Ayaneo) are first-class
targets, not just phones.

- Landscape only, either way up (`SDL_HINT_ORIENTATIONS`; SDLActivity
  otherwise lets a resizable window turn portrait whatever the manifest
  says), and the whole screen, immersive.
- Back is trapped (`SDL_HINT_ANDROID_TRAP_BACK_BUTTON`): many handhelds
  send it for a pad's B too, and it would close the activity.
- No touchscreen required (`android.hardware.touchscreen`
  `required=false`); the start screen and the game are driven by a pad.
- Built-in pads reach the game through SDL's GameController, as on the
  other builds; each one opened is logged (`gdl: pad: player N's
  controller is ...`). Anbernic's `joy2touch` (its pad-to-touchscreen
  mapper) shows up as a second pad that repeats the built-in one and was
  listed first, taking player 1: it is skipped (pad.c).
- Face buttons go by position, as on every platform: the bottom one is
  the Xbox's A, the right B, the left X, the top Y, whatever the labels.
  Most Android pads report that way already. Built-in pads whose key layout
  follows the printed letters are listed in pad.c (`label_ab_pads`, by
  vendor, product and name), and their A and B are swapped in SDL's own
  mapping for the device (`SDL_GameControllerAddMapping`), so the game,
  the menus and the button pictures all agree. The RG552 (vendor 0x484b,
  product 0x1101, `retrogame_joypad`, Nintendo-style labels with A on the
  right) is the first: its key layout gives the right button BUTTON_A and
  the bottom BUTTON_B, so pressed by label A, B, X, Y came in as A, B, Y, X;
  only A and B needed swapping. The log says so (`gdl: pad: ...: A and B
  swapped to go by position`).
- Screen shapes: `[video] aspect = auto` draws at the screen's own shape
  (up to 32:9) and letterboxes the rest, as in a window on the PC. On the
  emulator with `adb shell wm size`:

| Screen | Shape | Drawn | Internal |
| --- | --- | --- | --- |
| 640x480 | 4:3 | 640x480 | 1x |
| 1024x768 | 4:3 | 640x480 | 2x |
| 2160x1440 | 3:2 | 720x480 | 3x |
| 1920x1152 (RG552) | 5:3 | 800x480 | 3x |
| 1920x1080 | 16:9 | 852x480 | 3x |
| 2400x1080 (phone) | 20:9 | 1064x480 | 3x |

The game's own 2D screens (title, menus) stay 4:3 and are pillarboxed;
3D scenes widen.

## On an Anbernic RG552

Android 9 (API 28), RK3399 (2 big Cortex-A72 cores, 4 A53), Mali-T860 with
OpenGL ES 3.2 (driver r18p0, no `GL_EXT_buffer_storage`, no anisotropic
filtering), 1920x1152 (5:3), 4 GB. Reached over adb on Wi-Fi (`adb tcpip
5555` once over USB, then `adb connect <ip>:5555`). Copying the disc over
its Wi-Fi ran at about 130 KB/s; over USB, 16 MB/s.

- Vertex streaming: Mali drivers copy a whole buffer when one the GPU
  still reads is written ("ghosting"). Through the 16 MB ring with
  `BufferSubData` GPU memory grew by about 1.8 GB in ten seconds of A1's
  loading and Android's low-memory killer stopped the game; mapped with
  an invalidate bit (`GDL_GFX_STREAM=map`) a driver thread spent all its
  time copying, 3 pictures a second. Android's default is
  `GDL_GFX_STREAM=append` (gl_d3d.c): unsynchronized maps, with no
  invalidate bit, of ring ranges nothing has used since the ring was last
  orphaned, and the whole ring orphaned (`BufferData`) when it wraps.
  Nothing is copied and memory stays flat. `orphan` (each draw's bytes in a
  buffer of their own) also works, at about 32 us a GL submit against 23.
- Defaults on Android (config.c): 1x, no MSAA, no anisotropy, vsync on,
  the render thread on. Measured in A1 (lockstep pad, SurfaceFlinger's
  present times):

| Settings | Game frames | Pictures a second |
| --- | --- | --- |
| 3x, 4x MSAA (the desktop's) | about 10 a second | under 10 |
| 2x, no MSAA, no render thread | 28 a second | 28 |
| 2x, no MSAA, render thread | 28 a second, 128 of 300 late | 40 |
| 1x, no MSAA, render thread, `orphan` | 29.4 a second, steady | 57 (worst 33 ms) |
| 1x, no MSAA, render thread, `append` (the default) | 30.0 a second | 59.2 (95% within 16.8 ms) |

  At 2x the GPU's fill rate is the limit; at 1x the render thread
  (29 ms a game frame for the game's picture and the one in between;
  about 220 GL submits each after batching). The game thread spins on
  the clock between frames, and on the RK3399 every `clock_gettime` enters
  the kernel: about half its samples in simpleperf, but on a core of its
  own.
- Buttons, sound and leaving with Home then coming back all work.

## The emulator

`-gpu host` on a Mac gives ES 3.0 over Metal; `-gpu swiftshader_indirect`
gives ES 3.1 in software (slower, closer to a real driver). Both draw the
game with the fallback above. A test AVD: `avdmanager create avd -n gdl35
-k "system-images;android-35;google_apis;arm64-v8a" -d pixel_6`; other
shapes with `adb shell wm size WxH` (and `wm size reset`).

## Rollback's write tracking

`GDL_WT_PROTECT=1` (netstate_wp.c) works as on 64-bit Linux, with the
fault's ESR read from the signal frame's `esr_context` record (arm64 has
no page-fault error code), and the kernel's page size read with
`sysconf(_SC_PAGESIZE)`: 4 KB or 16 KB on Android.
