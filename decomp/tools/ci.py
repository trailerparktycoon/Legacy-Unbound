#!/usr/bin/env python3
"""Local CI gate. Run before every push; it must print PASS.

    python tools/ci.py [--full] [--skip-build] [--verbose]

Steps: game-file guard, personal-details guard, lint, matching build with
the SHA-1 check, non-matching build, and the port's duplicate definitions
(tools/scripts/dupdefs.py, which skips without gdl-port or devkitA64).
A change that touches only docs and the tools no build reads (NO_BUILD,
below) runs the guards and lint only; anything else, the matching build and
its SHA-1 check included, runs every step. --full always runs every step.
Output is one line per step; the full log goes to build/ci.log (grep it
rather than reading it whole).
"""

import argparse
import fnmatch
import os
import py_compile
import re
import shutil
import socket
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ci_status  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOG = os.path.join(ROOT, "build", "ci.log")
MAX_BYTES = 5 * 1024 * 1024
GAME_EXT = re.compile(r"\.(xbe|pdb|dol|rel|elf|iso|xiso|gcm|rvz|ciso|wbfs|bin|cue|img|mdf|mds|chd|"
                      r"bik|xwb|xsb|xgs|xpr|xmv|exe|dll|obj|lib)$|\.nkit\.", re.I)
# Leading bytes of game executables and debug databases.
GAME_MAGIC = [b"XBEH", b"Microsoft C/C++ program database", b"Microsoft C/C++ MSF",
              b"\x7fELF", b"MZ"]
ALLOWED_EMAILS = re.compile(r"^(trailerparktycoon@gmail\.com|"
                            r"noreply@github\.com|[0-9]*\+?[A-Za-z0-9-]*@users\.noreply\.github\.com)$",
                            re.I)
PROJECT_IDENT = ""  # set to require one commit identity
# Generic leaks, as in tools/hooks/pii-check.sh; written so this file does not match itself.
HOME_RE = re.compile(r"(/Users|/home|[A-Za-z]:[\\/]+Users)[\\/]+[A-Za-z0-9._-]+")
HOME_OK = re.compile(r"(/Users|/home|[A-Za-z]:[\\/]+Users)[\\/]+(Shared|Public|Default|runner|user|"
                     r"username|me|you|name|USER|USERNAME)([^A-Za-z0-9._-]|$)")
IP_RE = re.compile(r"(^|[^0-9.])(10\.[0-9]{1,3}|192\.168|172\.(1[6-9]|2[0-9]|3[01])|"
                   r"100\.(6[4-9]|[7-9][0-9]|1[01][0-9]|12[0-7]))\.[0-9]{1,3}\.[0-9]{1,3}([^0-9.]|$)")
EMAIL_RE = re.compile(r"[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}")
TSNET_RE = re.compile(r"[A-Za-z0-9.-]+\.ts\.net", re.I)
GENERIC_NAMES = {"user", "runner", "admin", "administrator", "root", "localhost", "build"}

log = None


def say(msg):
    log.write(msg + "\n")
    log.flush()


def run(cmd, **kw):
    say("$ " + " ".join(cmd))
    p = subprocess.run(cmd, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, **kw)
    log.write(p.stdout)
    return p


def git(*args):
    return subprocess.run(["git", *args], cwd=ROOT, capture_output=True, text=True).stdout


def repo_files():
    """Tracked files plus untracked files that git would add."""
    out = git("ls-files", "-z", "--cached", "--others", "--exclude-standard")
    return sorted({f for f in out.split("\0") if f and os.path.isfile(os.path.join(ROOT, f))})


def step_game_files():
    bad = []
    for f in repo_files():
        p = os.path.join(ROOT, f)
        if GAME_EXT.search(f):
            bad.append(f"{f}: game or binary file type")
            continue
        if os.path.getsize(p) > MAX_BYTES:
            bad.append(f"{f}: over 5 MB")
            continue
        with open(p, "rb") as fh:
            head = fh.read(64)
        if any(head.startswith(m) for m in GAME_MAGIC):
            bad.append(f"{f}: executable or symbol file contents")
    return bad


def personal_patterns():
    pats = []
    common = git("rev-parse", "--path-format=absolute", "--git-common-dir").strip()
    if os.name == "nt" and len(common) > 2 and common[0] == "/" and common[2] == "/":
        common = f"{common[1]}:{common[2:]}"
    path = os.path.join(common, "guard-patterns")
    if os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            for line in f:
                line = line.strip()
                if line and not line.startswith("#"):
                    pats.append(re.compile(line, re.I))
    else:
        say(f"pii: {path} missing; run tools/hooks/install.sh (generic checks only)")
    # This machine's own user and host names.
    for name in (os.environ.get("USERNAME") or os.environ.get("USER"), socket.gethostname()):
        name = (name or "").split(".")[0]
        if len(name) >= 4 and name.lower() not in GENERIC_NAMES:
            pats.append(re.compile(r"(?<![A-Za-z0-9])" + re.escape(name) + r"(?![A-Za-z0-9])", re.I))
    return pats


def scan_text(where, text, pats):
    bad = []
    lines = text.splitlines()
    for n, line in enumerate(lines, 1):
        if len(lines) > 1:
            where = f"{where.split(':')[0]}:{n}"
        if any(p.search(line) for p in pats):
            bad.append(f"{where}: personal pattern")
        m = HOME_RE.search(line)
        if m and not HOME_OK.search(line):
            bad.append(f"{where}: home path")
        if IP_RE.search(line):
            bad.append(f"{where}: private IP")
        if TSNET_RE.search(line):
            bad.append(f"{where}: private network host")
        for e in EMAIL_RE.findall(line):
            if not ALLOWED_EMAILS.match(e):
                bad.append(f"{where}: email not on the allow list")
    return bad


def step_pii():
    pats = personal_patterns()
    bad = []
    for f in repo_files():
        bad += scan_text(f, f, pats)  # the path itself
        try:
            with open(os.path.join(ROOT, f), encoding="utf-8") as fh:
                text = fh.read()
        except (UnicodeDecodeError, OSError):
            continue
        bad += scan_text(f, text, pats)
    base = "origin/main" if git("rev-parse", "--verify", "-q", "origin/main").strip() else None
    if base:
        for c in git("rev-list", f"{base}..HEAD").split():
            ident = git("log", "-1", "--format=%an <%ae>%n%cn <%ce>", c).splitlines()
            for who in ident:
                if PROJECT_IDENT and who != PROJECT_IDENT:
                    bad.append(f"commit {c[:9]}: identity is not the project identity")
            bad += scan_text(f"commit {c[:9]} message", git("log", "-1", "--format=%B", c), pats)
    return sorted(set(bad))


def step_lint():
    bad = []
    for d in ("tools/scripts", "tools"):
        for f in sorted(os.listdir(os.path.join(ROOT, d))):
            if f.endswith(".py"):
                try:
                    py_compile.compile(os.path.join(ROOT, d, f), doraise=True)
                except py_compile.PyCompileError as e:
                    bad.append(f"{d}/{f}: {e.msg.splitlines()[-1]}")
    try:
        py_compile.compile(os.path.join(ROOT, "configure.py"), doraise=True)
    except py_compile.PyCompileError as e:
        bad.append(f"configure.py: {e.msg.splitlines()[-1]}")
    return bad


def step_recipes():
    """The src/data recipes hold no game values (datagen.py --audit); with an
    XBE, each regenerates its committed unit byte for byte (--check)."""
    p = run([sys.executable, "tools/scripts/datagen.py", "--audit"])
    bad = [l.strip() for l in p.stdout.splitlines() if l.strip()][:-1] if p.returncode else []
    if p.returncode and not bad:
        bad = ["datagen.py --audit failed; see build/ci.log"]
    p = run([sys.executable, "tools/scripts/datagen.py", "--check", "--if-xbe"])
    if p.returncode:
        bad += [l.strip() for l in p.stdout.splitlines() if "differs" in l][:5] or [
            "datagen.py --check failed; see build/ci.log"]
    return bad


def find_ninja():
    for p in (os.environ.get("GDL_NINJA"), os.path.join(ROOT, "tools", "ninja", "ninja.exe"),
              os.path.join(ROOT, "tools", "ninja", "ninja"), shutil.which("ninja")):
        if p and os.path.exists(p):
            return [p]
    try:
        import ninja  # noqa: F401  (pip install ninja)
        return [sys.executable, "-m", "ninja"]
    except ImportError:
        return None


def build(ninja, nonmatching):
    args = ["--non-matching"] if nonmatching else []
    f = "build-nonmatching.ninja" if nonmatching else "build.ninja"
    p = run([sys.executable, "configure.py", *args])
    if p.returncode:
        return [p.stdout.strip().splitlines()[-1] if p.stdout.strip() else "configure failed"]
    p = run([*ninja, "-f", f])
    if p.returncode:
        tail = [l for l in p.stdout.splitlines() if "FAIL" in l or "error" in l.lower()]
        return tail[:5] or ["ninja failed; see build/ci.log"]
    return []


def step_objfix():
    """Compile, fix and link objfix.py's test file (static helper, literals)."""
    p = run([sys.executable, "tools/scripts/objfix.py", "--selftest"])
    if p.returncode:
        return [l.strip() for l in p.stdout.splitlines() if l.strip()][:5] or ["objfix failed"]
    return []


def step_rdataunit():
    """rdataunit.py's test: literals, padding, words and a pointer compile to their bytes."""
    p = run([sys.executable, "tools/scripts/rdataunit.py", "--selftest"])
    if p.returncode:
        return [l.strip() for l in p.stdout.splitlines() if l.strip()][:5] or ["rdataunit failed"]
    return []


def step_movetest():
    """Relink with the first .text unit moved, then the first .bss unit; every
    relocation must follow."""
    if not os.path.exists(os.path.join(ROOT, "build", "xbox", "relocs.txt")):
        return ["no build/xbox/relocs.txt (configured with --no-relocs?)"]
    for sec in (".text", ".bss"):
        p = run([sys.executable, "tools/scripts/movetest.py", "--section", sec])
        if p.returncode:
            return [l.strip() for l in p.stdout.splitlines() if l.strip()][:5] or ["movetest failed"]
    return []


def step_dupdefs():
    """No name with different copies in two split units, as the port builds
    them (dupdefs.py; skipped without gdl-port or the aarch64 GCC)."""
    p = run([sys.executable, "tools/scripts/dupdefs.py"])
    last = [l.strip() for l in p.stdout.splitlines() if l.strip()]
    if p.returncode:
        bad = [l for l in last if l.startswith(("ERROR", "dupdefs:"))]
        return bad[:20] or last[-5:] or ["dupdefs failed"]
    return []


def step_protos():
    """No function whose declarations disagree on pointer, integer, float
    or void, as the port builds the C units (protos.py; skipped without
    gdl-port or the aarch64 GCC; config/xbox/protos_ok.txt lists the known
    ones)."""
    p = run([sys.executable, "tools/scripts/protos.py"])
    last = [l.strip() for l in p.stdout.splitlines() if l.strip()]
    if p.returncode:
        bad = [l for l in last if l.startswith(("ERROR", "protos:"))]
        return bad[:20] or last[-5:] or ["protos failed"]
    return []


# Which steps a change needs. ci.py diffs the branch (and any uncommitted or
# untracked files) against its merge base with origin/main. GUARDS always
# run. A change whose every path matches NO_BUILD skips everything else;
# any other path (src/, include/, config/, configure.py, tools/scripts/,
# ci.py itself, anything new) runs every step, the matching build and its
# SHA-1 check included. --full ignores the list. When in doubt, leave a
# path out of NO_BUILD.
GUARDS = ("game-file guard", "personal-details guard", "lint")
NO_BUILD = [
    "*.md", "docs/*", "LICENSE", ".gitignore",                 # documentation
    "tools/hooks/*", "tools/agent/*",                          # hooks, local agents
    "tools/ci_status.py", "tools/redact.py",
]


def needs_build(path):
    return not any(fnmatch.fnmatchcase(path, p) for p in NO_BUILD)


def select(full):
    """(True if every step must run, one-line reason)."""
    if full:
        return True, "--full"
    base = git("merge-base", "origin/main", "HEAD").strip()
    if not base:
        return True, "no merge base with origin/main; running everything"
    paths = set()
    for args in (("diff", "--name-only", "--no-renames", base), ("ls-files", "--others", "--exclude-standard")):
        p = subprocess.run(["git", "-c", "core.quotepath=off", *args], cwd=ROOT, capture_output=True, text=True)
        if p.returncode:
            return True, f"git {args[0]} failed; running everything"
        paths.update(l.strip() for l in p.stdout.splitlines() if l.strip())
    build = sorted(f for f in paths if needs_build(f))
    for f in sorted(paths):
        say(f"select: {f} -> {'build' if needs_build(f) else 'guards'}")
    n = f"{len(paths)} changed file{'' if len(paths) == 1 else 's'}"
    if build:
        return True, f"{n}, {build[0]}{' and more' if len(build) > 1 else ''} needs the build"
    return False, f"{n}, none needs the build"


def main():
    global log
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--skip-build", action="store_true", help="guards and lint only")
    ap.add_argument("--verbose", action="store_true", help="print every problem, not the first few")
    ap.add_argument("--full", action="store_true",
                    help="run every step, not only those the changed paths need (NO_BUILD)")
    a = ap.parse_args()
    os.makedirs(os.path.dirname(LOG), exist_ok=True)
    log = open(LOG, "w", encoding="utf-8")
    start = ci_status.head(ROOT) if ci_status.clean(ROOT) else None
    ci_status.forget(ROOT)

    steps = [("game-file guard", step_game_files), ("personal-details guard", step_pii),
             ("lint", step_lint), ("data recipe guard", step_recipes)]
    if not a.skip_build:
        ninja = find_ninja()
        if ninja is None:
            steps.append(("build", lambda: ["no ninja; run python tools/scripts/fetch_toolchain.py"]))
        else:
            steps.append(("objfix self-test", step_objfix))
            steps.append(("rdataunit self-test", step_rdataunit))
            steps.append(("matching build + sha1", lambda: build(ninja, False)))
            steps.append(("move test", step_movetest))
            steps.append(("non-matching build", lambda: build(ninja, True)))
        steps.append(("port duplicate defs", step_dupdefs))
        steps.append(("port prototypes", step_protos))

    full, why = select(a.full)
    if not full:
        skipped = [n for n, _ in steps if n not in GUARDS]
        steps = [(n, fn) for n, fn in steps if n in GUARDS]
        print(f"select: {why}; skipping {', '.join(skipped)} (--full runs them)")
    else:
        print(f"select: {why}")
    say(f"select: {why}")

    failed = False
    for name, fn in steps:
        t = time.time()
        say(f"== {name}")
        problems = fn()
        for pr in problems:
            say("  " + pr)
        status = "FAIL" if problems else "ok"
        print(f"{name:24} {status} ({time.time() - t:.1f}s)")
        for pr in problems[: None if a.verbose else 5]:
            print("  " + pr)
        failed |= bool(problems)
    print("FAIL (log: build/ci.log)" if failed else "PASS")
    if not failed and not a.skip_build:
        print(ci_status.finish(ROOT, start))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
