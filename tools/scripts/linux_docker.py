#!/usr/bin/env python3
"""The x86-64 Linux game and its tarball, built in a container on any machine
with Docker (docs/linux.md, "Built in Docker"): the Mac under colima, with
Rosetta running the amd64 image.

    python3 tools/scripts/linux_docker.py build [--version 0.9.8] [-- -DNAME=VALUE ...]
    python3 tools/scripts/linux_docker.py fighthash [--against FILE]
    python3 tools/scripts/linux_docker.py check [--fight-hash HEX] [--screen-tour HEX]
    python3 tools/scripts/linux_docker.py shell -- COMMAND...
    python3 tools/scripts/linux_docker.py clean      # drop this checkout's volume

build makes the image once (Ubuntu 24.04, amd64: the compilers, CMake,
Ninja, git, Mesa's software GL and a capstone venv; tagged by a hash of its recipe, so a change
here makes a new one), then in it runs the WSL recipe of docs/linux.md "A
build for playing" as it is: linux_sysroot.py fetches the X11, Wayland,
PipeWire, PulseAudio, ALSA and libcurl headers and configures with FFmpeg
(build_ffmpeg.py, from CMake), SDL built static with those loaded at run
time; then the build (gdl_gen on its own first) and package_linux.py. The
container's home, with the sysroot and the build
(~/gdl-linux/build-deck), is a Docker volume of this checkout's own (a Linux filesystem: dpkg and the build can't work on the
Mac's, which is case-insensitive and keeps its own permissions); the
tarball is copied out to build/linux-docker/dist/, and what release.py's
--linux-dir reads (CMakeCache.txt, the unstripped gdl and gdl-launcher) to
build/linux-docker/linux-dir/. clean drops the volume when the thread
ends.

check runs CI's game checks on that build in the container, with the
player's disc: the same fight (fighthash.py) and the screen tour
(screentour.py), whose digests must equal the ones the PC and the Mac post
in their CI statuses for the same commit (pass them to compare), then
ci.py's livecopy_check and regroup_check.

fighthash runs tools/scripts/fighthash.py in the container on that build
with the player's disc (found as ci.py finds it, mounted read-only), so
its "fight-hash" line can be compared with the other machines' (their CI
statuses carry theirs). shell runs any command there, in the checkout.

The checkout and its git folder are mounted at their own paths (so the
build id netplay compares is the same as a native build's); everything
runs as the calling user, so no root-owned file is left behind. Each run
holds the machine's heavy-job lock (tools/heavy_lock.py).
"""

import argparse
import hashlib
import os
import shutil
import subprocess
import sys

SCR = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(SCR))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import heavy_lock  # noqa: E402

WORK = os.path.join(ROOT, "build", "linux-docker")
HOME = "/build-home"    # the container's home, a Docker volume (a name no binary holds by chance:
                        # package_linux.py refuses one that holds the builder's home)
BUILD = HOME + "/gdl-linux/build-deck"
VOLUME = "gdl-linux-" + hashlib.sha256(ROOT.encode()).hexdigest()[:10]
PLATFORM = "linux/amd64"
# Kept with its apt lists: linux_sysroot.py's `apt-get download` reads them.
# Mesa's EGL and software GL (llvmpipe): SDL's offscreen driver draws the
# screen tour's pictures with them, as on a desktop with no window.
RECIPE = """FROM ubuntu:24.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \\
    build-essential cmake ninja-build make pkg-config python3 python3-venv git ca-certificates \\
    xz-utils dpkg-dev binutils file libgl1 libglx0 libegl1 libegl-mesa0 libgl1-mesa-dri libgles2 \\
 && python3 -m venv /opt/venv && /opt/venv/bin/pip install --no-cache-dir capstone
ENV GDL_LINUX_VENV=/opt/venv
"""
IMAGE = "gdl-linux-build:" + hashlib.sha256(RECIPE.encode()).hexdigest()[:12]


def say(msg):
    print("linux_docker: " + msg, flush=True)


def docker():
    d = shutil.which("docker")
    if not d or subprocess.run([d, "info"], capture_output=True).returncode:
        sys.exit("linux_docker: needs Docker running (on the Mac: brew install colima docker; colima start)")
    return d


def image(d):
    if subprocess.run([d, "image", "inspect", IMAGE], capture_output=True).returncode == 0:
        return
    say("making the image %s (once)" % IMAGE)
    if subprocess.run([d, "build", "--platform", PLATFORM, "-t", IMAGE, "-"], input=RECIPE.encode()).returncode:
        sys.exit("linux_docker: docker build failed")


def git_dir():
    p = subprocess.run(["git", "rev-parse", "--path-format=absolute", "--git-common-dir"], cwd=ROOT,
                       capture_output=True, text=True)
    return p.stdout.strip() if p.returncode == 0 and p.stdout.strip() else None


def find_disc():
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    import ci  # noqa: E402  the same search as CI
    return ci.find_disc()


def container(d, command, disc=None):
    """Run command (a shell line) in the image, as this user, in the checkout."""
    os.makedirs(WORK, exist_ok=True)
    user = "%d:%d" % (os.getuid(), os.getgid())
    # A new volume belongs to root; hand it to this user once.
    subprocess.run([d, "run", "--rm", "--platform", PLATFORM, "-v", "%s:%s" % (VOLUME, HOME), IMAGE,
                    "chown", user, HOME], check=True)
    cmd = [d, "run", "--rm", "--platform", PLATFORM, "--user", user, "-v", "%s:%s" % (VOLUME, HOME),
           "-e", "HOME=" + HOME, "-e", "GDL_HEADLESS=1", "-e", "SDL_AUDIODRIVER=dummy", "-w", ROOT]
    for m in sorted({ROOT, WORK, git_dir() or ROOT}):
        cmd += ["-v", "%s:%s" % (m, m)]
    if disc:
        cmd += ["-v", "%s:%s:ro" % (disc, disc)]
    return subprocess.run(cmd + [IMAGE, "bash", "-c", command]).returncode


def q(args):
    return " ".join("'" + a.replace("'", "'\\''") + "'" for a in args)


def inside_check(exe, disc, work, want):
    """In the container: the checks `check` runs. Returns the failures."""
    import re
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    import ci  # noqa: E402
    py, scr = sys.executable, os.path.join(ROOT, "tools", "scripts")
    fails, got = [], {}
    for name, cmd in (("fight-hash", [py, os.path.join(scr, "fighthash.py"), "--exe", exe, "--disc", disc,
                                      "--work", os.path.join(work, "fighthash")]),
                      ("screen-tour", [py, os.path.join(scr, "screentour.py"), "--exe", exe, "--disc", disc,
                                       "--work", os.path.join(work, "screentour")])):
        p = subprocess.run(cmd, capture_output=True, text=True)
        m = re.search(name + r" ([0-9a-f]{32,64})", p.stdout)
        got[name] = m.group(1) if m else None
        print("%s %s" % (name, got[name] or "none"), flush=True)
        for line in (p.stdout + p.stderr).splitlines():
            if line.startswith("FAIL") or "Traceback" in line or "Error" in line:
                print("  " + line, flush=True)
        if p.returncode or not m:
            fails.append(name + " run failed")
        elif want.get(name) and want[name] != got[name]:
            fails.append("%s %s, the other machines' %s" % (name, got[name], want[name]))
    env = dict(os.environ, GDL_DISC_DIR=disc, GDL_FIXED_CLOCK="1", GDL_WATCHDOG="30")
    for name, fn in (("livecopy", lambda: ci.livecopy_check(exe, disc, os.path.join(work, "livecopy"))),
                     ("regroup", lambda: ci.regroup_check(exe, work, env))):
        err = fn()
        print("%s %s" % (name, "ok" if err is None else "FAIL: " + err), flush=True)
        if err:
            fails.append(err)
    return fails


def build(d, version, extra):
    dist, syms = os.path.join(WORK, "dist"), os.path.join(WORK, "linux-dir")
    cmake = (["-DGDL_VERSION=" + version] if version else []) + extra
    sysroot = HOME + "/gdl-linux/sysroot"
    steps = [
        q(["python3", "tools/scripts/linux_sysroot.py", "--configure", BUILD, "--"] + cmake),
        # The generator on its own first (docs/build.md, "One build after a patch").
        "PATH=%s/usr/bin:$PATH cmake --build %s --target gdl_gen" % (sysroot, q([BUILD])),
        "PATH=%s/usr/bin:$PATH cmake --build %s -j%d" % (sysroot, q([BUILD]), os.cpu_count() or 4),
        q(["python3", "tools/scripts/package_linux.py", "--build", BUILD, "--out", HOME + "/gdl-linux/dist"]),
        "rm -rf %s && cp -r %s/gdl-linux/dist %s" % (q([dist]), HOME, q([dist])),
        # What release.py --linux-dir reads: the cache and the unstripped programs.
        "rm -rf %s && mkdir -p %s && cp %s/CMakeCache.txt %s/gdl %s/gdl-launcher %s" % (
            q([syms]), q([syms]), BUILD, BUILD, BUILD, q([syms])),
    ]
    if container(d, " && ".join(steps)):
        sys.exit("linux_docker: the Linux build failed")
    say("built %s in the volume %s; the tarball is in %s, release.py's --linux-dir in %s" % (
        BUILD, VOLUME, dist, syms))


def main():
    argv = sys.argv[1:]
    extra = []
    if "--" in argv:
        i = argv.index("--")
        argv, extra = argv[:i], argv[i + 1:]
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("what", choices=("build", "fighthash", "check", "shell", "clean", "inside-check"))
    ap.add_argument("--fight-hash", help="check: the fight-hash the PC and Mac posted, to compare")
    ap.add_argument("--screen-tour", help="check: the screen-tour digest they posted, to compare")
    ap.add_argument("--exe")
    ap.add_argument("--disc")
    ap.add_argument("--work")
    ap.add_argument("--version", help="GDL_VERSION for a release build")
    ap.add_argument("--against", help="fighthash: another machine's statehash.txt to compare")
    a = ap.parse_args(argv)
    if a.what == "inside-check":
        fails = inside_check(a.exe, a.disc, a.work, {"fight-hash": a.fight_hash, "screen-tour": a.screen_tour})
        print("FAIL: " + "; ".join(fails) if fails else "PASS", flush=True)
        sys.exit(1 if fails else 0)
    d = docker()
    if a.what == "clean":
        sys.exit(subprocess.run([d, "volume", "rm", "-f", VOLUME]).returncode)
    with heavy_lock.hold("linux_docker %s in %s" % (a.what, os.path.basename(ROOT))):
        image(d)
        if a.what == "build":
            build(d, a.version, extra)
        elif a.what == "check":
            disc = find_disc()
            if not disc:
                sys.exit("linux_docker: no extracted disc (GDL_DISC_DIR, or assets/disc in the main checkout)")
            args = ["/opt/venv/bin/python", "tools/scripts/linux_docker.py", "inside-check", "--exe", BUILD + "/gdl",
                    "--disc", disc, "--work", os.path.join(WORK, "check")]
            args += ["--fight-hash", a.fight_hash] if a.fight_hash else []
            args += ["--screen-tour", a.screen_tour] if a.screen_tour else []
            sys.exit(container(d, q(args), disc=disc))
        elif a.what == "fighthash":
            disc = find_disc()
            if not disc:
                sys.exit("linux_docker: no extracted disc (GDL_DISC_DIR, or assets/disc in the main checkout)")
            exe = BUILD + "/gdl"
            args = ["/opt/venv/bin/python", "tools/scripts/fighthash.py", "--exe", exe, "--disc", disc,
                    "--work", os.path.join(WORK, "fighthash")]
            if a.against:
                args += ["--against", os.path.abspath(a.against)]
            sys.exit(container(d, q(args), disc=disc))
        else:
            if not extra:
                sys.exit("linux_docker: shell needs a command after --")
            sys.exit(container(d, q(extra)))


if __name__ == "__main__":
    main()
