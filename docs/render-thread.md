# A render thread (study, 2026-11-27)

On the Switch the game's logic and its drawing share one core. This page
measures where a frame's time goes and lays out how the GL work could move
to a second core, to leave the logic core time for rollback's replays, a
steadier frame and less input lag. The render thread it led to is on by
default on the Switch and off on the PC ("Prototype", below).

## Where a frame goes

`GDL_DRAW_STATS=1` (docs/pc-settings.md) splits each frame's drawing. Runs
of 3,000 frames into A1 (`GDL_START_WAVE=0x100`, the fixed clock,
interpolation off), with `GDL_NETSTATE_BENCH=2` beside it. Times in ms a
frame, steady state:

| | pc64, 4 bots | the test Switch, 1 player, vsync on | the test Switch, vsync off |
| --- | --- | --- | --- |
| Logic | 0.37 | 0.82 | 0.86 |
| MBEndFrame less waits (bench) | 2.1 | 28.9 | 11.9 |
| Draw window (first draw to the present's end) | 2.0 | 28.6 | 11.5 |
| D3D draw and clear calls (backend in them included) | 0.75 | 5.0 | 4.7 |
| GL backend (draws, clears, flushes, present) | 0.62 | 23.7 | 6.8 |
| GL submits, in the backend | 0.20 | 3.3 | 3.2 |
| Swap | 0.08 | 0.24 | 0.23 |
| Frame wall | 3.3 | 33.3 | 16.7 |

What the columns say:

- **With vsync on, about 17 ms of the Switch's "draw" is a wait.** The
  present blits the back buffer into the window's framebuffer, and Mesa
  waits there for the window's next free buffer. The bench counts the
  swap and `glFinish` as waits but not this, so "MBEndFrame less waits"
  holds it. The same frame without vsync draws in 11.5 ms.
- **The drawing's real CPU on the Switch is about 11.5 ms:** the game's
  own draw code (walking the model tree, transforming every vertex, the
  draw lists) about 3 to 4.5 ms; the D3D layer above the backend (shader
  keys, uniforms, batching) under 1.5 ms; the GL backend about 7 ms, half
  of it GL submits and much of the rest the present.
- Texture and palette locks are rare in play (0 to 0.6 a frame, most at
  scene changes), and resources are freed almost only at loads.

So a render thread that takes the D3D layer's output frees the logic core
of roughly 7 to 8 ms of CPU and the whole buffer wait, about 25 ms of a
33.3 ms step with vsync on. Interpolation's in-between picture (about
5 ms on the Switch) can move with it. The game's own draw code stays on
the logic core: it writes game memory (matrices, fades, visible flags
that the logic reads), and a rollback replay walks the tree without
drawing (docs/netstate.md).

## Design

### The cut

The thread boundary is the GL backend (`src/platform/gl/gl_d3d.c`): the
logic thread runs the game and the D3D layer as now, including batching;
where the backend would call GL, it queues a command instead. The render
thread owns the GL context and runs the commands in order.

- **Draw** (each of the game's draws): its counts and a copy of its
  vertices and indices, plus the state it was made in (shader key, FVF
  layout, uniforms, render and texture-stage state, textures, palettes)
  when that differs from the draw before. The render thread keeps the
  state it was last sent and batches there, as the main thread would.
- **Upload**: a texture whose bits or palette changed since its last
  upload, with a copy of both, posted before the first submit that uses
  it. The main thread decides on uploads (it owns `dirty`, `upload_pal`
  and `upload_pal_ver`); the render thread owns the GL side (`gl_tex`, the
  sampler state, `hd`, `glyph_face`, `glyph_sig`).
- **Clear** (its arguments and the viewport), **viewport**.
- **Frame end**: the present, the window shots and capture, and the swap
  (`gdl_platform_end_frame`'s GL part).
- **Call**: any other backend entry point (device set-up, a texture's GL
  free, read-back, the overlay, the network notice), run on the render
  thread while the main thread waits.

The render thread never reads live game memory: everything it draws from
is copied when it is queued, so the game may write a texture or palette
straight after a draw. Only a resource's destruction waits until the
render thread has run everything queued (`gdl_rt_sync`). D3D resources
live in the host heap, outside rollback's snapshots, so a restore never
writes anything the render thread reads.

### Pacing

One frame in flight: the main thread queues frame N's end and goes on to
N+1; at N+1's end it waits until N's end has run. The game still paces
itself (its 34-tick wait in `MBEndFrame`), and the window's buffer wait
falls on the render thread. The picture reaches the screen when it does
now or sooner, so input lag doesn't grow.

### Rollback

Replayed frames draw and record nothing already (`gdl_frame_replaying`),
so they queue nothing. A replay runs on the main core while the render
thread draws the last frame shown.

### Interpolation

With the render thread, `d3d_interp.c` records there, from the draws it is
sent, and makes the in-between picture there at the frame end. It draws
in a state of its own (`gdl_glb_draw_in`), never the device's. The held
frame is posted once a frame from the game's wait (`gdl_platform_mid_frame`)
and shown after the frame end's picture, so with vsync the two pictures
take a vblank each.

### The GL context

The render thread holds the context only while it is engaged: from the
first frame end on. Code outside the backend that uses GL (window shots
in entry.c, the network screens, the swap interval) first hands the
context back (`gdl_rt_release`), which drains the queue; the next frame
end engages it again.

### Switch

The render thread moves itself to a core that isn't the main thread's
(core 2, or 1 if it started on 2). Mesa takes the context on the second
thread without trouble.

## Prototype (`GDL_RENDER_THREAD=1`)

On by default on the Switch (`render_thread = 1` under `[switch]` in
gdl.ini, or `GDL_RENDER_THREAD=0` in env.txt to turn it off) and on a
Mac (`render_thread = 1` under `[video]`, docs/macos.md); off elsewhere
unless `GDL_RENDER_THREAD=1`. On the test Switch, four players in A1
with interpolation and vsync on: 20.5 game steps and 41 pictures a second
without it, 29.9 and 59.7 with it, and the game's core does about 10.7 ms
of work a step.


`src/platform/gl/rt.c` (the queue and the thread) and the entry points in
`gl_d3d.c`. Off by default; on, `GDL_DRAW_STATS` or not, it prints every
300 frames how long the render thread drew and how long the main thread
waited (for the frame before, for queue room, in drains).

Checks on pc64:

- 3,000 frames into A1, off and on: every state hash the same, and the
  saved frames (`GDL_SHOT`) byte for byte the same.
- The rollback simulator (`GDL_ROLLBACK_SIM=3:1`, four players, 1,300
  frames) with it on against a run without rollback: 1,292 of 1,292
  frames match (`rollback_check.py --skip-last 8`).
- A two-console LAN session with rollback at 100 ms round trip
  (`netrun.py`), both with it on: host and joiner end on the same hashes.

the test Switch, one player in A1, interpolation off, 3,000 frames (an earlier
build that still drained the queue at texture writes):

| | vsync on, off | vsync on, on | vsync off, off | vsync off, on |
| --- | --- | --- | --- | --- |
| Steps a second | 30.0 | 30.0 | 60.0 | 59.8 |
| Main thread's own work a frame | ~28 (17 of it the buffer wait) | ~8.6 | 12.8 | ~6.5 |
| Main thread idle, waiting for the render thread | 0 | 19.3 | 0 | 4.4 |
| Render thread a frame (with the buffer wait) | | 32.9 | | 16.2 |
| Drains (now gone) | | 0.41 a frame, 3.4 ms | | 0.41, 1.3 ms |

So on the Switch the main core's work falls by about half, and with vsync
on about 19 ms of each 33.3 ms step is free for rollback's replays.

## Later steps

- The D3D layer's batching moved to the render thread (draws posted with
  their state only when it changes), and the queue lost its lock: the main
  thread publishes every 32 KB and before any wait. pc64, 4 bots in A1,
  the main thread's MBEndFrame: 1.84 ms off, 1.41 on. the test Switch, 4 players
  in A1, vsync off: the main core's work a step 15.2 ms off, about 8.3 on
  (51.7 to 59.6 steps a second).
- Interpolation on the render thread: the in-between and held pictures
  byte for byte as without it; pc64 with interpolation on, MBEndFrame
  2.80 ms off, 1.46 on; the rollback simulator with both on matches on
  1,292 of 1,292 frames.
- `GDL_NETSTATE_BENCH` counts the main thread's waits for the render
  thread as waits ("render thread" in its waits line), and while the
  render thread holds the context it no longer subtracts the swap and GPU
  waits, which happen there.
- `GDL_PROFILE=1` (64-bit Windows, `src/game/win_profile.c`): a sampling
  profile of the main thread in play. In the rollback simulator's
  four-bot scene most of the main thread is rollback's saves, not drawing.

## The render thread's own time (the Switch, four players)

`GDL_RT_STATS=1` prints, every 300 frames: the render thread's real CPU
time (the Switch's per-thread tick count, so waits inside GL for a buffer
or the GPU don't count), its time by command, the GL submit path by part
(state, uniforms, texture binds, vertex copies, the draw call), the
interpolation costs, and how far apart its frame ends come.

On the test Switch, four bots in A1 with interpolation, the render thread used
25-28 ms of CPU a step and never slept. About 11 µs of each GL draw call
is the driver's own (6-7 ms a step); state, uniforms, texture binds and
vertex copies together were about 2.5 ms. The in-between picture's own
CPU work was about 7 ms (recording 2.4, blending 2.9, pairing 1.1, the
vertex table 0.7). The held picture's present waits 3-5 ms for a free
display buffer but uses almost no CPU.

Two changes take time off it, each with pictures and state hashes byte
for byte the same:

- Batching across stage 0 texture changes (`docs/gfx.md`, from the
  branch that first tried it): fewer draw calls, about 1.5 ms a step.
  With the render thread an upload of a texture that a batch still to be
  drawn samples draws that batch first.
- A helper thread for interpolation (`GDL_INTERP_HELPER=0` turns it off)
  on the core neither the game's thread nor the render thread uses: it
  builds the vertex table while the render thread pairs the draws, then
  blends each draw's vertices ahead of the render thread drawing them.
  The frame end's in-between work went from 9.3 to 7.2 ms.

With both, the render thread uses 20-23 ms of CPU a step and keeps the
game at 30.0 steps a second in that scene; frame ends come a vblank
early or late of 33.3 ms often (17-35% of gaps over 42 ms), balanced on
average. Leaving out the in-between picture after a long gap was tried
and dropped: it fired on that jitter and ran the game faster than 30.

## Recording on the helper, and state in parts

Two more changes, measured on the test Switch with four players in A1 (fixed
clock, so every run draws the same frames; render thread and
interpolation on):

- **Recording finished on the helper.** `gdl_interp_record_draw` now only
  copies a draw into the frame's pools; the per-draw state hashes, centres
  and signatures that pairing needs are computed on the helper thread in
  batches of 64 draws while the game carries on, and the frame end
  finishes what is left. The hashes are the same bytes in the same order
  as before. Recording on the render thread: 2.65 to 0.87 ms a step (the
  helper does the other ~1.8 ms). `GDL_INTERP_HELPER=2` keeps the helper's
  other work but records on the render thread as before.
- **State sent in parts.** A draw's state is seven parts (shader key, FVF
  layout, the uniforms up to the fog block, the rest of them, render
  state, texture-stage state, textures); only the parts that differ from
  the last ones sent go into the queue. State in the queue: about 1.75 MB
  a frame to 210 KB (pc64, four players in A1).

Together the render thread's CPU went from about 24.3 to 22.4 ms a step
in that scene. pc64: the state hashes and the pictures at frames 900,
1200 and 1500 the same byte for byte, and the in-between pictures' pairing
the same draw for draw.

## Next

- The driver's own time per draw call (6-7 ms a step) is now the largest
  part; fewer, larger draws are the next lever.

## Risks

- Memory a few MB a frame for the copied vertices (two frames of arenas).
- A game write to texture memory without a lock would be missed (as
  without the render thread, which also uploads only after a lock).
