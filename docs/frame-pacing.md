# How frame pacing and 60 fps work

The settings are `vsync` and `interpolate`
([pc-settings.md](pc-settings.md#frame-pacing)). This page covers the code
behind them and the tools to check it.

## The game's own rate

The game waits in `MBEndFrame` until 34 ticks of `GetTickCount` have passed, so
it runs at 29.4 fps on any display.

The wait sleeps on a PC, Mac or Linux and spins only the last part. The game
says which tick count it waits for (`src/game/patches.txt`), and the tick count
sleeps until just before it. The margin follows how late the machine's sleeps
have been waking, plus 0.3 ms, up to 4 ms (10 ms on a Mac).

`GDL_FRAME_SLEEP=0` spins the whole wait, as the original did. On the PC
sleeping took the game from a whole core to about 20% of one, at the same
speed. The Switch and Android never sleep here.

The time to sleep to is worked out from the clock as it is at that moment, not
from the count the game's loop read just before. A tick between the two put the
target one tick too far, and with vsync on that is a whole frame: up to 0.9.8
a Mac could play at 75 to 90% of the right speed (`test_pacing.c`,
`ticks_between_looks`).

The Mac's wider margin is there because macOS wakes an app that isn't in front
4 to 7 ms late. With a 4 ms cap, headless runs fell to 26.8 fps.

Headless runs drop to below normal priority, to share the PC with builds.
Windowed runs keep normal priority.

## Vsync

A plain vsync would slow the game, since a frame could only end at the next
vblank after its 34 ms. That would be 50 ms at 60 Hz.

With `vsync = 1` a frame instead lasts the whole number of vblanks closest to
34 ms, if that is within 3%:

| Refresh | Vblanks a frame | Game speed |
| --- | --- | --- |
| 30 Hz | 1 | 30 fps; with `interpolate = 1` vsync stays off, as two pictures a frame need two |
| 60 Hz | 2 | 30 fps |
| 90 Hz | 3 | 30 fps |
| 120 Hz | 4 | 30 fps |
| 144 Hz | 5 | 28.8 fps |
| 240 Hz | 8 | 30 fps |
| 75, 100, 165 Hz | none fits | vsync stays off |

The refresh rate is the screen's that the window is on: read at start, and again
when it moves to another. The log says what was chosen.

The game still counts exactly 34 ticks a frame, so its logic doesn't change.
`GetTickCount` is shaped to the display (`gdl_vsync_game_us`): it runs a little
fast, so the wait ends 3 ms before the vblank, then holds at 34 while the swap
waits. A frame that misses its vblank still counts 34. One that runs a whole
period late, such as a level load, sees real time again.

## 60 fps: a picture in between

With `interpolate = 1` the game runs exactly as before and draws the same
frames. The screen also gets a blended picture between each two of them
(`src/platform/xdk/gfx/d3d_interp.c`):

1. Every draw of a frame is recorded on its way to GL.
2. At the frame's end, the newer frame is drawn again with each vertex half way
   between where it was and where it is. The game moves every vertex itself, so
   this covers the camera, characters and effects alike.
3. That picture is shown at once. The game's own frame is held and shown 17
   ticks later, from its wait for the next one (`gdl_platform_mid_frame`).

So pictures come 17 ms apart, half a frame later than without it. With vsync,
each picture gets its own vblank. In LAN and online games, the frame's hold for
the other players shows the second picture ([netplay.md](netplay.md)).

A frame gets a picture in between only once the last held one is out. Where the
vblanks are known (the Switch, a Mac), the held one goes out when the game's
wait ends, if it hasn't yet (`note_wait_end`). After a very long frame the
game's clock can stay a frame ahead of its wait, which is then over before the
held picture is due: without this rule it never went out, and the Switch's Tower
could stay at 30 pictures a second. `GDL_TEST_HITCH=300@2000d` makes frame 2000
300 ms longer, on every platform.

It costs a second draw on the GPU and about 0.5 ms of CPU a frame on the PC.

### Whose each draw is

The game tells the renderer whose most draws are (`src/game/draw_owner.c`,
`gdl_draw_owner` and the calls beside it), so these need no pairing:

| What | Known by | In the picture in between |
| --- | --- | --- |
| Objects: characters, each part of the level, shadows | the scene tree's node, and a serial each time the node is made anew | the newer shape, whole, in the place half way between its two, joint by joint. A quarter of its distance from the camera or more in one frame is a jump: it is where the newer frame has it. So is one that stood still since it came into view and is then 16 units or more off (J5's platforms as the level starts) |
| Particles: flames, sparks | the emitter, the slot, what was drawn for it at birth and the tick it was born | half way from itself. One born since goes with its emitter: it never blends from the one that died in its slot |
| Text, and pictures on the screen | what the text says, or the picture's record, texture, part of the texture and size, and where it was | half way from itself if it was near or moved on as fast as before, corner by corner; else where it is. Its corners are matched by the part of the texture they show: the game lists them in two orders, and by number the panel's frame was folded to a line on each new screen |

None of it is part of the game's state: it isn't saved, hashed or sent. After a
rollback the nodes are again whose they were ([rollback.md](rollback.md)); after a
resync everything is new, for one picture. `GDL_INTERP_OWNER=0` turns it all off.

**What the view leaves behind.** The game draws nothing outside the view. When
the camera sweeps fast, a wall at the screen's edge in the older frame is
outside the newer one, and half way, where it would still show, there was a
black gap. The game now tells the renderer which objects it drew last time and
leaves out only because they are outside the view (`gdl_owner_left`, 64 a frame
at most). Only the level's own pieces: never an enemy, an item or an effect, nor
what is held back on a wide picture. The older frame's own draws of them are drawn once more, placed by the
half-way camera, right after a run of the level's solid pieces. Only what is still
there, stood still, has the same shape, is solid, writes depth and still has its
textures' contents comes back. Solid is what the game draws before its sorted
see-through things (`gdl_draw_through`): it leaves blending on for both. Nothing does when the camera jumps or the screen
changes. `GDL_INTERP_EDGE=0` turns this off.

A fire, a burst or a trail is made of blots of light, and the game leaves out
each one that is off the screen by itself (`DrawPsysSub`): of a fire bowl that
had swept to the edge only the flame's tip was left half way. The game goes
over every blot that lives, so one that was told of (`gdl_owner_particle`) and
then not drawn is known to the renderer too, by the number it has from birth.
The older frame's own draw of it is drawn once more, in its turn among the
newer frame's blots, 256 a picture at most (the first ones in the game's order;
any more are left out). It must be off the newer frame's
screen and on the in-between one's: one the game left out for being too near,
too far or too small stays out, and so does one that died or whose fire was
put out, as the game doesn't tell of those. Where it drifted since isn't
known, so it is where it was, seen by the half-way camera. None comes back in
a picture where the level's own pieces reach their limit of 64, or a flame
could be there without its torch.

What nobody owns, or is drawn more than once, still works: draws of one object
in a frame are taken in turn, and the rest pair as below.

### Pairing the other draws

Draws whose place the table above gives take no part in this: not in the
pairing, the vertex table or the checks. That is most of a picture (and in the
Tower on a Switch the matching was most of the cost). For the others, each draw
needs its match in the frame before:

- Draws are paired in order, as a diff would. Where several look alike, each
  takes the nearest one.
- The game rebuilds its characters every frame from the triangles that face the
  camera. Their vertices are paired one by one, by texture coordinates.
- Draws left over pair by geometry (layout, vertex count and the first
  texture's contents), nearest first. Without this, half of a busy frame could
  go unpaired and the picture juddered.
- Anything new, or that moved a fifth of the screen or more, is shown where the
  newer frame has it.
- A frame that mostly doesn't pair, such as a new screen, gets no picture in
  between. Only what the older frame had too counts, not what is new and
  goes with something else.
- When the camera jumps (most objects would move two fifths of the screen or
  more), the objects and everything else in the level are where the newer
  frame has them, or the ground is torn between two views. Text and panels
  still go half way.

A picture in between always has every draw of the newer frame, and besides those
only what the view left behind (above). One it can't
place is drawn as the newer frame has it, never left out. The game's own
pictures are the same, bit for bit, with this on or off.

### When a pair is wrong

A wrong pair shows a piece half way to somewhere it never was, every other
picture. These checks prevent it:

| Case | What went wrong | The check | Off switch |
| --- | --- | --- | --- |
| Menu text | a letter paired with the same letter on another line | a flat piece that moves 4 pixels or more blends only if the next draw with its texture moves the same way, or if it has no such neighbour | `GDL_INTERP_FLAT=0` |
| Crowds, broken barrels | a piece paired with the copy beside it and stretched across | a single vertex blends only within a twentieth of the screen. A whole piece that moves further is checked against the scene and the model's next piece | `GDL_INTERP_VGUARD=0` |
| Scrolling textures, such as the Forsaken Province's sky | one layer blended and the other didn't, leaving a green band | a pair with the same shape blends its positions, with the newer frame's texture coordinates, if every piece joined to it blends too | `GDL_INTERP_VGUARD=0` |
| Camera zooms, such as the start of A1 | pieces at the screen's edges were taken for wrong pairs and drawn a frame ahead of the ones they join, leaving black gaps | a still piece blends by the camera's own turn and shift, found from the pieces that agree on it | `GDL_INTERP_SCENE=0` |
| The Tower's portal swirl | a slice of the disc paired with its neighbour's old place when it turned far in a frame, leaving a dark wedge | the slices of a disc pair by their texture coordinates, but only all together: one match each, no two the same, turning about their own middle. Any other piece takes the nearest, as a scrolled texture gives a piece its neighbour's coordinates | `GDL_INTERP_SLICES=0` |
| The light over a portal | it turns about 145 degrees where its animation starts again, and half way it was squeezed to a third of its width | a whole piece that turns past 90 degrees is drawn as the newer frame has it | `GDL_INTERP_TURN=0` |
| Pieces that spin in place: the swirl and that light | their animations skip ahead, 54 and 46 degrees in a frame: half way they were a ninth and a twelfth smaller, and one slice of the swirl left out of the blend made a gap | a run of draws alike that turns about its own middle is drawn whole as the newer frame has it past 40 degrees, or when any one of it isn't blended | `GDL_INTERP_TURN=0` |

`tools/scripts/interp_pictures.py` checks the pictures on the way into A1, in the
camera's zoom there, on a title menu cursor move, in a crowd of grunts and at
the Forsaken Province's gate. `ci.py`'s `interp_pictures` step runs it ([android.md](android.md), "CI").
The same step runs `tools/scripts/glitch_pictures.py`, which checks the last three
cases, the way back from a level included, four new screens (each whole in the
picture in between), and five glitches of the game's own frames (docs/handoff.md, 2026-12-24).

### For later: the picture in between, ready sooner

In the Tower a Switch doesn't reach 60 pictures a second, and they don't come
evenly: the one in between is only begun when the game's frame is whole, and is
late when that frame was long. Drawing it a second time is now the largest part
of its cost, then placing the objects; the rest is small. Not done, as it needs
its own testing:

- Place each object as it is recorded, not all of them at the frame's end. The
  camera and the joints that carry it are told with it, so nothing later in the
  frame is needed, but for the test for a cut.
- Then draw the picture in between alongside the game's own, into a target of
  its own, instead of after it. A cut throws it away.
- Send an object's place as a matrix, and let the GPU move its corners: they
  needn't be copied, and the draw can use the game's own vertices again.
- Time both pictures from one steady clock, not the second from the first: a
  late first picture now makes a long gap and then a short one.

## Tools for checking

| Variable | What it does |
| --- | --- |
| `GDL_FRAME_STATS=1` | at the stop: times between frames, pictures sent to the window, and the frame wait's CPU use, sleep and margin |
| `GDL_DRAW_STATS=1` | every 300 frames: where a frame's drawing time goes ([render-thread.md](render-thread.md)) |
| `GDL_RT_STATS=1` | where the render thread's time goes |
| `GDL_PROFILE=1` | 64-bit Windows: a sampling profile of the game's thread |
| `GDL_INTERP_DEBUG=1` | each frame's draw and pairing counts, frames with no picture in between (`interp cut`), and the cost at exit. 3 also leaves out what wasn't blended |
| `GDL_INTERP_T=t` | draw the picture t of the way between. 1 gives the newer frame's own |
| `GDL_INTERP_TEXCHECK=1` | count textures changed after a draw of the same frame used them, which would show wrongly in between. None were found in A1 or on the start screen |
| `GDL_INTERP_HELPER=0` | no helper thread for blending. 2 records on the render thread |
| `GDL_SHOT_WINDOW=N` | saves `window-N.ppm`, the picture between N-1 and N, and `window-N-game.ppm`, the game's frame N |

With vsync on, the wait for the window's next buffer shows up in
`GDL_DRAW_STATS` as the backend's time, not as a wait.

Without `GDL_FRAME_STATS`, a live game logs one line a minute
(`gdl: pacing to <frame>`): frames and pictures a second, the worst gap between
pictures, and the refresh rate. A problem report includes it, so it shows how a
player's device paces the game.
