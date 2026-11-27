"""Read and write Xbox executables (XBE).

Only the parts the build needs: the image header, the section table and the
section digests. Field offsets follow the public XBE format notes
(xboxdevwiki "Xbe"); nothing here comes from the XDK.

    python tools/scripts/xbe.py info <file.xbe>
"""

import hashlib
import struct
import sys

HEADER_FIELDS = [
    # (name, offset) of the 32-bit fields after the 256-byte signature
    ("base", 0x104),
    ("headers_size", 0x108),
    ("image_size", 0x10C),
    ("image_header_size", 0x110),
    ("timedate", 0x114),
    ("cert_addr", 0x118),
    ("num_sections", 0x11C),
    ("section_headers_addr", 0x120),
    ("init_flags", 0x124),
    ("entry_xor", 0x128),
    ("tls_addr", 0x12C),
    ("pe_stack_commit", 0x130),
    ("pe_heap_reserve", 0x134),
    ("pe_heap_commit", 0x138),
    ("pe_base", 0x13C),
    ("pe_image_size", 0x140),
    ("pe_checksum", 0x144),
    ("pe_timedate", 0x148),
    ("debug_path_addr", 0x14C),
    ("debug_name_addr", 0x150),
    ("debug_uname_addr", 0x154),
    ("kernel_thunk_xor", 0x158),
    ("nonkernel_import_addr", 0x15C),
    ("num_libraries", 0x160),
    ("libraries_addr", 0x164),
    ("kernel_library_addr", 0x168),
    ("xapi_library_addr", 0x16C),
    ("logo_addr", 0x170),
    ("logo_size", 0x174),
]

# Entry point and kernel thunk XOR keys for retail and debug images.
ENTRY_KEYS = {"retail": 0xA8FC57AB, "debug": 0x94859D4B}
THUNK_KEYS = {"retail": 0x5B6D40B6, "debug": 0xEFB1F152}

SECTION_SIZE = 56

# Section flags
SF_WRITABLE = 0x1
SF_PRELOAD = 0x2
SF_EXECUTABLE = 0x4
SF_INSERTED = 0x8  # added by the image builder (title images, XBLD), not the linker
SF_HEAD_RO = 0x10
SF_TAIL_RO = 0x20


class Section:
    def __init__(self, index, raw_header, name, data):
        (self.flags, self.vaddr, self.vsize, self.raw_addr, self.raw_size,
         self.name_addr, self.name_refcount, self.head_ref_addr,
         self.tail_ref_addr) = struct.unpack_from("<9I", raw_header)
        self.digest = raw_header[36:56]
        self.index = index
        self.name = name
        self.data = data

    def computed_digest(self, data=None):
        return section_digest(self.data if data is None else data)

    def __repr__(self):
        return (f"Section({self.name!r} va={self.vaddr:#x} vsize={self.vsize:#x} "
                f"raw={self.raw_addr:#x}+{self.raw_size:#x} flags={self.flags:#x})")


def section_digest(data):
    """SHA-1 of the 32-bit little-endian raw size followed by the raw bytes."""
    h = hashlib.sha1(struct.pack("<I", len(data)))
    h.update(data)
    return h.digest()


class Xbe:
    def __init__(self, blob):
        if blob[:4] != b"XBEH":
            raise ValueError("not an XBE (no XBEH magic)")
        self.blob = bytes(blob)
        self.h = {n: struct.unpack_from("<I", blob, o)[0] for n, o in HEADER_FIELDS}
        self.sections = []
        sh = self.h["section_headers_addr"] - self.h["base"]
        for i in range(self.h["num_sections"]):
            raw = blob[sh + i * SECTION_SIZE: sh + (i + 1) * SECTION_SIZE]
            s = Section(i, raw, "", b"")
            s.name = self.cstr(s.name_addr)
            s.data = blob[s.raw_addr: s.raw_addr + s.raw_size]
            self.sections.append(s)

    @classmethod
    def load(cls, path):
        with open(path, "rb") as f:
            return cls(f.read())

    def cstr(self, va):
        off = va - self.h["base"]
        end = self.blob.index(b"\0", off)
        return self.blob[off:end].decode("latin-1")

    def kind(self):
        """'retail' or 'debug', from which key decodes the entry into the image."""
        lo, hi = self.h["base"], self.h["base"] + self.h["image_size"]
        for k, key in ENTRY_KEYS.items():
            if lo <= self.h["entry_xor"] ^ key < hi:
                return k
        raise ValueError("entry point decodes with neither key")

    def entry(self):
        return self.h["entry_xor"] ^ ENTRY_KEYS[self.kind()]

    def kernel_thunk(self):
        return self.h["kernel_thunk_xor"] ^ THUNK_KEYS[self.kind()]

    def section(self, name):
        for s in self.sections:
            if s.name == name:
                return s
        raise KeyError(name)

    def section_at(self, va):
        for s in self.sections:
            if s.vaddr <= va < s.vaddr + max(s.vsize, s.raw_size):
                return s
        return None

    def libraries(self):
        out = []
        a = self.h["libraries_addr"] - self.h["base"]
        for i in range(self.h["num_libraries"]):
            name, major, minor, build, flags = struct.unpack_from("<8sHHHH", self.blob, a + 16 * i)
            out.append((name.rstrip(b"\0").decode("latin-1"), major, minor, build, flags))
        return out


def rebuild(original, contents):
    """Return a new XBE image: the original's headers and layout with section
    raw data replaced from `contents` (name -> bytes) and digests recomputed.

    Every section keeps its raw offset and raw size, so the bytes must be the
    same length as the original's; a different length means the link moved
    something and the matching build has failed anyway.
    """
    out = bytearray(original.blob)
    sh = original.h["section_headers_addr"] - original.h["base"]
    for s in original.sections:
        if s.name not in contents:
            continue
        data = contents[s.name]
        if len(data) != s.raw_size:
            raise ValueError(f"section {s.name}: {len(data):#x} bytes, expected {s.raw_size:#x}")
        out[s.raw_addr: s.raw_addr + s.raw_size] = data
        d = sh + s.index * SECTION_SIZE + 36
        out[d: d + 20] = section_digest(data)
    return bytes(out)


def relayout(original, linked, entry, tls, thunks, pe_image_size=None):
    """Return a new XBE whose linked sections are `linked` (name -> (vaddr,
    vsize, raw bytes)), wherever the link put them, for a non-matching build.

    The header area (certificate, library versions, logo, names) is the
    original's. Rebuilt from the link: each linked section's address, sizes,
    file offset (page-aligned, in image order, as the image builder laid
    them out) and digest; the inserted sections ($$XTIMAGE ...) moved to
    follow the last linked one at 32-byte alignment; the image size; and the
    entry point, TLS directory and kernel thunk table addresses. With
    nothing moved it reproduces the original byte for byte (mkxbe.py checks
    that on every matching build).

    Not rebuilt: the shared page reference counts sections point at, which
    the kernel only uses to load and unload sections at run time.
    """
    key = original.kind()
    base = original.h["base"]
    hsize = original.h["headers_size"]
    out = bytearray(original.blob[:hsize])
    sh = original.h["section_headers_addr"] - base
    raw = (hsize + 0xFFF) & ~0xFFF
    va_end = None
    body = []
    for s in original.sections:
        if s.flags & SF_INSERTED:
            vaddr = (va_end + 31) & ~31
            vsize, data = s.vsize, s.data
        else:
            vaddr, vsize, data = linked[s.name]
        raw_addr = raw if data else 0
        body.append((raw_addr, data))
        if data:
            raw = (raw + len(data) + 0xFFF) & ~0xFFF
        va_end = vaddr + vsize
        o = sh + s.index * SECTION_SIZE
        struct.pack_into("<5I", out, o, s.flags, vaddr, vsize, raw_addr, len(data))
        out[o + 36: o + 56] = section_digest(data)
    end = max(a + len(d) for a, d in body)
    # Whatever followed the original's last section (a page of zeros) follows here too.
    orig_end = max(s.raw_addr + s.raw_size for s in original.sections)
    tail = original.blob[orig_end:]
    out += bytes(end - len(out)) + tail
    for a, d in body:
        out[a:a + len(d)] = d
    fields = dict(HEADER_FIELDS)
    struct.pack_into("<I", out, fields["image_size"], va_end - base)
    struct.pack_into("<I", out, fields["entry_xor"], entry ^ ENTRY_KEYS[key])
    struct.pack_into("<I", out, fields["tls_addr"], tls)
    struct.pack_into("<I", out, fields["kernel_thunk_xor"], thunks ^ THUNK_KEYS[key])
    if pe_image_size is not None:
        struct.pack_into("<I", out, fields["pe_image_size"], pe_image_size)
    return bytes(out)


def main(argv):
    if len(argv) != 3 or argv[1] != "info":
        print(__doc__.strip().splitlines()[-1].strip())
        return 2
    x = Xbe.load(argv[2])
    h = x.h
    print(f"kind {x.kind()}  base {h['base']:#x}  entry {x.entry():#x}  "
          f"thunks {x.kernel_thunk():#x}  headers {h['headers_size']:#x}  image {h['image_size']:#x}")
    print(f"pe base {h['pe_base']:#x}  pe image {h['pe_image_size']:#x}  sha1 {hashlib.sha1(x.blob).hexdigest()}")
    print(f"{'#':>2} {'name':10} {'vaddr':>10} {'vsize':>9} {'raw':>9} {'rawsize':>9} flags digest")
    for s in x.sections:
        ok = "ok" if s.computed_digest() == s.digest else "MISMATCH"
        print(f"{s.index:2} {s.name:10} {s.vaddr:#10x} {s.vsize:#9x} {s.raw_addr:#9x} "
              f"{s.raw_size:#9x} {s.flags:#5x} {ok}")
    print("libraries:", ", ".join(f"{n} {a}.{b}.{c}" for n, a, b, c, _ in x.libraries()))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
