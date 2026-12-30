package io.github.ariamokr.starship.mobile;

import android.app.AlertDialog;
import android.content.Context;
import android.content.res.Configuration;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Rect;
import android.os.Build;
import android.os.Bundle;
import android.os.SystemClock;
import android.text.method.DigitsKeyListener;
import android.util.TypedValue;
import android.view.DisplayCutout;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.RoundedCorner;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.widget.EditText;
import android.widget.FrameLayout;

import org.libsdl.app.SDLControllerManager;

import java.util.List;

import io.github.ariamokr.starship.GameActivity;

// The game on a phone or tablet. What it shares with the headset's app is in GameActivity (../game), and what it does with the messages
// below is in src/port/handheld/Handheld.cpp
public class MobileActivity extends GameActivity {
    private static native void nativeMenu();                       // the menu was asked for: open it, or close it
    private static native void nativeBack();                       // "back": the same, unless there's something else to go back from
    private static native void nativeAway();                       // the player leaves for another app, or the screen goes off
    private static native void nativeInsets(int left, int right);  // what a camera or a round corner takes of the screen's upper edge
    private static native void nativeText(String text);            // the answer to askText
    private static native void nativeAr(int state, String words);  // what the camera for AR is doing (ArCamera)

    private ArCamera camera;
    private MenuButton menuButton;
    private boolean menuShown;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        if (mLayout == null) {
            return; // (the game's library doesn't run here. SDL says so)
        }
        // How large things are: the menu's letters as large as the ones of other apps, if its owner likes them larger, too. The buttons on
        // the screen are made for thumbs, and those stay the same
        final Configuration how = getResources().getConfiguration();
        final float scale = how.densityDpi / 145f;
        nativeSetenv("STARSHIP_UI_SCALE", Float.toString(scale * Math.max(1f, Math.min(how.fontScale, 1.3f))));
        nativeSetenv("STARSHIP_TOUCH_SCALE", Float.toString(scale));

        camera = new ArCamera(this, MobileActivity::nativeAr);

        final int size = pixels(48);
        final FrameLayout.LayoutParams place = new FrameLayout.LayoutParams(size, size, Gravity.TOP | Gravity.CENTER_HORIZONTAL);
        place.topMargin = pixels(4);
        menuButton = new MenuButton(this);
        menuButton.setContentDescription("Menu");
        menuButton.setOnClickListener(view -> nativeMenu());
        addContentView(menuButton, place);
        menuButton.show(true);

        getWindow().getDecorView().setOnApplyWindowInsetsListener((view, insets) -> {
            nativeInsets(taken(insets, true), taken(insets, false));
            return view.onApplyWindowInsets(insets);
        });
    }

    // Three lines, on something dark. It isn't in the way of the game: it fades after a few seconds, and every touch brings it back
    private static class MenuButton extends View {
        private static final long STAYS = 5000, FADES = 600; // (milliseconds)
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private long shown;

        MenuButton(Context context) {
            super(context);
        }

        void show(boolean wanted) {
            shown = SystemClock.uptimeMillis();
            setVisibility(wanted ? VISIBLE : GONE);
            invalidate();
        }

        @Override
        protected void onDraw(Canvas canvas) {
            final long fading = SystemClock.uptimeMillis() - shown - STAYS;
            if (fading >= FADES) {
                return; // (nothing to see, but whoever knows where it is can still press it)
            }
            final float left = (fading > 0) ? 1f - (float) fading / FADES : 1f;
            postInvalidateDelayed(Math.max(16, -fading));
            final float all = getWidth();
            paint.setColor(Color.argb(0.56f * left, 0f, 0f, 0f));
            canvas.drawRoundRect(all * 0.08f, all * 0.08f, all * 0.92f, all * 0.92f, all * 0.2f, all * 0.2f, paint);
            paint.setColor(isPressed() ? Color.argb(left, 1f, 0.69f, 0f) : Color.argb(left, 1f, 1f, 1f));
            paint.setStrokeWidth(all * 0.07f);
            paint.setStrokeCap(Paint.Cap.ROUND);
            for (float y : new float[] { 0.34f, 0.5f, 0.66f }) {
                canvas.drawLine(all * 0.3f, all * y, all * 0.7f, all * y, paint);
            }
        }

        @Override
        protected void drawableStateChanged() {
            super.drawableStateChanged();
            invalidate();
        }
    }

    @Override
    public boolean dispatchTouchEvent(MotionEvent event) {
        if ((event.getActionMasked() == MotionEvent.ACTION_DOWN) && (menuButton != null)) {
            menuButton.show(!menuShown); // (the menu has a way out of its own)
        }
        return super.dispatchTouchEvent(event);
    }

    // The system's "back", a swipe or a button at the edge, opens and closes the menu, and so does Escape on a keyboard. A gamepad has a
    // button that is called "back" too: that one the game hears itself
    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        final int key = event.getKeyCode();
        if (((key == KeyEvent.KEYCODE_BACK) || (key == KeyEvent.KEYCODE_ESCAPE)) && (mLayout != null) &&
            !SDLControllerManager.isDeviceSDLJoystick(event.getDeviceId())) {
            if ((event.getAction() == KeyEvent.ACTION_UP) && !event.isCanceled()) {
                nativeBack();
            }
            return true;
        }
        return super.dispatchKeyEvent(event);
    }

    @Override
    protected void onPause() {
        if (mLayout != null) {
            nativeAway();
        }
        if (camera != null) {
            camera.onPause();
        }
        super.onPause();
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (camera != null) {
            camera.onResume();
        }
    }

    @Override
    public void onRequestPermissionsResult(int request, String[] permissions, int[] results) {
        if ((camera == null) || !camera.onAnswer(request)) {
            super.onRequestPermissionsResult(request, permissions, results);
        }
    }

    // SDL would let the picture turn upright with the device
    @Override
    public void setOrientationBis(int w, int h, boolean resizable, String hint) {
        super.setOrientationBis(w, h, resizable, "LandscapeLeft LandscapeRight");
    }

    private int pixels(float dp) {
        return Math.round(TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, dp, getResources().getDisplayMetrics()));
    }

    private static int taken(WindowInsets insets, boolean left) {
        int taken = 0;
        final DisplayCutout cutout = insets.getDisplayCutout();
        if (cutout != null) {
            taken = left ? cutout.getSafeInsetLeft() : cutout.getSafeInsetRight();
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            final RoundedCorner corner = insets.getRoundedCorner(left ? RoundedCorner.POSITION_TOP_LEFT : RoundedCorner.POSITION_TOP_RIGHT);
            if (corner != null) {
                taken = Math.max(taken, Math.round(corner.getRadius() * 0.45f)); // (a line of text at the edge loses that much)
            }
        }
        return taken;
    }

    // ---- Called by the game, in its own thread --------------------------------------------------------------------------------------

    @SuppressWarnings("unused")
    public void menuShown(boolean shown) {
        runOnUiThread(() -> {
            menuShown = shown;
            menuButton.show(!menuShown); // (the menu has a way out of its own)
        });
    }

    // Whether the fingers fly: then the swipes from the edges, which the system takes for its own, have to be the game's
    @SuppressWarnings("unused")
    public void touchControls(boolean on) {
        runOnUiThread(() -> mLayout.setSystemGestureExclusionRects(
                on ? List.of(new Rect(0, 0, mLayout.getWidth(), mLayout.getHeight())) : List.of()));
    }

    // The camera with Google's AR service: whether the game wants it, and what it sees now (ArCamera)
    @SuppressWarnings("unused")
    public void arWant(boolean on, boolean byHand) {
        camera.want(on, byHand);
    }

    @SuppressWarnings("unused")
    public int arLook(int texture, int width, int height, int asked, float[] told) {
        return camera.look(texture, width, height, asked, told);
    }

    // Some digits and dots: the address of a friend's game
    @SuppressWarnings("unused")
    public void askText(String title, String start) {
        runOnUiThread(() -> {
            final EditText field = new EditText(this);
            field.setSingleLine();
            field.setKeyListener(DigitsKeyListener.getInstance("0123456789."));
            field.setImeOptions(EditorInfo.IME_ACTION_DONE | EditorInfo.IME_FLAG_NO_EXTRACT_UI);
            field.setText(start);
            field.setSelection(field.length());
            final FrameLayout around = new FrameLayout(this);
            around.setPadding(pixels(20), pixels(8), pixels(20), 0);
            around.addView(field);
            final AlertDialog dialog = new AlertDialog.Builder(this)
                    .setTitle(title)
                    .setView(around)
                    .setPositiveButton("OK", (which, button) -> nativeText(field.getText().toString().trim()))
                    .setNegativeButton("Cancel", null)
                    .create();
            field.setOnEditorActionListener((view, action, event) -> {
                nativeText(field.getText().toString().trim());
                dialog.dismiss();
                return true;
            });
            final Window window = dialog.getWindow();
            if (window != null) {
                window.setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE);
            }
            dialog.show();
            field.requestFocus();
        });
    }
}
