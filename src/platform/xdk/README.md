# XDK replacement modules

The port replaces the 69 XDK functions the game calls
([platform-api.md](../../../docs/platform-api.md)) with host code, one
module per folder. Each folder owns its `CMakeLists.txt`, its sources, its
tests and its header in `include/xdk/`, so modules grow in parallel without
touching each other's files.

| Folder | Library | Replaces | Header |
| --- | --- | --- | --- |
| `gfx/` | `gdl_xdk_gfx` | D3D8 (26), D3DX8 (1); also owns `src/platform/gl/` | `include/xdk/d3d8.h` |
| `audio/` | `gdl_xdk_audio` | DSound (11) | `include/xdk/dsound.h` |
| `xapi/` | `gdl_xdk_xapi` | XAPI (30): pads, files, saves, os, timer | `include/xdk/xapi.h` |

WMVDEC (`WmvCreateDecoder`) is stubbed later in `gfx/` with the overlay.

## Rules

- **Clean room.** Written from the API names, the decorated names in
  platform-api.md (they give the calling convention and argument bytes)
  and observed behaviour. No XDK headers or samples, no xemu or
  Cxbx-Reloaded code, no game files.
- **Shared types** come from `include/xdk/xdk_types.h`. A module header
  includes it and declares only that module's functions, structs and
  constants. Struct layouts the game's code depends on get a
  `GDL_XDK_SIZE` check.
- **Names that also exist in Win32** (`CreateFileA`, `ReadFile`,
  `WriteFile`, `CloseHandle`, `GetDiskFreeSpaceExA`, `lstrcpyA`,
  `lstrcatA`, `lstrlenW`, `OutputDebugStringA`, `timeSetEvent`) are
  declared under their Xbox name and `#define`d to `gdl_<Name>` in the
  module header, so the port never defines a symbol kernel32 or winmm also
  exports.
- **Hooks.** `gdl_platform.h` declares the hooks the SDL layer calls
  (`gdl_audio_mix`, `gdl_audio_frame`, `gdl_pad_event`,
  `gdl_timer_frame`). Each is defined by the module that owns it; leave
  `src/platform/sdl/` alone otherwise.
- **Headless.** Under `GDL_HEADLESS=1` nothing opens a real pad, the audio
  mixes in lock-step with the fixed clock, and nothing needs a GPU unless
  a GL context exists. Tests must pass headless, with or without GL.
- **Tests** are small executables in the module's `tests/` folder,
  registered with `add_test` in the module's CMakeLists, so ci.py runs
  them.
