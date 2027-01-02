# Online play: rooms and the relay server

Consoles on different networks play together through a small server: the
host makes a **room** there and gets a six-letter **code**, the others
join with the code. Each link between two consoles (the host and each
joiner) first tries a **direct** path, punched through both routers; where
none opens in 3 seconds, that link's packets go through the server
(**relayed**). On top of it the game is the same as a LAN game
(docs/netplay.md): rollback (docs/rollback.md), protocol 5's packets, each
player's own characters, host migration, the desync check. Joiners also punch to each other, for the
pads they send each other (docs/netplay.md, "The mesh"); those go only
over a direct path.

## Playing

The game uses the project's public server,
`legacy-unbound.duckdns.org:47475` (or its backup name,
`legacy-unbound.webredirect.org`; Servers, below), with nothing to set. To use another,
set it under `[net]` in gdl.ini: host:port, a DNS name or an IPv4 address
(the port is 47475 when left out; a name is looked up when online play
starts).

```ini
[net]
server = your.server.example:47475
```

`server = off` (or empty) turns online play off. `GDL_NET_SERVER`
overrides the file. The default is `GDL_DEFAULT_SERVER` in
`include/gdl_server.h`, for a build with another server as its own.
gdl.ini files from before settings version 5 had the server written out
empty, the old default; a load turns that into the project's server once.

### Servers

`server` may name several servers by commas (`a.example,b.example:47475`),
tried in turn; and `server` set to the build's default means the build's
whole list, `GDL_DEFAULT_SERVERS` in `include/gdl_server.h`:
`legacy-unbound.duckdns.org`, then `legacy-unbound.webredirect.org`, the
same machine by a backup name at another DNS provider (Dynu), for when
DuckDNS is down. So a later build's names reach every gdl.ini that has the
default written out. A server that sends nothing back
within 3 seconds (its name doesn't resolve, or it doesn't answer) gives
way to the next; a joiner whose code one server doesn't know asks the next
too (the host may be on it). The server that gave a room is written to
`online_server.txt` beside gdl.ini and tried first next time, so a host
back from a game, and its players, find the room where it was. With one
server none of this changes anything: it gets the whole 10 seconds.

The public server sees players' IP addresses only to connect them, keeps
no addresses on disk, and logs only counts (The server, below).

The start screen offers **Host online** and **Join online** under the
LAN choices. The host's lobby shows the room code; the others choose Join
online and type it on the keyboard, or pick each letter with the pad (up
and down change the letter, left and right move, A joins). Typed letters
are only letters there, though the keyboard's T, G, F and H are also
player 1's D-pad: a typed T stays T (LU #11; `include/gdl_room_keys.h`,
ctest `platform_room_keys`). Keys with Alt, or with Ctrl or Cmd other than
V for pasting, pass through, so Alt+Enter still toggles fullscreen. Codes use 31
letters and numbers without the ones that read alike (no I, L, O, 0 or
1). A code no room has, an old invite link's too, comes back to the code
page, which says so, with the code still in it. Everything else that stops a
game from starting says why on a page of its own (ctest `start_screen`).
Everything else is as on a LAN: the host starts with START once the others
are in, and plays from its saves.

The lobby's player cards say how each player is connected: "direct",
"relayed", or "connecting" while the punch is still trying.

### Room settings

The host's room settings (docs/netplay.md, "Room settings") go to the
server too, in a SETTINGS packet it echoes: whether the room is listed
(Who can join: Anyone), closed to newcomers, how many players it takes,
the difficulty and shots it plays (for the list only; the consoles agree
them themselves) and its name. A room starts private, open and for four
until its host says otherwise. The server refuses a joiner past the most
players ("room full") and, in a closed room, any joiner whose place isn't
kept for its address ("closed", ERROR 12). The host sends them again when
its game starts (the list then says "In a game") and when it is back in
its lobby. A server from before them never echoes; the host stops after
ten tries a second apart, and its own checks still hold.

### Finding a game

**Find a game** on the start screen lists the public rooms of the same
version on the server: each row says the room's name, its players out of
its most, the difficulty and shots, and whether it is open, full, closed or
in a game, and about how long a round trip to its host takes ("about
80 ms", with the lobby's signal bars). Open rooms come first, the closest
of them first (by bars, so a few ms don't move a room), then the fullest.
Up and down pick one (the pick stays on its room as the list reorders), A
(B on the Switch) joins it as Join online would with its code, Y (X on
the Switch) joins the first open one (quick join, so the closest), X (Y)
asks again, B (A) goes back. The list asks again every five seconds by
itself.

The estimate is the host's round trip to the server plus this console's,
which is the relayed path; a direct path (punch-through) is usually
shorter. The host measures its own from the server's answers (its CREATE,
and the lobby's keepalives; the least of the last four, as an answer can
come late but never early) and tells the server in its SETTINGS and every
KEEPALIVE. The console finding a game measures its own from its LISTs'
answers (the least so far). It asks for the estimates with a byte after
the LIST's first entry, and the server answers ROOMS_PING, each entry
with the host's round trip. A server from before it ignores the byte and
answers ROOMS: the list then shows no estimates. A host from before it
never says, and its row shows none. No address or region is ever shown,
and the answer is still no larger than the LIST.

Nothing in the list was typed by a player: a room's name is two words
from two fixed lists and a number (`netw_room_name`, net_wire.c), and the
list carries no player names, characters or addresses. A host who wants
strangers out keeps the room private (the default), closes it, or removes
a player (docs/netplay.md).

Headless, `GDL_NET=join-online` with `GDL_NET_ROOM=any` is quick join: the
first open public room within 10 seconds.

Headless and in tests: `GDL_NET=host-online` or `GDL_NET=join-online` with
`GDL_NET_ROOM=<code>`, and `GDL_NET_SERVER=host:port`. The host logs
`room code XXXXXX`.

### Invite links

An online host's lobby has **Invite friends** on the right shoulder button (RB,
R on the Switch, `S` on a keyboard). It shows the room's code, its invite link,
and the link as a QR code for a phone's camera (`invite_panel` in
launcher/ui_net.c). What else it offers depends on the device:

| Device | Invite friends |
| --- | --- |
| PC, Mac, Linux, Steam Deck | **A** copies the link. Ctrl+C (Cmd+C on a Mac) copies it anywhere in the lobby |
| Android | **A** opens Android's share menu, **Y** copies the link |
| Switch | the QR code alone: homebrew has no clipboard and no share menu. Scan it, and send the page from the phone |

The link is `https://legacy-unbound.duckdns.org/join/K7QX2M`: a small page
(server/report/join.go, behind the same Caddy as problem reports) with the code
in large letters and an **Open in Legacy Unbound** button, which opens
`legacy-unbound://join/K7QX2M`.

**On the PC, Mac and Linux** the launcher is the system's handler for that
scheme. It starts the game straight into the room (`GDL_NET=join-online`,
`GDL_NET_ROOM=K7QX2M`, which last one session as the start screen's own join
does). If the room is gone, full or closed, the game says why and goes to its
start screen.

- Windows: the launcher of a release registers itself per user under
  `HKEY_CURRENT_USER\Software\Classes\legacy-unbound` each time its window
  opens and the handler is another launcher or none (a moved install).
- Linux and the Steam Deck: the same, as a hidden
  `~/.local/share/applications/legacy-unbound-invite.desktop` made the
  handler with `xdg-mime`. Links open from Desktop Mode's browser; Game
  Mode has none.
- macOS: the app's Info.plist claims the scheme (package_macos.py), and
  macOS registers it once the app has been opened. The link reaches the
  launcher as an SDL drop event (SDL's Cocoa GetURL handler).
- A dev build registers only with `gdl-launcher --cli links on` (and
  `off`; `--cli links` says which launcher has it). `GDL_NO_LINKS=1` stops
  a release from registering.

**On Android** the app opens the link itself and fills the room in under Join
online; the player chooses **Join** ([android.md](android.md), "Invite links").
A game or a lobby in progress is left as it is.

**On the Switch** nothing can open a link. The player types the code.

**Join online** also takes a pasted code, link or page address: Ctrl+V, or **Y**
on a pad (**X** with Switch pictures) wherever there is a clipboard.

Only a link of exactly the shape `legacy-unbound://join/` and six code
letters (and at most one `/` after) is used, case aside
(include/gdl_invite.h, ctest `platform_invite`, `launcher_invite*` and
`android_invite`); anything else opens the launcher's window, or a box on
Android, with "That invite link isn't right". Nothing else from a link reaches
the game. The page checks the code the same way, answers 404 for anything
else, runs no script but its own (by hash, in its Content-Security-Policy),
and stores and logs nothing; it works while problem reports are switched off.

There is a link only when the game's server is the build's own
(`GDL_DEFAULT_SERVER`): the page and a friend's game both mean that one.
Against another server the panel and Ctrl+C give the bare code with no QR
code, and the Switch has no panel. A build with its own server changes
`GDL_INVITE_WEB` in include/gdl_invite.h with `GDL_DEFAULT_SERVER`.

## The server

`server/` is the server, in Go with the standard library only:

```powershell
cd server
go build -o gdl-relay.exe .
.\gdl-relay.exe                         # serves on UDP 47475
.\gdl-relay.exe -listen 127.0.0.1:47475 # this machine only
.\gdl-relay.exe -status host:47475      # ask a running server for its counts and build id
.\gdl-relay.exe -version                # this build's version and build id
```

`go test ./...` covers the codes, the room settings and the list
(settings_test.go: only the host's, the most players, a closed room and a
kept place, the list's order, paging, builds and its rate), a room's life (create, join, full, wrong
build, unknown code, leave, the host leaving), rejoining (a kept place,
one past `-rejoin-for`, a room with only kept places free, a removed
address from any port, a host moving with its local address), the relay (only between
members, never back to the sender, nothing over 1,200 bytes of game
packet), expiry, keepalives moving a member whose port changed, the
per-address limits and those for a public server (limits_test.go), a
reconnect's introductions (REINTRO), host migration (migrate_test.go: PROMOTE, a
hostless room's 30 seconds, the moved host's duties, REINTRO between
joiners, and version 1 consoles getting what they got before), who may
take a place with the room's key and what a forged address can't do
(takeover_test.go), the cookies,
that no answer is larger than its request, and a run over real sockets;
the fuzz tests run their seeds as tests (fuzzing, below). `python
tools/ci.py` runs gofmt, go vet and go test (step `server`, on the Mac in CI; skipped when Go
isn't installed).

- **Rooms** live in memory only: a restart forgets them. A room closes
  when its host leaves (or goes quiet; in a version 2 game, 30 seconds
  later unless another member takes its place, "Host migration" below) and after two minutes with nothing
  from anyone; a member silent for two minutes is dropped. Consoles send a
  keepalive every 15 seconds (every 3 while a link is lost).
- **Rejoining** (docs/netplay.md): a joiner its host dropped (DROP) or
  that left (LEAVE) keeps its place for `-rejoin-for` (5 minutes; 0 keeps
  none), so joining again by the code makes it the same player. It is kept
  for that console: its public address and the address on its own network
  that its JOIN gave, so two consoles in one house keep a place each. (A
  JOIN without the second counts as any console in the house.) A kept place
  is a preference, not a lock: when no other place is free a newcomer takes
  it, so a room never looks full while it has room.

  A LEAVE doesn't say why: a console sends it when its player chose to
  leave, and also after "Connection lost", when the game still holds the
  seat. So the place is kept either way, unless the host's DROP says that
  its game keeps the seat for nobody: its player left on purpose, or was
  the host and another player took over. Then the place is anyone's again. An
  older host doesn't say, and someone who left its game on purpose gets
  another place in it only after `-rejoin-for`.

  A joiner gets the first free place of these:

  1. the one kept for it;
  2. in a closed room, one kept for another console at its public address:
     itself, perhaps, with a new address on its own network. The game lets
     nobody but that player in there;
  3. one kept for nobody and not played at in the game under way (SETTINGS'
     in-game flag): every version of the game takes a newcomer there;
  4. one kept for nobody;
  5. one kept for another console at its public address, as in 2;
  6. the one whose keeping ends first.

  Of several that fit it gets the lowest, but in a game place 0 last: that is
  the first host's, which the game gives to somebody else only when every
  console in it has 0.9.10 or newer.

  A member that stayed under 30 seconds (one the game turned away) uses up
  no place, and the place is kept again for the player it was kept for
  before, until the same time. A console the server itself gives up on (120 s
  of silence) is treated the same, in case its host's DROP was lost.

  Once the game has moved to another host, SETTINGS' takes-newcomers flag
  counts: 0.9.8 and older take nobody new then and would leave a newcomer
  waiting for an answer, so without the flag it gets error 12, and such a room
  counts as closed in 2 above.

  A host that ended a game starts its game again and takes its room back
  with a keepalive from its new address. An address the host removed
  (DROP with removed) gets error 10 for that room for the room's life
  (every console behind that address: the server knows addresses, not
  consoles); up to 64 a room. The host also refuses a removed address
  itself (the public address JOINED gave), so removing works with a server
  from before DROP too; with such a server a dropped joiner's place isn't
  kept, so it may come back as another player number.
- **Moving**: a KEEPALIVE, REINTRO or PROMOTE with the room's key from a
  new address moves the member there: its router gave it another port, or it
  changed networks. The key is the whole room's, so on another network
  (another IP address) three rules hold, and a move they refuse gets
  error 5:
  - An address the host removed gets no place.
  - In the lobby the host's place moves only once the host has been quiet
    for 20 seconds.
  - A member that turns up again at the address it joined from gets its
    place back at once. From then on the place moves only once the member
    has been quiet for 20 seconds.
- **Limits** per address: 5 rooms made and 10 joins a minute, 3 rooms
  open at once; past them the server answers "slow down" or "too many".
  A member counts for the address it joined from, wherever it moved since.
- **Limits for a public server**, each a flag (0 turns it off):

  | Flag | Default | What |
  | --- | --- | --- |
  | `-max-rooms` | 500 | rooms open at once, from everyone; past it a CREATE gets "busy" (8) |
  | `-members-per-ip` | 8 | hosts and joiners at once from one address; past it "too many from this address" (9) |
  | `-packets-per-ip` | 200 | packets a second; past it (and the burst) dropped without an answer |
  | `-packet-burst` | 400 | packets at once past that rate |
  | `-relay-mbit` | 50 | Mbit/s relayed, all rooms, counting IP and UDP headers; past it dropped, and new rooms and joins get "busy" for 10 s |
  | `-month-gb` | 9000 | GB sent (headers too) in a calendar month, UTC; past it nothing is relayed and new rooms and joins are "busy" until the month ends |
  | `-max-ips` | 20000 | addresses the per-address table holds: those that showed their cookie |
  | `-rejoin-for` | 5m | how long a room keeps a dropped joiner's place for it |

  The packet rate is per member (a host or joiner, by its address and
  port), and everything else from one address (requests, cookies,
  status) shares one more: a sender forging a player's address slows only
  what isn't a member yet there, and one machine gets at most
  `-members-per-ip` members' worth. A four-player host sends about 90 a
  second. 50 Mbit/s is about 700 two-player rooms (pads one way, merged
  pads back, about 70 kbit/s a room), more than `-max-rooms` lets in. Kept
  up all month it would be 16 TB, past a free Oracle VM's 10 TB of traffic
  out, so `-month-gb` stops relaying at 9 TB; with `-state-file` the
  month's count survives restarts (without it a restart starts the count
  again). The game shows "busy" and "too many from this address" as a
  message on the start screen.

  Only an address that has shown its cookie gets an entry in the
  per-address table. Packets and LISTs from any other count in one of
  16,384 shared buckets, picked by a hash under a key of the server's own,
  so forged addresses fill no table and lock no new player out. The table
  forgets an address a minute after its last create or join. While it is
  full, new addresses share one entry and those already in it keep theirs.
- **No amplification**: a CREATE or JOIN must be padded to 64 bytes and a
  STATUS, ADDRS or REINTRO to 32; nothing the server sends back is larger
  (a request too short to read gets no answer at all), so a forged source
  address gains an attacker nothing. A KEEPALIVE, SETTINGS or PROMOTE comes
  back as it came, up to 64 bytes, and an ERROR never gets an answer.
- **Cookies**: a CREATE or JOIN must carry the server's cookie for its
  address: the first 8 bytes of an HMAC-SHA256, under a secret the server
  makes at its start, of the minute and the address and port. Without it
  (or with a wrong or stale one) the only answer is COOKIE, 14 bytes; the
  console sends the request again with it. Only a sender that receives at
  its source address gets that far, so a forged address can make no room,
  join none, and use up nobody's limits. A cookie holds for the minute it
  was made and the next.
- **Logs** carry counts only (rooms, players, links direct and relayed,
  packets and bytes relayed, drops, errors), every 10 minutes; never
  addresses or codes.
- **Hourly counts**: with `-stats-file` the server appends one JSON line
  an hour (`-stats-every`): rooms, players and links (direct, or relayed:
  a packet of the link went through the server in the last minute) at
  that time, the public rooms then, the most rooms and players at once in
  the hour, and since the last line the rooms made, joins, links without
  a direct path, reconnects, removals, host take-overs (`promotes`), lists answered, MB relayed, packets dropped (`rate`, `bandwidth`,
  `month`) and the ERRORs sent by reason (`full`, `unknown_code`, `build`,
  `slow_down`, `bad`, `too_many_rooms`, `not_member`, `busy`,
  `too_many_here`, `removed`, `version`, `locked`); also the month's GB and the
  uptime. Never addresses or codes. Past `-stats-max` (1 MB, about 3,000
  lines) the file moves to `.1` and the one before goes.
- **Versions**: every control packet carries the console's control
  version. A server answers one it doesn't speak with ERROR 11 in the
  console's own version, then the oldest and newest versions it speaks;
  the game says "Your game is out of date. Update to play online." when
  the server's oldest is newer than its own, and "The online server is out
  of date" when the server's newest is older. Type 5 (ERROR) and its reason
  byte mean the same in every version, so a game reads this from any
  server. The relayed game packets behind the 'R' prefix are the game's
  own protocol (net_wire.h), which the server never reads: consoles on
  different builds are refused by the host's build (ERROR 3).
- **Privacy**: the server sees players' IP addresses only to connect
  them (and to keep the per-address limits), keeps no addresses on disk,
  and logs only counts.

## Running your own server

Anyone can run the server for their own friends; it needs one UDP port
reachable from the internet and very little else (in the load test below,
200 rooms took a fifth of one core and 14 MB).

1. **A machine with a public address.** A small cloud VM is enough: one
   CPU, 512 MB of memory, any 64-bit Linux, Windows or macOS. A home
   machine works too if the router forwards UDP 47475 to it (and the home
   connection has a public IPv4 address, not carrier-grade NAT).
2. **Build it** where Go is installed (1.22 or later), for the machine
   it will run on:

   ```sh
   cd server
   GOOS=linux GOARCH=arm64 CGO_ENABLED=0 go build -trimpath -o gdl-relay .   # an ARM VM
   GOOS=linux GOARCH=amd64 CGO_ENABLED=0 go build -trimpath -o gdl-relay .   # an x86 one
   ```

   It is one file with no dependencies; copy it over (`scp`).
3. **Open UDP 47475**: in the cloud provider's firewall (a security list
   or security group) and in the machine's own (`ufw allow 47475/udp`, or
   the image's iptables). Nothing else needs to be open but SSH.
4. **Run it as a service.** `server/deploy/gdl-relay.service` is a systemd
   unit that runs `/opt/gdl-online/gdl-relay -listen :47475` as a throwaway
   user with no write access anywhere but its own `/var/lib/gdl-relay`
   (the hourly counts and the month's relayed bytes):

   ```sh
   sudo install -d /opt/gdl-online
   sudo install -m 755 gdl-relay /opt/gdl-online/gdl-relay
   sudo install -m 644 gdl-relay.service /etc/systemd/system/
   sudo systemctl enable --now gdl-relay
   journalctl -u gdl-relay      # its counts every 10 minutes
   ```

   On Windows, `gdl-relay.exe` runs in a console as it is (allow it
   through the firewall when Windows asks), or as a scheduled task at
   start-up.
5. **Check it** from another network: `gdl-relay -status <address>:47475`
   prints its uptime and counts. `server/deploy/echo_test.py` does the
   same for the echo placeholder.
6. **Tell the players** the address: each sets `server = <address>:47475`
   under `[net]` in their own gdl.ini (a name works too), in place of the
   project's server. Or build the game with it as the default: change
   `GDL_DEFAULT_SERVER` in `include/gdl_server.h`.

The server keeps no logs of who played: rooms live in memory, and its log
lines are counts only, as are the only files it writes (`-stats-file` and
`-state-file`, both off unless given; the unit in `server/deploy` puts
them in `/var/lib/gdl-relay`). Under systemd it says when it is ready and
tells the watchdog it is alive (the unit's `Type=notify` and
`WatchdogSec=30`); elsewhere that does nothing. Restarting it ends the games in it.
Updating it is building again and replacing the file (`deploy_relay.py`
does that for the Oracle VM in `server/deploy/`). It needs no domain name,
no TLS and no database. The consoles trust it only to introduce them and to
pass on their packets: a game packet still has to carry the room's key, and
the games check each other's state every 30 frames, so a misbehaving
server can stall a game or end it, but not change it without the desync
check seeing.

## Packets

One UDP port (47475) for everything. Numbers are little end first.

Control, between a console and the server:

    "GDLS" | version (1 or 2) | type | payload

The server speaks versions 1 and 2 and answers each console in its own
version. Version 2 adds host migration (below): PROMOTE, a host at any
place, the host place in PEER, and REINTRO between two joiners. A console
of version 1 gets exactly what it got before.

| Type | From | Payload |
| --- | --- | --- |
| 1 CREATE | host | build (length byte, bytes), its local address, the cookie (8, zeros at first); padded to 64 |
| 2 ROOM | server | code (6), key (64 bits), room handle (16 bits) |
| 3 JOIN | joiner | code (6), build, its local address, the cookie; padded to 64 |
| 4 PEER | server | handle, the joiner's place (1-3, or 0 once the host moved), key, code, the host's public and local addresses; in version 2 then the host's place |
| 5 ERROR | server | reason: 1 room full, 2 unknown code, 3 another build, 4 slow down, 5 bad request, 6 too many rooms from this address, 7 not a member, 8 busy (the server is at its room or bandwidth limit), 9 too many members from this address, 10 the host removed this address from the room, 11 another version (then the oldest and newest versions the server speaks; sent in the console's version), 12 the host closed the room to new players |
| 6 KEEPALIVE | console, echoed | handle, place, key, and (optional) its local address, then (optional) its round trip to the server (16 bits, ms, 0 unknown, 5000 at most); from a new address with the right key it moves the member there, and the local address replaces the one it had (a host back in its lobby after a game). A host's round trip goes into Find a game's estimates. |
| 7 LEAVE | console | handle |
| 8 STATUS | anyone, answered | (padded to 32) rooms, players, uptime, packets relayed |
| 9 JOINED | server, to the host | handle, place, the joiner's public and local addresses (with every PEER) |
| 10 ADDRS | host | handle, place; padded to 32: JOINED again (the first was lost) |
| 11 PUNCH_FAILED | console | handle, place: no direct path; counted in the log |
| 12 REINTRO | console | handle, its place, the other side's place, key; padded to 32: a link went quiet, introduce both again. In version 1 one side is the host; in version 2 two joiners that both speak it may ask too (their own link). With the key from a new address it moves the member there, as a keepalive does. Answered once a second per side and link at most. |
| 13 INTRO | server, to both sides | handle, the other side's place, its public and local addresses |
| 14 COOKIE | server | the cookie (8) for the address a CREATE or JOIN came from, which had none or a wrong one |
| 15 DROP | host | handle, place, key, removed (0 or 1), gone (0 or 1; 0, as in an older host's padding, not said); padded to 32: the host took that joiner out of its game (dropped, left, or removed). Its member goes; its place is kept for that console for `-rejoin-for`, or, gone (the game keeps its seat for nobody), for nobody; removed, its address may not join the room again. No answer. |
| 16 SETTINGS | host, echoed | handle, key, flags (1 listed, 2 closed, 4 in a game, 8 the game takes newcomers after its host changed too), most players (2-4; anything else is 4), difficulty, shots, name (two 16-bit word numbers and a number), the host's round trip to the server (16 bits, ms; 0, as in an older host's padding, unknown); padded to 32. Echoed as it came. |
| 17 LIST | anyone | build, the first entry wanted (16 bits), want (optional: 1 asks for ROOMS_PING); padded to 64 or more: the answer is never larger than the LIST, so a console pads it to the size it wants back (the game: 731 bytes, 40 rooms with estimates). 30 a minute from one address, then "slow down". |
| 18 ROOMS | server | how many public rooms of that build (16 bits), the first entry (16 bits), the count, then each: code (6), players, most, flags (2 closed, 4 in a game), difficulty, shots, name (5) |
| 19 PROMOTE | member, echoed (version 2) | handle, its place, key; padded to 32: that member takes the host's place (host migration, below). Echoed as it came. |
| 20 ROOMS_PING | server | as ROOMS, each entry then the host's round trip to the server (16 bits, ms, 0 unknown): the answer to a LIST with want 1 |

DROP, SETTINGS and ADDRS are the host's, at whatever place it is; JOINED
goes to it.

An address is 6 bytes: the IPv4 address, then the port (little end).
"Public" is the address the server saw the packet come from (the router's
side of a NAT); "local" is the one the console has on its own network (its
socket's port, and the address it would reach the internet from), so two
consoles behind the same router find each other without leaving it.

Relayed, a game packet behind a 4-byte prefix:

    'R' | room handle (16 bits) | place | protocol 5 packet (net_wire.h)

From a console, the place is where it goes (0 the host, 1-3 a joiner);
from the server, where it came from. The server checks that the sender is
in that room, rewrites the place and passes the rest on unread. The game
packet behind it has at most 1,196 bytes, so the datagram stays within
1,200 (net.c lowers its packets' limit by the prefix online).

## Host migration

When the host of a game leaves or goes quiet, the others agree a new host
among themselves (docs/netplay.md) and it tells the server with PROMOTE.
The server's side, for rooms whose host spoke version 2:

- A host that leaves (LEAVE) or goes quiet for two minutes while its room
  is in a game (SETTINGS' flag 4) no longer closes the room. The room waits
  30 seconds for a PROMOTE, takes no newcomers meanwhile (error 12), and
  closes if none comes or every member has gone. In its lobby a room still
  closes with its host, as it does in version 1.
- In a game, PROMOTE from any member with the key moves the host to its
  place. In its lobby a room keeps its host, and a PROMOTE from another
  member gets error 5. An old
  host the server still has goes as a dropped joiner does: its address is
  no longer a member and its place is kept for it for `-rejoin-for`.
  The server takes the last claim it hears; the game's term numbers sort
  out which one counts. A PROMOTE again from the host is just echoed.
- From then on the new host does the host's part: DROP, SETTINGS and ADDRS
  come from it, JOINED goes to it, and a newcomer's PEER gives its
  addresses and place. Place 0 is a place like any other then.

The hourly counts gain `promotes`.

The game's side (docs/netplay.md, "Host migration"): it speaks control
version 2 and, answered ERROR 11 by a server whose newest is 1, asks again
in version 1 (an ERROR 11 for a version already given up is ignored); its
takeovers then run over direct paths only. A new host sends PROMOTE (its
place, padded to 32 bytes) every half second until it is echoed, then the
room's settings again with the in-game flag. An old host whose keepalive
gets "not a member" (7) from a version 2 server was replaced and stops.
The takeover's packets between joiners go straight where a punch made a
path and otherwise through the server (small packets only); peer pads stay
direct-only. A new host back in its lobby keeps the room with its place:
game ports keep the host at 0, so its place and place 0 swap at the
server's edge (the relay prefix and the places in JOINED, INTRO, ADDRS,
REINTRO, PUNCH_FAILED and DROP), and a joiner reads the host's place from
the version 2 PEER's last byte.

## The direct path (punch-through)

Once a console has the other side's addresses (a joiner from PEER, the
host from JOINED), it sends `T_PUNCH` (a protocol 5 packet: the room's key,
its own place, one byte) to both addresses every 50 ms. Sending opens its
own router for answers from there; the first punch that gets through is
answered with `T_PUNCH_ACK` (and, while that side has no path yet, a punch
back). The first answer picks the path: from then on that console sends
that link's packets straight to the address the answer came from. After 3
seconds without one, the link stays relayed and the console sends
PUNCH_FAILED to the server. Each side of each link decides for itself, so
a link may be direct one way and relayed the other; packets are accepted
both ways from both paths. Everything goes through the one socket.

A console takes straight packets only from addresses the server gave for
that link (or the one its answer came from), with the room's key and the
right place in the header. One exception: a `T_PUNCH` or `T_PUNCH_ACK`
with the room's key and the place of a link this console is punching opens
the path from any address, because a console behind a VPN or with a second
network adapter reports an address the others can't reach (the one its
default route goes out of) and sends its punches from the one they can. A
peer is known by its place and key, not its address. A punch from such an
address gets one answer a second per link, so it can't be used to reflect
traffic at someone.

Once one side has its path it stops punching, and the other side's own
punch, sent back with its answer, may have been lost. That side then hears
the game's packets from an address it doesn't know and drops them. So a
joiner punches back to such an address (every 250 ms), when the packet has
the room's key and the place of a player in the game, and is one joiners
send each other; the answer opens the path. A path to the player who had
the place before goes the same way, once nothing came over it for 2
seconds. It matters for a player in a place another one had: only the host
was given the addresses, and until 0.9.10 a punch lost there left the two
deaf to each other, which could end the game once the host was gone.

A host that slept still sends as the host when it wakes, and its place may
have another player by then. The server moves a place to whoever asks with
the room's key, so for a moment the place is the old host's again. Since
0.9.10 the new host tells it straight that it was replaced, the others keep
a straight path they hear the new player on whatever the server says, and
the old host goes without a LEAVE, which would take the new player out of
the room. That player's next keepalive moves the place back to it. 0.9.9
still sent the LEAVE, so there the new player could lose the connection
while the others played on.

The host knows a newcomer online by its place, not its address. When the
server announces another console at a place, the host forgets what it knew
of the one before: whether its build can have player 1's place (T_KNOWS),
and that the old host was there, which it tells once a second that it was
replaced. A newcomer not in yet ignores that message, which may still be on
its way to the place.

Between two joiners (the mesh) the addresses come from the host instead:
its roster (`T_ROSTER`) carries each joiner's public and local addresses
as JOINED gave them, and each joiner punches to the others the same way.
Such a link never falls back to the server: after 3 seconds without an
answer it sends nothing (no PUNCH_FAILED either), and that joiner's pads
reach the other only in the host's merged pads, as they did before the
mesh. The server needed no change.

## Reconnect

A link with nothing heard for 2 seconds is lost (docs/netplay.md). Its
sides go on sending to the last address it worked on, keepalives go to the
server every 3 seconds instead of 15 (so a console whose router moved it
reaches the server from its new port), and each side asks the server to
introduce both again (REINTRO, at once and then every 5 s while the link
stays lost). The server tells both the other's addresses (INTRO), and the
link starts over: punches for up to 3 seconds, its packets through the
server meanwhile, and through the server for good if no punch gets
through. A direct path that broke therefore comes back through the relay
in about the time the loss takes to notice, then direct again if it
reopens. Every console waits in the meantime, once rollback has run its
window ahead (docs/rollback.md); the 256-frame ring
keeps every unacknowledged frame, so nothing is lost. A link silent for
the `[net] timeout` (20 s) drops that player at the same frame on every
console, as before.

A Switch that wakes from sleep (or a long freeze, which may be one) makes
its socket again, sends a keepalive at once and asks for every link's
introduction (`gdl_net_wake`, from src/platform/sdl/platform.c). The
others follow it by its key. A sleep longer than the timeout still ends
the session.

For tests: `GDL_NET_RELAY_ONLY=1` never tries (every link relayed), and
`GDL_NET_DROP_PUNCH=1` sends punches but ignores every one that comes, so
the 3-second fallback runs. `GDL_NET_FAKE_ADDRS=1` replaces the addresses
the server gives for the others with ones that lead nowhere, as a VPN's
would: a path then opens only from the others' punches, from addresses the
server didn't give. `GDL_NET_CUT=F:MS` cuts one console off
for MS ms from frame F; `GDL_NET_CUT=F:MS:direct` cuts only its direct
paths, so a reconnect has to go through the server; `GDL_NET_REBIND=F`
makes a new socket at frame F as a wake does.

The room's key (made by the server, given in ROOM and PEER) is the
session key in every protocol 5 header. In the game, the other consoles
get stand-in addresses (`0.0.0.<place + 1>`), so the session code that
follows ports and keys works unchanged; only the sockets know about the
server (src/platform/xdk/xapi/net.c, "Online").

## Hardening

- **Cookies and amplification**: above, under The server. `TestCookie`
  checks that a CREATE or JOIN without the right cookie (none, another
  address's, a changed one, one two minutes old, another server's) gets
  only a COOKIE no larger than itself and makes nothing, however often.
- **Fuzzing the server**: `FuzzHandle` (server/fuzz_test.go) feeds a
  server that already has a room a run of datagrams from four addresses
  and checks after each that nothing panicked, no answer was larger than
  the datagram that caused it, and the room tables agree. Its seeds run
  with `go test`; to fuzz:

  ```sh
  cd server
  go test -run '^$' -fuzz FuzzHandle -fuzztime 5m ./...
  ```

  `FuzzRelayState` (fuzz_state_test.go) plays runs of steps: every control
  message, relayed packets, sweeps and time passing, from several addresses,
  most of them with the right cookies, codes and keys. A model beside the
  server says what each step may change, and every step is checked against
  it. `FuzzLoadState` and `FuzzReader` (fuzz_parse_test.go) cover the state
  file and the payload reader.

  ```sh
  go test -run '^$' -fuzz FuzzRelayState -fuzztime 10m -fuzzminimizetime 100x -parallel 2 .
  ```

- **What a console takes from another**. Every count, length and frame in
  a packet is checked before it is used, and a packet that fails is
  dropped. Past the sizes themselves:
  - Through the server, a packet counts only as the player it came from:
    the server says which place sent it, and the port in its header must be
    that place's (`recv_one`), as on a direct path.
  - A join that fails leaves nothing of the host's: its saves go from
    memory (`gdl_store_end`) and the player's own are back.
  - One pass of a frame's wait reads at most 1,000 datagrams (`READ_MAX`),
    so a flood can't hold up the timeouts or the window.
  - Text (a build, the settings, a refusal) is printable ASCII before it is
    shown or logged.
  - A live copy's digest and delta: docs/livecopy.md, "What a console
    refuses".

  `test_net_packets` (`src/platform/xdk/xapi/tests/`, run by ctest) builds
  `net.c` in with a made-up network and clock and checks each of these.
- **Fuzzing the game's packet handling**:
  `tools/scripts/netfuzz/fuzz_net.c` includes `net.c` whole and drives its
  handlers with datagrams over a real loopback socket, as a host or a
  joiner, on a LAN or online (from the server, relayed, or straight from
  the other console), in a session, in both lobbies, taking the host's
  place, in a live copy and joining mid-game, with AddressSanitizer and
  UBSan. On Linux or WSL:

  ```sh
  sh tools/scripts/netfuzz/netfuzz.sh 600     # seconds
  ```

  With clang it is a libFuzzer target; with gcc, its own mutating loop.
  Both start from built-in seeds of every packet type.
- **Load**: `server/loadtest` makes rooms against a server on this
  machine, a host and a joiner each from its own loopback address
  (127.0.x.y, so the per-address limits hold as for real players), and
  has both sides send each other a 144-byte relayed packet every 34 ms,
  stamped, for the duration. It refuses any server that isn't on
  loopback.

  ```powershell
  .\gdl-relay.exe -listen 127.0.0.1:47475
  go run ./loadtest -server 127.0.0.1:47475 -rooms 200 -for 60s
  ```

  With `-limits` it checks the limits for a public server instead,
  against a fresh server started with small ones: joiners from one address
  until "too many", a joiner sending as fast as it can (the host gets the
  burst and the rate's worth), ten rooms sending 1,200-byte packets far
  past `-relay-mbit` (ten, or as many as offer twice the cap: 31 for 50
  Mbit/s, so give the server a `-max-rooms` above that; what gets through,
  and a new room meanwhile is "busy"), then rooms until "busy".

  ```powershell
  .\gdl-relay.exe -listen 127.0.0.1:47475 -max-rooms 20 -relay-mbit 4
  go run ./loadtest -server 127.0.0.1:47475 -limits -max-rooms 20 -relay-mbit 4
  ```

| Date | Run | Result |
| --- | --- | --- |
| 2026-11-26 | `FuzzHandle`, 5 minutes on the PC (24 workers) | Found at once: a bare 6-byte KEEPALIVE got a 7-byte "not a member" back, one byte of amplification. Too short a keepalive now gets no answer. Then 22 million runs, nothing more. |
| 2026-11-26 | netfuzz, gcc ASan and UBSan on WSL Ubuntu, 10 minutes | 1,348,738 inputs; 580,491 game packets reached a handler (140,000 each as a LAN host and joiner, 119,000 and 121,000 relayed online, 61,000 straight from the other console), 378,133 lobbies, 27 sessions ended by the host; no sanitizer report. The first runs reached almost no handler: a seed's server ERROR closed the room before its relayed packets, and the mutation pool drifted away from its seeds; both fixed, and the harness now prints what each scenario reached. |
| 2026-11-26 | Load: 200 rooms, 400 players, 60 s, gdl-relay and the load on the PC | All 705,600 packets came back (11,760 a second through the server); relay time p50 1.1 ms, p99 4.1 ms, worst 8 ms. The server used 13 s of CPU in 61 s (a fifth of one core) and 14 MB at most. |
| 2026-11-26 | The same with 500 rooms, 30 s | 29,300 packets a second; 0.37% lost (the load generator shares the PC), p99 10 ms, worst 21 ms; 14 MB. |
| 2026-11-27 | `-limits` on the PC (server `-max-rooms 20 -relay-mbit 4`) | 8 members from one address, the ninth "too many"; a joiner sent 19,981 packets in a second and 600 came through (400 burst and 200 a second); 28 Mbit/s offered, 5.32 relayed (4 for 3 s and a second's burst), a new room meanwhile "busy"; 20 rooms open, the 21st "busy". |
| 2026-11-27 | Load, 200 rooms, 60 s, with the default limits | All 705,600 packets came back; p50 1.8 ms, p99 5.0 ms, worst 15 ms; the server dropped nothing for rate or bandwidth (16 Mbit/s, under the 20). |
| 2026-11-28 | `-limits` on the PC, server `-max-rooms 60 -relay-mbit 50` (the bandwidth stage now makes enough rooms to offer twice the cap: 31 here) | 8 members, the ninth "too many"; 599 of 30,400 packets through (400 and 200 a second); 87.1 Mbit/s offered, 66.5 relayed (50 for 3 s and a second's burst; at most 66.7), a new room meanwhile "busy"; 60 rooms, the 61st "busy". All ok. |
| 2026-11-28 | Load on a spare A1 VM (1 OCPU: one vCPU, shared by the load and the relay), the unit's limits (50 Mbit/s) | 200 rooms, 60 s: 97.3% back, p50 5.3 ms, p99 9.8 ms; the relay used 6 s of CPU in the minute (a tenth of the core) and 9 MB. 500 rooms: 84% back, p99 26 ms: the generator takes the rest of the one core, so this is the load test's limit, not the relay's (500 rooms on the PC lost 0.37%). |
| 2026-12-23 | netfuzz, clang ASan, UBSan and leak check on Linux, three runs of 4 minutes from the built-in seeds | 1,714,384 inputs over ten scenarios (the new ones: taking the host's place, a live copy, a late joiner catching up); no report. |
| 2027-01-01 | netfuzz, gcc ASan and UBSan on Linux, four runs of 8 minutes from different seeds (`NETFUZZ_SEED`) | 28,931,974 inputs over thirteen scenarios (the new ones: a host that took the place over with player 1's place free, its joiner, the saves a new player 1 gets); 47,564,884 game packets handled, player 1's place given 108,106 times; no report. Before, an empty datagram or a session's end left the harness deaf after a few hundred inputs or more, so most of a run reached nothing; both fixed. |
| 2027-01-01 | net_rejoin.py with three of four punches lost, online: a place given again, then the host crashes | 0.9.9: the game ended in 3 of 5 runs of `place_reused_online`. Before the punch back, `first_seat_crash_online` lost a player or the game in 7 of 8. With it, neither happened in 5 and 12 runs (two of those ended before the last console was in). |

## Checking it headless

As in docs/netplay.md, with the server running on the PC:

```powershell
.\gdl-relay.exe -listen 127.0.0.1:47475
```

- host: `GDL_NET=host-online`, `GDL_NET_SERVER=127.0.0.1:47475`,
  `GDL_NET_PLAYERS=2`, `GDL_NET_PACE=0`, the host's pad script;
- joiner: `GDL_NET=join-online`, `GDL_NET_SERVER=127.0.0.1:47475`,
  `GDL_NET_ROOM=<the code from the host's log>`, `GDL_NET_PACE=0`, the
  joiner's pad script;
- reference: as for a LAN game (`GDL_FRAME_US=34000`, `GDL_WAITS_FREE=1`,
  docs/netplay.md).

`statehash_diff.py` says `MATCH`. To make the path bad, put
`tools/scripts/badnet.py` between the consoles and the server
(`--listen 127.0.0.1:47476 --to 127.0.0.1:47475`) and point
`GDL_NET_SERVER` at it.

## Results

| Date | Run | Result |
| --- | --- | --- |
| 2026-11-26 | pc64 host and joiner through gdl-relay on the PC, 6,000 frames, unpaced | Host, joiner and the one-console reference MATCH; 22 s. |
| 2026-11-26 | The same with badnet.py between both consoles and the server (each way to the server: 100 ms round trip, ±5 ms jitter, 5% loss, 1% duplicates, 2% reordered; both consoles moved to new ports at 30 s; 5 s with nothing getting through at 60 s), the host with 52 KB of saves | MATCH all three; 490 s unpaced. The server moved both members to their new ports on their keepalives, the consoles logged the link lost at the outage and back after it. Largest datagram through the server 1,029 bytes (a 1,025-byte save chunk and the prefix). This run first found that a lost welcome left a joiner hanging once the host began sending its saves; the host now welcomes it again. |
| 2026-11-26 | A joiner with a code no room has | `the server: no room has that code`; it plays alone (from the start screen: back to the code page with that note). |
| 2026-11-26 | Punch-through, pc64 host and joiner and the server on the PC, 6,000 frames | Both links went direct (to the local address) within the lobby; the server relayed 2 packets in the whole run. MATCH all three. |
| 2026-11-26 | The same with `GDL_NET_RELAY_ONLY=1` | Both relayed from the start; about 11,000 packets through the server. MATCH all three. |
| 2026-11-26 | The same with `GDL_NET_DROP_PUNCH=1` | Both fell back after 3 s ("no direct path in 3 s; relayed"); the server counted 2 links without a direct path. MATCH all three. |
| 2026-11-26 | badnet.py between both consoles and the server (100 ms round trip, ±5 ms jitter, 5% loss, 1% duplicates, 2% reordered, new ports at 30 s), punching | Direct again (the punches and the game packets go straight between the consoles on one PC, so the bad path only touched the server's packets); MATCH all three. |
| 2026-11-26 | The same bad path with `GDL_NET_DROP_PUNCH=1`, 3,000 frames | Relayed after the fallback, MATCH all three. The first run showed the host's LEAVE overtaking its last T_BYE through the jittery path, so the room closed under it and the joiner waited for the timeout; a console now leaves the room 250 ms after its bye, and the re-run ended cleanly ("The host ended the game"). |

Reconnect, with `tools/scripts/netrun.py --online` (pc64 consoles and the
server on the PC, every link direct at the start, 4,000 frames unpaced):

| Date | Run | Result |
| --- | --- | --- |
| 2026-11-26 | The joiner cut off entirely for 3 s at frame 1,500 (`GDL_NET_CUT=1500:3000`) | Both logged the link lost at frame 1,500; the host asked for an introduction, got it, came back through the server, then direct again; the joiner came back direct. MATCH host, joiner and reference. |
| 2026-11-26 | Only the joiner's direct paths cut for 3 s (`:direct`) | Both asked; both introduced again; back through the server within the outage, direct again after it. MATCH all three. |
| 2026-11-26 | The direct paths cut for 15 s | Back through the server; the fresh punch failed after 3 s, so the link stayed relayed (direct to relayed in mid-game). MATCH all three. |
| 2026-11-26 | Three consoles; the second joiner cut off for 30 s at frame 1,500 | The host dropped player 3 at the 20 s timeout "from frame 1502 on"; the other joiner logged "player 3 dropped out (from frame 1502 on)"; the cut console ended with "The host is gone" (exit 3). Host and both joiners MATCH (the third up to where it stopped). |
| 2026-11-26 | `GDL_NET_REBIND=1500` on the joiner (the wake path) | A new socket and port; it asked for an introduction, the server moved it, the host got its new public address and both went direct again. MATCH all three. |
| 2026-12-03 | A punch from an address the server didn't give: a host and one or two joiners through a local relay, 1,200-1,500 frames, `GDL_NET_FAKE_ADDRS=1` on the joiner, then on the host | Before, such a console's links fell back to the server (its punches went to addresses that lead nowhere and the others' punches were dropped as from unknown addresses). Now the other side's keyed punch opens the path: "a direct path (to its other address)", host, joiners and the reference MATCH. With the faked host, the joiners' paths to each other (from its roster) stay through the host's pads, as expected. Plain and `GDL_NET_DROP_PUNCH=1` runs as before. The case found: a PC whose NordLynx (VPN) adapter holds the default route reported the tunnel's private address; the test Switch on the LAN couldn't punch to it. |

The first runs showed both sides calling the link lost at frame 1 while the
other was still loading the game after the lobby; before the other side's
first frame the link now counts as lost only after 10 seconds.

### The packet rate through the server

The server takes at most 200 packets a second from each member, past a
burst of 400 (`-packets-per-ip`, `-packet-burst`; the live unit keeps the
defaults), and drops the rest unanswered. A game used to send far more
through it: the host a `T_MERGED` to each joiner on every new final frame
and every 8 ms besides, each joiner a `T_INPUT` every 8 ms. A link through
the server now carries a packet each way when there is something new (a
joiner's pad, final frames: about one a frame, 4 ms apart at the soonest)
and otherwise only a resend, a joiner's 24 ms after its last and the
host's 24 ms per relayed joiner (at most 68) after its last to that joiner
(net.c, `host_send_paced` and `join_send_paced`). Direct and LAN links send
as before; the protocol is unchanged.

pc64 consoles on the PC through a local gdl-relay at the live limits,
`GDL_NET_RELAY_ONLY=1` on every console, paced, 2,400 frames into A1
(netstress.py's online mode: a badnet.py per console, which counts what
each sends to the server; packets a second over the session, the host
first):

| Date | Run | Before | After |
| --- | --- | --- | --- |
| 2026-12-02 | 2 players, straight | 109, 108; none dropped | 57, 57; none dropped |
| 2026-12-02 | 3 players, straight | 226, 110, 109; 2,540 dropped | 57, 53, 54; none |
| 2026-12-02 | 4 players, straight | 279, 189, 188, 187; 43,256 dropped, 50 s of waits on each console, the game half speed, links lost and introduced again | 85, 56, 56, 56; none dropped, no waits |
| 2026-12-02 | 2 players, 20 ms each way to the server, ±5 ms | 104, 210; 6,597 dropped | 54, 55; none |
| 2026-12-02 | 3 players, the same | 195, 210, 210; 15,623 dropped | 58, 52, 53; none |
| 2026-12-02 | 4 players, the same | 278, 208, 211, 208; 31,302 dropped | 85, 52, 52, 53; none |

Every run's consoles and the one-console reference MATCH, before and
after. With 20 ms each way, waits (all consoles, ms) before/after: 52/34
(2 players), 120/161 (3), 264/179 (4); rollbacks 3/9, 234/304, 625/419 (a
run's count varies with when each frame's pads arrive). Pacing the start
as well (the first try) started the joiners' clocks later and doubled the
host's rollbacks; the start goes as before. ci.py's state step runs four
players relayed through a local relay built from server/, 900 frames,
and fails on any packet dropped for the rate (`relay_rate_check`, about
40 s; main before the change dropped 14,211).

## NAT-in-a-box

`tools/scripts/natbox/` puts the server and two consoles in Linux network
namespaces, each console behind its own NAT router made with nftables, and
checks which path the link takes. The consoles are `probe`: the game's own
`net.c` and `net_wire.c` built for Linux with a few stubs and no SDL
(`sdlshim/SDL.h`), going through the lobby as the game does (room, punch,
pings, saves, start) and then 300 frames of lockstep with empty pads.

    srv   192.0.2.1 --+
    natA  192.0.2.2 --+-- a bridge (the "internet")
    natB  192.0.2.3 --+
    A 198.51.100.2 behind natA;  B 203.0.113.2 behind natB

On a Linux machine or WSL with gcc, iproute2 and nftables (on the PC's WSL
Ubuntu: `apt-get install nftables iptables`), as root:

```sh
sh tools/scripts/natbox/build.sh          # scratch/natbox/probe and gdl-relay
sh tools/scripts/natbox/natbox.sh all     # or cone, restricted, symmetric
```

Without Go in Linux, build the server on Windows with `GOOS=linux` and pass
it as `GDL_RELAY_LINUX=<path>` to build.sh. Logs go to
`scratch/natbox/<type>/`.

| NAT | nftables on the router | Expected |
| --- | --- | --- |
| full cone | `snat to` its public address (the port kept), `dnat` every inbound UDP port to the console | direct |
| port-restricted | `masquerade` (Linux keeps one port per inside socket and lets in only replies) | direct |
| symmetric | `masquerade fully-random` (a new port for every destination) | relayed |

Each router also drops what comes unasked to its own UDP ports, as a home
router's firewall does. Without that, a punch that arrives before the
console behind the router has sent anything is taken by the router itself
and leaves a conntrack entry. That entry holds the very port the console's
own packet to the same address then needs, so the router gives it another
port and no direct path ever opens. The first run, without the rule, came
out relayed behind port-restricted NATs for that reason.

| Date | Run | Result |
| --- | --- | --- |
| 2026-11-26 | `natbox.sh all` on the PC's WSL Ubuntu 24.04 | cone: direct both ways (to the public address), round trip 0.3 ms; port-restricted: direct, 0.3 ms; symmetric: "no direct path in 3 s; relayed" on both, 0.8 ms through the server. All three sessions ran their 300 frames. |
