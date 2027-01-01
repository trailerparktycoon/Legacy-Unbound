# The boot path: the game's own x86 code on 32-bit Windows

`gdlboot.exe` runs the original game's own x86 code from the player's `default.xbe`, with the
Xbox's libraries cut out and replaced by the port's. It is the reference build: what the C
builds are compared with.

Game code, fakeps2 and the C runtime functions that never reach the Xbox kernel run as the
original bytes, at their original addresses.

- [Status](#status)
- [Build and run](#build-and-run)
- [How it is put together](#how-it-is-put-together)
- [Known gaps](#known-gaps)

## Status

The game boots to the title, plays attract mode, and plays through the menus into the Tower and
the levels, with sound. It skips movies ([movies.md](movies.md) says why). Without
`GDL_HEADLESS` it runs in a window with a keyboard or controller.

Things worth knowing:

- **Pacing.** The game paces itself: `MBEndFrame` waits until 34 ms have passed, so it runs at
  29.4 fps. Vsync is off here, because on a 60 Hz screen it makes each frame wait for another.
- **Constants that look like pointers.** The relocation recovery can take a number for an
  address of a cut function. So cut functions are still defined at their original addresses, and
  the number keeps its value.
- **Labels.** 0xD5A46 is `IDirectSoundBuffer_SetMixBinVolumes`, not `SetPitch`
  ([audio.md](audio.md)).

## Build and run

```sh
pip install capstone
python tools/scripts/extract_xiso.py --iso "<orig>/Gauntlet - Dark Legacy (USA).iso" --out <main checkout>/assets/disc
cmake -S . -B build/w32 -G "Visual Studio 17 2022" -A Win32 -DGDL_DATA_DIR=<main checkout>/assets/disc
cmake --build build/w32 --config RelWithDebInfo --target gdl_boot
ctest --test-dir build/w32 -C RelWithDebInfo -L game        # boot_first_frame, boot_attract
GDL_DISC_DIR=<disc> GDL_FRAMES=0 build/w32/boot/gdlboot.exe   # run until it stops; log on stderr
```

This builds only on 32-bit Windows, with the player's `default.xbe` and capstone. Otherwise
configure skips it. What it writes under `build/<dir>/boot/` holds the game's bytes, so it is
never committed.

| Variable | Default | Meaning |
| --- | --- | --- |
| `GDL_DISC_DIR`, `GDL_DISC_IMAGE` | | `D:\`: an extracted disc or the disc image ([xapi.md](xapi.md)) |
| `GDL_USER_DIR` | SDL's pref path (`gdl-user` in the working directory when headless) | the other drives (xapi lane) |
| `GDL_FRAMES` | 1 headless, 0 windowed | stop after this many frames (`D3DDevice_Swap` calls); 0 runs until the window is closed |
| `GDL_TIMEOUT` | 60 | seconds without a frame before the run is called hung |
| `GDL_SHOT` | | frames to save as `boot-<N>.ppm` in the working directory, e.g. `60,700` |
| `GDL_SHOT_WINDOW` | | frames to save as `window-<N>.ppm`: the window as presented ([pc-settings.md](pc-settings.md)) |
| `GDL_SHOT_DIR` | | the folder those pictures (and `GDL_START_SCREEN_SCRIPT`'s shots) go to, else the working folder; Android test runs of a release APK use its external files folder (docs/screen-tour.md) |
| `GDL_SHOT_CELLS` | | `1`: save those pictures as the 80x60 cells the screen tour compares (14 KB each), for runs on devices (docs/screen-tour.md) |
| `GDL_TRACE` | | imports to log with their first four stack arguments, ecx, edx and caller, e.g. `_D3DDevice_SetTexture@8,_XInputGetState@8` (400 calls each) |
| `GDL_TRACE_FROM` | 0 | frame to start tracing at |
| `GDL_WAV` | | fixed clock only: write the mix to this WAV file, frame by frame (run with `SDL_AUDIODRIVER=none`) |
| `GDL_HOOK` | | game functions (gdl.syms names or `0x` addresses) to log on entry with stack arguments, ecx, eax and a backtrace; `GDL_HOOK_LIMIT` calls each (60) |
| `GDL_FRAME_STATS` | 0 | 1: print the wall time between frames at the stop (mean, median, 99%, min, max; [pc-settings.md](pc-settings.md)) |
| `GDL_WIDE_VIEW` | 1 | 0: leave the game's own 4:3 on-screen tests alone in widescreen, for comparisons ([pc-settings.md](pc-settings.md)) |
| `GDL_PROFILE` | 0 | 1: sample the game thread every millisecond and print the busiest functions at the stop |
| `GDL_WARP`, `GDL_TELEPORT`, `GDL_WATCH`, `GDL_GOD`, `GDL_WOBJS` | | level warp, teleport, player log and health lock ([autorun.md](autorun.md)) |
| `GDL_HEADLESS` and the rest | | the platform layer's settings, read by `gdl_config_load` |

To record the sound, use `GDL_WAV`, or `SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=out.raw`.

| Exit code | Meaning |
| --- | --- |
| 0 | the frame limit, or `main` returned |
| 3 | a stub whose argument size is unknown |
| 4 | a kernel import was called |
| 5 | no frame within the timeout |
| 6 | an exception |

Each stop prints where it was, and every stubbed function with its call count.

## How it is put together

```
default.xbe --gen_boot.py prepare--> splits.txt, compiled.txt  (cut list)
              (+ lane .lib indexes)   imports.obj               (table for the DLL)
  boot.c glue.c imports.obj + XDK lanes --link--> gdlhost.dll, gdlhost.lib
default.xbe --decomp split.py--> asm/*.obj ┐
             cut fillers, thunks.obj  -----┴-link.py--> gdlboot.exe (imports gdlhost.dll)
```

`tools/scripts/gen_boot.py` does both generator steps; the `gdl_boot`
target runs them (prepare as a custom command after the lane libraries,
link after the DLL).

1. **Cut.** Every function in an Xbox library is cut. A C runtime function is cut only if it
   reaches the kernel or one of those libraries.
2. **Split.** The decomp's `split.py` emits the rest as asm units with their relocations. Each
   cut function becomes filler of the same size, with a jump to its replacement at its start.
3. **Imports.** `gdlhost.dll` provides each cut function. The first of these that has it wins:
   - **lane:** the port's Xbox libraries (`gdl_xdk_*.lib`)
   - **glue:** `src/platform/boot/glue.c` (below)
   - **host:** the computer's C runtime or kernel32
   - **stub:** logs the call and returns 0

   `build/.../boot/imports.txt` lists each one and where it came from.
4. **Layout.** `gdlboot.exe` is linked so that every section sits at its Xbox address. The
   generator checks this.
5. **Start.** `gdl_host_main` fills in the jumps, runs the C and C++ initialisers and calls
   `main` on a thread of its own. A watchdog stops the run when frames stop.
6. **Shared globals.** Game code writes some of Direct3D's own variables
   ([gfx.md](gfx.md)). `symbols_fix.txt` marks them `redirect:1`, and those references go to the
   port's variables instead. XAPI's gamepad type is redirected the same way, or no pad connects.

## Glue (headless defaults)

Each of these gives way if a port library has the name.

- **Clock.** Game time moves 1/60 s a frame, plus 1 us for each read, so waiting loops finish and
  runs repeat.
- **Files.** The game reads the fields of `FILE`, so it gets one laid out as the Xbox's.
- **Direct3D, sound and pads:** stand-ins that do nothing.

## Symbol fixes

`src/platform/boot/symbols_fix.txt` corrects or adds names over the decomp's `symbols.txt`, for
this link only. Each has its evidence beside it.

## Known gaps

- The stubs return 0, which is wrong for functions that return floats on
  the x87 stack; none has been called yet.
- `GDL_FRAMES` counts `D3DDevice_Swap`; the WMV player and the game's own
  loops may swap more than once per game frame.
