# GDL_BOT: a player bot for recorded runs

`GDL_BOT=<ports>` (for example `0123`) hands those pad ports to a simple bot
(`src/game/trailer_bot.c`) once each port's player is in the game, in play
only (`game_mode` 0x4010): in the shop, the menus and the select screen the
pad script or the controller drives the port again. Until
then, the pad script or the controller drives the port as usual, so a
script can take the players through the title, names and characters (and
`GDL_START_WAVE` can put them in a level) before the bot takes over. It is
for trailers and soak runs on the C builds (pc64, the Switch), not for
play.

Each frame the bot reads the players, enemies, the boss and the items, and
for each of its ports:

- picks a target: a boss when one is up; else Death, when the player can
  cast; else the nearest enemy near the group, then generators, then
  breakables and pickups when they are much nearer. A Death statue counts
  as a target when the player can cast: a hit wakes Death. It keeps its
  target unless another one is much nearer, and looks further away when
  nothing is near;
- walks into range (close for the warrior and valkyrie, about 8 units for
  the wizard's and archer's shots), turns to face the target, and attacks
  (A in taps) only once it faces it, within about 20 degrees, with the
  stick let go: the game's own auto-aim (on by default) then lines the
  swing or the shot up with the target. It never attacks with nothing in
  range;
- against a boss, close-range classes stand about 5 units off and ranged
  ones about 10, each on its own spot of a ring round the boss that drifts
  slowly, and they keep hitting it and casting at it. A player that can
  get no closer (a boss in a pit or on a dais) fights from where it stands;
- Death comes first: whenever Death is within about 3 units of a bot with
  magic, that bot casts at once, whatever else it was doing (each bot at
  most every 45 frames, the group every 12), since only magic kills Death
  and the game's tap of magic is a blast round the caster;
- fires its super, the turbo attack (A and B together), when three or more
  enemies are within 8 units and its power bar has 40 or more (each bot at
  most every 90 frames);
- keeps three potions back for Death, and casts at a boss or a big crowd
  only with potions to spare;
- goes for food first when its health is under 250;
- stays within a few steps of the group's centre;
- turns away from a wall it walks into, unless enemies are holding it.

The stick follows the game camera: up walks away from it. Buttons are by
Xbox pad position: A attacks, Y is magic (B alone blocks), A and B together
is the turbo attack.

The bot only reads the game's state, so its runs are as deterministic as a
pad script's. `GDL_PAD_RECORD=<file>` records what it pressed (with the
fixed clock), and the recording replays the same run through
`GDL_PAD_SCRIPT`, without the bot (docs/xapi.md, "Recording").
It drives local ports only; in netplay it does nothing.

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

The stats CSV, a row a frame, for picking a run's best moments: `damage`
and `kills` dealt to enemies, enemies `near` the group, the group's
`spread`, players `stuck` at a wall, players `swinging`, `magic` cast,
players whose name tag the game shows over them (`names`), attacks with
nothing in range (`wild`, always 0 by design), attacks with no enemy or
boss within reach in the direction the player faces (`misaim`: firing off
into empty space), each port's frames in the fight, attacking something
in reach or casting (`fight0` to `fight3`), `boss_damage`, players
attacking the boss (`boss_attacking`), casts at Death (`death_magic`),
players just hit (`hurt`), whether a boss is up (`boss_up`), whether
Death is near a player (`death_near`) and the weakest such Death's health
(`death_hp`, -1 for none), `supers` fired, the lowest player health
(`min_hp`), the potions the players hold (`potions`), and the group's
centre (`gx`, `gz`), to spot a group going round in circles. On a boss the
`misaim` test is too strict (the boss is bigger than its centre suggests);
use `boss_attacking` and `boss_damage` there instead. The counters only
watch: a run records the same pad script with or without them.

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

Checked on pc64 on 2026-11-27: four players in A1, the dragon's lair (B6),
A4 and J1. With damage on, `GDL_HEALTH_FLOOR=200` and
`GDL_UNLIMITED_MAGIC=1`, the bot made no attack with nothing in range,
hit the dragon steadily, and in A4 and J1 woke a Death statue and cast at
Death; a recording of the A4 run replays with the same state hashes.
With Death first and magic on Y, Death in A4 dies at the first cast (it
was near the heroes for 23 frames, against 1,100 when the bot pressed B);
in H1 with `GDL_POWER_FLOOR=40` the bots fired 7 supers in 40 s, each
clearing the skeletons round the player.
