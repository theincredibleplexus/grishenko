package com.sunjaycy.goldeneye;

import android.app.NativeActivity;
import android.content.ClipData;
import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.graphics.PixelFormat;
import android.hardware.display.DisplayManager;
import android.hardware.input.InputManager;
import android.net.Uri;
import android.os.BatteryManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.IBinder;
import android.os.PowerManager;
import android.os.SystemClock;
import android.provider.MediaStore;
import android.text.format.DateFormat;
import android.util.Log;
import android.util.TypedValue;
import android.view.Display;
import android.view.Gravity;
import android.view.InputDevice;
import android.view.Surface;
import android.view.View;
import android.view.WindowManager;
import android.widget.ProgressBar;
import android.widget.TextView;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.FileReader;
import java.io.InputStream;
import java.io.OutputStream;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;

/**
 * Thin Java shell over NativeActivity.
 *
 * A pure NativeActivity (hasCode=false) came up with a zero-area window
 * (frame=[1080,0][1080,0]) on a dual-screen Adreno handheld, so nothing was
 * visible and its input channel never matched the AInputQueue we drain. Window
 * size/position and immersive flags are Java-side (WindowManager.LayoutParams /
 * View system-UI), which native code cannot set, so we force them here.
 *
 * NativeActivity still loads libge.so (android.app.lib_name=ge meta-data) and
 * runs android_main exactly as before.
 *
 * Boot auto-retry: the guest's cold boot is an intermittent ~42% guest-side race
 * (the main game thread can wedge spinning in the frame-limiter / GPU-completion
 * wait before the first frame; ~42% of launches reach gameplay, the rest hang
 * black). The race is per-process, so a fresh relaunch is an independent ~42%
 * roll. A watchdog turns that into reliable booting: if a launch has not started
 * presenting frames within BOOT_WATCHDOG_MS, kill it and relaunch (up to
 * MAX_BOOT_ATTEMPTS) until one wins the race.
 *
 * The watchdog AND the loading overlay run on DEDICATED THREADS, not the main
 * Looper: when the guest wedges, android_native_app_glue's synchronous command
 * handshake blocks the Java main thread (futex_wait) too, so anything on the main
 * thread would freeze. NativeActivity also takes the window surface for native
 * rendering, so a loading spinner cannot be a View inside this window - it is a
 * separate APPLICATION_PANEL overlay window composited on top of the (black)
 * game surface, shown during boot/retries and removed once frames appear.
 */
public class GoldenEyeActivity extends NativeActivity {
    // NOTE on the nativeProvide/Release/Touch methods below: NativeActivity
    // dlopens libge.so through its own native loader, which does NOT register
    // the library with ART, so name-based resolution would throw
    // UnsatisfiedLinkError. System.loadLibrary("ge") here is NOT the fix: it
    // invokes the bundled SDL3's JNI_OnLoad, which FindClass()es the SDL Java
    // glue (org.libsdl.app.*) this app doesn't ship and JNI-aborts the process.
    // Instead native code registers the methods explicitly (RegisterNatives in
    // ge_android_ds.cpp, called from GeApp::OnConfigurePaths) early in
    // android_main -- long before renderLive gates the first call from here.
    private static final String TAG = "GEBOOT";
    // A healthy boot creates its swapchain ~2s after launch and reaches a live
    // render (rendered#65) within ~5s; this window leaves a wide margin (incl. a
    // cold shader cache on first run) while keeping failed-boot retries quick.
    // 45s, not 16s: on an Ayn Thor a cold boot spends ~10s in Vulkan pipeline
    // creation alone (211 pipelines) and first render lands around 25s. The old
    // 16s budget killed every attempt, burned all MAX_BOOT_ATTEMPTS and left the
    // app dead, even though the guest was booting normally.
    private static final int BOOT_WATCHDOG_MS = 45000;
    private static final int POLL_MS = 2000;
    private static final int MAX_BOOT_ATTEMPTS = 10;
    private static final String ATTEMPT_EXTRA = "ge_boot_attempt";

    // Real-render counter, logged as "GEGPU rendered#N" every 64 frames; N>=65
    // means >=64 frames actually reached the screen = a live render loop. We gate
    // on this, NOT on "GEGPU present#", because present# (and the CP swap counter)
    // keep advancing on a WEDGED boot -- VdSwap still fires while render is skipped
    // every frame -- so a frozen boot would be mistaken for "live". "rendered#" is
    // emitted only from the drawn branch of ge_dbg_now (presented:=submit), so it
    // stops the instant the game freezes, letting the loader relaunch and re-roll
    // the residual ~50% boot race.
    private static final int RENDER_THRESHOLD = 65;

    private volatile boolean relaunching;
    /** The game has been told the app left the front (tellGameAway). Main thread only. */
    private boolean awayTold;
    /** The pause menu is up (set from native code through setMenuOpen). */
    private volatile boolean menuOpen;
    private volatile boolean stopWatchdog;

    /** True while a game screen exists in this process (see GameLaunch). */
    private static volatile boolean gameAlive;

    static boolean isGameAlive() {
        return gameAlive;
    }

    /**
     * How long the native side gets to shut down by itself once Android has
     * destroyed the game screen, before the process is ended regardless.
     */
    private static final int EXIT_AFTER_DESTROY_MS = 2500;
    private int attempt;
    private Thread watchdogThread;

    // Boots that have not reached gameplay yet (see BootState), and the heat
    // lines for shell.log (see ShellDiag.Heat).
    private File bootStateFile;
    private ShellDiag.Heat heat;
    private String lastDisplayDescription;

    // Loading overlay (own thread; main Looper is unusable while the guest wedges)
    private HandlerThread overlayThread;
    private Handler overlayHandler;
    private View overlayView;
    private TextView overlayText;       // the typed line: the retry count, or the error
    private View overlayHeading;        // LOADING and its dots
    private TextView overlayDots;
    private ProgressBar overlaySpinner;
    private int dotPhase;

    // Dual-screen weapon menu (AYN Thor secondary display). The Presentation hosts
    // a SurfaceView whose Surface is handed to native code; native renders the
    // ImGui weapon menu into it. Null whenever there is no secondary display
    // (single-screen fallback).
    private DisplayManager displayManager;
    private DisplayManager.DisplayListener displayListener;
    private WeaponMenuPresentation weaponPresentation;

    // On-screen touch controls (ordinary phones/tablets with no controller). A
    // translucent, non-focusable panel window over the game; shown per the
    // ge_touch_controls policy and controller presence (InputManager).
    private InputManager inputManager;
    private InputManager.InputDeviceListener inputDeviceListener;
    private TouchControlsView touchView;
    private boolean touchOverlayAdded;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        gameAlive = true;
        attempt = getIntent() != null ? getIntent().getIntExtra(ATTEMPT_EXTRA, 0) : 0;

        // Start each launch with a fresh log so the watchdog only sees THIS
        // process's "rendered#" markers (the runtime appends across launches).
        // The previous log is set aside and bundled rather than deleted, so the
        // evidence of a crash or a bad session survives the next launch.
        File filesDir = null;
        try {
            filesDir = getExternalFilesDir(null);
        } catch (Throwable t) {
            // best-effort
        }
        if (filesDir != null) {
            ShellLog.init(filesDir);
            // Counted as failed until frames are on screen (bootWatchdogRun).
            bootStateFile = new File(filesDir, "boot.state");
            int failedBoots = BootState.read(bootStateFile) + 1;
            BootState.write(bootStateFile, failedBoots);
            ShellDiag.log("---- start ----");
            ShellDiag.logHeader(this, attempt, failedBoots);
            ShellDiag.logLastExit(this, filesDir);
            if (LogBundle.stashPrevious(filesDir)) {
                startLogBundle(filesDir);
            }
        }

        // First-install shader/pipeline storage seed: gives the runtime's
        // boot-time precompile something to chew on, so first-shot pipeline
        // compiles happen behind the loader screen instead of mid-combat.
        seedShaderStorageFromAssets();

        super.onCreate(savedInstanceState);

        // Force the window to fill the display (the dual-screen WM left it 0x0).
        WindowManager.LayoutParams lp = getWindow().getAttributes();
        lp.width = WindowManager.LayoutParams.MATCH_PARENT;
        lp.height = WindowManager.LayoutParams.MATCH_PARENT;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            lp.layoutInDisplayCutoutMode =
                WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        }
        getWindow().setAttributes(lp);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);

        hideSystemUi();

        lastDisplayDescription = ShellDiag.describeDisplay(this);
        ShellDiag.log("display " + lastDisplayDescription);
        heat = new ShellDiag.Heat(this);
        heat.start();

        overlayThread = new HandlerThread("ge-overlay");
        overlayThread.start();
        overlayHandler = new Handler(overlayThread.getLooper());

        ShellDiag.log("boot attempt " + attempt + " -> watchdog armed (" + BOOT_WATCHDOG_MS + "ms)");
        watchdogThread = new Thread(this::bootWatchdogRun, "ge-boot-watchdog");
        watchdogThread.setDaemon(true);
        watchdogThread.start();

        // Watch for a secondary display appearing/disappearing (dock, hotplug).
        // The actual binding is (re)established in onResume / onDisplay* below.
        displayManager = (DisplayManager) getSystemService(Context.DISPLAY_SERVICE);
        if (displayManager != null) {
            displayListener = new DisplayManager.DisplayListener() {
                @Override public void onDisplayAdded(int displayId) { updateSecondaryDisplay(); }
                @Override public void onDisplayRemoved(int displayId) { updateSecondaryDisplay(); }
                @Override public void onDisplayChanged(int displayId) {
                    updateSecondaryDisplay();
                    noteDisplayChange();
                }
            };
            displayManager.registerDisplayListener(displayListener, null);
        }

        // Watch for controllers connecting/disconnecting so the on-screen touch
        // controls can auto-hide/appear. Callbacks are delivered on this (main)
        // thread's looper (null handler), where View/WindowManager ops are legal.
        inputManager = (InputManager) getSystemService(Context.INPUT_SERVICE);
        if (inputManager != null) {
            inputDeviceListener = new InputManager.InputDeviceListener() {
                @Override public void onInputDeviceAdded(int deviceId) { updateTouchControls(); }
                @Override public void onInputDeviceRemoved(int deviceId) { updateTouchControls(); }
                @Override public void onInputDeviceChanged(int deviceId) { updateTouchControls(); }
            };
            inputManager.registerInputDeviceListener(inputDeviceListener, null);
        }
    }

    /**
     * Zip the previous session's logs in the background. Shared storage first
     * (Download/Grishenko/logs: reachable from a file manager or over USB),
     * the app's own folder if that cannot be written.
     */
    private void startLogBundle(final File filesDir) {
        Thread t = new Thread(() -> {
            try {
                File preferred = new File(
                    Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS),
                    "Grishenko/logs");
                File fallback = new File(filesDir, "logs");
                // Named after when that session's log was last written.
                long ended = new File(filesDir, "ge.prev.log").lastModified();
                String stamp = new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US)
                    .format(new Date(ended > 0 ? ended : System.currentTimeMillis()));
                File zip = LogBundle.write(filesDir, preferred, fallback, stamp);
                if (zip != null) {
                    LogBundle.prune(zip.getParentFile());
                    ShellDiag.log("previous session's logs saved: " + zip.getAbsolutePath());
                } else {
                    ShellDiag.warn("previous session's logs could not be saved");
                }
            } catch (Throwable e) {
                ShellDiag.warn("log bundle failed: " + e);
            }
        }, "ge-logbundle");
        t.setDaemon(true);
        t.setPriority(Thread.MIN_PRIORITY);
        t.start();
    }

    /** Log a screen mode / refresh rate change (the listener also fires for other reasons). */
    private void noteDisplayChange() {
        String now = ShellDiag.describeDisplay(this);
        if (!now.equals(lastDisplayDescription)) {
            lastDisplayDescription = now;
            ShellDiag.log("display changed " + now);
        }
    }

    /**
     * Restart the app. Called from native code (ge::LaunchSelfDetached in
     * ge_hooks.cpp) for the pause menu's "restart to apply" buttons, after the
     * settings have been saved. Does not return: relaunchSelf ends the process
     * once the new launch is queued.
     */
    public void requestRestart() {
        ShellDiag.log("restart requested by the game");
        if (bootStateFile != null) {
            BootState.write(bootStateFile, 0);  // deliberate, not a failed boot
        }
        relaunchSelf(0);
    }

    /**
     * Close the game and open the setup screen so another game folder can be
     * chosen. Called from native code (ge::shell::RequestChangeFolder) for the
     * pause menu's "Change game folder", after the settings have been saved.
     * Does not return: the process ends once the setup screen is queued, the
     * same way a restart does it.
     */
    public void requestChangeFolder() {
        ShellDiag.log("change of game folder requested by the game");
        if (bootStateFile != null) {
            BootState.write(bootStateFile, 0);  // deliberate, not a failed boot
        }
        Intent intent = new Intent(this, GameSetupActivity.class);
        intent.putExtra(GameSetupActivity.EXTRA_CHANGE_FOLDER, true);
        replaceProcessWith(intent);
    }

    /**
     * Close the game and open the saved games screen, where they can be
     * exported and imported. Called from native code (ge::shell::RequestSaves)
     * for the pause menu's "Export or import saves", after the settings have
     * been saved. Does not return: the saved games can only be swapped while
     * the game is not running, so the process ends as for a change of folder.
     */
    public void requestSaves() {
        ShellDiag.log("saved games screen requested by the game");
        if (bootStateFile != null) {
            BootState.write(bootStateFile, 0);  // deliberate, not a failed boot
        }
        replaceProcessWith(new Intent(this, SavesActivity.class));
    }

    /**
     * Close the game and open the online play screen, where the name and the
     * server are typed. Called from native code (ge::shell::RequestOnline)
     * for the pause menu's "Online play", after the settings have been saved.
     * Does not return: the game reads what is typed there when it starts.
     */
    public void requestOnline() {
        ShellDiag.log("online play screen requested by the game");
        if (bootStateFile != null) {
            BootState.write(bootStateFile, 0);  // deliberate, not a failed boot
        }
        replaceProcessWith(new Intent(this, OnlineActivity.class));
    }

    /**
     * Close the game for good. Called from native code (ge::shell::RequestQuit)
     * for the pause menu's "Quit game", after the settings have been saved and
     * the game's own threads told to stop. Does not return.
     *
     * <p>The game cannot simply finish its screen and wait to be destroyed:
     * once the native side stops answering, Android never gets as far as
     * onDestroy, and the process stayed behind, unseen, with the screen gone.
     * So the screen is closed and taken off the recent-apps list, and then the
     * process is ended here.
     */
    public void requestQuit() {
        ShellDiag.log("quit requested by the game");
        if (bootStateFile != null) {
            BootState.write(bootStateFile, 0);  // deliberate, not a failed boot
        }
        relaunching = true;  // stands the boot watchdog down
        gameAlive = false;
        try {
            runOnUiThread(this::finishAndRemoveTask);
        } catch (Throwable t) {
            Log.e(TAG, "closing the game screen failed", t);
        }
        try {
            Thread.sleep(300);
        } catch (InterruptedException ignored) {
        }
        ShellDiag.log("quit -> ending process");
        endProcess();
    }

    /**
     * Whether the game's own picture is what the player sees: false while the
     * loading screen, or the error it turns into, is still over it. Called
     * from native code (ge::shell::GameOnScreen) so that Back leaves the game
     * then, where a pause menu would open unseen underneath.
     */
    public boolean gameOnScreen() {
        return renderLive;
    }

    /**
     * Tell the shell the pause menu has opened or closed. Called from native
     * code (ge::shell::SetMenuOpen). The on-screen controls sit above the
     * game's picture, so they would cover the menu and take its taps.
     */
    public void setMenuOpen(boolean open) {
        menuOpen = open;
        runOnUiThread(this::updateTouchControls);
    }

    /**
     * The menu's SHARE LOGS: packs this session's logs and the last one's, with
     * the settings, and opens Android's share sheet for the player to pick
     * where the bundle goes. Who the player is online and where they play is
     * left out of it (see LogBundle.writeForSharing). Called from native code
     * (ge::shell::ShareLogs), which has just flushed its log. False if there
     * was nothing to pack or it could not be packed.
     */
    public boolean shareLogs() {
        try {
            File filesDir = getExternalFilesDir(null);
            if (filesDir == null) {
                ShellDiag.log("share logs: the app's folder is not available");
                return false;
            }
            String stamp = new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(new Date());
            final File zip =
                LogBundle.writeForSharing(filesDir, LogShareProvider.folder(this), stamp);
            if (zip == null) {
                ShellDiag.log("share logs: nothing could be packed");
                return false;
            }
            ShellDiag.log("share logs: " + zip.getName() + " (" + zip.length() + " bytes)");
            final Uri uri = LogShareProvider.uriFor(this, zip);
            runOnUiThread(() -> {
                try {
                    Intent send = new Intent(Intent.ACTION_SEND);
                    send.setType("application/zip");
                    send.putExtra(Intent.EXTRA_STREAM, uri);
                    send.putExtra(Intent.EXTRA_SUBJECT, "GoldenEye 007 logs");
                    send.setClipData(ClipData.newRawUri(zip.getName(), uri));
                    send.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
                    startActivity(Intent.createChooser(send, "Share logs"));
                } catch (Throwable t) {
                    ShellDiag.log("share logs: the share sheet did not open: " + t);
                }
            });
            return true;
        } catch (Throwable t) {
            ShellDiag.log("share logs failed: " + t);
            return false;
        }
    }

    /**
     * Moves a screenshot the game has written into the device's Pictures, in
     * the album "GoldenEye 007", where the gallery shows it. Needs no
     * permission: an app may add pictures of its own. Called from native code
     * (ge::shell::PublishScreenshot) on the thread that wrote the file. False
     * if the picture stays where it was written.
     */
    public boolean publishScreenshot(String path) {
        Uri added = null;
        ContentResolver resolver = getContentResolver();
        try {
            File file = new File(path);
            if (!file.isFile()) {
                return false;
            }
            ContentValues values = new ContentValues();
            values.put(MediaStore.Images.Media.DISPLAY_NAME, file.getName());
            values.put(MediaStore.Images.Media.MIME_TYPE, "image/png");
            values.put(MediaStore.Images.Media.RELATIVE_PATH,
                    Environment.DIRECTORY_PICTURES + "/GoldenEye 007");
            values.put(MediaStore.Images.Media.IS_PENDING, 1);
            added = resolver.insert(
                    MediaStore.Images.Media.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY),
                    values);
            if (added == null) {
                return false;
            }
            try (InputStream in = new FileInputStream(file);
                 OutputStream out = resolver.openOutputStream(added)) {
                if (out == null) {
                    throw new java.io.IOException("the new picture could not be opened");
                }
                byte[] buffer = new byte[1 << 16];
                for (int n = in.read(buffer); n > 0; n = in.read(buffer)) {
                    out.write(buffer, 0, n);
                }
            }
            values.clear();
            values.put(MediaStore.Images.Media.IS_PENDING, 0);
            resolver.update(added, values, null, null);
            file.delete();
            ShellDiag.log("screenshot moved to Pictures/GoldenEye 007: " + file.getName());
            return true;
        } catch (Throwable t) {
            ShellDiag.log("screenshot stays in the app folder: " + t);
            if (added != null) {
                try {
                    resolver.delete(added, null, null);  // no half-written picture in the gallery
                } catch (Throwable ignored) {
                    // nothing more to do
                }
            }
            return false;
        }
    }

    /**
     * The battery, for the menu: its charge in percent, plus 1000 while it is
     * charging, or -1 if the device will not say. Called from native code
     * (ge::shell::BatteryStatus) now and then while the menu is open.
     */
    public int batteryStatus() {
        try {
            BatteryManager battery = (BatteryManager) getSystemService(Context.BATTERY_SERVICE);
            if (battery == null) {
                return -1;
            }
            int percent = battery.getIntProperty(BatteryManager.BATTERY_PROPERTY_CAPACITY);
            if (percent < 0 || percent > 100) {
                return -1;  // Integer.MIN_VALUE where the property is not supported
            }
            return percent + (battery.isCharging() ? 1000 : 0);
        } catch (Throwable t) {
            return -1;
        }
    }

    /**
     * Whether the owner has the device showing times as 21:05 and not 9:05 PM.
     * Called from native code (ge::shell::Clock24) when the menu opens.
     */
    public boolean clock24() {
        try {
            return DateFormat.is24HourFormat(this);
        } catch (Throwable t) {
            return true;
        }
    }

    /**
     * How hot Android says the device is (PowerManager.THERMAL_STATUS_*: 0 none
     * to 6 shutdown), or -1 where it cannot say (before Android 10). Called
     * from native code (ge::shell::HeatStatus) every few seconds by the thread
     * that decides whether the larger resolution has to be given up.
     */
    public int heatStatus() {
        try {
            if (Build.VERSION.SDK_INT < 29) {
                return -1;
            }
            PowerManager power = (PowerManager) getSystemService(Context.POWER_SERVICE);
            return power != null ? power.getCurrentThermalStatus() : -1;
        } catch (Throwable t) {
            return -1;
        }
    }

    /**
     * How the picture is turned on the screen, in quarter turns
     * (Surface.ROTATION_0 to ROTATION_270). Called from native code
     * (ge::shell::ScreenRotation) by the thread that reads the gyroscope: the
     * gyroscope's axes are the panel's, not the picture's.
     */
    public int screenRotation() {
        try {
            return getWindowManager().getDefaultDisplay().getRotation();
        } catch (Throwable t) {
            return 0;
        }
    }

    private Rumble rumble;              // main thread only
    private RumbleMotors rumbleMotors;  // main thread only
    private boolean rumbleSeen;

    /**
     * The game asking for rumble: two motor speeds (0 to 65535; both nothing
     * means stop) and where the player wants it (Rumble.AUTOMATIC and the
     * rest). Called from native code (ge::shell::Rumble) on whichever thread
     * the game asked from.
     */
    public void rumble(final int left, final int right, final int with) {
        runOnUiThread(() -> {
            if (rumble == null) {
                rumbleMotors = new RumbleMotors(this);
                rumble = new Rumble(rumbleMotors);
            }
            if (!rumbleSeen && (left != 0 || right != 0)) {
                rumbleSeen = true;
                ShellDiag.log("rumble: first request, left=" + left + " right=" + right + " with=" + with);
            }
            rumble.request(left, right, with, SystemClock.uptimeMillis());
        });
    }

    /**
     * The screen's size in real pixels, long side first, or two zeroes if it
     * cannot be read. Called from native code (ge::shell::ScreenSize) while the
     * menu's fonts are made, which is before the game has a surface to measure.
     */
    public int[] screenSize() {
        try {
            Display.Mode mode = getWindowManager().getDefaultDisplay().getMode();
            int a = mode.getPhysicalWidth();
            int b = mode.getPhysicalHeight();
            return new int[] {Math.max(a, b), Math.min(a, b)};
        } catch (Throwable t) {
            ShellDiag.warn("could not read the screen's size: " + t);
            return new int[] {0, 0};
        }
    }

    /**
     * The refresh rates the screen offers at the size it is running at, in Hz,
     * ascending. Called from native code (ge::shell::RefreshRates) to fill the
     * menu's "Screen refresh" choices. Empty if they cannot be read.
     */
    public int[] supportedRefreshRates() {
        try {
            Display display = getWindowManager().getDefaultDisplay();
            Display.Mode current = display.getMode();
            Display.Mode[] modes = display.getSupportedModes();
            float[] rates = new float[modes.length];
            int n = 0;
            for (Display.Mode mode : modes) {
                if (mode.getPhysicalWidth() == current.getPhysicalWidth()
                        && mode.getPhysicalHeight() == current.getPhysicalHeight()) {
                    rates[n++] = mode.getRefreshRate();
                }
            }
            return RefreshRates.fromModes(java.util.Arrays.copyOf(rates, n));
        } catch (Throwable t) {
            ShellDiag.warn("could not read the screen's refresh rates: " + t);
            return new int[0];
        }
    }

    /**
     * Copy bundled shader-storage seed files (assets/shader_seed/*) into the
     * runtime's cache dir, only when absent. tmp+rename so a mid-copy kill
     * can't leave a truncated file; every failure is non-fatal (the game just
     * boots seedless, as before this feature). See
     * docs/superpowers/specs/2026-07-11-shader-seed-bundling-design.md.
     */
    private void seedShaderStorageFromAssets() {
        try {
            String[] names = getAssets().list("shader_seed");
            if (names == null || names.length == 0) {
                return;
            }
            File destDir = new File(getExternalFilesDir(null), "cache/shaders/shareable");
            byte[] buf = new byte[65536];
            for (String name : names) {
                try {
                    File dest = new File(destDir, name);
                    if (dest.exists()) {
                        continue;
                    }
                    if (!destDir.isDirectory() && !destDir.mkdirs()) {
                        Log.w(TAG, "shader seed: cannot create " + destDir);
                        return;
                    }
                    File tmp = new File(destDir, name + ".tmp");
                    long bytes = 0;
                    try (InputStream in = getAssets().open("shader_seed/" + name);
                         OutputStream out = new FileOutputStream(tmp)) {
                        int n;
                        while ((n = in.read(buf)) != -1) {
                            out.write(buf, 0, n);
                            bytes += n;
                        }
                    }
                    if (tmp.renameTo(dest)) {
                        Log.i(TAG, "shader seed: copied " + name + " (" + bytes + " bytes)");
                    } else {
                        Log.w(TAG, "shader seed: rename failed for " + name);
                        tmp.delete();
                    }
                } catch (Throwable t) {
                    Log.w(TAG, "shader seed: copy failed for " + name + " (continuing)", t);
                }
            }
        } catch (Throwable t) {
            Log.w(TAG, "shader seed: copy failed (continuing without)", t);
        }
    }

    @Override
    public void onAttachedToWindow() {
        super.onAttachedToWindow();
        // The window now has a token (needed for the sub-panel overlay). This runs
        // on the main thread before the native surface is created, i.e. before the
        // guest can wedge it - hand the token to the overlay thread to show the
        // spinner.
        final IBinder token = getWindow().getDecorView().getWindowToken();
        if (token != null && overlayHandler != null) {
            overlayHandler.post(() -> showOverlay(token));
        }
    }

    /**
     * Runs on its own thread. Polls until the guest starts presenting frames (=
     * boot succeeded; remove the spinner) or the deadline passes with no frames (=
     * wedged boot, so relaunch a fresh process to re-roll the startup race).
     */
    private void bootWatchdogRun() {
        long deadline = SystemClock.elapsedRealtime() + BOOT_WATCHDOG_MS;
        while (SystemClock.elapsedRealtime() < deadline) {
            try {
                Thread.sleep(POLL_MS);
            } catch (InterruptedException e) {
                return;
            }
            if (stopWatchdog || relaunching) {
                return;
            }
            if (hasStartedPresenting()) {
                ShellDiag.log("boot attempt " + attempt + " OK (presenting)");
                clearFailedBoots();
                hideOverlay();
                // The render loop is live, so native init (including the
                // RegisterNatives for the dual-screen JNI methods) finished long
                // ago -- it is now safe to bring up the second-screen menu.
                renderLive = true;
                runOnUiThread(this::updateSecondaryDisplay);
                runOnUiThread(this::updateTouchControls);
                return;
            }
            String missing = readMissingFilesError();
            if (missing != null) {
                // Native vetoed the guest launch (required game files absent)
                // and stays alive; this boot is not a wedge to retry -- turn
                // the spinner into the error screen and stop.
                ShellDiag.warn("boot attempt " + attempt + " -> missing game files, showing error");
                clearFailedBoots();  // not something a settings reset would fix
                showBootError(missing);
                return;
            }
        }
        if (stopWatchdog || relaunching) {
            return;
        }
        String missing = readMissingFilesError();
        if (missing != null) {
            ShellDiag.warn("boot attempt " + attempt + " -> missing game files, showing error");
            clearFailedBoots();
            showBootError(missing);
            return;
        }
        if (attempt + 1 >= MAX_BOOT_ATTEMPTS) {
            ShellDiag.warn("boot stalled after " + MAX_BOOT_ATTEMPTS + " attempts; giving up");
            return;
        }
        ShellDiag.warn("boot attempt " + attempt + " STALLED (no frames) -> relaunching");
        relaunchSelf(attempt + 1);
    }

    private void clearFailedBoots() {
        if (bootStateFile != null) {
            BootState.write(bootStateFile, 0);
        }
    }

    /**
     * If the native asset check refused to launch, ge.log carries GEMISSING
     * markers (summary line first, then up to 50 file= lines). Returns a
     * user-facing message built from them, or null when no marker is present.
     *
     * Also recognizes the runtime's "Entrypoint XEX not found" error: with
     * default.xex absent (e.g. a completely empty install -- every new user's
     * first run) the runtime aborts BEFORE the manifest check can run, so no
     * GEMISSING markers exist and only this line names the failure.
     */
    private String readMissingFilesError() {
        File log = new File(getExternalFilesDir(null), "ge.log");
        if (!log.exists()) {
            return null;
        }
        int total = -1;
        StringBuilder files = new StringBuilder();
        int listed = 0;
        try (BufferedReader r = new BufferedReader(new FileReader(log))) {
            String line;
            while ((line = r.readLine()) != null) {
                if (line.contains("Entrypoint XEX not found")) {
                    return "Game files not found (default.xex is missing).\n\n"
                         + "Close and reopen the app to select the folder your\n"
                         + "GoldenEye 007 dump is in.";
                }
                int idx = line.indexOf("GEMISSING total=");
                if (idx >= 0) {
                    int j = idx + "GEMISSING total=".length();
                    int n = 0;
                    while (j < line.length() && Character.isDigit(line.charAt(j))) {
                        n = n * 10 + (line.charAt(j) - '0');
                        j++;
                    }
                    total = n;
                    continue;
                }
                idx = line.indexOf("GEMISSING file=");
                if (idx >= 0 && listed < 8) {
                    files.append('\n').append(line.substring(idx + "GEMISSING file=".length()).trim());
                    listed++;
                }
            }
        } catch (Throwable t) {
            return null;
        }
        if (total < 0) {
            return null;
        }
        StringBuilder msg = new StringBuilder();
        msg.append("Missing ").append(total).append(" required game file")
           .append(total == 1 ? "" : "s").append(':').append(files);
        if (total > listed) {
            msg.append("\n...and ").append(total - listed).append(" more");
        }
        // Reopening lands on GameSetupActivity, not here: the native check left
        // ge_missing_files.txt behind, which that screen treats as "the last
        // launch was rejected" and offers the folder picker again.
        msg.append("\n\nClose and reopen the app to select a complete dump.\n")
           .append("(full list: files/user/ge_missing_files.txt)");
        return msg.toString();
    }

    /** Turn the loading overlay into a persistent error screen (no retry). */
    private void showBootError(String message) {
        if (overlayHandler == null) {
            return;
        }
        overlayHandler.post(() -> {
            if (overlayView == null || overlayText == null) {
                return;
            }
            overlayHandler.removeCallbacks(dotRunnable);  // stop "Loading..." updates
            if (overlaySpinner != null) {
                overlaySpinner.setVisibility(View.GONE);
            }
            if (overlayHeading != null) {
                overlayHeading.setVisibility(View.GONE);
            }
            overlayText.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
            overlayText.setTextColor(DossierSheet.INK);
            overlayText.setText(message);
        });
    }

    /** True once the native runtime has a LIVE render loop (>= RENDER_THRESHOLD real frames). */
    private boolean hasStartedPresenting() {
        File log = new File(getExternalFilesDir(null), "ge.log");
        if (!log.exists()) {
            return false;
        }
        try (BufferedReader r = new BufferedReader(new FileReader(log))) {
            String line;
            while ((line = r.readLine()) != null) {
                int idx = line.indexOf("rendered#");
                if (idx < 0) {
                    continue;
                }
                int j = idx + "rendered#".length();
                int n = 0;
                while (j < line.length() && Character.isDigit(line.charAt(j))) {
                    n = n * 10 + (line.charAt(j) - '0');
                    j++;
                }
                if (n >= RENDER_THRESHOLD) {
                    return true;
                }
            }
        } catch (Throwable t) {
            // If we can't read it, assume not presenting (safer to retry).
        }
        return false;
    }

    /**
     * Relaunch a fresh process. Called from the watchdog thread while this
     * activity is still the foreground task, so starting the new activity is a
     * foreground launch (not subject to Android 10+ background-launch limits).
     * We then hard-exit because NativeActivity does not cleanly tear down the
     * spinning guest threads on finish(); the queued launch spawns a fresh
     * process. (Same idea as ProcessPhoenix.)
     */
    private void relaunchSelf(int nextAttempt) {
        Intent intent = new Intent(this, GoldenEyeActivity.class);
        intent.putExtra(ATTEMPT_EXTRA, nextAttempt);
        replaceProcessWith(intent);
    }

    /** Queue the given screen in a fresh task, then end this process. Does not return. */
    private void replaceProcessWith(Intent intent) {
        relaunching = true;
        try {
            intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
            startActivity(intent);
        } catch (Throwable t) {
            Log.e(TAG, "relaunch failed", t);
        }
        try {
            Thread.sleep(150);
        } catch (InterruptedException ignored) {
        }
        // Hard-exit to kill the wedged guest threads; the queued launch brings up
        // a fresh process (which shows its own spinner) to re-roll the boot race.
        Runtime.getRuntime().exit(0);
    }

    // --- Loading overlay (all View ops on overlayThread) --------------------

    private void showOverlay(IBinder token) {
        if (overlayView != null) {
            return;
        }
        try {
            // The same folder as the setup screens, with the logo printed on it.
            DossierSheet.Loading card = DossierSheet.loading(this);
            overlaySpinner = card.spinner;
            overlayText = card.text;
            overlayHeading = card.heading;
            overlayDots = card.dots;
            overlayView = card.root;

            WindowManager.LayoutParams wlp = new WindowManager.LayoutParams();
            wlp.type = WindowManager.LayoutParams.TYPE_APPLICATION_PANEL;
            wlp.token = token;
            wlp.width = WindowManager.LayoutParams.MATCH_PARENT;
            wlp.height = WindowManager.LayoutParams.MATCH_PARENT;
            wlp.format = PixelFormat.OPAQUE;
            wlp.flags = WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
                      | WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL
                      | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN
                      | WindowManager.LayoutParams.FLAG_FULLSCREEN
                      | WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON;
            wlp.gravity = Gravity.CENTER;

            getWindowManager().addView(overlayView, wlp);
            overlayHandler.post(dotRunnable);
        } catch (Throwable t) {
            Log.e(TAG, "overlay show failed", t);
            overlayView = null;
            overlayText = null;
            overlayHeading = null;
            overlayDots = null;
            overlaySpinner = null;
        }
    }

    // Method reference (not an anonymous class) so javac emits no extra .class
    // file - the manual APK build dexes only GoldenEyeActivity.class.
    private final Runnable dotRunnable = this::animateDots;

    private void animateDots() {
        if (overlayView == null || overlayText == null) {
            return;
        }
        dotPhase = (dotPhase + 1) & 3;
        if (overlayDots != null) {
            overlayDots.setText("...".substring(0, dotPhase));
        }
        overlayText.setText(attempt > 0 ? "(retry " + attempt + ")" : "");
        overlayHandler.postDelayed(dotRunnable, 450);
    }

    private void hideOverlay() {
        if (overlayHandler == null) {
            return;
        }
        overlayHandler.post(() -> {
            overlayHandler.removeCallbacks(dotRunnable);
            if (overlayView != null) {
                try {
                    getWindowManager().removeViewImmediate(overlayView);
                } catch (Throwable t) {
                    // ignore
                }
                overlayView = null;
                overlayText = null;
                overlayHeading = null;
                overlayDots = null;
                overlaySpinner = null;
            }
        });
    }

    private int dp(int v) {
        return Math.round(v * getResources().getDisplayMetrics().density);
    }

    // --- Dual-screen weapon menu --------------------------------------------

    @Override
    protected void onResume() {
        super.onResume();
        ShellDiag.log("resume");
        tellGameAway(false);
        if (heat != null) {
            heat.resume();
        }
        updateSecondaryDisplay();
        updateTouchControls();
    }

    @Override
    protected void onPause() {
        ShellDiag.log("pause");
        tellGameAway(true);
        if (rumble != null) {
            rumble.stop();  // nothing goes on shaking in a pocket
        }
        if (heat != null) {
            heat.pause();
        }
        // Drop the secondary surface while backgrounded; native tears its surface
        // down cleanly and re-creates it on the next resume.
        teardownSecondaryDisplay();
        removeTouchOverlay();
        super.onPause();
    }

    /**
     * Tell the game the app has left the front (Home, another app, the screen
     * turning off) or has come back, so that it can stand still meanwhile.
     *
     * Leaving is only reported once the game's own picture is on screen:
     * before that the game is still starting, which must not be interrupted,
     * and the native method may not be registered yet. Coming back is reported
     * only if leaving was.
     */
    private void tellGameAway(boolean away) {
        if (away == awayTold || (away && !renderLive)) {
            return;
        }
        try {
            nativeAppAway(away);
            awayTold = away;
            ShellDiag.log(away ? "told the game: app left the front" : "told the game: app is back");
        } catch (UnsatisfiedLinkError e) {
            // An older native library: the game carries on as it always did.
            ShellDiag.log("away not reported: " + e.getMessage());
        }
    }

    private native void nativeAppAway(boolean away);

    /** Bring the weapon menu up if a secondary display exists, else tear it down. */
    private void updateSecondaryDisplay() {
        // Wait for a live render loop before creating the presentation: it keeps
        // the boot visuals clean AND guarantees the native side has registered
        // the JNI methods below (RegisterNatives runs early in android_main,
        // rendered#65 comes seconds later).
        if (!renderLive) {
            return;
        }
        Display secondary = pickSecondaryDisplay();
        if (secondary == null) {
            teardownSecondaryDisplay();   // single-screen fallback
            return;
        }
        if (weaponPresentation != null) {
            if (weaponPresentation.getDisplay() != null
                    && weaponPresentation.getDisplay().getDisplayId() == secondary.getDisplayId()
                    && weaponPresentation.isShowing()) {
                return;  // already showing on this display
            }
            teardownSecondaryDisplay();
        }
        try {
            weaponPresentation = new WeaponMenuPresentation(this, secondary, this);
            weaponPresentation.show();
            Log.i(TAG, "weapon menu presentation shown on display " + secondary.getDisplayId());
        } catch (Throwable t) {
            Log.e(TAG, "failed to show weapon menu presentation", t);
            weaponPresentation = null;
        }
    }

    /** The first non-default (presentation) display, or null on a single-screen device. */
    private Display pickSecondaryDisplay() {
        if (displayManager == null) {
            return null;
        }
        Display[] presentation =
            displayManager.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION);
        if (presentation != null && presentation.length > 0) {
            return presentation[0];
        }
        for (Display d : displayManager.getDisplays()) {
            if (d.getDisplayId() != Display.DEFAULT_DISPLAY) {
                return d;
            }
        }
        return null;
    }

    private void teardownSecondaryDisplay() {
        if (weaponPresentation != null) {
            try {
                weaponPresentation.dismiss();
            } catch (Throwable t) {
                // ignore
            }
            weaponPresentation = null;
        }
        releaseSecondarySurface();
    }

    // Called by WeaponMenuPresentation on the main thread. The try/catch is a
    // failsafe: renderLive gating means RegisterNatives has always run by the
    // time these are reachable, but a dropped registration must degrade to
    // "no second-screen menu", never crash the game.
    void provideSecondarySurface(Surface surface, int width, int height) {
        try {
            nativeProvideSecondaryDisplaySurface(surface, width, height);
            secondarySurfaceProvided = true;
        } catch (UnsatisfiedLinkError e) {
            Log.e(TAG, "DS natives not registered; second screen disabled", e);
        }
    }

    void releaseSecondarySurface() {
        // Skip the JNI call when nothing was ever handed to native (every
        // onPause on a single-screen device goes through here).
        if (!secondarySurfaceProvided) {
            return;
        }
        secondarySurfaceProvided = false;
        try {
            nativeReleaseSecondaryDisplaySurface();
        } catch (UnsatisfiedLinkError e) {
            Log.e(TAG, "DS natives not registered on release", e);
        }
    }

    private boolean secondarySurfaceProvided;
    private volatile boolean renderLive;

    void forwardSecondaryTouch(int pointerId, int action, float x, float y) {
        if (!secondarySurfaceProvided) {
            return;
        }
        try {
            nativeSecondaryTouch(pointerId, action, x, y);
        } catch (UnsatisfiedLinkError e) {
            Log.e(TAG, "DS natives not registered on touch", e);
        }
    }

    // Implemented in src/ge_android_ds.cpp (libge.so).
    private native void nativeProvideSecondaryDisplaySurface(Surface surface, int width, int height);
    private native void nativeReleaseSecondaryDisplaySurface();
    private native void nativeSecondaryTouch(int pointerId, int action, float x, float y);

    // --- On-screen touch controls -------------------------------------------

    /** True if a real (non-virtual) gamepad/joystick is currently connected. */
    private boolean hasGamepad() {
        if (inputManager == null) {
            return false;
        }
        for (int id : inputManager.getInputDeviceIds()) {
            InputDevice d = inputManager.getInputDevice(id);
            if (d == null || d.isVirtual()) {
                continue;
            }
            int sources = d.getSources();
            boolean gamepad = (sources & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD;
            boolean joystick = (sources & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK;
            if (gamepad || joystick) {
                return true;
            }
        }
        return false;
    }

    /**
     * Show or hide the touch overlay per ge_touch_controls (auto|on|off),
     * controller presence and whether the pause menu is up
     * (TouchOverlayPolicy). Gated on renderLive so it never fights the boot
     * visuals / precedes native JNI registration. Main-thread only.
     */
    private void updateTouchControls() {
        if (!renderLive) {
            return;
        }
        if (TouchOverlayPolicy.shouldShow(touchControlsMode(), hasGamepad(), menuOpen)) {
            addTouchOverlay();
        } else {
            removeTouchOverlay();
        }
    }

    private void addTouchOverlay() {
        if (touchOverlayAdded) {
            return;
        }
        final IBinder token = getWindow().getDecorView().getWindowToken();
        if (token == null) {
            return;
        }
        try {
            if (touchView == null) {
                touchView = new TouchControlsView(this, this);
            }
            touchView.refreshConfig();
            WindowManager.LayoutParams wlp = new WindowManager.LayoutParams();
            wlp.type = WindowManager.LayoutParams.TYPE_APPLICATION_PANEL;
            wlp.token = token;
            wlp.width = WindowManager.LayoutParams.MATCH_PARENT;
            wlp.height = WindowManager.LayoutParams.MATCH_PARENT;
            wlp.format = PixelFormat.TRANSLUCENT;
            // NOT_FOCUSABLE keeps this window out of key/IME focus (so it can't
            // feed the vendor IME focus storm) while still receiving the touches
            // that land on it. Do NOT set NOT_TOUCHABLE - the controls need them.
            wlp.flags = WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
                      | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN
                      | WindowManager.LayoutParams.FLAG_FULLSCREEN;
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
                wlp.layoutInDisplayCutoutMode =
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            }
            wlp.gravity = Gravity.TOP | Gravity.START;
            getWindowManager().addView(touchView, wlp);
            touchOverlayAdded = true;
            Log.i(TAG, "touch controls shown");
        } catch (Throwable t) {
            Log.e(TAG, "touch overlay add failed", t);
        }
    }

    private void removeTouchOverlay() {
        if (!touchOverlayAdded) {
            return;
        }
        touchOverlayAdded = false;
        try {
            // Detaching pushes a zeroed pad frame (TouchControlsView.onDetached).
            getWindowManager().removeViewImmediate(touchView);
        } catch (Throwable t) {
            // ignore
        }
    }

    // Native accessors used by TouchControlsView. Each degrades gracefully if the
    // JNI methods failed to register (returns a sensible default), matching the
    // dual-screen forwarding pattern.
    void forwardTouchState(int buttons, int lt, int rt, int lx, int ly, int rx, int ry) {
        try {
            nativeSetTouchState(buttons, lt, rt, lx, ly, rx, ry);
        } catch (UnsatisfiedLinkError e) {
            // touch natives not registered; drop
        }
    }

    String touchControlsMode() {
        try {
            return nativeTouchControlsMode();
        } catch (UnsatisfiedLinkError e) {
            return "auto";
        }
    }

    String touchLookMode() {
        try {
            return nativeTouchLookMode();
        } catch (UnsatisfiedLinkError e) {
            return "swipe";
        }
    }

    float touchLookSens() {
        try {
            return nativeTouchLookSens();
        } catch (UnsatisfiedLinkError e) {
            return 1.0f;
        }
    }

    float touchOpacity() {
        try {
            return nativeTouchOpacity();
        } catch (UnsatisfiedLinkError e) {
            return 0.5f;
        }
    }

    void requestEquipWeapon(int id) {
        try {
            nativeRequestEquipWeapon(id);
        } catch (UnsatisfiedLinkError e) {
            // ignore
        }
    }

    int equippedWeaponId() {
        try {
            return nativeEquippedWeaponId();
        } catch (UnsatisfiedLinkError e) {
            return -1;
        }
    }

    int carriedWeapons(int[] ids, int[] ammo) {
        try {
            return nativeCarriedWeapons(ids, ammo);
        } catch (UnsatisfiedLinkError e) {
            return -1;
        }
    }

    // Implemented in src/ge_android_touch.cpp (libge.so).
    private native void nativeSetTouchState(int buttons, int lt, int rt, int lx, int ly, int rx, int ry);
    private native String nativeTouchControlsMode();
    private native String nativeTouchLookMode();
    private native float nativeTouchLookSens();
    private native float nativeTouchOpacity();
    private native void nativeRequestEquipWeapon(int id);
    private native int nativeEquippedWeaponId();
    private native int nativeCarriedWeapons(int[] ids, int[] ammo);

    @Override
    protected void onDestroy() {
        ShellDiag.log("destroy finishing=" + isFinishing() + " relaunching=" + relaunching);
        gameAlive = false;
        if (rumble != null) {
            rumble.stop();
            rumbleMotors.close();
        }
        if (heat != null) {
            heat.stop();
        }
        stopWatchdog = true;
        if (watchdogThread != null) {
            watchdogThread.interrupt();
        }
        if (displayManager != null && displayListener != null) {
            displayManager.unregisterDisplayListener(displayListener);
        }
        if (inputManager != null && inputDeviceListener != null) {
            inputManager.unregisterInputDeviceListener(inputDeviceListener);
        }
        teardownSecondaryDisplay();
        removeTouchOverlay();
        hideOverlay();
        if (overlayThread != null) {
            overlayThread.quitSafely();
        }
        // The engine cannot be shut down and started again inside one process:
        // its guest threads keep running and the native shutdown below waits on
        // them. That used to leave this (UI) thread stuck for good -- a black
        // screen with the music still playing when the app was opened again,
        // or a game running unseen after Back. So a destroyed game screen
        // always ends the process; the native side gets a moment to finish by
        // itself first.
        startExitTimer();
        super.onDestroy();
        ShellDiag.log("destroy done -> ending process");
        endProcess();
    }

    private void startExitTimer() {
        Thread timer = new Thread(() -> {
            try {
                Thread.sleep(EXIT_AFTER_DESTROY_MS);
            } catch (InterruptedException e) {
                return;
            }
            ShellDiag.warn("native shutdown still running after " + EXIT_AFTER_DESTROY_MS
                    + "ms -> ending process");
            endProcess();
        }, "ge-exit-timer");
        timer.setDaemon(true);
        timer.start();
    }

    /** Ends the process at once, without running static destructors under a live game. */
    private static void endProcess() {
        android.os.Process.killProcess(android.os.Process.myPid());
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            hideSystemUi();
        }
        noteFocusChangeForStormBreaker();
    }

    // --- IME focus-storm breaker ---------------------------------------------
    //
    // The Ayn Thor's vendor InputMethodManagerService has a second-display IME
    // target loop (updateImeInputAndControlTargetForSecond ping-ponging between
    // this activity on display 0 and launcher3's SecondaryDisplayLauncher on the
    // bottom panel): window focus flaps at ~90-140Hz, each flap re-running
    // startInput. Each round costs fds (input channels, fd-carrying parcels) on
    // top of Adreno fence fds, so after ~30-60s the process hits EMFILE and dies
    // on a binder failure dressed up as DeadSystemException (2026-07-04, twice).
    //
    // Normal play sees a handful of focus changes total, the storm sees dozens
    // per second - so on a burst of FOCUS_STORM_THRESHOLD changes inside
    // FOCUS_STORM_WINDOW_MS, temporarily mark the window ALT_FOCUSABLE_IM. That
    // takes it out of IME-target selection entirely (startInputAsyncOnWindow-
    // FocusGain early-outs), starving the vendor loop of its display-0 target so
    // it settles; the flag is cleared after a cooldown so the soft keyboard
    // works again. Runs on the main thread (focus callbacks + window flags).
    private static final int FOCUS_STORM_THRESHOLD = 10;
    private static final long FOCUS_STORM_WINDOW_MS = 1000;
    private static final long FOCUS_STORM_COOLDOWN_MS = 10000;
    private final long[] focusChangeTimes = new long[FOCUS_STORM_THRESHOLD];
    private int focusChangeIdx;
    private boolean imeStormDefenseActive;
    private Handler mainHandler;  // created on first use; ctor needs the main Looper

    private void noteFocusChangeForStormBreaker() {
        long now = SystemClock.elapsedRealtime();
        focusChangeTimes[focusChangeIdx] = now;
        focusChangeIdx = (focusChangeIdx + 1) % FOCUS_STORM_THRESHOLD;
        if (imeStormDefenseActive) {
            return;
        }
        // After the write+advance, the slot at focusChangeIdx holds the oldest of
        // the last THRESHOLD changes (0 until the ring has filled once).
        long oldest = focusChangeTimes[focusChangeIdx];
        if (oldest != 0 && now - oldest <= FOCUS_STORM_WINDOW_MS) {
            imeStormDefenseActive = true;
            Log.w(TAG, "GEIME focus storm: " + FOCUS_STORM_THRESHOLD + " focus changes in "
                    + (now - oldest) + "ms; engaging FLAG_ALT_FOCUSABLE_IM for "
                    + FOCUS_STORM_COOLDOWN_MS + "ms");
            getWindow().addFlags(WindowManager.LayoutParams.FLAG_ALT_FOCUSABLE_IM);
            if (mainHandler == null) {
                mainHandler = new Handler(getMainLooper());
            }
            mainHandler.postDelayed(this::disengageStormDefense, FOCUS_STORM_COOLDOWN_MS);
        }
    }

    private void disengageStormDefense() {
        getWindow().clearFlags(WindowManager.LayoutParams.FLAG_ALT_FOCUSABLE_IM);
        java.util.Arrays.fill(focusChangeTimes, 0);
        focusChangeIdx = 0;
        imeStormDefenseActive = false;
        Log.i(TAG, "GEIME focus storm defense disengaged (re-arms if the storm resumes)");
    }

    @SuppressWarnings("deprecation")
    private void hideSystemUi() {
        View decor = getWindow().getDecorView();
        decor.setSystemUiVisibility(
            View.SYSTEM_UI_FLAG_LAYOUT_STABLE
          | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
          | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
          | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
          | View.SYSTEM_UI_FLAG_FULLSCREEN
          | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
    }
}
