#!/usr/bin/env python3
"""Stop a worktree's Gradle daemons, then remove the worktree.

    python tools/scripts/worktree_clean.py ~/repos/gdl-port-wt/<topic> --remove
    python tools/scripts/worktree_clean.py ~/repos/gdl-port-wt/<topic>      (daemons only)
    python tools/scripts/worktree_clean.py --self-test

tools/scripts/android.py downloads Gradle into the worktree's build/gradle,
and the daemon a build there starts runs from that folder. Gradle hands any
build of the same version to an idle daemon, whichever worktree it came
from, so once the worktree is deleted the next Android build that reaches
its daemon fails (NoSuchFileException; CI builds now pass --no-daemon).
This stops the Gradle daemons running from inside the worktree first: only
those, never another worktree's or the CI runner's, which `gradle --stop`
(every daemon of the version) would kill mid-build. It works on macOS,
Linux and Windows. Stopping them is best-effort: a failure there is
printed and the cleanup goes on.

--remove then removes the worktree. Every check comes first, and any
that fails stops it with exit 1, saying why, with nothing removed: the
main checkout, a folder inside a worktree, or a locked worktree; and,
without --force, any work that isn't saved anywhere else: changes or
untracked files in the worktree, and in each submodule changes, commits
on no remote (on a branch or a detached HEAD) or a stash. Commit and push
them first, or pass --force to drop them.

git won't remove a worktree holding submodules (decomp), so their
checkouts, then their git folders under the main .git's
worktrees/<name>/modules/, are moved aside, then `git worktree remove`
runs. If git refuses, they're put back as they were; once it has removed
the worktree, they're deleted. Not `submodule deinit`: it drops the
submodule from the .git/config every worktree shares, which uninitialises
it in the main checkout and the other worktrees too.
"""
import argparse
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile

WINDOWS = os.name == "nt"


def norm(path):
    p = path.replace("\\", "/").rstrip("/")
    return p.lower() if WINDOWS else p


def processes():
    """[(pid, command line)] of the running Java processes."""
    if WINDOWS:
        ps = ("Get-CimInstance Win32_Process -Filter \"Name='java.exe' OR Name='javaw.exe'\" | "
              "ForEach-Object { \"$($_.ProcessId) $($_.CommandLine)\" }")
        out = subprocess.run(["powershell", "-NoProfile", "-Command", ps], capture_output=True, text=True,
                             errors="replace").stdout
    else:
        out = subprocess.run(["ps", "-axww", "-o", "pid=,command="], capture_output=True, text=True,
                             errors="replace").stdout
    procs = []
    for line in out.splitlines():
        pid, _, cmd = line.strip().partition(" ")
        if pid.isdigit():
            procs.append((int(pid), cmd.strip()))
    return procs


def daemons_in(worktree, procs):
    """The pids of the Gradle daemons in procs running from inside worktree
    (its Gradle on their classpath)."""
    root = norm(worktree) + "/"
    found = []
    for pid, cmd in procs:
        # The daemon's own Java process, never a shell or tool whose command
        # line only mentions it.
        exe = cmd.strip('"').split('"')[0].split(" ")[0] if cmd.startswith('"') else cmd.split(" ")[0]
        if os.path.basename(exe.replace("\\", "/")).lower() not in ("java", "java.exe", "javaw.exe") or \
                "org.gradle.launcher.daemon.bootstrap.GradleDaemon" not in cmd:
            continue
        c = cmd.replace("\\", "/")
        if root in (c.lower() if WINDOWS else c):
            found.append(pid)
    return found


def stop(pid):
    if WINDOWS:
        subprocess.run(["taskkill", "/PID", str(pid), "/T", "/F"], capture_output=True)
    else:
        os.kill(pid, signal.SIGTERM)


def stop_daemons(worktree):
    """Stops the worktree's Gradle daemons; never raises. The count stopped."""
    try:
        pids = daemons_in(worktree, processes())
    except Exception as e:  # noqa: BLE001 - best-effort, never fails the cleanup
        print("worktree_clean: couldn't list processes (%s); Gradle daemons left running" % e)
        return 0
    n = 0
    for pid in pids:
        try:
            stop(pid)
            n += 1
            print("worktree_clean: stopped Gradle daemon %d" % pid)
        except Exception as e:  # noqa: BLE001
            print("worktree_clean: couldn't stop Gradle daemon %d (%s)" % (pid, e))
    return n


class Refused(Exception):
    pass


def git(*args, cwd=None, env=None):
    """Runs git; raises Refused, with its output, when it fails."""
    p = subprocess.run(["git"] + list(args), cwd=cwd, env=env, capture_output=True, text=True, errors="replace")
    if p.returncode:
        raise Refused("git %s: exit %d\n%s" % (" ".join(args), p.returncode, (p.stdout + p.stderr).strip()))
    return p.stdout


def native(path):
    """A path git printed, as this Python names it. An MSYS or Cygwin git
    (devkitPro's, first on PATH) prints /c/... or MSYS home-folder paths on
    Windows: its own cygpath, beside it, turns that into C:\\..., else
    /x/... is read as drive x."""
    if not WINDOWS or not path.startswith("/"):
        return path
    exe = shutil.which("git")
    for cyg in ([os.path.join(os.path.dirname(exe), "cygpath.exe")] if exe else []) + [shutil.which("cygpath")]:
        if cyg and os.path.isfile(cyg):
            p = subprocess.run([cyg, "-w", path], capture_output=True, text=True, errors="replace")
            if p.returncode == 0 and p.stdout.strip():
                return p.stdout.strip()
    m = re.match(r"^/([A-Za-z])(/.*)?$", path)
    return (m.group(1).upper() + ":" + (m.group(2) or "/")) if m else path


def git_path(*args):
    """git's answer that is a path (rev-parse --show-toplevel and the like),
    as a native path."""
    return native(git(*args).strip())


def rmtree(path):
    """shutil.rmtree, also of git's read-only object files (Windows)."""
    def writable(func, p, _):
        os.chmod(p, 0o700)
        func(p)
    if sys.version_info >= (3, 12):
        shutil.rmtree(path, onexc=writable)
    else:
        shutil.rmtree(path, onerror=writable)


def submodules(wt):
    """The paths of the initialised submodules in worktree wt."""
    paths = []
    for line in git("-C", wt, "submodule", "status", "--recursive").splitlines():
        if line and line[0] != "-":
            paths.append(line[1:].split()[1])
    return paths


def unsaved(wt, subs):
    """What removing worktree wt would lose: its changes and untracked
    files, and each submodule's changes, commits on no remote (on a branch
    or a detached HEAD) and stash. [] when there's nothing."""
    lost = []
    for line in git("-C", wt, "status", "--porcelain", "--untracked-files=normal").splitlines():
        # A submodule checked out at another commit is the submodule's own
        # state, checked below; a staged one is the worktree's change.
        if line[3:] in subs and line[0] == " ":
            continue
        lost.append("worktree: %s" % line)
    for sub in subs:
        path = os.path.join(wt, sub)
        if git("-C", path, "status", "--porcelain", "--untracked-files=normal").strip():
            lost.append("submodule %s has changes" % sub)
        if git("-C", path, "log", "--oneline", "HEAD", "--branches", "--not", "--remotes").strip():
            lost.append("submodule %s has commits on no remote" % sub)
        if subprocess.run(["git", "-C", path, "rev-parse", "--verify", "-q", "refs/stash"],
                          capture_output=True).returncode == 0:
            lost.append("submodule %s has a stash" % sub)
    return lost


def move(src, dest, moved):
    os.rename(src, dest)
    moved.append((dest, src))


def put_back(moved):
    """Moves what move() moved back; raises Refused naming whatever it
    couldn't, and where it's kept."""
    kept = []
    for dest, src in reversed(moved):
        try:
            if os.path.isdir(src) and not os.listdir(src):
                os.rmdir(src)  # the empty folder left in its place
            os.rename(dest, src)
        except OSError as e:
            kept.append("%s is kept in %s (%s)" % (src, dest, e))
    if kept:
        raise Refused("couldn't put back what was moved aside:\n  " + "\n  ".join(kept))


def remove(wt, force=False):
    """Removes worktree wt, its submodules first; raises Refused, with what
    failed, leaving the worktree as it was.

    Every check comes before anything changes. Then the submodules'
    checkouts and git folders are only moved aside, and put back if git
    won't remove the worktree; they're deleted once it has."""
    common = git_path("-C", wt, "rev-parse", "--path-format=absolute", "--git-common-dir")
    own = git_path("-C", wt, "rev-parse", "--path-format=absolute", "--git-dir")
    if norm(os.path.abspath(own)) == norm(os.path.abspath(common)):
        raise Refused("%s is the main checkout, not a worktree" % wt)
    top = git_path("-C", wt, "rev-parse", "--show-toplevel")
    if norm(os.path.realpath(top)) != norm(os.path.realpath(wt)):
        raise Refused("%s is a folder inside worktree %s; pass the worktree itself" % (wt, top))
    if os.path.exists(os.path.join(own, "locked")):
        raise Refused("%s is locked (git worktree unlock it first)" % wt)
    subs = submodules(wt)
    if not force:
        lost = unsaved(wt, subs)
        if lost:
            raise Refused("it holds work that isn't saved anywhere else (commit and push it, or --force to "
                          "drop it):\n  " + "\n  ".join(lost))
    # Nested submodules go with the one holding them.
    outer = [s for s in subs if not any(s.startswith(o + "/") for o in subs)]
    modules = os.path.join(own, "modules")
    moved, asides = [], []
    try:
        if outer:
            asides.append(tempfile.mkdtemp(prefix=".worktree_clean-", dir=os.path.dirname(wt)))
            for i, sub in enumerate(outer):
                path = os.path.join(wt, sub)
                move(path, os.path.join(asides[-1], str(i)), moved)
                os.mkdir(path)  # as an uninitialised submodule's empty folder
        if os.path.isdir(modules):
            # git won't remove a worktree whose git folder has modules/.
            asides.append(tempfile.mkdtemp(prefix="worktree_clean-", dir=common))
            move(modules, os.path.join(asides[-1], "modules"), moved)
        # From the main checkout: git won't remove the worktree it runs in.
        git("-C", os.path.dirname(common), "worktree", "remove", *(["--force"] if force else []), wt)
    except (Refused, OSError) as e:
        put_back(moved)
        for aside in asides:
            os.rmdir(aside)
        raise Refused("%s (nothing removed)" % e)
    for aside in asides:
        rmtree(aside)
    for sub in subs:
        print("worktree_clean: removed submodule %s" % sub)
    print("worktree_clean: removed worktree %s" % wt)


def test_remove():
    """A real repository with a submodule. A clean worktree with it
    initialised goes. Each way of holding unsaved work (a submodule change,
    a submodule commit on a detached HEAD on no remote, a submodule stash,
    an untracked file in the worktree) is refused with the worktree, its
    submodule checkout and its submodule git folder all kept, and goes with
    --force. A subfolder, a locked worktree and a git that refuses the
    removal leave everything in place too."""
    tmp = tempfile.mkdtemp(prefix="worktree_clean-")
    env = dict(os.environ, GIT_CONFIG_NOSYSTEM="1", GIT_CONFIG_GLOBAL=os.devnull,
               GIT_AUTHOR_NAME="t", GIT_AUTHOR_EMAIL="t@t", GIT_COMMITTER_NAME="t", GIT_COMMITTER_EMAIL="t@t")
    saved = dict(os.environ)
    os.environ.clear()
    os.environ.update(env)  # remove() runs git too
    global git
    real_git = git
    try:
        sub, top = os.path.join(tmp, "sub"), os.path.join(tmp, "top")
        for d in (sub, top):
            git("init", "-q", d)
        with open(os.path.join(sub, "a.txt"), "w") as f:
            f.write("a\n")
        git("-C", sub, "add", "a.txt")
        git("-C", sub, "commit", "-q", "-m", "a")
        git("-C", top, "-c", "protocol.file.allow=always", "submodule", "add", "-q", sub, "decomp")
        git("-C", top, "commit", "-q", "-m", "sub")

        def worktree(name):
            wt = os.path.join(tmp, name)
            git("-C", top, "worktree", "add", "-q", "--detach", wt)
            git("-C", wt, "-c", "protocol.file.allow=always", "submodule", "update", "-q", "--init")
            assert submodules(wt) == ["decomp"], submodules(wt)
            return wt

        def modules(wt):
            return os.path.join(git_path("-C", wt, "rev-parse", "--path-format=absolute", "--git-dir"),
                                "modules", "decomp")

        def kept(wt, why):
            """wt is refused for why, and whole."""
            try:
                remove(wt)
                raise AssertionError("removed a worktree whose %s" % why)
            except Refused as e:
                assert why in str(e), e
            whole(wt)

        def whole(wt):
            """wt's checkout, submodule and submodule git folder are all
            there, and nothing is left aside."""
            assert os.path.isfile(os.path.join(wt, "decomp", "a.txt")), "the refused worktree lost its submodule"
            assert os.path.isdir(modules(wt)), "the refused worktree lost its submodule's git folder"
            assert submodules(wt) == ["decomp"], "the refused worktree's submodule was uninitialised"
            assert not [n for n in os.listdir(tmp) if n.startswith(".worktree_clean-")], os.listdir(tmp)
            common = git_path("-C", top, "rev-parse", "--path-format=absolute", "--git-common-dir")
            assert not [n for n in os.listdir(common) if n.startswith("worktree_clean-")], os.listdir(common)

        def forced(wt):
            remove(wt, force=True)
            assert not os.path.exists(wt), "--force left the worktree"

        wt = worktree("clean")
        remove(wt)
        assert not os.path.exists(wt), "the clean worktree is still there"

        wt = worktree("changed")
        assert submodules(wt) == ["decomp"], "removing one worktree uninitialised another's submodule"
        with open(os.path.join(wt, "decomp", "a.txt"), "w") as f:
            f.write("changed\n")
        kept(wt, "submodule decomp has changes")
        p = subprocess.run([sys.executable, os.path.abspath(__file__), wt, "--remove"], capture_output=True,
                           text=True)
        assert p.returncode == 1 and "FAIL" in p.stdout and "removed worktree" not in p.stdout, p.stdout + p.stderr
        forced(wt)

        wt = worktree("detached")
        with open(os.path.join(wt, "decomp", "b.txt"), "w") as f:
            f.write("b\n")
        git("-C", os.path.join(wt, "decomp"), "add", "b.txt")
        git("-C", os.path.join(wt, "decomp"), "commit", "-q", "-m", "b")  # on the detached HEAD
        assert git("-C", os.path.join(wt, "decomp"), "rev-parse", "--abbrev-ref", "HEAD").strip() == "HEAD"
        kept(wt, "submodule decomp has commits on no remote")
        assert os.path.isfile(os.path.join(wt, "decomp", "b.txt"))
        forced(wt)

        wt = worktree("stashed")
        git("-C", os.path.join(wt, "decomp"), "update-ref", "refs/stash", "HEAD")
        kept(wt, "submodule decomp has a stash")
        forced(wt)

        wt = worktree("untracked")
        with open(os.path.join(wt, "new.txt"), "w") as f:
            f.write("new\n")
        kept(wt, "worktree: ?? new.txt")
        p = subprocess.run([sys.executable, os.path.abspath(__file__), wt, "--remove"], capture_output=True,
                           text=True)
        assert p.returncode == 1 and "FAIL" in p.stdout and "removed worktree" not in p.stdout, p.stdout + p.stderr
        whole(wt)
        assert os.path.isfile(os.path.join(wt, "new.txt"))
        forced(wt)

        wt = worktree("parts")
        os.mkdir(os.path.join(wt, "sub"))
        try:
            remove(os.path.join(wt, "sub"), force=True)
            raise AssertionError("removed a worktree given a folder inside it")
        except Refused as e:
            assert "a folder inside worktree" in str(e), e
        os.rmdir(os.path.join(wt, "sub"))
        whole(wt)

        git("-C", top, "worktree", "lock", wt)
        try:
            remove(wt, force=True)
            raise AssertionError("removed a locked worktree")
        except Refused as e:
            assert "is locked" in str(e), e
        git("-C", top, "worktree", "unlock", wt)

        def refusing(*args, **kw):
            if args[2:4] == ("worktree", "remove"):
                raise Refused("git worktree remove: refused for the test")
            return real_git(*args, **kw)
        git = refusing
        kept(wt, "refused for the test")
        git = real_git
        forced(wt)

        assert git("-C", top, "worktree", "list").count("\n") == 1, git("-C", top, "worktree", "list")
        assert submodules(top) == ["decomp"], "the main checkout's submodule was uninitialised"
    finally:
        git = real_git
        os.environ.clear()
        os.environ.update(saved)
        shutil.rmtree(tmp, ignore_errors=True)


def self_test():
    global WINDOWS
    wt = "/srv/repos/gdl-port-wt/topic"
    procs = [
        (11, "/jdk/bin/java -cp %s/build/gradle/gradle-8.10.2/lib/gradle-daemon-main-8.10.2.jar "
             "org.gradle.launcher.daemon.bootstrap.GradleDaemon 8.10.2" % wt),
        (12, "/jdk/bin/java -cp /srv/repos/gdl-port-ci-runner/build/gradle/gradle-8.10.2/lib/a.jar "
             "org.gradle.launcher.daemon.bootstrap.GradleDaemon 8.10.2"),
        (13, "/jdk/bin/java -cp %s-two/build/gradle/lib/a.jar org.gradle.launcher.daemon.bootstrap.GradleDaemon"
             % wt),
        (14, "/jdk/bin/java -jar %s/build/tool.jar" % wt),
        (15, "/bin/zsh -c ps | grep org.gradle.launcher.daemon.bootstrap.GradleDaemon | grep %s/" % wt),
    ]
    assert daemons_in(wt, procs) == [11], daemons_in(wt, procs)
    assert daemons_in(wt + "/", procs) == [11]
    saved = WINDOWS
    try:
        WINDOWS = True
        win = [(21, r'"C:\jdk\bin\java.exe" -cp C:\Repos\gdl-port-wt\Topic\build\gradle\gradle-8.10.2\lib\a.jar '
                    r'org.gradle.launcher.daemon.bootstrap.GradleDaemon 8.10.2'),
               (22, r'"C:\jdk\bin\java.exe" -cp C:\repos\gdl-port\build\gradle\lib\a.jar '
                    r'org.gradle.launcher.daemon.bootstrap.GradleDaemon 8.10.2')]
        assert daemons_in(r"C:\Repos\gdl-port-wt\Topic", win) == [21], daemons_in(r"C:\Repos\gdl-port-wt\Topic", win)
    finally:
        WINDOWS = saved
    # The real process list, for a folder that holds no worktree: nothing
    # is stopped and nothing raises.
    assert stop_daemons(os.path.join(os.sep, "no", "such", "worktree")) == 0
    test_remove()


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("worktree", nargs="?")
    ap.add_argument("--remove", action="store_true", help="then remove it, its submodules first")
    ap.add_argument("--force", action="store_true", help="with --remove: drop changes and unpushed submodule commits")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        try:
            self_test()
        except (AssertionError, Refused) as e:
            print("worktree_clean self-test: FAIL %s" % e)
            return 1
        print("worktree_clean self-test: PASS")
        return 0
    if not a.worktree:
        ap.error("a worktree, or --self-test")
    wt = os.path.abspath(os.path.expanduser(a.worktree))
    stop_daemons(wt)
    if a.remove:
        try:
            remove(wt, a.force)
        except (Refused, OSError) as e:
            print("worktree_clean: FAIL, %s not removed: %s" % (wt, e))
            return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
