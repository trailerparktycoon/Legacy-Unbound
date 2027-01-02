# Movies

The game's movies (`MOVIES/*.wmv` on the player's disc) play in the 64-bit builds. The Win32
boot path skips them ([gfx.md](gfx.md)).

They are WMV1 video at 320x240 and 30 fps, with WMA v2 stereo sound.

## The pieces

| Piece | Where | What it does |
| --- | --- | --- |
| `PlayVQMovie` | `src/platform/movie/play.c` | The game's one call into its player (attract.c, auxscreen_2.c, main.c), written for the port |
| The decoder | `src/platform/movie/movie_ffmpeg.c`, `gdl_movie.h` | ASF demux, WMV1 and WMA v2 decode through FFmpeg; pictures to A8R8G8B8 (`movie_yuv.c`), sound to 16-bit stereo |
| The overlay | `D3DDevice_EnableOverlay` / `UpdateOverlay` (`d3d_device.c`), `gdl_glb_overlay` (`gl_d3d.c`) | Shows a surface in place of the frame, 4:3 |
| FFmpeg | `tools/scripts/build_ffmpeg.py` | A minimal LGPL build of the pinned FFmpeg release (THIRD_PARTY.md) |

The port uses its own movie player in place of the Xbox's.

### What the game sees

- `PlayVQMovie(name)` plays `D:\MOVIES\<name>.wmv` and returns when it ends. A movie that is
  missing or can't be decoded returns at once, as the original did.
- The buttons that skip a movie are the original's, read through the game's own controls, so
  remapped buttons work.
- At the end the back buffer is cleared, and the overlay turned off. The game's state isn't
  touched.

### Picture

Each picture is converted on the CPU, with the same pixels on every build. The overlay then shows
it in place of the game's frame, in 4:3. `GDL_ASPECT=stretch` stretches it like the game. It
never reaches the texture cache or an HD pack.

### Sound and timing

The sound goes into a looping buffer of the port's own, a quarter of a second ahead, and is
mixed with the game's.

- **The sound is the clock.** A picture is shown once the sound has played up to its time, and
  one that is already late is dropped. With no sound, the platform's clock is used.
- **Time away is skipped.** When the game stood still for more than a fifth of a second (Home on
  Android, a window being dragged on Windows), the movie goes on about where it was: the sound
  plays on for up to half a second while an Android device leaves the game, and that much is lost.
- **Gaps** in a file's sound become silence, so the rest stays in step.
- **Each pass of the player's loop is a normal frame,** so the window stays responsive.
- **On the fixed clock** a movie takes the same number of frames in every run.

## Settings

| Setting | gdl.ini | Default | |
| --- | --- | --- | --- |
| `GDL_MOVIES` | `[video] movies` | `1` | `1` plays the movies, `0` skips them, or a comma-separated list of names plays only those (`movieA1,opening`) |
| `GDL_MOVIE_AS=<name>` | (environment only) | | a test aid: that movie plays wherever the game plays one |

A headless run skips every movie unless `GDL_MOVIES` is set.

### In LAN and online games

Movies play in sessions too, in step on every console (`gdl_net_movie_*` in
`src/platform/xdk/xapi/net.c`):

- **Skipping:** a skip button from any player ends the movie on every console at the same frame.
- **Ending:** consoles finish a movie at slightly different times. Each says so in the top bits
  of its pads, and all go back to the game on the first frame where everyone has. Until then a
  finished console shows the last picture.
- **The host's setting decides** whether movies play, for everyone.

`tools/scripts/net_movie_test.py` runs two headless pc64 peers on
localhost through a movie with the barrier and with a skip.

## FFmpeg

`build_ffmpeg.py` downloads a pinned release (7.1.5), checks its SHA-256, and builds only what
these movies need. It stops if the result isn't LGPL. THIRD_PARTY.md has the details.

- **Windows, Linux, the Mac and Android:** shared libraries, built the first time you configure.
- **Switch:** static, without threads.
- **Your own build:** `-DGDL_FFMPEG_DIR=<install>`.
- **None:** `-DGDL_FFMPEG=OFF`, and every movie is skipped.

On Windows the script runs in devkitPro's MSYS shell. Its `usr/bin` must come first on PATH:
Git for Windows' tools break the build there. Without devkitPro, set `GDL_MSYS_BIN` to the
`usr\bin` folder of an [MSYS2](https://www.msys2.org) that has `make` and `diffutils`
(`pacman -S make diffutils`).

## Tests

- **`movie_clip`** makes test clips with the computer's own `ffmpeg`: a good one, one cut short
  and a file of junk. Without `ffmpeg` the decode test skips.
- **`movie_decode`** checks the pictures, their times and the sound, and that bad files fail
  cleanly. `movie_test --probe <file>` prints what the decoder makes of any movie.
- **`play_away`** plays a made-up movie with time away at several points, and one whose sound
  stops: no picture lost, and no wait after the last one.
- **`gfx_gl_test`** checks the overlay.

## Results

Every picture of `MIDWAY`, `opening`, `TITLE2` and `movieA1` was shown, with none dropped:

| | Decode a picture | Convert it | Sound within |
| --- | --- | --- | --- |
| PC | 0.3 to 0.5 ms | 0.3 to 0.4 ms | 0.2 ms (fixed clock) |
| Switch (2026-11-26) | 0.4 to 0.75 ms | 0.79 ms | 30 ms |
