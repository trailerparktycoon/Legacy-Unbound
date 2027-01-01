# State hash: do two builds play the same game?

Multiplayer needs every machine to compute the same game from the same button presses. The
game can log a hash of its state, so two builds that play the same pad script should give
the same lines. The first line that differs says which part went wrong, and a dump of that
frame names the field.

- [Turn it on](#turn-it-on) and [check two runs](#check-two-runs)
- [Real rules](#real-rules): enemies fight, damage counts, old saves load
- [The same fight everywhere](#the-same-fight-everywhere)
- [Uninitialised locals](#uninitialised-locals)
- [The same game at every aspect](#the-same-game-at-every-aspect)

## Turn it on

| Variable | Meaning |
| --- | --- |
| `GDL_STATEHASH=<file>` | On: one line every `GDL_STATEHASH_EVERY` frames to the file. |
| `GDL_STATEHASH_EVERY=N` | Frames between lines; 30 (about a second at the game's rate). 1 narrows a divergence to its frame. |
| `GDL_STATEHASH_DUMP=A[:B]` | Also writes every hashed field's value at the sampled frames A to B to `<file>.dump`. |
| `GDL_STATEHASH_PSYS=1` | Adds the particle systems to each line. The drawing runs them, not the game, so `all=` leaves them out. |

On the Switch, put them in `env.txt`, or after the NRO on nxlink's command line.

A line looks like

```
2160 all=FD2D3ECE6FF086B4 seed=2FF836F5 p=8CDFCFE8,E6B35360,E6B35360,E6B35360 e25=4A3E466D i487=BC6EE3DC
```

In order: the frame, the hash of everything, the game's random seed, each player, the
enemies and how many, and the items and how many.

## What is hashed

`src/game/statehash.c` reads the decomp's structs by field name, so the
same code runs on every build:

- `sRandomSeed`.
- Each of the four players: type, states, action, the world matrix, the
  animation's sequence and frame, angles, position, attributes, power,
  pushes and knockback, damage and attack state, health, keys, potions,
  experience, gold.
- The enemies (`NumEnemies` of the 25 slots): type, state, action, world
  matrix, animation, health, timers, position, angles, destination,
  speeds, AI modes and counters.
- The items (`NumItems`): world matrix, animation frame, active state,
  action, health and the scalar words of the per-type data.

Only values are hashed. Pointers and padding are left out, so a 64-bit build hashes the
same as a 32-bit one.

## Check two runs

`tools/scripts/lockstep_pad.txt` starts a new game, then walks, attacks and casts for about
9,000 frames. `gen_lockstep_pad.py` makes it. `GDL_START_WAVE=0x100` starts it in A1. On the
PC, from a scratch folder:

```powershell
$env:GDL_HEADLESS = "1"; $env:SDL_AUDIODRIVER = "dummy"; $env:GDL_FIXED_CLOCK = "1"
$env:GDL_DISC_DIR = "<main checkout>\assets\disc"; $env:GDL_USER_DIR = "$PWD\user"
$env:GDL_PAD_SCRIPT = "<worktree>\tools\scripts\lockstep_pad.txt"; $env:GDL_STUBS = "continue"
$env:GDL_START_WAVE = "0x100"; $env:GDL_STATEHASH = "statehash.txt"; $env:GDL_FRAMES = "11300"
<worktree>\build\pc64\RelWithDebInfo\gdl.exe | Out-Host
python <worktree>\tools\scripts\statehash_diff.py statehash.txt <other run>\statehash.txt
```

`statehash_diff.py` prints `MATCH`, or the first differing frame and its parts. With `--dump`
and two dumps of that frame, it lists the fields.

On the Switch, pass the same settings through nxlink, copy the pad script to
`sdmc:/switch/gdl/`, and use a new `GDL_USER_DIR` so the player's saves aren't touched.

**From a desync report:** it holds the session's button presses
([netplay.md](netplay.md), "A desync report"). `tools/scripts/desync_replay.py run` plays
them on two builds and names the first frame that differs.

## Real rules

Two builds can agree and both be wrong, such as when enemies never attack. So
`GDL_GAMECHECK=<file>` (`src/game/gamecheck.c`) counts what happens in the game, with a line
every 30 frames:

```
frame 2400 mode 0x4010 hp 500.0,500.0,500.0,500.0 attacks 0 hits 0 struck 12 damage 0 pickups 0 deaths 0 over 0
```

| Count | What |
| --- | --- |
| `attacks`, `hits` | enemies starting an attack, and landing one |
| `struck` | frames an enemy's health fell |
| `damage` | frames a player's health fell |
| `pickups` | frames a player's gold, keys, potions, crystals or health rose |
| `deaths`, `back` | a player dying, and coming back |
| `over` | game over |

`tools/scripts/gamecheck.py --exe <gdl> --disc <disc>` plays four runs into A1 with damage
on. CI runs it first:

- **idle:** player 1 stands still. Enemies attack, player 1 dies and comes back.
- **fight:** player 1 swings among them, and both sides land hits.
- **pickup:** player 1 walks to a gem, and their crystals go up.
- **save:** a save from this build and every released version's
  ([old-saves.md](old-saves.md)) load with the right name, class, level, experience, gold and
  crystals, and nothing in them is past the limits an online game holds a character to.

`--no-damage` checks the check: with damage off, idle and fight must fail.

`GDL_GAMECHECK_ITEMS=<frame>` lists every powerup in the level at that frame, to plan a
route. Food heals only a hurt player.

## The same fight everywhere

`tools/scripts/fighthash.py` plays the fighting run with damage on, for 1,500 frames with a
hash each, and prints `fight-hash <digest>`. It fails if the enemies never hit.

This exists because a compiler difference once made enemies harmless on every platform but
Windows.

- **The Mac and the PC** each run it. The digest goes in `build/fight-hash.txt`, and both
  must be the same. When they aren't, compare `build/ci-state/fighthash/statehash.txt` (the
  Mac) with `build/ci-pc64/fighthash/statehash.txt` (the PC).
- **The Android emulator** plays the same fight against the Mac's file, frame by frame.

The [screen tour](screen-tour.md) does the same for what the screens show.

## Uninitialised locals

The original reads a few local variables it never set. Each compiler leaves something
different there, so two platforms can play the same buttons differently. Two were found, both
at G1's locked doors, and are set to zero in `src/game/patches.txt`.

`tools/scripts/uninit_check.py` catches the class with one compiler. The
game is built twice with `-ftrivial-auto-var-init=zero` and `=pattern`,
and each build plays the same routes:

- gamecheck's fight;
- four players in A1;
- the screen tour's level route;
- two players fighting by each of G1's doors (`GDL_SCREENLOG_WARP` puts
  them there).

Any difference in the state hash or the whole-state digest (`GDL_CANON_DIGEST`,
`tools/scripts/xplat_diff.py`) is a local that was read before it was set. CI runs it on the
Mac. MSVC has no such switch.

**Results nobody returned.** A call through the wrong prototype reads a leftover register,
which the fill above can't reach. `tools/scripts/proto_check.py` finds those by comparing
each call with the function it reaches ([build.md](build.md), "Calls that disagree").

**Pointer size.** Game code must test `GDL_PTR32`, not `__SIZEOF_POINTER__`, which MSVC
doesn't define. CI's lint step checks this (`tools/scripts/ptr_gate_check.py`).

## The same game at every aspect

Players online can each have their own picture: 4:3 or wide, 30 or 60 fps, with or without
MSAA. None of that may change the game.

- **What wakes and spawns** is always tested against the 4:3 view
  (`src/game/game_wide.c`). The wide picture is drawn beside it.
- **Fading** is the one thing the game reads back from the drawing. A node that only the
  wide picture shows gets its value put back after the frame.

`tools/scripts/drawcheck.py` plays the fight in A1 and D1 at 4:3, and at 21:9 with
interpolation and MSAA. It fails at the first frame whose state hash or fades
(`GDL_ALPHA_DUMP=<file>`; `GDL_ALPHA_DUMP_NODES=1` lists each node) differ. CI runs it on both machines.

## Results

11,300 frames in A1 (2026-11-21):

| Runs | Result |
| --- | --- |
| pc64 twice | the same |
| pc64 at 4:3 and at the default shape | the same |
| pc64 and the Switch | the same, once a stack value in `NewItem` was set to zero |
| pc64 with every maths call nudged up by the smallest step | the same |
| pc64 with them nudged down | only signed zeros differ |
| pc64 with `char` unsigned | the same here. A later test found a value that differs, so the Switch builds with `-fsigned-char` |
