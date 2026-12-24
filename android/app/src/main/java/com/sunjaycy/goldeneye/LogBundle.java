package com.sunjaycy.goldeneye;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.FileReader;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

/**
 * Keeps the previous session's logs instead of deleting them.
 *
 * <p>Each launch needs a fresh ge.log (the boot watchdog reads it for this
 * process's frame markers). That used to be a plain delete, so the log of a
 * crash, of a stalled boot, or of "that session where the sound was bad" was
 * gone the moment the app was started again. Now the old log is set aside and
 * zipped, together with the shell log and the settings files, into a folder
 * that a file manager or a USB cable can reach.
 *
 * <p>Sessions that reached gameplay ("played") and starts that never did
 * ("noboot") are pruned separately, so a run of stalled starts cannot push out
 * the last real session.
 *
 * <p>Plain java.io on purpose (no android.* imports) so it can be unit-tested
 * off-device.
 */
final class LogBundle {
    /** Bundles kept of each kind (played / noboot). */
    static final int KEEP_PER_KIND = 5;

    /** Same threshold the boot watchdog uses for "the game is really running". */
    private static final int RENDER_THRESHOLD = 65;
    private static final String MARKER = "rendered#";
    private static final String PREFIX = "goldeneyes-";
    /** The runtime keeps up to this many rotated parts (ge.1.log ... ge.N.log). */
    private static final int MAX_ROTATED = 20;

    private LogBundle() {}

    /**
     * Moves ge.log to ge.prev.log (and its newest rotated part, ge.1.log, to
     * ge.prev.1.log), replacing what was there, and clears older rotated parts.
     * Returns false if there was no ge.log.
     */
    static boolean stashPrevious(File filesDir) {
        try {
            File log = new File(filesDir, "ge.log");
            if (!log.isFile()) {
                return false;
            }
            File prev = new File(filesDir, "ge.prev.log");
            File prevPart = new File(filesDir, "ge.prev.1.log");
            prev.delete();
            prevPart.delete();
            boolean moved = log.renameTo(prev);
            if (!moved) {
                // Keep the old behaviour as a last resort: the watchdog needs a fresh log.
                log.delete();
            }
            File part = new File(filesDir, "ge.1.log");
            if (part.isFile() && !part.renameTo(prevPart)) {
                part.delete();
            }
            for (int i = 2; i <= MAX_ROTATED; i++) {
                new File(filesDir, "ge." + i + ".log").delete();
            }
            return moved;
        } catch (Throwable t) {
            return false;
        }
    }

    /** True if the log shows a live render loop (a "rendered#N" marker with N >= 65). */
    static boolean reachedGameplay(File log) {
        if (log == null || !log.isFile()) {
            return false;
        }
        try (BufferedReader r = new BufferedReader(new FileReader(log))) {
            String line;
            while ((line = r.readLine()) != null) {
                int idx = line.indexOf(MARKER);
                if (idx < 0) {
                    continue;
                }
                int j = idx + MARKER.length();
                int n = 0;
                while (j < line.length() && Character.isDigit(line.charAt(j)) && n < 1000000) {
                    n = n * 10 + (line.charAt(j) - '0');
                    j++;
                }
                if (n >= RENDER_THRESHOLD) {
                    return true;
                }
            }
        } catch (Throwable t) {
            // unreadable: treat as not reached
        }
        return false;
    }

    /**
     * Zips the stashed log with the shell log and settings files into
     * {@code preferredOutDir}, or into {@code fallbackOutDir} if that cannot be
     * written. Returns the zip, or null if there was no stashed log or neither
     * folder could be written.
     */
    static File write(File filesDir, File preferredOutDir, File fallbackOutDir, String stamp) {
        File prev = new File(filesDir, "ge.prev.log");
        if (!prev.isFile()) {
            return null;
        }
        String kind = (reachedGameplay(prev) || reachedGameplay(new File(filesDir, "ge.prev.1.log")))
            ? "played" : "noboot";
        String name = PREFIX + stamp + "-" + kind + ".zip";
        String[] entries = {
            "ge.prev.log", "ge.prev.1.log", "shell.log", "shell.1.log",
            "user/ge.toml", "user/ge_cvars.txt", "last-exit-trace.bin",
        };
        File zip = writeZip(filesDir, entries, preferredOutDir, name);
        if (zip == null) {
            zip = writeZip(filesDir, entries, fallbackOutDir, name);
        }
        return zip;
    }

    private static File writeZip(File filesDir, String[] entries, File outDir, String name) {
        if (outDir == null) {
            return null;
        }
        File tmp = new File(outDir, name + ".tmp");
        try {
            if (!outDir.isDirectory() && !outDir.mkdirs() && !outDir.isDirectory()) {
                return null;
            }
            byte[] chunk = new byte[64 * 1024];
            try (ZipOutputStream out = new ZipOutputStream(new FileOutputStream(tmp))) {
                for (String entry : entries) {
                    File src = new File(filesDir, entry);
                    if (!src.isFile()) {
                        continue;
                    }
                    out.putNextEntry(new ZipEntry(entry));
                    try (FileInputStream in = new FileInputStream(src)) {
                        int n;
                        while ((n = in.read(chunk)) > 0) {
                            out.write(chunk, 0, n);
                        }
                    }
                    out.closeEntry();
                }
            }
            File zip = new File(outDir, name);
            zip.delete();
            if (tmp.renameTo(zip)) {
                return zip;
            }
        } catch (Throwable t) {
            // fall through to cleanup
        }
        tmp.delete();
        return null;
    }

    /** Keeps the newest {@link #KEEP_PER_KIND} bundles of each kind and clears half-written ones. */
    static void prune(File outDir) {
        try {
            String[] names = outDir == null ? null : outDir.list();
            if (names == null) {
                return;
            }
            List<String> played = new ArrayList<>();
            List<String> noboot = new ArrayList<>();
            for (String n : names) {
                if (!n.startsWith(PREFIX)) {
                    continue;
                }
                if (n.endsWith(".zip.tmp")) {
                    new File(outDir, n).delete();
                } else if (n.endsWith("-played.zip")) {
                    played.add(n);
                } else if (n.endsWith("-noboot.zip")) {
                    noboot.add(n);
                }
            }
            pruneKind(outDir, played);
            pruneKind(outDir, noboot);
        } catch (Throwable t) {
            // best-effort
        }
    }

    private static void pruneKind(File outDir, List<String> names) {
        // The timestamp in the name sorts oldest first.
        Collections.sort(names);
        for (int i = 0; i < names.size() - KEEP_PER_KIND; i++) {
            new File(outDir, names.get(i)).delete();
        }
    }
}
