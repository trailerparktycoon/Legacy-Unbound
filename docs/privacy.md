# Privacy

Your game files never leave your device. Legacy Unbound uses my server only when
you play online, upload or sync saves, or send a report.

It also contacts GitHub to look for a new release. To stop that, set `check = 0`
under `[update]` in `gdl.ini`. Making HD textures downloads the upscaler once.

## Online play

The server introduces players to each other, and passes their game traffic on
when they can't connect directly.

- **It passes on** controller presses, lobby messages, and the characters,
  options and game state that players' games share. It never sees game files.
- **It sees your IP address,** to connect you and to limit how often one
  address can make or join rooms.
- **It keeps nothing on disk.** Its logs hold only counts, never addresses or
  room codes.
- **Everyone in your room gets your IP address,** even when the server passes
  your traffic on. Play only with people you're happy to share it with.

## Uploaded saves and sync

**Upload saves**, **Download saves** and **Sync** send your save slots to the
server over HTTPS: character names, classes, levels, stats and items.
**Export saves** and **Import saves** never use the network.

- **They are stored encrypted** with your code or sync key, and the server
  stores neither.
- **Anyone with your code or key can download them,** so keep it to yourself.
- **Your IP address** is used only in memory, to limit abuse.

| | Deleted from the server |
| --- | --- |
| Saves uploaded with a code | After 3 days or 10 downloads, or when you choose **Delete from server** |
| Synced saves | 90 days after the last sync, or when you choose **Turn off sync** |

Encrypted copies can stay in server backups for up to 3 more weeks.

## Problem reports

A report is sent only when you choose **Report a problem** and confirm it. The
screen before sending lists every file in it.

**A report holds:**

- your description
- the game's log and the run's exit notes
- the newest crash and desync reports
- the online play statistics
- your `gdl.ini`, without your sync key
- the version, platform, system version and graphics card

Your home folder and user name are replaced with `<home>`, and the server blanks
sync keys and save codes before storing it.

**It can hold** room codes, and the IP addresses of people you played with.

**It never holds** your sync key, saves, game files, disc data or HD textures.

Reports are kept for at most 30 days, server backups included. Only I can read
them, and I never make them public. The server uses your IP address only in
memory, to limit how many reports one address can send.

[report.md](report.md) has the technical details.
