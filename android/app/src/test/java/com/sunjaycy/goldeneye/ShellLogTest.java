package com.sunjaycy.goldeneye;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.List;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

public class ShellLogTest {
    @Rule public TemporaryFolder tmp = new TemporaryFolder();

    @Test
    public void writesOneLinePerCall() throws Exception {
        ShellLog.init(tmp.getRoot());
        ShellLog.i("T", "a");
        ShellLog.i("T", "b");
        List<String> lines =
            Files.readAllLines(new File(tmp.getRoot(), "shell.log").toPath(), StandardCharsets.UTF_8);
        assertEquals(2, lines.size());
        assertTrue(lines.get(0), lines.get(0).matches("\\d{4}-\\d{2}-\\d{2} \\d{2}:\\d{2}:\\d{2}\\.\\d{3} T a"));
        assertTrue(lines.get(1), lines.get(1).endsWith(" T b"));
    }

    @Test
    public void keepsMessagesOnOneLine() throws Exception {
        ShellLog.init(tmp.getRoot());
        ShellLog.i("T", "first\nsecond");
        List<String> lines =
            Files.readAllLines(new File(tmp.getRoot(), "shell.log").toPath(), StandardCharsets.UTF_8);
        assertEquals(1, lines.size());
        assertTrue(lines.get(0), lines.get(0).endsWith(" T first | second"));
    }

    @Test
    public void rotatesAtMaxBytes() {
        ShellLog.init(tmp.getRoot());
        StringBuilder big = new StringBuilder();
        for (int i = 0; i < 1024; i++) {
            big.append('x');
        }
        long written = 0;
        while (written <= ShellLog.MAX_BYTES + 4096) {
            ShellLog.i("T", big.toString());
            written += big.length();
        }
        File current = new File(tmp.getRoot(), "shell.log");
        File backup = new File(tmp.getRoot(), "shell.1.log");
        assertTrue("backup should exist", backup.exists());
        assertTrue("current log should have restarted", current.length() < ShellLog.MAX_BYTES);
        assertTrue("backup holds the older lines", backup.length() >= ShellLog.MAX_BYTES);
    }

    @Test
    public void neverThrowsWhenDirIsAFile() throws Exception {
        File notADir = tmp.newFile("notadir");
        ShellLog.init(notADir);
        ShellLog.i("T", "x");
        ShellLog.init(null);
        ShellLog.i("T", "y");
    }
}
