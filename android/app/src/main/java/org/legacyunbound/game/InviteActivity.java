package org.legacyunbound.game;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.os.Bundle;
import android.util.Log;

/**
 * Opens an invite link, legacy-unbound://join/CODE, which the web page of a
 * room's link leads to (docs/online.md, "Invite links"). Any web page can
 * send one, with extras of its own choosing, and DiscActivity and
 * GameActivity take the game's settings from their extras (for test runs).
 * So links come here instead, and only the room's six letters go on, by way
 * of GameActivity.offerInvite and never in an intent: the game's start
 * screen fills them in under Join online, and the player chooses whether to
 * join.
 *
 * A game being played, or a lobby, is never interrupted.
 */
public class InviteActivity extends Activity {
    private static final String TAG = "LegacyUnbound";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        Intent from = getIntent();
        String code = from != null ? Invite.code(from.getDataString()) : null;
        if (code == null) {
            Log.i(TAG, "invite: not an invite link");
            say("That invite link isn't right",
                "Ask for the link again, or type the room's code under Join online.");
        } else if (!GameActivity.offerInvite(code)) {
            Log.i(TAG, "invite: the game is busy");
            say("The game is busy",
                "Go back to its start screen, or close the game, then open the invite again.");
        } else if (GameActivity.started) {
            Log.i(TAG, "invite: to the game's start screen");
            go(new Intent(this, GameActivity.class));
        } else {
            Log.i(TAG, "invite: the game starts with it");
            // As the app's icon does, so a first screen that still asks for
            // the game files comes back as it was.
            go(new Intent(this, DiscActivity.class).setAction(Intent.ACTION_MAIN)
                .addCategory(Intent.CATEGORY_LAUNCHER));
        }
    }

    private void go(Intent i) {
        i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        startActivity(i);
        finish();
    }

    private void say(String title, String text) {
        Boxes.show(new AlertDialog.Builder(this)
            .setTitle(title)
            .setMessage(text)
            .setPositiveButton("OK", (d, w) -> finish()), this::finish);
    }
}
