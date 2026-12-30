package io.github.ariamokr.starship;

import android.Manifest;
import android.annotation.SuppressLint;
import android.app.Activity;
import android.content.pm.PackageManager;
import android.graphics.ImageFormat;
import android.hardware.camera2.CameraAccessException;
import android.hardware.camera2.CameraCaptureSession;
import android.hardware.camera2.CameraCharacteristics;
import android.hardware.camera2.CameraDevice;
import android.hardware.camera2.CameraManager;
import android.hardware.camera2.CaptureRequest;
import android.hardware.camera2.params.StreamConfigurationMap;
import android.media.Image;
import android.media.ImageReader;
import android.os.Build;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.Looper;
import android.os.SystemClock;
import android.util.Log;
import android.util.Range;
import android.util.Size;

import java.nio.ByteBuffer;
import java.util.Arrays;
import java.util.Collections;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.concurrent.atomic.AtomicBoolean;

import io.github.ariamokr.starship.markers.Algebra;
import io.github.ariamokr.starship.markers.Camera;
import io.github.ariamokr.starship.markers.Markers;
import io.github.ariamokr.starship.markers.Table;

// The headset's own cameras, for the live view on a tablet, and for several players around one table (src/port/vr/VREyes.h): they
// find the printed markers on the player's table. A headset like the Quest 3 gives apps the pictures that it shows of the room, if
// the player allows it. They are looked at only while that's needed and the headset is worn. Nothing of them is kept or sent: only
// where the markers are in them.
final class Eyes {
    static final int REQUEST = 4711;
    private static final String TAG = "StarshipEyes";

    private static final String HEADSET_CAMERA = "horizonos.permission.HEADSET_CAMERA";
    // What the game wants, and how it is. (The same numbers as in VREyes.h)
    private static final int NOTHING = 0, PERMISSION = 1, SELDOM = 2, OFTEN = 3;
    private static final int QUIET = 8; // (beside those: only if the player has allowed it already)
    private static final int OFF = 0, ASKING = 1, ON = 2, DENIED = 3, NONE = 4;
    private static final long MILLISECOND = 1000000L;
    private static final long SOON = 3000, LATE = 60000;
    private static final int GOOD = 5; // views of a marker from different places: then it's known well
    private static final String MEMORY = "eyes", PRINT = "print"; // how large the player's markers have been printed

    private final Activity activity;
    private final Handler main = new Handler(Looper.getMainLooper());
    // All of these only on the main thread
    private int wish = NOTHING;
    private boolean quiet;
    private int told = -1;
    private boolean asked;   // since the player has switched the live view on
    private boolean waiting; // for the answer
    private boolean paused;
    private Looking looking;
    private int widest = Integer.MAX_VALUE; // pixels: larger pictures the camera has refused
    private final Runnable again = this::update;
    private long untilAgain = SOON; // milliseconds
    // Where the markers lie in the room (another number: another room). Only on the search's thread
    private Table table;
    private int tableRoom;

    Eyes(Activity activity) {
        this.activity = activity;
    }

    void want(int newWish) {
        wish = newWish & ~QUIET;
        quiet = (newWish & QUIET) != 0;
        update();
    }

    // The game knows by now where the camera was at a picture with markers in it: its place in the room and its turn, as Camera
    // has them, and how fast that changed (radians a second)
    void placed(long picture, int room, float[] from) {
        main.post(() -> {
            if (looking != null) {
                looking.placed(picture, room, from);
            }
        });
    }

    void paused(boolean now) {
        paused = now;
        update();
    }

    // The player has answered. (What they said, the headset knows)
    void answered() {
        waiting = false;
        update();
    }

    private void update() {
        if (wish == NOTHING) {
            asked = false;
            untilAgain = SOON;
            close();
            tell(OFF);
        } else if (!available()) {
            close();
            tell(NONE);
        } else if (!allowed()) {
            close();
            if (quiet) {
                tell(OFF);
            } else if (!asked && !paused) {
                asked = waiting = true;
                tell(ASKING);
                activity.requestPermissions(new String[] { Manifest.permission.CAMERA, HEADSET_CAMERA }, REQUEST);
            } else {
                tell(waiting ? ASKING : DENIED);
            }
        } else if (wish == PERMISSION || paused) {
            close();
            tell(OFF);
        } else {
            if (looking == null) {
                looking = open();
            }
            if (looking == null) {
                tell(OFF);
            } else {
                looking.pause = ((wish == OFTEN) ? 180 : 2000) * MILLISECOND;
                tell(ON);
            }
        }
    }

    private void tell(int state) {
        if (state != told) {
            told = state;
            nativeState(state);
        }
    }

    private boolean allowed() {
        return activity.checkSelfPermission(Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED &&
               activity.checkSelfPermission(HEADSET_CAMERA) == PackageManager.PERMISSION_GRANTED;
    }

    // Whether this headset gives apps its cameras at all. Before the player has allowed it, it may not even name them
    private boolean available() {
        if (camera() != null) {
            return true;
        }
        if (allowed()) {
            return false;
        }
        try {
            activity.getPackageManager().getPermissionInfo(HEADSET_CAMERA, 0);
        } catch (PackageManager.NameNotFoundException e) {
            return false;
        }
        return !Build.MODEL.contains("Quest 2") && !Build.MODEL.contains("Quest Pro");
    }

    // The left one of the two that show the player their room. null: none
    private String camera() {
        final CameraManager manager = activity.getSystemService(CameraManager.class);
        try {
            for (String id : manager.getCameraIdList()) {
                final CameraCharacteristics c = manager.getCameraCharacteristics(id);
                if (number(c, "com.meta.extra_metadata.camera_source") == 0 &&
                    number(c, "com.meta.extra_metadata.position") == 0) {
                    return id;
                }
            }
        } catch (CameraAccessException | RuntimeException e) {
            nativeNote("the cameras can't be listed: " + e);
        }
        return null;
    }

    // -1: this camera doesn't have it
    private static int number(CameraCharacteristics c, String name) {
        try {
            final Integer value = c.get(new CameraCharacteristics.Key<>(name, Integer.class));
            return (value == null) ? -1 : value;
        } catch (IllegalArgumentException | UnsupportedOperationException e) {
            // (it's a single byte: not every version of Android reads it as a larger number)
        }
        try {
            final Byte value = c.get(new CameraCharacteristics.Key<>(name, Byte.class));
            return (value == null) ? -1 : value;
        } catch (IllegalArgumentException | UnsupportedOperationException e) {
            return -1;
        }
    }

    private Looking open() {
        final String id = camera();
        if (id == null) {
            return null;
        }
        final Looking one = new Looking();
        try {
            one.start(id);
            return one;
        } catch (CameraAccessException | RuntimeException e) { // (another program may have it, or it's switched off)
            nativeNote("the camera can't be used: " + e);
            one.close();
            tryAgain();
            return null;
        }
    }

    private void close() {
        if (looking != null) {
            looking.close();
            looking = null;
        }
    }

    private void tryAgain() {
        main.removeCallbacks(again);
        main.postDelayed(again, untilAgain);
        untilAgain = Math.min(2 * untilAgain, LATE);
    }

    // The camera, while it's open
    private final class Looking {
        volatile long pause = 2000 * MILLISECOND; // from one look to the next

        // (the search has time: the game's own threads come first)
        private final HandlerThread camera = new HandlerThread("eyes"), search = new HandlerThread("markers", 5);
        private Handler cameraHandler, searchHandler;
        private ImageReader reader;
        private final Markers markers = new Markers();
        private final AtomicBoolean busy = new AtomicBoolean();
        // How it sees: focal length and middle in pixels, the picture's size, and where the camera is on the head: its place,
        // and the turn from the head's axes to its own. (As Android has them)
        private float[] lens;
        private CameraDevice device; // (guarded by this)
        private boolean closed;
        private volatile boolean works;   // there was a picture
        private volatile boolean strange; // something that's only said once
        private byte[] gray = new byte[0];
        private long next;
        private boolean small;
        private final Map<Long, List<Markers.Found>> looks = new LinkedHashMap<>(); // the last ones, by their pictures' times
        private double toldPrint;

        @SuppressLint("MissingPermission") // (update() has looked)
        void start(String id) throws CameraAccessException {
            final CameraManager manager = activity.getSystemService(CameraManager.class);
            final CameraCharacteristics c = manager.getCameraCharacteristics(id);
            final Size all = c.get(CameraCharacteristics.SENSOR_INFO_PIXEL_ARRAY_SIZE);
            final Size size = size(c.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP), all);
            final float[] inside = c.get(CameraCharacteristics.LENS_INTRINSIC_CALIBRATION);
            final float[] place = c.get(CameraCharacteristics.LENS_POSE_TRANSLATION);
            final float[] turn = c.get(CameraCharacteristics.LENS_POSE_ROTATION);
            if (all == null || size == null || inside == null || inside.length < 4 || place == null || turn == null) {
                throw new IllegalStateException("it doesn't say how it sees");
            }
            final float scale = (float) size.getWidth() / all.getWidth();
            lens = new float[] { inside[0] * scale, inside[2] * scale, inside[3] * scale, size.getWidth(), size.getHeight(),
                                 place[0], place[1], place[2], turn[0], turn[1], turn[2], turn[3] };

            camera.start();
            search.start();
            cameraHandler = new Handler(camera.getLooper());
            searchHandler = new Handler(search.getLooper());
            reader = ImageReader.newInstance(size.getWidth(), size.getHeight(), ImageFormat.YUV_420_888, 3);
            reader.setOnImageAvailableListener(this::look, cameraHandler);
            final Range<Integer> rate = rate(c.get(CameraCharacteristics.CONTROL_AE_AVAILABLE_TARGET_FPS_RANGES));
            nativeNote("camera " + id + ", " + rate + " pictures a second, " + Arrays.toString(lens) + ", seen from " +
                       c.get(CameraCharacteristics.LENS_POSE_REFERENCE));
            main.postDelayed(() -> {
                if (!works) {
                    failed("no pictures");
                }
            }, 5000);
            manager.openCamera(id, new CameraDevice.StateCallback() {
                @Override
                public void onOpened(CameraDevice opened) {
                    synchronized (Looking.this) {
                        if (closed) {
                            opened.close();
                            return;
                        }
                        device = opened;
                    }
                    begin(opened, rate);
                }

                @Override
                public void onDisconnected(CameraDevice gone) {
                    failed("somebody else has it");
                }

                @Override
                public void onError(CameraDevice bad, int error) {
                    failed("error " + error);
                }
            }, cameraHandler);
        }

        // As large as it is, else the largest one that shows all of it
        private Size size(StreamConfigurationMap map, Size all) {
            Size best = null;
            final Size[] offered = (map == null) ? null : map.getOutputSizes(ImageFormat.YUV_420_888);
            for (Size one : (offered == null || all == null) ? new Size[0] : offered) {
                final boolean same = one.getWidth() * all.getHeight() == one.getHeight() * all.getWidth();
                if (same && one.getWidth() <= Math.min(all.getWidth(), widest) &&
                    (best == null || one.getWidth() > best.getWidth())) {
                    best = one;
                }
            }
            return best;
        }

        // About 30 a second, although only a few are looked at: with fewer each one may be exposed for longer, and the markers
        // get blurred when the head moves
        private Range<Integer> rate(Range<Integer>[] all) {
            Range<Integer> best = null;
            int bestOff = 0;
            for (Range<Integer> one : (all == null) ? Collections.<Range<Integer>>emptyList() : Arrays.asList(all)) {
                final int off = 100 * Math.abs(one.getUpper() - 30) - one.getLower();
                if (best == null || off < bestOff) {
                    best = one;
                    bestOff = off;
                }
            }
            return best;
        }

        private void begin(CameraDevice opened, Range<Integer> rate) {
            try {
                opened.createCaptureSession(Collections.singletonList(reader.getSurface()),
                                            new CameraCaptureSession.StateCallback() {
                    @Override
                    public void onConfigured(CameraCaptureSession session) {
                        try {
                            final CaptureRequest.Builder request = opened.createCaptureRequest(CameraDevice.TEMPLATE_PREVIEW);
                            request.addTarget(reader.getSurface());
                            if (rate != null) {
                                request.set(CaptureRequest.CONTROL_AE_TARGET_FPS_RANGE, rate);
                            }
                            session.setRepeatingRequest(request.build(), null, cameraHandler);
                        } catch (CameraAccessException | IllegalStateException | IllegalArgumentException e) {
                            failed(e.toString());
                        }
                    }

                    @Override
                    public void onConfigureFailed(CameraCaptureSession session) {
                        final int width = reader.getWidth();
                        main.post(() -> widest = width - 1);
                        failed("it doesn't give pictures of that size");
                    }
                }, cameraHandler);
            } catch (CameraAccessException | IllegalStateException e) {
                failed(e.toString());
            }
        }

        private void failed(String why) {
            main.post(() -> {
                if (looking == this) {
                    nativeNote("the camera is gone: " + why);
                    untilAgain = works ? SOON : untilAgain;
                    Eyes.this.close();
                    tell(OFF);
                    tryAgain();
                }
            });
        }

        // The next picture, on the camera's thread
        private void look(ImageReader from) {
            final long taken, now = System.nanoTime();
            final int width, height, row;
            try (Image image = from.acquireLatestImage()) {
                works = true;
                if (image == null || now < next || busy.get()) {
                    return;
                }
                taken = time(image.getTimestamp());
                if (taken == 0) {
                    return;
                }
                next = now + pause;
                final Image.Plane plane = image.getPlanes()[0];
                final ByteBuffer bytes = plane.getBuffer();
                width = image.getWidth();
                height = image.getHeight();
                row = plane.getRowStride();
                if (gray.length < row * height) {
                    gray = new byte[row * height];
                }
                bytes.position(0);
                bytes.get(gray, 0, Math.min(bytes.remaining(), row * height));
            } catch (RuntimeException e) {
                return; // (it's just being closed)
            }
            busy.set(true);
            nativePicture(taken); // (at once: the headset only knows for a short time where it was)
            searchHandler.post(() -> {
                try {
                    find(taken, width, height, row);
                } catch (RuntimeException e) { // (the game goes on without)
                    once("the search has failed: " + e);
                }
                busy.set(false);
            });
        }

        private void find(long taken, int width, int height, int row) {
            final long since = System.nanoTime();
            markers.picture(gray, width, height, row);
            small = !small; // (every second time also those that are seen very small)
            final List<Markers.Found> found = markers.find(small);
            final int n = found.size();
            final int[] numbers = new int[n];
            final double[] corners = new double[8 * n], sizes = new double[n], fits = new double[n];
            for (int i = 0; i < n; i++) {
                final Markers.Found one = found.get(i);
                numbers[i] = one.number;
                System.arraycopy(one.corners, 0, corners, 8 * i, 8);
                sizes[i] = one.size;
                fits[i] = one.fits;
            }
            if (n > 0) {
                looks.put(taken, found);
                if (looks.size() > 10) {
                    looks.remove(looks.keySet().iterator().next());
                }
            }
            nativeSaw(taken, lens, numbers, corners, sizes, fits, (System.nanoTime() - since) / 1e6f);
        }

        void placed(long picture, int room, float[] from) {
            searchHandler.post(() -> {
                try {
                    final float[] all = learn(picture, room, from);
                    if (all != null) {
                        nativeMarkers(room, all);
                    }
                } catch (RuntimeException e) {
                    once("the markers' places: " + e);
                }
            });
        }

        // Where the markers lie, with what that look tells (as nativeMarkers wants it. null: nothing)
        private float[] learn(long picture, int room, float[] from) {
            final List<Markers.Found> found = looks.remove(picture);
            if (found == null) {
                return null;
            }
            if ((table == null) || (tableRoom != room)) {
                table = new Table(activity.getSharedPreferences(MEMORY, Activity.MODE_PRIVATE).getFloat(PRINT, 1));
                tableRoom = room;
            }
            final double x = from[3], y = from[4], z = from[5], w = from[6], one = 1 / Math.sqrt(x * x + y * y + z * z + w * w);
            final Table.View view = new Table.View();
            view.camera = new Camera(lens[0], lens[1], lens[2]);
            view.camera.place = new double[] { from[0], from[1], from[2] };
            view.camera.turn = Algebra.matrix(new double[] { x * one, y * one, z * one, w * one });
            view.speed = from[7];
            for (Markers.Found f : found) {
                if (f.fits > Markers.SURE) {
                    view.corners[f.number] = f.corners.clone();
                    view.sizes[f.number] = f.size;
                }
            }
            final boolean news = table.add(view);
            final Table.Marker[] known = table.markers();
            final float[] all = new float[6 * known.length + 1];
            boolean good = false;
            for (int i = 0; i < known.length; i++) {
                final Table.Marker m = known[i];
                if ((m == null) || !m.flat) {
                    continue;
                }
                final boolean well = m.views >= GOOD;
                good |= well;
                all[6 * i] = well ? 2 : 1;
                for (int k = 0; k < 3; k++) {
                    all[6 * i + 1 + k] = (float) m.place[k];
                }
                all[6 * i + 4] = (float) Math.atan2(-m.turn[2][0], m.turn[0][0]);
                all[6 * i + 5] = (float) m.unsure;
            }
            all[6 * known.length] = table.strange() ? 1 : 0;
            if (news && good) {
                if (Math.abs(table.print() - toldPrint) > 0.002) {
                    toldPrint = table.print();
                    Log.i(TAG, String.format(Locale.US, "the markers have been printed at %.1f%% of their size", toldPrint * 100));
                }
                activity.getSharedPreferences(MEMORY, Activity.MODE_PRIVATE).edit().putFloat(PRINT, (float) table.print()).apply();
            }
            return all;
        }

        private void once(String what) {
            if (!strange) {
                strange = true;
                nativeNote(what);
            }
        }

        // When a picture was taken, by System.nanoTime(), as the headset's software counts. The camera doesn't say which of
        // Android's clocks it uses (they differ by the time that the headset has slept): it's the one by which the picture is
        // a little old. 0: neither
        private long time(long stamp) {
            final long now = System.nanoTime(), awake = SystemClock.elapsedRealtimeNanos();
            if (isRecent(now - stamp)) {
                return stamp;
            }
            if (isRecent(awake - stamp)) {
                return stamp + (now - awake);
            }
            once("the pictures have strange times: " + stamp + ", now it's " + now + " or " + awake);
            return 0;
        }

        private boolean isRecent(long age) {
            return age > -5 * MILLISECOND && age < 500 * MILLISECOND;
        }

        void close() {
            synchronized (this) {
                closed = true;
                if (device != null) {
                    device.close();
                    device = null;
                }
            }
            if (cameraHandler != null) {
                cameraHandler.post(() -> {
                    if (reader != null) {
                        reader.close();
                    }
                    camera.quitSafely();
                });
                search.quitSafely();
            }
        }
    }

    // ---- src/port/vr/VREyes.h

    private static native void nativeState(int state);

    // A line for the game's log
    private static native void nativeNote(String text);

    // One has been taken: where is the head now?
    private static native void nativePicture(long time);

    // And that was in it (perhaps nothing)
    private static native void nativeSaw(long time, float[] lens, int[] numbers, double[] corners, double[] sizes, double[] fits,
                                         float milliseconds);

    // Where the markers are in the room. For each: whether it's known (2: well), x, y, z of its middle, how far it's turned around the
    // vertical, and how far that may be off (m). At the end, whether one was somewhere else just now
    private static native void nativeMarkers(int room, float[] all);
}
