# Whole-game snapshots (groundwork for rollback)

Rollback netcode runs the game ahead on predicted pads, and when a late pad
differs from the prediction it puts the game back to the last frame every
console agreed on and runs the frames since again with the real pads. That
needs a way to save and restore the whole game state quickly, and the cost
of a game frame without drawing or sound. `src/game/netstate.c` has both,
off unless an environment variable turns them on. Nothing in a normal run
or a netplay session calls it.

## What the game's state is

| Region | What | Size (A1, four players) |
| --- | --- | --- |
| The game's `.data` | every decomp unit's initialised globals and statics, and the data stubs (switch_stubs.py) | 0.04 MB |
| The game's `.bss` | the zero-initialised ones | 7.8 MB |
| The memory pool | ml_mem.c's 24 MB block: `AllocMem` hands it out from the bottom (level data, models, animation trees, the item and enemy arrays), `AllocHiMem` from the top. The used bottom part and the top part are copied | 19.9 MB |
| The platform's part | the frame clock, the timers and the fixed clock's tick count (timer.c), each pad port's packet number and last state (pad.c), the game's open files' positions (fakelib_files.c), the game's sound queue (`audioQue`, `audQuePos`, `audQueEndtime`: the sound side's unit, the game's queue; docs/rollback.md) | about 4 KB |

The build gathers the game's data into its own sections, so a snapshot
holds the game and nothing of the platform layer, SDL, the C runtime or the
drivers: `tools/scripts/gamedata_sections.py` renames `.data` and `.bss` in
the built `gdl_game` and `gdl_game_stubs` libraries (COFF on Windows, where
the linker gathers `gdld$*` and `gdlb$*` into image sections `gdld` and
`gdlb`; ELF on the Switch, with objcopy, into `gdl_data` and `gdl_bss` with
ld's `__start_`/`__stop_` symbols). `GDL_NETSTATE_SECTIONS=OFF` at configure
leaves them alone.

### The sound side and the render side

A re-run frame draws nothing and plays no sound again, so what follows the
mixer or the renderer must not go back with the game:

- The sound engine, sound RAM, texture manager and vertex scratch units
  (the SIDE list in gamedata_sections.py: bank, adstream, buffile, dcs,
  intq, mempool, audio*, sTempARAMSimulation, pb_texture*, pb_objregs*) go
  to sections of their own (`gdsd`/`gdsb`, `gdl_side_*`) that snapshots
  leave out. A SIDE-list change doesn't relink the library: run the script
  on the built `.lib`/`.a` by hand, or rebuild clean.
- Holes, which a restore skips: `pb_global_model` (the frame's draw list),
  the sound queue's track tables (`tempTrackData`, `audioTrackData`,
  `audQueMod`), `bankNeedNotify`, the music stream's buffer in the pool
  (`gBuf`) and the sound engine's block table in the pool (`gBlk`, exposed
  by a patches.txt patch to mempool.c).
- The music stream's file (buffile.c's `sceOpen`, tagged through
  `gdl_fd_side`): a restore neither seeks nor closes it.
- Sound items' `data.sound.active` (the mixer's track mask, or minus a
  queued sound's id, from `DoItemSound`): a restore keeps the live value
  over the snapshot's where the same sound item is at the same place, and
  the state hash (statehash.c) hashes `musicarea` instead of that word.
- Each loaded sound's `lastplay` (s_audsound +0x18): written when a sound is
  queued and again when the mixer starts it, read by nothing. Restored like
  the rest, not compared by the tests.

A restore is refused when a model was set up since the save
(`gdl_model_setups`, model_expand.c): a load moves the pool and builds host
copies a snapshot doesn't hold. Rollback never crosses a load.

## Full copies and dirty-page slots

`gdl_netstate_save`/`restore` copy every region whole. They are exact and
simple, and cost 3.5 ms each on pc64 and 11.5 / 8.4 ms on the Switch: too
slow to run every frame there.

`gdl_netstate_dsave(slot, flags)`/`drestore(slot, flags)` keep a ring of
`GDL_NET_RING` (16) slots that hold only the pages the game writes. At a
level's first save the whole layout is copied once as a base. A page that
differs from the base is "hot" from then on, and each save copies the hot
pages (about 300 pages, 1.2 MB, in A1). A restore puts a slot's pages back,
and the base's copy of any page that turned hot since the slot was saved.

Which pages turn hot is found by comparing, not by the OS, so the code is
the same on every platform. Each save compares a share of the cold pages
with the base, so every one is seen once every `GDL_NETSTATE_CHECK` saves
(16). A slot saved since a newly hot page was last seen unchanged no longer
restores. `GDL_NET_NO_CHECK` skips the compare, which suits a rollback's
replayed frames: the next checked save drops any slot it may have missed a
page for. A dropped slot can leave a later misprediction nowhere to go
back to, so rollback checks a replay's last save and runs the replay again
when that dropped any of its slots (docs/rollback.md, "Saving");
`gdl_netstate_ddropped` counts the slots dropped this way.

Exactness: with `GDL_NETSTATE_CHECK=1` (every cold page on every save) the
slots give byte for byte what the full copies give: the tests below pass the
same way. With the default 16 they do not. A page the game writes for the
first time goes unnoticed for up to 16 saves, and a rollback across that gap
leaves it wrong. `GDL_NETSTATE_TRACE=1` lists each newly hot page. In A1,
once a level has settled, there are 1 to 20 per 100 frames, scattered over
new pool blocks near the used end, older pool blocks and the bss; there are
about 600 per 100 frames while a level starts. Checking everything each save
costs a full compare (13 ms on the Switch). So the slots need exact write
tracking before rollback can rely on them; the candidates are store
instrumentation in the game's C (GCC/clang), page protection per platform,
or recovering from a detected desync. That choice is rollback's first step.

## The main loop and what a re-run frame is

`GauntletMain` (decomp `src/code/game/main.c`) runs one frame per pass:
the clock and `srand` from the frame time, `PlayerControls`, `DoOptions`,
then the sound update (`AudioQueUpdate`, `AudioPoll`), then the game
(`DoLighting`, `game_main`, the camera, the compass), and last `MBEndFrame`,
which waits for the 34 ms frame, walks the model tree to draw and swaps.
The platform's frame end (the clock, the timers, netplay's pad exchange,
then the frame hook) runs inside that swap, so a snapshot taken in the frame
hook is a state between two passes of the loop. A restore there carries on
from the restored state as if the frames since never ran.

`src/game/patches.txt` puts four marks in the loop (top, before and after
the sound update, before `MBEndFrame`) so the bench can time the logic
apart from sound and drawing.

The game steps 29.4 times a second in every mode: MBEndFrame waits for 34
ticks. 60 fps is `GDL_INTERPOLATE`'s picture between each two steps, drawn,
never stepped. A rollback runs once per step, so its budget is what is left
of the 33.3 ms step, and the step's own half holds the logic and the game
picture's draw.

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

"Gameplay frame" is a frame end of the main loop's own `MBEndFrame` with
the game running (`main_state` 9): menus, loads and the frame ends nested
inside them are left out. The tests replay a pad recording: the bot keeps
state of its own outside the snapshot, so record a bot run with
`GDL_PAD_RECORD` and replay that.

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

On the Switch the game picture's draw (about 15.7 ms) already fills the
step's half before any rollback, so a rollback has to fit in what the
whole step leaves: about 11 ms at the mean. With replay saves that skip the
cold check (about 0.4 ms of copying), k=4 costs about 0.5 + 4 x (1.4 + 0.4)
= 7.7 ms; k=8 doesn't fit. The Switch's plan: a prediction window of 4
frames that shrinks when a step overran, a stall beyond it, and 2 frames of
input delay.

## Across processes

`gdl_netstate_load` takes a snapshot from another run of the same build: the
header names where the saver had its image and pool, and each 8-byte word
that pointed into either moves by the same distance. Words that look like
pointers to the saver's other heap blocks take this process's own value.

It isn't usable yet. The game's memory holds render caches made at a load
(copied ROMTEX texture definitions, the texture bits in the host copies of
the model headers), and after a load in a fresh process `pbLoadTex` reads
a NULL `TexDef`. A load would have to rebuild those caches. Rollback within
one process doesn't need it.
