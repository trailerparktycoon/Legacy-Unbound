# Joining and coming back: the last gaps

Three ways of joining a game under way still failed after 0.9.9's fixes.
This page is the design of their fixes: the cause, what changed, the
packets, and which versions play together. How joining works as a whole is
in [netplay.md](netplay.md) ("Joining mid-game") and
[online.md](online.md) ("Rejoining").

| | What went wrong | Where the fix is |
| --- | --- | --- |
| 1 | The host's console stops while a newcomer is still getting the game. The others play on with a new host; the newcomer sees "Connection lost". | The game |
| 2 | A player's console crashes, and another console in the same house joins. The server offers it the crashed console's place, which the game keeps for that console, so it is refused. | The server |
| 3 | All four places have been played. Someone who left can't come back, and no one else can take their place. | The game and the server |

## 1. The host stops while a newcomer is getting the game

**Cause.** Only the host knows a console that is still catching up. The
players left choose a new host among themselves, and the newcomer isn't one
of them. It waits for a host that is gone.

**Fix.** The newcomer notices, and joins again by itself through the new
host:

- The host says goodbye to a console that is still joining too. Without a
  goodbye, five seconds of silence count: by then the others have a new
  host.
- On the join page it asks again at once. Once its game has started (it is
  catching up), the game starts again, as it does after a session, and goes
  straight back to the join page.
- Online it keeps its place in the room and asks the server where the host
  is now. On a LAN the host tells a newcomer the other players' addresses
  from the start, and it asks each of them: only a host answers.
- Its player sees "The host left. Joining the game again." and then the
  progress of the new join. B stops it. It asks for up to a minute, and
  stops at once when the new host refuses it for a reason that won't
  change.
- Once its first frame is set it plays on without joining again: the new
  host takes it in from that frame, also when only the old host had told it
  (netplay.md, "Host migration", step 5).

The same happens when only the newcomer's link to the host drops. The host
then starts that console's join over instead of going on with the old one.

A planned move of the host (Best connection hosts) now waits until the
newcomer is in.

**Not chosen: the new host takes the transfer over.** Every console has the
session's log, so it could be done. But the newcomer may hold frames that no
one left in the game has: those would have to be undone in a game that is
already playing them. Joining again costs the seconds the catch-up takes
(about 4 on a PC and 17 on a Switch for three and a half minutes of play),
in a case that is rare, and uses only code every join uses.

When the host goes silent without a goodbye, one player alone can't go on
before the timeout (netplay.md, "Host migration", step 4). With one player
and a newcomer, that player has the game from then on, and the newcomer,
whose own wait for the host is as long, joins it again there.

## 2. Two consoles in one house

**Cause.** The server knew the owner of a kept place by its public address,
which every console in a house shares.

**Fix.** It also looks at the console's address on its own network, which
every version of the game already sends when it joins. A second console gets
another place. online.md, "Rejoining", has the order in which places are
given.

**Not chosen: a random tag for each console.** Exact, but only new versions
would send it, so the fix would wait for everyone to update.

## 3. All four places played

**Cause.** A newcomer plays the whole session again from its log. The log
of a place that had another player has that player's saves in it. The
newcomer had one set of characters for the place, its own, so the other
player's saves would have gone over them, on its disk too. So a place was
only ever given once.

**Fix.** The characters belong to a player, not to a place:

- Each player who joined mid-game is kept with the frame they started at.
  Every console changes the place's characters at that frame, whether it is
  playing it live or catching up.
- While a newcomer catches up, what an earlier player saves in its place
  stays in memory. Its disk opens for it at its own first frame.
- Any place with no player in it can be taken: one no one had, one whose
  player left, and one whose player dropped out, once the five minutes in
  which they can take it back are over. A console that comes back on a LAN
  gets the place it had.
- The host tells the server when a player left on purpose. That place is
  anyone's then, and the server offers it before one it keeps for a player
  who may come back.

A player who left on purpose comes back as a newcomer: with the characters
as they last saved them, not where they stood.

When the only place left is kept for a player who lost the connection, the
newcomer reads "The last place is kept for a player" and in how many
minutes to try again.

**A host that left or crashed** may come back in the same way, as a new
player in a place of the others' that is free. The new host tells the server
that it keeps no seat for the old one, so the server doesn't offer it the
place it had.

**The first host's own place** (since 0.9.10). Player 1's place is given
again like any other once its host is gone, as the last one free; its player
then isn't the host. 0.9.9 can't play with a player 1 who came mid-game.
0.9.10 was released with a net id of its own, so the two never meet. But the
change was made so that builds with and without it could share a net id, and
that is still in the code:

- Each joiner says at the end of every `T_INPUT` what its build knows
  (`NETW_KNOWS_FIRST_SEAT`), and a newcomer says so with every hello
  (`T_KNOWS`). 0.9.9 reads neither.
- The host gives the place only when the newcomer and every player in the
  game can have it so. The host asks nobody else: what it knows of a player
  goes with the player, and a new host starts with nothing and waits for
  each one's next pads. With a 0.9.9 console among them the game holds three
  players, as in 0.9.9, and the next one reads that it is full.
- Once the place has been given in a session, a 0.9.9 console can't come in
  any more, also at another place: it would have to play that player's
  frames from the log. It reads that the host has another build.
- The options stay the first host's: a later player 1 doesn't save them as
  its own (savestore.c, `options_mine`).

**Not chosen: letting a player who left take the place back the way a
dropped player does.** It would work only online, with the same host, and
for that player alone.

## Packets

| Packet | Change |
| --- | --- |
| Server: JOIN, KEEPALIVE | None. The local address in them is now used. |
| Server: DROP | One more byte, in what was padding: 1 when the game keeps the seat for nobody (its player left on purpose, or was the host and another took over), so the server needn't keep the place. An older server doesn't read it, and an older host says 0. |
| Game: T_BLOB (the saves a newcomer gets) | Each mid-game player's entry also has their first frame (4 bytes): seat, first frame, length, characters. The list can have several entries for a place. |
| Game: T_REJECT | A new reason, 8: the place is kept; the minutes follow. |
| Game: T_WELCOME | One more byte at the end, 1: the game is under way. |
| Game: T_ROSTER | Sent to a newcomer during its whole join, not only while it gets the saves, and without players who dropped out. |
| Game: T_BYE | Sent to a newcomer too. |
| Game: T_INPUT (0.9.10) | One more byte at the end: what the joiner's build knows. 0.9.9 doesn't read it. |
| Game: T_KNOWS, 33 (0.9.10) | New: one byte, the same, just before each hello. 0.9.9 drops it as a type it doesn't know. |
| Game: T_ROSTER (0.9.10) | From a host that took the place over, port 0's two addresses at the end. 0.9.9 doesn't read them. |

The network protocol stays 7. These changes are between consoles of one
build, which is all a game takes (the hello's build check), so they need a
new net id, not a new protocol number.

## Which versions work together

| | Old server | New server |
| --- | --- | --- |
| **Old game** | As today | 2 is fixed. 1 and 3 as today |
| **New game** | 1 and 3 work, except that the server may offer a returning player a place that is kept for someone else, and an old host its own place for five minutes, where it is turned away. 2 isn't fixed | All three |

Consoles in one game need the same version, as before. The server can be
updated before or after the release.

## Tests

- `go test ./...` in `server/`: `rejoin_test.go` (which place a console
  gets).
- `xapi_store`: a place that had other players, and what reaches the disk.
- `tools/scripts/net_rejoin.py`: whole sessions of the game's network and
  save code, with a small game in place of the real one, on a LAN and
  through a local relay. It needs no game files. For 1 the host crashes or
  leaves at each stage of a join (`GDL_NET_LATE_END`, netplay.md), stands
  still for 12 seconds, or loses only the newcomer.
  `--other` takes the `xapi_session` of another version with the same net
  id, and `--other-is` the consoles that run it, for games of two versions.
