#!/usr/bin/env python3
"""HD texture packs built and loaded (docs/hd-textures.md, docs/screen-tour.md
"HD packs"): a small pack made from the player's disc with the launcher's
own builder, then the game with it, as a player's would load it.

    python3 tools/scripts/hdpack_check.py --exe <gdl> --launcher <gdl-launcher> --disc <disc> [--work DIR]
        [--upscaler DIR] [--against DIR]
    python3 tools/scripts/hdpack_check.py --android --packs DIR [--work DIR] [--against DIR]

The pack: KEYS, eight of A1's textures, every other texture left out
("original" over each line of the shipped picks and the styles', which the
builder always reads first). Built twice: Classic, the keys through the
quickest model (realesr-animevideov3), and Detailed, through Detailed's own
(pbrify-span-4x); a few seconds each. Then a copy of the Detailed one with
its style flags cleared, as every pack made before styles has them: it must
read as Classic (texpack info). The upscaler comes from --upscaler, fetched
there by the launcher (texpack fetch) when it isn't.

Then screentour.py's level run up to frame 1210 (A1, the pause menu at
1040, the level up at 1110), once with no pack and once with each:

  - the log names the pack with its eight textures, and by frame 1200 all
    eight are drawn from it;
  - the screens' words are the no-pack run's, line for line (a pack
    changes pictures, never what the game draws);
  - the pause menu's picture, over A1, differs from the no-pack run's in
    at least MIN_CHANGED of its pixels (the pack's textures show);
  - with --against (another platform's --work), each picture matches that
    platform's (screentour.py's cells and limit).

--android: the same runs on the attached device or emulator, each pack
(another machine's --work, the Mac's in CI) brought in as a player does:
Download/, the app's "Import HD textures" shortcut, Android's file picker
(tapped through uiautomator), HdPack's copy next to gdl.ini; then that copy
loaded (by its path: a headless run reads no gdl.ini, so auto would look
elsewhere).

Nothing is committed: the packs are made from the player's disc. PASS, or
every failure; exits 0 or 1.
"""
import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
import time

SCR = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(SCR))
sys.path.insert(0, SCR)
import gamecheck  # noqa: E402
import interp_pictures as pics  # noqa: E402
import screentour  # noqa: E402

# A1's textures on screen behind the pause menu (keys: gdl_texpack_key of
# the top level, as the shipped picks name them; GDL_TEX_DUMP lists them).
KEYS = ("50699fc2196711c4", "f7d1db287ae65d5a", "4955b6731061484a", "2c20f99ce4a1b4bd",
        "e6891cc7cc57bf27", "e1433c459e6c536d", "8faebec1549cd7f0", "a6dbadf226a8f02d")
# name, its style (as texpack info must say it), the model KEYS go through
PACKS = (("classic", "classic", "realesr-animevideov3"), ("detailed", "detailed", "pbrify-span-4x"),
         ("old", "classic", None))
FRAMES = 1210
SHOTS = (1040, 1110)
STYLE_OFFSET = 20  # GdlTexPackHeader.flags (include/gdl_texpack.h)
# Pixels (a channel more than 8 apart) the pack must change in the pause
# menu's picture: 2 to 6% on the Mac.
MIN_CHANGED = 0.005


def choices(path, model):
    """The choices file: KEYS through model, every other texture out: over
    each line of the shipped picks and of the styles' (tp_styles in
    texpack_build.c), which the builder reads before this file."""
    out = ["* original"]
    with open(os.path.join(ROOT, "launcher", "hd-textures-choices.txt"), encoding="utf-8") as f:
        lines = f.read().splitlines()
    with open(os.path.join(ROOT, "launcher", "texpack_build.c"), encoding="utf-8") as f:
        styles = f.read()
    styles = styles[styles.index("const TpStyle tp_styles[]"):]
    lines += re.findall(r'"(\S+/) [\w-]+\\n"', styles[:styles.index("};")])
    for line in lines:
        p = line.split()
        if p and not line.startswith("#") and p[0] != "*" and p[0] not in KEYS and p[0] + " original" not in out:
            out.append(p[0] + " original")
    out += ["%s %s" % (k, model) for k in KEYS]
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(out) + "\n")


def launcher(exe, env, *args):
    p = subprocess.run([exe, "--cli", "texpack"] + list(args), env=env, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, text=True, timeout=600)
    return p.returncode, p.stdout


def build_packs(exe, disc, work, upscaler, fails):
    """classic.gtp, detailed.gtp and old.gtp in work."""
    # GDL_CONFIG too: a headless environment (GDL_HEADLESS, as ci.py's
    # runs have) reads no gdl.ini, and the builder's work folder is the
    # settings folder's (lc_hd_work_dir), which would be "/" then.
    env = dict(os.environ, GDL_DISC_DIR=disc, GDL_USER_DIR=os.path.join(work, "user"), GDL_UPSCALER_DIR=upscaler,
               GDL_CONFIG=os.path.join(work, "user", "gdl.ini"), SDL_VIDEODRIVER="offscreen")
    os.makedirs(os.path.join(work, "user"), exist_ok=True)
    if not os.path.isdir(os.path.join(upscaler, "models")):
        rc, out = launcher(exe, env, "fetch")
        if rc:
            fails.append("no upscaler in %s, and texpack fetch failed: %s" % (upscaler, out.strip()[-200:]))
            return
    for name, style, model in PACKS[:2]:
        pack = os.path.join(work, name + ".gtp")
        env["GDL_HD_CHOICES"] = os.path.join(work, "choices-%s.txt" % name)
        choices(env["GDL_HD_CHOICES"], model)
        rc, out = launcher(exe, env, "build", "pc", "--style", style, model, pack)
        with open(os.path.join(work, "build-%s.log" % name), "w") as f:
            f.write(out)
        if rc or not os.path.exists(pack):
            fails.append("the %s pack didn't build: %s" % (name, out.strip()[-200:]))
            return
    with open(os.path.join(work, "detailed.gtp"), "rb") as f:
        data = bytearray(f.read())
    struct.pack_into("<I", data, STYLE_OFFSET, 0)
    with open(os.path.join(work, "old.gtp"), "wb") as f:
        f.write(data)
    for name, style, _ in PACKS:
        rc, out = launcher(exe, env, "info", os.path.join(work, name + ".gtp"))
        m = re.search(r": (\d+) textures, 4x, [\d.]+ MB, (\w+)", out)
        print("%s pack: %s" % (name, out.strip().splitlines()[-1] if out.strip() else ""))
        if rc or not m or int(m.group(1)) != len(KEYS) or m.group(2) != style:
            fails.append("the %s pack: texpack info says %r, not %d textures, %s" % (name, out.strip()[-160:], len(KEYS),
                                                                                      style))


def run(exe, disc, work, name, pack):
    """The level run into work/name with pack (a path, auto or None); its
    log text and failures."""
    d = os.path.join(work, name)
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(os.path.join(d, "user"))
    extra = dict(screentour.RUNS[0][3], GDL_SHOT_WINDOW=",".join(map(str, SHOTS)),
                 GDL_WIDTH=str(screentour.WINDOW[0]), GDL_HEIGHT=str(screentour.WINDOW[1]))
    if pack:
        extra["GDL_HD_TEXTURES"] = pack
    pad = screentour.RUNS[0][1]
    if exe is None:
        rc = gamecheck.run_android(d, pad, FRAMES, dict(extra, GDL_SCREENLOG="screen.txt"),
                                   fetch=["window-%d.ppm" % n for n in SHOTS])
    else:
        if sys.platform == "darwin":
            extra["SDL_VIDEODRIVER"] = "cocoa"  # GL needs a window (screentour.py)
        rc = gamecheck.run_here(exe, disc, d, pad, FRAMES, dict(extra, GDL_SCREENLOG=os.path.join(d, "screen.txt")))
    try:
        with open(os.path.join(d, "gdl.log"), encoding="utf-8", errors="replace") as f:
            log = f.read()
    except OSError:
        log = ""
    if rc is None:
        return log, ["%s: hung" % name]
    if rc != 0:
        return log, ["%s: exit %s, not the frame limit (%s)" % (name, rc, os.path.join(d, "gdl.log"))]
    return log, []


def tap_desc(desc):
    """Taps the view whose content description is desc (an icon button)."""
    import android
    import android_update_perm as ui
    ui.sh("uiautomator", "dump", "/data/local/tmp/gdl-ui.xml")
    xml = subprocess.run([android.adb_path(), "exec-out", "cat", "/data/local/tmp/gdl-ui.xml"],
                         capture_output=True).stdout.decode("utf-8", "replace")
    for node in re.findall(r"<node [^>]*>", xml):
        if 'content-desc="%s"' % desc in node:
            m = re.search(r'bounds="\[(\d+),(\d+)\]\[(\d+),(\d+)\]"', node)
            if m:
                x0, y0, x1, y1 = map(int, m.groups())
                ui.sh("input", "tap", str((x0 + x1) // 2), str((y0 + y1) // 2))
                return True
    return False


def android_import(pack, fails):
    """The pack onto the device as a player brings it: copied to Download/,
    the app's "Import HD textures" shortcut (DiscActivity, IMPORT_HD) opens
    Android's file picker, the file tapped there, and HdPack copies it next
    to gdl.ini in the app's files folder. True when logcat says it did."""
    import android
    import android_update_perm as ui
    name = "hd-textures.gtp"
    size = os.path.getsize(pack)
    android.adb("shell", "am", "force-stop", android.PACKAGE, check=False)
    ui.run_as("rm -f files/%s" % name)
    android.adb("push", pack, "/sdcard/Download/" + name, capture=False)
    android.adb("logcat", "-c", check=False)
    ui.sh("am", "start", "-a", "org.legacyunbound.game.IMPORT_HD", "-n",
          android.PACKAGE + "/org.legacyunbound.game.DiscActivity")
    t, scr = ui.wait_text([name, "Recent", "Downloads"], 30)
    if t != name:
        # The picker opens on Recent, where a file just copied isn't yet
        # (the media index): its roots drawer, then Downloads.
        tap_desc("Show roots")
        t, scr = ui.wait_text(["Downloads"], 15)
        ui.tap(scr, "Downloads")
        t, scr = ui.wait_text([name], 20)
    if t != name or not ui.tap(scr, name):
        fails.append("Android's file picker never showed %s (Download/); on screen (%s): %s" % (
            name, ui.front(), ", ".join(v[0] for v in scr if v[0])[:300]))
        return False
    t0 = time.time()
    while time.time() - t0 < 120:
        log = android.adb("logcat", "-d", "-s", "LegacyUnbound:I", check=False).stdout or ""
        m = re.search(r"hd pack: (.*)", log)
        if m:
            ok = ("4x, %d bytes" % size) in m.group(1)
            print("android: Import HD textures: %s" % m.group(1).strip())
            if not ok:
                fails.append("Import HD textures: %s" % m.group(1).strip())
            ui.tap(ui.screen(), "OK")
            android.adb("shell", "am", "force-stop", android.PACKAGE, check=False)
            return ok
        time.sleep(1)
    fails.append("Import HD textures: no copy after 120 s")
    return False


def changed(a, b):
    """The fraction of pixels a channel more than 8 apart (same size)."""
    if a[:2] != b[:2]:
        return None
    x, y, n = a[2], b[2], 0
    for i in range(0, len(x), 3):
        if abs(x[i] - y[i]) > 8 or abs(x[i + 1] - y[i + 1]) > 8 or abs(x[i + 2] - y[i + 2]) > 8:
            n += 1
    return n / float(a[0] * a[1])


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--exe")
    ap.add_argument("--launcher")
    ap.add_argument("--disc")
    ap.add_argument("--android", action="store_true", help="on the attached device or emulator (android.py)")
    ap.add_argument("--packs", help="--android: the folder holding another machine's packs (its --work)")
    ap.add_argument("--upscaler", help="the upscaler folder (fetched there if empty)")
    ap.add_argument("--work", default=os.path.join(ROOT, "build", "hdpack"))
    ap.add_argument("--against", help="another platform's --work, whose pictures these must match")
    a = ap.parse_args()
    work = os.path.abspath(a.work)
    fails = []
    if a.android:
        if not a.packs:
            ap.error("--android needs --packs")
        exe, packs = None, os.path.abspath(a.packs)
    else:
        if not (a.exe and a.launcher and a.disc):
            ap.error("--exe, --launcher and --disc, or --android")
        exe = os.path.abspath(a.exe)
        shutil.rmtree(work, ignore_errors=True)
        os.makedirs(work)
        build_packs(os.path.abspath(a.launcher), a.disc, work, os.path.abspath(a.upscaler or os.path.join(
            work, "upscaler")), fails)
        packs = work
    if not fails:
        base_log, f = run(exe, a.disc, work, "none", None)
        fails += f
        for name, style, _ in PACKS:
            pack = os.path.join(packs, name + ".gtp")
            if exe is None:
                # Imported through the picker, then found as a player's is.
                import android
                if not android_import(pack, fails):
                    continue
                # Headless runs read no gdl.ini, so "next to gdl.ini"
                # (auto) means nothing there: the imported copy by its path.
                log, f = run(None, a.disc, work, name, "/data/user/0/%s/files/hd-textures.gtp" % android.PACKAGE)
            else:
                log, f = run(exe, a.disc, work, name, pack)
            fails += f
            if f:
                continue
            m = re.search(r"gdl: hd textures: (\S+) \((\d+) textures, 4x\)", log)
            used = [int(x) for x in re.findall(r"gdl: hd textures: (\d+) from the pack", log)]
            print("%s: %s, %d of %d drawn from the pack" % (name, m.group(0) if m else "no pack loaded",
                                                           max(used or [0]), len(KEYS)))
            if not m or int(m.group(2)) != len(KEYS):
                fails.append("%s: the game didn't load the pack (%s)" % (name, os.path.join(work, name, "gdl.log")))
            elif max(used or [0]) < len(KEYS):
                fails.append("%s: only %d of the pack's %d textures drawn from it" % (name, max(used or [0]),
                                                                                    len(KEYS)))
            diff = screentour.first_difference(os.path.join(work, "none", "screen.txt"),
                                               os.path.join(work, name, "screen.txt"))
            if diff:
                fails.append("%s: the screens' words changed with the pack: %s" % (name, diff))
            for n in SHOTS:
                mine = pics.load_ppm(os.path.join(work, name, "window-%d.ppm" % n))
                base = pics.load_ppm(os.path.join(work, "none", "window-%d.ppm" % n))
                if not mine or not base:
                    fails.append("%s: no picture of frame %d" % (name, n))
                    continue
                c = changed(mine, base)
                print("%s: frame %d, %.2f%% of the pixels changed by the pack" % (name, n, (c or 0) * 100))
                if n == SHOTS[0] and (c is None or c < MIN_CHANGED):
                    fails.append("%s: the pack's textures don't show at frame %d (%.2f%% of the pixels changed, "
                                 "at least %.1f%% expected)" % (name, n, (c or 0) * 100, MIN_CHANGED * 100))
                if a.against:
                    screentour.picture_check(work, a.against, name, "%s pack" % name, n, fails)
    for f in fails:
        print("FAIL " + f)
    if not fails:
        print("PASS")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
