# The screen tour

CI plays the game's key moments and checks what the screen shows: a level's end and its
stats, a level up, the shop, a death, the menus and game over. Every platform must show
the same words on the same frames, and matching pictures.

It exists because the stats screen once lost its labels and no check looked at it.

- [The text log](#the-text-log-gdl_screenlog)
- [The tour](#the-tour-screentourpy) and its [pictures](#pictures)
- [In CI](#in-ci), with the [HD packs](#hd-packs), [drop-in](#drop-in),
  [new-player and settings](#the-new-player-and-settings-checks) and
  [Saves pages](#the-saves-pages) checks
- [The long tour](#the-long-tour), for releases
- [Devices](#devices): the Switch, the Steam Deck and the RG552

Logs and pictures come from the player's disc, so they are never committed.

## The text log: GDL_SCREENLOG

`GDL_SCREENLOG=<file>` (`src/game/screenlog.c`) writes what each frame shows, read from
what the game queued for drawing:

```
frame 1252 screen 0x4012
frame 1363 text 8 "0" "578" ": 0" ": 6000" "A" "LV 6" "Stats"
frame 1363 pics 11 "BK_RUNE_STONE_02" "COIN" ...
```

- A line is written when `game_mode` changes, or when the texts or pictures differ from
  the last line.
- A string drawn a second time with a glow is listed again with a `*`. In a menu, the
  chosen entry is the one without its `*` twin.
- On the fixed clock every platform writes the same file, byte for byte.

Two test settings help the tour, each at a frame:

| Variable | What |
| --- | --- |
| `GDL_SCREENLOG_EXIT=<frame>` | puts player 1 on the level's exit, so the level ends as if they walked there |
| `GDL_SCREENLOG_EXP=<frame>:<n>` | gives player 1 n experience through the game's own `AddExp` |

Don't use the debug menu's level advance here: the game then skips the shop.

## The tour: screentour.py

```sh
python3 tools/scripts/screentour.py --exe build/ci-mac/gdl --disc <disc> [--work DIR] [--against DIR]
python3 tools/scripts/screentour.py --android [--work DIR] [--against DIR]
```

It plays two runs in A1 with one player and damage on, about 2 seconds together on the
Mac:

- **level** (`screentour_level_pad.txt`): the pause menu, a level up in play, the exit,
  the stats, the level-up page, the shop, the inventory, and back to the Tower.
- **death** (`screentour_death_pad.txt`): the player dies and returns to the Tower, then
  its menu, Quit Game, game over and the title.

Each screen in `CHECKS` must come in order, with its words. A check that fails on main
because of a known bug goes in `KNOWN` with its issue. When the fix lands, the tour fails
until the entry is taken out.

It prints `screen-tour <digest>`, a hash of both logs. `--against DIR` compares with
another platform's run and names the first line that differs. `--self-test` checks the
checks.

### Pictures

The runs also save one picture of each screen, drawn at 1280x960. With `--against`, each
is compared with the other platform's:

1. The game's 4:3 picture is averaged into 80x60 cells.
2. A cell differs when a colour channel is more than 16 apart.
3. More than 4 differing cells fails, and `diff-<frame>.ppm` shows them in red.

Averaging hides the edges that another window size draws differently, but one missing
number is still 17 cells. This catches words that are drawn but can't be seen, which the
text log can't.

### The same draw settings everywhere

Pictures only compare if every run draws the same way. So each run sets its look by name
(`gamecheck.LOOK`): the game's 4:3, the Xbox's button signs, 1x resolution, no
anisotropy and no MSAA, at 720 lines or more.

The game logs what it draws with (`gdl: draw settings: ...`), and the run fails if that
differs.

## In CI

- **The Mac and the PC** each run the tour. The digest goes in `build/screen-tour.txt`,
  and both machines' digests must be the same. When they aren't, compare
  `build/ci-state/screentour` (the Mac) with `build/ci-pc64/screentour` (the PC) with
  `--against`.
- **The Android emulator** runs it against the Mac's logs and pictures.

Pictures never travel between the machines, because they are made from the game.

### A second renderer on the PC

Instead, the PC compares its pictures with a second renderer (`tools/scripts/llvmpipe.py`).
The same `gdl.exe` draws the tour again on Mesa's llvmpipe, a software renderer. That
catches a difference in one GPU's driver on the merge that causes it.

- The exe is copied to a folder with Mesa's `opengl32.dll`, which Windows loads first.
- The limits are the tour's. A failure writes `diff-llvmpipe-<frame>.ppm`.
- Mesa is a pinned download, checked by its SHA-256 and kept in `~/.cache/gdl-mesa` or
  `GDL_MESA_DIR`. A failed download fails the step. `llvmpipe.py fetch` gets it ahead of
  time.

## HD packs

`tools/scripts/hdpack_check.py` builds small packs from the disc with the launcher's own
builder, and the game loads each one. It runs on the Mac and the PC.

- **The packs** hold eight of A1's textures, in Classic and in Detailed. A third, without
  its style, stands for a pack made before styles.
- **It passes when** the log names the pack, all eight textures are drawn from it, the
  words are the same as without a pack, and the picture changes.
- **On the Android emulator** the packs are brought in with **Import HD textures** and
  Android's file picker, as a player does. The pictures must match the Mac's.

## Drop-in

`tools/scripts/dropin_check.py` (about 90 seconds) checks joining a game under way:

- **A late join.** A third player joins 30 seconds in, catches up and plays. All three
  must have the same state hashes, and the new player must show the host's screens.
- **Taking a seat back** (`net_reclaim.py`), through a relay built with Go. It is skipped
  where there is no Go.
- **On the Android emulator,** it joins a game hosted on the Mac.

Consoles must be paced at the game's own speed. Otherwise the host finishes before anyone
joins.

## The new-player and settings checks

`tools/scripts/feature_check.py` plays through four things players see. Each check fails on
a build without its change.

| Check | What must happen | Runs on |
| --- | --- | --- |
| `controls` | a new player's first Play shows the Controls page, and the menu's Controls item shows it again | PC, Mac, Android emulator; the release gate's devices |
| `restart` | a new Frame Rate brings Restart now, the game starts again and has it | PC, Mac, Android emulator |
| `stats` | a save keeps every class's bought stats when a class never played is chosen | PC, Mac |
| `who` | with player 3 silent, then gone, both other consoles say so by name | PC, Mac |

- "Player 3 joined the game" is in the [drop-in](#drop-in) check on the PC and the Mac, and
  "player 2 left the game" in its Android run. "Lost the connection" is in the Mac's
  `rollback_drop_check` (`tools/ci.py`).
- **`GDL_GFX_RESTART_TEST=<pad script>`** lets a headless run offer Restart now. The game
  that starts again plays that pad script, and goes on in the same log and `GDL_SCREENLOG`.
- **CI only builds the Switch**, so Restart now is tried there by hand.

## The Saves pages

The launcher's code draws the start screen's Saves pages. `GDL_UI_TEXTLOG=<file>` writes
every string they draw, and `tools/scripts/ui_pages_check.py` checks the words on each
page (ctest `launcher_saves_words`).

The pages inside the game are checked by the long tour's `startsaves` run.

## The long tour

`tools/scripts/screentour_long.py` is for the release gate (`tools/rc_check.py`, part h).
It works like the short tour and takes about 20 seconds on the Mac.

| Run | What it shows |
| --- | --- |
| boss | the bot kills the castle's boss, then the stats, the shop with a Key bought, the Tower and the world's end story |
| save | saving, quitting, and loading that save |
| secret | a secret level, until its time runs out |
| options | the options menu and its pages |
| graphics | the port's Graphics page. Its words are checked, but it isn't compared, since each platform has its own options |
| movie | a movie's picture, and how many pictures were shown |
| four | four players in the Tower |
| startsaves | the start screen's Saves pages, inside the game |

**Some screens differ on purpose.** The save screens name the machine
(`src/platform/button_words.c`), so those words count as one. The Saves pages show folders
and times, so only the pages without them are compared.

**`GDL_START_SCREEN_SCRIPT=<file>`** drives the start screen, which a pad script can't
reach. Each line is a time in milliseconds and a button (`UP`, `OK`, `BACK`...),
`page <name>`, `shot <file>` or `end`. A script doesn't get the Controls page that a new
player sees before the first Play, unless `GDL_CONTROLS_SEEN=0` is set too.

**A release APK** runs it too. With `--ext`, its files go to the app's external folder,
where adb can read them.

**When writing a route:**

- `GDL_BOT` drives only while playing. A pad script handles the shop and menus.
- After a world's end story, START doesn't open the Tower menu for at least 1,500 frames.
- Menus remember the entry chosen last.
- Menus slide in over about 10 frames, and the stats count up for about 100, so take a
  picture a little after a screen first appears.
- A lone player who dies returns to the Tower. Game over needs Quit Game.

**Not covered:** the "both changed" sync question inside the game. The launcher's version
is checked.

## Devices

`tools/scripts/devices.py` runs the same checks on another machine. Every check takes
`--device SPEC`:

| Spec | Device |
| --- | --- |
| `android[:serial]` | an emulator or phone over adb |
| `android-ext[:serial]` | the same, with a release APK |
| `android:<ip>:5555` or `rg552` | the RG552, over Wi-Fi |
| `android-ext:<ip>:5555`, `android-ext:<serial>` or `odin2` | the AYN Odin 2, over Wi-Fi or USB |
| `ssh:<user@host>` or `deck` | the Steam Deck, or any Linux machine |
| `switch:<console>` or `switch` | a test Switch, through `tools/hw/hw.py` |

`rc_check.py --device SPEC` installs the release on the device first, then runs them all.
`devices.py --self-test` checks each runner without a device.

**The player's own files are safe.** On the Deck the game runs in `~/gdl-rc/game`, never
the player's folder. On the Switch the console's own `env.txt` is put back.

### Device names and keys

The names `rg552`, `odin2`, `deck` and `switch` read addresses from `GDL_RG552`,
`GDL_ODIN2`, `GDL_DECK` and `GDL_SWITCH_CONSOLE`. The Deck also uses `GDL_SSH_KEY`, `GDL_SSH_OPTS`, `GDL_SSH_GAME`,
`GDL_SSH_DISC` and `GDL_SSH_DISPLAY`.

Keep them in `tools/scripts/devices.env` as `KEY=value` lines (`GDL_DEVICES_ENV` names
another file). Git ignores it, and it is never committed.

### Every device run

- **No HD textures,** so the screens match the reference.
- **Small pictures.** `GDL_SHOT_CELLS=1` writes the 80x60 cells instead of a full
  picture, which is quick to fetch.
- **The disc on the device is used.** It is never copied again if it is already there.
- **A crash while exiting** fails the run too.

### In parallel

`rc_check.py` runs all devices at once, each with its own ports and folder, and makes one
report. Any failure fails the gate. `--serial` runs them one at a time.

### Screens off

A test device's screen is off whenever it isn't in use, failed runs included:

| Device | How |
| --- | --- |
| RG552 | brightness 0 between runs, and asleep at the end. Sleeping drops adb over Wi-Fi, so wake it and run `adb tcpip 5555` before the next run |
| Odin 2 | the same. Over USB (its serial in `GDL_ODIN2`) adb stays connected while it sleeps |
| Steam Deck | `DISPLAY=:0 xset dpms force off`, on the desktop. Not checked in Game Mode |
| Switch | hw.py turns it off |

## Contact sheet

After the tours, `rc_check.py` writes `build/rc-check/sheet-<version>-<machine>/index.html`
(`tools/scripts/contact_sheet.py`). It shows every screen on every platform side by side,
with differing cells in red. It holds the game's pictures, so never commit or upload it.
