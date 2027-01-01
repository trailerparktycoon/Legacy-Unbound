#!/usr/bin/env python3
"""Builds the small LGPL FFmpeg the movie player decodes with (docs/movies.md).

The game's movies (MOVIES/*.wmv on the player's disc) are ASF files with
WMV1 video and WMA v2 audio, so the build keeps only those: the ASF
demuxer and the two decoders, with libavformat, libavcodec, libavutil and
libswresample. Nothing GPL or nonfree is enabled, so the libraries are
LGPL-2.1-or-later (THIRD_PARTY.md says what that asks of a release).

The source is the pinned release tarball from ffmpeg.org, checked against
its SHA-256 and unpacked under build/ffmpeg; no FFmpeg source or binary is
ever committed. A finished build is reused while its configure line is
unchanged (a stamp file holds it).

    python tools/scripts/build_ffmpeg.py --target pc64     # MSVC x64, DLLs
    python tools/scripts/build_ffmpeg.py --target switch   # devkitA64, static
    python tools/scripts/build_ffmpeg.py --target linux    # x86-64 Linux, shared (docs/linux.md)
    python tools/scripts/build_ffmpeg.py --target macos    # arm64 macOS 13+, dylibs (docs/macos.md)
    python tools/scripts/build_ffmpeg.py --target android --ndk <NDK>  # arm64 Android 7+, .so (docs/android.md)
    python tools/scripts/build_ffmpeg.py --target tool     # the ffmpeg program for the tests' clips

The tool target is only for movie_decode's clip (make_clip.py, through
GDL_TEST_FFMPEG) on a host without an ffmpeg program: the same release,
static, with the WMV1/WMA v2 encoders, the ASF muxer and lavfi's colour
and tone sources. It is never linked into or shipped with the game.

Both run FFmpeg's configure and make in devkitPro's MSYS shell on Windows
(it has make, sed and awk); pc64 runs it inside the Visual Studio x64
environment so configure finds cl and link. On a PC without devkitPro,
GDL_MSYS_BIN names the usr\\bin folder of an MSYS2 with make and
diffutils for pc64 instead. Prints the install folder; CMake takes it as
GDL_FFMPEG_DIR.
"""

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tarfile
import urllib.request

VERSION = "7.1.5"
URL = "https://ffmpeg.org/releases/ffmpeg-%s.tar.xz" % VERSION
SHA256 = "de668509caf9e35e3cd162473441fdb29538c6d96ed080292b3cf9e6fc5d558f"

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
WINDOWS = os.name == "nt"

# Everything off, then only what the movies need. No --enable-gpl,
# --enable-version3 or --enable-nonfree: configure then reports
# "License: LGPL version 2.1 or later", which build() checks.
COMMON = [
    "--disable-everything", "--disable-autodetect", "--disable-programs", "--disable-doc",
    "--disable-network", "--disable-avdevice", "--disable-avfilter", "--disable-swscale",
    "--disable-debug",
    "--enable-avcodec", "--enable-avformat", "--enable-avutil", "--enable-swresample",
    "--enable-demuxer=asf", "--enable-decoder=wmv1", "--enable-decoder=wmav2",
]


def log(text):
    print(text, flush=True)


def find_devkitpro():
    for d in (os.environ.get("DEVKITPRO"), r"C:\devkitPro" if WINDOWS else "/opt/devkitpro"):
        if d and os.path.isdir(os.path.join(d, "libnx")) and os.path.isdir(os.path.join(d, "devkitA64")):
            return d
    return None


def msys_path(p):
    p = os.path.abspath(p).replace("\\", "/")
    return "/" + p[0].lower() + p[2:] if re.match(r"^[A-Za-z]:", p) else p


def host_path(p):
    return msys_path(p) if WINDOWS else os.path.abspath(p)


def set_env(text):
    """What cmd's `set` printed, as a dict with every name in capitals, as
    os.environ has them. Windows names PATH "Path", and a shell started
    from PowerShell passes that on, but a dict's names must match exactly."""
    env = {}
    for line in text.splitlines():
        k, sep, v = line.partition("=")
        if sep:
            env[k.upper()] = v
    return env


def vs_env():
    """The environment of Visual Studio's x64 developer prompt."""
    vswhere = os.path.join(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"),
                           "Microsoft Visual Studio", "Installer", "vswhere.exe")
    if not os.path.isfile(vswhere):
        sys.exit("build_ffmpeg: no vswhere.exe (Visual Studio with the C++ tools is needed)")
    out = subprocess.run([vswhere, "-products", "*", "-format", "json", "-utf8",
                          "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64"],
                         stdout=subprocess.PIPE, text=True).stdout
    found = json.loads(out or "[]")
    # 2022 first, as ci.py builds with it.
    found.sort(key=lambda i: 0 if i["installationVersion"].startswith("17.") else 1)
    for inst in found:
        bat = os.path.join(inst["installationPath"], "VC", "Auxiliary", "Build", "vcvarsall.bat")
        if os.path.isfile(bat):
            p = subprocess.run('cmd /s /c ""%s" x64 >nul && set"' % bat, stdout=subprocess.PIPE,
                               text=True, shell=True)
            env = set_env(p.stdout)
            if "VCTOOLSINSTALLDIR" in env:
                return env
    sys.exit("build_ffmpeg: no Visual Studio x64 environment")


def fetch(dl):
    os.makedirs(dl, exist_ok=True)
    path = os.path.join(dl, os.path.basename(URL))
    if not os.path.isfile(path) or sha256(path) != SHA256:
        log("build_ffmpeg: downloading " + URL)
        tmp = path + ".part"
        with urllib.request.urlopen(URL) as r, open(tmp, "wb") as f:
            shutil.copyfileobj(r, f)
        os.replace(tmp, path)
    got = sha256(path)
    if got != SHA256:
        sys.exit("build_ffmpeg: %s has SHA-256 %s, not %s" % (path, got, SHA256))
    return path


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def unpack(tarball, top):
    src = os.path.join(top, "src", "ffmpeg-" + VERSION)
    if os.path.isfile(os.path.join(src, "configure")):
        return src
    shutil.rmtree(src, ignore_errors=True)
    os.makedirs(os.path.dirname(src), exist_ok=True)
    log("build_ffmpeg: unpacking " + os.path.basename(tarball))
    with tarfile.open(tarball, "r:xz") as t:
        if hasattr(tarfile, "data_filter"):
            t.extractall(os.path.dirname(src), filter="data")
        else:
            for m in t.getmembers():
                if m.name.startswith("/") or ".." in m.name.split("/"):
                    sys.exit("build_ffmpeg: unsafe path in the tarball: " + m.name)
            t.extractall(os.path.dirname(src))
    return src


# A neutral --prefix for the builds whose libraries are handed around:
# FFmpeg keeps its configure line in each library (avutil_configuration),
# and the package must not carry the builder's path (package_linux.py,
# package_macos.py). build() installs through DESTDIR into the usual folder.
NEUTRAL_PREFIX = {"linux": "/ffmpeg-linux", "macos": "/ffmpeg-macos", "android": "/ffmpeg-android"}
ANDROID_API = 24  # android/app/build.gradle's minSdk

# The tool target's own list, in place of COMMON's decoders-only one.
TOOL = [
    "--disable-everything", "--disable-autodetect", "--disable-doc", "--disable-network",
    "--enable-avdevice", "--disable-debug", "--disable-ffplay", "--disable-ffprobe",
    "--enable-ffmpeg", "--enable-avfilter", "--enable-swscale", "--enable-swresample",
    "--enable-protocol=file", "--enable-muxer=asf", "--enable-encoder=wmv1",
    "--enable-encoder=wmav2", "--enable-decoder=wrapped_avframe",
    "--enable-decoder=pcm_s16le", "--enable-indev=lavfi", "--enable-filter=color",
    "--enable-filter=sine", "--enable-filter=scale", "--enable-filter=format",
    "--enable-filter=aformat", "--enable-filter=aresample", "--enable-filter=null",
    "--enable-filter=anull", "--enable-static", "--disable-shared",
]


def target_args(target, prefix, ndk=None):
    if target == "android":
        # Shared, as on Linux, in the APK's lib/arm64-v8a beside libmain.so
        # (LGPL: a player can swap them). configure's android target names
        # them libavcodec.so and so on, unversioned, as Android loads them.
        # The NDK's clang for the oldest API the app runs on; 16 KB pages.
        if not ndk:
            sys.exit("build_ffmpeg: --target android needs --ndk")
        host = "darwin-x86_64" if sys.platform == "darwin" else "linux-x86_64"
        tc = os.path.join(ndk, "toolchains", "llvm", "prebuilt", host, "bin")
        return ["--prefix=" + NEUTRAL_PREFIX["android"], "--enable-cross-compile", "--arch=aarch64",
                "--target-os=android", "--cc=%s/aarch64-linux-android%d-clang" % (tc, ANDROID_API),
                "--cxx=%s/aarch64-linux-android%d-clang++" % (tc, ANDROID_API),
                "--nm=%s/llvm-nm" % tc, "--ar=%s/llvm-ar" % tc, "--ranlib=%s/llvm-ranlib" % tc,
                "--strip=%s/llvm-strip" % tc, "--host-cc=cc",
                "--enable-shared", "--disable-static", "--enable-pic",
                "--extra-ldflags=-Wl,-z,max-page-size=16384"]
    if target == "tool":
        return ["--prefix=" + host_path(prefix)]
    if target == "pc64":
        return ["--prefix=" + host_path(prefix), "--toolchain=msvc", "--arch=x86_64",
                "--target-os=win64", "--enable-shared", "--disable-static", "--disable-x86asm"]
    if target == "linux":
        # Shared, as on Windows, so a player can swap in their own build
        # (LGPL); gdl finds them next to itself (RPATH $ORIGIN/lib).
        return ["--prefix=" + NEUTRAL_PREFIX["linux"], "--arch=x86_64", "--target-os=linux",
                "--enable-shared", "--disable-static", "--enable-pic", "--disable-x86asm"]
    if target == "macos":
        # Dylibs, as on Linux, named @rpath/lib*.dylib so gdl finds them
        # next to itself (@executable_path/lib) or in the build tree.
        # Apple clang, arm64 with NEON, macOS 13 or newer.
        # A neutral prefix (NEUTRAL_PREFIX).
        mmin = "-mmacosx-version-min=13.0"
        return ["--prefix=" + NEUTRAL_PREFIX["macos"], "--arch=aarch64", "--target-os=darwin",
                "--cc=clang", "--enable-shared", "--disable-static", "--enable-pic",
                "--install-name-dir=@rpath",
                "--extra-cflags=-arch arm64 " + mmin, "--extra-ldflags=-arch arm64 " + mmin]
    dkp = find_devkitpro()
    if not dkp:
        sys.exit("build_ffmpeg: no devkitPro (DEVKITPRO) for the Switch build")
    d = host_path(dkp)
    # libnx's flags for the Switch's Cortex-A57, as its switch.specs builds
    # NROs; -mtp=soft, -fPIE and newlib from devkitA64.
    arch = "-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
    cflags = arch + " -ffunction-sections -fdata-sections -D__SWITCH__ -I%s/libnx/include" % d
    return ["--prefix=" + host_path(prefix), "--enable-cross-compile",
            "--cross-prefix=aarch64-none-elf-", "--arch=aarch64",
            # No host programs are built without hardcoded tables, but
            # configure wants a host C11 compiler: the cross one passes.
            "--host-cc=aarch64-none-elf-gcc",
            "--target-os=none", "--enable-static", "--disable-shared", "--enable-pic",
            "--disable-pthreads", "--disable-w32threads", "--disable-os2threads",
            "--disable-runtime-cpudetect",
            "--extra-cflags=" + cflags,
            # The same flags when linking configure's test programs, or GCC
            # picks newlib's non-PIE multilib and ld refuses the result.
            "--extra-ldflags=-specs=%s/libnx/switch.specs %s -L%s/libnx/lib" % (d, arch, d),
            "--extra-libs=-lnx -lm"]


def msys_bin():
    """The MSYS usr\\bin the build runs in: GDL_MSYS_BIN, else devkitPro's."""
    return os.environ.get("GDL_MSYS_BIN") or os.path.join(find_devkitpro() or r"C:\devkitPro", "msys2", "usr", "bin")


def shell_run(script, env, cwd):
    """script in a POSIX shell: MSYS bash on Windows."""
    if WINDOWS:
        bash = os.path.join(msys_bin(), "bash.exe")
        if not os.path.isfile(bash):
            sys.exit("build_ffmpeg: needs devkitPro's MSYS shell, or GDL_MSYS_BIN (%s) for make" % bash)
        cmd = [bash, "-c", script]
    else:
        cmd = ["sh", "-c", script]
    return subprocess.run(cmd, env=env, cwd=cwd)


def shell_first(env, msys, isfile=os.path.isfile, sep=os.pathsep):
    """PATH for the pc64 build: the MSYS shell's own tools first."""
    # Another MSYS's sed and awk on PATH (Git for Windows' usr/bin) get their
    # arguments converted between the two runtimes and lose backslashes, which
    # broke the dependency lines and emptied the DLLs' export lists. FFmpeg's
    # mslink wrapper finds MSVC's link.exe next to cl, so MSYS's link.exe in
    # front of it does no harm.
    return sep.join([msys] + [d for d in env["PATH"].split(sep) if not isfile(os.path.join(d, "sed.exe"))])


def build(target, top, jobs, ndk=None):
    prefix = os.path.join(top, target)
    work = os.path.join(top, target + "-build")
    stamp = os.path.join(prefix, "configure-line.txt")
    src = unpack(fetch(os.path.join(top, "dl")), top)
    args = (TOOL if target == "tool" else COMMON) + target_args(target, prefix, ndk)
    line = "ffmpeg-%s configure %s" % (VERSION, " ".join(args))
    try:
        with open(stamp, encoding="utf-8") as f:
            if f.read().strip() == line:
                log("build_ffmpeg: %s is up to date" % prefix)
                return prefix
    except OSError:
        pass
    shutil.rmtree(work, ignore_errors=True)
    shutil.rmtree(prefix, ignore_errors=True)
    os.makedirs(work)
    env = dict(os.environ)
    if WINDOWS:
        dkp = find_devkitpro() or r"C:\devkitPro"
        if target == "pc64":
            env = vs_env()
            env["PATH"] = shell_first(env, msys_bin())
        else:
            env["PATH"] = os.pathsep.join([os.path.join(dkp, "devkitA64", "bin"), msys_bin(), env["PATH"]])
            env["DEVKITPRO"] = host_path(dkp)
        env["MSYSTEM"] = "MSYS"
        env["CHERE_INVOKING"] = "1"
    elif target == "switch":
        env["PATH"] = os.path.join(find_devkitpro(), "devkitA64", "bin") + os.pathsep + env["PATH"]
    q = lambda a: "'" + a.replace("'", "'\\''") + "'"
    log("build_ffmpeg: " + line)
    p = shell_run("%s %s" % (q(host_path(os.path.join(src, "configure"))), " ".join(q(a) for a in args)),
                  env, work)
    if p.returncode == 0:
        if target in NEUTRAL_PREFIX:
            dest = os.path.join(top, target + "-destdir")
            shutil.rmtree(dest, ignore_errors=True)
            p = shell_run("make -j%d && make install DESTDIR=%s" % (jobs, q(host_path(dest))), env, work)
            if p.returncode == 0:
                shutil.move(dest + NEUTRAL_PREFIX[target], prefix)
                shutil.rmtree(dest, ignore_errors=True)
        else:
            p = shell_run("make -j%d && make install" % jobs, env, work)
    if p.returncode:
        sys.exit("build_ffmpeg: the %s build failed (see %s/ffbuild/config.log)" % (target, work))
    # The licence configure settled on, from the headers it installed.
    with open(os.path.join(work, "config.h"), encoding="utf-8", errors="replace") as f:
        cfg = f.read()
    m = re.search(r'#define FFMPEG_LICENSE "([^"]*)"', cfg)
    if not m or m.group(1) != "LGPL version 2.1 or later":
        sys.exit("build_ffmpeg: licence is %r, not LGPL version 2.1 or later" % (m.group(1) if m else None))
    if re.search(r"#define CONFIG_(GPL|NONFREE|VERSION3) 1", cfg):
        sys.exit("build_ffmpeg: a GPL, version3 or nonfree option is on")
    with open(stamp, "w", encoding="utf-8") as f:
        f.write(line + "\n")
    shutil.rmtree(work, ignore_errors=True)
    return prefix


def self_test():
    """The Visual Studio prompt's environment as cmd prints it, with PATH
    spelled as Git Bash and as PowerShell pass it on. No compiler needed."""
    vs, git, msys = r"C:\VS\bin\x64", r"C:\Git\usr\bin", r"C:\msys64\usr\bin"
    for name in ("PATH", "Path"):
        env = set_env("=C:=C:\\w\nVCToolsInstallDir=C:\\VS\\\nINCLUDE=a;b\n%s=%s;%s\nEQ=x=y\n" % (name, vs, git))
        assert [k for k in env if k.upper() == "PATH"] == ["PATH"], "%s: %s" % (name, sorted(env))
        assert env["VCTOOLSINSTALLDIR"] == "C:\\VS\\" and env["INCLUDE"] == "a;b" and env["EQ"] == "x=y", env
        got = shell_first(env, msys, isfile=lambda f: f.startswith(git), sep=";")
        assert got == msys + ";" + vs, "%s: %s" % (name, got)
    print("build_ffmpeg self-test: PASS")


def main():
    if sys.argv[1:] == ["--self-test"]:
        self_test()
        return
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--target", choices=("pc64", "switch", "linux", "macos", "android", "tool"), required=True)
    ap.add_argument("--ndk", help="android: the NDK's folder")
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "ffmpeg"),
                    help="the folder for the tarball, source and installs (default build/ffmpeg)")
    ap.add_argument("--jobs", type=int, default=4)
    a = ap.parse_args()
    out = a.out
    # devkitPro's MSYS cmake (the Switch build) passes /c/... paths.
    m = re.match(r"^/([A-Za-z])(/.*)?$", out) if WINDOWS else None
    if m:
        out = m.group(1).upper() + ":" + (m.group(2) or "/")
    print(build(a.target, os.path.abspath(out), a.jobs, a.ndk))


if __name__ == "__main__":
    main()
