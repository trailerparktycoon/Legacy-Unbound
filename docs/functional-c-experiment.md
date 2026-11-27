# Experiment: functional C on the boot path

One evening's test of the "functional C" option in
the Switch plan section 6: write C that behaves like a
group of original functions without compiling to the same bytes, swap it
in on the Win32 boot path, and check it two ways: per function against
the original x86 in the same process, and by whole-game replays. It
informs the Switch decision but doesn't make it.

## Result in short

- **Subsystem:** the Xbox C runtime's string, ctype, search/sort and
  integer conversion routines: 19 functions, 2,666 bytes of x86.
- **Pass rate:** 19 of 19. The 18 that are cut and replaced pass the
  differential test (about 500,000 cases). The 19th, `shortsort`, has
  no caller once `_qsort` is replaced, so `_qsort`'s cases cover it.
  Replays with the C swapped in match the original frame for frame and
  log line for line: 3,000 frames with the pad script (two runs each way)
  and 3,000 frames of attract mode.
- **Rate:** about 35 functions per hour from a cold start to replay-checked
  (33 minutes for 19), including the one-time tooling. The C itself took
  about 13 minutes. The matching lanes on gdl-decomp main averaged about
  200 functions per hour across about six lanes, so about 33 per lane-hour,
  over the same evening. That is the same order of magnitude, and this set
  was easier than typical game code (below).
- **Recommendation:** option C of the Switch plan: functional C only for
  functions the Switch's stub log names, each behind a differential test
  and a replay. Above all, the C runtime routines that the game calls
  must be the Xbox's, not the Switch's libc (pitfalls 1 and 2).

## Why this subsystem

- **Not owned by a lane.** The matching lanes cover `code\game`,
  `code\mb`, `code\iop`, fakeps2 and the C++ files (bigape, shell3d,
  g3dmain, the WMV player). The decomp leaves library code (`area:crt`) as
  asm on purpose, so no lane will ever match these. None of the matching
  files are touched.
- **The boot path keeps them.** gen_boot.py cuts every C runtime function
  that reaches the kernel or the XDK; the 91 "pure" ones run as the
  original bytes. These 19 are among those 91, so on the Switch they are
  real work, not something the XDK layer already replaced.
- **Self-contained:** no calls out except `_isctype`, and three locale
  globals.
- **The Switch needs exactly these.** Each is a place where calling the
  host's libc instead would change behaviour (pitfalls below), and
  `__ftol2` is item 4 of the Switch plan section 5.

The one big drawback: these are textbook routines with known contracts,
so they are faster to write than game code, where the C has to recover
struct layouts and intent. The rate above is an upper bound for game code.

Functions: `_strncat`, `_strncpy`, `_strncmp`, `_strchr`, `_strrchr`,
`_strstr`, `_memchr`, `_stricmp`, `_toupper`, `_tolower`, `_wcsncpy`,
`_wcsstr`, `_wcslen`, `_wcscmp`, `_bsearch`, `_qsort`, `shortsort`,
`__ftol2`, `__aulldiv`. (`__tolower` in symbols.txt is eight bytes of
`nop` padding, not a function; it is left out.)

## Method

1. **Read the x86.** Disassembled with capstone and symbols.txt names
   (`scratch/`, not committed), and wrote C from the disassembly only.
   No CRT source was used. Where the original's steps are observable,
   the C follows them: qsort's partition and swap order, bsearch's
   midpoint rule, strncmp's and wcscmp's -1/0/1 results, and _stricmp's
   two locale paths. Elsewhere it is a plain loop. For example, the
   word-at-a-time scans are byte loops, since they find the same byte.
2. **Portable C** in `src/functional/crtstr/`: `xcrt_<name>` functions,
   `uint32_t` counts, a 2-byte `xcrt_wchar` (a 4-byte `wchar_t` on the
   Switch would misread the game's strings), and no intrinsics. The
   locale globals are reached through `XcrtLocale` pointers, which the
   Win32 binding points at the game's own variables and other hosts point
   at a C-locale table.
3. **Build option.** `GDL_FUNCTIONAL_C` (CMake, default OFF). OFF builds
   exactly what main builds, plus a test-only library linked into
   gdlhost.dll. ON passes `functions.txt` to `gen_boot.py prepare
   --functional`, which cuts those functions from gdlboot.exe like XDK
   functions, and binds each import to `gdl_<name>` in `bind_win32.c`. The
   generator fails if a listed name isn't in symbols.txt or has no
   binding. With ON there are 18 more cut ranges and imports, all bound,
   and the stub count is unchanged.
4. **Differential test** (`tests/difftest.c`, ctest `boot_fctest`,
   `GDL_FCTEST=1`). It runs in the OFF build on the game thread, after the
   C runtime's initialisers and before `main`. It calls each original at
   its address in gdlboot.exe and the C with the same inputs from a
   fixed-seed generator, and compares return values, every byte the
   routine may write, and the comparator call sequence for qsort and
   bsearch. It also drives `_stricmp`'s locale path and
   `_toupper`/`_tolower`'s `_isctype` path by setting the Xbox globals
   for the test, and checks that the `__ftol2` thunk leaves the x87
   stack as it found it. It takes 0.5 s. `GDL_FCTEST_HOST=1` first runs
   the same cases against the host's C runtime, for comparison only.
5. **Planted bug.** Changing `>` to `>=` in shortsort's comparison
   (equal keys then move differently) failed qsort at its first case.
   That shows the order checks work.
6. **Replays.** `replay_check.py` now takes two `--exe` paths and
   alternates between them (OFF, ON, OFF, ON). Every 30th frame is hashed,
   along with the logs.
7. **Coverage.** GDL_HOOK on the OFF build shows what the replay
   reaches. Twelve of the routines are entered directly. `_strchr` is
   reached only through `_strstr` (the original jumps into its middle).
   `_memchr`, `_tolower` and the four wide-string routines are never
   entered in 3,000 frames, so only the differential test covers them.
   `imports.txt` shows that no kept code refers to the wide-string ones at
   all.

## Results

| Function | Differential | Replay reaches it | Notes |
| --- | --- | --- | --- |
| `_strncat` | pass (20,000) | yes | |
| `_strncpy` | pass (20,000) | yes | pads with zeros to n |
| `_strncmp` | pass (20,000) | yes | -1/0/1 |
| `_strchr` | pass (20,000) | through `_strstr` | |
| `_strrchr` | pass (20,000) | yes | |
| `_strstr` | pass (20,000) | yes | |
| `_memchr` | pass (20,000) | no | |
| `_stricmp` | pass (40,000, both paths) | yes | ASCII path a sign, locale path a difference |
| `_toupper` | pass (514, both paths) | yes | |
| `_tolower` | pass (514, both paths) | no | |
| `_wcsncpy` | pass (20,000) | no | |
| `_wcsstr` | pass (20,000) | no | |
| `_wcslen` | pass (20,000) | no | |
| `_wcscmp` | pass (20,000) | no | -1/0/1 |
| `_bsearch` | pass (20,000, call order too) | yes | |
| `_qsort` | pass (5,000, call order too) | yes | |
| `shortsort` | through `_qsort` | yes | hi in eax |
| `__ftol2` | pass (100,001, thunk too) | yes, about 400 call sites | |
| `__aulldiv` | pass (100,000, thunk too) | yes | |

Replays, OFF against ON, headless with the fixed clock: 3,000 frames with
`replay_pad.txt` (title, new game, name entry, character select, the
Tower), 100 saved frames, four runs alternating: **MATCH**. 3,000 frames
of attract mode (demo levels driven by `_rand`), two runs: **MATCH**.
A trace (`GDL_TRACE`) shows the ON build's calls going through the import
slots to `gdl_qsort`, `gdl__ftol2` and the others.

The host's C runtime (the UCRT) against the originals: only `_stricmp`
differs (it returns a difference where the Xbox's ASCII path returns -1
or 1). Microsoft's runtime is the same lineage, so even its qsort orders
equal keys the same way. newlib on the Switch is not, and wasn't tested
here (no aarch64 runner on the PC). Expect at least strncmp, wcscmp,
stricmp, qsort's order of equal elements and the float conversion to
differ.

Timing, 2026-11-16 UTC: start 03:09 (reading docs and lanes, choosing).
Disassembly read from 03:14. All C written 03:23 to 03:27. Generator,
CMake and tests 03:27 to 03:31. First differential run 03:31, 18 of 18
passing on the first build. Planted-bug check 03:33. ON build and
OFF-against-ON replay MATCH 03:42. So 19 functions in 33 minutes from a
cold start, 13 minutes of which went on the C. The report and CI came
after.

Matching, for comparison, from gdl-decomp main's first-parent history
(functions with `area:game` or `fakeps2` whose address is in a compiled
unit): 17 functions (375 bytes) at #12, 2026-11-15 23:23 UTC, to 846
(110,135 bytes) at #87, 2026-11-16 03:32 UTC. That is 829 functions in
4.15 hours, about 200 per hour or 26 KB per hour, from six matching lanes
and the queue workers, so about 33 functions per lane-hour. Matched
functions average 132 bytes, these 140. `matching.py report` has only one
finished run (0 functions in 0.2 h), too little to rate.

## Pitfalls

1. **Host libc is not the Xbox's.** strncmp and wcscmp return -1/0/1;
   `_stricmp` returns a sign in the C locale and a difference otherwise;
   qsort and bsearch results depend on the exact algorithm when keys are
   equal. A game that sorts by distance or uses a compare result as a
   number would drift on the Switch's newlib. Every C runtime routine
   the game calls needs this treatment, not only the unmatched game code.
2. **x87 integer conversion.** `__ftol2` gives `0x8000000000000000` for NaN
   and anything outside int64, and (int) keeps its low 32 bits. arm64's
   `fcvtzs` saturates, and a C cast out of range is undefined. The C
   checks the range explicitly.
3. **80-bit inputs.** The `__ftol2` thunk stores ST(0) to a double. Under
   the game's 53-bit precision word, arithmetic results fit, but a 64-bit
   integer loaded exactly by `fild` (int64 to float to int64) would be
   rounded first. None turned up in the tests or the replays. Game code
   that converts large int64 values through floats needs a check.
4. **Register interfaces.** `__ftol2` takes ST(0) and returns edx:eax;
   `__aulldiv` pops its 16 bytes (`ret 16`); `shortsort` gets `hi` in eax.
   No C signature matches those, so the Win32 binding needs naked thunks,
   and the differential test needs naked callers. On the Switch these are
   plain C calls, since the calling code is C too.
5. **Code that jumps into other functions.** `_strstr` with a one-byte
   needle jumps into the middle of `_strchr`, and `_strchr`'s return path
   lies inside `_strncmp`'s range. Cutting one without the others would
   have sent the jump to a stub. Cut a group together, and check
   imports.txt for new `_lbl_` stubs (none here).
6. **Globals shared with asm.** `_toupper`, `_tolower` and `_stricmp` read
   `__mb_cur_max` (0x13222C), `_pctype` (0x132224) and
   `__lc_handle[LC_CTYPE]` (0x1A82AC), and call `_isctype` (0xBCC67). On
   the boot path the C reads them at their Xbox addresses through
   pointers. On the Switch they must be C data with the same contents.
   symbols.txt has no names for them yet (handoff.md).
7. **2-byte wchar_t.** The Switch's `wchar_t` is 4 bytes. Wide-string code
   must use a 16-bit type, never `wchar_t` or the host's `wcs*`.
8. **Pointer width.** The C uses `size_t` arithmetic on element offsets
   and keeps 32-bit counts, so it is the same on 64-bit. qsort's 30-entry
   stack is the original's 32-bit size, which is plenty for 2^32
   elements.
9. **Tooling bugs found on the way.** replay_check.py's host-address
   pattern held a literal backspace character where `\b` was meant, so
   host addresses were never masked, and the per-frame wall times
   (added later) weren't either. As a result every two-run comparison
   reported DIFFER on its logs. Both are fixed here. The same backslash
   loss hit this work twice through shell heredocs. Edit files with an
   editor, not shell-quoted Python.
10. **Hooks on hot functions.** GDL_HOOK on `__ftol2` costs two
    exceptions per call: 600 frames took 10 minutes. Use GDL_TRACE or the
    differential test for hot routines.

## Recommendation for the Switch

- **Functional C works as a method, and the gate is cheap.** One build
  option, a functions.txt list and a binding file per group. A
  differential test runs in under a second and is stronger than a replay
  for the inputs it covers. A replay catches what the test's generator
  missed. Together they caught a planted one-character bug at once.
- **It isn't dramatically faster than matching per function** on this
  evidence: about 35 per hour here against about 33 per matching
  lane-hour, on easier code. Its gains are elsewhere. It needs no
  compiler archaeology, it ports as written, and each function can be
  checked against the original on the PC.
- **Do option C:** functional C only for functions the Switch stub log
  (the Switch plan section 1) names, matching replaces it later. Keep each
  group behind `GDL_FUNCTIONAL_C` with a differential test and an
  OFF-against-ON replay. The per-function test matters most for code a
  replay doesn't reach (7 of these 19).
- **First on the list: the C runtime.** The 91 pure C runtime functions
  the boot path keeps, and the ones the XDK layer gets from the host, are
  never matched by the decomp. The Switch can't take them from newlib
  without behaviour changes (pitfalls 1, 2 and 7). This group is a start.
  `_sin`, `_cos`, `_acos`, `_floor` and `_fmod`, the x87 transcendentals,
  are next and harder, since they need bit-exact results.
- **Where it should live.** The Switch plan suggests gdl-decomp's
  `nonmatching.txt` for game code. Library code like this, which the
  decomp never matches, fits the port better, as here.

## Batch 2: the x87 math routines

After the decision (option C, the Switch plan section 6),
on its own branch: `_sin`, `_cos`, `_acos`, `_fmod` and their `__CI` forms
(the argument on the x87 stack, the compiler's form). That is 8 functions in
`src/functional/x87math/`, same option, same two checks.

**How the list was made.** The Switch build has no stub log yet
(the Switch plan section 1 plans the generator). So the list came from a
static count instead: every relocated reference from game code to a
function entry, from the boot generator's relocation recovery. With lane
files, matching files and the XDK left out, only the C runtime remains.
Ranked: `__ftol2` 393 references, `_printf` 102 (bound to the host; debug
output), `_strncmp` 29, `_strncpy` 18, `_modf` 9 (host), `_toupper` 8,
`_malloc`/`_free`/`_atexit` 5 (host), then `__CIcos` 4, `??_M` 4,
`__CIacos` 3, `__CIfmod` 3, `??_L` 3, `__chkstk` 3, and `__CIsin` 1. Batch 1
had done the string and conversion routines. Of the rest, the host ones are
exact by definition (floor, modf) or not behaviour (allocation, files,
debug printf). `??_L`, `??_M` and `__chkstk` are compiler helpers a GCC
build of the game doesn't call. That leaves the math.

**What the originals do.** `fsin` and `fcos` (with `fprem1` by
`0xC90FDAA22168C235` once |x| reaches 2^63), `fpatan` after
`fsqrt((1+x)(1-x))`, and `fprem`. The transcendental instructions ignore
the precision control, so callers get a 64-bit significand in ST(0).
`fsin` and `fcos` reduce the argument by pi rounded to 66 bits, not by
pi. `fsin` of the double nearest pi gives 1.2246063538223773e-16, where
libm gives 1.2246467991473532e-16.

**The C.** `XcrtX87` holds an x87 value as a 64-bit significand and a
sign/exponent word, in portable C. Arithmetic is double-double, from plain
double operations, so no 80-bit type and no FMA. sin and cos reduce exactly
by the 66-bit pi/2, with a small shift-subtract remainder in 64-bit
integers, then sum their series. acos does the same double operations as
the original, then atan2 is refined by one Newton step. fmod is an exact
integer remainder. NaN arguments come back quieted, infinities and |x| > 1
give the x87 indefinite, and fmod(+-0, y) is +0, all as the originals do.
The thunks move values with `fld`/`fstp tbyte`, since `XcrtX87`'s first ten
bytes are the x87's memory format.

**Results**, 100,000 cases per function against the originals:

| Function | 80-bit results that differ | Rounded to double | Rounded to float | Verdict |
| --- | --- | --- | --- | --- |
| `_sin`, `__CIsin` | 1,709, all by 1 ulp | 1 | 0 | pass |
| `_cos`, `__CIcos` | 1,722, all by 1 ulp | 2 | 0 | pass |
| `_acos`, `__CIacos` | 2,101, all by 1 ulp | 0 | 0 | pass |
| `_fmod` | 0 (8 NaN payloads differ) | 0 | 0 | exact |
| `__CIfmod` | 0 | 0 | 0 | exact |

The 1-ulp differences are the hardware's. `fsin`, `fcos` and `fpatan`
aren't correctly rounded, and their rounding isn't documented, so C that
computes the true value to 100 bits and rounds it disagrees in the last
bit of about 2% of cases. Three cases survive a store to a double. In
each the original's last eleven bits are exactly half a double ulp
(`...CC00`, `...AC00`, `...6401`), so that one-ulp step crosses a
rounding boundary. None survives a store to a float (`fstp dword`), the usual
fate of a result in this float-based game. `_fmod`'s NaN payloads differ when y is a
NaN, for reasons inside its error dispatcher (`__CIfmod` matches). The
difftest rule is: the 80-bit result is within 1 ulp, no float differs,
the thunks equal the C, and the x87 stack is left as found.

Replays, OFF against ON: 3,000 frames with the pad script (four runs) and
3,000 of attract mode, **MATCH**. They prove little here. A trace shows
`__CIsin` called 3 times and `__CIcos` 9 times in the pad run, and the
other six never: the game's own math library does most of its
trigonometry. So for this group the differential test is the evidence.

Bugs the difftest caught on the way, each fixed and rerun:
- Converting a double at or above 2^63 to `uint64_t` gave wrong values
  for values near 2^64 under MSVC x86 `/arch:IA32`. The C now takes the
  significand from the double's bits.
- A double-double can't hold the denormal results under 2^-1022. sin and
  cos now return x and 1 below 2^-40, where that is exact.
- NaN arguments and fmod's -0: the first version returned the
  indefinite and -0 where the originals return the NaN and +0.

Timing, 2026-11-16 UTC: list 04:09, C and tests written 04:13 to 04:24,
first differential run 04:19 (8 of 8 failing on the bugs above), all
passing 04:27, replays matched 04:31. So 8 functions in 22 minutes,
about 22 per hour. That is slower than batch 1 because getting the last
bit right meant modelling the hardware rather than a contract.

**For the Switch.** Bit-exact replays through these routines are only
possible to within the hardware's own last bit, and only at float
precision in practice. A Switch build that uses newlib's `sin` reduces by
the true pi and would differ from the Xbox near multiples of pi by far
more. x87math.c is the closest portable model there is; keep it, not
libm, for these calls.
