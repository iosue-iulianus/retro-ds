package io.github.iosue_iulianus.retrods;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;

/**
 * RetroDS back after it updated itself (#89).
 *
 * Android closes RetroDS to install an update over it, so nothing of the old
 * version is left to open the new one. What Android gives instead is
 * MY_PACKAGE_REPLACED, sent to the new version once it's installed (this
 * receiver, in the manifest). From here:
 *
 * - Android 8 and 9: the game list is opened straight away.
 * - Android 10 and later: an app may not start an activity from the
 *   background, and Android's installer hands its answer over with its own
 *   leave to do so switched off, so the start is tried (it works where the
 *   player gave "Display over other apps", or a system lets it) and, when
 *   RetroDS isn't open a moment later, a notification is posted: "RetroDS was
 *   updated. Tap to open." A tap on a notification may open an app.
 *
 * Only after an update RetroDS started itself: installApkFor leaves a mark as
 * it hands the APK over. A build installed from a PC, or an update by another
 * installer, is none of this receiver's business. docs/ANDROID.md, "Updates".
 */
public class UpdatedReceiver extends BroadcastReceiver {
    private static final String TAG = "RetroDS";
    private static final String PREFS = "update";
    private static final String MARK = "startedAt";
    private static final String CHANNEL = "updates";
    private static final int NOTE_ID = 89;
    /** how long a mark stands: a download handed over, the player's yes, the install */
    private static final long MARK_MS = 15 * 60 * 1000;
    /** how long the start is given before the notification goes up instead */
    private static final long OPEN_MS = 1500;
    private static final String NOTIFY = "android.permission.POST_NOTIFICATIONS"; /* (API 33's name) */

    /** an activity of RetroDS's was made in this process (the start from here worked) */
    private static volatile boolean opened;

    /* what the update panel says will happen (android.h's android_reopen_how) */
    static final int HOW_ITSELF = 0, HOW_NOTIFICATION = 1, HOW_NOT_ALLOWED_YET = 2, HOW_NOTHING = 3;

    private static SharedPreferences prefs(Context c) {
        return c.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
    }

    /** RetroDS is handing its own update to Android's installer */
    static void mark(Context c) {
        prefs(c).edit().putLong(MARK, System.currentTimeMillis()).commit(); /* (written before the process can be killed) */
    }

    /** The update didn't happen (cancelled, refused, failed) */
    static void unmark(Context c) {
        prefs(c).edit().remove(MARK).apply();
    }

    /** One of RetroDS's activities started: the notification has done its job (or wasn't needed) */
    static void appOpened(Context c) {
        opened = true;
        NotificationManager nm = (NotificationManager) c.getSystemService(Context.NOTIFICATION_SERVICE);
        if (nm != null) nm.cancel(NOTE_ID);
    }

    /** What will bring RetroDS back after an update, for the update panel's words */
    static int how(Context c) {
        if (Build.VERSION.SDK_INT < 29) return HOW_ITSELF;
        NotificationManager nm = (NotificationManager) c.getSystemService(Context.NOTIFICATION_SERVICE);
        /* (Android 13 and later ask the player; the updater asks once, as the player
         * chooses Update now, and remembers that it did: update.c) */
        if (Build.VERSION.SDK_INT >= 33 && c.checkSelfPermission(NOTIFY) != PackageManager.PERMISSION_GRANTED) return HOW_NOT_ALLOWED_YET;
        return nm != null && nm.areNotificationsEnabled() ? HOW_NOTIFICATION : HOW_NOTHING;
    }

    @Override
    public void onReceive(Context c, Intent intent) {
        if (!Intent.ACTION_MY_PACKAGE_REPLACED.equals(intent.getAction())) return;
        long at = prefs(c).getLong(MARK, 0), age = System.currentTimeMillis() - at;
        unmark(c);
        if (at == 0 || age < 0 || age > MARK_MS) {
            Log.i(TAG, "updated: not by RetroDS's own updater" + (at != 0 ? " (its last one began " + age / 1000 + " s ago)" : "") + ": nothing to do");
            return;
        }
        say(c, "updated: by RetroDS's own updater, " + age / 1000 + " s after the APK was handed over (Android " + Build.VERSION.RELEASE + "): opening the game list");
        opened = false;
        try {
            c.startActivity(new Intent(c, LauncherActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
        } catch (RuntimeException e) {
            Log.i(TAG, "updated: the start was refused: " + e);
        }
        /* a blocked start says nothing to the app: only its absence shows */
        final PendingResult pending = goAsync();
        new Handler(Looper.getMainLooper()).postDelayed(() -> {
            try {
                if (opened) say(c, "updated: RetroDS opened by itself");
                else notifyUpdated(c);
            } finally {
                pending.finish();
            }
        }, OPEN_MS);
    }

    private static void notifyUpdated(Context c) {
        NotificationManager nm = (NotificationManager) c.getSystemService(Context.NOTIFICATION_SERVICE);
        if (nm == null) return;
        /* shown at once, at the top of the screen, without a sound: the player
         * is looking at the device, having just confirmed the update */
        NotificationChannel ch = new NotificationChannel(CHANNEL, c.getString(R.string.updates_channel), NotificationManager.IMPORTANCE_HIGH);
        ch.setSound(null, null);
        ch.enableVibration(false);
        ch.setShowBadge(false);
        nm.createNotificationChannel(ch);
        if (how(c) != HOW_NOTIFICATION) {
            say(c, "updated: Android didn't open RetroDS, and notifications aren't allowed: nothing shown");
            return;
        }
        PendingIntent open = PendingIntent.getActivity(c, 0, new Intent(c, LauncherActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK),
                PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
        Notification n = new Notification.Builder(c, CHANNEL)
                .setSmallIcon(R.drawable.ic_notify)
                .setColor(0xFFE00D1D) /* (the logo's red) */
                .setContentTitle(c.getString(R.string.updated_title))
                .setContentText(c.getString(R.string.updated_text))
                .setContentIntent(open)
                .setAutoCancel(true)
                .setCategory(Notification.CATEGORY_STATUS)
                .build();
        nm.notify(NOTE_ID, n);
        say(c, "updated: Android didn't open RetroDS: the notification is up");
    }

    /** (the system's log, and launch.log: a player's bug report carries it, and some systems' logs keep only errors) */
    private static void say(Context c, String line) {
        LauncherActivity.launchLog(c, line);
    }
}
