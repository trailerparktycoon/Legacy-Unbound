# Legacy Unbound

**Legacy Unbound** is an unofficial, fan-made port of **Gauntlet Dark Legacy**
(Midway, 2001) for the original Xbox. It runs the game natively on **Windows
PC** and on a **Nintendo Switch** running homebrew, with widescreen, smoother
frame rates, HD textures, button remapping and LAN multiplayer.

It is code only. No game files come with it: you play with your own copy of
the game.

> **Beta.** Legacy Unbound is in beta: the game is playable, but expect rough
> edges, and please report what you find (see
> [Reporting a problem](#reporting-a-problem)).

- [What you need](#what-you-need)
- [Getting Legacy Unbound](#getting-legacy-unbound)
- [Play on Windows](#play-on-windows)
- [Play on a Switch](#play-on-a-switch)
- [Features](#features)
- [Controls](#controls)
- [Settings and saves](#settings-and-saves)
- [Playing together on a LAN](#playing-together-on-a-lan)
- [HD textures](#hd-textures)
- [Updates](#updates)
- [Troubleshooting and FAQ](#troubleshooting-and-faq)
- [License](#license)

## What you need

- **Your own copy of Gauntlet Dark Legacy for the Xbox, US release**, as a
  disc image (`.iso`) you made from your own disc. Other releases (European,
  PlayStation 2, GameCube, arcade) won't work: the game checks that its main
  file, `default.xbe`, is the US Xbox one.
- **For the PC:** Windows 10 or 11, and a graphics card with OpenGL 3.3 or
  later. A game controller is optional; the keyboard works too.
- **For the Switch:** a Switch running the **Atmosphère** custom firmware
  with a homebrew launcher (hbmenu or Sphaira), and an SD card with about
  1 GB free for your game files, more for HD textures.

Legacy Unbound never downloads, shares or uploads your game files. They stay
on your PC and your SD card.

## Getting Legacy Unbound

Download the latest release from the project's **Releases** page. For
Windows, download `gdl-launcher.exe`, `gdl.exe` and the four FFmpeg files
the movies play with (`avcodec-61.dll`, `avformat-61.dll`, `avutil-59.dll`,
`swresample-5.dll`); for the Switch, `gdl.nro`. The program files are still
named `gdl` for now. They hold no game data: that comes from your own disc.
`SHA256SUMS` lets you check the downloads.

**Game data from your disc.** You put your own disc image (`.iso`), or the
files extracted from it, next to the game. Each time it starts, Legacy
Unbound reads the game's data from your `default.xbe` there; that takes
under a second, and nothing is kept or shared.

You can also build Legacy Unbound yourself from the source code:
[docs/build.md](docs/build.md) has every step.

## Play on Windows

1. Download the Windows files and put them together in a folder of your
   choice, for example `C:\Games\Legacy Unbound`.
2. Put your disc image in the same folder and name it `gdl.iso`. Or, if
   you extracted the files from your disc, put them in a folder named
   `disc` there (so that `disc\default.xbe` is next to `gdl.exe`).
3. Double-click `gdl-launcher.exe`. The **Game files** card on its home
   page shows where it found your disc; click it if it says "Not found".
4. Press **Play**. The game checks that it's the US Xbox release.

Press **Alt+Enter** or **F11** to switch between a window and fullscreen.
Close the window to quit.

The launcher also holds the settings (display, window size, widescreen,
vsync, filtering, volume, keys and controller buttons) and builds HD
textures. Most of the same settings are in the game itself, under
**Options > Graphics** and **Options > Controls**.

## Play on a Switch

1. Download the Switch release (`gdl.nro`).
2. On the SD card, make a folder `/switch/gdl/` and copy into it:

   | Copy | To |
   | --- | --- |
   | `gdl.nro` | `/switch/gdl/gdl.nro` |
   | Your disc image | `/switch/gdl/gdl.iso` |
   | *or*, instead of the image, the files extracted from it | `/switch/gdl/disc/` |
   | Optional: the Switch HD texture pack | `/switch/gdl/hd-textures.gtp` |

3. Open the homebrew launcher **by holding R while you start any game** on
   the Home menu (this is called *title takeover*). Then choose **Legacy Unbound**.
   It reads the game's data from your disc each time it starts.

   Open it this way, not from the Album: from the Album, homebrew gets only
   a little memory and the game won't start.

Face buttons work **by position**, as on an Xbox pad: the bottom button (B on
a Switch) does what the Xbox's A does, and the game's on-screen prompts show
the Switch buttons. To pair more controllers, or split a Joy-Con pair into
two players, hold **minus and plus** together on any controller.

## Features

- **Native PC and Switch versions** of the whole game.
- **Widescreen** with more of the world at the sides and nothing stretched.
  The players' panels stay where they were in the original. Turn it off for
  the original 4:3.
- **60 fps on the PC**: frames drawn between the game's own make it look
  smoother, while the game itself plays exactly as the original. On by
  default on the PC; the Switch plays at a steady 30 fps.
- **Higher resolutions**, anti-aliasing, anisotropic filtering, and a smooth
  or sharp screen filter.
- **HD textures**: the launcher makes an upscaled texture pack from your own
  disc, for the PC and for the Switch (see [HD textures](#hd-textures)).
- **Button remapping** for each of the four players, in the game's own
  menus, with the on-screen prompts following your choices.
- **Up to four players** on one screen, with controllers or (for player 1 on
  the PC) the keyboard.
- **LAN multiplayer**: two to four PCs or Switches on the same network play
  one game together (see [Playing together on a LAN](#playing-together-on-a-lan)).
- **Rumble** on Switch controllers.
- **Saves** on your PC or SD card, separate from the game so updates never
  touch them.

Not in this beta yet: playing over the internet, and the game's movies.

## Controls

The game was made for the Xbox pad. Any controller Windows recognizes works
on the PC, with buttons matched by position (the bottom face button is the
Xbox's A, and so on).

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

To change them, open **Options > Controls > Buttons** in the game (each
player sets their own), or the launcher's **Controls** page on the PC.
**Reset** on the Buttons page puts a player back on the defaults.

On the PC, **Alt+Enter** or **F11** toggles fullscreen.

## Settings and saves

Your settings (`gdl.ini`) and saves are kept here:

| | Folder |
| --- | --- |
| Windows | `%APPDATA%\gdl-port\gdl\` (paste it into File Explorer's address bar) |
| Switch | `/switch/gdl/user/` on the SD card |

Back that folder up to keep your characters safe. Updating the game never
touches it.

Most settings can be changed in the game (**Options > Graphics** and
**Options > Controls**) or in the launcher. Every setting in `gdl.ini` is
described in [docs/pc-settings.md](docs/pc-settings.md). If a setting goes
wrong, close the game and delete `gdl.ini`: the next start writes a fresh
one with the defaults, and your saves are kept.

## Playing together on a LAN

Two to four consoles on the same home network (Wi-Fi or wired, the same
router) play one game, one player each: Switch and Switch, PC and Switch, or
PC and PC. Every console needs the same version of Legacy Unbound and its own
copy of your game files.

1. Start the game on every console. It opens on a screen with **Play**,
   **Host a LAN game** and **Join a LAN game**.
2. On one console choose **Host a LAN game**. Its screen shows its address
   and who has joined.
3. On each of the others choose **Join a LAN game**. They find the host by
   themselves.
4. When everyone is in, press **Start** on the host (**Plus** on the Switch,
   **Enter** on the PC keyboard). The game starts everywhere at once. In the
   game each player joins with Start on their own controller.

Everyone plays from the **host's** saves. Joiners can pick a character from
the host's save or make a new one, and what they earn is kept on the host
console, ready for the next time they join it. A joiner's own saves are never
read or changed.

If someone leaves, or their connection stops for 10 seconds, they drop out
and the others play on. If the host leaves, the game ends for everyone.
More detail is in [docs/netplay.md](docs/netplay.md).

## HD textures

The PC launcher can redraw every texture in the game with an AI upscaler and
pack them into one file. It's made from your own disc and never leaves your
PC unless you copy it to your SD card. It needs the files extracted from
your disc in the `disc` folder next to the launcher; a `gdl.iso` alone
isn't enough for this.

1. Open `gdl-launcher.exe` and go to **HD textures**.
2. **Get the upscaler** (once, about 80 MB; it needs a graphics card with
   Vulkan).
3. **Build for this PC**: about 15 minutes on a fast graphics card. The game
   uses the pack from its next start.
4. **Build for the Switch**: a smaller pack that fits the Switch's memory.
   **Open the folder** shows it; copy `hd-textures.gtp` to `/switch/gdl/` on
   the SD card (or use **Copy to** with the card in your PC).

**Options > Graphics > HD Textures** in the game turns the pack off and on.
More in [docs/hd-textures.md](docs/hd-textures.md).

## Updates

Legacy Unbound updates itself. On the PC, the launcher's home page shows
**Update available** beside **Play** when there's a new release; choose
**Update**, and it downloads the new files, checks them and restarts. On the
Switch, the start screen shows a banner when there's a new release: press
**X** to download and install it (this is new and not yet tried on a
console).

Updates replace the program files only. They never touch your saves,
settings, game files or HD texture packs. More in [docs/updater.md](docs/updater.md).

## Troubleshooting and FAQ

**Why do I need my own copy of the game?**
Legacy Unbound is only code. Everything the game is made of (levels,
characters, sound, and the game's own tables of numbers) comes from your
disc. That's what keeps this project legal to share.

**Why does it need my `default.xbe`?**
Part of the game is made of tables of numbers inside the game's main file,
`default.xbe`. Legacy Unbound doesn't include them: it reads them from your
own copy each time it starts, which takes under a second.

**The launcher or the game says my game files are wrong.**
Only the US Xbox release works. Make sure the disc image is a full copy of
your own US disc. If you extracted the files yourself, the folder must
contain `default.xbe`.

**On the Switch the game doesn't start, or closes at once.**
Start the homebrew launcher by holding **R** while starting a game, not from
the Album. Check that `/switch/gdl/disc/default.xbe` (or `/switch/gdl/gdl.iso`)
is on the SD card.

**A LAN game doesn't find the host.**
Make sure everyone is on the same network and the same version. A **PC that
hosts** has to be let through Windows Firewall: Windows asks the first time;
allow it on private networks. If it still can't find it, put the host's
address in the joiner's `gdl.ini`, under `[net]`, as `address = ` followed by
the address on the host's screen.

**My Switch went to sleep during a LAN game and dropped out.**
Sleep turns off the Switch's Wi-Fi. Keep it awake during a LAN game.

**The movies don't play.**
Movie playback isn't finished yet.

**Can I play online?**
Not yet. LAN play works today.

**The game is too slow or stutters on the PC.**
Try **Options > Graphics** with a lower **Resolution**, **Anti Aliasing**
off, or **Frame Rate** at 30 fps.

### Reporting a problem

When the game stops or crashes it writes a log and, after a crash, a
`crash-` report. On the Switch they're in `/switch/gdl/` on the SD card
(`gdl.log`, `crash-*.txt`). On the PC, when you start the game from the
launcher, the log is `last-run.log` in your settings folder
(`%APPDATA%\gdl-port\gdl\`, see [Settings and saves](#settings-and-saves)),
and a crash report is in the game's folder, next to `gdl.exe`.
Please include them, with what you were doing and on which level, when you
report a problem. Never attach your game files.

## Building from source and contributing

[docs/build.md](docs/build.md) covers building every version yourself, the
tests, how the code is laid out, and how to contribute.
[docs/README.md](docs/README.md) lists the technical notes.

## License

The code in this repository is under the MIT license ([LICENSE](LICENSE)).
It covers the code only: this project contains no game assets, executables
or data from the game, and you need your own legally obtained copy of
Gauntlet Dark Legacy for the Xbox to play. See [NOTICE.md](NOTICE.md).

Gauntlet, Gauntlet Dark Legacy and related names and marks belong to their
respective owners. Legacy Unbound is an unofficial fan project, not
affiliated with or endorsed by them.
