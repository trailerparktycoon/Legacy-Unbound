#!/usr/bin/env python3
"""A desync report's session played again (docs/netplay.md, "A desync report").

Every console that sees a desync writes desync-<frame>-<host|join>.txt with
the session's inputs from frame 0 at its end (an INPUTS block: the netplay
log, gzip'd and base64'd, src/report/report_inputs.c). This takes the log
out and plays it on one build or more with GDL_NET_CATCHUP, a state hash a
frame, and says the first frame where the builds' games differ.

    desync_replay.py extract desync-4521-host.txt -o session.gdll
    desync_replay.py run session.gdll --exe <gdl> [--exe <gdl2>] [--android] --disc <disc>
                     [--work DIR] [--against statehash.txt] [--dump-at F]

extract checks the block's crc32 and sizes, that the log is well formed
and that its only event is the session's START (sim settings, difficulty,
multiplayer mode: nothing about the players), and prints its frames.

run plays the log to its last frame on each --exe (and on the attached
Android device or emulator with --android, tools/scripts/android.py), each
with GDL_STATEHASH_EVERY=1, and prints the first frame whose state hash
differs between them, or with --against, from a run's statehash.txt (a
console's own from the session). --dump-at F also writes every hashed
field at frames F-2 to F (GDL_STATEHASH_DUMP) on each, to diff. Prints
SAME or DIFFER at frame N; exit 0 when the runs agree.
"""
import argparse
import base64
import gzip
import os
import re
import shutil
import struct
import subprocess
import sys
import zlib

SCR = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(SCR))
BEGIN = "-----BEGIN INPUTS-----"
END = "-----END INPUTS-----"
HEAD = re.compile(r"^inputs: gdll (\d+) first (\d+) frames (\d+)-(\d+) raw (\d+) gzip (\d+) crc32 ([0-9a-f]{8})$")
PAD_BYTES = 18  # net_wire.h NETW_PAD_BYTES


class Bad(Exception):
    pass


def pad_bytes():
    """NETW_PAD_BYTES from the source, so a change there is followed."""
    try:
        with open(os.path.join(ROOT, "src", "platform", "xdk", "xapi", "net_wire.h"), encoding="utf-8") as f:
            m = re.search(r"#define\s+NETW_PAD_BYTES\s+(\d+)", f.read())
        return int(m.group(1)) if m else PAD_BYTES
    except OSError:
        return PAD_BYTES


def extract_text(text):
    """The GDLL bytes from a dump's text, checked."""
    lines = text.replace("\r\n", "\n").split("\n")
    for i, ln in enumerate(lines):
        if ln.startswith("inputs: none ("):
            raise Bad("the dump has no inputs: %s" % ln[len("inputs: "):])
        if ln.startswith("inputs: too long for the report"):
            raise Bad("the inputs were too long for the dump; the console kept them: %s" % ln)
        m = HEAD.match(ln)
        if not m:
            continue
        if i + 1 >= len(lines) or lines[i + 1] != BEGIN:
            raise Bad("no %s line after the inputs line" % BEGIN)
        try:
            j = lines.index(END, i + 2)
        except ValueError:
            raise Bad("no %s line (the dump was cut?)" % END)
        gz = base64.b64decode("".join(lines[i + 2:j]), validate=True)
        if len(gz) != int(m.group(6)):
            raise Bad("the block holds %d gzip bytes, the line says %s" % (len(gz), m.group(6)))
        raw = gzip.decompress(gz)
        if len(raw) != int(m.group(5)):
            raise Bad("%d bytes inflated, the line says %s" % (len(raw), m.group(5)))
        if "%08x" % (zlib.crc32(raw) & 0xFFFFFFFF) != m.group(7):
            raise Bad("crc32 %08x, the line says %s" % (zlib.crc32(raw) & 0xFFFFFFFF, m.group(7)))
        return raw, int(m.group(3)), int(m.group(4))
    raise Bad("no inputs line in the dump")


def parse(raw):
    """(first frame, frames, the START event's sim settings): every frame
    read; a log that holds anything but pads and START is refused."""
    if len(raw) < 12 or raw[:4] != b"GDLL" or raw[4] != 1:
        raise Bad("not a GDLL log")
    first = struct.unpack_from("<I", raw, 8)[0]
    b, at, frames, sim, pb = raw[12:], 0, 0, None, pad_bytes()
    while at < len(b):
        lead = b[at]
        at += 1
        if lead & 0xC0:
            raise Bad("frame %d: lead byte %02x" % (first + frames, lead))
        if lead & 0x10:
            changed = b[at] if at < len(b) else 0
            if not changed or changed > 0xF:
                raise Bad("frame %d: no pad changed in a frame that says one did" % (first + frames))
            at += 1 + pb * bin(changed).count("1")
        if lead & 0x20:
            if at + 3 > len(b):
                raise Bad("frame %d: an event cut short" % (first + frames))
            typ, ln = b[at], struct.unpack_from("<H", b, at + 1)[0]
            ev = b[at + 3:at + 3 + ln]
            at += 3 + ln
            if typ != 1 or frames != 0:
                raise Bad("frame %d: event type %d (only START, at frame 0, may be in a log)" % (first + frames, typ))
            if ln >= 3 and ev[0] + 3 == ln:
                sim = ev[1:1 + ev[0]].decode("latin-1")
        if at > len(b):
            raise Bad("frame %d cut short" % (first + frames))
        frames += 1
    return first, frames, sim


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


def settings(log, frames, dump_at):
    e = {"GDL_NET_CATCHUP": log, "GDL_FRAMES": str(frames), "GDL_STATEHASH_EVERY": "1", "GDL_HEADLESS": "1",
         "SDL_AUDIODRIVER": "dummy", "GDL_FIXED_CLOCK": "1", "GDL_MOVIES": "0", "GDL_WATCHDOG": "60"}
    if dump_at:
        e["GDL_STATEHASH_DUMP"] = "%d:%d" % (max(0, dump_at - 2), dump_at)
    return e


def run_here(exe, disc, log, frames, work, dump_at, timeout):
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(os.path.join(work, "user"))
    env = dict(os.environ, GDL_DISC_DIR=disc, GDL_USER_DIR=os.path.join(work, "user"),
               GDL_STATEHASH=os.path.join(work, "statehash.txt"), GDL_LOG=os.path.join(work, "gdl.log"),
               **settings(os.path.abspath(log), frames, dump_at))
    try:
        subprocess.run([exe], cwd=work, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                       timeout=timeout)
    except subprocess.TimeoutExpired:
        print("  %s: still running after %d s" % (exe, timeout))
    return hashes(os.path.join(work, "statehash.txt"))


def run_android(log, frames, work, dump_at):
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    name = "replay.gdll"
    shutil.copy(log, os.path.join(work, name))
    cmd = [sys.executable, os.path.join(SCR, "android.py"), "run", "--out", work, "--timeout", "1200",
           "--push", os.path.join(work, name), "--env", "GDL_NET_CATCHUP=$EXT/" + name,
           "--env", "GDL_STATEHASH=statehash.txt"]
    for k, v in settings("", frames, dump_at).items():
        if k != "GDL_NET_CATCHUP":
            cmd += ["--env", "%s=%s" % (k, v)]
    if dump_at:
        cmd += ["--fetch", "statehash.txt.dump"]
    subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
    return hashes(os.path.join(work, "statehash.txt"))


def first_difference(runs, upto):
    """The first frame from 0 to upto where the runs' hashes differ, and
    the last frame every run has a hash for."""
    have = min((max(h) if h else -1) for _, h in runs)
    for f in range(0, min(upto, have) + 1):
        vals = {h.get(f) for _, h in runs}
        if None in vals:
            continue
        if len(vals) > 1:
            return f, have
    return None, have


def cmd_extract(a):
    try:
        with open(a.dump, encoding="utf-8", errors="replace") as f:
            raw, lo, hi = extract_text(f.read())
        first, frames, sim = parse(raw)
    except (Bad, ValueError, OSError, EOFError, zlib.error) as e:
        print("FAIL %s: %s" % (a.dump, e))
        return 1
    if first != lo or first + frames - 1 != hi:
        print("FAIL %s: the log holds frames %d-%d, the line says %d-%d" % (a.dump, first, first + frames - 1, lo, hi))
        return 1
    if a.o:
        with open(a.o, "wb") as f:
            f.write(raw)
    print("inputs: frames %d-%d, %d bytes%s%s" % (first, first + frames - 1, len(raw),
                                                  ", sim settings %s" % sim if sim else "",
                                                  ", in %s" % a.o if a.o else ""))
    return 0


def cmd_run(a):
    try:
        with open(a.log, "rb") as f:
            first, frames, sim = parse(f.read())
    except (Bad, OSError) as e:
        print("FAIL %s: %s" % (a.log, e))
        return 1
    if first != 0:
        print("FAIL %s: a log from frame %d; a replay needs one from frame 0" % (a.log, first))
        return 1
    last = frames - 1
    work = os.path.abspath(a.work)
    runs = []
    for i, exe in enumerate(a.exe or []):
        h = run_here(os.path.abspath(exe), a.disc, a.log, last + 1, os.path.join(work, "run%d" % (i + 1)), a.dump_at,
                     a.timeout)
        runs.append((exe, h))
        print("%s: %d state hashes" % (exe, len(h)), flush=True)
    if a.android:
        h = run_android(os.path.abspath(a.log), last + 1, os.path.join(work, "android"), a.dump_at)
        runs.append(("android", h))
        print("android: %d state hashes" % len(h), flush=True)
    if a.against:
        runs.append((a.against, hashes(a.against)))
    if len(runs) < 2:
        print("FAIL nothing to compare: give two builds, or one and --against")
        return 1
    if any(not h for _, h in runs):
        print("FAIL a run left no state hashes: %s" % ", ".join(n for n, h in runs if not h))
        return 1
    upto = a.upto if a.upto is not None else last
    at, have = first_difference(runs, upto)
    if at is None:
        print("SAME: every run's state hash agrees to frame %d (the log's last %d)" % (min(have, upto), last))
        return 0
    print("DIFFER at frame %d: %s" % (at, ", ".join("%s %s" % (n, h.get(at)) for n, h in runs)))
    if not a.dump_at:
        print("  again with --dump-at %d writes every hashed field there, to diff" % at)
    return 1


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    e = sub.add_parser("extract", help="the GDLL log from a desync dump")
    e.add_argument("dump")
    e.add_argument("-o", help="write it here")
    r = sub.add_parser("run", help="play a log on one build or more and compare")
    r.add_argument("log")
    r.add_argument("--exe", action="append", help="a game build (may be given twice)")
    r.add_argument("--android", action="store_true", help="also on the attached device or emulator")
    r.add_argument("--disc", default=os.environ.get("GDL_DISC_DIR", os.path.join(ROOT, "assets", "disc")))
    r.add_argument("--work", default=os.path.join(ROOT, "scratch", "desync-replay"))
    r.add_argument("--against", help="a statehash.txt to compare with (a console's own)")
    r.add_argument("--upto", type=int, help="compare to this frame only (the split's)")
    r.add_argument("--dump-at", type=int, help="also write every hashed field at frames F-2 to F")
    r.add_argument("--timeout", type=int, default=1200)
    a = ap.parse_args()
    return cmd_extract(a) if a.cmd == "extract" else cmd_run(a)


if __name__ == "__main__":
    sys.exit(main())
