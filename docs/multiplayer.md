# Multiplayer guide

Two to four devices play one game together, one player on each. Windows,
Linux, the Steam Deck, the Mac, the Switch and Android can all play with each
other.

Everyone needs:

- the same version of Legacy Unbound,
- their own copy of the game files.

## On the same network (LAN)

1. Start the game on every device.
2. On one, choose **Host a LAN game**. Its screen shows its address and who
   has joined.
3. On the others, choose **Join a LAN game**. They find the host by
   themselves.
4. Each joiner presses **A** (**B** on the Switch, **Z** on a keyboard) when
   ready.
5. The host presses **Start** (**Plus** on the Switch, **Enter** on a
   keyboard).
6. In the game, each player joins with Start on their own controller.

## Over the internet

1. On one device, choose **Host online**. Its lobby shows a six-character
   **room code**. Send it to your friends.
2. On the others, choose **Join online** and enter the code. On a pad, up and
   down change a letter, left and right move.
3. Each joiner presses **A** (**B** on the Switch, **Z** on a keyboard) when
   ready.
4. When everyone is ready, the host presses **Start**.

### Invite friends

In the online lobby, the host presses **RB** (**R** on the Switch) for an invite
link to send, and a QR code to scan with a phone:

- **Windows, Linux, Mac, Steam Deck:** **A** copies the link. **Ctrl+C**
  (**Cmd+C** on a Mac) does too, without opening anything.
- **Android:** **A** opens the share menu and **Y** copies the link. Come back
  soon: the room closes after two minutes away.
- **Switch:** scan the code with a phone, then send the page's link from there.

On a computer the link opens the game straight into the room, if the launcher has
been opened there at least once; if not, use the code. On Android it opens the
game with the room filled in; choose **Join**. On a Switch, choose **Join
online** and type the code.

**Join online** can paste, too: copy the code or the link, then press **Y** on a
pad or **Ctrl+V** on a keyboard.

### The server

The server is built in, so there's nothing to set up. Devices talk straight to
each other where they can. Where a router or a VPN won't allow that, the game
goes through the server. The lobby shows which one each player has: "Direct",
"Relayed", "LAN", "via host" or "connecting".

### Find a game

**Find a game** on the start screen lists rooms anyone can join. Pick one, or
press **Y** (**X** on the Switch) to join the first open one.

To list your own room, set **Who can join** to **Anyone** in the room
settings. Rooms are private until you do. The game makes up a listed room's
name; players never type one.

## Room settings

In the lobby, the host presses **X** (**Y** on the Switch). Everyone plays with
the settings the host picks:

- who can join, how many players, and whether new players may still join
- the difficulty
- whether shots pass through, stun or hurt other players
- **Room name**: the name shown in **Find a game**
- **Best connection hosts**: moves the host's place to the player with the
  best connection, at a level load
- **Card details**: shows each player's link and signal, or round trip and loss

### Your own settings

Graphics, button pictures, both volumes, stereo, screen position and the
compass are each player's own. Changing them in the pause menu changes only
your device. The difficulty and **Multiplayer Mode** are shared by everyone.

## Your characters

You play your own saved characters, or make a new one, and keep what you earn.

The other players' devices get a copy of all your saved characters for the
game. They never add them to their own saves, and nothing another device sends
is written to yours.

## Quick chat

Hold **Back** (**minus** on the Switch) and press a direction. Everyone sees
the phrase for a few seconds, with your hero's name.

| Hold Back and press | PC keyboard | Phrase |
| --- | --- | --- |
| D-pad up | F1 | Need food! |
| D-pad right | F2 | Over here |
| D-pad down | F3 | Wait for me |
| D-pad left | F4 | Ready |
| Top face button | F5 | Good game |

## Leaving and dropping out

- **To leave,** hold **Back and Start** (**minus and plus** on the Switch) for
  two seconds.
- **If a connection hiccups,** the game waits and carries on when it comes
  back. After 20 seconds of silence, that player drops out and the others play
  on.
- **If the host leaves,** another player becomes the host and the game goes
  on. Online, the room and its code stay with the new host.

### Getting back in

If your connection drops in an online game, choose **Join online** with the
same room code within five minutes, on the same device. You take back your own
place and character.

This doesn't work if you left on purpose, or if the host has changed since.

## Input delay

The game picks how long to wait for everyone's button presses, so they feel
the same on every device. The lobby shows the delay it will use:

| Round trip | Delay |
| --- | --- |
| Up to about 90 ms | 2 frames |
| Up to about 125 ms | 3 frames |
| Slower | 4 frames |

A longer delay means fewer corrections, where another player's character
slides back into place.

## The server

The game uses my public server, `legacy-unbound.duckdns.org:47475`. If that
name doesn't answer, it tries the same server's backup name,
`legacy-unbound.webredirect.org`. [Privacy](privacy.md#online-play) says what
the server sees.

To use your own server, set its address in `gdl.ini` on every device:

```ini
[net]
server = your.server.example:47475
```

`server = off` turns online play off. [online.md](online.md#running-your-own-server)
shows how to run a server on a small cloud machine or a home PC.

## More

- [Troubleshooting multiplayer](troubleshooting.md#multiplayer)
- How it works inside: [netplay.md](netplay.md), [online.md](online.md) and
  [rollback.md](rollback.md)
