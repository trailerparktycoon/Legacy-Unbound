# The launcher

The launcher is a small window for players. It starts the game, changes its settings, picks the disc,
makes HD textures and installs updates. It is one SDL2 program in C (`launcher/`), with everything
drawn in code: no game art, and its fonts are built in.

## Running it

Releases have it beside the game. The Windows builds put it at the top of the build folder, such as
`build\pc64\gdl-launcher.exe`.

- **Play** starts `gdl.exe` beside the launcher, or `gdlboot.exe` in a checkout. The game's output
  goes to `last-run.log` next to `gdl.ini`.
- **Report a problem** is for when the game won't start ([report.md](report.md)).
- **Export saves, Import saves, Restore a backup** and **Open saves folder** move saves between
  devices ([cross-save.md](cross-save.md)).
- **Game files** picks the disc image, with any name, in any folder. You can also drop an image or
  folder on the window. It is checked and kept in `gdl.ini` as `[game] disc`.
- **Graphics** changes the picture and volume. "FOR THIS PC" marks the choice that suits the screen
  and graphics card, and **Use the settings for this PC** picks all of them. The first run does that
  by itself.
- **Controls** changes player 1's keys and every controller's buttons.
- **HD textures** makes the texture packs ([hd-textures.md](hd-textures.md)).
- **Build, Game data** and **Mods** are marked "(soon)".

Changes are saved at once, and the game reads them at its next start. Enter plays from Home, and
Escape goes back.

**Where Play looks for the disc,** in order: `GDL_DISC_DIR` or `GDL_DISC_IMAGE`, the one picked
under Game files, `disc\` beside the launcher, `assets\disc` in a checkout, then an image beside
the launcher.

## One settings table

The launcher uses the game's own `src/platform/sdl/config.c` to read and write `gdl.ini`, so it can't
offer a setting the game doesn't have. It adds only the labels and choices (`rows` and `c_pad` in
`launcher/launcher_gui.c`).

## Invite links

A release launcher opens `legacy-unbound://join/CODE` links ([online.md](online.md), "Invite
links"). It starts the game straight into that room, or says why it can't.

It registers itself when its window opens, also over another launcher's registration (a moved
install): in the user's registry on Windows, with `xdg-mime` on Linux, and in the app itself on
the Mac. A dev build never does it by itself.

## Without a window

```
gdl-launcher --cli paths                 the launcher, root, game files, gdlboot.exe, gdl.ini
gdl-launcher --cli hw                    the screen, graphics card and what vsync gives there
gdl-launcher --cli links [on|off]        which launcher opens invite links; make it this one, or none
gdl-launcher --cli invite <link>         the room an invite link names (starts nothing)
gdl-launcher --cli get video.vsync       a setting, by section.key or GDL_ name
gdl-launcher --cli set video.vsync 1
gdl-launcher --cli play                  starts the game and waits; its exit code
gdl-launcher --cli screenshot <state|all> <png|dir> [scale] [seconds]
gdl-launcher --cli texpack fetch | scan | build <pc|switch> [model] [pack] | info [pack]
gdl-launcher --cli texpack review <folder> <png> [scale] [texture]
gdl-launcher --cli version               this build's version and release feed
gdl-launcher --cli update check | apply  a newer release, and installing it ([updater.md](updater.md))
```

**`screenshot`** draws a page to a PNG for a typical PC with default settings:

- **Pages:** `home`, `home-modal`, `home-update`, `home-update-notify`, `home-update-notes`,
  `home-update-notes-notify`, `home-updating`, `graphics`, `graphics-open`, `controls`,
  `controls-capture`, `controls-pad`, `controls-pad-open`, `hd`, `hd-fetching`, `hd-building` and
  `review`, and the report and saves pages.
- **`seconds`** picks the time of day in the scene: 10 is night, 21 dawn, 30 midday.
- **`GDL_LAUNCHER_DISPLAY_FONT=<file.ttf>`** draws the titles in another font.

The `launcher_screenshots` test draws them all.

## Tests

These need no window, network or game files (`launcher/tests/`):

| Test (ctest) | Checks |
| --- | --- |
| `launcher_gui` | the pages by click and key: Play, game files, every setting, keys, updates, HD textures |
| `launcher_core` | finding a disc image under any name, refusing a wrong one, what Play needs, portable mode |
| `launcher_ui_disc` | the disc page, by controller and mouse |
| `launcher_lc_links` | which launcher the invite links go to |
| `launcher_ui_text` | text that wraps, is cut to fit, and scrolls |
| `launcher_ui_net` | the game's online pages: what each one says, and that nothing overlaps |
| `launcher_texpack_review` | the picks of HD texture models are kept |

The tests of updates, saves and reports are listed in [updater.md](updater.md),
[cross-save.md](cross-save.md) and [report.md](report.md).

## Inside

| File | What |
| --- | --- |
| `launcher.c` | `main`: the window, or `--cli` |
| `launcher_core.c` | finding the game, its files and the build; hardware; starting the game. No UI |
| `launcher_gui.c` | the window: one state, redrawn each frame, with a hit list for input |
| `lc_window.c` | what a borderless window needs on Windows beyond SDL: edges and Maximise that work, the taskbar left free, the right size on a screen with another scaling |
| `lc_update.c` | updates: the check at start, downloading and checking a release's PC files, swapping them in ([updater.md](updater.md)) |
| `ui_draw.c` | the rasterizer: paths, anti-aliased fills by signed-area accumulation, gradients, shapes. Rows are drawn as runs, with SSE2 or NEON (ctest `ui_draw`) |
| `ui_font.c` | text over stb_truetype, with a glyph cache |
| `ui_icon.c` | the app icon: a firelit stone gate on a night tile, at any size; `--cli icon launcher/app.ico` remakes `app.ico` (built in through `app.rc`) after a change |
| `texpack_review.c` | the HD textures review: which folder each texture belongs to, each model's preview of a folder, and the choices file |
| `texpack_build.c` | the HD texture pack: the disc's textures (`src/texpack/`) through the upscaler into BC7, and fetching the upscaler ([hd-textures.md](hd-textures.md)) |
| `ui_scene.c` | the scene behind every page: a walled town taken by monsters and four adventurers coming to clear it, through a 48-second day |
| `fonts/` | Lato Regular and Bold, New Rocker, each with its SIL OFL text |
| `third_party/` | stb_truetype and stb_image_write (public domain or MIT) |

The layout is a fixed 960 x 600 space, drawn at the window's own pixels, so text and art are as sharp
as the screen: at any Windows scaling, on a Retina Mac, and after a move to another screen. It redraws
about 15 times a second when idle, and not at all while minimised.

The window opens at about three quarters of the screen's free height, in quarter steps of the layout
(`launcher_gui_window_size`; `--cli window <w> <h>` prints it). It is never smaller than 960 x 600
unless the screen is. In the Steam Deck's Game Mode it fills the screen, as the game does.

| Screen | Window, in pixels |
| --- | --- |
| 1920 x 1080 | 1200 x 750 |
| 1920 x 1080 at 150% | 1440 x 900 |
| 2560 x 1440 | 1680 x 1050 |
| 3840 x 2160 | 2640 x 1650 |
| 3840 x 2160 at 150% | 2520 x 1575 |
| Steam Deck, Game Mode | 1280 x 800, the whole screen |

The game's start screens use the same drawing code on a 960 x 540 layout, also at the window's own
pixels, up to 4K (`src/game/net_screen.c`). A device too slow for that many draws fewer and scales
them up; the log says so (`gdl: start screen: drawn at 1920 x 1080`). Scripted runs
([screen-tour.md](screen-tour.md)) draw 960 x 540 everywhere, so their pictures compare.

The art is original. If the game's own art is ever wanted, it should come from the player's disc at
run time.

## Next

- A Build page that runs the build and shows its progress.
- A Game data page that extracts a disc image.
- The icon on `gdlboot.exe` and the game's window.
