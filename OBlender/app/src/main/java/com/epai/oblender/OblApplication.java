package com.epai.oblender;

import android.app.Application;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.os.Build;
import android.system.Os;

import java.io.File;

/**
 * Process-wide setup that must run before libblender.so is loaded by any
 * activity: private temp directories (so Blender/Python never write temp files
 * into the shared-storage root) and the keep-alive notification channel.
 */
public class OblApplication extends Application {
    public static final String KEEPALIVE_CHANNEL = "obl_keepalive";

    @Override
    public void onCreate() {
        super.onCreate();
        try {
            File tmp = new File(getCacheDir(), "tmp");
            if (!tmp.exists()) {
                tmp.mkdirs();
            }
            String t = tmp.getAbsolutePath();
            Os.setenv("TMPDIR", t, true);
            Os.setenv("TMP", t, true);
            Os.setenv("TEMP", t, true);
            Os.setenv("TEST_TMPDIR", t, true);
        } catch (Throwable ignored) {
        }
        try {
            // Directory used by the fallback crash-log path patched into libblender.so.
            File crash = new File(getFilesDir(), "crash");
            if (!crash.exists()) {
                crash.mkdirs();
            }
            new File(getCacheDir(), "obl").mkdirs();
        } catch (Throwable ignored) {
        }
        createKeepAliveChannel(this);
    }

    public static void createKeepAliveChannel(android.content.Context context) {
        try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                NotificationManager nm = context.getSystemService(NotificationManager.class);
                if (nm != null && nm.getNotificationChannel(KEEPALIVE_CHANNEL) == null) {
                    NotificationChannel ch = new NotificationChannel(
                            KEEPALIVE_CHANNEL, "Blender background session",
                            NotificationManager.IMPORTANCE_LOW);
                    ch.setShowBadge(false);
                    ch.setSound(null, null);
                    nm.createNotificationChannel(ch);
                }
            }
        } catch (Throwable ignored) {
        }
    }
}
