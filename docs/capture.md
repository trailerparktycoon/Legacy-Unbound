# Capture: recording a run as video and sound

`GDL_CAPTURE` records a headless run (any build on the SDL platform layer;
not the Switch) to a video file through ffmpeg, at a steady rate however
fast or slow the PC draws it. It is for trailers and side-by-side
comparisons: a pad script replays the same game every time, so runs with
different settings line up frame for frame.

| Variable | Meaning |
| --- | --- |
| `GDL_CAPTURE=<file>` | the video to write (`.mkv` or `.mp4`); needs the fixed clock (the default headless) |
| `GDL_CAPTURE_WAV=<file>` | the same frames' mix as a WAV (48 kHz, 16-bit stereo); works without `GDL_CAPTURE` too |
| `GDL_CAPTURE_FROM`, `GDL_CAPTURE_TO` | game frames to record, `FROM` included, `TO` not (default: all) |
| `GDL_CAPTURE_FPS` | the video's rate, default 60 |
| `GDL_CAPTURE_FFMPEG` | ffmpeg's path, default `ffmpeg` on `PATH` |
| `GDL_CAPTURE_ARGS` | the encoder options, default `-c:v libx264 -preset veryfast -crf 12 -pix_fmt yuv420p` |

- On Windows ffmpeg is started directly with no window (CreateProcess,
  `CREATE_NO_WINDOW`), not through `cmd.exe`: gdl.exe is a windowed
  program, and a shell started from it opened a console window per capture.
- Each picture the window shows is read back before its swap, at the
  window's size (`GDL_WIDTH` x `GDL_HEIGHT`, letterbox included), and piped
  raw to ffmpeg. Under the fixed clock reading and encoding take wall time
  only, so pacing is unchanged.
- Every game frame gives exactly two pictures: with `GDL_INTERPOLATE=1`
  the one in between and the game's own; without it, or on a frame with no
  picture in between (a cut, a new screen), the game's own twice. So the
  video always has two pictures a game frame.
- Set `GDL_FRAME_US=34000` so the fixed clock steps the game's own 34 ms a
  frame and the mix is 1,632 samples a frame, as the game hears it. The
  video at 60 pictures a second is then 2% faster than the sound (33.3 ms
  a frame against 34): stretch one to the other in the edit, or set
  `GDL_CAPTURE_FPS=58.8235`.
- The rest of the look is the usual settings: `GDL_SCALE`, `GDL_ASPECT`,
  `GDL_MSAA`, `GDL_ANISOTROPY`, `GDL_HD_TEXTURES`, `GDL_GLYPHS`.

```powershell
$env:GDL_HEADLESS = "1"; $env:SDL_AUDIODRIVER = "dummy"; $env:GDL_FIXED_CLOCK = "1"
$env:GDL_FRAME_US = "34000"; $env:GDL_DISC_DIR = "<main checkout>\assets\disc"
$env:GDL_PAD_SCRIPT = "pad.txt"; $env:GDL_FRAMES = "1400"
$env:GDL_WIDTH = "1920"; $env:GDL_HEIGHT = "1080"; $env:GDL_SCALE = "3"; $env:GDL_ASPECT = "16:9"
$env:GDL_INTERPOLATE = "1"; $env:GDL_MSAA = "4"; $env:GDL_ANISOTROPY = "16"
$env:GDL_CAPTURE = "run.mkv"; $env:GDL_CAPTURE_WAV = "run.wav"
$env:GDL_CAPTURE_FROM = "1100"; $env:GDL_CAPTURE_TO = "1400"
..\pc64\RelWithDebInfo\gdl.exe
```

Checked on pc64 on 2026-11-27: 300 frames in the Tower at 1920x1080,
16:9, 3x, interpolated, gave 600 pictures (10.0 s) and 10.2 s of sound
in 21 s of wall time.

Never commit what it records: it is made from the game's files.
