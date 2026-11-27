# tools/

Downloaded tool binaries go here and are not committed:
`python tools/scripts/fetch_toolchain.py` fetches `msvc7.0/` and `ninja/`.
Tracked helper scripts live in `scripts/`; `ci.py` is the local gate.

- `scripts/pdbmap.py`: maps `shell3D.pdb` functions to retail XBE
  addresses (`config/xbox/symbols.txt`); needs `pip install capstone`. See
  `docs/recon/pdbmap.md`.
