# The Xbox build

The default build rebuilds the player's `default.xbe` from per-unit objects
and checks its SHA-1. It is byte-identical from the first commit: with no
decompiled code, every unit is the original bytes, and matching work then
replaces units with C one at a time without ever breaking the hash.

## Quick start (Windows)

```sh
python tools/scripts/fetch_toolchain.py   # VC 7.0 tools and ninja into tools/ (once)
pip install capstone                      # x86 decoder for relocation recovery (once)
python configure.py                       # finds orig/xbox/default.xbe, writes build.ninja
tools/ninja/ninja.exe                     # build/xbox/default.xbe: OK
python tools/ci.py                        # the gate; must print PASS before a push
```

`configure.py` looks for `orig/xbox/default.xbe` in this checkout and then in
the main checkout (worktrees have no `orig/`), or takes `--xbe PATH`. The
expected hash is `config/xbox/default.sha1`.

## Pipeline

```
default.xbe --split.py--> build/xbox/asm/*.obj ┐
src/**/*.c  --cl.exe----> build/xbox/src/*.obj ┴-link.py--> shell3D.exe --mkxbe.py--> default.xbe --check--> default.xbe.ok
```

1. **Units** (`tools/scripts/splits.py`). `config/xbox/splits.txt` uses
   decomp-toolkit's layout: a unit name, then `section start:0x.. end:0x..`
   lines with absolute VAs. Bytes no unit owns become generated asm units
   (`asm/<section>_<address>`), so the empty file means one asm unit per
   section. A unit is compiled when its source file exists and it is not
   listed in `config/xbox/nonmatching.txt`; otherwise it stays asm.
2. **Relocations** (`relocs.py`). The XBE has no relocation table, so the
   split recovers one: every absolute address and every 32-bit branch in
   the linked sections (see "Relocations" below).
3. **Split** (`split.py`). Each asm unit becomes an i386 COFF object of
   original bytes, one section per range, with each recovered site zeroed
   and turned into a `DIR32` or `REL32` relocation against a symbol, so the
   linker writes the address back. `.bss` units (below) become
   uninitialised `.data$zz` sections. Any other section's zero-fill tail
   (its virtual size past its raw data) is emitted as zeros in the unit
   that ends the section. From `.rdata` on, sections are emitted as data,
   not code: the XBE flags them executable, but cl emits `.rdata` and
   `.data` as data and the linker puts code and data in separate output
   sections, code first.
4. **Link order.** The linker places each section's contributions in
   command-line order, so objects are topologically sorted to keep every
   section in address order (a unit owning `.text` and `.data` ranges must
   come after the asm gap before its `.data` range). Conflicting orders are a
   configure error.
5. **Link** (`link.py`). `/FIXED /BASE:0x10000 /ALIGN:32`, no default libs,
   entry at the original entry point (`__xbe_entry`, exported by the unit
   holding it). The XDK linker put `.text` at `0x11000`; a stock linker
   starts right after its own headers, so `link.py` links a padding section
   first, measures it and relinks once so `.text` lands at `0x11000`. With
   `/ALIGN:32` every later section then packs exactly as in the XBE.
6. **XBE** (`mkxbe.py`). Takes the original headers (certificate, signature,
   library versions, logo, title images) and replaces every linked section's
   bytes with the PE's, after checking each section's VA, virtual size and
   the entry point. Section digests are recomputed (SHA-1 of the 32-bit raw
   size then the raw bytes). Sections the image builder inserted
   (`$$XTIMAGE`, `$$XSIMAGE`, flag 0x8) are carried over.
7. **Check.** SHA-1 of the result against `config/xbox/default.sha1`.

Because every pointer in an asm unit is a relocation, the matching build is
a real relink: an asm unit can move, and a compiled unit can replace one, as
long as the names line up (next section). The default build still lands
every unit at its original address, so it stays SHA-identical.

## Interfaces for matching work

These are what a matching thread relies on; change them only with a note here.

- **Units.** `config/xbox/splits.txt`, decomp-toolkit layout, absolute VAs,
  half-open ranges. Name a unit by its source path (`src/game/player.c`);
  it is compiled once that file exists. A unit may own ranges in several
  sections; link order is derived, so list units in any order. Generated
  asm units are named `asm/<section>_<VA>` and their objects
  `build/xbox/asm/asm_<section>_<VA>.obj`; compiled objects go to
  `build/xbox/src/<path>.obj`.
- **Data units (`.bss`).** `.data`'s zero fill (`0x132AB8` to `0xBF271C`,
  11.0 MB) is a pseudo-section `.bss`, split like any other:
  `.bss start:0x.. end:0x..` ranges, gaps become `asm/bss_<VA>` units. The
  XDK linker merged `.bss` into `.data` after all initialised data, in link
  order; `tools/scripts/cc.py` (the `cc` rule) renames a compiled object's
  `.bss` section to `.data$zz`, which the linker groups after every `.data`
  contribution in command-line order, where the asm `.bss` units are too.
  So a C unit owns its uninitialised data exactly, and the hash checks its
  size (the `.data` virtual size) and every reference to it.
  - Give each uninitialised global an explicit `= {0}` (or make it
    `static`). A plain `int x[N];` is communal: it is in no section, and the
    linker allocates it after everything else, so `.data` comes out too long.
  - A unit has one `.bss` range. A C++ object can have several `.bss`
    sections (COMDAT statics: pb_texture, pb_objregs, mb_particle,
    gcontrolpads, mb_main), but they sit next to each other, so one range
    covers them all: cc.py renames each to `.data$zz` and the linker keeps
    them in object order. `bssunit.py` drafts such objects as one range.
  - The game's globals are mostly communal variables, which the XDK linker
    allocated after every object's own `.bss` (from about `0x1A8300`, 10.5 MB;
    the PDB's section contributions list them as `* Linker *`), in an order
    unrelated to the files. Each lives in a unit of its own,
    `src/common/<name>.c` (`src/common/sTempARAMSimulation.c`): the names
    are unique, and several files often use one.
  - An object's own `.bss` (its file statics) belongs in the file's own
    unit. While the file's code is asm it waits in a data-only unit,
    `src/bss/<source path>`, with each static external (asm refers to it by
    name). To take it over, a code unit (`src/code/...`) moves the
    definitions into its file, adds the `.bss` range to its own unit and
    deletes the `src/bss/` file and its splits.txt entry. A variable can
    only become `static` again once every function using it is in that
    unit; until then it stays external, or the asm can't link. Code units
    must not define `.bss` any other way: a compiled `.bss` that no `.bss`
    range owns lands out of place and fails the hash.
  - `tools/scripts/bssunit.py --module NAME.OBJ --write` drafts such a unit
    from the PDB (names, types, sizes, address checked against the
    references and compiled to check every offset); `--common` does a run
    of communal variables at an address found by hand.
  - The name of each data symbol goes in `symbols_manual.txt` with
    `type:object size:..` and the evidence for its address. cl aligns a
    `.bss` holding an array to 8 bytes; where the original object started
    off that boundary (worldcol.c at `0x1382E4`), cc.py lowers the
    alignment of the unit's first `.bss`, `.data` and `.rdata` section to
    what its start allows. Layout inside the section doesn't change. So a
    file's statics start exactly where its range does, without borrowing a
    neighbour's variable.
  - Initialised data: `src/data/<source path>` (and `<stem>.2.c`, ...),
    drafted by `tools/scripts/dataunit.py`; text stays in asm. A code unit
    that needs one of these tables takes it over as with `src/bss/`.
  - Constants in `.rdata` (literals, const tables): `src/rdata/<source
    path>`, drafted by `tools/scripts/rdataunit.py`, with `.rdata` ranges.
    A literal is defined there as `_real_<hex>`, the name objfix.py gives
    a code unit's reference to it, so no code unit defines a copy. A code
    unit that defines a file's `static const` table takes that range over
    as with `src/bss/` ([data.md](data.md#constants-in-rdata-srcrdata)).
    A checkout without them (a public copy) generates them from the
    player's XBE into `build/xbox/gen/src/rdata/` during the build
    ([data.md](data.md#generated-from-the-xbe)).
  - Which units exist and how their addresses were found:
    [data.md](data.md).
- **Groups (/GX code).** The linker sorts `section$suffix` contributions
  after the plain ones, so the original put /GX exception funclets
  (`.text$x`) after all of `.text`, from `0xC06E0`, and the exception
  tables (`.xdata$x`, merged into `.rdata`) after all of `.rdata`, from
  `0x1162A4`. `config/xbox/groups.txt` names each group and where it
  starts; from there to the end of its section it is a pseudo-section,
  split like any other: `.text$x start:.. end:..` and `.rdata$x start:..
  end:..` ranges, gaps as `asm/text_x_<VA>` and `asm/rdata_x_<VA>`. A /GX
  unit owns its function's `.text` range plus its funclets' `.text$x` and
  its tables' `.rdata$x` ranges; cc.py renames cl's `.xdata$x` to
  `.rdata$x`. `__except_list` (fs:0, which the CRT defines as an absolute
  0) is defined by link.py's padding object.
- **Not matching yet.** List the unit in `config/xbox/nonmatching.txt`. The
  matching build then keeps its original bytes; `--non-matching` compiles it.
- **Start addresses.** cl gives `.text` and data sections 16-byte (or
  wider) alignment, so a compiled unit must start where the original object
  started, which the linker had aligned too. Asm units are byte-aligned
  and fill any gap.
- **Duplicate functions.** cc.py passes objfix.py the symbols.txt
  function names outside the unit's ranges: the object's copy of one of
  them (an inline, a template, a compiler-generated function) is dropped
  and its calls go to the unit that defines it. Vector and scalar deleting
  destructors (`??_E`, `??_G`) that nothing in the object uses are dropped
  too.
- **Statics.** Some functions only match when their file's variables are
  `static` (cl then knows nothing else aliases them), but asm in other
  units still uses those variables by name. `config/xbox/statics.txt`
  (`unit: name name ...`) lists statics that cc.py makes external in the
  unit's object after compiling: the C keeps `static`, and the code is as
  the original's. A listed name that isn't a static in the object stops
  the build. The unit must own the variables' range (`.bss` or `.data`).
  The C writes these statics as `GDL_STATIC` (`include/shared/gdl_static.h`,
  included by each file that uses it): `static` under MSVC, so cl sees the
  same code, and nothing elsewhere, since other builds (the port's aarch64
  GCC) have no cc.py step and their callers in other units would otherwise
  reach stubs. A whole-file source that several units include then defines
  the same global in each of them; the copies are identical, and the port
  links with `--allow-multiple-definition`. In a `.cpp` unit a function
  keeps its C++ (mangled) name. A static that isn't listed stays `static`,
  unless C in another unit calls it on 64-bit builds (`move_logic00`).
  adstream_all.h spells the condition out (`#ifdef _MSC_VER` around
  `static`) instead: with the header's two macro names in the unit, cl
  13.00 swaps two of adsMoveCookedToSpu's stack slots.
- **Per-unit flags.** `config/xbox/cflags.txt`, `unit: flags`, adds cl
  flags for one unit on top of `CFLAGS` (`/GX` for code built with
  exception handling, such as PlayVQMovie). `fncmp.py cmp` uses them too.
- **End addresses.** cl pads each function's COMDAT to 16 bytes. For a
  unit with one `.text` range, `cc.py --text-size` (configure.py passes the
  range's length) cuts the padding after the last function, so the unit
  ends where its range does, unaligned if the original did (dcs.c before
  err.c's 1-byte functions). It stops the build if the excess isn't
  `int3`/`nop` padding or holds a relocation. This assumes the linker lays
  out the object's `.text` sections in object order.
- **Symbols.** `config/xbox/symbols.txt` (written by `pdbmap.py`) is read
  leniently: any `name = [section:]0xADDR` line. Names are COFF (decorated)
  names: `_main`, `?Init@g3d@@QAEXXZ`, statics undecorated. Every recovered
  relocation targets a symbol: the symbols.txt name at that address, or else
  `_lbl_XXXXXXXX`, which is C's `lbl_XXXXXXXX`. The asm unit owning an
  address defines all names there.
- **Two names at one address.** `/OPT:ICF` folded identical functions, so
  one address can carry several names (empty constructors, destructors and
  Close functions). The first name at an address in `symbols.txt` is the
  primary one; asm's references use it, and the asm unit holding the
  address defines every name there, so C can call any of them. (LINK 7.0
  ignores `/ALTERNATENAME`.) Inside a compiled unit C can't define a second
  name (a C++ destructor name in a C file), so cc.py has objfix.py turn
  every reference to a second name into one to the primary
  (`??1gcontrolpad@@QAE@XZ` calls `_AudioEndGame` in sounds.c).
  - In `symbols.txt`, write the extra name on its own line **after** the
    primary.
  - In `symbols_manual.txt` it goes **before** the primary: pdbmap.py's
    `read_manual` takes the last line at an address as the primary, and
    writes the other names after it in symbols.txt.
- **Hand-checked symbols.** `config/xbox/symbols_manual.txt`, same format,
  with the evidence in a comment; `pdbmap.py` merges it into symbols.txt,
  replacing the mapper's entry at the same address or name. Data symbols
  go there. A `// drop: 0xADDR reason` line removes a wrong mapper entry
  (one on padding or inside another function) without naming the address. Matching workflow and tools: [matching.md](matching.md).
- **What C must define.** Every name asm refers to inside a compiled unit.
  A reference to an address inside a compiled unit with no name of its own
  (a struct member, an array element) uses the nearest symbols.txt name
  below it in the same range plus an addend, so only the start of each
  object needs a name.
  For a `_lbl_` target the split prints `the C must define lbl_XXXXXXXX`;
  the usual fix is a symbols.txt name for it (data symbols are not mapped
  yet) or the right unit boundary. A missing one is a link error, never a
  silent mismatch. C refers to asm code and data by the same names.
- **Compiled objects** (`tools/scripts/objfix.py`, run by the ninja `cc`
  rule and by fncmp.py right after cl). It removes COMDATs of static
  functions nothing in the object refers to (cl emits an inlined static
  helper out of line too; the retail link dropped it with `/OPT:REF`, ours
  is `/OPT:NOREF` because asm units hold code nothing visibly references),
  with their symbols, relocations and associative sections. And it turns
  every literal COMDAT still referenced into an undefined external, so the
  asm `.rdata` copy satisfies it: `__real@<hex>` becomes `__real_<hex>`,
  `__xmm@<hex>` `__xmm_<hex>`, and a `??_C@` string keeps its name. An
  object with nothing to fix is unchanged. `objfix.py --selftest` (in CI)
  compiles, fixes and links a test file.
- **Literal names.** `pdbmap.py` names the PDB's `__real@<hex>` constants
  in symbols.txt as `__real_<hex>` (type:object), at the XBE address where
  the same bytes sit near the PDB's place (394 of 466; the rest are not in
  the retail `.rdata`). C's `extern const double _real_<hex>` is the same
  symbol. A constant it misses goes in symbols_manual.txt by hand; a string
  literal too, under its decorated `??_C@` name.
- **Overrides.** `config/xbox/relocs.txt`: `0xSITE = none` drops a false
  pointer, `0xSITE = 0xTARGET` adds a missed DIR32.
- **Outputs to grep.** `build/xbox/relocs.txt` (every site: `site kind
  target`, after a coverage summary) and `build/xbox/split.stamp`.

## Relocations

`tools/scripts/relocs.py` (capstone) recovers them in about 6 seconds:

- **Code**, by recursive descent from every symbols.txt function, the entry
  point, call and jump targets, code pointers in data, and 16-byte-aligned
  starts after padding in `.text`. `call`/`jmp`/`jcc rel32` give REL32
  sites; 32-bit memory displacements that point into a linked section give
  DIR32 sites; `jmp [reg*4 + table]` reads a switch table, one DIR32 per
  entry. A 32-bit immediate counts only if it hits a known code start or a
  data address that is not 4 KB aligned, because sizes such as `0x20000`
  fall inside the image too. Immediates of `and`, `or`, `xor`, `test`,
  `imul`, shifts, rotates and bit tests are never addresses (`and esi,
  0xF0000` in PlayerWorldDamage equals a WMVDEC function start), except
  an `and` right after `sbb`, `dec` or `neg` of the same register, MSVC's
  branch-free `c ? 0 : &f` (inflate.c's `adler32`); nor is a
  multiple of 10,000 that isn't a named start (`10000000` fell inside
  sTempARAMSimulation).
- **Data**: every 4-aligned word in data sections, and in code-section
  bytes the descent never decoded, that points into a linked section: at a
  decoded instruction start if it points into code, not 4 KB aligned if it
  points into data.

On the retail XBE: 37,261 DIR32 and 19,667 REL32 sites, 194 switch tables;
the descent decodes 96% of `.text` (the rest is tables and padding) and
60-99% of the library sections, whose remainder is mostly data.

It is heuristic. A missed pointer only matters once its target moves, and
a false one once its own bytes change. The hash check proves the
relocations are applied correctly, not that recovery found every pointer.

`python tools/scripts/movetest.py [--before UNIT] [--pad 0x24]` relinks with
padding in front of a unit and checks that every byte outside a relocation
is unchanged and every site holds its moved target. CI runs it on the first
`.text` unit and on the first `.bss` unit (`--section .bss`). It was also run on a test compiled unit in the middle of
`.text` (a naked C function standing in for the original at `0x000110E0`),
which built SHA-identical and moved cleanly.

## When the hash fails

```sh
python tools/scripts/xbediff.py <orig>/default.xbe build/xbox/default.xbe --symbols config/xbox/symbols.txt
python tools/scripts/xbediff.py <orig>/default.xbe build/xbox/shell3D.exe   # before mkxbe
```

It compares header fields and the section table, then prints the first
differing runs of each section by VA, with the nearest symbol in the same
section. `mkxbe.py` already stops with a list when a section moved or
changed size, which is almost always link order or a unit's size.
`python tools/scripts/xbe.py info FILE` prints the header and section table
and verifies the stored digests.

## Toolchain

The PDB pins game code to MSVC **13.00.9254** (the compiler in XDK 4242),
no `/GL`, `/Oy` on (docs/recon/pdb.md). That build is XDK-only and can't be
redistributed. The nearest freely obtainable one is **13.00.9466**, the
Visual C++ .NET 2002 (VC 7.0) retail compiler, from the MSVC-7.0-Portable
archive that decomp.me also uses. `fetch_toolchain.py` downloads it with a
pinned SHA-256 into `tools/msvc7.0/` (`Bin/CL.EXE`, `Bin/LINK.EXE` 7.00.9466,
`Include/`), and ninja 1.12.1 into `tools/ninja/`. Nothing from the XDK or
MSVC is committed.

- 9254 and 9466 are one release apart. Expect them to agree on most code;
  where a function only matches with the XDK compiler, record it in
  `docs/` rather than chasing it.
- The all-asm build is linker-independent (raw bytes at fixed addresses):
  it also passes with a current Visual Studio `link.exe`. `configure.py`
  uses `--linker`, then `GDL_LINK`, then `tools/msvc7.0/Bin/LINK.EXE`, then
  Visual Studio's x86 linker through vswhere. Use the VC 7.0 linker once C
  units arrive: COMDAT and section ordering details differ between
  linkers.
- Game C will need XDK headers (`xtl.h` and friends), which can't be
  fetched. Units should declare what they use in `include/`.
- The compile flags in `configure.py` (`CFLAGS`) are a first guess beyond
  `/Oy` and no `/GL`; pin them per area as matching starts.

## The non-matching build

`python configure.py --non-matching` writes `build-nonmatching.ninja`
(`ninja -f build-nonmatching.ninja`) with output in `build/xbox-nonmatching/`.
It adds `/DNONMATCHING` and also compiles the units in `nonmatching.txt`,
and skips the hash check. With relocations, code that changes size moves
everything after it consistently, within the limits of recovery above.

`mkxbe.py --relayout` then builds `build/xbox-nonmatching/default.xbe` from
the link instead of the original layout: every linked section's address,
sizes, page-aligned file offset and digest; the image builder's inserted
sections (`$$XTIMAGE`, `$$XSIMAGE`) moved after the last linked one; the
image size; and the entry point, TLS directory and kernel thunk table,
whose new addresses come from the link map (split.py defines `__xbe_tls`
and `__xbe_thunks` where the original header pointed, as it does
`__xbe_entry`). The header area itself (certificate, library versions,
logo) is the original's. Every matching build also runs the same path on
its own link and stops if it doesn't reproduce the original byte for
byte, so the relayout is checked continuously.

Not rebuilt yet: the shared page reference counts each section header
points at (the kernel uses them only to load and unload sections at run
time). Nothing here has been run on hardware or an emulator.

## CI

`python tools/ci.py` runs, quietly, with the full log in `build/ci.log`:

| Step | Fails on |
| --- | --- |
| game-file guard | tracked or addable files with game or binary extensions, over 5 MB, or starting with XBE, PE, ELF or PDB magic |
| personal-details guard | the clone's `guard-patterns`, this machine's user and host name, home paths, private IPs, private network hosts and unlisted emails, in files, paths and branch commit messages |
| lint | Python that does not compile |
| objfix self-test | objfix.py's test object not compiling, fixing and linking |
| rdataunit self-test | rdataunit.py's test table (literals, padding, words, a pointer) not compiling to its bytes |
| matching build + sha1 | configure or ninja errors, or a hash mismatch |
| move test | a relocation that does not follow its moved target, or a changed byte outside one |
| non-matching build | configure or link errors |

`--skip-build` runs the guards and lint only, and records no pass.

ci.py diffs the branch, with any uncommitted and untracked files, against
its merge base with `origin/main`. When every changed path is in `NO_BUILD`
in `tools/ci.py` (Markdown, `docs/`, `tools/hooks/`,
`tools/agent/`, `ci_status.py`, `redact.py`), it runs the
guards and lint only, and that pass counts. Any other path (`src/`,
`include/`, `config/`, `configure.py`, `tools/scripts/`, `ci.py` itself,
anything new) runs every step, the matching build and SHA-1 check
included. `--full` always runs every step.

A full pass prints `PASS`; run it before every push.
