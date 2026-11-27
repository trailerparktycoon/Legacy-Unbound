# Static recompilation: the game's x86 as C

A time-boxed experiment (one evening, 2026-11-16) to see whether static
recompilation can get Gauntlet Dark Legacy onto the Switch sooner than
matching or functional C alone. The recompiled C runs natively, and
hand-written C (matched or functional, option C of
the Switch plan) replaces it one function at a time, the
way the Win32 boot path already runs the original x86 over the port's XDK
layer.

## Result in short

- **Coverage.** `tools/scripts/gen_recomp.py` lifts 2,256 of the 2,278
  functions the boot path keeps (97.8% of the bytes: 643,802 of 658,131).
  The 22 it leaves out are 5 game functions and the C runtime's x87 math
  and exception helpers (below).
- **Correctness.** On the Win32 boot path, with every lifted function
  swapped in (2,241 entered from the x86 by a patched jump, the rest only
  from C), a 3,000-frame replay with `replay_pad.txt` (title, new game,
  name entry, character select, the Tower) and 3,000 frames of attract mode
  (the demo levels, driven by `_rand`) **match the original x86 frame for
  frame**, every 30th frame hashed. A planted bug (x87 compares reporting
  "equal" as "greater") shows as DIFFER from frame 210.
- **Speed of the method.** The lifter, the runtime and the first matching
  replay took about 75 minutes. The generator runs in 20 s and MSVC builds
  the 9.8 MB of C in about a minute.
- **Recommendation.** Use it as the bridge. Next step: a 64-bit build of
  the same C on Windows x64 against the XDK layer, with game memory in a
  4 GB window, replay-checked against the Win32 boot path. Then the
  Switch. Estimate below.

- **64-bit (2026-11-19).** `gdlrc.exe` runs the same C on Windows x64
  with the game's memory in a 4 GB window and no x86, and matches the
  original frame for frame on both replays (below).

## How it works

`gen_recomp.py` runs at build time on the player's `default.xbe` and writes
into `build/<dir>/recomp/` (game code, never committed):

- **Functions.** Every function the boot path keeps (`gen_boot.analyse`:
  not cut as XDK or impure C runtime), plus code symbols.txt doesn't name
  that the C calls (found by the lifter, `fn_XXXXXXXX`). Padding the PDB
  names as functions is skipped.
- **Decoding.** Recursive descent with capstone inside each function's
  range. Jump tables (`jmp [reg*4 + table]`) come from the relocation
  recovery's table entries and become a C `switch`.
- **State.** Registers are C locals (`uint32_t eax ...`), stored to the
  global `rc_cpu` only around calls and returns, so the C compiler keeps
  them in host registers. Memory is the game's own 32-bit addresses through
  `RD32`/`WR32` (`src/recomp/rc.h`); on Win32 these are host addresses,
  elsewhere `RC_MEM_BASE` plus the address.
- **Flags.** A backward liveness pass computes only flags something reads.
  A `cmp`/`test`/`sub` followed directly by its `jcc`, `setcc` or `cmov`
  becomes one C comparison (`if ((int32_t)a < (int32_t)b)`).
- **x87.** The stack depth is static in compiled code, so st(i) becomes a
  local `double` named by depth (`f0` to `f7`). The game runs with 53-bit
  precision (control word 0x027F), so `double` arithmetic gives the x87's
  results. `fnstsw` gets C0/C2/C3 from the last compare and TOP from the
  static depth. Calls must leave the stack empty; a callee's float result
  comes back in `rc_cpu.st0`, its depth known from the callee's own
  analysis, by name for imports, or by the caller's underflow if neither
  says. Transcendentals (`fsin`, `fpatan`, ...) and the C runtime's x87
  helpers (`__ftol2`, `__CIsin`, `__CIcos`, `__CIacos`, `__CIfmod`) are
  `rc.h` functions; on Win32 they run the real instructions.
- **Calls.** A call to lifted code pushes the original return address on
  the game's stack and calls the C, which pops it with its own `ret`. A
  call to a cut function (the XDK layer, host C runtime) goes through its
  import, by name (`rc_imp_addr`). Indirect calls look the target up in the
  sorted function table (`rc_find`).
- **Data redirects.** The 224 references into D3D's state shadows
  (docs/boot.md) are emitted as `RC_REDIR(k, offset)`, pointing at the gfx
  lane's variables, as the boot host patches the x86.

### On the Win32 boot path

`GDL_RECOMP=ON` (CMake, default OFF) links the C into gdlhost.dll, and
`GDL_RECOMP=1` at run time turns it on (`src/recomp/rc_win32.c`):

- **x86 to C.** Each active function's first five bytes become a `jmp` to
  a thunk that names the C and jumps to `rc_enter`. That saves the
  registers into `rc_cpu`, moves to a host stack of its own (the game's
  stack is the C's data), calls the C and jumps to the return address the
  C's `ret` left, pushing a float result onto the x87 stack.
- **C to x86** (`rc_native`): loads the registers, switches to the game's
  stack and calls; afterwards a value left on the x87 stack is popped into
  `rc_cpu.st0`. Nested entries go below the bridge's frame.
- **Repointed calls.** The widescreen wrappers (`wide.c`) repoint 14
  `call` sites in the x86. The C keeps a table of its direct calls into
  kept code (`rc_sites`); at start-up, after `gdl_wide_install`, any site
  whose bytes now point elsewhere sends the C's call there too. A
  3,000-frame replay at `GDL_ASPECT=16:9` matches as well
  (`replay_check.py --env GDL_ASPECT=16:9 --alt-env GDL_RECOMP=1`).
- **Imports used.** `GDL_RECOMP_IMPORTS=1` prints each import the C
  called, with a count, at the stop (see the 64-bit section).
- **Bisecting.** `GDL_RECOMP_ONLY=lo-hi[,lo-hi]` and
  `GDL_RECOMP_SKIP=...` (hex addresses) pick functions; calls to inactive
  ones go to the x86.
- **Gaps.** Indirect calls and jumps whose target isn't C are logged once
  each (`recomp: jump to ... (not C)`). In the replay only one is reached:
  a jump to `_GetAnimAngXYZVal`, one of the five unlifted game functions.

```sh
cmake -S . -B build/rc32 -G "Visual Studio 17 2022" -A Win32 -DGDL_RECOMP=ON \
    -DGDL_DATA_DIR=<main checkout>/assets/disc
cmake --build build/rc32 --config RelWithDebInfo --target gdl_boot
python tools/scripts/replay_check.py --exe build/rc32/boot/gdlboot.exe \
    --disc <disc> --pad-script tools/scripts/replay_pad.txt --frames 3000 --every 30 \
    --out build/replay-rc --alt-env GDL_RECOMP=1 --log-ignore "recomp:"
```

`--alt-env` (new) sets variables for the odd runs only, so one build
compares x86 (even runs) against C (odd runs); `--env` sets them for
every run. `build/<dir>/recomp/report.txt`
lists what wasn't lifted and why, what the C still calls in the x86, and
counts; `lifted.txt` lists the lifted functions (for `switch_stubs.py
--lifted`). `GDL_FUNCTIONAL_C` and `GDL_RECOMP` aren't combined yet: the
lifter doesn't know the functional C's cut list.

## The hard parts

| Area | In this game | Status |
| --- | --- | --- |
| Indirect calls | 66 sites (vtables, callbacks) | table lookup; every one reached in the replays is C |
| Jump tables | 167 | static `switch`, entries from the relocation recovery |
| Other indirect jumps | 1 | dispatch through the table |
| x87 | 786 functions | locals by static depth; matches at 53-bit precision |
| SSE / MMX | 1 instruction, not in game code | not needed |
| Self-modifying code | none found | not needed; code is never written at run time |
| XDK calls | 103 imports called directly | by name through the import table |
| SEH / C++ EH | `_main`'s frame and 4 EH helpers (`fs:`) | not lifted |
| Mid-function entries | `_strchr`, `_sin`, `_cos`, `_acos` jump into each other | not lifted (cut together as a group) |

What's left out (22): `_GetAnimAngXYZVal`, `_DebugCamControlInputs`,
`_PlayerProcessPowerups`, `setupNewPMode` and two unnamed functions (x87
depth the analysis can't settle, or a branch out of the function, probably
a wrong symbol size); `_WorldZ`, whose symbol starts mid-function;
`__ftol2` and the `__CI*` helpers themselves (their callers use `rc.h`
instead); `_sin`, `_cos`, `_acos`, `_strchr`; `__decomp` and the C
runtime's float formatting helpers; `_main` and the C++ EH helpers.
`fn_0009F150` is undecodable as a start, again a symbol issue. Each is
either a lifter fix (x87 depth across those calls, `fxam`) or one function
of functional C.

Not hard here, though often elsewhere: no SSE to translate, no
self-modifying code, few indirect calls, and MSVC's code is regular.

## Switch performance risk

**Low for the game code, as far as this measures.** On the PC, a headless
3,000-frame replay took 57 s with the x86 and 67 s with the C on the first
pair, 37 s and 44 s on the second, with the PC busy with decomp jobs
(about 79% load), so treat that as "roughly 20% slower on the whole run"
under 32-bit MSVC, with no tuning. That includes the C paying for every
call (eight registers stored and reloaded) and every memory access going
through a helper.

On the Switch:

- The Xbox's CPU was a 733 MHz Pentium III; the Switch's A57 cores run at
  1,020 MHz and do at least as much per clock. Recompiled code commonly
  runs at half to a third of hand-written speed before tuning, which still
  leaves the game code with headroom on one core.
- x87 becomes plain `double` arithmetic, which arm64 does natively. The
  game's 34 ms frame (29.4 fps) is the budget.
- Memory accesses become `base + w` addressing, one instruction on arm64.
- Tuning if needed: pass registers instead of storing them for C-to-C
  calls, inline small callees, LTO.
- The bigger risk is elsewhere: the D3D-on-GL layer on Mesa, audio mixing
  and loading, none of which this changes.

Two accuracy notes for the Switch. Transcendentals come from libm, whose
last bits differ from the x87's, so Switch runs won't replay against PC
runs bit for bit (they still repeat among themselves). And values the x87
kept with 64-bit mantissas (`fldpi`, `fld` of 80-bit data, `fild` of
large int64) are rounded to 53 bits; none showed up in the replays.

## Plan and estimate

In thread sessions (one session is one evening like this one):

1. **64-bit on the PC (2 to 3 sessions; done, see the gdlrc.exe section).** Build the same C for Windows
   x64: reserve a 4 GB window as `RC_MEM_BASE`, load the XBE's sections
   into it (no code needed), and give the XDK layer a guest-pointer
   interface. That last part is the work: each import the game calls (about
   100 bound to lanes, glue or the host C runtime) gets a generated wrapper
   that reads its arguments from the game's stack by its decorated name and
   translates pointers, and lane allocations (textures, buffers, the heap)
   must come from inside the window. Replay-check it against the Win32 boot
   path, which this experiment proved matches the original.
2. **Switch (1 to 2 sessions).** The same build with devkitA64 and the
   existing Switch platform layer, then hardware checks per
   [switch.md](switch.md), after asking the owner.
3. **The 22 (1 session).** Lifter fixes for the x87 cases, and functional
   C for the C runtime math (which the Switch needs from the Xbox anyway,
   per [functional-c-experiment.md](functional-c-experiment.md)) and the
   EH helpers, or confirm the game never throws.
4. **Then option C as agreed.** Matched or functional C replaces lifted
   functions one at a time behind the same replay check, starting where
   the Switch profile says.

For comparison: replacing the 2,256 functions by hand at the functional C
trial's rate (about 35 functions an hour) is about 65 hours of focused
work, and matching at about 33 per lane-hour is the same order. With
recompilation, the whole game is C now, and that work becomes optional and
incremental.

## 64-bit: what crosses the window

Step 1 of the plan, surveyed on 2026-11-16. On a 64-bit host the C keeps
the game's memory in a 4 GB window (`RC_MEM_BASE`), and everything the
XDK layer hands the game has to be addressable from it.

**The imports the C actually calls.** `GDL_RECOMP_IMPORTS=1` counts them
and prints the list at the stop. Over the 3,000-frame pad replay (title,
menus, character select, the Tower), 69 of the 103 imports the C calls
directly are reached: 38 D3D (the hottest are `D3DVertexBuffer_Lock` and
`D3DDevice_DrawVertices`, 11.9 million calls each, `SetRenderState_Simple`
10 million, `SetTexture` and `SetPalette` 2.9 million), 15 DirectSound, 7
XAPI input and system calls, 9 C runtime (`malloc`, `calloc`, `free`,
`new[]`/`delete[]`, `fopen`/`fread`/`fseek`/`ftell`/`fclose`, `floor`,
`printf`, `time`, `atexit`), and `timeSetEvent` and `WmvCreateDecoder`.
That is the wrapper list to start from; attract mode and the other
levels add more.

**What the lanes do today, and what changes.** The lanes are written for
Win32, where a host pointer is a game pointer:

- They allocate the objects the game holds (textures, surfaces, palettes,
  buffers, DirectSound buffers, file handles) with `calloc` and return
  host pointers through `T **` out-parameters, which on x64 are 8 bytes
  written into the game's 4-byte slot.
- Lock calls return host pointers to the data (`D3DLOCKED_RECT.pBits`,
  `D3DVertexBuffer_Lock`'s `BYTE **`), which the game writes through.
- Some game-visible structs hold pointers (`D3DSurface.Parent`,
  `D3DPRESENT_PARAMETERS`), so their layout changes on x64.
- The D3D state shadows the game writes (`D3D__RenderState` and the other
  redirects) are lane variables outside the window.
- Callbacks into game code (`timeSetEvent`, `atexit`, the C++ initialiser
  tables) are calls through game addresses, which on x64 are not host
  code.

**Design.** Keep the lanes' internals native and move only the boundary:

1. **A guest allocator** for everything the game sees: the lanes'
   game-visible objects and their data, and the game's own heap. Its
   memory is inside the window, so a lane keeps using plain host pointers
   to it, and the wrapper turns each into a game address by subtracting
   the base. One switch in each lane's allocation helper.
2. **Generated wrappers**, one per import, from the prototypes in
   `include/xdk/*.h`: read the arguments from the game's stack (the
   decorated name gives their size), turn game addresses into host
   pointers (0 stays NULL), call the lane, store the result in `eax`
   (`edx:eax` or `st0` by the return type), and pop like the original.
   `T **` out-parameters go through a host local. A short hand-written
   list covers structs with pointers in them.
3. **Fixed layouts** for the game-visible structs with pointer members,
   with a 32-bit game-pointer type in place of `T *`, checked by the
   existing `GDL_XDK_SIZE` asserts on every build.
4. **State shadows in the window**: on 64-bit the lane points at the
   game's own copy (at its original address in the window) instead of
   redirecting the game to the lane's.
5. **Calls into game code** go through `rc_call_guest(va, args)`: push the
   arguments on the game's stack and run the C for `va`.

A decision this raises (for the owner): on 64-bit, the recompiled C
shares memory with the game as 32-bit addresses, but matched decomp C
compiled for 64-bit uses native 8-byte pointers and its own struct
layouts. The two can't share data structures directly, so on the Switch
"replace a function with matched C" means C written to the game-memory
model (32-bit addresses through `RD32`/`WR32` or a 32-bit pointer type),
not the decomp's C as it is. Functional C written for the port can follow
that model from the start.

## 64-bit Windows: gdlrc.exe

Step 1 of the plan, done on 2026-11-19. `cmake -A x64 -DGDL_RECOMP=ON`
builds `gdlrc.exe` (`src/recomp/CMakeLists.txt`): the same generated C,
compiled with `RC_MEM_BASE=rc_mem`, over the 64-bit XDK lanes, with no x86
at all. On the two 3,000-frame replays, **every saved frame matches the
original x86 on the Win32 boot path**, and so do the logs:

```sh
cmake -S . -B build/rc64 -G "Visual Studio 17 2022" -A x64 -DGDL_RECOMP=ON \
    -DGDL_DATA_DIR=<main checkout>/assets/disc
cmake --build build/rc64 --config RelWithDebInfo --target gdlrc
python tools/scripts/replay_check.py \
    --exe build/rc32/boot/gdlboot.exe build/rc64/src/recomp/RelWithDebInfo/gdlrc.exe \
    --disc <disc> --pad-script tools/scripts/replay_pad.txt --frames 3000 --every 30 \
    --out build/replay-x64 --env GDL_ASPECT=4:3 --timeout 120 \
    --log-ignore "recomp:|^boot: (init|ctor|fp init|stub|image|tracing|hook|\d+ |  )|kernel thunks|redirected|stubbed functions|^gdl: GL"
```

(Leave out `--pad-script` for attract mode. Both replays match at
`GDL_ASPECT=16:9` too, with the widescreen view tests on; with
`--alt-env GDL_WIDE_VIEW=0` the attract replay differs from frame 1,260,
so the check sees them.)

What it does (`src/recomp/rc_x64.c` and its neighbours):

- **The window.** 4 GB of address space reserved at start-up; the game's
  address `a` is `rc_mem + a`. The loader copies the player's
  `default.xbe` headers and sections to their addresses (no code runs from
  it; the C reads its data and tables). Then the game's stack (8 MB at
  0x1000000), its heap (from 0x2000000, committed as it grows) and a page
  of kernel data (KeTickCount and the others the kept XAPI code reads
  through the thunk table). Kernel functions in the thunk table point at
  trap addresses, which stop the run if called.
- **The heap.** The game's `malloc`, `calloc`, `free`, `new` and `delete`,
  and the lanes' objects the game reads itself: `gdl_xdk_calloc` and
  `gdl_xdk_free` (`include/xdk/xdk_types.h`), which the gfx lane uses for
  textures, surfaces, palettes and vertex buffers and their data, and the
  audio lane for DirectSound buffers. Plain calloc on other builds; the x64
  host sets the hooks. Power-of-two size classes; the pad replay peaks at
  about 37 MB.
- **Pointers across the boundary.** `rc_g2h` and `rc_h2g` turn game
  addresses into host pointers and back. A host object outside the window
  that the game only passes back (the device, pads, file handles) gets an
  address of its own in a handle range at 0xF0000000; the xapi lane's
  gamepad type is an alias for the game's own copy, since the lane
  compares it by address.
- **State shadows.** With `GDL_XDK_STATE_PTRS` (set for the whole build
  when `GDL_RECOMP` is on and pointers are 8 bytes), `D3D__RenderState`,
  `D3D__TextureState` and `D3D__DirtyFlags` are pointers in the gfx lane,
  and the host points them at the game's own copies in the window.
- **Imports.** `tools/scripts/gen_rc_wraps.py` writes a wrapper for each
  lane function from the prototypes in `include/xdk/*.h` (111 of them,
  checked against the lane libraries' symbols): arguments from the game's
  stack (fastcall: ecx, edx), pointers translated, `T **` out-parameters
  through a host local, results in eax, edx:eax or st0, and the pop the
  decorated name gives. It reads struct definitions to find arguments
  whose structs hold pointers, and leaves those to
  `src/recomp/rc_wrap_x64.c`, by hand: `Direct3D_CreateDevice`
  (D3DPRESENT_PARAMETERS), `D3DTexture_LockRect`, DirectSound buffer
  descriptions and mix bins, `XInitDevices`, `XInputSetState`,
  `timeSetEvent` (host trampolines that run the game's callback as C),
  `wsprintfW` and `printf` (variable arguments, read by the format), the
  C runtime heap and math the boot path took from the host, and the boot
  glue's stdio, whose FILE the game reads (`_flag`), so it is a 32-byte
  Xbox one in the game's heap.
- **Kept code that isn't C.** `src/recomp/rc_hand_x64.c` has C for the
  kept functions the C calls that the lifter can't take, by name
  (`rc_kept` in the generated table): `memmove` (and `memcpy`), `strchr`
  and `__decomp`. The C runtime start-up entries the boot path stubs
  (`__fpmath`, `___onexitinit`, `___initstdio`,
  `__CxxSetUnhandledExceptionFilter`) are skipped the same way.
- **x87.** SSE2 doubles at the game's 53-bit precision; `fldcw` sets the
  SSE rounding mode. Transcendentals use the host's libm, which can differ
  from the x87 in the last bit; no replay has shown it yet.
- **The host.** `rc_host.c`: config, platform layer, the frame end
  (GDL_FRAMES, GDL_SHOT, the fixed clock), the watchdog and an exception
  handler that names game addresses. Its log lines are boot.c's.
- **Widescreen** (`rc_wide_x64.c`). The 14 calls `wide.c` repoints in the
  x86 are repointed in the C (`rc_x64_repoint` sets `rc_site_to`) to host
  functions at game addresses of their own (`rc_x64_host_fn`, from
  0xFFFE0000), which `rc_native` runs. The sites and the arithmetic are
  `include/gdl_wide.h`, shared with `wide.c`, and use sqrt and division
  only, so the x87 and SSE2 (and later arm64) give the same bits.
- **Timers on the live clock.** The C's machine state is one global, so
  game code runs on the game thread only. Under the fixed clock the
  xapi lane runs `timeSetEvent` callbacks at the frame end, on the game
  thread, as before. Under the live clock its SDL timer thread fires them;
  the trampoline (`rc_wrap_x64.c`) then only counts the tick, and the game
  thread runs it at its next import call (`rc_timer_poll`, from
  `rc_imp_call`), restoring the x87 control word afterwards as a thread
  switch would. A kill drops ticks still queued. The game's one timer, the
  sound driver's 20 ms `sTimerCallback`, runs about 49 times a second in a
  headless live-clock run (3,526 over 2,000 frames of the pad replay, 72 s
  wall); `GDL_RECOMP_IMPORTS=1` prints the counts.

Lifter changes for this (all builds): fs: references go to a stand-in
thread block (`rc_fs`; the C runtime's `__SEH_prolog` and `__SEH_epilog`),
a jump table's length comes from the `cmp`/`ja` before it (two tables
next to each other read as one before), x87 values stay live across a
call whose result depth is known (they're C locals), a conditional jump
into another function becomes a conditional tail call, a call into the
middle of a function (the C++ unwind helpers' funclets) lifts that part as
a function of its own, and the start-up tables' entries are lifted too.
With symbols_fix.txt no longer starting a function at 0x9F190, the lifter
now takes **2,278 of 2,291 functions** (99.4% of the bytes). The 13 left
are the C runtime's x87 helpers (`__ftol2`, `__CIsin` and friends, which
the C runs as intrinsics), `_sin`/`_cos`/`_acos`, `memmove` and the
`pow`/`log` internals at 0xBC923 to 0xBCD4B, none reached in the replays.
The Win32 replay (C against x86) still matches frame for frame; its log
differs only where a stub logs its caller, which is now C.

Widescreen and live-clock timers were added on 2026-11-19 (above). Not
done yet: audio and pads beyond what the replays reach. The Win32 boot path with `GDL_RECOMP=1` still runs a
live-clock timer callback on SDL's thread through `rc_enter`, which shares
`rc_cpu` with the game thread; the x86 build (the default) is unaffected.

## Switch: gdlrc.nro

Step 2 of the plan, started on 2026-11-19. The 64-bit host is portable:
`rc_host.c` (threads, time and locks from SDL) and an OS layer per host,
`rc_os_win.c` and `rc_os_nx.c`. Horizon can't reserve address space and
commit it later, so on the Switch the window is one 256 MB block of
memory: the image, the stack and the heap sit in its low part and the
heap stops at its end; the handle and trap ranges above are never read
through. The x87 rounding mode goes through `fesetround` off x86. The XBE
comes from `GDL_XBE`, else the build's own copy (PC), else the disc's
`D:\default.xbe` (Switch); its time stamp and image size must be the ones
the C was made from.

devkitA64 builds the generated C as it is, and `gdlrc.nro` links (about
9 MB; build steps and the first hardware runs in
[switch.md](switch.md#the-recompiled-game-gdlrcnro)). On the PC,
`GDL_RC_WINDOW_MB=256 GDL_RC_STACK_MB=16` give gdlrc.exe the Switch's
window and game-thread stack, and the pad replay still matches the x86
frame for frame. Not yet known: whether newlib's `sin`, `cos`, `atan2`
and the rest give the same last bits as the PC's (the replays don't show
a difference between MSVC's and the x87's), the speed, and SDL's video
and events on a thread other than main, which the host uses as on the
PC. Live-clock timer callbacks run on the game thread there too (the
64-bit section), and the widescreen arithmetic avoids libm.

**On the owner's console (2026-11-19).** The 3,000-frame pad replay runs
the whole way into the Tower and draws it right, and the game exits
cleanly back to the launcher. Its speed, uncapped on the fixed clock:

| Build | Stock CPU (1020 MHz) | 1785 MHz |
| --- | --- | --- |
| First run | 392 s | |
| Draw batching (gfx) | 192 s | |
| Batches across cull flips, base in a register | 156 s | 99 s |

The game's pace is 29.4 fps, 102 s for the 3,000 frames, so at 1785 MHz
it keeps up on average. The tools behind the numbers:
`GDL_RC_PROFILE=1` (time in each import against the game's C, plus the gfx
lane's draw and GL counts), `GDL_RC_SAMPLE=1` on Windows (the game
thread's busiest functions by name; the game's own are `rc_XXXXXXXX`), and
`GDL_GFX_WHY=1` (which state ended each batch). At 1785 MHz the run splits
into about 47% the game's C (its geometry code, `sDrawGeom` and the VU0
math, is the top of the PC's samples), 20% GL submits, 16% the gfx lane's
own work and 13% present. gdlrc.nro sets the CPU to 1785 MHz through
clkrst for the run and puts it back at exit; 1785 MHz is the clock the
system's own boost mode uses. `cpu_boost = 0` under `[switch]` in
`user/gdl.ini` (or `GDL_NX_CPU_BOOST=0` in `env.txt`) turns that off, and
`GDL_NX_CPU_MHZ` picks another rate. Generated functions keep the window's
base in a local (`RC_BASE`), since a store through a byte pointer would
otherwise make the compiler reload the global after every store.

Launching gdlrc.nro again in one title takeover used to stop early in
start-up: main returned without closing the game thread, and libnx maps a
thread's stack out of the heap, which the loader hands to the next NRO.
main now waits for the game thread, which closes it, and three launches in
a row run (2026-11-19). On the Switch, `GDL_NAME=value` arguments, which
nxlink passes after the NRO (`nxlink -s gdlrc.nro GDL_FRAMES=300`), win
over `env.txt`, so a test run leaves the player's `env.txt` alone.

**Where a gameplay frame goes (2026-11-19, real-time clock, 1785 MHz).**
With the CPU boost the menus fit easily, but frames in the Tower take 37
to 48 ms against the game's 34 ms (`GDL_FRAME_STATS=1`), so it runs at
about 24.5 fps there. MBEndFrame waits until 34 ticks have passed since
the last frame, polling `pbPulseTime` (and `__aulldiv` and GetTickCount),
so light frames spend the rest of their 34 ms in that loop and heavy ones
don't wait at all. The console's own sampling profile (`GDL_RC_SAMPLE=1`
on a build with `-DGDL_RC_TRACK_FN=ON`: the running function, kept at each
entry and after each call, sampled every millisecond) puts the gameplay
time at:

- about 35% in `D3DDevice_DrawVertices`. GL submits are 10 to 17 us each
  on Mesa, and textures and palettes change about 550 times a frame,
  which ends batches.
- about 15% in `sDrawGeom`, and about 15% more in the rest of the
  geometry path (`sFlushSubVertBuffer`, `OptMathApplyTransMatrix3By4XYZ`)
  and the VU0 math.

The game calls 258,000 functions a frame (`-DGDL_RC_COUNT_CALLS=ON`),
most of them tiny VU0 math (50 million calls each in the pad replay).
Neither -O3, link-time optimisation (`-DGDL_RC_LTO=ON`) nor spilling only
the registers each callee uses made a measurable difference on the
console. The levers left are in the gfx lane (fewer GL submits across
texture changes, uniform buffers) and in the generated code's calls
(registers as arguments rather than through `rc_cpu`).

## Files

- `tools/scripts/gen_recomp.py`: the lifter.
- `tools/scripts/gen_rc_wraps.py`: the x64 import wrappers.
- `src/recomp/rc_x64.c`, `rc_x64.h`, `rc_wrap_x64.c`, `rc_hand_x64.c`,
  `rc_wide_x64.c`, `rc_host.c`: the 64-bit host; `rc_os_win.c`,
  `rc_os_nx.c`: its OS layer on Windows and the Switch.
- `include/gdl_wide.h`: the widescreen sites and arithmetic, shared with
  `src/platform/boot/wide.c`.
- `src/recomp/rc.h`, `rc.c`: the runtime the generated C uses.
- `src/recomp/rc_win32.c`: the Win32 bridges, x87 helpers and installer.
- `src/platform/boot/CMakeLists.txt`: the `GDL_RECOMP` option; `boot.c`
  calls `gdl_recomp_install` (a no-op without it).
- `tools/scripts/replay_check.py`: `--alt-env`.
