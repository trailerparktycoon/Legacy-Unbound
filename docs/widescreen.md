# How widescreen works

The setting is `aspect` ([pc-settings.md](pc-settings.md#aspect-ratio-and-widescreen)).
This page covers the code behind it.

## Drawing a wider picture

The game draws its 3D scene and its 2D screens the same way: as untransformed
vertices through D3D's projection matrix. So the D3D layer can widen the
picture without touching game code:

1. The back buffer is made wider: 480 x the aspect, rounded down to a multiple
   of 4 (852 at 16:9), times the internal scale. With `auto` it follows the
   window from the next frame.
2. Every viewport, scissor and clear is stretched over that width.
3. Clip x is multiplied by 640 / 852 (`gdl_glb_x_squeeze`), which cancels the
   stretch.

Nothing is distorted, and the 3D view shows more at the sides with the same
height. Menus, the map and the HUD stay 4:3 in the middle, and those 640
columns match the 4:3 frame.

**One exception:** a plain 2D quad (no texture, or one of 16x16 or less) that
spans the whole 4:3 width is stretched over the wide width. The game draws the
black bars behind the wizard's speech and its hint menu that way.

## Keeping the game the same

The game uses its own 4:3 view to decide things that matter to play: which
enemies wake, which generators spawn, and how far apart players can walk.
Widening those tests changes the game within seconds.

So the C builds (every release) leave the tests at 4:3 and only draw the
wide picture beside them (`src/game/wide_hold.c`). The state hash at 16:9 and
21:9 matches 4:3 frame for frame.

- **Models** are culled against the wide picture (`MBDrawObjectTest`, through
  `gdl_wide_draw_visible`), so walls, items and enemies show at the sides. The
  game never reads the result.
- **Waiting enemies** outside the 4:3 view aren't drawn, since a 4:3 screen
  wouldn't show them. That means idle ones, and barrel carriers that haven't
  noticed anyone. They fade in over about eight frames when the game wakes them
  or they reach the 4:3 view.
- **Particles** (torches, fires, sparkles) keep the 4:3 test, because making
  them uses the game's random numbers. They can appear at the 4:3 edge.
- **Several players** are held inside the 4:3 frame, as in the original.

For comparisons, `GDL_WIDE_DRAW=0` goes back to culling at 4:3 with no fade.
`GDL_WIDE_VIEW=1` brings back the widened tests below, except in LAN and online
games.

## The Win32 boot path widens the tests

`gdlboot.exe` runs the original x86 code and does widen the game's tests
(`src/platform/boot/wide.c`), so enemies at the sides wake and attack. It
redirects the calls into two functions:

- `_MBWorldSphereClip` tests a sphere against the view's side planes. After
  each `_pbProjCalc`, the planes at camera +0x60 and +0x64 are widened to match
  the picture. Enemy AI, waking and drawing all follow.
- `_MBWindowProject` gives the screen position that holds players on screen and
  frames the camera. Its x is pulled towards the centre by the same factor, so
  the edge is the wide picture's.

At 4:3 this changes nothing, and `GDL_WIDE_VIEW=0` turns it off. A voice line
in `_PlayerMotion` that needs 15 enemies on screen can also count those at the
sides.

The arithmetic is in `include/gdl_wide.h`, shared with `src/game/game_wide.c`.
It uses only square roots and division, so every machine gets the same bits.

## Known limits

- **Overlays:** the in-game menu and the "Please reconnect the controller"
  message are panels, so the level shows at the sides as it does at 4:3. The
  world map has black sides. Death and game over haven't been checked: if they
  dim the screen, only the middle dims.
- **Pre-transformed vertices** would be stretched. The game uses none.
- **A small off-centre viewport** keeps its size but moves outward.
