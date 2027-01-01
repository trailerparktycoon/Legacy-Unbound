# GDL_BOT: a player bot for recorded runs

`GDL_BOT=<ports>`, for example `0123`, lets a simple bot (`src/game/trailer_bot.c`) play those
players. It is for trailers and long test runs, not for play.

It drives only while playing. In the menus, the shop and the select screen the pad script or
controller drives, so a script can choose the characters first. It does nothing in netplay.

## What it does

- **Picks a target:** a boss, then Death if the player has magic, then the nearest enemy, generator,
  breakable or pickup near the group. It keeps its target unless another is much nearer.
- **Attacks** only in range and facing the target. The game's own aim then lines up the shot.
- **Against a boss,** each player keeps a spot in a ring round it, nearer for close-range classes.
- **Against Death,** it casts at once when Death is near, since only magic kills it. It keeps three
  potions back for that.
- **Uses its super** (A and B together) when three or more enemies are close.
- **Looks after itself:** food first under 250 health, stays near the group, and turns away from
  walls.

A attacks, Y is magic, and B alone blocks.

The bot only reads the game's state, so its runs repeat. `GDL_PAD_RECORD=<file>` records what it
pressed, and the recording replays without the bot ([xapi.md](xapi.md), "Recording").

## Settings

| Variable | Default | Meaning |
| --- | --- | --- |
| `GDL_BOT` | off | the ports it drives, as digits |
| `GDL_BOT_FROM` | 0 | the first frame it may drive |
| `GDL_BOT_LOG=N` | 0 | log each bot player's view every N frames: position, facing, target, range, stick, buttons, health |
| `GDL_BOT_STATS=<file>` | | a CSV row a frame (below) |
| `GDL_BOT_ATTACK`, `GDL_BOT_SHOOT`, `GDL_BOT_ENGAGE`, `GDL_BOT_LEASH`, `GDL_BOT_CROWD` | 2.2, 8, 14, 6, 5 | distances in world units: close-range swing, ranged shot, how far from the group it looks, how far it strays, a crowd's radius |
| `GDL_BOT_BOSS_NEAR`, `GDL_BOT_BOSS_FAR` | 5, 10 | how far from a boss close-range and ranged classes stand |
| `GDL_BOT_AIM` | 0.35 | radians off the target that still count as facing it |
| `GDL_BOT_CROWD_N`, `GDL_BOT_MAGIC_COOL` | 3, 150 | enemies that make a crowd; frames between casts |
| `GDL_BOT_DEATH`, `GDL_BOT_DEATH_CAST` | 6, 3 | Death within this of a player counts as near; a bot casts when Death is this close to it |
| `GDL_BOT_DEATH_GAP`, `GDL_BOT_DEATH_BOT_GAP` | 12, 45 | frames between casts at Death: the group's, one bot's |
| `GDL_BOT_SUPER_CROWD`, `GDL_BOT_SUPER_R`, `GDL_BOT_SUPER_COOL` | 3, 8, 90 | a super needs this many enemies within this radius; frames between one bot's supers |
| `GDL_BOT_MAGIC_BUTTON` | 3 | the magic button's analog index (A 0, B 1, X 2, Y 3) |

### The statistics

`GDL_BOT_STATS` writes one row a frame, for finding a run's best moments:

| Column | What |
| --- | --- |
| `damage`, `kills` | dealt to enemies |
| `near`, `spread`, `gx`, `gz` | enemies near the group, how spread out it is, and its centre |
| `swinging`, `magic`, `supers` | players attacking, casts, supers |
| `wild`, `misaim` | attacks with nothing in range, or nothing in front. Too strict for bosses |
| `fight0` to `fight3` | whether each player is in the fight |
| `boss_up`, `boss_damage`, `boss_attacking` | the boss |
| `death_near`, `death_hp`, `death_magic` | Death near a player, its health (-1 for none), and casts at it |
| `hurt`, `min_hp`, `potions` | players just hit, the lowest health, and potions left |
| `stuck`, `names` | players at a wall, and with a name tag showing |

## Game settings for recorded runs

These change the game, so a recording replays only with them set the same
way. They work with or without the bot.

- `GDL_HEALTH_FLOOR=N`: at the end of each frame a player whose health is
  under N gets N back. Enemies hit and the hits show, but nobody dies on
  camera. Use it instead of `GDL_NO_DAMAGE`, which stops enemies' hits
  altogether.
- `GDL_UNLIMITED_MAGIC=1`: turns on the game's own unlimited-potions
  option (`Options.unlimited` bit 1), so magic needs no potions and
  nothing shows on the HUD.
- `GDL_POWER_FLOOR=N`: at the end of each frame a player's turbo power bar
  is put back up to N, so a super is ready whenever a crowd is. It shows on
  the HUD (a bar that never drains), so it is for tests, not footage.
- `GDL_START_POTIONS=N` (at most 9): each player gets N potions once, as
  they first walk into a level, as if picked up; the count goes down as
  they cast. Use it instead of `GDL_UNLIMITED_MAGIC` where the HUD shows.

For footage, keep the health floor low (say 40 of 500) so it is never
reached on camera, and pick windows by the `min_hp` column.

A recording made with these replays with the same state hashes.
