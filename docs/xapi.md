# XAPI on the host

`src/platform/xdk/xapi/` provides the 30 XAPI functions the game calls
([platform-api.md](platform-api.md)), on SDL2 and the C library. The header is
`include/xdk/xapi.h`. It is written from API names and the game's own calls, with no
XDK code.

Names that Windows also has become `gdl_<Name>`, so nothing collides. The tests are
in `src/platform/xdk/xapi/tests/`.

- [os](#os): strings, video and audio flags
- [pad](#pad): controllers, pad scripts and recordings
- [file](#file): files, paths and disc images
- [save](#save): save slots
- [timer](#timer): timers and the clock

## Beyond the 30

The game also calls these, which `symbols.txt` doesn't name yet:

| Function | Where the game uses it | Port |
| --- | --- | --- |
| `wsprintfW` (cdecl) | save name `L"%d"`, `SaveMeta.xbx` text `L"%lcName=%hs\r\n"` | `os.c`, a small formatter |
| `GetLastError`, `SetLastError` | (XAPI internals; handy for callers) | `os.c` |
| `GetTickCount` (stdcall) | the pad manager's one-second poll at start (it reads the kernel tick count through an inlined thunk) | `timer.c` |
| `timeKillEvent` (stdcall) | the sound driver's `sTimerEnable(0)` | `timer.c` |

`gdl_fopen` (file) and `gdl_pad_script_load`, `gdl_pad_rumble`,
`gdl_save_dir_name` are port helpers, not XAPI.

## os

| Function | Port |
| --- | --- |
| `lstrcpyA`, `lstrcatA` | `strcpy`, `strcat`; NULL arguments return NULL, as Win32 does |
| `lstrlenW` | counts 16-bit units; NULL is 0 |
| `OutputDebugStringA` | writes to stderr |
| `XGetVideoStandard` | `XC_VIDEO_STANDARD_NTSC_M` (1); `GDL_VIDEO_STANDARD=1/2/3` overrides it |
| `XGetVideoFlags` | `XC_VIDEO_FLAGS_HDTV_480p` (0x08): 480p allowed, no widescreen, no PAL 60 |
| `XGetAudioFlags` | `XC_AUDIO_FLAGS_STEREO` (0): stereo, no AC-3 or DTS |
| `XLaunchNewImageA` | see below |

The port says it is an NTSC-M console with stereo sound and 480p allowed.

`XLaunchNewImageA` is called when the hard disk is full and the player picks "Free
more blocks". There is no Xbox dashboard, so the port logs it and returns
`ERROR_NOT_SUPPORTED`, and the game continues without saving. Any other image path
logs and exits with status 0.

## pad

| Function | Port |
| --- | --- |
| `XInitDevices` | picks the source: a pad script, live pads, or none when headless |
| `XGetDevices` | the mask of connected ports |
| `XGetDeviceChanges` | insertions and removals since the last call; a pad pulled and replugged in between counts as both |
| `XInputOpen`, `XInputClose` | a handle per port, tied to the connection it was opened on |
| `XInputGetState` | buttons, the 8 analog buttons as 0-255 and the sticks as signed 16-bit; the packet number goes up only when the state changes |
| `XInputSetState` | rumble through `SDL_GameControllerRumble`, or HD rumble on the Switch (`gdl_host_rumble`, docs/switch.md); completes at once (`dwStatus` = 0) |
| `XInputGetCapabilities` | a standard gamepad (`XINPUT_DEVSUBTYPE_GC_GAMEPAD`) with every control and both motors |

How the game uses them (`gcontrolpadmanager`):

- **At start** it opens every connected port, then polls the pads for one second.
- **Each frame** it checks for changes, closes removed ports, opens new ones, and
  copies the 22-byte `XINPUT_STATE`. An analog button counts as down above 0x20.
- **Rumble** is skipped while the last one still reads `ERROR_IO_PENDING`.

### Live pads

Controllers take ports in the order they connect. Port 0 is always connected, for the
keyboard, and the first controller shares it. Black is the right shoulder button and
White the left.

These are the default keys. Players change them in `gdl.ini`
([pc-settings.md](pc-settings.md)):

| Keyboard | Pad (port 0) |
| --- | --- |
| arrows | left stick (full deflection) |
| I J K L | right stick |
| T F G H | D-pad up, left, down, right |
| Z X C V | A B X Y |
| A, S | White, Black |
| Q, E | left, right trigger |
| Enter | Start |
| Backspace, Escape | Back |
| 1, 2 | left, right stick click |

A headless run has no pads or keyboard, unless a script connects them.

### Pad scripts

`GDL_PAD_SCRIPT=<file>` replaces every real pad with a script. It is read by frame
number, so use it with the fixed clock. A bad script stops the run with exit status 2
and the line number.

```
# <frame> <port> <items...>     comments start with #
0   0 NONE                      # port 0 plugged in, nothing held
120 0 START                     # frame 120: Start held
+2  0 A LX=-32768 LY=100        # frame 122: A fully, stick left and a bit up
+30 0 A=128 RT=200              # analog values 0-255
200 1 B                         # port 1 plugged in at frame 200
300 1 UNPLUG
```

- A line sets the port's whole state from that frame on, until the next
  line for that port. A port is connected from its first line, and
  `UNPLUG` disconnects it.
- The frame is absolute, or `+N` after the previous line's frame. Lines
  for the same frame apply in file order.
- Items (case-insensitive): `UP DOWN LEFT RIGHT START BACK LTHUMB RTHUMB`;
  analog `A B X Y BLACK WHITE LT RT` (alone is 255, or `NAME=0..255`);
  sticks `LX= LY= RX= RY=` (-32768 to 32767, up is positive); `NONE`.

### Recording

`GDL_PAD_RECORD=<file>` writes what the game reads from every port as a pad script.
Play it back with `GDL_PAD_SCRIPT`. It holds no game data, so it can be committed.

**To record someone playing,** use the fixed clock at the game's own speed:

```sh
GDL_FIXED_CLOCK=1 GDL_FRAME_US=34000 GDL_REALTIME=1 GDL_PAD_RECORD=run.txt gdl
```

Without the fixed clock the frame numbers are approximate, and the file says so.

**To let a script handle the menus first,** add `GDL_PAD_LIVE=<port>@<frame>`. It
hands that port to a real controller from that frame. The other ports keep the script,
or the bot ([bot.md](bot.md)). The log says which controller it took. Use
`GDL_REALTIME=1@<frame>` to run at full speed until then.

## file

| Function | Port |
| --- | --- |
| `CreateFileA` | maps the Xbox path (below), then the five creation dispositions as Win32 has them; sharing, security and templates are ignored |
| `ReadFile`, `WriteFile` | synchronous; reading at the end succeeds with 0 bytes; writing past the end fills the gap with zeros |
| `CloseHandle` | file handles; anything else fails with `ERROR_INVALID_HANDLE` |
| `SetFilePointer`, `GetFileSize` | 64-bit positions; only XAPI's own save code calls them in the retail game, but they are cheap and tested |

The game uses these for `T:\GameOptions.opt` (32 bytes), and for `Game.xsv` and
`SaveMeta.xbx` in each save folder. `OPEN_ALWAYS` never shortens a file, as on the
Xbox.

Disc files are opened with the C library's `fopen` instead. `gdl_fopen(xbox_path,
mode)` maps those paths the same way.

### Paths

| Xbox | Host |
| --- | --- |
| `D:\...` and paths with no drive | the player's game files, read-only: `GDL_DISC_IMAGE` (their disc image) if set, else `GDL_DISC_DIR` (an extracted copy) |
| `T:\...` (title data), `U:\...` (user data, saves), `Z:\...` (cache), any other letter | `<user folder>/<LETTER>/...` |

- **The user folder** is `GDL_USER_DIR`, or the usual place for the platform. A
  headless run without `GDL_USER_DIR` uses `gdl-user` in the working directory, so
  tests never touch the player's saves.
- **Folders:** each drive's folder is made on first use. Folders inside it aren't, so
  a missing one gives `ERROR_PATH_NOT_FOUND`, as on the Xbox.
- **Names** match without regard to case, on every platform. `\` and `/` both work.
- **With no disc,** `D:\` fails with `ERROR_PATH_NOT_FOUND`.

### Disc images

`xiso.c` reads XDVDFS images, written from the format's public description. Both kinds
work: a bare XISO, and a full disc dump (the partition at 0x18300000, 0x0FD90000 or
0x02080000).

- The volume descriptor is at sector 32 of the partition, with the magic
  `MICROSOFT*XBOX*MEDIA`.
- Each folder is a binary tree of entries, sorted by name. If the search misses, the
  whole tree is walked, so an image sorted another way still works.
- Each open file has its own `FILE`, so threads don't share a position.
- Nothing in an image is trusted: a folder or a file that runs past the image's end
  can't be read, and a tree that loops gives each entry once. `gdl_fopen` never gives
  part of a file as all of it.
- When the game can't open or read a file it needs (a drive pulled, a file missing), it
  starts again at the start screen, which says so (`gdl_disc_failed`,
  `src/game/fakelib_files.c`). A headless run ends with exit code 72. With the start
  screen off, the game's own message box comes up, and stays.

## save

| Function | Port |
| --- | --- |
| `XCreateSaveGame` | makes `U:\<12 hex digits>\` with a `SaveMeta.xbx`, returns that path with its trailing `\` |
| `XFindFirstSaveGame`, `XFindNextSaveGame`, `XFindClose` | every folder in the root, sorted by name, with `XGAME_FIND_DATA` filled from the folder and its `SaveMeta.xbx` |
| `XDeleteSaveGame` | takes the slot off the game's lists; its files stay until the new save is whole (below) |
| `XCalculateSignatureBegin`, `Update`, `End` | SHA-1 of the data (20 bytes) |
| `GetDiskFreeSpaceExA` | fixed: 1 GiB free of 8 GiB; `GDL_DISK_FREE=<bytes>` overrides the free space |

There are eight slots, named `"0"` to `"7"`.

- **Saving:** the game deletes the slot, creates it, then writes `SaveMeta.xbx` and
  `Game.xsv` itself (`_XBOX_SaveGauntletPlayer`).
- **Loading:** it checks the stored signature, and drops the save if it doesn't match.
- **Free space:** it wants 0x1C000 bytes free on `U:\`, or offers the dashboard.
- **Folder:** it builds the path itself, `"U:\0000000000%0X\"` of the slot's
  character.

### Layout

```
<user folder>/U/000000000030/SaveMeta.xbx    slot "0": UTF-16LE, BOM, Name=<player>
<user folder>/U/000000000030/Game.xsv        signature (20) + player (0x2A74)
<user folder>/U/000000000031/...             slot "1"
<user folder>/T/GameOptions.opt              options (32 bytes)
```

- **Folder names.** A name of up to three characters becomes their UTF-16 units as one
  12-digit hex number, which is the path the game builds. A longer name becomes a hash.
- **`XGAME_FIND_DATA`** is 0x344 bytes: `WIN32_FIND_DATAA`, the folder at 0x140 and
  the name at 0x244. The name comes from `SaveMeta.xbx`.
- **Signatures** are plain SHA-1, so a save copies between platforms as it is. A save
  from a real Xbox has that console's signature and is refused.
- **Free space** is a fixed number, so runs repeat.

**Saves are cached.** The game's load and save menus read every save on every frame.
The port keeps their contents (`gdl_xapi_saves_generation`) until it changes one, so
those frames read nothing from the disk. A save changed outside the running game isn't
seen until then.

**Saves survive a crash.** A crash, a dead battery, a full disk or a pulled SD card leaves
the last whole save:

- Writing goes to `<name>.tmp`, which takes the file's place once it is whole and on the
  disk. The one before stays as `<name>.bak`.
- The game deletes a slot before it writes it. That delete changes nothing on the disk:
  the old save stays in place until the new `Game.xsv` replaces it.
- `Game.xsv` goes in place at the write of its last byte, not at `CloseHandle`. The game
  looks only at what `WriteFile` says, so this is how its own "save failed" can show.
- A write that fails never replaces anything.
- If `Game.xsv` is missing or damaged when opened, the newest whole copy is read: `.tmp`
  (only when the file is missing), `.bak`, then the `<folder>.old` that 0.9.8 and older
  left. The log says which.
- With no whole copy, reads fail. The game doesn't look at how much it got, and would
  otherwise show the character it loaded before.

[file-safety.md](file-safety.md) lists every case, and the tests.

**In a netplay session** `T:` and `U:` are served from memory
([netplay.md](netplay.md), "Each player's own characters"). Only a slot's owner writes
it to disk.

## timer

| Function | Port |
| --- | --- |
| `timeSetEvent` | fixed clock: runs from `gdl_timer_frame`; live clock: an SDL timer |
| `timeKillEvent` | stops it; an unknown id gives `MMSYSERR_INVALPARAM` |
| `GetTickCount` | milliseconds of game time (`gdl_clock_us() / 1000`), with the busy-wait rule below |

The game sets one timer, a 20 ms tick for the sound driver (`sTimerCallback`).

- **Fixed clock:** due callbacks run at the end of each frame, on the main thread,
  earliest first. The 20 ms tick runs 5 times every 6 frames, the same in every run.
- **Live clock:** an SDL timer thread calls it, as on the Xbox.
- **`GetTickCount` on the fixed clock:** time stands still within a frame, but the pad
  manager waits in a loop for 1000 ms to pass. So each further call in a frame adds
  1 ms. It never goes back, and depends only on the calls made.

### `_time` and determinism

The game's `_rand`, called before any `_srand`, seeds itself from `time()`. On the
fixed clock that must be a fixed value, or runs won't repeat. The boot path's `time`
gives a fixed date plus the game's time. See [determinism.md](determinism.md).
