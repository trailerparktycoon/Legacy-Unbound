# Troubleshooting

- [Game files](#game-files)
- [Starting the game](#starting-the-game)
- [Graphics and speed](#graphics-and-speed)
- [HD textures](#hd-textures)
- [Controllers](#controllers)
- [Saves](#saves)
- [Multiplayer](#multiplayer)

Not here? [Report a problem](../README.md#reporting-a-problem).

## Game files

### Why do I need my own copy of the game?

Legacy Unbound is only code. The levels, characters, sound, movies and the
game's own tables of numbers come from your disc. That's what keeps this
project legal to share.

### Why does it need my `default.xbe`?

It's the game's main file, and it holds those tables of numbers. The game reads
them each time it starts, which takes under a second. Nothing is kept or
shared.

### It says my game files are wrong

Only the US Xbox release works. Check that the disc image is a full copy of
your own US disc. For extracted files, the folder must contain `default.xbe`.

### I only have a `VIDEO_TS` folder

That isn't the game. A PC's DVD drive reads only the small video part of an
Xbox disc. The game is in a part that only an Xbox, or a drive made for dumping
Xbox discs, can read. Make the disc image that way.

### I moved my disc image, or want to use another

Choose **Game files**, on the launcher's home page or at the bottom of the
game's start screen. An image named `gdl.iso` next to the game, as older
versions needed, still works.

## Starting the game

### Windows says "Windows protected your PC"

The program isn't signed. Choose **More info**, then **Run anyway**.

### macOS says the app was "Not Opened"

The app isn't notarized by Apple. Follow step 3 of
[Play on a Mac](../README.md#play-on-a-mac).

### On the Switch, it doesn't start or closes at once

- Open the homebrew launcher by holding **R** while you start a game, not from
  the Album.
- Check that `/switch/gdl/disc/default.xbe`, or your disc image, is on the SD
  card.
- After an update, close the homebrew launcher fully (HOME, then X) first.

### My antivirus flags a DLL

A few scanners (Cynet, for example) flag the FFmpeg DLLs in the Windows
download, such as `avcodec-61.dll` and `swresample-5.dll`. It's a false
positive. They play the movies, and are unsigned builds of unmodified FFmpeg.

To be sure your copy is genuine, check the zip against `SHA256SUMS` on the
[Releases page](https://github.com/trailerparktycoon/Legacy-Unbound/releases).
Then allow the files in your scanner.

## Graphics and speed

### The game is slow or stutters

Under **Options > Graphics**, try these in order:

1. A lower **Resolution**.
2. **Anti Aliasing** off.
3. **Frame Rate** at 30 fps. This one needs a restart: change it on the title
   screen's page, then choose **Restart now** there.

### The resolution or anti-aliasing I want isn't offered

Each device offers what suits it:

- **Resolution** goes up to about twice your screen's height, and to 3x the
  original on the Switch. A bigger screen raises the limit.
- **Anti-aliasing** goes up to 2x on the Switch, 4x on Android and 8x on a
  computer.

### The movies don't play

They come from the `MOVIES` folder of your disc. Check that it's in your disc
image or your extracted files. On Windows, the FFmpeg `.dll` files from the zip
must be next to `gdl.exe`.

## HD textures

### The game looks the same

- On the launcher's **HD textures** page, check that the build finished and
  that **In the game** is **On**.
- Restart the game. It loads the pack only when it starts.
- Look in the game's log for `gdl: hd textures:` and the pack's path. It's
  there when a pack was loaded.

### Android: "Import pack" refuses my file

Pick the `hd-textures.gtp` the launcher built, not a zip or a folder. Make sure
the device has room for a copy of it.

### Android: I imported a pack and nothing changed

The game reads a pack only when it starts. On the title screen, open
**Options > Graphics** and choose **Restart now**. Going Home and back isn't
enough.

### Android: the game stutters with HD textures

The full 4x pack needs a lot of memory. Import the smaller one from **Build for
the Switch**. To replace a pack, press and hold the app's icon and choose
**Import HD textures**.

## Controllers

### The buttons, or their pictures, are the wrong way round

Buttons go by position: the bottom one is the Xbox's A, whatever its label.
Under **Options > Controls > Buttons**, **Pictures** changes the pictures, and
the lines above it change the buttons.

## Saves

### It says the save failed, or a character is missing

- **The save failed:** the drive or card is probably full. Free some space and save
  again. The save before it is still there.
- **One slot is empty or won't load:** its file is damaged, and no good copy of it is
  left. **Saves > Restore a backup** lists your older sets.
- **Every slot is empty:** the game may be using another folder, for example after you
  turned portable mode on or off. [The README](../README.md#settings-and-saves) lists
  where the saves are.

### I imported the wrong saves

Choose **Saves > Restore a backup**. It keeps the newest 10 sets that an
import, a download or a sync replaced.

### My code doesn't work on the other device

An upload code lasts 3 days or 10 downloads. A sync pairing code lasts 10
minutes and works once. For a new one, upload again, or choose **Sync > Pair
another device**.

## Multiplayer

### A LAN game doesn't find the host

- Check that everyone is on the same network and the same version.
- **Windows Firewall:** allow the game on private networks when it asks.
- **Mac:** allow the local network when it asks.
- Still nothing? Put the address on the host's screen in the joiner's
  `gdl.ini`:

  ```ini
  [net]
  address = 192.0.2.10
  ```

  On Android you can't reach that file. Host on the Android device instead, and
  put its address in the other device's `gdl.ini`.

### Host online and Join online are greyed out

`server = off` in `gdl.ini` turns online play off, and some builds have no
server built in. Set it under `[net]`:

```ini
[net]
server = legacy-unbound.duckdns.org:47475
```

On Android you can't reach that file, but online play is always on there.

### Joining online fails

The game says why:

- **No room has that code** or **That room isn't open:** check the code with
  the host. A room closes when its host leaves or is away for two minutes, and
  the next one has a new code.
- **The online server doesn't answer:** check your internet connection, and
  that everyone has the same server in `gdl.ini`. If Windows Firewall asks,
  allow the game on private networks.

### It says the host is on a different version

Update every device. Versions 0.9.10 and 0.9.11 play together, but not with older ones.

### My connection dropped during an online game

Choose **Join online** with the same room code within five minutes to
[take back your place](multiplayer.md#getting-back-in).

### My Switch went to sleep and dropped out

Sleep turns off the Switch's Wi-Fi, and after 20 seconds it drops out. Keep it
awake while you play together. Online, you can rejoin within five minutes.
