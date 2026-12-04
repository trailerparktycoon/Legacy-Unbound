# State hash: do two builds play the same game?

Step 1 of the multiplayer spike (input lockstep needs every machine to
compute the same game from the same pads). The game builds (`gdl.exe`
from `-DGDL_GAME_C=ON`, and `gdl.nro`) can log a hash of the game's state
every second; the same pad script on two builds should give the same
lines. The first line that differs says which part of the state went
first, and a dump of that frame names the field.

## Turn it on

| Variable | Meaning |
| --- | --- |
| `GDL_STATEHASH=<file>` | On: one line every `GDL_STATEHASH_EVERY` frames to the file. |
| `GDL_STATEHASH_EVERY=N` | Frames between lines; 30 (about a second at the game's rate). 1 narrows a divergence to its frame. |
| `GDL_STATEHASH_DUMP=A[:B]` | Also writes every hashed field's value at the sampled frames A to B to `<file>.dump`. |
| `GDL_STATEHASH_PSYS=1` | Adds ` psN=` to each line: the particle systems (N live) by their plain fields and the particle clock. The draw runs them, not the game, so `all=` and netplay's desync check leave them out; rollback's check compares them (docs/rollback.md). |

On the PC they are environment variables. On the Switch they go in
`env.txt` or, better for a test, after the NRO on nxlink's command line
(`nxlink -s gdl.nro GDL_STATEHASH=sdmc:/switch/gdl/statehash.txt`):
`GDL_NAME=value` arguments win over `env.txt`, as gdlrc's do.

A line looks like

```
2160 all=FD2D3ECE6FF086B4 seed=2FF836F5 p=8CDFCFE8,E6B35360,E6B35360,E6B35360 e25=4A3E466D i487=BC6EE3DC
```

the frame, the hash of everything, the game's `rand` seed
(`sRandomSeed`), each player, the enemies (and how many) and the items
(and how many).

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

Only values are hashed, floats by their bits. Pointers and padding are
left out, so a 64-bit build at other addresses hashes the same. For items
that means the per-type data words that hold a pointer on the Xbox, and on
64-bit builds the transporter's and rotator's real pointer, which lands in
the last data word (`shared/item.h`).

## Check two runs

```powershell
python tools/scripts/gen_lockstep_pad.py        # tools/scripts/lockstep_pad.txt
```

That script is `replay_pad.txt`'s route through the menus (a new game, a
one-letter name, the first character) and then about 9,000 frames of
seeded walking, attacks and magic. With `GDL_START_WAVE=0x100` the game
skips the Tower and the walking happens in A1. pc64, from a scratch folder
with an empty user folder:

```powershell
$env:GDL_HEADLESS = "1"; $env:SDL_AUDIODRIVER = "dummy"; $env:GDL_FIXED_CLOCK = "1"
$env:GDL_DISC_DIR = "<main checkout>\assets\disc"; $env:GDL_USER_DIR = "$PWD\user"
$env:GDL_PAD_SCRIPT = "<worktree>\tools\scripts\lockstep_pad.txt"; $env:GDL_STUBS = "continue"
$env:GDL_START_WAVE = "0x100"; $env:GDL_STATEHASH = "statehash.txt"; $env:GDL_FRAMES = "11300"
<worktree>\build\pc64\RelWithDebInfo\gdl.exe | Out-Host
python <worktree>\tools\scripts\statehash_diff.py statehash.txt <other run>\statehash.txt
```

The Switch takes the same settings as nxlink arguments, with
`GDL_FIXED_CLOCK=1` (it isn't headless), the pad script copied to
`sdmc:/switch/gdl/`, and a new `GDL_USER_DIR` for each run so the
player's saves are neither read nor written.

`statehash_diff.py` prints `MATCH`, or the first differing frame and its
parts; with `--dump` and two dumps of that frame it lists the fields.

## Results

| Date | Runs | Result |
| --- | --- | --- |
| 2026-11-21 | pc64 against pc64, 11,300 frames | MATCH at all 376 lines. |
| 2026-11-21 | pc64 at 4:3 against the default aspect | MATCH: the view's shape doesn't reach the game state. |

| 2026-11-21 | pc64 with every libm call the game makes (sin, cos, tan, atan, atan2, acos, log, exp) 1 ulp up, then 1 ulp down | Up: MATCH. Down: only signed zeros differ (`sin(0)` nudged below zero rounds to `-0.0f`), from frame 810 in some items' angles and for a while in player 1's facing. |

| 2026-11-21 | pc64 against the Switch (gdl.nro, hardware), 11,300 frames | RNG seed, all four players and all enemies MATCH at every line. Items differ from frame 810: a dump of that frame showed only `worldmat[3][3]` of 236 items, 0 on pc64 and 0x00000055 on the Switch, stack garbage from NewItem (below). |
| 2026-11-21 | pc64 against the Switch with the NewItem fix, 11,300 frames | MATCH at all 376 lines: seed, players, enemies and items. |
| 2026-11-21 | pc64 with `char` unsigned (`/J`, as on the Switch's aarch64) | MATCH with signed `char`: no game value reached depends on it in this run. A later LAN soak found one that does (`struct item`'s `opener`, docs/netplay.md); the Switch build takes `-fsigned-char` since. |

NewItem (`items.16.c`) builds the item's matrix in a stack local and never
sets `tmat[3][3]`, so SetItem copies whatever the stack held. The original
does the same. `src/game/patches.txt` sets 0.0f in the copy (what the PC
builds had), and pc64's hashes are unchanged by it.

The libm test is the worst case of two C libraries disagreeing: every one
of about 6.5 million calls was off by an ulp, where real libraries differ
on a small share of inputs. The game stores its results as floats, so the
double's last bit reached a float only twice in the whole run. Signed zero
still matters to a lockstep game (`atan2(-0.0f, x)` is -pi, not pi), so
the hash keeps it, but no gameplay value moved.

The first pc64 runs differed in the items from frame 810: the
transporters' `dest` pointer, which a 64-bit build keeps in the last data
word, was being hashed. It is left out now.
