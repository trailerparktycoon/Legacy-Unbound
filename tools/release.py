#!/usr/bin/env python3
"""Stage a release's files for the updater (docs/updater.md), and only with
--publish upload them as a draft GitHub release.

    python tools/release.py --version 1.2.0 [--pc-dir build/pc64]
                            [--switch-dir build/ci-switch] [--out DIR]
                            [--no-pc | --no-switch] [--publish --repo OWNER/NAME]
    python tools/release.py --self-test

The builds must be fresh release builds configured with -DGDL_VERSION=<the
same version> (each CMakeCache.txt says so, and each binary carries the
version's mark) and -DGDL_DATA_AT_RUNTIME=ON, so no binary holds the game's
data tables (docs/data-at-runtime.md). Only the allow-listed files below are ever staged: the
PC's gdl-launcher.exe, gdl.exe (the 64-bit game build, GDL_GAME_C),
SDL2.dll and FFmpeg's DLLs when the build made them, the Switch's gdl.nro,
the licence texts, the FFmpeg source tarball when a build used FFmpeg
(THIRD_PARTY.md), and a SHA256SUMS of them. Anything else in the staging folder (game data,
texture packs, logs) stops it.

The default is a dry run: the files are staged in --out (default
build/release/<version>) and what would be uploaded is printed; nothing
leaves the PC. --publish is the only way anything is uploaded, as a draft
release through gh, which the owner then publishes by hand.
"""

import argparse
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_REPO = "trailerparktycoon/Legacy-Unbound"
CONFIGS = ("RelWithDebInfo", "Release", "MinSizeRel", "")

# Binaries carry GDL_VERSION=<version> (src/update/update_version.c).
BINARIES = {"gdl-launcher.exe": "pc", "gdl.exe": "pc", "gdl.nro": "switch"}
OPTIONAL = {"SDL2.dll": "pc"}
# FFmpeg's DLLs, next to a gdl.exe built with movies (docs/movies.md): all
# four or none.
FFMPEG_DLLS = ("avformat-61.dll", "avcodec-61.dll", "avutil-59.dll", "swresample-5.dll")
# The unmodified FFmpeg source those builds used, carried with the release
# for its LGPL (THIRD_PARTY.md); never installed.
FFMPEG_SOURCE = "ffmpeg-7.1.5.tar.xz"
# Licence texts: published name -> repo path (SDL2's comes from the build).
LICENCES = {"LICENSE.txt": "LICENSE",
            "NOTICE.md": "NOTICE.md",
            "Lato-OFL.txt": "launcher/fonts/Lato-OFL.txt",
            "NewRocker-OFL.txt": "launcher/fonts/NewRocker-OFL.txt",
            "LICENSE-bc7enc.txt": "src/texpack/third_party/LICENSE-bc7enc.txt",
            "THIRD_PARTY.md": "THIRD_PARTY.md",
            "FFmpeg-LGPL-2.1.txt": "src/platform/movie/LICENSE-LGPL-2.1.txt"}
SDL_LICENCE = "SDL2-LICENSE.txt"
ALLOWED = set(BINARIES) | set(OPTIONAL) | set(FFMPEG_DLLS) | set(LICENCES) | {SDL_LICENCE, FFMPEG_SOURCE, "SHA256SUMS"}
# Never shipped, whatever the name: game files and HD texture packs.
FORBIDDEN_EXT = (".xbe", ".iso", ".xiso", ".pdb", ".gtp", ".bin", ".img", ".dol", ".elf", ".rvz", ".zip")


class ReleaseError(Exception):
    pass


def version_ok(v):
    return re.fullmatch(r"\d+(\.\d+){0,3}", v) is not None


def cache_version(build):
    path = os.path.join(build, "CMakeCache.txt")
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            for line in f:
                if line.startswith("GDL_VERSION:"):
                    return re.sub(r"^[vV]", "", line.split("=", 1)[1].strip())
    except OSError:
        pass
    return None


def cache_on(build, name):
    """A BOOL in the build's CMakeCache.txt is set (ON, TRUE, 1, YES, Y)."""
    try:
        with open(os.path.join(build, "CMakeCache.txt"), encoding="utf-8", errors="replace") as f:
            for line in f:
                if line.startswith(name + ":"):
                    return line.split("=", 1)[1].strip().upper() in ("ON", "TRUE", "1", "YES", "Y")
    except OSError:
        pass
    return False


def find_in(build, name):
    for c in CONFIGS:
        p = os.path.join(build, c, name) if c else os.path.join(build, name)
        if os.path.isfile(p):
            return p
    return None


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def has_mark(path, version):
    mark = b"GDL_VERSION=" + version.encode() + b"\0"
    with open(path, "rb") as f:
        return mark in f.read()


def ffmpeg_built(build):
    """The build linked FFmpeg (src/platform/movie: GDL_FF_avcodec found)."""
    try:
        with open(os.path.join(build, "CMakeCache.txt"), encoding="utf-8", errors="replace") as f:
            return any(line.startswith("GDL_FF_avcodec:") and not line.rstrip().endswith("NOTFOUND")
                       for line in f)
    except OSError:
        return False


def collect(version, pc_dir, switch_dir):
    """published name -> source path, every check done."""
    files = {}
    for kind, build in (("pc", pc_dir), ("switch", switch_dir)):
        if not build:
            continue
        got = cache_version(build)
        if got is None:
            raise ReleaseError("%s has no CMakeCache.txt with GDL_VERSION" % build)
        if got != version:
            raise ReleaseError("%s was configured with GDL_VERSION=%s, not %s: reconfigure it with "
                               "-DGDL_VERSION=%s and rebuild" % (build, got, version, version))
        if not cache_on(build, "GDL_DATA_AT_RUNTIME"):
            raise ReleaseError("%s wasn't configured with GDL_DATA_AT_RUNTIME=ON, so its binaries hold the "
                               "game's data tables: reconfigure it with -DGDL_DATA_AT_RUNTIME=ON and rebuild "
                               "(docs/data-at-runtime.md)" % build)
        for name, k in BINARIES.items():
            if k != kind:
                continue
            p = find_in(build, name)
            if not p:
                raise ReleaseError("no %s in %s" % (name, build))
            if not has_mark(p, version):
                raise ReleaseError("%s isn't a %s build (no GDL_VERSION=%s in it): rebuild it" % (p, version, version))
            files[name] = p
        for name, k in OPTIONAL.items():
            p = find_in(build, name) if k == kind else None
            if p:
                files[name] = p
        if kind == "pc":
            sdl = os.path.join(build, "_deps", "sdl2-src", "LICENSE.txt")
            if os.path.isfile(sdl):
                files[SDL_LICENCE] = sdl
            dlls = {n: find_in(build, n) for n in FFMPEG_DLLS}
            if any(dlls.values()):
                if not all(dlls.values()):
                    raise ReleaseError("%s has only some of FFmpeg's DLLs (%s): rebuild it" % (
                        build, ", ".join(n for n, p in dlls.items() if p)))
                files.update(dlls)
        if ffmpeg_built(build):
            src = os.path.join(ROOT, "build", "ffmpeg", "dl", FFMPEG_SOURCE)
            if not os.path.isfile(src):
                raise ReleaseError("%s was built with FFmpeg, but its source %s is missing: run "
                                   "tools/scripts/build_ffmpeg.py" % (build, src))
            files[FFMPEG_SOURCE] = src
    if not files:
        raise ReleaseError("nothing to release: give --pc-dir and/or --switch-dir")
    for name, rel in LICENCES.items():
        p = os.path.join(ROOT, rel)
        if not os.path.isfile(p):
            raise ReleaseError("licence text %s is missing" % rel)
        files[name] = p
    return files


def check_staging(out):
    bad = []
    for dirpath, dirs, names in os.walk(out):
        for d in dirs:
            bad.append(os.path.relpath(os.path.join(dirpath, d), out) + os.sep)
        for n in names:
            rel = os.path.relpath(os.path.join(dirpath, n), out)
            if dirpath != out or n not in ALLOWED or n.lower().endswith(FORBIDDEN_EXT):
                bad.append(rel)
    if bad:
        raise ReleaseError("not on the release allow-list, refusing: " + ", ".join(sorted(bad)))


def stage(version, files, out):
    if os.path.isdir(out):
        check_staging(out)                      # stop before touching a folder with anything else in it
        for n in os.listdir(out):
            os.remove(os.path.join(out, n))
    os.makedirs(out, exist_ok=True)
    for name in sorted(files):
        if name not in ALLOWED or name.lower().endswith(FORBIDDEN_EXT):
            raise ReleaseError("%s is not on the release allow-list" % name)
        shutil.copyfile(files[name], os.path.join(out, name))
    sums = "".join("%s  %s\n" % (sha256(os.path.join(out, n)), n) for n in sorted(files))
    with open(os.path.join(out, "SHA256SUMS"), "w", encoding="ascii", newline="\n") as f:
        f.write(sums)
    check_staging(out)
    return sorted(files) + ["SHA256SUMS"]


def publish(version, out, names, repo):
    gh = shutil.which("gh")
    if not gh:
        raise ReleaseError("gh isn't installed")
    tag = "v" + version
    cmd = [gh, "release", "create", tag, "--repo", repo, "--draft", "--title", tag,
           "--notes", "Legacy Unbound %s. Bring your own disc." % tag]
    cmd += [os.path.join(out, n) for n in names]
    print("$ " + " ".join(cmd))
    if subprocess.run(cmd).returncode:
        raise ReleaseError("gh release create failed")


def run(args):
    version = re.sub(r"^[vV]", "", args.version or "")
    if not version_ok(version):
        raise ReleaseError("--version must be dotted integers (1.2.0), not %r" % args.version)
    pc = None if args.no_pc else os.path.abspath(args.pc_dir)
    nx = None if args.no_switch else os.path.abspath(args.switch_dir)
    out = os.path.abspath(args.out or os.path.join(ROOT, "build", "release", version))
    files = collect(version, pc, nx)
    names = stage(version, files, out)
    print("staged v%s in %s:" % (version, out))
    for n in names:
        p = os.path.join(out, n)
        print("  %-20s %10d  %s" % (n, os.path.getsize(p), sha256(p)[:16]))
    if not args.publish:
        print("dry run: would create draft release v%s on %s with the %d files above "
              "(--publish to upload)" % (version, args.repo, len(names)))
        return 0
    publish(version, out, names, args.repo)
    print("draft release v%s created on %s; publish it on GitHub when it has been tried" % (version, args.repo))
    return 0


def self_test():
    """Fake builds in a temporary folder: a good stage, then each refusal."""
    tmp = tempfile.mkdtemp(prefix="gdl-release-test-")
    try:
        def build(name, version, files, runtime="ON"):
            d = os.path.join(tmp, name)
            os.makedirs(os.path.join(d, "RelWithDebInfo"))
            with open(os.path.join(d, "CMakeCache.txt"), "w") as f:
                f.write("GDL_VERSION:STRING=%s\n" % version)
                if runtime is not None:
                    f.write("GDL_DATA_AT_RUNTIME:BOOL=%s\n" % runtime)
            for rel, data in files.items():
                with open(os.path.join(d, rel), "wb") as f:
                    f.write(data)
            return d

        mark = lambda v: b"MZ...GDL_VERSION=" + v.encode() + b"\0..."
        pc = build("pc", "v1.2.0", {"gdl-launcher.exe": mark("1.2.0"),
                                    os.path.join("RelWithDebInfo", "gdl.exe"): mark("1.2.0"),
                                    "default.xbe": b"game file, never shipped"})
        nx = build("nx", "1.2.0", {"gdl.nro": mark("1.2.0"), "hd-textures.gtp": b"pack, never shipped"})
        ns = argparse.Namespace(version="v1.2.0", pc_dir=pc, switch_dir=nx, out=os.path.join(tmp, "out"),
                                no_pc=False, no_switch=False, publish=False, repo=DEFAULT_REPO)
        assert run(ns) == 0
        got = sorted(os.listdir(ns.out))
        want = sorted(["gdl-launcher.exe", "gdl.exe", "gdl.nro", "SHA256SUMS"] + list(LICENCES))
        assert got == want, got
        with open(os.path.join(ns.out, "SHA256SUMS")) as f:
            lines = f.read().splitlines()
        assert len(lines) == len(want) - 1 and all(re.fullmatch(r"[0-9a-f]{64}  \S+", ln) for ln in lines)

        def refused(why, **kw):
            n = argparse.Namespace(**dict(vars(ns), **kw))
            try:
                run(n)
            except ReleaseError as e:
                print("refused as it should: %s" % e)
                return
            raise AssertionError("not refused: " + why)

        with open(os.path.join(ns.out, "hd-textures.gtp"), "wb") as f:
            f.write(b"x")
        refused("a texture pack in the staging folder")
        os.remove(os.path.join(ns.out, "hd-textures.gtp"))
        refused("a dev version", version="dev")
        refused("another version than the builds'", version="1.3.0")
        stale = build("stale", "1.2.0", {"gdl-launcher.exe": mark("1.1.0"),
                                         os.path.join("RelWithDebInfo", "gdl.exe"): mark("1.2.0")})
        refused("a binary from another version", pc_dir=stale)
        refused("a missing gdl.nro", switch_dir=pc)
        tables = {"gdl.nro": mark("1.2.0")}
        refused("a Switch build with the data tables compiled in",
                switch_dir=build("nx-off", "1.2.0", tables, "OFF"))
        refused("a build that never set GDL_DATA_AT_RUNTIME",
                switch_dir=build("nx-unset", "1.2.0", tables, None))
        refused("a PC build with the data tables compiled in",
                pc_dir=build("pc-off", "1.2.0", {"gdl-launcher.exe": mark("1.2.0"),
                                                 os.path.join("RelWithDebInfo", "gdl.exe"): mark("1.2.0")}, "OFF"))
        print("release.py self-test: PASS")
        return 0
    except AssertionError as e:
        print("release.py self-test: FAIL %s" % e)
        return 1
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--version")
    ap.add_argument("--pc-dir", default=os.path.join(ROOT, "build", "pc64"))
    ap.add_argument("--switch-dir", default=os.path.join(ROOT, "build", "ci-switch"))
    ap.add_argument("--out")
    ap.add_argument("--no-pc", action="store_true")
    ap.add_argument("--no-switch", action="store_true")
    ap.add_argument("--repo", default=DEFAULT_REPO)
    ap.add_argument("--publish", action="store_true",
                    help="upload as a draft GitHub release (the default is a dry run)")
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args()
    if args.self_test:
        return self_test()
    if not args.version:
        ap.error("--version is required")
    try:
        return run(args)
    except ReleaseError as e:
        print("release: " + str(e), file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
