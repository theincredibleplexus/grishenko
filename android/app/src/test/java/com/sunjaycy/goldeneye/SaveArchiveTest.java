package com.sunjaycy.goldeneye;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;
import static org.junit.Assert.fail;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Set;
import java.util.TimeZone;
import java.util.TreeSet;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;
import java.util.zip.ZipOutputStream;
import org.junit.Before;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

public class SaveArchiveTest {
    @Rule public TemporaryFolder tmp = new TemporaryFolder();

    private static final String PLAYER = "B13EBABEBABEBABE";
    private static final String SAVE = PLAYER + "/584108A9/00000001/beansave.dat/beansave.dat";
    private static final String PICTURE = PLAYER + "/584108A9/00000001/beansave.dat/__thumbnail.png";
    private static final String HEADER = PLAYER + "/584108A9/Headers/00000001/beansave.dat.header";
    private static final long NOW = 1798192080000L;

    private File user;
    private File staging;
    private File replaced;

    @Before
    public void setUp() throws Exception {
        user = tmp.newFolder("files", "user");
        staging = new File(tmp.getRoot(), "files/saves-incoming");
        replaced = new File(tmp.getRoot(), "files/saves-replaced");
    }

    private static void write(File f, byte[] bytes) throws Exception {
        f.getParentFile().mkdirs();
        Files.write(f.toPath(), bytes);
    }

    private static void write(File f, String text) throws Exception {
        write(f, text.getBytes(StandardCharsets.UTF_8));
    }

    private static byte[] read(File f) throws Exception {
        return Files.readAllBytes(f.toPath());
    }

    private void aSavedGame(String marker) throws Exception {
        write(new File(user, SAVE), ("save " + marker).getBytes(StandardCharsets.UTF_8));
        write(new File(user, PICTURE), new byte[] {(byte) 0x89, 'P', 'N', 'G', 0, 1, 2});
        write(new File(user, HEADER), "header " + marker);
        // What sits beside the saved games and is not one of them.
        write(new File(user, "ge.toml"), "online_name = \"somebody\"\n");
        write(new File(user, "ge_game_path.txt"), "/storage/somewhere\n");
    }

    private byte[] exported() throws Exception {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        SaveArchive.write(user, out, NOW);
        return out.toByteArray();
    }

    private static Set<String> names(byte[] zip) throws Exception {
        Set<String> names = new TreeSet<>();
        try (ZipInputStream in = new ZipInputStream(new ByteArrayInputStream(zip))) {
            for (ZipEntry e = in.getNextEntry(); e != null; e = in.getNextEntry()) {
                names.add(e.getName());
            }
        }
        return names;
    }

    /** A zip with these entries (name, text, name, text ...). */
    private static byte[] zipOf(String... namesAndTexts) throws Exception {
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        try (ZipOutputStream out = new ZipOutputStream(bytes)) {
            for (int i = 0; i < namesAndTexts.length; i += 2) {
                out.putNextEntry(new ZipEntry(namesAndTexts[i]));
                out.write(namesAndTexts[i + 1].getBytes(StandardCharsets.UTF_8));
                out.closeEntry();
            }
        }
        return bytes.toByteArray();
    }

    private static final String NOTE = SaveArchive.NOTE_NAME;
    private static final String NOTE_TEXT = "format 1\n";

    private void refused(byte[] zip) throws Exception {
        try {
            SaveArchive.unpack(new ByteArrayInputStream(zip), staging);
            fail("the file was taken");
        } catch (SaveArchive.NotOurs expected) {
            // And nothing of it is left lying about.
            String[] left = staging.list();
            assertTrue(left == null || left.length == 0);
        }
    }

    // --- what counts as a saved game ----------------------------------------

    @Test
    public void aPlayersFolderIsSixteenHexDigits() {
        assertTrue(SaveArchive.isPlayerFolder("B13EBABEBABEBABE"));
        assertTrue(SaveArchive.isPlayerFolder("0123456789abcdef"));
        assertFalse(SaveArchive.isPlayerFolder("B13EBABEBABEBAB"));
        assertFalse(SaveArchive.isPlayerFolder("B13EBABEBABEBABE0"));
        assertFalse(SaveArchive.isPlayerFolder("B13EBABEBABEBABG"));
        assertFalse(SaveArchive.isPlayerFolder("ge.toml"));
        assertFalse(SaveArchive.isPlayerFolder(""));
        assertFalse(SaveArchive.isPlayerFolder(null));
    }

    @Test
    public void theSummaryCountsOnlySavedGames() throws Exception {
        assertTrue(SaveArchive.summary(user).isEmpty());
        assertTrue(SaveArchive.summary(new File(user, "not there")).isEmpty());
        aSavedGame("one");
        new File(user, SAVE).setLastModified(NOW - 5000);
        new File(user, PICTURE).setLastModified(NOW - 9000);
        new File(user, HEADER).setLastModified(NOW - 7000);
        SaveArchive.Summary s = SaveArchive.summary(user);
        assertFalse(s.isEmpty());
        assertEquals(3, s.files);
        assertEquals(NOW - 5000, s.newestMillis);
    }

    // --- export -------------------------------------------------------------

    @Test
    public void anExportHoldsTheSavedGamesAndNothingElse() throws Exception {
        aSavedGame("one");
        Set<String> names = names(exported());
        Set<String> expected = new TreeSet<>();
        expected.add(NOTE);
        expected.add("saves/" + SAVE);
        expected.add("saves/" + PICTURE);
        expected.add("saves/" + HEADER);
        // Not the settings (they can hold an online name) nor where the game is.
        assertEquals(expected, names);
    }

    @Test
    public void exportingSaysWhatWentIn() throws Exception {
        aSavedGame("one");
        SaveArchive.Summary s = SaveArchive.write(user, new ByteArrayOutputStream(), NOW);
        assertEquals(3, s.files);
    }

    @Test
    public void withNothingSavedNothingIsWritten() throws Exception {
        write(new File(user, "ge.toml"), "x = 1\n");
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        SaveArchive.Summary s = SaveArchive.write(user, out, NOW);
        assertTrue(s.isEmpty());
        assertEquals(0, out.size());
    }

    @Test
    public void theFileIsNamedForTheGameAndTheMinute() {
        TimeZone utc = TimeZone.getTimeZone("UTC");
        String name = SaveArchive.fileName(0L, utc);
        assertEquals("GoldenEye 007 saves 1970-01-01 0000.zip", name);
        assertEquals("GoldenEye 007 saves 1970-01-02 1307.zip",
                     SaveArchive.fileName((24 + 13) * 3600_000L + 7 * 60_000L, utc));
    }

    // --- import: reading the file -------------------------------------------

    @Test
    public void whatWasExportedComesBackTheSame() throws Exception {
        aSavedGame("one");
        final long day = 86_400_000L;
        new File(user, SAVE).setLastModified(NOW - day);
        new File(user, PICTURE).setLastModified(NOW - 2 * day);
        new File(user, HEADER).setLastModified(NOW - 3 * day);
        byte[] zip = exported();

        SaveArchive.Summary s = SaveArchive.unpack(new ByteArrayInputStream(zip), staging);
        assertEquals(3, s.files);
        assertArrayEquals(read(new File(user, SAVE)), read(new File(staging, SAVE)));
        assertArrayEquals(read(new File(user, PICTURE)), read(new File(staging, PICTURE)));
        assertArrayEquals(read(new File(user, HEADER)), read(new File(staging, HEADER)));
        // When it was last played comes along too (to the second or two a zip keeps).
        assertTrue(Math.abs(new File(staging, SAVE).lastModified() - (NOW - day)) <= 2000);
        assertTrue(Math.abs(new File(staging, HEADER).lastModified() - (NOW - 3 * day)) <= 2000);
        assertTrue(Math.abs(s.newestMillis - (NOW - day)) <= 2000);
        // Nothing but saved games is unpacked.
        assertEquals(1, staging.list().length);
    }

    @Test
    public void unpackingStartsFromAnEmptyPlace() throws Exception {
        aSavedGame("one");
        byte[] zip = exported();
        write(new File(staging, "AAAAAAAAAAAAAAAA/left/over.dat"), "old");
        SaveArchive.unpack(new ByteArrayInputStream(zip), staging);
        assertFalse(new File(staging, "AAAAAAAAAAAAAAAA").exists());
        assertTrue(new File(staging, SAVE).isFile());
    }

    @Test
    public void aFileThatIsNotAnExportIsRefused() throws Exception {
        refused("this is not a zip at all".getBytes(StandardCharsets.UTF_8));
        refused(new byte[0]);
        // A zip, but somebody else's.
        refused(zipOf("holiday.txt", "sun"));
        refused(zipOf("saves/" + SAVE, "data"));  // no note: not made by this app
        // Ours, but empty.
        refused(zipOf(NOTE, NOTE_TEXT));
        // A later format this version does not know.
        refused(zipOf(NOTE, "format 2\n", "saves/" + SAVE, "data"));
    }

    @Test
    public void aFileThatReachesOutsideIsRefused() throws Exception {
        refused(zipOf(NOTE, NOTE_TEXT, "saves/../ge.toml", "x"));
        refused(zipOf(NOTE, NOTE_TEXT, "saves/" + PLAYER + "/../../ge.toml", "x"));
        refused(zipOf(NOTE, NOTE_TEXT, "saves//" + SAVE, "x"));
        refused(zipOf(NOTE, NOTE_TEXT, "saves/" + PLAYER + "/a\\..\\b", "x"));
        refused(zipOf(NOTE, NOTE_TEXT, "saves/" + PLAYER + "/./a", "x"));
        refused(zipOf(NOTE, NOTE_TEXT, "saves/C:/a", "x"));
        // Only a player's folder may sit at the top.
        refused(zipOf(NOTE, NOTE_TEXT, "saves/ge.toml", "x"));
        refused(zipOf(NOTE, NOTE_TEXT, "saves/notaplayer/a.dat", "x"));
        // A good entry does not excuse a bad one.
        refused(zipOf(NOTE, NOTE_TEXT, "saves/" + SAVE, "data", "saves/../x", "x"));
    }

    @Test
    public void whatIsNotASavedGameInAnExportIsLeftOut() throws Exception {
        byte[] zip = zipOf(NOTE, NOTE_TEXT, "saves/" + SAVE, "data", "readme.txt", "hello",
                           "other/thing.bin", "x");
        SaveArchive.Summary s = SaveArchive.unpack(new ByteArrayInputStream(zip), staging);
        assertEquals(1, s.files);
        assertArrayEquals("data".getBytes(StandardCharsets.UTF_8), read(new File(staging, SAVE)));
        assertFalse(new File(staging, "readme.txt").exists());
        assertFalse(new File(staging.getParentFile(), "readme.txt").exists());
    }

    @Test
    public void aFileThatIsFarTooBigIsRefused() throws Exception {
        // Too many files.
        String[] many = new String[2 + 2 * (SaveArchive.MOST_FILES + 1)];
        many[0] = NOTE;
        many[1] = NOTE_TEXT;
        for (int i = 0; i <= SaveArchive.MOST_FILES; i++) {
            many[2 + 2 * i] = "saves/" + PLAYER + "/f" + i + ".dat";
            many[3 + 2 * i] = "x";
        }
        refused(zipOf(many));
        // One file larger than any saved game could be.
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        try (ZipOutputStream out = new ZipOutputStream(bytes)) {
            out.putNextEntry(new ZipEntry(NOTE));
            out.write(NOTE_TEXT.getBytes(StandardCharsets.UTF_8));
            out.closeEntry();
            out.putNextEntry(new ZipEntry("saves/" + SAVE));
            byte[] block = new byte[1 << 16];
            for (long written = 0; written <= SaveArchive.MOST_BYTES_A_FILE; written += block.length) {
                out.write(block);
            }
            out.closeEntry();
        }
        refused(bytes.toByteArray());
    }

    @Test
    public void whatIsNotASavedGameCannotBeUsedToPadTheFile() throws Exception {
        // A real saved game, and beside it more than any export ever holds:
        // it squeezes down to almost nothing, and would be unpacked in full
        // just to be thrown away.
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        try (ZipOutputStream out = new ZipOutputStream(bytes)) {
            out.putNextEntry(new ZipEntry(NOTE));
            out.write(NOTE_TEXT.getBytes(StandardCharsets.UTF_8));
            out.closeEntry();
            out.putNextEntry(new ZipEntry("padding.bin"));
            byte[] block = new byte[1 << 16];
            for (long written = 0; written <= SaveArchive.MOST_BYTES; written += block.length) {
                out.write(block);
            }
            out.closeEntry();
            out.putNextEntry(new ZipEntry("saves/" + SAVE));
            out.write('x');
            out.closeEntry();
        }
        refused(bytes.toByteArray());

        // Nor a great many little things that are not saved games.
        String[] many = new String[4 + 2 * (SaveArchive.MOST_FILES + 1)];
        many[0] = NOTE;
        many[1] = NOTE_TEXT;
        many[2] = "saves/" + SAVE;
        many[3] = "data";
        for (int i = 0; i <= SaveArchive.MOST_FILES; i++) {
            many[4 + 2 * i] = "other/f" + i + ".txt";
            many[5 + 2 * i] = "x";
        }
        refused(zipOf(many));
    }

    @Test
    public void aDeviceThatCannotWriteIsNotCalledABadFile() throws Exception {
        aSavedGame("one");
        byte[] good = exported();
        // Nothing can be made here: a file stands where the folder should go.
        File nowhere = new File(tmp.newFile("in-the-way"), "saves-incoming");
        try {
            SaveArchive.unpack(new ByteArrayInputStream(good), nowhere);
            fail("unpacked into a place that cannot be written");
        } catch (SaveArchive.NotOurs wrong) {
            fail("a good export was called a bad file: " + wrong.getMessage());
        } catch (SaveArchive.CouldNotWrite expected) {
            // the player is told the device is the trouble, not the file
        }
    }

    // --- export: only what could be brought back in -------------------------

    private static void fileOfLength(File f, long length) throws Exception {
        f.getParentFile().mkdirs();
        try (java.io.RandomAccessFile out = new java.io.RandomAccessFile(f, "rw")) {
            out.setLength(length);
        }
    }

    private void exportRefused() throws Exception {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        try {
            SaveArchive.write(user, out, NOW);
            fail("an export was written that no device would take back");
        } catch (SaveArchive.TooMuch expected) {
            assertEquals("part of an export was written", 0, out.size());
        }
    }

    @Test
    public void anExportWithTooManyFilesIsNotWritten() throws Exception {
        for (int i = 0; i <= SaveArchive.MOST_FILES; i++) {
            write(new File(user, PLAYER + "/f" + i + ".dat"), "x");
        }
        exportRefused();
    }

    @Test
    public void anExportWithAFileTooLargeIsNotWritten() throws Exception {
        aSavedGame("one");
        fileOfLength(new File(user, PLAYER + "/big.dat"), SaveArchive.MOST_BYTES_A_FILE + 1);
        exportRefused();
    }

    @Test
    public void anExportTooLargeInAllIsNotWritten() throws Exception {
        long each = SaveArchive.MOST_BYTES_A_FILE;
        for (int i = 0; i * each <= SaveArchive.MOST_BYTES; i++) {
            fileOfLength(new File(user, PLAYER + "/part" + i + ".dat"), each);
        }
        exportRefused();
    }

    @Test
    public void anExportAtTheLimitsIsWrittenAndComesBack() throws Exception {
        fileOfLength(new File(user, PLAYER + "/big.dat"), SaveArchive.MOST_BYTES_A_FILE);
        byte[] zip = exported();
        SaveArchive.Summary s = SaveArchive.unpack(new ByteArrayInputStream(zip), staging);
        assertEquals(1, s.files);
        assertEquals(SaveArchive.MOST_BYTES_A_FILE, s.bytes);
    }

    // --- import: putting it in place ----------------------------------------

    @Test
    public void importingReplacesTheSavedGamesAndKeepsWhatWasThere() throws Exception {
        aSavedGame("old");
        byte[] old = read(new File(user, SAVE));
        write(new File(staging, SAVE), "save new");
        write(new File(staging, HEADER), "header new");

        File kept = SaveArchive.swapIn(user, staging, replaced, NOW);

        assertArrayEquals("save new".getBytes(StandardCharsets.UTF_8), read(new File(user, SAVE)));
        assertArrayEquals("header new".getBytes(StandardCharsets.UTF_8),
                          read(new File(user, HEADER)));
        // It replaces: the old picture is not mixed in with the new save.
        assertFalse(new File(user, PICTURE).exists());
        // Settings and the game folder's place are not touched.
        assertTrue(new File(user, "ge.toml").isFile());
        assertTrue(new File(user, "ge_game_path.txt").isFile());
        // What was there is kept, whole.
        assertNotNull(kept);
        assertEquals(replaced, kept.getParentFile());
        assertArrayEquals(old, read(new File(kept, SAVE)));
        assertTrue(new File(kept, PICTURE).isFile());
        // And the place it was unpacked to is empty again.
        String[] left = staging.list();
        assertTrue(left == null || left.length == 0);
    }

    @Test
    public void importingOntoNothingKeepsNothing() throws Exception {
        write(new File(user, "ge.toml"), "x = 1\n");
        write(new File(staging, SAVE), "save new");
        File kept = SaveArchive.swapIn(user, staging, replaced, NOW);
        assertNull(kept);
        assertTrue(new File(user, SAVE).isFile());
        assertTrue(new File(user, "ge.toml").isFile());
    }

    @Test
    public void importingWorksBeforeTheGameHasEverRun() throws Exception {
        File fresh = new File(tmp.getRoot(), "fresh/user");  // not made yet
        write(new File(staging, SAVE), "save new");
        assertNull(SaveArchive.swapIn(fresh, staging, replaced, NOW));
        assertTrue(new File(fresh, SAVE).isFile());
    }

    @Test
    public void nothingUnpackedMeansNothingIsReplaced() throws Exception {
        aSavedGame("old");
        staging.mkdirs();
        try {
            SaveArchive.swapIn(user, staging, replaced, NOW);
            fail("replaced the saved games with nothing");
        } catch (java.io.IOException expected) {
            assertTrue(new File(user, SAVE).isFile());
        }
    }

    @Test
    public void onlyTheLastFewReplacedSetsAreKept() throws Exception {
        for (int i = 0; i < SaveArchive.KEEP_REPLACED + 2; i++) {
            aSavedGame("old " + i);
            write(new File(staging, SAVE), "save new " + i);
            SaveArchive.swapIn(user, staging, replaced, NOW + i * 60_000L);
        }
        String[] sets = replaced.list();
        assertNotNull(sets);
        assertEquals(SaveArchive.KEEP_REPLACED, sets.length);
        // The newest of them is what the last import replaced.
        TreeSet<String> sorted = new TreeSet<>(java.util.Arrays.asList(sets));
        assertArrayEquals(
            ("save old " + (SaveArchive.KEEP_REPLACED + 1)).getBytes(StandardCharsets.UTF_8),
            read(new File(new File(replaced, sorted.last()), SAVE)));
    }

    @Test
    public void whatWasJustSetAsideIsKeptEvenIfTheClockWentBack() throws Exception {
        for (int i = 0; i < SaveArchive.KEEP_REPLACED; i++) {
            aSavedGame("old " + i);
            write(new File(staging, SAVE), "save new " + i);
            SaveArchive.swapIn(user, staging, replaced, NOW + i * 60_000L);
        }
        // The device's clock was reset (a battery run flat): this import's
        // folder is named for a time before all the others.
        aSavedGame("mine");
        write(new File(staging, SAVE), "save imported");
        File kept = SaveArchive.swapIn(user, staging, replaced, NOW - 400L * 24 * 3600 * 1000);
        assertNotNull(kept);
        assertTrue("what the import replaced is still there", kept.isDirectory());
        assertArrayEquals("save mine".getBytes(StandardCharsets.UTF_8),
                read(new File(kept, SAVE)));
        // Still no more than the last few sets.
        String[] sets = replaced.list();
        assertNotNull(sets);
        assertEquals(SaveArchive.KEEP_REPLACED, sets.length);
    }

    @Test
    public void twoImportsInTheSameSecondBothKeepWhatWasThere() throws Exception {
        aSavedGame("first");
        write(new File(staging, SAVE), "save second");
        File a = SaveArchive.swapIn(user, staging, replaced, NOW);
        write(new File(staging, SAVE), "save third");
        File b = SaveArchive.swapIn(user, staging, replaced, NOW);
        assertNotNull(a);
        assertNotNull(b);
        assertFalse(a.equals(b));
        assertArrayEquals("save first".getBytes(StandardCharsets.UTF_8), read(new File(a, SAVE)));
        assertArrayEquals("save second".getBytes(StandardCharsets.UTF_8), read(new File(b, SAVE)));
    }
}
