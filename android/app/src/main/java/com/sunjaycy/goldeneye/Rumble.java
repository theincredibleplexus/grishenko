package com.sunjaycy.goldeneye;

/**
 * The game's rumble as this device can give it.
 *
 * <p>The game says how fast two motors should turn and, some time later, that
 * they should stop. Vibration here is asked for with an end, so a request
 * becomes an effect of a fixed length that is started again for as long as the
 * game goes on asking. If the game never says stop, the effect runs out by
 * itself.
 *
 * <p>Where it goes: a controller with motors of its own gets it; a device
 * without one shakes itself.
 *
 * <p>No android imports: unit-tested on the JVM (RumbleTest). Not thread-safe:
 * use it from one thread.
 */
final class Rumble {

    /** The "rumble with" setting, in the order the menu lists it. */
    static final int AUTOMATIC = 0;
    static final int CONTROLLER = 1;
    static final int DEVICE = 2;

    /** Where an effect is running. */
    static final int NOWHERE = 0;
    static final int ON_CONTROLLER = 1;
    static final int ON_DEVICE = 2;

    /** How long one effect is asked to last. */
    static final int LONGEST_MS = 5000;
    /** A request still standing after this long is started again, before it runs out. */
    static final int RENEW_MS = 4000;

    /** What can shake. Kept apart so that the rules can be tested without a device. */
    interface Motors {
        boolean controllerHasMotors();

        boolean deviceHasMotor();

        /**
         * @param where ON_CONTROLLER or ON_DEVICE
         * @param left  the heavy motor, 0 to 255
         * @param right the light motor, 0 to 255
         */
        void start(int where, int left, int right, int ms);

        void stop(int where);
    }

    private final Motors motors;
    private int where = NOWHERE;
    private int left;
    private int right;
    private long startedAt;

    Rumble(Motors motors) {
        this.motors = motors;
    }

    /** A motor speed as the game gives it (0 to 65535) as a strength here (0 to 255). */
    static int strength(int speed) {
        if (speed <= 0) {
            return 0;
        }
        if (speed >= 65535) {
            return 255;
        }
        // Anything asked for gives something: 1 is the least there is.
        return 1 + speed * 254 / 65535;
    }

    /** Where rumble goes for a setting, given what can shake. */
    static int place(int setting, boolean controllerHasMotors, boolean deviceHasMotor) {
        if (setting == CONTROLLER) {
            return controllerHasMotors ? ON_CONTROLLER : NOWHERE;
        }
        if (setting == DEVICE) {
            return deviceHasMotor ? ON_DEVICE : NOWHERE;
        }
        if (controllerHasMotors) {
            return ON_CONTROLLER;
        }
        return deviceHasMotor ? ON_DEVICE : NOWHERE;
    }

    /**
     * A request from the game.
     *
     * @param leftSpeed  the heavy motor, 0 to 65535
     * @param rightSpeed the light motor, 0 to 65535
     * @param setting    AUTOMATIC, CONTROLLER or DEVICE
     * @param nowMs      a clock that only goes forward
     */
    void request(int leftSpeed, int rightSpeed, int setting, long nowMs) {
        int l = strength(leftSpeed);
        int r = strength(rightSpeed);
        if (l == 0 && r == 0) {
            stop();
            return;
        }
        int to = place(setting, motors.controllerHasMotors(), motors.deviceHasMotor());
        if (to != where) {
            stop();
        }
        if (to == NOWHERE) {
            return;
        }
        boolean fresh = where == NOWHERE;
        if (fresh || l != left || r != right || nowMs - startedAt >= RENEW_MS) {
            motors.start(to, l, r, LONGEST_MS);
            where = to;
            left = l;
            right = r;
            startedAt = nowMs;
        }
    }

    /** Stops whatever is running. Safe at any time. */
    void stop() {
        if (where != NOWHERE) {
            motors.stop(where);
            where = NOWHERE;
        }
    }
}
