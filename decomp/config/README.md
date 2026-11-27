# config/

Per-version configuration (splits, symbols) for the Xbox and GameCube builds.
It holds names and addresses only, never bytes from the game.

- `xbox/symbols.txt`: PDB function names at their retail XBE addresses,
  from `tools/scripts/pdbmap.py`.
- `xbox/unmatched.txt`: PDB functions with no retail address.
