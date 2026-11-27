"""Sort shell3D.pdb modules into areas: game code or one of the libraries.

The PDB's module list names only object files (`.\\Release\\anim.obj`,
`obj\\i386\\pusher.obj`), not the library each came from, so a module's area
comes from the source files the PDB records for it (DIA2Dump `-f`, f.txt).
The XDK libraries were built from one tree whose folders name the library
(`...\\directx\\dxg\\d3d8\\...` is D3D8), the game from `C:\\proj\\gauntlet`.
A module with no source files of its own (precompiled-header and resource
objects) falls back to its object name, then to the XBE section that holds
its code.

Areas:
    game      the game's own objects (.\\Release\\), except fakeps2
    fakeps2   code\\fakeps2: the PS2 API emulation layer the game runs on
    d3d8 d3dx8 xgraphics dsound wmvdec xapi xpp   XDK libraries
    crt       the C and C++ runtime (LIBCMT, LIBCPMT)
    kernel    xboxkrnl import thunks

Everything except game and fakeps2 is library code: it is named and kept as
asm, and excluded from game matching and from the game progress figures.
"""

import os
import re

GAME_AREAS = ("game", "fakeps2")
LIBRARY_AREAS = ("d3d8", "d3dx8", "xgraphics", "dsound", "wmvdec", "xapi", "xpp",
                 "crt", "kernel")
AREAS = GAME_AREAS + LIBRARY_AREAS

# Source path pattern -> area, first match wins. Paths are lower case.
PATH_RULES = [
    (r"\\proj\\gauntlet\\code\\fakeps2\\", "fakeps2"),
    (r"\\proj\\gauntlet\\", "game"),
    (r"\\dxg\\d3dx8\\", "d3dx8"),
    (r"\\dxg\\d3d8\\", "d3d8"),
    (r"\\dxg\\xgraphics\\", "xgraphics"),
    (r"\\dsound\\codecs\\wmv", "wmvdec"),
    (r"\\directx\\dsound\\", "dsound"),
    (r"\\ntos\\dd\\usb\\|\\xpp\\", "xpp"),
    (r"\\ntos\\xapi\\|\\ntos\\", "xapi"),
    (r"\\crt\\|\\vctools\\|\\crt_bld\\|\\langapi\\", "crt"),
]

# XBE code section -> area, for modules the paths leave open.
SECTION_AREAS = {"D3D": "d3d8", "D3DX": "d3dx8", "XGRPH": "xgraphics",
                 "DSOUND": "dsound", "WMVDEC": "wmvdec", "XPP": "xpp"}

SOURCE_EXT = (".c", ".cpp", ".cxx", ".asm", ".s")


def read_files(path):
    """f.txt -> {module: [source files]}, lower case, sources before headers."""
    files = {}
    if not os.path.exists(path):
        return files
    cur = None
    with open(path, encoding="latin1") as fh:
        for ln in fh:
            if ln.startswith("Compiland = "):
                cur = files.setdefault(ln[12:].strip(), [])
            elif ln.startswith("\t") and cur is not None:
                cur.append(ln.strip().rsplit(" (", 1)[0].lower())
    for k, v in files.items():
        v.sort(key=lambda f: not f.endswith(SOURCE_EXT))
    return files


def path_area(paths):
    for p in paths:
        for rx, area in PATH_RULES:
            if re.search(rx, p):
                return area
    return None


def module_area(module, files, section=None):
    """Area of one PDB module; section is the XBE section of its code."""
    if module is None:
        return SECTION_AREAS.get(section)
    m = module.lower()
    if m.endswith("xboxkrnl.exe"):
        return "kernel"
    if m.startswith(".\\release\\") or m.startswith("release\\"):
        # Game objects; their own sources say which are fakeps2.
        return path_area([f for f in files.get(module, []) if f.endswith(SOURCE_EXT)]) or "game"
    if "\\st_obj\\" in m or "\\mt_obj\\" in m or "\\intel\\" in m:
        return "crt"
    srcs = [f for f in files.get(module, []) if f.endswith(SOURCE_EXT)]
    area = path_area(srcs)
    if area and area not in GAME_AREAS:
        return area
    if section in SECTION_AREAS:
        return SECTION_AREAS[section]
    # Header-only matches (an XDK object that includes d3d8.hpp) come last.
    area = path_area(files.get(module, []))
    if area and area not in GAME_AREAS:
        return area
    # Left: runtime objects with no line info of their own (ehvecctr.obj).
    return "crt" if section == ".text" else None


def is_library(area):
    return area in LIBRARY_AREAS


# Communal variables the linker allocates after every object's .bss have no
# module in the PDB. The game's come first, in link order (progress.py);
# the libraries' that follow go by name, checked against the code that
# refers to them. Pattern -> area, first match wins; the rest are the CRT's.
COMMON_RULES = [
    (r"^OHCD_", "xpp"),
    (r"^Xapi|^NtGlobalFlag$|^CheckHeapFillPattern$|PchSym_.*Xapi", "xapi"),
    (r"PchSym_.*dsound", "dsound"),
    (r"^g_InvQuadRoot|^pDrmBuffer$", "wmvdec"),
]


def common_area(name):
    """Area of a library's communal variable (not one of the game's)."""
    for rx, area in COMMON_RULES:
        if re.search(rx, name):
            return area
    return "crt"
