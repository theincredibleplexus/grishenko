package com.sunjaycy.goldeneye;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.Locale;

/**
 * What the online play screen asks for: whether to play online, the name
 * other players see, and where the server is.
 *
 * <p>Kept in a small file of its own beside the game's settings, one
 * "setting=value" to a line under the game's own setting names. The game reads
 * it when it starts (ge_online_file.h) and takes these three from it, so this
 * screen never has to edit the game's settings file, and the game never has to
 * ask this screen anything.
 *
 * <p>No android imports: unit-tested on the JVM (OnlineSettingsTest).
 */
final class OnlineSettings {
    /** Inside the game's "user" folder. */
    static final String FILE = "ge_online.txt";
    /** As long as a name can be on the console. */
    static final int MAX_NAME = 15;
    /** What the game's own server setting holds. */
    static final int MAX_SERVER = 63;

    private static final String KEY_ENABLED = "ge_online_enable";
    private static final String KEY_NAME = "ge_username";
    private static final String KEY_SERVER = "ge_online_server";

    boolean enabled;
    String name = "";
    String server = "";

    /** What is saved under {@code userDir}; off and empty if nothing is. */
    static OnlineSettings load(File userDir) {
        OnlineSettings s = new OnlineSettings();
        File file = new File(userDir, FILE);
        if (!file.isFile()) {
            return s;
        }
        try (BufferedReader r = new BufferedReader(new InputStreamReader(
                new FileInputStream(file), StandardCharsets.UTF_8))) {
            String line;
            while ((line = r.readLine()) != null) {
                int eq = line.indexOf('=');
                if (eq <= 0 || line.trim().startsWith("#")) {
                    continue;
                }
                String key = line.substring(0, eq).trim();
                String value = line.substring(eq + 1).trim();
                if (key.equals(KEY_ENABLED)) {
                    s.enabled = value.toLowerCase(Locale.ROOT).equals("true");
                } else if (key.equals(KEY_NAME)) {
                    s.name = cleanName(value);
                } else if (key.equals(KEY_SERVER)) {
                    s.server = cleanServer(value);
                }
            }
        } catch (Throwable t) {
            // unreadable: as if nothing had been saved
            return new OnlineSettings();
        }
        return s;
    }

    /**
     * Writes the file whole, then puts it in place, so the game never starts
     * on half of one. An empty name or server is left out: the game keeps its
     * own for those.
     */
    boolean save(File userDir) {
        String cleanedName = cleanName(name);
        String cleanedServer = cleanServer(server);
        StringBuilder text = new StringBuilder();
        text.append(KEY_ENABLED).append('=').append(enabled ? "true" : "false").append('\n');
        if (!cleanedName.isEmpty()) {
            text.append(KEY_NAME).append('=').append(cleanedName).append('\n');
        }
        if (!cleanedServer.isEmpty()) {
            text.append(KEY_SERVER).append('=').append(cleanedServer).append('\n');
        }
        File file = new File(userDir, FILE);
        File tmp = new File(userDir, FILE + ".tmp");
        try {
            if (!userDir.isDirectory() && !userDir.mkdirs() && !userDir.isDirectory()) {
                return false;
            }
            try (FileOutputStream out = new FileOutputStream(tmp)) {
                out.write(text.toString().getBytes(StandardCharsets.UTF_8));
                out.getFD().sync();
            }
            if (file.exists() && !file.delete()) {
                tmp.delete();
                return false;
            }
            if (tmp.renameTo(file)) {
                return true;
            }
        } catch (Throwable t) {
            // fall through to cleanup
        }
        tmp.delete();
        return false;
    }

    /**
     * A name as the game can show it: plain letters, numbers and single
     * spaces, no more than {@link #MAX_NAME} long. Anything else typed is
     * dropped, as the game's lettering has nothing to draw it with.
     */
    static String cleanName(String typed) {
        if (typed == null) {
            return "";
        }
        StringBuilder out = new StringBuilder();
        boolean spaceOwed = false;
        for (int i = 0; i < typed.length() && out.length() < MAX_NAME; i++) {
            char c = typed.charAt(i);
            if (Character.isWhitespace(c)) {
                spaceOwed = out.length() > 0;
            } else if (letterOrDigit(c)) {
                if (spaceOwed) {
                    if (out.length() + 2 > MAX_NAME) {
                        break;  // no room for a space and a letter: the name ends here
                    }
                    out.append(' ');
                    spaceOwed = false;
                }
                out.append(c);
            }
        }
        return out.toString();
    }

    /**
     * A server address as one word: a name or number address, with ":port"
     * after it if the server is not on the usual port. Spaces go (a touch
     * keyboard leaves them behind), and so does anything an address cannot
     * hold.
     */
    static String cleanServer(String typed) {
        if (typed == null) {
            return "";
        }
        StringBuilder out = new StringBuilder();
        for (int i = 0; i < typed.length() && out.length() < MAX_SERVER; i++) {
            char c = typed.charAt(i);
            if (allowedInServer(c)) {
                out.append(c);
            }
        }
        return out.toString();
    }

    private static boolean letterOrDigit(char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
    }

    /** What may be typed into the name: the screen's field lets nothing else in. */
    static boolean allowedInName(char c) {
        return letterOrDigit(c) || c == ' ';
    }

    /** What may be typed into the server's address. */
    static boolean allowedInServer(char c) {
        return letterOrDigit(c) || c == '.' || c == '-' || c == ':' || c == '_';
    }

    /** What is still missing before this can be saved, or null if nothing is. */
    String problem() {
        if (!enabled) {
            return null;
        }
        if (cleanName(name).isEmpty()) {
            return "Type the name other players will see.";
        }
        if (cleanServer(server).isEmpty()) {
            return "Type the server's address.";
        }
        return null;
    }
}
