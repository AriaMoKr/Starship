package io.github.ariamokr.starship.view;

import android.annotation.SuppressLint;
import android.content.Context;
import android.graphics.ImageFormat;
import android.graphics.Rect;
import android.hardware.camera2.CameraAccessException;
import android.hardware.camera2.CameraCaptureSession;
import android.hardware.camera2.CameraCharacteristics;
import android.hardware.camera2.CameraDevice;
import android.hardware.camera2.CameraManager;
import android.hardware.camera2.CaptureRequest;
import android.hardware.camera2.CaptureResult;
import android.hardware.camera2.TotalCaptureResult;
import android.hardware.camera2.params.StreamConfigurationMap;
import android.media.Image;
import android.media.ImageReader;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.SystemClock;
import android.util.Log;
import android.util.Range;
import android.util.Size;
import android.util.SizeF;
import android.view.Surface;

import java.nio.ByteBuffer;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

/** This tablet's camera: its pictures as they come from the sensor, 4:3, 30 a second. (ArFeed: 16:9, with an AR service beside
 * it) */
class CameraFeed extends Feed {
    private final CameraManager manager;
    final String id;
    private final boolean isFront, realTime;
    private final int upright; // how far its pictures have to be turned when the device is held in its natural position
    final Listener listener;
    private final Range<Integer> rate;
    private final HandlerThread thread = new HandlerThread("camera");
    final Handler handler;
    ImageReader reader;
    volatile int pictures; // so many have come
    private CameraDevice device;
    private CameraCaptureSession session;
    private CaptureRequest.Builder request;
    volatile boolean closed;

    // How long each picture is exposed. The automatic takes long and then smears everything that moves, the markers too. So
    // this does it by itself where the camera allows it: only as long as a lamp needs for one of its pulses, but with more
    // sensitivity. All of it on the camera's thread
    private static final long PULSE_60 = 8333333L, PULSE_50 = 10000000L, LONGEST = 33000000L;
    private Range<Integer> sensitivities; // null: the camera doesn't allow it
    private Range<Long> exposures;
    private long pulse = PULSE_60;
    private boolean own;     // instead of the automatic
    boolean gaveUp;          // that didn't work with this camera, or isn't allowed
    private int steady, counted, bad;
    private double bright = -1, wanted; // the pictures' brightness, on average, and what the automatic made of it
    private double amount;              // exposure time (ns) times sensitivity

    /** The cameras that this device has, the main one first */
    static List<String> all(Context context) throws CameraAccessException {
        final CameraManager manager = context.getSystemService(CameraManager.class);
        final List<String> back = new ArrayList<>(), others = new ArrayList<>();
        for (String one : manager.getCameraIdList()) {
            final CameraCharacteristics c = manager.getCameraCharacteristics(one);
            final StreamConfigurationMap map = c.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP);
            if ((map != null) && map.isOutputSupportedFor(ImageFormat.YUV_420_888)) { // (some only measure distances)
                final Integer facing = c.get(CameraCharacteristics.LENS_FACING);
                ((facing != null) && (facing == CameraCharacteristics.LENS_FACING_BACK) ? back : others).add(one);
            }
        }
        back.addAll(others);
        return back;
    }

    /** number: which one of all(). displayTurn: how far the screen is turned from its natural position (0, 90, 180, 270). wide:
     * the pictures are to be 16:9 */
    CameraFeed(Context context, int number, int displayTurn, boolean wide, Listener listener) throws CameraAccessException {
        this.listener = listener;
        manager = context.getSystemService(CameraManager.class);
        final List<String> all = all(context);
        if (all.isEmpty()) {
            throw new CameraAccessException(CameraAccessException.CAMERA_DISCONNECTED, "This device has no camera");
        }
        id = all.get(number % all.size());
        final CameraCharacteristics c = manager.getCameraCharacteristics(id);
        final Integer facing = c.get(CameraCharacteristics.LENS_FACING);
        isFront = (facing != null) && (facing == CameraCharacteristics.LENS_FACING_FRONT);
        final Integer sensor = c.get(CameraCharacteristics.SENSOR_ORIENTATION);
        upright = (sensor == null) ? 90 : sensor;
        turned(displayTurn);
        axes = Motion.axes(isFront, upright);
        final Integer source = c.get(CameraCharacteristics.SENSOR_INFO_TIMESTAMP_SOURCE);
        realTime = (source != null) && (source == CameraCharacteristics.SENSOR_INFO_TIMESTAMP_SOURCE_REALTIME);

        final StreamConfigurationMap map = c.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP);
        final Size size = size(map, wide);
        width = size.getWidth();
        height = size.getHeight();
        focal = focal(c);
        rate = rate(c.get(CameraCharacteristics.CONTROL_AE_AVAILABLE_TARGET_FPS_RANGES));
        final int[] can = c.get(CameraCharacteristics.REQUEST_AVAILABLE_CAPABILITIES);
        for (int one : (can == null) ? new int[0] : can) {
            if (one == CameraCharacteristics.REQUEST_AVAILABLE_CAPABILITIES_MANUAL_SENSOR) {
                sensitivities = c.get(CameraCharacteristics.SENSOR_INFO_SENSITIVITY_RANGE);
                exposures = c.get(CameraCharacteristics.SENSOR_INFO_EXPOSURE_TIME_RANGE);
            }
        }
        thread.start();
        handler = new Handler(thread.getLooper());
    }

    @Override
    final void turned(int displayTurn) {
        turn = isFront ? (upright + displayTurn) % 360 : (upright - displayTurn + 360) % 360;
    }

    /** The largest one of this shape up to 1920 x 1440, or 1920 x 1080 */
    private static Size size(StreamConfigurationMap map, boolean wide) {
        Size best = null;
        if (map != null) {
            for (Size one : map.getOutputSizes(ImageFormat.YUV_420_888)) {
                final boolean fits = (one.getWidth() * (wide ? 9 : 3) == one.getHeight() * (wide ? 16 : 4)) &&
                                     (one.getWidth() <= 1920) &&
                                     (map.getOutputMinFrameDuration(ImageFormat.YUV_420_888, one) <= 34000000L);
                if (fits && ((best == null) || (one.getWidth() > best.getWidth()))) {
                    best = one;
                }
            }
        }
        return (best != null) ? best : wide ? size(map, false) : new Size(640, 480);
    }

    private double focal(CameraCharacteristics c) {
        final float[] lengths = c.get(CameraCharacteristics.LENS_INFO_AVAILABLE_FOCAL_LENGTHS);
        final SizeF chip = c.get(CameraCharacteristics.SENSOR_INFO_PHYSICAL_SIZE);
        final Size all = c.get(CameraCharacteristics.SENSOR_INFO_PIXEL_ARRAY_SIZE);
        final Rect used = c.get(CameraCharacteristics.SENSOR_INFO_ACTIVE_ARRAY_SIZE);
        if ((lengths == null) || (lengths.length == 0) || (chip == null) || (all == null) || (used == null) ||
            (lengths[0] <= 0) || (chip.getWidth() <= 0)) {
            return width * 0.75; // (a usual phone's)
        }
        // In pixels of the sensor, and then of a picture that shows as much of it as fits
        final double inPixels = lengths[0] / chip.getWidth() * all.getWidth();
        final double scale = Math.max((double) width / used.width(), (double) height / used.height());
        return inPixels * scale;
    }

    private static Range<Integer> rate(Range<Integer>[] all) {
        Range<Integer> best = null;
        if (all != null) {
            for (Range<Integer> one : all) {
                if ((one.getUpper() == 30) && ((best == null) || (one.getLower() > best.getLower()))) {
                    best = one;
                }
            }
        }
        return best;
    }

    /** When a picture was taken by the clock that everything else uses (System.nanoTime) */
    final long time(long taken) {
        return taken - (realTime ? SystemClock.elapsedRealtimeNanos() - System.nanoTime() : 0);
    }

    @Override
    void open() {
        makeReader();
        openCamera();
    }

    void makeReader() {
        reader = ImageReader.newInstance(width, height, ImageFormat.YUV_420_888, 5);
        reader.setOnImageAvailableListener(r -> {
            final Image image = r.acquireLatestImage();
            if (image != null) {
                pictures++;
                measure(image);
                listener.onPicture(image, time(image.getTimestamp()));
            }
        }, handler);
    }

    // What an AR service beside this needs to have its hand in (ArFeed)

    CameraDevice.StateCallback shared(CameraDevice.StateCallback own) {
        return own;
    }

    CameraCaptureSession.StateCallback shared(CameraCaptureSession.StateCallback own) {
        return own;
    }

    /** Where the camera's pictures go to */
    List<Surface> surfaces() {
        return Collections.singletonList(reader.getSurface());
    }

    /** The camera's first pictures are on their way */
    void onStarted() {
    }

    void onGone() {
    }

    @SuppressLint("MissingPermission") // (MainActivity has asked for it before)
    final void openCamera() {
        try {
            manager.openCamera(id, shared(new CameraDevice.StateCallback() {
                @Override
                public void onOpened(CameraDevice opened) {
                    synchronized (CameraFeed.this) {
                        if (closed) {
                            opened.close();
                            return;
                        }
                        device = opened;
                    }
                    begin(opened);
                }

                @Override
                public void onClosed(CameraDevice gone) {
                    onGone();
                }

                @Override
                public void onDisconnected(CameraDevice gone) {
                    gone.close();
                    if (!closed) {
                        listener.onProblem("Another app has taken the camera");
                    }
                    listener.onLost(CameraFeed.this);
                }

                @Override
                public void onError(CameraDevice bad, int error) {
                    bad.close();
                    problem("The camera doesn't work (" + error + ")");
                    listener.onLost(CameraFeed.this);
                }
            }), handler);
        } catch (CameraAccessException e) {
            problem("The camera can't be used: " + e.getMessage());
        }
    }

    /** (one that's being closed, because another one is wanted, has none) */
    void problem(String text) {
        if (!closed) {
            listener.onProblem(text);
        }
    }

    private void begin(CameraDevice opened) {
        try {
            final List<Surface> surfaces = surfaces();
            opened.createCaptureSession(surfaces, shared(new CameraCaptureSession.StateCallback() {
                @Override
                public void onConfigured(CameraCaptureSession configured) {
                    try {
                        session = configured;
                        request = opened.createCaptureRequest(CameraDevice.TEMPLATE_RECORD);
                        for (Surface surface : surfaces) {
                            request.addTarget(surface);
                        }
                        if (rate != null) {
                            request.set(CaptureRequest.CONTROL_AE_TARGET_FPS_RANGE, rate);
                        }
                        // (these would move the picture, and the miniature would no longer fit)
                        request.set(CaptureRequest.CONTROL_VIDEO_STABILIZATION_MODE,
                                    CaptureRequest.CONTROL_VIDEO_STABILIZATION_MODE_OFF);
                        request.set(CaptureRequest.LENS_OPTICAL_STABILIZATION_MODE,
                                    CaptureRequest.LENS_OPTICAL_STABILIZATION_MODE_OFF);
                        session.setRepeatingRequest(request.build(), watcher, handler);
                    } catch (CameraAccessException | IllegalStateException | IllegalArgumentException e) {
                        problem("The camera can't be used: " + e.getMessage());
                    }
                }

                @Override
                public void onActive(CameraCaptureSession active) {
                    onStarted();
                }

                @Override
                public void onConfigureFailed(CameraCaptureSession failed) {
                    problem("The camera doesn't give pictures of this size");
                }
            }), handler);
        } catch (CameraAccessException | IllegalStateException e) {
            problem("The camera can't be used: " + e.getMessage());
        }
    }

    final CameraCaptureSession.CaptureCallback watcher = new CameraCaptureSession.CaptureCallback() {
        @Override
        public void onCaptureCompleted(CameraCaptureSession from, CaptureRequest of, TotalCaptureResult result) {
            if (own || gaveUp || (sensitivities == null) || (exposures == null)) {
                return;
            }
            final Long time = result.get(CaptureResult.SENSOR_EXPOSURE_TIME);
            final Integer sensitivity = result.get(CaptureResult.SENSOR_SENSITIVITY), state = result.get(CaptureResult.CONTROL_AE_STATE);
            final Integer flicker = result.get(CaptureResult.STATISTICS_SCENE_FLICKER);
            if ((time == null) || (sensitivity == null) || (bright < 0)) {
                return;
            }
            if (flicker != null) {
                pulse = (flicker == CaptureResult.STATISTICS_SCENE_FLICKER_50HZ) ? PULSE_50 : PULSE_60;
            }
            steady = ((state == null) || (state == CaptureResult.CONTROL_AE_STATE_CONVERGED) ||
                      (state == CaptureResult.CONTROL_AE_STATE_FLASH_REQUIRED))
                         ? steady + 1
                         : 0;
            if ((steady > 15) && (time > pulse * 1.3)) {
                own = true;
                wanted = bright;
                amount = (double) time * sensitivity;
                counted = bad = 0;
                expose();
                Log.i("StarshipView", "exposure: the automatic took " + time / 1000 + " us at ISO " + sensitivity + ", now " +
                                          request.get(CaptureRequest.SENSOR_EXPOSURE_TIME) / 1000 + " us at ISO " +
                                          request.get(CaptureRequest.SENSOR_SENSITIVITY));
            }
        }
    };

    private void expose() {
        // One pulse of the lamps, or as many as are needed if the camera isn't sensitive enough
        double time = pulse;
        while ((amount / time > sensitivities.getUpper()) && (time + pulse <= LONGEST)) {
            time += pulse;
        }
        if (amount / time < sensitivities.getLower()) {
            time = amount / sensitivities.getLower(); // (daylight)
        }
        final long exposure = Math.max(exposures.getLower(), Math.min((long) time, exposures.getUpper()));
        final int sensitivity = (int) Math.max(sensitivities.getLower(), Math.min(amount / exposure, sensitivities.getUpper()));
        request.set(CaptureRequest.CONTROL_AE_MODE, CaptureRequest.CONTROL_AE_MODE_OFF);
        request.set(CaptureRequest.SENSOR_EXPOSURE_TIME, exposure);
        request.set(CaptureRequest.SENSOR_SENSITIVITY, sensitivity);
        request.set(CaptureRequest.SENSOR_FRAME_DURATION, 33333333L);
        again();
    }

    private void automatic() {
        own = false;
        steady = 0;
        request.set(CaptureRequest.CONTROL_AE_MODE, CaptureRequest.CONTROL_AE_MODE_ON);
        again();
    }

    private void again() {
        try {
            session.setRepeatingRequest(request.build(), watcher, handler);
        } catch (CameraAccessException | IllegalStateException | IllegalArgumentException ignored) {
            // (it's just being closed)
        }
    }

    /** How bright the pictures are; and in place of the automatic, that they stay so */
    private void measure(Image image) {
        final Image.Plane plane = image.getPlanes()[0];
        final ByteBuffer bytes = plane.getBuffer();
        final int row = plane.getRowStride();
        long sum = 0;
        int n = 0;
        for (int y = height / 64; y < height; y += height / 32) {
            for (int x = width / 64; x < width; x += width / 32) {
                sum += bytes.get(y * row + x) & 255;
                n++;
            }
        }
        final double now = (double) sum / n;
        bright = (bright < 0) ? now : bright + 0.2 * (now - bright);
        if (!own || (++counted % 8 != 0) || (counted < 16)) {
            return;
        }
        final double change = (wanted + 4) / (bright + 4);
        // (something must be wrong if it can't be made right in a few seconds)
        bad = (Math.abs(change - 1) > 0.35) ? bad + 1 : 0;
        if (bad > 15) {
            Log.w("StarshipView", "exposure: brightness " + Math.round(bright) + " instead of " + Math.round(wanted) +
                                      ", back to the automatic");
            gaveUp = true;
            automatic();
        } else if (Math.abs(change - 1) > 0.08) {
            amount *= Math.max(0.7, Math.min(1.4, Math.pow(change, 0.8)));
            expose();
        }
    }

    /** True: it was open */
    final synchronized boolean closeCamera() {
        closed = true;
        if (device == null) {
            return false;
        }
        device.close();
        device = null;
        return true;
    }

    @Override
    void close() {
        closeCamera();
        closeReader();
    }

    final void closeReader() {
        if (reader != null) {
            reader.setOnImageAvailableListener(null, null);
            handler.post(() -> {
                reader.close();
                thread.quitSafely();
            });
        } else {
            thread.quitSafely();
        }
    }
}
