# shell3D.pdb recon

What the retail Xbox disc's `shell3D.pdb` contains, whether it describes the
retail `default.xbe`, and what that means for where the decomp starts.
Everything here was measured on the owner's dump; the raw dumps live in
`analysis/pdb/` (never committed). Only counts and a few example names are
copied here.

## Recommendation: Xbox-first

Make the Xbox build the primary target, with the PDB as the source of truth
for names, files, types and locals, and treat GameCube as a later port of the
same C source.

- The PDB is nearly a full debug database for the game code: 148 game object
  files with their `.c`/`.cpp` paths, 4,026 game functions with sizes,
  3,994 of them with line numbers, 7,031 parameters and 2,772 locals with
  types and frame offsets, and 5,528 struct/class/union records with member
  offsets. No GameCube source of names comes close.
- The toolchain is pinned: MSVC 13.00.9254 (the VC++ 7.0 compiler shipped
  with XDK 4242), C for 129 of the 148 game files, no `/GL`, `/Oy` on, no
  RTTI in game code. All game objects used the same compiler build.
- The catch: the PDB is **not** the retail XBE's own PDB. It comes from a
  sibling link about two hours later (see below). Names and types carry over,
  but addresses do not, so the first tool to write is a PDB-to-XBE function
  mapper. That cost is small next to naming 4,000 functions by hand.
- GameCube-first would mean CodeWarrior matching with no symbols, then
  transplanting names from a different compiler's output. It only wins if
  the existing GameCube fan decomp is far enough along to reuse, which is a
  separate question.

## Inputs

| File | Source | SHA-1 |
| --- | --- | --- |
| Disc image | owner's dump, `orig/xbox/` | `4a70ccf9e8eefa20e954843bea2fbf7647711cf3` (expected value) |
| `default.xbe` | disc root (`\Default.xbe`, 1,253,376 bytes) | `5291bdd34d3721d212d4c1066b5bf4a9aa53eab2` |
| `shell3D.pdb` | disc root (6,685,696 bytes) | `5e9b3379d280517df08874e85adbe2a3bcd81cbc` |

The disc holds 2,479 files (947 MB). These two are the only executables or
symbol files on it; there is no `.map`.

Tools: extract-xiso (XboxDev, build-202609111233) for the image, a small
Python reader for the XBE header, and Microsoft's DIA2Dump sample (DIA SDK,
`msdia140.dll` loaded without registration) for the PDB. llvm-pdbutil was
not used because it cannot read this PDB format (next section).

## Does the PDB match the XBE?

**Short answer: same source and almost the same build, but not the same
link.** There is no GUID to match, and the evidence says the PDB is from a
later link.

### No GUID, no debug directory

- The PDB is the old container, `Microsoft C/C++ program database 2.00`
  (JG, 1 KB pages, 513 streams). Its PDB stream is version 19970604 with a
  32-bit **signature** and an age, not a GUID: signature `0x3C9BD347`,
  age 1. DBI version is 19970606. llvm-pdbutil only reads MSF 7.00, so it
  can't open this file; DIA can.
- An XBE has no PE debug directory, and imagebld did not carry a CodeView
  record (`NB10` or `RSDS`) into it: neither tag appears anywhere in the
  file. So a signature/age comparison isn't possible.
- The XBE header's debug path is `C:\proj\gauntlet\Code\Release\shell3D.exe`
  (debug file name `shell3D.exe`). The game objects in the PDB are under
  `C:\proj\gauntlet\Code\Release\`, so they are the same project and
  configuration.

### Timestamps

| | UTC |
| --- | --- |
| XBE image timestamp | 2002-03-22 23:00:39 |
| Embedded PE timestamp (XBE header) | 2002-03-22 23:00:36 |
| PDB signature (written when the PDB was created; age 1 means a fresh PDB) | 2002-03-23 00:58:47 |

The PDB was created almost two hours after the retail image was linked, and
the gap isn't a whole number of hours, so it isn't a time zone artefact.

### Section sizes

The PDB's section header stream records the PE it was linked with. Every
section is larger than the matching XBE section:

| Section | PDB (PE) size | XBE size |
| --- | ---: | ---: |
| `.text` | `0xD3A7A` | `0xAF9FC` |
| `D3D` | `0x17130` | `0xFDE0` |
| `D3DX` | `0x1D010` | `0x21C0` |
| `DSOUND` | `0x23B40` | `0x8454` |
| `WMVDEC` | `0x399CC` | `0x32824` |
| `XPP` | `0x5E14` | `0x5B44` |
| `.rdata` | `0x2F9C` | `0x21DC` |
| `.data` (virtual) | `0xAF2B24` | `0xADC3FC` |

The order of sections is the same. The pattern fits a `/DEBUG` link (which
defaults to `/OPT:NOREF,NOICF`) next to a retail link with `/OPT:REF,ICF`:
the library sections lose most of their unreferenced code, and tiny
identical functions disappear. The PDB's `.text` has 1-byte and 3-byte
functions (empty constructors and destructors) that are absent from the
XBE.

### Function-level comparison

With no PE to diff, I compared function sizes. The XBE's `.text` was split
at 16-byte boundaries that follow `0x90`/`0xCC` padding (2,263 spans), and
the PDB's 4,656 `.text` functions were taken in address order with their
exact lengths. A longest-common-subsequence on exact sizes then aligns them
in order.

| | Result |
| --- | --- |
| XBE spans matched to a PDB function of exactly the same size, in order | 1,763 of 2,263 |
| XBE `.text` bytes covered by those matches | 56% (58% counting padding) |
| Same test with the PDB function list shuffled (chance level) | 311 spans, 3.8% |
| Further game spans that equal two or more consecutive PDB functions (a split my padding test missed) | 6% of `.text` |
| Game spans left over, with no PDB function of the same size | about 31% of `.text` |
| C runtime/XDK code inside `.text` | almost none matches (about 5% of `.text`) |

So the game code is laid out in the same order, and well over half of it is
byte-for-byte the same size. Part of the leftover is noise from the boundary
heuristic, for example a function whose last byte is `0x90` or whose span
starts at a false `ret` boundary. Part is real: some functions differ by a
few bytes, and the runtime code in `.text` differs almost completely. That
fits a near-identical rebuild of the game with a different link and
library set, not a byte-identical one.

**Consequence:** the XBE is the matching target, and the PDB supplies names
and types through a mapping pass. A good mapper will use exact size runs as
anchors (as above), then fill gaps with call graph and string references.
Expect a residue of functions whose code changed between the two builds.

## Toolchain (from the XBE library table and the PDB)

XBE library table, all build **4242** (flags `0x4001`): XAPILIB, D3D8,
D3DX8, XGRAPHC, DSOUND, XBOXKRNL, WMVDEC, LIBCPMT, LIBCMT. The XDK objects in
the PDB come from `G:\xbox-jan02fre\...`, consistent with an early-2002 XDK
build. Title ID `0x4D57000E` ("Gauntlet Dark Legacy").

Compiler records in the PDB (`S_COMPILE` details, per compiland):

| Producer | Compilands |
| --- | ---: |
| Microsoft (R) Optimizing Compiler 13.00.9254 (front end and back end) | 462 |
| Microsoft (R) Macro Assembler 6.15.8803 | 38 |
| Microsoft (R) LINK (xboxkrnl import thunks), build 9290 | 145 |

- All 148 game objects: compiler **13.00.9254**, target "Pentium Pro/Pentium
  II", 129 in C and 19 in C++.
- 13.00.9254 is a pre-release VC++ 7.0 build bundled with the XDK; the
  public Visual Studio .NET 2002 compiler is 13.00.9466. Whether 9466
  produces the same code is the next thing to test (see the playbook).

### `/GL` (link-time code generation)

Off. All 607 compilands with compiler details report "Compiled with LTCG:
no", and per-function code with line records is present for every game
object. Functions can be matched one translation unit at a time.

### `/Oy` (frame pointer omission)

On for game code. The FPO stream has 7,391 records. Of the 4,003 in game
objects, every one is an FPO frame (frame type 0) and only 615 set up EBP
(functions that need a frame anyway). The 281 non-FPO frames are all in
library code. The XBE agrees: only 33 of 2,263 spans start with
`push ebp; mov ebp, esp`.

### `/GR` (RTTI) and C++

Off for game code. The only RTTI type descriptors (`??_R0`) are the C++
standard exceptions (`logic_error`, `bad_alloc` and so on, 15 publics). The
game's C++ classes have vtables (for example `Model`, `Gob`, `Math3D`,
`File`) but no type descriptors. 69 vtables in all, mostly XDK and D3DX.

## What the PDB contains

| Item | Count |
| --- | ---: |
| Public symbols | 9,207 |
| Global functions (with address and length) | 7,405 (4,026 in game objects) |
| Global/static data symbols | 7,009 |
| Thunks | 128 |
| Modules | 503: 148 game, 1 xboxkrnl import module, 354 XDK/CRT |
| Type records (TPI) | 21,836 (TPI version 19961031) |
| Struct/class/union records listed by DIA | 5,528, with 24,062 data members at fixed offsets |
| Enums | 457 |
| Typedef symbols | 8,412 |
| Base class records | 508 |
| Source files with line info | 516 (154 game: 123 `.c`, 22 `.cpp`, 9 `.h`) |
| Line records | 63,650 |
| Game functions with line numbers | 3,994 of 4,026 |
| Parameters / locals in game functions | 7,031 / 2,772, with types and frame offsets |

- **Types and struct layouts: yes.** Full member lists with offsets, for
  example the player record has a `partner` pointer at `+0x81C` and an
  action list at `+0x374`.
- **Locals: yes.** For example `DoAnimation` (`anim.c`) lists five
  parameters and one local with their types and frame offsets.
- **Line numbers: yes**, for nearly every game function, which gives each
  function's source file directly.

### Source tree

The game files fall under a few folders of `C:\proj\gauntlet\`:

| Folder | Files with line info |
| --- | ---: |
| `code\mb` | 57 |
| `code\game` | 53 |
| `bigape` (the "g3d" renderer) | 12 |
| `code\mov` | 10 |
| `shell3d` | 9 |
| `code\iop` | 7 |
| `code\fakeps2` | 4 |
| other | 2 |

Names such as `code\fakeps2`, `code\iop`, `pb_vu1dma`, `vucode` and the
`sce*` functions (`sceGsSetHalfOffset`, `scePadStateIntToStr`) show that the
Xbox build is the PS2 code base running on a PS2 API emulation layer. The
GameCube version very likely has the same structure (its disc even carries
`ANIM.PS2` files), so most of the game C should be shared across all three
console versions.

## Next steps

1. ~~Write the PDB-to-XBE mapper.~~ Done: [pdbmap.md](pdbmap.md) maps 96%
   of `.text` bytes into `config/xbox/symbols.txt`.
2. Test whether the public VC++ 7.0 compiler (13.00.9466) reproduces the
   game objects' code, starting with small C functions.
3. Name the XDK and CRT code by signature, since the PDB's library code
   does not line up with the retail XBE's.
4. Generate C headers for the game structs from the TPI (into
   `analysis/pdb/`, then hand-curate into `include/`).
