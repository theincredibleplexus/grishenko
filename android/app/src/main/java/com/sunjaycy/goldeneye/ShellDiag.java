package com.sunjaycy.goldeneye;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.ApplicationExitInfo;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageInfo;
import android.os.BatteryManager;
import android.os.Build;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.PowerManager;
import android.util.Log;
import android.view.Display;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.List;
import java.util.Locale;

/**
 * Diagnostics the Java shell adds to shell.log: which device and build this is,
 * why the app last stopped, and how hot the device is running.
 *
 * <p>Nothing here is specific to one handheld: every value is read from the
 * device, and anything that needs a newer Android than the app's minimum (10)
 * is checked at run time and reported as unavailable instead.
 */
final class ShellDiag {
    private static final String TAG = "GEBOOT";

    /** Name of the saved crash report from Android, picked up by the log bundle. */
    static final String EXIT_TRACE_FILE = "last-exit-trace.bin";

    private ShellDiag() {}

    /** Logs to logcat and to shell.log. */
    static void log(String msg) {
        Log.i(TAG, msg);
        ShellLog.i(TAG, msg);
    }

    /** As {@link #log}, at warning level in logcat. */
    static void warn(String msg) {
        Log.w(TAG, msg);
        ShellLog.i(TAG, "WARN " + msg);
    }

    /** Device and app identification, once per process start. */
    static void logHeader(Context ctx, int attempt, int failedBoots) {
        try {
            String soc = Build.VERSION.SDK_INT >= 31 ? Build.SOC_MODEL : "?";
            log("device model=" + Build.MODEL + " maker=" + Build.MANUFACTURER
                + " soc=" + soc + " android=" + Build.VERSION.RELEASE
                + " api=" + Build.VERSION.SDK_INT);
            String version = "?";
            long code = 0;
            try {
                PackageInfo pi = ctx.getPackageManager().getPackageInfo(ctx.getPackageName(), 0);
                version = pi.versionName;
                code = pi.getLongVersionCode();
            } catch (Throwable t) {
                // keep the placeholders
            }
            log("app version=" + version + " code=" + code + " attempt=" + attempt
                + " failedBoots=" + failedBoots);
        } catch (Throwable t) {
            log("header failed: " + t);
        }
    }

    /** Screen size, current refresh rate and the modes the screen offers. */
    @SuppressWarnings("deprecation")  // getDefaultDisplay: the replacement needs Android 11
    static String describeDisplay(Activity activity) {
        try {
            Display d = activity.getWindowManager().getDefaultDisplay();
            Display.Mode mode = d.getMode();
            StringBuilder s = new StringBuilder();
            s.append(mode.getPhysicalWidth()).append('x').append(mode.getPhysicalHeight())
                .append(" @").append(String.format(Locale.US, "%.1f", d.getRefreshRate()))
                .append(" Hz modes=[");
            Display.Mode[] modes = d.getSupportedModes();
            for (int i = 0; i < modes.length; i++) {
                if (i > 0) {
                    s.append(", ");
                }
                s.append(modes[i].getPhysicalWidth()).append('x')
                    .append(modes[i].getPhysicalHeight()).append('@')
                    .append(String.format(Locale.US, "%.1f", modes[i].getRefreshRate()));
            }
            return s.append(']').toString();
        } catch (Throwable t) {
            return "unknown (" + t + ")";
        }
    }

    /**
     * Logs why the previous process of this app ended (Android 11+), and saves
     * the crash report Android kept for it, if any, next to the logs.
     */
    static void logLastExit(Context ctx, File filesDir) {
        File trace = filesDir == null ? null : new File(filesDir, EXIT_TRACE_FILE);
        if (trace != null) {
            trace.delete();  // belongs to an earlier exit
        }
        if (Build.VERSION.SDK_INT < 30) {
            log("last exit reason=unavailable (android<11)");
            return;
        }
        try {
            ActivityManager am = (ActivityManager) ctx.getSystemService(Context.ACTIVITY_SERVICE);
            List<ApplicationExitInfo> exits =
                am.getHistoricalProcessExitReasons(ctx.getPackageName(), 0, 1);
            if (exits == null || exits.isEmpty()) {
                log("last exit reason=none recorded");
                return;
            }
            ApplicationExitInfo e = exits.get(0);
            String when = new SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.US)
                .format(new Date(e.getTimestamp()));
            log("last exit reason=" + exitReasonName(e.getReason()) + " status=" + e.getStatus()
                + " at=" + when + " rss_kb=" + e.getRss() + " desc=" + e.getDescription());
            if (trace == null) {
                return;
            }
            try (InputStream in = e.getTraceInputStream()) {
                if (in == null) {
                    return;
                }
                long total = 0;
                byte[] chunk = new byte[64 * 1024];
                try (FileOutputStream out = new FileOutputStream(trace)) {
                    int n;
                    while ((n = in.read(chunk)) > 0) {
                        out.write(chunk, 0, n);
                        total += n;
                    }
                }
                log("last exit report saved: " + EXIT_TRACE_FILE + " (" + total + " bytes)");
            }
        } catch (Throwable t) {
            log("last exit reason=error (" + t + ")");
        }
    }

    // By number, not by constant: the newer ones do not exist on older Android.
    private static String exitReasonName(int reason) {
        final String[] names = {
            "UNKNOWN", "EXIT_SELF", "SIGNALED", "LOW_MEMORY", "CRASH", "CRASH_NATIVE", "ANR",
            "INITIALIZATION_FAILURE", "PERMISSION_CHANGE", "EXCESSIVE_RESOURCE_USAGE",
            "USER_REQUESTED", "USER_STOPPED", "DEPENDENCY_DIED", "OTHER", "FREEZER",
            "PACKAGE_STATE_CHANGE", "PACKAGE_UPDATED",
        };
        return reason >= 0 && reason < names.length ? names[reason] : Integer.toString(reason);
    }

    private static String thermalName(int status) {
        final String[] names = {
            "NONE", "LIGHT", "MODERATE", "SEVERE", "CRITICAL", "EMERGENCY", "SHUTDOWN",
        };
        return status >= 0 && status < names.length ? names[status] : Integer.toString(status);
    }

    /**
     * One "heat" line every 30 seconds while the game is in front, plus a line
     * whenever Android's thermal status changes. Runs on its own thread; the
     * cost is a few system calls per half minute.
     */
    static final class Heat {
        private static final long PERIOD_MS = 30_000;

        private final Context ctx;
        private final PowerManager power;
        private HandlerThread thread;
        private Handler handler;
        private PowerManager.OnThermalStatusChangedListener listener;

        private final Runnable tick = new Runnable() {
            @Override
            public void run() {
                log(line());
                if (handler != null) {
                    handler.postDelayed(this, PERIOD_MS);
                }
            }
        };

        Heat(Context ctx) {
            this.ctx = ctx.getApplicationContext();
            this.power = (PowerManager) ctx.getSystemService(Context.POWER_SERVICE);
        }

        void start() {
            try {
                thread = new HandlerThread("ge-diag");
                thread.start();
                handler = new Handler(thread.getLooper());
                if (power != null) {
                    listener = status -> log("heat status changed -> " + thermalName(status));
                    power.addThermalStatusListener(handler::post, listener);
                }
            } catch (Throwable t) {
                log("heat logging unavailable: " + t);
            }
        }

        /** Call when the game comes to the front. */
        void resume() {
            if (handler != null) {
                handler.removeCallbacks(tick);
                handler.post(tick);
            }
        }

        /** Call when the game leaves the front. */
        void pause() {
            if (handler != null) {
                handler.removeCallbacks(tick);
            }
        }

        void stop() {
            try {
                if (power != null && listener != null) {
                    power.removeThermalStatusListener(listener);
                }
                if (handler != null) {
                    handler.removeCallbacks(tick);
                }
                if (thread != null) {
                    thread.quitSafely();
                }
            } catch (Throwable t) {
                // best-effort
            }
            handler = null;
        }

        private String line() {
            String status = "?";
            String headroom = "?";
            try {
                if (power != null) {
                    status = thermalName(power.getCurrentThermalStatus());
                    if (Build.VERSION.SDK_INT >= 30) {
                        // 1.0 = the point where Android starts throttling hard.
                        float h = power.getThermalHeadroom(10);
                        headroom = Float.isNaN(h) ? "n/a" : String.format(Locale.US, "%.2f", h);
                    }
                }
            } catch (Throwable t) {
                // keep the placeholders
            }
            String battery = "?";
            try {
                Intent b = ctx.registerReceiver(null, new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
                if (b != null) {
                    int tenths = b.getIntExtra(BatteryManager.EXTRA_TEMPERATURE, Integer.MIN_VALUE);
                    int level = b.getIntExtra(BatteryManager.EXTRA_LEVEL, -1);
                    int scale = b.getIntExtra(BatteryManager.EXTRA_SCALE, 100);
                    int plugged = b.getIntExtra(BatteryManager.EXTRA_PLUGGED, 0);
                    battery = (tenths == Integer.MIN_VALUE
                                   ? "?" : String.format(Locale.US, "%.1f", tenths / 10.0))
                        + " batt=" + (level < 0 || scale <= 0 ? "?" : (level * 100 / scale) + "%")
                        + " plugged=" + (plugged != 0 ? 1 : 0);
                }
            } catch (Throwable t) {
                // keep the placeholder
            }
            return "heat status=" + status + " headroom=" + headroom + " battery_c=" + battery;
        }
    }
}
