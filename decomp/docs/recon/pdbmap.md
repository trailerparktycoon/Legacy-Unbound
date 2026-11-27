# PDB-to-XBE function map

`tools/scripts/pdbmap.py` places the functions named in `shell3D.pdb` at
their addresses in the retail `default.xbe`. The PDB comes from a link
about two hours after the retail one (see [pdb.md](pdb.md)), so its own
addresses do not apply. Output, all names and addresses with no game bytes:

- `config/xbox/symbols.txt`: one line per mapped function, with its XBE
  size, scope and confidence.
- `config/xbox/unmatched.txt`: every PDB code function with no XBE address,
  in PDB order, with its PDB size and object.

## Running it

```sh
pip install capstone
python tools/scripts/pdbmap.py --xbe ~/repos/gdl-decomp/orig/xbox/default.xbe \
    --dia analysis/pdb/dia
```

`--dia` is a folder of DIA2Dump text dumps (`-s`, `-l`, `-dbg`, `-p` as
`s.txt`, `l.txt`, `dbg.txt`, `p.txt`). On Windows, add
`--pdb orig/xbox/shell3D.pdb` and the tool writes any that are missing
with `tools/dia2dump/dia2dump.exe`. The coverage report goes to
`build/pdbmap/coverage.md`. A run takes about 7 seconds.

`--control` gives every function another function's line and FPO records
before matching, which measures how much would map by chance.

## Method

The PDB has no code bytes, so a PDB function can only be checked against
XBE code through what the PDB records about it:

- **Size.** A candidate is an XBE function start (a call target, a code
  pointer from a data section, or a 16-byte boundary after padding or a
  return; in the packed library sections, any address after a `ret` or
  `jmp`) whose next boundary leaves exactly the PDB length.
- **Line records.** Every line start must fall on an instruction boundary
  when the XBE bytes are decoded. This is the strongest check: game
  functions have on average 16 line records.
- **FPO frame.** The prolog must allocate the recorded locals (`sub esp`,
  `push ecx` for 4 bytes, `__chkstk` for large frames, plus 12 bytes for an
  SEH frame) and push no more than the recorded saved registers. The
  compiler shrink-wraps pushes into the body, so the count is an upper
  bound; EBP is often a general register, so the frame flag is not used.

Passes, per section (sections pair by name):

1. **Anchors.** All exact fits, then the heaviest chain that keeps PDB order
   and XBE order without overlap (weighted LIS, weight from size, lines and
   frame). A fit with no neighbour at the same relative place and under 8
   bits of evidence (about 1.5 bits per line start, 5 for a frame size) is
   dropped.
2. **Neighbours.** An unmatched PDB neighbour of a mapped function is tried
   where the PDB layout predicts it and right after the previous function.
3. **Holes.** In XBE ranges still open, unmatched functions from the
   surrounding objects are tried in any order, needing 8 bits of evidence
   and a unique fit. A changed function is paired only when it is the one
   PDB function between two mapped neighbours and the hole is one function
   of close size whose prolog fits the frame. Looser pairing by size and
   frame placed as many functions in the control as in the real run, so it
   is not used.

Confidence is **high** for a fit inside a run of neighbours at the same
relative place (with line or frame evidence, or at least 16 bytes), or a
lone fit with 16 or more bits; **medium** for the rest.

## Results

| Section | XBE bytes | high | medium | mapped | PDB functions mapped |
| --- | ---: | ---: | ---: | ---: | ---: |
| `.text` | 719356 | 95.6% | 0.6% | **96.2%** | 2535 of 4784 |
| `D3D` | 52360 | 85.5% | 1.0% | **86.5%** | 222 of 688 |
| `D3DX` | 8632 | 9.6% | 0.0% | **9.6%** | 3 of 548 |
| `XGRPH` | 3988 | 43.5% | 9.6% | **53.1%** | 15 of 46 |
| `DSOUND` | 33324 | 84.8% | 1.4% | **86.2%** | 306 of 856 |
| `WMVDEC` | 206884 | 51.1% | 0.0% | **51.1%** | 281 of 387 |
| `XPP` | 23364 | 98.2% | 1.0% | **99.2%** | 188 of 224 |
| all code | 1047908 | 85.1% | 0.6% | **85.7%** | 3550 of 7533 |

Percentages are of the XBE section's bytes covered by mapped functions,
not counting the padding between them.

- **`.text`: 96.2% of bytes mapped**, 95.6% at high confidence. What is left
  is 11.6 KB of code in 67 holes plus padding. Only 1.9 KB of that is in the
  game objects; the rest is C runtime (`_flsbuf`, `_ftell_lk`, `tolower`
  and similar), which the PDB's library code does not match.
- Game objects: 2,209 of 4,026 functions mapped, 85.8% of their PDB bytes.
  The 1,817 unmatched game functions (about 107 KB in the PDB) have no room
  in the XBE: the retail `/OPT:REF,ICF` link dropped them as unreferenced
  or folded them into an identical function. Examples are debug draw code
  (`DrawPlane`) and unused loaders.
- WMVDEC ends in 86 KB of data tables, so its code is close to fully
  mapped. D3DX kept only a few functions in the retail link; most of its
  section is code the PDB's D3DX objects do not match.
- Kernel import thunks (6-byte `jmp [slot]` stubs) carry no line or frame
  records and are not placed; they can be named from the XBE's kernel thunk
  table instead.
- By pass: 3,424 anchors and 126 neighbours (mostly tiny stubs). The hole
  pass places nothing in the current run; it stays as a safety net for
  COMDATs out of order.

### Checks

- **Scrambled control** (`--control`): with line and frame records shuffled
  among functions, 52 functions (7.7 KB, 0.7% of code bytes) land where the
  real run does not put them. The control leaves most of the XBE open, so
  this is an upper bound for the real run.
- **Call graph**: of 3,322 call targets in the XBE, 2 land inside a mapped
  function when called from outside it (both are linear-sweep decode noise
  in code that is not a call). The scrambled control gives 41. Calls from
  inside a function to its own body are SEH `__finally` blocks and are
  skipped.
- **Against the recon alignment** (exact sizes only, in
  `analysis/pdb/xbe/`): where the two disagree in game code, the mapper's
  choice is the consistent one, for example `DecHorz` follows
  `_init_targets` because `_chg_target_state` was dropped from the retail
  link.

## Next

- Name the C runtime and XDK code the PDB doesn't cover by signature
  against the same XDK 4242 libraries.
- Name kernel imports from the XBE thunk table.
- Map data symbols the same way, anchored by string literals, whose
  decorated names (`??_C@_...`) encode their contents.
