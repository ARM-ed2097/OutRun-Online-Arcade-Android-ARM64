package outrun.recomp;

import android.content.Intent;
import android.os.Bundle;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import org.libsdl.app.SDLActivity;

/** The game's window: SDL's activity, full screen, with the touch controls over it. */
public class Game extends SDLActivity {
    private TouchControls touch;

    @Override protected String[] getLibraries() { return new String[] {"c++_shared", "rexruntime", "main"}; }

    @Override protected void onCreate(Bundle state) {
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        super.onCreate(state);
        if (mSurface != null) {
            mSurface.setDefaultFocusHighlightEnabled(false);
            touch = new TouchControls(this, mSurface);
            mLayout.addView(touch, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        }
        fullScreen();
    }

    @Override protected void onResume() {
        super.onResume();
        if (touch != null) touch.resume();
    }

    @Override protected void onPause() {
        if (touch != null) touch.pause();
        super.onPause();
    }

    @Override public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (focus) fullScreen();
    }

    // Who plays: a touch calls the controls back, a gamepad's button or stick sends them away (TouchControls).

    @Override public boolean dispatchTouchEvent(MotionEvent e) {
        if (touch != null && e.getActionMasked() == MotionEvent.ACTION_DOWN) touch.touched();
        return super.dispatchTouchEvent(e);
    }

    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        if (touch != null && KeyEvent.isGamepadButton(e.getKeyCode())) touch.gamepadUsed();
        return super.dispatchKeyEvent(e);
    }

    private static final int[] AXES = {MotionEvent.AXIS_X, MotionEvent.AXIS_Y, MotionEvent.AXIS_HAT_X, MotionEvent.AXIS_HAT_Y,
            MotionEvent.AXIS_LTRIGGER, MotionEvent.AXIS_RTRIGGER, MotionEvent.AXIS_GAS, MotionEvent.AXIS_BRAKE};

    @Override public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if (touch != null && e.isFromSource(InputDevice.SOURCE_JOYSTICK))
            for (int axis : AXES)
                if (Math.abs(e.getAxisValue(axis)) > 0.4f) { touch.gamepadUsed(); break; }
        return super.dispatchGenericMotionEvent(e);
    }

    private void fullScreen() {
        getWindow().setDecorFitsSystemWindows(false);
        WindowInsetsController bars = getWindow().getInsetsController();
        if (bars == null) return;
        bars.hide(WindowInsets.Type.systemBars());
        bars.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
    }

    /** Called by the game (src/android_start.cpp) after a setting that needs a restart. */
    public void restartGame() {
        startActivity(new Intent(this, Restart.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                .putExtra("pid", android.os.Process.myPid()));
    }
}
