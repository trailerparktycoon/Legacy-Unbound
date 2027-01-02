# Release steps

How to build, stage and test a release on every platform. Nothing here publishes
anything. `release.py --publish` comes last, and the owner publishes the draft.

`X` is the release's version, such as `0.9.0`. `Y` is the next one, used only to
test updating. Build everything from the same commit, with
`-DGDL_DATA_AT_RUNTIME=ON` and `-DGDL_VERSION=X`.

[release-checklist.md](release-checklist.md) has the rest: the docs review, the
release notes, the device checks and the replies.

1. [Build](#1-build)
2. [Stage and check](#2-stage-and-check-the-mac)
3. [Binary checks](#3-binary-checks)
4. [Fresh install and first run](#4-fresh-install-and-first-run)
5. [Update from X to Y](#5-update-from-x-to-y)
6. [The release-candidate gate](#6-the-release-candidate-gate)
7. [After the dry run](#7-after-the-dry-run)

## Where each platform is built

| Platform | Built on | File |
| --- | --- | --- |
| Windows | the PC | `legacy-unbound-windows-x64.zip` |
| Switch | the Mac in Docker, or the PC | `legacy-unbound-switch.zip` and `gdl.nro` |
| Linux and the Steam Deck | the Mac in Docker, or WSL or Linux | `legacy-unbound-linux-x86_64.tar.gz` |
| Mac | the Mac only | `legacy-unbound-macos-arm64.zip` |
| Android | the Mac, which has the release key | `legacy-unbound-android-arm64.apk` |

The PC sends its Windows build to the Mac, where `release.py` puts everything
together. It also works on the PC, with the other files copied there.

## 1. Build

**Windows** (PowerShell; keep the quotes around the version):

```powershell
cmake -S . -B build/pc64r -A x64 -DGDL_GAME_C=ON -DGDL_DATA_AT_RUNTIME=ON "-DGDL_VERSION=X"
cmake --build build/pc64r --config RelWithDebInfo --target gdl gdl_launcher
```

**Switch** ([switch.md](switch.md), "Build"): the usual configure line plus
`-DGDL_DATA_AT_RUNTIME=ON -DGDL_VERSION=X`, into `build/nxr`.

**Linux** (the Mac, docs/linux.md, "Built in Docker"):

```sh
python3 tools/scripts/linux_docker.py build --version X
python3 tools/scripts/linux_docker.py check --fight-hash <the PC's and Mac's> --screen-tour <theirs>
```

The tarball is in `build/linux-docker/dist/`. `--linux-dir` is
`build/linux-docker/linux-dir/`.

Or in WSL or on Linux:

```sh
python3 tools/scripts/linux_sysroot.py --configure ~/gdl-linux/build-rel -- -DGDL_VERSION=X
PATH=~/gdl-linux/sysroot/usr/bin:$PATH cmake --build ~/gdl-linux/build-rel --target gdl_gen
PATH=~/gdl-linux/sysroot/usr/bin:$PATH cmake --build ~/gdl-linux/build-rel -j8
python3 tools/scripts/package_linux.py --build ~/gdl-linux/build-rel --out ~/gdl-linux/dist
```

**Mac** (docs/macos.md, "The app"):

```sh
cmake -S . -B build/macr -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DGDL_GAME_C=ON \
  -DGDL_DATA_AT_RUNTIME=ON -DGDL_FETCH_SDL2=ON -DGDL_VERSION=X \
  -DPython3_EXECUTABLE=<venv>/bin/python3
ninja -C build/macr gdl_gen
ninja -C build/macr
python3 tools/scripts/package_macos.py --build build/macr --out build/macr/dist
```

`<venv>` is a venv with `cmake` and `capstone`.

**The Mac's symbols.** The app's programs are stripped, so make the dSYMs from the
build folder before anything rebuilds it. Each pair of UUIDs must match:

```sh
dsymutil build/macr/gdl -o build/macr/dist/gdl.dSYM
dsymutil build/macr/gdl-launcher -o build/macr/dist/gdl-launcher.dSYM
dwarfdump --uuid build/macr/dist/gdl.dSYM "<app>/Contents/MacOS/gdl"
dwarfdump --uuid build/macr/dist/gdl-launcher.dSYM "<app>/Contents/MacOS/gdl-launcher"
(cd build/macr/dist && zip -qry gdl.dSYM.zip gdl.dSYM && zip -qry gdl-launcher.dSYM.zip gdl-launcher.dSYM)
```

The dSYMs are private, like the PDBs. Never attach them to a release.

**Always build `gdl_gen` first** on the Mac and Linux, as above. Otherwise a unit
changed by `src/game/patches.txt` can keep its old object
([build.md](build.md), "One build after a patch"). MSBuild and Make don't need it.

**Android** ([android.md](android.md), "Release builds"). The release key is
never copied anywhere else:

```sh
GDL_ANDROID_KEYSTORE=~/legacy-unbound-keys/android-release.jks \
GDL_ANDROID_KEYSTORE_PASSWORD_FILE=~/legacy-unbound-keys/android-release.password \
python3 tools/scripts/android.py build --release --version X --python <venv>/bin/python3
cp android/app/build/outputs/apk/release/app-release.apk build/dist/legacy-unbound-android-arm64.apk
```

### Playing with the last release

Netplay lets in only the same build id, `<port rev>/<decomp rev>`, which each
build takes from git. If nothing that players must agree on has changed since the
last release, every platform can keep its id, so the two versions play together.
That means the game's C and patches, the save format, and the network protocol.

1. Find the old id in the last release's `gdl.exe`:

   ```sh
   grep -a -o '[0-9a-f]\{10\}/[0-9a-f]\{10\}' gdl.exe
   ```

2. Add `-DGDL_NET_BUILD=<id>` to each configure line (after `--` for
   `linux_sysroot.py`), and `--net-build <id>` to `android.py build`.
3. Check a session with one player on each version, both ways round.

| Release | Id | Plays with |
| --- | --- | --- |
| 0.9.5 | 0.9.4's, `b4c284d878/7a1af0940e` | 0.9.4 |
| 0.9.6 | its own | not 0.9.5 or older |
| 0.9.7 | 0.9.6's, `c0b9c263fc/9fd2df9a9e` | 0.9.6 |
| 0.9.8 | its own | not 0.9.7 or older |
| 0.9.9 | its own | not 0.9.8 or older |
| 0.9.10 | its own | not 0.9.9 or older |
| 0.9.11 | 0.9.10's, `336a129e83/794d36d524` | 0.9.10 |

### The Windows build for the Mac

The PC sends one zip of `build/pc64r`, with its folders kept, holding only:

- `CMakeCache.txt`
- `gdl-launcher.exe` and `gdl-launcher.pdb`
- `RelWithDebInfo/`: `gdl.exe`, `gdl.pdb`, FFmpeg's four DLLs, and `SDL2.dll` if
  the build made one
- `_deps/sdl2-src/LICENSE.txt`

Check its SHA-256 on the Mac, then unzip it outside every clone. That folder is
`--pc-dir`.

## 2. Stage and check (the Mac)

In a checkout at the release commit:

```sh
python3 tools/release.py --version X --pc-dir <the unzipped Windows build> --switch-dir build/nxr \
  --linux-tarball build/linux-docker/dist/legacy-unbound-linux-x86_64.tar.gz \
  --linux-dir build/linux-docker/linux-dir --mac-zip build/macr/dist/legacy-unbound-macos-arm64.zip \
  --mac-dsym build/macr/dist/gdl.dSYM --mac-dsym build/macr/dist/gdl-launcher.dSYM \
  --android-apk build/dist/legacy-unbound-android-arm64.apk --xbe <the player's default.xbe>
```

- `--gen <a build's gen folder>` is needed only when `--switch-dir` has no `gen`
  folder.
- FFmpeg's source is found in this checkout or the main one. `--ffmpeg-src` names
  another place.
- `--no-android` or `--no-mac` leaves a platform out.
- A build without FFmpeg is refused, since its game skips every movie. If that is
  meant, configure it with `-DGDL_FFMPEG=OFF`, and give `--no-movies` for the Mac app
  and the APK.

The files go to `build/release/X`, and the symbols to `build/symbols/X`. It prints
what `--publish` would upload. Expect:

- `datascan: PASS (want none)`, with `0 of 20 runs found` for every program.
- One download per platform, `gdl.nro`, `ffmpeg-7.1.5.tar.xz` and `SHA256SUMS`.

Then copy `build/release/X` to the PC, since both machines check the same files in
step 6.

## 3. Binary checks

| Platform | Check |
| --- | --- |
| Windows | `dumpbin /headers` says `2 subsystem (Windows GUI)` for both programs. `dumpbin /dependents` shows no `VCRUNTIME*`, `MSVCP*`, `api-ms-win-crt-*` or `ucrtbase` |
| Switch | nothing by hand: `release.py` checks the title, version and empty romfs |
| Mac | `codesign --verify --deep --strict "Legacy Unbound.app"` passes, also on a copy unzipped with `/usr/bin/unzip`. `otool -L Contents/MacOS/gdl` shows only the app's own libraries and the system's |
| Linux | `ldd gdl` finds FFmpeg in the folder's `lib/`, and everything else in the system |

No library may name a build machine's path.

The Mac refuses the first open of a downloaded app, as expected: README, "Play on
a Mac", step 3 ([macos.md](macos.md), "The first open").

## 4. Fresh install and first run

On each platform, install the staged files the way the README says, in a new
folder. Use a new user folder too, so none of the owner's saves are touched: set
`GDL_USER_DIR`, and on Windows also `APPDATA` and `LOCALAPPDATA`.

| Platform | Install (README) | Disc |
| --- | --- | --- |
| Windows | unzip the Windows zip | `disc\` beside gdl.exe, or an image of any name picked under Game files |
| Linux, Deck | unpack the tarball | `disc/` inside the folder, or an image picked on the start screen |
| Mac | unzip, move the app into a folder with the Finder | `disc/` beside the app, or an image picked under Game files; never inside the app |
| Switch | `/switch/gdl/gdl.nro` | `/switch/gdl/disc/` (or an image of any name on exFAT) |

Then start a level with no window, from a scratch folder:

```sh
GDL_HEADLESS=1 SDL_AUDIODRIVER=dummy GDL_USER_DIR=<new folder> GDL_DISC_DIR=<disc> \
GDL_FIXED_CLOCK=1 GDL_FRAMES=1800 GDL_START_WAVE=0x100 GDL_BOT=0 \
GDL_PAD_SCRIPT=tools/scripts/lockstep_pad.txt GDL_LOG=gdl.log <gdl, gdl.exe or the app's Contents/MacOS/gdl>
```

Leave out `GDL_DISC_DIR` to test that the game finds the disc beside it. The log
must show:

- `gdl: version X`
- `gdl: data: 7214 values from D:\default.xbe into 202 data units`
- `gdl: GDL_START_WAVE=0x100: the Tower skipped` (A1 is built in frame 800)
- `gdl: stop: frame limit (1800 frames, GDL_FRAMES)` and exit 0

Also check that a fresh start with the default settings doesn't contact the online
server. It is used only once online play is chosen.

**Switch.** The game always uses `sdmc:/switch/gdl`, wherever the NRO is. On a
console with a player's install, and with the owner's OK:

1. List the top level of the folder and `user/`.
2. Rename the folder aside and make a fresh `/switch/gdl`. Move the player's
   `disc/` in, since uploading one takes 30 minutes or more.
3. Put the test settings in the fresh folder's `env.txt`, and run.
4. Move `disc/` back, rename the folder back, and compare it with the list.

Starting in A1 with `GDL_START_WAVE` and a pad script hasn't worked on a console
yet.

## 5. Update from X to Y

Stage a Y release in its own folder (configure each build again with
`-DGDL_VERSION=Y`), then serve it:

```sh
python tools/update_mock_server.py --assets build/release/Y --tag vY --port 47491 --secs 1800 --log mock.log
```

For a console or a Deck, add `--host <the PC's LAN address> --port 47480`. Point the
install at it with
`GDL_UPDATE_URL=http://<host>:<port>/good/releases/latest`. Stop the server by its
own PID afterwards.

| Platform | Update | Then check |
| --- | --- | --- |
| Windows | `gdl-launcher --cli update check` (finds Y), `--cli update apply` | `--cli version` says Y and removes `gdl-launcher.exe.old`; gdl.exe logs `version Y` |
| Linux, Deck | the start screen's banner (Y on the pad); ctest `update_e2e_linux` runs the same steps headless | start again: `version Y`; `disc/` untouched |
| Mac | `tools/scripts/update_e2e_mac.py --app "<the installed app>" --work <scratch>` (`--gui` for the window) | the new app starts and removes `Legacy Unbound.app.old`; signature valid |
| Switch | the start screen's banner: X, then B (Update) | the "Updated to vY" page; start it again: `version Y` |

`update_e2e_mac.py` makes and serves its own test release from the app you give
it, so it doesn't need Y.

In the server's log, no request may have an `Authorization` header. Each
User-Agent names the version that asked (`gdl-port-updater/X`).

On Windows an update from localhost takes about 30 seconds, because of how the
test server is reached. GitHub's downloads don't.

## 6. The release-candidate gate

`tools/rc_check.py` checks the staged files themselves. Run it on the Mac and on
the PC, each with a copy of `build/release/X`, at the release commit:

```sh
python3 tools/rc_check.py --staged build/release/X --version X --disc <disc> --post
```

Run it again and it repeats only the parts that failed or never ran. `--fresh`
repeats everything.

| Part | Checks |
| --- | --- |
| a, the files | `SHA256SUMS` matches, only listed names, every file an updater needs, and none missing since the last release |
| b, versions | every program says X, and all have the same net id. Keeping the last release's id fails if what players must agree on has changed. `--net-id-reviewed` makes that a warning, once the owner has decided |
| c, first run | this machine's download, in an empty folder: into A1, the game's rules, every released version's saves ([old-saves.md](old-saves.md)), the online features, and the right message with no disc |
| d, updating | the last release updates itself to these files, with a save and settings kept. On the Mac, Android too, on an emulator |
| e, the APK (Mac) | signed with the same key as the last release |
| f, online | the last release joins this one: the same game, or a clear refusal |
| g, the report service | the live service accepts this release |
| h, the long screen tour | below |

**The long screen tour** ([screen-tour.md](screen-tour.md), "The long tour") plays
bosses, the shop, saving, secret levels, movies and every option page, and compares
each screen. The PC, the Mac and the APK on an emulator must agree. `--no-tour`
skips it.

- **`--device SPEC`** does the same on a Switch, a Steam Deck, an Odin 2 or an RG552,
  and can be repeated. Every release runs it on the Odin 2 (`--device odin2`).
  Addresses come from `tools/scripts/devices.env`, which git ignores.
- Devices and the emulator run at the same time. `--serial` runs one at a time.
- Screens are off between runs. The RG552 sleeps at the end; wake it and run `adb
  tcpip 5555` before the next run.
- It ends with a page of every picture:
  `build/rc-check/sheet-<version>-<machine>/index.html`.

**What it doesn't cover.** A release APK downloads updates only over HTTPS, so the
update inside the Android app stays on the device checklist.

**The result.** `--post` sets `rc-check` (the PC) or `rc-check-mac` (the Mac) on the
commit. `release.py --publish` needs both, for these exact files and with the same
tour. `--skip-rc-check` publishes anyway: emergencies only, and the owner's call.

Then do the device checks in [release-checklist.md](release-checklist.md), which no
machine can do.

## Issues and pull requests

A commit that fixes a public Legacy-Unbound issue says so on its own line:
`Legacy-Unbound issue #N`. A pull request brought in with
`tools/publish/import_pr.py` already ends with `Legacy-Unbound PR #N`.

When staging, `release.py` runs `tools/release_issues.py`. It drafts a reply for
each issue and pull request named since the last release, in
`build/release-replies/<version>/`. `--no-replies` skips it. Posting them is in
[release-checklist.md](release-checklist.md), "After publishing".

## 7. After the dry run

- Remove the scratch installs, user folders and server logs. Keep
  `build/release/X` and `build/symbols/X`.
- Put back any console folder you renamed, and check it.
- Then run `release.py` with `--publish` and `--xbe`
  ([updater.md](updater.md), "Releasing").
