# Experiment: functional C on the boot path

"Functional C" is C that behaves like an original function without compiling to the same bytes.
This was a test, in November 2026, of whether it could stand in for functions the decomp hasn't
matched. The method worked, and the results are still used:

- `src/functional/crtstr/`: 19 string, sort and conversion routines of the Xbox C runtime.
- `src/functional/x87math/`: 8 maths routines, which every C build uses for `sin`, `cos` and
  `acos` ([determinism.md](determinism.md), "One maths library").

`-DGDL_FUNCTIONAL_C=ON` swaps both into the boot path ([boot.md](boot.md)). It is off by default.

## Result in short

- **All 27 functions pass** a test against the original code, and whole-game replays match frame
  for frame.
- **Speed:** about 35 functions an hour for the first group, about the same as matching. The maths
  took longer, at about 22.
- **When to use it:** only for functions a build really needs, each with a test and a replay.
  Matching replaces it later.
- **Most of all,** the C runtime routines the game calls must behave as the Xbox's, not as the
  platform's own.

## Method

1. **Read the x86** and write portable C from it. No C runtime source was used. Where the
   original's steps can be seen, such as the order in which a sort swaps, the C follows them.
2. **Swap it in.** `functions.txt` lists the functions. The boot generator cuts each from
   `gdlboot.exe` and binds it to `gdl_<name>` in `bind_win32.c`.
3. **Compare each function** with the original in the same process (ctest `boot_fctest`,
   `GDL_FCTEST=1`). It checks results, memory, and the order of comparisons, with about 500,000
   cases in half a second.
4. **Replay the game** with and without it (`replay_check.py` with two `--exe` paths).
5. **Plant a bug** to check the test. Changing one `>` to `>=` failed at the first case.

The test matters most for code a replay never reaches, which was 7 of the first 19.

## Pitfalls

1. **The platform's C library isn't the Xbox's.** `strncmp` and `wcscmp` return -1, 0 or 1,
   `_stricmp` depends on the locale, and `qsort`'s order of equal items depends on the algorithm. A
   game that uses those results plays differently.
2. **Float to integer.** `__ftol2` gives `0x8000000000000000` for NaN and anything too large. On
   arm64 the instruction clamps instead, and in C it is undefined.
3. **80-bit values.** Storing one to a double rounds it. None that mattered turned up.
4. **Registers.** Some routines take or return values in registers no C signature can describe, so
   the boot path needs small asm wrappers. The C builds don't.
5. **Code that jumps into another function.** `_strstr` jumps into the middle of `_strchr`. Replace
   such a group together.
6. **Shared globals.** Some routines read the C runtime's locale tables.
7. **`wchar_t`** is 2 bytes on the Xbox and 4 on most platforms. Use a 16-bit type.
8. **Don't hook a busy function.** `GDL_HOOK` on `__ftol2` made 600 frames take 10 minutes. Use
   `GDL_TRACE` or the test.

## The maths routines

`_sin`, `_cos`, `_acos`, `_fmod` and their `__CI` forms.

**The originals** use the x87's own instructions. Those reduce an angle by pi rounded to 66 bits,
not by pi, so a normal maths library gives different answers near multiples of pi.

**The C** does the same with ordinary doubles and integers, so it needs no 80-bit type.

100,000 cases for each, against the originals:

| Function | 80-bit results that differ | As a double | As a float |
| --- | --- | --- | --- |
| `_sin` | 1,709, by the last bit | 1 | 0 |
| `_cos` | 1,722, by the last bit | 2 | 0 |
| `_acos` | 2,101, by the last bit | 0 | 0 |
| `_fmod` | 0 | 0 | 0 |

The differences are the hardware's own rounding, which isn't documented. The game stores floats,
where nothing differs.

Few of these run in a replay, so the test is the evidence for them.
