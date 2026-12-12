#!/usr/bin/env python3
"""A hotfix release from a release branch (docs/hotfix.md).

    python tools/hotfix.py start --from release/beta-1 --version 0.9.1 [--worktree DIR]
    python tools/hotfix.py pick <sha> [<sha> ...]
    python tools/hotfix.py finish
    python tools/hotfix.py --self-test

start makes branch hotfix/<version> from the release branch (origin's copy
when there is one), in this checkout or in a new worktree. pick
cherry-picks commits that are already on main onto it with -x, so each
carries "(cherry picked from commit ...)", and refuses merge commits,
commits that aren't on main, and commits already picked. finish checks the
branch (clean tree, every commit since the release branch picked from
main, so nothing needs merging back), and prints the version's configure,
build and tools/release.py commands for each platform.

The version is not a file in the tree: each build takes it as
-DGDL_VERSION=<version> on its configure line (CMakeLists.txt), and
release.py checks every binary carries it. So the "bump" is those configure
lines, which finish prints with the version filled in, for build folders
of their own.

Nothing here pushes, tags or publishes. finish prints the push of the
branch and release.py's dry run;
release.py --publish (a draft) and tagging stay steps the maintainers take.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PREFIX = "hotfix/"


class HotfixError(Exception):
    pass


def git_exe():
    """Native git on Windows: the PC's PATH has devkitPro's MSYS git first,
    which writes MSYS paths into worktree files."""
    if os.environ.get("GIT"):
        return os.environ["GIT"]
    if os.name == "nt":
        p = r"C:\Program Files\Git\cmd\git.exe"
        if os.path.isfile(p):
            return p
    return shutil.which("git") or "git"


class Repo:
    def __init__(self, path):
        self.path = path
        self.exe = git_exe()

    def run(self, *args, check=True):
        p = subprocess.run([self.exe, "-C", self.path] + list(args), capture_output=True, text=True)
        if check and p.returncode:
            raise HotfixError("git %s failed:\n%s" % (" ".join(args), (p.stdout + p.stderr).strip()))
        return p

    def out(self, *args):
        return self.run(*args).stdout.strip()

    def ok(self, *args):
        return self.run(*args, check=False).returncode == 0

    def has_ref(self, ref):
        return self.ok("rev-parse", "--verify", "--quiet", ref + "^{commit}")

    def branch(self):
        return self.run("symbolic-ref", "--short", "-q", "HEAD", check=False).stdout.strip()

    def dirty(self):
        return self.out("status", "--porcelain", "--untracked-files=no")

    def has_remote(self):
        return "origin" in self.out("remote").split()


def version_ok(v):
    return re.fullmatch(r"\d+(\.\d+){0,3}", v) is not None


def vkey(v):
    return tuple(int(x) for x in v.split("."))


def clean_version(v):
    v = re.sub(r"^[vV]", "", v or "")
    if not version_ok(v):
        raise HotfixError("--version must be dotted integers (0.9.1), not %r" % v)
    return v


def released_versions(repo):
    """Versions with a v<version> tag here (fetched tags included)."""
    out = []
    for t in repo.out("tag", "--list", "v*").split():
        if version_ok(t[1:]):
            out.append(t[1:])
    return sorted(out, key=vkey)


def config_key(branch, key):
    return "branch.%s.hotfix%s" % (branch, key)


def main_ref(repo):
    for r in ("origin/main", "main"):
        if repo.has_ref(r):
            return r
    raise HotfixError("no main or origin/main to pick from")


def cmd_start(repo, a):
    version = clean_version(a.version)
    if repo.has_remote() and not a.no_fetch:
        repo.run("fetch", "origin")
    src = a.from_branch
    base = None
    for r in ("origin/" + src, src):
        if repo.has_ref(r):
            base = r
            break
    if not base:
        raise HotfixError("no release branch %s (or origin/%s)" % (src, src))
    name = PREFIX + version
    if repo.has_ref("refs/heads/" + name) or repo.has_ref("origin/" + name):
        raise HotfixError("%s already exists; finish or pick onto it instead" % name)
    if repo.has_ref("refs/tags/v" + version):
        raise HotfixError("v%s is already tagged: a hotfix needs a new version" % version)
    done = released_versions(repo)
    if done and vkey(version) <= vkey(done[-1]):
        raise HotfixError("%s isn't above the last tagged release v%s" % (version, done[-1]))
    if a.worktree:
        wt = os.path.abspath(a.worktree)
        if os.path.exists(wt):
            raise HotfixError("%s already exists" % wt)
        repo.run("worktree", "add", "--no-track", "-b", name, wt, base)
        repo.run("-C", wt, "submodule", "update", "--init")
        where = wt
    else:
        if repo.dirty():
            raise HotfixError("this checkout has uncommitted changes; commit them, or use --worktree")
        repo.run("switch", "--no-track", "-c", name, base)
        repo.run("submodule", "update", "--init")
        where = repo.path
    repo.run("config", config_key(name, "from"), src)
    repo.run("config", config_key(name, "base"), repo.out("rev-parse", base))
    print("hotfix: %s from %s (%s) in %s" % (name, base, repo.out("rev-parse", "--short", base), where))
    print("next: python tools/hotfix.py pick <sha> ... (commits already on main), then finish")
    return 0


def current_hotfix(repo):
    b = repo.branch()
    if not b.startswith(PREFIX):
        raise HotfixError("not on a %s<version> branch (on %s)" % (PREFIX, b or "a detached HEAD"))
    base = repo.run("config", "--get", config_key(b, "base"), check=False).stdout.strip()
    src = repo.run("config", "--get", config_key(b, "from"), check=False).stdout.strip()
    if not base:
        raise HotfixError("%s wasn't made by hotfix.py start (no %s in git config)" % (b, config_key(b, "base")))
    return b, b[len(PREFIX):], base, src


def picked(repo, base):
    """sha picked from -> commit on the hotfix branch, for base..HEAD."""
    out = {}
    log = repo.out("log", "--format=%H%x00%B%x01", base + "..HEAD")
    for rec in filter(None, (r.strip() for r in log.split("\x01"))):
        h, body = rec.split("\x00", 1)
        for m in re.finditer(r"\(cherry picked from commit ([0-9a-f]{40})\)", body):
            out[m.group(1)] = h
    return out


def cmd_pick(repo, a):
    b, _, base, _ = current_hotfix(repo)
    if repo.dirty():
        raise HotfixError("uncommitted changes; commit or finish the last pick first")
    if repo.has_remote() and not a.no_fetch:
        repo.run("fetch", "origin", "main")
    main = main_ref(repo)
    already = picked(repo, base)
    shas = []
    for s in a.shas:
        if not repo.has_ref(s):
            raise HotfixError("no commit %s" % s)
        full = repo.out("rev-parse", s + "^{commit}")
        parents = repo.out("rev-list", "--parents", "-n", "1", full).split()[1:]
        if len(parents) > 1:
            raise HotfixError("%s is a merge commit: pick the commits it brought in (main squash-merges, "
                              "so its PRs are single commits)" % full[:10])
        if not repo.ok("merge-base", "--is-ancestor", full, main):
            raise HotfixError("%s isn't on %s: land the fix on main first, then pick it" % (full[:10], main))
        if repo.ok("merge-base", "--is-ancestor", full, "HEAD"):
            raise HotfixError("%s is already in %s" % (full[:10], b))
        if full in already:
            raise HotfixError("%s was already picked (as %s)" % (full[:10], already[full][:10]))
        shas.append(full)
    for full in shas:
        p = repo.run("cherry-pick", "-x", full, check=False)
        if p.returncode:
            raise HotfixError("cherry-pick of %s stopped:\n%s\nresolve it, then `git cherry-pick --continue` "
                              "(the -x line stays), or `git cherry-pick --abort`" % (
                                  full[:10], (p.stdout + p.stderr).strip()))
        print("picked %s %s" % (full[:10], repo.out("log", "-1", "--format=%s", full)))
        sub = repo.out("diff-tree", "--no-commit-id", "-r", "--name-only", full)
        if "decomp" in sub.split():
            print("  note: it moves the decomp pin; run `git submodule update` before building")
    return 0


def merge_back(repo, base, main):
    """Commits in base..HEAD with nothing equivalent on main: each must say
    which main commit it was picked from, or match one by patch id."""
    lines = repo.out("cherry", main, "HEAD", base).splitlines()
    unmatched = [ln.split()[1] for ln in lines if ln.startswith("+ ")]
    froms = picked(repo, base)
    by_commit = {v: k for k, v in froms.items()}
    missing = []
    for h in unmatched:
        src = by_commit.get(h)
        if src and repo.ok("merge-base", "--is-ancestor", src, main):
            continue                    # picked from main, the patch changed resolving a conflict
        missing.append(h)
    return missing


def build_commands(version, root):
    v = version
    nx = "build/nx-%s" % v
    pc = "build/pc64-%s" % v
    return [
        ("PC (PowerShell, VS 2022; quote the -D: PowerShell 5.1 cuts it at the first dot)", [
            'cmake -S . -B %s -G "Visual Studio 17 2022" -A x64 -DGDL_GAME_C=ON -DGDL_DATA_AT_RUNTIME=ON '
            '"-DGDL_VERSION=%s"' % (pc, v),
            "cmake --build %s --config RelWithDebInfo --target gdl gdl_launcher -- /m:4" % pc]),
        ("Switch (devkitPro's MSYS shell, docs/switch.md)", [
            'cmake -S . -B %s -G "Unix Makefiles" -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake '
            "-DCMAKE_BUILD_TYPE=Release -DCMAKE_DEPENDS_USE_COMPILER=OFF -DPython3_EXECUTABLE=<native python> "
            "-DGDL_DATA_AT_RUNTIME=ON -DGDL_VERSION=%s" % (nx, v),
            "cmake --build %s --parallel 4" % nx]),
        ("Linux (Linux or WSL, docs/linux.md)", [
            "python3 tools/scripts/linux_sysroot.py --configure ~/gdl-linux/build-%s -- -DGDL_VERSION=%s" % (v, v),
            "PATH=~/gdl-linux/sysroot/usr/bin:$PATH cmake --build ~/gdl-linux/build-%s -j8" % v,
            "python3 tools/scripts/package_linux.py --build ~/gdl-linux/build-%s --out ~/gdl-linux/dist-%s" % (v, v)]),
        ("Mac (on the Mac, docs/macos.md; the dSYMs before package_macos.py strips its copies)", [
            "cmake -S . -B build/mac-%s -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DGDL_GAME_C=ON "
            "-DGDL_DATA_AT_RUNTIME=ON -DGDL_FETCH_SDL2=ON -DGDL_VERSION=%s" % (v, v),
            "ninja -C build/mac-%s" % v,
            "dsymutil build/mac-%s/gdl -o build/mac-%s/gdl.dSYM && dsymutil build/mac-%s/gdl-launcher -o "
            "build/mac-%s/gdl-launcher.dSYM" % (v, v, v, v),
            "python3 tools/scripts/package_macos.py --build build/mac-%s" % v]),
        ("Stage it (a dry run; symbols go to build/symbols/%s, docs/symbols.md)" % v, [
            "python tools/release.py --version %s --pc-dir %s --switch-dir %s "
            "--linux-tarball <dist-%s>\\legacy-unbound-linux-x86_64.tar.gz --linux-dir <build-%s> "
            "--mac-zip <the Mac's build/dist>\\legacy-unbound-macos-arm64.zip "
            "--mac-dsym <build/mac-%s>\\gdl.dSYM --mac-dsym <build/mac-%s>\\gdl-launcher.dSYM"
            % (v, pc, nx, v, v, v, v)]),
    ]


def cmd_finish(repo, a):
    b, version, base, src = current_hotfix(repo)
    if repo.dirty():
        raise HotfixError("uncommitted changes in %s" % repo.path)
    if repo.ok("rev-parse", "--verify", "--quiet", "CHERRY_PICK_HEAD"):
        raise HotfixError("a cherry-pick is still in progress")
    if repo.has_remote() and not a.no_fetch:
        repo.run("fetch", "origin")
    if repo.has_ref("refs/tags/v" + version):
        raise HotfixError("v%s is already tagged" % version)
    main = main_ref(repo)
    count = int(repo.out("rev-list", "--count", base + "..HEAD"))
    if count == 0:
        raise HotfixError("nothing picked onto %s yet" % b)
    missing = merge_back(repo, base, main)
    if missing:
        raise HotfixError("merge-back check: these commits are on %s but not on %s; land each on main "
                          "first (a PR), then pick it here in place of the local commit:\n  %s" % (
                              b, main, "\n  ".join(repo.out("log", "-1", "--format=%h %s", h) for h in missing)))
    sub = repo.run("submodule", "status", check=False).stdout
    if re.search(r"^[-+U]", sub, re.M):
        raise HotfixError("the decomp submodule isn't at the branch's pin (git submodule update):\n" + sub)
    print("hotfix %s: %d commit(s) on %s since %s, every one on %s (merge-back check: nothing to merge back)"
          % (version, count, src or "the release branch", base[:10], main))
    for line in repo.run("log", "--format=  %h %s", "--reverse", base + "..HEAD").stdout.splitlines():
        print(line)
    print("\nThe version is the configure line's -DGDL_VERSION=%s (no file in the tree holds it). "
          "From %s:" % (version, repo.path))
    for title, cmds in build_commands(version, repo.path):
        print("\n# " + title)
        for c in cmds:
            print(c)
    print("\n# Then, by hand: push the branch (git push -u origin %s), try the staged builds, and "
          "release.py --publish for the draft. hotfix.py pushes, tags and publishes nothing." % b)
    return 0


def self_test():
    """A throwaway repo: main with fixes, a release branch, a hotfix
    started, picks (good, merge, off-main, twice), and finish with and
    without a commit that isn't on main."""
    tmp = tempfile.mkdtemp(prefix="gdl-hotfix-test-")
    try:
        r = Repo(os.path.join(tmp, "r"))
        os.makedirs(r.path)
        r.run("init", "-q", "-b", "main")
        r.run("config", "user.name", "trailerparktycoon")
        r.run("config", "user.email", "trailerparktycoon@gmail.com")
        r.run("config", "commit.gpgsign", "false")

        def commit(name, text, msg):
            with open(os.path.join(r.path, name), "w") as f:
                f.write(text)
            r.run("add", name)
            r.run("commit", "-q", "-m", msg)
            return r.out("rev-parse", "HEAD")

        commit("a.txt", "one\n", "base")
        r.run("branch", "release/beta-1")
        fix1 = commit("b.txt", "fix 1\n", "fix 1")
        commit("c.txt", "feature\n", "a feature, not for the hotfix")
        fix2 = commit("a.txt", "one\ntwo\n", "fix 2")
        r.run("switch", "-q", "-c", "side", "main~1")
        commit("d.txt", "side\n", "side work")
        r.run("switch", "-q", "main")
        r.run("merge", "-q", "--no-ff", "-m", "merge side", "side")
        merge = r.out("rev-parse", "HEAD")
        r.run("switch", "-q", "-c", "elsewhere", "release/beta-1")
        off = commit("e.txt", "off main\n", "not on main")
        r.run("switch", "-q", "main")

        ns = lambda **kw: argparse.Namespace(**dict(dict(no_fetch=True, worktree=None), **kw))

        def refused(why, f, n):
            try:
                f(r, n)
            except HotfixError as e:
                print("refused as it should: %s" % str(e).splitlines()[0])
                return
            raise AssertionError("not refused: " + why)

        refused("a bad version", cmd_start, ns(from_branch="release/beta-1", version="0.9.x"))
        refused("a missing release branch", cmd_start, ns(from_branch="release/none", version="0.9.1"))
        r.run("tag", "v0.9.0", "release/beta-1")
        refused("a version not above the last tag", cmd_start, ns(from_branch="release/beta-1", version="0.9.0"))
        assert cmd_start(r, ns(from_branch="release/beta-1", version="0.9.1")) == 0
        assert r.branch() == "hotfix/0.9.1"
        refused("starting it twice", cmd_start, ns(from_branch="release/beta-1", version="0.9.1"))
        refused("finish with nothing picked", cmd_finish, ns())
        refused("a merge commit", cmd_pick, ns(shas=[merge]))
        refused("a commit not on main", cmd_pick, ns(shas=[off]))
        assert cmd_pick(r, ns(shas=[fix1, fix2])) == 0
        body = r.out("log", "-1", "--format=%B")
        assert "(cherry picked from commit %s)" % fix2 in body, body
        assert not os.path.exists(os.path.join(r.path, "c.txt"))
        refused("picking it twice", cmd_pick, ns(shas=[fix1]))
        assert cmd_finish(r, ns()) == 0
        commit("f.txt", "local\n", "a fix made only on the hotfix branch")
        refused("a commit that isn't on main (merge-back)", cmd_finish, ns())
        r.run("switch", "-q", "main")
        refused("pick off a hotfix branch", cmd_pick, ns(shas=[fix1]))
        print("hotfix.py self-test: PASS")
        return 0
    except (AssertionError, HotfixError) as e:
        print("hotfix.py self-test: FAIL %s" % e)
        return 1
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--self-test", action="store_true")
    ap.add_argument("-C", dest="repo", default=os.getcwd(), help="the checkout (default: the current folder)")
    sp = ap.add_subparsers(dest="cmd")
    s = sp.add_parser("start", help="branch hotfix/<version> from a release branch")
    s.add_argument("--from", dest="from_branch", required=True, help="the release branch, e.g. release/beta-1")
    s.add_argument("--version", required=True)
    s.add_argument("--worktree", help="make the branch in a new worktree at this path")
    s.add_argument("--no-fetch", action="store_true")
    p = sp.add_parser("pick", help="cherry-pick -x commits from main")
    p.add_argument("shas", nargs="+")
    p.add_argument("--no-fetch", action="store_true")
    f = sp.add_parser("finish", help="check the branch and print the build and release commands")
    f.add_argument("--no-fetch", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    if not a.cmd:
        ap.error("start, pick or finish")
    repo = Repo(os.path.abspath(a.repo))
    try:
        return {"start": cmd_start, "pick": cmd_pick, "finish": cmd_finish}[a.cmd](repo, a)
    except HotfixError as e:
        print("hotfix: " + str(e), file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
