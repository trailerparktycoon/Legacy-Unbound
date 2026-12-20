# The boot path: the game's own x86 code on 32-bit Windows

The quickest route to something playable. Instead of waiting for matched C,
`gdlboot.exe` links the decomp's relocatable asm units (decomp
`docs/build.md`, PR #10 there) of the player's `default.xbe`, cuts the XDK
out, and runs the rest over the port's XDK layer. Game code, fakeps2 and the
C runtime functions that never reach the Xbox kernel run as the original
bytes, at their original addresses.

## Status

On the PC (2026-11-15), headless with the fixed clock, every lane on main
bound (D3D8 on GL, DSound, XAPI files, pads, saves and timers, textures):
the game boots, shows the legal screen and the title with "Press START",
skips the intro movies, shows the Midway splash and runs attract mode,
which cycles through its demo levels (A2, B5, C4, D1, F1, G1, H2, I4, J2,
K1, L1) and draws them: characters, monsters, props, torches and the HUD.
3,000 frames take about 6 s, and only seven stubs are ever called, all C
runtime start-up.

With a pad script (`GDL_PAD_SCRIPT`, docs/xapi.md) the menus work: Press
START, Start/Options, New/Load, name entry, character select and the
story scrolls, then the hub level, where the hero stands and the hint
menu opens. Closing the window ends the run.

Sound: the streamed music (two ADPCM voices refilled by `adsPoll`) was
silent and effects were garbled until 0xD5A46 was relabelled
`IDirectSoundBuffer_SetMixBinVolumes`. `SetChannelVolume` passes it a
DSMIXBINS pointer; read as `SetPitch`, the pointer became a pitch and set
each voice to 1 Hz. Now the hub's music plays in stereo without gaps.

Frame pacing: the game paces itself. `MBEndFrame` waits until 34 ticks
(`GetTickCount`) have passed since the last frame, so it runs at 29.4
fps, and `pbPulseTime` turns elapsed ticks into 60 Hz fields, two per
frame. The boot host turns vsync off: with vsync on a 60 Hz display each
frame waited for the next vblank (50 ms, three fields), which matches the
damage on moving platforms seen in a windowed run, but wasn't its cause.
The frame log line gives the wall time, to check the rate.

Moving platforms: the player lost 5 health every second on A1's lifts.
`PlayerWorldDamage` masks the floor's flags with `and esi, 0xF0000`, and
0xF0000 is also the address of a WMVDEC function, so the relocation
recovery took the immediate for a pointer. With WMVDEC cut, the name
resolved to its import thunk and the mask became a .gdlimp address, which
made the lift's 0x00100000 flag read as a damaging floor. Cut functions are now defined
at their original addresses, where the filler's `jmp [slot]` sits, so any
reference to one keeps its value whether it is a pointer or a constant.

Levels draw in full since the Xbox texture-op numbering fix in
`include/xdk/d3d8.h`: the world's stage 1 uses op 14 with CURRENT and a
zero texture factor, which the PC numbering read as BLENDFACTORALPHA
(black) and the Xbox's is BLENDTEXTUREALPHA. Without `GDL_HEADLESS` the
game runs in a window with live keyboard and controller input
(docs/xapi.md has the keys).

## Build and run

```sh
pip install capstone
python tools/scripts/extract_xiso.py --iso "<orig>/Gauntlet - Dark Legacy (USA).iso" --out <main checkout>/assets/disc
cmake -S . -B build/w32 -G "Visual Studio 17 2022" -A Win32 -DGDL_DATA_DIR=<main checkout>/assets/disc
cmake --build build/w32 --config RelWithDebInfo --target gdl_boot
ctest --test-dir build/w32 -C RelWithDebInfo -L game        # boot_first_frame, boot_attract
GDL_DISC_DIR=<disc> GDL_FRAMES=0 build/w32/boot/gdlboot.exe   # run until it stops; log on stderr
```

The target exists only on 32-bit Windows with the player's `default.xbe`
(`GDL_XBE`, `assets/xbox/`, or the decomp's `orig/xbox/` next to this
checkout) and capstone; otherwise configure skips it. Everything it writes
is under `build/<dir>/boot/` and holds game bytes, so it is never committed.
The xapi lane can also read the disc image directly (`GDL_DISC_IMAGE`).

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

To record the sound, run with `SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=out.raw`
(S16 stereo, 48 kHz).

Exit codes: 0 frame limit or `main` returned, 3 a stub whose argument size
is unknown, 4 a kernel import was called, 5 no frame within the timeout, 6
an exception. Each stop prints where (nearest symbol, registers, a stack
scan for return addresses) and every stubbed function with its call count.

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

1. **Cut.** Every symbols.txt function in an XDK area (`xapi`, `xpp`,
   `kernel`, `d3d8`, `d3dx8`, `xgraphics`, `dsound`, `wmvdec`) is cut. A
   `crt` function is cut only if it reaches the kernel thunk table, an XDK
   function or a non-SEH `fs:` access (the Xbox KPCR), directly or through
   other CRT functions; the 71 that don't (`_ftol`, string and math
   helpers) stay. 1,280 ranges, 0x3D40A bytes, and 1,366 imports.
2. **Split.** The decomp's `split.py` (read-only, by path) emits every other
   byte as asm units with their recovered relocations. Cut ranges become
   filler objects of the same size: `int3` bytes with a `jmp [slot]` at
   each cut function's start, which also defines the function's name. A
   call the recovery missed lands in the replacement, and a constant the
   recovery took for a pointer to a cut function keeps its value.
3. **Imports.** Each cut function name, and each `_lbl_` target inside one,
   becomes an import: a `jmp [slot]` thunk in `.gdlimp`. `gdlhost.dll`
   fills the slots at start-up, preferring in turn
   - **lane**: a public symbol of the lane libraries (`gdl_xdk_*.lib`,
     read from their archive index) with the import's decorated name, or
     `gdl_<name>` for the Win32 names the XDK README renames;
   - **glue**: `gdlboot_<name>` in `src/platform/boot/glue.c`, the headless
     defaults below;
   - **host**: the host C runtime or kernel32 (`HOST_CRT`, `HOST_WIN32` in
     the generator);
   - **stub**: a generated stub that logs the call, pops the arguments the
     decorated name gives (or the target's own `ret n`), and returns 0.
   Every non-stub binding also carries `/ALTERNATENAME` to its stub, so a
   wrong guess falls back instead of failing the link.
   `build/.../boot/imports.txt` lists each import, its source, the bytes it
   pops and how many sites refer to it.
4. **Layout.** `gdlboot.exe` is linked like the decomp's matching build
   (`/FIXED /BASE:0x10000 /ALIGN:32`, `.text` padded to 0x11000), so every
   section sits at its XBE address and the 11 MB `.bss` is in place; the
   generator checks this after the link. The game's `.text` links as
   `.xtext` so the linker's own import thunk can't grow it. Windows maps an
   image at 0x10000 before it places the process parameters there, which a
   `VirtualAlloc` at run time can't get.
5. **Start.** The entry point passes the boot block (slots, kernel thunk
   table, `__cinit`'s three tables read from its code, `_main`) to
   `gdl_host_main`. It fills the slots, points kernel data exports
   (`KeTickCount` and three more) at host variables and the rest of the
   thunk table at traps, runs the FP init, C and C++ initialisers, and
   calls `main(0, 0, 0)` on a 4 MB thread, as XAPI's startup did. That
   thread first starts the platform layer (window, GL context, audio, the
   frame clock), and the gfx lane's `gdl_d3d_swap_hook` ends each frame. A
   watchdog stops the run when frames stop.
6. **Data redirects.** Game code writes D3D's state shadows itself
   (`D3D__RenderState`, `D3D__TextureState`, `D3D__DirtyFlags`; docs/gfx.md).
   symbols_fix.txt tags those ranges `redirect:1`, and the host rewrites
   every recovered reference into them (224) to the gfx lane's variables of
   the same names, so the lane sees what the game wrote. XAPI's gamepad
   device type (0xBF2740) is redirected the same way (5 references); the
   xapi lane knows it by address, and without it no pad ever connects.

## Glue (headless defaults)

`src/platform/boot/glue.c`; each binding steps aside once a lane defines
the name.

- **Clock.** Game time moves only by frames (1/60 s at each
  `D3DDevice_Swap`) plus 1 us per read, so polling loops finish and runs
  repeat. `GetTickCount`, `QueryPerformance*`, `KeQuerySystemTime`, `time`
  (32-bit), `KeTickCount`; `timeSetEvent` callbacks run at frame ends.
- **stdio.** The game reads `FILE` fields (`sceRead` tests `_flag` for
  EOF), so the glue opens through the xapi lane's `gdl_fopen` and hands out
  a FILE with the Xbox C runtime's layout and the host stream behind it.
- **D3D.** `Direct3DCreate8`, a device that accepts everything, and
  palettes, vertex buffers and textures backed by plain memory.
- **DSound and pads**, until their lanes bind: objects that do nothing, no
  pads attached. **Movies:** `WmvCreateDecoder` fails, so the player skips
  each file (the 64-bit builds play them: docs/movies.md).

## Symbol fixes

`src/platform/boot/symbols_fix.txt` corrects or adds names over the
decomp's symbols.txt for this link (merged into `build/.../symbols.txt`;
decomp/ is never edited): `Direct3DCreate8` (misnamed), XAPI's
`GetTickCount`, thirteen D3D, XGraphics and DSound functions game code
calls that the decomp leaves unnamed, and the three DSound relabels from
[audio.md](audio.md). Each has its evidence; they are in the handoff log
for `symbols_manual.txt`.

## Known gaps

- The stubs return 0, which is wrong for functions that return floats on
  the x87 stack; none has been called yet.
- `GDL_FRAMES` counts `D3DDevice_Swap`; the WMV player and the game's own
  loops may swap more than once per game frame.
