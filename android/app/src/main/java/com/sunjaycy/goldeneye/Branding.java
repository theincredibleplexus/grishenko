package com.sunjaycy.goldeneye;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Typeface;
import android.util.Log;

import java.io.InputStream;

/**
 * The fonts and the logo the setup, recovery and loading screens draw with.
 *
 * <p>They are packed into the app by the build (the generateBranding task) when
 * the artwork folder has them. Each one has a fallback, so a build without the
 * artwork still shows every screen.
 *
 * <p>Safe to call from any thread: the loading screen is built off the main one.
 */
final class Branding {
    private static final String TAG = "GEBRAND";

    private static final String DISPLAY_FONT = "branding/display.ttf";
    private static final String LOGO = "branding/logo.png";
    private static final String TYPE_FONT = "fonts/CourierPrime-Regular.ttf";
    private static final String TYPE_FONT_BOLD = "fonts/CourierPrime-Bold.ttf";

    private static Typeface display;
    private static Typeface type;
    private static Typeface typeBold;

    private Branding() {}

    /**
     * Can the display font draw this text? It has plain Latin letters, digits,
     * '*' and '+' and nothing else: no punctuation at all. Anything it cannot
     * draw goes in the typewriter font instead.
     */
    static boolean displayCovers(String text) {
        for (int i = 0; i < text.length(); i++) {
            char c = text.charAt(i);
            boolean ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
                    || (c >= '0' && c <= '9') || c == ' ' || c == '*' || c == '+';
            if (!ok) {
                return false;
            }
        }
        return true;
    }

    /** The display font, or the bold typewriter font when the build has none. */
    static synchronized Typeface displayFont(Context c) {
        if (display == null) {
            display = load(c, DISPLAY_FONT);
            if (display == null) {
                display = typeBoldFont(c);
            }
        }
        return display;
    }

    /** The typewriter font, or the system's fixed-width font if it cannot be read. */
    static synchronized Typeface typeFont(Context c) {
        if (type == null) {
            type = load(c, TYPE_FONT);
            if (type == null) {
                type = Typeface.MONOSPACE;
            }
        }
        return type;
    }

    /** The bold typewriter font: for a title the display font cannot draw. */
    static synchronized Typeface typeBoldFont(Context c) {
        if (typeBold == null) {
            typeBold = load(c, TYPE_FONT_BOLD);
            if (typeBold == null) {
                typeBold = Typeface.create(Typeface.MONOSPACE, Typeface.BOLD);
            }
        }
        return typeBold;
    }

    /** The display font where it can draw the text, the bold typewriter font where it cannot. */
    static Typeface titleFont(Context c, String text) {
        return displayCovers(text) ? displayFont(c) : typeBoldFont(c);
    }

    /**
     * The logo, in its own colours, scaled to this width. Null when the build
     * has no logo: the caller prints a word instead.
     */
    static Bitmap logo(Context c, int widthPx) {
        if (widthPx <= 0) {
            return null;
        }
        try (InputStream in = c.getAssets().open(LOGO)) {
            Bitmap full = BitmapFactory.decodeStream(in);
            if (full == null || full.getWidth() <= 0) {
                return null;
            }
            int heightPx = Math.max(1, Math.round(full.getHeight() * (widthPx / (float) full.getWidth())));
            Bitmap scaled = Bitmap.createScaledBitmap(full, widthPx, heightPx, true);
            if (scaled != full) {
                full.recycle();
            }
            return scaled;
        } catch (java.io.FileNotFoundException e) {
            return null;  // a build without the artwork
        } catch (Throwable t) {
            Log.w(TAG, "logo not usable", t);
            return null;
        }
    }

    private static Typeface load(Context c, String asset) {
        try {
            // Opened first: createFromAsset on some versions hands back a
            // default font instead of failing when the file is not there.
            c.getAssets().open(asset).close();
            return Typeface.createFromAsset(c.getAssets(), asset);
        } catch (java.io.FileNotFoundException e) {
            return null;  // a build without the artwork
        } catch (Throwable t) {
            Log.w(TAG, asset + " not usable", t);
            return null;
        }
    }
}
