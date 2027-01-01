# The render thread

The game's logic runs on one core and the drawing on another. That leaves time for rollback, a
steadier frame and less input lag.

It is on by default on the Switch, the Mac and Android. `GDL_RENDER_THREAD=0` or `1` changes it,
and `gdl.ini` has a setting ([frame-pacing.md](frame-pacing.md)).

- [Where a frame goes](#where-a-frame-goes): why it exists
- [Design](#design)
- [Results](#results)
- [The render thread's own time](#the-render-threads-own-time)

## Where a frame goes

Measured in November 2026, before the render thread, in A1 with interpolation off. Milliseconds a
frame, from `GDL_DRAW_STATS=1`:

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

- **About 17 ms of the Switch's drawing with vsync is waiting** for the next free picture.
- **The real work is about 11.5 ms:** the game's own drawing code 3 to 4.5, the D3D layer under
  1.5, and the GL backend about 7.

So moving the GL work frees the game's core of 7 to 8 ms of work and the whole wait. The game's
own drawing code stays where it is, because it writes memory that the logic reads.

## Design

### The cut

The game's thread runs the game and the D3D layer. Where the GL backend
(`src/platform/gl/gl_d3d.c`) would call GL, it queues a command (`rt.c`). The render thread owns
the GL context and runs the commands in order:

| Command | Holds |
| --- | --- |
| Draw | its vertices and indices, and the parts of its state that changed since the last draw |
| Upload | a changed texture's pixels and palette |
| Clear, viewport | their arguments |
| Frame end | showing the picture, window shots, and the swap |
| Call | anything else. The game's thread waits for it |

**The render thread never reads the game's memory.** Everything is copied when it is queued. Only
freeing a texture or buffer waits for the queue (`gdl_rt_sync`).

### Pacing

One frame is in flight. The game's thread queues frame N and goes on to N+1, and at its end waits
for N. The picture appears when it did before, or sooner, so input lag doesn't grow.

### Rollback

Frames that are run again draw nothing, so they queue nothing.

### Interpolation

The picture in between is made on the render thread, from the draws it is sent
(`d3d_interp.c`). With vsync, the two pictures take one refresh each.

A helper thread on a third core does part of that work. `GDL_INTERP_HELPER=0` turns it off, and
`=2` leaves the recording to the render thread.

### The GL context

The render thread takes the context at the first frame end. Other code that uses GL first takes it
back (`gdl_rt_release`), which empties the queue.

### Switch

The render thread moves itself to a core that isn't the game's.

## Results

On the Switch, four players in A1 with interpolation and vsync:

| | Without | With |
| --- | --- | --- |
| Game steps a second | 20.5 | 29.9 |
| Pictures a second | 41 | 59.7 |

The game's core then does about 10.7 ms of work in each 33.3 ms step.

Pictures and state hashes are the same byte for byte with it on and off, also with rollback and in
a LAN session.

## The render thread's own time

`GDL_RT_STATS=1` prints its work every 300 frames: by command, by part, and for interpolation.
`GDL_PROFILE=1` (64-bit Windows) samples the game's thread.

On the Switch, with four players in A1 and interpolation, it uses about 22 ms of each step. The
largest part is the driver's own time, about 11 µs for each draw call (6 to 7 ms a step). These
brought it down from 25 to 28 ms:

- draws that differ only in one texture share a batch ([gfx.md](gfx.md))
- the helper thread does part of the interpolation
- only the parts of the state that changed are sent

**Next:** fewer, larger draws.

**Risk:** if the game wrote to a texture without locking it, the change would be missed. The same is
true without the render thread.
