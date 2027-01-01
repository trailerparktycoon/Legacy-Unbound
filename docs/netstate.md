# Whole-game snapshots (groundwork for rollback)

Rollback guesses the other players' buttons and runs ahead. When a guess was wrong, it puts the
game back and runs those frames again. That needs a quick way to save and restore the whole
game, which is `src/game/netstate.c`.

This page is the study it started from, in November 2026. [rollback.md](rollback.md) says how
it is used now.

- [What the game's state is](#what-the-games-state-is)
- [Full copies and dirty-page slots](#full-copies-and-dirty-page-slots)
- [The main loop](#the-main-loop-and-what-a-re-run-frame-is)
- [Turn it on](#turn-it-on) and the [results](#results-2026-11-27)

## What the game's state is

| Region | What | Size (A1, four players) |
| --- | --- | --- |
| The game's `.data` | every decomp unit's initialised globals and statics, and the data stubs (switch_stubs.py) | 0.04 MB |
| The game's `.bss` | the zero-initialised ones | 7.8 MB |
| The memory pool | ml_mem.c's 24 MB block: `AllocMem` hands it out from the bottom (level data, models, animation trees, the item and enemy arrays), `AllocHiMem` from the top. The used bottom part and the top part are copied | 19.9 MB |
| The platform's part | the clock, timers, pads, open files' positions, the game's sound queue and the port's own menu pages (Graphics and Buttons) | about 4 KB |

`tools/scripts/gamedata_sections.py` renames the data sections in the game's libraries, so a
snapshot holds the game and nothing of SDL, the C runtime or the drivers.
`GDL_NETSTATE_SECTIONS=OFF` leaves them alone.

### Undrawn frames: the sound side and the render side

A frame that is run again draws nothing and plays no sound. So what belongs to the mixer or the
renderer must not go back with the game:

- **Left out:** the sound engine, sound memory, texture manager and vertex scratch space (the
  SIDE list in `gamedata_sections.py`). After changing that list, rebuild clean.
- **Skipped in a restore:** the frame's draw list, the sound queue's track tables, the music's
  buffer and the sound engine's blocks.
- **The music's file** is neither moved nor closed.
- **Sounds attached to items** keep their live value.

A restore is refused if a model was loaded since the save, so rollback never crosses a load.

## Full copies and dirty-page slots

**Full copies** (`gdl_netstate_save` and `restore`) are exact, but take 3.5 ms each on the PC
and about 10 ms on the Switch. That is too slow for every frame.

**Dirty-page slots** (`gdl_netstate_dsave` and `drestore`) hold only the pages the game writes:

- At a level's first save, everything is copied once as a base.
- A page that differs from the base is "hot" from then on. Each save copies only the hot pages,
  about 1.2 MB in A1.
- `GDL_NET_RING` (16) slots are kept.

**Finding hot pages by comparing** is what this study used. Each save compares some of the other
pages with the base, so all are seen every `GDL_NETSTATE_CHECK` saves (16). A page written for
the first time can go unnoticed until then, which makes a restore wrong. With
`GDL_NETSTATE_CHECK=1` it is exact, but costs 13 ms on the Switch.

So rollback needs exact write tracking ([rollback.md](rollback.md), "Saving").

## The main loop and what a re-run frame is

`GauntletMain` runs one frame each time round its loop: the clock and random seed, the controls,
the sound, the game, then `MBEndFrame`, which waits for 34 ms, draws and swaps.

The platform's frame end runs inside that swap. A snapshot taken there is a state between two
passes of the loop, and a restore carries on as if the later frames never ran.

The game steps 29.4 times a second at every frame rate. 60 fps adds a picture between two steps,
which is drawn and never stepped. So a rollback has to fit in what is left of each 33.3 ms step.

## Turn it on

| Variable | Meaning |
| --- | --- |
| `GDL_NETSTATE_BENCH=1` | Each gameplay frame: the logic, sound and MBEndFrame times, a full save and restore, every 30th frame the change from the frame before; a report every `GDL_NETSTATE_BENCH_EVERY` (300) such frames. |
| `GDL_NETSTATE_BENCH=2` | The frame without the full copies: logic, sound, MBEndFrame and MBEndFrame less its waits (tick-count spin, glFinish, swap), the frame's CPU time and wall time, a dirty save each frame and a dirty restore of the slot `GDL_NETSTATE_BENCH_K` (4) frames back (then back to the live state), a replay save, the step and picture rates, and what a k-frame rollback costs. |
| `GDL_NETSTATE_TEST=sync` | Each gameplay frame: save, run a frame, restore, run it again, compare every byte of the snapshot and the state hash. |
| `GDL_NETSTATE_TEST=rollback[:P]` | Every P (20) gameplay frames: save at F, run to F+k, restore F, run to F+k again and compare, k going 1 to 8. |
| `GDL_NETSTATE_DIRTY=1` | The tests save and restore with dirty-page slots (set `GDL_NETSTATE_CHECK=1` for an exact run). |
| `GDL_NETSTATE_CHECK=N` | Dirty-page saves see every cold page once every N saves (16). |
| `GDL_NETSTATE_TRACE=1` | Print each page found newly written. |
| `GDL_NETSTATE_DUMP=F:<file>` | Frame F's full snapshot to a file, with a census of the pointers in it. It is game memory: keep it under `scratch/`, never commit or upload it, delete it after. |
| `GDL_NETSTATE_LOAD=F:<file>` | At gameplay frame F, load a snapshot another run of the same build saved (below). |

A gameplay frame is one with the game running (`main_state` 9), not menus or loads. The bot has
state of its own outside the snapshot, so record a bot run with `GDL_PAD_RECORD` and replay that.

## Results (2026-11-27)

All runs: `GDL_START_WAVE=0x100 GDL_NO_DAMAGE=1`, four players in A1 (25
enemies, 487 items). Times in ms, mean / p99.

### Tests, pc64 RelWithDebInfo, a 3,000-frame recording of four bots

| Test | Full copies | Dirty slots, CHECK=1 | Dirty slots, CHECK=16 |
| --- | --- | --- | --- |
| sync | 2,983 passed, 0 failed | 2,983 passed, 0 failed | fails from frame 6 |
| rollback k=1..8 | 123 passed, 0 failed | 123 passed, 0 failed | fails from frame 27 |

### Speed (`GDL_NETSTATE_BENCH=2`, steady state in A1)

| What | pc64 Release | Switch (the test Switch, real clock) |
| --- | --- | --- |
| Snapshot | 27.8 MB | 27.8 MB |
| Full save / restore | 3.5 / 3.5 | 11.5 / 8.4 (bench 1) |
| Hot pages | 317 (1.24 MB) | 272 (1.06 MB) |
| Dirty save (with a 1/16 cold check) | 0.43 / 0.80 | 2.05 / 2.64 |
| Dirty restore | 0.13 / 0.27 | 0.50 / 0.82 |
| Logic, one step | 0.26 / 0.41 | 1.40 / 1.80 |
| MBEndFrame less waits | 1.76 / 2.42 | 20.7 / 27.7 |
| ... of which the in-between picture | (interpolate off) | 5.0 |
| Frame CPU (logic + sound + MBEndFrame less waits) | 2.02 / 2.75 | 22.2 / 29.2 |

On the Switch at the time, drawing filled half of each step. That left about 11 ms for a
rollback, enough for 4 frames but not 8. The
[render thread](render-thread.md) came from this.

## Across processes

`gdl_netstate_load` takes a snapshot from another run of the same build, and moves its pointers to
this process's addresses. It isn't usable: the game's memory also holds drawing caches made at a
load, which would have to be rebuilt. Rollback doesn't need it.
