#!/usr/bin/env python3
"""Six picture glitches a player saw (LU #6, 0.9.8 on Android), checked,
three their first repair made on the way back from a level, and what a
later one made of new screens.

    python3 tools/scripts/glitch_pictures.py --exe <gdl> --disc <disc> [--work DIR]

Five runs on the fixed clock, side by side, each a pad script and the window
saved on the frames named below (interp_pictures.py's run and its 320x240
cells):

  - swirl (portal run, 1532): the in-between picture has no dark wedge in
    the Tower's portal swirl: cells darker than in both the frames either
    side of it (d3d_interp.c, pair_slices; GDL_INTERP_SLICES=0 fails it).
  - beam (portal run, 1535): the light over the portal isn't squeezed in
    the in-between picture where its animation starts again (d3d_interp.c,
    pair_check_turn; GDL_INTERP_TURN=0 fails it).
  - sky (return run, 2214): no seam in the green sky of the in-between
    picture as the camera swings round (a scrolled piece paired with its
    neighbour; before pair_slices wanted a whole disc).
  - jump (return run, 2227): the swirl, turned 54 degrees in that frame,
    is whole and full size in the in-between picture: no ground at its lower
    edge (pair_check_turn, spins; one slice of four was left out of the
    blend and the others shrank).
  - light (return run, 2252): the light, turned 46 degrees, is as wide in
    the in-between picture as in the frames either side (the same).
  - ring (portal run, 1537, the game's own frame): no thin ring against
    the black sky above the light (src/game/exit_light.c).
  - streak (two runs, 1528, the game's own frame): the pause menu looks the
    same with an arrow in the air behind it as with none (patches.txt,
    mb_tree_all.h).
  - gold (shop run, 2340, the game's own frame): the coins beside the scroll
    have no gap (patches.txt, shop_all.h).
  - scroll (the same picture): no dark line across the shop's scroll where
    two of its pictures meet (gdl_blit_edges in src/game/exit_light.c).
  - change (return run, 1252, 1362, 1895; shop run, 1581): where a new
    screen comes, the picture in between is it, whole: not its frame
    folded to a line, nor its page (d3d_interp.c, corner_of and places;
    draw_owner.c, flat_id).

Prints each figure, then PASS or every failure; exits 0 or 1. Nothing is
committed: the pictures are output of the player's disc.
"""
import argparse
import os
import sys
import threading

SCR = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(SCR))
sys.path.insert(0, SCR)
import interp_pictures as ip  # noqa: E402

TOWER = {"GDL_START_WAVE": None}
PORTAL_ENV = dict(TOWER, GDL_GOTO="36.5,0,-105@1450")
SHOP_ENV = dict(TOWER, GDL_START_POTIONS="5")
RETURN_ENV = {"GDL_START_WAVE": "0x100", "GDL_SCREENLOG": "screen.txt", "GDL_SCREENLOG_EXP": "1100:3000",
              "GDL_SCREENLOG_EXIT": "1130", "GDL_GOTO": "36.5,0,-105@2150"}
SHOOT = "1488 0 A"
SWIRL, BEAM, RING, STREAK, GOLD = 1532, 1535, 1537, 1528, 2340
SWIRL_DARK = 90          # r + g + b darker than both frames
SWIRL_MAX = 16           # cells: 5 on the Mac, 34 with GDL_INTERP_SLICES=0
BEAM_MAX = 0.007         # of the picture unlike both frames: 0.23% on the Mac, 1.31% with GDL_INTERP_TURN=0
SKY, JUMP, LIGHT = 2214, 2227, 2252
SKY_BOX = (30, 35, 100, 120)     # the sky left of the pillars, in cells
SKY_DARK = 30                    # a pixel this much less green than those 3 either side
LIGHT_BOX = (150, 139, 215, 156)  # the light's foot, its brightest part
LIGHT_BLUE = 150         # as bright as that
JUMP_BOX = (176, 143, 192, 148)  # the swirl's lower edge
SKY_MAX = 20             # pixels, as a seam is a pixel wide: 0 on the Mac, 198 at b687defb
LIGHT_MAX = 15           # cells: 1 on the Mac, 39 with 0.9.8's d3d_interp.c
JUMP_BLUE = 12           # the swirl and the light are bluer than green by this, the ground isn't
JUMP_MAX = 34            # cells: 23 on the Mac, 52 at b687defb
RING_BOX = (168, 28, 183, 41)   # black sky the ring crossed
RING_BLUE, RING_MAX = 8, 10     # the sky has no blue; cells: 3 on the Mac, 24 before
SCROLL_ROWS, SCROLL_COLS = (0.63, 0.68), (0.156, 0.594)  # where they meet, of the window's height and width
SCROLL_MAX = 20          # a row's mean r + g + b below both rows near it: 9 on the Mac, 37 before
STREAK_LEFT = 32         # the menu's parchment is right of this; the trail still shows left of it
STREAK_TOL, STREAK_MAX = 10, 5  # cells: 0 on the Mac, 327 before
CHANGES = (1252, 1362, 1895)     # new screens in the return run
PAGE = 1581              # and in the shop run
CHANGE_TOL, CHANGE_MAX = 10, 200  # cells unlike the new screen: 0 on the Mac, 1862 to 10486 at 5a2c6f15
GOLD_COLS = (18, 20)     # left of the scroll
GOLD_ROWS = (15, 155)
GOLD_GAP = 10            # rows with no coin between coins: 4 at most on the Mac, 21 before


def cells(work, name):
    img = ip.load_ppm(os.path.join(work, name))
    return ip.reduce(img) if img else None


def gold_gap(pic, x):
    """The longest run of rows without a coin between two with one."""
    coin = [pic[y * ip.W + x][0] > pic[y * ip.W + x][2] + 50 for y in range(*GOLD_ROWS)]
    on = [i for i, c in enumerate(coin) if c]
    return max((b - a - 1 for a, b in zip(on, on[1:])), default=None)


def narrower(p, box):
    """How many cells the light's rows in box are narrower in the in-between
    picture than in the frame where they are narrowest, all together. Not
    where its streaks are: it turns, and half way they are in neither
    frame's places."""
    x0, y0, x1, y1 = box

    def wide(pic, y):
        on = [x for x in range(x0, x1) if pic[y * ip.W + x][2] > LIGHT_BLUE and
              min(pic[y * ip.W + x][0], pic[y * ip.W + x][2]) > 0.8 * pic[y * ip.W + x][1]]
        return on[-1] - on[0] + 1 if on else 0
    return sum(max(min(wide(p["prev"], y), wide(p["game"], y)) - wide(p["mid"], y), 0) for y in range(y0, y1))


def seam(img):
    """Pixels of a thin dark line across the sky."""
    w, h, px = img
    cw = min(w, h * 4 // 3)
    x0, n = (w - cw) // 2, 0
    for y in range(h * SKY_BOX[1] // ip.H, h * SKY_BOX[3] // ip.H):
        for x in range(x0 + cw * SKY_BOX[0] // ip.W, x0 + cw * SKY_BOX[2] // ip.W):
            i = (y * w + x) * 3 + 1
            n += px[i] + SKY_DARK < min(px[i - 9], px[i + 9])
    return n


def line_across(img):
    """How much darker the darkest row of the scroll is than those near it."""
    w, h, px = img
    x0, x1, k = int(w * SCROLL_COLS[0]), int(w * SCROLL_COLS[1]), max(h // 190, 2)
    y0, y1 = int(h * SCROLL_ROWS[0]), int(h * SCROLL_ROWS[1])
    row = {y: sum(px[(y * w + x0) * 3:(y * w + x1) * 3]) // (x1 - x0) for y in range(y0 - k, y1 + k)}
    return max(max(min(row[y - k], row[y + k]) - row[y] for y in range(y0, y1)), 0)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--exe", required=True)
    ap.add_argument("--disc", required=True)
    ap.add_argument("--work", default=os.path.join(ROOT, "build", "glitch-pictures"))
    a = ap.parse_args()
    work = os.path.abspath(a.work)
    os.makedirs(work, exist_ok=True)
    with open(os.path.join(SCR, "glitch_arrow_pad.txt")) as f:
        lines = f.read().splitlines()
    if SHOOT not in lines:
        print("FAIL glitch_arrow_pad.txt has no line %r" % SHOOT)
        return 1
    no_arrow = os.path.join(work, "no_arrow_pad.txt")
    with open(no_arrow, "w") as f:
        f.write("\n".join(line for line in lines if line != SHOOT) + "\n")
    fails = []
    runs = (("portal", "glitch_portal_pad.txt", (SWIRL, BEAM, RING), PORTAL_ENV),
            ("arrow", "glitch_arrow_pad.txt", (STREAK,), TOWER),
            ("no-arrow", no_arrow, (STREAK,), TOWER),
            ("shop", "glitch_shop_pad.txt", (PAGE, GOLD), SHOP_ENV),
            ("return", "glitch_return_pad.txt", CHANGES + (SKY, JUMP, LIGHT), RETURN_ENV))

    def go(name, pad, shots, env):
        why = ip.run(os.path.abspath(a.exe), a.disc, os.path.join(work, name), pad, max(shots) + 5, shots, env)
        if why:
            fails.append("the %s run: %s" % (name, why))

    threads = [threading.Thread(target=go, args=r) for r in runs]
    for t in threads:
        t.start()
    for t in threads:
        t.join()

    def judge(what, value, limit, shown, why):
        print("%s: %s (limit %d)" % (what, shown % value, limit))
        if value > limit:
            fails.append("%s: %s, limit %d: %s" % (what, shown % value, limit, why))

    portal = os.path.join(work, "portal")
    p = ip.pictures(portal, SWIRL)
    if all(p.values()):
        n = sum(min(sum(x), sum(y)) - sum(m) > SWIRL_DARK for m, x, y in zip(p["mid"], p["prev"], p["game"]))
        judge("swirl", n, SWIRL_MAX, "%d cells darker than both frames", "a dark wedge in the portal's swirl")
    else:
        fails.append("swirl: no in-between picture")
    p = ip.pictures(portal, BEAM)
    if all(p.values()):
        print("beam", end=" ")
        ip.check_between(portal, BEAM, p, fails, BEAM_MAX)
    else:
        fails.append("beam: no in-between picture")
    back = os.path.join(work, "return")
    img = ip.load_ppm(os.path.join(back, "window-%d.ppm" % SKY))
    if img:
        judge("sky", seam(img), SKY_MAX, "%d pixels of a dark line", "a seam in the sky")
    else:
        fails.append("sky: no in-between picture")
    p = ip.pictures(back, LIGHT)
    if all(p.values()):
        judge("light", narrower(p, LIGHT_BOX), LIGHT_MAX, "%d cells narrower than both frames", "the portal's light narrower")
    else:
        fails.append("light: no in-between picture")
    g = cells(back, "window-%d.ppm" % JUMP)
    if g:
        x0, y0, x1, y1 = JUMP_BOX
        n = sum(g[y * ip.W + x][2] <= g[y * ip.W + x][1] + JUMP_BLUE for y in range(y0, y1) for x in range(x0, x1))
        judge("jump", n, JUMP_MAX, "%d cells of ground at the swirl's edge", "a gap in the portal's swirl")
    else:
        fails.append("jump: no in-between picture")
    for run, n in [("return", n) for n in CHANGES] + [("shop", PAGE)]:
        m, g = (cells(os.path.join(work, run), "window-%d%s.ppm" % (n, x)) for x in ("", "-game"))
        if m and g:
            odd = sum(max(abs(x - y) for x, y in zip(s, t)) > CHANGE_TOL for s, t in zip(m, g))
            judge("change %d" % n, odd, CHANGE_MAX, "%d cells unlike the new screen", "a new screen not whole")
        else:
            fails.append("change %d: no picture" % n)
    g = cells(portal, "window-%d-game.ppm" % RING)
    if g:
        x0, y0, x1, y1 = RING_BOX
        n = sum(g[y * ip.W + x][2] > RING_BLUE for y in range(y0, y1) for x in range(x0, x1))
        judge("ring", n, RING_MAX, "%d cells lit in the black sky", "a ring above the portal's light")
    else:
        fails.append("ring: no picture")
    g = cells(os.path.join(work, "arrow"), "window-%d-game.ppm" % STREAK)
    q = cells(os.path.join(work, "no-arrow"), "window-%d-game.ppm" % STREAK)
    if g and q:
        odd = [max(abs(m - n) for m, n in zip(s, t)) > STREAK_TOL for s, t in zip(g, q)]
        n = sum(o for i, o in enumerate(odd) if i % ip.W >= STREAK_LEFT)
        if not any(odd):
            fails.append("streak: no arrow in the air when the menu came up")
        judge("streak", n, STREAK_MAX, "%d cells of the menu changed by the arrow", "its trail is over the menu")
    else:
        fails.append("streak: no picture")
    g = cells(os.path.join(work, "shop"), "window-%d-game.ppm" % GOLD)
    if g:
        gaps = [gold_gap(g, x) for x in GOLD_COLS]
        if None in gaps:
            fails.append("gold: no coins beside the scroll")
        else:
            judge("gold", max(gaps), GOLD_GAP, "%d rows without a coin", "a gap in the gold pile")
    else:
        fails.append("gold: no picture")
    img = ip.load_ppm(os.path.join(work, "shop", "window-%d-game.ppm" % GOLD))
    if img:
        judge("scroll", line_across(img), SCROLL_MAX, "a row %d darker than those near it", "a line across the shop's scroll")
    else:
        fails.append("scroll: no picture")
    for f in fails:
        print("FAIL " + f)
    if not fails:
        print("PASS")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
