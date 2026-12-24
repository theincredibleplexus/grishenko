package com.sunjaycy.goldeneye;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

public class GameLaunchTest {

    @Test
    public void startsAGameWhenNoneIsRunning() {
        assertEquals(GameLaunch.Action.START, GameLaunch.decide(false, false));
        assertEquals(GameLaunch.Action.START, GameLaunch.decide(false, true));
    }

    @Test
    public void bringsARunningGameBackInsteadOfReplacingIt() {
        assertEquals(GameLaunch.Action.RESUME_RUNNING, GameLaunch.decide(true, false));
    }

    @Test
    public void replacesTheProcessWhenARunningGameMustNotBeReused() {
        assertEquals(GameLaunch.Action.RESTART_PROCESS, GameLaunch.decide(true, true));
    }

    @Test
    public void neverClosesTheScreenOfARunningGameItIsKeeping() {
        assertFalse(GameLaunch.closesExistingScreen(GameLaunch.Action.RESUME_RUNNING));
        assertTrue(GameLaunch.closesExistingScreen(GameLaunch.Action.START));
        assertTrue(GameLaunch.closesExistingScreen(GameLaunch.Action.RESTART_PROCESS));
    }

    @Test
    public void onlyAReplacementEndsTheProcess() {
        assertTrue(GameLaunch.endsProcess(GameLaunch.Action.RESTART_PROCESS));
        assertFalse(GameLaunch.endsProcess(GameLaunch.Action.START));
        assertFalse(GameLaunch.endsProcess(GameLaunch.Action.RESUME_RUNNING));
    }
}
