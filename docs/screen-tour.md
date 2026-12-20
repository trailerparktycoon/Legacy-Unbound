# The screen tour

CI's check of the screens that come after the game's key events: a
level's end and its stats, a level up, the shop and the inventory, a death,
the pause and Tower menus, game over. Each screen must show its words, the
same words on the same frames on every platform, and look like the other
platforms' picture of it. It was made for Legacy-Unbound #13: after a level
the stats screen showed the numbers without the Gold, Kills and Exp labels,
and no check looked at that screen.

## The text log: GDL_SCREENLOG

`GDL_SCREENLOG=<file>` (`src/game/screenlog.c`, off unless set) writes
what each frame shows, read after the frame from what the game queued for
drawing, with no hooks in the decomp's code:

- text: mb_font's `messages[]`, where every `DrawText`, `DrawTextScaled`,
  `DrawGlowText`, `DrawStringText`, caption and scroll text ends up
  (`MBDrawText`); hidden ones left out. A string drawn with a second
  texture (`AltTex`: `DrawGlowText`'s glow, a menu's entries) is listed
  again with a `*` before it, so a menu's chosen entry is the one listed
  without its `*` twin.
- pictures: mb_blit's `BlitInstanceList` (in use, not hidden), by texture
  name (an animation's frames by its first one's).

A line when `game_mode` changes, and a line of each kind when its set
(sorted, each once) differs from the last one written:

```
frame 1252 screen 0x4012
frame 1363 text 8 "0" "578" ": 0" ": 6000" "A" "LV 6" "Stats"
frame 1363 pics 11 "BK_RUNE_STONE_02" "COIN" ...
```

On the fixed clock the same run writes the same file on every platform: the
Mac's arm64 build, the PC's pc64 and the Android emulator write the same
log, byte for byte, with the window hidden or with no window at all.

Two test hooks for the tour, each at a frame, off unless set:

| Variable | What |
| --- | --- |
| `GDL_SCREENLOG_EXIT=<frame>` | in a level, player 1 onto its exit (the first item of type 9 that isn't the hidden one, `player_collis_exit`'s test): the game ends the level as one walked there, on to the stats and the shop |
| `GDL_SCREENLOG_EXP=<frame>:<n>` | player 1 gains n experience through the game's `AddExp`, so the levels it makes come up in play and on the shop's level-up page |

The debug menu's level advance (`set_advance`, `skip_wave` 12) is not used:
it ends the level before the players reach state 5, and `init_shop` then
skips the shop.

## The tour: screentour.py

```sh
python3 tools/scripts/screentour.py --exe build/ci-mac/gdl --disc <disc> [--work DIR] [--against DIR]
python3 tools/scripts/screentour.py --android [--work DIR] [--against DIR]
```

Two runs into A1 (`GDL_START_WAVE=0x100`), one player, damage on, on the
fixed clock, about 2 s together on the Mac:

- level (`screentour_level_pad.txt`, 2,000 frames): the pause menu opened
  (START) and closed (B); 3,000 experience at frame 1100, a level up in
  play; player 1 on the exit at 1130; A every 66 frames through the
  level's stats, the level-up page, the shop, the inventory and the select
  screen's Done, back to the Tower.
- death (`screentour_death_pad.txt`, 3,150 frames): player 1 standing
  still until the grunts kill them and the game sends a lone player back to
  the Tower; the Tower menu, its Inventory, then Quit Game, Yes, the game
  over screen and the title.

Each screen in `CHECKS` must come in its order with its words (a game mode,
words that must all be on screen at once, a pattern some strings must
match), and the run must stop at its frame limit. The level-end stats need
its three lines, `Gold: N`, `Kills: N` and `Exp.: N`. Checks that fail
on main today are listed in `KNOWN` with their issue: reported, not
failed, until the fix lands, and then the tour fails until the entry is
taken out. None today: #13's labels were, until #386 filled them.

The tour prints `screen-tour <digest>`, the SHA-256 of both logs' lines
(each ended with `\n`, so a `\r\n` file counts the same) cut to 32 hex
digits. The log is written in binary mode for the same reason: the PC's
first run wrote `\r\n` through Windows' text mode, the same screens with
another digest. `--against DIR` compares both logs line by line with another
platform's run (its `--work`) and names the first line that differs.

### Pictures

The same runs save the window (`GDL_SHOT_WINDOW`, 1280x960 asked, the size the Mac's Retina window
and the devices draw at: at 640x480 the PC's thin HUD lines moved the
cells below past the limit; on the Mac
a hidden window, since the offscreen driver has no GL) on one frame per
screen (`CHECKS`' last column). The tour first checks the screen's words
are still on screen on that frame, so a picture is always of its screen.
With `--against`, each picture is compared with the other platform's: the
game's 4:3 picture (`interp_pictures.py`'s `reduce`) averaged into 80x60
cells, a cell differing when a colour channel is more than 16 apart. More
than 4 differing cells fails, with a diff picture (`diff-<frame>.ppm`, the
differing cells red) in the run's folder. Averaging takes out the edges
that another window size rasterises differently: the emulator's 2400x1080
pictures against the Mac's 1280x960 differ in 0 cells on all 14 screens
(at interp_pictures' 320x240 cells they differ in 0.3 to 1.4% of them,
as much as a missing word). One 4-digit number erased from the stats
picture differs in 17. This catches words drawn but not seen (a blend or
texture that goes wrong on one GPU), which the text log can't.
`--self-test` checks the checks on made-up logs and pictures (ci.py's unit
step).

Nothing is committed: the logs and pictures are output of the player's
disc. Each machine keeps them in its work folder.

## In CI

- ci.py's state step (the Mac's arm64 build) and pc64 step (the PC's MSVC
  build, the reference) run it (`screen_check`) after the fight check. The
  digest goes in `build/screen-tour.txt`. Two machines' digests must be the
  same; when they aren't, compare `build/ci-state/screentour` (the Mac)
  with `build/ci-pc64/screentour` (the PC) with `screentour.py --against`.
- ci.py's android step runs it on the emulator against the Mac's logs and
  pictures (`--against build/ci-state/screentour`): the same words on the
  same frames, and pictures within the limit.

PC against Mac pictures aren't compared: no picture goes between the
machines. The Switch, the Steam Deck, the RG552 and
Linux under WSL are for the release gate's longer tour (below).

### The same draw settings everywhere

Every run of the short and long tours, on every platform and device, must
draw at 720 lines or more, in the game's 4:3, with the Xbox's button signs,
or its pictures don't compare with the others'. The game logs what it
draws with once its window is up (`gdl: draw settings: window 1280x960,
aspect 4:3, signs xbox`), and `screentour.py`'s `tour_settings` fails the
run, naming the setting and the log, when it differs or isn't there. The
size itself isn't one value: a desktop draws 1280x960, a Switch 1280x720
or 1920x1080, so only the lines are held to a floor. At 0.9.8 the PC's
tours drew at 640x480 and were 56 to 456 cells off every other platform;
this check fails such a run on the merge that causes it, on the PC, the
Mac and each device (rc_check's device checks run the same code).

The screen-tour digest doesn't take the size: a run that fails the
settings check posts no digest, and the devices' runs, at other sizes,
must keep the PC's digest.

### A second renderer on the PC

PC against Mac pictures still don't travel between the machines: the
cells are output made from the game's pictures, and nothing made from
the game goes to GitHub. The PC compares its pictures against a second
renderer on the PC itself instead (`llvmpipe_check` in the pc64 step,
`tools/scripts/llvmpipe.py`):

- The same `gdl.exe` draws the short tour again on Mesa's llvmpipe, a
  software renderer. Windows loads `opengl32.dll` from the exe's folder
  before System32, so the exe and its DLLs are copied to
  `build/ci-pc64/llvmpipe/exe` with Mesa's `opengl32.dll` and the
  libraries it needs, and `GALLIUM_DRIVER=llvmpipe` picks the renderer.
  The game doesn't change.
- Each picture must be within the tour's limits of the GPU's run: a cell
  differs when a colour channel is more than 16 apart, and at most 4 of
  the 80x60 cells may (`TOL`, `LIMIT`, as rc_check's device checks). A
  failure names each screen, its run and frame, and its cell count, and
  writes a diff picture beside the GPU's (`diff-llvmpipe-<frame>.ppm`).
- Why llvmpipe: at 0.9.8 the PC on NVIDIA drew the tour's metal frames
  darker than the Switch, the Steam Deck (radeonsi) and llvmpipe under
  WSL, which matched each other cell for cell. The release check was the
  first to see it; this check sees it on the merge that causes it.
- Mesa is a download, never committed: mesa-dist-win's pinned release
  (MIT), checked against the SHA-256 pinned in llvmpipe.py
  (`MESA_SHA256`, the one GitHub lists for the release asset), in
  `~/.cache/gdl-mesa/<version>` outside the clone, or `GDL_MESA_DIR`. The
  check fetches it when it isn't there (7-Zip unpacks it), and a failed
  download or hash fails the step rather than skipping it, so a CI
  runner can't let a GPU difference through by not having Mesa. Only a
  host that isn't Windows skips. `python tools/scripts/llvmpipe.py fetch`
  fetches it ahead of time.
- `llvmpipe.py --self-test` (ci.py's unit step) compares made-up
  pictures: the same, a spot within the limit, a block over it (named by
  screen and frame) and a missing picture; a bad Mesa download fails the
  check and isn't kept, and a host that isn't Windows skips.

## HD packs

`tools/scripts/hdpack_check.py` (ci.py's `hd_check`, in the state step on
the Mac and pc64 on the PC; about 10 s on the Mac) makes small packs from
the player's disc with the launcher's own builder
(`gdl-launcher --cli texpack build`), and the game loads each one:

- The packs hold eight of A1's textures (`KEYS`). Every other texture is
  `original`: the choices file (`GDL_HD_CHOICES`) sets that over each
  line of the shipped picks and of the styles' folder lines, because the
  builder always reads those before the file. Classic sends the eight
  through the quickest model (`realesr-animevideov3`), and Detailed
  through its own (`pbrify-span-4x`). The upscaler comes from
  `upscaler_check.py`'s cache, fetched there by the launcher
  (`texpack fetch`) the first time.
- A copy of the Detailed pack with its style flags cleared stands for a
  pack made before styles: `texpack info` must call it Classic.
- The level run, to frame 1210, with no pack and then with each pack.
  The log names the pack with its 8 textures, all 8 are drawn from it,
  the words on screen are the no-pack run's line for line, and A1 behind
  the pause menu changes in 0.5% of its pixels or more (2 to 6% on the
  Mac).
- On the Android emulator (android step) the Mac's three packs are
  brought in as a player brings them: copied to `Download/`, the app's
  "Import HD textures" shortcut (`IMPORT_HD`) opens Android's file
  picker, uiautomator goes through its roots drawer to Downloads and taps
  the file, and `HdPack` copies it next to `gdl.ini` (logcat says how
  many bytes). The game then loads that copy by its path, because a
  headless run reads no `gdl.ini`, so `auto` would look elsewhere. The
  pictures must match the Mac's (screentour.py's cells). The textures
  change 3 to 4% of the picture there, after the game decodes the BC7 the
  emulator's GPU lacks.

## Drop-in

`tools/scripts/dropin_check.py` (ci.py's `dropin_check`, state on the Mac
and pc64 on the PC; about 90 s):

- A late join (`netrun.py --late`, LAN, consoles paced at 30 frames a
  second). A host and joiner 1 start together, and joiner 2 says hello
  30 s in. It must join the game under way as player 3, catch up and play
  live. The three consoles' state hashes must match, and from 60 frames
  after it caught up, joiner 2 must show the host's screens
  (`GDL_SCREENLOG`, every 30 frames). On the Mac it catches up at about
  frame 850 and is compared on 47 frames.
- A seat reclaim (`net_reclaim.py`, online through a `gdl-relay` built
  from `server/` with Go). The Mac has no Go, so there it is skipped and
  ci.log says so, as for the other relay checks.
- On the Android emulator (android step, `--android`), the host and
  joiner 1 run on the Mac, and the emulator joins 30 s in through
  10.0.2.2. It joins as player 3 and catches up at about frame 930, with
  the same state hashes and screens as the host.

Unpaced runs don't work for this: a host plays 2,400 frames in 4 s, before
anyone joins. And with a single joiner, `GDL_NET_PLAYERS=1` leaves the
host waiting in its lobby.

## The Saves pages

The start screen's Saves pages (docs/cross-save.md) are drawn by the
launcher's UI code (`ui_saves.c`). `GDL_UI_TEXTLOG=<file>`
(`launcher/ui_font.c`, off unless set) writes every string they draw, and
the launcher's headless screenshot marks where each page starts.
`tools/scripts/ui_pages_check.py` draws `saves-menu`, `saves-pick`,
`saves-confirm`, `saves-done`, `saves-code`, `saves-entry`,
`saves-sync`, `saves-pair` and `saves-ask` from the sample saves, and
checks each page's words. The both-changed question must offer "Keep this
device's", "Use the other device's", Choose and Decide later. The ctest
`launcher_saves_words` runs it in every launcher build: the PC's and the
Mac's ci.py, and Linux.

What's still missing: the same pages inside the game, where Android and
the Switch show them. They come from the same `ui_saves.c` drawing, but a
check would have to drive the in-game start screen to reach them. The
pages' pictures are also left out: they are drawn on the CPU, not the
GPU.

## The long tour

`tools/scripts/screentour_long.py` is for the release gate, not every
build: `tools/rc_check.py`'s step h runs it on each machine's staged
asset. It takes about 20 s on the Mac, headless. Each run is a pad script
and settings on the fixed clock, with the same word checks, pictures and
digest as the short tour:

| Run | Settings | What it shows |
| --- | --- | --- |
| boss | `GDL_START_WAVE=0x105` (A6), `GDL_BOT=0` from frame 900, `GDL_NO_DAMAGE=1` | the bot kills the castle's boss (by about frame 5820); then the stats, the level page, the shop with a Key bought twice (gold 6000 to 5800, keys 2), the inventory, the select screen, the Tower and the world-complete story ("Congratulations!", "You have recovered the Shard", "To recover all eight shards...") |
| save | the same | Save on the select screen ("Choose a Location to Write to", "Save Complete"), Quit, the title's Load and its slot ("Load Complete"): the character comes back at level 6 with 5800 gold, and the Tower's next story |
| secret | `GDL_START_WAVE=0xc00` (S1: the secret levels are world 12), the bot | "Lab", "GRAB COINS BEFORE TIME RUNS OUT", and the map screen when time runs out |
| options | the title | the options menu and its pages Audio, Game Options, Compass and Controls, each opened with A and closed with B |
| graphics | the title | the port's Graphics page. It lists what each platform has (Fullscreen on a desktop only), so its words are checked but it isn't in the digest or compared across platforms |
| movie | `GDL_MOVIES=1` | midway.wmv: its picture at frame 150, and gdl.log's count of the pictures shown |
| four | `four_players_pad.txt` | four players in the Tower; GDL_GAMECHECK's report says all four are in play |
| startsaves | `GDL_START_SCREEN_SCRIPT` | the start screen inside the game, from the save run's saves: its Saves pages Export, Import that file, "Replace all your saves?", Replaced, Restore a backup, Download saves and Sync, each page's words (`GDL_UI_TEXTLOG`) and picture |

Some screens are each platform's own by design:

- The save screens name the machine ("The Mac HardDisk will now be
  accessed"; "PC" on Windows, Linux and the Steam Deck; "Switch" and "SD
  Card" on the Switch; "device" and "storage" on Android,
  `src/platform/button_words.c`). The digest and `--against` count those
  words as one (`screentour.same_everywhere`).
- The start screen's Saves pages show this machine's folders and file
  names with the time. Their words are checked, but they are left out of
  the digest. Only the pictures without either (the menu, Download and
  Sync) are compared.

`GDL_START_SCREEN_SCRIPT=<file>` (`src/game/net_screen.c`) drives the
start screen, which runs before the game's frame clock, so a pad script
can't reach it. Each line is a time in milliseconds and a button (`UP`,
`DOWN`, `OK`, `BACK`...), `page <name>` (a mark in `GDL_UI_TEXTLOG`),
`shot <file>` (the screen's picture) or `end`. It shows the start screen
even headless or with `GDL_FRAMES`, and ignores the real pads.

How the routes were found:

- `GDL_BOT` drives in play only (`game_mode` 0x4010). Otherwise it kept
  port 0 through the shop, and a pad script couldn't press anything there.
- After the world-complete story, START doesn't open the Tower menu again
  for at least 1,500 frames, so the save run saves from the select screen
  after the shop instead.
- The menus' cursor order: the select screen is Done, Save, Change, Load,
  Quit. The title's character menu is New, Load, Back. The start screen's
  Saves menu is Export, Import, Restore a backup, Upload, Download, Sync.
- In the logs, the selected entry of the select screen and the title's
  menus is the one drawn glowing (`*`). In the Tower and pause menus it is
  the one drawn plain.

On the Android emulator every run matches the Mac's line for line, with
the same digest. A release APK runs it too: the test settings work in every
build (the native code is the same), and with `--ext` (android.py run
`--ext`) every run file goes to the app's external files folder (the
settings' files by path, `GDL_LOG`, and `GDL_SHOT_DIR` for the pictures).
adb reads them from there with no `run-as`, which a release APK refuses.
rc_check's step h runs the tour that way on the staged APK.

Not covered yet, for Part 4: the "both changed" question inside the game.
On a desktop it takes the mock report service, two devices set up with the
launcher's CLI as `sync_e2e.py` does, and the game started with the sync
key. On Android the game's own saves on the emulator would also have to
diverge, and the launcher's CLI doesn't run there. The launcher's version of
the question is checked by `launcher_saves_words`.

For Part 4 (the Switch, the Steam Deck, the RG552), each device needs a
runner that starts the game with a run's settings and pad script and
brings back `screen.txt`, `ui.txt` and `window-<n>.ppm`, as
`gamecheck.run_android` does over adb. The pad scripts, the start-screen
script and the checks stay the same.

## Devices

`tools/scripts/devices.py` runs every game-side check on another machine
with the same pad scripts, settings and checks. Each check
(`screentour.py`, `screentour_long.py`, `gamecheck.py`, `fighthash.py`,
`netcheck.py`, `dropin_check.py`) takes `--device SPEC`, and every run
that would go to Android goes to that runner instead
(`gamecheck.run_android`), which brings the run's files back here:

| Spec | Device | How |
| --- | --- | --- |
| `android[:serial]` | an emulator or phone over adb | `android.py run`; `adb reverse` for the mocks |
| `android-ext[:serial]` | the same, a release APK | the run files in the app's external files folder (`--ext`), no `run-as` |
| `android:<ip>:5555` or `rg552` | the RG552, adb over Wi-Fi | `adb connect` first |
| `ssh:<user@host>` or `deck` | the Steam Deck (any Linux machine) | the game in `GDL_SSH_GAME` (rc_check unpacks the staged tarball into `~/gdl-rc/game`; the player's own folder is never touched), the disc in `GDL_SSH_DISC` (`~/legacy-unbound/disc`, the one already there), runs in `~/gdl-tour` (its `user/` kept from the save run to startsaves), `DISPLAY=:0` for the pictures (`GDL_SSH_DISPLAY`), files by scp, the mocks through `ssh -R` |
| `switch:<console>` or `switch` | a test Switch (the test Switch) through `tools/hw/hw.py` | the run's settings in `sdmc:/switch/gdl/env.txt` (the console's own kept and put back), its files in `sdmc:/switch/gdl/tour/` over sys-ftpd, the run through hw.py's settle, takeover and launch (nxlink), the mocks on this machine's LAN address |

Netplay is UDP, which adb reverse doesn't carry. So a device's late join
reaches the host here at this machine's LAN address, and the emulator at
its own alias for it (10.0.2.2). `rc_check.py --device SPEC` installs the
release under test first (`install`: the APK, the Linux tarball, or
`gdl.nro` in hw.py's `sd/`) and runs them all. `devices.py --self-test`
(ci.py's unit step) checks each runner's commands without touching a
device: a dry run, and the Switch against a stand-in for hw.py's FTP.

### Device names and keys

The names `rg552`, `deck` and `switch` read the device's address from
`GDL_RG552`, `GDL_DECK` and `GDL_SWITCH_CONSOLE`. Those, and the Deck's
`GDL_SSH_KEY` (passed as `ssh -i`) and `GDL_SSH_OPTS` (more ssh options),
default from `tools/scripts/devices.env` (or the file `GDL_DEVICES_ENV`
names), `KEY=value` lines that the environment overrides. The file is
git-ignored: LAN addresses and key paths stay on each machine and are
never committed. On the PC, Git Bash rewrites Unix-style path arguments into
Windows paths; the runner sets `MSYS2_ENV_CONV_EXCL` and passes remote
paths untouched.

### Every device run

- `GDL_HD_TEXTURES=off`, so a device with packs installed draws the same
  screens as the reference.
- `GDL_SHOT_CELLS=1`: the game writes each picture as the 80x60 cells the
  tour compares (`gdl_shot_cells` in `src/platform/gl/gl.c`, the same 4:3
  crop and averages as `screentour.cells`; 14 KB instead of megabytes), so
  fetching pictures over Wi-Fi or FTP is quick. On the Mac the cells match
  the full pictures' on all 14 screens and the startsaves pages.
- The disc already on the device is reused: Android's `push-disc --sync`
  skips a device whose disc has this one's digest (else one tar stream
  sends it, docs/android.md), the Deck reads its
  own disc, and the Switch has its own on the SD card. The whole disc is
  never pushed again.
- A crash after a clean stop fails the run (`crash-after-stop.txt`): the
  game's process dying in logcat after the run's last frame on Android, a
  new crash report in hw.py's launch log on the Switch.
- Switch: launched through Sphaira (`--sphaira`, `GDL_SWITCH_LAUNCH`), a
  stale `exit-state.txt` deleted first, hw.py's settle before the files
  are fetched (FTP stalls while Sphaira is up), each file fetched on its
  own with up to 4 tries.

### In parallel

`rc_check.py` runs every `--device` at once, one worker per device, each
line prefixed with the device (`[rg552] ...`), each with its own ports
and work folder (`device-<spec>` in the gate's work folder), and one
report at the end; any device's failure fails the gate. The Mac's
emulator run goes alongside them. `--serial` runs them one after another,
for debugging. This machine's heavy-job lock (`tools/heavy_lock.py`) is
held only for its own work: the reference tours and the emulator. The
devices' runs don't take it, since their work is on the device.

### Screens off

The rule (the owner's): a test device's screen is off whenever it isn't
in use. Not the PC's or the Mac's. Each device runner turns its screen on
for a run and off after it, failed runs too (`try`/`finally`), and
`finish()` at the end of the gate leaves it off:

| Device | Off | Notes |
| --- | --- | --- |
| RG552 | `settings put system screen_brightness 0` between runs; `KEYCODE_SLEEP` at the very end | Sleeping the RG552 (Android 9) drops adb over Wi-Fi, so it sleeps only after the last run. The gate then says to wake it and run `adb tcpip 5555` (over USB, or from the PC) before the next one. Brightness is put back before each run. Not done on an emulator. |
| Steam Deck | `DISPLAY=:0 xset dpms force off` | Works on the desktop session; under Game Mode (gamescope) xset may not reach the panel, unverified. |
| Switch | hw.py's settle, which ends in its `screenOff` | |

## Contact sheet

`tools/scripts/contact_sheet.py` (rc_check's step h, after every tour)
writes one HTML page per machine and release,
`build/rc-check/sheet-<version>-<machine>/index.html`. It shows every
screen of the short and long tours side by side per platform, scaled to
320x240. Under each one are the cells that differ from the first column
(this machine's), in red, with their count. Screens drawn each platform's
own way (the Graphics page, and the Saves pages showing folders or the
time) are marked as such rather than counted. The pictures are the
game's, made from the player's disc, so the sheet stays under `build/`:
never committed, attached or uploaded.

## What it found

| Date | Build | Result |
| --- | --- | --- |
| 2026-12-18 | the long tour on the Android emulator | The save screens said "The PC HardDisk will now be accessed" and "do not turn off your PC" on Android, because `button_words.c` had only Mac, PC and Switch. Fixed: "The device storage will now be accessed", "your device". |
| 2026-12-17 | Mac arm64 and the Android emulator (gdl35), main at 5683650 | #13 reproduces on both: the stats page draws `": 0"` and `": 6000"` with no labels. `pile_descs` (`lbl_00127968`, `char *[3]`) holds three host pointers 16 bytes apart, each to an empty string: the run-time data fill leaves the three label strings empty. The words are never drawn, not drawn invisibly. Both logs are the same, frame for frame (digest `998a3627...`), and the 14 pictures differ in 0 cells. |

## Later

The release gate's long tour: a boss, a world's end and the way back to
the Tower, a purchase in the shop, a secret level, save, quit and load,
every option page, the story screens, four players, on the Switch, the
Deck and the RG552 too. Notes for it:

- A screen's frame is where the log says it first came; take a shot a few
  frames on, once the screen has finished opening (menus slide in over
  about 10 frames, the stats' piles grow for about 100).
- Menus keep their cursor: the Tower menu opens on the entry chosen last.
- `init_shop` skips the shop when no player is in state 1 or 5 (a death,
  or `skip_wave` from 2 up but 12).
- A lone player who dies goes back to the Tower (`IN TOWER`) with no
  input; game over needs Quit Game (or every player out in a
  multi-player game).
