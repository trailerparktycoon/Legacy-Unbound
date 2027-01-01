#!/usr/bin/env python3
"""Android's invite links take the same links as the launcher's, and nothing
else of one gets into the game (docs/android.md, "Invite links").

    python3 tools/scripts/test_android_invite.py

A web page can start any of the app's screens that has a BROWSABLE filter,
with extras of its own choosing, and DiscActivity and GameActivity take
settings from theirs (test runs). So, from the sources:

  - InviteActivity is the only screen with a BROWSABLE filter, for the
    scheme and host of include/gdl_invite.h;
  - it reads the link's address and no extras, and starts the other screens
    with nothing of it: the room's letters go by GameActivity.offerInvite;
  - Invite.java gives the same answer as gdl_invite_parse for every link in
    src/platform/sdl/tests/test_invite.c (with a JDK; skipped without one).

Prints each check, then PASS or every failure; exits 0 or 1.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
APP = os.path.join(ROOT, "android", "app", "src", "main")
JAVA = os.path.join(APP, "java", "org", "legacyunbound", "game")
NS = "{http://schemas.android.com/apk/res/android}"

MAIN = """package org.legacyunbound.game;
class Main {
    public static void main(String[] a) {
        for (String s : a)
            System.out.println(Invite.code(s.equals("(null)") ? null : s));
    }
}
"""


def read(*path):
    with open(os.path.join(*path), encoding="utf-8") as f:
        return f.read()


def java_exe(name):
    """The JDK's tool: JAVA_HOME's, else PATH's. The Mac's /usr/bin/java
    without a JDK only says that there is none."""
    home = os.environ.get("JAVA_HOME")
    exe = shutil.which(name, path=os.path.join(home, "bin")) if home else None
    exe = exe or shutil.which(name)
    if exe and subprocess.run([exe, "-version"], capture_output=True).returncode == 0:
        return exe
    return None


def main():
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            fails.append(what)

    header = read(ROOT, "include", "gdl_invite.h")
    scheme = re.search(r'#define GDL_INVITE_SCHEME "([^"]+)"', header).group(1)
    letters = re.search(r'#define GDL_INVITE_LETTERS "([^"]+)"', header).group(1)

    app = ET.parse(os.path.join(APP, "AndroidManifest.xml")).getroot().find("application")
    open_to_web = [a for a in app if any(c.get(NS + "name") == "android.intent.category.BROWSABLE"
                                         for c in a.iter("category"))]
    check([a.get(NS + "name") for a in open_to_web] == [".InviteActivity"],
          "only InviteActivity can be started from a web page")
    data = [(d.get(NS + "scheme"), d.get(NS + "host")) for a in open_to_web for d in a.iter("data")]
    check(data == [(scheme, "join")], "it takes %s://join links only" % scheme)

    invite = read(JAVA, "InviteActivity.java")
    check(not re.search(r"Extras?\(|setData|new Intent\(from\b", invite), "nothing of a link goes on in an intent")
    check('LETTERS = "%s"' % letters in read(JAVA, "Invite.java"), "the same code letters as gdl_invite.h")

    cases = re.findall(r'^\s*url\((NULL|"(?:[^"\\]|\\.)*"), (NULL|"\w+")\);', read(
        ROOT, "src", "platform", "sdl", "tests", "test_invite.c"), re.M)
    check(len(cases) >= 14, "%d links from test_invite.c" % len(cases))
    javac, java = java_exe("javac"), java_exe("java")
    if not javac or not java:
        print("skip no JDK: Invite.java's answers not compared")
    else:
        with tempfile.TemporaryDirectory(prefix="gdl-invite-") as d:
            with open(os.path.join(d, "Main.java"), "w", encoding="utf-8") as f:
                f.write(MAIN)
            subprocess.run([javac, "-encoding", "UTF-8", "-d", d, os.path.join(JAVA, "Invite.java"),
                            os.path.join(d, "Main.java")], check=True)
            links = ["(null)" if u == "NULL" else u[1:-1] for u, _ in cases]
            got = subprocess.run([java, "-cp", d, "org.legacyunbound.game.Main"] + links, check=True,
                                 capture_output=True, text=True).stdout.split("\n")
        for link, (_, want), code in zip(links, cases, got):
            want = "null" if want == "NULL" else want[1:-1]
            check(code.strip() == want, "%r is %s" % (link, "no invite" if want == "null" else "room " + want))
    print("test_android_invite: " + ("FAIL (%d)" % len(fails) if fails else "PASS"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
