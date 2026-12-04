#!/usr/bin/env python3
"""Reads a problem report bundle (.lur, docs/report.md) the way the report
service does, with Python's own gzip and json, as a second check on
src/report's packer (ctest report_bundle_py).

    python tools/scripts/check_lur.py sample.lur

Prints "check_lur: PASS" when the magic, the manifest, every file's name,
size and gzip member, and the text rules hold.
"""
import gzip
import json
import re
import struct
import sys

NAMES = {"report.txt", "gdl.log", "last-run.log", "previous-run.log", "gdl.ini", "netplay-stats.txt",
         "exit-state.txt", "missing.txt", "fatal.txt"}
PATTERNS = [re.compile(p) for p in (r"crash-[0-9]{8}-[0-9]{6}\.txt", r"crash-tick[0-9]{1,20}\.txt",
                                    r"desync-[0-9]{1,10}-(host|join)\.txt")]
PLATFORMS = {"windows", "linux", "steamdeck", "mac", "switch"}


def allowed(name):
    return name in NAMES or any(p.fullmatch(name) for p in PATTERNS)


def check(data):
    if data[:4] != b"LUR1":
        return "no LUR1 magic"
    (ml,) = struct.unpack("<I", data[4:8])
    if ml > 65536:
        return "manifest too long"
    man = json.loads(data[8:8 + ml].decode("utf-8"))
    if man.get("format") != 1:
        return "format is not 1"
    if man.get("platform") not in PLATFORMS:
        return "platform %r" % man.get("platform")
    if len(man.get("description", "")) > 2000:
        return "description too long"
    off, total = 8 + ml, 0
    for f in man["files"]:
        if not allowed(f["name"]):
            return "name %r not allowed" % f["name"]
        raw = gzip.decompress(data[off:off + f["gz"]])
        if len(raw) != f["size"]:
            return "%s: %d bytes, the manifest says %d" % (f["name"], len(raw), f["size"])
        text = raw.decode("utf-8")
        if re.search(r"[\x00-\x08\x0b\x0c\x0e-\x1f\x7f]", text):
            return "%s: control characters" % f["name"]
        off += f["gz"]
        total += len(raw)
    if off != len(data):
        return "%d bytes after the last file" % (len(data) - off)
    if total > 8 << 20 or len(data) > 2 << 20:
        return "too big"
    return None


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    with open(sys.argv[1], "rb") as f:
        why = check(f.read())
    print("check_lur: " + ("PASS" if why is None else "FAIL: " + why))
    return 0 if why is None else 1


if __name__ == "__main__":
    sys.exit(main())
