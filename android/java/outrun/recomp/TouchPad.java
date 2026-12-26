package outrun.recomp;

/** The game's side of the touch controls (src/android_touch.cpp). */
final class TouchPad {
    // SDL_GamepadButton, as bits.
    static final int A = 1, B = 1 << 1, Y = 1 << 3, START = 1 << 6;
    static final int UP = 1 << 11, DOWN = 1 << 12, LEFT = 1 << 13, RIGHT = 1 << 14;

    /** What the fingers hold. steer: -1 left, 0, 1 right. */
    static native void hold(int buttons, int steer, boolean gas, boolean brake);
    /** Connects or removes the virtual gamepad; returns whether a race is being driven. */
    static native boolean tick(boolean wanted);

    /** The picture's width for its height (Aspect Ratio); 0 while the game has not read its settings. */
    static native float shape();

    /** Aspect Ratio in the game's menus: 1 is 4:3. */
    static native int chosen();
    /** Only the middle 4:3 of a 16:9 picture is on the screen: the game moves its race display in. */
    static native void crop(boolean on);

    private TouchPad() {}
}
