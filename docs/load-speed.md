# Boot and level-load time

Where the 64-bit builds spend their time when starting and loading, and what made it faster. The
game reads the same files with the same bytes in the same frames as before, so it plays the same.

## Measuring: GDL_LOAD_STATS

`GDL_LOAD_STATS=1` logs each boot step and each load, split into parts:

```
gdl: load: load, frames 800-803: 1383.3 ms: open 87.6 ms (117) kept 0.1 ms (51) read 457.1 ms (333, 12.22 MB) seek 4.3 ms (124) close 4.3 ms (116) dirlist 45.7 ms (20) tex 645.0 ms (124, 1.33 Mpx) decode 5.7 ms (124, 1.33 Mpx) prog 7.8 ms (1) other 179.1 ms
```

- `kept` and `dirlist` are part of `open`, and `decode` is part of `tex`.
- `other` is the game's own work.
- `GDL_LOAD_STATS=<ms>` sets how long a frame must take to count as loading (50).

## Results

Loading A1, in ms (median of three runs):

| Build | Before | After |
| --- | --- | --- |
| Switch | 1468 | 1383 |
| PC, files already in memory | 155 | 67 |
| PC, files not in memory | 189 | 99 |

Starting the game went from 789 to 584 ms on the Switch. On the PC most of the start is the
graphics driver, about 1.5 s, which the port can't change.

Later, reading HD textures ahead cut the Switch's loads further
([hd-textures.md](hd-textures.md), "Measured").

## What changed

- **Disc paths are looked up once** (`src/platform/xdk/xapi/file.c`). Each folder is listed one
  time, so opening a file no longer checks every folder on the way.
- **Closed disc files are kept open** for a moment, up to 16. The game opens most files two or
  three times in a row, and about half of all opens now reuse one.
- **Disc files are unbuffered.** Each of the game's 32 KB reads is one read. On the Switch it used
  to be 32.
- **The HD texture pack is unbuffered** too: one seek and one read a texture.
- **Texture decoding** is about three times faster, with the same result (`texfmt_test.c` compares
  the two).

## The wait for spoken lines

Before a level starts, the game lets its queued spoken lines play, which with four players who just
joined is most of the load. The original gives up after 50 million looks at the clock, so the wait
depends on what a look costs: 7.35 s on the Switch in 0.9.8, 9.2 s in 0.9.9, 2.25 s on a Mac. It now
also gives up after 7.35 s (`GDL_WAIT_LINES_US`), whichever comes first. In LAN and online games the
lines run out within milliseconds.

## What didn't help

- **Decompression:** there is none. The game's zlib code is never used.
- **Caching the data fill:** it takes only 21 ms on the PC and 43 ms on the Switch.
- **Bigger reads:** a 64 KB buffer made levels about 80 ms faster but starting slower. The game's
  loading in the background depends on when it reads, so the size stays.

## Still slow on the Switch

- **Textures:** mostly the driver, about 0.25 ms for each size of each texture. Fewer small sizes
  would help.
- **Reads:** about 450 ms for 12 MB, the SD card's speed at 32 KB a time.
- **The game's own work:** about 180 ms.
