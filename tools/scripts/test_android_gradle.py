"""android.py build's Gradle command line: CI's --no-daemon (ci.py's unit step).

    python tools/scripts/test_android_gradle.py
"""
import argparse
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import android  # noqa: E402


def args(**kw):
    return argparse.Namespace(**dict(dict(release=False, no_daemon=False, version="dev", net_build=None), **kw))


class GradleCmd(unittest.TestCase):
    def test_no_daemon_when_asked(self):
        cmd = android.gradle_cmd("gradle", args(no_daemon=True), "py", "27.0", "3.30")
        self.assertIn("--no-daemon", cmd)
        self.assertEqual(cmd[:4], ["gradle", "-p", android.PROJECT, "assembleDebug"])

    def test_daemon_by_default(self):
        cmd = android.gradle_cmd("gradle", args(), "py", "27.0", "3.30")
        self.assertNotIn("--no-daemon", cmd)
        self.assertIn("-Pgdl.ndkVersion=27.0", cmd)
        self.assertIn("-Pgdl.netBuild=", cmd)

    def test_release(self):
        cmd = android.gradle_cmd("gradle", args(release=True, no_daemon=True, version="1.2.3"), "py", "27.0", "3.30")
        self.assertIn("assembleRelease", cmd)
        self.assertIn("-Pgdl.version=1.2.3", cmd)

    def test_ci_passes_no_daemon(self):
        root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
        with open(os.path.join(root, "tools", "ci.py"), encoding="utf-8") as f:
            self.assertIn('"android.py"), "build", "--no-daemon"]', f.read())


if __name__ == "__main__":
    unittest.main()
