# Port architecture

How the port is put together, and why it replaces the XDK rather than the
PS2 compatibility layer. The counts come from
[platform-api.md](platform-api.md).

## The layers in the Xbox build

```
code\game, code\mb, code\mov, code\iop      shared PS2 code base
        |                    |
        v                    |  (direct D3D8, DSound and XAPI calls)
fakeps2, bigape g3d, shell3d, wmvplayer     added for the Xbox
        |                    |
        v                    v
D3D8, D3DX8, DSound, XAPI, WMVDEC, LIBCMT   XDK 4242, statically linked
        |
        v
xboxkrnl (100 imports, used only by the XDK)
```

## Decision: replace the XDK, keep everything above it

The port compiles every game object from the decomp, including fakeps2,
the g3d renderer, shell3d and the WMV player, and replaces the XDK
libraries with host code that implements the functions the game calls.

Why not stop at the fakeps2 boundary:

1. **It leaks.** Shared code calls 43 XDK functions directly (124 call
   sites): `pb_*` and `mb_*` set D3D8 render states and draw, the IOP
   sound driver polls DirectSound buffers, and `code\game` saves through
   XAPI. A port at the fakeps2 line would still need most of an XDK shim.
2. **It is not smaller.** Replacing at fakeps2 means 42 layer functions
   plus those 43 leaked XDK functions, 85 in all, and rewriting the
   g3d Direct3D 8 HAL by hand. Replacing the XDK is 69 functions, and the
   C runtime comes from the host's libc.
3. **The layer is already portable C.** fakelib's 582 PS2 entry points are
   stubs, VU0 math in C, and file I/O over `fopen`. Compiling it as-is is
   cheaper than reimplementing it.
4. **Fidelity.** The Xbox build's own render-state, audio and pad code runs
   unchanged, so frames and timing can be compared with the real game in
   xemu. This is the rule from the lessons: replace the SDK, not the game.
5. **No kernel layer.** Nothing above the XDK calls the kernel.

The cost is that Direct3D 8 has to be emulated: 26 functions, Xbox
texture formats (swizzled and `LIN_` formats, P8 palettes) and the video
overlay the WMV player uses. That is the biggest module, and it was going
to be needed either way.

Open risks, to check before the D3D8 module grows:

- Indirect calls are not counted. The g3d C++ classes use vtables, but
  those stay inside game code; XDK COM-style calls on the Xbox are flat
  functions, which are counted.
- XDK headers inline some D3D8 functions that write the push buffer
  directly. A scan for data references from game code into the D3D
  globals (`D3D__pDevice` and the push buffer pointers) should come next.
  If they exist, they get the fault-handler treatment from the lessons.

## Port modules

Each module implements the listed XDK functions on SDL2 and OpenGL. The
counts are distinct functions called from above the XDK.

| Module | Replaces | Functions | Host implementation |
| --- | --- | ---: | --- |
| `gfx` | D3D8, D3DX8 (`D3DDevice_*`, `D3DTexture_*`, `Direct3D_CreateDevice`, overlay) | 27 | OpenGL 3.3 core: render state shadowed and turned into cached GLSL programs, Xbox texture formats decoded to RGBA8 |
| `audio` | DSound (`DirectSoundCreate`, `IDirectSound*`) | 11 | Software mixer on SDL2 audio at 48 kHz, in lock-step with frames under the fixed clock |
| `pad` | XAPI input (`XInitDevices`, `XGetDevices`, `XInput*`) | 8 | SDL2 game controller and keyboard; none opened when headless |
| `file` | XAPI files (`CreateFileA`, `ReadFile`, `WriteFile`, `CloseHandle`) and the CRT's `fopen` paths | 4 | Xbox paths (`D:\`, `T:\`, `U:\`) mapped to the player's extracted disc and a user folder; later an XISO reader |
| `save` | XAPI saves (`XCreateSaveGame`, `XFind*SaveGame`, `XCalculateSignature*`) | 9 | Save folders under the user data folder; signatures computed but not checked |
| `os` | the rest of XAPI (`lstr*`, `XGetVideo*`, `XGetAudioFlags`, `XLaunchNewImageA`, `OutputDebugStringA`) | 8 | Plain C |
| `timer` | `timeSetEvent` | 1 | Called from the frame loop under the fixed clock, an SDL timer otherwise |
| `movie` | WMVDEC (`WmvCreateDecoder`) | 1 | Fails, so the boot path's x86 player skips every movie. The 64-bit builds replace the player itself: the port's `PlayVQMovie` over a small LGPL FFmpeg ([movies.md](movies.md)) |

The skeleton has the window, GL context, audio device and clock these
build on (`src/platform/sdl`, `src/platform/gl`).

## Build skeleton

- **CMake.** `gdl_platform` (SDL2 window, clock, audio device, GL
  renderer) and the `gdl` executable. `gdl_game` comes once `decomp/src`
  has code, built from the generated copy.
- **SDL2** comes from an installed copy, or release 2.30.9 is fetched and
  built static into the build tree (`cmake/sdl2.cmake`). Its zlib licence
  allows this; SDL builds with its own flags.
- **`include/port_compat.h`** is force-included into port and game code
  (`-include`, `/FI`): fixed-width types, the MSVC calling convention
  keywords, `GDL_PTR32`, and size checks.
- **Win32 reference build.** MSVC x86 from Visual Studio 2022 (v143),
  `-G "Visual Studio 17 2022" -A Win32`. Port and game code get `/W3`,
  `/fp:strict` and `/arch:IA32`: x87 code like the original's MSVC 7.0,
  with every float result rounded to its declared type (the lessons'
  excess-precision bug). The platform layer sets the x87 control word
  to the Xbox runtime's `0x027F` ([determinism.md](determinism.md)). SDL2 keeps its own flags
  (SSE). clang-cl offers nothing here that MSVC lacks, so MSVC stays the
  default.
- **Headless.** `GDL_HEADLESS=1` hides the window, uses SDL's dummy audio
  driver, opens no pads and turns the fixed clock on. If the host has no
  display, a headless run keeps going without GL. `GDL_FRAMES=N` quits
  after N frames. ctest runs three frames three ways: normally, with SDL's
  dummy video driver (no GL context) and with a video driver that doesn't
  exist (SDL_Init fails). Each must report exactly 50000 us and the
  configured pointer size (`32-bit` on Win32).
- **Fixed clock.** `GDL_FIXED_CLOCK=1` (the default when headless) makes
  every frame exactly 1/60 s, computed from the frame count so it never
  drifts. Audio will mix in lock-step with it.
- **Generator.** `tools/scripts/gen_game.py` copies `decomp/src` and
  `decomp/include` into `build/gen`, applies `src/game/patches.txt`, and
  rewrites only files whose content changed. It only reads `decomp/`,
  refuses an output folder inside it, and fails if a patch's old text
  isn't found exactly once. ci.py tests all of that and checks that
  `decomp/` has no changes after a build.
- **CI.** `python3 tools/ci.py` runs the guards, lint, the generator test,
  the build, ctest, a pointer-size check and the decomp check, and must
  print PASS before a push. On Windows it builds the Win32 reference build
  by default (`--arch x64` for the other), with the Visual Studio generator
  in `build/ci-<arch>`, and fails if the game isn't 32-bit, if one fixed
  frame isn't exactly 16666 us, or on any LNK4006 duplicate symbol not on
  its allow list (the lessons' shadowing bug). CMake comes from `$CMAKE`,
  else Visual Studio's own (vswhere, 2022 first), else PATH minus MSYS and
  devkitPro builds; the guard runs under Git for Windows' `sh` and `git`.
  Elsewhere it builds the host default in `build/ci`.

## 32-bit first, then layout tables

The Xbox code and data assume 4-byte pointers and 4-byte `long`, and the
data files are little-endian, like every host we target.

1. **Win32 first** (`cmake -A Win32`, or `-m32` on Linux). Disc data loads
   in place, pointers in data stay 4 bytes, and the original's MSVC calling
   conventions are native. This is the reference build that gets compared
   with xemu, as SoT's Win32 build was.
2. **macOS arm64 is 64-bit from day one**, since it has no 32-bit target.
   It needs two things the Win32 build doesn't:
   - **Layout tables.** `src/platform/layout/*.layout` will describe each
     on-disc struct field by field. A generator (`tools/scripts/gen_layout.py`)
     writes a loader into host structs with pointer-sized fields, and a
     writer back to disc format for saves. It rejects gaps, overlaps and
     misaligned fields, so a missed field fails the build. Struct offsets
     come from the PDB's type records, which list every member's offset.
   - **`long` rewritten to `gdl_long`** in the generated copy, since LP64
     makes `long` 8 bytes. Pointers kept in `int`s get a pointer-sized
     typedef in the decomp, filed as `port` issues there.
3. **x64 Windows and Linux** reuse the 64-bit path. If absolute pointers in
   data turn out to matter, keep a low fixed mapping (the XBE loads at
   0x10000) as the SoT x64 build did.

The Mac is where the skeleton runs first, so the layout-table loader is
needed earlier than it was for SoT. Starting the tables with the first
disc structs the game loads keeps that from becoming hundreds of patches.

## Next steps

1. Scan game code for data references into the D3D8 globals (risk above).
2. Confirm the x87 control word (`0x027F`, set at start-up and checked
   each frame, [determinism.md](determinism.md)) against xemu at `_main`.
3. Start `src/platform/xdk/` with the `os`, `file` and `pad` modules
   (small, no GPU work), each with the call counts above as its checklist.
4. First layout tables, from the PDB types of the structs the game loads
   first.
