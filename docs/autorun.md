# Autorun: reaching a level headless

Test drivers for the boot path ([boot.md](boot.md)) that get the player
into a level and report what happens there, without a window or a person
at the pad. They live in `src/platform/boot/autorun.c` and run at each
frame end on the game thread. All of them need the fixed clock and a pad
script, like any repeatable run ([determinism.md](determinism.md)).

| Variable | Meaning |
| --- | --- |
| `GDL_WARP` | a level code, e.g. `A1`: once player 1 has stood in the Tower for 30 frames, go to that level |
| `GDL_WATCH` | log player 1's health, position and state every N frames, and every frame health drops; `-1` logs drops only |
| `GDL_GOD` | `1`: player 1's health never goes down (drops are still logged with `GDL_WATCH`) |
| `GDL_WOBJS` | `1`: when player 1 starts playing in a level, log its world objects (index, name, flags, trigger, position, radius), walking their tree from index 0 as `_FindWORLDOBJ` does |
| `GDL_TELEPORT` | `x,y,z`, or a world object's name such as `A1ELEV1`: 30 frames after player 1 starts playing in a level, put them there (on an object: its position plus `GDL_TELEPORT_Y`, default 0.5, up) |

## The warp

The game has its own debug wave select (`set_wave`, an options-menu
entry not reachable in the retail menus). Choosing a wave there stores it
at 0xBD4D44 and sets `skip_wave` to 0x10000 plus the wave; with
`skip_wave` at 3 or more every player is asked to leave the level, and
when `game_wave` is negative `_next_world` takes the stored wave instead
of the players' own. The warp does the same three writes once player 1
is playing in the Tower, then, when the level has loaded, puts
`game_wave` back to the level as a normal entry would.

A wave is the world number shifted left 8 bits, or'd with the level
index; `_FindWave` turns a code such as `A1` into one, from the letters in
the game's `worlddatas` table. The Tower is `L1`. The log names each wave
with its world: `A1 (castle)`.

The disc's `LEVELS/level<code>` folders list the codes.

## Getting to the Tower

`tools/scripts/replay_pad.txt` up to frame 2150 takes the title, a new
game, name entry, character select and the opening text. With it, player 1
is in the Tower at frame about 800, the warp fires at 829 and player 1
stands in A1 at frame 1176:

```sh
sed -n '1,/^2150/p' tools/scripts/replay_pad.txt > build/autorun/tower.txt
GDL_HEADLESS=1 GDL_FIXED_CLOCK=1 SDL_AUDIODRIVER=dummy \
GDL_DISC_DIR=<main checkout>/assets/disc GDL_USER_DIR=build/autorun/user \
GDL_PAD_SCRIPT=build/autorun/tower.txt GDL_WARP=A1 GDL_WATCH=300 \
GDL_FRAMES=2100 build/w32/boot/gdlboot.exe
```

```
boot: warp: frame 829, Tower to A1 (castle)
boot: warp: frame 1176, in A1 (castle) (from L1 (tower))
boot: watch: frame 1377, health 495.8 (-4.2), pos 0.00 -2.52 -12.00, state 1
```

### Onto the first level's lifts

A1's moving platforms are the world objects `A1ELEV1`, `A1ELEV2`,
`A1ELEV3` and `A1ELEV666` (flags 0x80103006, trigger type 2584 or 538).
With `GDL_TELEPORT=A1ELEV1` added to the run above, player 1 stands on the
lift by the stairs from frame 1205 and, with no enemy in reach, loses 4.2
health about every 30 frames:

```
boot: teleport: 0.00 -2.55 -12.00 to 46.84 6.50 47.39
boot: watch: frame 1278, health 495.8 (-4.2), pos 46.84 5.97 47.39, state 1
boot: watch: frame 1308, health 491.5 (-4.2), pos 46.84 5.97 47.39, state 1
```

## Recording a route

To make a route through a level, play it once in a window with the fixed
clock and `GDL_PAD_RECORD=route.txt` (docs/xapi.md), then replay it
headless with `GDL_PAD_SCRIPT=route.txt`. A recorded run of
`replay_pad.txt` with the A1 warp replayed to the same frames (SHA-1 of
frames 600 to 1600). Recording a run that uses `GDL_WARP` or
`GDL_TELEPORT` needs the same variables on the replay.

No speedrun or TAS input files exist for the Xbox game (TASVideos and
speedrun.com list none), so routes come from recordings or are written by
hand.

Frame numbers in a pad script after the warp count from the start of the
run, so moves in the level start after the "in" frame.

## Addresses

From the retail XBE; names in brackets are the PDB's.

| Address | What |
| --- | --- |
| 0xBD4D08 | `[game_wave]` |
| 0xBD4C10 | `[skip_wave]` |
| 0xBD4D44 | the debug menu's wave (`set_wave`, `_NextWorldLevel`) |
| 0x135644 | `[TowerWave]` |
| 0xBD4B8C, 0xBD4B24 | world and level of the loaded wave (`_LoadGauntWorldStart`) |
| 0x11DB50 | `[worlddatas]`, 14 entries of 0x2C: id, name at +4, letter at +0xF |
| 0xBB4F60 | `[players]`, 4 of 0x6140: position at +0x44 (`objgrp.worldmat[3]`), the model node at +0x74 (`objgrp.node`; its matrix is what the world matrix is rebuilt from), `rootpos` +0xD0, `state` +0xE8 (1 playing), `prevpos` +0x9E0, `health` +0x3658 |
| 0xBAC2E4 | `[WorldBase]`: the level's `worldobj` array, 0x3C each: `desc[16]`, `flags` +0x10, `triggertype` +0x14, `pos` +0x1C, next sibling's index +0x2C and first child's +0x2E (int16, -1 for none), `rad` +0x30 |
| 0x49940 | `[_FindWave]` |
