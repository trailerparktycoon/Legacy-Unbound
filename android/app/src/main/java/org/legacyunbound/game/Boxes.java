package org.legacyunbound.game;

import android.app.AlertDialog;
import android.os.SystemClock;

/**
 * The app's own boxes, before the game starts (docs/android.md): Back, or a
 * pad's B, which Android turns into Back, does what the box's back button
 * ("Later", "Quit", "OK") does. A touch beside the box does nothing.
 */
final class Boxes {
    /** Many handhelds send Back along with the pad's B: the second of the
     * two must not answer the box the first one brought up
     * (GDL_SYSTEM_BACK_MS, include/gdl_system_back.h). */
    private static final long SAME_PRESS_MS = 300;

    private Boxes() {
    }

    /** Shows b, with back run by Back. */
    static void show(AlertDialog.Builder b, Runnable back) {
        AlertDialog box = b.setCancelable(true).create();
        long[] shown = {0};
        box.setCanceledOnTouchOutside(false);
        box.setOnCancelListener(d -> {
            if (SystemClock.uptimeMillis() - shown[0] < SAME_PRESS_MS) {
                box.show();
                return;
            }
            back.run();
        });
        shown[0] = SystemClock.uptimeMillis();
        box.show();
    }
}
