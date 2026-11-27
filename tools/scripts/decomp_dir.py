"""Where the decomp is: GDL_DECOMP_DIR if set, else the decomp/ submodule.

A lane can build a port worktree against its own gdl-decomp worktree
(GDL_DECOMP_DIR=<path>, or -DGDL_DECOMP_DIR=<path> at configure, which the
build passes on to every generator) without a junction in place of
decomp/. Unset, every tool reads decomp/ as before."""
import os

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def decomp_dir():
    d = os.environ.get("GDL_DECOMP_DIR", "").strip()
    return os.path.abspath(d) if d else os.path.join(ROOT, "decomp")
