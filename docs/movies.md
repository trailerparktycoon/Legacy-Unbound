# Movies

The game's movies (`MOVIES/*.wmv` on the player's disc: the Midway logo,
`opening`, `TITLE2`, the attract loop, a movie per world level such as
`movieA1`, the bosses' and `VICTORY`, `FAIL`) play in the 64-bit builds,
`gdl.nro` and pc64's `gdl.exe`. The Win32 boot path (`gdlboot.exe`) still
skips them: there the game's own x86 player asks the XDK's WMV decoder,
which the port doesn't have (`WmvCreateDecoder` fails, docs/gfx.md).

Every movie on the disc is ASF with WMV1 (Windows Media Video 7) video at
320x240 and 30 fps, and WMA v2 audio at 44.1 kHz stereo, 192 kbps.

## The pieces

| Piece | Where | What it does |
| --- | --- | --- |
| `PlayVQMovie` | `src/platform/movie/play.c` | The game's one call into its player (attract.c, auxscreen_2.c, main.c), written for the port |
| The decoder | `src/platform/movie/movie_ffmpeg.c`, `gdl_movie.h` | ASF demux, WMV1 and WMA v2 decode through FFmpeg; pictures to A8R8G8B8 (`movie_yuv.c`), sound to 16-bit stereo |
| The overlay | `D3DDevice_EnableOverlay` / `UpdateOverlay` (`d3d_device.c`), `gdl_glb_overlay` (`gl_d3d.c`) | Shows a surface in place of the frame, 4:3 |
| FFmpeg | `tools/scripts/build_ffmpeg.py` | A minimal LGPL build of the pinned FFmpeg release (THIRD_PARTY.md) |

The port uses its own movie player in place of the Xbox's:
`play.c` is the port's own code and only does what the game can see the
original do.

### What the game sees

- `PlayVQMovie(name)` plays `D:\MOVIES\<name>.wmv` and returns when it ends.
  A movie that is missing or can't be decoded returns at once, as the
  original did when its decoder failed.
- While any player holds one of the buttons the original checks before
  starting (`any_level` 0x2000000, 0x8000000, 0x4000000, 0x1000000,
  0x40000), nothing plays. While it plays, those or the second group
  (0x100000, 0x200000, 0x400000, 0x800000) end it. The buttons are read
  through the game's own `ReadControls`, `ControlsUpdate` and `any_level`,
  so a remapped button (Options > Controls > Buttons) or the Switch's
  button positions skip a movie just as they steer the game.
- The picture goes through the D3D overlay with a 640x480 destination. At
  the end the back buffer is cleared, presented and cleared again, and the
  overlay is turned off. The game's state before and after (attract
  timers, music stopped by the callers) is the callers' own, unchanged.

### Picture

Each decoded picture (YUV 4:2:0, BT.601 studio range) is converted on the
CPU to a 320x240 `LIN_X8R8G8B8` texture, in integer arithmetic (the same
pixels on every build), and named to `UpdateOverlay`. The GL layer copies
that surface into a texture of its own (so no movie frame reaches the
texture cache, an HD pack or `GDL_TEX_DUMP`) and, while the overlay is on,
draws it in place of the back buffer at every frame end: the 640x480
destination is the 4:3 picture, pillarboxed in a wider window, never
widened by `GDL_ASPECT`; `GDL_ASPECT=stretch` stretches it like the game.

### Sound and timing

The sound goes into a looping DirectSound buffer of the port's own
(`DirectSoundCreateBuffer`, 1 s at 44.1 kHz), written a quarter of a second
ahead of its play cursor; the mixer resamples it to 48 kHz with the game's
voices. Gaps in a file's sound (some movies have stretches with no audio
packets) become silence of the same length, so the sound after them stays
in step.

Each pass of the player's loop is one D3D `Swap`: a platform frame end,
which pumps the window's events (the PC window stays responsive, HOME and
sleep work on the Switch), reads the pads and advances the clock. A picture
is shown once the sound has played up to its time: the sound's play
position is the clock, carried on by the platform clock between the
mixer's steps (by at most 100 ms). Pictures that are already late are
dropped, never shown late. With no sound, or sound that stops moving for
half a second, the platform clock alone times it. With the real clock and
no vsync the loop sleeps until the next picture is due.

Under the fixed clock (headless runs) the mixer takes exactly 1/60 s of
sound per frame, so a movie takes the same frames every run.

## Settings

| Setting | gdl.ini | Default | |
| --- | --- | --- | --- |
| `GDL_MOVIES` | `[video] movies` | `1` | `1` plays the movies, `0` skips them, or a comma-separated list of names plays only those (`movieA1,opening`) |
| `GDL_MOVIE_AS=<name>` | (environment only) | | a test aid: that movie plays wherever the game plays one |

Headless runs skip every movie unless `GDL_MOVIES` is set, so pad scripts,
`GDL_FRAMES` counts and the CI run see the game exactly as before.

### In LAN and online games

Movies play in sessions too, on every console, in lockstep
(`include/gdl_net.h`, `gdl_net_movie_*` in `src/platform/xdk/xapi/net.c`):

- Each pass of the movie loop ends in `D3DDevice_Swap`, so it is a
  lockstep frame like the game's: the net layer keeps sending and receiving
  pads (no timeout during a long movie), and the skip check reads the
  session's merged pads. A skip button from any player ends the movie on
  every console at the same frame.
- A movie's own end comes at a different frame on each console (decoding
  speed, or a console that doesn't play it: `movies = 0`, no `MOVIES/`
  file, no decoder). A console done with movie number k puts the tag k
  (1 to 15, in the pad's top four bits, which no Xbox button uses and
  `gdl_net_port_state` takes off before the game sees them) in its pads.
  The movie is over on the first frame whose merged pads carry the tag
  from every player in the session; every console has the same merged
  pads, so they all go back to the game on that frame. Until then a
  console that is done shows the last picture (or black) and plays no
  sound.
- The game's state doesn't change in the loop beyond the controls, which
  are the same everywhere, so the state hashes still match after it.
- Whether movies play at all is the host's setting, for every console in
  the session (docs/netplay.md, "Settings every console shares"): the
  host's `GDL_MOVIES` goes to each joiner in the welcome. When the host
  skips them (`movies = 0`, or headless without `GDL_MOVIES`) every console
  skips every movie at once; when it plays them every console runs the
  movie's frames as above, whatever its own setting, so the consoles can't
  come apart over it. A headless session without `GDL_MOVIES` on the host
  still skips every movie at once, so the netplay tests' frame counts are
  as they were. (Before this, a host with movies and a joiner without
  `GDL_MOVIES` headless came apart at the first state check after the
  first movie, frame 30.)

`tools/scripts/net_movie_test.py` runs two headless pc64 peers on
localhost through a movie with the barrier and with a skip.

## FFmpeg

`build_ffmpeg.py` downloads the pinned release tarball (7.1.5), checks its
SHA-256, and builds only the ASF demuxer and the WMV1 and WMA v2 decoders,
with libavformat, libavcodec, libavutil and libswresample, nothing GPL or
nonfree (it stops if configure reports another licence). The configure
lines and what the LGPL asks of a release are in THIRD_PARTY.md.

- **pc64**: MSVC x64, shared. CMake runs the script at configure time into
  `build/ffmpeg/pc64` (a few minutes the first time, reused after while
  the configure line is the same), and copies the four DLLs next to
  `gdl.exe`. tools/release.py ships them, with the source tarball and the
  licence texts. It runs configure and make in devkitPro's MSYS shell
  inside the Visual Studio environment; devkitPro's own `usr/bin` goes
  first on PATH, since another MSYS's sed and awk (Git for Windows') lose
  backslashes in the arguments between the two runtimes, which broke the
  dependency lines and emptied the DLLs' export lists.
- **Switch**: devkitA64 and libnx, static, into `build/ffmpeg/switch`. The
  Cortex-A57 flags go on the link line too (or configure's test programs
  pick newlib's non-PIE multilib and ld refuses them), and the cross
  compiler stands in as configure's host compiler (no host programs are
  built). No threads: one decoder thread is plenty for 320x240.
- `-DGDL_FFMPEG_DIR=<install>` takes another build; `-DGDL_FFMPEG=OFF`
  builds without one (every movie skipped, `movie_none.c`).

## Tests

- `movie_clip` makes the test clips with the host's `ffmpeg` program
  (`tests/make_clip.py`): 2 s of solid red at 320x240, 30 fps, with a
  440 Hz tone, as WMV1 and WMA v2 in ASF; the same cut off half way; and a
  file of junk. No game file is read. Without an `ffmpeg` program the
  decode test skips.
- `movie_decode` (`tests/test_movie.c`): 60 pictures in order 1/30 s apart,
  red, 2 s of sound at 44.1 kHz, the cut-off file ends cleanly, the junk
  and a missing file fail to open; plus the YUV conversion on known
  values. `movie_test --probe <file>` prints what the decoder makes of any
  movie, read in place.
- `gfx_gl_test` shows a 2x2 overlay and reads the window back: the top row
  on top, and the back buffer again once the overlay is off.

## Results

pc64 (`RelWithDebInfo`, no FFmpeg assembly), headless, `GDL_MOVIES=1`:

| Movie | Pictures | Shown | Frames (fixed clock) | Decode + convert a picture |
| --- | --- | --- | --- | --- |
| MIDWAY | 190 in 8.0 s | 190, none dropped | 488 | 0.32 + 0.39 ms |
| opening | 1323 in 46 s | 1323, none dropped | 2820 | 0.36 + 0.34 ms |
| TITLE2 | 303 | 303, none dropped | 666 | 0.53 + 0.31 ms |
| movieA1 (`GDL_MOVIE_AS`) | 122 | 122, none dropped | 318 | 0.46 + 0.31 ms |

- Fixed clock: the sound and the pictures agree to 0.2 ms. Real clock
  (`GDL_FIXED_CLOCK=0`, SDL's dummy audio driver, which takes sound in
  85 ms blocks): the sound clock was at most 83 ms from the platform clock,
  one block.
- A pad script pressing A at frame 700, 3.4 s into `opening`, ended it on
  that frame; the game went on to the title screen.

On the Switch (the test Switch, handheld, 2026-11-26) every picture of MIDWAY,
`opening`, `TITLE2` and `movieA1` was shown, none dropped: 0.4 to 0.75 ms
to decode and 0.79 ms to convert a picture, the sound within 30 ms of the
platform clock, and an A press skipped `movieA1` on its frame
(docs/switch.md, "Movies (gdl.nro)").
