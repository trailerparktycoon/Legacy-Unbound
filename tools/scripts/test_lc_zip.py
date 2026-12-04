#!/usr/bin/env python3
"""The PC launcher's reader for the release's Windows zip (launcher/lc_zip.c),
on zips made here (docs/updater.md):

    python tools/scripts/test_lc_zip.py --exe build/.../test_lc_zip --work DIR

  - tools/release.py's own zip unpacks, every file byte for byte;
  - refused, with nothing written outside DIR's out folder: an entry that
    climbs out ("../"), a file off the allow-list, a second top folder, a
    file in a subfolder, a backslash path, a deflated entry, a bad CRC, the
    same file twice, an encrypted entry, a link, a truncated zip, not a zip.

Prints PASS or the failures, and exits 0 or 1.
"""

import argparse
import os
import shutil
import struct
import subprocess
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import release  # noqa: E402

TOP = release.WIN_TOP
ALLOWED = ["gdl-launcher.exe", "gdl.exe", "LICENSE.txt"]
NOWINDOW = {"creationflags": 0x08000000} if os.name == "nt" else {}
failed = []


def check(cond, what):
    print(("ok      " if cond else "FAIL    ") + what, flush=True)
    if not cond:
        failed.append(what)


def stored(path, entries, method=zipfile.ZIP_STORED):
    """entries: [(name, data)] or [(ZipInfo, data)]."""
    with zipfile.ZipFile(path, "w", method) as z:
        z.writestr(zipfile.ZipInfo(TOP + "/", release.ZIP_TIME), b"")
        for name, data in entries:
            info = name if isinstance(name, zipfile.ZipInfo) else zipfile.ZipInfo(name, release.ZIP_TIME)
            info.compress_type = method
            z.writestr(info, data)
    return path


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--exe", required=True)
    ap.add_argument("--work", required=True)
    args = ap.parse_args()
    work = os.path.abspath(args.work)
    args.exe = os.path.abspath(args.exe)
    exe = os.path.normcase(args.exe)
    w = os.path.normcase(work)
    if exe == w or exe.startswith(w.rstrip(os.sep) + os.sep):
        print("test_lc_zip: FAIL --work %s holds --exe %s; it is emptied first" % (args.work, args.exe))
        return 1
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    good = {"gdl-launcher.exe": b"MZ launcher\x00\x01" * 1000, "gdl.exe": b"MZ game\xff" * 3000,
            "LICENSE.txt": b"MIT\n"}
    case = [0]

    def unpack(zpath, allowed=ALLOWED):
        case[0] += 1
        out = os.path.join(work, "out%d" % case[0])
        os.makedirs(out)
        p = subprocess.run([args.exe, zpath, TOP, out] + allowed, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, text=True, timeout=60, **NOWINDOW)
        print("  " + p.stdout.strip(), flush=True)
        return p.returncode, p.stdout, out

    def refused(name, zpath, why=""):
        before = sorted(os.listdir(work))
        rc, outp, out = unpack(zpath)
        after = sorted(n for n in os.listdir(work) if not n.startswith("out"))
        check(rc == 1 and outp.startswith("refused:") and why in outp and
              after == sorted(n for n in before if not n.startswith("out")), "refused: " + name)

    # release.py's own zip, as the release carries it.
    src = os.path.join(work, "src")
    os.makedirs(src)
    for n, data in good.items():
        with open(os.path.join(src, n), "wb") as f:
            f.write(data)
    rel = os.path.join(work, "release.zip")
    release.write_zip(rel, TOP, {n: os.path.join(src, n) for n in good}, deflate=False)
    rc, outp, out = unpack(rel)
    check(rc == 0 and sorted(os.listdir(out)) == sorted(good), "release.py's zip unpacks: " + outp.strip())
    check(all(open(os.path.join(out, n), "rb").read() == d for n, d in good.items()),
          "every file byte for byte")
    rc, outp, out = unpack(stored(os.path.join(work, "part.zip"), [(TOP + "/gdl.exe", b"game")]))
    check(rc == 0 and outp.split() == ["unpacked:", "gdl.exe"], "a zip with only some of the files unpacks")

    z = lambda n: os.path.join(work, n)
    refused("an entry that climbs out", stored(z("up.zip"), [(TOP + "/../evil.exe", b"x")]), "isn't a file")
    refused("an entry from the top", stored(z("abs.zip"), [("/evil.exe", b"x")]), "isn't a file")
    refused("a file off the allow-list", stored(z("extra.zip"), [(TOP + "/gdl.exe", b"g"),
                                                                 (TOP + "/evil.dll", b"x")]), "evil.dll")
    refused("a second top folder", stored(z("other.zip"), [("Other/gdl.exe", b"x")]), "Other/gdl.exe")
    refused("a file in a subfolder", stored(z("sub.zip"), [(TOP + "/sub/gdl.exe", b"x")]), "isn't a file")
    # zipfile turns "\" into "/" on Windows, so the backslash goes in by hand.
    p = stored(z("bs.zip"), [(TOP + "|gdl.exe", b"x")])
    with open(p, "rb") as f:
        d = f.read().replace(b"|gdl.exe", b"\\gdl.exe")
    with open(p, "wb") as f:
        f.write(d)
    refused("a backslash path", p, "Unbound\\gdl.exe")
    refused("a deflated entry", stored(z("defl.zip"), [(TOP + "/gdl.exe", b"g" * 5000)],
                                       method=zipfile.ZIP_DEFLATED), "compressed")
    p = stored(z("crc.zip"), [(TOP + "/gdl.exe", b"the game's bytes")])
    with open(p, "r+b") as f:
        d = f.read()
        i = d.index(b"the game's bytes")
        f.seek(i)
        f.write(b"THE")
    refused("a bad CRC", p, "CRC")
    with zipfile.ZipFile(z("dup.zip"), "w") as zz:
        import warnings
        warnings.simplefilter("ignore")
        zz.writestr(TOP + "/gdl.exe", b"one")
        zz.writestr(TOP + "/gdl.exe", b"two")
    refused("the same file twice", z("dup.zip"), "twice")
    p = stored(z("enc.zip"), [(TOP + "/gdl.exe", b"x")])
    with open(p, "r+b") as f:
        d = bytearray(f.read())
        cd = d.rindex(b"PK\x01\x02")
        struct.pack_into("<H", d, cd + 8, 1)
        f.seek(0)
        f.write(d)
    refused("an encrypted entry", p, "encrypted")
    link = zipfile.ZipInfo(TOP + "/gdl.exe", release.ZIP_TIME)
    link.create_system = 3
    link.external_attr = 0o120777 << 16
    refused("a link", stored(z("link.zip"), [(link, b"../../evil")]), "link")
    with open(rel, "rb") as f:
        d = f.read()
    with open(z("short.zip"), "wb") as f:
        f.write(d[:len(d) // 2])
    refused("a truncated zip", z("short.zip"), "isn't a zip")
    with open(z("text.zip"), "wb") as f:
        f.write(b"not a zip at all, just text\n" * 10)
    refused("not a zip", z("text.zip"), "isn't a zip")
    check(not os.path.exists(os.path.join(work, "evil.exe")) and
          not os.path.exists(os.path.join(os.path.dirname(work), "evil.exe")), "nothing written outside the folder")

    shutil.rmtree(work, ignore_errors=True)
    print("test_lc_zip: " + ("PASS" if not failed else "FAIL (%d)" % len(failed)))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
