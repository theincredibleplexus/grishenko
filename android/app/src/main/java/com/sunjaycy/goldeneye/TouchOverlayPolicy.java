package com.sunjaycy.goldeneye;

/**
 * Whether the on-screen touch controls should be drawn.
 *
 * <p>No android imports: unit-tested on the JVM (TouchOverlayPolicyTest).
 */
final class TouchOverlayPolicy {

    private TouchOverlayPolicy() {}

    /**
     * @param mode       the ge_touch_controls setting: "on", "off" or "auto".
     *                   Case does not matter; anything else reads as "auto"
     * @param hasGamepad a real controller is connected
     * @param menuOpen   the pause menu is up. The controls sit above the game's
     *                   picture and would cover the menu and swallow its taps,
     *                   so they are never shown with it
     */
    static boolean shouldShow(String mode, boolean hasGamepad, boolean menuOpen) {
        if (menuOpen) {
            return false;
        }
        if ("off".equalsIgnoreCase(mode)) {
            return false;
        }
        if ("on".equalsIgnoreCase(mode)) {
            return true;
        }
        return !hasGamepad;
    }
}
