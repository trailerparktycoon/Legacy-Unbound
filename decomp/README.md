# gdl-decomp

Decompilation of **Gauntlet Dark Legacy** (Midway, 2001) to C source:
functions match the original byte for byte where they can, and the rest
behave the same. The Xbox release, with its `shell3D.pdb`, is the
primary reference; GameCube is secondary.
The native port lives in **gdl-port**, which pins this repo as a submodule.

No game code, executables, debug symbols or assets are in this repository.
You supply your own legally obtained copy; see [orig/README.md](orig/README.md).

## Layout

| Path | Contents | Tracked |
|---|---|---|
| `orig/{xbox,gc,ps2}/` | Your dumps (`default.xbe`, `shell3D.pdb`, `main.dol`, disc images) | READMEs only |
| `analysis/pdb/` | Output generated from the PDB | no |
| `config/` | Per-version splits and symbol configuration | yes |
| `src/`, `include/` | Decompiled code (original work only) | yes |
| `tools/` | Downloaded tool binaries | `tools/scripts/` only |
| `docs/` | Research notes: version comparison, PDB checklist, resources | yes |
| `build/` | Build output | no |

## Building

The Xbox build rebuilds your `default.xbe` byte for byte and checks its SHA-1;
see [docs/build.md](docs/build.md).

```sh
python tools/scripts/fetch_toolchain.py
python configure.py
tools/ninja/ninja.exe
python tools/ci.py
```

