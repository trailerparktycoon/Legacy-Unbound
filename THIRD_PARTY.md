# Third-party code

The port's own code is MIT (`LICENSE`). These libraries are built into the
game or ship next to it, each under its own licence. None of their source
is kept in this repository except where a folder below says so.

| Library | Used for | Licence | Where its text is |
| --- | --- | --- | --- |
| [SDL2](https://www.libsdl.org/) | window, input, audio device | zlib | `SDL2-LICENSE.txt` in a release, from the build's SDL2 source |
| [FFmpeg](https://ffmpeg.org/) 7.1.5 (libavformat, libavcodec, libavutil, libswresample) | decoding the game's movies (docs/movies.md) | LGPL-2.1-or-later | `src/platform/movie/LICENSE-LGPL-2.1.txt`, `FFmpeg-LGPL-2.1.txt` in a release |
| bc7enc: its BC7 encoder (the launcher) and decoder (the game) | HD texture packs | MIT or public domain | `src/texpack/third_party/LICENSE-bc7enc.txt` |
| Lato, New Rocker fonts | the launcher and the start screen | SIL Open Font License 1.1 | `launcher/fonts/*-OFL.txt` |
| [4x-PBRify_UpscalerSPANV4](https://openmodeldb.info/models/4x-PBRify-UpscalerSPANV4) by Kim2091, converted to ncnn | the launcher: the Detailed HD texture style (docs/hd-textures.md) | CC0 1.0 (public domain); credited all the same | `launcher/models/README.md` |
| [QR Code generator library](https://www.nayuki.io/page/qr-code-generator-library) (C, v1.8.0), Project Nayuki | the problem report's QR code (docs/report.md), in every game and launcher | MIT | "QR Code generator", below; the top of `src/report/third_party/qrcodegen.h` and `.c` |
| [stb_image](https://github.com/nothings/stb) v2.34 | the game: PNG images for HD textures | public domain (the file's Alternative B, the Unlicense), which this project uses; MIT is its Alternative A | the end of `src/texpack/third_party/stb_image.h` |
| stb_truetype v1.28, stb_image_write v1.18 | the launcher: its fonts, and PNG writing | public domain (Alternative B, the Unlicense), as above | the end of each file in `launcher/third_party/` |
| libnx (devkitPro) | the Switch: system services (`gdl.nro`, static) | ISC | `THIRD_PARTY-switch.txt` beside `gdl.nro` in a release's Switch zip, from `src/platform/switch/THIRD_PARTY-switch.txt` |
| libcurl (devkitPro switch-curl 7.69.1) | the Switch: updates and problem reports (`gdl.nro`, static) | curl licence (MIT-style) | `THIRD_PARTY-switch.txt` |
| Mesa EGL and glapi (devkitPro switch-mesa 20.1.0), libdrm_nouveau (switch-libdrm_nouveau 1.0.1) | the Switch: OpenGL (`gdl.nro`, static) | MIT and related | `THIRD_PARTY-switch.txt` |
| zlib (devkitPro switch-zlib 1.3.1) | the Switch: compression for libcurl (`gdl.nro`, static) | zlib | `THIRD_PARTY-switch.txt` |
| newlib (devkitA64's C library and libm) | the Switch: the C library (`gdl.nro`, static) | BSD-style and related | `THIRD_PARTY-switch.txt` |
| GCC's runtime (libstdc++, libgcc) | the Switch: C++ and compiler runtime (`gdl.nro`, static) | GPLv3 with the GCC Runtime Library Exception, which asks nothing of binaries built with it | none needed |

On Windows, Linux and the Mac the game uses the system's own HTTP library
(WinHTTP, or the system's libcurl), which no release carries. The problem
report's gzip is the port's own code (`src/report/report_gz.c`).

## FFmpeg

The movie player decodes with FFmpeg (https://ffmpeg.org), licensed under
the GNU Lesser General Public License, version 2.1 or later. This build of
FFmpeg is configured without `--enable-gpl`, `--enable-version3` and
`--enable-nonfree`, so it is LGPL-2.1-or-later and nothing else; the
build script stops if configure reports any other licence.

**The source.** The FFmpeg used is the unmodified release tarball
`ffmpeg-7.1.5.tar.xz` from https://ffmpeg.org/releases/ (SHA-256
`de668509caf9e35e3cd162473441fdb29538c6d96ed080292b3cf9e6fc5d558f`).
Each release of the port carries that same tarball as one of its files,
next to the binaries built from it. No patch is applied to it.

**How it is built.** `tools/scripts/build_ffmpeg.py` downloads the tarball,
checks its hash and builds it; CMake runs it for the 64-bit game builds.
The configure line, besides `--prefix`:

```
--disable-everything --disable-autodetect --disable-programs --disable-doc
--disable-network --disable-avdevice --disable-avfilter --disable-swscale
--disable-debug --enable-avcodec --enable-avformat --enable-avutil
--enable-swresample --enable-demuxer=asf --enable-decoder=wmv1
--enable-decoder=wmav2
```

then, for the PC (`gdl.exe`, shared libraries):

```
--toolchain=msvc --arch=x86_64 --target-os=win64 --enable-shared
--disable-static --disable-x86asm
```

and for the Switch (`gdl.nro`, static libraries, devkitA64 and libnx):

```
--enable-cross-compile --cross-prefix=aarch64-none-elf- --arch=aarch64
--host-cc=aarch64-none-elf-gcc --target-os=none --enable-static
--disable-shared --enable-pic --disable-pthreads --disable-w32threads
--disable-os2threads --disable-runtime-cpudetect
--extra-cflags="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
  -ffunction-sections -fdata-sections -D__SWITCH__ -I$DEVKITPRO/libnx/include"
--extra-ldflags="-specs=$DEVKITPRO/libnx/switch.specs
  -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
  -L$DEVKITPRO/libnx/lib"
--extra-libs="-lnx -lm"
```

**Using another FFmpeg (LGPL-2.1 section 6).**

- On the PC, `gdl.exe` links FFmpeg dynamically: `avformat-61.dll`,
  `avcodec-61.dll`, `avutil-59.dll` and `swresample-5.dll` sit next to it
  and can be replaced by any compatible build of the same major versions.
- On the Switch, `gdl.nro` links FFmpeg statically. Section 6 is met by
  the source of the whole work being available to everyone who gets
  `gdl.nro`: the port's complete source under the MIT licence (and the
  decomp it builds from), with its build scripts and the exact FFmpeg
  version and configure line above. This repository is that
  source. Anyone can change FFmpeg,
  build it with `build_ffmpeg.py` (or point `-DGDL_FFMPEG_DIR` at their
  own install of it) and rebuild `gdl.nro` against it (docs/switch.md,
  "The game build"; building the game needs the player's own copy of the
  game, as running it does).
- `-DGDL_FFMPEG=OFF` builds either without FFmpeg at all; every movie is
  then skipped, as the port did before it had a decoder.

## The Switch's static libraries

`gdl.nro` links devkitPro's libnx, libcurl, Mesa (EGL, glapi),
libdrm_nouveau, zlib and newlib statically, as well as SDL2 and FFmpeg
above. Their notices, which their licences ask to go with every copy, are
in `THIRD_PARTY-switch.txt`, shipped beside `gdl.nro` in every release's
Switch zip (from `src/platform/switch/THIRD_PARTY-switch.txt`). Each is
copied verbatim; the file says where each text came from:

- libnx: https://raw.githubusercontent.com/switchbrew/libnx/master/LICENSE.md,
  fetched 2026-12-04;
- libcurl: curl's `COPYING` (the same licence for the 7.69.1 the Switch
  build links);
- Mesa and libdrm: Debian's copyright files, which carry their upstream
  notices;
- zlib: devkitPro's `switch-zlib` licence file;
- newlib: its `COPYING.NEWLIB`, from
  https://sourceware.org/git/?p=newlib-cygwin.git;a=blob_plain;f=COPYING.NEWLIB;hb=HEAD,
  fetched 2026-12-04.

## QR Code generator

The problem report's QR code is drawn with Project Nayuki's QR Code
generator library, under this licence (from the top of
`src/report/third_party/qrcodegen.c`):

```
QR Code generator library (C)

Copyright (c) Project Nayuki. (MIT License)
https://www.nayuki.io/page/qr-code-generator-library

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
the Software, and to permit persons to whom the Software is furnished to do so,
subject to the following conditions:
- The above copyright notice and this permission notice shall be included in
  all copies or substantial portions of the Software.
- The Software is provided "as is", without warranty of any kind, express or
  implied, including but not limited to the warranties of merchantability,
  fitness for a particular purpose and noninfringement. In no event shall the
  authors or copyright holders be liable for any claim, damages or other
  liability, whether in an action of contract, tort or otherwise, arising from,
  out of or in connection with the Software or the use or other dealings in the
  Software.
```
