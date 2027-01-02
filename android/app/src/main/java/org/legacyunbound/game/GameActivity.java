package org.legacyunbound.game;

import android.content.Context;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.graphics.Color;
import android.net.wifi.WifiManager;
import android.os.Build;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.os.Process;
import android.os.SystemClock;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import android.view.Display;
import android.view.Window;
import android.view.WindowManager;

import org.libsdl.app.SDLActivity;

/**
 * The game (docs/android.md): SDL2's activity over libmain.so, started by
 * DiscActivity once the player's game files are found.
 *
 * For test runs, the intent's "env" extra sets the game's settings before
 * it starts, as environment variables do on the PC: GDL_NAME=value pairs
 * separated by commas or semicolons, e.g.
 * {@code adb shell am start -n org.legacyunbound.game/.GameActivity
 * --es env "GDL_HEADLESS=1;GDL_FRAMES=600"}. The "envv" extra, a string
 * array of NAME=value, is the same for values that hold ; or , (the next
 * run's settings after a netplay session, startAgain).
 */
public class GameActivity extends SDLActivity {
    private static final String TAG = "LegacyUnbound";

    /** The game has started in this process (it runs until the process
     * ends). */
    static boolean started;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        started = true;
        // tmpfile() (files read out of a disc image, file.c) writes in
        // TMPDIR, else /data/local/tmp, which an app can't write.
        try {
            Os.setenv("TMPDIR", getCacheDir().getAbsolutePath(), true);
        } catch (ErrnoException e) {
            Log.w(TAG, "TMPDIR: " + e);
        }
        // The disc image picked in DiscActivity, read through its descriptor
        // (xiso.c); an "env" extra below can still name another. Detached:
        // it is the game's from here, and nothing closes it while the
        // process lives. The app's icon and "Change game files" run
        // DiscActivity again beside a running game.
        ParcelFileDescriptor image = DiscActivity.takeImage(this);
        try {
            if (image != null)
                Os.setenv("GDL_DISC_IMAGE", "fd:" + image.detachFd(), true);
            else
                Os.unsetenv("GDL_DISC_IMAGE"); // one from an earlier start in this process
        } catch (ErrnoException e) {
            Log.w(TAG, "GDL_DISC_IMAGE: " + e);
        }
        String env = getIntent() != null ? getIntent().getStringExtra("env") : null;
        if (env != null) {
            for (String pair : env.split("[;,]")) {
                int eq = pair.indexOf('=');
                if (eq <= 0)
                    continue;
                String name = pair.substring(0, eq).trim(), value = pair.substring(eq + 1).trim();
                try {
                    Os.setenv(name, value, true);
                    Log.i(TAG, "env " + name + "=" + value);
                } catch (ErrnoException e) {
                    Log.w(TAG, "env " + name + ": " + e);
                }
            }
        }
        String[] envv = getIntent() != null ? getIntent().getStringArrayExtra("envv") : null;
        if (envv != null) {
            for (String pair : envv) {
                /* am --esa keeps the backslash of an escaped comma
                 * (android.py's "\,"): GDL_GOTO=36.5\,0\,-105@1450 came
                 * through as written and didn't parse. */
                pair = pair.replace("\\,", ",");
                int eq = pair.indexOf('=');
                if (eq <= 0)
                    continue;
                try {
                    Os.setenv(pair.substring(0, eq), pair.substring(eq + 1), true);
                    Log.i(TAG, "env " + pair);
                } catch (ErrnoException e) {
                    Log.w(TAG, "env " + pair + ": " + e);
                }
            }
        }
        // The room of the invite link that started the game. The intent can't
        // bring it: once Android has closed the game in the background, its
        // task starts this activity with the intent it had the first time.
        String room = takeInvite();
        if (room != null) {
            try {
                Os.setenv("GDL_NET_INVITE", room, true);
            } catch (ErrnoException e) {
                Log.w(TAG, "GDL_NET_INVITE: " + e);
            }
        }
        super.onCreate(savedInstanceState);
        preferSixtyHz();
        nothingOverTheGame();
    }

    /**
     * Android draws nothing of its own over the game's picture. Closing the
     * keyboard with Enter left two things there on an AYN Odin 2 (Android 13):
     * a black strip as high as the navigation bar, the bar's background, which
     * is black until the window asks to draw it itself and stayed on the
     * screen after the bar had gone; and a green outline, Android's mark for
     * the view with the focus when a pad or a key was used last. Android 15
     * already draws the bar transparent for apps that target it.
     */
    private void nothingOverTheGame() {
        Window w = getWindow();
        w.addFlags(WindowManager.LayoutParams.FLAG_DRAWS_SYSTEM_BAR_BACKGROUNDS);
        w.setNavigationBarColor(Color.TRANSPARENT);
        if (Build.VERSION.SDK_INT >= 29)
            w.setNavigationBarContrastEnforced(false);
        if (Build.VERSION.SDK_INT >= 26 && mSurface != null)
            mSurface.setDefaultFocusHighlightEnabled(false);
    }

    /** Held while the game is on the screen. Without it a device's Wi-Fi may
     * drop broadcasts, and a LAN game's joiners find its host with one
     * (net.c, T_FIND). */
    private WifiManager.MulticastLock lanLock;

    @Override
    protected void onStart() {
        super.onStart();
        try {
            if (lanLock == null) {
                WifiManager w = (WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE);
                if (w != null) {
                    lanLock = w.createMulticastLock("legacy-unbound");
                    lanLock.setReferenceCounted(false);
                }
            }
            if (lanLock != null)
                lanLock.acquire();
        } catch (RuntimeException e) {
            Log.w(TAG, "LAN lock: " + e);
        }
    }

    @Override
    protected void onStop() {
        if (lanLock != null && lanLock.isHeld())
            lanLock.release();
        super.onStop();
    }

    /**
     * The display at 60 Hz while the game runs, where it offers that at its
     * own size: the game's 29.4 fps frame is two of its vblanks, its held
     * frame one (GDL_INTERPOLATE). At 120 Hz the game wants a swap every
     * two vblanks, which some drivers refuse (an Adreno 740:
     * EGL_BAD_PARAMETER); the game then swaps every vblank and spaces the
     * pictures itself (platform.c), which a 60 Hz display needs no help
     * with (LU #6).
     */
    private void preferSixtyHz() {
        if (Build.VERSION.SDK_INT < 23)
            return;
        Display d = getWindowManager().getDefaultDisplay();
        Display.Mode now = d.getMode();
        displayAsked = "at " + now.getRefreshRate() + " Hz";
        if (Math.abs(now.getRefreshRate() - 60f) < 1f)
            return;
        displayAsked += ", no 60 Hz mode";
        for (Display.Mode m : d.getSupportedModes()) {
            if (m.getPhysicalWidth() == now.getPhysicalWidth() && m.getPhysicalHeight() == now.getPhysicalHeight() &&
                Math.abs(m.getRefreshRate() - 60f) < 1f) {
                WindowManager.LayoutParams lp = getWindow().getAttributes();
                lp.preferredDisplayModeId = m.getModeId();
                getWindow().setAttributes(lp);
                Log.i(TAG, "display: " + now.getRefreshRate() + " Hz; asked for " + m.getRefreshRate() + " Hz");
                displayAsked = "at " + now.getRefreshRate() + " Hz, asked for " + m.getRefreshRate() + " Hz";
                return;
            }
        }
    }

    /** What preferSixtyHz found and asked for. */
    private String displayAsked = "not asked";

    /**
     * For the game's log (platform.c, gdl_platform_display_line): the
     * display's refresh rate now, and what preferSixtyHz did at the start,
     * so a log tells whether the 60 Hz mode was taken (LU #6).
     */
    public String displayLine() {
        Display d = getWindowManager().getDefaultDisplay();
        return "display " + d.getRefreshRate() + " Hz now (started " + displayAsked + ")";
    }

    /**
     * Always the device's normal landscape (docs/android.md), whatever SDL
     * asks for. Sensor landscape follows the accelerometer even with
     * rotation lock on, and on a clamshell like the Ayn Thor, whose sensor
     * is in the base, it can pick the upside-down one.
     */
    @Override
    public void setOrientationBis(int w, int h, boolean resizable, String hint) {
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE);
    }

    /**
     * Back to the start screen after a netplay session (net_title.c): the
     * game can't go back to its first frame in place, so the app starts
     * again in a new process with env, the next run's GDL_ settings.
     * StartAgain, in a process of its own, waits for this one to end; the
     * game exits right after this returns true. Called on the game's thread.
     */
    public boolean startAgain(String[] env) {
        Intent i = new Intent(this, StartAgain.class);
        i.putExtra("pid", Process.myPid());
        i.putExtra("envv", env);
        i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        try {
            startActivity(i);
        } catch (RuntimeException e) {
            Log.w(TAG, "start again: " + e);
            return false;
        }
        Log.i(TAG, "start again: the game ends, StartAgain starts it again");
        return true;
    }

    /** The room of an invite link (InviteActivity), until the game takes it:
     * as it starts (onCreate), or from its start screen. */
    private static String invite;
    /** When the start screen last asked for one, and whether it still was
     * asking when the app went to the background: the game stops there, so it
     * can't ask while a browser shows. */
    private static long inviteAsked;
    private static boolean away, askingWhenLeft;
    /** The start screen asks four times a second (net_screen.c). */
    private static final long ASKING_MS = 1500;

    private static boolean asking() {
        return inviteAsked != 0 && SystemClock.uptimeMillis() - inviteAsked < ASKING_MS;
    }

    /** An invite link's room, for the start screen to fill in under Join
     * online. False when the game is running and shows anything else: a game
     * or a lobby goes on as it is. */
    static synchronized boolean offerInvite(String code) {
        if (started && !(away ? askingWhenLeft : asking()))
            return false;
        invite = code;
        return true;
    }

    /** The start screen asks for an invite's room (net_screen.c, on the
     * game's thread), null when there is none. */
    public String takeInvite() {
        synchronized (GameActivity.class) {
            String code = invite;
            invite = null;
            inviteAsked = SystemClock.uptimeMillis();
            return code;
        }
    }

    @Override
    protected void onPause() {
        synchronized (GameActivity.class) {
            askingWhenLeft = asking();
            away = true;
        }
        super.onPause();
    }

    @Override
    protected void onResume() {
        synchronized (GameActivity.class) {
            away = false;
        }
        super.onResume();
        nothingOverTheGame();
    }

    /** The host's Invite friends (net_screen.c, on the game's thread):
     * Android's share menu with the room's link, or its code. */
    public void shareInvite(String text) {
        runOnUiThread(() -> {
            Intent send = new Intent(Intent.ACTION_SEND);
            send.setType("text/plain");
            send.putExtra(Intent.EXTRA_TEXT, text);
            try {
                startActivity(Intent.createChooser(send, "Invite friends"));
            } catch (RuntimeException e) {
                Log.w(TAG, "share: " + e);
            }
        });
    }

    private static final int PICK_HD_PACK = 1;

    /** Options > Graphics > HD Textures with no pack (video_options.c, on
     * the game's thread): Android's picker for one (HdPack). */
    public void importHdPack() {
        runOnUiThread(() -> HdPack.pick(this, PICK_HD_PACK));
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != PICK_HD_PACK || result != RESULT_OK || data == null || data.getData() == null)
            return;
        // The textures the game has loaded stay as they are: the pack is
        // read from the next start.
        HdPack.importFrom(this, data.getData(), scale -> {
            if (scale > 0)
                HdPack.say(this, HdPack.inPlace(scale), () -> {});
        });
    }

    @Override
    protected String[] getLibraries() {
        return new String[] {"SDL2", "main"};
    }
}
