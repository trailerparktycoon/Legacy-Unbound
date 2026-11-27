# Platform API inventory

What the game calls below itself on the Xbox: the PS2 compatibility layer
("fakeps2") and the other modules the Xbox build added, and the XDK
functions behind them. The counts decide where the port replaces code; the
decision is in [architecture.md](architecture.md).

Regenerate the tables with `python3 tools/scripts/platform_api.py` (needs
capstone and the player's `default.xbe` and `shell3D.pdb`). They hold
names and counts only.

## How the counts were made

- **Modules.** `shell3D.pdb` lists 503 modules: 148 game objects, the kernel import module and
  354 XDK and C runtime objects. Each game object is put on one side by its
  source folder:
  - **shared**: the PS2 code base the GameCube and PS2 versions also
    build: `code\game` (game logic), `code\mb` (engine; `pb_*` is its
    renderer back end, counted apart as `pb`), `code\mov` (movie
    streaming) and `code\iop` (the sound driver that ran on the PS2's IOP).
  - **layer**: what the Xbox build added under it: `code\fakeps2`
    (`fakelib.c`, `vucode.c`, `hardware.obj`), the `bigape` g3d renderer
    and `shell3d` (its Direct3D 8 HAL, pad manager and `main`), and
    `xboxwmvplayer`.
  - **xdk**: the statically linked XDK 4242 libraries (D3D8, D3DX8,
    XGraphics, DSound, XAPI, WMVDEC, the kernel import library) and the C
    runtime (LIBCMT, LIBCPMT).
- **Calls.** Every mapped function in `decomp/config/xbox/symbols.txt`
  (3,550) was disassembled in the retail XBE, and every direct `call`, tail
  `jmp` to a function start and `call [kernel thunk]` counted once per
  site. Indirect calls (C++ vtables, function pointers) are not in the
  counts. Leading `_` and `@n` suffixes are the MSVC decorations for cdecl
  and stdcall.
- **Unnamed callees.** About 700 call sites from shared code go to code
  `symbols.txt` doesn't name yet: 392 to `_ftol` (the x87 float-to-int
  helper), 82 to two `fakelib.c` stubs (`return 0;` and `return 1;`) that
  the retail link folded many `sce*` stubs into, and the rest to C runtime
  memory and string routines. None of them change the picture below.

## Summary

| Callee | Functions | Calls from shared | Calls from layer |
| --- | ---: | ---: | ---: |
| layer: fakeps2 (`sce*`, VU0 math) | 36 | 142 (+82 to folded stubs) | |
| layer: shell3d g3d HAL, pads | 5 | 16 | |
| layer: WMV player | 1 | 6 | |
| xdk: D3D8 | 26 | 64 | 49 |
| xdk: D3DX8 | 1 | 1 | 0 |
| xdk: DSound | 11 | 13 (+10 unnamed) | 5 |
| xdk: XAPI (files, saves, pads, misc) | 30 | 46 | 13 |
| xdk: WMVDEC | 1 | 0 | 1 |
| xdk: kernel imports (100 in the thunk table) | 0 | 0 | 0 |
| C runtime (LIBCMT, LIBCPMT) | 20 | 133 | 30 |

- `fakelib.c` defines **582** PS2 SDK entry points (graphics, DMA, VIF,
  pads, threads, semaphores, SIF/IOP, files), almost all of them one- to
  three-byte stubs. The retail game references 36 of them by name, plus the
  folded stubs. Its real code is VU0 math (`vucode.c`), files over the C
  runtime's `fopen`, and pads over `G3DReadControlPadStates`.
- Shared code calls **43 XDK functions directly** (124 call sites): the
  engine's `pb_*` and `mb_*` files set D3D8 render states and draw, the IOP
  sound driver polls DirectSound buffers, and `code\game` does saves and
  files through XAPI. The fakeps2 layer is not a sealed boundary.
- No game or layer code calls the kernel. All 100 kernel imports are used
  only by the XDK libraries, so the port needs no kernel layer.
- The XDK surface the whole non-XDK program uses is **69 functions**
  (D3D8 26, D3DX8 1, DSound 11, XAPI 30, WMVDEC 1), plus about 20 C runtime
  functions that the host's libc provides.

## Calls across the boundary

| Caller | Callee | Calls |
| --- | --- | ---: |
| shared:iop | xdk:libcmt | 100 |
| shared:pb | layer:fakeps2 | 85 |
| shared:game | xdk:xapilib | 45 |
| shared:mb | xdk:d3d8 | 40 |
| layer:shell3d | xdk:d3d8 | 37 |
| shared:mb | layer:fakeps2 | 33 |
| shared:pb | xdk:d3d8 | 24 |
| layer:wmvplayer | shared:game | 19 |
| shared:mb | xdk:libcmt | 18 |
| shared:game | layer:fakeps2 | 15 |
| layer:shell3d | xdk:xapilib | 13 |
| layer:wmvplayer | xdk:d3d8 | 12 |
| layer:fakeps2 | xdk:libcmt | 10 |
| layer:shell3d | xdk:libcmt | 9 |
| shared:iop | xdk:dsound | 9 |
| shared:iop | layer:fakeps2 | 9 |
| layer:fakeps2 | layer:shell3d | 8 |
| shared:pb | layer:shell3d | 8 |
| shared:pb | xdk:libcmt | 8 |
| shared:game | xdk:libcmt | 7 |
| layer:fakeps2 | shared:game | 7 |
| layer:fakeps2 | shared:mb | 7 |
| shared:mb | layer:shell3d | 7 |
| shared:game | layer:wmvplayer | 6 |
| layer:wmvplayer | xdk:libcmt | 6 |
| layer:wmvplayer | xdk:dsound | 5 |
| layer:shell3d | layer:g3d | 4 |
| shared:game | xdk:dsound | 4 |
| layer:g3d | xdk:libcmt | 3 |
| layer:wmvplayer | xdk:libcpmt | 2 |
| layer:shell3d | layer:fakeps2 | 1 |
| layer:shell3d | shared:game | 1 |
| shared:game | layer:shell3d | 1 |
| shared:pb | xdk:d3dx8 | 1 |
| shared:iop | xdk:xapilib | 1 |
| layer:wmvplayer | xdk:wmvdec | 1 |
| layer:wmvplayer | shared:mb | 1 |
| layer:g3d | layer:shell3d | 1 |

Unnamed callees (CRT holes and folded stubs): shared:game -> .text 429, shared:mb -> .text 179, shared:pb -> .text 55, shared:iop -> .text 36, layer:shell3d -> .text 28, shared:iop -> DSOUND 10, layer:fakeps2 -> .text 8, layer:wmvplayer -> D3D 5, layer:wmvplayer -> DSOUND 4, shared:pb -> D3D 2, layer:shell3d -> D3D 1, shared:mb -> ? 1, shared:pb -> XGRPH 1, layer:g3d -> .text 1

## pad: 14 functions, 26 calls

| Function | Defined in | From shared | From layer | Callers |
| --- | --- | ---: | ---: | --- |
| `_sceMtapPortOpen` | layer:fakeps2 | 7 | 0 | game |
| `_scePadInfoMode` | layer:fakeps2 | 3 | 0 | game |
| `_scePadSetActDirect` | layer:fakeps2 | 3 | 0 | game |
| `_XInputGetCapabilities@8` | xdk:xapilib | 0 | 2 | shell3d |
| `_XInputOpen@16` | xdk:xapilib | 0 | 2 | shell3d |
| `_G3DReadControlPadStates` | layer:shell3d | 1 | 0 | game |
| `_XGetDeviceChanges@12` | xdk:xapilib | 0 | 1 | shell3d |
| `_XGetDevices@4` | xdk:xapilib | 0 | 1 | shell3d |
| `_XInitDevices@8` | xdk:xapilib | 0 | 1 | shell3d |
| `_XInputClose@4` | xdk:xapilib | 0 | 1 | shell3d |
| `_XInputGetState@8` | xdk:xapilib | 0 | 1 | shell3d |
| `_XInputSetState@8` | xdk:xapilib | 0 | 1 | shell3d |
| `_sceMtapPortClose` | layer:fakeps2 | 1 | 0 | game |
| `_scePadRead` | layer:fakeps2 | 1 | 0 | game |

## audio: 11 functions, 18 calls

| Function | Defined in | From shared | From layer | Callers |
| --- | --- | ---: | ---: | --- |
| `_IDirectSoundBuffer_GetStatus@8` | xdk:dsound | 4 | 0 | iop |
| `_IDirectSoundBuffer_GetCurrentPosition@12` | xdk:dsound | 2 | 0 | iop |
| `_IDirectSound_AddRef@4` | xdk:dsound | 1 | 1 | game, wmvplayer |
| `_IDirectSound_GetCaps@8` | xdk:dsound | 0 | 2 | wmvplayer |
| `_IDirectSound_SetAllParameters@12` | xdk:dsound | 2 | 0 | iop |
| `_DirectSoundCreate@12` | xdk:dsound | 1 | 0 | game |
| `_DirectSoundCreateBuffer@8` | xdk:dsound | 0 | 1 | wmvplayer |
| `_IDirectSoundBuffer_AddRef@4` | xdk:dsound | 1 | 0 | game |
| `_IDirectSound_CreateSoundBuffer@16` | xdk:dsound | 1 | 0 | game |
| `_IDirectSound_GetSpeakerConfig@8` | xdk:dsound | 1 | 0 | iop |
| `_IDirectSound_Release@4` | xdk:dsound | 0 | 1 | wmvplayer |

## movie: 2 functions, 7 calls

| Function | Defined in | From shared | From layer | Callers |
| --- | --- | ---: | ---: | --- |
| `_PlayVQMovie` | layer:wmvplayer | 6 | 0 | game |
| `_WmvCreateDecoder@20` | xdk:wmvdec | 0 | 1 | wmvplayer |

## save: 9 functions, 16 calls

| Function | Defined in | From shared | From layer | Callers |
| --- | --- | ---: | ---: | --- |
| `_XFindClose@4` | xdk:xapilib | 3 | 0 | game |
| `_XCalculateSignatureBegin@4` | xdk:xapilib | 2 | 0 | game |
| `_XCalculateSignatureEnd@8` | xdk:xapilib | 2 | 0 | game |
| `_XCalculateSignatureUpdate@12` | xdk:xapilib | 2 | 0 | game |
| `_XFindFirstSaveGame@8` | xdk:xapilib | 2 | 0 | game |
| `_XFindNextSaveGame@8` | xdk:xapilib | 2 | 0 | game |
| `_GetDiskFreeSpaceExA@16` | xdk:xapilib | 1 | 0 | game |
| `_XCreateSaveGame@24` | xdk:xapilib | 1 | 0 | game |
| `_XDeleteSaveGame@8` | xdk:xapilib | 1 | 0 | game |

## file: 16 functions, 55 calls

| Function | Defined in | From shared | From layer | Callers |
| --- | --- | ---: | ---: | --- |
| `_sceClose` | layer:fakeps2 | 7 | 0 | iop, mb |
| `_sceLseek` | layer:fakeps2 | 7 | 0 | iop, mb |
| `_CloseHandle@4` | xdk:xapilib | 5 | 0 | game |
| `_CreateFileA@28` | xdk:xapilib | 5 | 0 | game |
| `_sceOpen` | layer:fakeps2 | 5 | 0 | iop, mb |
| `_WriteFile@20` | xdk:xapilib | 4 | 0 | game |
| `_ReadFile@20` | xdk:xapilib | 3 | 0 | game |
| `_fclose` | xdk:libcmt | 0 | 3 | fakeps2 |
| `_sceIoctl` | layer:fakeps2 | 3 | 0 | mb |
| `_sceRead` | layer:fakeps2 | 3 | 0 | iop, mb |
| `_fopen` | xdk:libcmt | 0 | 2 | fakeps2 |
| `_fseek` | xdk:libcmt | 0 | 2 | fakeps2 |
| `_ftell` | xdk:libcmt | 0 | 2 | fakeps2 |
| `_sceFileSize` | layer:fakeps2 | 2 | 0 | mb |
| `_fread` | xdk:libcmt | 0 | 1 | fakeps2 |
| `_sceFileExists` | layer:fakeps2 | 1 | 0 | mb |

## timer: 2 functions, 3 calls

| Function | Defined in | From shared | From layer | Callers |
| --- | --- | ---: | ---: | --- |
| `_time` | xdk:libcmt | 2 | 0 | pb |
| `_timeSetEvent@20` | xdk:xapilib | 1 | 0 | iop |

## math: 26 functions, 110 calls

| Function | Defined in | From shared | From layer | Callers |
| --- | --- | ---: | ---: | --- |
| `_sceVu0CopyVector` | layer:fakeps2 | 28 | 0 | pb |
| `_modf` | xdk:libcmt | 9 | 0 | mb |
| `_sceVu0CopyVectorXYZ` | layer:fakeps2 | 8 | 0 | mb, pb |
| `_pbApplyMatrix` | layer:fakeps2 | 7 | 0 | mb, pb |
| `_pbApplySRMatrix` | layer:fakeps2 | 6 | 0 | pb |
| `_sceVu0CopyMatrix` | layer:fakeps2 | 5 | 0 | mb, pb |
| `_sceVu0MulMatrix` | layer:fakeps2 | 5 | 0 | mb, pb |
| `_sceVu0Normalize` | layer:fakeps2 | 5 | 0 | pb |
| `_sceVu0UnitMatrix` | layer:fakeps2 | 4 | 0 | pb |
| `_sceVu0InversMatrix` | layer:fakeps2 | 3 | 0 | pb |
| `_sceVu0MulVector` | layer:fakeps2 | 3 | 0 | pb |
| `_sceVu0ScaleVectorXYZ` | layer:fakeps2 | 3 | 0 | pb |
| `_sceVu0SubVector` | layer:fakeps2 | 3 | 0 | pb |
| `_floor` | xdk:libcmt | 2 | 0 | game, mb |
| `_sceVu0AddVector` | layer:fakeps2 | 2 | 0 | pb |
| `_sceVu0ClampVector` | layer:fakeps2 | 2 | 0 | pb |
| `_sceVu0DivVectorXYZ` | layer:fakeps2 | 2 | 0 | pb |
| `_sceVu0InnerProduct` | layer:fakeps2 | 2 | 0 | pb |
| `_sceVu0MulVectorXYZ` | layer:fakeps2 | 2 | 0 | pb |
| `_sceVu0OuterProduct` | layer:fakeps2 | 2 | 0 | pb |
| `_sceVu0ScaleVector` | layer:fakeps2 | 2 | 0 | pb |
| `_sceVu0CameraMatrix` | layer:fakeps2 | 1 | 0 | pb |
| `_sceVu0DivVector` | layer:fakeps2 | 1 | 0 | pb |
| `_sceVu0FTOI0Vector` | layer:fakeps2 | 1 | 0 | pb |
| `_sceVu0LightColorMatrix` | layer:fakeps2 | 1 | 0 | pb |
| `_sceVu0NormalLightMatrix` | layer:fakeps2 | 1 | 0 | pb |

## gfx: 31 functions, 129 calls

| Function | Defined in | From shared | From layer | Callers |
| --- | --- | ---: | ---: | --- |
| `@D3DDevice_SetRenderState_Simple@8` | xdk:d3d8 | 39 | 13 | mb, pb, shell3d |
| `?EnableRenderState@g3ddx8hal@@QAEXABW4g3drenderstate@@@Z` | layer:shell3d | 9 | 0 | mb, pb |
| `_D3DDevice_Clear@24` | xdk:d3d8 | 1 | 5 | mb, shell3d, wmvplayer |
| `_D3DDevice_SetTransform@8` | xdk:d3d8 | 3 | 3 | pb, shell3d |
| `_D3DResource_Release@4` | xdk:d3d8 | 3 | 3 | pb, wmvplayer |
| `_D3DDevice_SetRenderState_CullMode@4` | xdk:d3d8 | 2 | 3 | pb, shell3d |
| `_D3DDevice_Swap@4` | xdk:d3d8 | 1 | 4 | mb, shell3d, wmvplayer |
| `?DisableRenderState@g3ddx8hal@@QAEXABW4g3drenderstate@@@Z` | layer:shell3d | 4 | 0 | pb |
| `_D3DDevice_DrawVertices@12` | xdk:d3d8 | 4 | 0 | mb, pb |
| `_D3DDevice_SetRenderState_ZEnable@4` | xdk:d3d8 | 0 | 3 | shell3d |
| `_D3DDevice_SetViewport@4` | xdk:d3d8 | 1 | 2 | pb, shell3d |
| `_D3DTexture_LockRect@20` | xdk:d3d8 | 1 | 2 | pb, wmvplayer |
| `_D3DDevice_EnableOverlay@4` | xdk:d3d8 | 0 | 2 | wmvplayer |
| `_D3DDevice_SetPalette@8` | xdk:d3d8 | 2 | 0 | pb |
| `_D3DDevice_SetTexture@8` | xdk:d3d8 | 2 | 0 | pb |
| `_D3DDevice_SetTextureState_TexCoordIndex@8` | xdk:d3d8 | 2 | 0 | pb |
| `?DisableRenderState@g3d@@QAEXABW4g3drenderstate@@@Z` | layer:shell3d | 1 | 0 | mb |
| `?EnableRenderState@g3d@@QAEXABW4g3drenderstate@@@Z` | layer:shell3d | 1 | 0 | mb |
| `_D3DBaseTexture_GetLevelCount@4` | xdk:d3d8 | 0 | 1 | shell3d |
| `_D3DDevice_CreatePalette@8` | xdk:d3d8 | 1 | 0 | pb |
| `_D3DDevice_GetBackBuffer@12` | xdk:d3d8 | 0 | 1 | shell3d |
| `_D3DDevice_GetDepthStencilSurface@4` | xdk:d3d8 | 0 | 1 | shell3d |
| `_D3DDevice_LightEnable@8` | xdk:d3d8 | 0 | 1 | shell3d |
| `_D3DDevice_SetLight@8` | xdk:d3d8 | 0 | 1 | shell3d |
| `_D3DDevice_SetRenderState_TextureFactor@4` | xdk:d3d8 | 0 | 1 | shell3d |
| `_D3DDevice_SetStreamSource@12` | xdk:d3d8 | 1 | 0 | mb |
| `_D3DDevice_UpdateOverlay@20` | xdk:d3d8 | 0 | 1 | wmvplayer |
| `_D3DTexture_GetSurfaceLevel@12` | xdk:d3d8 | 0 | 1 | wmvplayer |
| `_D3DVertexBuffer_Lock@20` | xdk:d3d8 | 1 | 0 | mb |
| `_D3DXCreateTexture@32` | xdk:d3dx8 | 1 | 0 | pb |
| `_Direct3D_CreateDevice@24` | xdk:d3d8 | 0 | 1 | shell3d |

## os: 20 functions, 155 calls

| Function | Defined in | From shared | From layer | Callers |
| --- | --- | ---: | ---: | --- |
| `_printf` | xdk:libcmt | 101 | 1 | game, iop, shell3d |
| `_atexit` | xdk:libcmt | 0 | 5 | g3d, shell3d |
| `_free` | xdk:libcmt | 5 | 0 | iop, pb |
| `_lstrcpyA@8` | xdk:xapilib | 5 | 0 | game |
| `_malloc` | xdk:libcmt | 5 | 0 | iop, mb, pb |
| `??_M@YGXPAXIHP6EX0@Z@Z` | xdk:libcmt | 0 | 4 | shell3d, wmvplayer |
| `_bsearch` | xdk:libcmt | 4 | 0 | mb |
| `??_L@YGXPAXIHP6EX0@Z1@Z` | xdk:libcmt | 0 | 3 | shell3d, wmvplayer |
| `??_V@YAXPAX@Z` | xdk:libcmt | 0 | 3 | wmvplayer |
| `_lstrcatA@8` | xdk:xapilib | 3 | 0 | game |
| `_qsort` | xdk:libcmt | 3 | 0 | iop, mb |
| `??3@YAXPAX@Z` | xdk:libcmt | 0 | 2 | g3d |
| `??_U@YAPAXI@Z` | xdk:libcpmt | 0 | 2 | wmvplayer |
| `_XGetAudioFlags@0` | xdk:xapilib | 2 | 0 | game |
| `_calloc` | xdk:libcmt | 2 | 0 | pb |
| `_OutputDebugStringA@4` | xdk:xapilib | 0 | 1 | shell3d |
| `_XGetVideoFlags@0` | xdk:xapilib | 0 | 1 | shell3d |
| `_XGetVideoStandard@0` | xdk:xapilib | 0 | 1 | shell3d |
| `_XLaunchNewImageA@8` | xdk:xapilib | 1 | 0 | game |
| `_lstrlenW@4` | xdk:xapilib | 1 | 0 | game |

