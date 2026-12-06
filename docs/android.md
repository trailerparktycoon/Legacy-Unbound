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
| Signing | Gradle's debug key; no release keystore yet |

Every Android path is behind `GDL_ANDROID` in CMake (set when the NDK's
toolchain file sets `ANDROID`), `--toolchain android` in
`switch_stubs.py`, or `__ANDROID__` and `GDL_GLES` in C; the Windows,
Switch, Linux and Mac builds are unchanged.

## Not in phase 1

- Movies: no FFmpeg for Android yet (`GDL_FFMPEG=OFF`, `movie_none.c`):
  every movie is skipped.
- Updates: none (no libcurl; `net_screen.c` has no updater on Android).
  The store or the player's sideload updates the app.
- The disc picker: the disc is pushed with adb (below).
- Crash reports: no handler of Android's own yet; a crash is in logcat.
- Starting again after a netplay session (`net_title.c`): the game closes
  instead.
- At exit (the frame limit, Quit) Android's own render thread can trip
  over a mutex libc has already destroyed (`FORTIFY: pthread_mutex_lock
  called on a destroyed mutex`, SIGABRT in `hwuiTask0`) after the game's
  files are written: harmless to a run's results, but logged as a crash.
- Performance on weak handhelds: the defaults are the desktop's (auto
  scale, 4x MSAA, interpolation, the render thread); not measured on a
  device yet.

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
  other builds. Not checked on a device yet: which button Android reports
  as A on each handheld (positions, as on the Switch), and handhelds that
  list a second, virtual pad.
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
