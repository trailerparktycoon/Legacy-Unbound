#!/usr/bin/env python3
"""Local CI gate for the port. Run before every push; it must print PASS.

    python3 tools/ci.py [--full] [--skip-build] [--arch Win32|x64] [--no-switch] [--no-pc64]

Only the steps the branch's changes need run: ci.py diffs the branch, with
any uncommitted and untracked files, against its merge base with
origin/main and looks each path up in PATH_STEPS (one map, below). Docs and
tools/ Python run the guard, lint and unit tests; Switch-only code skips the
PC builds; shared or unknown paths, the decomp pin, ci.py itself and a
decomp that isn't the pinned one run everything. --full runs everything.

Steps: personal-data and game-file guard on the branch, Python lint,
generator self-test, the data units without their values
(GDL_DATA_AT_RUNTIME's generated sources, audited), the online server's
Go tests (skipped without Go; docs/online.md), CMake build, ctest
(headless smoke tests), pointer
size of the built game, the Nintendo Switch build when devkitPro is
installed (skipped otherwise; docs/switch.md), on Windows the 64-bit game
build of the Switch's C and a short headless run of it when the player's
disc is extracted (docs/pc64.md) and a GDL_DATA_VERIFY run of it (every
value the run-time data fill would store matches the compiled one,
docs/data-at-runtime.md), decomp untouched. One line
per step; the full log
goes to build/ci.log (grep it rather than reading it whole).

On Windows the default is the 32-bit reference build: the Visual Studio
generator with -A Win32 (--arch x64 for the 64-bit one), in build/ci-<arch>.
Elsewhere it is the host's default compiler in build/ci. CMake comes from
$CMAKE, else Visual Studio's own copy (via vswhere), else PATH, skipping the
MSYS and devkitPro builds, which can't drive MSVC. The guard runs
tools/hooks/guard.py with Git for Windows' sh where there is one.
"""

import argparse
import fnmatch
import glob
import json
import os
import py_compile
import re
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ci_status  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOG = os.path.join(ROOT, "build", "ci.log")
GEN = os.path.join(ROOT, "tools", "scripts", "gen_game.py")
sys.path.insert(0, os.path.join(ROOT, "tools", "scripts"))
from decomp_dir import decomp_dir  # noqa: E402  GDL_DECOMP_DIR, else decomp/

DECOMP = decomp_dir()
# Configures pass the decomp on only when it isn't the submodule, so the
# default commands are as before (an existing build folder keeps its cache).
DECOMP_ARGS = [] if DECOMP == os.path.join(ROOT, "decomp") else ["-DGDL_DECOMP_DIR=" + DECOMP]
CONFIG = "RelWithDebInfo"
WINDOWS = os.name == "nt"
ARCH_BITS = {"Win32": 32, "x64": 64, "ARM64": 64}
# Visual Studio major version -> CMake generator. 2022 (v143) first: it is
# the reference toolset.
VS_GENERATORS = [(17, "Visual Studio 17 2022"), (18, "Visual Studio 18 2026"),
                 (16, "Visual Studio 16 2019")]
# Builds of cmake, sh and git that can't drive MSVC or read native git
# worktree links.
FOREIGN = ("devkitpro", "msys", "cygwin", "mingw")
# LNK4006 means the linker kept one of two definitions of a symbol and
# dropped the other without an error, which once let a partial copy shadow
# the real function (docs/lessons, "Duplicate-symbol shadowing"). Symbols
# known to be harmless go here, with a reason.
LNK4006_ALLOWED = set()

BUILD = os.path.join(ROOT, "build", "ci")
BUILD_ROOT = os.path.join(ROOT, "build")
# Child processes get no console window of their own on Windows.
NOWINDOW = {"creationflags": 0x08000000} if WINDOWS else {}


def log(text):
    with open(LOG, "a", encoding="utf-8", errors="replace") as f:
        f.write(text if text.endswith("\n") else text + "\n")


def run(cmd, env=None, cwd=ROOT):
    log("$ " + " ".join(cmd))
    p = subprocess.run(cmd, cwd=cwd, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       universal_newlines=True, encoding="utf-8", errors="replace", **NOWINDOW)
    log(p.stdout)
    return p


def foreign(path):
    return any(f in path.lower() for f in FOREIGN)


def which_native(name):
    """The first `name` on PATH that isn't an MSYS-style build."""
    for d in os.environ.get("PATH", "").split(os.pathsep):
        for ext in ((".exe", "") if WINDOWS else ("",)):
            p = os.path.join(d, name + ext)
            if os.path.isfile(p) and not (WINDOWS and foreign(p)):
                return p
    return None


def git_for_windows():
    """Git for Windows' install folder, or None."""
    dirs = [os.path.join(os.environ[v], "Git")
            for v in ("ProgramW6432", "ProgramFiles", "ProgramFiles(x86)") if os.environ.get(v)]
    git = which_native("git")  # <Git>\cmd\git.exe
    if git:
        dirs.insert(0, os.path.dirname(os.path.dirname(git)))
    for d in dirs:
        if os.path.isfile(os.path.join(d, "bin", "sh.exe")) and \
                os.path.isfile(os.path.join(d, "cmd", "git.exe")):
            return d
    return None


GIT_DIR = git_for_windows() if WINDOWS else None
GIT = os.path.join(GIT_DIR, "cmd", "git.exe") if GIT_DIR else "git"


def git_env():
    """Environment for git and sh children: Git for Windows' tools first."""
    env = dict(os.environ)
    if GIT_DIR:
        env["PATH"] = os.pathsep.join([os.path.join(GIT_DIR, "cmd"), os.path.join(GIT_DIR, "bin"),
                                       env.get("PATH", "")])
    return env


def find_sh():
    if os.environ.get("GDL_SH"):
        return os.environ["GDL_SH"]
    if GIT_DIR:
        return os.path.join(GIT_DIR, "bin", "sh.exe")
    return shutil.which("sh")


def vs_instances():
    """Visual Studio installs with the C++ tools, as (major, path), 2022 first."""
    vswhere = os.path.join(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"),
                           "Microsoft Visual Studio", "Installer", "vswhere.exe")
    if not os.path.isfile(vswhere):
        return []
    p = run([vswhere, "-all", "-products", "*", "-format", "json", "-utf8",
             "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64"])
    try:
        found = [(int(i["installationVersion"].split(".")[0]), i["installationPath"])
                 for i in json.loads(p.stdout)]
    except (ValueError, KeyError):
        return []
    order = [m for m, _ in VS_GENERATORS]
    return sorted(found, key=lambda v: order.index(v[0]) if v[0] in order else len(order))


def find_cmake(instances):
    if os.environ.get("CMAKE"):
        return os.environ["CMAKE"]
    for _, path in instances:
        p = os.path.join(path, "Common7", "IDE", "CommonExtensions", "Microsoft", "CMake", "CMake",
                         "bin", "cmake.exe")
        if os.path.isfile(p):
            return p
    return which_native("cmake")


def step_guard():
    env = git_env()
    base = run([GIT, "merge-base", "origin/main", "HEAD"], env=env).stdout.strip()
    if not base:
        return "no merge base with origin/main"
    sh = find_sh()
    if not sh:
        return "no sh (install Git for Windows, or set GDL_SH)"
    p = run([sys.executable, "tools/hooks/guard.py", "range", base + "..HEAD"], env=env)
    return None if p.returncode == 0 else "guard.py failed"


def step_lint():
    for d in ("tools",):
        for dirpath, _, names in os.walk(os.path.join(ROOT, d)):
            for n in names:
                if n.endswith(".py"):
                    try:
                        py_compile.compile(os.path.join(dirpath, n), doraise=True)
                    except py_compile.PyCompileError as e:
                        log(str(e))
                        return "syntax error in " + n
    return None


def step_unit():
    """Unit tests for the console tools, which this repository leaves out."""
    return None


def step_gen():
    """The generator copies, patches, deletes stale files and fails loudly."""
    tmp = tempfile.mkdtemp(prefix="gdl-gen-")
    try:
        dec, out = os.path.join(tmp, "decomp"), os.path.join(tmp, "out")
        os.makedirs(os.path.join(dec, "src", "game"))
        os.makedirs(os.path.join(dec, "include"))
        with open(os.path.join(dec, "src", "game", "a.c"), "w", newline="\n") as f:
            f.write("int a(void) { return 1; }\n")
        with open(os.path.join(dec, "src", "game", "b.c"), "w", newline="\n") as f:
            f.write("int b;\n")
        good, bad = os.path.join(tmp, "good.txt"), os.path.join(tmp, "bad.txt")
        with open(good, "w", newline="\n") as f:
            f.write("@@ src/game/a.c\n<<<\nreturn 1;\n===\nreturn 2;\n>>>\n")
        with open(bad, "w", newline="\n") as f:
            f.write("@@ src/game/a.c\n<<<\nreturn 3;\n===\nreturn 2;\n>>>\n")
        gen = [sys.executable, GEN, "--decomp", dec, "--out", out]
        if run(gen + ["--patches", good]).returncode:
            return "generator failed on a good patch"
        with open(os.path.join(out, "src", "game", "a.c")) as f:
            if "return 2;" not in f.read():
                return "patch not applied"
        with open(os.path.join(dec, "src", "game", "a.c")) as f:
            if "return 1;" not in f.read():
                return "generator changed its input"
        if run(gen + ["--patches", good, "--check"]).returncode:
            return "output stale right after generating"
        os.remove(os.path.join(dec, "src", "game", "b.c"))
        run(gen + ["--patches", good])
        if os.path.exists(os.path.join(out, "src", "game", "b.c")):
            return "stale file not removed"
        if run(gen + ["--patches", bad]).returncode == 0:
            return "a patch that does not apply passed"
        if run([sys.executable, GEN, "--decomp", dec, "--out", os.path.join(dec, "gen")]).returncode == 0:
            return "generator wrote inside the decomp"
        if run([sys.executable, GEN, "--out", os.path.join(BUILD, "gen")]).returncode:
            return "generator failed on decomp/"
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    return None


def step_datarun():
    """gen_game.py --data-at-runtime writes the data units without the game's
    values (datarun.py's self-test first), and datagen.py --audit passes them
    with the generated header and table (docs/data-at-runtime.md)."""
    scripts = os.path.join(ROOT, "tools", "scripts")
    if run([sys.executable, os.path.join(scripts, "datarun.py"), "--selftest"]).returncode:
        return "datarun.py self-test failed"
    datagen = os.path.join(DECOMP, "tools", "scripts", "datagen.py")
    if not os.path.exists(datagen):
        return "skipped (the decomp has no datagen.py)"
    tmp = tempfile.mkdtemp(prefix="gdl-datarun-")
    try:
        out, table = os.path.join(tmp, "gen"), os.path.join(tmp, "datarun_table.c")
        if run([sys.executable, GEN, "--out", out, "--data-at-runtime", "--datarun-table", table,
                "--rdata-cache", os.path.join(BUILD_ROOT, "gen-rdata")]).returncode:
            return "gen_game.py --data-at-runtime failed"
        files = [table, os.path.join(out, "include", "gdl_datarun.h")]
        for sub in ("data", "rdata"):
            for dp, _, names in os.walk(os.path.join(out, "src", sub)):
                files += [os.path.join(dp, n) for n in names if n.endswith(".c")]
        sys.path.insert(0, scripts)
        import gen_game
        xbe = gen_game.find_xbe(DECOMP, None)
        audit = [sys.executable, datagen, "--audit"] + (["--xbe", xbe] if xbe else []) + files
        p = run(audit)
        if p.returncode:
            return "datagen.py --audit failed on the run-time data sources"
        log("datarun: %d generated sources audited%s" % (len(files), "" if xbe else " (no XBE)"))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    return None


class Build:
    """Configure, build, test and check one configuration."""

    def __init__(self, arch, options=()):
        self.arch = arch
        self.options = list(options)
        self.cmake = None
        self.instances = vs_instances() if WINDOWS else []

    def configure_args(self):
        if WINDOWS:
            gens = dict(VS_GENERATORS)
            for major, _ in self.instances:
                if major in gens:
                    return ["-G", gens[major], "-A", self.arch]
            return ["-A", self.arch]
        gen = ["-G", "Ninja"] if shutil.which("ninja") else []
        return gen + ["-DCMAKE_BUILD_TYPE=" + CONFIG]

    def build(self):
        self.cmake = find_cmake(self.instances)
        if not self.cmake:
            return "no usable cmake (set CMAKE)"
        log("cmake: " + self.cmake)
        if run([self.cmake, "-S", ROOT, "-B", BUILD] + self.configure_args() + self.options
               + DECOMP_ARGS).returncode:
            return "configure failed"
        # Quiet, and at most four jobs: the PC is shared.
        tool = ["--", "/v:minimal", "/nologo"] if WINDOWS else []
        p = run([self.cmake, "--build", BUILD, "--config", CONFIG, "--parallel", "4"] + tool)
        if p.returncode:
            return "build failed"
        dups = sorted(set(re.findall(r"warning LNK4006: (\S+) already defined", p.stdout))
                      - LNK4006_ALLOWED)
        if dups:
            return "LNK4006 duplicate symbols: " + ", ".join(dups[:5])
        return None

    def test(self):
        ctest = os.path.join(os.path.dirname(self.cmake), "ctest")
        if not os.path.exists(ctest) and not os.path.exists(ctest + ".exe"):
            ctest = shutil.which("ctest") or ctest
        if run([ctest, "--test-dir", BUILD, "-C", CONFIG, "--output-on-failure"]).returncode:
            return "headless tests failed"
        return None

    def check_bits(self):
        """The built game reports the pointer size the arch asks for."""
        exe = [p for p in (os.path.join(BUILD, CONFIG, "gdl.exe"), os.path.join(BUILD, "gdl.exe"),
                           os.path.join(BUILD, "gdl")) if os.path.isfile(p)]
        if not exe:
            return "no gdl executable in " + os.path.relpath(BUILD, ROOT)
        env = dict(os.environ, GDL_HEADLESS="1", GDL_FRAMES="1", SDL_AUDIODRIVER="dummy")
        p = run([exe[0]], env=env)
        m = re.search(r"gdl: 1 frames, clock (\d+) us \(fixed\), (\d+)-bit", p.stdout)
        if p.returncode or not m:
            return "gdl did not run headless"
        if m.group(1) != "16666":
            return "fixed clock gave %s us for one frame, not 16666" % m.group(1)
        want = ARCH_BITS.get(self.arch)
        if want and int(m.group(2)) != want:
            return "%s build is %s-bit" % (self.arch, m.group(2))
        return None


def find_devkitpro():
    """devkitPro's install folder, or None. On Windows $DEVKITPRO is often
    the MSYS path /opt/devkitpro, so C:\\devkitPro is tried too."""
    cands = [os.environ.get("DEVKITPRO")]
    cands.append(r"C:\devkitPro" if WINDOWS else "/opt/devkitpro")
    for d in cands:
        if d and os.path.isfile(os.path.join(d, "cmake", "Switch.cmake")) and \
                os.path.isdir(os.path.join(d, "libnx")):
            return d
    return None


def msys_path(p):
    """C:\\a\\b -> /c/a/b, for devkitPro's MSYS cmake."""
    p = os.path.abspath(p).replace("\\", "/")
    return "/" + p[0].lower() + p[2:] if re.match(r"^[A-Za-z]:", p) else p


def nro_ok(path):
    """An NRO header ("NRO0" at 0x10) and an AArch64 ELF beside it."""
    try:
        with open(path, "rb") as f:
            if f.read(0x14)[0x10:] != b"NRO0":
                return False
        with open(os.path.splitext(path)[0] + ".elf", "rb") as f:
            h = f.read(20)
        return h[:4] == b"\x7fELF" and h[4] == 2 and h[18:20] == b"\xb7\x00"
    except OSError:
        return False


def step_switch():
    """The Switch NROs build with devkitPro (docs/switch.md). Nothing runs:
    there is no headless Switch, so the NROs are checked, not started."""
    dkp = find_devkitpro()
    if not dkp:
        return "skipped (no devkitPro)"
    out = os.path.join(ROOT, "build", "ci-switch")
    # On Windows the build runs in devkitPro's MSYS shell, with its cmake and
    # make, so every path is given in MSYS form.
    host = msys_path if WINDOWS else (lambda p: p)
    configure = [a.split("=", 1)[0] + "=" + host(a.split("=", 1)[1]) for a in DECOMP_ARGS] + [
                 "-S", host(ROOT), "-B", host(out), "-G", "Unix Makefiles",
                 "-DCMAKE_TOOLCHAIN_FILE=%s/cmake/Switch.cmake" % host(dkp),
                 "-DCMAKE_BUILD_TYPE=Release",
                 # devkitA64's gcc writes C:/ paths into depfiles, which
                 # MSYS make reads as two targets.
                 "-DCMAKE_DEPENDS_USE_COMPILER=OFF",
                 "-DPython3_EXECUTABLE=" + host(sys.executable)]
    build = ["--build", host(out), "--parallel", "4"]
    # A data stub at an address inside another object (a field read through
    # its own lbl_ extern) is a separate, zeroed copy on the Switch, which
    # broke hardware runs 32 and 33: switch_stubs.py fails the build on any.
    env = dict(os.environ, GDL_STUB_ALIAS="fail")
    if WINDOWS:
        bash = os.path.join(dkp, "msys2", "usr", "bin", "bash.exe")
        if not os.path.isfile(bash):
            return "skipped (no devkitPro msys2 shell)"
        q = lambda args: " ".join("'" + a.replace("'", "'\\''") + "'" for a in args)
        p = run([bash, "-lc", "cmake %s && cmake %s" % (q(configure), q(build))], env=env)
    else:
        cmake = shutil.which("cmake")
        if not cmake:
            return "no cmake for the Switch build"
        env["DEVKITPRO"] = dkp
        p = run([cmake] + configure, env=env)
        if p.returncode == 0:
            p = run([cmake] + build, env=env)
    if p.returncode:
        return "Switch build failed"
    for nro in ("gdl.nro", os.path.join("src", "platform", "smoke", "gdl_smoke.nro")):
        if not nro_ok(os.path.join(out, nro)):
            return "bad or missing " + nro.replace("\\", "/")
    return switch_worklist(out)


def switch_worklist(out):
    """gdl_game links with its stubs; then the worklist, with the boot
    path's import table when the reference build made one
    (tools/scripts/switch_stubs.py)."""
    stubs = os.path.join(out, "switch-stubs")
    link = os.path.join(stubs, "link.json")
    if not any(n.endswith(".c") for _, _, ns in os.walk(os.path.join(DECOMP, "src")) for n in ns):
        return None                                     # no decomp C, no gdl_game
    if not os.path.exists(os.path.join(out, "src", "game", "gdl_game_link.elf")) or not os.path.exists(link):
        return "gdl_game_link.elf or switch-stubs/link.json missing"
    args = [sys.executable, os.path.join(ROOT, "tools", "scripts", "switch_stubs.py"), "report",
            "--out", stubs, "--link", link]
    boot = os.path.join(BUILD, "boot")
    if os.path.exists(os.path.join(boot, "plan.json")):
        args += ["--boot-dir", boot]
        with open(os.path.join(boot, "imports.txt"), encoding="utf-8") as f:
            first = f.readline().split(None, 1)              # "xbe <path>"
        if len(first) == 2 and os.path.exists(first[1].strip()):
            args += ["--xbe", first[1].strip()]
    if run(args).returncode:
        return "switch_stubs.py report failed"
    log("switch worklist: " + os.path.join(stubs, "switch_stubs.md"))
    return None


# The pc64 run's endings that aren't failures: the frame limit, or a stub
# or the game's own error stopping it, as gdl.nro would on the console.
PC64_FRAMES = 600
PC64_STOPS = {0: "frame limit", 70: "missing function", 71: "fatal error", 72: "file error"}


def find_disc():
    """The player's extracted disc: $GDL_DISC_DIR, else assets/disc here or in
    the main checkout (worktrees share it; nothing is copied)."""
    cands = [os.environ.get("GDL_DISC_DIR"), os.path.join(ROOT, "assets", "disc")]
    p = run([GIT, "-C", ROOT, "rev-parse", "--path-format=absolute", "--git-common-dir"],
            env=git_env())
    if p.returncode == 0 and p.stdout.strip():
        cands.append(os.path.join(os.path.dirname(p.stdout.strip().splitlines()[-1]), "assets", "disc"))
    for d in cands:
        if d and any(os.path.isfile(os.path.join(d, n)) for n in ("default.xbe", "Default.xbe")):
            return d
    return None


def step_pc64():
    """The Switch's game build for 64-bit Windows (GDL_GAME_C, docs/pc64.md):
    the decomp's C, stubs and src/game over the PC platform layer, in
    build/ci-pc64. With the disc, a headless fixed-clock run of up to
    PC64_FRAMES frames that must end the way gdl.nro would, not in a crash,
    a hang or the watchdog."""
    if not WINDOWS:
        return "skipped (Windows only)"
    b = Build("x64")
    b.cmake = find_cmake(b.instances)
    if not b.cmake:
        return "no usable cmake (set CMAKE)"
    out = os.path.join(ROOT, "build", "ci-pc64")
    if run([b.cmake, "-S", ROOT, "-B", out] + b.configure_args() + ["-DGDL_GAME_C=ON"]
           + DECOMP_ARGS).returncode:
        return "configure failed"
    if run([b.cmake, "--build", out, "--config", CONFIG, "--parallel", "4", "--target", "gdl",
            "gdl_game_link", "--", "/v:minimal", "/nologo"]).returncode:
        return "build failed"
    disc = find_disc()
    if not disc:
        log("pc64: no extracted disc; built, not run")
        return None
    work = os.path.join(out, "run")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    env = dict(os.environ, GDL_DISC_DIR=disc, GDL_FIXED_CLOCK="1", GDL_FRAMES=str(PC64_FRAMES),
               GDL_WATCHDOG="30", GDL_LOG=os.path.join(work, "gdl.log"))
    log("$ gdl.exe (pc64, in %s)" % work)
    try:
        p = subprocess.run([os.path.join(out, CONFIG, "gdl.exe")], cwd=work, env=env,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=180, **NOWINDOW)
        rc = p.returncode
    except subprocess.TimeoutExpired:
        rc = None
    try:
        with open(os.path.join(work, "gdl.log"), encoding="utf-8", errors="replace") as f:
            text = f.read()
    except OSError:
        text = ""
    log(text)
    if rc is None:
        return "gdl.exe (pc64) hung for 180 s"
    if "gdl: starting the game" not in text:
        return "gdl.exe (pc64) did not start the game (exit %d)" % rc
    if rc not in PC64_STOPS:
        why = re.search(r"gdl: crash: .*|gdl: watchdog: no new frame.*", text)
        return "gdl.exe (pc64) exit 0x%X: %s" % (rc & 0xFFFFFFFF, why.group(0) if why else "see ci.log")
    m = re.search(r"gdl: missing function (\S+)", text)
    frames = re.findall(r"gdl: frame (\d+)", text)
    log("pc64: stopped on %s%s after %s frames" % (PC64_STOPS[rc], " " + m.group(1) if m and rc == 70
                                                 else "", frames[-1] if frames else "under 600"))
    # Every value the run-time data fill (GDL_DATA_AT_RUNTIME) would store
    # must be the one this build compiled in.
    env = dict(env, GDL_DATA_VERIFY="1", GDL_LOG=os.path.join(work, "verify.log"))
    log("$ gdl.exe GDL_DATA_VERIFY=1 (pc64)")
    try:
        p = subprocess.run([os.path.join(out, CONFIG, "gdl.exe")], cwd=work, env=env,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120, **NOWINDOW)
        rc = p.returncode
    except subprocess.TimeoutExpired:
        return "gdl.exe GDL_DATA_VERIFY=1 (pc64) hung"
    try:
        with open(os.path.join(work, "verify.log"), encoding="utf-8", errors="replace") as f:
            text = f.read()
    except OSError:
        text = ""
    m = re.search(r"gdl: data: verify: (\d+) values in (\d+) units, (\d+) differ from the build, "
                  r"(\d+) don't fit", text)
    log(m.group(0) if m else text[-2000:])
    if rc != 0 or not m or int(m.group(1)) == 0:
        return "GDL_DATA_VERIFY failed (exit %d): see ci.log" % rc
    return None


def find_go():
    go = shutil.which("go")
    if not go and WINDOWS:
        for base in (os.environ.get("ProgramFiles", r"C:\Program Files"), os.path.expanduser("~")):
            cand = os.path.join(base, "Go", "bin", "go.exe")
            if os.path.exists(cand):
                return cand
    return go


def step_server():
    """The online server (server/, Go): gofmt, go vet and go test."""
    go = find_go()
    if not go:
        return "skipped (no Go toolchain; https://go.dev/dl)"
    srv = os.path.join(ROOT, "server")
    p = run([os.path.join(os.path.dirname(go), "gofmt" + (".exe" if WINDOWS else "")), "-l", "."], cwd=srv)
    if p.returncode or p.stdout.strip():
        return "gofmt: " + (" ".join(p.stdout.split()) or "failed")
    if run([go, "vet", "./..."], cwd=srv).returncode:
        return "go vet failed"
    if run([go, "test", "-count=1", "./..."], cwd=srv).returncode:
        return "go test failed"
    return None


def step_decomp_clean():
    p = run([GIT, "-C", DECOMP, "status", "--porcelain"], env=git_env())
    return "the decomp has changes: " + p.stdout.strip() if p.stdout.strip() else None


# ---------------------------------------------------------------------------
# Which steps a change needs. ci.py diffs the branch (and any uncommitted or
# untracked files) against its merge base with origin/main and runs the
# steps every changed path asks for. PATH_STEPS is the one map: the first
# matching pattern (fnmatch, "/" separators, "*" crosses folders) decides a
# path. ALL means every step. A path no pattern matches runs every step,
# so a new folder is safe until someone adds a rule for it. ALWAYS steps run
# on every change. --full ignores the map. When in doubt, use ALL.
STEPS = ("guard", "lint", "unit", "gen", "datarun", "server", "build", "test", "bits",
         "switch", "pc64", "decomp")
ALL = frozenset(STEPS)
ALWAYS = frozenset({"guard", "lint", "unit", "decomp"})
PC = frozenset({"build", "test", "bits"})        # the Win32 reference build and its ctest
GAME = frozenset({"switch", "pc64", "gen", "datarun"})   # the decomp's C as a game
PATH_STEPS = [
    # The gate itself, and everything the builds or ctest read.
    ("tools/ci.py", ALL),
    ("NOTICE.md", PC),                            # staged by release.py
    ("LICENSE", PC),
    # Documentation (no build or script reads a .md).
    ("*.md", frozenset()),
    ("tools/scripts/*", ALL),                     # generators, embed_files, switch_stubs
    ("tools/release.py", PC),                     # ctest release_selftest
    ("tools/update_mock_server.py", PC),          # ctest launcher_update_e2e
    ("docs/*", frozenset()),
    # Tools no build reads: console tools (unit), hooks (guard).
    ("tools/*", frozenset()),
    ("play.bat", frozenset()),
    (".gitignore", frozenset()),
    # The online server (Go), built by nothing else.
    ("server/*", frozenset({"server"})),
    # Switch-only C. Its header is included by the shared SDL layer.
    ("src/platform/switch/*.h", ALL),
    ("src/platform/switch/*", frozenset({"switch"})),
    # src/game is built only for the Switch and pc64 (GDL_GAME_C), and its
    # patches and data overrides feed gen_game.py.
    ("src/game/win_crash.c", frozenset({"pc64"})),
    ("src/game/*", GAME),
    # Everything else (CMake, include/, src/platform, launcher/, which the
    # game's start screen also builds, src/recomp, src/update, the decomp
    # pin, ...) is shared: no rule, so ALL.
]


def steps_for(path):
    """The steps a change to `path` needs, from PATH_STEPS."""
    for pattern, steps in PATH_STEPS:
        if fnmatch.fnmatchcase(path, pattern):
            return steps
    return ALL


def changed_paths():
    """(paths changed against the merge base with origin/main, None) or
    (None, why every step must run)."""
    env = git_env()
    base = run([GIT, "merge-base", "origin/main", "HEAD"], env=env).stdout.strip()
    if not base:
        return None, "no merge base with origin/main"
    paths = set()
    for cmd in (["diff", "--name-only", "--no-renames", base],       # commits and the tree
                ["ls-files", "--others", "--exclude-standard"]):      # untracked files
        p = run([GIT, "-c", "core.quotepath=off"] + cmd, env=env)
        if p.returncode:
            return None, "git %s failed" % cmd[0]
        paths.update(l.strip() for l in p.stdout.splitlines() if l.strip())
    return sorted(paths), None


def decomp_moved():
    """Why the decomp being built may not be the pinned one, or None."""
    if DECOMP_ARGS:
        return "GDL_DECOMP_DIR is another decomp"
    env = git_env()
    pin = run([GIT, "rev-parse", "HEAD:decomp"], env=env).stdout.strip()
    have = run([GIT, "-C", DECOMP, "rev-parse", "HEAD"], env=env).stdout.strip()
    if not pin or pin != have:
        return "decomp/ is not at its pinned commit"
    if run([GIT, "-C", DECOMP, "status", "--porcelain"], env=env).stdout.strip():
        return "decomp/ has changes"
    return None


def select_steps(full):
    """(set of step names, one-line reason) for this change."""
    if full:
        return ALL, "--full"
    paths, why = changed_paths()
    if paths is None:
        return ALL, why + "; running everything"
    why = decomp_moved()
    if why:
        return ALL, why + "; running everything"
    want = set(ALWAYS)
    for path in paths:
        steps = steps_for(path)
        log("select: %s -> %s" % (path, "ALL" if steps == ALL else " ".join(sorted(steps)) or "-"))
        want |= steps
    if want & {"test", "bits"}:
        want.add("build")
    return want, "%d changed file%s" % (len(paths), "" if len(paths) == 1 else "s")


def main():
    global BUILD
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--skip-build", action="store_true")
    ap.add_argument("--arch", default="Win32" if WINDOWS else "host",
                    choices=sorted(ARCH_BITS) if WINDOWS else ["host"],
                    help="Visual Studio platform (default Win32, the reference build)")
    ap.add_argument("--functional-c", action="store_true",
                    help="build with GDL_FUNCTIONAL_C=ON in its own folder")
    ap.add_argument("--no-switch", action="store_true",
                    help="skip the Switch build even when devkitPro is installed")
    ap.add_argument("--no-pc64", action="store_true",
                    help="skip the 64-bit Windows game build (GDL_GAME_C) and its run")
    ap.add_argument("--full", action="store_true",
                    help="run every step, not only those the changed paths need (PATH_STEPS)")
    args = ap.parse_args()
    if WINDOWS:
        BUILD = os.path.join(ROOT, "build", "ci-" + args.arch)
    if args.functional_c:
        BUILD += "-fc"
    os.makedirs(os.path.dirname(LOG), exist_ok=True)
    open(LOG, "w").close()
    start = ci_status.head(ROOT) if ci_status.clean(ROOT) else None
    ci_status.forget(ROOT)
    # Game runs stay headless with dummy audio.
    os.environ.update(GDL_HEADLESS="1", SDL_AUDIODRIVER="dummy")

    b = Build(args.arch, ["-DGDL_FUNCTIONAL_C=" + ("ON" if args.functional_c else "OFF")])
    steps = [("guard", step_guard), ("lint", step_lint), ("unit", step_unit), ("gen", step_gen),
             ("datarun", step_datarun), ("server", step_server)]
    if not args.skip_build:
        steps += [("build", b.build), ("test", b.test), ("bits", b.check_bits)]
        if not args.no_switch:
            steps.append(("switch", step_switch))
        if WINDOWS and not args.no_pc64 and not args.functional_c:
            steps.append(("pc64", step_pc64))
    steps.append(("decomp", step_decomp_clean))
    want, why = select_steps(args.full)
    left = [n for n, _ in steps if n not in want]
    print("select  %s: %s" % (why, "every step" if not left else
                              "skipping " + " ".join(left) + " (--full runs them)"), flush=True)
    log("select: %s; running %s" % (why, " ".join(n for n, _ in steps if n in want)))
    ok = built = True
    for name, fn in steps:
        if name not in want:
            print("%-7s skipped (not affected)" % name)
            continue
        if name in ("test", "bits") and not built:
            print("%-7s skipped" % name)
            continue
        err = fn()
        if err and err.startswith("skipped"):
            print("%-7s %s" % (name, err), flush=True)
            continue
        print("%-7s %s" % (name, "ok" if err is None else "FAIL: " + err), flush=True)
        ok = ok and err is None
        if name == "build":
            built = err is None
    print("PASS (%s)" % args.arch if ok else "FAIL (see build/ci.log)")
    # Only the reference configuration counts as a pass for merging: every
    # step its changes need (PATH_STEPS), or every step with --full.
    if ok and not args.skip_build and not args.functional_c and args.arch in ("Win32", "host"):
        print(ci_status.finish(ROOT, start))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
