package io.github.ariamokr.starship.view;

import android.content.Context;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.SystemClock;

import io.github.ariamokr.starship.markers.Algebra;

/** What this device's own sensors feel: how it turns, which way is up, and whether it stands still */
final class Motion implements SensorEventListener {
    private static final int KEPT = 512;
    private static final double SECOND = 1e-9;
    // A picture is taken over a while, and its time is that of the beginning
    private static final long MIDDLE = 12000000L;

    private final SensorManager sensors;
    private final HandlerThread thread = new HandlerThread("motion");
    // The last turns (radians a second, around the device's axes) and their times (System.nanoTime)
    private final long[] times = new long[KEPT];
    private final float[][] turns = new float[KEPT][3];
    private int count;
    private final double[] up = new double[3];
    private boolean knowsUp;
    private double shaking = 1; // how much it's shaken: 0 when it stands
    private long lastMoved;

    Motion(Context context) {
        sensors = context.getSystemService(SensorManager.class);
        thread.start();
        final Handler handler = new Handler(thread.getLooper());
        for (int kind : new int[] { Sensor.TYPE_GYROSCOPE, Sensor.TYPE_GRAVITY, Sensor.TYPE_ACCELEROMETER }) {
            final Sensor sensor = sensors.getDefaultSensor(kind);
            if (sensor != null) {
                sensors.registerListener(this, sensor, 5000, handler);
            }
        }
        lastMoved = System.nanoTime();
    }

    void stop() {
        sensors.unregisterListener(this);
        thread.quitSafely();
    }

    @Override
    public synchronized void onSensorChanged(SensorEvent event) {
        final long now = System.nanoTime();
        long time = event.timestamp - (SystemClock.elapsedRealtimeNanos() - now);
        if (Math.abs(now - time) > 1000000000L) {
            time = now; // (a sensor with a clock of its own)
        }
        final float[] v = event.values;
        switch (event.sensor.getType()) {
            case Sensor.TYPE_GYROSCOPE: {
                final int at = count++ % KEPT;
                times[at] = time;
                System.arraycopy(v, 0, turns[at], 0, 3);
                if (v[0] * v[0] + v[1] * v[1] + v[2] * v[2] > 0.02 * 0.02) {
                    lastMoved = now;
                }
                break;
            }
            case Sensor.TYPE_GRAVITY:
                take(v, 1);
                knowsUp = true;
                break;
            default: {
                final double length = Math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
                shaking += 0.05 * (Math.abs(length - 9.81) - shaking);
                if (!knowsUp) {
                    take(v, 0.03); // (no sensor of its own for that: what doesn't change)
                }
                break;
            }
        }
    }

    private void take(float[] v, double part) {
        for (int i = 0; i < 3; i++) {
            up[i] += part * (v[i] - up[i]);
        }
    }

    @Override
    public void onAccuracyChanged(Sensor sensor, int accuracy) {
    }

    /** It has stood or lain still for a while */
    synchronized boolean still() {
        return (count > 20) && (System.nanoTime() - lastMoved > 400000000L) && (shaking < 0.15);
    }

    /**
     * How far it has turned between two pictures, around the camera's axes (radians). null: not known. axes: the camera's to
     * its right, up and back, as the device's axes
     */
    synchronized double[] turned(long from, long to, double[][] axes) {
        from += MIDDLE;
        to += MIDDLE;
        final int first = Math.max(0, count - KEPT);
        if ((count < 2) || (from < times[first % KEPT]) || (to <= from)) {
            return null;
        }
        final double[] sum = new double[3];
        long at = from;
        for (int i = first; (i < count) && (at < to); i++) {
            // Each one is good until the next one
            final long end = (i + 1 < count) ? Math.min(times[(i + 1) % KEPT], to) : to;
            if (end > at) {
                for (int k = 0; k < 3; k++) {
                    sum[k] += turns[i % KEPT][k] * (end - at) * SECOND;
                }
                at = end;
            }
        }
        return inAxes(sum, axes);
    }

    /** Which way was up when a picture was taken, around the camera's axes, one long. null: not known */
    synchronized double[] up(long time, double[][] axes) {
        final double length = Math.sqrt(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);
        if (length < 5) {
            return null;
        }
        final double[] now = inAxes(new double[] { up[0] / length, up[1] / length, up[2] / length }, axes);
        // (the picture is a little old, and it has turned since then)
        final double[] since = (count < 2) ? null : turned(time, times[(count - 1) % KEPT] - MIDDLE, axes);
        return (since == null) ? now : Algebra.times(Algebra.turned(since[0], since[1], since[2]), now);
    }

    private static double[] inAxes(double[] v, double[][] axes) {
        final double[] result = new double[3];
        for (int i = 0; i < 3; i++) {
            result[i] = v[0] * axes[i][0] + v[1] * axes[i][1] + v[2] * axes[i][2];
        }
        return result;
    }

    /**
     * How a camera is built into a device: its axes (to its right, up, back) as the device's (to the right, up and out of the
     * screen, as it's held upright). orientation: how far its picture has to be turned to the right to be upright then
     */
    static double[][] axes(boolean front, int orientation) {
        final double c = Math.round(Math.cos(Math.toRadians(orientation))), s = Math.round(Math.sin(Math.toRadians(orientation)));
        // (one at the front looks the other way, so that its right is the device's left)
        final double side = front ? -1 : 1;
        return new double[][] { { side * c, -s, 0 }, { side * s, c, 0 }, { 0, 0, side } };
    }
}
