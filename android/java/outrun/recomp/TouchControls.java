package outrun.recomp;

import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.util.Log;
import android.util.SparseIntArray;
import android.view.DisplayCutout;
import android.view.HapticFeedbackConstants;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;

/**
 * See-through controls over the picture, for playing without a gamepad. In a race: two steering buttons on the left, the
 * pedals on the right (the large one is the accelerator). Elsewhere: a D-pad, A and B. A finger may slide from one
 * steering button or pedal to the other without lifting. Touches beside the controls go to the game, whose menus take
 * them as a mouse. Upright, the picture goes to the top and the controls sit below it. No gear buttons: they are for Automatic.
 */
final class TouchControls extends View {
    private static final int NONE = 0, STEER = 1, PEDALS = 2, DPAD = 3, FORMAT = 4, BUTTON = 16;  // BUTTON + index
    private static final long TICK_MS = 100;

    private static final class Button {
        final int bit; final String label; float x, y, r;
        Button(int bit, String label) { this.bit = bit; this.label = label; }
        void at(float x, float y, float r) { this.x = x; this.y = y; this.r = r; }
        boolean hit(float px, float py) { return Math.hypot(px - x, py - y) < r * 1.35f; }
    }

    private final Button pause = new Button(TouchPad.START, "II"), view = new Button(TouchPad.Y, "VIEW");
    private final Button a = new Button(TouchPad.A, "A"), b = new Button(TouchPad.B, "B"), start = new Button(TouchPad.START, "START");
    private final Button[] raceButtons = {pause, view}, menuButtons = {a, b, start};

    private final RectF left = new RectF(), right = new RectF(), gas = new RectF(), brake = new RectF();
    private float padX, padY, padR;  // the D-pad
    private float unit = 1;          // a hundredth of the screen's height
    private boolean race;
    private final View picture;
    private boolean narrow;          // 4:3 chosen with the switch (upright only)
    private boolean cropped, settingsRead;
    private final RectF format = new RectF();  // the 4:3 / wide switch; empty when there is none
    private float shape = 16 / 9f;   // the picture's width for its height (Aspect Ratio)

    private final SparseIntArray fingers = new SparseIntArray();  // finger -> what it went down on
    private int buttons, steer;
    private boolean onGas, onBrake;

    private static final long PAD_QUIET_NS = 3_000_000_000L;
    private boolean asked;             // a touch called the controls back though a gamepad is listed
    private long padUsedAt = System.nanoTime() - PAD_QUIET_NS;

    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), line = new Paint(Paint.ANTI_ALIAS_FLAG),
            text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path path = new Path();
    private final RectF bar = new RectF();
    private final Runnable tick = new Runnable() {
        @Override public void run() { update(); postDelayed(this, TICK_MS); }
    };

    /** picture: the game's own view. */
    TouchControls(Context context, View picture) {
        super(context);
        this.picture = picture;
        narrow = context.getSharedPreferences("touch", Context.MODE_PRIVATE).getBoolean("narrow", false);
        setFocusable(false);
        line.setStyle(Paint.Style.STROKE);
        text.setTextAlign(Paint.Align.CENTER);
        text.setFakeBoldText(true);
    }

    void resume() { removeCallbacks(tick); post(tick); }
    void pause() { removeCallbacks(tick); release(); }

    /**
     * The screen was touched. The system may list a gamepad that is off or out of reach: the controls come back, unless
     * that gamepad was used a moment ago.
     */
    void touched() {
        if (getVisibility() == VISIBLE || System.nanoTime() - padUsedAt < PAD_QUIET_NS) return;
        asked = true;
        update();
    }

    /** A real gamepad's button or stick was used: it has the game again. */
    void gamepadUsed() {
        padUsedAt = System.nanoTime();
        if (!asked) return;
        asked = false;
        update();
    }

    /** A real gamepad takes over: the controls go away, and come back when it leaves. */
    private static boolean gamepadConnected() {
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice d = InputDevice.getDevice(id);
            if (d == null || d.isVirtual()) continue;
            if ((d.getSources() & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK) return true;
            if ((d.getSources() & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                    && d.hasKeys(KeyEvent.KEYCODE_BUTTON_A)[0]) return true;
        }
        return false;
    }

    void update() {
        final boolean gamepad = gamepadConnected();
        if (!gamepad) asked = false;
        final boolean wanted = asked || !gamepad;
        final boolean racing = TouchPad.tick(wanted);
        final float now = TouchPad.shape();
        if (now > 0 && (now != shape || !settingsRead)) {
            if (!settingsRead) followMenus();
            settingsRead = true;
            shape = now;
            arrange(getWidth(), getHeight());
            placePicture();
        }
        if (wanted != (getVisibility() == VISIBLE)) {
            release();
            setVisibility(wanted ? VISIBLE : INVISIBLE);  // (not GONE: it still follows the screen for the picture)
            Log.i("OutRun", "touch controls: " + (!wanted ? "away, a gamepad is connected" : asked ? "called back by a touch" : "shown"));
        }
        if (racing != race) {
            release();
            race = racing;
            invalidate();
        }
    }

    private void release() {
        fingers.clear();
        hold(0, 0, false, false);
    }

    @Override protected void onSizeChanged(int w, int h, int oldW, int oldH) {
        release();
        arrange(w, h);
        post(this::placePicture);  // (not from inside the layout pass)
    }

    /**
     * The switch: 4:3 is the middle of the game's wide picture (its own 4:3 shows the same), so it needs no restart: the
     * game's view gets wider than the screen and its sides stay outside.
     */
    private boolean canSwitch() { return shape > 4 / 3f + 0.01f; }

    /** The wide side of the switch, as the game's menus call it. */
    private String wideName() { return shape > 3 ? "32:9" : shape > 1.9f ? "21:9" : shape > 1.7f ? "16:9" : "16:10"; }

    /** Picking an Aspect Ratio in the game's menus moves the switch; after that, the switch's last place counts. */
    private void followMenus() {
        final SharedPreferences saved = getContext().getSharedPreferences("touch", Context.MODE_PRIVATE);
        final int chosen = TouchPad.chosen();
        if (saved.getInt("chosen", -1) == chosen) return;
        narrow = chosen == 1;
        saved.edit().putInt("chosen", chosen).putBoolean("narrow", narrow).apply();
    }

    private void switchFormat() {
        narrow = !narrow;
        getContext().getSharedPreferences("touch", Context.MODE_PRIVATE).edit().putBoolean("narrow", narrow).apply();
        post(this::placePicture);
        invalidate();
    }

    private int camera() {
        final WindowInsets insets = getRootWindowInsets();
        final DisplayCutout cutout = insets == null ? null : insets.getDisplayCutout();
        return cutout == null ? 0 : cutout.getSafeInsetTop();
    }

    /** Upright, the game's view is only as high as its picture, at the top: the rest is for the fingers. */
    private void placePicture() {
        final int w = getWidth(), h = getHeight();
        if (w <= 0 || h <= 0) return;
        final boolean upright = h > w, crop = upright && narrow && canSwitch();
        if (crop != cropped) TouchPad.crop(cropped = crop);
        int wide = ViewGroup.LayoutParams.MATCH_PARENT, high = wide, top = 0, side = 0;
        if (upright) {
            high = Math.min(Math.round(w / (crop ? 4 / 3f : shape)), h);
            top = camera();
            if (crop) {
                side = (Math.round(high * shape) - w) / 2;
                wide = w + 2 * side;
            }
        }
        final ViewGroup.MarginLayoutParams now = (ViewGroup.MarginLayoutParams) picture.getLayoutParams();
        if (now.width == wide && now.height == high && now.topMargin == top) return;
        now.width = wide;
        now.height = high;
        now.topMargin = top;
        now.leftMargin = now.rightMargin = -side;
        picture.setLayoutParams(now);
    }

    private void arrange(int w, int h) {
        unit = Math.min(w, h) / 100f;
        if (h > w) upright(w, h); else lying(w, h);
        invalidate();
    }

    private void lying(int w, int h) {
        final float u = unit, edge = 6 * u, low = h - 5 * u;
        format.setEmpty();
        // Just above the game's speedometer, a little under the middle.
        final float turnLow = 0.65f * h;
        left.set(edge, turnLow - 24 * u, edge + 23 * u, turnLow);
        right.set(edge + 26 * u, left.top, edge + 49 * u, turnLow);
        gas.set(w - edge - 19 * u, low - 43 * u, w - edge, low);
        brake.set(w - edge - 42 * u, low - 31 * u, w - edge - 23 * u, low);
        // Well clear of the pedals.
        pause.at(w - edge - 5 * u, 24 * u, 5 * u);
        view.at(w - edge - 18 * u, 24 * u, 5 * u);
        padR = 21 * u;
        padX = edge + padR;
        padY = low - padR;
        a.at(w - edge - 9 * u, low - 20 * u, 9 * u);
        b.at(w - edge - 31 * u, low - 9 * u, 9 * u);
        start.at(w - edge - 7 * u, 24 * u, 7 * u);
    }

    private void upright(int w, int h) {
        final float u = unit, edge = 4 * u;
        // The picture is at the top, just under the camera. (The buttons stay put when its format changes.)
        final float pictureLow = camera() + w / Math.min(shape, 4 / 3f);
        // Off the lower edge, where the thumbs are; the steering buttons higher than the pedals.
        final float low = h - Math.max(8 * u, (h - pictureLow) * 0.17f), turnLow = low - 27 * u;
        left.set(edge, turnLow - 32 * u, edge + 22 * u, turnLow);
        right.set(edge + 24 * u, left.top, edge + 46 * u, turnLow);
        gas.set(w - edge - 19 * u, low - 50 * u, w - edge, low);
        brake.set(w - edge - 40 * u, low - 36 * u, w - edge - 21 * u, low);
        final float top = Math.max(pictureLow + 9 * u, gas.top - 24 * u);
        pause.at(w - edge - 6 * u, top, 6 * u);
        view.at(w - edge - 21 * u, top, 6 * u);
        if (canSwitch()) format.set(edge, top - 5 * u, edge + 32 * u, top + 5 * u); else format.setEmpty();
        padR = 23 * u;
        padX = edge + padR;
        padY = low - 2 * u - padR;
        a.at(w - edge - 10 * u, low - 27 * u, 10 * u);
        b.at(w - edge - 32 * u, low - 14 * u, 10 * u);
        start.at(w - edge - 8 * u, top, 8 * u);
    }

    /** What a finger landing here takes hold of. */
    private int under(float x, float y) {
        final Button[] shown = race ? raceButtons : menuButtons;
        for (int i = 0; i < shown.length; ++i) if (shown[i].hit(x, y)) return BUTTON + i;
        final float m = 4 * unit;
        if (!format.isEmpty() && x < format.right + m && y > format.top - m && y < format.bottom + m) return FORMAT;
        if (!race) return Math.hypot(x - padX, y - padY) < padR + m ? DPAD : NONE;
        if (x < right.right + m && y > left.top - m && y < left.bottom + 2 * m) return STEER;
        if (x > brake.left - m && y > (x < gas.left ? brake.top : gas.top) - m) return PEDALS;
        return NONE;
    }

    @Override public boolean onTouchEvent(MotionEvent e) {
        final int action = e.getActionMasked(), index = e.getActionIndex();
        switch (action) {
            case MotionEvent.ACTION_DOWN:
                fingers.clear();
                // (fall through)
            case MotionEvent.ACTION_POINTER_DOWN: {
                final int what = under(e.getX(index), e.getY(index));
                if (what == NONE && action == MotionEvent.ACTION_DOWN) return false;  // the game's own
                fingers.put(e.getPointerId(index), what);
                if (what == FORMAT) switchFormat();
                if (what != NONE) performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY);
                break;
            }
            case MotionEvent.ACTION_POINTER_UP:
                fingers.delete(e.getPointerId(index));
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_CANCEL:
                release();
                return true;
            default:
                break;
        }
        int held = 0, turn = 0;
        boolean go = false, stop = false;
        for (int i = 0; i < e.getPointerCount(); ++i) {
            final int what = fingers.get(e.getPointerId(i), NONE);
            final float x = e.getX(i), y = e.getY(i);
            if (what == STEER) {
                turn += x < (left.right + right.left) / 2 ? -1 : 1;
            } else if (what == PEDALS) {
                if (x < (brake.right + gas.left) / 2) stop = true; else go = true;
            } else if (what == DPAD) {
                final float dx = x - padX, dy = y - padY;
                if (Math.hypot(dx, dy) < padR * 0.2f) continue;
                if (Math.abs(dx) > Math.abs(dy)) held |= dx < 0 ? TouchPad.LEFT : TouchPad.RIGHT;
                else held |= dy < 0 ? TouchPad.UP : TouchPad.DOWN;
            } else if (what >= BUTTON) {
                held |= (race ? raceButtons : menuButtons)[what - BUTTON].bit;
            }
        }
        hold(held, Integer.signum(turn), go, stop);
        return true;
    }

    private void hold(int newButtons, int newSteer, boolean newGas, boolean newBrake) {
        if (newButtons == buttons && newSteer == steer && newGas == onGas && newBrake == onBrake) return;
        buttons = newButtons;
        steer = newSteer;
        onGas = newGas;
        onBrake = newBrake;
        TouchPad.hold(buttons, steer, onGas, onBrake);
        invalidate();
    }

    // Drawn again only when something changes: nothing to pay while driving straight on.

    private void ink(boolean pressed) {
        fill.setColor(pressed ? 0x66FFFFFF : 0x1FFFFFFF);
        line.setColor(pressed ? 0xE6FFFFFF : 0x80FFFFFF);
        line.setStrokeWidth(0.45f * unit);
        text.setColor(pressed ? 0xFFFFFFFF : 0xB3FFFFFF);
    }

    /** The two formats side by side, the one in use lit. */
    private void format(Canvas c) {
        final float half = format.height() / 2, middle = format.centerX();
        ink(false);
        box(c, format, half);
        ink(true);
        bar.set(narrow ? format.left : middle, format.top, narrow ? middle : format.right, format.bottom);
        c.drawRoundRect(bar, half, half, fill);
        text.setTextSize(4.4f * unit);
        final float y = format.centerY() - (text.ascent() + text.descent()) / 2;
        text.setColor(narrow ? 0xFFFFFFFF : 0x99FFFFFF);
        c.drawText("4:3", (format.left + middle) / 2, y, text);
        text.setColor(narrow ? 0x99FFFFFF : 0xFFFFFFFF);
        c.drawText(wideName(), (middle + format.right) / 2, y, text);
    }

    @Override protected void onDraw(Canvas c) {
        if (!format.isEmpty()) format(c);
        if (race) {
            arrow(c, left, -1, steer < 0);
            arrow(c, right, 1, steer > 0);
            pedal(c, brake, 3, onBrake);
            pedal(c, gas, 5, onGas);
            for (Button button : raceButtons) round(c, button);
        } else {
            dpad(c);
            for (Button button : menuButtons) round(c, button);
        }
    }

    private void box(Canvas c, RectF r, float corner) {
        c.drawRoundRect(r, corner, corner, fill);
        c.drawRoundRect(r, corner, corner, line);
    }

    private void triangle(Canvas c, float x, float y, float size, int dx, int dy) {
        path.reset();
        path.moveTo(x + dx * size, y + dy * size);
        path.lineTo(x - dx * size * 0.6f + dy * size, y - dy * size * 0.6f + dx * size);
        path.lineTo(x - dx * size * 0.6f - dy * size, y - dy * size * 0.6f - dx * size);
        path.close();
        c.drawPath(path, text);
    }

    private void arrow(Canvas c, RectF r, int side, boolean pressed) {
        ink(pressed);
        // (lighter than the rest: the road is behind these two)
        fill.setColor(pressed ? 0x40FFFFFF : 0x12FFFFFF);
        text.setColor(pressed ? 0xB3FFFFFF : 0x73FFFFFF);
        box(c, r, 5 * unit);
        triangle(c, r.centerX(), r.centerY(), 5.5f * unit, side, 0);
    }

    /** A pedal: a plate with its grip bars. */
    private void pedal(Canvas c, RectF r, int bars, boolean pressed) {
        ink(pressed);
        box(c, r, 4 * unit);
        final float step = r.height() / (bars + 1), half = 0.8f * unit;
        for (int i = 1; i <= bars; ++i) {
            final float y = r.top + i * step;
            bar.set(r.left + 4 * unit, y - half, r.right - 4 * unit, y + half);
            c.drawRoundRect(bar, half, half, text);
        }
    }

    private void round(Canvas c, Button button) {
        ink((buttons & button.bit) != 0);
        c.drawCircle(button.x, button.y, button.r, fill);
        c.drawCircle(button.x, button.y, button.r, line);
        text.setTextSize(button.label.length() > 4 ? button.r * 0.44f : button.label.length() > 2 ? button.r * 0.55f : button.r);
        c.drawText(button.label, button.x, button.y - (text.ascent() + text.descent()) / 2, text);
    }

    private void dpad(Canvas c) {
        final int[][] arms = {{TouchPad.UP, 0, -1}, {TouchPad.DOWN, 0, 1}, {TouchPad.LEFT, -1, 0}, {TouchPad.RIGHT, 1, 0}};
        for (int[] arm : arms) {
            ink((buttons & arm[0]) != 0);
            final float x = padX + arm[1] * padR * 0.66f, y = padY + arm[2] * padR * 0.66f, half = padR * 0.32f;
            bar.set(x - half, y - half, x + half, y + half);
            box(c, bar, 2.5f * unit);
            triangle(c, x, y, 2.8f * unit, arm[1], arm[2]);
        }
    }
}
