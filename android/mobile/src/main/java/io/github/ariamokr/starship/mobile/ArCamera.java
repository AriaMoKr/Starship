package io.github.ariamokr.starship.mobile;

import android.Manifest;
import android.app.Activity;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.media.Image;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.util.Log;

import com.google.ar.core.Anchor;
import com.google.ar.core.ArCoreApk;
import com.google.ar.core.Camera;
import com.google.ar.core.CameraConfig;
import com.google.ar.core.CameraConfigFilter;
import com.google.ar.core.CameraIntrinsics;
import com.google.ar.core.Config;
import com.google.ar.core.Coordinates2d;
import com.google.ar.core.Frame;
import com.google.ar.core.Plane;
import com.google.ar.core.PointCloud;
import com.google.ar.core.Pose;
import com.google.ar.core.Session;
import com.google.ar.core.TrackingFailureReason;
import com.google.ar.core.TrackingState;
import com.google.ar.core.exceptions.CameraNotAvailableException;
import com.google.ar.core.exceptions.NotYetAvailableException;
import com.google.ar.core.exceptions.UnavailableException;
import com.google.ar.core.exceptions.UnavailableUserDeclinedInstallationException;

import io.github.ariamokr.starship.markers.Algebra;
import io.github.ariamokr.starship.markers.Tracker;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.FloatBuffer;
import java.nio.ShortBuffer;
import java.util.Locale;
import java.util.concurrent.locks.ReentrantLock;

/**
 * This device's camera with Google's AR service (Google Play Services for AR, ARCore), for the game on the player's own table
 * (src/port/handheld/ArTable.cpp). The service follows how the device moves through the room, and finds the table. All of this only
 * begins when the player wants to play like that, and only then they're asked for the camera. Its picture stays on this device.
 * The app's thread starts and stops it, and the game's own thread looks through it: whoever is at it has the lock.
 */
final class ArCamera {
    private static final String TAG = "StarshipAR";
    private static final int ASK_CAMERA = 47;

    // What it's doing, for the game (ArCamera::Is)
    private static final int OFF = 0, STARTING = 1, RUNNING = 2, FAILED = 3;
    // What the game asks for with each picture, and what it's told (the same numbers as in ArCamera.cpp)
    private static final int FIND = 1, TAKE = 2, MEASURE = 4, LEVEL = 8, MARKS = 16;
    private static final int PICTURE = 1, TRACKED = 2, SURFACE = 4, PLACED = 8, GONE = 16, DARK = 32, FAST = 64, BARE = 128, TAKEN = 256,
                             NEW = 512, ROUGH = 1024, EXACT = 2048, MARKED = 4096;
    // Where the numbers are that both exchange: those from FROM to HIGH come from the game
    private static final int EYE = 0, EDGES = 7, CORNERS = 11, PLACE = 17, SPOT = 24, HEIGHT = 27, NOW = 28, FROM = 29, TO = 32, LOWEST = 35,
                             HIGHEST = 36, AROUND = 37, LOW = 39, HIGH = 40, MARK = 41, AGO = 61;

    /** It tells the game, in the app's thread */
    interface Listener {
        void tell(int state, String words);
    }

    private final Activity activity;
    private final Listener listener;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final ReentrantLock lock = new ReentrantLock();

    // In the app's thread
    private boolean wanted, shown, askedInstall, askedCamera;
    // It's Google's code in this app's own process. If that brings the app down each time, the app has to be usable all the same. So it
    // remembers while the service runs: twice in a row, and AR is only tried again when the player switches it on once more
    private static final String RUNS = "runs", FALLS = "falls";
    private static final String PRINT = "print"; // how large the player's markers have been printed (Sheets)
    private static final int MOST_FALLS = 2;
    private final SharedPreferences memory;

    // With the lock
    private Session session;
    private boolean runs;
    private Anchor place;
    private int texture, turn, width, height;
    private long last, came; // the last picture's own time, and when it was there
    private int before, asks; // what it told then, and what it was asked for
    private boolean canMeasure; // it can make a depth picture
    private int depthFor;       // and that's what it makes one for (MEASURE, LEVEL)
    private Sheets sheets;     // the printed markers on the table, if there are any
    private Anchor base;       // the point from which they are seen
    private int world;         // another number: another point
    private int markSlips;     // there was no picture for them
    private int slips;         // it was to have one, and there was none
    private static final int MOST_SLIPS = 10;
    private final Heights rough = new Heights(0.3f, 3000), exact = new Heights(0.5f, 1500);
    private static final int ACROSS = 50, DOWN = 32; // it's asked at so many places
    private final float[] measured = new float[ACROSS * DOWN], way = new float[3];
    private final float[] sorted = new float[ACROSS * DOWN], atX = new float[ACROSS * DOWN], atZ = new float[ACROSS * DOWN];
    private final float[] allX = new float[ACROSS * DOWN], allZ = new float[ACROSS * DOWN];
    private long said, noted, leveled, saidLevel;
    private static final float[] SCREEN = { 0, 0, 1, 0, 0, 1 }; // its upper left, upper right and lower left corner
    private final float[] projection = new float[16], corners = new float[6];

    ArCamera(Activity activity, Listener listener) {
        this.activity = activity;
        this.listener = listener;
        memory = activity.getSharedPreferences("ar", Activity.MODE_PRIVATE);
        if (memory.getBoolean(RUNS, false)) {
            final int falls = memory.getInt(FALLS, 0) + 1;
            memory.edit().putBoolean(RUNS, false).putInt(FALLS, falls).apply();
            Log.w(TAG, "the app ended suddenly while the AR service was running, " + falls + " times in a row");
        }
    }

    /** The player wants it, or doesn't any more. byHand: they have just switched it on */
    void want(boolean on, boolean byHand) {
        main.post(() -> {
            wanted = on;
            if (!on) {
                end();
                return;
            }
            if (byHand) {
                memory.edit().putInt(FALLS, 0).apply();
                askedInstall = askedCamera = false;
            }
            begin();
        });
    }

    /** The app is on the screen again */
    void onResume() {
        shown = true;
        begin();
    }

    /** It isn't any more: another app may want the camera */
    void onPause() {
        shown = false;
        main.removeCallbacks(again);
        boolean paused = false;
        lock.lock();
        try {
            if (runs) {
                runs = false;
                session.pause();
                paused = true;
            }
        } catch (RuntimeException e) {
            Log.w(TAG, "pausing", e);
        } finally {
            lock.unlock();
        }
        if (paused) {
            memory.edit().putBoolean(RUNS, false).putInt(FALLS, 0).apply(); // (it has got this far: all is well)
            listener.tell(STARTING, "");
        }
    }

    /** The player has answered whether the app may use the camera. False: that was about something else */
    boolean onAnswer(int request) {
        if (request != ASK_CAMERA) {
            return false;
        }
        begin();
        return true;
    }

    private final Runnable again = this::begin;

    // Step by step: whether the device can do it, the service itself, the camera
    private void begin() {
        if (!wanted || !shown || runs) {
            return;
        }
        if (memory.getInt(FALLS, 0) >= MOST_FALLS) {
            fail("Google's AR service has ended this app twice, so AR is off. Switched on again in the menu, it's tried once more", null);
            return;
        }
        listener.tell(STARTING, "");
        try {
            final ArCoreApk.Availability service = ArCoreApk.getInstance().checkAvailability(activity);
            Log.i(TAG, "the AR service: " + service);
            if (service.isTransient()) { // (it's just finding out)
                main.postDelayed(again, 300);
                return;
            }
            if (service.isUnsupported()) {
                fail("This device can't do AR: Google Play Services for AR isn't made for it", null);
                return;
            }
            if (ArCoreApk.getInstance().requestInstall(activity, !askedInstall) == ArCoreApk.InstallStatus.INSTALL_REQUESTED) {
                askedInstall = true;
                listener.tell(STARTING, "AR needs \"Google Play Services for AR\"");
                return; // (that covers the app. onResume goes on from here)
            }
        } catch (UnavailableUserDeclinedInstallationException e) {
            fail("AR needs \"Google Play Services for AR\" from Google Play", null);
            return;
        } catch (UnavailableException | RuntimeException e) {
            fail("AR needs \"Google Play Services for AR\", and that can't be installed here", e);
            return;
        }
        if (activity.checkSelfPermission(Manifest.permission.CAMERA) != PackageManager.PERMISSION_GRANTED) {
            if (askedCamera) {
                fail("AR needs the camera, and this app may not use it. Android's settings for the app can change that", null);
            } else {
                askedCamera = true;
                activity.requestPermissions(new String[] { Manifest.permission.CAMERA }, ASK_CAMERA);
            }
            return;
        }
        start();
    }

    private void start() {
        memory.edit().putBoolean(RUNS, true).commit(); // (at once: afterwards it may be too late)
        lock.lock();
        try {
            if (session == null) {
                session = new Session(activity);
                choose();
                texture = 0;
                turn = -1;
                last = came = 0;
                sheets = new Sheets(text -> Log.i(TAG, text), memory.getFloat(PRINT, 1));
            }
            session.resume();
            runs = true;
        } catch (CameraNotAvailableException e) {
            fail("The camera is in use, or it doesn't start", e);
        } catch (UnavailableException | RuntimeException e) {
            fail("Google's AR service doesn't start: " + e.getClass().getSimpleName(), e);
        } finally {
            lock.unlock();
        }
        if (runs) {
            listener.tell(RUNNING, "");
        }
    }

    // The largest picture that the service gives with 30 a second, and level surfaces only. (Its other one, for looking for the markers, doesn't
    // have to be that large)
    private void choose() {
        CameraConfig best = null;
        for (CameraConfig one : session.getSupportedCameraConfigs(new CameraConfigFilter(session))) {
            Log.i(TAG, "camera " + one.getCameraId() + ", " + one.getImageSize() + ", " + one.getTextureSize() + ", " + one.getFpsRange());
            if ((one.getFacingDirection() != CameraConfig.FacingDirection.BACK) || (one.getFpsRange().getUpper() > 30)) {
                continue;
            }
            final int more = (best == null) ? 1 : one.getTextureSize().getWidth() - best.getTextureSize().getWidth();
            if ((more > 0) || ((more == 0) && (Math.abs(one.getImageSize().getWidth() - 1280) < Math.abs(best.getImageSize().getWidth() - 1280)))) {
                best = one;
            }
        }
        if (best != null) {
            session.setCameraConfig(best);
        }
        final Config config = session.getConfig();
        config.setUpdateMode(Config.UpdateMode.LATEST_CAMERA_IMAGE); // (the game doesn't wait for the camera)
        config.setFocusMode(Config.FocusMode.AUTO);                  // (the table is near)
        config.setPlaneFindingMode(Config.PlaneFindingMode.HORIZONTAL);
        config.setLightEstimationMode(Config.LightEstimationMode.DISABLED);
        config.setDepthMode(Config.DepthMode.DISABLED); // (only while a place is chosen: measureDepth)
        config.setInstantPlacementMode(Config.InstantPlacementMode.DISABLED);
        session.configure(config);
        canMeasure = session.isDepthModeSupported(Config.DepthMode.AUTOMATIC);
        depthFor = slips = markSlips = 0;
        Log.i(TAG, "chosen: " + session.getCameraConfig().getImageSize() + ", " + session.getCameraConfig().getTextureSize() +
                       (canMeasure ? ", with a depth picture" : ", no depth picture"));
    }

    private void fail(String words, Throwable why) {
        Log.w(TAG, words, why);
        end();
        listener.tell(FAILED, words);
    }

    private void end() {
        main.removeCallbacks(again);
        final Session old;
        lock.lock();
        try {
            old = session;
            session = null;
            place = base = null;
            if (sheets != null) {
                if (sheets.print() > 0) {
                    memory.edit().putFloat(PRINT, (float) sheets.print()).apply();
                }
                sheets.stop();
                sheets = null;
            }
            if (runs) {
                runs = false;
                old.pause();
            }
        } catch (RuntimeException e) {
            Log.w(TAG, "the end", e);
            return;
        } finally {
            lock.unlock();
        }
        if (memory.getBoolean(RUNS, false)) {
            memory.edit().putBoolean(RUNS, false).apply();
        }
        listener.tell(OFF, "");
        if (old != null) {
            new Thread(old::close, "ar service, end").start(); // (giving back its memory takes seconds)
        }
    }

    // ---- The game's own thread ---------------------------------------------------------------------------------------------------------

    /**
     * What the camera sees now. into: the OpenGL texture that gets its picture. told: numbers, see ArCamera.cpp (some of them are the
     * game's own, for what it asks).
     * -1: it's just being started or stopped, and nothing has changed
     */
    int look(int into, int wide, int high, int asked, float[] told) {
        if (!lock.tryLock()) {
            return -1;
        }
        try {
            if (!runs) {
                return -1;
            }
            before = see(into, wide, high, asked, told);
            return before;
        } catch (CameraNotAvailableException | RuntimeException e) {
            runs = false;
            main.post(() -> fail("The camera has stopped: " + e.getClass().getSimpleName(), e));
            return -1;
        } finally {
            lock.unlock();
        }
    }

    private int see(int into, int wide, int high, int asked, float[] told) throws CameraNotAvailableException {
        if (into != texture) {
            session.setCameraTextureName(into);
            texture = into;
        }
        final int now = activity.getWindowManager().getDefaultDisplay().getRotation();
        if ((now != turn) || (wide != width) || (high != height)) {
            session.setDisplayGeometry(now, wide, high);
            turn = now;
            width = wide;
            height = high;
        }
        final long time = SystemClock.uptimeMillis();
        if ((time - came < 20) && ((asked & TAKE) == 0) && (asked == asks)) {
            return before & ~(NEW | TAKEN); // (there are 30 a second: the next one can't be there yet, and asking takes time)
        }
        asks = asked;
        if ((asked & (MEASURE | LEVEL)) != depthFor) {
            measureDepth(asked & (MEASURE | LEVEL));
        }
        final Frame frame = session.update();
        if (frame.getTimestamp() == 0) {
            return 0; // (the first one isn't there yet)
        }
        int tells = PICTURE;
        if (frame.getTimestamp() != last) {
            last = frame.getTimestamp();
            came = time;
            tells |= NEW;
        }
        frame.transformCoordinates2d(Coordinates2d.VIEW_NORMALIZED, SCREEN, Coordinates2d.TEXTURE_NORMALIZED, corners);
        System.arraycopy(corners, 0, told, CORNERS, 6);

        final Camera camera = frame.getCamera();
        if (camera.getTrackingState() != TrackingState.TRACKING) {
            final TrackingFailureReason why = camera.getTrackingFailureReason();
            return tells | ((why == TrackingFailureReason.INSUFFICIENT_LIGHT)      ? DARK
                            : (why == TrackingFailureReason.EXCESSIVE_MOTION)      ? FAST
                            : (why == TrackingFailureReason.INSUFFICIENT_FEATURES) ? BARE
                                                                                   : 0);
        }
        tells |= TRACKED;
        put(camera.getDisplayOrientedPose(), told, EYE);
        // (the edges of what the screen shows of its picture)
        camera.getProjectionMatrix(projection, 0, 0.1f, 10f);
        told[EDGES] = (projection[8] - 1) / projection[0];
        told[EDGES + 1] = (projection[8] + 1) / projection[0];
        told[EDGES + 2] = (projection[9] + 1) / projection[5];
        told[EDGES + 3] = (projection[9] - 1) / projection[5];

        if (((asked & MEASURE) != 0) && canMeasure) {
            if ((tells & NEW) != 0) {
                measure(frame, told, time);
            }
            if (rough.known(time)) {
                tells |= ROUGH;
                told[HEIGHT] = rough.height();
            }
        }
        if (((asked & LEVEL) != 0) && canMeasure) {
            if (((tells & NEW) != 0) && (time - leveled > 90)) { // (ten times a second is enough)
                leveled = time;
                level(frame, told, time);
            }
            // (what it measured before the game asked about other heights doesn't count)
            if (exact.known(time) && (exact.height() > told[LOW]) && (exact.height() < told[HIGH])) {
                tells |= EXACT;
                told[NOW] = exact.height();
            }
        }
        if ((asked & MARKS) != 0) {
            if (((tells & NEW) != 0) && (markSlips < MOST_SLIPS)) {
                lookForMarkers(frame, camera);
            }
            tells |= marks(told);
        }
        if (((asked & FIND) != 0) && (time - noted > 1000)) {
            noted = time;
            try {
                note(frame, told, (asked & MEASURE) != 0);
            } catch (RuntimeException e) {
                Log.w(TAG, "the notes", e); // (nothing else depends on them)
            }
        }
        final Plane surface = ((asked & (FIND | TAKE)) != 0) ? meets(told) : null;
        if (surface != null) {
            tells |= SURFACE;
        }
        if ((asked & TAKE) != 0) {
            // An anchor that belongs to the surface moves along when the service gets to know that better
            final boolean on = (surface != null) && (Math.abs(told[SPOT + 1] - told[TO + 1]) < 0.02f);
            final int at = on ? SPOT : TO;
            final Pose there = Pose.makeTranslation(told[at], told[at + 1], told[at + 2]);
            if (place != null) {
                place.detach();
            }
            place = on ? surface.createAnchor(there) : session.createAnchor(there);
            put(place.getPose(), told, PLACE);
            tells |= TAKEN;
        }
        if (place != null) {
            if (place.getTrackingState() == TrackingState.TRACKING) {
                tells |= PLACED;
                put(place.getPose(), told, PLACE);
            } else if (place.getTrackingState() == TrackingState.STOPPED) {
                place.detach();
                place = null;
                tells |= GONE;
            }
        }
        return tells;
    }

    // This picture, for the markers in it. They're seen from a point ahead of where the camera was at the beginning: when the service finds out
    // more about the room, it may shift its whole world a bit, but such a point stays where it is
    private void lookForMarkers(Frame frame, Camera camera) {
        if ((base != null) && (base.getTrackingState() == TrackingState.STOPPED)) {
            base.detach(); // (it has lost that one for good)
            base = null;
        }
        if (base == null) {
            base = session.createAnchor(new Pose(camera.getPose().transformPoint(new float[] { 0, 0, -0.7f }), new float[] { 0, 0, 0, 1 }));
            world++;
        }
        if ((base.getTrackingState() != TrackingState.TRACKING) || !sheets.wants(frame.getTimestamp())) {
            return;
        }
        try (Image image = frame.acquireCameraImage()) {
            final CameraIntrinsics lens = camera.getImageIntrinsics();
            final float[] focal = lens.getFocalLength(), middle = lens.getPrincipalPoint();
            final Pose at = base.getPose().inverse().compose(camera.getPose());
            final double x = at.qx(), y = at.qy(), z = at.qz(), w = at.qw(), one = 1 / Math.sqrt(x * x + y * y + z * z + w * w);
            final Image.Plane bright = image.getPlanes()[0];
            sheets.look(bright.getBuffer(), image.getWidth(), image.getHeight(), bright.getRowStride(),
                        new double[] { (focal[0] + focal[1]) / 2, middle[0], middle[1] },
                        new Tracker.Guide(new double[] { at.tx(), at.ty(), at.tz() },
                                          Algebra.matrix(new double[] { x * one, y * one, z * one, w * one }), world), frame.getTimestamp());
        } catch (NotYetAvailableException e) {
            // (the next one then)
        } catch (RuntimeException e) {
            markSlips++;
            Log.w(TAG, "the camera's picture", e);
        }
    }

    // Where they are now in the service's world: for each whether it's known (2: well), x, y, z, and how far it's turned; and how long ago one
    // of them was in the picture (seconds)
    private int marks(float[] told) {
        final Sheets.Places places = sheets.places();
        if (!places.any || (places.world != world) || (base == null) || (base.getTrackingState() != TrackingState.TRACKING)) {
            return 0;
        }
        final Pose from = base.getPose();
        final float[] right = from.rotateVector(new float[] { 1, 0, 0 });
        final float turned = (float) Math.atan2(-right[2], right[0]);
        for (int i = 0; i < Sheets.COUNT; i++) {
            final int at = MARK + 5 * i;
            told[at] = (places.each[i] == null) ? 0 : places.good[i] ? 2 : 1;
            if (places.each[i] != null) {
                System.arraycopy(from.transformPoint(new float[] { places.each[i][0], places.each[i][1], places.each[i][2] }), 0, told, at + 1, 3);
                told[at + 4] = places.each[i][3] + turned;
            }
        }
        told[AGO] = Math.min(999, (last - places.seen) * 1e-9f);
        return MARKED;
    }

    private static void put(Pose pose, float[] told, int at) {
        pose.getTranslation(told, at);
        pose.getRotationQuaternion(told, at + 3);
    }

    // The level surface that the way from one point (FROM) through another (TO) meets first, and where (SPOT). The service may have seen only
    // a part of the table so far, so some beside a larger surface is all right. And it doesn't know what it can't see: behind a dark table it
    // finds the floor long before the table itself. So only surfaces between two heights count (LOWEST and HIGHEST)
    private Plane meets(float[] told) {
        final float beside = 0.3f, large = 0.25f; // (meters)
        final float down = told[TO + 1] - told[FROM + 1];
        Plane first = null;
        float least = Float.MAX_VALUE;
        for (Plane plane : session.getAllTrackables(Plane.class)) {
            if ((plane.getType() != Plane.Type.HORIZONTAL_UPWARD_FACING) || (plane.getSubsumedBy() != null) ||
                (plane.getTrackingState() != TrackingState.TRACKING)) {
                continue;
            }
            final Pose middle = plane.getCenterPose();
            final float way = (middle.ty() - told[FROM + 1]) / down;
            if (!(way > 0) || (way >= least) || (middle.ty() < told[LOWEST]) || (middle.ty() > told[HIGHEST])) {
                continue; // (behind, or farther away. Or there's no way down at all)
            }
            final float[] at = { told[FROM] + (told[TO] - told[FROM]) * way, middle.ty(), told[FROM + 2] + (told[TO + 2] - told[FROM + 2]) * way };
            final float[] there = middle.inverse().transformPoint(at);
            final float x = Math.abs(there[0]) - plane.getExtentX() / 2, z = Math.abs(there[2]) - plane.getExtentZ() / 2;
            if (Math.max(x, z) < ((Math.min(plane.getExtentX(), plane.getExtentZ()) > large) ? beside : 0)) {
                first = plane;
                least = way;
                System.arraycopy(at, 0, told, SPOT, 3);
            }
        }
        return first;
    }

    // For whoever reads the log afterwards, while the table isn't found: which level surfaces the service knows, and at which heights most of
    // its points are, and most of what the depth picture is sure about. (Heights in the service's world. Numbers only, no pictures)
    private void note(Frame frame, float[] told, boolean all) {
        final StringBuilder words = new StringBuilder(String.format(Locale.US, "device at %.2f. Surfaces:", told[EYE + 1]));
        for (Plane plane : session.getAllTrackables(Plane.class)) {
            if ((plane.getType() == Plane.Type.HORIZONTAL_UPWARD_FACING) && (plane.getSubsumedBy() == null)) {
                words.append(String.format(Locale.US, " %.3f (%.1f x %.1f m)", plane.getCenterPose().ty(), plane.getExtentX(), plane.getExtentZ()));
            }
        }
        final float[] some = new float[ACROSS * DOWN];
        if (all) {
            try (PointCloud cloud = frame.acquirePointCloud()) {
                final FloatBuffer points = cloud.getPoints(); // (x, y, z, and how sure it is)
                int many = 0;
                for (int i = 0; (i + 3 < points.remaining()) && (many < some.length); i += 4) {
                    if (points.get(points.position() + i + 3) > 0.3f) {
                        some[many++] = points.get(points.position() + i + 1);
                    }
                }
                words.append(". Points").append(Heights.most(some, many));
            } catch (RuntimeException e) {
                words.append(". No points: ").append(e.getClass().getSimpleName());
            }
        }
        if (all && canMeasure) {
            try (Image depths = frame.acquireRawDepthImage16Bits(); Image sure = frame.acquireRawDepthConfidenceImage()) {
                final ShortBuffer depth = depths.getPlanes()[0].getBuffer().order(ByteOrder.nativeOrder()).asShortBuffer();
                final ByteBuffer trust = sure.getPlanes()[0].getBuffer();
                final int row = depths.getPlanes()[0].getRowStride() / 2, trustRow = sure.getPlanes()[0].getRowStride();
                int many = 0;
                for (int i = 0; i < some.length; i++) {
                    final float across = 0.1f + 0.8f * (i % ACROSS + 0.5f) / ACROSS, down = 0.1f + 0.8f * (i / ACROSS + 0.5f) / DOWN;
                    final int px = pixel(across, down, 0, depths.getWidth()), py = pixel(across, down, 1, depths.getHeight());
                    final int far = depth.get(py * row + px) & 0xffff;
                    if (((trust.get(py * trustRow + px) & 0xff) >= 128) && (far > 100) && (far < 4000)) {
                        some[many++] = height(told, across, down, far / 1000f);
                    }
                }
                words.append(". Depth").append(Heights.most(some, many));
            } catch (NotYetAvailableException | RuntimeException e) {
                words.append(". No depth: ").append(e.getClass().getSimpleName());
            }
        }
        Log.i(TAG, words.toString());
    }

    // Where a place on the screen (in shares, from its upper left corner) is in a picture of this size. part: across (0) or down (1)
    private int pixel(float across, float down, int part, int size) {
        final float at = corners[part] + (corners[part + 2] - corners[part]) * across + (corners[part + 4] - corners[part]) * down;
        return Math.max(0, Math.min(size - 1, (int) (at * size)));
    }

    // How high something is that's seen there, so far away from the camera's plane
    private float height(float[] told, float across, float down, float depth) {
        toward(told, across, down);
        return told[EYE + 1] + depth * way[1];
    }

    // The way to there, for each meter
    private void toward(float[] told, float across, float down) {
        Heights.way(told, told[EDGES] + (told[EDGES + 1] - told[EDGES]) * across, told[EDGES + 2] + (told[EDGES + 3] - told[EDGES + 2]) * down, way);
    }

    // The depth picture takes the device some work, so it's only on while something is measured with it. Most of that work is to fill it where
    // the service isn't sure, and only MEASURE needs that
    private void measureDepth(int asked) {
        depthFor = asked;
        rough.clear();
        exact.clear();
        if (!canMeasure) {
            return;
        }
        try {
            final Config config = session.getConfig();
            config.setDepthMode((asked == 0) ? Config.DepthMode.DISABLED
                                : ((asked & MEASURE) == 0) && session.isDepthModeSupported(Config.DepthMode.RAW_DEPTH_ONLY)
                                    ? Config.DepthMode.RAW_DEPTH_ONLY : Config.DepthMode.AUTOMATIC);
            session.configure(config);
        } catch (RuntimeException e) {
            Log.w(TAG, "the depth picture", e);
            canMeasure = false;
        }
    }

    // It's only an extra: everything else goes on without it
    private void slip(String what, RuntimeException why) {
        Log.w(TAG, what, why);
        canMeasure = ++slips < MOST_SLIPS;
    }

    // How high the table is right now, around a point on it (AROUND) and between two heights (LOW and HIGH). For that only the numbers count
    // that the service is sure about: that takes some seconds, but then they are good to about a centimeter.
    // The service knows the table's surface, too. But that stays where it was when it was found, while the device's sense of its own height
    // drifts: on a dark table by 9 cm in a minute and a half. What stands on such a surface isn't on the table any more, and slides over it
    // when the device moves
    private void level(Frame frame, float[] told, long now) {
        final float middle = (told[LOW] + told[HIGH]) / 2, reach = 0.6f;
        int around = 0, many = 0;
        try (Image depths = frame.acquireRawDepthImage16Bits(); Image sure = frame.acquireRawDepthConfidenceImage()) {
            final Image.Plane plane = depths.getPlanes()[0], trusted = sure.getPlanes()[0];
            final ShortBuffer depth = plane.getBuffer().order(ByteOrder.nativeOrder()).asShortBuffer();
            final ByteBuffer trust = trusted.getBuffer();
            final int row = plane.getRowStride() / 2, trustRow = trusted.getRowStride(), wide = depths.getWidth(), high = depths.getHeight();
            for (int i = 0; i < measured.length; i++) {
                final float across = 0.05f + 0.9f * (i % ACROSS + 0.5f) / ACROSS, down = 0.05f + 0.9f * (i / ACROSS + 0.5f) / DOWN;
                toward(told, across, down);
                final float far = (middle - told[EYE + 1]) / way[1];
                final float x = told[EYE] + way[0] * far - told[AROUND], z = told[EYE + 2] + way[2] * far - told[AROUND + 1];
                if (!(far > 0) || (x * x + z * z > reach * reach)) {
                    continue; // (that's somewhere else)
                }
                allX[around] = x;
                allZ[around++] = z;
                final int px = pixel(across, down, 0, wide), py = pixel(across, down, 1, high), at = depth.get(py * row + px) & 0xffff;
                if (((trust.get(py * trustRow + px) & 0xff) >= 128) && (at > 100) && (at < 4000)) {
                    final float is = told[EYE + 1] + way[1] * at / 1000f;
                    if ((is > told[LOW]) && (is < told[HIGH])) {
                        atX[many] = way[0] * at / 1000f;
                        atZ[many] = way[2] * at / 1000f;
                        measured[many++] = is;
                    }
                }
            }
        } catch (NotYetAvailableException e) {
            return; // (the device has to move a bit first)
        } catch (RuntimeException e) {
            slip("the raw depth picture", e);
            return;
        }
        // (On a dark table it's only sure about a tenth or a fifth of the places. That's enough if they are spread over the table, as far as
        // that's in the picture: else it could be a box that lies there)
        System.arraycopy(measured, 0, sorted, 0, many);
        final float at = exact.surface(sorted, many, 40), wide = Heights.wide(measured, atX, atZ, many, at);
        if (wide > Math.min(0.1f, 0.7f * Heights.wide(null, allX, allZ, around, 0))) {
            exact.add(at, now);
        }
        if (now - saidLevel > 5000) {
            saidLevel = now;
            Log.i(TAG, String.format(Locale.US, "level between %.2f and %.2f: %d places around, sure%s, %.2f m wide; %s", told[LOW], told[HIGH], around,
                                     Heights.most(measured, many), wide,
                                     exact.known(now) ? String.format(Locale.US, "%.3f", exact.height()) : "not clear"));
        }
    }

    // How high everything in the middle of the screen is, as the depth picture shows it. On a table without any pattern the service takes
    // long to find the surface itself, but this it can tell after a second or so
    private void measure(Frame frame, float[] told, long now) {
        final int columns = 24, rows = 16;
        int many = 0;
        try (Image depths = frame.acquireDepthImage16Bits()) { // (millimeters, away from the camera's plane)
            final Image.Plane plane = depths.getPlanes()[0];
            final ShortBuffer all = plane.getBuffer().order(ByteOrder.nativeOrder()).asShortBuffer();
            final int row = plane.getRowStride() / 2, wide = depths.getWidth(), high = depths.getHeight();
            for (int i = 0; i < columns * rows; i++) {
                final float across = 0.25f + 0.5f * (i % columns + 0.5f) / columns, down = 0.25f + 0.5f * (i / columns + 0.5f) / rows;
                final float depth = (all.get(pixel(across, down, 1, high) * row + pixel(across, down, 0, wide)) & 0xffff) / 1000f;
                if ((depth > 0.1f) && (depth < 4)) {
                    measured[many++] = height(told, across, down, depth);
                }
            }
        } catch (NotYetAvailableException e) {
            return; // (the device has to move a bit first)
        } catch (RuntimeException e) {
            slip("the depth picture", e);
            return;
        }
        rough.add(measured, many, 20, now);
        if (now - said > 2000) {
            said = now;
            Log.i(TAG, String.format(Locale.US, "depth: %d of %d places, half of them between %.2f and %.2f m below; the surface %s", many, columns * rows,
                                     told[EYE + 1] - measured[many * 3 / 4], told[EYE + 1] - measured[many / 4],
                                     rough.known(now) ? String.format(Locale.US, "%.3f m", told[EYE + 1] - rough.height()) : "isn't clear"));
        }
    }
}
