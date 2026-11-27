"""Write objdiff.json for the units that have C source.

    python tools/scripts/objdiff_cfg.py [--xbe X]

For each unit with a source file, the target object is what split.py
emits for it as an asm unit (original bytes with recovered relocations),
written to build/xbox/target/, and the base object is the one ninja
compiles into build/xbox/src/. Units carry a progress
category from their functions' area (tools/scripts/areas.py), so objdiff's
report splits game, fakeps2 and library code.

Relocation recovery is heuristic, so a target can still differ from the
compiled object in a relocated operand; tools/scripts/fncmp.py and the
build's SHA-1 check are the gates.
"""

import argparse
import json
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import areas  # noqa: E402
import splits as sp  # noqa: E402
import progress  # noqa: E402
from xbe import Xbe  # noqa: E402

ROOT = progress.ROOT
CONFIG = progress.CONFIG


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--xbe")
    a = ap.parse_args()
    x_path = progress.find_xbe(a.xbe)
    x = Xbe.load(x_path)
    units = sp.plan(x, sp.load_splits(os.path.join(CONFIG, "splits.txt")), ROOT)
    funcs = progress.load_functions(os.path.join(CONFIG, "symbols.txt"))
    tdir = os.path.join(ROOT, "build", "xbox", "target")
    os.makedirs(tdir, exist_ok=True)
    # Split every unit as asm, compiled or not, into the target folder.
    subprocess.run([sys.executable, os.path.join(ROOT, "tools", "scripts", "split.py"),
                    "--xbe", x_path, "--splits", os.path.join(CONFIG, "splits.txt"),
                    "--symbols", os.path.join(CONFIG, "symbols.txt"),
                    "--relocs", os.path.join(CONFIG, "relocs.txt"), "--out", tdir],
                   check=True, cwd=ROOT)
    out = []
    for u in units:
        if not u.source:
            continue
        target = os.path.join(tdir, u.obj_name)
        found = {f[2] for f in funcs for r in u.ranges if r.start <= f[0] < r.end}
        area = sorted(found)[0] if len(found) == 1 else "game"
        out.append({
            "name": os.path.splitext(u.source)[0],
            "target_path": os.path.relpath(target, ROOT).replace("\\", "/"),
            "base_path": f"build/xbox/src/{os.path.splitext(u.source)[0]}.obj",
            "metadata": {"progress_categories": [area], "source_path": u.source,
                         "complete": True},
        })
    cfg = {
        "min_version": "2.0.0",
        "custom_make": "tools/ninja/ninja.exe",
        "build_target": False,
        "watch_patterns": ["*.c", "*.cpp", "*.h"],
        "progress_categories": [{"id": ar, "name": ar} for ar in areas.AREAS],
        "units": out,
    }
    with open(os.path.join(ROOT, "objdiff.json"), "w", newline="\n") as f:
        json.dump(cfg, f, indent=2)
        f.write("\n")
    print(f"objdiff_cfg: {len(out)} units in objdiff.json")
    return 0


if __name__ == "__main__":
    sys.exit(main())
