# Repeatable runs

A headless run with the fixed clock and a pad script gives the same frames every time, so runs can be
compared. This page says what makes that hold, and how to check it.

- [Check it](#check-it)
- [Sources of difference](#sources-of-difference-and-what-the-port-does)
- [One maths library](#one-maths-library): why every platform computes the same game

## Check it

```sh
python tools/scripts/replay_check.py --exe build/w32/boot/gdlboot.exe \
    --disc <main checkout>/assets/disc --pad-script tools/scripts/replay_pad.txt \
    --frames 3000 --every 30
```

Each run gets its own folder under `build/replay/`, with an empty user folder. The script compares the
frames and the logs, and prints `MATCH` or the first difference.

The saved frames are the game's graphics, so never commit them, and delete them when you're done.

## Sources of difference, and what the port does

| Source | Port |
| --- | --- |
| Wall clock: `time`, `GetTickCount`, `QueryPerformance*`, `KeQuerySystemTime`, `KeTickCount` | Game time only: frames of 1/60 s plus 1 us per read (boot glue, xapi `timer.c`). `time` starts at a fixed date (2001-11-01), so `_rand`'s self-seed repeats. |
| `rdtsc` | None in the code the boot path keeps. The only one in the XBE is in D3D's media-port interrupt, which is cut. |
| Pads | A pad script read by frame number (`GDL_PAD_SCRIPT`, [xapi.md](xapi.md)). |
| Files | Disc reads go through `gdl_fopen`; each run gets a fresh user folder. Free space is a fixed number. |
| Timers | `timeSetEvent` callbacks run at frame ends on the game thread, earliest first. |
| x87 control word | Set by the platform layer; see below. |
| SSE state | On the 32-bit boot path the game code has no SSE (a scan of every kept function found none), so MXCSR doesn't matter to it. |
| The 64-bit builds' float mode (MXCSR, FPCR) | Round to nearest with denormals kept, checked at each frame's end as the x87 control word is: a library built with `-ffast-math` turns denormals off. |

### The x87 control word

On the 32-bit boot path the game's float code depends on the x87 control word. The port uses `0x027F`:
53-bit precision, round to nearest, no exceptions. The Xbox's C runtime sets that precision, and its
`sin` and `cos` treat `0x027F` as normal.

`gdl_platform_init` sets it, and each frame's end checks it, since a graphics driver may change it.
`GDL_X87_CW=<hex>` overrides it. ctest's `platform_fpu` checks all this.

Still open on the boot path:

- **xemu.** The value hasn't been read from a running Xbox or xemu.
- **`fsin` and `fcos`** run on the computer's own processor. Their last bits can differ between makers.
- **The game's own threads** run on normal threads. No difference has shown up.

## One maths library

Players on different platforms play together, so every build must compute the same game, bit for bit.
But each platform's C library rounds `sin` and the rest its own way. That once made a monster generator
spawn on the Switch and not on the PC, 22 minutes into a game.

So the game's code uses the port's own functions (`include/gdl_gamemath.h`, `src/game/gamemath.c`):

- **`sin`, `cos`, `acos`:** the Xbox's results, in portable integer C (`src/functional/x87math`).
- **`tan`, `atan`, `atan2`, `log`:** plain double arithmetic, the same everywhere.
- **`sqrt`, `floor`, `fmod`, `modf`:** exact on every platform, so they stay the C library's.
- **`qsort`, `bsearch`:** the Xbox's steps (`src/functional/crtstr/search.c`). With equal keys, each C
  library leaves them in its own order, or finds another one.
- **Every compiler but MSVC** uses `-ffp-contract=off`, so none merges a multiply and an add.

`test_gamemath` (ctest) fails if a platform computes one bit differently.
