package org.legacyunbound.game;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.AlertDialog;
import android.app.ProgressDialog;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.provider.OpenableColumns;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.Arrays;

/**
 * Brings an HD texture pack onto the device (docs/hd-textures.md): the
 * player picks the hd-textures.gtp the PC or Mac launcher built, with
 * Android's own picker, and it is copied next to gdl.ini in the app's
 * internal files folder, where the game looks (gl_d3d.c). Options >
 * Graphics > HD Textures asks for it (GameActivity), and so does the
 * icon's "Import HD textures" shortcut (DiscActivity).
 *
 * The copy goes to hd-textures.gtp.part first and replaces the old pack
 * only when it is whole, after its header has been checked, so a copy cut
 * short or a wrong file leaves the old pack as it was.
 */
final class HdPack {
    private static final String TAG = "LegacyUnbound";
    static final String FILE = "hd-textures.gtp";
    /* gdl_texpack.h's GdlTexPackHeader. */
    private static final byte[] MAGIC = "GDLHDTX1".getBytes();
    private static final int HEADER = 32, ENTRY = 32;
    /* Room left over after the copy, for saves and the log. */
    private static final long SPARE = 64L << 20;

    interface Done {
        /** scale is the imported pack's (2 or 4), or 0 when nothing was. */
        void done(int scale);
    }

    private HdPack() {
    }

    static File target(Activity a) {
        return new File(a.getFilesDir(), FILE);
    }

    static void pick(Activity a, int request) {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("*/*");
        a.startActivityForResult(i, request);
    }

    /* The header's scale, or why the bytes aren't a pack of size bytes
     * (size < 0: not known). */
    private static Object check(byte[] h, long size) {
        if (!Arrays.equals(Arrays.copyOf(h, MAGIC.length), MAGIC))
            return "it isn't an HD texture pack (hd-textures.gtp from the launcher)";
        ByteBuffer b = ByteBuffer.wrap(h).order(ByteOrder.LITTLE_ENDIAN);
        int version = b.getInt(8), count = b.getInt(12), scale = b.getInt(16);
        long index = b.getLong(24);
        if (version != 1)
            return "it is a pack of another version: build it again with this release's launcher";
        if (count <= 0 || (scale != 2 && scale != 4))
            return "the pack is damaged: copy it to this device again";
        if (index < HEADER || (size >= 0 && index > size - (long) count * ENTRY))
            return "the pack is cut short: copy it to this device again";
        return scale;
    }

    private static long sizeOf(Activity a, Uri uri) {
        try (Cursor c = a.getContentResolver().query(uri, new String[] {OpenableColumns.SIZE}, null, null, null)) {
            if (c != null && c.moveToFirst() && !c.isNull(0))
                return c.getLong(0);
        } catch (Exception e) {
            Log.w(TAG, "hd pack size: " + e);
        }
        return -1;
    }

    /** Copies the pack at uri into place, with a progress box, then says
     * how it went and calls done on the UI thread. */
    static void importFrom(Activity a, Uri uri, Done done) {
        ProgressDialog progress = new ProgressDialog(a);
        progress.setTitle("Copying the HD texture pack");
        progress.setMessage("This can take a few minutes.");
        progress.setCancelable(false);
        progress.show();
        new Thread(() -> {
            File dest = target(a), part = new File(a.getFilesDir(), FILE + ".part");
            String error = null;
            int scale = 0;
            long size = sizeOf(a, uri), copied = 0;
            part.delete();
            try (InputStream in = a.getContentResolver().openInputStream(uri)) {
                if (in == null)
                    throw new IOException("it can't be opened");
                byte[] buf = new byte[1 << 20];
                int got = 0, n;
                while (got < HEADER && (n = in.read(buf, got, HEADER - got)) > 0)
                    got += n;
                Object ok = got == HEADER ? check(buf, size) : "it isn't an HD texture pack";
                if (ok instanceof String)
                    error = (String) ok;
                else if (size >= 0 && dest.getParentFile().getUsableSpace() < size + SPARE)
                    // An old pack's place isn't free until the new one is whole.
                    error = "there isn't room for it. Free " + ((size + SPARE) >> 20)
                        + " MB on this device, then import it again";
                else {
                    byte[] head = Arrays.copyOf(buf, HEADER);
                    scale = (Integer) ok;
                    try (FileOutputStream out = new FileOutputStream(part)) {
                        out.write(buf, 0, HEADER);
                        copied = HEADER;
                        long shown = 0;
                        while ((n = in.read(buf)) > 0) {
                            out.write(buf, 0, n);
                            copied += n;
                            if (copied - shown >= (16L << 20)) {
                                shown = copied;
                                final String mb = (copied >> 20) + (size > 0 ? " of " + (size >> 20) : "") + " MB copied";
                                a.runOnUiThread(() -> progress.setMessage(mb));
                            }
                        }
                        out.getFD().sync();
                    }
                    // Some providers don't tell the size beforehand: the
                    // header says whether all of the pack came.
                    Object whole = check(head, copied);
                    if (size >= 0 && copied != size)
                        error = "the copy stopped short. Import it again";
                    else if (whole instanceof String)
                        error = (String) whole;
                    else if (!part.renameTo(dest))
                        error = "the copy couldn't be put in place. Import it again";
                }
            } catch (Exception e) {
                Log.i(TAG, "hd pack copy: " + e);
                error = part.getParentFile().getUsableSpace() < SPARE
                    ? "there isn't room for it. Free some space on this device, then import it again"
                    : "the copy stopped. Import it again";
            }
            if (error != null) {
                part.delete();
                scale = 0;
            }
            Log.i(TAG, "hd pack: " + (error != null ? error : scale + "x, " + copied + " bytes, " + dest));
            final String why = error;
            final int s = scale;
            a.runOnUiThread(() -> {
                progress.dismiss();
                if (why != null)
                    say(a, "That file can't be used: " + why + ".", () -> done.done(0));
                else if (s == 4 && lowMemory(a))
                    say(a, "The 4x pack is in place. This device has little memory for it: if the game stutters "
                           + "or closes, use the 2x pack instead.",
                        () -> done.done(s));
                else
                    done.done(s);
            });
        }).start();
    }

    /* Android's GPUs mostly have no BC7, so the pack's textures are
     * decoded to 4 bytes a pixel there (gl_d3d.c): 4x is a lot under 8 GB. */
    private static boolean lowMemory(Activity a) {
        ActivityManager am = (ActivityManager) a.getSystemService(Activity.ACTIVITY_SERVICE);
        ActivityManager.MemoryInfo m = new ActivityManager.MemoryInfo();
        if (am == null)
            return false;
        am.getMemoryInfo(m);
        return m.totalMem < (7L << 30);
    }

    /** What a pack imported as the game runs needs: the page's Restart now
     * line (gfx_restart.c), which shows once the pack is there. */
    static String inPlace(int scale) {
        return "The " + scale + "x HD texture pack is in place. To use it, choose Options > Graphics > Restart now "
               + "on the title screen.";
    }

    static void say(Activity a, String msg, Runnable then) {
        Boxes.show(new AlertDialog.Builder(a)
            .setTitle("HD textures")
            .setMessage(msg)
            .setPositiveButton("OK", (d, w) -> then.run()), then);
    }
}
