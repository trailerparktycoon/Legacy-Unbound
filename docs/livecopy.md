# Live copy: putting the host's game into a console that came apart

Only pads cross the network, so every console runs the whole game itself
and the state hashes check that they agree (docs/netplay.md, "Desyncs").
When one console's game comes apart from the host's, a resync runs its
frames again from a checkpoint of its own (docs/rollback.md, "Resyncing").
That fixes a misprediction. It can't fix a console whose own game went
wrong before its checkpoints, or one with no checkpoint to go back to. For
those, the host sends its own game over: the live copy. If that fails too,
every console goes back to the host's lobby together: the regroup.

## Canonical images

A rollback slot (netstate.c) is raw memory: the game's .data and .bss, the
used part of its pool and the host blocks it writes in play. It can only go
back into the same build, since every pointer in it is an address of that
process. `src/game/canon.c` writes the same state as bytes that don't
depend on the build:

- the globals one by one, in the order of their names, from the table the
  build writes beside the program (`gdl.canon`,
  `tools/scripts/canon_syms.py`), each padded to 8 bytes;
- the pool's used bottom and its AllocHiMem top, then the host blocks;
- every 8-byte word that points into the pool, a global, a host block, a
  function or other named data as a tagged reference (an offset into the
  pool or a block, or an entry in the image's list of names with an
  offset). Every other word that looks like a pointer (the renderer's, the
  mixer's, SDL's, the C runtime's heap) becomes a "local" tag with no
  value, and whoever puts the image back keeps its own there.

### The symbol table (`gdl.canon`)

`tools/scripts/canon_syms.py` writes it after the link, from the
program's own symbols (the PDB on MSVC, the ELF symbol table with gcc or
clang). It is text, one line a symbol:

```
canon 2
anchor <hex>                 gdl_canon_anchor's link-time address (an RVA on PE)
build <hex>                  the program's build id
<class> <hex addr> <size> <key>
...
```

- **build**: the id the program carries, which the game reads from
  itself and must find here (`canon.c`, `own_build_id`). On PE it is the
  CodeView record's PDB GUID, 16 bytes as stored, then its age, 4 bytes
  little-endian. On ELF it is the GNU build-id note's bytes. On the Switch
  elf2nro copies that note into gdl.nro's header at 0x40 and pads it with
  zeros to 32 bytes, so the table's id matches the header's with zeros
  after it. A table for another build, or one the game can't check (no id
  readable), is not used: a split regroups. On the Mac it is the
  LC_UUID's 16 bytes.
- **class**: `D` the game's .data (`gdld`, `gdl_data`), `B` its .bss
  (`gdlb`, `gdl_bss`), `F` a function, `R` any other named data. D and B
  are both "globals", and an image doesn't keep them apart, so a global
  that is .data on one build and .bss on another still matches.
- **key**: in the table that ships, the 64-bit FNV-1a hash of the symbol's
  canonical name (UTF-8 bytes; offset basis 0xcbf29ce484222325, prime
  0x100000001b3) as 16 lowercase hex digits. A release carries no debug
  symbols, so it carries no names. The canonical name is the symbol's
  name, demangled C++ without its parameters. A file-local symbol is
  `unit:name`, where unit is the object's base name without extension. A
  function's static is `unit:name@n`, with n counting that name's statics
  in the unit in address order. canon_syms.py stops if two names of one
  class hash alike.
- Lines are sorted by class, then key. `addr` is the link-time address
  (the game adds its slide, the anchor's address against the table's).
  `size` is 0 for functions.

The build also writes the same table with the names, `gdl.canon.names`
(`-n`). It stays in the build folder for `canon_diff.py --names` and for
debugging, and is never packaged. The game hashes any key that isn't
already 16 hex digits, so either table gives the same images.

Where each build keeps it:

| Build | gdl.canon | Written by |
| --- | --- | --- |
| Windows (pc64) | inside gdl.exe, after its last byte; beside it in a build folder too | CMakeLists.txt, `canon_syms.py pe`, then `canon_embed.py add` |
| Linux | inside gdl, added again after the tarball's strip (`package_linux.py`); beside it in a build folder too | `canon_syms.py elf`, then `canon_embed.py add` |
| Switch | in gdl.nro's romfs (`romfs:/gdl.canon`), so the updater's one-file swap carries it | `canon_syms.py elf` on gdl.elf, before elf2nro |
| Mac | `Contents/Resources/gdl.canon` in the app (`package_macos.py`); beside gdl in a build folder | `canon_syms.py macho` |
| Android | the APK's asset `gdl.canon`, copied to the files folder at start | `canon_syms.py elf` on the unstripped libmain.so |

Updates carry it too. On Windows and Linux it is inside gdl.exe and gdl,
which every launcher and updater installs (0.9.7's install a fixed list of
files that has no gdl.canon, and refuse a release with a file off it, so
the Windows zip and the Linux tarball hold no loose one). The Switch's is
inside gdl.nro, the Mac's inside the app the updater swaps whole, and
Android's inside the APK. `tools/release.py` stops a release whose gdl.exe
or Linux gdl carries no table, whose Windows zip or Linux tarball holds a
loose one, gdl.nro romfs, Mac app or APK has no table, a table
for another build, or one with names. The update tests (`update_e2e.py`, including the Switch
swap, and `update_e2e_linux.py`) check that the new program carries the
new table; `update_e2e.py --old-launcher` applies the release with a
released launcher's own file list too.

String literals are references by their text: a pointer into the
program's read-only data puts back this program's own copy of the same
literal. The bytes a slot leaves out (netstate.c's holes, the draw's state)
are zero.

Globals that hold no game state are named in the table but kept out of
images (canon_syms.py's `NOT_GAME`): the renderer's frame buffers and
caches, pb_frame's debug block, the sound loader's slots, WriteName's name
tags and the port's stub log. Pointers to them still resolve by name.
The other way round, the game's queue of sounds (canon_syms.py's
`SOUND_QUEUE`) lies in the sound side's data but goes into images: a level
ends only once it has drained ([rollback.md](rollback.md), "The sound queue").
Without it, a console copied to while the host still had sounds queued
could end the level some frames before the others.
canon.c also leaves out the point lights' w (`pb_global_attribute`'s
`plights[k].pos[3]`). The game never sets it, so it holds whatever the
stack did, and only the renderer reads it. And the game's strings the word
swaps rewrite (START as PLUS, the Xbox as this machine:
`gdl_words_slot`, found in the globals by datafill.c): each machine keeps
its own words. A string table's labels each have their own buffer, filled
from the label's address on, so a slot is a hole in every label that holds
a copy of it (about 1,100 holes).

### The table built in

`tools/scripts/canon_embed.py add <program> <gdl.canon>` appends the table
after the program's last byte, then a 24-byte trailer: `GDLCANON`, the
table's length (64 bits), its CRC-32 and the trailer's version (1),
little-endian. A table added before is replaced. Nothing the loader or the
build id reads moves: a PE's headers, sections, size of image and
CodeView record (the PDB GUID and age) stay as they were, and the bytes
after its last section (an overlay) are never loaded; an ELF's segments
and GNU build-id note stay too. `strip` and `objcopy` drop what is past an
ELF's end, so `package_linux.py` adds the table again after `cmake
--install --strip`. `canon_embed.py get <program>` prints it.

The game looks for its table in this order (canon.c, `load_table`):
`GDL_CANON_TABLE` (only that file); `gdl.canon` beside the program; the
Mac app's `Contents/Resources/gdl.canon`; the table inside the program
(Windows, Linux, read through the program's own path or
`/proc/self/exe`); the NRO's romfs (the Switch). A file that is for
another build, or isn't a table, is skipped for the next place, so a
`gdl.canon` a 0.9.7 install left beside the program doesn't stop the live
copy after an update.

### Host pointers

Pointers into the port's own memory mean nothing on another machine, so
they are tagged "local" and a restore keeps each machine's own. A word is
one only when it points into a **host target**: a block the port handed
the game and registered where it allocated it (`gdl_host_target_add`,
`src/platform/xdk/xdk_mem.c`):

- every object `gdl_xdk_calloc` makes: the D3D textures, surfaces,
  palettes and buffers, and the DirectSound buffers. Their bulk data (the
  pixels, vertices and samples, `gdl_xdk_calloc_data`) is not a target;
- the host copies of the models (`model_expand.c`: headers, ROM objects
  and textures);
- the host copy of the world data and its levels (`gauntworld.3.c`,
  through `src/game/patches.txt`);
- the host blocks snapshots hold (`gdl_netstate_host_block`: a world's
  objects, item info and animations, the models' headers).

On the 64-bit desktops (Windows, Linux, the Mac) the targets come from an
allocator of their own at one fixed place (`gdl_host_calloc`, xdk_mem.c:
size classes in 8 MB slabs from 0x7A5C'00000000), the same in every
process, where no word of the game's memory measured lands. A word reads
the same way in every run, so two consoles' images of the same game
match. Before, the Mac's malloc kept blocks a few GB up, where two small
ints side by side (12 and 12 read as 0xC'0000000C) fell inside a target
in one process and not the next. Windows' heap sits at 0x1xx' to 0x2xx',
where a level's mesh indices and pairs of 16-bit numbers beside a zero
land about 40 times each 4 GB; wherever that run's heap happened to be,
a word or two of them could fall in a target, and the strict check's two
runs of the level route differed in about 1 run of 20 (2 words on 2 pool
pages, PR #434's CI). If the place is taken, the C library's heap as
before. Android's targets carry Scudo's tag on Android 11 and later,
which no pair of ints does; Android 7 to 10 tag nothing and keep their
heap below 512 GB, so there such a pair can still read as a target.

A freed block stays a target. The game keeps pointers into memory it has
let go (`wall_col`'s world object after a level change), as stale on the
Xbox and never read, and a copy keeps each console's own of those too.

Every other word is the game's data and goes into the image as it is,
whatever its value looks like. The rule before took any word in a heap's
address range for a local pointer (from 1 TB up on the desktops, malloc's
arena on the Switch). On pc64, 50,189 of the 52,635 words it tagged at
frame 900 of the A1 fight were data that read the same in every run,
such as two ints side by side, and a copy left them as they were on the
console copied to. Only 126 were pointers. `GDL_CANON_LOCAL=range` brings
the old rule back for a console where the new one goes wrong.

A host pointer no target covers would be copied as it is and would crash
the console copied to. Two processes have their own heaps and ASLR, so
such a word differs between their images, and CI compares them:
`digest_check` (two runs into A1 at frame 900, two runs of the level route
at frame 1,990) and `livecopy_check`'s LAN pair (host and joiner at frame
2,400). Any difference fails the step. To find the word,
`GDL_CANON_DUMP` both runs and compare the images.

### The help text

button_words.c swaps some words of the help text (START for PLUS) on
some consoles, so those bytes of the game's memory differ per console.
When a text file opens, xapi/file.c swaps a copy to find where its
swappable words are (the same places on every console, swapped or not).
A read of the file puts those places on netstate.c's hole list, so they
are zeroed in an image and each console keeps its own in a copy and a
rollback. A place leaves the list when the game reads over it or frees
the memory under it (`FreeUnlockedMem`); an allocation keeps it, since
the game reads a file into the pool's top before allocating that space. A
desktop with the Switch's words (`GDL_GLYPHS=switch`) and one without
them give the same digest.

### References into the program

A word that reads as an address in the program is taken for a reference
(sent as a name and an offset) only where it is exactly one:

- a function's first byte;
- a 4-aligned place in a named datum: in the globals anywhere in it, in
  the pool only at its start, or inside a datum the game is known to
  point into (canon.c's `interior_ok`: critter.c's `crit_header[4]`,
  whose 2nd and 3rd entries the pool points at, and `BlitInstanceList`, at
  the start of any blit: a node's first one isn't always the list's);
- the first byte of a string literal.

Anything else there is data that happens to read as an address and is
copied as it is. In the globals, a code address inside a function is the
process's own (two of them, past `lbl_0011BE1C`'s strings). The pool rule
matters on the Switch: the program sits low in a 39-bit space at a new
place each launch, so pairs of small ints in the pool read as places
inside its data, differently in each run. `GDL_CANON_INTERIOR=1` logs
each pool word taken for a place inside a datum; a pc64 run and two Linux
ASLR runs at the A1 fight list only the two `crit_header` entries. It also
logs each such word refused; netchaos.py (docs/netplay.md, "Chaos test")
counts those over its games, which is how `BlitInstanceList` would show: a
node's pointer to its second blit went over as data, and the console copied
to crashed drawing it (`MBDrawBlits`, chaos test seed 2011).

### Reads past the end of a file

The game asks for each file's length rounded up to 16 bytes
(`xReadFileSection` and `do_threaded_io` in ml_mem.c), so most reads end
past the file's end. Each C library left something different in those
last few bytes: Windows' and glibc's fread left the buffer as it was (the
last level's bytes there), the Switch's newlib wrote its own (zeros, now
and then 0x6600). The game never reads them, but they made five pool
pages differ between a desktop and a Switch. `gdl_disc_fread`
(xapi/file.c) now zeroes them on every console. CI's `tail_check` plays
A1 and G1 for 1,500 frames with them 0 and again with them 0xA5
(`GDL_READ_TAIL_FILL`, a test setting) and fails if any state hash
differs, which would mean game code reads them.

### The pool's address

On the 64-bit desktops and on Android, the pool and the Xbox image's
shadow sit at 0x6635'7A480000 and up (`gdl_big_alloc`), the same address
in every run and build. The address isn't a round number: at
0x6600'00000000, a pair of ints 0 and 0x6600 in a level's data read as a
pointer to the shadow's first byte on the desktops and as data on the
Switch. A word is taken for a pool pointer by its value, so
a piece of data that reads as an address in the pool does so on every
console alike. Before this, the pool sat wherever malloc put it, and
about one pc64 run in ten took a word of model data for a pool pointer.
Where that address is taken or out of reach (the Switch, Android's 39-bit
address spaces), the block comes from malloc and the log says
`gdl: big_alloc: ... is taken`. CI's `digest_check` also runs with the
pool 256 bytes further on (`GDL_POOL_SHIFT=256`; the game's layout keeps
to 256 bytes). A word that only reads as a pool pointer doesn't move with
the pool, so that digest differs.

Each part of an image starts on a 4 KB page (image version 2), so a part
that moved by whole pages (a pool longer on one console) still matches page
for page.

With these, the pc64 (MSVC) and Linux (gcc) images of the same G1 run match
global for global and in the whole pool at frames 300 and 1500. At frame
3000 the only difference is 20 pool bytes: stale high halves of pointer
slots in the particle systems, which only the draw reads. A Linux image
put back into the same run (`GDL_CANON_ROUNDTRIP`) leaves memory exactly
as it was, and the run's state hashes match a plain run's.

A function's name must be the same in both tables. A static C++ function
is `unit:name` in both: canon_syms.py drops gcc's `_ZL` decoration, and on
PE it no longer counts a C++ unit's `using namespace` record
(S_UNAMESPACE) as a scope. That miscount had hidden every static function
after it, so a pc64 pointer to the particle systems' `getNewDirSingle2`
became `getNewDirSingle1+48`, and a Linux game that took it crashed in the
particle draw.

### The Mac and Android

The Mac's table comes from its Mach-O (`canon_syms.py macho`): the symbol
table, the debug map's units (each symbol's N_SO) and each variable's size
from its DWARF through lldb's Python (`xcrun lldb -P`), since a Mach-O
symbol has no size. clang names a function static `f.x` (gcc `x.1234`);
both are `unit:x@n`. The app carries the table as
`Contents/Resources/gdl.canon` (package_macos.py; a data file in
`Contents/MacOS` would be taken for code when it is signed), and canon.c
looks beside the game first, then there. Android's comes from libmain.so
before Gradle strips it (`GDL_CANON_DIR`, a generated assets folder for
each build type); the APK carries it as the asset `gdl.canon`, and main.c
copies it to the files folder as `canon-table.txt` at each start, since
canon.c reads it with fopen.

Two things the desktops get for free had to be made on the Mac:

- **The game above 1 TB.** macOS loads a program at 0x1'0xxxxxxx and
  its malloc keeps a heap range a few GB up. There a pair of small ints
  side by side (1 in the high one) reads as an address in the program, and
  which pairs do changes with where each run loaded: two Mac runs of the
  same pads made images that differed in about 750 words, and an image put
  into a second Mac run crashed in the particle draw. The game is now
  linked at 0x5D5C'00000000 (CMakeLists.txt's `-segaddr`, with the older
  fixups, since chained fixups hold a 36-bit address, and no thread-local:
  netstate_track.c's `wt_main` is the thread's id on the Mac), and main.c's
  `mac_memory_high` takes every free range between 4 GB and 1 TB, with no
  access, before anything else, so the pool and every later mapping go
  above it. After that two Mac runs' images name the same thing at every
  tagged word.
- **The pool and the Xbox image apart from the heap on the Mac**
  (`src/platform/big_alloc.c`, `gdl_big_alloc`): with 4 GB to 1 TB taken,
  the large mallocs and the pool shared one top word (0x100), so a pointer
  slot the game wrote 32 bits into over a malloc pointer read as an
  address in the pool on the Mac and as a heap pointer everywhere else.
  The pool (through src/game/patches.txt) and the shadow now go at
  0x6635'7A480000 and up on the Mac, as on every 64-bit desktop.
- **Heap pointers below 1 TB.** The Mac's malloc keeps its blocks in a
  range of its own a few GB up, which no reservation moves, and Android's
  heaps sit below 512 GB on a 39-bit address space. canon.c takes a word
  there for a local pointer only where malloc put it: on the Mac, inside a
  block malloc handed out (every zone's in-use ranges, read at each image);
  on Android 11 and later, by the tag Scudo puts in every heap pointer's
  top byte (0xB4), the address under it in one of malloc's mappings, and
  no untagged word down there (Scudo's regions sit at 0x7x'xxxxxxxx, where
  text like "locks" would read as one); on Android 7 to 10, which tag
  nothing (found at run time), inside a malloc mapping of /proc/self/maps. A pair of ints that reads as one is
  kept as the console's own, which the state hashes after a copy catch; a
  heap pointer read as two ints would be sent as is, and the console
  copied to would follow it (the particle systems' texture pointers do).
  Taking every mapping, not only malloc's, made ten times as many such
  pairs on each and a Mac-to-Android delta of 2.6 MB.

- **The pool on a page.** The game pads each model to a 256-byte address
  (`MBOX_AllocModelMem`), so where malloc put the pool decided its layout:
  the Mac's and Android's pools start on a page, glibc's and MSVC's 64
  bytes past a 256-byte boundary, and from the "static" model on (pool
  offset 0x54150) everything sat 64 bytes apart. A Mac image crashed a
  Linux run; the state hashes still matched, since they don't look at
  offsets. The port's copy of `ml_mem.c` now puts the pool's base on a
  4 KB page on every build (`src/game/patches.txt`, docs/handoff.md).
  `GDL_POOL_SHIFT=N` (tests; a multiple of 16 under 4096) starts it N
  bytes past the page instead. Two Linux consoles in G1 with damage on,
  seeded fight and wander pads (`gen_net_soak_pad.py`, seeds 1 and 2),
  25,000 frames, the host at +64 and the joiner at +128, then +192: no
  desync, and the host's and joiner's state hashes equal at every frame
  compared. The PC found the same for one console at +0 to +192 and a
  pair at +64 and +0.

Android's libmain.so isn't the first object `dl_iterate_phdr` lists
(app_process is), so canon.c finds its own bounds and read-only data by
the object that holds `gdl_canon_anchor`, on Linux too.

On frame 900 of gamecheck's fight in A1 (`livecopy_check.py`, the target
spoiled 50 frames before):

| Source | Target | Delta | Sent |
| --- | --- | --- | --- |
| Mac | Mac | 91 KB | 2 globals (8 KB), 8 pool pages |
| Mac | Android (emulator) | 414 KB | 101 globals (212 KB), 35 pool pages |
| Android (emulator) | Mac | 583 KB | 101 globals (212 KB), 76 pool pages |
| Mac | Linux (x86-64, in Docker on the Mac) | 389 KB | 102 globals (212 KB), 29 pool pages |
| Linux (x86-64, in Docker) | Mac | 442 KB | 102 globals (212 KB), 42 pool pages |

With those (and stage 2's word-slot holes), the same checks give: Mac to
Mac 58 KB (two runs' digests differ in at most 3 pages), Mac to Android
66 KB and Android to Mac 62 KB, each the spoiled player and the fixed
part, as pc64 to Linux's 58 KB. Two Android runs' digests are the same;
Mac and Android differ in `lbl_0011D5B0` (272 bytes: "%s" and "%d" inline
on Android where the Mac has heap pointers) and 2 pages. A LAN pair of
Macs copies 89 KB.

Each played on
as the source to frame 1500, and the Mac, Android and Linux runs of the
fight match frame for frame. Most of the globals sent between the two are the
port's own per-platform text and pointers (`lbl_001261A4` and its
neighbours hold "Mac" on one and "PC" on the other). A LAN pair of Macs,
the joiner spoiled at 2,500 (ci.py's `livecopy_check`): copy point 2605,
286 KB sent, 0.5 s, back in step at 2610; the failed copy regroups.

Mac and Android name the same 4,923 game globals, and the Mac and Linux
4,932; each build also has a few of the 2 KB placeholder data stubs the
others lack, as pc64 and Linux do. The Mac also has ten
`newcam.*:none@0` statics Android's clang dropped, and three of the port's
one-time flags (`gamemain.11:first@0`, `gdl_start_wave_skipped`,
`stub_log:base_written@0`) are one byte on Android, where clang shrank an
int only ever set to 1: a copy leaves a global of another size as it is.

| Setting | What it does |
| --- | --- |
| `GDL_CANON_DUMP=every:N:<dir>` | Writes the image every N gameplay frames as `<dir>/canon-<frame>.bin`, plus each global's name, offset and size in `<dir>/canon.idx`. This is game memory: keep it under `scratch/` and never commit or upload it. |
| `GDL_CANON_ROUNDTRIP=F` | At gameplay frame F, makes the image, scribbles over everything it covers, puts the image back and checks memory is as it was. |
| `GDL_CANON_TABLE=<file>` | The symbol table, and no other. By default `gdl.canon` beside the program, else the one inside it ("The table built in"). |
| `GDL_CANON_PUT=F:<image>` | Tests: at gameplay frame F's end, puts another run's image of that frame (another build's too) in the way a copy does: digest, delta, the image made from it, restored. Logs the sizes a copy would send. |
| `GDL_CANON_SPOIL=K` | Tests: spoils this run's state at frame K (player 1's armour, gold and health). `K:queue` empties its sound queue instead. |
| `GDL_CANON_DIGEST=F:<file>` | Tests: at gameplay frame F's end, writes the digest a joiner sends (about 140 KB). `tools/scripts/canon_digest_diff.py a b --names gdl.canon.names` lists the globals and pages two builds' digests differ in, so a console's state can be checked without fetching its 30 MB image. |
| `GDL_CANON_PEEK=F:<keys>` | Tests: at frame F's end, the image's words of the globals whose table keys `<keys>` lists, as text in `<keys>.out` (references by name hash), to diff two builds' globals. |
| `GDL_CANON_LOCAL=range` | | For one release, a way round a crash in the field (env.txt): a word in a heap's address range is taken for a host pointer, as before 0.9.8, not only one into a host target ("Host pointers"). |

`tools/scripts/canon_diff.py a.bin b.bin` compares two images by name.

## The copy

Protocol 7 (`src/platform/xdk/xapi/net.c`, "The live copy"):

1. **The copy point.** The host has a console whose game differs after a
   resync, or one that couldn't resync. It picks a frame that no console
   can have reached yet: its own frame, plus the delay, the window and 45
   frames. Every T_MERGED names that frame until the copy ends. A console
   can't run past the final frames, and the frames past the point only
   come with it, so every console knows of the point before it gets there.
2. **Stopping.** Every console stops at that frame's end, once its pads up
   to it are final and the frames up to it ran on them (rollback.c,
   `copy_settle`, which replays first if one ran on a prediction). While it
   waits, it pumps the network and shows "Putting the games back
   together".
3. **What differs.** The console copied to makes its image and sends its
   digest (T_PAGEHASH, canon.c's `gdl_canon_digest`): for each global its
   name's hash, its size and the hash of its bytes, the hash of each 4 KB
   page of the pool and host blocks, and for a global over 4 KB the hash of
   each of its 4 KB chunks. The hashes read a reference by the name it
   points at, not by its number in the image's list of names, which
   depends on the order the names were met. The host makes its own image
   and answers with a delta (T_PAGES, `gdl_canon_delta`):
   - which of the other console's globals it has too, and the names only it
     has;
   - each global that differs, by name: the whole global, or for a big one
     only the chunks that differ;
   - for each page of its pool and blocks, either the other console's page
     with the same hash or the page itself;
   - its list of names, whole.

   A global only the host's build has (a static the other build's compiler
   dropped) isn't sent. It is zero in the image the other console makes,
   and that console has nowhere to put it anyway. Both directions go in
   1,000-byte chunks that T_PAGEACK acknowledges. Through the server they
   go one chunk every 10 ms, to stay under its per-address packet rate.
4. **Putting it in.** The copied console makes the host's image from the
   delta and its own image (`gdl_canon_apply`, which renumbers its own
   references as the host's list has them) and checks it against the hash
   the host sent. It puts it in, drops its rollback slots and checkpoints, writes
   again what the walk writes into the game's nodes, and saves the new
   state. It then says so (T_COPYDONE, with its new image's hash). The host
   ends the copy (T_COPYDONE RESUME) and every console plays on from the
   copy point. As after a resync, the copied console's next state hashes
   decide.

Two pc64 consoles on one PC, the joiner spoiled at frame 2500 with no
checkpoints (`GDL_NET_SPOIL=2500`, `GDL_ROLLBACK_CK=0`): the copy point
was 2603. Three globals differed (6 KB, one of them a single 4 KB chunk)
and one pool page, so the host sent 60 KB and the digest was 146 KB. The
copy took 0.4 s. The joiner was back in step at 2610's hash and matched
the one-console reference from there to the end. Two Linux consoles: copy
point 2605, 0.3 s, back in step at 2610, the same match.

### Between builds

`tools/scripts/livecopy_check.py` puts one run's image into another run
of the same pads with no network (`GDL_CANON_PUT`), the target spoiled 50
frames before. From the next frame to the end the target's state hashes
must be the source's. On frame 900 of gamecheck's fight in A1:

| Source | Target | Digest | Delta | Sent |
| --- | --- | --- | --- | --- |
| Linux | Linux | 140 KB | 54 KB | 2 globals (8 KB) |
| pc64 | Linux | 140 KB | 54 KB | 2 globals (8 KB); 14 pc64-only statics skipped |
| Linux | pc64 | 141 KB | 54 KB | 2 globals (8 KB); 10 Linux-only statics skipped |

All three played on as the source to frame 1500. With the shipped
tables, which key each name by its hash, the same checks send 58 to 62 KB,
since an image's list of names is then 16 hex digits a name. A pc64 image
put into Linux still matched to the end. An image made with the names
table (`gdl.canon.names`) and one made with the hashed table are the same
bytes. Most of a delta is the
same every time: the page map (4 bytes for each of the 5,215 pool pages)
and the host's list of names.

In a live session on the PC, with a Linux host in WSL and a pc64 joiner
whose state was spoiled at 2500 (`GDL_CANON_SPOIL`; a resync couldn't
mend it with no checkpoints), the host copied its game in at frame 2603.
It sent 60 KB: 2 globals, one pool page and the fixed part. The pc64
digest was 144 KB, and the copy took 0.5 s. The joiner was back in step
at 2610 and matched the host to the end (frame 3990).

### What a console refuses

A digest and a delta come from another console, so canon.c takes none of
their numbers on trust:

- A count must fit in the bytes still to come before anything is allocated
  or read for it. The image a delta makes is at most 256 MB (a game's is
  about 30), and a digest lists at most the pages of one that long.
- An image's parts must come in their order and lie inside it: the names,
  the globals, the pool's two parts, each host block, the list of
  references and the bits. The header is checked before the image is made,
  the rest before it goes in.
- An image may name at most 20,000 texts, since each is looked for in the
  whole of the program. A game's names about a thousand things in all. Nor
  are more copies than that kept of the texts a program lacks, however many
  images come: a reference to one more keeps this console's own word.
- The pool's top part (AllocHiMem's) goes where the image's own `MEM_BYTES`
  has it, since the two pools can be split at different places while a file
  loads, and must end inside this console's pool.
- The game's own numbers for its pool (its base, the bytes in use,
  `MEM_BYTES` and `himem_alloced`) are worked out as the image would leave
  them. They must describe memory inside this console's pool, which the
  next snapshot reads by them.

All of this, and every allocation, comes before the first byte of the game
is written, so a refused image leaves the game as it was. The log says why
(`gdl: canon: restore: the image is refused (-4): ...`), and the copy fails
as any other does: the regroup.

A reference is checked as it goes in. One past the end of the pool, of a
host block or of the Xbox image, or past a function's or a string's first
byte, keeps this console's own word, as one to a name its build lacks does.
In a named datum a place past its size is still taken where more of the
program's data follows, since two builds can record one datum at different
sizes. canon.c writes no reference past those places itself.

`test_canon` (`src/game/tests/test_canon.c`, run by ctest on the 64-bit
builds) checks each of these and what a copy puts in, between two made-up
consoles whose builds differ (`canon_world.h`), with no game files.
`fuzz_canon.c` changes valid digests, deltas and images of those consoles
at random under AddressSanitizer and UBSan. A refused image that changed
the game, or one taken that leaves the pool's numbers wrong, stops it too.
On Linux or WSL:

```sh
sh tools/scripts/netfuzz/canonfuzz.sh 600     # seconds
```

At the end it prints how many inputs reached each stage.

## Checks

`tools/ci.py` runs these in the pc64 step and in the state step:

- `livecopy_check`: livecopy_check.py (an image put into a spoiled run of
  the same build), then the same with `--queue` (a copy made while sounds
  wait to play, into a run whose queue was just emptied: the level must
  end on the source's frame), then a LAN pair with the joiner spoiled at
  2500. Both
  consoles' digests at frame 2,400 must be the same, and the host copies
  its game in. The joiner's hashes are the host's from 10 frames after the
  copy point. Then `digest_check`: two runs into A1 at frame 900, one more
  with the pool 256 bytes on, and two runs of the level route (the exit,
  its screens, back to the Tower) at frame 1,990, each the same digest as
  its pair, and as `GDL_CANON_GATE_OTHER`'s if it is set. It is skipped
  on a build without `gdl.canon`.
- `regroup_check`: a LAN pair whose copy fails (`GDL_NET_COPY_FAIL=1`, or
  no `gdl.canon`). Both consoles go back to the lobby, the joiner joins
  again, both play a second game of 600 frames, and no save is written.

To run a check between two builds on two machines:

```
python tools/scripts/livecopy_check.py source --exe <gdl> --disc <disc> --work DIR
python tools/scripts/livecopy_check.py target --exe <other gdl> --disc <disc> --work DIR2 --from DIR
```

Add `--queue` to both for the waiting sounds.

## Regrouping

These end the session for everyone and send every console back to the
host's lobby (NETW_BYE_REGROUP):

- a copy that fails;
- a copy that doesn't end within 60 s;
- a console that heard of the copy point too late;
- a fourth desync within 10 minutes (18,000 frames) of three copies;
- a session without the copy (no `gdl.canon`, lockstep).

The host goes back to its lobby with the room or port and the places kept,
as when it ends a game. Each joiner joins it again by itself (`join` with
the host's address on a LAN, `join-online` with the room's code online).
Online a joiner leaves the room itself before it goes, and the host sends no
drops: one that came late used to put out a console already back. A joiner
that comes back this way (`GDL_NET_BACK=1`) and hears "room is full" asks
again after 0.5, 1, 2 and 4 s, since the others' old places may not be free
yet.
The host presses Start again as usual. Nothing is saved: everyone keeps
their own last save (the owner's choice, 2026-12-18).

Tested on Linux and on pc64:

- **The copy fails** (`GDL_NET_COPY_FAIL=1` on the joiner): both consoles
  went back to the lobby, the joiner was back in its place, and the next
  game played 600 to 900 frames with every state check matching. Only the
  stats and exit-state files were written.
- **The fourth copy** (Linux, the joiner spoiled every 600 frames): three
  copies, then "differs again after 3 copies in ten minutes" and the
  regroup.

| Setting | Default | What it does |
| --- | --- | --- |
| `GDL_NET_COPY=0` | 1 | Tests only: no live copy. A desync a resync didn't mend ends the session, as before. |
| `GDL_NET_COPY_FAIL=1` | | Tests only: a copy to this console fails, so the session regroups. |
| `GDL_NET_SPOIL=<frame>[+<frame>...]` | | Tests only: spoils this console's state on purpose at those frames (up to 8). |

## Not done yet

- **A pc64 host copying into a Linux joiner** has only been checked
  offline. The live session above went the other way.
- **The Switch** (the test Switch, 2026-12-18): its round trip at frame 300 puts
  memory back as it was, its state hashes match pc64's for all 1000 frames
  of the A1 pads, a pc64 image put into a spoiled Switch at frame 900
  gives the pc64 hashes from 901 on, and a Switch host copied its game into
  a spoiled pc64 joiner at frame 2606 (back in step at 2610). Not run yet:
  a pc64 host into a Switch joiner (a PC host needs a firewall rule).
  With host targets (the test Switch, 2026-12-18): a pc64 image put into a Switch
  spoiled at 850 sends 107 KB at frame 900 (318 KB before), and the
  Switch's state hashes are pc64's from 930 to 1500. A Switch image put
  into a spoiled pc64 sends 99 KB and passes. The Switch's own hashes match
  pc64's to frame 1500. Two Switch runs' digests differ in 2 pages (before:
  up to 50). Unspoiled, the Switch and pc64 digests differ in no global and
  in 10 pool pages:
  - 3 hold stale words that differ from run to run on the Switch, which
    the state hash doesn't cover: two of them read there as a pointer into
    the program or the Xbox image, where pc64 holds other bytes, and one
    holds 0x00660000 where pc64 has 0x30. The Switch's pool comes from
    malloc, not from the fixed address, so ASLR moves these.
  - 2 are the controller help text in the pool (`GameText`), where the
    Switch shows PLUS for START: the word swap rewrites the .ROM file as
    it is read (xapi/file.c), so its bytes land in the pool and are no
    hole yet.
  - 5 hold bytes the desktops loaded or set at the level load that are 0 on
    the Switch: texture source bytes (read only by the texture upload), an
    aux animation list entry (`InitOAnimList`), an item anim tree's first
    key (`InitAnimData`), and three words of disc data, one in enemy data.
    Watched from the pool's creation to frame 1000 on Linux, no game code
    reads them after it writes them. Why the Switch has 0 there is not
    known yet.
- A copy to or from a build without a usable table fails, and the session
  regroups.
- **The Mac and Android** have made and put back images (offline, both
  ways with each other and with Linux, and Mac to Mac over a LAN), but no
  live session has copied between a Mac or Android console and a pc64 or
  Linux one yet, and Android hasn't been a joiner in a live copy. pc64
  against the Mac is CI's to check.
