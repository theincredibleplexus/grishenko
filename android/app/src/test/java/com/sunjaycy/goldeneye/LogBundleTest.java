package com.sunjaycy.goldeneye;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.Enumeration;
import java.util.Set;
import java.util.TreeSet;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;
import org.junit.Before;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

public class LogBundleTest {
    @Rule public TemporaryFolder tmp = new TemporaryFolder();

    private File files;
    private File out;
    private File fallback;

    @Before
    public void setUp() throws Exception {
        files = tmp.newFolder("files");
        out = new File(tmp.getRoot(), "Download/Goldeneyes/logs");
        fallback = new File(files, "logs");
    }

    private static void write(File f, String text) throws Exception {
        f.getParentFile().mkdirs();
        Files.write(f.toPath(), text.getBytes(StandardCharsets.UTF_8));
    }

    private static String read(File f) throws Exception {
        return new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8);
    }

    private static Set<String> zipNames(File zip) throws Exception {
        Set<String> names = new TreeSet<>();
        try (ZipFile z = new ZipFile(zip)) {
            Enumeration<? extends ZipEntry> e = z.entries();
            while (e.hasMoreElements()) {
                names.add(e.nextElement().getName());
            }
        }
        return names;
    }

    private static String zipText(File zip, String name) throws Exception {
        try (ZipFile z = new ZipFile(zip);
             InputStream in = z.getInputStream(z.getEntry(name))) {
            ByteArrayOutputStream buf = new ByteArrayOutputStream();
            byte[] chunk = new byte[4096];
            int n;
            while ((n = in.read(chunk)) > 0) {
                buf.write(chunk, 0, n);
            }
            return new String(buf.toByteArray(), StandardCharsets.UTF_8);
        }
    }

    @Test
    public void stashRenamesAndReplaces() throws Exception {
        write(new File(files, "ge.log"), "new");
        write(new File(files, "ge.prev.log"), "old");
        assertTrue(LogBundle.stashPrevious(files));
        assertEquals("new", read(new File(files, "ge.prev.log")));
        assertFalse(new File(files, "ge.log").exists());
    }

    @Test
    public void stashWithoutLogReturnsFalse() {
        assertFalse(LogBundle.stashPrevious(files));
    }

    @Test
    public void stashKeepsNewestRotatedPartAndClearsOlderOnes() throws Exception {
        write(new File(files, "ge.log"), "tail");
        write(new File(files, "ge.1.log"), "head");
        write(new File(files, "ge.2.log"), "older");
        assertTrue(LogBundle.stashPrevious(files));
        assertEquals("tail", read(new File(files, "ge.prev.log")));
        assertEquals("head", read(new File(files, "ge.prev.1.log")));
        assertFalse(new File(files, "ge.1.log").exists());
        assertFalse(new File(files, "ge.2.log").exists());
    }

    @Test
    public void stashDropsARotatedPartFromAnEarlierSession() throws Exception {
        write(new File(files, "ge.log"), "short session");
        write(new File(files, "ge.prev.1.log"), "belongs to an earlier session");
        assertTrue(LogBundle.stashPrevious(files));
        assertFalse(new File(files, "ge.prev.1.log").exists());
    }

    @Test
    public void reachedGameplayNeedsSixtyFive() throws Exception {
        File log = new File(files, "ge.prev.log");
        write(log, "a\nx GEGPU rendered#64 dev=0x1\n");
        assertFalse(LogBundle.reachedGameplay(log));
        write(log, "a\nx GEGPU rendered#64 dev=0x1\nx GEGPU rendered#65 y\n");
        assertTrue(LogBundle.reachedGameplay(log));
        assertFalse(LogBundle.reachedGameplay(new File(files, "missing.log")));
    }

    @Test
    public void bundleContainsLogsAndSettings() throws Exception {
        write(new File(files, "ge.prev.log"), "game log");
        write(new File(files, "shell.log"), "shell log");
        write(new File(files, "user/ge.toml"), "vsync = true\n");
        File zip = LogBundle.write(files, out, fallback, "20261224-101500");
        assertNotNull(zip);
        assertEquals(out.getCanonicalFile(), zip.getParentFile().getCanonicalFile());
        assertEquals(new TreeSet<>(Arrays.asList("ge.prev.log", "shell.log", "user/ge.toml")),
                     zipNames(zip));
        assertEquals("game log", zipText(zip, "ge.prev.log"));
        assertEquals("vsync = true\n", zipText(zip, "user/ge.toml"));
    }

    @Test
    public void bundleIncludesEveryOptionalFileThatExists() throws Exception {
        write(new File(files, "ge.prev.log"), "tail");
        write(new File(files, "ge.prev.1.log"), "head");
        write(new File(files, "shell.log"), "s");
        write(new File(files, "shell.1.log"), "s1");
        write(new File(files, "user/ge.toml"), "");
        write(new File(files, "user/ge_cvars.txt"), "ge_fps_overlay=true\n");
        write(new File(files, "last-exit-trace.bin"), "crash report from Android");
        File zip = LogBundle.write(files, out, fallback, "20261224-101500");
        assertEquals(new TreeSet<>(Arrays.asList("ge.prev.1.log", "ge.prev.log",
                                                 "last-exit-trace.bin", "shell.1.log",
                                                 "shell.log", "user/ge.toml", "user/ge_cvars.txt")),
                     zipNames(zip));
    }

    @Test
    public void bundleNameCarriesKind() throws Exception {
        write(new File(files, "ge.prev.log"), "x GEGPU rendered#65 y\n");
        File played = LogBundle.write(files, out, fallback, "20261224-101500");
        assertEquals("goldeneyes-20261224-101500-played.zip", played.getName());

        write(new File(files, "ge.prev.log"), "stalled before the first frame\n");
        File noboot = LogBundle.write(files, out, fallback, "20261224-101600");
        assertEquals("goldeneyes-20261224-101600-noboot.zip", noboot.getName());
    }

    @Test
    public void fallsBackWhenPreferredIsNotWritable() throws Exception {
        write(new File(files, "ge.prev.log"), "game log");
        File blocked = tmp.newFile("blocked");   // a file where the folder should be
        File zip = LogBundle.write(files, new File(blocked, "logs"), fallback, "20261224-101500");
        assertNotNull(zip);
        assertEquals(fallback.getCanonicalFile(), zip.getParentFile().getCanonicalFile());
        assertEquals("game log", zipText(zip, "ge.prev.log"));
    }

    @Test
    public void nothingToBundleReturnsNull() throws Exception {
        write(new File(files, "shell.log"), "only the shell log");
        assertNull(LogBundle.write(files, out, fallback, "20261224-101500"));
        assertFalse(out.exists() && out.list().length > 0);
    }

    @Test
    public void pruneKeepsFivePerKind() throws Exception {
        for (int day = 11; day <= 17; day++) {
            write(new File(out, "goldeneyes-202612" + day + "-090000-played.zip"), "p");
            write(new File(out, "goldeneyes-202612" + day + "-090000-noboot.zip"), "n");
        }
        write(new File(out, "notes.txt"), "not ours");
        write(new File(out, "goldeneyes-20261218-090000-played.zip.tmp"), "half-written");
        LogBundle.prune(out);

        Set<String> left = new TreeSet<>(Arrays.asList(out.list()));
        Set<String> expected = new TreeSet<>();
        for (int day = 13; day <= 17; day++) {
            expected.add("goldeneyes-202612" + day + "-090000-played.zip");
            expected.add("goldeneyes-202612" + day + "-090000-noboot.zip");
        }
        expected.add("notes.txt");
        assertEquals(expected, left);
    }
}
