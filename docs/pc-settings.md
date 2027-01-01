# Settings

Every setting in `gdl.ini`, on every platform. Most can be changed without
opening the file: in the game under **Options > Graphics** and **Options >
Controls**, or in the launcher ([launcher.md](launcher.md)).

- [The settings file](#the-settings-file)
- [The game files](#the-game-files)
- [Graphics](#graphics) and the [Options > Graphics page](#in-the-game-options--graphics)
- [Audio](#audio)
- [Controls](#controls)
- [Multiplayer, updates, reports and sync](#multiplayer-updates-reports-and-sync)
- [Switch only](#switch-only)
- [Checking it headless](#checking-it-headless)

How it works inside: [widescreen.md](widescreen.md) and
[frame-pacing.md](frame-pacing.md).

## Playing

In a release, start the launcher and press Play.

In a checkout, build first, then double-click `play.bat`. It runs
`build\w32\boot\gdlboot.exe` (or `build\ci-Win32\...`, which `tools/ci.py`
builds) with the game files in `assets\disc`. Set `GDL_DISC_DIR` or `GDL_EXE`
first to use others. If something is missing, it says how to make it.

A windowed `gdlboot.exe` runs until you close it. A headless one stops after
one frame unless `GDL_FRAMES` says otherwise.

## The settings file

`gdl.ini` is in the user folder, next to the saves:

| Platform | File |
| --- | --- |
| Windows | `%APPDATA%\gdl-port\gdl\gdl.ini` |
| Linux and Steam Deck | `~/.local/share/gdl-port/gdl/gdl.ini` |
| Mac | `~/Library/Application Support/gdl-port/gdl/gdl.ini` |
| Switch | `sdmc:/switch/gdl/user/gdl.ini` |
| Android | the app's internal storage |

- **Format:** `[section]` headers and `key = value` lines. Lines starting with
  `#` or `;` are comments. Upper and lower case are the same. Unknown names
  are skipped.
- **First run:** the first windowed run writes the file, with every default
  and a comment on each. A newer build adds its new settings and keeps your
  values, but not comments you wrote.
- **Editing it while the game or the launcher is open:** your changes stay when
  the game saves a setting, and apply from the next start.
- **A damaged file** (cut short or full of zeros after a power cut) gets what it
  lacks from `gdl.ini.bak`, the last whole one, which each start and each change
  of the sync key keep up to date. The damaged one stays as `gdl.ini.damaged`.
  To go back to the defaults, delete `gdl.ini`.
- **Environment variables:** every setting has one, and it wins over the file.
  On the Switch they go in `env.txt` ([switch.md](switch.md)).
- **Headless runs** (`GDL_HEADLESS=1`) don't read or write the file unless
  `GDL_CONFIG` names one, so tests never depend on a player's choices.

To use another place:

- `GDL_USER_DIR=<folder>` moves the whole user folder.
- `GDL_CONFIG=<file>` names another settings file.
- **Portable mode** keeps the settings, saves, HD pack and run files in
  `user-data/` beside the game. A `portable.txt` in the game's folder (on a
  Mac, beside the app) turns it on. The launcher's Graphics page switches it,
  and so does `gdl-launcher --cli portable on|off`. The first switch copies
  your current folder. `GDL_USER_DIR` wins over it, and headless runs ignore it.

### Settings file version

`[settings] version` is the file's format. Leave it alone. When a default
changes, an older file still holds the old one, so the game changes it once and
rewrites the file at the new version:

| Version | Platform | Old value | Becomes |
| --- | --- | --- | --- |
| 2 | all | `aspect = 4:3` | `auto` |
| 3 | all | `delay = 2` | `auto` |
| 4 | Switch | `interpolate = 0` | `1` |
| 5 | all | an empty `server` | the public server |
| 6 | Mac | `vsync = 0` | `1` |
| 7 | Mac | `scale = 0` | `3` |
| 8 | Android | `glyphs = xbox` | `auto` |

After that, the file keeps whatever you choose.

## The game files

| Setting | Variable | Default | Meaning |
| --- | --- | --- | --- |
| `[game] disc` | `GDL_DISC_PATH` | empty | the disc image, or the folder of extracted files, that you picked |
| `[game] controls_seen` | `GDL_CONTROLS_SEEN` | 0 | 1: the Controls page has been shown. 0: it comes up once more, before the next Play ([below](#the-controls-page)) |

Pick it in the launcher or on the start screen (**Game files**), or with
`gdl-launcher --cli disc <path>`. The image can have any name.

The game looks in this order (`src/platform/sdl/disc_pick.c`):

1. `GDL_DISC_DIR` and `GDL_DISC_IMAGE`, for tests and tools.
2. The one you picked, if it is there and is the US Xbox release.
3. The `disc` folder next to the game.
4. A disc image of the game next to it: `gdl.iso` first, then others by name.

Android's picker keeps its own choice ([android.md](android.md)).

## Graphics

These are under `[video]`.

| Setting | Variable | Default | Meaning |
| --- | --- | --- | --- |
| `fullscreen` | `GDL_FULLSCREEN` | 0 | 1: start in desktop fullscreen |
| `width`, `height` | `GDL_WIDTH`, `GDL_HEIGHT` | 0 | the window's size at start. 0: the largest multiple of 640x480 that fits |
| `scale` | `GDL_SCALE` | 0; 3 on a Mac; 1 on Android | internal resolution, N x 640x480 (1 to 8). 0: fit the window |
| `filter` | `GDL_FILTER` | `linear` | `linear` is smooth, `nearest` (or `sharp`) is sharp |
| `anisotropy` | `GDL_ANISOTROPY` | 16; 1 on Android | 1 (off), 2, 4, 8 or 16. Keeps slanted floors and walls sharp |
| `msaa` | `GDL_MSAA` | 4; 0 on the Switch and Android | 0 (off), 2, 4 or 8. Smooths edges |
| `aspect` | `GDL_ASPECT` | `auto` | the picture's shape ([below](#aspect-ratio-and-widescreen)) |
| `vsync` | `GDL_VSYNC` | 0; 1 on the Switch, Mac and Android | 1: no tearing, when the display's refresh rate suits the game |
| `interpolate` | `GDL_INTERPOLATE` | 1 | 1: about 60 fps. 0: the game's own 29.4 |
| `render_thread` | `GDL_RENDER_THREAD` | 1 | Mac and Android: draw on a separate thread ([render-thread.md](render-thread.md)). On Windows and Linux only the variable exists, off by default |
| `hd_textures` | `GDL_HD_TEXTURES` | `auto` | `auto`: the pack the launcher built. `off`, or a pack's path |
| `hd_style` | `GDL_HD_STYLE` | `classic` | the launcher's next HD build: `classic` or `detailed` |
| `movies` | `GDL_MOVIES` | 1 | 1 plays the movies, 0 skips them. A comma-separated list plays only those |

Headless runs use their own defaults, so reference frames never change:
640x480, `scale` 1, `anisotropy` 1, `msaa` 0, `aspect` 4:3, `interpolate` 0, no
HD pack and no movies.

### Window and fullscreen

- **Alt+Enter** or **F11** switches between the window and fullscreen. Neither
  key reaches the game.
- Fullscreen is borderless, at the desktop's own resolution, and hides the
  mouse pointer. Alt+Tab leaves the game in place.
- The window can be any size down to 320x240. Black bars fill what the picture
  doesn't cover.
- On a Windows screen with display scaling, as on a Retina Mac, `width` and
  `height` are in scaled units and the picture has the screen's real pixels:
  `width = 1280` is 1920 pixels at 150%.

### Internal resolution

The game still thinks it draws 640x480. The D3D layer draws it N times larger,
so everything lands in the same place, only sharper
(`src/platform/gl/gl_d3d.c`).

With `scale = 0`, N is the smallest whole number at least as tall as the
window's picture: 3x for both 1080p and 1440p fullscreen. `GDL_SHOT` saves
the picture at the internal resolution.

### Caps per device

Drawing more than twice the screen's lines is wasted, so each device offers
only the choices that suit it:

| Device | Highest resolution | Highest MSAA |
| --- | --- | --- |
| PC, Mac or Linux, 1080p screen | 4x (2560x1920 at 4:3) | 8x |
| 1440p screen | 6x | 8x |
| 2160p (4K) screen | 8x | 8x |
| Steam Deck (800 lines) | 3x | 8x |
| Switch, handheld or docked | 3x | 2x |
| Android handheld or phone | 3x at 720 lines, 4x at 1080, more on a taller screen | 4x |
| Android on a 4K TV | 8x | 4x |

**How the cap is worked out** (`gdl_config_apply_caps` in
`src/platform/sdl/config.c`):

- The resolution cap is the largest of 1, 2, 3, 4, 6 and 8 whose lines
  (480 x N) are at most twice the screen's real height.
- It is never below what Auto picks, never above what the GPU can draw, and at
  least 3x on Android.
- MSAA also stops at the GPU's own limit. Anisotropy has no cap.
- The game works it out again when the window changes size or screen, for
  example when a handheld is plugged into a TV. The launcher uses the first
  display.

**A value above the cap** is lowered at start, with a line in the log:

- One from `gdl.ini` is written back lowered. The exception is Android, when
  only the screen's cap is exceeded: the file keeps its value, since the
  device may be on a TV next time.
- One from an environment variable is lowered for that run only.
- Headless runs keep what they ask for.

### Texture filtering and anti-aliasing

The Xbox had neither. Both are limited to what the GPU offers, and the log says
what was used.

- **Anisotropy** applies to every texture the game samples smoothly. Some HUD
  art is sampled point by point and stays as it is.
- **MSAA** works together with `scale`. If the GPU can't do it, it is turned
  off and the log says so.

The defaults come from measurements:

- **Steam Deck** (1280x800, 4x HD pack): 16x anisotropy and 4x MSAA hold 60 fps
  with the GPU 15% busy.
- **Switch** (handheld, a busy A1): 16x anisotropy costs about 0.3 ms a frame.
  2x MSAA leaves no time to spare, and 4x drops to 44 fps.

### HD textures

The launcher builds `hd-textures.gtp` from your own disc. The game looks for it
next to `gdl.ini`, and on the Switch in the app's folder too.
[hd-textures.md](hd-textures.md) has the rest.

### Movies

Movies play in the 64-bit builds. In LAN and online games the host's choice
holds for everyone ([movies.md](movies.md)).

### Aspect ratio and widescreen

| `aspect` | Picture |
| --- | --- |
| `auto` | as wide as the window or screen, from 4:3 to 32:9 |
| `4:3` | the original |
| `16:9`, `16:10`, `21:9` or any `W:H` | that shape |
| `stretch` | 4:3 stretched to fill the window |

Widescreen shows more at the sides, with nothing distorted. Menus and the HUD
stay 4:3 in the middle.

### What the game counts as on screen

The game plays exactly as on a 4:3 screen at every shape: the same enemies
wake at the same time. [widescreen.md](widescreen.md) explains how, and how
the Win32 boot path differs.

### Frame pacing

The game always runs at its own 29.4 fps. `interpolate = 1` shows a blended
picture between each two of the game's, so the screen shows about 60.

`vsync = 1` works at 60, 90, 120, 144 and 240 Hz. At 75, 100 or 165 Hz it
stays off, because it would change the game's speed.
[frame-pacing.md](frame-pacing.md) has the details and the tools to measure it.

## In the game: Options > Graphics

The title screen's Options, the Tower's Settings and the menu in a level each
have a Graphics page. Left, right or A changes a line, and B goes back. Each
change is saved at once.

| Line | Setting | Choices | Takes effect |
| --- | --- | --- | --- |
| Frame Rate | `interpolate` | 60 fps, 30 fps | after a restart |
| Resolution | `scale` | Auto, 1x, 2x, 3x, 4x, 6x, 8x, up to the cap | at once |
| Widescreen | `aspect` | On (`auto`), Off (`4:3`) | at once |
| Fullscreen | `fullscreen` | On, Off (not on the Switch or Android) | at once |
| Vsync | `vsync` | On, Off (not on the Switch) | at once |
| Anti Aliasing | `msaa` | Off, 2x, 4x, 8x, up to the cap | at once |
| Anisotropy | `anisotropy` | Off, 2x, 4x, 8x, 16x | at once |
| Screen Filter | `filter` | Smooth (`linear`), Sharp (`nearest`) | at once |
| HD Textures | `hd_textures` | On (`auto`), Off. With no pack: `No pack`, or `Import pack` on Android | after a restart |

- **Resolution** shows real pixels, such as `1920x1440` or `Auto (1440p)`. The
  file keeps the scale number.
- **Lines that need a restart** say so while highlighted. Once you change one on
  the title screen's page, **Restart now** appears under the list. It closes the
  game and starts it again with the change, on every platform. Put the line back
  as it was and **Restart now** goes away.
- **In the Tower and in a level** there is no **Restart now**, so no progress is
  lost. The note there sends you to the title screen's page, where the change is
  waiting.
- **In a LAN or online game** there is none either. The change applies when the
  game starts again after it.
- **After Import pack** on Android, **Restart now** appears too, since the game
  reads a pack only when it starts.
- **A value only the file can set,** such as `aspect = 16:9`, is shown as it
  is. The game's font has no colon, so it appears as `16/9`.
- **An environment variable** still wins at the next start, and the log says
  so. **Restart now** is the exception: the run it starts keeps the choices you
  made on the page, whatever the variables say. When you start the game yourself,
  the variables win again.

The page is in every C build (Switch, Android, Linux, Mac and 64-bit Windows).
The Win32 boot path (`gdlboot.exe`) runs the original menus, so use the
launcher there.

The code is `src/game/gfx_menu.c` over `src/platform/sdl/video_options.c`,
reached through `src/game/patches.txt`. `src/game/gfx_restart.c` decides when
**Restart now** shows (ctest `gfx_restart`), and `src/game/net_title.c` starts
the game again, as it does after a netplay session (ctest `game_restart`). To
show the page headless, set `GDL_CONFIG` and use a pad script: from the title,
START, DOWN, A (Options), UP, A. A headless run never offers **Restart now**.

### The game's own options

Music and effects volume, stereo, screen position, difficulty, compass and
Multiplayer Mode are saved to the game's `GameOptions.opt` as they change, and
applied as the game starts (`src/game/prefs_save.c`). The original saved them
only along with a character, and never applied the saved volumes.

In a LAN or online game, the Graphics page, button pictures, volumes, stereo,
screen position and compass are each player's own. Difficulty and Multiplayer
Mode are shared ([netplay.md](netplay.md), "Each player's own options").

## Audio

| Setting | Variable | Default | Meaning |
| --- | --- | --- | --- |
| `[audio] volume` | `GDL_VOLUME` | 100 | master volume, 0 to 100 |

## Controls

`[keyboard]` holds player 1's keys and `[controller]` every pad's buttons, one
line per Xbox control:

| Control | Keyboard default | Controller default |
| --- | --- | --- |
| `a`, `b`, `x`, `y` | Z, X, C, V | a, b, x, y |
| `black`, `white` | S, A | rightshoulder, leftshoulder |
| `lt`, `rt` | Q, E | lefttrigger, righttrigger |
| `start`, `back` | Return; Backspace, Escape | start, back |
| `ls`, `rs` (stick clicks) | 1, 2 | leftstick, rightstick |
| `dpad_up`, `dpad_down`, `dpad_left`, `dpad_right` | T, G, F, H | dpup, dpdown, dpleft, dpright |
| `left_up`, `left_down`, `left_left`, `left_right` | arrows | (the left stick) |
| `right_up`, `right_down`, `right_left`, `right_right` | I, K, J, L | (the right stick) |

- **Several names:** up to four, separated by commas. An empty value unbinds
  the control.
- **Variables:** `GDL_KEY_<CONTROL>` and `GDL_BUTTON_<CONTROL>`, such as
  `GDL_KEY_START=Space`.
- **Key names** are SDL's: `Return`, `Space`, `Left Shift`, `Keypad 8`, `F1`.
  They name positions, so other keyboard layouts keep the same places. The
  launcher shows each key as your keyboard marks it: on a French one, the key
  marked A is saved as `Q` and shown as A. A key SDL has no name for goes by
  its number, as the Buttons page shows it: `Key 100`.
- **Button names** are SDL's, by Xbox position: `a b x y back guide start
  leftstick rightstick leftshoulder rightshoulder dpup dpdown dpleft dpright`,
  and the axes `lefttrigger righttrigger`. Stick axes such as `leftx` count
  their positive half.
- **A wrong name** is reported once in the log, and that control is left
  unbound.
- **Sticks:** a pad's sticks always stay the sticks. A key gives a full tilt.

**Button pictures.** `[controller] glyphs` (`GDL_GLYPHS`) picks the controller
the game shows:

| Value | Shows | Default on |
| --- | --- | --- |
| `xbox` | the original buttons | Windows, Linux, Mac |
| `switch` | the Switch button in each place (B, A, Y, X), a Pro Controller, and PLUS for START | Switch |
| `auto` | `switch` if the controller in hand at start has Nintendo-style letters, else `xbox` | Android |

### In the game: Options > Controls > Buttons

Every C build has this page. It changes the buttons of whoever opened the menu,
so each of four players can have their own.

- **To change a control,** press A on its line, let go, then press the new
  button (or a key, for player 1 on a computer). Whatever had that button gets
  the old one, or shares the new one if there was no old one, so nothing is left
  without a button. After 5 seconds with no press, nothing changes.
- **Pictures** is the `glyphs` choice, for every player. PLUS for START in the
  game's text follows when the game next loads its text.
- **Reset** goes back to the shared `[controller]` buttons, and to the default
  keys for player 1.
- **The prompts follow** the buttons of the player whose menu is open, or else
  player 1's.
- **In a LAN or online game** the page shows the buttons but only Pictures can
  be changed. Each player's own buttons still apply.

Changes are saved at once. `[controller] player1` to `player4`
(`GDL_PAD1_BUTTONS` to `GDL_PAD4_BUTTONS`) hold a player's own buttons as pairs
(`a=b; b=a; ...`). Empty means the shared ones.

The code is `src/game/buttons_menu.c` over
`src/platform/xdk/xapi/bindings.c`. The prompts are
`src/platform/xdk/gfx/button_glyphs.c`.

### The Controls page

**Controls**, the last line of the start screen's menu, says what each button
does in the game. A new player also gets it once, before the first Play: OK goes
on into the game, and Back returns to the menu. A `gdl.ini` from before this
page counts as having seen it.

- **The names are your own buttons:** player 1's bindings as they are now, by
  the `glyphs` choice, or the keyboard's keys when no controller is connected.
  It changes as you plug one in. White and Black show as L bumper and R bumper.
- **A control with no button** has no line.
- **The actions** are those of the game's default control style. Each was read
  from the game's code: the comment in `src/game/controls_help.c` says where.
- **Checks:** the ctest `controls_help` covers the names, the first Play and
  that nothing is cut off. `gdl_ui_shots <folder>` draws the page and the menu.

### Nintendo-style controllers

Face buttons go by position on every platform: the bottom one is the Xbox's A,
whatever is printed on it.

SDL goes by the letters on Nintendo pads unless told not to, so
`gdl_platform_init` sets `SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS` to 0
before the controllers start. The variable
`SDL_GAMECONTROLLER_USE_BUTTON_LABELS=1` overrides it. Android also needs the
swap table in `pad_layout.c` ([android.md](android.md), "Controllers").

ctest `xapi_pad_position_switch` and `xapi_pad_position_xbox` plug in a virtual
pad of each kind and check what the game reads. SDL's HIDAPI driver can't take
a virtual pad, so for that driver the test only checks the hint.

### Testing controllers headless

**Pad scripts** (`GDL_PAD_SCRIPT`, [xapi.md](xapi.md)) hand presses straight to
the game and skip the bindings. With `GDL_PAD_SCRIPT_RAW=1` they go through the
player's bindings, as a real pad does.

**Virtual pads** (`GDL_VPAD=<script>`, `src/platform/sdl/vpad.c`) go further: a
headless run takes the whole path a real controller does, with plugging in,
ports, bindings and the keyboard. Rumble is written to the log. Script lines:

| Line | Meaning |
| --- | --- |
| `<frame> plug <n> [xbox\|switch]` | plug in pad n |
| `<frame> unplug <n>` | unplug it |
| `<frame> pad <n> <SDL names>\|NONE` | hold these buttons (axes as `leftx=-32767`) |
| `<frame> key <SDL key names>\|NONE` | hold these keys (`Left_Shift` for "Left Shift") |

`tools/scripts/vpad_check.py --exe <gdl> --disc <disc>` checks that a script
gives the same game through virtual pads as through a pad script. It covers
four pads, swapped buttons, the keyboard, a pad unplugged and plugged back in,
and rumble. The Mac's `ci.py` runs it when the disc is there.

Virtual pads number their buttons by Xbox position, so they don't show what a
real Switch pad's letters do. The tests under "Nintendo-style controllers" do.

**Without a disc,** ctest `xapi_bindings` covers remapping, gdl.ini's names and
what is kept, `xapi_pad_slots` whose pad is whose on virtual pads, and
`game_buttons_menu` the Buttons page itself.

## Multiplayer, updates, reports and sync

| Setting | Variable | Default | Meaning |
| --- | --- | --- | --- |
| `[net] start_screen` | `GDL_START_SCREEN` | 1 | 0: skip the start screen |
| `[net] mode` | `GDL_NET` | `off` | `off`, `host`, `join`, `host-online` or `join-online` (with `GDL_NET_ROOM`) |
| `[net] address` | `GDL_NET_ADDRESS` | `auto` | the LAN host to join. `auto` looks for one |
| `[net] delay` | `GDL_NET_DELAY` | `auto` | input delay in frames, 1 to 10. `auto`: the host picks from the players' pings |
| `[net] port` | `GDL_NET_PORT` | 47474 | the UDP port the host listens on |
| `[net] server` | `GDL_NET_SERVER` | the public server | your own server as `host:port`. `off`: no online play |
| `[net] timeout` | `GDL_NET_TIMEOUT` | 20 | seconds of silence before a player is dropped |
| `[update] check` | `GDL_UPDATE_CHECK` | 1 | look for a new release at start. Nothing installs until you choose Update. Dev builds never look |
| `[update] url` | `GDL_UPDATE_URL` | empty | another release feed |
| `[update] restart` | `GDL_UPDATE_RESTART` | 0 | Switch only. 1: start the new version straight away |
| `[report] url` | `GDL_REPORT_URL` | empty | another report service. `off`: save reports in the settings folder and never send |
| `[sync] key` | `GDL_SYNC_KEY` | empty | your sync key. Anyone with it can read and replace your saves, so never share it |
| `[sync] url` | `GDL_SYNC_URL` | empty | another save service. `off`: never upload |

`GDL_REPORT_PROMPT=0` turns off the question after a crash.

More: [netplay.md](netplay.md), [updater.md](updater.md),
[report.md](report.md) and [cross-save.md](cross-save.md).

## Switch only

| Setting | Variable | Default | Meaning |
| --- | --- | --- | --- |
| `[switch] cpu_boost` | `GDL_NX_CPU_BOOST` | 1 | run the CPU at 1785 MHz while the game runs. The stock clock is too slow for full speed |
| `[switch] render_thread` | `GDL_RENDER_THREAD` | 1 | draw on a core of its own ([render-thread.md](render-thread.md)) |

## Checking it headless

Headless runs never show a window. These save what a player would see:

- `GDL_SHOT_WINDOW=N[,M...]` saves the window on frame N as
  `window-<N>.ppm`, black bars included.
- `GDL_SHOT` ([boot.md](boot.md)) saves the game's own back buffer.
- `GDL_FULLSCREEN=1` makes the hidden window the desktop's size.
- `GDL_GOTO=x,y,z@N` moves player 1 there on frame N, with the camera
  following, for places a new character can't walk to. In the Tower,
  `36.5,0,-105` is the Forsaken Province's gate.

```sh
GDL_HEADLESS=1 GDL_FRAMES=1500 GDL_SHOT_WINDOW=1500 GDL_WIDTH=1280 GDL_HEIGHT=720 \
  GDL_DISC_DIR=<disc> build/w32/boot/gdlboot.exe
```
