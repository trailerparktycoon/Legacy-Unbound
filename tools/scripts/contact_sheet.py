#!/usr/bin/env python3
"""A contact sheet of the screen tours (docs/screen-tour.md, "Contact
sheet"; docs/release-checklist.md): every screen the short and long tours
saved, side by side per platform, the cells that differ from the first
column's picture in red under each. One HTML page and its pictures, for a
glance before publishing.

    python3 tools/scripts/contact_sheet.py --out build/rc-check/sheet-X --col "PC=DIR" --col "Mac=DIR" ...

Each --col is a platform's label and its folders (comma-separated) holding tour runs
(<run>/window-<n>.ppm, as screentour.py, screentour_long.py and
hdpack_check.py leave them; folders under it are searched too, so a
--work holding several tours is one column). The first column is the
reference. A screen another column lacks shows as missing. The pictures
are the game's, made from the player's disc: the sheet stays under
build/ and is never committed or uploaded. Python's standard library only.
"""
import argparse
import html
import os
import struct
import sys
import zlib

SCR = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, SCR)
import interp_pictures as pics  # noqa: E402
import screentour  # noqa: E402


def own_by_design():
    """(run, picture) of the screens each platform draws its own way: the
    long tour's Graphics page and the Saves pages that show this machine's
    folders or the time (screentour_long.OWN, SAVES_PAGES)."""
    import screentour_long as long
    out = {("startsaves", "window-%d.ppm" % (i + 1)) for i, p in enumerate(long.SAVES_PAGES) if not p[2]}
    out |= {(c[0], "window-%d.ppm" % c[5]) for c in long.CHECKS if c[0] in long.OWN and c[5]}
    return out


def write_png(path, w, h, rgb):
    """rgb: a list of (r, g, b), w * h of them."""
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        for r, g, b in rgb[y * w:(y + 1) * w]:
            raw += bytes((r, g, b))

    def chunk(kind, data):
        c = struct.pack(">I", len(data)) + kind + data
        return c + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b""))


def shots(roots):
    """{(run, picture name): path} under each of roots (a column's folders,
    comma-separated: the short tour's and the long tour's, whose run names
    differ)."""
    out = {}
    for root in roots.split(","):
        for d, _, files in os.walk(root):
            for f in files:
                if f.startswith("window-") and f.endswith(".ppm"):
                    out[(os.path.relpath(d, root), f)] = os.path.join(d, f)
    return out


def diff_cells(a, b):
    """screentour's cells of two pictures; the mask and how many differ."""
    mask = [max(abs(x[0] - y[0]), abs(x[1] - y[1]), abs(x[2] - y[2])) > screentour.TOL
            for x, y in zip(screentour.cells(a), screentour.cells(b))]
    return mask, sum(mask)


def build(out, cols):
    """cols: [(label, folder)]. The page's path."""
    os.makedirs(out, exist_ok=True)
    found = [(label, shots(folder)) for label, folder in cols]
    keys = sorted(set().union(*[set(s) for _, s in found]), key=lambda k: (k[0], int(k[1][7:-4].split("-")[0])
                                                                           if k[1][7:-4].split("-")[0].isdigit()
                                                                           else 0))
    rows, differ, own = [], 0, own_by_design()
    for n, key in enumerate(keys):
        cells, ref = [], None
        for c, (label, s) in enumerate(found):
            path = s.get(key)
            img = pics.load_ppm(path) if path else None
            if not img:
                cells.append('<td class="none">missing</td>')
                continue
            name = "%03d-%d.png" % (n, c)
            small = pics.reduce(img)
            write_png(os.path.join(out, name), pics.W, pics.H, small)
            note, extra = "", ""
            if ref is None:
                ref = img
                note = "reference"
            else:
                mask, k = diff_cells(img, ref)
                note = "%d cells differ" % k
                if (os.path.basename(key[0]), key[1]) in own:
                    note += " (each platform's own by design)"
                elif k > screentour.LIMIT:
                    differ += 1
                    note = '<b class="bad">%s</b>' % note
                gw = screentour.GRID[0]
                fx, fy = pics.W // gw, pics.H // screentour.GRID[1]
                red = [(255, 40, 40) if mask[(i // pics.W // fy) * gw + (i % pics.W) // fx] else
                       (c_[0] // 3, c_[1] // 3, c_[2] // 3) for i, c_ in enumerate(small)]
                dname = "%03d-%d-diff.png" % (n, c)
                write_png(os.path.join(out, dname), pics.W, pics.H, red)
                extra = '<br><img src="%s" alt="cells that differ">' % dname
            cells.append('<td><img src="%s" alt="%s"><br>%s%s</td>' % (name, html.escape(label), note, extra))
        rows.append("<tr><th>%s<br>%s</th>%s</tr>" % (html.escape(key[0]), html.escape(key[1]), "".join(cells)))
    head = "".join("<th>%s</th>" % html.escape(label) for label, _ in cols)
    page = os.path.join(out, "index.html")
    with open(page, "w", encoding="utf-8") as f:
        f.write("""<!doctype html><meta charset="utf-8"><title>Screen tour contact sheet</title>
<style>body{font:13px system-ui,sans-serif;background:#111;color:#ddd;margin:16px}
table{border-collapse:collapse}td,th{border:1px solid #333;padding:4px;vertical-align:top;text-align:center}
th{font-weight:600}img{width:320px;height:240px;image-rendering:pixelated}.none{color:#777}
.bad{color:#f55}</style>
<h1>Screen tour contact sheet</h1>
<p>%d screens, %d columns; %d pictures differ from the reference (%s) beyond the tour's limit
(%d of %dx%d cells), not counting the screens each platform draws its own
way (the Graphics page; the Saves pages that show this machine's folders or
the time). Under each, the cells that differ, in red.</p>
<table><tr><th>run / picture</th>%s</tr>%s</table>
""" % (len(keys), len(cols), differ, html.escape(cols[0][0]) if cols else "-", screentour.LIMIT,
       screentour.GRID[0], screentour.GRID[1], head, "".join(rows)))
    return page, len(keys), differ


def self_test():
    """Made-up pictures in two columns: the sheet and its counts."""
    import tempfile
    tmp = tempfile.mkdtemp(prefix="gdl-sheet-")

    def write(col, run, name, colour, block=False):
        d = os.path.join(tmp, col, run)
        os.makedirs(d, exist_ok=True)
        w, h = 64, 48
        px = bytearray()
        for y in range(h):
            for x in range(w):
                px += bytes((250, 250, 250) if block and 5 <= x < 30 and 5 <= y < 20 else colour)
        with open(os.path.join(d, name), "wb") as f:
            f.write(b"P6\n%d %d\n255\n" % (w, h) + px)

    write("a", "level", "window-5.ppm", (20, 30, 40))
    write("b", "level", "window-5.ppm", (20, 30, 40), block=True)
    write("a", "level", "window-7.ppm", (20, 30, 40))
    page, n, differ = build(os.path.join(tmp, "sheet"), [("A", os.path.join(tmp, "a")), ("B", os.path.join(tmp, "b"))])
    with open(page, encoding="utf-8") as f:
        text = f.read()
    ok = n == 2 and differ == 1 and "missing" in text and os.path.exists(os.path.join(tmp, "sheet", "000-1-diff.png"))
    with open(os.path.join(tmp, "sheet", "000-0.png"), "rb") as f:
        ok = ok and f.read(8) == b"\x89PNG\r\n\x1a\n"
    print("contact_sheet self-test: " + ("PASS" if ok else "FAIL (%d screens, %d differ)" % (n, differ)))
    return 0 if ok else 1


def main():
    if "--self-test" in sys.argv[1:]:
        return self_test()
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--out", required=True)
    ap.add_argument("--col", action="append", required=True, help="LABEL=FOLDER; the first is the reference")
    a = ap.parse_args()
    cols = [tuple(c.split("=", 1)) for c in a.col]
    page, n, differ = build(a.out, cols)
    print("contact sheet: %s (%d screens, %d differ from %s)" % (page, n, differ, cols[0][0]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
