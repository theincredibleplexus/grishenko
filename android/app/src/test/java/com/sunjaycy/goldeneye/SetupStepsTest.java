package com.sunjaycy.goldeneye;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import com.sunjaycy.goldeneye.SetupSteps.Stamp;
import com.sunjaycy.goldeneye.SetupSteps.State;

import org.junit.Test;

public class SetupStepsTest {
    private static final int ANDROID_10 = 29;
    private static final int ANDROID_14 = 34;

    @Test
    public void android10CannotPickAFolderAndOffersInstructions() {
        State s = SetupSteps.of(ANDROID_10, false, false, false, false);
        assertFalse(s.canPickOnDevice);
        assertEquals(1, s.current);
        assertEquals("SHOW INSTRUCTIONS", s.primaryLabel);
    }

    @Test
    public void withoutFileAccessTheFirstStepIsCurrent() {
        State s = SetupSteps.of(ANDROID_14, false, false, false, false);
        assertTrue(s.canPickOnDevice);
        assertEquals(1, s.current);
        assertEquals("STEP 1 OF 3", s.stepLine);
        assertEquals("ALLOW ACCESS", s.primaryLabel);
        assertEquals(Stamp.NONE, s.stamp);
        assertArrayEquals(new boolean[] {false, false, false}, s.done);
    }

    @Test
    public void withFileAccessTheFolderStepIsCurrent() {
        State s = SetupSteps.of(ANDROID_14, true, false, false, false);
        assertEquals(2, s.current);
        assertEquals("STEP 2 OF 3", s.stepLine);
        assertEquals("CHOOSE FOLDER", s.primaryLabel);
        assertArrayEquals(new boolean[] {true, false, false}, s.done);
        assertFalse(s.showKeepCurrent);
    }

    @Test
    public void aFolderThatFailedTheCheckGoesBackToChoosingWithTheMissingStamp() {
        State s = SetupSteps.of(ANDROID_14, true, true, true, false);
        assertEquals(2, s.current);
        assertEquals(Stamp.FILES_MISSING, s.stamp);
        assertFalse(s.showKeepCurrent);
    }

    @Test
    public void changingAWorkingFolderOffersToKeepIt() {
        State s = SetupSteps.of(ANDROID_14, true, true, false, true);
        assertEquals(2, s.current);
        assertTrue(s.showKeepCurrent);
        assertEquals(Stamp.NONE, s.stamp);
    }

    @Test
    public void aWorkingFolderIsReadyToStart() {
        State s = SetupSteps.of(ANDROID_14, true, true, false, false);
        assertEquals(3, s.current);
        assertEquals(Stamp.READY, s.stamp);
        assertEquals("START", s.primaryLabel);
        assertArrayEquals(new boolean[] {true, true, false}, s.done);
    }

    @Test
    public void aBadPickWhileChangingStillOffersTheFolderThatWorks() {
        // The folder in use is fine; the one just picked had files missing.
        State s = SetupSteps.of(ANDROID_14, true, true, true, true);
        assertEquals(2, s.current);
        assertEquals(Stamp.FILES_MISSING, s.stamp);
        assertTrue(s.showKeepCurrent);
    }

    @Test
    public void aFolderThatDoesNotWorkIsNeverOfferedToKeep() {
        State s = SetupSteps.of(ANDROID_14, true, false, true, true);
        assertFalse(s.showKeepCurrent);
        assertEquals(Stamp.FILES_MISSING, s.stamp);
    }

    @Test
    public void changingAFolderWithoutFileAccessStartsAtTheFirstStepAndStillOffersToKeep() {
        // An install whose files were copied into the app's own folder from a PC
        // works without the permission; choosing another folder needs it first.
        State s = SetupSteps.of(ANDROID_14, false, true, false, true);
        assertEquals(1, s.current);
        assertEquals("ALLOW ACCESS", s.primaryLabel);
        assertTrue(s.showKeepCurrent);
    }

    // Online play needs nothing from the game files, but a button for it
    // beside "allow access" or "choose folder" would be one more thing to get
    // past on the way to a first start.
    @Test
    public void onlinePlayIsOfferedOnceThereIsAFolderTheGameCanStartFrom() {
        assertTrue(SetupSteps.of(ANDROID_14, true, true, false, false).showOnline);
        assertTrue(SetupSteps.of(ANDROID_14, true, true, false, true).showOnline);
        assertFalse(SetupSteps.of(ANDROID_14, true, false, false, false).showOnline);
        assertFalse(SetupSteps.of(ANDROID_14, true, false, true, false).showOnline);
        assertFalse(SetupSteps.of(ANDROID_14, false, false, false, false).showOnline);
        assertFalse(SetupSteps.of(ANDROID_10, false, false, false, false).showOnline);
    }

    @Test
    public void everyLabelDrawnInTheDisplayFontIsCoveredByIt() {
        State[] all = {
            SetupSteps.of(ANDROID_10, false, false, false, false),
            SetupSteps.of(ANDROID_14, false, false, false, false),
            SetupSteps.of(ANDROID_14, true, false, false, false),
            SetupSteps.of(ANDROID_14, true, true, true, false),
            SetupSteps.of(ANDROID_14, true, true, false, true),
            SetupSteps.of(ANDROID_14, true, true, false, false),
        };
        for (State x : all) {
            assertTrue(x.primaryLabel, Branding.displayCovers(x.primaryLabel));
            assertTrue(x.stepLine, Branding.displayCovers(x.stepLine));
        }
    }
}
