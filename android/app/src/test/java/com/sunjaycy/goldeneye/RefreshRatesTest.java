package com.sunjaycy.goldeneye;

import static org.junit.Assert.assertArrayEquals;

import org.junit.Test;

public class RefreshRatesTest {

    @Test
    public void roundsSortsAndDropsRepeats() {
        assertArrayEquals(new int[] {60, 90, 120},
                RefreshRates.fromModes(new float[] {59.94f, 60f, 120f, 90f}));
    }

    @Test
    public void nothingInNothingOut() {
        assertArrayEquals(new int[] {}, RefreshRates.fromModes(new float[] {}));
        assertArrayEquals(new int[] {}, RefreshRates.fromModes(null));
    }

    @Test
    public void dropsRatesThatAreNotRealOnes() {
        assertArrayEquals(new int[] {60}, RefreshRates.fromModes(new float[] {0.4f, 60.0f}));
        assertArrayEquals(new int[] {60},
                RefreshRates.fromModes(new float[] {Float.NaN, -30f, 60f, Float.POSITIVE_INFINITY}));
    }
}
