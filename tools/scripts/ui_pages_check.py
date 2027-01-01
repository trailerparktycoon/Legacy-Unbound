#!/usr/bin/env python3
"""The start screen's Saves pages say what they should (docs/cross-save.md,
docs/screen-tour.md "The Saves pages"): each page drawn headless by the
launcher (--cli screenshot, the sample saves ui_saves.c fills in), every
string it draws read back from GDL_UI_TEXTLOG (launcher/ui_font.c), and
each page's words in PAGES there. The both-changed question must offer
both sets, Choose and Decide later. The HD textures page must name the one
file to copy to a Switch's card. The ctest launcher_saves_words runs it.

    python3 tools/scripts/ui_pages_check.py --launcher <gdl-launcher> [--work DIR]

No disc needed. PASS, or every failure; exits 0 or 1.
"""
import argparse
import os
import subprocess
import sys
import tempfile

PAGES = {
    "hd": ("NINTENDO SWITCH", "Build for the Switch"),
    "saves-menu": ("SAVES", "Export saves", "Import saves", "Upload saves", "Download saves", "Restore a backup",
                   "Sync: off"),
    "saves-pick": ("Pick a saves file", "Choose", "Back"),
    "saves-confirm": ("Every slot becomes the file's, empty ones too. Your saves now are kept in backups first.",
                      "Cancel", "ARWEN"),
    "saves-done": ("Your saves were replaced", "Done"),
    "saves-code": ("Your code", "Delete from server", "Done"),
    "saves-entry": ("Enter the code", "Download", "Back"),
    "saves-sync": ("Sync is off", "Turn on sync", "Join sync"),
    "saves-pair": ("Pair your other device", "Done"),
    "saves-ask": ("Both devices changed these saves since they last synced. Pick one set: the other is kept in "
                  "backups.", "Keep this device's", "Use the other device's", "Choose", "Decide later"),
    "disc": ("Choose your disc image", "My disc.iso", "The game's folder", "Choose", "Back"),
    "disc-folder": ("Choose your disc image", "..", "My disc.iso", "Choose", "Back"),
}

# Sentences a page wraps, at other words on a Mac than on a PC: looked for in
# the page's lines joined.
WRAPPED = {
    # The pack's file alone, never its switch folder: the Finder's Replace
    # would delete the card's own, with the saves in it.
    "hd": ("Then copy hd-textures.gtp to switch/gdl on the SD card: the game finds it there.",),
}


def page_words(path):
    """{page: the strings drawn on it, in order} from a GDL_UI_TEXTLOG file."""
    out, page = {}, None
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            line = line.rstrip("\r\n")
            if line.startswith("page "):
                page = line[5:]
                out[page] = []
            elif line.startswith("text ") and page:
                out[page].append(line[5:])
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--launcher", required=True)
    ap.add_argument("--work")
    a = ap.parse_args()
    work = a.work or tempfile.mkdtemp(prefix="gdl-ui-pages-")
    os.makedirs(work, exist_ok=True)
    log = os.path.join(work, "text.txt")
    fails = []
    for page in PAGES:
        if os.path.exists(log):
            os.remove(log)
        env = dict(os.environ, GDL_UI_TEXTLOG=log, SDL_VIDEODRIVER="offscreen")
        p = subprocess.run([a.launcher, "--cli", "screenshot", page, os.path.join(work, page + ".png"), "1", "10"],
                           env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        words = page_words(log).get(page, []) if os.path.exists(log) else []
        missing = [w for w in PAGES[page] if w not in words]
        missing += [w for w in WRAPPED.get(page, ()) if w not in " ".join(words)]
        print("%s: %d strings drawn%s" % (page, len(set(words)), ", missing %s" % missing if missing else ""))
        if p.returncode:
            fails.append("%s: the screenshot failed: %s" % (page, p.stdout.strip()[-200:]))
        elif missing:
            fails.append("%s: doesn't say %s" % (page, "; ".join(missing)))
    for f in fails:
        print("FAIL " + f)
    if not fails:
        print("PASS")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
