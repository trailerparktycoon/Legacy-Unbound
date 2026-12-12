"""Which build a binary is, for its debug symbols (docs/symbols.md).

- PE (gdl.exe, gdl-launcher.exe): the CodeView record's PDB GUID and age
  and PDB path, the image base and size. A PDB matches when its info
  stream holds the same GUID.
- ELF (Linux gdl and gdl-launcher, the Switch's gdl.elf): the GNU build-id
  note, and whether it has DWARF (.debug_info).
- NRO (gdl.nro): the build id elf2nro copied from gdl.elf's note, at 0x40.

Only the standard library, so release.py and symbolize.py run anywhere.
"""

import struct


class BinError(Exception):
    pass


def _read(path):
    with open(path, "rb") as f:
        return f.read()


def pe_info(path):
    """{'guid': 32 hex chars as dbghelp prints them, 'age', 'pdb', 'base',
    'size', 'guid_bytes'} for a PE image with a CodeView RSDS record."""
    d = _read(path)
    if d[:2] != b"MZ":
        raise BinError("%s isn't a PE image" % path)
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    if d[pe:pe + 4] != b"PE\0\0":
        raise BinError("%s has no PE header" % path)
    nsec, opt_size = struct.unpack_from("<H", d, pe + 6)[0], struct.unpack_from("<H", d, pe + 20)[0]
    opt = pe + 24
    magic = struct.unpack_from("<H", d, opt)[0]
    if magic == 0x20B:
        base = struct.unpack_from("<Q", d, opt + 24)[0]
        dirs = opt + 112
    elif magic == 0x10B:
        base = struct.unpack_from("<I", d, opt + 28)[0]
        dirs = opt + 96
    else:
        raise BinError("%s: unknown optional header 0x%x" % (path, magic))
    size = struct.unpack_from("<I", d, opt + 56)[0]
    dbg_rva, dbg_size = struct.unpack_from("<II", d, dirs + 6 * 8)
    secs = opt + opt_size

    def off(rva):
        for i in range(nsec):
            s = secs + 40 * i
            vsize, va, rsize, raw = struct.unpack_from("<IIII", d, s + 8)
            if va <= rva < va + max(vsize, rsize):
                return raw + rva - va
        raise BinError("%s: RVA 0x%x in no section" % (path, rva))

    info = {"base": base, "size": size}
    if dbg_rva:
        o = off(dbg_rva)
        for i in range(dbg_size // 28):
            typ, _, rva, raw = struct.unpack_from("<IIII", d, o + 28 * i + 12)
            if typ == 2 and d[raw:raw + 4] == b"RSDS":
                g = d[raw + 4:raw + 20]
                age = struct.unpack_from("<I", d, raw + 20)[0]
                end = d.index(b"\0", raw + 24)
                d1, d2, d3 = struct.unpack_from("<IHH", g)
                info.update(guid_bytes=g, age=age, pdb=d[raw + 24:end].decode("utf-8", "replace"),
                            guid="%08X%04X%04X%s" % (d1, d2, d3, g[8:].hex().upper()))
                return info
    raise BinError("%s has no PDB record (built without /DEBUG?)" % path)


def pdb_matches(pdb_path, info):
    """The PDB's info stream holds the image's GUID (it starts a page, so
    the 16 bytes never straddle two)."""
    d = _read(pdb_path)
    if not d.startswith(b"Microsoft C/C++ MSF 7.00\r\n\x1aDS"):
        return False
    return info["guid_bytes"] in d


def elf_info(path):
    """{'build_id': hex or None, 'debug': has .debug_info, 'machine'}."""
    d = _read(path)
    if d[:4] != b"\x7fELF":
        raise BinError("%s isn't an ELF file" % path)
    if d[4] != 2 or d[5] != 1:
        raise BinError("%s isn't a 64-bit little-endian ELF" % path)
    machine = struct.unpack_from("<H", d, 18)[0]
    shoff = struct.unpack_from("<Q", d, 0x28)[0]
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", d, 0x3A)
    secs = []
    for i in range(shnum):
        s = shoff + i * shentsize
        name, typ = struct.unpack_from("<II", d, s)
        offset, size = struct.unpack_from("<QQ", d, s + 24)
        secs.append((name, typ, offset, size))
    strtab = secs[shstrndx] if shnum else None

    def sname(n):
        o = strtab[2] + n
        return d[o:d.index(b"\0", o)].decode("ascii", "replace")

    build_id, debug = None, False
    for name, typ, offset, size in secs:
        nm = sname(name) if strtab else ""
        if nm == ".debug_info" and size:
            debug = True
        if typ == 7:  # SHT_NOTE
            o = offset
            while o + 12 <= offset + size:
                nsz, dsz, ntype = struct.unpack_from("<III", d, o)
                nmv = d[o + 12:o + 12 + nsz]
                desc_o = o + 12 + ((nsz + 3) & ~3)
                if ntype == 3 and nmv.rstrip(b"\0") == b"GNU":
                    build_id = d[desc_o:desc_o + dsz].hex()
                o = desc_o + ((dsz + 3) & ~3)
    return {"build_id": build_id, "debug": debug, "machine": {0x3E: "x86_64", 0xB7: "aarch64"}.get(machine,
                                                                                               hex(machine))}


def elf_build_id_bytes(data):
    """The GNU build id of an ELF held in memory (a tarball member)."""
    import os
    import tempfile
    fd, p = tempfile.mkstemp()
    try:
        with os.fdopen(fd, "wb") as f:
            f.write(data)
        return elf_info(p)["build_id"]
    finally:
        os.remove(p)


def nro_build_id(path):
    with open(path, "rb") as f:
        d = f.read(0x60)
    if d[0x10:0x14] != b"NRO0":
        raise BinError("%s isn't an NRO" % path)
    return d[0x40:0x60].hex()


def nro_matches(nro_id, elf_id):
    """elf2nro copies the note's bytes and pads the 32-byte field with zeros."""
    return bool(elf_id) and nro_id.startswith(elf_id) and set(nro_id[len(elf_id):]) <= {"0"}


# Small but well-formed stand-ins, for release.py's and symbolize.py's
# self-tests.

def fake_pe(guid16, age, pdb_name, payload=b""):
    """A PE32+ image with one section holding a CodeView RSDS record."""
    sect_raw = 0x200
    rsds = b"RSDS" + guid16 + struct.pack("<I", age) + pdb_name.encode() + b"\0"
    dbg = struct.pack("<IIHHIIII", 0, 0, 0, 0, 2, len(rsds), 0x1000 + 28, sect_raw + 28)
    body = dbg + rsds + payload
    pe = 0x80
    opt_size = 112 + 16 * 8
    h = bytearray(sect_raw)
    h[0:2] = b"MZ"
    struct.pack_into("<I", h, 0x3C, pe)
    h[pe:pe + 4] = b"PE\0\0"
    struct.pack_into("<HHIIIHH", h, pe + 4, 0x8664, 1, 0, 0, 0, opt_size, 0x22)
    opt = pe + 24
    struct.pack_into("<H", h, opt, 0x20B)
    struct.pack_into("<Q", h, opt + 24, 0x140000000)
    struct.pack_into("<I", h, opt + 56, 0x2000)
    struct.pack_into("<I", h, opt + 108, 16)
    struct.pack_into("<II", h, opt + 112 + 6 * 8, 0x1000, 28)
    s = opt + opt_size
    h[s:s + 8] = b".rdata\0\0"
    struct.pack_into("<IIII", h, s + 8, len(body), 0x1000, len(body), sect_raw)
    return bytes(h) + body


def fake_pdb(guid16):
    return b"Microsoft C/C++ MSF 7.00\r\n\x1aDS\0\0\0" + b"\0" * 64 + struct.pack("<II", 20000404, 0) + guid16


def fake_elf(build_id, debug=True, payload=b"", machine=0x3E):
    """An ELF64 with a GNU build-id note and, if debug, a .debug_info."""
    names = b"\0.shstrtab\0.note.gnu.build-id\0.debug_info\0"
    note = struct.pack("<III", 4, len(build_id), 3) + b"GNU\0" + build_id
    data = names + note + (b"\x01\x02" if debug else b"") + payload
    o_names, o_note = 64, 64 + len(names)
    o_dbg = o_note + len(note)
    shoff = 64 + len(data)
    shoff += (-shoff) % 8
    secs = [(0, 0, 0, 0), (1, 3, o_names, len(names)), (11, 7, o_note, len(note))]
    if debug:
        secs.append((30, 1, o_dbg, 2))
    hdr = bytearray(64)
    hdr[0:4] = b"\x7fELF"
    hdr[4], hdr[5], hdr[6] = 2, 1, 1
    struct.pack_into("<HHI", hdr, 16, 3, machine, 1)
    struct.pack_into("<Q", hdr, 0x28, shoff)
    struct.pack_into("<HHHHHH", hdr, 0x34, 64, 0, 0, 64, len(secs), 1)
    out = bytearray(hdr) + data + b"\0" * (shoff - 64 - len(data))
    for name, typ, off, size in secs:
        sh = bytearray(64)
        struct.pack_into("<II", sh, 0, name, typ)
        struct.pack_into("<QQ", sh, 24, off, size)
        out += sh
    return bytes(out)


def fake_nro(build_id, payload=b""):
    d = bytearray(0x80)
    d[0x10:0x14] = b"NRO0"
    d[0x40:0x40 + len(build_id)] = build_id
    return bytes(d) + payload


def macho_uuids(data):
    """The LC_UUID of each Mach-O slice in data (a thin 64-bit file, or a
    fat one), as upper-case 8-4-4-4-12 strings, the way dwarfdump --uuid
    prints them: a dSYM's DWARF file carries its binary's."""
    def thin(off):
        magic = struct.unpack_from("<I", data, off)[0]
        if magic != 0xFEEDFACF:
            raise BinError("not a 64-bit Mach-O (magic 0x%08x)" % magic)
        ncmds = struct.unpack_from("<I", data, off + 16)[0]
        p = off + 32
        for _ in range(ncmds):
            cmd, size = struct.unpack_from("<II", data, p)
            if cmd == 0x1B and size >= 24:     # LC_UUID
                u = data[p + 8:p + 24].hex().upper()
                return "%s-%s-%s-%s-%s" % (u[:8], u[8:12], u[12:16], u[16:20], u[20:])
            p += size
        raise BinError("a Mach-O without LC_UUID")

    if len(data) < 32:
        raise BinError("too short for a Mach-O")
    if struct.unpack_from(">I", data, 0)[0] in (0xCAFEBABE, 0xCAFEBABF):
        wide = struct.unpack_from(">I", data, 0)[0] == 0xCAFEBABF
        n = struct.unpack_from(">I", data, 4)[0]
        out = set()
        for i in range(n):
            if wide:
                off = struct.unpack_from(">Q", data, 8 + i * 32 + 8)[0]
            else:
                off = struct.unpack_from(">I", data, 8 + i * 20 + 8)[0]
            out.add(thin(off))
        return out
    return {thin(0)}


def fake_macho(uuid16, payload=b""):
    """A thin arm64 Mach-O with one LC_UUID, for the self-tests."""
    cmd = struct.pack("<II", 0x1B, 24) + uuid16
    hdr = struct.pack("<IiiIIIII", 0xFEEDFACF, 0x0100000C, 0, 2, 1, len(cmd), 0, 0)
    return hdr + cmd + payload
