# Saves guide

Saves are the same on every platform, so you can carry on with your characters
on another device. All eight save slots move together.
[The README](../README.md#settings-and-saves) lists where each platform keeps
them.

Everything here is under **Saves** on the game's start screen. The launcher's
Play page has **Export saves**, **Import saves** and **Restore a backup**;
**Back** from any of them shows the rest.

**Update the game on every device first.** Versions 0.9.6 to 0.9.8 cut a
world's crystals to 99, and turn vibration down to Low, in any saves they send
or receive.

## Move saves with a code

1. On the first device, choose **Upload saves**. You get an 8-character code.
2. On the other device, choose **Download saves** and enter it.

The code works for 3 days or 10 downloads, whichever comes first. **Delete
from server** ends it sooner.

## Keep devices in step with sync

1. On the first device, choose **Sync > Turn on sync**. It shows a pairing
   code, which works once, for 10 minutes.
2. On the other device, choose **Sync > Join sync** and enter it.

From then on, your saves are fetched when the start screen opens and sent when
the game closes. If both devices have changed, the game shows both sets and
asks which to keep.

To add another device later, choose **Sync > Pair another device**.

## Move saves with a file

1. Choose **Export saves**. It writes a `.lus` file to your settings folder.
2. Copy the file to the other device's settings folder. On a computer,
   Downloads works too.
3. Choose **Import saves** there.

On Android, exported files can't be copied off the device. Use a code or sync.

## Restore a backup

A download, an import or a sync replaces all eight slots. Before a download or
an import, the game shows you both sets.

The saves it replaces are backed up first, and the newest 10 backups are kept.
**Restore a backup** puts one back.

## Portable mode

Portable mode keeps your settings, saves, HD textures and logs in a `user-data`
folder next to the game. You can then copy the whole game to a USB stick or
another drive. It works on Windows, Linux, the Steam Deck and the Mac, and is
off unless you turn it on. The Switch always keeps everything in `/switch/gdl/`.

**In the launcher,** open **Graphics**:

- **Keep files with the game** turns it on and copies your files across.
- **Use the user folder** turns it off and copies them back.

The old folder is always left as it was. Close the game first. If anything can't be
copied (the drive is full, a file can't be read), nothing is switched and the launcher
says which file and what to do; try again after that.

If the new folder already has saves of its own, those are used. The ones you used until
then are left there as a `.lus` file: **Import saves** on the launcher's Play page brings
them in. If it has settings but no saves, only your saves are copied.

**By hand,** put an empty file named `portable.txt`:

- next to `gdl.exe` on Windows, or `gdl` on Linux
- on a Mac, in the folder that holds `Legacy Unbound.app`, never inside the app

The game then starts with an empty `user-data`. To keep your saves, copy your
old folder's contents into it first. Delete `portable.txt` to go back.

The game's folder has to be one you can write to, so not `Program Files`.
Updates never touch `portable.txt` or `user-data`.

## More

- [What the server can see](privacy.md#uploaded-saves-and-sync)
- How it works inside: [cross-save.md](cross-save.md)
