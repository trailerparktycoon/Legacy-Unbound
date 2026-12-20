"""Commit-status hooks for tools/ci.py. The public repository records no
status, so these do nothing."""

import os

# Where ci.py's fight check and screen tour write their digests.
FIGHT_HASH = os.path.join("build", "fight-hash.txt")
SCREEN_HASH = os.path.join("build", "screen-tour.txt")


def head(root):
    return None


def clean(root):
    return False


def forget(root):
    pass


def finish(root, start):
    return "PASS recorded locally only"
