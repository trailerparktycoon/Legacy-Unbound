"""Writes launcher/hd-textures-choices.txt, the port's HD texture picks
(docs/hd-textures.md), from the rules below and a scan of the disc.

    gdl-launcher --cli texpack scan   (with GDL_SCAN_KEYS=1) > keys.txt
    python tools/scripts/hd_picks.py keys.txt

The scan lists each texture's key, size, first folder, the share of its
visible pixels that are part see-through, how many those are, and how many
alpha levels it has. Only keys, folders and model names reach the output:
nothing from the game.

The rules came from comparing every model on samples of every disc group
(2026-11-21):
- Level and map surfaces (stone, wood, ground) keep the most texture with
  4x-UltraSharp.
- Characters, monsters, items, weapons, the HUD and fonts come out
  cleanest with Real-ESRGAN; UltraSharp turns dithering and font edges to
  noise there.
- Soft see-through effects (glows, fire, smoke, magic) keep their soft
  edges only with AnimeVideo v3; the others draw hard or dark outlines
  around them. They are picked by texture, wherever they are.
- The small pixel fonts (2026-11-25) stay the game's own: at 8 pixels a
  letter every upscaler rounds them into smudges (the name screen's
  "Accept" read "Aooept"), and the originals are crisp at any size.
"""
import sys

DEFAULT = "realesrgan-x4plus"
FOLDERS = [("LEVELS/", "ultrasharp-4x"), ("MAPS/", "ultrasharp-4x")]
SOFT = "realesr-animevideov3"
# The small pixel fonts, kept out of the pack: the 8x8 font (prompts such as
# Accept/Cancel), the small serif font and the HUD's digits.
PIXEL_FONTS = ["32b19200ed91b7ad", "350ad67b337cdf80", "c9ad25852ea5d61d"]


def is_soft(share, count, levels):
    return share >= 0.25 and count >= 16 and levels >= 12


def main(argv):
    if len(argv) < 2:
        sys.exit(__doc__)
    soft = []
    for line in open(argv[1], encoding="ascii", errors="replace"):
        f = line.split()
        if len(f) != 6 or len(f[0]) != 16:
            continue
        if is_soft(float(f[3]), int(f[4]), int(f[5])):
            soft.append(f[0])
    out = argv[2] if len(argv) > 2 else "launcher/hd-textures-choices.txt"
    with open(out, "w", encoding="ascii", newline="\n") as o:
        o.write("""# The port's HD texture picks (docs/hd-textures.md): which upscaler model
# each texture goes through when a player builds their pack. Built into the
# launcher; players never edit it. Made by tools/scripts/hd_picks.py from a
# scan of the disc, then reviewed with `gdl-launcher --dev` (Review textures),
# which edits this file in a checkout.
#
# Lines: "* <model>" for every texture no other line names, "<FOLDER>/ <model>"
# for a folder of the disc (the longest match wins), "<16-digit key> <model>"
# for one texture. Models: ultrasharp-4x, realesrgan-x4plus,
# realesrgan-x4plus-anime, realesr-animevideov3, or original (the game's own,
# left out of the pack). A key is a hash of the texture's decoded pixels
# (gdl_texpack_key), never the pixels themselves: nothing from the game is in
# this file.

# Characters, monsters, items, weapons, the HUD and fonts.
* %s

# Level and map surfaces.
""" % DEFAULT)
        for folder, model in FOLDERS:
            o.write("%s %s\n" % (folder, model))
        o.write("\n# Soft see-through effects (glows, fire, smoke, magic), wherever they are.\n")
        for k in sorted(set(soft) - set(PIXEL_FONTS)):
            o.write("%s %s\n" % (k, SOFT))
        o.write("\n# The small pixel fonts: the game's own, crisp at any size.\n")
        for k in PIXEL_FONTS:
            o.write("%s original\n" % k)
    print("%s: %d effects" % (out, len(set(soft) - set(PIXEL_FONTS))))


if __name__ == "__main__":
    main(sys.argv)
