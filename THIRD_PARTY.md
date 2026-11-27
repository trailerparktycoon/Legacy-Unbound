# Third-party code

The port's own code is MIT (`LICENSE`). These libraries are built into the
game or ship next to it, each under its own licence. None of their source
is kept in this repository except where a folder below says so.

| Library | Used for | Licence | Where its text is |
| --- | --- | --- | --- |
| [SDL2](https://www.libsdl.org/) | window, input, audio device | zlib | `SDL2-LICENSE.txt` in a release, from the build's SDL2 source |
| [FFmpeg](https://ffmpeg.org/) 7.1.5 (libavformat, libavcodec, libavutil, libswresample) | decoding the game's movies (docs/movies.md) | LGPL-2.1-or-later | `src/platform/movie/LICENSE-LGPL-2.1.txt`, `FFmpeg-LGPL-2.1.txt` in a release |
| bc7enc's BC7 decoder | HD texture packs | MIT or public domain | `src/texpack/third_party/LICENSE-bc7enc.txt` |
| Lato, New Rocker fonts | the launcher and the start screen | SIL Open Font License 1.1 | `launcher/fonts/*-OFL.txt` |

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
