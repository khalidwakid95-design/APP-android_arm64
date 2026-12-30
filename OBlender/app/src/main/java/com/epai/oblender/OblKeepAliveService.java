package com.epai.oblender;

import android.app.Notification;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.IBinder;

/**
 * Light foreground service that keeps the Blender process alive while the user
 * is in another app, so returning to Blender does not cold-start/restart the
 * session (the main cause of the repeated splash/fresh-start bug on MIUI-like
 * memory managers). Started from onPause and stopped again from onResume.
 */
public class OblKeepAliveService extends Service {
    private static final String TAG = "OBL.KeepAlive";
    private static final int NOTIF_ID = 1001;

    public static void start(Context context) {
        if (context == null) return;
        try {
            Intent intent = new Intent(context, OblKeepAliveService.class);
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                context.startForegroundService(intent);
            } else {
                context.startService(intent);
            }
        } catch (Throwable t) {
            android.util.Log.w(TAG, "could not start keep-alive service", t);
        }
    }

    public static void stop(Context context) {
        if (context == null) return;
        try {
            context.stopService(new Intent(context, OblKeepAliveService.class));
        } catch (Throwable ignored) {
        }
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        try {
            OblApplication.createKeepAliveChannel(this);
            Intent launch = new Intent(this, OBLNativeActivity.class);
            launch.setFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_SINGLE_TOP | Intent.FLAG_ACTIVITY_CLEAR_TOP);
            int piFlags = PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE;
            PendingIntent pi = PendingIntent.getActivity(this, 0, launch, piFlags);
            Notification.Builder b = new Notification.Builder(this, OblApplication.KEEPALIVE_CHANNEL)
                    .setSmallIcon(R.drawable.ic_info_outlined)
                    .setContentTitle("Blender")
                    .setContentText("Session active in background — autosave enabled")
                    .setContentIntent(pi)
                    .setOngoing(true)
                    .setShowWhen(false)
                    .setPriority(Notification.PRIORITY_LOW);
            Notification n = b.build();
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                startForeground(NOTIF_ID, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC);
            } else {
                startForeground(NOTIF_ID, n);
            }
        } catch (Throwable t) {
            android.util.Log.w(TAG, "startForeground failed", t);
            try { stopSelf(); } catch (Throwable ignored) {}
        }
        return START_NOT_STICKY;
    }

    @Override
    public void onDestroy() {
        try { stopForeground(true); } catch (Throwable ignored) {}
        super.onDestroy();
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }
}
