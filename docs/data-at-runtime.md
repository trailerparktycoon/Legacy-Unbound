# Data tables at run time

The decomp's transcribed data tables (`decomp/src/data`, 134 units of
`.data`, and `decomp/src/rdata`, 68 units of `.rdata` constants) hold the
game's own values. A public copy of the decomp leaves them out, and release
builds of `gdl.exe` (pc64) and `gdl.nro` ship with none of them: with
`GDL_DATA_AT_RUNTIME` the tables are compiled with zeros where the values
were, and the game fills them from the player's `default.xbe` at start-up.

The public tree builds this way with nothing from the player at build
time: src/data from the decomp's recipes, src/rdata from `datarun/`,
which tools/publish/export.py writes there (below, "The public tree").

## Building without the units

`tools/scripts/gen_game.py` copies the decomp into `build/<dir>/gen` and
adds every src/data or src/rdata unit `splits.txt` names that the decomp
lacks (`src/game/CMakeLists.txt` compiles them from there either way):

- src/data from the decomp's recipes (`config/xbox/data_recipes`,
  `decomp/docs/data.md`, "Recipes") and the XBE, through the decomp's
  `datagen.py`. In runtime mode no XBE is needed at build time.
- src/rdata from the decomp's own `build/xbox/gen/src/rdata` when its
  configure made them, else `rdataunit.py --gen` into `build/<dir>/gen-rdata`
  (the XBE, the DIA2Dump dumps of `shell3D.pdb` from `GDL_DIA_DIR` or
  `analysis/pdb/dia`, `relocs.txt` from `GDL_RELOCS` or the decomp's
  `build/xbox`, and the decomp's cl; Windows only, as the decomp's own
  build). That runs again only when splits.txt, symbols.txt or
  rdataunit.py change.

The XBE is `--xbe`, else `GDL_XBE`, the decomp's `orig/xbox`, the port's
`assets/disc` (here or in the main checkout), or a `gdl-decomp` checkout
beside the port's. Its SHA-1 has to be the decomp's `default.sha1`. A
missing unit with nothing to make it from stops the generator with a
message saying what to set.

## GDL_DATA_AT_RUNTIME

```
cmake -S . -B build/pc64r -A x64 -DGDL_GAME_C=ON -DGDL_DATA_AT_RUNTIME=ON
```

(the Switch build takes the same `-DGDL_DATA_AT_RUNTIME=ON`). Every data
unit is rewritten by `tools/scripts/datarun.py`:

- src/data from its recipe: each `${KIND@0xVA:FORMAT}` placeholder becomes
  `GDL_XBE_VALUE` (0), or `""` for a string, and the comments go, since
  they quote game text.
- src/rdata from its C text (no recipes for rdata): every number an
  initialiser holds becomes `GDL_XBE_VALUE`, at the variable's address
  (symbols.txt, or its `lbl_<VA>` name) plus the value's Xbox offset, and
  the variables that held one lose their `const` so the fill can write
  them. The pointer tables (`ModeStr`, `VertBufferLoc`) hold no values and
  stay as they are. When gen_game.py has the XBE at build time, every
  literal is checked against the XBE's bytes at that address first.

Pointers stay the C symbol expressions they are, so the host linker
resolves them; types, struct shapes and array sizes stay, so the tables
have the host's layout. Each unit gets a fill function after its text, a
line per value:

```c
put(0x0012325C, GDL_K_UINT, 0x4, (void *)&opt_ctlblit[0x0].x, sizeof(opt_ctlblit[0x0].x));
```

the Xbox address, the kind (unsigned, signed, float, string), the Xbox
width, and the host slot: the C designator of the value's place in the
initialiser, so the host compiler lays it out (8-byte pointers, the
Switch's 64-bit `long`), with `sizeof` that slot. That replaces the
planned Xbox-to-host `GdlLayout` mapping: no offset is translated, and the
anonymous structs, file statics and locally defined types of the units need
no layout tables (the function sits in the unit, where its statics are
visible).

The Xbox side is checked when the unit is generated: datarun.py walks each
initialiser over the declared types (the unit's own and those of the
headers it includes) in the Xbox layout (4-byte pointers and longs, MSVC
alignment), with brace elision as C has it, and every recipe placeholder
has to land at its own address in a slot as wide as its kind, floats in
float slots. A recipe that doesn't walk, a placeholder left over or one in
an expression stops the build.

`src/game/datarun.c` runs the fill functions from `gdl_game_data_fill()`
(`src/game/datafill.c`), right after the XBE's SHA-1 check and before the
button and platform word swaps change the XBE's bytes in memory, so the
tables get exactly what a normal build compiles in. Each value is read with
`gdl_xbe_at` and stored: an integer widened by its kind's sign to the slot
(a 32-bit Xbox number in an 8-byte pointer slot, as C converts the
constant), a float as it is, a string's bytes with the rest of the array
zero. A value outside the XBE's file bytes or wider than its slot fails the
fill: the game prints why and stops with exit 71, the missing-XBE path. The
same entry point serves pc64's `gdl.exe` and the Switch's `gdl.nro`
(`src/game/entry.c`). The fill is a few thousand small copies, so there is
no cache.

`datarun_table.c` (beside `datafill_table.c` in `switch-stubs/`) lists the
fill functions and says which mode the units were made in.

## Checks

- `GDL_DATA_VERIFY=1` on a normal game build (values compiled in, the same
  fill functions appended to the units): every row is compared with what
  the compiler made of the literal, and the run prints
  `gdl: data: verify: N values in M units, 0 differ from the build, 0 don't
  fit` and exits 0 (1 on any difference). ci.py's pc64 step runs it, so
  every CI pass checks every row of the run-time fill against the real
  compiler.
- ci.py's `datarun` step: datarun.py's self-test, then
  `gen_game.py --data-at-runtime` into a temporary folder and
  `decomp/tools/scripts/datagen.py --audit` (with the XBE when there is one)
  over every generated unit, `gdl_datarun.h` and `datarun_table.c`: no
  value literals, no quoted game text, no runs of `.data` words.
- `python tools/scripts/datascan.py --gen <build>/gen --xbe <xbe> --want
  none <gdl.exe> <gdl.nro>` samples 20 16-byte runs of the XBE from inside
  the transcribed tables (only bytes the fill functions name, so values and
  no pointers or padding; runs that are all zero or repeat a short pattern
  are skipped) and searches each binary for them. A runtime build must have
  no hits; `--want all` on a normal build is the check that the scan finds
  what it looks for. It prints addresses only.
- A runtime-mode build plays the same game as a normal one: the lockstep
  state hash (docs/statehash.md) over the whole pad script matches.

ci.py doesn't build the runtime mode itself: a second pc64 game build would
take as long as the first, and `GDL_DATA_VERIFY` already checks every row
the runtime build would use. Build it as above before a release.

## The public tree

The public repository's decomp has neither src/data nor src/rdata. src/data
comes from the decomp's recipes as above, which need no XBE in runtime
mode. src/rdata has no recipes, and generating it (rdataunit.py) needs the
DIA2Dump dumps of `shell3D.pdb`, so the public tree carries the rdata
units already converted instead: `datarun/src/rdata/...`, exactly what
`gen_game.py --data-at-runtime` makes from the committed units, every
value a `GDL_XBE_VALUE` and every fill row an Xbox address. They hold the
same as the tables compiled into a release `gdl.exe`, no more.

- `tools/publish/export.py` writes them on every export (`datarun_dir` in
  `publish.jsonc`, while `rdata_tables` is excluded): it runs the
  exported tree's own `gen_game.py --data-at-runtime` over the exported
  decomp plus the committed rdata units, keeps the units the public
  splits.txt names, and fails unless `datagen.py --audit` (with the XBE
  when the machine has one) finds no value, game text or `.data` words in
  them.
- `gen_game.py` takes a unit from `datarun/` when the decomp lacks it and
  the build is a runtime one, as it is; a normal build refuses with the
  flag to set.
- CMake defaults `GDL_DATA_AT_RUNTIME` to on when `datarun/src/rdata`
  exists and `decomp/src/rdata` doesn't, so the public tree's documented
  build commands need no extra flag.
