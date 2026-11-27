# Online play: rooms and the relay server

Consoles on different networks play together through a small server: the
host makes a **room** there and gets a six-letter **code**, the others
join with the code. Each link between two consoles (the host and each
joiner) first tries a **direct** path, punched through both routers; where
none opens in 3 seconds, that link's packets go through the server
(**relayed**). On top of it the game is the same as a LAN game
(docs/netplay.md): input lockstep, protocol 2's packets, the host's saves,
the desync check.

## Playing

Set the server once, under `[net]` in gdl.ini (empty by default, which
turns online play off):

```ini
[net]
server = your.server.example:47475
```

The start screen then offers **Host online** and **Join online** under the
LAN choices. The host's lobby shows the room code; the others choose Join
online and type it on the keyboard, or pick each letter with the pad (up
and down change the letter, left and right move, A joins). Codes use 31
letters and numbers without the ones that read alike (no I, L, O, 0 or
1). Everything else is as on a LAN: the host starts with START once the
others are in, and plays from its saves.

The lobby's player cards say how each player is connected: "direct",
"relayed", or "connecting" while the punch is still trying.

Headless and in tests: `GDL_NET=host-online` or `GDL_NET=join-online` with
`GDL_NET_ROOM=<code>`, and `GDL_NET_SERVER=host:port`. The host logs
`room code XXXXXX`.

## The server

`server/` is the server, in Go with the standard library only:

```powershell
cd server
go build -o gdl-relay.exe .
.\gdl-relay.exe                         # serves on UDP 47475
.\gdl-relay.exe -listen 127.0.0.1:47475 # this machine only
.\gdl-relay.exe -status host:47475      # ask a running server for its counts
```

`go test ./...` covers the codes, a room's life (create, join, full, wrong
build, unknown code, leave, the host leaving), the relay (only between
members, never back to the sender, nothing over 1,200 bytes of game
packet), expiry, keepalives moving a member whose port changed, the
per-address limits, a reconnect's introductions (REINTRO), the cookies,
that no answer is larger than its request, and a run over real sockets;
`FuzzHandle` runs its seeds as a test (fuzzing, below). `python
tools/ci.py` runs gofmt, go vet and go test (step `server`; skipped when Go
isn't installed).

- **Rooms** live in memory only: a restart forgets them. A room closes
  when its host leaves (or goes quiet) and after two minutes with nothing
  from anyone; a member silent for two minutes is dropped. Consoles send a
  keepalive every 15 seconds (every 3 while a link is lost).
- **Limits** per address: 5 rooms made and 10 joins a minute, 3 rooms
  open at once; past them the server answers "slow down" or "too many".
- **No amplification**: a CREATE or JOIN must be padded to 64 bytes and a
  STATUS, ADDRS or REINTRO to 32; nothing the server sends back is larger
  (a request too short to read gets no answer at all), so a forged source
  address gains an attacker nothing.
- **Cookies**: a CREATE or JOIN must carry the server's cookie for its
  address: the first 8 bytes of an HMAC-SHA256, under a secret the server
  makes at its start, of the minute and the address and port. Without it
  (or with a wrong or stale one) the only answer is COOKIE, 14 bytes; the
  console sends the request again with it. Only a sender that receives at
  its source address gets that far, so a forged address can make no room,
  join none, and use up nobody's limits. A cookie holds for the minute it
  was made and the next.
- **Logs** carry counts only (rooms, players, packets and bytes relayed,
  drops, errors), every 10 minutes; never addresses or codes.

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
   user with no write access anywhere:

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
   under `[net]` in their own gdl.ini (a name works too). Nothing in the
   repo or the release names a server; it stays empty until a player sets
   it.

The server keeps no files and no logs of who played: rooms live in memory,
and its log lines are counts only. Restarting it ends the games in it.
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

    "GDLS" | version (1) | type | payload

| Type | From | Payload |
| --- | --- | --- |
| 1 CREATE | host | build (length byte, bytes), its local address, the cookie (8, zeros at first); padded to 64 |
| 2 ROOM | server | code (6), key (64 bits), room handle (16 bits) |
| 3 JOIN | joiner | code (6), build, its local address, the cookie; padded to 64 |
| 4 PEER | server | handle, the joiner's place (1-3), key, code, the host's public and local addresses |
| 5 ERROR | server | reason: 1 room full, 2 unknown code, 3 another build, 4 slow down, 5 bad request, 6 too many rooms from this address, 7 not a member |
| 6 KEEPALIVE | console, echoed | handle, place, key; from a new address with the right key it moves the member there |
| 7 LEAVE | console | handle |
| 8 STATUS | anyone, answered | (padded to 32) rooms, players, uptime, packets relayed |
| 9 JOINED | server, to the host | handle, place, the joiner's public and local addresses (with every PEER) |
| 10 ADDRS | host | handle, place; padded to 32: JOINED again (the first was lost) |
| 11 PUNCH_FAILED | console | handle, place: no direct path; counted in the log |
| 12 REINTRO | console | handle, its place, the other side's place, key; padded to 32: a link went quiet, introduce both again. With the key from a new address it moves the member there, as a keepalive does. Answered once a second per side and link at most. |
| 13 INTRO | server, to both sides | handle, the other side's place, its public and local addresses |
| 14 COOKIE | server | the cookie (8) for the address a CREATE or JOIN came from, which had none or a wrong one |

An address is 6 bytes: the IPv4 address, then the port (little end).
"Public" is the address the server saw the packet come from (the router's
side of a NAT); "local" is the one the console has on its own network (its
socket's port, and the address it would reach the internet from), so two
consoles behind the same router find each other without leaving it.

Relayed, a game packet behind a 4-byte prefix:

    'R' | room handle (16 bits) | place | protocol 2 packet (net_wire.h)

From a console, the place is where it goes (0 the host, 1-3 a joiner);
from the server, where it came from. The server checks that the sender is
in that room, rewrites the place and passes the rest on unread. The game
packet behind it has at most 1,196 bytes, so the datagram stays within
1,200 (net.c lowers its packets' limit by the prefix online).

## The direct path (punch-through)

Once a console has the other side's addresses (a joiner from PEER, the
host from JOINED), it sends `T_PUNCH` (a protocol 2 packet: the room's key,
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
right place in the header.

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
reopens. Lockstep holds every console in the meantime; the 256-frame ring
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
the 3-second fallback runs. `GDL_NET_CUT=F:MS` cuts one console off
for MS ms from frame F; `GDL_NET_CUT=F:MS:direct` cuts only its direct
paths, so a reconnect has to go through the server; `GDL_NET_REBIND=F`
makes a new socket at frame F as a wake does.

The room's key (made by the server, given in ROOM and PEER) is the
session key in every protocol 2 header. In the game, the other consoles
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

- **Fuzzing the game's packet handling**:
  `tools/scripts/netfuzz/fuzz_net.c` includes `net.c` whole and drives its
  handlers with datagrams over a real loopback socket, as a host or a
  joiner, on a LAN or online (from the server, relayed, or straight from
  the other console), in a session and in both lobbies, with
  AddressSanitizer and UBSan. On Linux or WSL:

  ```sh
  sh tools/scripts/netfuzz/netfuzz.sh 600     # seconds
  ```

  With clang it is a libFuzzer target; with gcc, its own mutating loop
  over built-in seeds of every packet type.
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

| Date | Run | Result |
| --- | --- | --- |
| 2026-11-26 | `FuzzHandle`, 5 minutes on the PC (24 workers) | Found at once: a bare 6-byte KEEPALIVE got a 7-byte "not a member" back, one byte of amplification. Too short a keepalive now gets no answer. Then 22 million runs, nothing more. |
| 2026-11-26 | netfuzz, gcc ASan and UBSan on WSL Ubuntu, 10 minutes | 1,348,738 inputs; 580,491 game packets reached a handler (140,000 each as a LAN host and joiner, 119,000 and 121,000 relayed online, 61,000 straight from the other console), 378,133 lobbies, 27 sessions ended by the host; no sanitizer report. The first runs reached almost no handler: a seed's server ERROR closed the room before its relayed packets, and the mutation pool drifted away from its seeds; both fixed, and the harness now prints what each scenario reached. |
| 2026-11-26 | Load: 200 rooms, 400 players, 60 s, gdl-relay and the load on the PC | All 705,600 packets came back (11,760 a second through the server); relay time p50 1.1 ms, p99 4.1 ms, worst 8 ms. The server used 13 s of CPU in 61 s (a fifth of one core) and 14 MB at most. |
| 2026-11-26 | The same with 500 rooms, 30 s | 29,300 packets a second; 0.37% lost (the load generator shares the PC), p99 10 ms, worst 21 ms; 14 MB. |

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
- reference: as for a LAN game.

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

The first runs showed both sides calling the link lost at frame 1 while the
other was still loading the game after the lobby; before the other side's
first frame the link now counts as lost only after 10 seconds.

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
