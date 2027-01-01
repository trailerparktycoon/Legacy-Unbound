# Rollback netcode

`src/game/rollback.c` runs a netplay session ahead of the pads every
console has, on predicted pads, and puts the game back and runs it again
when a real pad differs from the prediction. It is always on in a netplay
session, on every platform, LAN and online, PCs and Switches together:
there is no setting, menu or gdl.ini key that turns it off, and a session
never falls back to lockstep. An older build is refused by its network
protocol, never played with: the joiner's screen says "The host is on a
different version" (against a newer online server, "Your game is out of
date"), and the log "the host has another build". Each console tells the host its
window in its hello (`rollback_window` in `net_sim.c`'s sim settings); the
host's start (`T_START`) carries the session's: the smallest of every
console's (4 on the PC and the Switch alike), so the delay the host
picks from it covers the round trip on each. On the Switch it runs with the
page-protection write tracker (src/game/netstate_wp.c, docs/netstate.md),
on by default there: without it a go-back's checked save is a full memory
compare (about 13 ms). Tests may turn rollback off on every console
(`GDL_ROLLBACK=0`, or `GDL_WT_PROTECT=0` on a Switch) for a lockstep
comparison; a console that differs from the host is refused by name.

The snapshots are docs/netstate.md's dirty-page slots.

## How a frame runs

- **Predicting.** A remote player's pad for a frame no console has all the
  pads of yet is that player's last known pad (`gdl_pad_rollback_hook` in
  pad.c, `gdl_net_final_pad` in net.c). This console's own pad is known as
  soon as it is read (`gdl_net_own_pad`).
- **Who is in.** Whether a port has a player is predicted the same way
  (`gdl_pad_presence_hook` in pad.c, set by rollback.c): a frame not final
  yet runs with the last final frame's players, a final frame with its own
  (the host's port mask). A frame that ran with a player the final frames
  don't have, or without one they have, is mispredicted like a wrong pad
  and gone back from. Every port alike, port 0 and this console's own
  included (after a host migration port 0 can be the one gone). A frame
  never runs more than the window past the last final frame, so a
  predicted presence is never older than the slots: with no final frames
  for a while (a host gone quiet) the frames wait instead. The ports'
  connection state (connected, the connection count, the handle's) goes
  back with a snapshot (`gdl_pad_sim_state`). Before this (2026-12-03) a
  frame ahead of the final ones saw every player the session started with
  (net.c's start mask): after a player left, predicted frames saw them
  plugged in again, nothing put those frames right (`pads_differ` compared
  pads only, and a gone player's pad is all zeros either way), and the
  consoles that stayed came apart (netstress seed 2036: one frame ahead of
  the reference from S+10, then split from each other).
- **Running ahead.** `net.c` lets a frame run once its pads are final or it
  is at most the window past the last final frame (`gdl_net_run_ahead`):
  `GDL_ROLLBACK_WINDOW`, 4 (the Switch's was 2 until its go-backs got
  cheaper; below, Go-backs on the Switch).
- **Saving.** Each of the main loop's frame ends in gameplay saves a slot
  (`gdl_netstate_dsave`). Frames of a loop nested in the game's (a message
  box, a load) aren't saved. A live frame's save checks every cold page
  (the dirty slots, docs/netstate.md); a replayed frame's skips the check,
  about 4 ms on pc64 without the write tracker, but the replay's last save
  checks. A page the replay wrote for the first time drops the replay's
  slots, so a misprediction found a few frames later would have nowhere to
  go back to; the replay then runs again from the slot it started from (its
  save came before the page was written), the page now hot and copied by
  every save, and a third run, if one is ever needed, checks every save.
  Before this (2026-11-28) the dropped slots lost a go-back in G3 under
  `GDL_ROLLBACK_SIM=3:1`: "can't go back before frame 910", and the remote
  players' moves gone from frame 911. In G3 at 3:1 about one rollback in
  eleven runs its replay again, mostly in the level's first seconds; a
  rollback costs 13 ms on the mean with it (every replayed save checked:
  27 ms).
- **Going back.** When a final pad differs from the one a frame used, the
  state goes back to the newest saved frame before it whose slot still
  holds (a checked save into the spare slot first finds the pages written
  since the last save), every later slot is dropped, and the main loop runs
  the frames since again. Replayed frames walk the model tree without
  drawing (docs/netstate.md, "Undrawn frames") and send, wait for and pace
  nothing on the network (`gdl_net_replaying`). The walk still runs the
  particle systems (`gdl_netstate_walk_keeps` in netstate_mark.c): only the
  draw ages them, and replays that left them out made torches and other
  fires dim and flicker for a few frames after each rollback.
- **Inside a frame.** A misprediction found at a nested loop's frame end,
  or at `SetupModel` (a load can't be gone back across, so it waits for the
  real pads first: `gdl_rollback_barrier`), puts the state back and
  `longjmp`s to the top of `GauntletMain`'s loop (src/game/patches.txt,
  netstate_mark.c). The frame then runs again on the real pads; a frame run
  again keeps the pad it already sent.
- **Leaving gameplay.** Menus, loads and nested loops run in lockstep: the
  window drops to 0 and `gdl_net_wait_final` waits for the real pads. The
  frame end that leaves gameplay waits only for the frames before its own,
  and the swap's wait ran on the old window, so the first frame after it
  can still read predicted pads. A barrier (a load, a file read or write)
  therefore checks in a frame outside gameplay too: a misprediction found
  there goes back as from a nested loop's frame (to a slot, the main loop's
  frames again, the loop's top), never across a load, whose own barrier put
  every pad before it right.
  The wait drops a player gone quiet at the session's timeout, as a
  frame's wait does, and never gives up before it: a load must not run on
  predicted pads (chaos test seed 2021: a player that crashed just before
  one froze the others for 45 s with a 6 s timeout).
- **Input delay.** With rollback the delay is a trade: each frame of it is
  34 ms between a press and its move, and each frame of the round trip it
  leaves to rollback is a frame a remote press can come late and be
  corrected (a character slides into place). A joiner sees the host's
  press a whole round trip after it, since it comes with the merged pads.
  So the host takes the pings' delay (docs/netplay.md, "The delay") less
  2 frames (`GDL_NET_ROLLBACK_COVER`), at most 4 frames for that alone,
  and never less than the pings' delay less the window (or frames would
  wait) nor under 2 frames (`delay_pick` in net.c). Round trips up to
  92 ms give 2 frames, up to 126 ms 3, longer ones 4: on a steady link a
  correction then goes back at most 2 frames. Before, the window took all
  it could and the delay stayed at 2 up to about 160 ms. Through badnet at
  a 100 ms round trip (two consoles, 1,500 paced frames) the joiner's
  rollbacks went from 30 to 0 at delay 3; at 150 ms with three consoles
  and seeded play (4,000 frames) the joiners' went from 60 and 60 to 6 and
  18 at delay 4, the waits from about 320 a console to 1 and 42, and no
  go-back was deeper than 2 frames. Every console and the one-console
  reference MATCHed in all of them. A player who joins mid-game is pinged
  once it plays and the delay picked again from every player's round trip
  (docs/netplay.md, "Joining mid-game"); it only goes up. Mid-session it rises a frame only when
  gameplay frames keep waiting past the window; a menu's, a load's or a
  barrier's frames wait for the real pads by design and count for nothing.
- **Desync check.** The state hashes the consoles swap are of the frame 30
  back, once its pads are final (`gdl_net_hash_at`).
- **Sounds.** The DirectSound buffers are the platform's, not the game's,
  so a go-back leaves them playing. dsound.c keeps each start, stop and
  running-out with the frame it happened in; while frames are replayed,
  `GetStatus` answers as those frames saw the buffers (the game picks a
  free voice by asking), a start the first run made in that frame leaves
  the sound playing (moved to the voice the replay picked, if another), one
  that ran out isn't played again, a new one starts skipped on by the
  frames since, and at the replays' end a sound the first run started that
  they didn't is stopped. `GDL_DS_LOG=1` logs the first 400 starts and
  stops (`2`: all). In the simulator's worst case (`GDL_ROLLBACK_SIM=3:1`,
  a go-back every other frame for 3,000 frames into A1) replays started 321
  sounds anew where every replayed start used to start again (about 3,000);
  a run without rollback starts 846.
- **The port's menu pages.** Graphics and Buttons (`gfx_menu.c`,
  `buttons_menu.c`) are menus of the port's own, outside the game's memory,
  but their scroll is in it. What changes while a page is up goes in each
  slot's platform part (`gdl_gfx_menu_sim_state`, `gdl_btn_menu_sim_state`).
  Before that, a rollback over the frame a page closed in left its scroll
  on screen until the next level, and one over a cursor press moved the
  cursor twice.
- **The sound queue.** The game's own queue of sounds to play one after
  another (`audioQue`, `audQuePos`, `audQueEndtime`, decomp's
  code/game/audio.c) sits in the sound side's sections, but it is the
  game's: `AudioQueUpdate` starts an entry at the frame's `vb_counter` and
  ends it `len` vblanks on, and a level ends only once the queue has drained
  (`AudioStillPlaying`, game_main's 0x4010 case). It goes back with each
  slot's platform part (netstate.c's `audio_queue_state`). Before that
  (2026-12-03) an entry queued in the frame a go-back left stayed queued
  over the restore, the replay started it at the restored, earlier
  `vb_counter`, and the level ended early on that console alone: S3 at wave
  0xc02 with three consoles switched to the map screen at frame 3755 on the
  one console that went back at frame 3704's end, 3758 on the others, and
  came apart from there (one or two runs in ten).
- **Pictures after a go-back.** The first frame drawn after the replays
  has every character where the real pads put it, so a remote player who
  started walking a few frames back jumped that far. At the go-back
  rollback_smooth.c keeps where the frame shown has the four players and
  the enemies (`objgrp.worldmat`'s position); at the replays' end each
  one's error (where it was shown, less where it is) becomes an offset
  its model is drawn with: pbDrawObject (src/game/patches.txt) draws an
  object under that character's node with a copy of its matrix, moved.
  The offset keeps 60% of itself each frame shown (`GDL_ROLLBACK_SMOOTH`),
  about a fifth of a second to nothing, so the character slides into
  place, at 30 fps and at 60 (the in-between pictures blend the frames as
  drawn). An error of 6 world units or more (a respawn, a teleport) or a
  slot holding another model than at the go-back is not slid. The draw
  only reads it and nothing the game keeps changes: the jitter check's
  states (below) are a run without rollback's with it on, and it must
  have slid characters under each simulator setting. The summary at exit
  counts the go-backs, the characters slid and the objects drawn moved.
- **Rumble.** Replayed frames send no rumble: the motors keep what they
  had, and each pad's latest values go out once the replays end
  (`gdl_pad_rumble_hold`, pad.c).
- **Saves.** A file opened for writing, a save created or deleted
  (file.c, save.c) is a barrier as a load is: the frame waits for the real
  pads first, so no predicted frame writes a save a replay wouldn't.
- **File reads.** The game's own opens, reads, seeks and closes
  (fakeps2/fakelib.c through file.c's `gdl_fopen` and `gdl_disc_*`) are
  barriers too (`io_barrier`). An open FILE, its position and the fd table
  are the host's, outside every snapshot, while the game's side of a read
  (a `fileinfo`'s `bytes_read`, the buffer) is in them. A load that
  `serve_io` reads 32 KB a frame while play goes on, as the world a secret
  level's timer loads, let a misprediction found at its end go back across
  reads and the close: the replay read from the wrong offset (a model of
  garbage, `MBSetRomTexture`'s fault) or a closed file (`fread_s`'s
  fail-fast, 0xC0000409). With the barrier those frames run on the real
  pads, so no go-back reaches a read already made. ci.py's
  `rollback_load_check` runs four players through S2's timer at
  `GDL_ROLLBACK_SIM=1:0`.
- **Barriers out of gameplay.** The first frame out of gameplay (a menu,
  a nested loop) ran on pads predicted at the last gameplay frame's end,
  and its own end checks only the frames before it. A barrier in that
  frame (a load, a read, a save) checks every frame run on a predicted
  pad first (`predicted_to` in rollback.c), as one in gameplay does;
  before, it returned at once outside gameplay. No CI run reaches it: the
  secret levels S1-S9, A1, the Cemetery and a remote player's pause menu
  never put a barrier in that frame.
- **Barriers in a replay.** A load, a read or a save that only the real
  pads lead to is first come to while the frames since are run again, and
  the later ones of those can still have predicted pads. A barrier there
  waits for the pads of every frame up to the one after the replay, and
  goes back again if one was wrong; such a replay isn't run again for a
  page first written in it, since no go-back needs its slots. Before, a
  barrier returned at once in a replay: the load ran, and a pad found
  wrong a frame or two later had only slots from before it ("can't go back
  before frame N: a model set up since"), so that console's game came
  apart. `src/game/tests/test_rollback.c` (case_in_replay) runs it.

## Resyncing

A desync used to end the session: only pads cross the network, so two
games that came apart couldn't be brought back together. Now the console
that went wrong runs its frames again from a state it knows was right.

- **Checkpoints.** Every 90 frames a main-loop frame end is copied whole
  (netstate.c's full copy, 3.5 ms on pc64) into a checkpoint. It counts
  once every pad up to its frame is final with no go-back past it; a
  go-back past it drops it and the next frame end takes another. The two
  newest that count are kept, and one waiting to.
- **Asking.** The host compares each joiner's state hashes as before
  (docs/netplay.md, "Desyncs"). A joiner whose hash differs is asked, in
  its T_MERGED, to resync from the last frame its hash matched.
- **Resyncing.** At its next main-loop frame end the joiner restores the
  newest checkpoint no later than that frame, drops every slot, saves the
  checkpoint's state into a slot (so a replay that has to run again has
  one to start from) and runs the frames since as a rollback's replay
  does: undrawn, silent, on the final pads. Its T_INPUT then says so, with
  the last hash frame it had sent before. The first later hash that
  matches the host's puts it back in step (`player N's game is back in
  step`).
- **When the host is the one.** If a joiner's game still differs after
  its resync and every joiner's differs from the host's, the host resyncs
  its own game the same way, once.
- **Giving up.** A hash that differs after that, a console with no
  checkpoint to go back to (one from before a load can't be restored, and
  one more than 200 frames back has no final pads left in the ring), or no
  matching hash within 600 frames: the host copies its own game into that
  console (docs/livecopy.md), and if that fails, every console goes back
  to the host's lobby to start again.

Two pc64 consoles on a LAN, the joiner's state spoiled at frame 3000
(`GDL_NET_SPOIL`): resynced at 3061 from the checkpoint of 2954 (107
frames replayed), back in step at 3060's hash; host, joiner and the
one-console reference MATCH through 6,000 frames. The same with the host
spoiled: the joiner's resync doesn't help, the host resyncs at 3096 from
2954 and the three MATCH. Three consoles through badnet (80 ms, 10 ms
jitter, 2% loss), the second joiner spoiled at 4000: back in step at 4050,
all three MATCH.

## Settings

| Variable | Meaning |
| --- | --- |
| `GDL_ROLLBACK=0` | Tests only: lockstep, on every console of the session (one that differs is refused). |
| `GDL_ROLLBACK_WINDOW=N` | Frames to run past the last final frame (4); a session runs every console's smallest. |
| `GDL_ROLLBACK_SIM=L[:J]` | Without a network: ports 1-3 are remote, their pads and presence (a pad script's `UNPLUG`) L frames late, up to J frames of seeded jitter. As in a session, the first gameplay frame after a menu, a dialog or a load has its real pads. |
| `GDL_ROLLBACK_SIM_LOCAL=N` | The simulator's local port (0); the other three are remote, so 1-3 makes port 0 remote (a run where port 0 leaves). |
| `GDL_ROLLBACK_CK=0` | Keep no resync checkpoints (a desync then ends the session). |
| `GDL_ROLLBACK_CHECK=N` | The slots' cold-page check (1: every save, exact). |
| `GDL_ROLLBACK_LOG=1`, `GDL_ROLLBACK_PADLOG=1`, `GDL_ROLLBACK_DRAW=1` | Debugging: each go-back, each pad the hook gives, replays drawn. |
| `GDL_ROLLBACK_SMOOTH=N` | Percent of a character's correction still shown each frame after a go-back (60; 0: snap into place at once). `GDL_ROLLBACK_SMOOTH_LOG=1` logs each go-back's slides. |
| `GDL_WT_STATS=1` | Every 300 saves: the write tracker's save and go-back costs by part, pages logged and faults a save. `GDL_WT_OPEN_ALL=1` makes a go-back open every protected page first, as before 2026-12-06 (to compare). |
| `GDL_NETSTATE_WALK_KEEP=mask` | Debugging: the node types (bits of pb_tree.h's `MBNODE_TYPE`) a replay's walk still runs; the particle systems' two (0x4200) by default, 0 for none. |

## Checks

- Rollback's summary at exit counts, beside rollbacks and replayed frames,
  the replays run again for a page first written in one, the saved frames
  a go-back passed with their slot gone (a slot dropped after its save;
  never a nested loop's frame, which isn't saved) and the go-backs lost;
  a line of its own counts the frames whose presence was put right.
- ci.py's rollback leave check (`rollback_leave_check`, about 90 s on the
  PC): the simulator at 3:1 on the jitter check's route in G3 with port 2
  unplugged at frame 1100, then port 0 (`GDL_ROLLBACK_SIM_LOCAL=1`), each
  against a run without rollback, presence put right at least once; then
  three consoles at 160 ms round trip (netrun.py, every player moving,
  `rollback_leave_*_pad.txt` from `gen_rollback_leave_pads.py`, the pads
  held round the leave so only presence sends frames back), the third
  leaving at 1100: the host and the first joiner as the one-console
  reference with port 2 unplugged where the host dropped it
  (`netrun.py --ref-leave 2`) and as each other. Main's build before the
  presence fix was off that reference from frame 1110 in every run.
- ci.py's rollback sound queue check (`rollback_queue_check`, about 25 s
  on the PC): that three-console session's pads as one script
  (`rollback_s3_queue_pad.txt`), S3 at wave 0xc02, 3,850 frames at
  `GDL_ROLLBACK_SIM=2:0`, which goes back at the end of frame 3704, where a
  sound the level's end waits for is queued: every frame's state as a run
  without rollback's. Main's build before the queue went into the
  snapshots ended the level at frame 3755 there, against 3758.
- ci.py's rollback jitter check (`rollback_jitter_check`, about a minute
  on the PC): four players into G3, ports 1-3 walking and attacking at
  random from frame 820 to the end, a new pad every 2 to 8 frames
  (`rollback_jitter_pad.txt`, from `gen_rollback_jitter_pad.py`), 1,500
  frames under `GDL_ROLLBACK_SIM=3:1`, `4:2` and a plain LAN's `1:0`:
  every frame's state as a run without rollback's, at least 100
  rollbacks, none lost and no saved frame passed with its slot gone. The
  old unchecked replays passed 44, 50 and 13 such frames there with the
  hashes still matching: the count shows the fault before the state comes
  apart. (A LAN stress session, netstress seed 1029, lost go-backs this way
  on a joiner at frame 941 with no jitter or loss.)
- `tools/scripts/rollback_check.py ref rollback --skip-last N` compares a
  run's final state hashes (the last line for each frame) with a run without
  rollback.
- ci.py's pc64 step runs the simulator (`GDL_ROLLBACK_SIM=3:1`, 1,300
  frames into A1; and `3:0`, 1,000 frames into the Cemetery with the remote
  players walking and swinging by the torches, `rollback_psys_g3_pad.txt`,
  the particle systems in the hash: `GDL_STATEHASH_PSYS`) against a run
  without rollback, and a two-console LAN
  session at 100 ms round trip through badnet.py (netrun.py): no desync,
  and the same final hashes; and a joiner with `GDL_ROLLBACK=0`: refused by
  name. If the delay was raised mid-run, the session runs once more and must
  pass; the step's line says so, and the first run's logs stay in
  `scratch/runs/ci-rollback-try1/`.
- On the test Switch (2026-11-28, render thread and interpolation on, the simulator
  and `GDL_WT_VERIFY`): A1's state hashes match the PC's under rollback (key
  pickups included); the boss and the Tower: every undo restore matches a
  full snapshot. Four players in A1 at window 2: live frames 22 ms,
  replayed 5 ms, the frame-end hook 2 ms.
- By hand (2026-11-27): the simulator matches on the Tower route (a message
  box at a gargoyle door right after a misprediction), A1, the four-player
  joins and a sweep (players walking, a pad pulled out and put back, BACK,
  START); two-console sessions at 100 ms that jump back from A1's opening
  message box match.

## Go-backs on the Switch (2026-12-06)

A go-back used to open every page the write tracker had protected before
putting the saved pages back, and protect them all again after. Now it
opens only the pages it puts back (`gdl_wp_open_range_held`, and the
fields it keeps across the go-back), so the next interval starts with
fewer pages to protect. `GDL_WT_STATS=1` splits the cost.

| | Before | After |
| --- | --- | --- |
| pc64, a go-back | 1.08 ms (opening 0.27, new interval 0.39) | 0.52 ms (opening 0, new interval 0.16) |
| the test Switch, a go-back | 3.15 ms (opening 0.45, new interval 1.2) | 2.24 ms (opening 0, new interval 0.7) |
| the test Switch, a save | 1.1 ms | 1.1 ms |

The the test Switch figures are the simulator's jitter route (`GDL_ROLLBACK_SIM=4:2`,
window 4, four players, 356 go-backs in 1,500 frames, fixed clock). With
the go-backs cheaper the Switch's window went from 2 to 4, the PC's.
On the test Switch at windows 2, 3 and 4:

- the jitter route: frames over 34 ms 46 at window 2, 43 at window 4
  (go-backs replayed 1,071 and 1,780 frames);
- four players into A1 (`four_players_a1_pad.txt`, `GDL_ROLLBACK_SIM=W:2`):
  30.0 steps a second at every window from frame 1200 to 1800, the same
  frames over 34 ms (4, then 2), the worst 45 ms at each.

pc64, the jitter route at 4:2, 3:1, 1:0 and 6:3: rollback_check.py matches
on all 1,492 frames; `GDL_WT_VERIFY`: every go-back matches a full
snapshot.

## Still to do

- Smoothing the camera: it follows the players, and after a go-back it
  still snaps to where the real pads put them (small, as it follows their
  middle). Items (shots, pickups) snap as before.
- More routes: the inventory screen, a boss, a level exit mid-rollback.
