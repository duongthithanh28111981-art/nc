package com.ducthang.rootaim;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.Service;
import android.content.Intent;
import android.os.Build;
import android.os.IBinder;

public class AimService extends Service {
    static {
        try {
            System.loadLibrary("rootaim");
        } catch (Throwable t) {
        }
    }

    public static native void nativeStart();
    public static native void nativeStop();
    public static native void nativeSetAim(boolean e);
    public static native void nativeSetEsp(boolean e);
    public static native void nativeSetNheTam(boolean e);
    public static native void nativeSetBoneMode(int b);
    public static native void nativeSetFov(int f);
    public static native void nativeSetSmooth(float s);
    public static native int nativeGetEspCount();
    public static native float[] nativeGetEspData();
    public static native float[] nativeGetCamPos();
    public static native int nativeGetPid();

    private Notification buildNotification() {
        Notification.Builder b;
        if (Build.VERSION.SDK_INT >= 26) {
            b = new Notification.Builder(this, "ffmenu");
            NotificationManager nm = getSystemService(NotificationManager.class);
            if (nm != null) {
                nm.createNotificationChannel(new NotificationChannel(
                        "ffmenu", "FF Menu", NotificationManager.IMPORTANCE_LOW));
            }
        } else {
            b = new Notification.Builder(this);
        }
        return b.setContentTitle("FF Menu")
                .setContentText("Running")
                .setSmallIcon(android.R.drawable.ic_menu_info_details)
                .build();
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        startForeground(1, buildNotification());
        if (intent != null) {
            String action = intent.getAction();
            if ("STOP".equals(action)) {
                nativeStop();
                stopSelf();
                return START_NOT_STICKY;
            }
            if ("AIM_ON".equals(action)) nativeSetAim(true);
            if ("AIM_OFF".equals(action)) nativeSetAim(false);
            if ("ESP_ON".equals(action)) nativeSetEsp(true);
            if ("ESP_OFF".equals(action)) nativeSetEsp(false);
            if ("NHETAM_ON".equals(action)) nativeSetNheTam(true);
            if ("NHETAM_OFF".equals(action)) nativeSetNheTam(false);
            if ("BONE_HEAD".equals(action)) nativeSetBoneMode(0);
            if ("BONE_NECK".equals(action)) nativeSetBoneMode(1);
        }
        nativeStart();
        return START_STICKY;
    }

    @Override
    public void onDestroy() {
        nativeStop();
        super.onDestroy();
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }
}
