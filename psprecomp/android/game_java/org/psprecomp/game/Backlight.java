package org.psprecomp.game;

import android.app.Activity;
import android.provider.Settings;
import android.view.WindowManager;

import org.libsdl.app.SDLActivity;

/** The game window's own screen brightness, for HDR on screens whose brightness Android does not raise for HDR
 * (runtime/src/psp_android.cpp calls these through JNI). Android drops the window's value by itself when the game is not
 * in front; the user's own setting is never written. */
public class Backlight {
    /** 0..1, or a negative value to follow the system again. */
    public static void set(final float v) {
        final Activity a = (Activity) SDLActivity.getContext();
        if (a == null) return;
        a.runOnUiThread(new Runnable() {
            @Override public void run() {
                WindowManager.LayoutParams p = a.getWindow().getAttributes();
                p.screenBrightness = v < 0 ? WindowManager.LayoutParams.BRIGHTNESS_OVERRIDE_NONE : v;
                a.getWindow().setAttributes(p);
            }
        });
    }

    /** The brightness the user has set in the system, 0..1; -1 when it cannot be read. */
    public static float system() {
        Activity a = (Activity) SDLActivity.getContext();
        if (a == null) return -1f;
        return Settings.System.getInt(a.getContentResolver(), Settings.System.SCREEN_BRIGHTNESS, -255) / 255f;
    }
}
