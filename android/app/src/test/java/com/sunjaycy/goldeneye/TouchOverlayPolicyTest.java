package com.sunjaycy.goldeneye;

import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

public class TouchOverlayPolicyTest {

    @Test
    public void automaticShowsThemOnlyWithoutAController() {
        assertTrue(TouchOverlayPolicy.shouldShow("auto", false, false));
        assertFalse(TouchOverlayPolicy.shouldShow("auto", true, false));
    }

    @Test
    public void onAndOffIgnoreTheController() {
        assertTrue(TouchOverlayPolicy.shouldShow("on", true, false));
        assertFalse(TouchOverlayPolicy.shouldShow("off", false, false));
    }

    @Test
    public void caseDoesNotMatterAndUnknownReadsAsAutomatic() {
        assertTrue(TouchOverlayPolicy.shouldShow("AUTO", false, false));
        assertTrue(TouchOverlayPolicy.shouldShow(null, false, false));
        assertFalse(TouchOverlayPolicy.shouldShow("sometimes", true, false));
        assertTrue(TouchOverlayPolicy.shouldShow("ON", true, false));
        assertFalse(TouchOverlayPolicy.shouldShow("Off", false, false));
    }

    @Test
    public void neverWhileTheMenuIsOpen() {
        assertFalse(TouchOverlayPolicy.shouldShow("on", false, true));
        assertFalse(TouchOverlayPolicy.shouldShow("auto", false, true));
        assertFalse(TouchOverlayPolicy.shouldShow("on", true, true));
    }
}
