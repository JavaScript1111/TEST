package com.cb4;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.IBinder;

/** Foreground owner required by Android 10+ for MediaProjection capture. */
public final class RecordingService extends Service {
    private static final String CHANNEL = "cb4_recording";
    private static final int NOTIFICATION_ID = 4229;
    private static final String ACTION_START = "com.cb4.RECORD_START";
    private static final String ACTION_STOP = "com.cb4.RECORD_STOP";

    static void begin(Context context) {
        Intent intent = new Intent(context, RecordingService.class).setAction(ACTION_START);
        if (Build.VERSION.SDK_INT >= 26)
            context.startForegroundService(intent);
        else
            context.startService(intent);
    }

    static void finish(Context context) {
        context.stopService(new Intent(context, RecordingService.class));
    }

    @Override public IBinder onBind(Intent intent) { return null; }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        String action = intent == null ? ACTION_START : intent.getAction();
        if (ACTION_STOP.equals(action)) {
            GameActivity.stopRecordingFromService();
            return START_NOT_STICKY;
        }
        ensureChannel();
        Intent stop = new Intent(this, RecordingService.class).setAction(ACTION_STOP);
        PendingIntent stopIntent = PendingIntent.getService(
                this, 1, stop, PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
        Notification notification = new Notification.Builder(this, CHANNEL)
                .setSmallIcon(android.R.drawable.presence_video_online)
                .setContentTitle("Cubic Battle 4")
                .setContentText("Game recording in progress")
                .setOngoing(true)
                .addAction(android.R.drawable.ic_media_pause, "Stop recording", stopIntent)
                .build();
        if (Build.VERSION.SDK_INT >= 29) {
            startForeground(NOTIFICATION_ID, notification,
                    ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION);
        } else {
            startForeground(NOTIFICATION_ID, notification);
        }
        GameActivity.recordingServiceReady();
        return START_NOT_STICKY;
    }

    private void ensureChannel() {
        if (Build.VERSION.SDK_INT < 26) return;
        NotificationManager manager = (NotificationManager)getSystemService(NOTIFICATION_SERVICE);
        if (manager == null) return;
        NotificationChannel channel = new NotificationChannel(
                CHANNEL, "Game recording", NotificationManager.IMPORTANCE_LOW);
        channel.setDescription("Controls Cubic Battle 4 video recording");
        manager.createNotificationChannel(channel);
    }

    @Override
    public void onDestroy() {
        stopForeground(true);
        super.onDestroy();
    }
}
