package com.sunjaycy.goldeneye;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.os.Bundle;
import android.text.InputFilter;
import android.text.InputType;
import android.text.Spanned;
import android.view.KeyEvent;
import android.view.View;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;

import java.io.File;

/**
 * The online play screen: whether to play online, the name other players
 * see, and the server's address.
 *
 * <p>These are typed here, with Android's keyboard, because the game's own
 * menu has none on a handheld, and because the game reads them once, when it
 * starts. So the game is closed to get here (Game, "Online play", in its
 * menu; or the setup screen), and "Save and play" starts it again with what
 * was typed. What is saved, and where, is {@link OnlineSettings}' business.
 *
 * <p>Online play is the game's System Link, carried by a server that one of
 * the players runs and the others are given the address of. Nothing is sent
 * anywhere unless it is switched on here.
 */
public class OnlineActivity extends Activity {
    private static final String TAG = "GEONLINE";

    /** The sheet on screen. */
    private DossierSheet sheet;
    /** What was on disk when the screen opened. */
    private OnlineSettings saved;
    /** The switch as it stands. */
    private boolean on;
    private View switchView;
    private EditText nameField;
    private EditText serverField;
    /** Back was pressed once with something changed and not saved. */
    private boolean warnedNotSaved;
    /** A controller's A button went down on this screen (see dispatchKeyEvent). */
    private boolean aButtonDown;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        File files = getExternalFilesDir(null);
        if (files != null) {
            ShellLog.init(files);
        }
        saved = OnlineSettings.load(userDir());
        on = saved.enabled;
        // What is typed here is the player's own business: the log says only
        // whether there is anything.
        ShellLog.i(TAG, "online play screen shown (online " + (saved.enabled ? "on" : "off")
                + ", name " + (saved.name.isEmpty() ? "not set" : "set")
                + ", server " + (saved.server.isEmpty() ? "not set" : "set") + ")");
        render();
    }

    private File userDir() {
        return new File(getExternalFilesDir(null), "user");
    }

    // --- the sheet ----------------------------------------------------------

    private void render() {
        DossierSheet page = new DossierSheet(this);
        page.header("ONLINE PLAY", null, null);
        switchView = page.onOff("PLAY ONLINE", on, now -> {
            on = now;
            warnedNotSaved = false;
            sheet.detail("");
        });
        nameField = page.field("YOUR NAME", saved.name, "Up to 15 letters and numbers",
            InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS
                | InputType.TYPE_TEXT_FLAG_CAP_WORDS,
            new InputFilter[] {only(false), new InputFilter.LengthFilter(OnlineSettings.MAX_NAME)},
            false);
        serverField = page.field("SERVER", saved.server,
            "The address you were given, like 192.168.1.50",
            InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS
                | InputType.TYPE_TEXT_VARIATION_URI,
            new InputFilter[] {only(true), new InputFilter.LengthFilter(OnlineSettings.MAX_SERVER)},
            true);
        page.detail("");
        page.button("CANCEL", false, v -> leave(true));
        page.button("SAVE AND PLAY", true, v -> save());
        page.downToPrimary(serverField);
        sheet = page;
        setContentView(page.view());
        page.followKeyboard(getWindow());
        // Top of the form first: with a controller, down goes through the
        // lines to the buttons, and A on the switch flips it.
        page.focusFirst(switchView);
    }

    /** Lets through only what a name, or a server's address, can hold. */
    private static InputFilter only(final boolean server) {
        return new InputFilter() {
            @Override
            public CharSequence filter(CharSequence source, int start, int end,
                                       Spanned dest, int dstart, int dend) {
                StringBuilder kept = null;
                for (int i = start; i < end; i++) {
                    char c = source.charAt(i);
                    boolean ok = server ? OnlineSettings.allowedInServer(c)
                                        : OnlineSettings.allowedInName(c);
                    if (!ok && kept == null) {
                        kept = new StringBuilder(source.subSequence(start, i));
                    } else if (ok && kept != null) {
                        kept.append(c);
                    }
                }
                return kept;  // null: all of it may stay as typed
            }
        };
    }

    private OnlineSettings typed() {
        OnlineSettings s = new OnlineSettings();
        s.enabled = on;
        s.name = OnlineSettings.cleanName(nameField.getText().toString());
        s.server = OnlineSettings.cleanServer(serverField.getText().toString());
        return s;
    }

    private boolean changed() {
        OnlineSettings s = typed();
        return s.enabled != saved.enabled || !s.name.equals(saved.name)
                || !s.server.equals(saved.server);
    }

    // --- the buttons --------------------------------------------------------

    private void save() {
        OnlineSettings s = typed();
        String problem = s.problem();
        if (problem != null) {
            sheet.detail(problem);
            EditText missing = s.name.isEmpty() ? nameField : serverField;
            missing.requestFocus();
            showKeyboard(missing);
            return;
        }
        if (!s.save(userDir())) {
            ShellLog.i(TAG, "online play could not be saved");
            sheet.detail("Could not save. Nothing was changed.");
            return;
        }
        ShellLog.i(TAG, "online play saved: " + (s.enabled ? "on" : "off"));
        backToGame();
    }

    /**
     * Leaves without saving. If something was changed, the first press only
     * says so: a stray B should not throw away a typed address.
     *
     * @param asked the player pressed Cancel, which says it already
     */
    private void leave(boolean asked) {
        if (!asked && changed() && !warnedNotSaved) {
            warnedNotSaved = true;
            sheet.detail("Not saved. Press back again to leave without saving.");
            return;
        }
        ShellLog.i(TAG, "online play screen left without saving");
        backToGame();
    }

    @Override
    public void onBackPressed() {
        leave(false);
    }

    private void backToGame() {
        Intent intent = new Intent(this, GameSetupActivity.class);
        // Came from the setup screen while a folder was being changed: back
        // to that, not past it into the game.
        if (getIntent() != null
                && getIntent().getBooleanExtra(GameSetupActivity.EXTRA_CHANGE_FOLDER, false)) {
            intent.putExtra(GameSetupActivity.EXTRA_CHANGE_FOLDER, true);
        }
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        startActivity(intent);
        finish();
    }

    private void showKeyboard(View field) {
        InputMethodManager imm =
                (InputMethodManager) getSystemService(Context.INPUT_METHOD_SERVICE);
        if (imm != null) {
            imm.showSoftInput(field, InputMethodManager.SHOW_IMPLICIT);
        }
    }

    /**
     * A controller's A button: on a line to type on it brings up the
     * keyboard, on the switch or a button it presses it, and with nothing in
     * focus it presses the main button. Android by itself gives A to none of
     * these (see GameSetupActivity.dispatchKeyEvent).
     */
    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        if (event.getKeyCode() != KeyEvent.KEYCODE_BUTTON_A || sheet == null) {
            return super.dispatchKeyEvent(event);
        }
        if (event.getAction() == KeyEvent.ACTION_DOWN) {
            if (event.getRepeatCount() == 0) {
                aButtonDown = true;
            }
        } else if (event.getAction() == KeyEvent.ACTION_UP && aButtonDown) {
            aButtonDown = false;
            View target = getCurrentFocus();
            if (target instanceof EditText) {
                showKeyboard(target);
            } else {
                if (target == null || !target.isClickable()) {
                    target = sheet.primaryButton();
                }
                if (target != null) {
                    target.performClick();
                }
            }
        }
        return true;
    }
}
