# Cross-save: moving saves between devices

[saves.md](saves.md) is the player's guide. This page is how it works.

Saves are the same bytes on every platform. There are eight slots, each a folder in the
user folder: `U/0000000000<3s>/` with `Game.xsv` (a 20-byte SHA-1 and the game's
0x2A74-byte record) and `SaveMeta.xbx` (the name). Cross-save moves all eight as one
`.lus` file.

- [Where](#where) the pages are
- [Export, import, backups](#export-import-backups)
- [The .lus format](#the-lus-format)
- [Between versions](#between-versions)
- [Online: a one-off code](#online-a-one-off-code) and
  [a sync key](#online-a-sync-key)
- [Tests](#tests)

## Where

- **The start screen's Saves** (`src/game/net_screen.c`): Export, Import, Restore a
  backup, Upload, Download and Sync, all usable with a pad.
- **The launcher's Play page:** the same pages (`launcher/ui_saves.c`), and Open saves
  folder.
- **Without a window:** `gdl-launcher --cli saves ...` (status, export, import, upload,
  download, delete, sync-on, join, sync, push, sync-off).

An import is refused during a netplay session.

## Export, import, backups

- **Export** writes `saves-YYYYMMDD-HHMMSS.lus` into the user folder.
- **Import** lists the `.lus` files there and, on a computer, in `~/Downloads`. It shows
  this device's slots beside the file's, and marks the ones that differ or are newer
  here. **Replace all** makes every slot the file's, empty ones too.
- **Restore a backup** lists the backups and works the same way.

**A press or a click counts only for a page that has been drawn,** so a double click on a
file can't answer **Replace all** before the question shows.

**Every import backs up first,** to `<user>/backups/`, which keeps the newest ten. If the
newest one already holds the same saves, it is used again. If the backup can't be written,
or there is no room for the new saves, nothing changes. If a slot can't be written, the old
saves are put back.

**Only the slots that differ are written,** and those whose file is damaged. A slot the
import empties moves to `<folder>.removed`.

The game writes slots with its crash-safe save code ([xapi.md](xapi.md), "save"), so its
menus see the change at once. The launcher writes the same files the same way.

**Android:** exported files stay in the app's internal folder, which file managers can't
reach. Use Upload and Download, or Sync.

## The .lus format

All little-endian (`include/gdl_savebundle.h`):

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | `LUSV` |
| 4 | 2 | version, 1 |
| 6 | 1 | records that follow, 0 to 8 |
| 7 | 1 | flags: bit 0, the options are included (never set yet: saves only); other bits 0 |
| 8 | 4 | FNV-1a (32-bit) of everything after these 16 bytes |
| 12 | 4 | zero |
| 16 | 32 | the options (`T/GameOptions.opt`), zero without bit 0 |
| 48 | 8 x 8 | each slot's last save, Unix seconds; 0 unknown and for an empty slot |
| 112 | n x 10,884 | character records (`include/gdl_charrec.h`, the netplay record): seat 0, the slot, each slot once |

A file is refused, with nothing changed, if anything about it is wrong: its size, magic,
version, checksum, flags or padding, or a record that is damaged or in a slot twice.

Every record goes through `gdl_char_unpack`, which limits it to what the game can
produce, as in a netplay session. A save the game wrote passes unchanged.

## Between versions

The format and the service are the same since 0.9.6, so any two versions can swap saves.
But 0.9.6 to 0.9.8 cut two things in every set they read or write: a world's crystals to
99, when most worlds ask for 100 to 250, and Medium or High vibration to Low
(`gdl_char_cut_098` has these and what no player sees).

| Saves go | What arrives |
| --- | --- |
| from 0.9.9 to 0.9.9 | the same bytes |
| from or to 0.9.6 to 0.9.8 | a cut copy; the sender's own files stay whole |

Devices that [sync](#online-a-sync-key) put a cut copy right once they are updated, if
nothing was saved on it. `gdl_lus_hash_098` gives the hash those versions made of a set,
so `gdl_sync_decide` can tell a cut copy from a change:

- **The server has a cut copy of this device's saves:** upload.
- **This device has a cut copy of the server's:** download, with a backup first.

Saves made on a cut copy count as a change like any other, so the other devices take
them. Their backups keep the whole ones.

## Online: a one-off code

This uses the report service (`server/report/sync.go`). The requests are in
`src/report/sync_net.c`. `[sync] url` or `GDL_SYNC_URL` changes the address, and `off`
never connects.

- **Upload saves** sends the `.lus` and shows a code, such as `K7QM-3XRA`. **Delete from
  server** (X) removes it.
- **Download saves** takes the code, then shows the import page and makes the same
  backup. Case and dashes don't matter, and O counts as 0, I and L as 1.
- **A code lasts** 72 hours or 10 downloads.
- **Privacy:** the saves are encrypted (AES-256-GCM) with a key made from the code by a
  slow hash (PBKDF2, 100,000 rounds: `server/report/slowhash.go`). The server never stores
  the code, so it can't read them.

## Online: a sync key

**Saves > Sync** keeps devices in step (`launcher/saves_sync.c`).

- **Turn on sync** makes a random 20-symbol key, keeps it in `gdl.ini` (`[sync] key`),
  sends the saves and shows a **pairing code**. The code works once, within 10 minutes.
  Cancel leaves sync off, with nothing on the server.
- **Join sync** on another device takes the pairing code, or the key itself with X. If
  that device has other saves, it asks which to keep. A typed key with no saves on the
  server is refused, and nothing is sent or kept. The page keeps what was typed, to correct.
- **Turn off sync** deletes the server's copy and forgets the key here.

**When it syncs.** The game downloads while the start screen shows, and uploads when it
exits if the saves changed. **Sync now** does both.

**Which way.** `<user>/sync-state.txt` holds the server's revision at the last sync, a hash
of the saves then, and a tag that says which key it is about. `gdl_sync_decide` compares both
sides with it:

| What changed | What happens |
| --- | --- |
| Neither | nothing |
| Only this device | upload |
| Only the server | download, with a backup first |
| Both | ask: **Keep this device's**, **Use the other device's**, or **Decide later** |
| This device had saves and has none now | ask: its folder may be lost, not emptied |
| The server had saves and has none now | ask |
| A character's newest save here can't be read (or only the copy of the one before), and the server has that slot | ask, until you pick |
| None of the server's characters is here any more, only new ones | ask |
| Only this device, with a character less than the server has, or one with less experience | upload; the server's set goes to backups here first |
| The server's saves are older than the last sync (put back from a backup) | ask |
| The state file is missing, damaged or another key's | ask, unless both sides hold the same saves |

The set you don't keep goes to backups. At exit nothing is downloaded or asked: that
waits for the next start.

**No silent overwrites.** An upload names the revision it replaces (`If-Match`). If
another device got there first, the server refuses it.

A key's saves last 90 days from the last sync. If the server no longer has the key, sync
turns off here with a note. Only the service's own words ("no saves for that sync key") do
that: a Wi-Fi sign-in page, a proxy or another server's 404 is a failed sync, and the key
stays.

**Closed half way.** Before a download replaces anything, the state file says this device
holds neither side's saves, so the next sync asks instead of uploading half a set. Joining
keeps the key only once the server says it has saves, so a key typed wrong isn't made anew.

If `gdl.ini` can't be written, turning sync on or joining fails and sync stays off.
Turning it off still works, and the key left in `gdl.ini` doesn't send the saves again.

## Limits

They are in `server/report/sync.go` (`DefaultSyncLimits`), and most are flags of
`gdl-report`.

- **From one address:** 5 uploads or new sync keys an hour and 20 a day, and 10 wrong
  codes an hour, then an hour's wait.
- **For one sync key:** 30 uploads and 60 downloads a day. An upload over an older revision
  counts as a download: the server's saves come back with the refusal.
- **At once:** 200 saves files coming in and 200 going out, 4 each way for one address.
  Past that the answer is 503, "busy, try again in a minute". The slow hash runs one at a
  time, with 16 codes waiting at most, and takes at most half of the service's CPU.
- **In all:** 2,000 one-off uploads a day, 500 MB of them stored, and 1 GB of sync keys'
  saves.

An upload is counted when it starts. One that is refused for its key, its revision or a
limit is refused before its saves are read.

## Tests

| Test | Checks |
| --- | --- |
| `xapi_savebundle` (ctest) | the format, damaged files refused, records limited, imports that fail at each step or have no room, and the backups kept |
| `launcher_sync_stays_off` (ctest) | sync stays off after Cancel or with a `gdl.ini` that can't be written, and a save made during an upload goes up next |
| `report_sync` (ctest) | typed codes and keys, the state file cut or damaged anywhere, and every case of the decision |
| `launcher_saves_sync` (ctest) | whole syncs on made-up devices, against a service in memory: joining, both sides changed, lost answers, damaged saves, turning off |
| `launcher_sync_safety` (ctest) | the steps against a service in memory: saves lost or damaged, answers that aren't the service's, the app closed half way, then random days with three devices |
| `launcher_ui_saves` (ctest) | the Saves pages by button, key and click: what each step asks, replaces and backs up |
| `launcher_sync_e2e` (ctest, needs Go) | three made-up devices against the real service: upload, download, pairing, devices updated from 0.9.8, both sides changed, turning off, and the backups; saves arrive byte for byte |
| `launcher_sync_e2e_mock` (ctest) | the same against `tools/scripts/mock_report_server.py`, without Go |
| `launcher_sync_join` (ctest) | a mistyped sync key, or one that can't be looked up, changes nothing here or on the server, and the page keeps what was typed |
| `launcher_saves_words` (ctest) | the words on each page ([screen-tour.md](screen-tour.md), "The Saves pages") |
| `server/loadtest/report` (by hand) | the service's memory while thousands of slow uploads come in at once |
| `launcher_saves_first_press` (ctest) | a press or a click made before a page shows answers nothing there, and what is typed all arrives |
| `netcheck.py`, `sync` | the game's own sync on every platform, between two folders |

Run the end-to-end test by hand with `python tools/scripts/sync_e2e.py` (`--mock` for
the stand-in).
