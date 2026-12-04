#!/usr/bin/env python3
"""Fetches a private problem report from the report service's VM and
unpacks it here, for the maintainer.

    python server/deploy/report_get.py LU-XXXXX-XXXXX [--out DIR]
    python server/deploy/report_get.py --list-recent [--days 7]
    python server/deploy/report_get.py --self-test

Over the same SSH path as the other scripts (vmenv.py: straight, or through
the Oracle Bastion), with sudo there, since the reports belong to the
gdl-report user. The bundle (server/report/bundle.go has the format) is
checked again here: the same file name allow list, gzip unpacked with the
same 8 MB cap, every file written inside DIR/CODE/ only. The default DIR is
scratch/reports/ in the repo (ignored by git). --list-recent prints code,
received time, platform, version and size only. Reports are private: don't
paste their contents into issues or PRs.
"""
import argparse
import base64
import datetime
import json
import os
import re
import struct
import subprocess
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
REPORTS = "/var/lib/gdl-report/reports"
MAX_BODY = 2 * 1024 * 1024
MAX_MANIFEST = 65536
MAX_UNPACKED = 8 * 1024 * 1024
MAX_FILES = 24
CODE_RE = re.compile(r"^LU-[0-9A-HJKMNP-TV-Z]{5}-[0-9A-HJKMNP-TV-Z]{5}$")
FIXED = {"report.txt", "gdl.log", "last-run.log", "previous-run.log", "gdl.ini", "netplay-stats.txt",
         "exit-state.txt", "missing.txt", "fatal.txt"}
NAME_RES = [re.compile(r"^crash-[0-9]{8}-[0-9]{6}\.txt\Z"), re.compile(r"^crash-tick[0-9]{1,20}\.txt\Z"),
            re.compile(r"^desync-[0-9]{1,10}-(host|join)\.txt\Z")]


def allowed(name):
    return isinstance(name, str) and (name in FIXED or any(r.match(name) for r in NAME_RES))


class Bad(Exception):
    pass


def gunzip(data, size, budget):
    """One gzip member, unpacked to at most min(size, budget) + 1 bytes."""
    d = zlib.decompressobj(16 + zlib.MAX_WBITS)
    cap = min(size, budget) + 1
    out = d.decompress(data, cap)
    if len(out) > size or len(out) > budget:
        raise Bad("a file unpacks to more than it says")
    if not d.eof:
        raise Bad("a file is damaged or cut short")
    if d.unused_data:
        raise Bad("a file has extra bytes after it")
    if len(out) != size:
        raise Bad("a file is not the size the header says")
    return out


def unpack(bundle):
    """(manifest, [(name, bytes)]) of a checked bundle."""
    if len(bundle) < 8 or bundle[:4] != b"LUR1" or len(bundle) > MAX_BODY:
        raise Bad("not a report bundle")
    (mlen,) = struct.unpack("<I", bundle[4:8])
    if mlen == 0 or mlen > MAX_MANIFEST or 8 + mlen > len(bundle):
        raise Bad("bad header length")
    try:
        man = json.loads(bundle[8:8 + mlen].decode("utf-8"))
    except (UnicodeDecodeError, ValueError):
        raise Bad("the header is not valid JSON")
    files = man.get("files") if isinstance(man, dict) else None
    if not isinstance(files, list) or not 1 <= len(files) <= MAX_FILES:
        raise Bad("bad file list")
    rest = bundle[8 + mlen:]
    names = set()
    for f in files:
        if not isinstance(f, dict) or not allowed(f.get("name")) or f["name"] in names:
            raise Bad("a file name is not allowed")
        names.add(f["name"])
        if not all(isinstance(f.get(k), int) and f[k] >= 0 for k in ("size", "gz")) or f["gz"] < 1:
            raise Bad("bad file sizes")
    if sum(f["gz"] for f in files) != len(rest):
        raise Bad("the file sizes don't add up")
    out, off, budget = [], 0, MAX_UNPACKED
    for f in files:
        data = gunzip(rest[off:off + f["gz"]], f["size"], budget)
        off += f["gz"]
        budget -= len(data)
        if b"\x00" in data:
            raise Bad("%s has NUL bytes" % f["name"])
        try:
            data.decode("utf-8")
        except UnicodeDecodeError:
            raise Bad("%s is not UTF-8" % f["name"])
        out.append((f["name"], data))
    return man, out


def write_out(code, bundle, out_dir):
    if not CODE_RE.match(code):
        raise Bad("not a report code")
    man, files = unpack(bundle)
    base = os.path.realpath(out_dir)
    dest = os.path.realpath(os.path.join(base, code))
    if os.path.dirname(dest) != base:
        raise Bad("bad output folder")
    os.makedirs(dest, exist_ok=True)
    for name, data in files:
        p = os.path.realpath(os.path.join(dest, name))
        if os.path.dirname(p) != dest:
            raise Bad("a file would land outside the folder")
        with open(p, "wb") as f:
            f.write(data)
    with open(os.path.join(dest, "manifest.json"), "w", encoding="utf-8") as f:
        json.dump(man, f, indent=1, ensure_ascii=False)
    with open(os.path.join(dest, "report.lur"), "wb") as f:
        f.write(bundle)
    return dest, man, files


def remote(vm, command, timeout=300):
    r = subprocess.run(vm.ssh(command), capture_output=True, text=True, timeout=timeout)
    if r.returncode != 0:
        sys.stderr.write(vm.redact(r.stderr))
        sys.exit("report_get: the command on the VM failed (exit %d)" % r.returncode)
    return r.stdout


def list_recent(vm, days):
    text = remote(vm, "sudo find %s -mindepth 2 -maxdepth 2 -name meta.json -exec cat {} +" % REPORTS)
    since = datetime.datetime.now(datetime.timezone.utc) - datetime.timedelta(days=days)
    rows = []
    for line in text.splitlines():
        try:
            m = json.loads(line)
            when = datetime.datetime.fromisoformat(m["received"].replace("Z", "+00:00"))
        except (ValueError, KeyError, TypeError, AttributeError):
            continue
        if when >= since and CODE_RE.match(str(m.get("code", ""))):
            rows.append((when, m))
    rows.sort(key=lambda r: r[0], reverse=True)
    for when, m in rows:
        print("%s  %s  %-9s  %-10s  %7.1f KB" % (m["code"], when.strftime("%Y-%m-%d %H:%M UTC"),
                                                 str(m.get("platform", ""))[:9], str(m.get("version", ""))[:10],
                                                 int(m.get("size", 0)) / 1024))
    print("report_get: %d report(s) in the last %d days" % (len(rows), days))


def fetch(vm, code, out_dir):
    if not CODE_RE.match(code):
        sys.exit("report_get: %r is not a report code (LU-XXXXX-XXXXX)" % code)
    text = remote(vm, "sudo base64 -w0 %s/%s/report.lur" % (REPORTS, code))
    bundle = base64.b64decode(text.strip(), validate=True)
    try:
        dest, man, files = write_out(code, bundle, out_dir)
    except Bad as e:
        sys.exit("report_get: the stored bundle doesn't check out: %s" % e)
    print("report_get: %s (%s, version %s) unpacked to %s" % (code, man.get("platform"), man.get("version"), dest))
    for name, data in files:
        print("  %-28s %8d bytes" % (name, len(data)))


def make_bundle(files, **extra):
    import gzip
    body, lst = b"", []
    for name, data in files:
        z = gzip.compress(data)
        lst.append({"name": name, "size": len(data), "gz": len(z)})
        body += z
    man = dict(format=1, version="1.2.3", platform="windows", os="t", gpu="t", description="d", files=lst)
    man.update(extra)
    m = json.dumps(man).encode()
    return b"LUR1" + struct.pack("<I", len(m)) + m + body


def self_test():
    import tempfile
    files = [("report.txt", b"hello\r\n"), ("crash-tick42.txt", "é\n".encode()), ("previous-run.log", b"")]
    with tempfile.TemporaryDirectory() as d:
        dest, man, got = write_out("LU-ABCDE-12345", make_bundle(files), d)
        assert got == files, got
        assert sorted(os.listdir(dest)) == sorted([n for n, _ in files] + ["manifest.json", "report.lur"])
        for bad in ([("../x.txt", b"x")], [("gdl.sav", b"x")], [("/etc/passwd", b"x")],
                    [("gdl.log", b"a"), ("gdl.log", b"b")], [("gdl.log", b"a\x00")], [("gdl.log", b"\xff")]):
            try:
                write_out("LU-ABCDE-12346", make_bundle(bad), d)
            except Bad:
                continue
            raise AssertionError("accepted %r" % (bad,))
        # A small bomb said to be small, and a bundle with a byte too many.
        import gzip
        z = gzip.compress(b"\0" * (16 << 20))
        m = json.dumps(dict(format=1, files=[{"name": "gdl.log", "size": 10, "gz": len(z)}])).encode()
        for b in (b"LUR1" + struct.pack("<I", len(m)) + m + z, make_bundle(files) + b"x"):
            try:
                unpack(b)
            except Bad:
                continue
            raise AssertionError("accepted a bad bundle")
        for code in ("../LU-ABCDE-12345", "LU-ABCDE-1234I", "x"):
            try:
                write_out(code, make_bundle(files), d)
            except Bad:
                continue
            raise AssertionError("accepted code %r" % code)
        assert sorted(os.listdir(d)) == ["LU-ABCDE-12345"], os.listdir(d)
    print("report_get: self-test passed")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("code", nargs="?", help="the report's code, LU-XXXXX-XXXXX")
    ap.add_argument("--out", default=os.path.join(REPO, "scratch", "reports"), help="where to unpack it")
    ap.add_argument("--list-recent", action="store_true", help="list the reports received lately")
    ap.add_argument("--days", type=int, default=7, help="with --list-recent: how far back")
    ap.add_argument("--self-test", action="store_true", help="check the unpacker, no network")
    sys.path.insert(0, HERE)
    import vmenv
    vmenv.add_args(ap)
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    if not a.list_recent and not a.code:
        ap.error("give a code, or --list-recent")
    vm = vmenv.VM(a)
    if a.list_recent:
        list_recent(vm, a.days)
    else:
        fetch(vm, a.code.strip().upper(), a.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
