package io.github.ariamokr.starship.view;

import android.content.Context;
import android.hardware.camera2.CameraAccessException;
import android.hardware.camera2.CameraCaptureSession;
import android.hardware.camera2.CameraDevice;
import android.hardware.camera2.CaptureRequest;
import android.hardware.camera2.CaptureResult;
import android.hardware.camera2.TotalCaptureResult;
import android.opengl.EGL14;
import android.opengl.EGLConfig;
import android.opengl.EGLContext;
import android.opengl.EGLDisplay;
import android.opengl.EGLExt;
import android.opengl.EGLSurface;
import android.opengl.GLES11Ext;
import android.opengl.GLES30;
import android.util.Log;
import android.view.Surface;

import com.google.ar.core.Anchor;
import com.google.ar.core.ArCoreApk;
import com.google.ar.core.Camera;
import com.google.ar.core.CameraConfig;
import com.google.ar.core.CameraConfigFilter;
import com.google.ar.core.CameraIntrinsics;
import com.google.ar.core.Config;
import com.google.ar.core.Frame;
import com.google.ar.core.Pose;
import com.google.ar.core.Session;
import com.google.ar.core.SharedCamera;
import com.google.ar.core.TrackingFailureReason;
import com.google.ar.core.TrackingState;
import com.google.ar.core.exceptions.CameraNotAvailableException;
import com.google.ar.core.exceptions.UnavailableException;

import io.github.ariamokr.starship.markers.Algebra;
import io.github.ariamokr.starship.markers.Tracker;

import java.util.ArrayList;
import java.util.Collections;
import java.util.EnumSet;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicInteger;

/**
 * This device's main camera, with Google's AR service beside it (Google Play Services for AR, ARCore). That follows how the
 * device moves through the room, and tells it for each picture. Both share the camera: the app gets the same large pictures as
 * without it (CameraFeed), and the service gets its own small ones. But only the service may tell the camera what to do
 * meanwhile, so it chooses the exposure, too.
 * If anything doesn't work, onGuideLost says so, and MainActivity goes on without the service.
 * The order of all this is that of Google's example (shared_camera_java).
 */
final class ArFeed extends CameraFeed {
    private static final String TAG = "StarshipView";
    private static final long SECOND = 1000000000L;
    private static final AtomicInteger WORLDS = new AtomicInteger();

    private final Context context;
    private Session session;
    private SharedCamera shared;
    private volatile boolean resumed, stop, failed;
    private boolean begun; // the camera has been asked for
    private final CountDownLatch ready = new CountDownLatch(1), active = new CountDownLatch(1), gone = new CountDownLatch(1);

    // In its own thread
    private Thread follower;
    private int texture; // the service puts its pictures there. Nobody looks at them
    private Anchor anchor;
    private int world;
    private long lastTaken, lastNews, since;
    private int count, led;
    private double sumLate;
    private TrackingState state;
    private TrackingFailureReason reason;
    private volatile String trouble = "";
    private long troubleSince;
    private boolean oddLens;

    /** Whether this device has the service (this installs nothing, and asks nobody) */
    static ArCoreApk.Availability look(Context context) {
        try {
            return ArCoreApk.getInstance().checkAvailability(context);
        } catch (RuntimeException e) {
            Log.w(TAG, "the AR service", e);
            return ArCoreApk.Availability.UNSUPPORTED_DEVICE_NOT_CAPABLE;
        }
    }

    ArFeed(Context context, int displayTurn, Listener listener) throws CameraAccessException {
        // The service has pictures of its own beside the app's. Those are 16:9, and only with such ones for both the camera gives
        // all 30 pictures a second. With 4:3 for the app a Galaxy Tab S7's gave 25
        super(context, 0, displayTurn, true, listener);
        this.context = context.getApplicationContext();
        guided = true;
        gaveUp = true; // (its own exposure)
    }

    @Override
    void open() {
        handler.post(() -> {
            if (closed) {
                return;
            }
            try {
                begin();
            } catch (UnavailableException | RuntimeException e) {
                fail(e);
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            }
        });
    }

    private void begin() throws UnavailableException, InterruptedException {
        final long began = System.nanoTime();
        session = new Session(context, EnumSet.of(Session.Feature.SHARED_CAMERA));
        CameraConfig best = null;
        for (CameraConfig one : session.getSupportedCameraConfigs(new CameraConfigFilter(session))) {
            Log.i(TAG, "AR service: camera " + one.getCameraId() + ", " + one.getImageSize() + ", " + one.getTextureSize() +
                           ", " + one.getFpsRange() + " a second");
            if ((best == null) && one.getCameraId().equals(id) && (one.getFpsRange().getUpper() <= 30)) {
                best = one; // (the first one is the one that it would like best)
            }
        }
        final CameraConfig chosen = session.getCameraConfig();
        if (!chosen.getCameraId().equals(id) || (chosen.getFpsRange().getUpper() > 30)) {
            if (best == null) {
                fail("it wants another camera: " + chosen.getCameraId());
                return;
            }
            session.setCameraConfig(best);
        }
        final Config config = session.getConfig();
        config.setUpdateMode(Config.UpdateMode.BLOCKING); // (update() waits for the next picture)
        config.setFocusMode(Config.FocusMode.AUTO);       // (the table is near)
        config.setPlaneFindingMode(Config.PlaneFindingMode.DISABLED);
        config.setLightEstimationMode(Config.LightEstimationMode.DISABLED);
        config.setDepthMode(Config.DepthMode.DISABLED);
        config.setInstantPlacementMode(Config.InstantPlacementMode.DISABLED);
        session.configure(config);
        // (it wants to know what its pictures are shown on. Here that's nothing: the app shows its own)
        session.setDisplayGeometry(Surface.ROTATION_0, width, height);
        shared = session.getSharedCamera();

        makeReader();
        shared.setAppSurfaces(id, Collections.singletonList(reader.getSurface()));
        follower = new Thread(this::follow, "ar service");
        follower.start();
        if (!ready.await(3, TimeUnit.SECONDS) || (texture == 0)) {
            fail("there's no OpenGL for it");
            return;
        }
        session.setCameraTextureName(texture);
        begun = true;
        openCamera();
        Log.i(TAG, "AR service: ready in " + (System.nanoTime() - began) / 1000000L + " ms, camera " + id + " with " + width +
                       " x " + height + " for the app and " + session.getCameraConfig().getImageSize() + " and " +
                       session.getCameraConfig().getTextureSize() + " for the service");
    }

    private void fail(Throwable why) {
        if (!closed) {
            Log.w(TAG, "the AR service", why);
        }
        fail(why.getClass().getSimpleName() + ((why.getMessage() == null) ? "" : ": " + why.getMessage()));
    }

    private void fail(String why) {
        if (!failed && !closed) {
            failed = true;
            active.countDown(); // (nobody needs to wait for that any more)
            Log.w(TAG, "AR service: " + why + ". Going on without it");
            listener.onGuideLost(this, why);
        }
    }

    // ---- what the camera needs to know of it

    @Override
    CameraDevice.StateCallback shared(CameraDevice.StateCallback own) {
        return shared.createARDeviceStateCallback(own, handler);
    }

    @Override
    CameraCaptureSession.StateCallback shared(CameraCaptureSession.StateCallback own) {
        return shared.createARSessionStateCallback(own, handler);
    }

    @Override
    List<Surface> surfaces() {
        final List<Surface> all = new ArrayList<>(shared.getArCoreSurfaces());
        all.add(reader.getSurface());
        return all;
    }

    /** The camera runs. Now the service may take over */
    @Override
    void onStarted() {
        if (!resumed && !closed && !failed) {
            try {
                session.resume();
                shared.setCaptureCallback(exposures, handler);
                resumed = true;
            } catch (CameraNotAvailableException | RuntimeException e) {
                fail(e);
            }
        }
        active.countDown();
    }

    @Override
    void onGone() {
        gone.countDown();
    }

    /** The camera doesn't do this together with the service. Perhaps it does without */
    @Override
    void problem(String text) {
        fail(text);
    }

    /** What the service has chosen, for the log: long exposures smear what moves */
    private final CameraCaptureSession.CaptureCallback exposures = new CameraCaptureSession.CaptureCallback() {
        private long last;

        @Override
        public void onCaptureCompleted(CameraCaptureSession from, CaptureRequest of, TotalCaptureResult result) {
            final long now = System.nanoTime();
            if (now - last < 10 * SECOND) {
                return;
            }
            last = now;
            final Long time = result.get(CaptureResult.SENSOR_EXPOSURE_TIME);
            final Float focus = result.get(CaptureResult.LENS_FOCUS_DISTANCE);
            Log.i(TAG, "exposure: by the AR service " + ((time == null) ? "?" : time / 1000) + " us at ISO " +
                           result.get(CaptureResult.SENSOR_SENSITIVITY) + ", focus " + focus);
        }
    };

    // ---- how the device moves, in a thread of its own

    private void follow() {
        final EGLDisplay display = EGL14.eglGetDisplay(EGL14.EGL_DEFAULT_DISPLAY);
        final int[] version = new int[2], number = new int[1];
        EGL14.eglInitialize(display, version, 0, version, 1);
        final EGLConfig[] configs = new EGLConfig[1];
        EGL14.eglChooseConfig(display, new int[] { EGL14.EGL_RENDERABLE_TYPE, EGLExt.EGL_OPENGL_ES3_BIT_KHR, EGL14.EGL_SURFACE_TYPE,
                                                   EGL14.EGL_PBUFFER_BIT, EGL14.EGL_NONE }, 0, configs, 0, 1, number, 0);
        final EGLContext context = EGL14.eglCreateContext(display, configs[0], EGL14.EGL_NO_CONTEXT,
                                                          new int[] { EGL14.EGL_CONTEXT_CLIENT_VERSION, 3, EGL14.EGL_NONE }, 0);
        final EGLSurface nowhere = EGL14.eglCreatePbufferSurface(display, configs[0], new int[] { EGL14.EGL_WIDTH, 1, EGL14.EGL_HEIGHT, 1,
                                                                                                  EGL14.EGL_NONE }, 0);
        try {
            if (EGL14.eglMakeCurrent(display, nowhere, nowhere, context)) {
                GLES30.glGenTextures(1, number, 0);
                GLES30.glBindTexture(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, number[0]);
                texture = number[0];
            }
            ready.countDown();
            since = lastNews = System.nanoTime();
            while (!stop && !failed) {
                if (resumed) {
                    step();
                } else {
                    lastNews = System.nanoTime();
                    Thread.sleep(5);
                }
            }
        } catch (InterruptedException e) {
            // (that's how it ends)
        } catch (CameraNotAvailableException | RuntimeException e) {
            if (!stop) {
                fail(e);
            }
        } finally {
            ready.countDown();
            EGL14.eglMakeCurrent(display, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_CONTEXT);
            EGL14.eglDestroySurface(display, nowhere);
            EGL14.eglDestroyContext(display, context);
            EGL14.eglReleaseThread();
        }
    }

    private void step() throws CameraNotAvailableException, InterruptedException {
        final Frame frame = session.update();
        final long now = System.nanoTime(), taken = frame.getAndroidCameraTimestamp();
        if ((frame.getTimestamp() == 0) || (taken == lastTaken)) {
            if (now - lastNews > 6 * SECOND) {
                fail("it gives no pictures");
            }
            Thread.sleep(1);
            return;
        }
        lastTaken = taken;
        lastNews = now;
        final long time = time(taken);
        final Camera camera = frame.getCamera();
        final Tracker.Guide guide = guide(camera);
        listener.onGuide(guide, lens(camera), time);

        tell(camera, now);
        count++;
        led += (guide != null) ? 1 : 0;
        sumLate += (now - time) * 1e-6;
        if (now - since > 10 * SECOND) {
            Log.i(TAG, String.format(Locale.US, "AR service: %.1f pictures a second, it knows its place in %d of %d, %.0f ms after "
                                                    + "they were taken; the app has got %d",
                                     count * 1e9 / (now - since), led, count, sumLate / count, pictures));
            if (pictures == 0) {
                fail("the app gets no pictures beside it");
            }
            pictures = 0;
            count = led = 0;
            sumLate = 0;
            since = now;
        }
    }

    /** Where the camera is, as seen from a point ahead of where it was first: when the service finds out more about the room, it
     * may shift its whole world a bit, but such a point stays where it is */
    private Tracker.Guide guide(Camera camera) {
        if (camera.getTrackingState() != TrackingState.TRACKING) {
            return null;
        }
        if ((anchor != null) && (anchor.getTrackingState() == TrackingState.STOPPED)) {
            anchor.detach(); // (it has lost that one for good)
            anchor = null;
        }
        if (anchor == null) {
            // (its own axes are the world's: y points up)
            final float[] ahead = camera.getPose().transformPoint(new float[] { 0, 0, -0.7f });
            anchor = session.createAnchor(new Pose(ahead, new float[] { 0, 0, 0, 1 }));
            world = WORLDS.incrementAndGet();
        }
        if (anchor.getTrackingState() != TrackingState.TRACKING) {
            return null;
        }
        final Pose there = anchor.getPose().inverse().compose(camera.getPose());
        final double x = there.qx(), y = there.qy(), z = there.qz(), w = there.qw();
        final double one = 1 / Math.sqrt(x * x + y * y + z * z + w * w);
        return new Tracker.Guide(new double[] { there.tx(), there.ty(), there.tz() },
                                 Algebra.matrix(new double[] { x * one, y * one, z * one, w * one }), world);
    }

    /** How the camera sees, for the app's pictures: the service says it for its small ones, which show the same */
    private double[] lens(Camera camera) {
        final CameraIntrinsics lens = camera.getImageIntrinsics();
        final int[] size = lens.getImageDimensions();
        final float[] focals = lens.getFocalLength(), middle = lens.getPrincipalPoint();
        if ((size[0] <= 0) || (focals[0] <= 0)) {
            return null;
        }
        // (what the camera says itself may be quite wrong. But this has to be about the same picture)
        final double by = (double) width / size[0], mine = (focals[0] + focals[1]) / 2 * by;
        if ((mine > 2.5 * focal) || (mine < 0.4 * focal)) {
            if (!oddLens) {
                oddLens = true;
                Log.w(TAG, "AR service: a focal length of " + Math.round(mine) + " instead of " + Math.round(focal));
            }
            return null;
        }
        return new double[] { mine, middle[0] * by, middle[1] * by + (height - size[1] * by) / 2 };
    }

    private void tell(Camera camera, long now) {
        final TrackingState newState = camera.getTrackingState();
        final TrackingFailureReason newReason = camera.getTrackingFailureReason();
        if ((newState != state) || (newReason != reason)) {
            state = newState;
            reason = newReason;
            troubleSince = now;
            Log.i(TAG, "AR service: " + newState + ((newReason == TrackingFailureReason.NONE) ? "" : ", " + newReason));
        }
        String text = "";
        if ((state != TrackingState.TRACKING) && (now - troubleSince > 3 * SECOND / 2)) {
            if (reason == TrackingFailureReason.INSUFFICIENT_LIGHT) {
                text = "It's very dark here. With more light this tablet finds its way better";
            } else if (reason == TrackingFailureReason.EXCESSIVE_MOTION) {
                text = "Move this tablet a little slower";
            } else if (reason == TrackingFailureReason.INSUFFICIENT_FEATURES) {
                text = "Point this tablet at something with more details";
            }
        }
        trouble = text;
    }

    @Override
    String trouble() {
        return trouble;
    }

    // ---- the end

    @Override
    void close() {
        closed = true;
        try {
            // (what was just being set up on the camera's thread has to be done with it, and the camera shouldn't be closed while
            // it's only just starting)
            final CountDownLatch settled = new CountDownLatch(1);
            if (handler.post(settled::countDown)) {
                settled.await(3, TimeUnit.SECONDS);
            }
            if (begun) {
                active.await(1500, TimeUnit.MILLISECONDS);
            }
            stop = true;
            if (follower != null) {
                follower.join(1000);
            }
            if (resumed) {
                session.pause();
            }
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        } catch (RuntimeException e) {
            Log.w(TAG, "AR service: pausing", e);
        }
        final boolean wasOpen = closeCamera();
        // (giving back its memory takes seconds)
        new Thread(() -> {
            try {
                if (wasOpen) {
                    gone.await(3, TimeUnit.SECONDS);
                }
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            }
            closeReader();
            if (session != null) {
                session.close();
            }
        }, "ar service, end").start();
    }
}
