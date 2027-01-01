# Saves from earlier versions

Every build must load the saves and settings of every released version. CI checks it with
files that each release's own source made.

- [What is checked](#what-is-checked)
- [After a release](#after-a-release): add its files
- [When the check fails](#when-the-check-fails)
- [How the files are made](#how-the-files-are-made)
- [What has changed](#what-has-changed) between versions

## What is checked

`old_saves` (ctest) loads every release's files with the game's own save code. It takes
about a second, needs no disc and opens no window.

| A release's files | What must hold |
| --- | --- |
| Saves made alone, as an online game's host, and as a guest | the character select lists them, and every character and option is as it was saved |
| Each of those folders, taken into an online game | the same, nothing is cut, and a save reaches the disk |
| Each of those folders, exported and imported | the same characters on the other device |
| The release's own `.lus` file, backup and `sync-state.txt` | they load, and the next sync does the right thing |
| A save that was cut off | the copy from before it loads (`.bak`, `<folder>.old`) |
| `gdl.ini` from the PC, Mac, Switch and Android builds, new and with every setting changed | every setting keeps its value, in the file too, and does what it did in that release |

- **Platforms:** a save is the same bytes on all of them, so one set covers them. The
  settings differ, so each platform's are read by that platform's settings code.
- **In the real game:** `gamecheck.py` loads the same saves in the built game, in CI and in
  the release gate ([statehash.md](statehash.md), "Real rules").

## After a release

Once the release's tag is there, on the Mac or Linux:

```sh
python3 tools/scripts/old_saves.py make v0.9.9
```

It takes about a minute and needs no disc. Commit the file it writes,
`src/platform/tests/old_saves/v0.9.9.txt`. That is all: the check finds it by itself.

If it is forgotten, CI fails as soon as `CHANGELOG.md` has a heading for the version after.

## When the check fails

A line names the releases, the folder, how it was loaded, and what is wrong:

```
old_saves: v0.9.0 to v0.9.5, alone: host: the game, slot 3: 4 bytes are not as saved, the first at 0x81A: 63, not FA
```

The offset is in the character's record, `struct P_SAVE` in the decomp's
`include/shared/player.h`.

- **Fix the build, never the files.** They are what players have.
- **A setting that changes on purpose** gets a line in `CHANGES` in `old_saves.py`, with the
  reason.
- **A new setting** needs a second value in `old_choices` in
  `src/platform/tests/old_saves/settings.c`, or the check doesn't know how to change it.
- **To see it in the game,** write a release's files out and point `GDL_USER_DIR` at a
  folder:

  ```sh
  python3 tools/scripts/old_saves.py lay build/old-saves v0.9.8
  ```

## How the files are made

`make` takes the release's source and its decomp from git, adds a small program to its
build, and plays with it. So the release's own code writes every byte: the game's save code,
the online store, the saves files and the settings.

| Folder | What `play.c` does there |
| --- | --- |
| `alone` | saves three characters, starts again, plays one on, saves over it and makes a new one; from 0.9.6 also exports them and notes a sync |
| `host`, `guest` | the same three in an online game of two: plays one on and makes a new one |
| `taken` | from 0.9.6: imports the host's saves over `alone`'s |
| `settings` | `gdl.ini` from a first start and with every setting changed, and what that build makes of them (`settings.c`) |

The characters are made up (`characters.c`), so the files hold no player's save and nothing
from the disc. One of them has a value of its own in every field.

A `<version>.txt` holds only what differs from the versions before it. `old_saves.py`
describes the format. `make --check` makes every release's files again and compares, which
takes about a minute.

## What has changed

| File | Versions |
| --- | --- |
| `Game.xsv`, `SaveMeta.xbx`, `GameOptions.opt` | the same format since 0.9.0 |
| `.lus` files, `backups/`, `sync-state.txt` | since 0.9.6, the same format |
| `gdl.ini` | its version is 7 up to 0.9.5 and 8 from 0.9.6; settings were added in 0.9.5 and 0.9.6 |

- 0.9.3 dropped `[update] mode`: the update page asks instead.
- Android's `[controller] glyphs` goes from `xbox` to `auto` in a file from before 0.9.6.
- Up to 0.9.8, online games and saves files cut some of a character's crystals
  ([cross-save.md](cross-save.md), "Between versions"). The files show it, and the check
  expects it.
