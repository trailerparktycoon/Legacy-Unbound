"""Prove the asm units can move: link with padding in front of one unit and
check that every recovered relocation followed its target.

    python tools/scripts/movetest.py [--build build/xbox] [--before UNIT | --section .bss]
        [--pad 0x24]

Inserts `--pad` bytes into the section of UNIT (default: the first unit of
--section, .text by default; .bss is .data's zero fill), just before it, so that unit and everything after it moves. Then,
for the linked image, every byte must equal the original except relocation
sites, and each site must hold its moved target (DIR32) or the moved
displacement (REL32). It checks how the recovered relocations are applied,
not whether recovery found every pointer: a pointer it missed would still
compare as "unchanged" here and break only at run time.

Run it after a matching build; it links into <build>/movetest/.
"""

import argparse
import bisect
import os
import shutil
import struct
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import coff  # noqa: E402
import splits as sp  # noqa: E402
from xbe import Xbe  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def ninja_var(path, name):
    with open(path) as f:
        for line in f:
            if line.startswith(name + " = "):
                return line.split(" = ", 1)[1].strip().strip('"')
    return None


def section_alignment(path, name):
    """Alignment of the first section called `name` in a COFF object."""
    with open(path, "rb") as f:
        b = f.read()
    nsec, = struct.unpack_from("<H", b, 2)
    opt, = struct.unpack_from("<H", b, 16)
    for k in range(nsec):
        o = 20 + opt + 40 * k
        if b[o:o + 8].rstrip(bytes(1)) == name.encode():
            code = (struct.unpack_from("<I", b, o + 36)[0] >> 20) & 0xF
            return 1 << (code - 1) if code else 16
    return 1


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--build", default="build/xbox")
    ap.add_argument("--ninja", default="build.ninja")
    ap.add_argument("--xbe", help="original default.xbe (default: the one build.ninja uses)")
    ap.add_argument("--before", help="unit name to move (default: the first unit in --section)")
    ap.add_argument("--section", default=".text", help="section whose first unit moves (.bss too)")
    ap.add_argument("--pad", default="0x24")
    a = ap.parse_args()
    os.chdir(ROOT)

    xbe_path = a.xbe or ninja_var(a.ninja, "  orig")
    linker = ninja_var(a.ninja, "link")
    x = Xbe.load(xbe_path)
    pad = int(a.pad, 16)
    with open(os.path.join(a.build, "objs.txt")) as f:
        objs = [l.strip() for l in f if l.strip()]
    units = sp.plan(x, sp.load_splits("config/xbox/splits.txt"))
    names = {f"{a.build}/asm/{u.obj_name}": u for u in units}
    names.update({f"{a.build}/src/{os.path.splitext(u.name)[0]}.obj": u for u in units})
    target = None
    for i, o in enumerate(objs):
        u = names.get(o)
        if u and ((a.before and u.name == a.before) or
                  (not a.before and any(r.section == a.section for r in u.ranges))):
            target = (i, u)
            break
    if target is None:
        sys.exit("movetest: unit not found among the asm objects")
    i, u = target
    r0 = min(u.ranges, key=lambda r: r.start)
    bss = r0.section == sp.BSS
    sec = x.section(sp.host(r0.section))
    objsec = sp.BSS_OBJ_SECTION if bss else r0.section
    # Asm units are byte-aligned and close up behind the pad; each compiled
    # unit from the moved one on rounds its start up to its section's
    # alignment, which can grow the shift. Breakpoints: (start, shift from there).
    steps, shift = [], pad
    for o in objs[i:]:
        un = names.get(o)
        if un is None:
            continue
        for r in un.ranges:
            if r.section == r0.section and r.start >= r0.start and "/src/" in o:
                al = section_alignment(o, objsec)
                shift = (r.start + shift + al - 1) // al * al - r.start
                steps.append((r.start, shift))
    steps.sort()
    starts = [st for st, _ in steps]

    out = os.path.join(a.build, "movetest")
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    w = coff.ObjectWriter()
    if bss:
        w.add_section(sp.BSS_OBJ_SECTION, coff.characteristics(False, True, uninit=True), None, pad)
    else:
        exe_, wr = sp.object_flags(x, r0.section)
        w.add_section(r0.section, coff.characteristics(exe_, wr), bytes([0xCC]) * pad)
    w.write(os.path.join(out, "pad.obj"))
    with open(os.path.join(out, "objs.txt"), "w") as f:
        f.write("\n".join(objs[:i] + [os.path.join(out, "pad.obj")] + objs[i:]) + "\n")
    p = subprocess.run([sys.executable, "tools/scripts/link.py", "--linker", linker,
                        "--objs", os.path.join(out, "objs.txt"), "--out", os.path.join(out, "moved.exe"),
                        "--base", f"{x.h['base']:#x}", "--first", f"{sp.linked_sections(x)[0].vaddr:#x}"],
                       capture_output=True, text=True)
    if p.returncode:
        sys.exit("movetest: link failed\n" + p.stdout + p.stderr)

    pe = coff.PeImage.load(os.path.join(out, "moved.exe"))
    newsec = {}
    for s in sp.linked_sections(x):
        ps = next(q for q in pe.sections if q.name == s.name)
        newsec[s.name] = ps

    def moved(va):
        s = x.section_at(va) or next(s for s in sp.linked_sections(x) if va == s.vaddr + s.vsize)
        n = newsec[s.name].vaddr + va - s.vaddr
        if s.name == sec.name and va >= r0.start:
            k = bisect.bisect_right(starts, va) - 1
            n += steps[k][1] if k >= 0 else pad
        return n

    sites = {}
    with open(os.path.join(a.build, "relocs.txt")) as f:
        for line in f:
            parts = line.split()
            if len(parts) == 3 and parts[0].startswith("0x"):
                sites[int(parts[0], 16)] = (parts[1], int(parts[2], 16))

    compiled = [(r.start, r.end) for o, un in names.items() if "/src/" in o and o in objs
                for r in un.ranges]
    bad = []
    checked = 0
    for s in sp.linked_sections(x):
        ps = newsec[s.name]
        site_offs = set()
        for site, (kind, t) in sites.items():
            # Compiled code carries cl's own relocations: a recovered target can
            # read as one object (`invdelta - 4` is AnimTimeScale's address).
            if any(lo_ <= site < hi_ for lo_, hi_ in compiled):
                site_offs.update(range(site - s.vaddr, site - s.vaddr + 4))
                continue
            if s.vaddr <= site < s.vaddr + s.raw_size:
                n = moved(site)
                o = n - ps.vaddr
                got = struct.unpack_from("<I", ps.data, o)[0]
                try:
                    mt = moved(t)
                except StopIteration:
                    continue  # target outside every section: split leaves it raw
                want = mt if kind == "dir32" else (mt - (n + 4)) & 0xFFFFFFFF
                checked += 1
                if got != want:
                    bad.append(f"{site:#010x} {kind}: {got:#x}, expected {want:#x}")
                site_offs.update(range(site - s.vaddr, site - s.vaddr + 4))
        for o in range(s.raw_size):
            if o in site_offs:
                continue
            n = moved(s.vaddr + o) - ps.vaddr
            if ps.data[n] != s.data[o]:
                bad.append(f"{s.vaddr + o:#010x}: byte changed outside a relocation")
                break
    moved_by = moved(r0.start) - r0.start
    print(f"movetest: {u.name} moved by {moved_by:#x}; {checked} relocations followed their targets"
          + ("" if not bad else f"; {len(bad)} problems"))
    for b in bad[:10]:
        print("  " + b)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
