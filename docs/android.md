# Android

The Android build is the same game build as the other platforms
([pc64.md](pc64.md)), for arm64, drawing with OpenGL ES 3.2. It is
`libmain.so` in an APK. The game is played with a controller.

| | |
| --- | --- |
| Package | `org.legacyunbound.game` |
| Needs | arm64, Android 7.0 (API 24) or newer, OpenGL ES 3.2 |
| SDL2 | release-2.32.10, with its own `SDLActivity` Java |
| Memory pages | linked for 16 KB, and loads on 4 KB |
| Signing | the release key for releases, Gradle's debug key otherwise |

Android-only code is behind `GDL_ANDROID` in CMake, `--toolchain android` in
`switch_stubs.py`, or `__ANDROID__` and `GDL_GLES` in C.

- [Build](#build), [release builds](#release-builds) and [test runs](#test-runs)
- [The disc and the files](#the-disc-and-the-files) and
  [crashes](#run-files-and-crashes)
- [Invite links](#invite-links)
- [Phones and handhelds](#phones-and-handhelds) and [controllers](#controllers)
- [Renderer](#renderer-opengl-es-32) and [the RG552](#on-an-anbernic-rg552)
- [CI](#ci)

## Not yet on Android

- Touch controls in the game.
- Copying exported saves (`.lus`) off the device. Upload saves and Sync work
  ([cross-save.md](cross-save.md)).

## Build

You need the Android SDK, NDK r27 or newer, JDK 17, CMake and Ninja on PATH, and
Python with `capstone`. On a Mac:

```sh
brew install --cask temurin@17 android-commandlinetools
export ANDROID_HOME=/opt/homebrew/share/android-commandlinetools
yes | sdkmanager --licenses
sdkmanager "platform-tools" "platforms;android-35" "build-tools;35.0.0" \
  "ndk;27.2.12479018" "emulator" "system-images;android-35;google_apis;arm64-v8a"
avdmanager create avd -n gdl35 -k "system-images;android-35;google_apis;arm64-v8a" -d pixel_6

python3 tools/scripts/android.py build --python <venv>/bin/python3
```

The APK is `android/app/build/outputs/apk/debug/app-debug.apk`.

`android.py build` fetches a pinned Gradle unless one is on PATH. Gradle fetches
SDL2's pinned tag, and builds its library and its Java from the same checkout.

**FFmpeg** is built the first time (`build_ffmpeg.py --target android`), as
shared libraries that go in the APK. If an old build tree has no movies, delete
`android/app/.cxx` once.

## Release builds

```sh
python3 tools/scripts/android.py build --release --version 1.2.3
```

This builds `app-release.apk` at version 1.2.3 (`versionCode` 10203, so each
release installs over the one before). It refuses to build without the release
key:

- `GDL_ANDROID_KEYSTORE` names the keystore (alias `legacy-unbound`).
- `GDL_ANDROID_KEYSTORE_PASSWORD_FILE` names a file that holds only its
  password.

On the Mac both are in `~/legacy-unbound-keys/`, outside every repository.
**Keep an offline backup.** Without the key, no update can install over the app.

The APK carries the licence texts. `release.py` checks its name, version and
contents, that no game file is inside, and `libmain.so` for the game's data.

## The disc and the files

| Where | What |
| --- | --- |
| `Android/data/org.legacyunbound.game/files/disc` (external) | the extracted disc, or an image beside it. adb can write here |
| the app's internal files folder | `gdl.ini`, saves and run files: the game's working folder |

The app starts in `DiscActivity`. It looks for the game files there, or asks for
them with Android's own picker:

- **Disc image:** used where it is. The app keeps Android's permission to it. It
  must be a file on the device, not in a cloud folder. The game reads it through
  a descriptor (`GDL_DISC_IMAGE=fd:N`), which stays open until its process ends.
- **Folder:** copied into `disc/` once. A copy that is cut short is never taken
  for the disc.

Either is checked before it replaces anything (`DiscCheck.java`): `default.xbe`
must have the SHA-1 the game itself goes by. After a wrong pick, **Keep current**
goes on with the files before.

**Choosing again:** **Game files** on the start screen, or a long press on the
app's icon and **Change game files**. A picked image wins over a copied folder,
and a newly copied folder replaces both. A game that is running keeps its files;
new ones count from the next start. An image that can't be opened (its card is
out) stays the choice, and the app asks or plays from the folder meanwhile. The
icon's menu also has **Import HD textures** ([hd-textures.md](hd-textures.md),
"Android").

The start screen sends the app back to this question with `GDL_PICK_DISC`: `1`
from its **Game files** line, `bad` for files it refused, `none` when it found
none.

Files read out of an image go through temporary files in the app's cache folder,
because Android 9's `tmpfile()` doesn't work for an app.

**For development,** adb is quicker:

```sh
python3 tools/scripts/android.py install
python3 tools/scripts/android.py push-disc          # assets/disc, or --disc <folder>
adb shell run-as org.legacyunbound.game cat files/gdl.log
```

`push-disc --sync` skips a device that already has this disc. `android.py
uninstall` removes the app with its data and disc.

## Test runs

The intent's `env` extra sets the game's settings, as environment variables do
on a computer:

```sh
adb shell am start -n org.legacyunbound.game/.GameActivity \
  --es env "GDL_FIXED_CLOCK=1;GDL_FRAMES=600"
```

`android.py run` does that, waits for the game to stop and copies its files back.
For example, the state hash check ([statehash.md](statehash.md)):

```sh
python3 tools/scripts/android.py run --out build/android-run --push tools/scripts/lockstep_pad.txt \
  --env GDL_HEADLESS=1 --env SDL_AUDIODRIVER=dummy --env GDL_FIXED_CLOCK=1 \
  --env 'GDL_PAD_SCRIPT=$EXT/lockstep_pad.txt' --env GDL_STUBS=continue \
  --env GDL_START_WAVE=0x100 --env GDL_STATEHASH=statehash.txt --env GDL_FRAMES=11300
python3 tools/scripts/statehash_diff.py build/android-run/statehash.txt <pc64 run>/statehash.txt
```

## Run files and crashes

They are in the app's internal folder: `gdl.log`, `exit-state.txt`,
`missing.txt`, `fatal.txt` and `crash-<UTC time>.txt`. List them with
`adb shell run-as org.legacyunbound.game ls files`.

A crash report (`android_crash.c`) gives each address as `gdl+0x<offset>` in
`libmain.so`. Name it with the unstripped library in
`android/app/build/intermediates/cxx/`:

```sh
llvm-addr2line -f -C -e <libmain.so> 0x<offset>
```

Android's own crash handler runs after it, so logcat has its report too.

**Exit.** Android's threads still run while libc destroys what they use, which
used to log a crash on Quit. So every `exit` in `libmain.so` goes to
`__wrap_exit` in main.c. It runs only the game's own exit handlers, then ends
the process with `_exit`. The exit status isn't kept.

## Updates and network requests

The app updates itself from the releases ([updater.md](updater.md), "Android").

The NDK has no HTTP client, so the game's own requests (problem reports, save
codes and sync) go through `NativeHttp.java`, called from `update_http.c`.

## Back to the start screen after netplay

After a netplay session the game starts again ([netplay.md](netplay.md),
"Leaving"). An Android app can't replace its own process, so:

1. `GameActivity.startAgain` starts `StartAgain`, an activity in a process of its
   own, with the next run's settings. The game exits.
2. `StartAgain` waits up to 5 seconds for the game's process to end.
3. It starts `DiscActivity`, which opens the disc again and starts the game.

**Restart now**, on the title screen's **Options > Graphics**
([pc-settings.md](pc-settings.md)), starts the game again the same way.

## Invite links

`InviteActivity` opens `legacy-unbound://join/CODE`, the link behind an online
room's invite page ([online.md](online.md), "Invite links").

**Only the room's six letters go on.** Any web page can start a screen that has
a `BROWSABLE` filter, with extras of its own. `DiscActivity` and `GameActivity`
take settings from their extras for [test runs](#test-runs), so neither may ever
have that filter. `InviteActivity` has it, reads the link's address only
(`Invite.java`, the same rule as include/gdl_invite.h), and leaves the room with
`GameActivity.offerInvite`: nothing of a link goes into an intent. The ctest
`android_invite` checks all of that.

| The app | What the link does |
| --- | --- |
| not running, or closed by Android in the background | starts it with `GDL_NET_INVITE=CODE`; the start screen opens **Join online** with the room filled in |
| at the start screen's menu or **Join online** | the same: the start screen asks `GameActivity.takeInvite` four times a second |
| in a game, a lobby or another page | nothing changes, and a box says that the game is busy |

The player always chooses **Join**: a link only fills in the code.

**Invite friends** in the host's lobby calls `GameActivity.shareInvite`, which
opens Android's share menu with the link as text. SDL stops the game while another
app is in front, so nothing reaches the server meanwhile, and it closes the room
after two minutes (`RoomIdle` in server/relay.go). A friend who taps the link
before the host is back waits in the lobby until then.

To try a link:

```sh
adb shell am start -a android.intent.action.VIEW -c android.intent.category.BROWSABLE \
  -d legacy-unbound://join/K7QX2M
```

## Phones and handhelds

- **Landscape only,** fixed to the device's normal way up, and fullscreen.
  Sensor landscape turned the AYN Thor upside down, so the picture doesn't flip
  when the device is turned over.
- **Back** is the game's Back button, as Escape is on a keyboard. On the start
  screen it goes back a page, and leaves the app from the top menu. In the app's
  own boxes (`Boxes.java`) it means Later, Keep current, Use copied files, Quit
  or OK. Some handhelds send Back along with a pad's A or B; within 300 ms it
  counts as that button only (`include/gdl_system_back.h`). The Buttons page
  never takes Back for the new button.
- **No touchscreen is required.** A pad drives everything.
- **Anbernic's `joy2touch`** shows up as a second pad that repeats the built-in
  one, so it is skipped (pad.c).
- **Screen shape:** `aspect = auto` draws at the screen's own shape, up to 32:9.
  Menus stay 4:3 in the middle.

## Controllers

Face buttons go by position: the bottom one is the Xbox's A, whatever is printed
on it. Most Android pads report that way. Many handhelds with Nintendo-style
letters report by letter instead, so two things put them right
(`src/platform/pad_layout.c`):

- `SDL_GAMECONTROLLER_USE_BUTTON_LABELS=0`, as on every platform, for the pads
  SDL knows.
- A table of the pads it doesn't, matched by id and name. pad.c swaps A and B,
  and X and Y where needed, when the pad opens. It only swaps a pair that is
  still at SDL's Android default, and the log says so.

SDL_GameControllerDB's Android rows can't be used: most identify a pad in an
older way that SDL 2.32 never matches.

**No controller.** The start screen's menu says "Connect a controller, or use
the device's own buttons" until player 1 has one (`gdl_pad_has_controller`,
pad.c), since neither the menu nor the game takes touch.

**Button pictures.** `glyphs = auto` is Android's default. It shows the Switch's
buttons if the first pad at start has Nintendo-style letters, and the Xbox's
otherwise. **Options > Controls > Buttons > Pictures** changes it.

**Devices with a layout setting.** AYN's and Retroid's controller styles change
the pad's id, so the table tells them apart. If the buttons are wrong on another
device, the player can set them in **Options > Controls > Buttons**.

| Device | Android name, ids | Letters | Reports by | Here | Source |
|---|---|---|---|---|---|
| Anbernic RG552 | `retrogame_joypad`, 484b:1101 | Nintendo | A/B by letter, X/Y by position | A/B swapped | checked on the device |
| AYN Odin | `Odin Controller`, 2020:0111 | Nintendo | letter (both pairs) | both swapped | RetroArch autoconfig `Odin_Controller.cfg`, SDL_GameControllerDB |
| AYN Odin, Xbox style | `Odin Controller`, 2020:0112 | Nintendo | position | letters only | RetroArch autoconfig |
| AYN Odin 2, 2 Portal, 2 Mini | `Odin Controller` (unchecked) | Nintendo (unchecked) | unchecked | as the Odin, by name | unchecked |
| AYN Thor | `Thor Controller` (unchecked) | unchecked | unchecked | not in the table | a community app's source |
| Retroid Pocket 2S, 4, 4 Pro, 5, Mini, Flip 2 | `Retroid Pocket Controller` (2022:3001 on the 5) | Nintendo | letter (both pairs) | both swapped | RetroArch `Retroid_Pocket_5.cfg` (the 5); the others unchecked, same name |
| Retroid Pocket, Xbox style | `Xbox Wireless Controller`, 2022:3002 | Nintendo | position | letters only | RetroArch `Retroid_Pocket_5_Xbox.cfg` |
| Retroid Pocket 2+ | `Retroid Pocket 2 Plus Controller`, 2022:0111 | Nintendo | letter | both swapped | RetroArch autoconfig |
| Retroid Pocket 3, 3+ | `Retro Station Controller`, 2022:0112 (the 3) | Nintendo | letter | both swapped | RetroArch autoconfig (the 3; the 3+ unchecked) |
| Anbernic RG556, RG557, RG406H, RG406V, RG Cube, RG477M | unchecked | Nintendo | unchecked (a database row "Anbernic Handheld" reports A/B by letter, X/Y by position, as the RG552) | not in the table | SDL_GameControllerDB, reviews |
| Ayaneo Pocket Air, S, Micro, DMG, EVO | unchecked | Xbox (unchecked) | unchecked | not in the table | Ayaneo's site |
| Logitech G Cloud | unchecked | Xbox | position | nothing needed | SDL_GameControllerDB |
| Razer Kishi (V1, V2) | `Razer Kishi`, 27f8:0bbf | Xbox | position | nothing needed | SDL's controller list, RetroArch |
| Razer Edge | unchecked | Xbox (unchecked) | unchecked | not in the table | none |
| Backbone One | 358a:0103, 358a:0104 | Xbox (PlayStation edition: symbols) | position | nothing needed | SDL's controller list |
| GameSir X2, X3 | unchecked | Xbox (unchecked) | position (unchecked; the X5 Lite does) | nothing needed | RetroArch autoconfig for the X5 Lite |
| 8BitDo, D-input mode | `8BitDo Pro 2` 2dc8:6006, `8BitDo Lite 2` 2dc8:5111, others 2dc8 | Nintendo | letter; the SN30 Pro's 2dc8:6101 by position (AOSP key layout) | Pro 2 and Lite 2 swapped; the rest by SDL's list | RetroArch autoconfig, SDL's list, AOSP `Vendor_2dc8_Product_6101.kl` |
| 8BitDo Ultimate | `8BitDo Ultimate wireless`, 2dc8:3012 | Xbox | position | nothing needed | RetroArch autoconfig |
| 8BitDo, X-input or Switch mode | as an Xbox 360 or Switch Pro pad | Nintendo | position | X-input: Xbox pictures (it reports as an Xbox pad) | RetroArch autoconfig |
| Xbox Wireless Controller (Bluetooth) | 045e:0b13, 02e0, 02fd | Xbox | position | nothing needed | AOSP key layouts |
| DualShock 4, DualSense (Bluetooth) | `Wireless Controller` 054c:05c4/09cc, `DualSense Wireless Controller` 054c:0ce6 | PlayStation | position (Cross is A) | Xbox pictures | AOSP key layouts |
| Switch Pro Controller (Bluetooth) | `Pro Controller`, 057e:2009 | Nintendo | position (Android 10 on); by letter on 9 and older, which SDL's list fixes | letters only | AOSP `Vendor_057e_Product_2009.kl`, SDL's list |

"Unchecked" rows need a log from the device before they get a swap: `adb shell
getevent -lp`, or the game's `gdl: pad: player 1's controller is ...` line.

## Renderer: OpenGL ES 3.2

`GDL_GLES` switches the desktop renderer to ES at compile time. The differences:

- **Shaders** start with `#version 320 es` and set `highp`.
- **`glDepthRange` and `glClearDepth`** take floats in ES, so the loader adds
  shims.
- **`glReadPixels`** reads RGBA and packs it to RGB.
- **BC7 textures** are decoded on the CPU where the GPU refuses them.
- **Vertices** stream through mapped buffers (`GDL_GFX_STREAM=append`, below).
- **GL errors** are logged at frame end, the first 20.

**Below ES 3.2,** which means the emulator, it falls back to ES 3.0 or 3.1. There
`glDrawElementsBaseVertex` needs an extension, or the indices are rebased on the
CPU. EGL returns a pointer for any name, so the extension must be checked.

## On an Anbernic RG552

This is the test device: Android 9, an RK3399, a Mali-T860 with ES 3.2, a
1920x1152 screen and 4 GB. Run `adb tcpip 5555` once over USB, then `adb connect
<ip>:5555`. Copy the disc over USB, since its Wi-Fi is about 100 times slower.

**Vertex streaming.** Mali drivers copy a whole buffer when you write to one the
GPU still reads. That used up the memory or most of a core. Android's default,
`GDL_GFX_STREAM=append`, only writes parts nothing has used, and gets a new
buffer when it wraps.

**Default settings** are 1x, no MSAA, no anisotropy, vsync on and the render
thread on. Measured in A1:

| Settings | Game frames a second | Pictures a second |
| --- | --- | --- |
| 3x, 4x MSAA (the desktop's) | about 10 | under 10 |
| 2x, no MSAA, no render thread | 28 | 28 |
| 2x, no MSAA, render thread | 28 | 40 |
| 1x, no MSAA, render thread (the default) | 30.0 | 59.2 |

At 2x the GPU is the limit. Faster devices can go higher, up to the
[caps](pc-settings.md#caps-per-device).

## The emulator

- `-gpu host` on a Mac gives ES 3.0 over Metal.
- `-gpu swiftshader_indirect` gives ES 3.1 in software: slower, but closer to a
  real driver.
- `adb shell wm size WxH` tries another screen shape, and `wm size reset` undoes
  it.

## CI

`ci.py`'s `android` step runs on the Mac when a change touches shared code, the
game, `android/` or the tools. It builds the debug APK, then
`tools/scripts/android_ci.py` starts its own headless emulator (the `gdl35` AVD,
port 5584). Every adb call is pinned to that emulator, so a connected handheld is
never touched. It takes about 3 minutes when little changed.

| Check | Script | Passes when |
| --- | --- | --- |
| Cold starts | `android_launch_loop.py -n 5` | five starts with no crash. The release gate does 25 on the release APK |
| Online features | `netcheck.py --android` | a report, save codes, sync and the update feed work against mock servers |
| Updater | `android_update_perm.py` | the app asks again if installs aren't allowed, then opens the installer |
| Leaving and coming back | `android_lifecycle.py` | after Home and after the screen was off, frames go on and the picture isn't black |
| Coming back to the disc | `android_disc.py` | after Home and the icon, a game on a picked image, and one on the folder, still has its files and loads its level; ended in the background, it plays from the image again |
| A picked disc | `test_android_disc.py` | only the game's own `default.xbe` is taken, on this machine's Java |
| The game's rules | `gamecheck.py --android --only fight` | enemies attack and hurt the player |
| 60 fps pictures | `interp_pictures.py --android` | each picture in between shows only what its neighbours do, and matches the Mac's |
| Netplay restart | `android_netplay_restart.py` | after leaving a game hosted on the Mac, the start screen shows in a new process |

- `android_launch_loop.py` keeps a failed start's logcat in
  `build/android-ci/launch-loop/`.
- `interp_pictures.py` names the frame and writes a picture of the difference.
  The emulator draws with the Mac's GPU, so this can't show a bug in one phone's
  driver.
- `android_update_perm.py --package` tests on a player's device, beside their
  own install.
- The emulator reaches the Mac at 10.0.2.2. `GDL_ANDROID_EMU_HOST` overrides it.

The APK is built with `--no-daemon`, because Gradle may otherwise reuse a daemon
from a worktree that no longer exists.

To run it by hand after `android.py build`:

```sh
python3 tools/scripts/android_ci.py
```

## Rollback's write tracking

`GDL_WT_PROTECT=1` (netstate_wp.c) works as on 64-bit Linux. It reads the fault's
ESR from the signal frame, and supports 4 KB and 16 KB pages.
