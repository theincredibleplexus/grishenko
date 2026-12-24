package com.sunjaycy.goldeneye;

import android.content.Context;
import android.hardware.input.InputManager;
import android.media.AudioAttributes;
import android.os.Build;
import android.os.CombinedVibration;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.os.VibratorManager;
import android.view.InputDevice;

/**
 * What can shake on this device, for {@link Rumble}: the motors of a
 * connected controller, and the device's own.
 *
 * <p>Make it and use it on the main thread: it listens for controllers coming
 * and going there.
 */
final class RumbleMotors implements Rumble.Motors, InputManager.InputDeviceListener {

    private static final AudioAttributes GAME =
            new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME).build();

    private final InputManager inputs;
    private final Vibrator body;  // null if the device has no motor
    private boolean looked;       // the controller has been looked for since controllers last changed
    private InputDevice pad;      // a controller with motors, or null
    private boolean complained;

    RumbleMotors(Context context) {
        Vibrator vibrator = (Vibrator) context.getSystemService(Context.VIBRATOR_SERVICE);
        body = vibrator != null && vibrator.hasVibrator() ? vibrator : null;
        inputs = (InputManager) context.getSystemService(Context.INPUT_SERVICE);
        if (inputs != null) {
            inputs.registerInputDeviceListener(this, null);
        }
        ShellDiag.log("rumble: this device " + (body == null ? "has no motor"
                : "has a motor" + (body.hasAmplitudeControl() ? "" : " (one strength only)")));
    }

    void close() {
        if (inputs != null) {
            inputs.unregisterInputDeviceListener(this);
        }
    }

    @Override
    public void onInputDeviceAdded(int deviceId) {
        looked = false;
    }

    @Override
    public void onInputDeviceRemoved(int deviceId) {
        looked = false;
    }

    @Override
    public void onInputDeviceChanged(int deviceId) {
        looked = false;
    }

    @Override
    public boolean controllerHasMotors() {
        return pad() != null;
    }

    @Override
    public boolean deviceHasMotor() {
        return body != null;
    }

    @Override
    public void start(int where, int left, int right, int ms) {
        try {
            if (where == Rumble.ON_CONTROLLER) {
                startOnController(left, right, ms);
            } else if (where == Rumble.ON_DEVICE && body != null) {
                int strength = Math.max(left, right);
                body.vibrate(VibrationEffect.createOneShot(ms,
                        body.hasAmplitudeControl() ? strength : VibrationEffect.DEFAULT_AMPLITUDE), GAME);
            }
        } catch (RuntimeException e) {
            complain("start", e);
        }
    }

    @Override
    public void stop(int where) {
        try {
            if (where == Rumble.ON_CONTROLLER) {
                InputDevice device = pad();
                if (device == null) {
                    return;
                }
                if (Build.VERSION.SDK_INT >= 31) {
                    device.getVibratorManager().cancel();
                } else {
                    device.getVibrator().cancel();
                }
            } else if (where == Rumble.ON_DEVICE && body != null) {
                body.cancel();
            }
        } catch (RuntimeException e) {
            complain("stop", e);
        }
    }

    private void startOnController(int left, int right, int ms) {
        InputDevice device = pad();
        if (device == null) {
            return;
        }
        if (Build.VERSION.SDK_INT < 31) {
            device.getVibrator().vibrate(VibrationEffect.createOneShot(ms, Math.max(left, right)));
            return;
        }
        VibratorManager manager = device.getVibratorManager();
        int[] ids = manager.getVibratorIds();
        if (ids.length >= 2) {
            // Two motors, as the game means them: the first is the heavy one,
            // the second the light one. A motor asked for nothing is left out
            // of the effect, so whatever it was doing is stopped first.
            manager.cancel();
            CombinedVibration.ParallelCombination both = CombinedVibration.startParallel();
            if (left > 0) {
                both.addVibrator(ids[0], VibrationEffect.createOneShot(ms, left));
            }
            if (right > 0) {
                both.addVibrator(ids[1], VibrationEffect.createOneShot(ms, right));
            }
            manager.vibrate(both.combine());
        } else if (ids.length == 1) {
            manager.vibrate(CombinedVibration.createParallel(
                    VibrationEffect.createOneShot(ms, Math.max(left, right))));
        }
    }

    /** A connected controller that has motors, or null. Looked for again when controllers change. */
    private InputDevice pad() {
        if (looked) {
            return pad;
        }
        looked = true;
        pad = null;
        try {
            for (int id : InputDevice.getDeviceIds()) {
                InputDevice device = InputDevice.getDevice(id);
                if (device == null || device.isVirtual()) {
                    continue;
                }
                if ((device.getSources() & InputDevice.SOURCE_GAMEPAD) != InputDevice.SOURCE_GAMEPAD) {
                    continue;
                }
                int motors = motorsOf(device);
                if (motors > 0) {
                    pad = device;
                    ShellDiag.log("rumble: controller '" + device.getName() + "' has " + motors
                            + (motors == 1 ? " motor" : " motors"));
                    break;
                }
            }
        } catch (RuntimeException e) {
            complain("looking for a controller", e);
        }
        if (pad == null) {
            ShellDiag.log("rumble: no controller with motors");
        }
        return pad;
    }

    private static int motorsOf(InputDevice device) {
        if (Build.VERSION.SDK_INT >= 31) {
            return device.getVibratorManager().getVibratorIds().length;
        }
        return device.getVibrator().hasVibrator() ? 1 : 0;
    }

    private void complain(String what, RuntimeException e) {
        if (!complained) {
            complained = true;
            ShellDiag.log("rumble: " + what + " failed: " + e);
        }
    }
}
