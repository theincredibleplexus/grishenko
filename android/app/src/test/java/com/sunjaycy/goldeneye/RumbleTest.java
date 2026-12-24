package com.sunjaycy.goldeneye;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import java.util.ArrayList;
import java.util.List;

import org.junit.Test;

public class RumbleTest {

    /** Writes down what it is told to do. */
    private static final class FakeMotors implements Rumble.Motors {
        boolean controller = true;
        boolean device = true;
        final List<String> did = new ArrayList<>();

        @Override public boolean controllerHasMotors() { return controller; }
        @Override public boolean deviceHasMotor() { return device; }

        @Override public void start(int where, int left, int right, int ms) {
            did.add("start " + name(where) + " " + left + " " + right + " " + ms);
        }

        @Override public void stop(int where) {
            did.add("stop " + name(where));
        }

        private static String name(int where) {
            return where == Rumble.ON_CONTROLLER ? "controller" : where == Rumble.ON_DEVICE ? "device" : "nowhere";
        }
    }

    private static final int FULL = 65535;

    @Test
    public void strengthRunsFromNothingToFullAndNeverLosesASmallRequest() {
        assertEquals(0, Rumble.strength(0));
        assertEquals(255, Rumble.strength(FULL));
        assertEquals(1, Rumble.strength(1));
        assertTrue(Rumble.strength(100) >= 1);
        assertEquals(128, Rumble.strength(FULL / 2), 1);
        int last = 0;
        for (int speed = 0; speed <= FULL; speed += 257) {
            int now = Rumble.strength(speed);
            assertTrue(now >= last);
            last = now;
        }
        // Out of range is brought back in.
        assertEquals(0, Rumble.strength(-5));
        assertEquals(255, Rumble.strength(FULL * 2));
    }

    @Test
    public void automaticPrefersTheControllerAndFallsBackOnTheDevice() {
        assertEquals(Rumble.ON_CONTROLLER, Rumble.place(Rumble.AUTOMATIC, true, true));
        assertEquals(Rumble.ON_DEVICE, Rumble.place(Rumble.AUTOMATIC, false, true));
        assertEquals(Rumble.NOWHERE, Rumble.place(Rumble.AUTOMATIC, false, false));
    }

    @Test
    public void aChosenPlaceIsNotSwappedForTheOther() {
        assertEquals(Rumble.ON_CONTROLLER, Rumble.place(Rumble.CONTROLLER, true, true));
        assertEquals(Rumble.NOWHERE, Rumble.place(Rumble.CONTROLLER, false, true));
        assertEquals(Rumble.ON_DEVICE, Rumble.place(Rumble.DEVICE, true, true));
        assertEquals(Rumble.NOWHERE, Rumble.place(Rumble.DEVICE, true, false));
        // A setting that is not one of the three reads as automatic.
        assertEquals(Rumble.ON_CONTROLLER, Rumble.place(7, true, true));
    }

    @Test
    public void nothingAskedDoesNothing() {
        FakeMotors motors = new FakeMotors();
        Rumble rumble = new Rumble(motors);
        rumble.request(0, 0, Rumble.AUTOMATIC, 1000);
        assertTrue(motors.did.isEmpty());
    }

    @Test
    public void aRequestStartsAnEffectWithAnEnd() {
        FakeMotors motors = new FakeMotors();
        Rumble rumble = new Rumble(motors);
        rumble.request(FULL, 0, Rumble.AUTOMATIC, 1000);
        assertEquals(List.of("start controller 255 0 " + Rumble.LONGEST_MS), motors.did);
    }

    @Test
    public void theSameRequestAgainIsNotStartedAgainUntilItIsDueToRunOut() {
        FakeMotors motors = new FakeMotors();
        Rumble rumble = new Rumble(motors);
        rumble.request(FULL, FULL, Rumble.AUTOMATIC, 1000);
        rumble.request(FULL, FULL, Rumble.AUTOMATIC, 1016);
        rumble.request(FULL, FULL, Rumble.AUTOMATIC, 1000 + Rumble.RENEW_MS - 1);
        assertEquals(1, motors.did.size());
        rumble.request(FULL, FULL, Rumble.AUTOMATIC, 1000 + Rumble.RENEW_MS);
        assertEquals(2, motors.did.size());
        assertEquals("start controller 255 255 " + Rumble.LONGEST_MS, motors.did.get(1));
        assertTrue(Rumble.RENEW_MS < Rumble.LONGEST_MS);
    }

    @Test
    public void aDifferentStrengthStartsAtOnce() {
        FakeMotors motors = new FakeMotors();
        Rumble rumble = new Rumble(motors);
        rumble.request(FULL, 0, Rumble.AUTOMATIC, 1000);
        rumble.request(FULL / 2, 0, Rumble.AUTOMATIC, 1016);
        assertEquals(2, motors.did.size());
        assertTrue(motors.did.get(1).startsWith("start controller 12"));
    }

    @Test
    public void nothingAskedStopsWhatIsRunningOnce() {
        FakeMotors motors = new FakeMotors();
        Rumble rumble = new Rumble(motors);
        rumble.request(FULL, 0, Rumble.AUTOMATIC, 1000);
        rumble.request(0, 0, Rumble.AUTOMATIC, 1200);
        rumble.request(0, 0, Rumble.AUTOMATIC, 1216);
        assertEquals(List.of("start controller 255 0 " + Rumble.LONGEST_MS, "stop controller"), motors.did);
        // And the next request starts afresh.
        rumble.request(FULL, 0, Rumble.AUTOMATIC, 1300);
        assertEquals(3, motors.did.size());
    }

    @Test
    public void withoutAControllerMotorTheDeviceShakes() {
        FakeMotors motors = new FakeMotors();
        motors.controller = false;
        Rumble rumble = new Rumble(motors);
        rumble.request(1000, FULL, Rumble.AUTOMATIC, 1000);
        assertEquals(1, motors.did.size());
        assertTrue(motors.did.get(0).startsWith("start device "));
    }

    @Test
    public void whereNothingCanShakeNothingIsAsked() {
        FakeMotors motors = new FakeMotors();
        motors.controller = false;
        motors.device = false;
        Rumble rumble = new Rumble(motors);
        rumble.request(FULL, FULL, Rumble.AUTOMATIC, 1000);
        rumble.request(0, 0, Rumble.AUTOMATIC, 1100);
        assertTrue(motors.did.isEmpty());
    }

    @Test
    public void movingToAnotherPlaceStopsTheFirst() {
        FakeMotors motors = new FakeMotors();
        Rumble rumble = new Rumble(motors);
        rumble.request(FULL, 0, Rumble.CONTROLLER, 1000);
        rumble.request(FULL, 0, Rumble.DEVICE, 1016);
        assertEquals(List.of("start controller 255 0 " + Rumble.LONGEST_MS, "stop controller",
                "start device 255 0 " + Rumble.LONGEST_MS), motors.did);
    }

    @Test
    public void aControllerUnpluggedMidRumbleMovesItToTheDevice() {
        FakeMotors motors = new FakeMotors();
        Rumble rumble = new Rumble(motors);
        rumble.request(FULL, 0, Rumble.AUTOMATIC, 1000);
        motors.controller = false;
        rumble.request(FULL, 0, Rumble.AUTOMATIC, 1016);
        assertEquals("stop controller", motors.did.get(1));
        assertTrue(motors.did.get(2).startsWith("start device "));
    }

    @Test
    public void stopIsSafeAtAnyTime() {
        FakeMotors motors = new FakeMotors();
        Rumble rumble = new Rumble(motors);
        rumble.stop();
        assertTrue(motors.did.isEmpty());
        rumble.request(FULL, 0, Rumble.AUTOMATIC, 1000);
        rumble.stop();
        rumble.stop();
        assertEquals(2, motors.did.size());
        assertEquals("stop controller", motors.did.get(1));
    }
}
