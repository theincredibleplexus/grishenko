package com.sunjaycy.goldeneye;

import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.ColorFilter;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PixelFormat;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.os.Build;
import android.text.InputFilter;
import android.util.DisplayMetrics;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.Button;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

/**
 * The dossier look for the screens the Android shell draws itself: a manila
 * folder on a dark desk, titles in the display font, everything else typed,
 * red stamps. The in-game menu (src/menu/ge_menu_view.cpp) is the same folder
 * drawn by the game; the colours here are copied from it.
 *
 * <p>A sheet is built top to bottom: {@link #header}, then {@link #step} rows,
 * a {@link #paragraph}, or the form rows {@link #onOff} and {@link #field},
 * then {@link #detail} and {@link #button}. Sizes are
 * in dp and sp and the whole sheet sits in a scroll view, so a short or narrow
 * screen still shows everything.
 */
final class DossierSheet {
    static final int DESK = 0xFF0B0B0D;
    static final int FOLDER = 0xFFD8C9A0;
    static final int FOLDER_EDGE = 0xFF8F7F57;
    static final int INK = 0xFF2A251E;
    static final int INK_SOFT = 0xFF5B4F38;
    static final int RED = 0xFFA8261C;
    static final int RED_TINT = 0x1FA8261C;
    static final int PLATE = 0xFFEFE5C6;

    /** Buttons are at least this tall, so they are easy to hit with a thumb. */
    static final int BUTTON_MIN_HEIGHT_DP = 56;
    /** How wide the labels of form rows are, so what is set lines up in a column. */
    private static final int FORM_LABEL_DP = 190;
    /** Below this width the buttons stack and the stamp moves under the steps. */
    private static final int NARROW_BELOW_DP = 700;

    private static final int MATCH = ViewGroup.LayoutParams.MATCH_PARENT;
    private static final int WRAP = ViewGroup.LayoutParams.WRAP_CONTENT;

    private final Context ctx;
    private final boolean narrow;
    private final FrameLayout root;
    private final ScrollView scroll;
    private final LinearLayout page;
    private LinearLayout stepRows;
    private FrameLayout stampSlot;
    private TextView detailView;
    private LinearLayout buttons;
    private View primary;

    DossierSheet(Context ctx) {
        this.ctx = ctx;
        DisplayMetrics dm = ctx.getResources().getDisplayMetrics();
        narrow = dm.widthPixels / dm.density < NARROW_BELOW_DP;

        page = new LinearLayout(ctx);
        page.setOrientation(LinearLayout.VERTICAL);
        page.setBackground(new FolderDrawable(dp(170), dp(14), dp(14), dp(2)));
        page.setPadding(dp(26), dp(14) + dp(14), dp(26), dp(16));
        page.setClipChildren(false);
        page.setClipToPadding(false);

        scroll = new ScrollView(ctx);
        scroll.setFillViewport(true);  // the folder is at least as tall as the screen
        scroll.setPadding(dp(12), dp(10), dp(12), dp(12));
        scroll.setClipToPadding(false);
        scroll.addView(page, new ScrollView.LayoutParams(MATCH, WRAP));

        root = new FrameLayout(ctx);
        root.setBackgroundColor(DESK);
        root.addView(scroll, new FrameLayout.LayoutParams(MATCH, MATCH));
    }

    /** The finished sheet, for setContentView. */
    View view() {
        return root;
    }

    /**
     * For a sheet with lines to type on: when the keyboard comes up, the
     * sheet ends at the keyboard's top edge and scrolls the line being typed
     * into view, whole, instead of being covered or pushed half off screen.
     *
     * <p>Android 11 and later. The screens are full screen, and there Android
     * does not resize a window for the keyboard by itself; from 11 on it says
     * where the keyboard is and the sheet makes room. Before that the window
     * slides up just far enough to show the typing (adjustPan in the
     * manifest), which is what happens if this is never called.
     */
    void followKeyboard(Window window) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) {
            return;
        }
        window.setDecorFitsSystemWindows(false);
        window.setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_HIDDEN
                                | WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE);
        root.setOnApplyWindowInsetsListener((v, insets) -> {
            android.graphics.Insets bars = insets.getInsets(
                WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
            int keyboard = insets.getInsets(WindowInsets.Type.ime()).bottom;
            root.setPadding(bars.left, bars.top, bars.right, Math.max(bars.bottom, keyboard));
            if (keyboard > 0) {
                // After the sheet has been laid out at its new height.
                scroll.post(() -> {
                    View typing = root.findFocus();
                    if (typing != null) {
                        Rect whole = new Rect(0, -dp(10), typing.getWidth(),
                                              typing.getHeight() + dp(10));
                        typing.requestRectangleOnScreen(whole, true);
                    }
                });
            }
            return WindowInsets.CONSUMED;
        });
    }

    /**
     * The top of the sheet: the title on the left with the logo printed on the
     * right, then a line of text with the step count on its right, then a rule.
     *
     * @param subtitle may be null
     * @param stepLine may be null
     */
    void header(String title, String subtitle, String stepLine) {
        LinearLayout top = row();
        top.setGravity(Gravity.CENTER_VERTICAL);
        top.addView(titled(title, displayCoversAll(title) ? 26 : 20, INK),
                    new LinearLayout.LayoutParams(0, WRAP, 1f));
        Bitmap logo = Branding.logo(ctx, dp(narrow ? 150 : 190));
        if (logo != null) {
            ImageView picture = new ImageView(ctx);
            picture.setImageBitmap(logo);
            picture.setContentDescription("GoldenEye 007");
            LinearLayout.LayoutParams lp =
                new LinearLayout.LayoutParams(logo.getWidth(), logo.getHeight());
            lp.setMarginStart(dp(16));
            top.addView(picture, lp);
        } else {
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(WRAP, WRAP);
            lp.setMarginStart(dp(16));
            top.addView(titled("GRISHENKO", 20, INK), lp);
        }
        page.addView(top, new LinearLayout.LayoutParams(MATCH, WRAP));

        if (subtitle != null || stepLine != null) {
            LinearLayout second = row();  // the two sit on one baseline
            second.addView(typed(subtitle != null ? subtitle : "", 15, INK_SOFT),
                           new LinearLayout.LayoutParams(0, WRAP, 1f));
            if (stepLine != null) {
                second.addView(onTheLine(titled(stepLine, 15, RED)),
                               new LinearLayout.LayoutParams(WRAP, WRAP));
            }
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(MATCH, WRAP);
            lp.topMargin = dp(2);
            page.addView(second, lp);
        }

        View rule = new View(ctx);
        rule.setBackgroundColor(INK);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(MATCH, dp(3));
        lp.topMargin = dp(8);
        lp.bottomMargin = dp(10);
        page.addView(rule, lp);
    }

    /**
     * One numbered step. The current one is boxed in red; a finished one gets a
     * tick in place of its number.
     *
     * @param detail the typed line under the title; may be null
     */
    void step(int number, boolean done, boolean current, String title, String detail) {
        ensureSteps();
        LinearLayout row = row();
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(dp(10), dp(7), dp(10), dp(7));
        if (current) {
            row.setBackground(box(RED_TINT, RED, dp(2), dp(10)));
        }
        View badge = new View(ctx);
        badge.setBackground(new BadgeDrawable(number, done, current, Branding.displayFont(ctx)));
        row.addView(badge, new LinearLayout.LayoutParams(dp(34), dp(34)));

        LinearLayout words = new LinearLayout(ctx);
        words.setOrientation(LinearLayout.VERTICAL);
        words.addView(titled(title, 18, done || current ? INK : INK_SOFT));
        if (detail != null) {
            words.addView(typed(detail, 13, INK_SOFT));
        }
        LinearLayout.LayoutParams wp = new LinearLayout.LayoutParams(0, WRAP, 1f);
        wp.setMarginStart(dp(14));
        row.addView(words, wp);

        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(MATCH, WRAP);
        lp.bottomMargin = dp(4);
        stepRows.addView(row, lp);
    }

    /** A red stamp beside the steps (under them on a narrow screen). Null takes it away. */
    void stamp(String text) {
        ensureSteps();
        stampSlot.removeAllViews();
        if (text == null) {
            stampSlot.setVisibility(View.GONE);
            return;
        }
        stampSlot.setVisibility(View.VISIBLE);
        TextView mark = titled(text, 22, RED);
        mark.setPadding(dp(14), dp(6), dp(14), dp(6));
        mark.setBackground(box(0x00000000, RED, dp(3), dp(6)));
        mark.setRotation(-7f);
        mark.setAlpha(0.75f);
        stampSlot.addView(mark, new FrameLayout.LayoutParams(WRAP, WRAP, Gravity.CENTER));
    }

    /** Typed text in the flow of the sheet. */
    void paragraph(String text) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(MATCH, WRAP);
        lp.topMargin = dp(4);
        page.addView(typed(text, 15, INK), lp);
    }

    // --- form rows ----------------------------------------------------------

    /** Told when the player flips a switch made by {@link #onOff}. */
    interface OnSwitch {
        void changed(boolean on);
    }

    /** A form row: the label on the left, what is set on the right (under it on a narrow screen). */
    private void formRow(String label, View control, int controlWidth) {
        LinearLayout r = row();
        r.setOrientation(narrow ? LinearLayout.VERTICAL : LinearLayout.HORIZONTAL);
        r.setGravity(narrow ? Gravity.START : Gravity.CENTER_VERTICAL);
        TextView name = titled(label, 18, INK);
        r.addView(name, new LinearLayout.LayoutParams(narrow ? WRAP : dp(FORM_LABEL_DP), WRAP));
        LinearLayout.LayoutParams cp = narrow
            ? new LinearLayout.LayoutParams(controlWidth, WRAP)
            : (controlWidth == MATCH ? new LinearLayout.LayoutParams(0, WRAP, 1f)
                                     : new LinearLayout.LayoutParams(controlWidth, WRAP));
        if (narrow) {
            cp.topMargin = dp(4);
        }
        r.addView(control, cp);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(MATCH, WRAP);
        lp.topMargin = dp(10);
        page.addView(r, lp);
    }

    /**
     * A switch: OFF and ON side by side, the one that holds filled in. A press
     * anywhere on it flips it; with a controller it takes the focus like a
     * button and A flips it. Returns the switch, for the focus.
     */
    View onOff(String label, boolean on, OnSwitch listener) {
        final LinearLayout pill = row();
        final TextView off = titled("OFF", 16, INK);
        final TextView yes = titled("ON", 16, INK);
        for (TextView half : new TextView[] {off, yes}) {
            half.setGravity(Gravity.CENTER);
            half.setMinWidth(dp(84));
            half.setMinimumWidth(dp(84));
            half.setMinHeight(dp(BUTTON_MIN_HEIGHT_DP - 12));
            half.setMinimumHeight(dp(BUTTON_MIN_HEIGHT_DP - 12));
            pill.addView(half, new LinearLayout.LayoutParams(WRAP, WRAP));
        }
        pill.setPadding(dp(6), dp(6), dp(6), dp(6));
        StateListDrawable look = new StateListDrawable();
        look.addState(new int[] {android.R.attr.state_focused}, box(PLATE, RED, dp(3), dp(10)));
        look.addState(new int[] {}, box(PLATE, FOLDER_EDGE, dp(2), dp(10)));
        pill.setBackground(look);
        pill.setFocusable(true);
        pill.setClickable(true);
        final boolean[] state = {on};
        final Runnable paint = () -> {
            // The half that holds is filled: dark for off, red for on.
            off.setBackground(state[0] ? null : box(INK, INK, 0, dp(6)));
            off.setTextColor(state[0] ? INK_SOFT : PLATE);
            yes.setBackground(state[0] ? box(RED, RED, 0, dp(6)) : null);
            yes.setTextColor(state[0] ? PLATE : INK_SOFT);
            pill.setContentDescription(label + (state[0] ? ", on" : ", off"));
        };
        paint.run();
        pill.setOnClickListener(v -> {
            state[0] = !state[0];
            paint.run();
            listener.changed(state[0]);
        });
        formRow(label, pill, WRAP);
        return pill;
    }

    /**
     * A line to type on, with Android's keyboard. {@code hint} shows while it
     * is empty. {@code last} says whether the keyboard's action key ends the
     * typing or moves on to the next line.
     */
    EditText field(String label, String value, String hint, int inputType,
                   InputFilter[] filters, boolean last) {
        EditText e = new EditText(ctx);
        e.setTypeface(Branding.typeFont(ctx));
        e.setTextSize(TypedValue.COMPLEX_UNIT_SP, 17);
        e.setTextColor(INK);
        e.setHintTextColor((INK_SOFT & 0x00FFFFFF) | 0x99000000);
        e.setHighlightColor(RED_TINT | 0x30000000);
        e.setSingleLine(true);
        e.setInputType(inputType);
        e.setFilters(filters);
        // The keyboard stays under the sheet instead of taking the whole screen.
        e.setImeOptions((last ? EditorInfo.IME_ACTION_DONE : EditorInfo.IME_ACTION_NEXT)
                        | EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_FLAG_NO_FULLSCREEN);
        e.setHint(hint);
        e.setText(value == null ? "" : value);
        e.setSelection(e.getText().length());
        e.setMinHeight(dp(BUTTON_MIN_HEIGHT_DP));
        e.setMinimumHeight(dp(BUTTON_MIN_HEIGHT_DP));
        e.setPadding(dp(14), dp(6), dp(14), dp(6));
        e.setGravity(Gravity.CENTER_VERTICAL);
        e.setContentDescription(label);
        StateListDrawable look = new StateListDrawable();
        look.addState(new int[] {android.R.attr.state_focused}, box(PLATE, RED, dp(3), dp(10)));
        look.addState(new int[] {}, box(PLATE, FOLDER_EDGE, dp(2), dp(10)));
        e.setBackground(look);
        // Up and down go to the row above and below at once. Left to itself a
        // line of text first sends the cursor to its start or end, and only
        // the second press leaves it: fine with a keyboard, a stumble with a
        // controller's d-pad on a line that has no second row.
        e.setOnKeyListener((v, code, event) -> {
            if (code != KeyEvent.KEYCODE_DPAD_UP && code != KeyEvent.KEYCODE_DPAD_DOWN) {
                return false;
            }
            if (event.getAction() == KeyEvent.ACTION_DOWN) {
                View next = v.focusSearch(code == KeyEvent.KEYCODE_DPAD_UP ? View.FOCUS_UP
                                                                           : View.FOCUS_DOWN);
                if (next != null) {
                    next.requestFocus();
                }
            }
            return true;
        });
        // The keyboard goes away with the line it was typing on.
        e.setOnFocusChangeListener((v, has) -> {
            if (!has) {
                v.post(() -> {
                    if (!(root.findFocus() instanceof EditText)) {
                        InputMethodManager imm = (InputMethodManager)
                            ctx.getSystemService(Context.INPUT_METHOD_SERVICE);
                        if (imm != null) {
                            imm.hideSoftInputFromWindow(root.getWindowToken(), 0);
                        }
                    }
                });
            }
        });
        formRow(label, e, MATCH);
        return e;
    }

    /** The typed line above the buttons: what happened, or what to do next. */
    void detail(String text) {
        ensureFooter();
        detailView.setText(text == null ? "" : text);
        detailView.setVisibility(text == null || text.isEmpty() ? View.GONE : View.VISIBLE);
    }

    /**
     * A big button at the bottom right. Add the main one last: it sits at the
     * right-hand end (on top when the buttons are stacked) and is the one a
     * controller's A button presses when the screen appears.
     */
    View button(String label, boolean isPrimary, View.OnClickListener onClick) {
        ensureFooter();
        Button b = new Button(ctx);
        b.setText(label);
        b.setAllCaps(false);
        b.setTypeface(Branding.titleFont(ctx, label));
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        b.setTextColor(new ColorStateList(
            new int[][] {{android.R.attr.state_focused}, {android.R.attr.state_pressed}, {}},
            new int[] {PLATE, PLATE, isPrimary ? PLATE : INK}));
        b.setStateListAnimator(null);
        b.setMinHeight(dp(BUTTON_MIN_HEIGHT_DP));
        b.setMinimumHeight(dp(BUTTON_MIN_HEIGHT_DP));
        b.setMinWidth(dp(140));
        b.setMinimumWidth(dp(140));
        b.setPadding(dp(22), dp(8), dp(22), dp(8));
        b.setGravity(Gravity.CENTER);
        // The one in focus is red; out of focus the main one is dark, the other pale.
        StateListDrawable look = new StateListDrawable();
        look.addState(new int[] {android.R.attr.state_focused}, box(RED, INK, dp(2), dp(10)));
        look.addState(new int[] {android.R.attr.state_pressed}, box(RED, INK, dp(2), dp(10)));
        look.addState(new int[] {},
                      box(isPrimary ? INK : PLATE, isPrimary ? INK : FOLDER_EDGE, dp(2), dp(10)));
        b.setBackground(look);
        b.setFocusable(true);
        b.setOnClickListener(onClick);

        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(narrow ? MATCH : WRAP, WRAP);
        if (narrow) {
            lp.topMargin = dp(8);
            buttons.addView(b, isPrimary ? 0 : buttons.getChildCount(), lp);
        } else {
            lp.setMarginStart(dp(12));
            buttons.addView(b, lp);
        }
        if (isPrimary) {
            primary = b;
            b.setFocusedByDefault(true);
        }
        return b;
    }

    /** The main button, or null if the sheet has none. */
    View primaryButton() {
        return primary;
    }

    /**
     * Start with the focus on {@code first} and not on the main button: for a
     * form, which is worked through from the top. Android gives the focus to
     * the view marked as the default when the first controller press arrives,
     * so the mark is moved as well as the focus.
     */
    void focusFirst(View first) {
        if (primary != null) {
            primary.setFocusedByDefault(false);
        }
        first.setFocusedByDefault(true);
        first.requestFocus();
    }

    /**
     * From {@code last}, down goes to the main button. After the last line of
     * a form the next thing to do is save it; left to Android, down lands on
     * whichever button is nearest, which may be the one that throws the
     * typing away.
     */
    void downToPrimary(View last) {
        if (primary == null) {
            return;
        }
        if (primary.getId() == View.NO_ID) {
            primary.setId(View.generateViewId());
        }
        last.setNextFocusDownId(primary.getId());
    }

    /** Put the focus on the main button, so a controller's A button means it. */
    void focusPrimary() {
        if (primary != null) {
            primary.requestFocus();
        }
    }

    // --- the loading card ---------------------------------------------------

    /** What the loading screen is made of, for the activity to update. */
    static final class Loading {
        View root;
        /** The word LOADING and its dots; hidden once there is an error to show. */
        View heading;
        TextView dots;
        /** The typed line under it: the retry count, or the error. */
        TextView text;
        ProgressBar spinner;
    }

    /**
     * The loading screen: a small folder in the middle of the desk with the
     * logo printed on it, LOADING and a spinner.
     */
    static Loading loading(Context ctx) {
        DossierSheet s = new DossierSheet(ctx, true);
        Loading out = new Loading();

        LinearLayout card = new LinearLayout(ctx);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setGravity(Gravity.CENTER_HORIZONTAL);
        card.setBackground(new FolderDrawable(s.dp(120), s.dp(12), s.dp(14), s.dp(2)));
        card.setPadding(s.dp(28), s.dp(12) + s.dp(20), s.dp(28), s.dp(22));

        DisplayMetrics dm = ctx.getResources().getDisplayMetrics();
        int cardWidth = Math.min(s.dp(520), dm.widthPixels - s.dp(32));
        int logoWidth = Math.min(s.dp(300), cardWidth - s.dp(56));
        Bitmap logo = Branding.logo(ctx, logoWidth);
        if (logo != null) {
            ImageView picture = new ImageView(ctx);
            picture.setImageBitmap(logo);
            picture.setContentDescription("GoldenEye 007");
            card.addView(picture, new LinearLayout.LayoutParams(logo.getWidth(), logo.getHeight()));
        } else {
            card.addView(s.titled("GRISHENKO", 26, INK), new LinearLayout.LayoutParams(WRAP, WRAP));
        }

        // The word stays in the middle: the dots have a fixed space on its
        // right and an empty one of the same width balances it on the left.
        LinearLayout heading = s.row();  // word and dots sit on one baseline
        TextView dots = null;
        for (int side = 0; side < 2; side++) {
            TextView space = new TextView(ctx);
            space.setTypeface(Branding.typeBoldFont(ctx));
            space.setTextSize(TypedValue.COMPLEX_UNIT_SP, 22);
            space.setTextColor(INK);
            space.setEms(2);  // room for three dots
            heading.addView(space, new LinearLayout.LayoutParams(WRAP, WRAP));
            if (side == 0) {
                heading.addView(onTheLine(s.titled("LOADING", 22, INK)),
                                new LinearLayout.LayoutParams(WRAP, WRAP));
            } else {
                dots = space;
            }
        }
        LinearLayout.LayoutParams hp = new LinearLayout.LayoutParams(WRAP, WRAP);
        hp.topMargin = s.dp(14);
        card.addView(heading, hp);

        TextView text = s.typed("", 14, INK_SOFT);
        text.setGravity(Gravity.CENTER);
        LinearLayout.LayoutParams tp = new LinearLayout.LayoutParams(MATCH, WRAP);
        tp.topMargin = s.dp(4);
        card.addView(text, tp);

        ProgressBar spinner = new ProgressBar(ctx);
        spinner.setIndeterminateTintList(ColorStateList.valueOf(RED));
        LinearLayout.LayoutParams sp = new LinearLayout.LayoutParams(s.dp(44), s.dp(44));
        sp.topMargin = s.dp(10);
        card.addView(spinner, sp);

        // In a scroll view: an error that lists missing files can be long.
        ScrollView scroll = new ScrollView(ctx);
        scroll.setFillViewport(true);
        FrameLayout centre = new FrameLayout(ctx);
        centre.setPadding(s.dp(16), s.dp(16), s.dp(16), s.dp(16));
        centre.addView(card, new FrameLayout.LayoutParams(cardWidth, WRAP, Gravity.CENTER));
        scroll.addView(centre, new ScrollView.LayoutParams(MATCH, WRAP));

        FrameLayout root = new FrameLayout(ctx);
        root.setBackgroundColor(DESK);
        root.addView(scroll, new FrameLayout.LayoutParams(MATCH, MATCH));

        out.root = root;
        out.heading = heading;
        out.dots = dots;
        out.text = text;
        out.spinner = spinner;
        return out;
    }

    /** Only the helpers, for {@link #loading}: no sheet is laid out. */
    private DossierSheet(Context ctx, boolean helpersOnly) {
        this.ctx = ctx;
        this.narrow = false;
        this.root = null;
        this.scroll = null;
        this.page = null;
    }

    // --- pieces ---------------------------------------------------------------

    private void ensureSteps() {
        if (stepRows != null) {
            return;
        }
        LinearLayout block = new LinearLayout(ctx);
        block.setOrientation(narrow ? LinearLayout.VERTICAL : LinearLayout.HORIZONTAL);
        block.setGravity(Gravity.CENTER_VERTICAL);
        block.setClipChildren(false);
        stepRows = new LinearLayout(ctx);
        stepRows.setOrientation(LinearLayout.VERTICAL);
        stampSlot = new FrameLayout(ctx);
        // The stamp is tilted, so its corners reach into the padding around it.
        stampSlot.setClipChildren(false);
        stampSlot.setClipToPadding(false);
        stampSlot.setPadding(dp(22), dp(10), dp(22), dp(10));
        stampSlot.setVisibility(View.GONE);
        if (narrow) {
            block.addView(stepRows, new LinearLayout.LayoutParams(MATCH, WRAP));
            block.addView(stampSlot, new LinearLayout.LayoutParams(MATCH, WRAP));
        } else {
            block.addView(stepRows, new LinearLayout.LayoutParams(0, WRAP, 1f));
            block.addView(stampSlot, new LinearLayout.LayoutParams(WRAP, WRAP));
        }
        page.addView(block, new LinearLayout.LayoutParams(MATCH, WRAP));
    }

    private void ensureFooter() {
        if (buttons != null) {
            return;
        }
        // Pushes the detail line and the buttons to the bottom of the folder
        // when the sheet is shorter than the screen.
        page.addView(new View(ctx), new LinearLayout.LayoutParams(MATCH, 0, 1f));

        detailView = typed("", 13, INK);
        detailView.setVisibility(View.GONE);
        LinearLayout.LayoutParams dl = new LinearLayout.LayoutParams(MATCH, WRAP);
        dl.topMargin = dp(6);
        page.addView(detailView, dl);

        buttons = new LinearLayout(ctx);
        buttons.setOrientation(narrow ? LinearLayout.VERTICAL : LinearLayout.HORIZONTAL);
        buttons.setGravity(Gravity.END | Gravity.CENTER_VERTICAL);
        LinearLayout.LayoutParams bl = new LinearLayout.LayoutParams(MATCH, WRAP);
        bl.topMargin = dp(narrow ? 0 : 8);
        page.addView(buttons, bl);
    }

    private LinearLayout row() {
        LinearLayout r = new LinearLayout(ctx);
        r.setOrientation(LinearLayout.HORIZONTAL);
        return r;
    }

    private static boolean displayCoversAll(String text) {
        return Branding.displayCovers(text);
    }

    /** A title: the display font where it can draw the text, bold typed text where it cannot. */
    private TextView titled(String text, int sp, int color) {
        TextView t = new TextView(ctx);
        t.setText(text);
        t.setTypeface(Branding.titleFont(ctx, text));
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, sp);
        t.setTextColor(color);
        t.setIncludeFontPadding(false);
        return t;
    }

    /**
     * For a title that shares a line with typed text. The display font draws
     * its letters some way above the baseline, so beside typed text they look
     * raised; this moves the title down by that much. Does nothing for a font
     * whose letters stand on the baseline.
     */
    private static TextView onTheLine(TextView title) {
        Rect capital = new Rect();
        title.getPaint().getTextBounds("H", 0, 1, capital);
        title.setTranslationY(Math.max(0, -capital.bottom));
        return title;
    }

    /** Typed text. */
    private TextView typed(String text, int sp, int color) {
        TextView t = new TextView(ctx);
        t.setText(text);
        t.setTypeface(Branding.typeFont(ctx));
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, sp);
        t.setTextColor(color);
        return t;
    }

    private static GradientDrawable box(int fill, int edge, int edgeWidth, int radius) {
        GradientDrawable g = new GradientDrawable();
        g.setShape(GradientDrawable.RECTANGLE);
        g.setColor(fill);
        g.setStroke(edgeWidth, edge);
        g.setCornerRadius(radius);
        return g;
    }

    private int dp(int v) {
        return Math.round(TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v,
                                                    ctx.getResources().getDisplayMetrics()));
    }

    /** The folder: a tab at the top left and the body under it. */
    private static final class FolderDrawable extends Drawable {
        private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint edge = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final float tabWidth;
        private final float tabHeight;
        private final float radius;
        private final float stroke;

        FolderDrawable(float tabWidth, float tabHeight, float radius, float stroke) {
            this.tabWidth = tabWidth;
            this.tabHeight = tabHeight;
            this.radius = radius;
            this.stroke = stroke;
            fill.setStyle(Paint.Style.FILL);
            fill.setColor(FOLDER);
            edge.setStyle(Paint.Style.STROKE);
            edge.setStrokeWidth(stroke);
            edge.setColor(FOLDER_EDGE);
        }

        @Override
        public void draw(Canvas c) {
            Rect b = getBounds();
            float half = stroke / 2f;
            // The tab reaches down behind the body, which is drawn over it.
            RectF tab = new RectF(b.left + radius * 2f, b.top + half,
                                  Math.min(b.left + radius * 2f + tabWidth, b.right - radius * 2f),
                                  b.top + tabHeight + radius * 2f);
            c.drawRoundRect(tab, radius, radius, fill);
            c.drawRoundRect(tab, radius, radius, edge);
            RectF body = new RectF(b.left + half, b.top + tabHeight, b.right - half, b.bottom - half);
            c.drawRoundRect(body, radius, radius, fill);
            c.drawRoundRect(body, radius, radius, edge);
        }

        @Override
        public void setAlpha(int alpha) {}

        @Override
        public void setColorFilter(ColorFilter filter) {}

        @Override
        public int getOpacity() {
            return PixelFormat.TRANSLUCENT;
        }
    }

    /** A step's round badge: its number, or a tick once it is done. */
    private static final class BadgeDrawable extends Drawable {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final int number;
        private final boolean done;
        private final boolean current;

        BadgeDrawable(int number, boolean done, boolean current, Typeface digits) {
            this.number = number;
            this.done = done;
            this.current = current;
            paint.setTypeface(digits);
            paint.setTextAlign(Paint.Align.CENTER);
        }

        @Override
        public void draw(Canvas c) {
            Rect b = getBounds();
            float cx = b.exactCenterX();
            float cy = b.exactCenterY();
            float r = Math.min(b.width(), b.height()) / 2f;
            float line = Math.max(2f, r * 0.14f);
            if (done || current) {
                paint.setStyle(Paint.Style.FILL);
                paint.setColor(done ? INK : RED);
                c.drawCircle(cx, cy, r, paint);
            } else {
                paint.setStyle(Paint.Style.STROKE);
                paint.setStrokeWidth(line);
                paint.setColor(INK_SOFT);
                c.drawCircle(cx, cy, r - line / 2f, paint);
            }
            if (done) {
                Path tick = new Path();
                tick.moveTo(cx - r * 0.45f, cy + r * 0.02f);
                tick.lineTo(cx - r * 0.12f, cy + r * 0.36f);
                tick.lineTo(cx + r * 0.48f, cy - r * 0.34f);
                paint.setStyle(Paint.Style.STROKE);
                paint.setStrokeWidth(line * 1.5f);
                paint.setStrokeCap(Paint.Cap.ROUND);
                paint.setStrokeJoin(Paint.Join.ROUND);
                paint.setColor(PLATE);
                c.drawPath(tick, paint);
                return;
            }
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(current ? PLATE : INK_SOFT);
            paint.setTextSize(r * 1.05f);
            Paint.FontMetrics m = paint.getFontMetrics();
            c.drawText(Integer.toString(number), cx, cy - (m.ascent + m.descent) / 2f, paint);
        }

        @Override
        public void setAlpha(int alpha) {}

        @Override
        public void setColorFilter(ColorFilter filter) {}

        @Override
        public int getOpacity() {
            return PixelFormat.TRANSLUCENT;
        }
    }
}
