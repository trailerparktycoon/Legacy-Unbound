# XAPI on the host

`src/platform/xdk/xapi/` (library `gdl_xdk_xapi`, header
`include/xdk/xapi.h`) replaces the 30 XAPI functions the game calls
([platform-api.md](platform-api.md)) on SDL2 and the C library. It is
written clean-room from the API names, the decorated names (all stdcall,
`_Name@N`) and the game's own call sites, read from the player's XBE for
observation only. Tests are in `src/platform/xdk/xapi/tests/` and run
headless under ctest.

Names that Win32 also has are `#define`d to `gdl_<Name>` in `xapi.h`
(`src/platform/xdk/README.md`), so nothing collides with kernel32, user32
or winmm on Windows.

## Beyond the 30

The game also calls a few XAPI helpers that `symbols.txt` doesn't name yet,
so they are missing from the platform-api.md counts. The port provides them
too:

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

The port is an NTSC-M console set to stereo with 480p allowed. The game
reads `XGetVideoStandard() == PAL_I` and then the PAL 60 Hz flag to choose
its refresh rate, and `!(XGetAudioFlags() & MONO)` for its stereo option.

`XLaunchNewImageA` is called once, from the memory-card check: when the
hard disk lacks free blocks the player can pick "Free more blocks", and the
game boots the dashboard's memory screen (`lpTitlePath` NULL, reason
`XLD_LAUNCH_DASHBOARD_MEMORY`, parameter 1 `'U'`, parameter 2 the blocks
needed). There is no dashboard, so the port logs the request and returns
`ERROR_NOT_SUPPORTED`; the game's next instruction already carries on as
"continue without saving". Any other image path logs and exits with
status 0, since the port runs no other XBE.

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

How the game uses them (shell3d's `gcontrolpadmanager`): `Initialize`
calls `XInitDevices`, `XGetDevices(XDEVICE_TYPE_GAMEPAD)`, opens every
present port with `XInputOpen(type, port, XDEVICE_NO_SLOT, NULL)` and
reads its capabilities, then polls the pads for one second of
`GetTickCount`. Each frame `ReadControlPadStates` calls
`XGetDeviceChanges`, closes removed ports, opens inserted ones, and copies
the 22-byte `XINPUT_STATE` into its own record; an analog button counts as
down above 0x20. `SetRumble` skips the call while the last
`XINPUT_FEEDBACK` still reads `ERROR_IO_PENDING`. The structs are packed
to 2 bytes to match (`XINPUT_STATE` 22 bytes, rumble at offset 0x42 of the
feedback); `GDL_XDK_SIZE` checks them on the 32-bit build.

### Live pads

SDL game controllers take ports in the order they connect; hot-plug comes
through `gdl_pad_event`. Port 0 is always connected, for the keyboard, and
the first controller joins it there. Black is the right shoulder button,
White the left. SDL's Y axes are flipped to point up, and triggers are
scaled to 0-255.

The tables below are the default bindings; players change them in
`gdl.ini` (`[keyboard]`, `[controller]`, [pc-settings.md](pc-settings.md)).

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

Headless runs (`GDL_HEADLESS=1`) open no real pad and have no keyboard
pad: no port is connected unless a script says so.

### Pad scripts

`GDL_PAD_SCRIPT=<file>` replaces every real pad with a script, so tests and
reference runs can drive the game. It is read by frame number
(`gdl_clock_frame()`), so use it with the fixed clock (the default when
headless). A bad script stops the run with exit status 2 and the line
number.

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

`GDL_PAD_RECORD=<file>` writes every port's state, as the game reads it,
as a pad script: one line each time a port's state changes, the first at
frame 0. Play with the fixed clock (`GDL_FIXED_CLOCK=1`, which a windowed
run doesn't turn on by itself) and the file replays the same run through
`GDL_PAD_SCRIPT`; without it the frames are approximate and the file says
so in its first line. It also works under a script, which turns a script
with `+N` frames into absolute ones. A recording holds no game data and
can be committed.

A person can record a run to replay later (for example to re-render it
headless at other settings): play windowed with `GDL_FIXED_CLOCK=1`,
`GDL_FRAME_US=34000` and `GDL_REALTIME=1`, which holds each picture until
its time on the wall clock so the fixed clock runs at the game's own speed
(in-between pictures half a frame earlier with `GDL_INTERPOLATE=1`;
`GDL_REALTIME=1@<frame>` starts holding at that frame), and
`GDL_PAD_RECORD=<file>`. `GDL_PAD_LIVE=<port>@<frame>` lets a script drive
the menus and hand that port to the controller (and on port 0 the
keyboard) from that frame on, while the other ports keep the script, or
`GDL_BOT` (docs/bot.md). The recording holds every port, so it replays the
whole run through `GDL_PAD_SCRIPT` without the person, the script or the
bot.

With a script the live pads aren't opened, so `GDL_PAD_LIVE` opens the
first game controller SDL knows for its port alone (and one plugged in
later), and keeps it read while another window has the focus. The log
says which controller it took (`gdl: GDL_PAD_LIVE: player 1's controller
is ...`, or that there is none and the keyboard drives the player) and
when its first input came.

## file

| Function | Port |
| --- | --- |
| `CreateFileA` | maps the Xbox path (below), then the five creation dispositions as Win32 has them; sharing, security and templates are ignored |
| `ReadFile`, `WriteFile` | synchronous; reading at the end succeeds with 0 bytes; writing past the end fills the gap with zeros |
| `CloseHandle` | file handles; anything else fails with `ERROR_INVALID_HANDLE` |
| `SetFilePointer`, `GetFileSize` | 64-bit positions; only XAPI's own save code calls them in the retail game, but they are cheap and tested |

The game's own calls: `T:\GameOptions.opt` (32 bytes, read with
`OPEN_EXISTING`, written with `OPEN_ALWAYS`, flags
`FILE_FLAG_RANDOM_ACCESS | FILE_ATTRIBUTE_NORMAL`), and in each save folder
`Game.xsv` (a 20-byte signature, then 0x2A74 bytes of player data) and
`SaveMeta.xbx`. `OPEN_ALWAYS` never truncates, so a shorter rewrite leaves
the old tail, as on the Xbox. Disc files are not opened through XAPI:
game code builds `"D:\" + name` and calls fakeps2's `sceOpen`, which uses
the C library's `fopen` (the XBE also holds `d:\MOVIES\%s.wmv`). For
those the module exports `gdl_fopen(xbox_path, mode)`, which maps the path
the same way (a file in a disc image comes back as a read-only temporary
copy). The game layer routes fakeps2's `fopen` to it.

### Paths

| Xbox | Host |
| --- | --- |
| `D:\...` and paths with no drive | the player's game files, read-only: `GDL_DISC_IMAGE` (their disc image) if set, else `GDL_DISC_DIR` (an extracted copy) |
| `T:\...` (title data), `U:\...` (user data, saves), `Z:\...` (cache), any other letter | `<user folder>/<LETTER>/...` |

- The user folder is `GDL_USER_DIR`, else SDL's pref path for
  `gdl-port/gdl` (on Windows under `%APPDATA%`, on the Mac under
  `~/Library/Application Support`). A headless run (`GDL_HEADLESS=1`)
  with no `GDL_USER_DIR` uses `gdl-user` in the working directory instead,
  so tests never read or write the player's saves. The drive folders are made on first
  use; folders inside them are not, so a missing one gives
  `ERROR_PATH_NOT_FOUND` as on the Xbox.
- `\` and `/` both separate; `.` and `..` are folded (never above the drive).
- Names match case-insensitively on every host: each part of the path
  takes the existing entry's spelling, and a new file keeps the name the
  game gave it.
- With no disc set, `D:\` fails with `ERROR_PATH_NOT_FOUND` and one log line.

### Disc images

`xiso.c` is a clean-room XDVDFS reader written from the format's public
description: 2048-byte sectors; the volume descriptor at sector 32 of the
partition with the magic `MICROSOFT*XBOX*MEDIA` at its start and at 0x7EC,
the root folder's sector and size after the first magic; each folder a
table of entries forming a binary tree (left and right subtree offsets in
4-byte units, the data's sector and size, attributes, name length, name),
sorted by upper-cased name. Lookups take the binary search, then walk the
whole tree if it misses, so an image sorted some other way still works.

Both kinds of image work: a bare XISO (the partition at offset 0) and a
full disc dump, where the partition starts at 0x18300000 (first-generation
discs, like this game's), 0x0FD90000 or 0x02080000. Each open file reads
through its own `FILE`, so threads don't share a position.

## save

| Function | Port |
| --- | --- |
| `XCreateSaveGame` | makes `U:\<12 hex digits>\` with a `SaveMeta.xbx`, returns that path with its trailing `\` |
| `XFindFirstSaveGame`, `XFindNextSaveGame`, `XFindClose` | every folder in the root, sorted by name, with `XGAME_FIND_DATA` filled from the folder and its `SaveMeta.xbx` |
| `XDeleteSaveGame` | removes the folder and everything in it |
| `XCalculateSignatureBegin`, `Update`, `End` | SHA-1 of the data (20 bytes) |
| `GetDiskFreeSpaceExA` | fixed: 1 GiB free of 8 GiB; `GDL_DISK_FREE=<bytes>` overrides the free space |

How the game saves (`code\game`'s `_XBOX_SaveGauntletPlayer` and
`_XBOX_LoadGauntletPlayer`). There are eight slots, named `L"0"` to `L"7"`
with `wsprintfW(L"%d")`. To save, the game deletes the slot, creates it
with `CREATE_NEW`, then writes `SaveMeta.xbx` itself (BOM +
`Name=<player>\r\n` in UTF-16) and `Game.xsv` (the 20-byte signature
followed by the 0x2A74-byte player). It doesn't use the returned path. It
builds the folder path as `"U:\0000000000%0X\"` of the slot character, and
`_XBOX_LoadSaveGameList` takes the slot back from the last two hex digits
of `szSaveGameDirectory`. Loading compares the stored signature with a
fresh one, and a mismatch drops the save. Before saving,
`_XBOX_VerifySavePossible` wants 0x1C000 bytes (7 blocks of 16 KB) free on
`U:\`, or it offers the dashboard (see `XLaunchNewImageA`).

### Layout

```
<user folder>/U/000000000030/SaveMeta.xbx    slot "0": UTF-16LE, BOM, Name=<player>
<user folder>/U/000000000030/Game.xsv        signature (20) + player (0x2A74)
<user folder>/U/000000000031/...             slot "1"
<user folder>/T/GameOptions.opt              options (32 bytes)
```

- **Folder names.** A save name of up to three UTF-16 characters becomes
  those units written as one 12-digit hex number, which is exactly the
  path the game builds (`L"0"` is `000000000030`). A longer name becomes
  48 bits of its 64-bit FNV-1a hash with the top bit set. The Xbox's own
  scheme isn't needed: only names, not folders, travel with the game.
- **`XGAME_FIND_DATA`** is `WIN32_FIND_DATAA` (0x140 bytes), then
  `szSaveGameDirectory[260]` at 0x140 and `szSaveGameName[128]` (WCHAR) at
  0x244, 0x344 bytes in all, checked by `GDL_XDK_SIZE` and the test.
  Attributes are `FILE_ATTRIBUTE_DIRECTORY`, and the times are the
  folder's modification time. The name comes from `SaveMeta.xbx`'s
  `Name=` line, or the folder name if it has none.
- **Signatures** are plain SHA-1 of the bytes passed in, the same with or
  without `XCALCSIG_FLAG_NON_ROAMABLE`. The game does check them on load,
  but only against what this port computes, so a save copies between PCs
  and Macs as it is. Saves from a real Xbox carry the console's keyed
  signatures and won't verify; importing one would mean re-signing it.
- **Read once per change.** The game's load and save menus list the saves
  and load every one of them each frame they are up
  (`XBOX_LoadSaveGameList`), and the load opens `Game.xsv` read-write. The
  port keeps the list and each save file's bytes (64 KB or less) until it
  next changes a save or the user folder (`gdl_xapi_saves_generation`),
  so those frames read nothing from the disk: with 8 saves a frame went
  from 126 ms to 0.2 ms on the PC and from 645 ms to 2.5 ms on the Switch
  (`xapi_save bench [frames]`; on the Switch as an NRO with `bench` among
  its arguments). Only a save changed
  outside the running game goes unseen until then.
- **Crash-safe.** A handle with write access on `T:\` or `U:\` works on
  `<name>.tmp`, a copy of the file, from its first write (an open that
  only reads makes no copy, and is no rollback barrier);
  `CloseHandle` syncs it and puts it in
  place, keeping the version before as `<name>.bak`. `XDeleteSaveGame`
  keeps the slot as `<folder>.old` (replacing the one before), since the
  game saves a slot by deleting it and writing it again; Find never lists
  it. A save file that is missing when opened comes back from its `.bak`,
  else from the slot's `.old` folder, with a `gdl: save ... taken back`
  line. So a crash, a dead battery or a pulled SD card mid-save leaves the
  last whole save, never half of one. Each file's `.bak` and each slot's
  `.old` are also there to copy back by hand.
- **Free space** is a fixed number, so runs repeat. The test sets
  `GDL_DISK_FREE` low to take the game's "not enough free blocks" path.
- **Netplay sessions** serve `T:` and `U:` from memory instead
  (`savestore.c`, docs/netplay.md "Each player's own characters"): every
  file call above works on the session's set, and only a slot's owner
  writes it to its disk, through the same crash-safe path.

## timer

| Function | Port |
| --- | --- |
| `timeSetEvent` | fixed clock: runs from `gdl_timer_frame`; live clock: an SDL timer |
| `timeKillEvent` | stops it; an unknown id gives `MMSYSERR_INVALPARAM` |
| `GetTickCount` | milliseconds of game time (`gdl_clock_us() / 1000`), with the busy-wait rule below |

The game sets one timer: the IOP sound driver's `sTimerEnable(1)` calls
`timeSetEvent(20, 1, sTimerCallback, 0, TIME_PERIODIC)`, a 50 Hz tick
that polls the sound banks (`_bankPoll`). The callback is stdcall with five
arguments (`ret 0x14`); `sTimerEnable(0)` kills it.

- **Fixed clock.** A timer set at game time `t` with delay `d` is due at
  `t + d`, then every `d` if periodic. `gdl_timer_frame`, which the SDL
  layer calls at the end of every frame before the clock advances, runs
  every callback due by the frame's end time, earliest first (ties by id),
  until none is left. So the 20 ms tick runs in frames 1, 2, 3, 4, 5, 7,
  8, ... (5 calls every 6 frames), on the main thread, the same in every
  run. A timer set or re-armed from a callback still runs in this frame if
  it falls due in it.
- **Live clock.** An SDL timer thread calls the callback, as the Xbox ran
  it on its own timer thread.
- **`GetTickCount` under the fixed clock.** The clock stands still within
  a frame, and the pad manager's `Initialize` busy-waits for 1000 ms of
  `GetTickCount`. So each further call in the same frame advances the count
  by 1 ms, the count never goes back, and after a spin it holds until the
  frame clock catches up. The number depends only on the calls made, so it
  stays deterministic.

### `_time` and determinism

The C runtime's `time()` has two callers, both in the game's own
`_srand` and `_rand` (shared code, not the CRT). `_srand(seed)` calls
`time()` and throws the result away, then uses `seed`. But `_rand` called
before any `_srand` seeds itself from `time(NULL)` (the flag at its
first-call byte), and every later number then depends on the wall clock.
Under the fixed clock the port must give that call a fixed value, or
reference runs won't repeat. That belongs in the game layer, not the CRT:
`time` in the generated copy should go to a port function that returns
the fixed clock's seconds from a fixed epoch (or `GDL_TIME=<seconds>`)
when `gdl_config.fixed_clock` is set. The decomp is unchanged; see
`docs/handoff.md`. On the boot path the glue's `time` already does this
(a fixed date plus game time), and replays repeat; see
[determinism.md](determinism.md).
