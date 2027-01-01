"""DiscCheck.java, the Android app's check of a picked disc, on this
computer's Java (docs/android.md, "CI"): needs a JDK, no device.

    python tools/scripts/test_android_disc.py

The discs are made up here (no game files): the class gets the SHA-1 of the
made-up default.xbe as the one to look for.
"""
import hashlib
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from android_disc import make_image  # noqa: E402

TOP = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
JAVA = os.path.join(TOP, "android", "app", "src", "main", "java", "org", "legacyunbound", "game", "DiscCheck.java")
RUN = """package org.legacyunbound.game;

import java.io.FileInputStream;
import java.io.InputStream;
import java.io.RandomAccessFile;

public class Run {
    public static void main(String[] a) throws Exception {
        for (int i = 1; i < a.length; i++) {
            if (a[i].endsWith(".xbe")) {
                try (InputStream in = new FileInputStream(a[i])) {
                    System.out.println(DiscCheck.xbe(in, a[0]) ? "ok" : "no");
                }
                continue;
            }
            try (RandomAccessFile f = new RandomAccessFile(a[i], "r")) {
                DiscCheck.Image img = (buf, off, n, pos) -> {
                    f.seek(pos);
                    return f.read(buf, off, Math.min(n, 1000)); // short reads, as pread may give
                };
                String why = DiscCheck.image(img, a[0]);
                System.out.println((DiscCheck.isXbox(img) ? "xbox " : "not xbox ") + (why == null ? "ok" : why));
            }
        }
    }
}
"""
GAME = b"XBEH" + bytes(range(256)) * 700
OK = "xbox ok"
OTHER = "xbox it isn't the US Xbox release of Gauntlet Dark Legacy, or it was changed"
NOT_XBOX = "not xbox it isn't an Xbox disc image"


class DiscCheck(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.d = tempfile.mkdtemp(prefix="gdl-disccheck-")
        run = os.path.join(cls.d, "Run.java")
        with open(run, "w") as f:
            f.write(RUN)
        subprocess.run(["javac", "-d", cls.d, JAVA, run], check=True)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.d, ignore_errors=True)

    def path(self, *names):
        return os.path.join(self.d, *names)

    def folder(self, name, files):
        for rel, data in files.items():
            p = self.path(name, *rel.split("/"))
            os.makedirs(os.path.dirname(p), exist_ok=True)
            with open(p, "wb") as f:
                f.write(data)
        return self.path(name)

    def look(self, *paths, sha1=hashlib.sha1(GAME).hexdigest()):
        p = subprocess.run(["java", "-cp", self.d, "org.legacyunbound.game.Run", sha1] + list(paths),
                           capture_output=True, text=True, check=True)
        return p.stdout.splitlines()

    def image(self, name, files, base=0):
        out = self.path(name + ".iso")
        make_image(self.folder(name, files), out, base)
        return out

    def test_the_game(self):
        many = {"f%03d.bin" % i: b"x" * i for i in range(300)}  # a folder of several sectors
        many.update({"zz/default.xbe": b"another", "DEFAULT.XBE": GAME})
        imgs = [self.image("many", many)]
        for base in (0x18300000, 0x0FD90000, 0x02080000):  # full dumps (sparse files here)
            imgs.append(self.image("base%x" % base, {"default.xbe": GAME, "a/b/c.txt": b"c"}, base))
        self.assertEqual(self.look(*imgs), [OK] * 4)

    def test_not_the_game(self):
        good = self.image("cut", {"default.xbe": GAME})
        with open(good, "r+b") as f:  # the image ends inside default.xbe
            f.truncate(os.path.getsize(good) - 4096)
        self.assertEqual(self.look(
            self.image("other", {"default.xbe": b"XBEH another game"}),
            self.image("changed", {"default.xbe": GAME[:-1] + b"!"}),
            self.image("noxbe", {"readme.txt": b"nothing"}),
            self.image("inside", {"game/default.xbe": GAME}),
            self.image("dir", {"default.xbe/x": GAME}),
            good), [OTHER] * 6)

    def test_no_xbox_image(self):
        text, junk = self.path("text.iso"), self.path("junk.iso")
        with open(text, "wb") as f:
            f.write(b"not a disc\n")
        with open(junk, "wb") as f:
            f.write(b"\xff" * 200000)
        self.assertEqual(self.look(text, junk), [NOT_XBOX] * 2)

    def test_damaged_folder(self):
        # Entries that point at themselves, past the end, or a huge size:
        # refused, never a hang or a crash.
        out = []
        for i, (at, val) in enumerate([(0, struct.pack("<HH", 1, 1)), (0, struct.pack("<HH", 0xFFFE, 0xFFFE)),
                                       (13, b"\xff"), (8, b"\xff\xff\xff\xff")]):
            p = self.image("damaged%d" % i, {"default.xbx": GAME} if i < 2 else {"default.xbe": GAME})
            with open(p, "r+b") as f:
                f.seek(33 * 2048 + at)
                f.write(val)
            out.append(p)
        p = self.image("hugedir", {"default.xbe": GAME})
        with open(p, "r+b") as f:
            f.seek(32 * 2048 + 24)
            f.write(b"\xff\xff\xff\xff")
        self.assertEqual(self.look(*(out + [p])), [OTHER] * 5)

    def test_a_folders_xbe(self):
        good = os.path.join(self.folder("dir1", {"default.xbe": GAME}), "default.xbe")
        bad = os.path.join(self.folder("dir2", {"default.xbe": GAME + b"\0"}), "default.xbe")
        self.assertEqual(self.look(good, bad), ["ok", "no"])

    def test_no_hash_in_the_build(self):
        self.assertEqual(self.look(self.image("any", {"default.xbe": b"XBEH"}), sha1=""), [OK])

    def test_the_hash_is_the_game_s(self):
        # build.gradle and the native build (switch_stubs.py) read one file.
        with open(os.path.join(TOP, "android", "app", "build.gradle"), encoding="utf-8") as f:
            self.assertIn('resValue "string", "default_xbe_sha1", xbeSha1', f.read())


if __name__ == "__main__":
    unittest.main()
