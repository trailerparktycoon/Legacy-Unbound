# Legacy Unbound

Legacy Unbound is an unofficial, fan-made port of Gauntlet Dark Legacy for the
original Xbox (Midway, 2002). It runs natively on Windows, Linux, the Steam
Deck, Mac, a homebrew Switch and Android.

[![Watch the trailer: a blue genie boss with two swords above a wall of fire](https://github.com/user-attachments/assets/8280d13c-f52b-4021-a6ce-a2dc576386dc)](https://youtu.be/8UswaDdVYvA)

It is code only. No game files come with it: you play with your own copy of the
game. Downloads are on the
[Releases page](https://github.com/trailerparktycoon/Legacy-Unbound/releases/latest),
and the steps for each platform are below.

> **Beta (version 0.9.11).** The game is playable, but expect rough edges.
> Please [report what you find](#reporting-a-problem).

**Install:** [Windows](#play-on-windows) ·
[Linux and Steam Deck](#play-on-linux-or-a-steam-deck) ·
[Mac](#play-on-a-mac) · [Switch](#play-on-a-switch) ·
[Android](#play-on-android)

**Play:** [Controls](#controls) · [Multiplayer](#multiplayer) ·
[Settings and saves](#settings-and-saves) · [HD textures](#hd-textures) ·
[Updates](#updates)

**Help:** [Known issues](#known-issues) · [Troubleshooting](#troubleshooting) ·
[Reporting a problem](#reporting-a-problem)

## About the port

The port is built on a decompilation of the Xbox game, and I try to keep it
close to the original. The levels, enemies, bosses and timing are the game's
own, and so are the movies and the players' panels. When I change how the game
plays, to fix a bug for example, the release notes say so.

![Four heroes fight the slime boss](https://github.com/user-attachments/assets/af0e2d22-4a3c-4ea8-bfc8-7d4c1006d9aa)

### Graphics

Widescreen, 60 fps and HD textures can each be turned off in
**Options > Graphics**.

- Widescreen shows more of the world, with nothing stretched.
- 60 fps is drawn between the game's own frames, so its speed doesn't change.
- HD textures are made on your own computer, from your own disc.
- Resolution, anti-aliasing and texture filtering can be changed as you play.

![The same moment twice: Legacy Unbound with HD textures on the left, the original look on the right](https://github.com/user-attachments/assets/6c9a066d-f929-4e52-9716-28dabe921389)

*The same moment in the port: on the left with HD textures, widescreen and a
higher resolution, on the right with the original textures, shape and
resolution.*

### Playing together

- Up to four players, on one screen, on a LAN or online.
- All platforms can play together.
- LAN and online games use rollback netcode.
- The host gets a six-character room code to share with the others.
- Everyone plays and keeps their own saved characters.

![Four heroes hold off a crowd of enemies](https://github.com/user-attachments/assets/33fb257a-96fd-4aed-8339-6344ef71d952)

![The same online game on a PC, a Mac, a Steam Deck and the Switch build](https://github.com/user-attachments/assets/4325e8c3-d841-45e8-a71a-45cb8a51a510)

*One online game on a PC, a Mac and a Steam Deck, with the Switch build running
on a PC.*

### Other features

- Saves can move between devices with a code, sync or a file.
- Buttons can be remapped for each player, and the on-screen prompts match.
- Updates and problem reports are built in.

## What you need

**Your own copy of the original Xbox game, US release**, as either:

- a disc image (`.iso`) you made from your own disc, or
- the files extracted from it, in a folder with `default.xbe` in it.

The European Xbox release and the PlayStation 2, GameCube and arcade versions
won't work.

| Platform | Needs |
| --- | --- |
| Windows | Windows 10 or 11 (64-bit), OpenGL 3.3 |
| Linux and Steam Deck | 64-bit (x86-64) Linux, OpenGL 3.3. SteamOS works as it comes |
| Mac | Apple Silicon (M1 or later), macOS 13 or later. No Intel Macs |
| Switch | Atmosphère, a homebrew launcher (hbmenu or Sphaira), about 1 GB free on the SD card for extracted files |
| Android | A 64-bit (arm64) device with Android 7 or later and OpenGL ES 3.2, about 1 GB free (2 GB while a folder is copied in), and a controller or built-in buttons |

A controller is optional on a computer. HD textures need more space.

Your game files stay on your device. Legacy Unbound never downloads, shares
or uploads them.

## Getting Legacy Unbound

Download the file for your platform from the
[Releases page](https://github.com/trailerparktycoon/Legacy-Unbound/releases):

| Platform | Download |
| --- | --- |
| Windows | `legacy-unbound-windows-x64.zip` |
| Linux and the Steam Deck | `legacy-unbound-linux-x86_64.tar.gz` |
| Mac (Apple Silicon) | `legacy-unbound-macos-arm64.zip` |
| Switch | `legacy-unbound-switch.zip` |
| Android (arm64) | `legacy-unbound-android-arm64.apk` |

You don't need the release's other files to play. `SHA256SUMS` lets you
check a download, `gdl.nro` is what the Switch's updater fetches, and the
FFmpeg source is there because its licence asks for it.

You can also [build it yourself](docs/build.md).

## Play on Windows

1. Right-click the zip and choose **Extract All**. Put the `Legacy Unbound`
   folder wherever you like, for example `C:\Games\Legacy Unbound`.
2. Double-click `gdl-launcher.exe`. If Windows says "Windows protected your
   PC", choose **More info**, then **Run anyway**. It says that because the
   program isn't signed.
3. Click the **Game files** card and choose your disc image, or drag it onto
   the window. It can have any name and stay in any folder.
4. Press **Play**.

**Using extracted files?** Drag their folder onto the window, or put them in
a folder named `disc` next to `gdl.exe`.

**Alt+Enter** or **F11** switches between a window and fullscreen.

## Play on Linux or a Steam Deck

On a Steam Deck, start in **Desktop Mode** (Steam button > Power > Switch to
Desktop).

1. Unpack the download in your home folder. In the Steam Deck's file
   manager, right-click it and choose **Extract > Extract archive here**.
2. Copy your disc image into the new `legacy-unbound-linux-x86_64` folder. It
   can have any name.
3. In Steam, choose **Games > Add a Non-Steam Game to My Library**, then
   **Browse**. Set the file type to **All Files**, pick `gdl` in that folder
   and click **Add Selected Programs**.
4. On a Steam Deck, go back to **Game Mode**.
5. Start `gdl` from your library (under **Non-Steam** on a Steam Deck). You
   can rename it in its **Properties**.

**Disc image somewhere else?** The game asks for it the first time. Images in
Downloads are at the top of the list.

**Using extracted files?** Put them in a folder named `disc` next to `gdl`.

On a desktop you can also run `./gdl`, or `./gdl-launcher` for the launcher
with all the settings. **Alt+Enter** or **F11** switches to fullscreen.

## Play on a Mac

1. Double-click the zip to unzip it.
2. Make a folder for the game outside Downloads, in Applications or Documents
   for example. **Drag Legacy Unbound.app into it in the Finder before you
   open it.** Otherwise macOS runs it from a temporary copy, and it can't
   update itself.
3. Double-click the app. macOS stops it the first time, because it isn't
   notarized by Apple. To allow it:
   - Click **Done** on the "Not Opened" message.
   - Open **System Settings > Privacy & Security** and scroll down to
     **Security**.
   - Click **Open Anyway** next to "Legacy Unbound", then **Open Anyway**
     again, and enter your password or use Touch ID.
   - On macOS 13 and 14, right-click the app and choose **Open** instead.
4. Click the **Game files** card and choose your disc image, or the folder of
   extracted files. It can stay in any folder. If macOS asks whether the app
   may read that folder, allow it.
5. Press **Play**. If macOS asks about the local network, allow it for LAN
   games.

**Cmd+Ctrl+F**, **F11**, **Option+Return** or the window's green button
switches between a window and fullscreen.

## Play on a Switch

1. Unzip the download. It holds a `switch` folder.
2. Copy that `switch` folder to the root of the SD card, so that the game is
   at `/switch/gdl/gdl.nro`. If the card already has a `switch` folder,
   **merge the two, don't replace it**.

   **On a Mac, never choose Replace for a folder.** The Finder then deletes the
   card's old folder first, with your saves and your other homebrew. Copy only
   the `gdl` folder into the card's `switch` folder. If there's already a `gdl`
   folder there, copy only `gdl.nro` into it.
3. Copy your game files to the card:

   | Copy | To |
   | --- | --- |
   | The extracted files (recommended) | `/switch/gdl/disc/` |
   | *or* your disc image, on an exFAT card only | `/switch/gdl/`, or any folder |

4. **Hold R while you start any game** on the Home menu to open the homebrew
   launcher, then choose **Legacy Unbound**.

Don't open it from the Album: homebrew gets too little memory there, and the
game won't start.

A disc image is about 7.8 GB, which is too big for a FAT32 card (the usual
format). Copy with the card in your computer or over USB if you can. FTP takes
about half an hour for 1 GB.

If the game doesn't find your files in `/switch/gdl/`, it asks where they are.

To pair more controllers, or split a Joy-Con pair between two players, hold
**minus and plus** together on any controller. In a LAN or online game, holding
them for two seconds leaves the game instead.

## Play on Android

1. Copy your disc image, or the folder of extracted files, onto the device or
   its SD card.
2. Open the `.apk` on the device. Allow installing from the app you opened it
   with, then choose **Install**. On some handhelds that setting is under
   **Settings > Security > Unknown sources**.
3. Open **Legacy Unbound** and pick your game files:
   - **Disc image** uses your `.iso` where it is.
   - **Folder** copies the files into the game once (a minute or two). You
     can delete your copy afterwards.
4. Press **Play**.

Good to know:

- **Uninstalling the app deletes your settings, your saves, an HD pack you
  imported and a folder you copied in.** Updates keep them. Use a code or sync
  to [move your saves](docs/saves.md) first.
- There are no touch controls in the game. A handheld's own buttons are
  player 1, and more controllers join as players 2 to 4. The start screen
  asks for a controller when it finds none.
- Android's **Back** works as the controller's Back button.
- Graphics start low so handhelds run at full speed. A faster device can
  raise them in **Options > Graphics**.
- To use other game files later, choose **Game files** on the start screen,
  or press and hold the app's icon and choose **Change game files**.

## Controls

Any controller your device recognizes works. Buttons go **by position**: the
bottom face button is always the Xbox's A, whatever is printed on it.

**What each button does in the game** is on the start screen's **Controls**
page, by the buttons or keys you have. It shows once before your first Play.

| Xbox pad | PC keyboard (player 1) | Switch |
| --- | --- | --- |
| Left stick (move) | Arrow keys | Left stick |
| Right stick (up, down, left, right) | I, K, J, L | Right stick |
| D-pad (up, down, left, right) | T, G, F, H | D-pad |
| A (bottom) | Z | B (bottom) |
| B (right) | X | A (right) |
| X (left) | C | Y (left) |
| Y (top) | V | X (top) |
| Black / White | S / A | R / L |
| Left / right trigger | Q / E | ZL / ZR |
| Start | Enter | Plus |
| Back | Backspace or Esc | Minus |
| Stick clicks | 1 / 2 | Stick clicks |

In the game, **Options > Controls > Buttons** changes them for each player:

- **Pictures** picks the buttons the prompts show: **Xbox**, **Switch** or
  **Auto**. It doesn't change what the buttons do.
- **Reset** puts the defaults back.

The launcher's **Controls** page changes them too.

## Multiplayer

Two to four devices play one game together, one player on each, in any mix of
platforms. Every device needs the same version of Legacy Unbound and its own
game files.

**On the same network:**

1. On one device choose **Host a LAN game**.
2. On the others choose **Join a LAN game**. They find the host by
   themselves.
3. Each joiner presses **A** (**B** on the Switch, **Z** on a keyboard) when
   ready.
4. When everyone is ready, the host presses **Start**.

**Over the internet:**

1. On one device choose **Host online** and send your friends the
   six-character **room code** it shows.
2. On the others choose **Join online** and enter the code.
3. Each joiner presses **A** (**B** on the Switch, **Z** on a keyboard) when
   ready.
4. When everyone is ready, the host presses **Start**.

To play with anyone, choose **Find a game**.

LAN and online games use **rollback netcode**. Your own hero responds quickly
even with some lag, and the game corrects itself when another player's buttons
arrive late. It's always on, so there's nothing to set up.

[The multiplayer guide](docs/multiplayer.md) covers room settings, quick chat,
getting back into a game, input delay and running your own server.

## Settings and saves

Change settings in the game under **Options > Graphics** and **Options >
Controls**, or in the launcher. Your settings (`gdl.ini`) and saves are here:

| Platform | Folder |
| --- | --- |
| Windows | `%APPDATA%\gdl-port\gdl\` (paste it into File Explorer's address bar) |
| Linux and Steam Deck | `~/.local/share/gdl-port/gdl/` (a hidden folder in your home folder) |
| Mac | `~/Library/Application Support/gdl-port/gdl/` (in the Finder: **Go > Go to Folder**) |
| Switch | `/switch/gdl/user/` on the SD card |
| Android | The app's own storage, which other apps and a USB cable can't reach |

Back that folder up to keep your characters safe. Updates never touch it. On
Android, use a code or [sync](docs/saves.md) instead.

If a setting goes wrong, close the game and delete `gdl.ini`. The next start
writes a fresh one, and your saves are kept. The file also holds your choice
of game files and your sync key, so you may have to choose your game files
again, and set up sync again if you use it.

On Android, change the setting back under **Options** instead. **Never use
Android's Clear storage:** it deletes your saves.

[docs/pc-settings.md](docs/pc-settings.md) describes every setting.

### Moving saves between devices

Saves work on every platform. On the start screen, choose **Saves**:

- **Upload saves** gives you a code to enter on the other device.
- **Sync** keeps your devices in step by itself.
- **Export saves** writes a file you copy yourself.

[The saves guide](docs/saves.md) has the steps, and how to restore a backup.

### Portable mode

On Windows, Linux and the Mac, you can keep your settings and saves next to
the game, so everything is in one folder you can move. In the launcher, open
**Graphics** and press **Keep files with the game**.
[More about portable mode](docs/saves.md#portable-mode).

## HD textures

The launcher can redraw the game's textures with an AI upscaler. It works from
your own disc on your own computer: Windows, Linux or a Mac.

1. In the launcher, open **HD textures**.
2. Pick a **Style**: **Classic**, or **Detailed** for more surface detail on
   heroes, monsters, items and weapons.
3. Press **Make HD textures**. The first time, it downloads the upscaler
   (about 80 MB). Building takes about 8 minutes on a fast graphics card and
   hours on a Steam Deck. Except on a Mac, the graphics card needs Vulkan.
4. Start the game.

**For the Switch or Android,** press **Build for the Switch** to make a
smaller pack, then **Open the folder** to find `hd-textures.gtp`:

- **Switch:** copy it to `/switch/gdl/` on the SD card.
- **Android:** copy it to the device. In the game choose **Options > Graphics
  > HD Textures > Import pack** and pick it. Then choose **Restart now** on
  the same page. You'll find it there on the title screen, not in a level.

**Options > Graphics > HD Textures** turns the pack on and off.
[docs/hd-textures.md](docs/hd-textures.md) has more.

## Updates

The game tells you when there's a new release:

| Platform | To update |
| --- | --- |
| Windows and Mac | Choose **What's new** on the launcher's home page, then **Update now** |
| Linux and Steam Deck | Press **Y** on the start screen, then **A**. When it says **Updated**, start the game again from Steam |
| Switch | Press **X** on the start screen, then **B**. When it says **Updated**, close the homebrew launcher (HOME, then X) and start the game again |
| Android | Choose **Update**, then confirm the install. The first time, turn on **Allow from this source** and go back |

Updates never touch your saves, settings, game files or HD textures. Each
download is checked before anything is replaced.

## Known issues

- **Versions 0.9.10 and 0.9.11 play together online and on a LAN, but not with
  older ones.** Update every device first.
- **A Switch that sleeps for more than 20 seconds** drops out of a multiplayer
  game.
- **Android** has no touch controls in the game yet, and exported save files
  can't be copied off the device. Use a code or sync.
- **Linux** needs a system at least as new as Ubuntu 24.04 or Debian 13. On
  Ubuntu 22.04 and Debian 12 the game doesn't start. It also needs the system's
  `libcurl`, which SteamOS and the common desktop systems have.

## Troubleshooting

[The troubleshooting guide](docs/troubleshooting.md) covers game files that
aren't accepted, a game that won't start, slow play, HD textures, saves,
multiplayer and antivirus warnings.

### Reporting a problem

1. On the start screen press **X** (**Y** on the Switch, **C** on a
   keyboard). If the game won't start, use **Report a problem** on the
   launcher's Play page. After a crash, the game asks by itself.
2. Type what happened. On a Steam Deck, **STEAM + X** brings up the keyboard.
   On Android and the Switch, press the bottom face button or tap.
3. Check the list of what will be sent, then choose:
   - **Send and open the issue form** to follow it up on GitHub. The form
     comes filled in.
   - **Send without GitHub** to send it privately, with no account. Keep the
     code if you want to ask about it.

Nothing is sent until you confirm it. [Privacy](docs/privacy.md) lists what a
report holds.

**By hand:** open the
[Issues page](https://github.com/trailerparktycoon/Legacy-Unbound/issues/new/choose),
and say which version and platform you have and what you were doing. Attach
the log, `last-run.log`, and any `crash-*.txt`, `desync-*.txt` or `fatal.txt`
from your [settings folder](#settings-and-saves). Never attach game files.

- **No `last-run.log`?** Only the launcher writes it. A game started without
  the launcher, for example from Steam, has none. Start it from the launcher
  and make the problem happen again.
- **Switch:** the log is `gdl.log`. It and `crash-*.txt` are in `/switch/gdl/`.
- **Android:** you can't reach them, so use **Report a problem**.

## Building from source and contributing

- [docs/build.md](docs/build.md): building on Windows and for the Switch, the
  tests and the code's layout.
- [docs/linux.md](docs/linux.md), [docs/macos.md](docs/macos.md) and
  [docs/android.md](docs/android.md): the other platforms.
- [CONTRIBUTING.md](CONTRIBUTING.md): issues, pull requests and the rules.
- [SECURITY.md](SECURITY.md): reporting a security problem privately.
- [docs/README.md](docs/README.md): every guide and technical note.

I built Legacy Unbound with heavy use of AI, mainly Claude: the
decompilation, the port's code, the tools and these docs. You can check the
result yourself. The source is all here, the decompilation's tooling compares
every matched function byte for byte with the original, and I test every
release on real PCs, a Steam Deck, a Mac and Switches.

## License

The code is under the MIT license ([LICENSE](LICENSE)). It covers the code
only: this project contains no game assets, executables or data. See
[NOTICE.md](NOTICE.md).

Gauntlet, Gauntlet Dark Legacy and related names and marks belong to their
respective owners. Legacy Unbound is an unofficial fan project, not affiliated
with or endorsed by them.
