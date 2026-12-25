package com.sunjaycy.goldeneye;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

import java.io.File;
import java.io.FileOutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

public class OnlineSettingsTest {
    @Rule public TemporaryFolder tmp = new TemporaryFolder();

    private File userDir() {
        return new File(tmp.getRoot(), "user");
    }

    private void write(String text) throws Exception {
        userDir().mkdirs();
        try (FileOutputStream out = new FileOutputStream(new File(userDir(), OnlineSettings.FILE))) {
            out.write(text.getBytes(StandardCharsets.UTF_8));
        }
    }

    private String fileText() throws Exception {
        return new String(Files.readAllBytes(new File(userDir(), OnlineSettings.FILE).toPath()),
                StandardCharsets.UTF_8);
    }

    @Test
    public void nothingSavedYetMeansOffAndEmpty() {
        OnlineSettings s = OnlineSettings.load(userDir());
        assertFalse(s.enabled);
        assertEquals("", s.name);
        assertEquals("", s.server);
    }

    @Test
    public void whatIsSavedIsWhatIsLoaded() {
        OnlineSettings s = new OnlineSettings();
        s.enabled = true;
        s.name = "Operative 7";
        s.server = "play.example.net:2721";
        assertTrue(s.save(userDir()));

        OnlineSettings back = OnlineSettings.load(userDir());
        assertTrue(back.enabled);
        assertEquals("Operative 7", back.name);
        assertEquals("play.example.net:2721", back.server);
    }

    @Test
    public void theFileIsOneSettingToALineUnderTheGamesOwnNames() throws Exception {
        OnlineSettings s = new OnlineSettings();
        s.enabled = true;
        s.name = "Operative7";
        s.server = "192.168.1.50";
        assertTrue(s.save(userDir()));
        assertEquals("ge_online_enable=true\nge_username=Operative7\nge_online_server=192.168.1.50\n",
                fileText());
    }

    @Test
    public void anEmptyNameOrServerIsLeftOutSoTheGameKeepsItsOwn() throws Exception {
        OnlineSettings s = new OnlineSettings();
        assertTrue(s.save(userDir()));
        assertEquals("ge_online_enable=false\n", fileText());
    }

    @Test
    public void savingLeavesNoHalfWrittenFileBehind() {
        OnlineSettings s = new OnlineSettings();
        s.name = "A";
        assertTrue(s.save(userDir()));
        assertTrue(s.save(userDir()));
        String[] names = userDir().list();
        assertNotNull(names);
        assertEquals(1, names.length);
    }

    @Test
    public void aFileWrittenByHandIsReadForgivingly() throws Exception {
        write("# my settings\r\n\r\n  ge_online_enable = TRUE \r\nge_username= Bravo \n"
                + "ge_online_server =host.example.org \nvsync=false\nnot a setting\n");
        OnlineSettings s = OnlineSettings.load(userDir());
        assertTrue(s.enabled);
        assertEquals("Bravo", s.name);
        assertEquals("host.example.org", s.server);
    }

    @Test
    public void aNameIsLettersNumbersAndSingleSpacesUpToFifteen() {
        assertEquals("Operative 7", OnlineSettings.cleanName("  Operative   7 "));
        assertEquals("Bond007", OnlineSettings.cleanName("Bond-007!"));
        assertEquals("abcdefghijklmno", OnlineSettings.cleanName("abcdefghijklmnopqrstuvwxyz"));
        assertEquals("abcdefghijklmn", OnlineSettings.cleanName("abcdefghijklmn o"));  // no space at the end
        assertEquals("", OnlineSettings.cleanName(" \t "));
        assertEquals("", OnlineSettings.cleanName(null));
        assertEquals("Jos", OnlineSettings.cleanName("Jos\u00e9"));  // the game's lettering has no accents
    }

    @Test
    public void aServerIsOneWordWithoutSpaces() {
        assertEquals("play.example.net:2721", OnlineSettings.cleanServer(" play.example.net : 2721 \n"));
        assertEquals("192.168.1.50", OnlineSettings.cleanServer("192.168.1.50"));
        assertEquals("", OnlineSettings.cleanServer(null));
        assertEquals(63, OnlineSettings.cleanServer(new String(new char[100]).replace('\0', 'a')).length());
        // Nothing that could start a new line in the file or look like another setting.
        assertEquals("ab", OnlineSettings.cleanServer("a\nb"));
        assertEquals("ab", OnlineSettings.cleanServer("a=b"));
    }

    @Test
    public void whatIsLoadedOrSavedIsCleanedTheSameWay() throws Exception {
        write("ge_online_enable=true\nge_username=Bond-007!\nge_online_server= a b \n");
        OnlineSettings s = OnlineSettings.load(userDir());
        assertEquals("Bond007", s.name);
        assertEquals("ab", s.server);

        s.name = "x=y\nge_online_server=evil";
        s.server = "host\nvsync=false";
        assertTrue(s.save(userDir()));
        // A line break in a name is a space like any other; in a server it is nothing.
        assertEquals("ge_online_enable=true\nge_username=xy geonlineserv\nge_online_server=hostvsyncfalse\n",
                fileText());
    }

    @Test
    public void turnedOnNeedsANameAndAServer() {
        OnlineSettings s = new OnlineSettings();
        assertNull("off needs nothing", s.problem());
        s.enabled = true;
        assertEquals("Type the name other players will see.", s.problem());
        s.name = "Operative7";
        assertEquals("Type the server's address.", s.problem());
        s.server = "play.example.net";
        assertNull(s.problem());
    }
}
