package com.sunjaycy.goldeneye;

import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

public class BrandingTest {
    @Test
    public void displayFontCoversLettersDigitsSpaceStarAndPlus() {
        assertTrue(Branding.displayCovers("MISSION BRIEFING"));
        assertTrue(Branding.displayCovers("STEP 2 OF 3"));
        assertTrue(Branding.displayCovers("x2 * + Ready"));
    }

    @Test
    public void displayFontDoesNotCoverPunctuation() {
        assertFalse(Branding.displayCovers("Nothing is copied."));
        assertFalse(Branding.displayCovers("didn't"));
        assertFalse(Branding.displayCovers("GoldenEye 007: setup"));
    }

    @Test
    public void displayFontDoesNotCoverLettersOutsidePlainLatin() {
        assertFalse(Branding.displayCovers("caf\u00e9"));
    }

    @Test
    public void anEmptyLabelIsCovered() {
        assertTrue(Branding.displayCovers(""));
    }
}
