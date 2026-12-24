package com.sunjaycy.goldeneye;

import java.io.File;
import java.io.FileOutputStream;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;

/**
 * A small text log for the Java side of the app (boot attempts, watchdog
 * decisions, restarts, heat, screen changes), kept next to the game's ge.log.
 *
 * <p>The native runtime writes ge.log, but the Java shell only wrote to logcat,
 * which is gone by the time anyone asks what happened. This file survives, and
 * the log bundle picks it up.
 *
 * <p>Plain java.io on purpose (no android.* imports) so it can be unit-tested
 * off-device. Logging must never break the app: every failure is swallowed.
 */
final class ShellLog {
    /** shell.log is moved to shell.1.log (one backup) when it reaches this size. */
    static final long MAX_BYTES = 256 * 1024;

    private static final String NAME = "shell.log";
    private static final String BACKUP = "shell.1.log";

    private static File dir;
    private static final SimpleDateFormat STAMP =
        new SimpleDateFormat("yyyy-MM-dd HH:mm:ss.SSS", Locale.US);

    private ShellLog() {}

    /** Sets the folder to write in. Until this is called, {@link #i} does nothing. */
    static synchronized void init(File directory) {
        dir = directory;
    }

    /** Appends one line: {@code yyyy-MM-dd HH:mm:ss.SSS <tag> <msg>}. */
    static synchronized void i(String tag, String msg) {
        if (dir == null) {
            return;
        }
        try {
            File log = new File(dir, NAME);
            if (log.length() >= MAX_BYTES) {
                File backup = new File(dir, BACKUP);
                backup.delete();
                log.renameTo(backup);
            }
            String text = msg == null ? "null" : msg.replace("\r", "").replace("\n", " | ");
            String line = STAMP.format(new Date()) + " " + tag + " " + text + "\n";
            try (FileOutputStream out = new FileOutputStream(log, true)) {
                out.write(line.getBytes(StandardCharsets.UTF_8));
            }
        } catch (Throwable t) {
            // best-effort
        }
    }
}
