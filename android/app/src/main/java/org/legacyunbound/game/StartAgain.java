package org.legacyunbound.game;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.os.Process;
import android.util.Log;

import java.io.File;

/**
 * Starts the game again after a netplay session (GameActivity.startAgain,
 * net_title.c), in a process of its own (":again", AndroidManifest.xml):
 * the game's process has to end first, since the decomp keeps its state in
 * globals from the frame it started. Waits for that process to go, then
 * starts DiscActivity (which opens the disc again) with the next run's
 * settings, and ends its own process.
 */
public class StartAgain extends Activity {
    private static final String TAG = "LegacyUnbound";
    private static final long WAIT_MS = 5000;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        final int pid = getIntent().getIntExtra("pid", 0);
        final String[] env = getIntent().getStringArrayExtra("envv");
        new Thread(() -> {
            // The game writes its files and exits; one that hasn't gone in
            // WAIT_MS is ended (the same app, so it may).
            File proc = new File("/proc/" + pid);
            long until = System.currentTimeMillis() + WAIT_MS;
            while (pid > 0 && proc.exists() && System.currentTimeMillis() < until) {
                try {
                    Thread.sleep(20);
                } catch (InterruptedException ignored) {
                }
            }
            if (pid > 0 && proc.exists()) {
                Log.w(TAG, "start again: the game's process " + pid + " is still there; it is ended");
                Process.killProcess(pid);
            }
            runOnUiThread(() -> {
                Intent i = new Intent(this, DiscActivity.class);
                i.putExtra("again", true);
                if (env != null)
                    i.putExtra("envv", env);
                i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
                startActivity(i);
                Log.i(TAG, "start again: the game starts again");
                finish();
                Process.killProcess(Process.myPid());
            });
        }).start();
    }
}
