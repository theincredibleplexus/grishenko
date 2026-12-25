package com.sunjaycy.goldeneye;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;

import java.io.File;
import java.io.FileNotFoundException;

/**
 * Lets the app the player picks in the share sheet read the one log bundle
 * that was just made for sharing, and nothing else.
 *
 * <p>Android passes a shared file as a content address, not as a path, and the
 * receiving app is given leave to read just that address. This is the smallest
 * thing that can answer for such an address: it is not exported, it serves
 * only names shaped like a shared bundle from the one folder they are written
 * to, and only for reading.
 */
public final class LogShareProvider extends ContentProvider {
    /** Inside the app's cache folder. */
    static final String FOLDER = "share";

    static File folder(Context context) {
        return new File(context.getCacheDir(), FOLDER);
    }

    static Uri uriFor(Context context, File bundle) {
        return new Uri.Builder().scheme("content")
            .authority(context.getPackageName() + ".logshare")
            .appendPath(bundle.getName())
            .build();
    }

    /** "grishenko-", a date and time, "-shared.zip": nothing that could name another file. */
    static boolean isSharedBundleName(String name) {
        return name != null && name.matches("grishenko-[0-9]{8}-[0-9]{6}-shared\\.zip");
    }

    private File fileFor(Uri uri) throws FileNotFoundException {
        Context context = getContext();
        if (context == null || uri == null || uri.getPathSegments().size() != 1
                || !isSharedBundleName(uri.getLastPathSegment())) {
            throw new FileNotFoundException("not a shared log bundle");
        }
        File file = new File(folder(context), uri.getLastPathSegment());
        if (!file.isFile()) {
            throw new FileNotFoundException("no such bundle");
        }
        return file;
    }

    @Override
    public boolean onCreate() {
        return true;
    }

    @Override
    public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        if (!"r".equals(mode)) {
            throw new FileNotFoundException("read only");
        }
        return ParcelFileDescriptor.open(fileFor(uri), ParcelFileDescriptor.MODE_READ_ONLY);
    }

    /** The name and size, which the receiving app asks for before it reads. */
    @Override
    public Cursor query(Uri uri, String[] projection, String selection, String[] selectionArgs,
                        String sortOrder) {
        File file;
        try {
            file = fileFor(uri);
        } catch (FileNotFoundException e) {
            return null;
        }
        String[] columns = projection != null
            ? projection : new String[] {OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE};
        Object[] row = new Object[columns.length];
        for (int i = 0; i < columns.length; i++) {
            if (OpenableColumns.DISPLAY_NAME.equals(columns[i])) {
                row[i] = file.getName();
            } else if (OpenableColumns.SIZE.equals(columns[i])) {
                row[i] = file.length();
            }
        }
        MatrixCursor cursor = new MatrixCursor(columns, 1);
        cursor.addRow(row);
        return cursor;
    }

    @Override
    public String getType(Uri uri) {
        return "application/zip";
    }

    @Override
    public Uri insert(Uri uri, ContentValues values) {
        return null;
    }

    @Override
    public int delete(Uri uri, String selection, String[] selectionArgs) {
        return 0;
    }

    @Override
    public int update(Uri uri, ContentValues values, String selection, String[] selectionArgs) {
        return 0;
    }
}
