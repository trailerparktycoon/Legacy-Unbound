"""Checks that this system's upscaler loads and runs the models the
launcher carries (launcher/models/README.md), through the launcher itself:

    python tools/scripts/upscaler_check.py --launcher <gdl-launcher> [--dir <upscaler dir>]

It fetches the upscaler into the folder (a cache: about 80 MB, once) with
`--cli texpack fetch`, writes a small test picture, and runs
`--cli texpack upscale <model> ...` for each carried model, which writes the
model files in first. Each result must be 4x the picture's size and not
blank. Exit 0 when every model ran, 1 on a failure, 3 when the upscaler
couldn't be fetched (no network): the caller skips the check then. After
the fetch every model the launcher offers (tp_models) must be in the
folder: a fetch gets the release zip again when one of its models is gone. ci.py
runs it on the Mac (docs/hd-textures.md).
"""
import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

MODELS = ["pbrify-span-4x"]
SIZE = 40  # the picture, padded as the build pads its textures


def write_png(path, w, h, rgb_at):
    raw = b"".join(b"\0" + b"".join(bytes(rgb_at(x, y)) for x in range(w)) for y in range(h))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def png_size(path):
    with open(path, "rb") as f:
        head = f.read(24)
    if head[:8] != b"\x89PNG\r\n\x1a\n":
        return None
    return struct.unpack(">II", head[16:24])


def default_dir():
    if sys.platform == "darwin":
        base = os.path.expanduser("~/Library/Caches")
    elif os.name == "nt":
        base = os.environ.get("TEMP", os.path.expanduser("~"))
    else:
        base = os.environ.get("XDG_CACHE_HOME", os.path.expanduser("~/.cache"))
    return os.path.join(base, "gdl-ci", "upscaler")


ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def listed_models():
    """The models the launcher offers (tp_models in launcher/texpack_build.c)."""
    with open(os.path.join(ROOT, "launcher", "texpack_build.c"), encoding="utf-8") as f:
        text = f.read()
    block = text[text.index("const TpModel tp_models[]"):]
    block = block[:block.index("};")]
    return re.findall(r'\{"([\w.-]+)",', block)


def missing_models(d):
    """Those of listed_models() without both files in d/models (a model
    made for several scales may carry -x4 in its names)."""
    def has(m):
        return any(all(os.path.isfile(os.path.join(d, "models", m + s + e)) for e in (".param", ".bin"))
                   for s in ("", "-x4"))
    return [m for m in listed_models() if not has(m)]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--launcher", required=True)
    ap.add_argument("--dir", default=default_dir(), help="the upscaler folder (kept between runs)")
    a = ap.parse_args()
    a.launcher = os.path.abspath(a.launcher)
    env = dict(os.environ, GDL_UPSCALER_DIR=a.dir, SDL_VIDEODRIVER="offscreen")
    os.makedirs(a.dir, exist_ok=True)
    p = subprocess.run([a.launcher, "--cli", "texpack", "fetch"], env=env, capture_output=True, text=True)
    if p.returncode:
        print("upscaler_check: no upscaler (%s), skipped" % (p.stderr or p.stdout).strip()[-200:])
        return 3
    # fetch gets the release zip again when one of its models is gone, so
    # every model the launcher offers must be there now.
    gone = missing_models(a.dir)
    if gone:
        print("upscaler_check: after texpack fetch, %s has no %s" % (a.dir, ", ".join(gone)))
        return 1
    work = tempfile.mkdtemp(prefix="upscaler-check-")
    try:
        src = os.path.join(work, "in")
        os.makedirs(os.path.join(src, "rgb"))
        # A checkerboard with a gradient: edges and texture for the model.
        write_png(os.path.join(src, "rgb", "test.png"), SIZE, SIZE,
                  lambda x, y: (255 if (x // 5 + y // 5) % 2 else 40, x * 6, y * 6))
        for m in MODELS:
            out = os.path.join(work, "out-" + m)
            p = subprocess.run([a.launcher, "--cli", "texpack", "upscale", m, src, out], env=env,
                               capture_output=True, text=True)
            res = os.path.join(out, "rgb", "test.png")
            if p.returncode or not os.path.exists(res):
                print("upscaler_check: %s didn't run: %s" % (m, (p.stderr or p.stdout).strip()[-300:]))
                return 1
            size = png_size(res)
            if size != (SIZE * 4, SIZE * 4):
                print("upscaler_check: %s gave %s, not %dx%d" % (m, size, SIZE * 4, SIZE * 4))
                return 1
            if os.path.getsize(res) < 2000:
                print("upscaler_check: %s gave a blank picture (%d bytes)" % (m, os.path.getsize(res)))
                return 1
            print("upscaler_check: %s ok, %dx%d, %d bytes" % (m, size[0], size[1], os.path.getsize(res)))
    finally:
        shutil.rmtree(work, ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
