package io.github.ariamokr.starship.view;

import android.graphics.Bitmap;
import android.graphics.SurfaceTexture;
import android.media.Image;
import android.opengl.EGL14;
import android.opengl.EGLConfig;
import android.opengl.EGLContext;
import android.opengl.EGLDisplay;
import android.opengl.EGLExt;
import android.opengl.EGLSurface;
import android.opengl.GLES11Ext;
import android.opengl.GLES30;
import android.os.Handler;
import android.os.HandlerThread;
import android.util.Log;
import android.view.Surface;

import io.github.ariamokr.starship.markers.Algebra;
import io.github.ariamokr.starship.markers.Camera;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.atomic.AtomicInteger;

/**
 * Draws the camera's picture with the miniature in it: on the screen, into a video, and into photos. The miniature arrives
 * later than the camera's picture of the same moment, so the last ones of both are kept. Videos and photos wait for the one
 * that was drawn for the very picture. The screen doesn't: it shows the newest picture, and the last miniature moved to where
 * it belongs there (Shift). So when the Wi-Fi hangs, the miniature only stands still for a moment. All of the OpenGL happens
 * in a thread of its own.
 */
final class Painter {
    interface PictureTaker {
        void onPicture(Bitmap picture);
    }

    private static final String TAG = "StarshipView";
    private static final int CAMERA_PICTURES = 24, MINIATURES = 8, PLACES = 120;
    private static final long MILLISECOND = 1000000L;
    // (the times of pictures and miniatures that belong together are the same, but for what a video makes of them)
    private static final long EXACT = 3 * MILLISECOND;
    // For so long a miniature stands still when no other one comes
    private static final long OLDEST = 5000 * MILLISECOND;
    // For so long a picture for a video or a photo waits for its own one. (The camera's last 24 are kept: 0.8 seconds)
    private static final long PATIENCE = 600 * MILLISECOND, HANDS_PATIENCE = 400 * MILLISECOND;
    // When it's only not known for so long from where the pictures were taken, they are left out: else the miniature would flicker
    private static final long BLINK = 250 * MILLISECOND;

    /** A copy of a camera picture, on its way to the painter's thread */
    private static final class Planes {
        final ByteBuffer[] data = new ByteBuffer[3]; // Y, U, V
        final int[] row = new int[3], pixel = new int[3]; // from one to the next, in bytes
        int width, height, turn;
        long time;
    }

    private static final class CameraPicture {
        final int[] textures = new int[3]; // Y, U, V
        long time = Long.MIN_VALUE;
        List<double[]> marks; // where the markers are in it (null: nobody has looked yet)
        boolean looked;       // somebody has found out from where it was taken, or has tried to:
        Camera camera;        // null: that isn't known
    }

    private static final class Miniature {
        int texture, frame;
        long time = Long.MIN_VALUE; // that of the picture that it was drawn for
        Camera camera;              // and from where that was taken
    }

    /** From where a picture was taken that may be gone already */
    private static final class Place {
        long time = Long.MIN_VALUE;
        Camera camera;
    }

    private final HandlerThread thread = new HandlerThread("painter");
    private final Handler handler;
    private final ArrayBlockingQueue<Planes> free = new ArrayBlockingQueue<>(3);

    private EGLDisplay display = EGL14.EGL_NO_DISPLAY;
    private EGLContext context = EGL14.EGL_NO_CONTEXT;
    private EGLConfig config;
    private EGLSurface nowhere = EGL14.EGL_NO_SURFACE, window = EGL14.EGL_NO_SURFACE, film = EGL14.EGL_NO_SURFACE;
    private int windowWidth, windowHeight, filmWidth, filmHeight;
    private long filmed;  // the time of the last picture in the video

    private final CameraPicture[] pictures = new CameraPicture[CAMERA_PICTURES];
    private int cameraWidth, cameraHeight, turn, nextPicture;
    private final int[] cameraPixel = new int[3]; // how its colors lie (Planes.pixel)

    private final Miniature[] miniatures = new Miniature[MINIATURES];
    private int miniatureWidth, miniatureHeight, nextMiniature, videoTexture;
    private SurfaceTexture video;
    private Surface videoSurface;
    private final float[] videoWay = new float[16];
    private boolean show; // the miniature
    private long lastMiniature = Long.MIN_VALUE; // the time of the last one that has arrived
    private final Place[] places = new Place[PLACES];
    private int nextPlace;
    private double[] middle; // the miniature's, in the room
    private List<double[]> lastMarks;
    private long oldest;  // places and miniatures from before this are for another room
    private volatile long pairSince, lastPair; // since when both are shown together, and the last time, by the clock (0: not)
    private volatile long arrived; // the last miniature, by the clock

    private int compose, copy;
    private InFront inFront; // the hands
    private int inFrontTurn = -1;
    private long drawnPicture = Long.MIN_VALUE, drawnMiniature = Long.MIN_VALUE, drawnSince; // on the screen
    private long filmedMiniature = Long.MIN_VALUE; // the time of the last picture in the video that had a miniature
    // For the log: how it goes
    private int countPictures, countMiniatures, countFilmed, countExact;
    private final AtomicInteger missed = new AtomicInteger(); // the camera's pictures that nobody had time for
    private long countSince, sumLate, sumApart, mostApart, sumWork, mostWork, sumHand;
    private int countHands;
    private boolean handShown; // in the picture drawn last
    private PictureTaker taker;
    private boolean takerWantsMiniature;
    private long takerTime, takerSince;

    Painter() {
        while (free.offer(new Planes())) {
        }
        for (int i = 0; i < PLACES; i++) {
            places[i] = new Place();
        }
        thread.start();
        handler = new Handler(thread.getLooper());
        handler.post(this::begin);
    }

    // ---- what the others ask for, from any thread

    void setWindow(Surface surface, int width, int height) {
        handler.post(() -> {
            if (window != EGL14.EGL_NO_SURFACE) {
                use(nowhere);
                EGL14.eglDestroySurface(display, window);
                window = EGL14.EGL_NO_SURFACE;
            }
            if (surface != null) {
                window = surfaceFor(surface);
                windowWidth = width;
                windowHeight = height;
                check("window");
                again();
            }
        });
    }

    /** As setWindow(null), and only comes back when the window is no longer in use */
    void dropWindow() {
        setWindow(null, 0, 0);
        waitForAll();
    }

    /** A video of what is shown. null: no longer */
    void setFilm(Surface surface, int width, int height) {
        handler.post(() -> {
            if (film != EGL14.EGL_NO_SURFACE) {
                drawFilm(System.nanoTime(), true);
                use(nowhere);
                EGL14.eglDestroySurface(display, film);
                film = EGL14.EGL_NO_SURFACE;
            }
            if (surface != null) {
                film = surfaceFor(surface);
                filmed = filmedMiniature = Long.MIN_VALUE;
                for (CameraPicture one : pictures) { // (it begins now, not with those from before)
                    filmed = (one == null) ? filmed : Math.max(filmed, one.time);
                }
                filmWidth = width;
                filmHeight = height;
            }
        });
        if (surface == null) {
            waitForAll();
        }
    }

    /** The camera's next picture. It can be closed when this comes back. newTurn: how far it has to be turned to the right
     * to be upright */
    void cameraPicture(Image image, long time, int newTurn) {
        final Planes copy = free.poll();
        if (copy == null) { // (too slow just now: better the next one)
            missed.incrementAndGet();
            return;
        }
        copy.width = image.getWidth();
        copy.height = image.getHeight();
        copy.turn = newTurn;
        copy.time = time;
        final Image.Plane[] planes = image.getPlanes();
        for (int k = 0; k < 3; k++) {
            final ByteBuffer from = planes[k].getBuffer();
            copy.row[k] = planes[k].getRowStride();
            copy.pixel[k] = planes[k].getPixelStride();
            // (complete rows: the last one often ends earlier)
            final int size = copy.row[k] * ((k == 0) ? copy.height : copy.height / 2);
            if ((copy.data[k] == null) || (copy.data[k].capacity() < size)) {
                copy.data[k] = ByteBuffer.allocateDirect(size);
            }
            from.position(0);
            from.limit(Math.min(from.capacity(), size));
            copy.data[k].clear();
            copy.data[k].put(from);
            copy.data[k].clear();
        }
        handler.post(() -> {
            take(copy);
            free.offer(copy);
            draw();
        });
    }

    /**
     * Where the markers are in the picture of this time, and how they are painted over (Rims.mark). What's shown has none: who
     * wears the headset and holds this device has its screen in front of the headset's cameras, and they would take the markers
     * on it for real ones
     */
    void marks(long time, List<double[]> marks) {
        handler.post(() -> {
            final CameraPicture picture = pictureAt(time);
            if ((picture != null) && (picture.time == time)) {
                picture.marks = marks;
            }
            lastMarks = marks;
            draw();
        });
    }

    /**
     * From where the picture of this time was taken, as it's seen upright. null: nobody knows, and no miniature will come for it.
     * newMiddle: where the miniature is on the table, more or less (null: not known)
     */
    void place(long time, Camera camera, double[] newMiddle) {
        handler.post(() -> {
            final Camera known = (time < oldest) ? null : camera;
            final CameraPicture picture = pictureAt(time);
            if ((picture != null) && (picture.time == time)) {
                picture.looked = true;
                picture.camera = known;
            }
            if (known != null) {
                places[nextPlace].time = time;
                places[nextPlace].camera = known;
                nextPlace = (nextPlace + 1) % PLACES;
                // (else: where most cameras look, over the table)
                middle = (newMiddle != null) ? newMiddle
                                             : Algebra.minus(known.place, new double[] { 0.7 * known.turn[0][2], 0.7 * known.turn[1][2],
                                                                                         0.7 * known.turn[2][2] });
            }
            draw();
        });
    }

    /** Where a hand is in front of the miniature (Hands.Listener) */
    void hands(Hands.Answer its) {
        handler.post(() -> {
            final CameraPicture picture = pictureAt(its.time);
            if ((picture != null) && (picture.time == its.time)) {
                inFront.add(its, picture.textures, sensor());
                draw();
            }
        });
    }

    /** Where the decoder puts the headset's pictures, which are twice as wide as the miniature's: colors, then alpha */
    Surface videoSurface(int width, int height) {
        final Surface[] result = new Surface[1];
        handler.post(() -> {
            dropVideo();
            miniatureWidth = width;
            miniatureHeight = height;
            final int[] name = new int[1];
            GLES30.glGenTextures(1, name, 0);
            videoTexture = name[0];
            GLES30.glBindTexture(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, videoTexture);
            parameters(GLES11Ext.GL_TEXTURE_EXTERNAL_OES);
            for (int i = 0; i < MINIATURES; i++) {
                final Miniature one = miniatures[i] = new Miniature();
                one.texture = texture(GLES30.GL_RGBA8, width, height);
                one.frame = frame(one.texture);
            }
            video = new SurfaceTexture(videoTexture);
            video.setDefaultBufferSize(width * 2, height);
            video.setOnFrameAvailableListener(from -> takeVideo(from), handler);
            videoSurface = new Surface(video);
            result[0] = videoSurface;
        });
        waitForAll();
        return result[0];
    }

    void showMiniature(boolean on) {
        handler.post(() -> {
            if (show != on) {
                show = on;
                if (!on) {
                    dropMiniatures();
                }
            }
        });
    }

    /** From here on the pictures are another camera's */
    void newCamera() {
        handler.post(() -> {
            for (CameraPicture one : pictures) {
                if (one != null) {
                    one.time = Long.MIN_VALUE;
                }
            }
            lastMarks = null;
            drawnPicture = drawnMiniature = Long.MIN_VALUE;
            dropPlaces();
        });
    }

    /** The headset has moved the room's origin: what it has drawn until now is in a wrong place */
    void forgetMiniatures() {
        handler.post(() -> {
            oldest = System.nanoTime();
            for (CameraPicture one : pictures) {
                if (one != null) {
                    one.camera = null;
                }
            }
            dropPlaces();
        });
    }

    /** For how long the miniature has been in the picture (nanoseconds); 0: it isn't */
    long together() {
        final long now = System.nanoTime(), since = pairSince;
        return ((since == 0) || (now - lastPair > 1500 * MILLISECOND)) ? 0 : Math.max(now - since, 1);
    }

    /** For how long the miniature in the picture has been standing still, because no other one has come (nanoseconds). 0: it's not in
     * the picture now */
    long still() {
        final long now = System.nanoTime();
        return ((lastPair == 0) || (now - lastPair > BLINK)) ? 0 : Math.max(now - arrived, 1);
    }

    /** The picture as it is shown now, or as it was at this time (0: now), in the camera's size */
    void takePicture(boolean withMiniature, long time, PictureTaker newTaker) {
        handler.post(() -> {
            taker = newTaker;
            takerSince = System.nanoTime();
            takerWantsMiniature = withMiniature;
            takerTime = (time != 0) ? time : (drawnPicture != Long.MIN_VALUE) ? drawnPicture : takerSince;
            draw();
        });
    }

    void stop() {
        handler.post(() -> {
            dropVideo();
            use(EGL14.EGL_NO_SURFACE);
            for (EGLSurface one : new EGLSurface[] { window, film, nowhere }) {
                if (one != EGL14.EGL_NO_SURFACE) {
                    EGL14.eglDestroySurface(display, one);
                }
            }
            EGL14.eglDestroyContext(display, context);
            EGL14.eglReleaseThread();
            EGL14.eglTerminate(display);
            thread.quitSafely();
        });
    }

    private void waitForAll() {
        final Object done = new Object();
        final boolean[] is = new boolean[1];
        final boolean posted = handler.post(() -> {
            synchronized (done) {
                is[0] = true;
                done.notifyAll();
            }
        });
        synchronized (done) {
            final long until = System.nanoTime() + 2000 * MILLISECOND;
            while (posted && !is[0] && (System.nanoTime() < until)) {
                try {
                    done.wait(100);
                } catch (InterruptedException e) {
                    Thread.currentThread().interrupt();
                    return;
                }
            }
        }
    }

    // ---- in the thread

    private void check(String what) {
        final int gl = GLES30.glGetError(), egl = EGL14.eglGetError();
        if ((gl != GLES30.GL_NO_ERROR) || (egl != EGL14.EGL_SUCCESS)) {
            Log.e(TAG, what + ": OpenGL error " + Integer.toHexString(gl) + ", EGL " + Integer.toHexString(egl));
        }
    }

    private void begin() {
        display = EGL14.eglGetDisplay(EGL14.EGL_DEFAULT_DISPLAY);
        final int[] version = new int[2];
        EGL14.eglInitialize(display, version, 0, version, 1);
        final int[] wanted = { EGL14.EGL_RED_SIZE, 8, EGL14.EGL_GREEN_SIZE, 8, EGL14.EGL_BLUE_SIZE, 8,
                               EGL14.EGL_RENDERABLE_TYPE, EGLExt.EGL_OPENGL_ES3_BIT_KHR,
                               EGL14.EGL_SURFACE_TYPE, EGL14.EGL_WINDOW_BIT | EGL14.EGL_PBUFFER_BIT,
                               EGLExt.EGL_RECORDABLE_ANDROID, 1, EGL14.EGL_NONE };
        final EGLConfig[] configs = new EGLConfig[1];
        final int[] count = new int[1];
        EGL14.eglChooseConfig(display, wanted, 0, configs, 0, 1, count, 0);
        config = configs[0];
        context = EGL14.eglCreateContext(display, config, EGL14.EGL_NO_CONTEXT,
                                         new int[] { EGL14.EGL_CONTEXT_CLIENT_VERSION, 3, EGL14.EGL_NONE }, 0);
        nowhere = EGL14.eglCreatePbufferSurface(display, config,
                                                new int[] { EGL14.EGL_WIDTH, 1, EGL14.EGL_HEIGHT, 1, EGL14.EGL_NONE }, 0);
        use(nowhere);
        // "at" goes from the upper left of the picture (0, 0) to its lower right (1, 1). (up: 1 on a screen, whose first
        // row is the upper one for OpenGL's largest y, -1 where the upper row has to be the first one in the memory)
        final String corners = "#version 300 es\n"
            + "uniform float up;\n"
            + "out vec2 at;\n"
            + "void main() {\n"
            + "    at = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));\n"
            + "    gl_Position = vec4(at.x * 2.0 - 1.0, (1.0 - at.y * 2.0) * up, 0.0, 1.0);\n"
            + "}\n";
        // The headset's video: colors at the left, alpha at the right
        copy = program(corners, "#version 300 es\n"
            + "#extension GL_OES_EGL_image_external_essl3 : require\n"
            + "precision highp float;\n"
            + "uniform samplerExternalOES video;\n"
            + "uniform mat4 way;\n"
            + "uniform float edge;\n" // (so that the halves don't mix)
            + "in vec2 at;\n"
            + "out vec4 color;\n"
            + "void main() {\n"
            + "    float x = clamp(at.x, edge, 1.0 - edge) * 0.5;\n"
            + "    vec3 colors = texture(video, (way * vec4(x, 1.0 - at.y, 0.0, 1.0)).xy).rgb;\n"
            + "    vec3 cover = texture(video, (way * vec4(x + 0.5, 1.0 - at.y, 0.0, 1.0)).xy).rgb;\n"
            + "    color = vec4(colors, clamp((cover.g - 0.02) / 0.96, 0.0, 1.0));\n"
            + "}\n");
        // The camera's picture (JPEG's colors: BT.601 with the full range), and the miniature over it as the headset mixes
        // it with the player's room: as light. (Its colors are multiplied with the alpha, before that)
        compose = program(corners, "#version 300 es\n"
            + "precision highp float;\n"
            + "uniform sampler2D y, u, v, miniature;\n"
            + "uniform float strength;\n"
            + "uniform mat3 shift[2];\n" // from the upright picture to the miniature's (Shift)
            + "uniform vec3 upright;\n"
            + "uniform mat3 sensor;\n" // from the upright picture to the camera's own
            // The markers are painted over with the colors around them. From the camera's picture to the marker, where its
            // black square goes from -1 to 1, and back; how far it's painted over to the left, up, to the right and down, how
            // much of the colors comes from there, how soft the edge is, and how bright the table is and how much that varies
            + "uniform int marks;\n"
            + "uniform mat3 toMark[4], fromMark[4];\n"
            + "uniform vec4 rim[4], table[4];\n"
            + "uniform vec3 look[4];\n"
            + "in vec2 at;\n"
            + "out vec4 color;\n"
            + "vec3 light(vec3 c) {\n"
            + "    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c));\n"
            + "}\n"
            + "vec3 code(vec3 c) {\n"
            + "    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));\n"
            + "}\n"
            + InFront.SHARP
            + "vec3 seen(vec2 from) {\n"
            + "    float bright = textureLod(y, from, 0.0).r;\n"
            + "    vec2 uv = vec2(textureLod(u, from, 0.0).r, textureLod(v, from, 0.0).r) - 128.0 / 255.0;\n"
            + "    return clamp(vec3(bright + 1.402 * uv.y, bright - 0.344136 * uv.x - 0.714136 * uv.y,\n"
            + "                      bright + 1.772 * uv.x), 0.0, 1.0);\n"
            + "}\n"
            // The table's color at a point of the marker: from all four sides, the nearer the more. The farther away a side is, the
            // more of it it's the mean of. What doesn't look like the table (behind its edge, or on it) hardly counts.
            // (One loop for all of it: written out it's more than some devices can take)
            + "vec3 tableAt(int i, vec2 p, vec4 away) {\n"
            + "    vec2 least = -rim[i].xy - 0.06, most = rim[i].zw + 0.06;\n"
            + "    vec4 sum = vec4(0.0);\n"
            + "    for (int n = 0; n < 20; n++) {\n"
            + "        int side = n / 5;\n"
            + "        float along = float(n - side * 5 - 2) * away[side] * 0.3;\n"
            + "        vec2 q = (side == 0) ? vec2(least.x, p.y + along) : (side == 1) ? vec2(p.x + along, least.y)\n"
            + "            : (side == 2) ? vec2(most.x, p.y + along) : vec2(p.x + along, most.y);\n"
            + "        vec3 r = fromMark[i] * vec3(clamp(q, least, most), 1.0);\n"
            + "        vec3 c = seen(r.xy / max(r.z, 0.0001));\n"
            + "        float off = abs(dot(c, vec3(0.299, 0.587, 0.114)) - look[i].y);\n"
            + "        float alike = (look[i].y < 0.0) ? 1.0 : 1.001 - smoothstep(look[i].z, look[i].z * 2.0, off);\n"
            + "        sum += vec4(c, 1.0) * (alike * table[i][side] / (away[side] + 0.06));\n"
            + "    }\n"
            + "    return sum.rgb / max(sum.a, 0.000001);\n"
            + "}\n"
            + "void main() {\n"
            + "    vec2 from = (sensor * vec3(at, 1.0)).xy;\n"
            + "    vec3 room = seen(from);\n"
            + "    for (int i = 0; i < marks; i++) {\n"
            + "        vec3 q = toMark[i] * vec3(from, 1.0);\n"
            + "        vec2 p = q.xy / max(q.z, 0.0001);\n"
            + "        vec4 away = vec4(p.x + rim[i].x, p.y + rim[i].y, rim[i].z - p.x, rim[i].w - p.y);\n"
            + "        float inside = min(min(away.x, away.y), min(away.z, away.w));\n"
            + "        if ((q.z > 0.0) && (inside > 0.0)) {\n"
            + "            room = mix(room, tableAt(i, p, away), smoothstep(0.0, look[i].x, inside));\n"
            + "        }\n"
            + "    }\n"
            + "    vec3 p = vec3(at, 1.0), its = (dot(upright, p) > 0.0) ? shift[1] * p : shift[0] * p;\n"
            + "    vec2 on = its.xy / max(its.z, 0.0001), rest = min(on, 1.0 - on);\n"
            + "    vec4 m = texture(miniature, on);\n"
            + "    float cover = m.a * strength * step(0.0, its.z) * smoothstep(0.0, 0.01, min(rest.x, rest.y));\n"
            + "    if (cover > 0.0) {\n"
            + "        cover *= 1.0 - inFront(at, vec3(textureLod(y, from, 0.0).r, textureLod(u, from, 0.0).r, textureLod(v, from, 0.0).r));\n"
            + "    }\n"
            + "    vec3 there = clamp(m.rgb / max(m.a, 0.004), 0.0, 1.0);\n"
            + "    color = vec4((cover > 0.0) ? code(mix(light(room), light(there), cover)) : room, 1.0);\n"
            + "}\n");
        GLES30.glUseProgram(compose);
        final String[] names = { "y", "u", "v", "miniature" };
        for (int i = 0; i < names.length; i++) {
            GLES30.glUniform1i(GLES30.glGetUniformLocation(compose, names[i]), i);
        }
        final int[] vertices = new int[1];
        GLES30.glGenVertexArrays(1, vertices, 0);
        GLES30.glBindVertexArray(vertices[0]);
        inFront = new InFront(text -> program(corners, text));
        GLES30.glPixelStorei(GLES30.GL_UNPACK_ALIGNMENT, 1);
        check("start");
    }

    /** exact: they are those of this very picture, not of the one before */
    private void paintOver(List<double[]> marks, boolean exact) {
        final float[] to = new float[36], from = new float[36], rim = new float[16], table = new float[16], look = new float[12];
        // (the marker may have moved on a bit in the picture)
        final float more = exact ? 0 : 0.25f;
        int count = 0;
        for (double[] mark : (marks == null) ? new ArrayList<double[]>() : marks) {
            final double[][] way = (count < 4) ? Rims.way(mark) : null, back = (way == null) ? null : Algebra.inverse(way);
            if (back == null) {
                continue;
            }
            for (int i = 0; i < 3; i++) {
                for (int j = 0; j < 3; j++) { // (OpenGL has them column by column)
                    to[9 * count + 3 * j + i] = (float) back[i][j];
                    from[9 * count + 3 * j + i] = (float) way[i][j];
                }
            }
            for (int side = 0; side < 4; side++) {
                rim[4 * count + side] = (float) mark[8 + side] + more;
                table[4 * count + side] = (float) mark[12 + side];
            }
            for (int k = 0; k < 3; k++) {
                look[3 * count + k] = (float) mark[16 + k];
            }
            count++;
        }
        GLES30.glUniform1i(GLES30.glGetUniformLocation(compose, "marks"), count);
        if (count > 0) {
            GLES30.glUniformMatrix3fv(GLES30.glGetUniformLocation(compose, "toMark"), count, false, to, 0);
            GLES30.glUniformMatrix3fv(GLES30.glGetUniformLocation(compose, "fromMark"), count, false, from, 0);
            GLES30.glUniform4fv(GLES30.glGetUniformLocation(compose, "rim"), count, rim, 0);
            GLES30.glUniform4fv(GLES30.glGetUniformLocation(compose, "table"), count, table, 0);
            GLES30.glUniform3fv(GLES30.glGetUniformLocation(compose, "look"), count, look, 0);
        }
    }

    private static int program(String vertex, String fragment) {
        final int program = GLES30.glCreateProgram();
        final int[] kinds = { GLES30.GL_VERTEX_SHADER, GLES30.GL_FRAGMENT_SHADER };
        final String[] sources = { vertex, fragment };
        final int[] good = new int[1];
        for (int i = 0; i < 2; i++) {
            final int shader = GLES30.glCreateShader(kinds[i]);
            GLES30.glShaderSource(shader, sources[i]);
            GLES30.glCompileShader(shader);
            GLES30.glGetShaderiv(shader, GLES30.GL_COMPILE_STATUS, good, 0);
            if (good[0] == 0) {
                Log.e(TAG, "shader: " + GLES30.glGetShaderInfoLog(shader));
            }
            GLES30.glAttachShader(program, shader);
            GLES30.glDeleteShader(shader);
        }
        GLES30.glLinkProgram(program);
        return program;
    }

    private EGLSurface surfaceFor(Surface surface) {
        final EGLSurface result =
            EGL14.eglCreateWindowSurface(display, config, surface, new int[] { EGL14.EGL_NONE }, 0);
        return (result == null) ? EGL14.EGL_NO_SURFACE : result;
    }

    private void use(EGLSurface surface) {
        EGL14.eglMakeCurrent(display, surface, surface,
                             (surface == EGL14.EGL_NO_SURFACE) ? EGL14.EGL_NO_CONTEXT : context);
    }

    private static void parameters(int target) {
        GLES30.glTexParameteri(target, GLES30.GL_TEXTURE_MIN_FILTER, GLES30.GL_LINEAR);
        GLES30.glTexParameteri(target, GLES30.GL_TEXTURE_MAG_FILTER, GLES30.GL_LINEAR);
        GLES30.glTexParameteri(target, GLES30.GL_TEXTURE_WRAP_S, GLES30.GL_CLAMP_TO_EDGE);
        GLES30.glTexParameteri(target, GLES30.GL_TEXTURE_WRAP_T, GLES30.GL_CLAMP_TO_EDGE);
    }

    private static int texture(int format, int width, int height) {
        final int[] name = new int[1];
        GLES30.glGenTextures(1, name, 0);
        GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, name[0]);
        GLES30.glTexStorage2D(GLES30.GL_TEXTURE_2D, 1, format, width, height);
        parameters(GLES30.GL_TEXTURE_2D);
        return name[0];
    }

    private static int frame(int texture) {
        final int[] name = new int[1];
        GLES30.glGenFramebuffers(1, name, 0);
        GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, name[0]);
        GLES30.glFramebufferTexture2D(GLES30.GL_FRAMEBUFFER, GLES30.GL_COLOR_ATTACHMENT0, GLES30.GL_TEXTURE_2D, texture, 0);
        GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, 0);
        return name[0];
    }

    private void take(Planes from) {
        final int w = from.width, h = from.height;
        if ((w != cameraWidth) || (h != cameraHeight) || !java.util.Arrays.equals(from.pixel, cameraPixel)) {
            for (int i = 0; i < CAMERA_PICTURES; i++) {
                if (pictures[i] != null) {
                    GLES30.glDeleteTextures(3, pictures[i].textures, 0);
                }
                pictures[i] = new CameraPicture();
                pictures[i].textures[0] = texture(GLES30.GL_R8, w, h);
                for (int k = 1; k < 3; k++) {
                    pictures[i].textures[k] =
                        texture((from.pixel[k] == 2) ? GLES30.GL_RG8 : GLES30.GL_R8, w / 2, h / 2);
                }
            }
            cameraWidth = w;
            cameraHeight = h;
            System.arraycopy(from.pixel, 0, cameraPixel, 0, 3);
            check("textures for the camera");
            Log.i(TAG, "the camera's colors: " + from.pixel[1] + " bytes apart");
            inFrontTurn = -1;
        }
        turn = from.turn;
        if (turn != inFrontTurn) {
            inFrontTurn = turn;
            final boolean across = (turn % 180) == 0;
            inFront.begin(across ? w : h, across ? h : w);
        }
        final CameraPicture to = pictures[nextPicture];
        nextPicture = (nextPicture + 1) % CAMERA_PICTURES;
        GLES30.glActiveTexture(GLES30.GL_TEXTURE0);
        for (int k = 0; k < 3; k++) {
            // (U and V often lie between each other: then there are two of them in each pixel, and the first one counts)
            GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, to.textures[k]);
            GLES30.glPixelStorei(GLES30.GL_UNPACK_ROW_LENGTH, from.row[k] / from.pixel[k]);
            GLES30.glTexSubImage2D(GLES30.GL_TEXTURE_2D, 0, 0, 0, (k == 0) ? w : w / 2, (k == 0) ? h : h / 2,
                                   (from.pixel[k] == 2) ? GLES30.GL_RG : GLES30.GL_RED, GLES30.GL_UNSIGNED_BYTE,
                                   from.data[k]);
        }
        GLES30.glPixelStorei(GLES30.GL_UNPACK_ROW_LENGTH, 0);
        to.time = from.time;
        to.marks = null;
        to.looked = false;
        to.camera = null;
    }

    private void takeVideo(SurfaceTexture from) {
        if (from != video) {
            return; // (one that isn't in use any more)
        }
        video.updateTexImage();
        video.getTransformMatrix(videoWay);
        final Miniature to = miniatures[nextMiniature];
        nextMiniature = (nextMiniature + 1) % MINIATURES;
        GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, to.frame);
        GLES30.glViewport(0, 0, miniatureWidth, miniatureHeight);
        GLES30.glUseProgram(copy);
        GLES30.glActiveTexture(GLES30.GL_TEXTURE0);
        GLES30.glBindTexture(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, videoTexture);
        GLES30.glUniformMatrix4fv(GLES30.glGetUniformLocation(copy, "way"), 1, false, videoWay, 0);
        GLES30.glUniform1f(GLES30.glGetUniformLocation(copy, "edge"), 1.5f / miniatureWidth);
        GLES30.glUniform1f(GLES30.glGetUniformLocation(copy, "up"), -1);
        GLES30.glDrawArrays(GLES30.GL_TRIANGLE_STRIP, 0, 4);
        GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, 0);
        to.time = video.getTimestamp();
        to.camera = null;
        for (Place one : places) {
            to.camera = ((one.camera != null) && (Math.abs(one.time - to.time) < EXACT)) ? one.camera : to.camera;
        }
        if ((to.time < oldest) || (to.camera == null)) { // (for another room, or another camera of this tablet)
            to.time = Long.MIN_VALUE;
            return;
        }
        countMiniatures++;
        lastMiniature = Math.max(lastMiniature, to.time);
        arrived = System.nanoTime();
        draw();
    }

    private void dropMiniatures() {
        for (Miniature one : miniatures) {
            if (one != null) {
                one.time = Long.MIN_VALUE;
            }
        }
        lastMiniature = Long.MIN_VALUE;
    }

    /** Nobody knows any more from where the last pictures were taken: neither those here, nor those that the headset is at */
    private void dropPlaces() {
        for (Place one : places) {
            one.camera = null;
        }
        dropMiniatures();
    }

    private void dropVideo() {
        if (video == null) {
            return;
        }
        videoSurface.release();
        video.release();
        video = null;
        GLES30.glDeleteTextures(1, new int[] { videoTexture }, 0);
        for (int i = 0; i < MINIATURES; i++) {
            GLES30.glDeleteFramebuffers(1, new int[] { miniatures[i].frame }, 0);
            GLES30.glDeleteTextures(1, new int[] { miniatures[i].texture }, 0);
            miniatures[i] = null;
        }
        nextMiniature = 0;
    }

    /** Draws even if there's nothing new */
    private void again() {
        drawnPicture = drawnMiniature = Long.MIN_VALUE;
        draw();
    }

    private CameraPicture pictureAt(long time) {
        CameraPicture best = null;
        for (CameraPicture one : pictures) {
            if ((one != null) && (one.time != Long.MIN_VALUE) &&
                ((best == null) || (Math.abs(one.time - time) < Math.abs(best.time - time)))) {
                best = one;
            }
        }
        return best;
    }

    /** The miniature that was drawn for this very picture; null: it isn't there */
    private Miniature exact(CameraPicture picture) {
        final Miniature best = nearestTo(picture.time);
        return ((best != null) && (Math.abs(best.time - picture.time) < EXACT)) ? best : null;
    }

    /** Else the one that was drawn for the picture nearest to it, if that can be moved to where it belongs in this one */
    private Miniature nearest(CameraPicture picture) {
        final Miniature best = nearestTo(picture.time);
        return ((best != null) && (Math.abs(best.time - picture.time) < OLDEST) && (shift(picture, best) != null)) ? best : null;
    }

    private Miniature nearestTo(long time) {
        Miniature best = null;
        for (Miniature one : miniatures) {
            if ((one != null) && (one.time != Long.MIN_VALUE) &&
                ((best == null) || (Math.abs(one.time - time) < Math.abs(best.time - time)))) {
                best = one;
            }
        }
        return best;
    }

    private float[] shift(CameraPicture picture, Miniature miniature) {
        final boolean across = (turn % 180) == 0;
        return (picture.camera == null) ? null
                                        : Shift.way(miniature.camera, picture.camera, across ? cameraWidth : cameraHeight,
                                                    across ? cameraHeight : cameraWidth, middle);
    }

    private void draw() {
        final long now = System.nanoTime();
        drawFilm(now, false);
        drawPhoto(now);
        // On the screen: the newest picture of which it's known from where it was taken, with the last miniature. If that isn't
        // known at all: the newest one of which it's known where the markers are, unless that takes too long
        CameraPicture newest = null, looked = null, placed = null;
        for (CameraPicture one : pictures) {
            if ((one != null) && (one.time != Long.MIN_VALUE)) {
                newest = ((newest == null) || (one.time > newest.time)) ? one : newest;
                looked = (one.looked && ((looked == null) || (one.time > looked.time))) ? one : looked;
                placed = ((one.camera != null) && ((placed == null) || (one.time > placed.time))) ? one : placed;
            }
        }
        if (newest == null) {
            return;
        }
        final long patience = (show && (placed != null)) ? PATIENCE : 200 * MILLISECOND;
        CameraPicture picture = ((looked == null) || (newest.time - looked.time > patience)) ? newest : looked;
        Miniature miniature = null;
        if (show && (placed != null) && (picture.time - placed.time < BLINK)) {
            miniature = nearest(placed);
            picture = (miniature != null) ? placed : picture;
        }
        if ((picture.time < drawnPicture) && (drawnPicture - picture.time < 1000 * MILLISECOND)) {
            return; // (the next one is still on its way. And if it's far behind, that's another clock)
        }
        if (miniature != null) {
            pairSince = (pairSince == 0) ? now : pairSince;
            lastPair = now;
        } else if (now - lastPair > 2 * BLINK) {
            pairSince = 0;
        }
        final long miniatureTime = (miniature == null) ? 0 : miniature.time;
        // (the same picture once more, with another miniature: only when the camera has nothing new)
        if ((picture.time == drawnPicture) && ((miniatureTime == drawnMiniature) || (now - drawnSince < 60 * MILLISECOND))) {
            return;
        }
        drawnPicture = picture.time;
        drawnMiniature = miniatureTime;
        drawnSince = now;
        if (window != EGL14.EGL_NO_SURFACE) {
            use(window);
            draw(picture, miniature, windowWidth, windowHeight, 1);
            EGL14.eglSwapBuffers(display, window);
            use(nowhere);
        }
        count(picture, miniature, now);
    }

    /** The video gets the camera's pictures one after the other, each as soon as its own miniature is there. all: it's over, so
     * nothing is waited for any more */
    private void drawFilm(long now, boolean all) {
        while (film != EGL14.EGL_NO_SURFACE) {
            CameraPicture next = null;
            for (CameraPicture one : pictures) {
                next = ((one != null) && (one.time > filmed) && ((next == null) || (one.time < next.time))) ? one : next;
            }
            if (next == null) {
                return;
            }
            final boolean late = all || (now - next.time > PATIENCE);
            // (where the hands are is only worth to wait for while its own miniature is still there)
            if ((!next.looked || (show && inFront.isComing(next.time) && (now - next.time < HANDS_PATIENCE))) && !late) {
                return;
            }
            Miniature miniature = show ? exact(next) : null;
            final boolean own = miniature != null;
            if (show && !own && (next.camera != null)) {
                if (!late && (lastMiniature < next.time)) { // (they come in this order: if there's a later one, it was left out)
                    return;
                }
                miniature = nearest(next);
            }
            filmed = next.time;
            if (miniature != null) {
                filmedMiniature = next.time;
            } else if (show && (filmedMiniature != Long.MIN_VALUE) && (next.time - filmedMiniature < BLINK)) {
                continue;
            }
            use(film);
            draw(next, miniature, filmWidth, filmHeight, 1);
            EGLExt.eglPresentationTimeANDROID(display, film, next.time);
            EGL14.eglSwapBuffers(display, film);
            use(nowhere);
            countFilmed++;
            countExact += own ? 1 : 0;
        }
    }

    /** The photo that somebody waits for: the picture that's nearest to that moment and has its own miniature */
    private void drawPhoto(long now) {
        if (taker == null) {
            return;
        }
        final boolean late = now - takerSince > PATIENCE;
        CameraPicture picture = null;
        Miniature miniature = null;
        if (show && takerWantsMiniature) {
            if (!late && ((lastMiniature < takerTime - EXACT) || inFront.isComing(takerTime))) { // (it's still on its way)
                return;
            }
            for (CameraPicture one : pictures) {
                final Miniature its = ((one == null) || (one.time == Long.MIN_VALUE)) ? null : exact(one);
                if ((its != null) && ((picture == null) || (Math.abs(one.time - takerTime) < Math.abs(picture.time - takerTime)))) {
                    picture = one;
                    miniature = its;
                }
            }
            if ((picture == null) || (Math.abs(picture.time - takerTime) > 120 * MILLISECOND)) { // (some have been left out)
                final CameraPicture then = pictureAt(takerTime);
                final Miniature its = (then == null) ? null : nearest(then);
                picture = (its != null) ? then : picture;
                miniature = (its != null) ? its : miniature;
            }
        }
        if (picture == null) {
            picture = pictureAt(takerTime);
            if ((picture == null) || (!late && (!picture.looked || (picture.time < takerTime - 20 * MILLISECOND)))) {
                return;
            }
        }
        final PictureTaker to = taker;
        taker = null;
        to.onPicture(bitmap(picture, miniature));
    }

    private void count(CameraPicture picture, Miniature miniature, long began) {
        final long now = System.nanoTime();
        if ((miniature == null) || (now - countSince > 20000 * MILLISECOND)) { // (it begins again)
            countPictures = countMiniatures = countFilmed = countExact = 0;
            countSince = now;
            sumLate = sumApart = mostApart = sumWork = mostWork = sumHand = countHands = 0;
            missed.set(0);
            return;
        }
        final long apart = Math.abs(miniature.time - picture.time);
        countPictures++;
        sumLate += now - picture.time;
        sumApart += apart;
        mostApart = Math.max(mostApart, apart);
        sumWork += now - began;
        sumHand += handShown ? inFront.apart : 0;
        countHands += handShown ? 1 : 0;
        mostWork = Math.max(mostWork, now - began);
        if (now - countSince > 10000 * MILLISECOND) {
            final double seconds = (now - countSince) * 1e-9, each = 1e-6 / countPictures;
            Log.i(TAG, String.format(Locale.US, "Live: %.1f pictures a second, %.1f of the miniature; shown %.0f ms after it happened, "
                                                    + "the miniature %.0f ms older (%.0f at most); %.1f ms of work each (%.0f at most), "
                                                    + "%d left out%s%s",
                                     countPictures / seconds, countMiniatures / seconds, sumLate * each, sumApart * each,
                                     mostApart * 1e-6, sumWork * each, mostWork * 1e-6, missed.getAndSet(0),
                                     (countFilmed == 0) ? ""
                                                        : String.format(Locale.US, "; in the video %.1f a second, %d of %d with their own "
                                                                                       + "miniature", countFilmed / seconds, countExact, countFilmed),
                                     (countHands == 0) ? ""
                                                       : String.format(Locale.US, "; a hand in front in %d of %d, its outline %.0f ms apart",
                                                                       countHands, countPictures, sumHand * 1e-6 / countHands)));
            check("live");
            countPictures = countMiniatures = countFilmed = countExact = 0;
            countSince = now;
            sumLate = sumApart = mostApart = sumWork = mostWork = sumHand = countHands = 0;
        }
    }

    /** From the upright picture to the camera's own, as OpenGL wants it: column by column */
    private float[] sensor() {
        final float[] o = Upright.toSensor(turn, 0, 0), x = Upright.toSensor(turn, 1, 0), y = Upright.toSensor(turn, 0, 1);
        return new float[] { x[0] - o[0], x[1] - o[1], 0, y[0] - o[0], y[1] - o[1], 0, o[0], o[1], 1 };
    }

    private void draw(CameraPicture picture, Miniature miniature, int width, int height, float up) {
        // (first of all: it draws somewhere else)
        final int[] target = new int[1];
        GLES30.glGetIntegerv(GLES30.GL_FRAMEBUFFER_BINDING, target, 0);
        final boolean hand = handShown = (miniature != null) && inFront.find(picture.time, picture.textures, sensor());
        GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, target[0]);
        final boolean across = (turn % 180) == 0;
        final int w = across ? cameraWidth : cameraHeight, h = across ? cameraHeight : cameraWidth;
        final double scale = Math.min((double) width / w, (double) height / h);
        final int shownWidth = (int) Math.round(w * scale), shownHeight = (int) Math.round(h * scale);
        GLES30.glViewport(0, 0, width, height);
        GLES30.glClearColor(0, 0, 0, 1);
        GLES30.glClear(GLES30.GL_COLOR_BUFFER_BIT);
        GLES30.glViewport((width - shownWidth) / 2, (height - shownHeight) / 2, shownWidth, shownHeight);
        GLES30.glUseProgram(compose);
        for (int k = 0; k < 4; k++) {
            GLES30.glActiveTexture(GLES30.GL_TEXTURE0 + k);
            GLES30.glBindTexture(GLES30.GL_TEXTURE_2D,
                                 (k < 3) ? picture.textures[k] : (miniature == null) ? 0 : miniature.texture);
        }
        inFront.tell(compose, hand);
        GLES30.glUniformMatrix3fv(GLES30.glGetUniformLocation(compose, "sensor"), 1, false, sensor(), 0);
        paintOver((picture.marks != null) ? picture.marks : lastMarks, picture.marks != null);
        final float[] shift = (miniature == null) ? null : shift(picture, miniature);
        if (shift != null) {
            GLES30.glUniformMatrix3fv(GLES30.glGetUniformLocation(compose, "shift"), 2, false, shift, 0);
            GLES30.glUniform3f(GLES30.glGetUniformLocation(compose, "upright"), shift[18], shift[19], shift[20]);
        }
        GLES30.glUniform1f(GLES30.glGetUniformLocation(compose, "strength"), (shift == null) ? 0 : 1);
        GLES30.glUniform1f(GLES30.glGetUniformLocation(compose, "up"), up);
        GLES30.glDrawArrays(GLES30.GL_TRIANGLE_STRIP, 0, 4);
        GLES30.glActiveTexture(GLES30.GL_TEXTURE0);
    }

    private Bitmap bitmap(CameraPicture picture, Miniature miniature) {
        final boolean across = (turn % 180) == 0;
        final int w = across ? cameraWidth : cameraHeight, h = across ? cameraHeight : cameraWidth;
        final int texture = texture(GLES30.GL_RGBA8, w, h), frame = frame(texture);
        GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, frame);
        draw(picture, miniature, w, h, -1);
        final ByteBuffer pixels = ByteBuffer.allocateDirect(w * h * 4).order(ByteOrder.nativeOrder());
        GLES30.glPixelStorei(GLES30.GL_PACK_ALIGNMENT, 1);
        GLES30.glReadPixels(0, 0, w, h, GLES30.GL_RGBA, GLES30.GL_UNSIGNED_BYTE, pixels);
        GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, 0);
        GLES30.glDeleteFramebuffers(1, new int[] { frame }, 0);
        GLES30.glDeleteTextures(1, new int[] { texture }, 0);
        final Bitmap bitmap = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
        pixels.position(0);
        bitmap.copyPixelsFromBuffer(pixels);
        return bitmap;
    }
}
