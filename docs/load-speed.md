# Boot and level-load time

Where the 64-bit builds (`gdl.exe` from pc64, `gdl.nro`) spend boot and
level-load time, how it's measured, and what was made faster. Nothing here
changes the game: the same files are read with the same bytes in the same
frames, so the lockstep state hash is unchanged (below).

## Measuring: GDL_LOAD_STATS

`GDL_LOAD_STATS=1` (or `=<ms>`: the frame time over which a frame counts as
loading, 50 by default) times file opens, reads, seeks and closes, folder
listings, texture decoding and uploads, and GL program builds on the game's
thread (`include/gdl_loadstats.h`, `src/platform/sdl/loadstats.c`). A run of
long frames that opened a file is printed as one load, from the frame
before it to the third short frame after it, since textures go up at their
first draw:

```
gdl: load: load, frames 800-803: 1383.3 ms: open 87.6 ms (117) kept 0.1 ms (51) read 457.1 ms (333, 12.22 MB) seek 4.3 ms (124) close 4.3 ms (116) dirlist 45.7 ms (20) tex 645.0 ms (124, 1.33 Mpx) decode 5.7 ms (124, 1.33 Mpx) prog 7.8 ms (1) other 179.1 ms
```

`kept` (opens served by a file kept open, below) and `dirlist` are part of
`open`, and `decode` is part of `tex`. `other` is the rest of the wall time:
the game's own setup. Boot steps print as they finish (`platform up`, the
XBE data fill split into read, SHA-1 and stubs, and the first present).
Off, each timed call costs one branch.

The runs below were headless, with the fixed clock, `tools/scripts/lockstep_pad.txt` and
`GDL_START_WAVE` (0x100 A1, 0x200 B1, 0x300 C1, 0x400 D1, none for the
Tower). The level is built in frame 800. Each figure is the median of
three runs. Cold PC runs read a fresh unbuffered copy of the disc
(`robocopy /J`), so none of it was in the file cache. The PC was busy with
other work (~80% CPU), so its figures are noisy. The Switch was the test Switch,
handheld, with the HD texture pack on (the player's setup).

## Results

Level load, A1 (ms):

| Build | Before | After | Opens | Reads | Textures | Game setup |
| --- | --- | --- | --- | --- | --- | --- |
| Switch (the test Switch) | 1468 | 1383 | 238 → 88 | 390 → 457 | 618 → 645 | 178 → 178 |
| PC warm | 155 | 67 | 79 → 20 | 9 → 7 | 31 → 10 | 37 → 28 |
| PC cold | 189 | 99 | 100 → 33 | 27 → 21 | 24 → 10 | 33 → 32 |

Every load (ms):

| Load | Switch before | Switch after | PC warm before | PC warm after | PC cold before | PC cold after |
| --- | --- | --- | --- | --- | --- | --- |
| Boot to the first game frames | 789 | 584 | 1983 | 1798 | 1912 | 1920 |
| Menu data (frame 6; part of boot on the Switch) | | | 93 | 37 | 134 | 68 |
| Attract level (frame 317) | 291 | 224 | 49 | under 20 | 54 | under 20 |
| Tower | | | 83 | 78 | | |
| A1 | 1468 | 1383 | 155 | 67 | 189 | 99 |
| B1 | | | 202 | 62 | | |
| C1 | | | 142 | 61 | | |
| D1 | | | 155 | 75 | | |

"Under 20": the PC runs used `GDL_LOAD_STATS=20`, and after the change
the attract load's frame no longer reached 20 ms. PC texture times vary with the frames after the load, so level loads
there differ by tens of milliseconds between runs. On the PC, about
1.4-1.6 s of boot is the GL driver starting up at the first present, before
any game file is read. SDL and the platform take another 0.3-0.4 s. Neither
is the port's to change. On the Switch the GL start-up is 7 ms.

What the measurements ruled out:

- **Decompression.** There is none: the game's zlib path
  (`do_threaded_io`, `ml_mem.c`) runs only for a compressed read, and
  `StartFileRead` always sets `compressed = 0`.
- **Caching the XBE data fill.** The whole fill (read `default.xbe`, its
  SHA-1, the stubs) is 21 ms on the PC and 43 ms on the Switch, once per
  boot. `GDL_DATA_AT_RUNTIME` adds the tables' fill, a few thousand small
  copies. A cache file wouldn't make that much shorter, and it would need
  checking against the XBE anyway.
- **Reading the game's files faster.** The game reads 32 KB at a time
  (622 of 808 reads in an A1 run) or whole files. It reads in the frames
  it was written to read in, which background loads depend on, so the
  chunk size stays. On the Switch that's about 27 MB/s from the SD card.
  With a 64 KB stdio buffer reads were ~80 ms faster per level, but every
  `sceLseek` to the end (for a size) then read a buffer and threw it away,
  which cost more at boot. Unbuffered was better overall.

## What changed

- **Disc paths resolve once** (`src/platform/xdk/xapi/file.c`). An Xbox
  path under `D:\` maps to the same host path for the whole run, since the
  disc folder is read-only. Each disc folder is listed once
  (`gdl_host_join_ro`, `hostfs.c`), so a path costs no `stat` per folder on
  the way. Before, every open did 3-4 `stat`s, about 140 µs each on the PC
  and more on the Switch. Names match as `gdl_host_join_ci` matches them:
  exactly, else differing only in case.
- **Closed disc files stay open for the next open of the same file.** The
  game opens most files two or three times in a row: `sceFileSize` opens a
  file for its size, and `StartFileRead` opens it, closes it and opens it
  again. fakelib's `fclose` (`gdl_disc_fclose`, through
  `src/game/patches.txt`) keeps up to 16 closed disc files. The next
  `gdl_fopen` of the same file in the same mode gets the same `FILE` back,
  rewound, which reads the same as a new open. About half of all opens are
  served this way (51 of 117 in A1). Other callers' `fclose` closes the
  file as before.
- **Disc files from gdl_fopen are unbuffered**, so each of the game's
  32 KB reads is one read of exactly its bytes, and a seek reads nothing.
  newlib's default 1 KB buffer made every 32 KB read 32 reads on the
  Switch. Disc files read through `ReadFile` get a 64 KB buffer, cache
  their size, and skip the seek when a read carries on from the last one.
- **The HD texture pack is read unbuffered** (`src/texpack/texpack.c`):
  each texture is one seek and one read.
- **P8 and A8R8G8B8 textures decode without the per-texel switch**
  (`src/platform/xdk/gfx/texfmt/texfmt.c`). The output is the same byte
  for byte: `gdl_texfmt_decode_reference` keeps the generic path, and
  `texfmt_test.c` compares the two on random textures, swizzled and
  linear. Decoding was never large (4.5 ms per level on the PC); it's
  1.5 ms now.

## Determinism

The changes affect only how files are found and read, never what is read
or in which frame. pc64 before and after, the lockstep run of
docs/statehash.md (11,300 frames, A1): `statehash_diff.py` MATCH at all
376 lines.

## Still slow on the Switch

- **Textures: ~650 ms of the A1 load, now in GL calls.** The pack's reads
  moved to a helper thread and BC7 goes into immutable storage
  (docs/hd-textures.md, Drawing): with four players the A1 load went from
  about 1.9 s to 1.4 s, and its textures from 1.4 s to 0.67 s. What is left
  is the driver, about 0.25 ms a mip level whatever its size (2,496
  levels); fewer levels (dropping the smallest mips) is the next lever.
- **Reads: ~450 ms for 12 MB per level**, the SD card at the game's 32 KB
  chunks.
- **The game's own setup: ~180 ms**, CPU work in the decomp's level
  code.
