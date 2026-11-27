# LAN play: several consoles, one game

Two to four consoles on the same network play one game together: the
Switch (`gdl.nro`) and the PC's game build (`gdl.exe` from
`-DGDL_GAME_C=ON`, docs/pc64.md), in any mix. Each console has one player.
The Win32 reference build (`gdlboot.exe`) can't take part: it runs the
original x87 code, which doesn't compute the same floats as the C builds.

Consoles on different networks play the same game through the online
server instead: docs/online.md.

## Playing

The game builds open on a start screen: **Play**, **Host a LAN game** or
**Join a LAN game** (up and down, then the button in the Xbox A's place:
B on the Switch, A or Z on the PC; Enter or + works too).

- The host's screen shows its address and the players who are in. Press
  START (+ on the Switch, Enter on the PC) to begin once they are.
- A joiner looks for a host on the network by itself. With more than one,
  or when broadcasts don't get through, set the host's address under
  `[net]` in gdl.ini.
- Everyone plays from the host's saves, so the host's characters are the
  ones on offer. Joiners get a copy in `<user folder>/netplay/`; their own
  saves are never read or written in a session, and what they do there is
  not kept. (Taking joiners' characters along is a later step.)
- Every console needs the same version of the game. A joiner whose host
  has another one (or whose host is full) shows "The host is on a
  different version" ("The game is full") with what to do, until a button
  is pressed; then it goes back to the start screen. Started straight into
  a lobby (`[net] mode`, `GDL_NET`, no start screen), it closes after the
  press (exit 5) instead of playing alone without a word. Online, the
  server's "another build" and "room full" answers show the same.
- Each player joins the game as usual, with START on their own pad: the
  host is player 1, the joiners players 2 to 4 in the order they came in.
- When a frame has to wait for another console for half a second, the
  game shows "Waiting for player 2" (or "Waiting for the host") over the
  last frame; after two seconds without a word the link counts as lost (the
  notice says so) but both sides keep sending, and the game goes on as
  soon as packets come again, from the same address or a new one. Online,
  a lost link also asks the server to introduce both sides again, for a
  fresh direct path or else the relay (docs/online.md, "Reconnect"). A
  Switch that wakes from sleep makes its socket again and goes the same
  way.
- The lobby shows each joiner's ping (its round trip to the host) and the
  input delay the game will start with: the host picks it from the pings
  unless `[net] delay` sets one.
- A player who leaves (or whose console stays silent for the `[net]
  timeout`, 20 seconds) drops out on every console at the same frame, and
  the others play on. If the host leaves, every joiner shows "The host
  ended the game" and closes; going back to the start screen mid-game is a
  later step.

The start screen is skipped headless, with `GDL_FRAMES`, or with
`[net] start_screen = 0`.

## Settings

Under `[net]` in gdl.ini, or as environment variables (nxlink arguments on
the Switch):

| Setting | Variable | Default | Meaning |
| --- | --- | --- | --- |
| `start_screen` | `GDL_START_SCREEN` | 1 | The start screen; 0 goes straight into the game. |
| `mode` | `GDL_NET` | off | `host` or `join` starts straight in that lobby. |
| `address` | `GDL_NET_ADDRESS` | auto | The host to join, `a.b.c.d` or `a.b.c.d:port`; auto finds one. |
| `delay` | `GDL_NET_DELAY` | auto | Frames between a press and its move: `auto`, the host picks 2 to 8 from the pings (below), or 1 to 10 for that number whatever the pings. Files written before settings version 3 had `2` written out as the default; it reads as `auto`. |
| `port` | `GDL_NET_PORT` | 47474 | The host's UDP port. |
| | `GDL_NET_PLAYERS=N` | | The host starts once N players (itself included) are in, without START. For tests. |
| `timeout` | `GDL_NET_TIMEOUT` | 20 | Seconds of silence before a console is dropped (at least 4); the link shows as lost after 2. |
| | `GDL_NET_DESYNC=log` | stop | Only log a desync and play on, instead of the report, the message and stopping (exit 4). |
| | `GDL_NET_PACE=0` | 1 | No 34 ms hold per frame: run as fast as the slowest console. For tests. |
| | `GDL_NET_BIND=a.b.c.d` | | The address to listen on; `127.0.0.1` keeps a test on one machine. |
| | `GDL_NET_ANY_BUILD=1` | | Let in a console with another build. |
| | `GDL_FRAME_US=34000` | | Without a session: the fixed clock at the session's step, for a reference run. |
| | `GDL_NET_SYNC=0` | 1 | No time sync (below). For tests. |
| | `GDL_NET_SKEW_US=N` | 0 | Hold each frame N µs longer (-5,000 to 5,000), as a slow clock would. For tests of the time sync. |
| | `GDL_NET_SHOT=<file.ppm>` | | Save the window with the first "Waiting for ..." notice (headless runs draw to a hidden window), or the page that says why the host didn't let this console in. |
| | `GDL_NET_CUT=F:MS[:direct]` | | From frame F, for MS ms of real time, nothing goes in or out of this console; with `:direct`, only what goes straight to another console (online: the server's path stays). For tests of the reconnect. |
| | `GDL_NET_REBIND=F` | | A new socket at frame F, as after the Switch wakes from sleep. For tests. |
| | `GDL_NET_LOBBY_BUSY_MS=N` | 0 | Each lobby pass takes N ms more (at most 200), as drawing a screen does. For tests of the round trip. |
| | `GDL_NET_RAISE` | auto | How far the host may raise the delay mid-session when frames keep waiting for pads (below): `auto` raises only a delay that came from the pings, up to the larger of 4 and the start's delay + 2 (at most 8); `0` never; a number N up to N frames. |
| | `GDL_NET_WAITLOG=<file>` | | Write a row a frame: `frame wait_us gap_us lead_there lead_here sync_us delay` (how long the frame waited for pads, the real time since the last frame, the leads the time sync uses, its hold correction, the delay). For tests. |
| | `GDL_NET_BEAT_US=us[:every]` | 0 | Every `every`th frame (2) is held `us` µs longer before its pad is read (at most 30,000), as the Switch's 30 Hz frames beat against its 60 Hz display. For tests. |

Everything is logged as `gdl: net: ...` lines.

## How it works

Input lockstep (src/platform/xdk/xapi/net.c, include/gdl_net.h). Every
console runs the whole game; only pads cross the network.

- **The pads.** At the end of frame N each console reads its player's pad
  and schedules it for frame N + delay. The host gathers the joiners' pads
  and, once it has every pad of a frame, sends all consoles that frame's
  four pads together. A console runs frame N only when it has frame N's
  pads; `XInputGetState` and the device masks then return those, the same
  on every console (src/platform/xdk/xapi/pad.c). Frames 0 to delay have no
  buttons pressed. Every packet repeats what the other side hasn't
  acknowledged yet (up to 16 frames), so a lost packet costs nothing.
  Through the host (a star, not a mesh), a dropped player is dropped at the
  same frame everywhere.
- **The delay.** In the lobby the host pings each joiner every 100 ms
  (`T_PING`, answered at once with `T_PONG`; the host's clock goes out and
  comes back, so no clocks need to agree) and keeps the last 20 round
  trips. At the start it takes each joiner's 90th percentile, the worst of
  them, and picks delay = ceil((round trip + 10 ms) / 34 ms) + 1, held to
  2 to 8 frames: a press has to reach the host and its merged pads come
  back before the frame it plays on. Up to 24 ms gives 2, 50 ms 3,
  100 ms 5, 200 ms 8. The start waits until every joiner has its 20 (on
  the path the game will use, online: a link that changes from relayed to
  direct starts counting again), or 6 seconds after it came in; a joiner
  whose pings never came back counts as 200 ms. The delay goes out in
  `T_START`; `[net] delay` set to a number skips all this. Each ping also
  carries what the host has for that joiner so far, so its lobby shows the
  same ping and delay.
  A console busy drawing its lobby reads its socket only between frames,
  so a ping or pong can wait there for a frame's time: on the Switch Lite
  the lobby showed 33 to 38 ms over Wi-Fi where the same link measured 7 to
  10 ms headless, and the delay came out a frame high. Each console
  therefore notes when it last saw its socket empty. The joiner sends back
  in the pong how long the ping may have waited, and the host adds its own
  wait for the pong. A sample where both waited under 3 ms is exact; the
  host uses only those when it has 10 of them, and otherwise takes half the
  waits off each sample.
- **Raising the delay.** The lobby's pings are a few seconds of a quiet
  link; Wi-Fi then has spikes, busy bursts and stalls the pings never saw.
  The host counts the frames that waited over 1 ms for pads in windows of
  300 frames (10 s). Two or more waits adding up to 100 ms or more in a
  window raise the delay a frame, from the frame after the last one whose
  merged pads have gone out (so none went out at the old delay for it).
  Every `T_MERGED` from then on carries the new delay and its frame
  (`NETW_MERGED_HEAD` is 17 bytes; 16 frames of four pads still fit 1,200),
  and a console can't reach that frame without a `T_MERGED` that says so.
  At that frame each console plays its last pad once more for the new frame
  in between: nothing waits for it and the pads stay the same everywhere.
  The waits that brought a raise don't count again: the next window starts
  300 frames after it. `GDL_NET_RAISE` (above) sets how far it goes; a
  delay set to a number in `[net] delay` is never raised under `auto`.
  The log says `the delay goes to N frames at frame F`, then `the delay is
  now N frames`.
- **The clock.** A session runs the fixed clock at the game's own 34 ms a
  frame (`gdl_clock_set_frame_us`): game time, timers and the audio mixed
  each frame (1,632 samples) all follow frames, never the real time, so
  every console computes the same frames. Each frame is then held to 34 ms
  of real time, so the game runs at its usual 29.4 fps. In-between frames
  (`interpolate`) and vsync are off in a session.
- **The start.** The lobby runs before the game's first frame. A joiner
  broadcasts on the port (or sends to the address), says hello with its
  build (the port's and the decomp's commits; another build is refused),
  and the host welcomes it with a game port and the session key. At the
  start the host packs the files in its user folder's drive folders (`T`,
  `U`, ...; not gdl.ini) and sends them, 1,000 bytes a packet, each
  acknowledged; then the start, with the delay and the players.
- **Packets** (protocol 2, src/platform/xdk/xapi/net_wire.h). Every
  datagram starts `GDLN` | protocol (2) | type | peer | session key: peer
  is the sender's game port (0 the host, 1 to 3 a joiner, 255 before the
  welcome), the key a 64-bit random number the host makes for the session
  (later the matchmaking server will hand it out). A packet with another
  key is dropped without a word. The host knows a joiner by its port and
  the key, not by its address: when the address changes (a router's NAT
  gives it a new port, or it comes back on another network), the host logs
  `player N now sends from ...` and sends there; a joiner follows the host
  the same way. No datagram is larger than 1,200 bytes, so none is cut on
  a path with a smaller MTU (a VPN, a mobile network): a save chunk is
  1,000 bytes, and the merged pads' resend window stops at 16 frames or
  1,200 bytes, whichever comes first (16 frames of four pads are 1,198).
  Measured in the runs below: pads 90 bytes, merged pads 140, save chunks
  1,025. A console with protocol 1 (an older build) gets an answer in its
  own protocol and shows "the host has another build"; the host logs it.
- **Time sync.** Game time stays exactly 34 ms a frame; only the real time
  each frame is held changes. Each merged packet tells the joiner how many
  frames ahead of need its pads reached the host; the joiner also counts
  how far ahead of need the merged pads reach it. Every 30 frames it moves
  its hold 1 or 2 ms shorter when the host has been waiting for it more
  than it waits for the host, longer the other way, until the two are
  about even. A console whose clock runs slow then no longer holds the
  host (and everyone) back.
- **Desyncs.** Every 30 frames each joiner sends the hash of its game state
  (src/game/statehash.c, the `all=` value of a GDL_STATEHASH line; the RNG
  seed, players, enemies and items) and the host compares it with its own
  for that frame. A difference is logged as `DESYNC at frame N` on the host
  and the joiner. Only pads cross the network, so the games can't be
  brought back together: 90 frames later (by when every joiner has heard
  of it) every console writes every hashed field to
  `<user folder>/desync-<frame>-host.txt` or `-join.txt`, shows "The two
  games came apart" over the game and stops. Diffing two of those files
  names the field. `GDL_NET_DESYNC=log` only logs and plays on (for
  tests); `GDL_STATEHASH` and `GDL_STATEHASH_DUMP` around the frame give
  more, as in docs/statehash.md.
- **Leaving.** A console that exits says `T_BYE` with a reason (left,
  the host ended the game, a desync, the lobby cancelled), three times a
  few milliseconds apart. The host drops a joiner that left from the next
  frame on, at the same frame everywhere (the merged pads' port mask says
  so), and plays on; joiners of a host that left show "The host ended the
  game" and close. A console that just goes quiet is dropped at the
  timeout instead.
- **Firewalls.** The host listens on its UDP port. A joiner never binds a
  port of its own before its first send, so a PC joiner's firewall lets the
  host's replies in without asking. A PC that hosts needs the game allowed
  through its firewall (Windows asks the first time).

## Session stats

Every session leaves a line in `netplay-stats.txt` in the user folder when
it ends (the console leaves, the host ends the game, or a desync stops it),
without `GDL_LOG`:

- the PC (gdl.exe, pc64): `%APPDATA%\gdl-port\gdl\netplay-stats.txt`;
- the Switch (gdl.nro): `sdmc:/switch/gdl/user/netplay-stats.txt`.

One line a session, on both the host and each joiner, added to the end
(the file starts again past 256 KB). A session cut short by a crash or by
closing the software from the HOME menu may leave none. For example:

```text
2026-11-26 21:40 <build> host: 5400 frames (185 s), delay 4 (auto) (raised), round trip 6 ms; waits 21 (3 over a frame, 546 ms in all, longest 118 ms); frame gaps p50 34 ms, p99 35 ms, longest 152 ms, 17 over 50 ms; time sync +0..+0 us; sound ran dry 5
```

- the date and time, the build (both consoles need the same), host or
  joiner;
- frames played and their real time;
- the delay at the end, `(auto)` when it came from the pings, `(raised)`
  when the host raised it (above); a joiner says `(the host's)`;
- the round trip the host measured in the lobby (worst joiner);
- waits: frames that waited over 1 ms for pads, how many of them over a
  frame (34 ms), their total and the longest: this is the jitter a player
  feels;
- frame gaps: the real time between frames, median and 99th percentile
  (34 ms when nothing waits), the longest, and how many were over 50 ms;
- the time sync's range of hold corrections;
- how often the sound ran dry (the audio cushion emptied).

The same line goes to the log as `session stats`, with a `stats so far`
line every 900 frames (30 s). To report a jittery session, send the last
line of each console's file, with what happened and when.

The game builds' frame end now also pumps the window's events
(`gdl_platform_end_frame_polls`): the game's own loop never called
`gdl_platform_poll`, so live pads, the keyboard, HOME handling and closing
the window didn't reach the port in `gdl.exe` and `gdl.nro`.

## Checking it headless

Two pc64 runs on one PC, with pad scripts for each console's player, and a
one-console reference run of the same pads:

```powershell
python tools/scripts/net_ref_pad.py --delay 2 tools/scripts/four_players_pad.txt tools/scripts/net_join_pad.txt > ref_pad.txt
```

Common settings for all three: `GDL_HEADLESS=1`, `GDL_DISC_DIR`, an empty
`GDL_USER_DIR` each, `GDL_STUBS=continue`, `GDL_STATEHASH=statehash.txt`,
`GDL_FRAMES=6000`, `GDL_NET_BIND=127.0.0.1`. Then:

- host: `GDL_NET=host`, `GDL_NET_PLAYERS=2`, `GDL_NET_PACE=0`,
  `GDL_PAD_SCRIPT=tools/scripts/four_players_pad.txt` (it plays its port 0);
- joiner: `GDL_NET=join`, `GDL_NET_ADDRESS=127.0.0.1`, `GDL_NET_PACE=0`,
  `GDL_PAD_SCRIPT=tools/scripts/net_join_pad.txt`;
- reference: `GDL_FRAME_US=34000`, `GDL_PAD_SCRIPT=ref_pad.txt`.

`statehash_diff.py` on any two of the three files says `MATCH`.

`tools/scripts/netrun.py <name>` does all of it (LAN or `--online`, one to
three joiners, `--proxy "<badnet args>"`, extra settings per console), runs
the reference at the delay the host picked, and prints the comparisons and
the session's net lines; output in `scratch/runs/<name>/`. With
`[net] delay` on auto, a reference needs that delay: the host logs it as
`delay N frames`.

On the Switch the same settings go after the NRO on nxlink's command line,
with the pad script copied to `sdmc:/switch/gdl/`. A joiner on another machine
leaves out `GDL_NET_BIND` and sets `GDL_NET_ADDRESS` to the host's address.
Only the host compares state hashes and counts the matches; a joiner logs
a desync when the host reports one.

### A bad network

`tools/scripts/badnet.py` is a UDP proxy for these tests: the joiner sends
to it as if it were the host, and it passes each console's packets on from
a port of its own, both ways, with latency, jitter, loss, duplicates,
reordering, timed outages and NAT-style port changes, all seeded:

```powershell
python tools/scripts/badnet.py --listen 127.0.0.1:47475 --to 127.0.0.1:47474 --rtt 100 --loss 5 --jitter 5 --dup 1 --reorder 2 --rebind 30 --outage 60:5 --stats badnet.json
```

Then the joiner sets `GDL_NET_ADDRESS=127.0.0.1:47475`. It prints its
counts every 10 seconds (the largest datagram each way included) and
writes them to `--stats` every second.

`--wifi` models a home Wi-Fi link on top of `--rtt`: 15% of packets
5 to 40 ms late, busy bursts 10 to 40 ms longer every ~6 s, and a 100 to
200 ms stall every ~15 s, all delivered in order (`--spike-pct`,
`--burst-every`, `--stall-every`, `--stall-ms` change them; `--calm S`
keeps the first S seconds quiet, as a lobby's pings would see them).

badnet.py used to time with `time.monotonic`, which ticks every 15.6 ms on
Windows and added about 20 ms to every round trip through it (a UDP echo
at `--rtt 4`: 25 ms, now 5.5 ms). It uses `perf_counter`,
`timeBeginPeriod(1)` and short sleeps now; badnet numbers in the Results
before 2026-11-26's jitter rows ran 20 to 25 ms high.

### Soak

`tools/scripts/gen_net_soak_pad.py` turns a console's route script into
hours of seeded walking, attacks and magic, held 60 to 300 frames at a time
so the script stays short. 212,000 frames are two hours at 34 ms a frame:

```powershell
python tools/scripts/gen_net_soak_pad.py --route tools/scripts/four_players_pad.txt --until 2150 --seed 1 --frames 212000 --out host_soak.txt
python tools/scripts/gen_net_soak_pad.py --route tools/scripts/net_join_pad.txt --until 1960 --seed 2 --frames 212000 --out join_soak.txt
```

Run them as above with `GDL_FRAMES=212000` and `GDL_STATEHASH_EVERY=300`;
with `GDL_NET_PACE=0` it takes about six minutes on the PC, without it the
two hours.

## Results

| Date | Run | Result |
| --- | --- | --- |
| 2026-11-21 | pc64 host and pc64 joiner on one PC, 6,000 frames, player 2 joining in the Tower from the second console | Host, joiner and the one-console reference MATCH at all 200 lines; the host logged 179 state checks matched. |
| 2026-11-21 | The same, the joiner with `GDL_START_WAVE=0x100` (a different game) | `DESYNC at frame 810` on both; with `GDL_NET_DESYNC=stop` the joiner exits 4. |
| 2026-11-21 | The joiner stops at frame 1,500 | The host logs `player 2 left at frame 1501` and plays on. |
| 2026-11-21 | The host with a save (2 files, 11 KB) | The joiner gets both files and the runs MATCH. |
| 2026-11-21 | Paced, 300 frames | 10.8 s with start-up: 34 ms a frame. |
| 2026-11-21 | The Switch (gdl.nro, hardware) hosting over Wi-Fi, a pc64 joiner on the PC as player 2, 6,000 frames, delay 2, paced | MATCH at frames 30 to 6,000; both reached 6,000 in about 206 s, no desync, 6 `state checks matched` lines on the Switch. The host's save sync wasn't exercised (its user folder was empty). |
| 2026-11-21 | Soak: two pc64 consoles, two hours of play (212,000 frames), unpaced, the joiner with a save of its own | MATCH at all 706 lines; the host logged 7,049 state checks matched and no desync, 375 s. The joiner's own save files were byte for byte unchanged. The play never reached a point where the game saves, so neither side wrote a save. |
| 2026-11-26 | Protocol 2, pc64 host and joiner, 6,000 frames, unpaced | MATCH host, joiner and reference. Largest datagrams: pads 90 bytes, merged pads 140. |
| 2026-11-26 | The same through badnet.py: 100 ms round trip, ±5 ms jitter, 5% loss each way | MATCH all three; about 1,300 datagrams lost each way; 237 s unpaced (the round trip is longer than the 2-frame delay). |
| 2026-11-26 | Through badnet.py with 1% duplicates, 2% reordered, the joiner moved to a new port at 30 s and 5 s with nothing getting through at 60 s, the host with 52 KB of saves | MATCH all three. The host followed the new port; both showed "Waiting for ..." at frame 1,443, logged the link lost, then back. Save chunks 1,025 bytes. |
| 2026-11-26 | A protocol 1 joiner (a script) | The host answered in protocol 1 (T_HERE, then T_REJECT "another build") and logged it; a protocol 2 packet with a wrong key got no answer. |
| 2026-11-26 | The joiner exits at frame 1,500 | The host logs `player 2 left: the player left (from frame 1503 on)` and plays on to 3,000. |
| 2026-11-26 | Paced, delay 4, the joiner's clock 0.7 ms a frame slow (`GDL_NET_SKEW_US=700`), 1,800 frames | Without the time sync its pads reached the host 0.9 frames late on average (the host waited every frame), 64.9 s; with it they arrived 1.2 to 2.5 frames early, 63.9 s. MATCH both. |
| 2026-11-26 | The delay from the pings (`tools/scripts/netrun.py`), pc64 host and joiner, 3,000 frames, unpaced | Straight on one PC: round trip 0.2 ms, delay 2. Through badnet.py at `--rtt 50`, `100` and `200` (±5 ms jitter, 2% loss): the host measured 73, 131 and 224 ms (badnet adds about 25 ms on Windows, one 15.6 ms timer tick each way: a plain UDP echo through it at `--rtt 100` measures 132 ms at the 90th percentile too) and picked 4, 6 and 8 frames. Host, joiner and the one-console reference at that delay MATCH in all four. |
| 2026-11-26 | `GDL_NET_REBIND` (a new socket, as after the Switch wakes) on the joiner at frame 1,500 and the host at 2,500, 4,000 frames | The host followed the joiner's new port; MATCH all three. |
| 2026-11-26 | Both lobbies busy 20 ms a pass (`GDL_NET_LOBBY_BUSY_MS=20`), straight and through badnet at `--rtt 100` | 0.3 ms and 131.5 ms, as without the busy lobbies (0.2 and 131); none of the 20 samples was read at once, so all were corrected. Delay 2 and 6, MATCH all three. |
| 2026-11-26 | pc64 host and the Switch Lite joiner over Wi-Fi | The host counted 386 "state checks matched" by frame 5,400, where 180 were due: a late or doubled T_INPUT brought an older hash again and was checked again. Only a newer hash is checked now. |
| 2026-11-26 | Jitter: pc64 host and joiner, paced, 5,400 frames (185 s), badnet `--rtt 4 --wifi` with a quiet 12 s lobby, the joiner `GDL_NET_BEAT_US=4500` (the Switch's 30/60 Hz beat), seed 3; waits from the `session stats` lines | Before (auto picks 2, no raise): host 119 waits, 2,565 ms in all; joiner 37, 1,642 ms. A fixed delay 3: host 17, 727 ms; joiner 19, 891 ms. With the raise (2, 3 at frame 429, 4 at 1,563): host 21, 546 ms; joiner 25, 602 ms. MATCH in all. |
| 2026-11-26 | The same, seed 5 | Before: host 35 waits, 1,194 ms; joiner 38, 1,215 ms. With the raise (2, 3 at 1,546, 4 at 4,404): host 34, 685 ms; joiner 25, 535 ms. MATCH. The waits left at delay 4 are the 100 to 200 ms stalls themselves. Time sync stayed within ±1 ms. |
| 2026-11-26 | A clean link (badnet without `--wifi`, the beat on) | No waits; the delay stays where the pings put it. |
| 2026-11-21 | Soak: the Switch hosting the same pads, a pc64 joiner, an hour of play | `DESYNC at frame 3390`: only one item, a pickup, differed (the RNG, players and enemies stayed the same). PowerupGot (items.40.c) picks the pickup's countdown by `item->opener == -1`, and `opener` is a plain `char`: -1 on the PC, 255 on the Switch's arm64, where `char` is unsigned, so the Switch counted from 15 instead of 8. The Switch build now takes `-fsigned-char`, as the Xbox's compiler had it. |
