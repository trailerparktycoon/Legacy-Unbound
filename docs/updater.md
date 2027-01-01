# Updates

Release builds update themselves from the project's GitHub releases. Dev builds
never look for updates.

- [What an update touches](#what-an-update-touches)
- How it works on [Windows](#the-pc-launcher), [Linux](#linux-and-the-steam-deck),
  [Android](#android) and [the Switch](#the-switch). The Mac is in
  [macos.md](macos.md#updates)
- [The feed](#the-feed) and [release notes](#release-notes)
- [Releasing](#releasing)
- [Tests](#tests)

## What an update touches

Only the program files. Saves, `gdl.ini`, `env.txt`, the disc and HD textures are
never deleted, changed or moved, wherever they are.

Each updater writes only a fixed list of names, plus its own temporary files.
**Nothing the game or the launcher writes while running may use one of those
names.** It never deletes a folder it didn't make: a player may keep a disc image
in any folder, under any name.

Every update asks first, and every download must match the release's
`SHA256SUMS`, or nothing changes.

## Versions

`-DGDL_VERSION=1.2.0` at configure time sets the version. The default is `dev`.
Versions are compared number by number, so `1.10` is newer than `1.9`. A
release's tag may start with `v`.

`gdl-launcher --cli version` prints the version and the feed.

## Apply or notify

`-DGDL_UPDATE_MODE` is chosen when building:

- **`apply`** (the default) shows the release's notes with an Update button.
- **`notify`** shows the notes and a link, and downloads nothing. It is for
  builds whose releases have no ready-made programs.

The `GDL_UPDATE_MODE` environment variable overrides it, for tests. `[update]
mode` in an old `gdl.ini` is ignored.

## Release notes

The release's description becomes plain text in the game and the launcher
(`src/update/update_notes.c`). Headings, lists, paragraphs, bold and the text of
links are kept. Images and comments are dropped, and a table becomes a list.

Write it for players who already have the game, as well as new ones.

## The feed

The default is `https://api.github.com/repos/trailerparktycoon/Legacy-Unbound/releases/latest`.

- **When building:** `GDL_UPDATE_REPO` picks another repository, and
  `GDL_UPDATE_URL` another address.
- **When running:** `[update] url` or the `GDL_UPDATE_URL` variable replaces
  both. Tests use this.
- **`[update] check = 0`** stops the look at start.

**A private repository** needs a token in `GDL_UPDATE_TOKEN`, or on the first
line of `update-token.txt` in the user folder. No build contains one. It is sent
only to `https://api.github.com`, never to where a download redirects
(`src/update/update_http.c`).

A release holds:

| File | Used by |
|---|---|
| `legacy-unbound-windows-x64.zip` | Windows |
| `legacy-unbound-linux-x86_64.tar.gz` | Linux and the Steam Deck |
| `legacy-unbound-macos-arm64.zip` | the Mac |
| `legacy-unbound-android-arm64.apk` | Android |
| `gdl.nro` | the Switch's updater |
| `legacy-unbound-switch.zip` | a first install on the Switch, not updates |
| `ffmpeg-7.1.5.tar.xz` | nobody: FFmpeg's licence asks for its source |
| `SHA256SUMS` | every updater, to check the others |

The Windows zip is stored, not compressed, with fixed times, so the same files
always make the same zip. The launcher's reader takes nothing else.

## The PC launcher

At start it looks for a newer release and shows it beside PLAY. Update then:

1. Downloads the zip into `update\` next to the launcher and checks it.
2. Unpacks it there (`launcher/lc_zip.c`). An entry that isn't on the list in
   `lc_update_files`, is damaged, or points outside the folder stops the update
   with nothing changed. So does a zip without the launcher or the game.
3. Renames each old file to `.old` and moves the new one in, the launcher last.
   Any failure puts the old files back.
4. Starts the new launcher, which removes the `.old` files and `update\`.

If an update is cut off in step 3, by a power cut for example, the old launcher
is still there and offers it again. At every start the launcher puts back a
`.old` whose own file is missing, then removes the others. One that another
program has open, a virus scanner for example, is put back at a later start. Only
a cut between the launcher's own two moves leaves nothing to start: then rename
`gdl-launcher.exe.old` to `gdl-launcher.exe` by hand.

From a script:

```powershell
gdl-launcher --cli update check
gdl-launcher --cli update apply
```

`apply` doesn't restart. `GDL_UPDATE_CURRENT` stands in for the build's version,
for tests.

## Linux and the Steam Deck

The start screen offers the update on Y, and so does the launcher. Both run
`gdl_update_linux_apply` (`src/update/update_linux.c`). Without game files the start
screen opens on its Game files page, which offers the update too: once by itself,
then on Y.

1. The tarball downloads into `.legacy-unbound-update/` in the game's folder and
   is checked.
2. The system's `tar` unpacks it there. One entry that `package_linux.py` doesn't
   make stops it with nothing changed.
3. Each old file moves into that folder and the new one takes its place. This
   works while the game runs. Any failure puts every file back.
4. The folder is removed. Anything a player had in `lib/` moves to the new one.

If the update is cut off, the next start puts the old files back, or finishes
clearing up when the new ones were all in. A game or launcher started during an
update leaves its folder alone.

0.9.8 and older used `update/`, and deleted a player's own folder of that name at
every start. Now only what those versions made in it is removed, and only when
they left it there.

The game's folder must be writable. HTTP is the system's libcurl; a build without
its headers never updates ([linux.md](linux.md), "A build for playing").

## Android

The app checks the feed itself, at most once a day at start
(`UpdateCheck.java`):

1. It offers the update, then downloads the APK to its cache and checks it.
2. It hands the APK to Android's installer, and the player confirms.
3. The first time, Android asks to **Allow from this source**. The app opens that
   screen and carries on when the player comes back.

If it doesn't get that far (the download failed, or Android closed the app), the next
start offers the update again, not a day later, and uses the same download if it was
whole. **Later** waits a day.

Android installs it only if it is signed with the release key
([android.md](android.md)), so an APK from elsewhere can't replace the game.

A debug build takes `[update] version` in `gdl.ini` as its own version, for tests.

## The Switch

The start screen (`src/game/net_screen.c`) offers the update on X, and so does its
Game files page when there are no game files yet:

1. `gdl.nro.new` downloads beside the running NRO and is checked.
2. The running file is renamed to `.old` and the new one takes its name.
3. The `.old` file is removed.
4. The game says to close the Homebrew Menu and start again, then quits.

`[update] restart = 1` starts the new version at once instead. It is off until an
update followed by a second start in the same Homebrew Menu session has been
tested on a console ([switch.md](switch.md), "Starting again from the Homebrew
Menu").

HTTP is libcurl from devkitPro's `switch-curl`. Without that package, gdl.nro
builds and never offers an update.

**To test on a console,** serve a folder that holds the new `gdl.nro`:

```powershell
python tools/update_mock_server.py --assets <folder with gdl.nro> --tag v1.0.1 --port 47480 --host <pc address> --secs 1800 --log mock.log
```

The log's User-Agent names the version that asked (`gdl-port-updater/1.0.1`).

## Releasing

[release.md](release.md) has the steps for every platform. This is what
`tools/release.py` does:

1. **Checks each build.** It must be configured with the release's `GDL_VERSION`
   and `GDL_DATA_AT_RUNTIME=ON`, and its programs must carry that version.
2. **Checks each package.** Only listed names, and no game files.
3. **Copies the listed files** to `build/release/<version>` and writes
   `SHA256SUMS`. It refuses anything else in that folder.
4. **Scans every program** for the game's data tables, with `--xbe`.
5. **Prints what it would upload.** The default is a dry run.

`--publish` uploads a draft release, for the owner to publish by hand. It needs
`--xbe`, and both machines' `tools/rc_check.py` must have passed on these exact
files ([release.md](release.md), "6. The release-candidate gate").
`--skip-rc-check` is for emergencies.

Every release carries the Mac zip and the APK, unless `--no-mac` or
`--no-android` says otherwise.

In Windows PowerShell 5.1, quote the version: `"-DGDL_VERSION=1.2.0"`. Unquoted,
CMake gets `1`.

## Tests

| Test | Checks |
| --- | --- |
| `update_core` (ctest) | versions, reading the feed, SHA-256, which addresses may get the token, and swapping files. On Linux also what a start clears up, and that the player's folders stay |
| `update_flow` (ctest) | every step against a release server in memory: what is offered, what a bad list or download leads to, where the token goes, and the running file replaced |
| `launcher_lc_update` (ctest) | the launcher's updates on a made-up install: when it looks, what it refuses, and the player's files left alone whatever goes wrong |
| `release_selftest` (ctest) | `release.py` refuses a wrong version, an unlisted file, a disc, and a build with the game's data in it |
| `update_e2e_linux` (ctest on Linux) | an old install updated from a mock feed. Bad downloads change nothing, and the player's files stay. `--tarball` runs it on a real package |
| `launcher_update_cut_off` (ctest) | a Windows update cut off at each of its moves: after the next start every file is there, and the launcher matches the game or offers the update again. Also a zip without the game, and read-only files. On the Mac and Linux, only the next start (on Linux after an update by 0.9.8) |
| `launcher_update_e2e` (ctest on Windows) | the same on Windows, and the Switch's update steps on a copy of its SD card |
| `disc_page_e2e` (ctest on Linux, builds with the game) | the Game files page with no game files: a newer release is offered there, and with `check = 0` nothing is looked up |
| `launcher_online_pages` (ctest) | the start screen's page of a failed update shows the reason, also after a long address |
| `test_update` | release notes from Markdown |
| screenshots `home-update*` and `update-ask*` | the pages players see. `GDL_SHOT_NOTES` and `GDL_SHOT_VERSION` give them real notes |

The Mac's is `update_e2e_mac.py` ([macos.md](macos.md#updates)), and Android's is
`android_update_perm.py` ([android.md](android.md#ci)).
