# HD textures

The launcher can redraw every texture in the game at 4x with an AI upscaler. The
result is one file, a pack, that the game loads in place of the originals.

Everything is made from the player's own disc and stays on their device. The
repository never holds a texture, a pack or an upscaled image.

- [For players](#for-players): making a pack, the Switch, Android
- [The port's picks](#the-ports-picks): which model each texture uses
- [How it works](#how-it-works)
- [For developers](#for-developers)
- [Measured](#measured): times and sizes

## For players

In the launcher, open **HD textures** and click **Make HD textures**. That does
everything:

1. It downloads the upscaler the first time (about 80 MB).
2. It builds the pack, which takes about 8 minutes on a fast graphics card. The pack
   for a computer is 2.7 GB.
3. The game uses it from its next start.

You need a Mac, or a graphics card with Vulkan. The Steam Deck's own works. You can
look at other pages while it runs, and **Stop** ends it.

**To turn it off** without deleting the pack, use **In the game** on the same page,
or **Options > Graphics > HD Textures**.

### Style

- **Classic** (the default) is the look I picked for each kind of texture.
- **Detailed** adds more surface detail to heroes, monsters and items.

After changing the style, click **Build again**. The Switch's pack takes the style of
the computer's.

### Switch

**Build for the Switch** makes a smaller 2x pack (0.7 GB) that fits its memory. It
takes a few seconds if you already have the computer's pack.

Copy `hd-textures.gtp` to `/switch/gdl/` on the SD card. **Open the folder** shows a
`switch` folder, and the file is in `gdl` inside it. On Windows, with the card in the
PC, **Copy to E:** does it for you.

**Copy only the file, not the `switch` folder.** On a Mac, **Replace** would delete the
card's own `switch` folder first, with your saves and your other homebrew.

### Android

Copy a pack to the device, best the Switch's 2x one, because a 4x pack needs a lot of
memory. Then in the game use **Options > Graphics > HD Textures > Import pack** and
pick the file. The game uses it from its next start: **Restart now**, on the title
screen's **Options > Graphics**, does that for you.

A long press on the app's icon and **Import HD textures** does the same, and also
replaces a pack you already have. With adb:

```sh
adb push hd-textures.gtp /sdcard/Android/data/org.legacyunbound.game/files/
```

### Mac

The same page and button. Apple's OpenGL can't use the packed format, so the game
unpacks the textures as they load, which takes more memory.

### The setting

| `gdl.ini` | Variable | Default | Meaning |
| --- | --- | --- | --- |
| `[video] hd_textures` | `GDL_HD_TEXTURES` | `auto` | `auto`: `hd-textures.gtp` next to `gdl.ini`, then (on the Switch) in the app's folder, or (on Android) in its external files folder; `off`; or a pack's path |
| `[video] hd_style` | `GDL_HD_STYLE` | `classic` | the style the launcher's next build makes: `classic` or `detailed`. Only the launcher reads it; the game draws whatever pack it finds |

The log says which pack loaded: `gdl: hd textures: <path> (22068 textures, 4x)`. A
headless run loads a pack only if `GDL_HD_TEXTURES` names one.

### The port's picks

`launcher/hd-textures-choices.txt`, built into the launcher, says which model each
texture goes through. It holds folder paths, texture keys and model names, never
pictures.

```
* ultrasharp-4x                  every texture no other line names
LEVELS/levelA1/ realesrgan-x4plus a folder on the disc (the longest match wins)
STATIC/ original                 the game's own: left out of the pack
0123456789abcdef realesrgan-x4plus one texture, by its key
```

A texture's own line wins over its folder's, which wins over `*`. A texture belongs to
the first folder of the disc it is found in.

The models are `ultrasharp-4x`, `realesrgan-x4plus`, `realesrgan-x4plus-anime` and
`realesr-animevideov3`, which are in the upscaler download, and `pbrify-span-4x`,
which is built into the launcher.

I compared every model on samples of every group:

| Textures | Model | Why |
| --- | --- | --- |
| Everything not below: characters, monsters, items, weapons, HUD, fonts | Real-ESRGAN | clean edges; UltraSharp turns dithering and font edges into noise |
| `LEVELS/`, `MAPS/` | 4x-UltraSharp | keeps the grain of stone, wood and ground |
| Soft see-through effects, in any folder (6,058 textures) | AnimeVideo v3 | the only one that keeps glows, fire and smoke soft; the others draw hard or dark outlines |
| The three small pixel fonts | original (left out) | every model smudges 8-pixel letters |

#### Styles

A style is a few lines over the picks (`tp_styles` in `launcher/texpack_build.c`). A
texture's own line still wins, so soft effects and pixel fonts are the same in every
style.

| Style | Lines over the picks |
| --- | --- |
| Classic | none |
| Detailed | `PLAYERS/`, `MONSTERS/`, `ITEMS/`, `WEAPONS/`, `POWERUPS/`: `pbrify-span-4x`, which draws mail, leather and scales where Real-ESRGAN smooths them |

To add a style, put it at the end of `tp_styles`. The pack's header holds the style's
number, and `texpack info` prints it.

`tools/scripts/hd_picks.py` writes the choices file from these rules and a scan of the
disc (`GDL_SCAN_KEYS=1 gdl-launcher --cli texpack scan`). A texture is a soft effect
when at least a quarter of its visible pixels are partly see-through.

**For modders:** your own `hd-textures-choices.txt` next to `gdl.ini` overrides the
lines it names. Capitals don't matter, and the last of two lines for the same thing
counts.

### Reviewing the picks (developers)

`gdl-launcher --dev` shows **Upscaler** (the `*` line) and **Review textures** in place
of **Style**. In a checkout it edits `launcher/hd-textures-choices.txt` directly, so a
review is a normal commit.

The review shows one folder at a time, with each model's result beside the original:

- **Folder**, `<` and `>`, or Page Up and Page Down change folder. The first time, a
  folder takes about half a minute to upscale.
- **Whole folder** sets the model for all its textures.
- **Click a picture**, or press 1 to 5, to use it for this texture. **Use the
  folder's** undoes that. A dot marks a texture with its own pick.
- **Left and right** go through the textures. Click the small picture to move the part
  shown.

Every pick is saved at once. A model is any `models/<name>.param` in the upscaler's
folder.

## How it works

### Finding a texture

Each texture is found by its **key**, a hash of its size and its decoded pixels
(`gdl_texpack_key`, `include/gdl_texpack.h`). The launcher computes it from the disc
and the renderer when it uploads a texture. So a pack needs no names, addresses or
game data.

### Reading the disc

`src/texpack/texpack_disc.c` reads the extracted folder or the image, in the same
order, so both give the same pack.

Each model folder has `OBJECTS.PS2`, which lists the textures, and `TEXTURES.PS2` with
their pixels. They are converted the way the game does when it loads a model
(`pbLoadTex` and `sXlatTexture`). The US disc has 22,068 different textures in 711
folders.

### Building

`launcher/texpack_build.c` works in chunks of 1,024 textures, so the work folder stays
small:

1. **Prepare.** Colours are spread into see-through pixels, so no junk reaches an edge.
   Each texture gets a border, and its alpha goes in a second image.
2. **Combine.** Textures up to 64x64 share sheets of up to 1024x1024. The upscaler
   takes 10 to 30 ms for any image, so this saves minutes.
3. **Upscale.** One run of `realesrgan-ncnn-vulkan` does a whole chunk.
4. **Pack.** Meanwhile the processor cuts up the chunk before it, puts the alpha back,
   makes the smaller sizes and compresses everything to BC7.

The Switch's pack copies each texture from the PC's, without its largest size, so
nothing is compressed again.

### The pack

`hd-textures.gtp`, little-endian: a 32-byte header (`GDLHDTX1`, version,
count, scale, flags (the low byte: the launcher's style), index offset), each texture's levels largest first, then
the index, sorted by key (32 bytes an entry: key, top size, levels,
format, offset, size). The game reads the index at start and each
texture's levels when the game uploads it.

### Drawing

A texture from the pack is uploaded as BC7 with its own mips, or decoded to RGBA8 on a
GPU without BC7. The game itself never knows.

- **Immutable storage** is used where the driver has it, which is a quarter faster on
  the Switch. `GDL_HD_STORAGE=0` turns it off.
- **Reading ahead:** with the render thread, a helper reads the pack before the uploads
  need it, up to 48 MB. `GDL_HD_PREFETCH=0` turns it off.
- `GDL_LOAD_STATS=1` logs how long the uploads took.

## For developers

The page's work, from the command line:

```
gdl-launcher --cli texpack fetch
gdl-launcher --cli texpack scan
gdl-launcher --cli texpack build <pc|switch> [--style classic|detailed] [model] [pack]
gdl-launcher --cli texpack info [pack]
gdl-launcher --cli texpack review <folder> <png> [scale] [texture]
```

| Variable | Meaning |
| --- | --- |
| `GDL_UPSCALER_DIR` | another upscaler folder |
| `GDL_UPSCALER_ZIP` | another copy of the upscaler's download |
| `GDL_HD_CHOICES` | another choices file |
| `GDL_USER_DIR` | another settings folder, for the work folder and the packs |
| `GDL_TEX_DUMP=<dir>` | the game writes each texture it uses, named by its key. Never commit these |

- A model missing from the upscaler's folder is downloaded again.
- To compare a frame with and without a pack, use `GDL_HD_TEXTURES=<pack>` with
  `GDL_SHOT`.
- CI builds a small pack in both styles and loads it on the Mac, the PC and the Android
  emulator ([screen-tour.md](screen-tour.md), "HD packs").

## Third-party code

- `src/texpack/third_party/bc7enc.c`, `bc7decomp.cpp` (Richard Geldreich,
  MIT or public domain, `LICENSE-bc7enc.txt`).
- `src/texpack/third_party/stb_image.h` (public domain or MIT).
- The upscaler is downloaded, not shipped: Real-ESRGAN ncnn Vulkan
  (xinntao, BSD-3-Clause) with its models, and 4x-UltraSharp (Kim2091,
  CC BY-NC-SA 4.0) as ncnn files from Upscayl's repository at a fixed
  commit. UltraSharp's licence is non-commercial: fine for this port, and
  credited here.
- `launcher/models/pbrify-span-4x.param`, `.weights`: 4x-PBRify_UpscalerSPANV4
  by Kim2091 (part of PBRify_Remix), CC0 1.0, converted to ncnn with
  `tools/scripts/convert_span_ncnn.py` (`launcher/models/README.md`).

## Measured

**Building**, on the PC (RTX 5080, 24 threads, 2026-12-10):

| | |
| --- | --- |
| Textures on the disc | 22,068 in 711 folders |
| The 4x build | 483 s: 41 s reading the disc, the rest mostly the upscaler |
| The PC's pack | 2.7 GB |
| The Switch's pack, from the PC's | 0.7 GB, 3 s |
| Work folder | a few hundred MB at most |

Detailed takes about as long, and 9,651 of its textures use its own model. Two builds
of the same picks hold the same textures, in a different order.

**On the Switch** (2x pack, A1), play runs at the same speed with a pack. Loading takes
longer. Reading ahead and immutable storage cut that (four players, 2026-12-06):

| | Before | After |
| --- | --- | --- |
| Loading A1 | 1848, 1977 ms | 1313, 1457 ms |
| The pack's textures, in that | 1365, 1452 ms | 665, 673 ms |
