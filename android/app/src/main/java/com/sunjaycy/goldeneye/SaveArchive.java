package com.sunjaycy.goldeneye;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.attribute.FileTime;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.Date;
import java.util.List;
import java.util.Locale;
import java.util.TimeZone;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;
import java.util.zip.ZipOutputStream;

/**
 * Saved games as one file that can leave the device and come back: for a
 * copy kept somewhere safe, and for moving progress from one install of the
 * app to another (Android keeps each install's files to itself).
 *
 * <p>The saved games are the players' folders under files/user: one folder
 * per player, named by the player's id (sixteen hex digits), with the game's
 * own save files inside. Nothing else under files/user is a saved game, and
 * nothing else goes into an export: not the settings, which can hold an
 * online name, and not the note of where the game's files are.
 *
 * <p>An export is a zip with a short note ({@link #NOTE_NAME}) and the
 * players' folders under "saves/". A file brought in comes from anywhere, so
 * it is checked before any of it is believed: it must carry the note, every
 * path in it must stay inside a player's folder, and it must be no bigger
 * than saved games ever are. One bad entry refuses the whole file.
 *
 * <p>Bringing one in replaces the saved games on the device. What was there
 * is moved aside, whole, into a dated folder, and the last few of those are
 * kept.
 *
 * <p>Plain java.io on purpose (no android.* imports) so it can be unit-tested
 * off-device.
 */
final class SaveArchive {
    /** The note inside an export that says it is one. */
    static final String NOTE_NAME = "grishenko-saves.txt";
    /** The export format this version writes and reads. */
    static final int FORMAT = 1;
    /** Where the players' folders sit inside an export. */
    private static final String SAVES = "saves/";

    /** More files than this is not a set of saved games. */
    static final int MOST_FILES = 400;
    /** Nor is a single file larger than this. */
    static final long MOST_BYTES_A_FILE = 4L << 20;
    /** Nor more than this in all. */
    static final long MOST_BYTES = 32L << 20;
    /** How many replaced sets of saved games are kept. */
    static final int KEEP_REPLACED = 3;

    private static final int LONGEST_PATH = 240;

    private SaveArchive() {}

    /** The file is not an export of saved games, or not one this version can take. */
    static final class NotOurs extends IOException {
        NotOurs(String why) {
            super(why);
        }
    }

    /**
     * The export is good as far as it was read, but this device could not
     * write what it holds (no room, or no place to write to).
     */
    static final class CouldNotWrite extends IOException {
        CouldNotWrite(String why) {
            super(why);
        }
    }

    /** There is more saved here than an export may hold: none would take it back. */
    static final class TooMuch extends IOException {
        TooMuch(String why) {
            super(why);
        }
    }

    /** How much is saved, and when it last changed. */
    static final class Summary {
        final int files;
        final long bytes;
        /** When the newest file was last changed; 0 if there are none. */
        final long newestMillis;

        Summary(int files, long bytes, long newestMillis) {
            this.files = files;
            this.bytes = bytes;
            this.newestMillis = newestMillis;
        }

        boolean isEmpty() {
            return files == 0;
        }
    }

    /** A player's folder: the player's id, sixteen hex digits. */
    static boolean isPlayerFolder(String name) {
        if (name == null || name.length() != 16) {
            return false;
        }
        for (int i = 0; i < 16; i++) {
            if (Character.digit(name.charAt(i), 16) < 0) {
                return false;
            }
        }
        return true;
    }

    /** The saved games under this user folder. */
    static Summary summary(File userDir) {
        int files = 0;
        long bytes = 0;
        long newest = 0;
        for (String path : list(userDir)) {
            File f = new File(userDir, path);
            files++;
            bytes += f.length();
            newest = Math.max(newest, f.lastModified());
        }
        return new Summary(files, bytes, newest);
    }

    /** The name an export made at this moment is given. */
    static String fileName(long nowMillis, TimeZone zone) {
        SimpleDateFormat stamp = new SimpleDateFormat("yyyy-MM-dd HHmm", Locale.US);
        stamp.setTimeZone(zone);
        return "GoldenEye 007 saves " + stamp.format(new Date(nowMillis)) + ".zip";
    }

    // --- export -------------------------------------------------------------

    /**
     * Writes the saved games under userDir to out as an export, and says what
     * went in. With nothing saved, nothing at all is written. Nor is anything
     * written when there is more than an export may hold ({@link TooMuch}):
     * bringing it back in would be refused on every device.
     */
    static Summary write(File userDir, OutputStream out, long nowMillis) throws IOException {
        List<String> paths = list(userDir);
        if (paths.isEmpty()) {
            return new Summary(0, 0, 0);
        }
        if (paths.size() > MOST_FILES) {
            throw new TooMuch("more files than an export may hold");
        }
        long inAll = 0;
        for (String path : paths) {
            long length = new File(userDir, path).length();
            inAll += length;
            if (length > MOST_BYTES_A_FILE || inAll > MOST_BYTES) {
                throw new TooMuch("larger than an export may hold");
            }
        }
        int files = 0;
        long bytes = 0;
        long newest = 0;
        ZipOutputStream zip = new ZipOutputStream(out);
        ZipEntry note = new ZipEntry(NOTE_NAME);
        note.setLastModifiedTime(FileTime.fromMillis(nowMillis));
        zip.putNextEntry(note);
        zip.write(("format " + FORMAT + "\nfiles " + paths.size() + "\n")
                      .getBytes(StandardCharsets.UTF_8));
        zip.closeEntry();
        byte[] block = new byte[8192];
        for (String path : paths) {
            File f = new File(userDir, path);
            ZipEntry entry = new ZipEntry(SAVES + path);
            entry.setLastModifiedTime(FileTime.fromMillis(f.lastModified()));
            zip.putNextEntry(entry);
            try (InputStream in = new FileInputStream(f)) {
                for (int n = in.read(block); n > 0; n = in.read(block)) {
                    zip.write(block, 0, n);
                    bytes += n;
                }
            }
            zip.closeEntry();
            files++;
            newest = Math.max(newest, f.lastModified());
        }
        zip.finish();
        zip.flush();
        return new Summary(files, bytes, newest);
    }

    // --- import: reading the file -------------------------------------------

    /**
     * Checks the export read from in and unpacks its saved games into
     * stagingDir, which is emptied first. Nothing outside stagingDir is
     * touched. If the file is refused, stagingDir is left empty. A file that
     * is not an export, or cannot be read, is {@link NotOurs}; a device that
     * cannot write what a good export holds is {@link CouldNotWrite}.
     */
    static Summary unpack(InputStream in, File stagingDir) throws IOException {
        clear(stagingDir);
        try {
            Summary s = unpackChecked(in, stagingDir);
            return s;
        } catch (IOException | RuntimeException e) {
            clear(stagingDir);
            if (e instanceof NotOurs) {
                throw (NotOurs) e;
            }
            if (e instanceof CouldNotWrite) {
                throw (CouldNotWrite) e;
            }
            // A zip that breaks off, or is no zip: to the player the same thing.
            throw new NotOurs("the file could not be read as an export: " + e.getMessage());
        }
    }

    private static Summary unpackChecked(InputStream in, File stagingDir) throws IOException {
        boolean noted = false;
        int files = 0;
        long bytes = 0;
        long newest = 0;
        // What is in the file and is not a saved game. It is left where it is,
        // but the zip reader unpacks an entry in full to get past it, so it is
        // read past here, with a limit.
        int others = 0;
        long otherBytes = 0;
        byte[] block = new byte[8192];
        try (ZipInputStream zip = new ZipInputStream(in)) {
            for (ZipEntry entry = zip.getNextEntry(); entry != null; entry = zip.getNextEntry()) {
                String name = entry.getName();
                if (NOTE_NAME.equals(name)) {
                    checkNote(readSmall(zip));
                    noted = true;
                    otherBytes = passOver(zip, block, otherBytes);
                    continue;
                }
                if (!name.startsWith(SAVES) || entry.isDirectory()) {
                    if (++others > MOST_FILES) {
                        throw new NotOurs("holds more than an export ever does");
                    }
                    otherBytes = passOver(zip, block, otherBytes);
                    continue;
                }
                String path = checkedPath(name.substring(SAVES.length()));
                if (++files > MOST_FILES) {
                    throw new NotOurs("more files than saved games ever have");
                }
                File target = new File(stagingDir, path);
                File parent = target.getParentFile();
                if (!parent.isDirectory() && !parent.mkdirs()) {
                    throw new CouldNotWrite("could not make " + parent);
                }
                long size = 0;
                OutputStream out;
                try {
                    out = new FileOutputStream(target);
                } catch (IOException e) {
                    throw new CouldNotWrite("could not make " + target + ": " + e.getMessage());
                }
                try {
                    // Reading is the file's to get wrong; writing is the device's.
                    for (int n = zip.read(block); n > 0; n = zip.read(block)) {
                        size += n;
                        bytes += n;
                        if (size > MOST_BYTES_A_FILE || bytes > MOST_BYTES) {
                            throw new NotOurs("larger than saved games ever are");
                        }
                        try {
                            out.write(block, 0, n);
                        } catch (IOException e) {
                            throw new CouldNotWrite("could not write " + target + ": "
                                                    + e.getMessage());
                        }
                    }
                } finally {
                    try {
                        out.close();
                    } catch (IOException e) {
                        throw new CouldNotWrite("could not finish " + target + ": "
                                                + e.getMessage());
                    }
                }
                FileTime changed = entry.getLastModifiedTime();
                if (changed != null && changed.toMillis() > 0) {
                    target.setLastModified(changed.toMillis());
                    newest = Math.max(newest, changed.toMillis());
                }
            }
        }
        if (!noted) {
            throw new NotOurs("not an export made by this app");
        }
        if (files == 0) {
            throw new NotOurs("the export holds no saved games");
        }
        return new Summary(files, bytes, newest);
    }

    /**
     * Reads to the end of the entry the zip is at, adding to soFar what it
     * held, and refuses the file once that is more than any export holds.
     */
    private static long passOver(InputStream zip, byte[] block, long soFar) throws IOException {
        for (int n = zip.read(block); n > 0; n = zip.read(block)) {
            soFar += n;
            if (soFar > MOST_BYTES) {
                throw new NotOurs("holds more than an export ever does");
            }
        }
        return soFar;
    }

    private static String readSmall(InputStream in) throws IOException {
        byte[] text = new byte[512];
        int have = 0;
        for (int n = in.read(text, 0, text.length); n > 0 && have < text.length;
             n = in.read(text, have, text.length - have)) {
            have += n;
        }
        return new String(text, 0, have, StandardCharsets.UTF_8);
    }

    private static void checkNote(String note) throws NotOurs {
        for (String line : note.split("\n")) {
            line = line.trim();
            if (line.startsWith("format ")) {
                if (line.equals("format " + FORMAT)) {
                    return;
                }
                throw new NotOurs("made by a newer version of the app (" + line + ")");
            }
        }
        throw new NotOurs("the export's note does not say what format it is");
    }

    /**
     * The path of a saved game inside an export, as it may be written under a
     * folder: parts joined by "/", the first a player's folder, none of them
     * empty, "." or "..", and no character that could mean another folder or
     * another drive.
     */
    private static String checkedPath(String path) throws NotOurs {
        if (path.isEmpty() || path.length() > LONGEST_PATH) {
            throw new NotOurs("a path in the export is empty or too long");
        }
        String[] parts = path.split("/", -1);
        if (parts.length < 2 || !isPlayerFolder(parts[0])) {
            throw new NotOurs("the export holds something that is not in a player's folder");
        }
        for (String part : parts) {
            if (part.isEmpty() || part.equals(".") || part.equals("..")) {
                throw new NotOurs("a path in the export leads outside the saved games");
            }
            for (int i = 0; i < part.length(); i++) {
                char c = part.charAt(i);
                if (c < 0x20 || c == 0x7F || c == '\\' || c == ':' || c == '/') {
                    throw new NotOurs("a path in the export has a character no save file has");
                }
            }
        }
        return path;
    }

    // --- import: putting it in place ----------------------------------------

    /**
     * Makes the saved games unpacked in stagingDir the ones under userDir. The
     * saved games that were under userDir are moved, whole, to a new dated
     * folder in replacedDir, which is returned (null if there were none), and
     * only the newest {@link #KEEP_REPLACED} of those folders are kept.
     * Everything else under userDir stays as it is.
     *
     * <p>All three folders must be on the same storage: things are moved, not
     * copied. If a move fails part of the way, what was moved is moved back.
     */
    static File swapIn(File userDir, File stagingDir, File replacedDir, long nowMillis)
            throws IOException {
        List<String> incoming = playerFolders(stagingDir);
        if (incoming.isEmpty() || list(stagingDir).isEmpty()) {
            throw new IOException("nothing was unpacked to bring in");
        }
        if (!userDir.isDirectory() && !userDir.mkdirs()) {
            throw new IOException("could not make " + userDir);
        }

        List<String> current = playerFolders(userDir);
        File kept = null;
        if (!current.isEmpty()) {
            kept = freshFolder(replacedDir, nowMillis);
            List<String> moved = new ArrayList<>();
            for (String name : current) {
                if (new File(userDir, name).renameTo(new File(kept, name))) {
                    moved.add(name);
                    continue;
                }
                for (String back : moved) {
                    new File(kept, back).renameTo(new File(userDir, back));
                }
                kept.delete();
                throw new IOException("could not move the saved games aside");
            }
        }

        List<String> placed = new ArrayList<>();
        for (String name : incoming) {
            if (new File(stagingDir, name).renameTo(new File(userDir, name))) {
                placed.add(name);
                continue;
            }
            // Put everything back as it was.
            for (String back : placed) {
                new File(userDir, back).renameTo(new File(stagingDir, back));
            }
            if (kept != null) {
                for (String back : current) {
                    new File(kept, back).renameTo(new File(userDir, back));
                }
                kept.delete();
            }
            throw new IOException("could not move the imported saved games into place");
        }
        clear(stagingDir);
        prune(replacedDir, KEEP_REPLACED, kept);
        return kept;
    }

    /** A new, empty folder in dir named for this moment. */
    private static File freshFolder(File dir, long nowMillis) throws IOException {
        if (!dir.isDirectory() && !dir.mkdirs()) {
            throw new IOException("could not make " + dir);
        }
        SimpleDateFormat stamp = new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US);
        stamp.setTimeZone(TimeZone.getTimeZone("UTC"));
        String base = stamp.format(new Date(nowMillis));
        for (int n = 0; n < 100; n++) {
            // Names sort by time: a second import in the same second sorts after the first.
            File f = new File(dir, n == 0 ? base : base + "-" + (n < 10 ? "0" : "") + n);
            if (f.mkdir()) {
                return f;
            }
        }
        throw new IOException("could not make a folder in " + dir);
    }

    /**
     * Deletes all but the newest keep folders of dir (they sort by name).
     * spare, if there is one, is always among those kept: a folder made a
     * moment ago sorts first when the device's clock has been set back.
     */
    static void prune(File dir, int keep, File spare) {
        String[] names = dir.list();
        if (names == null) {
            return;
        }
        Arrays.sort(names);
        List<String> older = new ArrayList<>();
        boolean spared = false;
        for (String name : names) {
            if (spare != null && name.equals(spare.getName())) {
                spared = true;
            } else {
                older.add(name);
            }
        }
        int keepOlder = spared ? keep - 1 : keep;
        for (int i = 0; i < older.size() - keepOlder; i++) {
            deleteTree(new File(dir, older.get(i)));
        }
    }

    // --- the files ----------------------------------------------------------

    /** The players' folders directly under dir, sorted. */
    private static List<String> playerFolders(File dir) {
        List<String> found = new ArrayList<>();
        String[] names = dir.list();
        if (names != null) {
            for (String name : names) {
                if (isPlayerFolder(name) && new File(dir, name).isDirectory()) {
                    found.add(name);
                }
            }
        }
        Collections.sort(found);
        return found;
    }

    /** Every file in the players' folders under dir, as "player/…/name", sorted. */
    private static List<String> list(File dir) {
        List<String> found = new ArrayList<>();
        for (String player : playerFolders(dir)) {
            collect(new File(dir, player), player, found, 0);
        }
        Collections.sort(found);
        return found;
    }

    private static void collect(File dir, String path, List<String> found, int depth) {
        String[] names = dir.list();
        if (names == null || depth > 16) {
            return;
        }
        for (String name : names) {
            File f = new File(dir, name);
            if (f.isDirectory()) {
                collect(f, path + "/" + name, found, depth + 1);
            } else if (f.isFile()) {
                found.add(path + "/" + name);
            }
        }
    }

    /** Throws away what was unpacked into stagingDir and not brought in. */
    static void discard(File stagingDir) {
        clear(stagingDir);
    }

    /** Empties dir (it may not exist yet). */
    private static void clear(File dir) {
        String[] names = dir.list();
        if (names == null) {
            return;
        }
        for (String name : names) {
            deleteTree(new File(dir, name));
        }
    }

    private static void deleteTree(File f) {
        File[] inside = f.listFiles();
        if (inside != null) {
            for (File child : inside) {
                deleteTree(child);
            }
        }
        f.delete();
    }
}
