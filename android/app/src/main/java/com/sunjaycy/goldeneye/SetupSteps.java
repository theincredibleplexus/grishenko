package com.sunjaycy.goldeneye;

/**
 * Which step of the first-time setup is current, and what the screen says about
 * it. GameSetupActivity draws what this works out.
 *
 * <p>The three steps: allow access to files, choose the game folder, check the
 * files. The first two hand over to Android's own screens.
 *
 * <p>Plain Java on purpose (no android.* imports) so it can be unit-tested
 * off-device.
 */
final class SetupSteps {
    /**
     * The first Android version on which a folder outside the app's own can be
     * read by the game (Android 11). Before it there is nothing to pick: the
     * files have to be copied into the app's folder from a PC.
     */
    static final int FIRST_SDK_WITH_FOLDER_PICK = 30;

    enum Stamp { NONE, FILES_MISSING, READY }

    static final class State {
        /** The step the main button acts on: 1, 2 or 3. */
        int current;
        /** One entry per step: already dealt with. */
        boolean[] done;
        Stamp stamp;
        /** For example "STEP 2 OF 3". */
        String stepLine;
        /** What the main button says. */
        String primaryLabel;
        /** Offer a second button that goes back to the game with the folder as it is. */
        boolean showKeepCurrent;
        /** There is a folder the game can start from, so online play can be set up too. */
        boolean showOnline;
        /** False before Android 11. */
        boolean canPickOnDevice;
    }

    private SetupSteps() {}

    /**
     * @param sdkInt          the device's Android version (Build.VERSION.SDK_INT)
     * @param allFilesAccess  "All files access" is granted
     * @param validFolder     the folder the game would start from is usable
     * @param lastCheckFailed the last check of a folder found files missing: the
     *                        game's own check at its last start, or the quick
     *                        check of a folder just picked
     * @param changeRequested the screen was opened from the game to choose
     *                        another folder
     */
    static State of(int sdkInt, boolean allFilesAccess, boolean validFolder,
                    boolean lastCheckFailed, boolean changeRequested) {
        State s = new State();
        s.canPickOnDevice = sdkInt >= FIRST_SDK_WITH_FOLDER_PICK;
        if (validFolder && !lastCheckFailed && !changeRequested) {
            s.current = 3;
            s.done = new boolean[] {true, true, false};
            s.primaryLabel = "START";
        } else if (!s.canPickOnDevice) {
            s.current = 1;
            s.done = new boolean[] {false, false, false};
            s.primaryLabel = "SHOW INSTRUCTIONS";
        } else if (!allFilesAccess) {
            s.current = 1;
            s.done = new boolean[] {false, false, false};
            s.primaryLabel = "ALLOW ACCESS";
        } else {
            s.current = 2;
            s.done = new boolean[] {true, false, false};
            s.primaryLabel = "CHOOSE FOLDER";
        }
        if (lastCheckFailed) {
            s.stamp = Stamp.FILES_MISSING;
        } else {
            s.stamp = s.current == 3 ? Stamp.READY : Stamp.NONE;
        }
        // Only a folder that works is worth keeping, and only when the player
        // came here by choice.
        s.showKeepCurrent = changeRequested && validFolder;
        s.showOnline = validFolder;
        s.stepLine = "STEP " + s.current + " OF 3";
        return s;
    }
}
