# File safety

What the game and the launcher do when a file is damaged, cut short or missing, the
storage is full, or the app closes half way. Read this before changing code that reads
or writes a player's files.

- [Rules](#rules)
- [Saves](#saves)
- [The other files](#the-other-files)
- [Names left beside a file](#names-left-beside-a-file)
- [Tests](#tests)
- [Fuzzing](#fuzzing)
- [Known gaps](#known-gaps)

## Rules

1. **A player's save is never the price of an error.** Write the new one whole first,
   then let it take the old one's place.
2. **Replace whole files.** Use `gdl_save_put` (`include/gdl_savebundle.h`): it writes
   `<name>.tmp`, flushes it to the disk, and swaps it in with two renames. Look at every
   result, `fclose` too: a full disk often shows up only there.
3. **Check before changing anything.** An import, an update or a pack is read to its end
   first, so a bad one is refused with nothing touched.
4. **Trust no number in a file.** Check each length, count and offset against the file's
   real size before using it.
5. **Say what to do.** "It's cut short. Copy it again" helps; "error 3" doesn't. Use the
   same words on every platform.

## Saves

This is about how a save reaches the disk. Its format is in [xapi.md](xapi.md#save).

| What goes wrong | What the player has after |
| --- | --- |
| The storage is full during a save | the save before it; the game says the save failed |
| The app closes, or the power goes, during a save | the save before it, or the new one if it was whole |
| `Game.xsv` is damaged | the newest whole copy beside it, which the log names |
| `Game.xsv` is damaged and there is no whole copy | that slot can't be loaded; the other slots work |
| An import's file is damaged, or from a newer version | everything as it was, and why |
| The storage is too full for an import or its backup | everything as it was: "Free some space, then try again." |
| A slot can't be written in an import | the old saves, put back |
| Online, your character can't be written here | words on the screen for six seconds |

**An import** writes only the slots that differ, or whose file is damaged. It keeps a
backup first. The newest ten stay, and one that already holds the same saves is used
again, so trying an import many times doesn't push the older ones out.

**A slot an import empties** moves to `<folder>.removed`, so it can be put back by hand.

## The other files

| File | Damaged or cut short | More |
| --- | --- | --- |
| Disc image | refused before the game starts, with the reason and what to do | [troubleshooting.md](troubleshooting.md) |
| Disc pulled out in a game | back to the start screen, which says so | [xapi.md](xapi.md#file) |
| `gdl.ini` | missing settings come from `gdl.ini.bak`, the sync key too | [pc-settings.md](pc-settings.md) |
| `sync-state.txt` | the next sync asks which saves to keep | [cross-save.md](cross-save.md) |
| HD texture pack | the damaged textures are left out, and the game's own are drawn | [hd-textures.md](hd-textures.md) |
| Update | a damaged download is refused, and the next start offers it again | [updater.md](updater.md) |
| Problem report | sent without the part that can't be read; never with the sync key | [report.md](report.md) |

## Names left beside a file

| Name | What it is |
| --- | --- |
| `<name>.tmp` | a file being written. Used only if the file itself is missing and this one is whole |
| `<name>.bak` | the version before |
| `<name>.damaged` | a damaged file, set aside when a new one took its place |
| `<folder>.removed` | a save slot an import emptied |
| `<folder>.old` | left by 0.9.8 and older: the slot as it was before a save. Read if nothing newer is whole |
| `gdl.ini.damaged` | what was left of a damaged `gdl.ini`. It may hold the sync key: don't share it |

## Tests

All of these run in `ctest`, on small files the tests make up.

| Test | Checks |
| --- | --- |
| `xapi_save_safety` | a save on a disk that fills up at every size, the game closed after every step, and every mix of damaged copies |
| `xapi_savebundle`, `launcher_sync_safety` | imports and sync that fail or stop at each slot |
| `xapi_file_dir`, `xapi_file_image`, `xapi_xiso` | disc files cut short, looping folders, long paths |
| `platform_disc_pick` | each reason a disc image is refused |
| `platform_config` | `gdl.ini` cut at each byte, and a full disk |
| `texpack`, `texpack_disc_damaged`, `launcher_texpack_whole` | damaged packs, and builds that run out of space |
| `update_core`, `update_e2e_linux`, `launcher_zip` | damaged downloads and archives |
| `launcher_copy`, `launcher_portable_e2e` | portable mode's copy, stopped or failing at each step |

A full disk is a limit on how large a file may grow (`RLIMIT_FSIZE`), and a closed game
is a child process that ends there. Both need Linux or a Mac.

## Fuzzing

```
sh tools/scripts/filefuzz/filefuzz.sh <target>      one target, 60 seconds
sh tools/scripts/filefuzz/filefuzz.sh all 600       every target, ten minutes each
```

It needs Linux or WSL, and clang (gcc works, more slowly). Each run is under
AddressSanitizer and UBSan, and makes its own small seeds, so no game files are needed.
A finding stays in `scratch/filefuzz/<target>/`; `run <file>` there repeats it.

| Target | Reads |
| --- | --- |
| `slot` | a save slot's folder: `Game.xsv`, its copies and `SaveMeta.xbx` |
| `lus` | a `.lus` saves file |
| `sync` | the sync state, typed codes, and any answer from the server |
| `xiso`, `disccheck` | a disc image, and the picker's check of any file |
| `xbe` | `default.xbe`, and the tables the game takes from it |
| `bindings` | the key and button lists |
| `texpack`, `texdisc` | an HD texture pack, and the disc as the pack builder reads it |
| `lczip` | the Windows update's zip |
| `report` | a problem report made from any text |

**To add one,** write `fuzz_<name>.c` there. Its `SOURCES`, `FLAGS` and `LIBS` lines say
what to build it with. Check more than "it didn't crash": what must still be true after
any input?

## Known gaps

- An import closed half way leaves some slots new and some old. The backup from before it
  is there, under **Restore a backup**, but nothing says so at the next start.
- The game is told the storage has 1 GiB free, always, so its own "not enough space"
  page never shows. A full disk is caught at the write.
- With the start screen off (`start_screen = 0`), a disc that is pulled out ends in the
  game's own message box, which only closes with the game.
