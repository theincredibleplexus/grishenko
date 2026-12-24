package com.sunjaycy.goldeneye;

/**
 * How the setup screen should bring the game up.
 *
 * <p>The game screen is a NativeActivity whose engine cannot be shut down and
 * started again inside one process: its guest threads keep running and the
 * native shutdown waits on them. Closing a running game's screen and opening a
 * new one in place therefore left a black screen with the music still playing.
 * A running game is either brought back to the front as it is, or the whole
 * process is replaced.
 *
 * <p>No android imports: unit-tested on the JVM (GameLaunchTest).
 */
final class GameLaunch {

    enum Action {
        /** No game in this process: start one. */
        START,
        /** A game is running: bring it back to the front untouched. */
        RESUME_RUNNING,
        /** A game is running but must not be reused: replace the process. */
        RESTART_PROCESS
    }

    private GameLaunch() {}

    /**
     * @param gameAlive a game screen exists in this process
     * @param needFresh the caller changed something a running game would not
     *                  pick up (settings reset, another game folder)
     */
    static Action decide(boolean gameAlive, boolean needFresh) {
        if (!gameAlive) {
            return Action.START;
        }
        return needFresh ? Action.RESTART_PROCESS : Action.RESUME_RUNNING;
    }

    /** Whether the launch may close a game screen that is already in the task. */
    static boolean closesExistingScreen(Action action) {
        return action != Action.RESUME_RUNNING;
    }

    /** Whether this process has to end once the launch is queued. */
    static boolean endsProcess(Action action) {
        return action == Action.RESTART_PROCESS;
    }
}
