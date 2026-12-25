package com.sunjaycy.goldeneye;

import android.app.Activity;
import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.os.Environment;
import android.provider.DocumentsContract;
import android.provider.MediaStore;
import android.view.KeyEvent;
import android.view.View;
import android.widget.Button;

import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.text.DateFormat;
import java.util.Date;
import java.util.TimeZone;

/**
 * The saved games screen: export them to a file in Downloads, or bring in a
 * file exported earlier, by this install of the app or by another.
 *
 * <p>Reached from the game's menu (Game, "Export or import saves"), which
 * closes the game first: the game keeps its saved games in memory while it
 * runs and writes them back when it saves, so they can only be swapped while
 * it is not running. "Back to the game" starts it again.
 *
 * <p>Exporting needs no permission: the file is the app's own, put in
 * Downloads through the media store. Importing goes through Android's file
 * picker, so it can read a file from anywhere, and a file another install
 * exported in particular. What is read and written is {@link SaveArchive}'s
 * business.
 */
public class SavesActivity extends Activity {
    private static final String TAG = "GESAVES";
    private static final int REQ_PICK_FILE = 2001;

    /** The sheet on screen. */
    private DossierSheet sheet;
    /** The typed line above the buttons: what just happened. */
    private String detail = "";
    /** A file has been read and unpacked, and waits for a yes or a no. */
    private SaveArchive.Summary waiting;
    /** A chosen file is being read on another thread; the sheet says so and offers nothing. */
    private boolean reading;
    /** A controller's A button went down on this screen (see dispatchKeyEvent). */
    private boolean aButtonDown;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        File files = getExternalFilesDir(null);
        if (files != null) {
            ShellLog.init(files);
        }
        SaveArchive.Summary here = SaveArchive.summary(userDir());
        ShellLog.i(TAG, "saved games screen shown (" + here.files + " files here)");
        render();
    }

    private File userDir() {
        return new File(getExternalFilesDir(null), "user");
    }

    private File stagingDir() {
        return new File(getExternalFilesDir(null), "saves-incoming");
    }

    private File replacedDir() {
        return new File(getExternalFilesDir(null), "saves-replaced");
    }

    private static String when(long millis) {
        return DateFormat.getDateTimeInstance(DateFormat.LONG, DateFormat.SHORT)
                .format(new Date(millis));
    }

    // --- the sheet ----------------------------------------------------------

    private void render() {
        SaveArchive.Summary here = SaveArchive.summary(userDir());
        DossierSheet page = new DossierSheet(this);
        if (reading) {
            page.header("IMPORT SAVED GAMES", null, null);
            page.paragraph("Reading the file.");
            page.detail(detail);
        } else if (waiting != null) {
            page.header("IMPORT SAVED GAMES", null, null);
            page.paragraph(waiting.newestMillis > 0
                ? "The file holds saved games last saved on " + when(waiting.newestMillis) + "."
                : "The file holds saved games.");
            page.paragraph(here.isEmpty()
                ? "This device has no saved games yet."
                : "Importing replaces the saved games on this device, last saved on "
                  + when(here.newestMillis) + ".");
            page.detail(detail);
            page.button(here.isEmpty() ? "IMPORT" : "REPLACE MY SAVED GAMES", false,
                        v -> importWaiting());
            // The main button, so that a stray press of A replaces nothing.
            page.button("CANCEL", true, v -> cancelImport());
        } else {
            page.header("SAVED GAMES", null, null);
            page.paragraph(here.isEmpty()
                ? "No saved games on this device yet."
                : "The saved games on this device were last saved on "
                  + when(here.newestMillis) + ".");
            page.detail(detail);
            if (!here.isEmpty()) {
                page.button("EXPORT TO DOWNLOADS", false, v -> export());
            }
            page.button("IMPORT FROM A FILE", false, v -> pickFile());
            page.button("BACK TO THE GAME", true, v -> backToGame());
        }
        sheet = page;
        setContentView(page.view());
        page.focusPrimary();
    }

    private void setStatus(String text) {
        detail = text == null ? "" : text;
        render();
    }

    /**
     * A controller's A button presses the button in focus, or the main one
     * when nothing has the focus. The same as on the setup screen, and for
     * the same reasons (see GameSetupActivity.dispatchKeyEvent).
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
            if (!(target instanceof Button)) {
                target = sheet.primaryButton();
            }
            if (target != null) {
                target.performClick();
            }
        }
        return true;
    }

    /** Back leaves a question unanswered as "no", and otherwise goes back to the game. */
    @Override
    public void onBackPressed() {
        if (reading) {
            // Leaving is allowed; what the read brings is thrown away (readChosen).
            backToGame();
        } else if (waiting != null) {
            cancelImport();
        } else {
            backToGame();
        }
    }

    private void backToGame() {
        ShellLog.i(TAG, "back to the game");
        Intent intent = new Intent(this, GameSetupActivity.class);
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        startActivity(intent);
        finish();
    }

    // --- export -------------------------------------------------------------

    private void export() {
        final long now = System.currentTimeMillis();
        final String name = SaveArchive.fileName(now, TimeZone.getDefault());
        final ContentResolver resolver = getContentResolver();
        Uri uri = null;
        try {
            ContentValues values = new ContentValues();
            values.put(MediaStore.Downloads.DISPLAY_NAME, name);
            values.put(MediaStore.Downloads.MIME_TYPE, "application/zip");
            values.put(MediaStore.Downloads.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS);
            values.put(MediaStore.Downloads.IS_PENDING, 1);
            uri = resolver.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, values);
            if (uri == null) {
                throw new IOException("Downloads gave no place for the file");
            }
            SaveArchive.Summary written;
            try (OutputStream out = resolver.openOutputStream(uri)) {
                if (out == null) {
                    throw new IOException("the file in Downloads could not be opened");
                }
                written = SaveArchive.write(userDir(), out, now);
            } catch (SaveArchive.TooMuch e) {
                ShellLog.i(TAG, "not exported: " + e.getMessage());
                resolver.delete(uri, null, null);
                setStatus("There is more saved here than an export can hold.");
                return;
            }
            if (written.isEmpty()) {
                resolver.delete(uri, null, null);
                setStatus("There are no saved games to export yet.");
                return;
            }
            ContentValues done = new ContentValues();
            done.put(MediaStore.Downloads.IS_PENDING, 0);
            resolver.update(uri, done, null, null);
            // Downloads renames a file whose name is taken; say the name it has.
            String saved = displayName(resolver, uri, name);
            ShellLog.i(TAG, "exported " + written.files + " files to Downloads as " + saved);
            setStatus("Exported to Downloads as\n" + saved);
        } catch (Throwable t) {
            ShellLog.i(TAG, "export failed: " + t);
            if (uri != null) {
                try {
                    resolver.delete(uri, null, null);
                } catch (Throwable ignored) {
                    // nothing more to do about a file that could not be written
                }
            }
            setStatus("Could not write the file to Downloads.");
        }
    }

    private static String displayName(ContentResolver resolver, Uri uri, String fallback) {
        try (Cursor c = resolver.query(uri, new String[] {MediaStore.Downloads.DISPLAY_NAME},
                                       null, null, null)) {
            if (c != null && c.moveToFirst() && c.getString(0) != null) {
                return c.getString(0);
            }
        } catch (Throwable ignored) {
            // the name asked for is the best there is
        }
        return fallback;
    }

    // --- import -------------------------------------------------------------

    private void pickFile() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        intent.putExtra(Intent.EXTRA_MIME_TYPES, new String[] {
            "application/zip", "application/x-zip-compressed", "application/octet-stream"});
        // Start where an export goes.
        intent.putExtra(DocumentsContract.EXTRA_INITIAL_URI, DocumentsContract.buildDocumentUri(
            "com.android.providers.downloads.documents", "downloads"));
        try {
            startActivityForResult(intent, REQ_PICK_FILE);
        } catch (Throwable t) {
            ShellLog.i(TAG, "no file picker: " + t);
            setStatus("This device has no file picker.");
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != REQ_PICK_FILE) {
            return;
        }
        if (resultCode != RESULT_OK || data == null || data.getData() == null) {
            setStatus("No file chosen.");
            return;
        }
        waiting = null;
        if (reading) {
            return;
        }
        reading = true;
        setStatus("");
        final Uri chosen = data.getData();
        final File staging = stagingDir();
        new Thread(() -> readChosen(chosen, staging), "ge-saves-read").start();
    }

    /**
     * Reads the chosen file and unpacks it for a yes or a no. Not on the main
     * thread: a file in a network folder or on a slow card takes its time, and
     * the screen must not stand still for it.
     */
    private void readChosen(Uri chosen, File staging) {
        SaveArchive.Summary read = null;
        String say;
        try (InputStream in = getContentResolver().openInputStream(chosen)) {
            if (in == null) {
                throw new IOException("the file could not be opened");
            }
            read = SaveArchive.unpack(in, staging);
            ShellLog.i(TAG, "file read for import: " + read.files + " files");
            say = "";
        } catch (SaveArchive.NotOurs e) {
            ShellLog.i(TAG, "file refused for import: " + e.getMessage());
            say = "That file is not an export of saved games from this app.";
        } catch (SaveArchive.CouldNotWrite e) {
            ShellLog.i(TAG, "no room to read the file for import: " + e.getMessage());
            say = "This device could not make room to read that file. Nothing was changed.";
        } catch (Throwable t) {
            ShellLog.i(TAG, "file could not be read for import: " + t);
            say = "That file could not be read.";
        }
        final SaveArchive.Summary result = read;
        final String status = say;
        runOnUiThread(() -> {
            reading = false;
            if (isFinishing() || isDestroyed()) {
                // The player went back to the game meanwhile.
                SaveArchive.discard(staging);
                return;
            }
            waiting = result;
            setStatus(status);
        });
    }

    private void importWaiting() {
        waiting = null;
        try {
            File kept = SaveArchive.swapIn(userDir(), stagingDir(), replacedDir(),
                                           System.currentTimeMillis());
            ShellLog.i(TAG, "imported; what was here "
                            + (kept == null ? "was nothing" : "is kept in " + kept.getName()));
            setStatus(kept == null
                ? "Imported."
                : "Imported. The saved games that were here are kept in the app's own folder, "
                  + "under saves-replaced.");
        } catch (Throwable t) {
            ShellLog.i(TAG, "import failed: " + t);
            SaveArchive.discard(stagingDir());
            setStatus("Could not put the saved games in place. Nothing was changed.");
        }
    }

    private void cancelImport() {
        waiting = null;
        SaveArchive.discard(stagingDir());
        ShellLog.i(TAG, "import cancelled");
        setStatus("Nothing was changed.");
    }
}
