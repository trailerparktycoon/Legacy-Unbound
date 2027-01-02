package org.legacyunbound.game;

import android.app.Activity;
import android.app.AlertDialog;
import android.app.Application;
import android.app.ProgressDialog;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageInfo;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.provider.Settings;
import android.util.Log;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.FileReader;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.security.MessageDigest;

/**
 * The Android app's updater (docs/updater.md, docs/android.md): the same
 * release feed as the other builds, the release-signed APK from it, its
 * SHA-256 against the release's SHA256SUMS, then Android's own installer;
 * the player taps Install. Android refuses an APK that isn't signed with
 * the installed app's key, so only the project's releases install over it.
 *
 * Release builds only (a version of dotted integers), at most once a day,
 * and never with [update] check = 0 in gdl.ini; [update] url there
 * replaces the feed, as GDL_UPDATE_URL does on the PC.
 */
final class UpdateCheck {
    private static final String TAG = "LegacyUnbound";
    /** tools/release.py's ANDROID_APK. */
    static final String ASSET = "legacy-unbound-android-arm64.apk";
    private static final String PREFS = "update";
    private static final long DAY_MS = 24L * 3600 * 1000;

    interface Done {
        void run();
    }

    private UpdateCheck() {
    }

    /** Checks (or not) and then calls done on the UI thread, unless an
     * update was installed instead. */
    static void run(Activity a, Done done) {
        String[] ini = iniUpdate(a);
        // A debug build may say which release it stands for, for testing
        // the updater (tools/scripts/android_update_perm.py).
        boolean debug = (a.getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE) != 0;
        String current = debug && ini[2] != null ? ini[2] : version(a);
        SharedPreferences p = a.getSharedPreferences(PREFS, Activity.MODE_PRIVATE);
        long now = System.currentTimeMillis();
        if (current == null || !current.matches("\\d+(\\.\\d+){0,3}") || "0".equals(ini[0]) ||
            now - p.getLong("last", 0) < DAY_MS) {
            done.run();
            return;
        }
        p.edit().putLong("last", now).apply();
        String feed = ini[1] != null && !ini[1].isEmpty() ? ini[1] : a.getString(R.string.update_feed);
        new Thread(() -> {
            Release r = null;
            try {
                r = fetch(feed);
            } catch (Exception e) {
                Log.i(TAG, "update check: " + e);
            }
            final Release rel = r;
            a.runOnUiThread(() -> {
                // Left with Back while it looked: no game, and no box on a
                // page that is gone (Android ends the app for that).
                if (a.isFinishing() || a.isDestroyed())
                    return;
                if (rel == null || rel.apk == null || newer(rel.version, current) <= 0)
                    done.run();
                else
                    offer(a, rel, current, done);
            });
        }).start();
    }

    static final class Release {
        String version, apk, sums, page;
    }

    private static String version(Activity a) {
        try {
            PackageInfo pi = a.getPackageManager().getPackageInfo(a.getPackageName(), 0);
            return pi.versionName;
        } catch (Exception e) {
            return null;
        }
    }

    /** gdl.ini's [update] check, url and version (null where it doesn't
     * say). */
    private static String[] iniUpdate(Activity a) {
        String[] out = {null, null, null};
        File ini = new File(a.getFilesDir(), "gdl.ini");
        String section = "";
        try (BufferedReader r = new BufferedReader(new FileReader(ini))) {
            String line;
            while ((line = r.readLine()) != null) {
                line = line.trim();
                if (line.startsWith("[") && line.endsWith("]")) {
                    section = line.substring(1, line.length() - 1).trim();
                    continue;
                }
                int eq = line.indexOf('=');
                if (!section.equals("update") || eq < 0 || line.startsWith("#") || line.startsWith(";"))
                    continue;
                String k = line.substring(0, eq).trim(), v = line.substring(eq + 1).trim();
                if (k.equals("check"))
                    out[0] = v;
                else if (k.equals("url"))
                    out[1] = v;
                else if (k.equals("version"))
                    out[2] = v;
            }
        } catch (IOException ignored) {
        }
        return out;
    }

    private static HttpURLConnection open(String url) throws IOException {
        HttpURLConnection c = (HttpURLConnection) new URL(url).openConnection();
        c.setConnectTimeout(4000);
        c.setReadTimeout(15000);
        c.setRequestProperty("Accept", "application/vnd.github+json");
        c.setRequestProperty("User-Agent", "LegacyUnbound-Android");
        c.setInstanceFollowRedirects(true);
        return c;
    }

    private static String readText(String url) throws IOException {
        HttpURLConnection c = open(url);
        try (InputStream in = c.getInputStream()) {
            StringBuilder sb = new StringBuilder();
            BufferedReader r = new BufferedReader(new InputStreamReader(in, "UTF-8"));
            char[] buf = new char[8192];
            int n;
            while ((n = r.read(buf)) > 0 && sb.length() < (4 << 20))
                sb.append(buf, 0, n);
            return sb.toString();
        } finally {
            c.disconnect();
        }
    }

    static Release fetch(String feed) throws Exception {
        JSONObject j = new JSONObject(readText(feed));
        Release r = new Release();
        r.version = j.getString("tag_name").replaceFirst("^[vV]", "");
        r.page = j.optString("html_url", null);
        JSONArray assets = j.optJSONArray("assets");
        for (int i = 0; assets != null && i < assets.length(); i++) {
            JSONObject a = assets.getJSONObject(i);
            String name = a.optString("name"), url = a.optString("browser_download_url");
            if (name.equals(ASSET))
                r.apk = url;
            else if (name.equals("SHA256SUMS"))
                r.sums = url;
        }
        return r;
    }

    /** >0 when a is newer than b, both dotted integers. */
    static int newer(String a, String b) {
        String[] x = a.split("\\."), y = b.split("\\.");
        for (int i = 0; i < Math.max(x.length, y.length); i++) {
            int p = 0, q = 0;
            try {
                p = i < x.length ? Integer.parseInt(x[i]) : 0;
                q = i < y.length ? Integer.parseInt(y[i]) : 0;
            } catch (NumberFormatException e) {
                return 0;
            }
            if (p != q)
                return p > q ? 1 : -1;
        }
        return 0;
    }

    private static void offer(Activity a, Release r, String current, Done done) {
        Boxes.show(new AlertDialog.Builder(a)
            .setTitle("Update available")
            .setMessage("Legacy Unbound " + r.version + " is out (this is " + current + "). Update now? "
                        + "Android asks you to confirm the install.")
            .setPositiveButton("Update", (d, w) -> download(a, r, done))
            .setNegativeButton("Later", (d, w) -> done.run()), done::run);
    }

    /** The next start checks again, or only a day from now. */
    private static void checkAtNextStart(Activity a, boolean yes) {
        a.getSharedPreferences(PREFS, Activity.MODE_PRIVATE).edit()
            .putLong("last", yes ? 0 : System.currentTimeMillis()).apply();
    }

    private static void download(Activity a, Release r, Done done) {
        // The next start offers it again until it is installed or the player
        // says Later: the download may fail, or the app be closed. A whole
        // download is kept for it.
        checkAtNextStart(a, true);
        ProgressDialog progress = new ProgressDialog(a);
        progress.setTitle("Downloading " + r.version);
        progress.setMessage("Starting");
        progress.setCancelable(false);
        progress.show();
        new Thread(() -> {
            File dir = new File(a.getCacheDir(), "update"), apk = new File(dir, ASSET);
            String error = null;
            try {
                dir.mkdirs();
                String want = expectedSha(r);
                // Downloaded before (the app was closed while the player
                // turned on installs from this app): no second download.
                if (apk.isFile() && hex(sha256(apk)).equalsIgnoreCase(want)) {
                    a.runOnUiThread(() -> progress.setMessage("Downloaded before"));
                } else {
                    MessageDigest md = MessageDigest.getInstance("SHA-256");
                    HttpURLConnection c = open(r.apk);
                    c.setRequestProperty("Accept", "application/octet-stream");
                    c.setReadTimeout(60000); // a slow link may stall a while
                    long total = c.getContentLengthLong(), got = 0;
                    try (InputStream in = c.getInputStream(); OutputStream out = new FileOutputStream(apk)) {
                        byte[] buf = new byte[1 << 16];
                        int n;
                        while ((n = in.read(buf)) > 0) {
                            out.write(buf, 0, n);
                            md.update(buf, 0, n);
                            got += n;
                            final String msg = (got >> 20) + (total > 0 ? " of " + (total >> 20) : "") + " MB";
                            a.runOnUiThread(() -> progress.setMessage(msg));
                        }
                    } finally {
                        c.disconnect();
                    }
                    if (total >= 0 && got != total)
                        error = "the download broke off: check the internet connection";
                    else if (!hex(md.digest()).equalsIgnoreCase(want))
                        error = "the download is damaged (it doesn't match SHA256SUMS)";
                }
            } catch (NotComplete e) {
                error = "the release isn't complete yet (" + e.getMessage() + ")";
            } catch (Exception e) {
                Log.i(TAG, "update download: " + e);
                error = a.getCacheDir().getUsableSpace() < (64L << 20)
                    ? "this device is full: free some space"
                    : "the download broke off: check the internet connection";
            }
            if (error != null)
                apk.delete();
            final String why = error;
            a.runOnUiThread(() -> {
                progress.dismiss();
                if (why != null) {
                    Boxes.show(new AlertDialog.Builder(a).setTitle("The update didn't finish")
                        .setMessage("Nothing was changed: " + why + ". Start Legacy Unbound again to try again.")
                        .setPositiveButton("OK", (d, w) -> done.run()), done::run);
                    return;
                }
                install(a, apk, done);
            });
        }).start();
    }

    /** A release whose files aren't all there. */
    private static final class NotComplete extends IOException {
        NotComplete(String what) {
            super(what);
        }
    }

    /** The APK's line in the release's SHA256SUMS ("<sha256>  <name>"). */
    private static String expectedSha(Release r) throws Exception {
        if (r.sums == null)
            throw new NotComplete("it has no SHA256SUMS");
        for (String line : readText(r.sums).split("\n")) {
            String[] f = line.trim().split("\\s+");
            if (f.length == 2 && f[1].replaceFirst("^\\*", "").equals(ASSET) && f[0].matches("[0-9a-fA-F]{64}"))
                return f[0];
        }
        throw new NotComplete(ASSET + " isn't in its SHA256SUMS");
    }

    private static String hex(byte[] digest) {
        StringBuilder hex = new StringBuilder();
        for (byte b : digest)
            hex.append(String.format("%02x", b));
        return hex.toString();
    }

    private static byte[] sha256(File f) throws Exception {
        MessageDigest md = MessageDigest.getInstance("SHA-256");
        try (InputStream in = new FileInputStream(f)) {
            byte[] buf = new byte[1 << 16];
            int n;
            while ((n = in.read(buf)) > 0)
                md.update(buf, 0, n);
        }
        return md.digest();
    }

    /** Runs then once a, left for another app's screen, is back in front
     * (not if a is closed first). */
    private static void whenBack(Activity a, Runnable then) {
        Application app = a.getApplication();
        app.registerActivityLifecycleCallbacks(new Application.ActivityLifecycleCallbacks() {
            boolean left;

            @Override
            public void onActivityPaused(Activity x) {
                if (x == a)
                    left = true;
            }

            @Override
            public void onActivityResumed(Activity x) {
                if (x != a || !left)
                    return;
                app.unregisterActivityLifecycleCallbacks(this);
                then.run();
            }

            @Override
            public void onActivityDestroyed(Activity x) {
                if (x == a)
                    app.unregisterActivityLifecycleCallbacks(this);
            }

            @Override
            public void onActivityCreated(Activity x, Bundle b) {
            }

            @Override
            public void onActivityStarted(Activity x) {
            }

            @Override
            public void onActivityStopped(Activity x) {
            }

            @Override
            public void onActivitySaveInstanceState(Activity x, Bundle b) {
            }
        });
    }

    private static void install(Activity a, File apk, Done done) {
        // Android 8 and later ask once that this app may install apps. The
        // player turns it on in Settings and comes back here, to the
        // install, or to this question again if it is still off (LU #10).
        if (Build.VERSION.SDK_INT >= 26 && !a.getPackageManager().canRequestPackageInstalls()) {
            Runnable later = () -> {
                checkAtNextStart(a, false);
                done.run();
            };
            Boxes.show(new AlertDialog.Builder(a)
                .setTitle("One more step")
                .setMessage("Android needs your OK for Legacy Unbound to install its own updates: turn on "
                            + "\"Allow from this source\" on the next screen, then come back.")
                .setPositiveButton("Settings", (d, w) -> {
                    try {
                        a.startActivity(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                                                   Uri.parse("package:" + a.getPackageName())));
                    } catch (ActivityNotFoundException e) {
                        Log.i(TAG, "update: no unknown-sources screen: " + e);
                        checkAtNextStart(a, false);
                        Boxes.show(new AlertDialog.Builder(a).setTitle("No update")
                            .setMessage("This device has no screen to allow installs from Legacy Unbound. "
                                        + "Install the update from the release page instead.")
                            .setPositiveButton("OK", (d2, w2) -> done.run()), done::run);
                        return;
                    }
                    whenBack(a, () -> install(a, apk, done));
                })
                .setNegativeButton("Later", (d, w) -> later.run()), later);
            return;
        }
        Uri uri = FileProvider.uriFor(a, apk);
        Intent i = new Intent(Intent.ACTION_VIEW);
        i.setDataAndType(uri, "application/vnd.android.package-archive");
        i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK);
        a.startActivity(i);
        a.finish();
    }
}
