# Debug symbols and crash reports

Releases ship without debug symbols. A player's crash report still gives each address as an offset, so
with the release's own symbols, kept private, the offsets turn back into functions and lines.

- [What the game writes](#what-the-game-writes)
- [Keeping the symbols](#keeping-them-toolsreleasepy)
- [Reading a report](#reading-a-report-toolssymbolizepy)

## What the game writes

| Report | Where | Addresses as | Version line |
| --- | --- | --- | --- |
| `crash-<UTC time>.txt`, PC (src/game/win_crash.c) | the settings folder, with `last-run.log` | `gdl.exe+0x1b38` (and `ntdll.dll+0x...` for other modules) | `gdl: crash: version 1.2.0` |
| `crash-<UTC time>.txt`, Linux (src/game/linux_crash.c) | the settings folder, with `last-run.log` | `gdl+0x1234`, `libc.so.6+0x...` | `gdl: crash: version 1.2.0` |
| `crash-<UTC time>.txt`, Mac (src/game/mac_crash.c) | the settings folder, with `last-run.log` | `gdl+0x5678` from the Mach-O header, `libsystem_c.dylib+0x...` | `gdl: crash: version 1.2.0` |
| `crash-<UTC time>.txt`, Switch (src/platform/switch/nx_crash.c) | `sdmc:/switch/gdl/` | `(+0x1234)` from the NRO's base, and the NRO's `build id` | `version 1.2.0` |
| `fatal.txt`, any (src/game/fatal_log.c) | with the crash reports | `#0 <address> (+0x1234)` from the game's module | `version 1.2.0` |

The settings folder is `%APPDATA%\gdl-port\gdl\`, `~/.local/share/gdl-port/gdl/` or
`~/Library/Application Support/gdl-port/gdl/`. Only the newest 5 reports are kept, and Report a problem
sends them ([report.md](report.md)).

## Keeping them: tools/release.py

Every `release.py` run keeps the release's symbols in `build/symbols/<version>/` (`--symbols-dir` for
another folder, `--no-symbols` to skip). They never go in the staging folder. Each is checked against
the program that ships:

| Platform | Kept | Checked against the shipped binary by |
| --- | --- | --- |
| PC | `pc/gdl.pdb`, `pc/gdl-launcher.pdb` and the two images | the PDB GUID and age in each image's CodeView record, found in the PDB's info stream |
| Switch | `switch/gdl.elf` (the build folder's, next to `gdl.nro`) | the GNU build id: elf2nro copies it into the NRO header at 0x40 |
| Linux | `linux/gdl`, `linux/gdl-launcher`, unstripped, from `--linux-dir` | the GNU build id of each against the tarball's stripped copy (strip keeps the note); each must have `.debug_info` (linux_sysroot.py configures RelWithDebInfo) |
| Mac | `mac/gdl.dSYM/...`, `mac/gdl-launcher.dSYM/...`, one `--mac-dsym BUNDLE` each (needs `--mac-zip`) | the LC_UUID of the dSYM's DWARF file against the binary of the same name in the zip's `Contents/MacOS/` (strip and codesign keep it) |

The PC build must be RelWithDebInfo. On the Mac, make the dSYMs before packaging
([release.md](release.md), "1. Build").

`SYMBOLS.txt` lists one file per line:

```
<sha256 of the file>  <path in the folder>  <binary it matches>  <that binary's sha256>  <pdb:GUIDAGE | build-id:HEX | uuid:...>
```

The binary's sha256 is the shipped file's (for Linux, the tarball's
stripped copy), the same as in the release's SHA256SUMS.

### Off the PC: --symbols-upload

`--symbols-upload` attaches the folder, zipped, to a **draft** release `symbols-v<version>` on the
private repository. It refuses any other repository, or one that isn't private. Leave it a draft, which
is never public.

## Reading a report: tools/symbolize.py

```powershell
python tools/symbolize.py crash-20261128-213948.txt
python tools/symbolize.py fatal.txt --version 1.2.0 --platform switch
python tools/symbolize.py crash.txt --fetch
```

It finds the version and platform from the report, takes that version's symbols, and prints the report
again with ` => function+0xN (file:line)` after each of the game's addresses.

- `--symbols` names another folder, and `--fetch` downloads the draft release's.
- If a Switch report comes from another build, it warns.
- A `dev` build has no release symbols. Use its build folder's.
- An older report without a version line needs its log beside it, or `--version`.

It uses the first of these it finds: `llvm-symbolizer` for anything, dbghelp.dll for Windows,
`addr2line` for Linux, devkitA64's `addr2line` for the Switch, and `atos` for the Mac.

## Tests

- **`release_selftest`** (ctest): the right symbols are kept for each platform. Symbols from another
  build, in the staging folder, or headed for a public repository are refused.
- **`symbolize_selftest`** (ctest): each platform's report, and each way of finding the version.
