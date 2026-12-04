# Debug symbols and crash reports

A release ships stripped of what a debugger needs: no PDB beside
`gdl.exe`, no `gdl.elf` beside `gdl.nro`, Linux's `gdl` and
`gdl-launcher` stripped by `package_linux.py`. A player's crash report
still names each address as an offset in its module, so with the
release's own symbols kept somewhere private, the offsets turn back
into functions and lines.

## What the game writes

| Report | Where | Addresses as | Version line |
| --- | --- | --- | --- |
| `crash-<UTC time>.txt`, PC (src/game/win_crash.c) | the settings folder, with `last-run.log` | `gdl.exe+0x1b38` (and `ntdll.dll+0x...` for other modules) | `gdl: crash: version 1.2.0` |
| `crash-<UTC time>.txt`, Linux (src/game/linux_crash.c) | the settings folder, with `last-run.log` | `gdl+0x1234`, `libc.so.6+0x...` | `gdl: crash: version 1.2.0` |
| `crash-<UTC time>.txt`, Mac (src/game/mac_crash.c) | the settings folder, with `last-run.log` | `gdl+0x5678` from the Mach-O header, `libsystem_c.dylib+0x...` | `gdl: crash: version 1.2.0` |
| `crash-<UTC time>.txt`, Switch (src/platform/switch/nx_crash.c) | `sdmc:/switch/gdl/` | `(+0x1234)` from the NRO's base, and the NRO's `build id` | `version 1.2.0` |
| `fatal.txt`, any (src/game/fatal_log.c) | with the crash reports | `#0 <address> (+0x1234)` from the game's module | `version 1.2.0` |

The version lines are new with this change; for older reports,
`symbolize.py` reads `gdl: version ...` from `last-run.log`, `gdl.log` or
`previous-run.log` (the run before's log, kept at start) beside the report,
or takes `--version`. The PC's, Linux's and the Mac's reports are in the
settings folder (`%APPDATA%\gdl-port\gdl\`, `~/.local/share/gdl-port/gdl/`,
`~/Library/Application Support/gdl-port/gdl/`; `gdl-user/` in the working
folder for headless runs), where Report a problem collects them
(docs/report.md); only the newest 5 are kept. A report whose paths have the home
folder replaced (`<home>`, as the problem reporter uploads them) still
matches: modules are matched by file name only, and addresses and offsets
are used as they are. Linux's and the Mac's `fatal.txt` now give offsets
from gdl's load address (`__executable_start`, `_mh_execute_header`), not
raw addresses; entry.c hands fatal_log.c the version at start.

## Keeping them: tools/release.py

Every `release.py` run, dry or not, keeps the release's symbols in
`build/symbols/<version>/` (`--symbols-dir` for another folder,
`--no-symbols` to skip). They never go in the staging folder: the
staging allow-list and `FORBIDDEN_EXT` (`.pdb`, `.elf`, `.zip`) are as they
were, and a symbols folder inside the staging folder (or the other way
round) is refused.

| Platform | Kept | Checked against the shipped binary by |
| --- | --- | --- |
| PC | `pc/gdl.pdb`, `pc/gdl-launcher.pdb` and the two images | the PDB GUID and age in each image's CodeView record, found in the PDB's info stream |
| Switch | `switch/gdl.elf` (the build folder's, next to `gdl.nro`) | the GNU build id: elf2nro copies it into the NRO header at 0x40 |
| Linux | `linux/gdl`, `linux/gdl-launcher`, unstripped, from `--linux-dir` | the GNU build id of each against the tarball's stripped copy (strip keeps the note); each must have `.debug_info` (linux_sysroot.py configures RelWithDebInfo) |
| Mac | `mac/gdl.dSYM/...`, `mac/gdl-launcher.dSYM/...`, one `--mac-dsym BUNDLE` each (needs `--mac-zip`) | the LC_UUID of the dSYM's DWARF file against the binary of the same name in the zip's `Contents/MacOS/` (strip and codesign keep it) |

The PC build must be RelWithDebInfo (the release commands in
docs/updater.md already are); the Switch's Release flags carry `-g`.
On the Mac, make the dSYMs from the build folder's binaries before
packaging (`package_macos.py` strips its copies of the debug map):
`dsymutil build/mac/gdl -o build/mac/gdl.dSYM`, and the same for
`gdl-launcher`.

`SYMBOLS.txt` lists one file per line:

```
<sha256 of the file>  <path in the folder>  <binary it matches>  <that binary's sha256>  <pdb:GUIDAGE | build-id:HEX | uuid:...>
```

The binary's sha256 is the shipped file's (for Linux, the tarball's
stripped copy), the same as in the release's SHA256SUMS.

### Off the PC: --symbols-upload

`--symbols-upload` zips the folder (`build/symbols/symbols-<version>.zip`)
and attaches it to a **draft** release `symbols-v<version>` on
`trailerparktycoon/gdl-port`, the private repository. It refuses any other
repository (the public `Legacy-Unbound` above all), a repository `gh repo
view` doesn't report `PRIVATE`, and a `symbols-v<version>` release that is
already there. A draft makes no tag and is never public; leave it a draft.

## Reading a report: tools/symbolize.py

```powershell
python tools/symbolize.py crash-20261128-213948.txt
python tools/symbolize.py fatal.txt --version 1.2.0 --platform switch
python tools/symbolize.py crash.txt --fetch
```

It finds the version and the platform from the report, takes that
version's folder from `build/symbols/` (`--symbols` for another;
`--fetch` downloads the draft release's zip with gh first), and prints the
report again with ` => function+0xN (file:line)` after each address in the
game's own modules. A Switch report whose build id isn't the stored
`gdl.elf`'s gets a warning on top. A `dev` build has no release symbols:
use its build folder's PDB or ELF.

Resolvers, the first found: `llvm-symbolizer` for any of them; on Windows
dbghelp.dll (through ctypes) for the PDBs; `addr2line` for Linux's ELF (run
it in Linux or WSL); devkitA64's `aarch64-none-elf-addr2line` for the
Switch (`$DEVKITPRO` or `C:\devkitPro`); for the Mac, llvm-symbolizer or `atos`
on the dSYM at 0x100000000 plus the offset.

## Tests

- `release_selftest` (ctest): symbols kept for fake PC, Switch, Linux and
  Mac builds with the right hashes and ids; another build's PDB, a missing
  PDB, another build's `gdl.elf`, a Linux build folder that isn't the
  tarball's or is stripped, symbols inside the staging folder, an upload to
  the public repository and one to a repository gh calls public: all
  refused.
- `symbolize_selftest` (ctest): each platform's report shape, the version
  from the report, from `last-run.log` and from `--version`, a `<home>`
  module path, a system module left alone, a Switch build id that doesn't
  match.
- By hand, 2026-11-28 (pc64, `GDL_CRASH_TEST=200`): the crash report's
  names taken out, the build's PDB kept with `release.collect_symbols` as
  version 9.9.9, and `symbolize.py` gave back every gdl.exe frame's function
  and line through dbghelp, `on_frame+0x48 (entry.c:196)` first.
