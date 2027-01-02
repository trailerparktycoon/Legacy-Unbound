#!/usr/bin/env python3
"""Saves and settings from every released version, and the check that
today's build still loads them (docs/old-saves.md).

    python3 tools/scripts/old_saves.py make v0.9.9        after a release: its files, made by its own source
    python3 tools/scripts/old_saves.py make --check [v0.9.8 ...]    make them again and compare
    python3 tools/scripts/old_saves.py lay <folder> [v0.9.8 ...]    write them out as a player's folders
    python3 tools/scripts/old_saves.py run --programs <build folder>    the check (ctest old_saves)
    python3 tools/scripts/old_saves.py --self-test        the files' format, and no release left out

src/platform/tests/old_saves/<version>.txt holds what that release leaves
in a player's folder. make takes the release's source and its decomp pin
from git into scratch/old_saves/, adds the writer to its build
(release.cmake there), builds only the save library and the generated game
code (no disc needed) and plays:

    alone     characters saved, one of them twice, as the game does offline;
              from 0.9.6 also Export saves, and what a first sync notes
    host      an online game as its host: a character played on, a new one
    guest     the same as a guest
    taken     from 0.9.6: another device's saves imported over alone's
    settings  gdl.ini as each platform's build writes it, untouched and with
              every setting changed, and what that build makes of it

The characters are made up (characters.c), so the files hold no player's
save and nothing of the game's.
"""
import argparse
import concurrent.futures
import difflib
import os
import re
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
HERE = os.path.join(ROOT, "src", "platform", "tests", "old_saves")
SCRATCH = os.path.join(ROOT, "scratch", "old_saves")
NOWINDOW = {"creationflags": 0x08000000} if os.name == "nt" else {}

SIGNATURE = 20              # Game.xsv: a SHA-1, then the character
CHARACTER = 0x2A74
LUS_HEAD, LUS_RECORD = 112, 16  # a .lus: this, then a header and a character each


def number(version):
    """v0.9.10 after v0.9.9."""
    return tuple(int(n) for n in version[1:].split("."))


def versions():
    """The releases with files here, oldest first."""
    names = [f[:-4] for f in os.listdir(HERE) if re.fullmatch(r"v\d+(\.\d+)+\.txt", f)]
    return sorted(names, key=number)


def spell(some):
    """["v0.9.0", "v0.9.1", "v0.9.2"] as "v0.9.0 to v0.9.2"."""
    every = versions()
    first = every.index(some[0])
    if len(some) > 2 and some == every[first:first + len(some)]:
        return "%s to %s" % (some[0], some[-1])
    return ", ".join(some)


# ---- the files as text ----
#
# file <path> <size>              bytes, 0 where no line says otherwise
# + <at> <file> <from> <count>    the same bytes as another file's
# <at, hex> <bytes, hex>
# text <path> [<file>]            lines, or another file's with some replaced:
# @<line> <count>                 these lines of it (from 0) by the ones that follow
# |<line>                         a \ at the end is there to keep a space before it
# same <path> <file>
#
# A <file> is <version>/<path>, one before it here or in an earlier
# version's.

def decode(version, text, known):
    """known gets <version>/<path>: bytes for each file in text."""
    path = data = lines = None
    at = shift = 0  # where the next | line goes; how far the lines before moved the rest

    def done():
        if path and lines is not None:
            known[path] = "".join(s + "\n" for s in lines).encode()
        elif path:
            known[path] = bytes(data)

    for line in text.splitlines():
        word, _, rest = line.partition(" ")
        if line.startswith("|"):
            line = line[1:]
            lines.insert(at, line[:-1] if line.endswith("\\") else line)
            at += 1
            shift += 1
        elif line.startswith("@"):
            at, count = int(word[1:]) + shift, int(rest)
            del lines[at:at + count]
            shift -= count
        elif not line or line.startswith("#"):
            continue
        elif word in ("file", "text", "same"):
            done()
            what = rest.split(" ")
            path, data, lines = version + "/" + what[0], None, None
            at = shift = 0
            if word == "file":
                data = bytearray(int(what[1]))
            elif word == "same":
                data = known[what[1]]
            else:
                lines = known[what[1]].decode().splitlines() if len(what) > 1 else []
        elif word == "+":
            to, ref, start, count = rest.split(" ")
            to, start, count = int(to, 16), int(start, 16), int(count)
            data[to:to + count] = known[ref][start:start + count]
        else:
            b = bytes.fromhex(rest)
            data[int(word, 16):int(word, 16) + len(b)] = b
    done()
    return known


def read(names):
    """{<version>/<path>: bytes} for these versions, oldest first."""
    known = {}
    for v in names:
        with open(os.path.join(HERE, v + ".txt"), encoding="utf-8") as f:
            decode(v, f.read(), known)
    return known


def hexlines(at, b):
    return ["%x %s" % (at + i, b[i:i + 32].hex(" ")) for i in range(0, len(b), 32)]


def patch(at, base, b):
    """Lines that turn base into b, both at `at`."""
    out, i = [], 0
    while i < len(b):
        if base[i] == b[i]:
            i += 1
            continue
        end = i + 1  # past the last byte that differs, over short gaps
        for j in range(i, len(b)):
            if base[j] != b[j]:
                end = j + 1
            elif j - end >= 8:
                break
        out += hexlines(at + i, b[i:end])
        i = end
    return out


def characters(path, b):
    """Where the characters in a file are."""
    if re.search(r"Game\.xsv(\.bak)?$", path) and len(b) == SIGNATURE + CHARACTER:
        return [SIGNATURE]
    if path.endswith(".lus"):
        return list(range(LUS_HEAD + LUS_RECORD, len(b), LUS_RECORD + CHARACTER))
    return []


def is_text(path):
    return path.endswith((".ini", ".txt"))


def encode(version, files, known, header):
    """files ({path: bytes}) as text, over the files in known, which gets
    them too."""
    out = ["# " + line for line in header]
    for path, b in files.items():
        same = version + "/" + path
        # The same path in an earlier version first, so the line says that
        # nothing changed.
        refs = sorted((r for r in known if known[r] == b), key=lambda r: r.partition("/")[2] != path)
        if refs:
            out.append("same %s %s" % (path, refs[0]))
        elif is_text(path):
            out += encode_text(path, b, known)
        else:
            out.append("file %s %d" % (path, len(b)))
            at = 0
            for c in characters(path, b):
                out += patch(at, bytes(c - at), b[at:c])
                out += encode_character(c, b[c:c + CHARACTER], known)
                at = c + CHARACTER
            out += patch(at, bytes(len(b) - at), b[at:])
        known[same] = b
    return "\n".join(out) + "\n"


def encode_character(at, b, known):
    best = patch(at, bytes(CHARACTER), b)
    for ref, data in known.items():
        for c in characters(ref, data):
            old = data[c:c + CHARACTER]
            if sum(x != y for x, y in zip(old, b)) > 1000:
                continue
            lines = ["+ %x %s %x %d" % (at, ref, c, CHARACTER)] + patch(at, old, b)
            if len(lines) < len(best):
                best = lines
    return best


def encode_text(path, b, known):
    def shown(s):
        return "|" + s + ("\\" if s.endswith((" ", "\\")) else "")

    new = b.decode().splitlines()
    assert "".join(s + "\n" for s in new).encode() == b, path
    best = ["text " + path] + [shown(s) for s in new]
    for ref in known:
        if not is_text(ref) or os.path.basename(ref) != os.path.basename(path):
            continue
        old = known[ref].decode().splitlines()
        lines = ["text %s %s" % (path, ref)]
        for op, a, a2, c, c2 in difflib.SequenceMatcher(None, old, new, False).get_opcodes():
            if op != "equal":
                lines += ["@%d %d" % (a, a2 - a)] + [shown(s) for s in new[c:c2]]
        if len(lines) < len(best):
            best = lines
    return best


def lay(folder, files):
    """files ({path: bytes}) in folder, new, saved when they were."""
    shutil.rmtree(folder, ignore_errors=True)
    for path, b in files.items():
        to = os.path.join(folder, *path.split("/"))
        os.makedirs(os.path.dirname(to), exist_ok=True)
        with open(to, "wb") as f:
            f.write(b)
    stamp(folder)


def under(folder, files):
    """The files in folder/, by their paths in it."""
    return {p[len(folder) + 1:]: b for p, b in files.items() if p.startswith(folder + "/")}


def played_alone():
    """[(versions, {path: bytes})]: the user folders of the game played
    alone, those of the versions that leave the same one together
    (gamecheck.py loads them in the real game)."""
    known, folders = read(versions()), []
    for v in versions():
        files = {p: b for p, b in under("alone", under(v, known)).items() if p.startswith("U/")}
        same = [vs for vs, f in folders if f == files]
        if same:
            same[0].append(v)
        else:
            folders.append(([v], files))
    return folders


# ---- making a release's files ----

def tell(text):
    print("old_saves: " + text, flush=True)


def git(*args, cwd=ROOT):
    return subprocess.run(("git",) + args, cwd=cwd, check=True, stdout=subprocess.PIPE).stdout


def build(tag):
    """The release's source, built with the writer in it. The build folder."""
    top = os.path.join(SCRATCH, tag)
    tree, out = os.path.join(top, "tree"), os.path.join(top, "build")
    port = git("rev-parse", tag + "^{commit}").decode().strip()
    decomp = git("ls-tree", tag, "decomp").decode().split()[2]
    if not os.path.isdir(tree):
        for args, cwd, to in ((("archive", port), ROOT, tree),
                              (("archive", decomp), os.path.join(ROOT, "decomp"), os.path.join(tree, "decomp"))):
            os.makedirs(to, exist_ok=True)
            subprocess.run(["tar", "-x", "-f", "-", "-C", to], input=git(*args, cwd=cwd), check=True)
        # From 0.9.9 on a release has this check itself, whose programs have the
        # same names as the writer's.
        own = os.path.join(tree, "src", "platform", "tests", "old_saves", "CMakeLists.txt")
        if os.path.exists(own):
            open(own, "w").close()
    steps = [["cmake", "-S", tree, "-B", out, "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
              "-DGDL_NET_BUILD=%s/%s" % (port[:10], decomp[:10]),
              "-DCMAKE_PROJECT_INCLUDE=" + os.path.join(HERE, "release.cmake").replace(os.sep, "/")]]
    if shutil.which("ninja") and not os.path.isdir(out):
        steps[0] += ["-G", "Ninja"]
    steps.append(["cmake", "--build", out, "--parallel", str(os.cpu_count() or 2), "--target", "old_play"]
                 + ["old_settings_" + p for p in PLATFORMS])
    for s in steps:
        p = subprocess.run(s, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
        if p.returncode:
            sys.exit(p.stdout[-6000:] + "\nold_saves: %s doesn't build here" % tag)
    return out, port, decomp


PLATFORMS = ("pc", "mac", "switch", "android")
SAVED = 1796860800  # 2026-12-10 00:00:00 UTC; play.c's clock says noon


def program(folder, name):
    return os.path.join(folder, name + (".exe" if os.name == "nt" else ""))


def quiet_env(**more):
    """No window, no sound and none of the caller's GDL_ settings."""
    env = {k: v for k, v in os.environ.items() if not k.startswith("GDL_")}
    env.update(SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", TZ="UTC", **more)
    return env


def stamp(folder):
    """Every save's time by its slot, whenever this runs: the online store
    and the saves files go by them."""
    for d, dirs, names in os.walk(folder, topdown=False):
        slot = re.search(r"0{10}3([0-7])$", d)
        t = SAVED + 3600 * (int(slot.group(1)) if slot else 0)
        for p in [os.path.join(d, n) for n in names] + [d]:
            os.utime(p, (t, t))


def play(out, top):
    """The scenes, in folders under top."""
    def run(name, *scene):
        user = os.path.join(top, name)
        os.makedirs(user, exist_ok=True)
        p = subprocess.run([program(out, "old_play")] + list(scene), env=quiet_env(GDL_USER_DIR=user, GDL_HEADLESS="1"),
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
        if p.returncode not in (0, 2):
            sys.exit(p.stdout + "old_saves: %s went wrong" % " ".join(scene))
        stamp(user)
        return p.returncode == 0

    def copy(name, to):
        shutil.copytree(os.path.join(top, name), os.path.join(top, to))
        stamp(os.path.join(top, to))

    run("first", "first")
    for name, scene in (("alone", "again"), ("host", "host"), ("guest", "guest")):
        copy("first", name)
        run(name, scene)
    names = ["alone", "host", "guest"]
    copy("host", "other")
    if run("other", "export"):
        copy("alone", "taken")
        sent = [f for f in os.listdir(os.path.join(top, "other")) if f.endswith(".lus")]
        run("taken", "import", os.path.join(top, "other", sent[0]))
        run("taken", "synced", "2")
        run("alone", "export")
        run("alone", "synced", "1")
        names.append("taken")
    return names


def used(text):
    """What a build made of its settings (settings.c read)."""
    return text[text.index("[used]\n") + 7:]


def settings(out, top, platforms):
    names = []
    for p in platforms:
        exe = program(out, "old_settings_" + p)
        for kind in ("new", "changed"):
            name = "settings/%s-%s" % (p, kind)
            folder = os.path.join(top, *name.split("/"))
            os.makedirs(folder)
            ini, dump = os.path.join(folder, "gdl.ini"), os.path.join(folder, "used.txt")
            for step in (["new"], ["change"], ["read", dump]):
                if step[0] != "change" or kind == "changed":
                    subprocess.run([exe] + step, env=quiet_env(GDL_CONFIG=ini), check=True, stderr=subprocess.DEVNULL)
            with open(dump, encoding="utf-8") as f:
                text = used(f.read())
            with open(dump, "w", encoding="utf-8", newline="\n") as f:
                f.write(text)
            names.append(name)
    return names


def files_in(top, names):
    files = {}
    for name in names:
        paths = [os.path.join(d, f) for d, _, fs in os.walk(os.path.join(top, *name.split("/"))) for f in fs]
        for path in sorted(paths):
            with open(path, "rb") as f:
                files[os.path.relpath(path, top).replace(os.sep, "/")] = f.read()
    return files


def make(tag, known):
    """The text of <tag>.txt, over the earlier versions' files in known."""
    out, port, decomp = build(tag)
    top = os.path.join(SCRATCH, tag, "play")
    shutil.rmtree(top, ignore_errors=True)
    with open(os.path.join(SCRATCH, tag, "tree", "src", "platform", "sdl", "config.c"), encoding="utf-8") as f:
        android = "__ANDROID__" in f.read()  # released from 0.9.5 on
    names = play(out, top) + settings(out, top, PLATFORMS if android else PLATFORMS[:-1])
    return encode(tag, files_in(top, names), known, [
        "What %s (%s, decomp %s) leaves in a player's folder." % (tag, port[:10], decomp[:10]),
        "Made by tools/scripts/old_saves.py from that release's own source with made-up",
        "characters: no player's save, nothing of the game's. Never edited by hand:",
        "`old_saves.py make %s` writes the same again (docs/old-saves.md)." % tag])


def cmd_make(tags, check):
    if os.name == "nt":
        sys.exit("old_saves: make runs on the Mac or Linux (the files are the same)")
    bad = 0
    for tag in sorted(tags or versions(), key=number):
        text = make(tag, read([v for v in versions() if number(v) < number(tag)]))
        path = os.path.join(HERE, tag + ".txt")
        have = None
        if os.path.exists(path):
            with open(path, encoding="utf-8") as f:
                have = f.read()
        if not check:
            with open(path, "w", encoding="utf-8", newline="\n") as f:
                f.write(text)
        same = have == text
        bad += check and not same
        tell("%s: %s (%d KB)" % (tag, "as it was" if same else "differs" if check else "written", len(text) // 1024))
    return 1 if bad else 0


# ---- the check ----

# How today's game starts with a folder of saves (load.c).
STARTS = ("alone", "host", "guest", "moved", "cut_off", "deleted")
CUT_BEFORE = "v0.9.9"       # releases that cut characters online and in saves files

# What a new version changes in a settings file on purpose: in files from
# before <version>, on <platforms>, <setting>, from one value to another
# (None: any, and no longer a setting).
CHANGES = [
    ("v0.9.3", PLATFORMS, "update.mode", None, None),
    # Android showed the Xbox buttons before auto could tell pads apart.
    ("v0.9.6", ("android",), "controller.glyphs", "xbox", "auto"),
]


def start(exe, args, **env):
    """What it said when it failed, a line each."""
    p = subprocess.run([exe] + args, env=quiet_env(**env), stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       timeout=60, **NOWINDOW)
    said = p.stdout.decode("utf-8", "replace").splitlines()
    return (said if p.returncode == 1 and said else said + ["exit code %d" % p.returncode]) if p.returncode else []


def check_saves(programs, work, scene, cut, files):
    """A scene's folder, started every way. What went wrong, a line each."""
    bad = []
    for how in STARTS:
        user = os.path.join(work, how)
        lay(user, files)
        bad += ["%s: %s" % (how, line) for line in
                start(program(programs, "old_load"), [scene, how, "cut" if cut else "whole"], GDL_USER_DIR=user,
                      GDL_HEADLESS="1")]
    return bad


def ini(text):
    """{section.key: value} of a gdl.ini, or of settings.c's list."""
    out, section = {}, ""
    for line in text.splitlines():
        line = line.strip()
        if line.startswith("["):
            section = line[1:].partition("]")[0] + "."
        elif line and line[0] not in "#;":
            key, _, value = line.partition("=")
            out[section + key.strip()] = value.strip()
    return out


def check_settings(programs, work, platform, changed, old, was):
    """A gdl.ini, old, started twice: every setting in it is kept, there and
    in use, and gives what it gave the release (was). What went wrong."""
    os.makedirs(work, exist_ok=True)
    path, bad, runs = os.path.join(work, "gdl.ini"), [], []
    with open(path, "wb") as f:
        f.write(old)
    for name in ("first.txt", "second.txt"):
        dump = os.path.join(work, name)
        said = start(program(programs, "old_settings_" + platform), ["read", dump], GDL_CONFIG=path)
        if said:
            return said
        with open(dump, encoding="utf-8") as d, open(path, "rb") as f:
            runs.append((d.read(), f.read()))
    if runs[0] != runs[1]:
        bad.append("a second start changes the settings again")
    dump, text = runs[0]
    now, file = ini(dump[:dump.index("[used]\n")].replace("[settings]\n", "")), ini(text.decode())
    for key, value in ini(old.decode()).items():
        if key == "settings.version":
            continue
        for k, before, after in changed:
            if k == key and before in (None, value):
                value = after
        if value is None:       # its line may stay in the file: nothing reads it
            file.pop(key, None)
        for what, have in (("in use", now), ("in the file", file)):
            if have.get(key) != value:
                bad.append("%s is %s %s, not %s" % (key, have.get(key), what, value))
    gives = ini(used(dump))
    for key, value in ini(was.decode()).items():
        if gives.get(key) != value:
            bad.append("%s = %s, was %s" % (key, gives.get(key), value))
    return bad


def run(programs, work, only):
    """Every release's files in today's build. 0 when they all load."""
    known = read(versions())
    jobs = {}               # the same files under the same rules: checked once
    for v in only or versions():
        mine = under(v, known)

        def add(name, *job):
            jobs.setdefault(repr(job), (job, []))[1].append((v, name))

        for scene in sorted({p.partition("/")[0] for p in mine} - {"settings"}):
            add(scene, check_saves, scene, number(v) < number(CUT_BEFORE), under(scene, mine))
        for name in sorted({p.split("/")[1] for p in mine if p.startswith("settings/")}):
            platform = name.partition("-")[0]
            old, was = (mine["settings/%s/%s" % (name, f)] for f in ("gdl.ini", "used.txt"))
            changed = [c[2:] for c in CHANGES if number(v) < number(c[0]) and platform in c[1]]
            add(name + " settings", check_settings, platform, changed, old, was)
            if platform == "pc":
                add(name + " settings, as Windows writes them", check_settings, platform, changed,
                    old.replace(b"\n", b"\r\n"), was)
    shutil.rmtree(work, ignore_errors=True)
    bad = 0
    with concurrent.futures.ThreadPoolExecutor(min(4, os.cpu_count() or 1)) as pool:
        running = [(whose, pool.submit(job[0], programs, os.path.join(work, str(i)), *job[1:]))
                   for i, (job, whose) in enumerate(jobs.values())]
        for whose, result in running:
            for line in result.result():
                tell("%s, %s: %s" % (spell([v for v, _ in whose]), whose[0][1], line))
                bad += 1
    if bad:
        tell("FAIL: %d things don't load as they were saved (docs/old-saves.md)" % bad)
        return 1
    shutil.rmtree(work, ignore_errors=True)
    tell("PASS (%s: %d folders and settings files, %d different ones)" % (
        spell(only or versions()), sum(len(whose) for whose, _ in running), len(running)))
    return 0


def left_out(changelog, have):
    """The releases in CHANGELOG.md with no files here. The newest may still
    be on its way out: its files need its tag."""
    names = re.findall(r"^## (v\d+(?:\.\d+)+)", changelog, re.M)
    return [v for v in sorted(names, key=number)[:-1] if v not in have]


def self_test():
    known = {}
    for v in versions():
        with open(os.path.join(HERE, v + ".txt"), encoding="utf-8") as f:
            text = f.read()
        before = dict(known)
        files = under(v, decode(v, text, known))
        header = [line[2:] for line in text.splitlines() if line.startswith("# ")]
        assert encode(v, files, before, header) == text, v + ".txt isn't as `make` writes it"
    assert left_out("## Unreleased\n## v0.9.10 (beta)\n## v0.9.9 (beta hotfix)\n## v0.9.8\n",
                    ["v0.9.8"]) == ["v0.9.9"]
    changelog = os.path.join(ROOT, "CHANGELOG.md")
    missing = []
    if os.path.exists(changelog):       # the public repository has none
        with open(changelog, encoding="utf-8") as f:
            missing = left_out(f.read(), versions())
    if missing:
        tell("%s is released and its saves aren't checked yet: python3 tools/scripts/old_saves.py make %s "
             "(docs/old-saves.md)" % (missing[0], " ".join(missing)))
        return 1
    print("old_saves self-test: PASS")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd")
    p = sub.add_parser("make")
    p.add_argument("tags", nargs="*")
    p.add_argument("--check", action="store_true")
    p = sub.add_parser("lay")
    p.add_argument("folder")
    p.add_argument("versions", nargs="*")
    p = sub.add_parser("run")
    p.add_argument("--programs", required=True, help="where old_load and old_settings_* are")
    p.add_argument("--work", default=os.path.join(SCRATCH, "run"))
    p.add_argument("versions", nargs="*")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    if a.cmd == "make":
        if not a.tags and not a.check:
            sys.exit("old_saves: make which release?")
        return cmd_make(a.tags, a.check)
    if a.cmd == "lay":
        known = read(versions())
        for v in a.versions or versions():
            lay(os.path.join(a.folder, v), under(v, known))
            tell("%s in %s" % (v, os.path.join(a.folder, v)))
        return 0
    if a.cmd == "run":
        return run(os.path.abspath(a.programs), os.path.abspath(a.work), a.versions)
    ap.print_help()
    return 2


if __name__ == "__main__":
    sys.exit(main())
