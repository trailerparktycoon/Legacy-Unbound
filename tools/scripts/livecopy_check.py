#!/usr/bin/env python3
"""A live copy's image put into another run, with no network
(docs/livecopy.md, "Checks").

The same pads twice. The source run plays to the end with a state hash
every frame and writes its canonical image at frame F (GDL_CANON_DUMP).
The target run plays the same pads, its state spoiled on purpose at
F - 50 (GDL_CANON_SPOIL), and at F's end puts the source's image in the
way a live copy does (GDL_CANON_PUT, src/game/canon.c): its own image, its
digest, the source image's delta against it, the source image made from
that and its own, restored. From F + 1 to the end its state hashes must be
the source's, frame for frame. The log says how much a copy over the
network would have sent.

    python3 tools/scripts/livecopy_check.py --exe <gdl> --disc <disc> [--work DIR]

The two runs can be two builds (pc64 and Linux, #14's case): run the
source on one machine and the target on the other,

    livecopy_check.py source --exe <gdl> --disc <disc> --work DIR
    livecopy_check.py target --exe <gdl> --disc <disc> --work DIR2 --from DIR

where DIR2's machine can read DIR.

--queue is the case of a copy made while sounds wait to play: a level ends
only once the game's sound queue has drained, so a copy without the queue
leaves the level on another frame. The pads are ci.py's
rollback_queue_check's (S3, a sound queued at frame 3,704 that the level's
end waits for), and the target's queue is emptied just before the image
goes in, so the sounds it then holds are the image's. 
Prints PASS (with the copy's size) or
FAIL lines. Nothing is committed (the images are output of the player's
disc); a passing check deletes them.
"""
import argparse
import os
import re
import shutil
import sys

SCR = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(SCR))
sys.path.insert(0, SCR)
import gamecheck  # noqa: E402

PAD = "gamecheck_fight_pad.txt"
WAVE = "0x100"  # A1
AT = 900
FRAMES = 1500
SPOIL = 50
QUEUE_PAD = "rollback_s3_queue_pad.txt"
QUEUE_WAVE = "0xc02"  # S3
QUEUE_AT = 3704
QUEUE_FRAMES = 3850
queue = False  # --queue


def hashes(path):
    out = {}
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            for line in f:
                p = line.split()
                if len(p) > 1 and p[0].isdigit():
                    out[int(p[0])] = p[1]
    except OSError:
        pass
    return out


def has_table(exe):
    """gdl.canon beside the program or built into it (canon_embed.py)."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import canon_embed
    try:
        if canon_embed.table_of(exe) is not None:
            return True
    except (OSError, canon_embed.EmbedError):
        pass
    return os.path.isfile(os.path.join(os.path.dirname(os.path.abspath(exe)), "gdl.canon"))


def play(exe, disc, work, frames, extra):
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(os.path.join(work, "user"))
    env = dict(extra, GDL_START_WAVE=QUEUE_WAVE if queue else WAVE, GDL_STATEHASH=os.path.join(work, "statehash.txt"),
               GDL_STATEHASH_EVERY="1")
    if queue:
        env["GDL_NO_DAMAGE"] = "1"
    rc = gamecheck.run_here(exe, disc, work, QUEUE_PAD if queue else PAD, frames, env)
    if rc is None:
        return "the run hung (%s)" % os.path.join(work, "gdl.log")
    if len(hashes(os.path.join(work, "statehash.txt"))) < frames - 60:
        return "the run stopped early (exit %s; %s)" % (rc, os.path.join(work, "gdl.log"))
    return None


def waiting(work, what):
    """The number of sounds waiting that the log's line about what gives, or 0."""
    try:
        with open(os.path.join(work, "gdl.log"), encoding="utf-8", errors="replace") as f:
            m = re.search(r"gdl: canon: " + what, f.read())
    except OSError:
        m = None
    return int(m.group(1)) if m else 0


def source(exe, disc, work, at, frames):
    """The plain run, with its image at frame at."""
    why = play(exe, disc, work, frames, {"GDL_CANON_DUMP": "every:%d:%s" % (at, work)})
    if why:
        return why
    if not os.path.isfile(os.path.join(work, "canon-%06d.bin" % at)):
        return "no image at frame %d (%s)" % (at, os.path.join(work, "gdl.log"))
    if queue and not waiting(work, r"image at frame %d, (\d+) sounds waiting" % at):
        return "no sounds waiting at frame %d, so the case tests nothing (pick another --at)" % at
    return None


def target(exe, disc, work, src, at, frames, spoil):
    """The run that takes src's image at frame at: None, or what failed;
    and the log's put line."""
    extra = {"GDL_CANON_PUT": "%d:%s" % (at, os.path.join(src, "canon-%06d.bin" % at))}
    if queue:
        extra["GDL_CANON_SPOIL"] = "%d:queue" % at
    elif spoil:
        extra["GDL_CANON_SPOIL"] = str(at - spoil)
    why = play(exe, disc, work, frames, extra)
    if why:
        return why, ""
    try:
        with open(os.path.join(work, "gdl.log"), encoding="utf-8", errors="replace") as f:
            log = f.read()
    except OSError:
        log = ""
    m = re.search(r"gdl: canon: put at \d+: (.*)", log)
    put = m.group(1) if m else ""
    if not m or "FAILED" in put or "and checked" not in put:
        return "the image didn't go in (%s)" % (put or "no put line in " + os.path.join(work, "gdl.log")), put
    delta = re.search(r"gdl: canon: delta: (.*)", log)
    if delta:
        put += "\n    " + delta.group(1)
    if queue:
        n = waiting(work, r"(\d+) sounds waiting after the put")
        m = waiting(src, r"image at frame %d, (\d+) sounds waiting" % at)
        put += "; %d sounds waiting" % n
        if n != m:
            return "the image has %d sounds waiting, the target %d after the put" % (m, n), put
    a, b = hashes(os.path.join(src, "statehash.txt")), hashes(os.path.join(work, "statehash.txt"))
    if spoil and not queue and a.get(at) == b.get(at):
        return "the spoil at frame %d left frame %d's state as the source's" % (at - spoil, at), put
    for f in range(at + 1, frames + 1):
        if f not in a or f not in b:
            break
        if a[f] != b[f]:
            return "frame %d differs from the source's after the put" % f, put
    if max((f for f in a if f in b), default=0) < frames - 60:
        return "too few frames to compare", put
    return None, put


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("mode", nargs="?", choices=("both", "source", "target"), default="both")
    ap.add_argument("--exe", required=True)
    ap.add_argument("--disc", required=True)
    ap.add_argument("--work", default=os.path.join(ROOT, "build", "livecopy"))
    ap.add_argument("--from", dest="src", help="target: the source run's work folder")
    ap.add_argument("--queue", action="store_true", help="copy while sounds wait to play")
    ap.add_argument("--at", type=int, help="the copy's frame (default %d, --queue %d)" % (AT, QUEUE_AT))
    ap.add_argument("--frames", type=int, help="the runs' frames (default %d, --queue %d)" % (FRAMES, QUEUE_FRAMES))
    ap.add_argument("--spoil", type=int, default=SPOIL, help="frames before --at the target is spoiled (0: none)")
    ap.add_argument("--keep", action="store_true", help="keep the images of a passing check")
    a = ap.parse_args()
    global queue
    queue = a.queue
    a.at = a.at or (QUEUE_AT if queue else AT)
    a.frames = a.frames or (QUEUE_FRAMES if queue else FRAMES)
    exe, work = os.path.abspath(a.exe), os.path.abspath(a.work)
    if not has_table(exe):
        print("skipped: no gdl.canon beside or inside %s (a build without a symbol table makes no images)" % exe)
        return 0
    fails = []
    if a.mode == "source":
        why = source(exe, a.disc, work, a.at, a.frames)
        print("FAIL source: " + why if why else "source: image at frame %d in %s" % (a.at, work))
        return 1 if why else 0
    src = os.path.abspath(a.src) if a.mode == "target" else os.path.join(work, "source")
    if a.mode == "both":
        why = source(exe, a.disc, src, a.at, a.frames)
        if why:
            print("FAIL source: " + why)
            return 1
    if queue:
        runs = [("queue", 0)]
    else:
        runs = [("spoiled", a.spoil)] + ([("unspoiled", 0)] if a.spoil and a.mode == "both" else [])
    for name, spoil in runs:
        d = os.path.join(work, "target-" + name) if a.mode == "both" else os.path.join(work, name)
        why, put = target(exe, a.disc, d, src, a.at, a.frames, spoil)
        if why:
            fails.append("%s: %s" % (name, why))
        else:
            print("%s target: the source's state from frame %d to %d; %s" % (name, a.at + 1, a.frames, put))
    for f in fails:
        print("FAIL " + f)
    if not fails:
        print("PASS")
        if not a.keep:
            for d in ([src] if a.mode == "both" else []) + [os.path.join(work, "target-" + n) if a.mode == "both"
                                                           else os.path.join(work, n) for n, _ in runs]:
                for n in os.listdir(d) if os.path.isdir(d) else ():
                    if n.startswith("canon-") and n.endswith(".bin"):
                        os.remove(os.path.join(d, n))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
