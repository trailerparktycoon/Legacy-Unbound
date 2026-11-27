#!/usr/bin/env python3
"""Makes the movie decoder's test clips (test_movie.c) in the given folder.

The game's movies are ASF with WMV1 video and WMA v2 audio, so the clips are
too, made with the ffmpeg program ($GDL_TEST_FFMPEG, else ffmpeg on PATH):
  clip.wmv   2 s, 320x240 at 30 fps, solid red, a 440 Hz tone at 44.1 kHz
  short.wmv  the first half of clip.wmv's bytes (a cut-off file)
  junk.wmv   bytes that are no movie
No game file is read or written. Without an ffmpeg program the folder is
left empty and the decode test skips itself. Exit status 0 either way;
1 only when ffmpeg ran and failed.
"""

import os
import shutil
import subprocess
import sys


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    for n in ("clip.wmv", "short.wmv", "junk.wmv"):
        try:
            os.remove(os.path.join(out, n))
        except OSError:
            pass
    ffmpeg = os.environ.get("GDL_TEST_FFMPEG") or shutil.which("ffmpeg")
    if not ffmpeg:
        print("make_clip: no ffmpeg program; the decode test will skip")
        return 0
    clip = os.path.join(out, "clip.wmv")
    cmd = [ffmpeg, "-hide_banner", "-loglevel", "error", "-y",
           "-f", "lavfi", "-i", "color=c=red:s=320x240:r=30:d=2",
           "-f", "lavfi", "-i", "sine=frequency=440:sample_rate=44100:duration=2",
           "-c:v", "wmv1", "-b:v", "1500k", "-pix_fmt", "yuv420p",
           "-c:a", "wmav2", "-ac", "2", "-b:a", "128k", "-f", "asf", clip]
    p = subprocess.run(cmd)
    if p.returncode or not os.path.isfile(clip):
        print("make_clip: ffmpeg failed")
        return 1
    with open(clip, "rb") as f:
        data = f.read()
    with open(os.path.join(out, "short.wmv"), "wb") as f:
        f.write(data[:len(data) // 2])
    with open(os.path.join(out, "junk.wmv"), "wb") as f:
        f.write(bytes((i * 37 + 11) & 0xFF for i in range(20000)))
    print("make_clip: %s (%d bytes)" % (clip, len(data)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
