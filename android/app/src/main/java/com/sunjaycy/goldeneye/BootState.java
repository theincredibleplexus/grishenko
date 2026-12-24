package com.sunjaycy.goldeneye;

import java.io.File;
import java.io.FileOutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

/**
 * Counts boots that never reached gameplay, so the setup screen can offer a way
 * out when a saved setting stops the game from starting.
 *
 * <p>The count is raised when a boot attempt starts and cleared once frames are
 * on screen. It lives in a file (not in the game process) because a native
 * crash takes the whole process with it, including anything that was counting.
 *
 * <p>Roughly half of cold boots stall for an unrelated reason and are retried
 * automatically, so a single failed attempt means nothing. That is why this is
 * a prompt after several in a row and never an automatic reset.
 *
 * <p>Plain java.io on purpose (no android.* imports) so it can be unit-tested
 * off-device.
 */
final class BootState {
    /** Failed boots in a row before the setup screen offers to reset settings. */
    static final int PROMPT_THRESHOLD = 3;

    private BootState() {}

    /** Failed boots so far. A missing or unreadable file counts as 0. */
    static int read(File stateFile) {
        try {
            if (stateFile == null || !stateFile.isFile()) {
                return 0;
            }
            String text =
                new String(Files.readAllBytes(stateFile.toPath()), StandardCharsets.UTF_8).trim();
            int n = Integer.parseInt(text);
            return n < 0 ? 0 : n;
        } catch (Throwable t) {
            return 0;
        }
    }

    /** Stores the count. Written to a temp file first so a kill mid-write cannot corrupt it. */
    static void write(File stateFile, int failedBoots) {
        try {
            File tmp = new File(stateFile.getPath() + ".tmp");
            try (FileOutputStream out = new FileOutputStream(tmp)) {
                out.write(Integer.toString(Math.max(0, failedBoots)).getBytes(StandardCharsets.UTF_8));
            }
            if (!tmp.renameTo(stateFile)) {
                stateFile.delete();
                if (!tmp.renameTo(stateFile)) {
                    tmp.delete();
                }
            }
        } catch (Throwable t) {
            // best-effort
        }
    }

    /** True when it is worth asking: several failures in a row and a settings file to blame. */
    static boolean shouldOfferRecovery(int failedBoots, boolean configExists) {
        return configExists && failedBoots >= PROMPT_THRESHOLD;
    }

    /**
     * Sets the settings file aside as {@code <name>.bad} (replacing an older
     * one), so the next boot runs on built-in settings and the old file can
     * still be looked at. Returns false if there was no settings file.
     */
    static boolean resetSettings(File configFile) {
        try {
            if (configFile == null || !configFile.isFile()) {
                return false;
            }
            File bad = new File(configFile.getPath() + ".bad");
            bad.delete();
            if (configFile.renameTo(bad)) {
                return true;
            }
            return configFile.delete();
        } catch (Throwable t) {
            return false;
        }
    }
}
