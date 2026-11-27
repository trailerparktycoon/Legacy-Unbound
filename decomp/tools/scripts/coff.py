"""Minimal i386 COFF object writer and PE image reader.

The writer makes the objects the split emits: named sections of raw bytes,
optional zero-fill (uninitialised) sections, and external symbols at offsets.
The reader pulls section contents out of the linked PE by name.
Formats follow the Microsoft PE/COFF specification.
"""

import struct

MACHINE_I386 = 0x14C

SCN_CNT_CODE = 0x00000020
SCN_CNT_INITIALIZED_DATA = 0x00000040
SCN_CNT_UNINITIALIZED_DATA = 0x00000080
SCN_ALIGN_1BYTES = 0x00100000
SCN_LNK_NRELOC_OVFL = 0x01000000
SCN_MEM_EXECUTE = 0x20000000
SCN_MEM_READ = 0x40000000
SCN_MEM_WRITE = 0x80000000

SYM_CLASS_EXTERNAL = 2
SYM_TYPE_FUNCTION = 0x20

REL_I386_DIR32 = 0x0006
REL_I386_REL32 = 0x0014


def characteristics(executable, writable, uninit=False):
    c = SCN_ALIGN_1BYTES | SCN_MEM_READ
    if uninit:
        c |= SCN_CNT_UNINITIALIZED_DATA
    elif executable:
        c |= SCN_CNT_CODE
    else:
        c |= SCN_CNT_INITIALIZED_DATA
    if executable:
        c |= SCN_MEM_EXECUTE
    if writable:
        c |= SCN_MEM_WRITE
    return c


class ObjectWriter:
    def __init__(self):
        self.sections = []  # (name, flags, data or None, size)
        self.relocs = []    # per section: [(offset, symbol index, type)]
        self.symbols = []   # (name, section index from 1, or 0 if undefined, value, is_function)
        self.index = {}     # symbol name -> index

    def add_section(self, name, flags, data=None, size=None):
        """Add a section; data=None makes it uninitialised with `size` bytes."""
        if len(name.encode()) > 8:
            raise ValueError(f"section name {name!r} longer than 8 bytes")
        self.sections.append((name, flags, data, len(data) if data is not None else size))
        self.relocs.append([])
        return len(self.sections)

    def add_symbol(self, name, section, value, function=False):
        """Define an external symbol; returns its index."""
        i = self.index.get(name)
        if i is not None:
            if self.symbols[i][1] != 0:
                raise ValueError(f"symbol {name!r} defined twice")
            self.symbols[i] = (name, section, value, function)
            return i
        self.index[name] = len(self.symbols)
        self.symbols.append((name, section, value, function))
        return self.index[name]

    def ref(self, name):
        """Index of a symbol, declaring it undefined if it isn't known yet."""
        i = self.index.get(name)
        if i is None:
            i = self.index[name] = len(self.symbols)
            self.symbols.append((name, 0, 0, False))
        return i

    def add_reloc(self, section, offset, symbol, kind):
        self.relocs[section - 1].append((offset, symbol, kind))

    def write(self, path):
        hdr_size = 20 + 40 * len(self.sections)
        raw = bytearray()
        headers = bytearray()
        for (name, flags, data, size), rel in zip(self.sections, self.relocs):
            if data is None:
                ptr = 0
            else:
                ptr = hdr_size + len(raw)
                raw += data
            relptr, nrel = 0, len(rel)
            if rel:
                relptr = hdr_size + len(raw)
                if nrel >= 0xFFFF:
                    # Too many for the 16-bit count: the first entry holds the real one.
                    flags |= SCN_LNK_NRELOC_OVFL
                    raw += struct.pack("<IIH", nrel + 1, 0, 0)
                    nrel = 0xFFFF
                for off, sym, kind in sorted(rel):
                    raw += struct.pack("<IIH", off, sym, kind)
            headers += struct.pack("<8sIIIIIIHHI", name.encode(), 0, 0, size, ptr, relptr, 0,
                                   nrel, 0, flags)
        strtab = bytearray()
        syms = bytearray()
        for name, sec, value, func in self.symbols:
            b = name.encode()
            if len(b) <= 8:
                nm = b.ljust(8, b"\0")
            else:
                nm = struct.pack("<II", 0, 4 + len(strtab))
                strtab += b + b"\0"
            syms += struct.pack("<8sIhHBB", nm, value, sec,
                                SYM_TYPE_FUNCTION if func else 0, SYM_CLASS_EXTERNAL, 0)
        symptr = hdr_size + len(raw)
        out = struct.pack("<HHIIIHH", MACHINE_I386, len(self.sections), 0, symptr,
                          len(self.symbols), 0, 0)
        out += headers + raw + syms + struct.pack("<I", 4 + len(strtab)) + strtab
        with open(path, "wb") as f:
            f.write(out)


class PeSection:
    def __init__(self, name, vaddr, vsize, data):
        self.name, self.vaddr, self.vsize, self.data = name, vaddr, vsize, data


class PeImage:
    """Sections of a linked PE, with addresses as absolute VAs."""

    def __init__(self, blob):
        if blob[:2] != b"MZ":
            raise ValueError("not a PE image")
        pe = struct.unpack_from("<I", blob, 0x3C)[0]
        if blob[pe:pe + 4] != b"PE\0\0":
            raise ValueError("no PE signature")
        nsec, = struct.unpack_from("<H", blob, pe + 6)
        opt_size, = struct.unpack_from("<H", blob, pe + 20)
        opt = pe + 24
        self.entry_rva, = struct.unpack_from("<I", blob, opt + 16)
        self.base, = struct.unpack_from("<I", blob, opt + 28)
        self.entry = self.base + self.entry_rva
        self.sections = []
        sh = opt + opt_size
        for i in range(nsec):
            name, vsize, rva, rawsize, rawptr = struct.unpack_from("<8sIIII", blob, sh + 40 * i)
            name = name.rstrip(b"\0").decode("latin-1")
            data = blob[rawptr: rawptr + min(rawsize, vsize)] if rawptr else b""
            self.sections.append(PeSection(name, self.base + rva, vsize, data))

    @classmethod
    def load(cls, path):
        with open(path, "rb") as f:
            return cls(f.read())

    def section(self, name):
        for s in self.sections:
            if s.name == name:
                return s
        return None
