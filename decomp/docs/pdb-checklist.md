# shell3D.pdb checklist

- [x] Confirm the PDB matches `default.xbe` (GUID and age against the XBE debug directory)
- [x] PDB format version and compiler (MSVC version from the module info)
- [x] Module and object file list (source file names, translation unit layout)
- [x] Public and global symbols with addresses
- [x] Function list with sizes, and which have line info
- [x] Type info: structs, classes, enums, typedefs
- [x] Libraries linked (XDK, D3D8, DirectSound, libc) to separate from game code
- [x] Export the results to `analysis/pdb/` (never committed)

Findings: [recon/pdb.md](recon/pdb.md). The PDB has no GUID (PDB 2.00 format) and is from a sibling link, not the retail XBE itself.
