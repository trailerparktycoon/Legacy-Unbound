"""Commit-status hooks for tools/ci.py. The public repository records no
status, so these do nothing."""


def head(root):
    return None


def clean(root):
    return False


def forget(root):
    pass


def finish(root, start):
    return "PASS recorded locally only"
