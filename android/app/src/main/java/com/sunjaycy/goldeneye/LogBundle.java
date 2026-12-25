package com.sunjaycy.goldeneye;

import java.io.BufferedInputStream;
import java.io.BufferedReader;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.FileReader;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.Locale;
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
 * <p>A bundle is made to be passed on, so the text in it never says who the
 * player is online or where they play: see {@link #hide}.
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
    private static final String PREFIX = "grishenko-";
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

    // ---- the bundle made to be shared ----------------------------------------

    /** Settings that say who the player is online and where they play. */
    private static final String[] PRIVATE_KEYS = {
        "ge_username", "ge_online_server", "ge_online_port",
    };
    /** Of those, the ones whose values are also looked for wherever else they appear. */
    private static final String[] SEARCHED_KEYS = {"ge_username", "ge_online_server"};
    /** Values shorter than this are not looked for: hiding every "ab" hides nothing. */
    private static final int SHORTEST_SEARCHED = 3;
    static final String HIDDEN = "(hidden)";
    private static final String SHARED_SUFFIX = "-shared.zip";

    /**
     * Zips this session's logs and the last one's, with the settings, into
     * {@code outDir} for the player to send to someone. As in every bundle,
     * what says who they are online is hidden: a line that names one of
     * {@link #PRIVATE_KEYS} is cut off after the name, and the values those
     * settings have or had are hidden wherever else they appear. Unlike the
     * bundle kept at each start, this one leaves the crash trace out: it is
     * memory, which cannot be searched for a name. Any earlier shared bundle
     * in the folder is removed. Returns the zip, or null if there are no logs
     * or the folder cannot be written.
     */
    static File writeForSharing(File filesDir, File outDir, String stamp) {
        String[] entries = {
            "ge.log", "ge.1.log", "ge.prev.log", "ge.prev.1.log", "shell.log", "shell.1.log",
            "user/ge.toml", "user/ge_cvars.txt",
        };
        boolean anyLog = false;
        for (String log : new String[] {"ge.log", "ge.prev.log", "shell.log"}) {
            anyLog |= new File(filesDir, log).isFile();
        }
        if (!anyLog || outDir == null) {
            return null;
        }
        String[] old = outDir.list();
        if (old != null) {
            for (String n : old) {
                if (n.startsWith(PREFIX)
                        && (n.endsWith(SHARED_SUFFIX) || n.endsWith(SHARED_SUFFIX + ".tmp"))) {
                    new File(outDir, n).delete();
                }
            }
        }
        return writeZip(filesDir, entries, outDir, PREFIX + stamp + SHARED_SUFFIX);
    }

    /**
     * Adds to {@code values} every value a line of {@code file} gives one of
     * {@link #SEARCHED_KEYS}: "name = value", "name=value", and both sides of
     * "name: old -> new".
     */
    private static void collectPrivateValues(File file, List<String> values) {
        if (!file.isFile()) {
            return;
        }
        try (BufferedReader r = new BufferedReader(new InputStreamReader(
                new FileInputStream(file), StandardCharsets.UTF_8))) {
            String line;
            while ((line = r.readLine()) != null) {
                for (String key : SEARCHED_KEYS) {
                    int at = line.indexOf(key);
                    if (at < 0) {
                        continue;
                    }
                    for (String part : line.substring(at + key.length()).split("->")) {
                        for (String value : spellings(part)) {
                            if (value.length() >= SHORTEST_SEARCHED && !values.contains(value)) {
                                values.add(value);
                            }
                        }
                    }
                }
            }
        } catch (Throwable t) {
            // unreadable: nothing learned from it
        }
    }

    /**
     * The value one side of a settings line gives, in each spelling a log may
     * have it in: without its quotes, the spaces around it or a note after a
     * '#', and, for a "name:port", the name on its own as well (a server that
     * cannot be found is logged by name alone).
     */
    static List<String> spellings(String part) {
        String value = part.trim();
        while (!value.isEmpty() && ":= ".indexOf(value.charAt(0)) >= 0) {
            value = value.substring(1);
        }
        value = value.trim();
        if (value.startsWith("\"")) {
            // Up to the quote that closes it; a backslash keeps the next character.
            StringBuilder inner = new StringBuilder();
            for (int i = 1; i < value.length(); i++) {
                char c = value.charAt(i);
                if (c == '\\' && i + 1 < value.length()) {
                    inner.append(value.charAt(++i));
                } else if (c == '"') {
                    break;
                } else {
                    inner.append(c);
                }
            }
            value = inner.toString();
        } else {
            int note = value.indexOf('#');
            if (note >= 0) {
                value = value.substring(0, note);
            }
        }
        value = value.trim();
        List<String> found = new ArrayList<>();
        if (!value.isEmpty()) {
            found.add(value);
        }
        int colon = value.lastIndexOf(':');
        if (colon > 0) {
            String name = value.substring(0, colon).trim();
            if (!name.isEmpty()) {
                found.add(name);
            }
        }
        return found;
    }

    /**
     * One line as it may be shared: cut off after the name of a private
     * setting, and with each of {@code values} replaced wherever it stands
     * as a word of its own, in any mix of capitals.
     */
    static String hide(String line, List<String> values) {
        String out = line;
        for (String key : PRIVATE_KEYS) {
            int at = out.indexOf(key);
            if (at >= 0) {
                out = out.substring(0, at + key.length()) + " " + HIDDEN;
                break;
            }
        }
        for (String value : values) {
            if (value.isEmpty()) {
                continue;
            }
            String lower = out.toLowerCase(Locale.ROOT);
            String find = value.toLowerCase(Locale.ROOT);
            // Lower-casing can change a string's length in a few alphabets; then
            // positions would not line up, so only the exact spelling is hidden.
            if (lower.length() != out.length() || find.length() != value.length()) {
                out = out.replace(value, HIDDEN);
                continue;
            }
            StringBuilder b = new StringBuilder();
            int copied = 0;
            int at = lower.indexOf(find);
            while (at >= 0) {
                int end = at + find.length();
                if (standsAlone(out, at, end)) {
                    b.append(out, copied, at).append(HIDDEN);
                    copied = end;
                    at = lower.indexOf(find, end);
                } else {
                    at = lower.indexOf(find, at + 1);
                }
            }
            out = b.append(out, copied, out.length()).toString();
        }
        return out;
    }

    /**
     * Whether {@code text[from, to)} is a word or number of its own and not a
     * piece of a longer one: "game" in "gamepad" is not a player called Game.
     * An underscore does not join it to its neighbour, so a name inside
     * "profile_name.dat" is still found.
     */
    private static boolean standsAlone(String text, int from, int to) {
        return (from == 0 || !Character.isLetterOrDigit(text.charAt(from - 1)))
                && (to == text.length() || !Character.isLetterOrDigit(text.charAt(to)));
    }

    /** Logs and settings are text; the crash trace is not, and is packed as it is. */
    private static boolean isText(String entry) {
        return !entry.endsWith(".bin");
    }

    /**
     * Copies a text file a line at a time, with what is private hidden (see
     * {@link #hide}). A line with nothing to hide is copied byte for byte, and
     * a changed line keeps the line end it had.
     */
    private static void copyHiding(File src, OutputStream out, List<String> values)
            throws IOException {
        try (InputStream in = new BufferedInputStream(new FileInputStream(src), 64 * 1024)) {
            ByteArrayOutputStream line = new ByteArrayOutputStream(512);
            int c;
            while ((c = in.read()) >= 0) {
                line.write(c);
                if (c == '\n') {
                    writeHiding(line.toByteArray(), out, values);
                    line.reset();
                }
            }
            if (line.size() > 0) {
                writeHiding(line.toByteArray(), out, values);
            }
        }
    }

    private static void writeHiding(byte[] line, OutputStream out, List<String> values)
            throws IOException {
        int end = line.length;
        while (end > 0 && (line[end - 1] == '\n' || line[end - 1] == '\r')) {
            end--;
        }
        String text = new String(line, 0, end, StandardCharsets.UTF_8);
        String shown = hide(text, values);
        if (shown.equals(text)) {
            out.write(line);
        } else {
            out.write(shown.getBytes(StandardCharsets.UTF_8));
            out.write(line, end, line.length - end);
        }
    }

    /**
     * Zips those of {@code entries} that exist under {@code filesDir} into
     * {@code outDir/name}, the text ones with the player's online name and
     * server hidden. Null if the folder cannot be written.
     */
    private static File writeZip(File filesDir, String[] entries, File outDir, String name) {
        if (outDir == null) {
            return null;
        }
        File tmp = new File(outDir, name + ".tmp");
        try {
            if (!outDir.isDirectory() && !outDir.mkdirs() && !outDir.isDirectory()) {
                return null;
            }
            List<String> values = new ArrayList<>();
            for (String entry : entries) {
                if (isText(entry)) {
                    collectPrivateValues(new File(filesDir, entry), values);
                }
            }
            byte[] chunk = new byte[64 * 1024];
            try (ZipOutputStream out = new ZipOutputStream(new FileOutputStream(tmp))) {
                for (String entry : entries) {
                    File src = new File(filesDir, entry);
                    if (!src.isFile()) {
                        continue;
                    }
                    out.putNextEntry(new ZipEntry(entry));
                    if (isText(entry)) {
                        copyHiding(src, out, values);
                    } else {
                        try (FileInputStream in = new FileInputStream(src)) {
                            int n;
                            while ((n = in.read(chunk)) > 0) {
                                out.write(chunk, 0, n);
                            }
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
