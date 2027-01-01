# Port architecture

How the port is put together, and why it replaces the Xbox's libraries (the XDK) and keeps
everything above them. The counts come from [platform-api.md](platform-api.md).

- [The layers in the Xbox build](#the-layers-in-the-xbox-build)
- [Decision](#decision-replace-the-xdk-keep-everything-above-it)
- [Port modules](#port-modules)
- [Build](#build)
- [32-bit and 64-bit](#32-bit-and-64-bit)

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

The port compiles all of the game's own code from the decomp: the shared PS2 code, the PS2
compatibility layer (fakeps2), the g3d renderer and shell3d. It replaces the XDK functions they call.

Why not replace fakeps2 instead:

1. **It leaks.** Shared code calls 43 XDK functions directly, so most of the XDK would still be
   needed.
2. **It isn't smaller.** That would be 85 functions and a rewritten renderer, against 69.
3. **It is already portable C.**
4. **Fidelity.** The Xbox build's own code runs unchanged, so it can be compared with the real game.
5. **No kernel.** Nothing above the XDK calls it.

The cost is emulating Direct3D 8, which is the biggest module.

## Port modules

Each module provides XDK functions on SDL2 and OpenGL (`src/platform/xdk/`):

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

The window, GL context, audio device and clock are in `src/platform/sdl` and `src/platform/gl`.

## Build

- **CMake** builds `gdl_platform` and the game. [build.md](build.md) has the commands.
- **SDL2** is an installed copy, or a pinned release built into the build folder
  (`cmake/sdl2.cmake`).
- **`tools/scripts/gen_game.py`** copies the decomp's source into the build folder and applies
  `src/game/patches.txt`. It never writes to `decomp/`, and fails if a patch's old text isn't found
  exactly once.
- **`include/port_compat.h`** is included in all port and game code: fixed-width types, calling
  conventions, `GDL_PTR32` and size checks.
- **The Win32 reference build** uses MSVC with `/fp:strict` and `/arch:IA32`, for x87 code like the
  original's ([determinism.md](determinism.md)).
- **Headless.** `GDL_HEADLESS=1` hides the window, uses a silent audio driver, opens no pads and turns
  the fixed clock on. `GDL_FRAMES=N` quits after N frames.
- **Fixed clock.** `GDL_FIXED_CLOCK=1` makes every frame exactly 1/60 s, counted from the frame
  number, with the sound mixed in step.
- **CI.** `python3 tools/ci.py` must print PASS before a push
  ([build.md](build.md#contributing)).

## 32-bit and 64-bit

The original's code and data assume 4-byte pointers and 4-byte `long`.

- **The Win32 reference build** is 32-bit, so the disc's data loads in place. It runs the original
  code ([boot.md](boot.md)).
- **Every other build** is 64-bit. `gen_game.py` turns the game's `long` into `gdl_long` (4 bytes),
  and code that reads structures from the disc expands them into the platform's own layout.
