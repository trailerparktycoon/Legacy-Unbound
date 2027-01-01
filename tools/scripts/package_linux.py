#!/usr/bin/env python3
"""Make the Linux folder build (docs/linux.md) from a Linux build folder.

    python3 tools/scripts/package_linux.py --build build/linux [--out build/dist] [--no-strip]
    python3 tools/scripts/package_linux.py --self-test

It writes <out>/legacy-unbound-linux-x86_64/ and a .tar.gz of it:

    gdl, gdl-launcher        RPATH $ORIGIN/lib (CMakeLists.txt, GDL_LINUX)
    lib/                     FFmpeg's shared libraries with their SONAME links,
                             and libSDL2 when the build linked a shared one
    licence texts            tools/release.py's list, SDL2's from the build,
                             and the FFmpeg source tarball for its LGPL
    README-linux.txt
The live copy's symbol table (gdl.canon, by hashes, from the build,
docs/livecopy.md) goes inside gdl, after its last byte
(tools/scripts/canon_embed.py), once `cmake --install --strip` has
written gdl: the 0.9.7 Linux updater installs a fixed list of files that
has no gdl.canon. Its build id must be gdl's.

The executables and FFmpeg's libraries come from `cmake --install`, which
writes RPATH $ORIGIN/lib in place of the build's own paths. Only the files
named above are staged, as tools/release.py stages a release: nothing from
assets/, no game file (.xbe, .iso, disc data), nothing else from the build.
The build must have been configured with -DGDL_DATA_AT_RUNTIME=ON, so the
game's data tables stay out of gdl (docs/data-at-runtime.md).

A build whose SDL2 was built from source without X11 or Wayland (a WSL
build without their development packages, docs/linux.md) only has SDL's
dummy and offscreen video: it runs headless but can't open a window, so
the script warns.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import release  # noqa: E402

NAME = "legacy-unbound-linux-x86_64"
EXECUTABLES = ("gdl", "gdl-launcher")
README = "README-linux.txt"
TOP = set(EXECUTABLES) | set(release.LICENCES) | {release.SDL_LICENCE, release.FFMPEG_SOURCE, README}
LIB_RE = re.compile(r"^lib[A-Za-z0-9_+-]+\.so(\.[0-9]+)*$")
# Never staged from here, whatever the file is called.
NEVER = [os.path.join(ROOT, "assets"), os.path.join(ROOT, "orig")]

README_TEXT = """Legacy Unbound for Linux (x86-64)
==================================

This folder holds no game files. You supply your own copy of the game:

  - your disc image (.iso), under any name and in any folder: choose it
    under Game files in the launcher, or when ./gdl asks for it, or
  - the files extracted from your disc, in a folder named disc next to gdl
    (disc/default.xbe and the rest).

Run ./gdl-launcher for the settings and Play, or ./gdl to start the game
directly. Settings, saves and logs go in the user folder the launcher shows.

Steam Deck: in Desktop Mode, unpack this folder somewhere in your home
folder. In Steam choose Games > Add
a Non-Steam Game to My Library, click Browse, set the file type to All
Files, pick gdl and add it. Then play it from your library in Game Mode:
it fills the screen, and Steam Input gives the Deck's buttons to the game
as an Xbox pad. New releases show on the game's start screen (Y to
update); your disc, saves and settings stay as they are.

The shared libraries in lib/ are found through the executables' RPATH
($ORIGIN/lib), so the folder works wherever it is unpacked. The licence
texts for this port and the libraries it uses are next to this file;
FFmpeg's unmodified source is included for its LGPL.
"""


class PackageError(Exception):
    pass


def under(path, top):
    path, top = os.path.realpath(path), os.path.realpath(top)
    return path == top or path.startswith(top + os.sep)


def source_ok(path):
    """A file copied in from outside the install: never from assets/ or orig/,
    never a game file."""
    if any(under(path, n) for n in NEVER):
        raise PackageError("refusing %s: it is under assets/ or orig/" % path)
    if path.lower().endswith(release.FORBIDDEN_EXT):
        raise PackageError("refusing %s: a game file type" % path)
    return path


def cache(build):
    out = {}
    try:
        with open(os.path.join(build, "CMakeCache.txt"), encoding="utf-8", errors="replace") as f:
            for line in f:
                m = re.match(r"^([A-Za-z0-9_]+):[A-Z]+=(.*)$", line.rstrip("\n"))
                if m:
                    out[m.group(1)] = m.group(2)
    except OSError:
        raise PackageError("%s has no CMakeCache.txt: give a configured Linux build folder" % build)
    return out


def on(v):
    return (v or "").upper() in ("1", "ON", "YES", "TRUE", "Y")


def check_build(build):
    c = cache(build)
    if not on(c.get("GDL_GAME_C")):
        raise PackageError("%s isn't a Linux game build (-DGDL_GAME_C=ON on Linux)" % build)
    if not on(c.get("GDL_DATA_AT_RUNTIME")):
        raise PackageError("%s was configured without -DGDL_DATA_AT_RUNTIME=ON: its gdl holds the "
                           "game's data tables and is never packaged" % build)
    for n in EXECUTABLES:
        if not os.path.isfile(os.path.join(build, n)):
            raise PackageError("%s/%s isn't built" % (build, n))
    return c


def sdl_video(build):
    """SDL's video drivers when the build made SDL itself: {"X11": bool,
    "WAYLAND": bool}, or None for an installed SDL."""
    for dirpath, _, names in os.walk(os.path.join(build, "_deps")):
        if "SDL_config.h" in names and "sdl2-build" in dirpath:
            with open(os.path.join(dirpath, "SDL_config.h"), encoding="utf-8", errors="replace") as f:
                text = f.read()
            return {k: re.search(r"^#define SDL_VIDEO_DRIVER_%s 1" % k, text, re.M) is not None
                    for k in ("X11", "WAYLAND")}
    return None


def needed_sdl(exe):
    """The shared libSDL2 an executable loads, as (real file, SONAME), or None."""
    p = subprocess.run(["ldd", exe], capture_output=True, text=True)
    for line in p.stdout.splitlines():
        m = re.match(r"^\s*(libSDL2[^\s]*\.so[^\s]*)\s+=>\s+(/\S+)", line)
        if m:
            return os.path.realpath(m.group(2)), m.group(1)
    return None


def check_staging(stage):
    """Everything staged is on the list: the top-level names, and lib/'s
    shared libraries (links among them only)."""
    bad = []
    for dirpath, dirs, names in os.walk(stage):
        rel = os.path.relpath(dirpath, stage)
        for d in dirs:
            if rel != "." or d != "lib" or os.path.islink(os.path.join(dirpath, d)):
                bad.append(os.path.join(rel, d))
        for n in names:
            p = os.path.join(dirpath, n)
            if n.lower().endswith(release.FORBIDDEN_EXT):
                bad.append(os.path.join(rel, n))
            elif rel == "." and n not in TOP:
                bad.append(n)
            elif rel == "lib":
                if not LIB_RE.match(n):
                    bad.append(os.path.join(rel, n))
                elif os.path.islink(p) and not under(p, os.path.join(stage, "lib")):
                    bad.append(os.path.join(rel, n) + " (links outside lib/)")
            elif rel not in (".", "lib"):
                bad.append(os.path.join(rel, n))
    if bad:
        raise PackageError("not on the Linux package's list, refusing: " + ", ".join(sorted(set(bad))))


def tar_filter(ti):
    # No builder's user or group names in the archive.
    ti.uid = ti.gid = 0
    ti.uname = ti.gname = ""
    return ti


def package(build, out, strip=True):
    build = os.path.abspath(build)
    check_build(build)
    warnings = []
    video = sdl_video(build)
    if video is not None and not (video["X11"] or video["WAYLAND"]):
        warnings.append("SDL2 was built without X11 or Wayland: this folder runs headless only and can't "
                        "open a window (a Steam Deck needs both; install libx11-dev, libxext-dev and "
                        "libwayland-dev, libxkbcommon-dev, libegl-dev, or libsdl2-dev, and configure again)")
    elif video is not None:
        for k in ("X11", "WAYLAND"):
            if not video[k]:
                warnings.append("SDL2 was built without %s video" % k)
    stage = os.path.join(os.path.abspath(out), NAME)
    if os.path.isdir(stage):
        shutil.rmtree(stage)
    os.makedirs(stage)
    cmd = ["cmake", "--install", build, "--prefix", stage]
    if strip:
        cmd.append("--strip")
    p = subprocess.run(cmd, capture_output=True, text=True)
    if p.returncode != 0:
        raise PackageError("cmake --install failed:\n" + p.stdout + p.stderr)
    # A shared SDL2 (an installed one) goes in lib/ with its SONAME.
    sdl = needed_sdl(os.path.join(stage, "gdl"))
    if sdl and not under(sdl[0], stage):
        real, soname = sdl
        os.makedirs(os.path.join(stage, "lib"), exist_ok=True)
        shutil.copy2(source_ok(real), os.path.join(stage, "lib", os.path.basename(real)))
        if soname != os.path.basename(real):
            os.symlink(os.path.basename(real), os.path.join(stage, "lib", soname))
    for name, rel in release.LICENCES.items():
        shutil.copyfile(source_ok(os.path.join(ROOT, rel)), os.path.join(stage, name))
    sdl_lic = os.path.join(build, "_deps", "sdl2-src", "LICENSE.txt")
    if os.path.isfile(sdl_lic):
        shutil.copyfile(source_ok(sdl_lic), os.path.join(stage, release.SDL_LICENCE))
    if os.path.isdir(os.path.join(stage, "lib")) and any(n.startswith("libav") for n in os.listdir(
            os.path.join(stage, "lib"))):
        src = os.path.join(ROOT, "build", "ffmpeg", "dl", release.FFMPEG_SOURCE)
        if not os.path.isfile(src):
            raise PackageError("the build uses FFmpeg, but its source %s is missing: run "
                               "tools/scripts/build_ffmpeg.py --target linux" % src)
        shutil.copyfile(source_ok(src), os.path.join(stage, release.FFMPEG_SOURCE))
    with open(os.path.join(stage, README), "w", encoding="utf-8", newline="\n") as f:
        f.write(README_TEXT)
    # The live copy's table: the build's, checked against the staged gdl
    # (strip keeps the build id note), then built into it (strip dropped
    # the one the build added).
    canon = os.path.join(build, release.CANON)
    if not os.path.isfile(canon):
        raise PackageError("%s has no %s: build gdl again (CMakeLists.txt, canon_syms.py)" % (build, release.CANON))
    with open(canon, "rb") as f:
        data = f.read()
    try:
        release.check_canon(data, canon, release.binid.elf_info(os.path.join(stage, "gdl"))["build_id"],
                            os.path.join(stage, "gdl"))
    except release.ReleaseError as e:
        raise PackageError(str(e))
    try:
        release.canon_embed.add(os.path.join(stage, "gdl"), canon)
    except (OSError, release.canon_embed.EmbedError) as e:
        raise PackageError("couldn't build %s into gdl: %s" % (release.CANON, e))
    check_staging(stage)
    # No builder's home folder in what is handed around (CMakeLists.txt maps
    # the build's paths away with -ffile-prefix-map; build_ffmpeg.py gives
    # FFmpeg a neutral prefix, which its libraries keep in their configure
    # line).
    home = os.path.expanduser("~").encode()
    if len(home) > 1:
        lib = os.path.join(stage, "lib")
        libs = [] if not os.path.isdir(lib) else sorted(
            os.path.join("lib", n) for n in os.listdir(lib)
            if ".so" in n and not os.path.islink(os.path.join(lib, n)))
        for n in list(EXECUTABLES) + libs:
            with open(os.path.join(stage, n), "rb") as f:
                if home + b"/" in f.read():
                    fix = ("build FFmpeg again (tools/scripts/build_ffmpeg.py --target linux, "
                           "its neutral prefix)" if n.startswith("lib") else
                           "configure the build again (CMakeLists.txt's -ffile-prefix-map)")
                    raise PackageError("%s holds the builder's home path %s: %s" % (n, home.decode(), fix))
    tgz = stage + ".tar.gz"
    with tarfile.open(tgz, "w:gz") as t:
        t.add(stage, arcname=NAME, filter=tar_filter)
    return stage, tgz, warnings


def self_test():
    """The list refuses what it must, without a build."""
    with tempfile.TemporaryDirectory() as tmp:
        def make(files, links=()):
            stage = os.path.join(tmp, "s%d" % len(os.listdir(tmp)))
            for rel in files:
                p = os.path.join(stage, rel)
                os.makedirs(os.path.dirname(p), exist_ok=True)
                open(p, "wb").close()
            for rel, target in links:
                os.symlink(target, os.path.join(stage, rel))
            return stage

        good = make(["gdl", "gdl-launcher", README, "LICENSE.txt", "lib/libavcodec.so.61.19.101"],
                    [("lib/libavcodec.so.61", "libavcodec.so.61.19.101")])
        check_staging(good)
        for files, links in ((["gdl", "default.xbe"], ()), (["gdl", "disc/default.xbe"], ()),
                             (["gdl", "gdl.iso"], ()), (["gdl", "lib/notes.txt"], ()),
                             (["gdl", "stray.log"], ()), (["gdl", "lib/x.bin"], ()),
                             (["gdl"], (("lib", "/usr/lib"),))):
            stage = make(files)
            for rel, target in links:
                os.symlink(target, os.path.join(stage, rel))
            try:
                check_staging(stage)
            except PackageError:
                continue
            print("package_linux: self-test FAIL: %s was let through" % (files + [r for r, _ in links]))
            return 1
        for path in (os.path.join(ROOT, "assets", "disc", "default.xbe"), os.path.join(tmp, "game.iso")):
            try:
                source_ok(path)
            except PackageError:
                continue
            print("package_linux: self-test FAIL: %s accepted as a source" % path)
            return 1
    print("package_linux: self-test PASS")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--build", help="the Linux build folder")
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "dist"),
                    help="where the folder and .tar.gz go (build/dist: ignored by git)")
    ap.add_argument("--no-strip", action="store_true", help="keep the debug information")
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args()
    if args.self_test:
        return self_test()
    if not args.build:
        ap.error("--build is required")
    if not sys.platform.startswith("linux"):
        print("package_linux: run it on Linux (or in WSL)", file=sys.stderr)
        return 2
    try:
        stage, tgz, warnings = package(args.build, args.out, strip=not args.no_strip)
    except PackageError as e:
        print("package_linux: %s" % e, file=sys.stderr)
        return 1
    for w in warnings:
        print("package_linux: warning: %s" % w, file=sys.stderr)
    for dirpath, _, names in sorted(os.walk(stage)):
        for n in sorted(names):
            p = os.path.join(dirpath, n)
            rel = os.path.relpath(p, stage)
            if os.path.islink(p):
                print("  %s -> %s" % (rel, os.readlink(p)))
            else:
                print("  %-40s %10d" % (rel, os.path.getsize(p)))
    print("package_linux: %s (%.1f MB)" % (tgz, os.path.getsize(tgz) / 1e6))
    return 0


if __name__ == "__main__":
    sys.exit(main())
