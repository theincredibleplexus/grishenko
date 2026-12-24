package com.sunjaycy.goldeneye;

import java.util.TreeSet;

/**
 * The refresh rates to offer in the menu, from the rates the screen reports.
 *
 * <p>No android imports: unit-tested on the JVM (RefreshRatesTest).
 */
final class RefreshRates {

    private RefreshRates() {}

    /**
     * @param rates the refresh rate of each display mode, in Hz, as the system
     *              gives them (59.94, 60.0, 120.0 ...); may be null
     * @return whole rates, ascending, each once. Anything that is not a real
     *         rate (not a number, or under 1 Hz once rounded) is left out
     */
    static int[] fromModes(float[] rates) {
        if (rates == null) {
            return new int[0];
        }
        TreeSet<Integer> whole = new TreeSet<>();
        for (float rate : rates) {
            if (Float.isNaN(rate) || Float.isInfinite(rate)) {
                continue;
            }
            int hz = Math.round(rate);
            if (hz >= 1) {
                whole.add(hz);
            }
        }
        int[] out = new int[whole.size()];
        int i = 0;
        for (int hz : whole) {
            out[i++] = hz;
        }
        return out;
    }
}
