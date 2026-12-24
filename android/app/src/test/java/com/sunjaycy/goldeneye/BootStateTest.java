package com.sunjaycy.goldeneye;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

public class BootStateTest {
    @Rule public TemporaryFolder tmp = new TemporaryFolder();

    private static void write(File f, String text) throws Exception {
        Files.write(f.toPath(), text.getBytes(StandardCharsets.UTF_8));
    }

    private static String read(File f) throws Exception {
        return new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8);
    }

    @Test
    public void missingFileReadsZero() {
        assertEquals(0, BootState.read(new File(tmp.getRoot(), "boot.state")));
    }

    @Test
    public void writeThenRead() {
        File f = new File(tmp.getRoot(), "boot.state");
        BootState.write(f, 3);
        assertEquals(3, BootState.read(f));
        BootState.write(f, 0);
        assertEquals(0, BootState.read(f));
        assertFalse("no temp file left behind", new File(tmp.getRoot(), "boot.state.tmp").exists());
    }

    @Test
    public void garbageReadsZero() throws Exception {
        File f = new File(tmp.getRoot(), "boot.state");
        write(f, "abc");
        assertEquals(0, BootState.read(f));
        write(f, "-4");
        assertEquals(0, BootState.read(f));
        write(f, "");
        assertEquals(0, BootState.read(f));
    }

    @Test
    public void recoveryNeedsThreeFailsAndAConfig() {
        assertEquals(3, BootState.PROMPT_THRESHOLD);
        assertFalse(BootState.shouldOfferRecovery(2, true));
        assertTrue(BootState.shouldOfferRecovery(3, true));
        assertTrue(BootState.shouldOfferRecovery(9, true));
        assertFalse(BootState.shouldOfferRecovery(3, false));
    }

    @Test
    public void resetSettingsRenames() throws Exception {
        File config = new File(tmp.getRoot(), "ge.toml");
        File bad = new File(tmp.getRoot(), "ge.toml.bad");
        assertFalse("nothing to reset", BootState.resetSettings(config));

        write(bad, "older");
        write(config, "vsync = true\n");
        assertTrue(BootState.resetSettings(config));
        assertFalse(config.exists());
        assertEquals("vsync = true\n", read(bad));
    }
}
