# Repeatable runs

A headless run with the fixed clock and a pad script must give the same
frames every time, so reference runs can be compared with each other and,
later, with xemu. This page lists what makes that hold and how to check it.

## Status

On the PC (2026-11-16), on the boot path ([boot.md](boot.md)): two runs of
3,000 frames match at every saved frame (one every 30), both in attract
mode, whose demo levels draw on the game's own `_rand`, and with
`tools/scripts/replay_pad.txt` driving the title, a new game, name entry,
character select, the Tower's opening text and walking about the Tower.
That script needs the boot path's pad-table redirect (the game passes its
own `XDEVICE_TYPE_GAMEPAD` table); without it the game sees no pads.

## Check it

```sh
python tools/scripts/replay_check.py --exe build/w32/boot/gdlboot.exe \
    --disc <main checkout>/assets/disc --pad-script tools/scripts/replay_pad.txt \
    --frames 3000 --every 30
```

Each run gets its own folder under `build/replay/` with an empty user
folder, so options and saves from one run can't reach the next. The script
compares the frames' SHA-1 and the logs (host addresses masked) and prints
`MATCH`, or the first frame and log line that differ. The saved frames are
game graphics: they stay under `build/`, are never committed, and should be
deleted when done.

## Sources of difference, and what the port does

| Source | Port |
| --- | --- |
| Wall clock: `time`, `GetTickCount`, `QueryPerformance*`, `KeQuerySystemTime`, `KeTickCount` | Game time only: frames of 1/60 s plus 1 us per read (boot glue, xapi `timer.c`). `time` starts at a fixed date (2001-11-01), so `_rand`'s self-seed repeats. |
| `rdtsc` | None in the code the boot path keeps. The only one in the XBE is in D3D's media-port interrupt, which is cut. |
| Pads | A pad script read by frame number (`GDL_PAD_SCRIPT`, [xapi.md](xapi.md)). |
| Files | Disc reads go through `gdl_fopen`; each run gets a fresh user folder. Free space is a fixed number. |
| Timers | `timeSetEvent` callbacks run at frame ends on the game thread, earliest first. |
| x87 control word | Set by the platform layer; see below. |
| SSE state | Game code has no SSE (a scan of every kept function found none), so MXCSR doesn't matter to it. |

### The x87 control word

The game's float code is x87 only, so its results depend on the control
word's precision and rounding fields. What the Xbox build does, read from
the player's XBE:

- The C runtime's start-up `_fpmath` calls `_setdefaultprecision`, which is
  `_controlfp(_PC_53, _MCW_PC)`: 53-bit precision, other fields untouched.
- `sin` and `cos` compare the current word with `0x027F` and load `0x027F`
  from a constant before `fsin`/`fcos` when it differs.
- Nothing else in kept code writes the word: `_control87` and `_ctrlfp`
  are the only `fldcw` sites, and their callers (`floor`, `modf`, the math
  error paths) are cut and bound to the host.

So the port uses `0x027F`: 53-bit precision, round to nearest, every
exception masked. `gdl_platform_init` sets it on the game thread after the
GL context and audio exist (a driver may change it), and
`gdl_platform_end_frame` checks it and puts it back, logging the first few
times it had changed. On the boot path `_fpmath` is stubbed, so this is the
only setting. New Windows threads, such as the ones the game creates,
start with `0x027F` too. `GDL_X87_CW=<hex>` overrides the word, for trying
values recorded in xemu. ctest's `platform_fpu` checks that the word is
set, restored after a D3D-style change to 24-bit precision, and that the
precision really reaches double division.

Still open:

- **xemu.** The rounding and mask fields come from the kernel's initial
  thread state, which the runtime leaves alone. `0x027F` is the value the
  runtime's own `sin`/`cos` treat as normal, but it hasn't been read from
  xemu yet (xemu isn't installed on the PC). Its GDB stub can read `fctrl`
  at `_main`.
- **`fsin`, `fcos` and friends** run as the original instructions on the
  host CPU. Their last bits can differ between CPU makers (the Xbox has a
  Pentium III), so runs repeat on one PC but may not match xemu or another
  vendor's CPU bit for bit.
- **Host threads.** The game's own `CreateThread` threads run on host
  threads. No difference has shown up yet; if one does, those threads are
  the next suspect.

## One maths library

The C builds (pc64, the Switch, Linux, the Mac) play LAN games with each
other, so they must compute the same game, bit for bit. Each platform's C
library rounds `sin`, `cos`, `atan2` and the rest its own way on some
inputs, and the game keeps the results: in a PC + Switch game in the
Cemetery (G3, 2026-11-28, 22 minutes in) a monster generator spawned on
the Switch and not on the PC. Players and the random seed still matched;
the generator's on-screen test (`ItemVisible`, from the camera, which the
state hash doesn't cover) had come out differently.

So the game's own code (`gdl_game`) takes `include/gdl_gamemath.h`
before anything else, which sends `sin`, `cos`, `tan`, `atan`, `atan2`,
`acos` and `log` to `src/game/gamemath.c`:

- `sin`, `cos` and `acos` are the Xbox's x87 results, in portable integer
  C (`src/functional/x87math`).
- `tan` is their quotient; `atan`, `atan2` and `log` are series in plain
  double arithmetic, within 1e-15 of the true value, with C11's special
  cases (signed zeros, infinities).
- `sqrt`, `floor`, `fmod` and `modf` are exact in IEEE arithmetic and stay
  the C library's.
- Every non-MSVC build compiles with `-ffp-contract=off` (no FMA
  contraction; Apple's clang contracts on arm64 by default).

`test_gamemath` (ctest) checks the answers against the C library, the
special cases, and a hash of the first 1,000 results' bits as the PC
computes them: a platform that computes another bit fails it. The 32-bit
MSVC reference build keeps the x87 C runtime, as the original.
