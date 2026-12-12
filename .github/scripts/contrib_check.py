#!/usr/bin/env python3
"""The contribution check for a pull request (.github/workflows/contrib.yml).

    python3 .github/scripts/contrib_check.py check BASE HEAD
    python3 .github/scripts/contrib_check.py --self-test

Reads the commits and the change between BASE (the pull request's base
commit) and HEAD from git and fails (exit 1, an "::error" annotation each)
when:

- a commit (merges aside) has no "Signed-off-by: Name <email>" trailer
  (CONTRIBUTING.md, the Developer Certificate of Origin);
- a changed file is binary (a NUL byte) or has an image, audio or video
  extension;
- a file is added under assets/, or under the game's data tables
  (decomp/src/data/, decomp/src/rdata/);
- a maintainer-only path is added, changed or deleted (PROTECTED).

It warns ("::warning", the run still passes) on data-shaped code, for the
reviewer to ask where the numbers came from: a run of added lines in C or
C++ that is mostly numeric literals, and any change to the data-table
recipes or the run-time data units.

Nothing from the pull request is run: its files are read as bytes through
git. Standard library only, Python 3.8 or newer.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

# Changed by the maintainers only; a pull request that touches one fails.
PROTECTED = [
    (r"\.github/", "the repository's CI and templates"),
    (r"tools/hooks/", "the guard and its hooks"),
    (r"(decomp/)?LICENSE$", "a licence file"),
    (r"(decomp/)?NOTICE\.md$", "a licence file"),
    (r"THIRD_PARTY\.md$", "the third-party licence notes"),
    (r"src/platform/switch/THIRD_PARTY-switch\.txt$", "the third-party licence notes"),
    (r"SECURITY\.md$", "the security policy"),
    # The updater's release download and checks (docs/updater.md).
    (r"include/gdl_update\.h$", "the updater's release download"),
    (r"src/update/update_[^/]*\.c$", "the updater's release download"),
    (r"launcher/lc_update\.[ch]$", "the updater's release download"),
    # The network protocol version and the build id netplay compares.
    (r"src/platform/xdk/xapi/net_wire\.h$", "the network protocol version"),
    (r"src/platform/xdk/xapi/CMakeLists\.txt$", "the netplay build id"),
    (r"server/proto\.go$", "the relay's protocol version"),
    (r"server/deploy/", "the server deployment"),
]
# Game data tables: never in this repository (CONTRIBUTING.md, "The rules").
GAME_DATA = [r"decomp/src/data/", r"decomp/src/rdata/"]
# Recipes and run-time units that describe the game's tables: allowed, but
# the reviewer looks at where the numbers came from.
DATA_RECIPES = [r"decomp/config/xbox/data_recipes/", r"datarun/"]
MEDIA = {
    # images
    "png", "jpg", "jpeg", "gif", "bmp", "tga", "dds", "ico", "icns", "webp", "svg", "tif", "tiff",
    "psd", "ktx", "ktx2", "astc", "pvr", "xpr", "exr", "hdr",
    # audio
    "wav", "mp3", "ogg", "oga", "flac", "opus", "aac", "m4a", "wma", "xma", "aif", "aiff", "mid",
    "midi", "xwb", "xsb", "adpcm",
    # video
    "mp4", "mkv", "webm", "avi", "mov", "wmv", "m4v", "mpg", "mpeg", "bik", "xmv", "flv",
}
SOURCE_EXT = {"c", "h", "cc", "cpp", "cxx", "hpp", "hh", "inc", "inl", "m", "mm"}
SIGNOFF = re.compile(r"^Signed-off-by: [^<>\n]+ <[^<>@\s]+@[^<>\s]+>\s*$", re.M | re.I)
NUM = re.compile(r"(?<![A-Za-z0-9_.])[-+]?(0[xX][0-9A-Fa-f]+|[0-9]+\.?[0-9]*([eE][-+]?[0-9]+)?)[uUlLfF]*"
                 r"(?![A-Za-z0-9_])")
WORD = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")
# A run of added lines this long in literals is flagged: lines that are
# mostly numbers (four or more literals, at most two words besides), and the
# run's total.
LINE_LITERALS, LINE_WORDS, RUN_LITERALS = 4, 2, 48


def git(*args, binary=False):
    p = subprocess.run(["git", *args], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if p.returncode:
        sys.exit("contrib_check: git %s failed: %s" % (" ".join(args), p.stderr.decode(errors="replace")))
    return p.stdout if binary else p.stdout.decode("utf-8", errors="replace")


def any_match(path, pats):
    return next((p for p in pats if re.match(p, path)), None)


def numeric_runs(lines):
    """[(first line number, last, literals)] for runs of data-shaped added
    lines. lines: [(line number in the new file, text)], in order."""
    runs, cur, prev = [], None, None
    for n, text in lines:
        code = re.sub(r"//.*|/\*.*?\*/|\"(\\.|[^\"\\])*\"", " ", text)
        lits = len(NUM.findall(code))
        words = len(WORD.findall(NUM.sub(" ", code)))
        shaped = lits >= LINE_LITERALS and words <= LINE_WORDS
        if shaped and cur and prev == n - 1:
            cur[1], cur[2] = n, cur[2] + lits
        elif shaped:
            cur = [n, n, lits]
            runs.append(cur)
        else:
            cur = None
        prev = n
    return [tuple(r) for r in runs if r[2] >= RUN_LITERALS]


def added_lines(base, head, path):
    """[(line number in head's file, text)] for the lines the change adds."""
    out, n = [], 0
    diff = git("diff", "--no-color", "--no-ext-diff", "-U0", f"{base}...{head}", "--", path)
    for line in diff.splitlines():
        m = re.match(r"^@@ -\S+ \+(\d+)(?:,\d+)? @@", line)
        if m:
            n = int(m.group(1))
        elif line.startswith("+") and not line.startswith("+++"):
            out.append((n, line[1:]))
            n += 1
    return out


def check(base, head):
    """Returns (errors, warnings): [(path or "", line or 0, message)]."""
    errors, warnings = [], []
    for c in git("rev-list", "--no-merges", f"{base}..{head}").split():
        if not SIGNOFF.search(git("log", "-1", "--format=%B", c)):
            subject = git("log", "-1", "--format=%s", c).strip()
            errors.append(("", 0, f"commit {c[:9]} ({subject[:60]}) has no Signed-off-by: line; "
                                  "sign it off with git commit -s (CONTRIBUTING.md)"))
    out = git("diff", "--no-renames", "--name-status", "-z", f"{base}...{head}")
    parts = [p for p in out.split("\0") if p]
    for status, path in zip(parts[0::2], parts[1::2]):
        why = any_match(path, [p for p, _ in PROTECTED])
        if why:
            label = dict(PROTECTED)[why]
            errors.append((path, 0, f"{label} is changed by the maintainers only; open an issue instead"))
        if any_match(path, GAME_DATA):
            errors.append((path, 0, "the game's data tables never go in this repository"))
        if status == "A" and path.startswith("assets/"):
            errors.append((path, 0, "new files under assets/ come from the maintainers only"))
        if status == "D":
            continue
        ext = path.rsplit(".", 1)[-1].lower() if "." in path.rsplit("/", 1)[-1] else ""
        if ext in MEDIA:
            errors.append((path, 0, "images, audio and video come from the maintainers only"))
            continue
        if git("cat-file", "-t", f"{head}:{path}").strip() != "blob":
            errors.append((path, 0, "not a plain file (a submodule?)"))
            continue
        data = git("cat-file", "blob", f"{head}:{path}", binary=True)
        if b"\0" in data:
            errors.append((path, 0, "binary file; only text is taken in pull requests"))
            continue
        if any_match(path, DATA_RECIPES):
            warnings.append((path, 0, "changes a data-table recipe or run-time unit: where do its "
                                      "numbers come from?"))
        if ext in SOURCE_EXT:
            for first, last, lits in numeric_runs(added_lines(base, head, path)):
                warnings.append((path, first, f"lines {first}-{last} add {lits} numeric literals in a "
                                              "row: where do these numbers come from?"))
    return errors, warnings


def esc(s):
    return s.replace("%", "%25").replace("\r", "%0D").replace("\n", "%0A")


def annotate(kind, path, line, msg):
    where = (f" file={path}" + (f",line={line}" if line else "")) if path else ""
    print(f"::{kind}{where}::{esc(msg)}")


def cmd_check(base, head):
    errors, warnings = check(base, head)
    for path, line, msg in warnings:
        annotate("warning", path, line, msg)
    for path, line, msg in errors:
        annotate("error", path, line, msg)
    summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary:
        with open(summary, "a", encoding="utf-8") as f:
            f.write("## Contribution check\n\n")
            if not errors and not warnings:
                f.write("Nothing to flag.\n")
            for kind, items in (("Error", errors), ("Warning", warnings)):
                for path, line, msg in items:
                    at = f"`{path}`" + (f" line {line}" if line else "") + ": " if path else ""
                    f.write(f"- **{kind}** {at}{msg}\n")
    print(f"contrib_check: {len(errors)} error(s), {len(warnings)} warning(s)")
    return 1 if errors else 0


def self_test():
    fails = []
    tmp = tempfile.mkdtemp(prefix="contrib-check-")
    old = os.getcwd()
    try:
        os.chdir(tmp)
        env = {"GIT_AUTHOR_NAME": "t", "GIT_AUTHOR_EMAIL": "t@users.noreply.github.com",
               "GIT_COMMITTER_NAME": "t", "GIT_COMMITTER_EMAIL": "t@users.noreply.github.com"}
        os.environ.update(env)
        git("init", "-q", "-b", "main")
        git("config", "commit.gpgsign", "false")
        sign = "\n\nSigned-off-by: A Contributor <1+a@users.noreply.github.com>"

        def write(path, data):
            os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
            with open(path, "wb") as f:
                f.write(data if isinstance(data, bytes) else data.encode())

        def commit(files, msg):
            for p, d in files.items():
                if d is None:
                    git("rm", "-q", p)
                else:
                    write(p, d)
                    git("add", p)
            git("commit", "-q", "--allow-empty", "-m", msg)
            return git("rev-parse", "HEAD").strip()

        base = commit({"src/a.c": "int a;\n", "LICENSE": "MIT\n", "assets/README.md": "x\n",
                       "src/update/update_version.c": "v\n"}, "base")

        def case(name, files_list, want_err, want_warn=()):
            git("checkout", "-q", "-B", "t", base)
            for files, msg in files_list:
                commit(files, msg)
            head = git("rev-parse", "HEAD").strip()
            errors, warnings = check(base, head)
            e, w = " | ".join(m for _, _, m in errors), " | ".join(m for _, _, m in warnings)
            for want in want_err:
                if want not in e:
                    fails.append(f"{name}: no error with '{want}' ({e or 'none'})")
            if not want_err and errors:
                fails.append(f"{name}: unexpected errors: {e}")
            for want in want_warn:
                if want not in w:
                    fails.append(f"{name}: no warning with '{want}' ({w or 'none'})")
            if not want_warn and warnings:
                fails.append(f"{name}: unexpected warnings: {w}")

        case("clean", [({"src/a.c": "int a = 1;\n", "docs/x.md": "hi\n"}, "fix" + sign)], [])
        case("no sign-off", [({"src/a.c": "int a = 2;\n"}, "fix" + sign),
                             ({"src/b.c": "int b;\n"}, "more")], ["has no Signed-off-by"])
        case("sign-off mid-line", [({"src/a.c": "int a = 3;\n"}, "fix, Signed-off-by: x <1+x" + "@users.noreply.github.com>")],
             ["has no Signed-off-by"])
        case("binary", [({"src/blob.dat": b"ab\0cd"}, "bin" + sign)], ["binary file"])
        case("image", [({"launcher/new.png": "not really"}, "img" + sign)], ["images, audio"])
        case("audio caps", [({"docs/x.WAV": "x"}, "wav" + sign)], ["images, audio"])
        case("asset added", [({"assets/x.txt": "x"}, "a" + sign)], ["under assets/"])
        case("asset readme edited", [({"assets/README.md": "y\n"}, "a" + sign)], [])
        case("workflow", [({".github/workflows/x.yml": "on: push\n"}, "ci" + sign)], ["the maintainers only"])
        case("hooks", [({"tools/hooks/guard.py": "x\n"}, "g" + sign)], ["the maintainers only"])
        case("licence deleted", [({"LICENSE": None}, "rm" + sign)], ["licence file"])
        case("updater", [({"src/update/update_version.c": "w\n"}, "u" + sign)], ["updater"])
        case("updater test ok", [({"src/update/tests/test_x.c": "int t;\n"}, "t" + sign)], [])
        case("protocol", [({"src/platform/xdk/xapi/net_wire.h": "#define NETW_PROTO 7\n"}, "p" + sign)],
             ["protocol version"])
        case("data table", [({"decomp/src/data/x.c": "int d;\n"}, "d" + sign)], ["data tables"])
        table = "int t[] = {\n" + "".join("    0x%02X, 0x%02X, 0x%02X, 0x%02X, 0x%02X, 0x%02X,\n"
                                         % tuple(range(i, i + 6)) for i in range(0, 60, 6)) + "};\n"
        case("numbers", [({"src/t.c": table}, "t" + sign)], [], ["numeric literals in a row"])
        case("short table", [({"src/t.c": "int t[] = {1, 2, 3, 4, 5, 6, 7, 8};\n"}, "t" + sign)], [])
        case("prose with numbers", [({"src/t.c": "".join("x = foo(a, b, c, %d);\n" % i
                                                         for i in range(40))}, "t" + sign)], [])
        case("recipe", [({"decomp/config/xbox/data_recipes/x.txt": "r\n"}, "r" + sign)], [],
             ["data-table recipe"])
    finally:
        os.chdir(old)
        shutil.rmtree(tmp, ignore_errors=True)
    for f in fails:
        print("FAIL " + f)
    print("contrib_check: " + ("PASS" if not fails else f"FAIL ({len(fails)})"))
    return 1 if fails else 0


def main(argv):
    if argv == ["--self-test"]:
        return self_test()
    if len(argv) == 3 and argv[0] == "check":
        return cmd_check(argv[1], argv[2])
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
