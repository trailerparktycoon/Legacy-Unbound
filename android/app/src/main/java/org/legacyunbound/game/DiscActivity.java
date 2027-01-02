package org.legacyunbound.game;

import android.app.Activity;
import android.app.AlertDialog;
import android.app.ProgressDialog;
import android.content.ContentResolver;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.Locale;

/**
 * Finds the player's game files before the game starts (docs/android.md).
 *
 * The game looks in the app's external files folder (disc/, or a disc image of
 * any name, as adb pushes them). Without either, the player picks one with Android's own
 * picker, which a pad can drive:
 *
 * - A disc image (.iso) is read in place: the app keeps Android's
 *   permission to it and opens it at each start; the game reads it through
 *   the descriptor (GDL_DISC_IMAGE=fd:N, xiso.c).
 * - A folder of the disc's files is copied once into disc/, since files a
 *   picker hands over have no paths the game can open.
 *
 * The start screen's "Game files" (net_screen.c, which starts the app again
 * with GDL_PICK_DISC) and a long press on the app's icon, "Change game
 * files" (shortcuts.xml), ask again; the icon also has "Import HD textures", which asks for an HD texture
 * pack (HdPack) before the game starts. A picked image wins over a copied folder after that,
 * and a newly copied folder replaces the old one and forgets the image. Only the game's own
 * files replace anything (DiscCheck): after a wrong pick the ones before are all still there.
 */
public class DiscActivity extends Activity {
    private static final String TAG = "LegacyUnbound";
    private static final String PREFS = "disc";
    private static final String KEY_IMAGE = "image_uri";
    private static final int PICK_IMAGE = 1, PICK_FOLDER = 2, PICK_HD_PACK = 3;

    /** The picked image, open for the next game: never one a game reads,
     * so it may be closed here (takeImage). */
    private static ParcelFileDescriptor image;

    /** The picker was opened to change files that work: it offers them. */
    private boolean keep;
    /** The game refused the picked image, and there are copied files behind
     * it: the picker offers those. */
    private boolean copied;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        // The app ended between putInPlace's two renames: the old files back.
        if (!discDir().exists() && oldDir().isDirectory())
            oldDir().renameTo(discDir());
        // The icon's "Change game files" shortcut: the picker again. The
        // files found before stay until other ones are picked.
        if (getIntent() != null && "org.legacyunbound.game.CHANGE_DISC".equals(getIntent().getAction())) {
            keep = haveFiles();
            ask(keep ? null : imageGone());
            return;
        }
        // The game's start screen asks for the picker.
        String pick = takePickRequest();
        if (pick != null) {
            // "bad": what it was given isn't the US Xbox release. "none": it
            // found nothing to play from, so a file of any other name in
            // the folder isn't it. "lost": the game stopped, one of its
            // files couldn't be read. It always asks: starting the game
            // again by itself could go round for ever.
            boolean bad = "bad".equals(pick);
            keep = !bad && ("none".equals(pick) ? openSavedImage(this) : haveFiles());
            copied = bad && openSavedImage(this) && haveFolder();
            ask(bad ? "Those game files can't be used: they aren't the US Xbox release, or they were changed."
                    : !keep ? imageGone()
                    : "lost".equals(pick) ? "The game stopped: one of its files couldn't be read. Is the card "
                                          + "with your game files still in? If it is, copy them again."
                    : null);
            return;
        }
        // Started again after a netplay session (StartAgain): the disc only.
        if (getIntent() != null && getIntent().getBooleanExtra("again", false)) {
            play();
            return;
        }
        if (getIntent() != null && "org.legacyunbound.game.IMPORT_HD".equals(getIntent().getAction())) {
            HdPack.pick(this, PICK_HD_PACK);
            return;
        }
        // A newer release first (release builds, once a day), then the disc.
        UpdateCheck.run(this, this::play);
    }

    /** The game, or the picker when there is nothing to play from. */
    private void play() {
        if (haveFiles())
            startGame();
        else
            ask(imageGone());
    }

    /** A game is running (it has its files, whatever happens to the choice),
     * or there are files for one. */
    private boolean haveFiles() {
        return GameActivity.started || openSavedImage(this) || haveFolder();
    }

    /** Why the picker is up although an image was picked, or null. */
    private String imageGone() {
        return getSharedPreferences(PREFS, MODE_PRIVATE).contains(KEY_IMAGE)
            ? "Your disc image can't be opened. Was it moved, or is its card out?" : null;
    }

    private File discDir() {
        return new File(getExternalFilesDir(null), "disc");
    }

    private File oldDir() {
        return new File(getExternalFilesDir(null), "disc.old");
    }

    /** dir's default.xbe, its name in any case as the game takes it, or null. */
    private static File xbeIn(File dir) {
        String[] names = dir.list();
        if (names != null)
            for (String n : names)
                if (n.equalsIgnoreCase(DiscCheck.XBE) && new File(dir, n).isFile())
                    return new File(dir, n);
        return null;
    }

    /** The start screen's GDL_PICK_DISC, or null. Taken out of the settings
     * the next run gets, with the disc the last one had. */
    private String takePickRequest() {
        String[] envv = getIntent() != null ? getIntent().getStringArrayExtra("envv") : null;
        if (envv == null)
            return null;
        String pick = null;
        ArrayList<String> rest = new ArrayList<>();
        for (String pair : envv) {
            if (pair.startsWith("GDL_PICK_DISC="))
                pick = pair.substring("GDL_PICK_DISC=".length());
            else if (!pair.startsWith("GDL_DISC_"))
                rest.add(pair);
        }
        if (pick != null)
            getIntent().putExtra("envv", rest.toArray(new String[0]));
        return pick;
    }

    /** Files the game finds by itself: disc/, or an image of any name (the
     * game checks which game it is, disc_pick.c). */
    private boolean haveFolder() {
        File ext = getExternalFilesDir(null);
        if (ext == null)
            return false;
        if (xbeIn(discDir()) != null)
            return true;
        String[] names = ext.list();
        if (names != null)
            for (String n : names) {
                String low = n.toLowerCase(Locale.ROOT);
                if (!n.startsWith(".") && (low.endsWith(".iso") || low.endsWith(".xiso")) && new File(ext, n).isFile())
                    return true;
            }
        return false;
    }

    /** The picked image, or null, for GameActivity, which gives it to the
     * game; it isn't this class's any more. Opened here when nobody has:
     * Android starts GameActivity by itself from Recents, after it ended the
     * app in the background or the player quit. */
    static ParcelFileDescriptor takeImage(Context c) {
        if (image == null)
            openSavedImage(c);
        ParcelFileDescriptor taken = image;
        image = null;
        return taken;
    }

    private void forgetImage() {
        getSharedPreferences(PREFS, MODE_PRIVATE).edit().remove(KEY_IMAGE).apply();
        if (image != null) {
            try {
                image.close();
            } catch (IOException ignored) {
            }
            image = null;
        }
    }

    /** Opens the saved choice. One that can't be opened stays the choice:
     * its SD card may be out just now. */
    private static boolean openSavedImage(Context c) {
        String s = c.getSharedPreferences(PREFS, MODE_PRIVATE).getString(KEY_IMAGE, null);
        if (s == null)
            return false;
        String why = openImage(c, Uri.parse(s), false);
        if (why != null)
            Log.w(TAG, "the picked disc image: " + why);
        return why == null;
    }

    /** Opens uri as the disc image; null when it is one, else why not, with
     * the one before still there. picked: a new choice, which has to be the
     * game's disc; the game checks the saved one at each start itself. */
    private static String openImage(Context c, Uri uri, boolean picked) {
        ParcelFileDescriptor pfd;
        try {
            pfd = c.getContentResolver().openFileDescriptor(uri, "r");
        } catch (Exception e) {
            return "it can't be opened (" + e.getMessage() + ")";
        }
        if (pfd == null)
            return "it can't be opened";
        try {
            // A file on the device, not a stream from a cloud folder: the
            // game reads it at random places.
            Os.lseek(pfd.getFileDescriptor(), 0, android.system.OsConstants.SEEK_END);
            DiscCheck.Image img = (buf, off, n, pos) -> {
                try {
                    return Os.pread(pfd.getFileDescriptor(), buf, off, n, pos);
                } catch (ErrnoException e) {
                    throw new IOException(e);
                }
            };
            String why = picked ? DiscCheck.image(img, c.getString(R.string.default_xbe_sha1))
                                : DiscCheck.isXbox(img) ? null : DiscCheck.NOT_XBOX;
            if (why != null) {
                pfd.close();
                return why;
            }
        } catch (Exception e) {
            try {
                pfd.close();
            } catch (IOException ignored) {
            }
            return "it can't be read from here (pick a file stored on this device)";
        }
        if (image != null) {
            try {
                image.close();
            } catch (IOException ignored) {
            }
        }
        image = pfd;
        return null;
    }

    private void ask(String problem) {
        String msg = "Legacy Unbound plays the Xbox game from your own copy. Pick it once:\n\n"
                     + "- a disc image (.iso), whatever it's called, used where it is, or\n"
                     + "- a folder of the files from your disc, copied into the game's folder.";
        if (problem != null)
            msg = problem + "\n\n" + msg;
        Runnable leave = () -> {
            if (copied)
                forgetImage();
            if ((keep || copied) && haveFiles())
                startGame();
            else
                finish();
        };
        Boxes.show(new AlertDialog.Builder(this)
            .setTitle("Your game files")
            .setMessage(msg)
            .setPositiveButton("Disc image", (d, w) -> {
                Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                i.addCategory(Intent.CATEGORY_OPENABLE);
                i.setType("*/*");
                startActivityForResult(i, PICK_IMAGE);
            })
            .setNeutralButton("Folder", (d, w) -> startActivityForResult(
                new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), PICK_FOLDER))
            .setNegativeButton(copied ? "Use copied files" : keep ? "Keep current" : "Quit", (d, w) -> leave.run()),
                   leave);
    }

    /** New files are in place: the game, or, with one running on the old
     * ones, first how to get there. */
    private void picked() {
        if (!GameActivity.started) {
            startGame();
            return;
        }
        Boxes.show(new AlertDialog.Builder(this)
            .setTitle("Your game files")
            .setMessage("The game that's running keeps its files. To play from the new ones, close the app in "
                        + "Recents and start it again.")
            .setPositiveButton("OK", (d, w) -> startGame()), this::startGame);
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        Uri uri = data != null ? data.getData() : null;
        if (request == PICK_HD_PACK) {
            // Then the game as at any start, with the pack or without.
            if (result != RESULT_OK || uri == null)
                play();
            else
                HdPack.importFrom(this, uri, scale -> {
                    // A game already running keeps the textures it has.
                    if (scale > 0 && GameActivity.started)
                        HdPack.say(this, HdPack.inPlace(scale), this::play);
                    else
                        play();
                });
            return;
        }
        if (result != RESULT_OK || uri == null) {
            ask(null);
            return;
        }
        if (request == PICK_IMAGE) {
            String why = openImage(this, uri, true);
            if (why != null) {
                ask("That file can't be used: " + why + ".");
                return;
            }
            try {
                getContentResolver().takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION);
                getSharedPreferences(PREFS, MODE_PRIVATE).edit().putString(KEY_IMAGE, uri.toString()).apply();
            } catch (SecurityException e) {
                Log.w(TAG, "no lasting permission for the image; it is asked for again next time: " + e);
            }
            picked();
        } else if (request == PICK_FOLDER) {
            copyFolder(uri);
        }
    }

    /* The picked folder's tree into disc/ (through disc.part, so a copy cut
     * short, or of something else, is never taken for the disc). */
    private void copyFolder(Uri tree) {
        ProgressDialog progress = new ProgressDialog(this);
        progress.setTitle("Copying your game files");
        progress.setMessage("This takes a minute or two.");
        progress.setCancelable(false);
        progress.show();
        new Thread(() -> {
            File part = new File(getExternalFilesDir(null), "disc.part");
            String error = null;
            try {
                deleteTree(part);
                String root = DocumentsContract.getTreeDocumentId(tree);
                long[] bytes = {0};
                copyTree(tree, root, part, bytes, progress);
                File xbe = xbeIn(part);
                if (xbe == null)
                    error = "that folder has no default.xbe: pick the folder that holds the disc's files";
                else if (!isGame(xbe))
                    error = DiscCheck.NOT_GAME;
                else if (!putInPlace(part))
                    error = "the copy couldn't be put in place";
                else
                    runOnUiThread(this::forgetImage);
            } catch (Exception e) {
                error = "the copy stopped (" + e.getMessage() + ")";
            }
            if (error != null)
                deleteTree(part);
            final String why = error;
            runOnUiThread(() -> {
                progress.dismiss();
                if (why != null)
                    ask("That folder can't be used: " + why + ".");
                else
                    picked();
            });
        }).start();
    }

    private boolean isGame(File xbe) throws IOException {
        try (InputStream in = new FileInputStream(xbe)) {
            return DiscCheck.xbe(in, getString(R.string.default_xbe_sha1));
        }
    }

    /* part becomes disc/. The old files, maybe the player's only ones, are
     * set aside for it and go last. */
    private boolean putInPlace(File part) {
        File disc = discDir(), old = oldDir();
        deleteTree(old);
        boolean had = disc.exists();
        if (had && !disc.renameTo(old))
            return false;
        if (!part.renameTo(disc)) {
            if (had)
                old.renameTo(disc);
            return false;
        }
        deleteTree(old);
        return true;
    }

    private void copyTree(Uri tree, String docId, File to, long[] bytes, ProgressDialog progress)
        throws IOException {
        ContentResolver cr = getContentResolver();
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, docId);
        if (!to.isDirectory() && !to.mkdirs())
            throw new IOException("can't make " + to.getName());
        try (Cursor c = cr.query(children,
                                 new String[] {DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                                               DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                                               DocumentsContract.Document.COLUMN_MIME_TYPE},
                                 null, null, null)) {
            if (c == null)
                throw new IOException("the folder can't be listed");
            while (c.moveToNext()) {
                String id = c.getString(0), name = c.getString(1), mime = c.getString(2);
                if (name == null || name.contains("/") || name.equals(".") || name.equals(".."))
                    continue;
                File dest = new File(to, name);
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(mime)) {
                    copyTree(tree, id, dest, bytes, progress);
                    continue;
                }
                Uri doc = DocumentsContract.buildDocumentUriUsingTree(tree, id);
                try (InputStream in = cr.openInputStream(doc); OutputStream out = new FileOutputStream(dest)) {
                    if (in == null)
                        throw new IOException("can't read " + name);
                    byte[] buf = new byte[1 << 20];
                    int n;
                    while ((n = in.read(buf)) > 0) {
                        out.write(buf, 0, n);
                        bytes[0] += n;
                    }
                }
                final String mb = (bytes[0] >> 20) + " MB copied";
                runOnUiThread(() -> progress.setMessage(mb));
            }
        }
    }

    private static void deleteTree(File f) {
        File[] kids = f.listFiles();
        if (kids != null)
            for (File k : kids)
                deleteTree(k);
        f.delete();
    }

    private void startGame() {
        Intent i = new Intent(this, GameActivity.class);
        if (getIntent() != null && getIntent().getExtras() != null)
            i.putExtras(getIntent().getExtras());
        // After a netplay session: a new game, not the old one's task.
        if (getIntent() != null && getIntent().getBooleanExtra("again", false))
            i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        startActivity(i);
        finish();
    }
}
