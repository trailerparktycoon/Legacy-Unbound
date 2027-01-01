#!/usr/bin/env python3
"""Make the Mac app (docs/macos.md) from a macOS build folder.

    python3 tools/scripts/package_macos.py --build build/mac [--out build/dist]
    python3 tools/scripts/package_macos.py --self-test

It writes <out>/Legacy Unbound.app, ad-hoc signed, and
<out>/legacy-unbound-macos-arm64.zip of it (ditto --norsrc, the updater's
asset, launcher/lc_update.h; no AppleDouble "._" entries, and a plain unzip
of it must still pass codesign --verify):

    Contents/Info.plist          bundle id, version, macOS 13.0 or newer, the
                                 games category, the local-network prompt's text
    Contents/MacOS/gdl-launcher  the app's executable
    Contents/MacOS/gdl           the game, which the launcher starts
    Contents/Frameworks/         FFmpeg's dylibs, under their install names
                                 (@rpath/libavcodec.61.dylib and so on)
    Contents/Resources/          app.icns (from launcher/app.ico), the licence
                                 texts (tools/release.py's list, SDL2's) and
                                 FFmpeg's source tarball for its LGPL,
                                 README-macos.txt, and gdl.canon, the live
                                 copy's symbol table (docs/livecopy.md),
                                 which the build wrote beside gdl

The executables are copied from the build, stripped of local symbols and
their debug map (which names the builder's object files), and get one
RPATH, @executable_path/../Frameworks. Every binary is signed ad hoc
(codesign --sign -), inside out, then the bundle; `codesign --verify
--deep --strict` must pass. Not notarized: a player opens it the first time
with right-click > Open (README-macos.txt).

Only the files named above are staged, as tools/release.py stages a
release: nothing from assets/ or orig/, no game file. The build must have
been configured with -DGDL_DATA_AT_RUNTIME=ON (docs/data-at-runtime.md),
and the executables must not hold the builder's home path.
"""

import argparse
import os
import plistlib
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import release  # noqa: E402

APP = "Legacy Unbound.app"          # launcher/lc_update.h's LC_MAC_APP
ZIP = "legacy-unbound-macos-arm64.zip"   # LC_MAC_ASSET
BUNDLE_ID = "io.github.trailerparktycoon.legacy-unbound"
EXECUTABLES = ("gdl-launcher", "gdl")
README = "README-macos.txt"
CANON = "gdl.canon"  # src/game/canon.c looks in ../Resources beside the game
RESOURCES = set(release.LICENCES) | {release.SDL_LICENCE, release.FFMPEG_SOURCE, README, "app.icns", CANON}
DYLIB_RE = re.compile(r"^lib[A-Za-z0-9_+-]+\.[0-9]+\.dylib$")
NEVER = [os.path.join(ROOT, "assets"), os.path.join(ROOT, "orig")]
SYSTEM = ("/usr/lib/", "/System/Library/")

README_TEXT = """Legacy Unbound for macOS (Apple Silicon, macOS 13 or newer)
==========================================================

This app holds no game files. You supply your own copy of the game.

Install
-------

1. Unzip legacy-unbound-macos-arm64.zip (double-click it).
2. Make a folder for the game, in Documents or Applications, say, and
   drag Legacy Unbound.app into it in the Finder. (Dragging it there
   matters: macOS runs an app it hasn't seen moved from a temporary
   copy, where it can't update itself.)
3. Once it is open (below), click Game files and choose your copy of the
   game:
     - your disc image (.iso), under any name and in any folder but inside
       the app, or
     - the folder of the files extracted from your disc (the one with
       default.xbe in it).

The first open
--------------

The app isn't notarized by Apple, so macOS stops it the first time:

1. Double-click Legacy Unbound.app. macOS says it was "Not Opened";
   click Done.
2. Open System Settings > Privacy & Security, scroll down to Security:
   it says "Legacy Unbound" was blocked. Click Open Anyway, then Open
   Anyway again and enter your password (or use Touch ID).

After that it opens normally, updates included. (On macOS 13 and 14,
right-click the app and choose Open, then Open, works too.)

Or, in Terminal, once, with the path to your folder:

    xattr -dr com.apple.quarantine "/path/to/your folder/Legacy Unbound.app"

Where things are
----------------

Settings, saves, HD textures and logs go in
~/Library/Application Support/gdl-port/gdl (in the Finder: Go > Go to
Folder).
macOS asks once whether the app may use the local network: allow it for
LAN games.

The licence texts for this port and the libraries it uses are in
Legacy Unbound.app/Contents/Resources; FFmpeg's unmodified source is there
too, for its LGPL.
"""


class PackageError(Exception):
    pass


def under(path, top):
    path, top = os.path.realpath(path), os.path.realpath(top)
    return path == top or path.startswith(top + os.sep)


def source_ok(path):
    if any(under(path, n) for n in NEVER):
        raise PackageError("refusing %s: it is under assets/ or orig/" % path)
    if path.lower().endswith(release.FORBIDDEN_EXT):
        raise PackageError("refusing %s: a game file type" % path)
    return path


def run(*cmd):
    p = subprocess.run(cmd, capture_output=True, text=True)
    if p.returncode != 0:
        raise PackageError("%s failed:\n%s%s" % (" ".join(cmd), p.stdout, p.stderr))
    return p.stdout + p.stderr


def cache(build):
    out = {}
    try:
        with open(os.path.join(build, "CMakeCache.txt"), encoding="utf-8", errors="replace") as f:
            for line in f:
                m = re.match(r"^([A-Za-z0-9_]+):[A-Z]+=(.*)$", line.rstrip("\n"))
                if m:
                    out[m.group(1)] = m.group(2)
    except OSError:
        raise PackageError("%s has no CMakeCache.txt: give a configured macOS build folder" % build)
    return out


def on(v):
    return (v or "").upper() in ("1", "ON", "YES", "TRUE", "Y")


def check_build(build):
    c = cache(build)
    if not on(c.get("GDL_GAME_C")):
        raise PackageError("%s isn't a macOS game build (-DGDL_GAME_C=ON on a Mac)" % build)
    if not on(c.get("GDL_DATA_AT_RUNTIME")):
        raise PackageError("%s was configured without -DGDL_DATA_AT_RUNTIME=ON: its gdl holds the "
                           "game's data tables and is never packaged" % build)
    for n in EXECUTABLES + (CANON,):
        if not os.path.isfile(os.path.join(build, n)):
            raise PackageError("%s/%s isn't built" % (build, n))
    return c


def bundle_version(c):
    v = (c.get("GDL_VERSION_CLEAN") or c.get("GDL_VERSION") or "dev").lstrip("vV")
    return v if re.match(r"^[0-9]+(\.[0-9]+){0,2}$", v) else "0.0.0"


def info_plist(version):
    return {
        "CFBundleName": "Legacy Unbound",
        "CFBundleDisplayName": "Legacy Unbound",
        "CFBundleIdentifier": BUNDLE_ID,
        "CFBundleExecutable": "gdl-launcher",
        "CFBundleIconFile": "app",
        "CFBundlePackageType": "APPL",
        "CFBundleInfoDictionaryVersion": "6.0",
        "CFBundleShortVersionString": version,
        "CFBundleVersion": version,
        "LSMinimumSystemVersion": "13.0",
        "LSApplicationCategoryType": "public.app-category.games",
        "NSHighResolutionCapable": True,
        "NSLocalNetworkUsageDescription":
            "Legacy Unbound finds and joins LAN games on your local network.",
        # Invite links (include/gdl_invite.h): macOS hands legacy-unbound://
        # links to the launcher, which opens the game into the room.
        "CFBundleURLTypes": [{
            "CFBundleURLName": BUNDLE_ID + ".invite",
            "CFBundleURLSchemes": ["legacy-unbound"],
        }],
    }


def make_icns(ico, out):
    """app.icns from the PNGs inside launcher/app.ico (16 to 256 pixels)."""
    with open(ico, "rb") as f:
        d = f.read()
    _, _, n = struct.unpack_from("<HHH", d, 0)
    pngs = {}
    for i in range(n):
        w, _, _, _, _, _, size, off = struct.unpack_from("<BBBBHHII", d, 6 + 16 * i)
        body = d[off:off + size]
        if body[:8] == b"\x89PNG\r\n\x1a\n":
            pngs[w or 256] = body
    names = {16: ["icon_16x16"], 32: ["icon_16x16@2x", "icon_32x32"], 64: ["icon_32x32@2x"],
             128: ["icon_128x128"], 256: ["icon_128x128@2x", "icon_256x256"]}
    with tempfile.TemporaryDirectory() as tmp:
        iconset = os.path.join(tmp, "app.iconset")
        os.makedirs(iconset)
        for size, leaves in names.items():
            if size not in pngs:
                raise PackageError("%s has no %dx%d PNG" % (ico, size, size))
            for leaf in leaves:
                with open(os.path.join(iconset, leaf + ".png"), "wb") as f:
                    f.write(pngs[size])
        run("iconutil", "-c", "icns", iconset, "-o", out)


def deps(binary):
    """The libraries a Mach-O file loads (otool -L), less its own id."""
    out = run("otool", "-L", binary).splitlines()[1:]
    names = [l.strip().split(" (")[0] for l in out if l.strip()]
    lid = run("otool", "-D", binary).splitlines()[1:]
    return [n for n in names if not lid or n != lid[0].strip()]


def rpaths(binary):
    out = run("otool", "-l", binary)
    return re.findall(r"cmd LC_RPATH\n\s+cmdsize \d+\n\s+path (.*?) \(offset", out)


def check_staging(app):
    """Everything in the bundle is on the list."""
    bad = []
    contents = os.path.join(app, "Contents")
    for dirpath, dirs, names in os.walk(app):
        rel = os.path.relpath(dirpath, app)
        for d in dirs:
            if os.path.join(rel, d) not in ("./Contents", "Contents/MacOS", "Contents/Frameworks",
                                            "Contents/Resources", "Contents/_CodeSignature"):
                bad.append(os.path.join(rel, d))
        for n in names:
            p = os.path.join(rel, n)
            if os.path.islink(os.path.join(dirpath, n)):
                bad.append(p + " (a link)")
            elif n.lower().endswith(release.FORBIDDEN_EXT):
                bad.append(p)
            elif rel == "Contents" and n not in ("Info.plist", "PkgInfo"):
                bad.append(p)
            elif rel == "Contents/MacOS" and n not in EXECUTABLES:
                bad.append(p)
            elif rel == "Contents/Frameworks" and not DYLIB_RE.match(n):
                bad.append(p)
            elif rel == "Contents/Resources" and n not in RESOURCES:
                bad.append(p)
            elif rel == "Contents/_CodeSignature" and n != "CodeResources":
                bad.append(p)
            elif rel not in ("Contents", "Contents/MacOS", "Contents/Frameworks", "Contents/Resources",
                             "Contents/_CodeSignature"):
                bad.append(p)
    if bad:
        raise PackageError("not on the Mac app's list, refusing: " + ", ".join(sorted(set(bad))))
    del contents


def package(build, out):
    build = os.path.abspath(build)
    c = check_build(build)
    out = os.path.abspath(out)
    app = os.path.join(out, APP)
    if os.path.isdir(app):
        shutil.rmtree(app)
    macos, fw, res = (os.path.join(app, "Contents", d) for d in ("MacOS", "Frameworks", "Resources"))
    for d in (macos, fw, res):
        os.makedirs(d)
    with open(os.path.join(app, "Contents", "Info.plist"), "wb") as f:
        plistlib.dump(info_plist(bundle_version(c)), f)
    with open(os.path.join(app, "Contents", "PkgInfo"), "w") as f:
        f.write("APPL????")

    # 1. The executables: one RPATH, no local symbols or debug map.
    for n in EXECUTABLES:
        dst = os.path.join(macos, n)
        shutil.copy2(source_ok(os.path.join(build, n)), dst)
        for rp in rpaths(dst):
            run("install_name_tool", "-delete_rpath", rp, dst)
        run("install_name_tool", "-add_rpath", "@executable_path/../Frameworks", dst)
        run("strip", "-S", "-x", dst)

    # 2. Every @rpath library they load, from FFmpeg's install, as a real
    #    file under its install name; nothing else outside the system.
    ff = os.path.join(c.get("GDL_FFMPEG_DIR") or os.path.join(ROOT, "build", "ffmpeg", "macos"), "lib")
    todo = [os.path.join(macos, n) for n in EXECUTABLES]
    while todo:
        b = todo.pop()
        for dep in deps(b):
            if dep.startswith(SYSTEM):
                continue
            if not dep.startswith("@rpath/"):
                raise PackageError("%s loads %s, which isn't a system library or @rpath" %
                                   (os.path.basename(b), dep))
            leaf = dep[len("@rpath/"):]
            dst = os.path.join(fw, leaf)
            if os.path.exists(dst):
                continue
            src = os.path.realpath(os.path.join(ff, leaf))
            if not os.path.isfile(src):
                raise PackageError("%s loads %s, not found in %s" % (os.path.basename(b), dep, ff))
            shutil.copyfile(source_ok(src), dst)
            os.chmod(dst, 0o755)
            run("strip", "-S", "-x", dst)
            todo.append(dst)

    # 3. Resources: the icon, the licences, FFmpeg's source, the readme,
    #    the symbol table (the game's addresses don't move when it is
    #    stripped and signed).
    shutil.copyfile(source_ok(os.path.join(build, CANON)), os.path.join(res, CANON))
    make_icns(os.path.join(ROOT, "launcher", "app.ico"), os.path.join(res, "app.icns"))
    for name, rel in release.LICENCES.items():
        shutil.copyfile(source_ok(os.path.join(ROOT, rel)), os.path.join(res, name))
    sdl_lic = os.path.join(build, "_deps", "sdl2-src", "LICENSE.txt")
    if os.path.isfile(sdl_lic):
        shutil.copyfile(source_ok(sdl_lic), os.path.join(res, release.SDL_LICENCE))
    if any(n.startswith("libav") for n in os.listdir(fw)):
        src = os.path.join(ROOT, "build", "ffmpeg", "dl", release.FFMPEG_SOURCE)
        if not os.path.isfile(src):
            raise PackageError("the build uses FFmpeg, but its source %s is missing: run "
                               "tools/scripts/build_ffmpeg.py --target macos" % src)
        shutil.copyfile(source_ok(src), os.path.join(res, release.FFMPEG_SOURCE))
    with open(os.path.join(res, README), "w", encoding="utf-8", newline="\n") as f:
        f.write(README_TEXT)
    check_staging(app)

    # No builder's home folder in what is handed around.
    home = os.path.expanduser("~").encode()
    for dirpath in (macos, fw):
        for n in os.listdir(dirpath):
            with open(os.path.join(dirpath, n), "rb") as f:
                if len(home) > 1 and home + b"/" in f.read():
                    raise PackageError("%s holds the builder's home path %s: configure the build "
                                       "again (CMakeLists.txt's -ffile-prefix-map)" % (n, home.decode()))

    # 4. Ad-hoc signatures, inside out, then the bundle; and the check.
    # No extended attributes first: they would only add AppleDouble files.
    run("xattr", "-cr", app)
    for n in sorted(os.listdir(fw)):
        run("codesign", "--force", "--sign", "-", "--timestamp=none", os.path.join(fw, n))
    run("codesign", "--force", "--sign", "-", "--timestamp=none", os.path.join(macos, "gdl"))
    run("codesign", "--force", "--sign", "-", "--timestamp=none", app)
    run("codesign", "--verify", "--deep", "--strict", app)

    # 5. The zip the updater takes (the bundle and its parent folder name).
    z = os.path.join(out, ZIP)
    if os.path.exists(z):
        os.remove(z)
    # --norsrc: no resource forks or attributes, so no "._" or __MACOSX/
    # entries, which a plain unzip would drop into the bundle and so break
    # its signature (that lives in _CodeSignature, not in an attribute).
    run("ditto", "-c", "-k", "--norsrc", "--keepParent", app, z)
    check_zip(z)
    return app, z


def check_zip(z):
    """The zip holds no AppleDouble entries, and a plain unzip of it, as a
    player's tool may do, gives an app whose signature still checks."""
    with zipfile.ZipFile(z) as f:
        bad = release.appledouble_entries(f.namelist())
    if bad:
        raise PackageError("%s holds AppleDouble entries: %s" % (z, ", ".join(bad[:5])))
    with tempfile.TemporaryDirectory() as tmp:
        run("/usr/bin/unzip", "-q", z, "-d", tmp)
        run("codesign", "--verify", "--deep", "--strict", os.path.join(tmp, APP))


def self_test():
    """The list refuses what it must, without a build."""
    with tempfile.TemporaryDirectory() as tmp:
        def make(files):
            app = os.path.join(tmp, "a%d" % len(os.listdir(tmp)), APP)
            for rel in files:
                p = os.path.join(app, rel)
                os.makedirs(os.path.dirname(p), exist_ok=True)
                open(p, "wb").close()
            return app

        good = make(["Contents/Info.plist", "Contents/MacOS/gdl", "Contents/MacOS/gdl-launcher",
                     "Contents/Frameworks/libavcodec.61.dylib", "Contents/Resources/LICENSE.txt",
                     "Contents/Resources/app.icns", "Contents/Resources/" + README,
                     "Contents/Resources/" + CANON])
        check_staging(good)
        for files in (["Contents/MacOS/default.xbe"], ["Contents/Resources/gdl.iso"],
                      ["Contents/MacOS/disc/default.xbe"], ["disc/x"], ["Contents/Resources/notes.txt"],
                      ["Contents/Frameworks/libx.so"], ["Contents/MacOS/other"]):
            try:
                check_staging(make(files))
            except PackageError:
                continue
            print("package_macos: self-test FAIL: %s was let through" % files)
            return 1
        for path in (os.path.join(ROOT, "assets", "disc", "default.xbe"), os.path.join(tmp, "game.iso")):
            try:
                source_ok(path)
            except PackageError:
                continue
            print("package_macos: self-test FAIL: %s accepted as a source" % path)
            return 1
        for name in (APP + "/Contents/MacOS/._gdl", "__MACOSX/" + APP + "/._Contents"):
            zp = os.path.join(tmp, "ad.zip")
            with zipfile.ZipFile(zp, "w") as f:
                f.writestr(APP + "/Contents/Info.plist", b"")
                f.writestr(name, b"")
            try:
                check_zip(zp)
            except PackageError:
                continue
            print("package_macos: self-test FAIL: a zip with %s was let through" % name)
            return 1
        plistlib.dumps(info_plist("1.2.0"))
    print("package_macos: self-test PASS")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--build", help="the macOS build folder")
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "dist"),
                    help="where the app and its zip go (build/dist: ignored by git)")
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args()
    if args.self_test:
        return self_test()
    if not args.build:
        ap.error("--build is required")
    if sys.platform != "darwin":
        print("package_macos: run it on a Mac", file=sys.stderr)
        return 2
    try:
        app, z = package(args.build, args.out)
    except PackageError as e:
        print("package_macos: %s" % e, file=sys.stderr)
        return 1
    for dirpath, _, names in sorted(os.walk(app)):
        for n in sorted(names):
            p = os.path.join(dirpath, n)
            print("  %-60s %10d" % (os.path.relpath(p, os.path.dirname(app)), os.path.getsize(p)))
    print("package_macos: %s (%.1f MB), signed ad hoc and verified" % (z, os.path.getsize(z) / 1e6))
    return 0


if __name__ == "__main__":
    sys.exit(main())
