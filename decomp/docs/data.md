# Data units

What the data lane has defined in C, and how each address was found. The
mechanics (`.bss` ranges, `cc.py`, `= {0}`) are in
[build.md](build.md#interfaces-for-matching-work). Progress is counted in
bytes by `python tools/scripts/progress.py`.

## Layout of `.data`

| Range | Size | What |
| --- | ---: | --- |
| `0x116320`-`0x132AB8` | 116 KB | initialised data (raw) |
| `0x132AB8`-about `0x1A82D4` | 470 KB | each object's own `.bss`, in link order |
| about `0x1A8300`-`0xBF271C` | 10.5 MB | communal variables, allocated by the linker |

The PDB comes from a slightly different link than the retail XBE. Its
section contributions (DIA2Dump `c.txt`, section 9) show the same structure:
initialised data, then per-object `.bss` from `g3dmain.obj` to the CRT, then
`* Linker *` contributions, one per communal variable. A PDB `.data` offset
maps to the XBE by `+0x116218` in the per-object part (`pbg`), but the
communal variables were reordered (`pb_global_utils` is `+0x10D560`), so
each one is placed from the XBE's references instead.

## Finding a communal variable

1. Take its size from the PDB contribution at the symbol's offset (`g.txt`
   `Data:` lines name it).
2. Find the functions that use it: the PDB module of the functions near it,
   or the recovered references (`build/xbox/relocs.txt`, `site kind
   target`) from those functions into `.bss`.
3. Its address is a referenced target whose next referenced address is at
   least its size away. A large array collects false targets inside it
   from 32-bit immediates (`0x00989680` is 10,000,000) that happen to fall
   in its range; these are harmless, since references inside a compiled
   unit become the array's symbol plus an addend.
4. Check alignment: the linker aligned communal variables of 16 bytes or
   more to 32 bytes, and cl's `.bss` is 8-byte aligned.

## Units

### Communal variables (`src/common/`)

One unit per variable, `src/common/<name>.c`. Each start is a referenced address, the next referenced address is exactly its end (unless noted), the functions using it fit its name, and its PDB offset plus the address gives a delta in line with its neighbours. The deltas fall slowly from `0x116220` (sTempARAMSimulation) through `0x10D560`, `0x10D3C0`, `0x10D340` and `0x10CEC0` to `0x100440` near the end: the communal variables kept the PDB's order, but some were dropped from retail (`rwbuff`, `tsave` and `nax` have no room where the order puts them). Names the matching lanes placed are anchors.

| Variable | Range | Bytes | Used by |
| --- | --- | ---: | --- |
| `sTempARAMSimulation` | `0x1A8400`-`0xB88400` | 10,354,688 | `IOPWorkerThread` (dcs.c) |
| `players` | `0xBB4F60`-`0xBCD460` | 99,584 | `InitGetName` and the player code; named by the game lane (PDB +0x10CEC0) |
| `sort_objects` | `0xB93960`-`0xBA6960` | 77,824 | `AddSortObject`, `MBDrawSortObjects` (mb_objects.c) |
| `CritterInsts` | `0xBDFD00`-`0xBEAB00` | 44,544 | the PDB delta of AudioRetBuf before it; its end is the next reference |
| `enemies` | `0xBD4D80`-`0xBDA6F4` | 22,900 | ends at `NumEnemies`, which the game lane placed |
| `psys_objects` | `0xB8ED40`-`0xB93940` | 19,456 | `AddPsysObject`, `MBDrawPsysObjects` (mb_objects.c) |
| `dist_objects` | `0xB8A120`-`0xB8ED20` | 19,456 | mb_objects.c; the PDB delta of psys_objects, which follows it |
| `ScratchPadRAM` | `0xBA7F80`-`0xBABF80` | 16,384 | `pbSPFreeAll` (pb_mem.c) |
| `DynGrid` | `0xBDB2A0`-`0xBDF2A0` | 16,384 | dyngrid.c; named by the game lane |
| `Effects` | `0xBAF360`-`0xBB2F60` | 15,360 | `ZeroEffect`, `DeleteEffect`, `ChangeEffect`; the delta of EffectHeaders before it |
| `Milestones` | `0xBD13C0`-`0xBD47C0` | 13,312 | start not referenced (members are); its end is the next reference, at the delta of Transmitters |
| `Transmitters` | `0xBCE840`-`0xBD1040` | 10,240 | delta 0x100440, as `Items` after it |
| `itemtype` | `0xBB3D20`-`0xBB4D20` | 4,096 | `LoadStage`, `SaveStage` (recorder.c) |
| `INVSQRTAB` | `0xBA6EA0`-`0xBA7E48` | 4,008 | `init_sqrtinvtab`, `inv_sqrtf` (mb_math.c); 0x18 to the next reference |
| `player_shop_states` | `0xBACEE0`-`0xBADAE0` | 3,072 | `calculate_player_shopping_parameters` (shop.c) |
| `EffectHeaders` | `0xBAE840`-`0xBAF278` | 2,616 | the effects code; delta 0x10D340, as player_shop_states |
| `Lookouts` | `0xBCDFC0`-`0xBCE830` | 2,160 | its end is the next reference |
| `pb_global_attribute` | `0xB88960`-`0xB88FD8` | 1,656 | `pbInitAttribute`, `pbResetAttribute` (pb_attribute.c) |
| `game_timers` | `0xBAC5C0`-`0xBACA60` | 1,184 | `InitGameTimers` (timing.c) |
| `MB_tex_shift_tex` | `0xB898A0`-`0xB89CA0` | 1,024 | `InitTexMod`, `setTexInfo` |
| `MB_tex_shift_node` | `0xB89CA0`-`0xB8A0A0` | 1,024 | `MBTreeInit`, `MBTreeSetUVScale` (mb_tree.c); ends at `MboxTimers` |
| `AudioArgBuf` | `0xBDF300`-`0xBDF700` | 1,024 | its end is the next reference |
| `AudioRetBuf` | `0xBDF740`-`0xBDFB40` | 1,024 | its end is the next reference |

Smaller communal variables go in runs: between two anchors (names the
matching lanes placed) with the same delta, the PDB's order holds, so each
run of unplaced variables there is one unit, `src/common/<first>.c`
(`bssunit.py --common NAME --at VA --count N`). The linker aligned
communal variables of 16 bytes or more to 32, which the C states with
`__declspec(align(32))`; cc.py caps a `.bss` section's alignment at 8,
since the linker aligns the whole `.data$zz` group to its widest member.
38 runs (7 KB) are units; 16 runs were left where C names an
address inside a variable or the layout didn't compile to the PDB's.

The hash proves each unit's size and that every reference still resolves, not that a boundary is the original one: zero bytes split any way would pass. The evidence above is what places the boundaries.

### Objects' own `.bss` (`src/bss/`)

Drafted by `bssunit.py --module`; each address is the PDB offset plus a delta: one that a name an earlier lane placed fixes, else the usual `0x116218` when no other delta explains more variable starts, else another delta only when it explains at least two more and three quarters of them. Code that reads only a struct's fields makes field addresses look like variable starts under a wrong delta: buffile.c's first draft took `0x116230` and was 0x18 too high (fixed in #37). An audit of the other units under the stricter rule moved none. Objects whose delta is ambiguous, or whose PDB records leave holes inside the object, are left for later (AUDIO, ML_ERROR, INFTREES, MOVIE, MAIN and most small ones). Bytes after the last variable the PDB records get a `lbl_<VA>` placeholder. C++ sources (mb_blit.cpp and the bigape files) get a `.c` data unit, since asm refers to the data by C names.

| Unit | Range | Bytes |
| --- | --- | ---: |
| `src/bss/code/game/anim.c` | `0x13309C`-`0x1330A0` | 4 |
| `src/bss/code/game/anim_play.c` | `0x1330A0`-`0x1334A0` | 1,024 |
| `src/bss/code/game/atree.c` | `0x1334A0`-`0x13352C` | 140 |
| `src/bss/code/game/auxscreen.c` | `0x133C20`-`0x134184` | 1,380 |
| `src/bss/code/game/boss.c` | `0x134184`-`0x13420A` | 134 |
| `src/bss/code/game/controls.c` | `0x1343B0`-`0x134A78` | 1,736 |
| `src/bss/code/game/dcs_ps2.c` | `0x134AB8`-`0x134F5C` | 1,188 |
| `src/bss/code/game/dyngrid.c` | `0x134FAC`-`0x134FE4` | 56 |
| `src/bss/code/game/enemy.c` | `0x135010`-`0x135444` | 1,076 |
| `src/bss/code/game/gamemain.c` | `0x135450`-`0x1354E0` | 144 |
| `src/bss/code/game/gauntworld.c` | `0x1354E0`-`0x135650` | 368 |
| `src/bss/code/game/items.c` | `0x135650`-`0x136234` | 3,044 |
| `src/bss/code/game/lights.c` | `0x136234`-`0x136240` | 12 |
| `src/bss/code/game/newcam.c` | `0x136550`-`0x1368DC` | 908 |
| `src/bss/code/game/options.c` | `0x1368E0`-`0x1369F0` | 272 |
| `src/bss/code/game/psfx.c` | `0x136A98`-`0x136B10` | 120 |
| `src/bss/code/game/recorder.c` | `0x136B18`-`0x136D50` | 568 |
| `src/bss/code/game/select.c` | `0x136D50`-`0x13733C` | 1,516 |
| `src/bss/code/game/shop.c` | `0x137340`-`0x137464` | 292 |
| `src/bss/code/game/sounds.c` | `0x137468`-`0x137B74` | 1,804 |
| `src/bss/code/game/tower.c` | `0x137B7C`-`0x137C1C` | 160 |
| `src/bss/code/game/view.c` | `0x137C20`-`0x1382D0` | 1,712 |
| `src/bss/code/mb/mb_blit.c` | `0x139978`-`0x1418B4` | 32,572 |
| `src/bss/code/mb/mb_font.c` | `0x1418C8`-`0x147FE4` | 26,396 |
| `src/bss/code/mb/mb_poly.c` | `0x148440`-`0x14D75C` | 21,276 |
| `src/bss/code/mb/mb_tree.c` | `0x14D764`-`0x14D780` | 28 |
| `src/bss/code/mb/ml_text.c` | `0x14E5BC`-`0x14E5D8` | 28 |
| `src/bss/code/mb/pb_global.c` | `0x14EA68`-`0x14EAB4` | 76 |
| `src/bss/code/mb/pb_irqhandle.c` | `0x14EAB4`-`0x14EAB6` | 2 |
| `src/bss/code/mb/pb_mem.c` | `0x14EAB8`-`0x14EAC0` | 8 |
| `src/bss/code/mb/pb_utils.c` | `0x1526DC`-`0x1526F4` | 24 |
| `src/bss/code/mb/pb_window.c` | `0x1526F8`-`0x152E24` | 1,836 |
| `src/bss/shell3d/g3d.c` | `0x1592D0`-`0x159644` | 884 |
| `src/bss/code/iop/adstream.c` | `0x1598B0`-`0x159A2C` | 380 |
| `src/bss/code/iop/bank.c` | `0x159A30`-`0x185BF0` | 180,672 |
| `src/code/iop/buffile.c` (code unit) | `0x185BF0`-`0x1A5C34` | 131,140 |
| `src/bss/code/iop/intq.c` | `0x1A5C78`-`0x1A5C94` | 28 |
| `src/bss/code/iop/mempool.c` | `0x1A5C98`-`0x1A7CAC` | 8,212 |

With these, `.data` is 98.4% matched by bytes (11,204,351 of 11,387,900).

## What's left, and why

All of `.bss` is C now: `.data` is 99.3% matched by bytes (11,283,904 of
11,387,900), and what remains is the initialised data that stays asm.

- **`.bss`.** Objects' own `.bss` and communal runs are drafted from the
  PDB where it places them (above). Where its address is ambiguous, an
  object is placed when it is the only fit for the gap between the units
  already around it (camera.c: objects' `.bss` is contiguous in
  link order). The rest is in **unplaced** units (below).
- **Initialised data.** The owner's rule: numeric and pointer tables become
  C, text stays in asm. `dataunit.py` (below) took 28 KB of the 116 KB; the
  rest is text (1,121 variables), objects whose address is ambiguous (25)
  or that the PDB records no variables for (25), and runs under 16 bytes.

## Unplaced `.bss`

What the PDB can't place (MOVIE.OBJ, whose retail statics don't match the
PDB's; INFTREES, MESSAGE and PMOTION, whose PDB layouts don't compile to
the PDB's own offsets; objects of one or two variables with several equal
deltas; `g_InvQuadRoot*`; and the padding between units) is in
`src/bss/unplaced/lbl_<VA>.c` and, among the communal variables,
`src/common/lbl_<VA>.c`: `bssunit.py --gap START END --write` puts a
variable at each address something refers to (a recovered relocation, a
`lbl_` in C, a symbols.txt name), up to the next, as packed bytes where
nothing says the type. Their boundaries are the references', not the
original variables'; the hash checks only that every reference resolves
and the sizes add up. A redraft from the PDB can replace one later
(`unitcfg.py --remove` first).

The units #207 added (the unplaced ones, and the objects and communal
runs it drafted) first built for the Xbox only, behind `#ifdef _MSC_VER`
(the port's `GDL_XBOX_MSVC`), because too many held 32-bit words where the
game has pointers (Switch run 43 crashed in MBInit).
`tools/scripts/ptrcheck.py` lists each variable a data unit defines as an
integer or bytes while the game's C declares it a pointer, and each `lbl_`
the C uses for an address that has a name or lies inside a variable.
`ptrcheck.py --fix` retypes the first kind as the C declares it: pointers
of 4 bytes each with `__declspec(align(4))` (otherwise cl puts a pointer
array of 8 bytes or more on 8, which moves everything after it), the bytes
after them as a `lbl_<VA>` placeholder. A pointer array that runs into the
placeholders after it takes them in, and their symbols.txt names go, since
objfix would name a reference by them (a `#define` alias in C doesn't count
as a use).

With ptrcheck clean, the guard is off every unit but two:
SafeRockItemIdx.c and reads_last_frame.c guard parts of themselves and
still need a look by hand. Struct-typed arrays are the port's job
(gen_game.py widens them for 64-bit); code that keeps an address in an
`int` is the game C's job, not the data unit's.

## Types in drafted units

Units that hold addresses are drafted in C types, so the port's 64-bit
builds get pointers (`tools/scripts/cdecl.py` reads t.txt; both tools
compile each variable's typed form and keep it only when the Xbox layout
and bytes come out the same, else the 32-bit words as before):

- **PDB pointer types**: `struct T *x`, `T *x[N]`, and structs that hold
  pointers, with the struct definitions the PDB records (only when the
  members tile the struct as C lays it out: no unions, bitfields or holes).
  Initialised ones get member-wise initialisers, pointers as
  `(char *)&name + offset` cast to the member's type.
- **Pointer tables**: a variable the PDB doesn't type whose every word is a
  recovered address or 0 becomes `char *x[N] = {...}`.
- **Types from C**: where the PDB has no type, an `extern` in `include/`
  (with its header) or a pointer `extern` in `src/` gives it (`PBGLOBAL
  *pbg`, `struct STRINGINFO GameText`, `struct atreeheader *lbl_00BEB0B4`).
- **Kept names**: a variable keeps the name symbols.txt already gives its
  address; a name a lane placed inside an untyped stretch, or a `lbl_` C
  uses inside a variable, starts a variable of its own.
- **Sizes**: a gap before a variable is a `lbl_<VA>` placeholder of exactly
  its bytes (between communal variables, the linker's alignment padding),
  so a run ends where the next variable starts. A table that is all zeros
  stays asm, since cl would put it in `.bss`. A table a code unit took over
  stays with it.

## Redrafting a unit

When a lane names an address inside a drafted table (a `lbl_` its C uses),
the link fails until the unit is redrafted. `--replace` reads the module's
units first, keeping every definition a lane retyped (with the includes and
types the units carry), removes the units and their splits.txt entries
(`tools/scripts/unitcfg.py`; symbols stay), then drafts them again. It only
redrafts a module that already has units:

```sh
python tools/scripts/dataunit.py --module SOUNDS.OBJ --write --replace
python tools/scripts/datalink.py
python tools/scripts/bssunit.py --module PB_TEXTURE.OBJ --write --replace
```

## Pointer types in data units

For 64-bit (Switch) builds of the port, units in `src/bss`, `src/common`
and `src/data` that hold addresses were retyped by hand from 32-bit words
to pointers and structs. The Xbox bytes and relocations are unchanged.
Neither drafting tool emits these types yet, so **`--replace` today would
undo the hand retypes**: a redrafted unit goes back to `unsigned int`
words and `(unsigned int)&name` initialisers, which do not compile as
pointers on aarch64. Before the next redraft of a retyped module, the
tools need the following. Until then, redraft by hand or re-apply the
types after the tool runs.

### dataunit.py

- **Pointer tables.** When every word of a variable is a recovered address
  or 0, emit `char *x[N] = {sym, sym + 4, 0, ...}`. Use a pointer to the
  PDB element type where the PDB has one. Don't emit `unsigned int` with
  `(unsigned int)&sym` casts.
- **Struct initialisers.** Emit member-wise initialisers, with pointer
  members as `&sym` or `sym`, for:
  - types C defines in `include/` (e.g. `OPTMENU`, `OPTMENU_ENTRY` for the
    option and select menus);
  - types only the PDB records (`_inv_pieces`, `_blit_setup`,
    `enemy_table`).

  The tool includes the defining header, or the type is declared in the
  unit from t.txt. A small type-hint list (variable or module, then type and
  header) can carry the cases the PDB can't settle.
- **Draft size.** Two runs fail the size check and stay asm, so they can't
  be retyped until the draft is the right size:
  - SHOP.OBJ `0x1278A0`-`0x127B88` (from `shop_misctab` to the `"shop.wad"`
    string) compiles to 0x2D0 bytes, 0x18 short of 0x2E8.
  - TUTORIAL.OBJ `0x129EBC`-`0x12BAE8` (from `border_names` to the
    version string) compiles to 0x1C28 bytes, 4 short of 0x1C2C.

  The variables the PDB records stop short of the next text, so the
  tail is padding or a variable the PDB doesn't list. The draft should end
  each run at the next variable's start, padding it with a trailing
  `lbl_<VA>` or a sized last array, instead of using the PDB size.

### bssunit.py

- **PDB pointer types.** Emit `struct T *x` and `T *x[N]` (and plain
  `T *`) where the PDB types the variable as a pointer, not
  `unsigned int x; /* struct T * */`.
- **Types from C.** When the PDB has no type (globals, "type not in the
  PDB"), take it from the C `extern` declarations in `src/` and
  `include/` (e.g. `struct PBGLOBAL *pbg`, `struct s_auddata *AudioData`,
  `struct mbnode *MBNodeHead`, `void *world_data_array[14]`,
  `struct level_data *level_data`). Prefer the most specific type the
  users agree on. The header that defines it goes in the unit.
  That includes struct and typedef arrays, at the users' element count
  (`polyinst PolyInstanceList[0x80]`, `sGFXEnvironment_t sNextEnv`,
  `ROMTEXSHIFT MB_tex_shift_tex[0x40]`): an `unsigned int` array of the
  Xbox size is too small where the struct holds pointers or longs, and
  code that clears it runs into its neighbours. `g_3dhal` is a C++ class,
  so its unit uses the C copy in `shell3d/g3d_c.h`, which g3d.h checks
  is the same size.
- **Structs that hold pointers.** Emit a file static whose PDB type is a
  struct with pointer members as that struct, with its header (e.g.
  `struct atree atree` in view.c, the WAD, FontMessage and DcsResp
  statics, select blits, effect headers), not as `unsigned int x[N]`.
- **`--common`** does the same for communal variables in `src/common/`.
- **Units still to draft**, which hold pointers and have no unit, so
  they are still 32-bit words in asm:
  - OPTIONS.OBJ `options_stack` and the sliders;
  - pb_texture `lbl_00150F3C`;
  - the communal runs: atree `lbl_00BAC3C0` and `lbl_00BAC420`,
    `shop_itemtab` and the shop blits, `panel_blits`, the six
    `atreeheader*` from `0xBEB0B4`, and `GameText`.

## Initialised data (`src/data/`)

`python tools/scripts/dataunit.py --module NAME.OBJ --write` writes an
object's initialised `.data` as C, then `python tools/scripts/datalink.py`
points tables at the names other units define. The owner's rule: numeric
and pointer tables become C, text stays in asm.

- Variables come from the PDB (s.txt statics, g.txt globals) inside the
  object's contribution. A variable whose bytes hold a NUL-terminated run of
  4+ printable characters (unless the PDB types it as numbers), or a
  pointer to a name C can't spell, ends a run and stays in asm. Each run of
  16 bytes or more becomes a unit: `src/data/<source path>`, then
  `<stem>.2.c` and so on.
- Values come from the XBE: numbers in their PDB types (floats as literals
  that read back to the same bits), structs as words, and pointers as
  `(unsigned int)&name + addend` from the recovered relocations. A word in a
  variable the PDB types as numbers is a number, even where recovery took
  it for a pointer.
- An address that C code (`lbl_XXXXXXXX` in `src/`) or another table points
  at inside a variable splits the variable there, since C has no
  name-plus-offset; a variable that starts at such an address takes the
  `lbl_` name the code uses.
- The address is the PDB offset plus `0x1162A8` (34 of 40 objects), or
  another delta within 0x40 of it only when it explains at least two more
  variable starts, or names in symbols.txt fix it. Because the values are
  read at the chosen address, the hash can't catch a wrong delta: only the
  names would sit in the wrong place.
- Each run is compiled and its `.data` bytes and relocations are compared
  with the XBE before it is written; the build's hash then checks every
  byte.

## Recipes: `src/data` from the player's XBE

A copy of the repo without the transcribed `src/data/*.c` (a public one
leaves them out) rebuilds each unit from a recipe and the player's
`default.xbe`. `config/xbox/data_recipes/<path under src/data>.in` is the
unit's C text with every value the game supplies cut out; types, names,
struct shapes, array sizes, alignment, includes, comments and pointers
(symbol expressions such as `lbl_0011FBD0`, `&Options.fly`, `(char *)&x + 4`)
stay as written. Each value is a placeholder `${KIND@0xVA:FORMAT}`:

| Kind | Bytes at VA | Format |
| --- | --- | --- |
| `u8` `u16` `u32` `u64`, `i8` ... `i64` | an unsigned or signed integer | `d` decimal; `x` or `X` hex with `0x` and that digit case, `x8` zero-padded to 8 digits; `c` a character literal; `+u` (or any suffix) appended |
| `f32` `f64` | a float or double | `g`: the shortest `%g` that reads back to the same bits, `.0` added when it has no point (dataunit.py's rule); `+f` suffix; `d` for an integer literal in a float field |
| `str<N>` | N bytes of a char array | a C string literal (`\"`, `\\`, `\n`, `\t`, `\r`, `\0`, else octal) |
| `cstr` | NUL-terminated text, in a comment | the text as it is |

Lines starting `#@ ` head the recipe and are not part of the C: the unit's
`.data` range (from splits.txt) and each variable it defines, with its
address and Xbox size, in `.data` order (`#@ var NAME 0xVA 0xSIZE [static]`).
A recipe line, then the unit it makes:

```c
#@ var objstartpos 0x0012BB80 0xC
float objstartpos[0x3] = {${f32@0x0012BB80:g+f}, ${f32@0x0012BB84:g+f}, ${f32@0x0012BB88:g+f}};
    {${str7@0x0012BB8C}, ObjectMenu},
    {lbl_0011FBD0, ${u32@0x0011FEDC:d}, {${u32@0x0011FEE0:d}}, set_wave, ${u32@0x0011FF04:d}}, /* '${cstr@0x0011FBD0}' */
```

`python tools/scripts/datagen.py --gen OUT` writes `OUT/src/data/...` from
the recipes and the XBE alone (no PDB dumps, relocations or compiler);
`--check` compares each with the committed unit, and all 134 regenerate byte
for byte. The format of each literal (hex or decimal, digit case, padding,
sign, suffix) is the one thing a recipe keeps about a value, so the text
comes back exactly; a negative decimal is an `i` kind, any other an `u`.

`--bootstrap` wrote the recipes from the committed units, so the hand
retypes are kept. It needs cl.exe: it compiles the unit as committed (its
`.data` must equal the XBE's at the split, relocations aside), then again
with every value swapped for one of two markers (`-1` and `0x5A5A5A5A`,
`-1.0e30` and `3.3e-29`, `"AAA"` and `"BBB"`), a different mix each time,
so the bytes that change across the compiles name the value that owns them:
about log2(values) + 2 compiles a unit. The markers are never zero, so no
variable turns into `.bss`. The field's width and kind come from the bytes a
marker made (all `FF` is an integer of that width, `-1.0f` a float). A
comment's quoted text becomes `cstr` when it equals the text at an address
the same line names (a symbol, or a value's own address, as for a word
that holds text).
Nothing is written unless the generator turns the recipe back into the
committed text. Values are a number, character or string in an initialiser,
with a unary minus; an addend after `+` or `-`, a subscript and anything
outside an initialiser (array sizes, `align(4)`) stay.

### In the build

For each src/data unit splits.txt names that has no file here, configure
adds a `datagen` step (`datagen.py --gen $builddir/gen`, from the XBE and the
recipes alone, so it runs before the split and needs no relocations) and
compiles the unit from `$builddir/gen/src/data`. A committed unit always
wins, and nothing is written into `src/`. A missing unit with no recipe stops
configure. A copy without src/data, or without both src/data and src/rdata
(the DIA dumps then come from `--dia`), builds to the matching SHA-1, and
its non-matching build links.

### The guard

`python tools/ci.py` runs `datagen.py --audit`, and `--check` when an XBE is
found here or in the main checkout. The audit fails when:

- a header line or a placeholder doesn't parse, or a value placeholder lies
  outside the unit's `.data`;
- an initialiser holds a number, character or string literal outside a
  placeholder (an addend after a symbol, a subscript and anything outside an
  initialiser are layout, not values);
- with an XBE: a comment quotes 3 or more characters that are NUL-terminated
  text in the XBE; a number in a comment is a word of the unit's `.data`
  (numbers up to the unit's size, which covers offsets and sizes, and
  addresses are allowed); or 4 numbers in a row anywhere in the file are 4
  consecutive `.data` words (runs of numbers up to 0x10 only are counts and
  sizes).

`datagen.py --audit FILE...` audits other files the same way: recipes if
they end `.c.in`, else as C meant for export (the port's run-time table
sources), where every literal in an initialiser counts.

### New and retyped units

A unit and its recipe go together. After adding or retyping a src/data
unit, run `python tools/scripts/datagen.py --bootstrap UNIT` (it rewrites
only that recipe, and only if the recipe regenerates the unit), or edit the
recipe by hand to match; `datagen.py --check` must then say every unit
regenerates byte for byte, and ci.py checks both. A unit whose range moves
in splits.txt has new addresses, so bootstrap it again too.

### Filling the tables at run time (gdl-port, planned)

Releases of the port carry no game data, so the same recipes also drive a
fill at start-up: the port compiles each recipe with its placeholders as
zeros (`""` for strings, comments' text dropped), so pointers stay what C
makes of the symbol expressions and the tables have the host's types and
layout, and generates a table of `{Xbox VA, kind, variable}` rows from the
placeholders and the `#@ var` lines. At start-up, after the XBE's SHA-1
check, each row reads its value from the XBE and stores it at the host
address: the variable's start plus the Xbox offset inside it, mapped through
the element type's Xbox-to-host layout where the type holds pointers
(gdl-port's `GdlLayout`, which `datafill.c` already uses for struct stubs),
else unchanged.

## Constants in `.rdata` (`src/rdata/`)

### Layout of `.rdata`

| Range | Bytes | What | State |
| --- | ---: | --- | --- |
| `0x114140`-`0x1142D8` | 408 | kernel import thunks (100 and a terminator) | asm: the loader fills it, the XBE header points to it |
| `0x1142D8`-`0x115104` | 3,628 | the game objects' `.rdata`, in link order from g3dmain.obj to wmvplayer.obj | C, except 52 bytes |
| `0x115104`-`0x1162A4` | 4,512 | the libraries' `.rdata` (XAPI, D3D, DirectSound, WMV, CRT) | asm |
| `0x1162A4`-`0x11631C` | 120 | `.rdata$x`: /GX exception tables | owned by /GX code units as they land (main's 36 bytes so far) |

The game part holds 2,412 bytes of float and double literals (cl's
`__real@<hex>` COMDATs, kept once each in the first object that used one),
about 1,000 bytes of const tables and header constants (g3dmain's four D3D
tables, a `kPI` in every shell3D object, `stvals`, `sOldWeight`,
`light_default_dir`, `TimerColor`, ...), 12 bytes of pointers (fakelib's
`ModeStr`, pb_objregs' `VertBufferLoc`), 152 bytes of alignment padding,
and what stays asm: three file names (`objects.ps2`, `textures.ps2`) and one
vftable (0x115060, a single entry at 0xAC3B0 that `.data` 0x130894 points
to).

The library part is 3,014 bytes of text (CRT messages, device paths,
UTF-16 names), 1,148 bytes with pointers (vftables, SEH scope tables,
`UNICODE_STRING`s), 184 bytes of literals and 166 of other numbers. It stays
asm with the library code.

### Drafting

`python tools/scripts/rdataunit.py --lo 0x1142D8 --hi 0x115104 [--write]`
drafted the 68 units (`--list` prints the items, `--selftest` checks the
layout rules). The PDB's `.rdata` (section 8) is laid out as the retail
one, offset by a delta that drifts from `0x113FCC` (ACTION.OBJ) to
`0x113E90` (BANK.OBJ); each object's delta is that of its literals, whose
retail addresses pdbmap.py found by value. g3dmain.obj and the shell3D
objects after pb_window differ from the PDB (retail kept four D3D tables
and little more than one `kPI` per object), so they are placed by hand
(`PLACED` in the tool, with the evidence).

- Items start at a symbols.txt name, a recovered reference target, or a
  PDB variable; a literal or a PDB-typed variable is never split (a
  reference to its second element is the variable plus an addend).
- Literals are `const float _real_<hex>` (or double); code units reach them
  through objfix.py, so no code unit defines a copy. Variables take their
  PDB types (floats, ints, pointers); untyped words are `unsigned int`.
- A referenced item without a name gets `_lbl_<VA>` in symbols_manual.txt,
  so asm refers to it, not to the literal below it plus an addend. Words
  recovery took for pointers but which are numbers (g3dmain's push-buffer
  method words such as `0x40260`, the low half of two doubles) get a
  `= none` line in `config/xbox/relocs.txt`. A pointer word is kept only
  when it lands on a name, the PDB types the variable as a pointer, or it
  points into initialised `.data`.
- cl puts a plain `.rdata` object of 64 bytes or more on an 8-byte
  boundary, and the unit's start may be off one. A unit is first drafted
  plainly (a double off an 8-byte boundary as two words, padding before a
  double as an explicit zero word), then, if that doesn't lay out, as one
  `__declspec(selectany)` COMDAT per item, written in reverse (cl emits
  COMDATs last-first). No unit needed the second form.
- Each unit is compiled and its `.rdata` linked from its start as the
  linker would and compared with the XBE, bytes and relocation offsets;
  the build's hash then checks every byte.

### Generated from the XBE

A copy of the repo without the transcribed units (a public one leaves out
`src/rdata/*.c`) builds them from the player's own XBE. For each
`src/rdata` unit `splits.txt` names that has no file in the checkout,
`configure.py` adds a build step after the split: `rdataunit.py --gen`
drafts the range `0x1142D8`-`0x115104` from the XBE, the recovered
relocations the split writes (`build/xbox/relocs.txt`), `symbols.txt` and
the PDB dumps, checks every draft with cl as above, and writes the missing
units to `build/xbox/gen/src/rdata/` (`build/xbox-nonmatching/gen/` for
the non-matching build), where the build compiles them. It fails unless
each missing unit drafts, passes the check and covers the range
`splits.txt` gives it; the build's hash checks the rest. The drafts are
the committed units byte for byte (68 of 68), and the matching build's
SHA-1 is the same either way.

- A committed unit always wins: it is never written over, and the step is
  left out when every unit is there. In this repo nothing is generated.
- The output stays under `build/`, which `.gitignore` covers, since it
  comes from the game; nothing is written into `src/`. The step reruns
  only when its inputs change, and writes a file only when its text does.
- Its inputs besides the XBE are the DIA2Dump dumps of `shell3D.pdb`
  that `rdataunit.py` reads (`c.txt`, `p.txt`, `s.txt`, `f.txt`).
  `configure.py` takes them from `--dia DIR`, else `analysis/pdb/dia` in
  this checkout or the main one. Whatever that folder lacks of those four
  and `l.txt` and `dbg.txt` (which `pdbmap.py`, and the port's
  `switch_stubs.py` through it, read) it writes there, in
  `analysis/pdb/dia` (ignored) by default, with
  `tools/dia2dump/dia2dump.exe` from the `shell3D.pdb` next to the XBE
  (`--pdb`, `--dia2dump` or `GDL_DIA2DUMP` to point elsewhere). It does so
  on every configure that finds the PDB, whether or not a unit is missing.
  dia2dump runs on Windows only; elsewhere, make the dumps on Windows once
  and pass `--dia`.
- The check needs cl.exe (the build's `--compiler` or `GDL_CL`), which the
  build needs anyway.
- With `--no-relocs` there are no recovered relocations to draft from, so
  the missing units stay asm (their original bytes).
- Rerun `configure.py` after adding or removing files in `src/rdata`; it
  decides which units to generate.
