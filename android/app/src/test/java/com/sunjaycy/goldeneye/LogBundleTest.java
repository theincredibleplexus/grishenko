package com.sunjaycy.goldeneye;

import static org.junit.Assert.assertArrayEquals;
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
        out = new File(tmp.getRoot(), "Download/Grishenko/logs");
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
        assertEquals("grishenko-20261224-101500-played.zip", played.getName());

        write(new File(files, "ge.prev.log"), "stalled before the first frame\n");
        File noboot = LogBundle.write(files, out, fallback, "20261224-101600");
        assertEquals("grishenko-20261224-101600-noboot.zip", noboot.getName());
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
            write(new File(out, "grishenko-202612" + day + "-090000-played.zip"), "p");
            write(new File(out, "grishenko-202612" + day + "-090000-noboot.zip"), "n");
        }
        write(new File(out, "notes.txt"), "not ours");
        write(new File(out, "grishenko-20261218-090000-played.zip.tmp"), "half-written");
        LogBundle.prune(out);

        Set<String> left = new TreeSet<>(Arrays.asList(out.list()));
        Set<String> expected = new TreeSet<>();
        for (int day = 13; day <= 17; day++) {
            expected.add("grishenko-202612" + day + "-090000-played.zip");
            expected.add("grishenko-202612" + day + "-090000-noboot.zip");
        }
        expected.add("notes.txt");
        assertEquals(expected, left);
    }

    // ---- the bundle made to be shared -------------------------------------

    /** What a session with online play set up leaves behind. */
    private void aSessionWithOnlinePlay() throws Exception {
        write(new File(files, "user/ge.toml"),
                "# Auto-generated cvar configuration\n"
                + "ge_username = \"Operative7\"\n"
                + "ge_online_server = \"play.example.net\"\n"
                + "ge_online_port = 2004\n"
                + "resolution_scale = 2\n");
        write(new File(files, "ge.log"),
                "[info] GECFG active ge_username = \"Operative7\"\n"
                + "[info] GECFG active resolution_scale = 2\n"
                + "[info] GECFG changed ge_online_server: old.example.org -> play.example.net\n"
                + "[info] online: joining PLAY.EXAMPLE.NET:2004 as Operative7\n"
                + "[info] GEGPU rendered#70\n");
        write(new File(files, "ge.prev.log"), "[info] hello from Operative7 last time\n");
        write(new File(files, "shell.log"), "GEBOOT boot attempt 0 OK\n");
        write(new File(files, "last-exit-trace.bin"), "memory near registers: Operative7");
    }

    @Test
    public void sharedBundleHoldsThisSessionAndTheLast() throws Exception {
        aSessionWithOnlinePlay();
        File share = new File(tmp.getRoot(), "cache/share");
        File zip = LogBundle.writeForSharing(files, share, "20261225-130000");
        assertNotNull(zip);
        assertEquals("grishenko-20261225-130000-shared.zip", zip.getName());
        assertEquals(share, zip.getParentFile());
        Set<String> names = zipNames(zip);
        assertTrue(names.contains("ge.log"));
        assertTrue(names.contains("ge.prev.log"));
        assertTrue(names.contains("shell.log"));
        assertTrue(names.contains("user/ge.toml"));
        assertTrue(zipText(zip, "ge.log").contains("GEGPU rendered#70"));
        assertTrue(zipText(zip, "user/ge.toml").contains("resolution_scale = 2"));
    }

    @Test
    public void sharedBundleLeavesOutWhoThePlayerIsOnline() throws Exception {
        aSessionWithOnlinePlay();
        File zip = LogBundle.writeForSharing(files, new File(tmp.getRoot(), "cache/share"),
                "20261225-130000");
        assertNotNull(zip);
        for (String name : zipNames(zip)) {
            String text = zipText(zip, name);
            assertFalse(name + " names the player", text.contains("Operative7"));
            assertFalse(name + " names the server",
                    text.toLowerCase(java.util.Locale.ROOT).contains("play.example.net"));
            assertFalse(name + " names an earlier server", text.contains("old.example.org"));
        }
        // The port has its own line hidden, and the lines still say which setting it was.
        assertFalse(zipText(zip, "user/ge.toml").contains("2004"));
        assertTrue(zipText(zip, "user/ge.toml").contains("ge_username (hidden)"));
        assertTrue(zipText(zip, "ge.log").contains("GECFG changed ge_online_server (hidden)"));
        // A crash trace is memory, which cannot be searched for a name: it is not shared.
        assertFalse(zipNames(zip).contains("last-exit-trace.bin"));
        // What was on the device is untouched.
        assertTrue(read(new File(files, "user/ge.toml")).contains("Operative7"));
        assertTrue(read(new File(files, "ge.log")).contains("as Operative7"));
    }

    @Test
    public void keptBundleAlsoLeavesOutWhoThePlayerIsOnline() throws Exception {
        // The bundle written at each start sits in Downloads to be passed on too.
        aSessionWithOnlinePlay();
        File zip = LogBundle.write(files, new File(tmp.getRoot(), "downloads"), null,
                "20261225-130000");
        assertNotNull(zip);
        assertEquals("[info] hello from (hidden) last time\n", zipText(zip, "ge.prev.log"));
        String settings = zipText(zip, "user/ge.toml");
        assertFalse(settings.contains("Operative7"));
        assertFalse(settings.contains("play.example.net"));
        assertTrue(settings.contains("resolution_scale = 2"));
        // The crash trace is what such a bundle is for: it is kept exactly as written.
        assertEquals("memory near registers: Operative7", zipText(zip, "last-exit-trace.bin"));
    }

    @Test
    public void linesWithNothingToHideArePackedByteForByte() throws Exception {
        // Windows line ends, a last line without one, and bytes that are not text.
        byte[] odd = {'a', '\r', '\n', (byte) 0xff, (byte) 0xfe, '\n', '\n', 'e', 'n', 'd'};
        File log = new File(files, "ge.prev.log");
        log.getParentFile().mkdirs();
        try (java.io.FileOutputStream out = new java.io.FileOutputStream(log)) {
            out.write(odd);
        }
        write(new File(files, "user/ge.toml"), "ge_username = \"Operative7\"\r\nvsync = true");
        File zip = LogBundle.write(files, new File(tmp.getRoot(), "downloads"), null, "s");
        assertNotNull(zip);
        try (ZipFile z = new ZipFile(zip);
             InputStream in = z.getInputStream(z.getEntry("ge.prev.log"))) {
            byte[] got = new byte[64];
            int n = 0;
            for (int r; (r = in.read(got, n, got.length - n)) > 0; ) {
                n += r;
            }
            assertArrayEquals(odd, Arrays.copyOf(got, n));
        }
        // A hidden line keeps the line end it had.
        assertEquals("ge_username (hidden)\r\nvsync = true", zipText(zip, "user/ge.toml"));
    }

    // The online play screen keeps the name and server in a file of its own
    // (OnlineSettings). With it the game's settings file never names them, so
    // this file is where a bundle learns what to hide.
    @Test
    public void theOnlineScreensFileIsPackedWithItsNameAndServerHidden() throws Exception {
        write(new File(files, "ge.log"),
              "i> [ge-online] server play.example.net:31000\n"
              + "i> lobby: OPERATIVE7 is the host\n");
        write(new File(files, "ge.prev.log"),
              "i> [ge-online] server play.example.net:31000\nGEGPU rendered#65\n");
        write(new File(files, "user/ge_online.txt"),
              "ge_online_enable=true\nge_username=Operative7\nge_online_server=play.example.net\n");
        File share = new File(tmp.getRoot(), "share");
        share.mkdirs();

        File shared = LogBundle.writeForSharing(files, share, "20261225-140000");
        assertNotNull(shared);
        assertEquals("ge_online_enable=true\nge_username (hidden)\nge_online_server (hidden)\n",
                     zipText(shared, "user/ge_online.txt"));
        assertEquals("i> [ge-online] server (hidden):31000\ni> lobby: (hidden) is the host\n",
                     zipText(shared, "ge.log"));

        File kept = LogBundle.write(files, out, fallback, "20261225-140001");
        assertNotNull(kept);
        assertEquals("ge_online_enable=true\nge_username (hidden)\nge_online_server (hidden)\n",
                     zipText(kept, "user/ge_online.txt"));
        assertEquals("i> [ge-online] server (hidden):31000\nGEGPU rendered#65\n",
                     zipText(kept, "ge.prev.log"));
    }

    // "address:port" is one setting, but the game's log writes the two parts
    // apart as well as together.
    @Test
    public void aServerTypedWithItsPortIsHiddenWithoutThePortToo() throws Exception {
        write(new File(files, "ge.log"),
              "i> [ge-online] server play.example.net:2721\n"
              + "w> [ge-online] could not resolve server 'play.example.net', using loopback\n"
              + "i> port 2721 is not private on its own\n");
        write(new File(files, "user/ge_online.txt"),
              "ge_online_enable=true\nge_username=Operative7\nge_online_server=play.example.net:2721\n");
        File share = new File(tmp.getRoot(), "share");
        share.mkdirs();

        File shared = LogBundle.writeForSharing(files, share, "20261225-140002");
        assertNotNull(shared);
        String log = zipText(shared, "ge.log");
        assertFalse(log, log.contains("play.example.net"));
        assertTrue(log, log.contains("could not resolve server '(hidden)', using loopback"));
        assertTrue(log, log.contains("i> port 2721 is not private on its own"));
    }

    @Test
    public void hidingLeavesOrdinaryLinesAlone() {
        java.util.List<String> values = Arrays.asList("Operative7", "play.example.net");
        assertEquals("[info] GEFPS avg=60.0 low1=58.1",
                LogBundle.hide("[info] GEFPS avg=60.0 low1=58.1", values));
        assertEquals("resolution_scale = 2", LogBundle.hide("resolution_scale = 2", values));
        assertEquals("joined as (hidden)", LogBundle.hide("joined as Operative7", values));
        assertEquals("to (hidden):2004", LogBundle.hide("to Play.Example.NET:2004", values));
        assertEquals("ge_online_port (hidden)", LogBundle.hide("ge_online_port = 2004", values));
        assertEquals("", LogBundle.hide("", values));
    }

    @Test
    public void aNameIsHiddenOnlyWhereItStandsAlone() {
        // A player may be called something a log is full of. Inside a longer word
        // or number it is not their name, and hiding it there only spoils the log.
        java.util.List<String> values = Arrays.asList("game", "127.0.0.1");
        assertEquals("[info] gamepad 1 connected",
                LogBundle.hide("[info] gamepad 1 connected", values));
        assertEquals("peer 127.0.0.10 seen", LogBundle.hide("peer 127.0.0.10 seen", values));
        // Next to anything that is not a letter or a digit, it is.
        assertEquals("joined as (hidden).", LogBundle.hide("joined as Game.", values));
        assertEquals("'(hidden)' at (hidden):2004",
                LogBundle.hide("'game' at 127.0.0.1:2004", values));
        assertEquals("profile_(hidden).dat", LogBundle.hide("profile_Game.dat", values));
        assertEquals("(hidden) (hidden)", LogBundle.hide("game GAME", values));
    }

    @Test
    public void veryShortNamesAreNotSearchedFor() throws Exception {
        // Hiding every "ab" in a log would chew it up and hide nothing worth hiding;
        // the setting's own lines are still hidden.
        write(new File(files, "user/ge.toml"), "ge_username = \"ab\"\n");
        write(new File(files, "ge.log"), "[info] cable grabbed\n[info] GECFG active ge_username = \"ab\"\n");
        File zip = LogBundle.writeForSharing(files, new File(tmp.getRoot(), "cache/share"), "s");
        assertNotNull(zip);
        assertTrue(zipText(zip, "ge.log").contains("cable grabbed"));
        assertFalse(zipText(zip, "ge.log").contains("\"ab\""));
    }

    @Test
    public void sharedBundleReplacesTheOneBefore() throws Exception {
        aSessionWithOnlinePlay();
        File share = new File(tmp.getRoot(), "cache/share");
        File first = LogBundle.writeForSharing(files, share, "20261225-130000");
        File second = LogBundle.writeForSharing(files, share, "20261225-130500");
        assertNotNull(first);
        assertNotNull(second);
        assertFalse(first.exists());
        assertTrue(second.exists());
        assertEquals(1, share.list().length);
    }

    @Test
    public void nothingToShareGivesNoBundle() throws Exception {
        assertNull(LogBundle.writeForSharing(files, new File(tmp.getRoot(), "cache/share"), "s"));
    }
}
