package io.github.ariamokr.starship.view;

import android.annotation.SuppressLint;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapShader;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.text.Layout;
import android.text.StaticLayout;
import android.text.TextPaint;
import android.view.MotionEvent;
import android.view.View;

import java.util.ArrayList;
import java.util.List;

/** What lies over the picture: a message, the markers that the camera sees, and the four points when they're set by hand */
@SuppressLint("ViewConstructor")
final class Overlay extends View {
    private static final int GREEN = 0xFF6CE08A, YELLOW = 0xFFF2C94C; // (yellow: the headset hasn't seen it yet)

    private final float dp;
    private final TextPaint text = new TextPaint(Paint.ANTI_ALIAS_FLAG);
    private final Paint back = new Paint(Paint.ANTI_ALIAS_FLAG), line = new Paint(Paint.ANTI_ALIAS_FLAG),
                        picture = new Paint(Paint.FILTER_BITMAP_FLAG), glass = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final TextPaint number = new TextPaint(Paint.ANTI_ALIAS_FLAG), large = new TextPaint(Paint.ANTI_ALIAS_FLAG);

    private String message = "";
    private StaticLayout layout;
    private int layoutWidth;
    private int pictureWidth = 4, pictureHeight = 3;
    private final RectF shown = new RectF(); // where the camera's picture is on the screen
    private List<double[]> outlines = new ArrayList<>(); // of the markers: x and y of the corners, the number, known or not
    private int count; // seconds until a photo (0: none)

    // By hand
    private Bitmap still;
    private final List<float[]> points = new ArrayList<>(); // in the picture's pixels
    private int moving = -1;
    private float offsetX, offsetY; // from the finger to the point
    private Runnable onPoints;

    Overlay(Context context) {
        super(context);
        dp = context.getResources().getDisplayMetrics().density;
        text.setColor(Color.WHITE);
        text.setTextSize(18 * dp);
        back.setColor(0xB0101418);
        line.setStyle(Paint.Style.STROKE);
        line.setStrokeWidth(2.5f * dp);
        line.setStrokeJoin(Paint.Join.ROUND);
        number.setColor(GREEN);
        number.setTextSize(22 * dp);
        number.setTypeface(Typeface.DEFAULT_BOLD);
        number.setShadowLayer(3 * dp, 0, 0, Color.BLACK);
        large.setColor(Color.WHITE);
        large.setTypeface(Typeface.DEFAULT_BOLD);
        large.setTextAlign(Paint.Align.CENTER);
    }

    void setPictureSize(int width, int height) {
        pictureWidth = width;
        pictureHeight = height;
        place(getWidth(), getHeight());
        invalidate();
    }

    void setMessage(String newMessage) {
        if (!message.equals(newMessage)) {
            message = newMessage;
            layout = null;
            invalidate();
        }
    }

    /** The timer: so many seconds are left (0: it's over) */
    void setCount(int seconds) {
        count = seconds;
        invalidate();
    }

    void setOutlines(List<double[]> newOutlines) {
        if (!outlines.isEmpty() || !newOutlines.isEmpty()) {
            outlines = newOutlines;
            invalidate();
        }
    }

    /** The four points are set on this picture. changed: is called whenever a point has been set */
    void beginByHand(Bitmap on, Runnable changed) {
        still = on;
        points.clear();
        moving = -1;
        onPoints = changed;
        glass.setShader(new BitmapShader(on, Shader.TileMode.CLAMP, Shader.TileMode.CLAMP));
        invalidate();
    }

    void endByHand() {
        still = null;
        glass.setShader(null);
        onPoints = null;
        invalidate();
    }

    boolean byHand() {
        return still != null;
    }

    /** null: not all four yet */
    double[][] points() {
        if (points.size() < 4) {
            return null;
        }
        final double[][] result = new double[4][];
        for (int i = 0; i < 4; i++) {
            result[i] = new double[] { points.get(i)[0], points.get(i)[1] };
        }
        return result;
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldW, int oldH) {
        place(w, h);
        layout = null;
    }

    private void place(int w, int h) {
        final float scale = Math.min((float) w / pictureWidth, (float) h / pictureHeight);
        final float width = pictureWidth * scale, height = pictureHeight * scale;
        shown.set((w - width) / 2, (h - height) / 2, (w + width) / 2, (h + height) / 2);
    }

    private float x(double inPicture) {
        return shown.left + (float) inPicture * shown.width() / pictureWidth;
    }

    private float y(double inPicture) {
        return shown.top + (float) inPicture * shown.height() / pictureHeight;
    }

    @Override
    protected void onDraw(Canvas canvas) {
        if (still != null) {
            canvas.drawBitmap(still, null, shown, picture);
        } else {
            for (double[] one : outlines) {
                final Path path = new Path();
                for (int i = 0; i < 4; i++) {
                    if (i == 0) {
                        path.moveTo(x(one[0]), y(one[1]));
                    } else {
                        path.lineTo(x(one[2 * i]), y(one[2 * i + 1]));
                    }
                }
                path.close();
                final int color = ((one.length > 9) && (one[9] == 0)) ? YELLOW : GREEN;
                line.setColor(color);
                number.setColor(color);
                canvas.drawPath(path, line);
                double top = one[1];
                for (int i = 1; i < 4; i++) {
                    top = Math.min(top, one[2 * i + 1]);
                }
                final String name = String.valueOf((int) one[8]);
                canvas.drawText(name, x((one[0] + one[2] + one[4] + one[6]) / 4) - number.measureText(name) / 2,
                                y(top) - 6 * dp, number);
            }
        }
        number.setColor(GREEN);
        for (int i = 0; (still != null) && (i < points.size()); i++) {
            cross(canvas, x(points.get(i)[0]), y(points.get(i)[1]), 14 * dp, String.valueOf(i + 1));
        }
        if ((still != null) && (moving >= 0)) {
            magnify(canvas, points.get(moving));
        }
        if (count > 0) {
            final float r = shown.height() * 0.24f, x = shown.centerX(), y = shown.centerY();
            canvas.drawCircle(x, y, r, back);
            large.setTextSize(r * 1.35f);
            canvas.drawText(String.valueOf(count), x, y - (large.ascent() + large.descent()) / 2, large);
        }
        if (!message.isEmpty()) {
            final int most = (int) Math.min(shown.width() - 48 * dp, 640 * dp);
            if ((layout == null) || (layoutWidth != most)) {
                layoutWidth = most;
                layout = StaticLayout.Builder.obtain(message, 0, message.length(), text, Math.max(most, 1))
                             .setAlignment(Layout.Alignment.ALIGN_NORMAL)
                             .setLineSpacing(3 * dp, 1)
                             .build();
            }
            float width = 0;
            for (int i = 0; i < layout.getLineCount(); i++) {
                width = Math.max(width, layout.getLineWidth(i));
            }
            canvas.save();
            canvas.translate(shown.left + 24 * dp, shown.top + 24 * dp);
            canvas.drawRoundRect(-12 * dp, -10 * dp, width + 12 * dp, layout.getHeight() + 10 * dp, 10 * dp, 10 * dp, back);
            layout.draw(canvas);
            canvas.restore();
        }
    }

    private void cross(Canvas canvas, float x, float y, float size, String name) {
        for (int pass = 0; pass < 2; pass++) { // (dark around it, so that it's seen on everything)
            line.setColor((pass == 0) ? 0xA0000000 : GREEN);
            line.setStrokeWidth(((pass == 0) ? 5 : 2) * dp);
            canvas.drawLine(x - size, y, x - size / 5, y, line);
            canvas.drawLine(x + size / 5, y, x + size, y, line);
            canvas.drawLine(x, y - size, x, y - size / 5, line);
            canvas.drawLine(x, y + size / 5, x, y + size, line);
        }
        line.setStrokeWidth(2.5f * dp);
        if (name != null) {
            canvas.drawText(name, x + size * 0.6f, y - size * 0.6f, number);
        }
    }

    /** What's under the finger, four times as large, on the other side of the screen */
    private void magnify(Canvas canvas, float[] point) {
        final float r = 110 * dp;
        final float cx = (x(point[0]) > getWidth() / 2f) ? shown.left + r + 24 * dp : shown.right - r - 24 * dp;
        final float cy = shown.bottom - r - 24 * dp;
        final float scale = 4 * shown.width() / pictureWidth;
        final Matrix way = new Matrix();
        way.setScale(scale, scale);
        way.postTranslate(cx - point[0] * scale, cy - point[1] * scale);
        glass.getShader().setLocalMatrix(way);
        canvas.drawCircle(cx, cy, r, glass);
        line.setColor(Color.WHITE);
        canvas.drawCircle(cx, cy, r, line);
        cross(canvas, cx, cy, 40 * dp, null);
    }

    @SuppressLint("ClickableViewAccessibility") // (there's nothing to click here, only points in a picture)
    @Override
    public boolean onTouchEvent(MotionEvent event) {
        if (still == null) {
            return super.onTouchEvent(event);
        }
        final float px = (event.getX() - shown.left) * pictureWidth / shown.width();
        final float py = (event.getY() - shown.top) * pictureHeight / shown.height();
        switch (event.getActionMasked()) {
            case MotionEvent.ACTION_DOWN: {
                // One that's there already is moved, else it's the next one
                double nearest = 40 * dp * pictureWidth / shown.width();
                moving = -1;
                for (int i = 0; i < points.size(); i++) {
                    final double far = Math.hypot(points.get(i)[0] - px, points.get(i)[1] - py);
                    if (far < nearest) {
                        nearest = far;
                        moving = i;
                    }
                }
                if ((moving < 0) && (points.size() < 4)) {
                    points.add(new float[] { px, py });
                    moving = points.size() - 1;
                }
                if (moving >= 0) {
                    offsetX = points.get(moving)[0] - px;
                    offsetY = points.get(moving)[1] - py;
                }
                break;
            }
            case MotionEvent.ACTION_MOVE:
                if (moving >= 0) {
                    points.get(moving)[0] = clamp(px + offsetX, pictureWidth);
                    points.get(moving)[1] = clamp(py + offsetY, pictureHeight);
                }
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_CANCEL:
                moving = -1;
                if (onPoints != null) {
                    onPoints.run();
                }
                break;
            default:
                break;
        }
        invalidate();
        return true;
    }

    private static float clamp(float value, float most) {
        return Math.max(0, Math.min(value, most));
    }
}
