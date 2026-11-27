"""Link the unit objects into a PE laid out like the original XBE.

The XDK linker put .text at base + 0x1000 and packed later sections at
32-byte alignment. A stock linker with /ALIGN:32 packs the same way but
starts right after its own headers, so this script links a zero-fill
padding section first, measures where it landed, and sizes it so the first
real section starts at the original address. The padding never reaches the
XBE: mkxbe.py takes sections by name.

    python tools/scripts/link.py --linker LINK.EXE --objs LIST --out OUT.exe
        --base 0x10000 --first 0x11000 [-- extra linker flags]
"""

import argparse
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import coff  # noqa: E402

PAD_SECTION = ".hdrpad"
FLAGS = ["/NOLOGO", "/MACHINE:X86", "/SUBSYSTEM:WINDOWS", "/NODEFAULTLIB", "/FIXED",
         "/ALIGN:32", "/INCREMENTAL:NO", "/OPT:NOREF", "/OPT:NOICF", "/ENTRY:_xbe_entry"]


def write_pad(path, size):
    w = coff.ObjectWriter()
    w.add_section(PAD_SECTION, coff.characteristics(True, False), bytes(size))
    # /GX code reads the exception registration list at fs:__except_list. The
    # CRT's definition is an absolute 0 that asm never names, so it lives here.
    w.add_symbol("__except_list", -1, 0)
    w.write(path)


def run_link(a, pad_obj, extra):
    rsp = a.out + ".rsp"
    with open(a.objs) as f:
        objs = [l.strip() for l in f if l.strip()]
    with open(rsp, "w") as f:
        # The map tells mkxbe.py where the header's targets landed (__xbe_tls, ...).
        f.write("\n".join(FLAGS + [f"/BASE:{a.base}", f"/OUT:{a.out}",
                                   f"/MAP:{os.path.splitext(a.out)[0]}.map", f'"{pad_obj}"']
                          + [f'"{o}"' for o in objs] + extra) + "\n")
    p = subprocess.run([a.linker, f"@{rsp}"], capture_output=True, text=True)
    if p.returncode != 0:
        sys.stdout.write(p.stdout + p.stderr)
        sys.exit(p.returncode)
    return p.stdout


def main():
    argv = sys.argv[1:]
    extra = []
    if "--" in argv:
        i = argv.index("--")
        argv, extra = argv[:i], argv[i + 1:]
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--linker", required=True)
    ap.add_argument("--objs", required=True, help="file listing objects in link order")
    ap.add_argument("--out", required=True)
    ap.add_argument("--base", default="0x10000")
    ap.add_argument("--first", default="0x11000", help="VA of the first real section")
    a = ap.parse_args(argv)

    base, first = int(a.base, 16), int(a.first, 16)
    pad_obj = os.path.join(os.path.dirname(a.out) or ".", "hdrpad.obj")
    size = 32
    for _ in range(3):
        write_pad(pad_obj, size)
        log = run_link(a, pad_obj, extra)
        pe = coff.PeImage.load(a.out)
        if pe.sections[0].name != PAD_SECTION:
            sys.exit(f"link.py: {PAD_SECTION} is not the first section; got {pe.sections[0].name}")
        nxt = pe.sections[1].vaddr
        if nxt == first:
            sys.stdout.write("".join(l + "\n" for l in log.splitlines() if "warning" in l.lower()
                                     and "LNK4108" not in l and "LNK4078" not in l and "LNK4096" not in l))
            return 0
        size = first - pe.sections[0].vaddr
        if size <= 0:
            sys.exit(f"link.py: headers end past {first:#x}")
    sys.exit(f"link.py: could not place the first section at {first:#x} (base {base:#x})")


if __name__ == "__main__":
    sys.exit(main())
