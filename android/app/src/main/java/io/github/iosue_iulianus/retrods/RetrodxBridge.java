package io.github.iosue_iulianus.retrods;

import android.app.Activity;
import android.app.ActivityOptions;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Bundle;
import android.util.Log;
import android.view.Display;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

/**
 * NFL 2K5 in RetroDX (#128): RetroDX's handoff, version 1 (hakux-ds
 * ds/docs/handoff.md), from RetroDS's side. RetroDX is found by its package
 * only, never its app name; its names (the actions, the meta-data) keep the
 * prefix in its debug build, whose package adds ".debug". RetroDS never
 * touches RetroDX's files: it asks (SETUP, LAUNCH) and reads the answer.
 *
 * The native side (retrodx.c, through android.c) sends one request, lines
 * joined by '\n', and gets "" (done or started) or why not; what comes later
 * (SETUP's answer, a picked driver file) arrives by nativeAnswer, also lines.
 */
final class RetrodxBridge {
    private static final String TAG = "RETRODS";
    static final int REQUEST_SETUP = 4712;
    static final int REQUEST_DRIVER_FILE = 4713;
    /** The handoff version RetroDS writes its requests for */
    private static final int HANDOFF_VERSION = 1;

    static native void nativeAnswer(String answer);

    private RetrodxBridge() {
    }

    /** The folder the driver files are served from (RetrodxFiles): the app's cache, retrodx/ */
    static File filesDir(Activity a) {
        File d = new File(a.getCacheDir(), "retrodx");
        if (!d.isDirectory() && !d.mkdirs()) Log.e(TAG, "retrodx: can't make " + d);
        return d;
    }

    static String request(Activity a, String req) {
        String[] p = req.split("\n", -1);
        try {
            switch (p[0]) {
            case "info":
                return info(a, p[1], p[2]);
            case "setup":
                return setup(a, p[1], p[2], p[3], p[4], Integer.parseInt(p[5]), p.length > 6 ? Integer.parseInt(p[6]) : -1);
            case "launch":
                return launch(a, p[1], p[2], p[3]);
            case "open":
                return open(a, p[1], p[2], p[3]);
            case "pickdriver":
                return pickDriver(a);
            case "dir":
                return filesDir(a).getPath(); /* (where the driver goes before it's handed over) */
            default:
                return "unknown request " + p[0];
            }
        } catch (ArrayIndexOutOfBoundsException | NumberFormatException e) {
            return "bad request: " + e;
        }
    }

    /** "version firstInstallTime versionCode" (0 0 0: not installed; version 0: no handoff, not RetroDX's);
     *  its version code is 100 + its release number from dev-7 on (hakux-ds #94), 9 before */
    private static String info(Activity a, String pkg, String prefix) {
        PackageManager pm = a.getPackageManager();
        try {
            ApplicationInfo ai = pm.getApplicationInfo(pkg, PackageManager.GET_META_DATA);
            Bundle m = ai.metaData;
            int v = m == null ? 0 : m.getInt(prefix + ".HANDOFF_VERSION", 0);
            PackageInfo pi = pm.getPackageInfo(pkg, 0);
            long code = android.os.Build.VERSION.SDK_INT >= 28 ? pi.getLongVersionCode() : pi.versionCode;
            return v + " " + pi.firstInstallTime + " " + code;
        } catch (PackageManager.NameNotFoundException e) {
            return "0 0 0";
        }
    }

    /**
     * SETUP (HO-3): the Xbox games folder as a path, the driver (a file of
     * RetroDS's, served by RetrodxFiles with a read grant; "system"; "" for
     * unchanged), the render scale (an int, 1 to 4; 0: unchanged). Its
     * answer comes in onResult.
     */
    private static String setup(Activity a, String pkg, String prefix, String folder, String driver, int scale, int showFps) {
        /* (FLAG_ACTIVITY_NO_ANIMATION: no Android slide in, the owner, Dec 14, 2026; as LauncherActivity's, the only way it stopped) */
        Intent i = new Intent(prefix + ".action.SETUP").setPackage(pkg).putExtra("handoff_version", HANDOFF_VERSION)
                .addFlags(Intent.FLAG_ACTIVITY_NO_ANIMATION);
        if (!folder.isEmpty()) i.putExtra("games_folder", folder);
        if (driver.equals("system")) {
            i.putExtra("driver", "system");
        } else if (!driver.isEmpty()) {
            File f = new File(driver);
            File dir = filesDir(a);
            if (!f.getParentFile().equals(dir)) return "the driver isn't in RetroDS's own folder for RetroDX";
            Uri u = new Uri.Builder().scheme("content").authority(a.getPackageName() + ".retrodx").appendPath(f.getName()).build();
            i.putExtra("driver", "package").setDataAndType(u, "application/zip").addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        }
        if (scale >= 1) i.putExtra("render_scale", scale); /* an int: RetroDX refuses a String or a long (HO-10) */
        if (showFps >= 0) i.putExtra("show_fps", showFps == 1); /* a boolean (HO-12, hakux-ds #96); -1: as it is */
        try {
            a.startActivityForResult(i, REQUEST_SETUP);
        } catch (ActivityNotFoundException | SecurityException e) {
            Log.e(TAG, "retrodx: setup: " + e);
            return String.valueOf(e.getMessage());
        }
        Log.i(TAG, "retrodx: setup sent to " + pkg + (folder.isEmpty() ? "" : ", folder " + folder) + (driver.isEmpty() ? "" : ", driver " + new File(driver).getName())
                + (scale >= 1 ? ", render scale " + scale : ""));
        return "";
    }

    /** LAUNCH (HO-7): the image by path, on the main display: the game on top, its page on the bottom (HO-8) */
    private static String launch(Activity a, String pkg, String prefix, String rom) {
        /* (FLAG_ACTIVITY_NO_ANIMATION: RetroDX's game opens in its own task, which Android slid in with a light edge: the owner, Dec 14, 2026) */
        Intent i = new Intent(prefix + ".action.LAUNCH").setPackage(pkg).putExtra("handoff_version", HANDOFF_VERSION).putExtra("rom", rom)
                .addFlags(Intent.FLAG_ACTIVITY_NO_ANIMATION);
        try {
            ActivityOptions o = ActivityOptions.makeCustomAnimation(a, 0, 0).setLaunchDisplayId(Display.DEFAULT_DISPLAY);
            a.startActivity(i, o.toBundle());
        } catch (ActivityNotFoundException | SecurityException e) {
            Log.e(TAG, "retrodx: launch: " + e);
            return String.valueOf(e.getMessage());
        }
        Log.i(TAG, "retrodx: launch sent to " + pkg + ": " + rom);
        return "";
    }

    /**
     * Settings > Integrations > RetroDX: RetroDX's own Settings ("settings"), by
     * its SETTINGS action where it answers it (hakux-ds #88), else RetroDX
     * itself, its library ("app"). Answers "" (opened as asked), "app" (asked
     * for its settings, opened at its library), or why not.
     */
    private static String open(Activity a, String pkg, String prefix, String what) {
        PackageManager pm = a.getPackageManager();
        Intent i = null;
        boolean settings = what.equals("settings");
        if (settings) {
            Intent s = new Intent(prefix + ".action.SETTINGS").setPackage(pkg);
            if (pm.resolveActivity(s, 0) != null) i = s;
        }
        boolean atApp = i == null;
        if (i == null) i = pm.getLaunchIntentForPackage(pkg);
        if (i == null) return "RetroDX isn't installed";
        i.addFlags(Intent.FLAG_ACTIVITY_NO_ANIMATION);
        try {
            a.startActivity(i, ActivityOptions.makeCustomAnimation(a, 0, 0).toBundle());
        } catch (ActivityNotFoundException | SecurityException e) {
            Log.e(TAG, "retrodx: open: " + e);
            return String.valueOf(e.getMessage());
        }
        Log.i(TAG, "retrodx: opened " + pkg + (atApp ? " (its library)" : " (its settings)"));
        /* (its Settings comes up on the other display, under RetroDS's second screen: that steps aside) */
        if (!atApp && a instanceof RetroDsActivity) ((RetroDsActivity) a).hideSecondForRetrodx();
        return settings && atApp ? "app" : "";
    }

    /** "A driver file": Android's file picker; the file is copied into filesDir (answer "picked\nPATH", or "picked\n") */
    private static String pickDriver(Activity a) {
        a.runOnUiThread(() -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*")
                    .putExtra(Intent.EXTRA_MIME_TYPES, new String[] { "application/zip", "application/x-zip-compressed", "application/octet-stream" });
            try {
                a.startActivityForResult(i, REQUEST_DRIVER_FILE);
            } catch (ActivityNotFoundException e) {
                Log.e(TAG, "retrodx: no file picker: " + e);
                nativeAnswer("picked\n");
            }
        });
        return "";
    }

    /** RetroDsActivity.onActivityResult's, for the two requests above; false: not one of ours */
    static boolean onResult(Activity a, int requestCode, int resultCode, Intent data) {
        if (requestCode == REQUEST_SETUP) {
            StringBuilder s = new StringBuilder("setup\n").append(resultCode == Activity.RESULT_OK ? "ok" : "cancelled");
            String[] missing = data != null ? data.getStringArrayExtra("missing") : null;
            boolean scaled = data != null && data.hasExtra("render_scale");
            s.append('\n').append(extra(data, "status"))
                    .append('\n').append(missing != null ? String.join(",", missing) : "")
                    .append('\n').append(extra(data, "driver_error"))
                    .append('\n').append(scaled ? data.getIntExtra("render_scale", 0) : -1)
                    .append('\n').append(data != null ? data.getIntExtra("handoff_version", 0) : 0)
                    .append('\n').append(extra(data, "games_folder"))
                    .append('\n').append(extra(data, "driver"))
                    .append('\n').append(extra(data, "render_scale_error"))
                    .append('\n').append(data != null && data.hasExtra("show_fps") ? (data.getBooleanExtra("show_fps", false) ? 1 : 0) : -1);
            Log.i(TAG, "retrodx: setup answered: " + s.toString().replace('\n', '|'));
            nativeAnswer(s.toString());
            return true;
        }
        if (requestCode == REQUEST_DRIVER_FILE) {
            String path = "";
            if (resultCode == Activity.RESULT_OK && data != null && data.getData() != null) {
                /* under its own name: RetroDX stores a driver by the name it's given (the same name again replaces it) */
                String name = "driver.zip";
                try (android.database.Cursor c = a.getContentResolver().query(data.getData(), new String[] { android.provider.OpenableColumns.DISPLAY_NAME }, null, null, null)) {
                    if (c != null && c.moveToFirst() && c.getString(0) != null) name = c.getString(0).replaceAll("[^A-Za-z0-9._ -]", "_");
                } catch (RuntimeException e) {
                    Log.e(TAG, "retrodx: the driver file's name: " + e);
                }
                if (name.startsWith(".") || name.isEmpty()) name = "driver.zip";
                File out = new File(filesDir(a), name);
                try (InputStream in = a.getContentResolver().openInputStream(data.getData()); OutputStream o = new FileOutputStream(out)) {
                    if (in == null) throw new IOException("no stream");
                    byte[] buf = new byte[1 << 16];
                    for (int n; (n = in.read(buf)) > 0; ) o.write(buf, 0, n);
                    path = out.getPath();
                } catch (IOException | SecurityException e) {
                    Log.e(TAG, "retrodx: the driver file couldn't be read: " + e);
                }
            }
            nativeAnswer("picked\n" + path);
            return true;
        }
        return false;
    }

    private static String extra(Intent data, String key) {
        String v = data != null ? data.getStringExtra(key) : null;
        return v != null ? v.replace('\n', ' ') : "";
    }
}
