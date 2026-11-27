# Level sweep: every level code, headless

A pass over every level on the disc through the boot path
([boot.md](boot.md)) with the autorun drivers ([autorun.md](autorun.md)),
looking for crashes, hangs, missing draws, damage anomalies, audio faults
and slow frames. Run on the PC on 2026-11-16 from main at a8f02ba
(#30), Win32 RelWithDebInfo.

## How it was run

One run per `LEVELS/level<code>` folder (68 codes), four at a time at
below-normal priority, each with its own user folder:

```sh
GDL_HEADLESS=1 GDL_FIXED_CLOCK=1 SDL_AUDIODRIVER=dummy \
GDL_DISC_DIR=<main checkout>/assets/disc GDL_USER_DIR=<run>/user \
GDL_PAD_SCRIPT=<run>/pad.txt GDL_WARP=<code> GDL_GOD=1 GDL_WATCH=-1 GDL_WOBJS=1 \
GDL_FRAMES=4000 GDL_SHOT=1400,2000,2800,3900 GDL_TIMEOUT=30 build/w32/boot/gdlboot.exe
```

The pad script is `tools/scripts/replay_pad.txt` up to frame 900 (title,
new game, Tower; the warp fires at 829), then from frame 1000 a loop: tap
A, walk 30 to 60 frames in one of seven directions, attack with A (B or X
now and then), let go. Player 1 reaches the level between frames 891 and
1223 and plays about 2,800 frames (95 s of game time) in it.

Each log was read for the stop reason, stubs beyond the seven C runtime
start-up ones, every health drop (`GDL_WATCH=-1`, with god on), the frame
log's wall time, and the four shots for black or empty frames. The
damage, fps and audio leads were then followed up one level at a time:

- Audio: 25 levels (the first level and boss of each world, two secret
  levels, one test level) recorded with `GDL_WAV` to 2,400 frames, and
  A1 and F2 again on the real clock (`GDL_FIXED_CLOCK=0`,
  `SDL_AUDIODRIVER=disk`) to take the fixed clock out of it.
- Frame time: D5, E2, F1 and L1 alone with `GDL_PROFILE=1`.

## Summary

- 66 of 68 codes reach a level and play to the frame limit with no
  exception, hang, stub or unimplemented call (T4 has no data and loads
  T1). Every level draws its world, monsters,
  props, effects and HUD; no frame is empty. No log has an audio warning.
- One crash, L2, is retail code reached only through the debug warp.
- Damage with god on is enemies and bosses throughout. No damage while
  standing on a lift or boat (A1's lift damage was fixed by #30; K1 rides
  a boat for the whole run).
- Nothing comes near the game's 34 ms frame (it paces itself to 29.4
  fps). Alone, the Tower is the slowest at 20 ms/frame, mostly in the GL
  driver and the swap; the 4-job column is inflated by the other runs
  and the PC's other work (E2: 75 ms there, 12 ms alone).
- The mix clipped in every recorded level, 0.5% to 9.6% of samples:
  the XDK's 6 dB voice headroom wasn't applied. Fixed in its own PR
  (below).

## Levels

"Hits taken" counts health drops after arrival (god puts them back).
"Darkest shot" is the share of near-black pixels above the HUD in the
darkest of the four shots. "Clipped audio" is the share of full-scale
samples in the level, from the fixed-clock WAV before the headroom fix.

| Level | World | Status | In level at frame | Hits taken (god) | ms/frame, 4 jobs | Darkest shot | Clipped audio | Notes |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| A1 | castle | ok | 1176 | 86 | 23 | 16% | 2.6% | Enemy hits only (grunts). Lift damage was fixed in #30. |
| A2 | castle | ok | 1149 | 122 | 22 | 21% |  |  |
| A3 | castle | ok | 1202 | 14 | 17 | 15% |  |  |
| A4 | castle | ok | 1181 | 3 | 19 | 15% |  |  |
| A5 | castle | ok | 1164 | 58 | 10 | 17% |  |  |
| A6 | castle | ok | 1082 | 14 | 11 | 14% | 4.3% | Boss. World-object dump ended in a garbage entry (fix: wobj tree walk). |
| B1 | mount | ok | 1159 | 42 | 10 | 14% | 2.3% |  |
| B2 | mount | ok | 1135 | 34 | 9 | 28% |  |  |
| B3 | mount | ok | 1138 | 68 | 8 | 41% |  |  |
| B4 | mount | ok | 1137 | 60 | 8 | 45% |  | Upper half of later shots black (cave void above the path); looks like the level art. |
| B5 | mount | ok | 1159 | 197 | 8 | 74% |  | Dark purple cave; 74% of the arrival shot near-black, geometry and monsters draw. |
| B6 | mount | ok | 1167 | 9 | 8 | 38% | 4.7% | Boss. |
| C1 | desert | ok | 1146 | 101 | 8 | 13% | 1.6% |  |
| C2 | desert | ok | 1150 | 46 | 13 | 14% |  |  |
| C2_acorn | desert | = C2 | 1150 | 46 | 14 | 14% |  | Not a separate level: the warp reads it as C2 (the run and shots match C2's). |
| C3 | desert | ok | 1137 | 0 | 6 | 14% |  |  |
| C4 | desert | ok | 1168 | 7 | 10 | 15% |  |  |
| C5 | desert | ok | 1136 | 0 | 15 | 13% | 0.5% | Boss. |
| D1 | forest | ok | 1191 | 124 | 10 | 21% | 1.1% |  |
| D2 | forest | ok | 1173 | 11 | 14 | 17% |  |  |
| D3 | forest | ok | 1193 | 102 | 6 | 17% |  |  |
| D4 | forest | ok | 1173 | 19 | 9 | 29% |  |  |
| D5 | forest | ok | 1188 | 67 | 14 | 38% | 2.0% | Boss. |
| E1 | temple | ok | 1080 | 47 | 11 | 24% | 3.4% |  |
| E2 | temple | ok | 1097 | 32 | 75 | 24% | 8.1% | Boss. 75 ms/frame in the 4-job sweep, 12 ms run alone. |
| F1 | hell | ok | 1155 | 0 | 5 | 19% | 0.9% |  |
| F2 | hell | ok | 1082 | 56 | 9 | 40% | 9.6% | Boss. |
| G1 | town | ok | 1105 | 35 | 7 | 25% | 1.9% |  |
| G2 | town | ok | 1113 | 72 | 5 | 17% |  |  |
| G3 | town | ok | 1093 | 5 | 4 | 42% |  |  |
| G4 | town | ok | 1175 | 42 | 4 | 29% |  |  |
| G5 | town | ok | 1052 | 21 | 10 | 26% | 3.8% | Boss. |
| H1 | battle | ok | 1114 | 188 | 11 | 17% | 9.0% |  |
| H2 | battle | ok | 1098 | 118 | 10 | 22% |  |  |
| H3 | battle | ok | 1135 | 174 | 8 | 35% |  |  |
| H4 | battle | ok | 1052 | 23 | 17 | 28% | 5.8% | Boss. |
| I1 | ice | ok | 1165 | 51 | 10 | 16% | 1.1% |  |
| I2 | ice | ok | 1156 | 127 | 4 | 13% |  |  |
| I3 | ice | ok | 1124 | 115 | 7 | 22% |  |  |
| I4 | ice | ok | 1165 | 38 | 6 | 30% |  |  |
| I5 | ice | ok | 1068 | 0 | 6 | 13% | 2.0% | Boss; no hits taken in the run. |
| J1 | dream | ok | 1135 | 88 | 10 | 14% | 3.7% | A burst of -1.0 hits every 1 to 3 frames is the Death enemy draining (its sign says so). |
| J2 | dream | ok | 1130 | 38 | 6 | 70% |  | Starfield sky, dark by design. |
| J3 | dream | ok | 1223 | 83 | 14 | 16% |  |  |
| J4 | dream | ok | 1172 | 57 | 10 | 26% |  |  |
| J5 | dream | ok | 1193 | 46 | 10 | 48% |  |  |
| J6 | dream | ok | 1139 | 21 | 17 | 30% | 4.5% | Boss. |
| K1 | sky | ok | 1143 | 122 | 12 | 46% | 6.1% | Starts on a moving boat; hits are from the goblins on board, not the boat. |
| K2 | sky | ok | 1156 | 63 | 10 | 17% |  |  |
| K3 | sky | ok | 1102 | 75 | 14 | 20% |  |  |
| K4 | sky | ok | 1109 | 77 | 13 | 18% |  |  |
| K5 | sky | ok | 1052 | 21 | 14 | 17% | 4.3% | Boss. |
| L1 | tower | ok | 1099 | 0 | 23 | 18% |  | The Tower (hub). 20 ms/frame run alone, the slowest level, mostly in the GL driver. |
| L2 | tower | crash |  |  |  |  |  | Crash: exception C0000005 at 0x889CB `_EnterTower+0x54B`, read of 0x28. `_EnterTower` runs for every Tower-world level and looks up `L1XPLIGHTRAY01`, which L2 lacks; retail code, reached only through the debug warp. |
| L3 | tower | no load |  |  | 18 | 18% |  | The warp asks for L3 but the game stays in L1; nothing loads. |
| S1 | secret | ok | 922 | 0 | 15 | 16% | 1.5% | Secret (timed) level: hourglass HUD, coins; no enemies. |
| S2 | secret | ok | 963 | 0 | 14 | 14% |  |  |
| S3 | secret | ok | 891 | 0 | 7 | 58% |  | Space backdrop, dark by design. |
| S4 | secret | ok | 891 | 0 | 12 | 14% |  |  |
| S5 | secret | ok | 906 | 0 | 6 | 61% |  | Dark cave, torches draw. |
| S6 | secret | ok | 923 | 0 | 15 | 15% |  |  |
| S7 | secret | ok | 901 | 0 | 14 | 14% | 1.7% |  |
| S8 | secret | ok | 893 | 0 | 12 | 16% |  |  |
| S9 | secret | ok | 996 | 0 | 8 | 13% |  |  |
| T1 | test | ok | 1103 | 35 | 12 | 89% |  | Test level: flat colour boxes, no textures (data, not a draw bug). |
| T2 | test | ok | 1019 | 0 | 10 | 13% | 0.8% |  |
| T3 | test | ok | 1087 | 4 | 7 | 96% |  | Test level: the hero walks off the floor into the void and doesn't fall (y stays 0.03). |
| T4 | test | loads T1 |  |  | 8 | 89% |  | No `levelT4` data on the disc; the game loads T1 instead. |

## Triage

| Root cause | Levels | What happens | State |
| --- | --- | --- | --- |
| XDK voice headroom not applied | all with sound | `CDirectSoundVoiceSettings::Initialize` (0xD5F99 in the retail XBE) gives each plain buffer 600 (6 dB) of headroom and `ConvertVolumeValues` takes it off every bin; the port mixed at full scale, so fights clip | Fixed: a branch. Real-clock A1 2.44% to 0.01% clipped, F2 5.80% to 0.27% |
| World-object list read past the array | every level's `GDL_WOBJS` dump and `GDL_TELEPORT=<name>` | The array's end was guessed from the names; A1 and A6 each listed one garbage object. The objects are a tree (first child +0x2E, next sibling +0x2C) that `_FindWORLDOBJ` walks | Fixed: a branch. A1 lists 2,587, A6 315, no garbage; `GDL_TELEPORT=A1ELEV1` still lands on the lift |
| L2 through the warp | L2 | `_EnterTower` runs for every Tower-world level and dereferences `_FindWorldObject("L1XPLIGHTRAY01")` without a check; L2 has no such object | Not a port bug. The warp could refuse L2 and L3 if they get in the way |
| L3 through the warp | L3 | `_next_world` stays in L1 | Not a port bug; how the game reaches L3 is not known yet |
| Fixed clock: 1/60 s of audio per frame | `GDL_WAV` recordings | The fixed clock steps 1/60 s a frame and `gdl_audio_frame` mixes 800 samples, but `GetTickCount` moves on 1 ms per call within a frame, so `MBEndFrame`'s 34-tick wait passes in one frame and the game plays 34 ms per frame. A WAV holds half the game time and its effects sit twice as close together | Open. Changing the frame step to 34 ms changes every replay hash, so it needs its own change |
| Mix-bin headroom | all | The XDK sets one 6 dB headroom step on each speaker bin (`CDirectSoundSettings` constructor, `SetMixBinHeadroom`); whether the APU attenuates or makes up with it isn't known without a reference recording | Open; compare a real-clock WAV with xemu's output |
| T3 floor | T3 | The hero walks off the test floor into the void and doesn't fall | Test level only; not followed up |

## Not covered

- Levels beyond what the route reaches from the start point in 95 s: exits,
  later rooms, secrets, and the bosses' later phases.
- Teleport tours: `GDL_TELEPORT` takes one place per run.
- Two or more players, pads other than port 0, saving and loading.
- Windowed runs and real pads.
