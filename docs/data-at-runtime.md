# Data tables at run time

The original game's code comes with tables of numbers. Releases and the public source don't hold
their values. With `GDL_DATA_AT_RUNTIME` the tables are compiled with zeros, and the game fills
them from the player's `default.xbe` each time it starts.

- [Building without the units](#building-without-the-units)
- [GDL_DATA_AT_RUNTIME](#gdl_data_at_runtime): how it works
- [Checks](#checks)
- [The public tree](#the-public-tree)

## Building without the units

The decomp's tables are 134 units in `src/data` and 68 in `src/rdata`. `tools/scripts/gen_game.py`
copies the decomp into `build/<dir>/gen` and makes any that are missing:

- **`src/data`** from the decomp's recipes (`decomp/docs/data.md`, "Recipes") and the XBE. With
  run-time data, no XBE is needed to build.
- **`src/rdata`** from the decomp's own build, or with its `rdataunit.py`. That needs Windows, the
  XBE, the DIA2Dump dumps of `shell3D.pdb` (`GDL_DIA_DIR`) and `relocs.txt` (`GDL_RELOCS`).

The XBE is `--xbe`, `GDL_XBE`, or the usual places in this checkout and the decomp's. It must be the
US release. If something can't be made, the generator stops and says what to set.

## GDL_DATA_AT_RUNTIME

```
cmake -S . -B build/pc64r -A x64 -DGDL_GAME_C=ON -DGDL_DATA_AT_RUNTIME=ON
```

`tools/scripts/datarun.py` rewrites every table:

- Each value becomes `GDL_XBE_VALUE` (0), and each string `""`. Comments go, since they quote the
  game's text.
- Pointers, types and sizes stay, so the tables have the right layout on every platform.
- Each unit gets a function that fills it, with one line a value:

```c
put(0x0012325C, GDL_K_UINT, 0x4, (void *)&opt_ctlblit[0x0].x, sizeof(opt_ctlblit[0x0].x));
```

Each line has the Xbox address, the kind of value, its size on the Xbox, and where it goes. The
compiler works out where that is, so no table of offsets is needed.

**When building,** `datarun.py` checks that every value lands at its own address, in a slot of the
right size and kind. A recipe that doesn't fit stops the build.

**When the game starts,** `src/game/datarun.c` runs the functions right after checking the XBE. If a
value doesn't fit, the game says why and stops with exit code 71. It is a few thousand small copies,
so nothing is cached.

`datarun_table.c` (beside `datafill_table.c` in `switch-stubs/`) lists the
fill functions and says which mode the units were made in.

## Checks

- **`GDL_DATA_VERIFY=1`,** on a build with the values compiled in, compares every one with what the
  fill would store. It must print `0 differ`. CI runs it on every pass.
- **CI's `datarun` step** makes the tables and checks that no value or game text is left in them.
- **`tools/scripts/datascan.py`** looks in a finished program for pieces of the original tables. A
  release must have none:

  ```sh
  python tools/scripts/datascan.py --gen <build>/gen --xbe <xbe> --want none <gdl.exe> <gdl.nro>
  ```

- **The state hash** ([statehash.md](statehash.md)) is the same with both kinds of build.

CI doesn't build the run-time mode itself, so build it before a release.

## The public tree

The public decomp has no `src/data` or `src/rdata`. `src/data` comes from the recipes. `src/rdata`
has none, so the public tree carries those units already converted, in `datarun/`: every value is
`GDL_XBE_VALUE`, and every line of the fill an Xbox address.

- `tools/publish/export.py` writes them on every export, and fails if it finds a value or game text.
- `gen_game.py` takes a unit from `datarun/` when the decomp lacks it.
- CMake turns `GDL_DATA_AT_RUNTIME` on by default there, so the build needs no extra option.
