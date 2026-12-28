package io.github.ariamokr.starship.view;

import android.content.Context;
import android.content.res.AssetFileDescriptor;
import android.media.Image;
import android.os.PowerManager;
import android.util.Log;

import io.github.ariamokr.starship.markers.Algebra;
import io.github.ariamokr.starship.markers.Camera;

import org.tensorflow.lite.Interpreter;
import org.tensorflow.lite.gpu.GpuDelegate;

import java.io.FileInputStream;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.FloatBuffer;
import java.nio.MappedByteBuffer;
import java.nio.channels.FileChannel;
import java.util.Arrays;
import java.util.Locale;

/**
 * Finds hands in the camera's pictures, so that they can be painted in front of the miniature (InFront). Google's model for people
 * (MediaPipe's "selfie multiclass") says for each of 256 x 256 points of a picture whether that's skin. It takes longer than the
 * camera takes for its next picture, so it only gets some of them. The pictures stay in this process.
 * Not every hand belongs in front: one that's farther away than the player's ship is behind the miniature. Where the ship, the
 * controllers and the headset are, the game says (LiveLink.h, BODY). A hand that's none of these is one that reaches in.
 */
final class Hands {
    interface Listener {
        /** The model is about to be started for the first time: from now on it runs. (In a thread of its own, as the other ones) */
        void onHandsBegin();

        void onHands(Answer its);

        /** The model doesn't work here */
        void onHandsLost(String why);
    }

    static final int SIZE = 256;

    /** Where there's a hand in front of the miniature, in the picture of this time */
    static final class Answer {
        final long time;
        // SIZE x SIZE points of the picture as it's seen upright, from its upper left (255: surely a hand). null: there's none
        byte[] cover;
        // All of it is between these: left, above, right, below (from 0 to 1)
        final float[] within = { 1, 1, 0, 0 };
        // How fast it moves to the right and down: so many pictures wide and high a second (0: also when it's not known)
        float right, down;

        Answer(long time) {
            this.time = time;
        }
    }

    /** The model, in the app's assets (build.gradle gets it) */
    static final String MODEL = "selfie_multiclass_256x256.tflite";

    private static final String TAG = "StarshipView";
    private static final int ALL = SIZE * SIZE, KINDS = 6;
    private static final long MILLISECOND = 1000000L, NONE = Long.MIN_VALUE;
    // Smaller spots than this (points) are mistakes
    private static final int LEAST = 60;
    // Without a hand for so long it looks less often: four times a second
    private static final long CALM = 3000 * MILLISECOND, SELDOM = 250 * MILLISECOND;

    private final Context context;
    private final Listener listener;
    private final Thread thread;
    private volatile boolean stop, waiting;
    private boolean wanted;          // (these two: guarded by this)
    private long pictureTime = NONE;

    private final ByteBuffer input = room(3), output = room(KINDS);
    private final float[] line = new float[3 * SIZE], answer = new float[ALL * KINDS];
    private final Skin finder = new Skin();
    // Where a picture's points lie in its planes: brightness, and the colors
    private final int[] atBright = new int[ALL], atColor = new int[ALL];
    private int[] mapped = new int[0]; // for pictures of this kind
    // The model's picture as the camera has given it (brightness and colors), and the one before
    private byte[] colors = new byte[3 * ALL], before = new byte[3 * ALL];
    private long beforeTime = NONE;

    /** What the game says about who is where in the room (meters). null: it doesn't know */
    private static final class Body {
        long time;
        double[] ship;
        final double[][] parts = new double[3][]; // the head, and the controllers
    }
    private static final double[] REACH = { 0.24, 0.13, 0.13 }; // so far around them there's still skin of theirs
    private static final long STILL = 700 * MILLISECOND;
    // The last ones: a picture is older than what the game says when the model has finished with it. (Guarded by itself)
    private final Body[] bodies = new Body[24];
    private int nextBody;

    // From where the last pictures were taken
    private final long[] times = new long[60];
    private final Camera[] cameras = new Camera[60];
    private int nextPlace;

    // For the log
    private int count, some, front, byPlace, byEdge, bySize;
    private long since, spent, late;

    Hands(Context context, Listener listener) {
        this.context = context.getApplicationContext();
        this.listener = listener;
        thread = new Thread(this::run, "hands");
        thread.setPriority(Thread.NORM_PRIORITY - 1);
        thread.start();
    }

    private static ByteBuffer room(int numbers) {
        return ByteBuffer.allocateDirect(4 * ALL * numbers).order(ByteOrder.nativeOrder());
    }

    void stop() {
        stop = true;
        thread.interrupt();
    }

    /** Only while there's a miniature that a hand could be in front of */
    void want(boolean on) {
        synchronized (this) {
            if (wanted != on) {
                wanted = on;
                notifyAll();
            }
        }
    }

    /** The camera's next picture, in its thread. (Nearly always there's nothing to do) turn: how far it has to be turned to the
     * right to be upright */
    void picture(Image image, long time, int turn) {
        if (!waiting) {
            return;
        }
        synchronized (this) {
            if (waiting) {
                fill(image, turn);
                pictureTime = time;
                waiting = false;
                notifyAll();
            }
        }
    }

    /** From where the picture of this time was taken, as it's seen upright (null: not known) */
    void place(Camera camera, long time) {
        synchronized (times) {
            times[nextPlace] = time;
            cameras[nextPlace] = camera;
            nextPlace = (nextPlace + 1) % times.length;
        }
    }

    /** ship, head, left, right: where they are in the room; null: not known */
    void body(double[] ship, double[] head, double[] left, double[] right) {
        final Body now = new Body();
        now.time = System.nanoTime();
        now.ship = ship;
        now.parts[0] = head;
        now.parts[1] = left;
        now.parts[2] = right;
        synchronized (bodies) {
            bodies[nextBody] = now;
            nextBody = (nextBody + 1) % bodies.length;
        }
    }

    /** Who was where at this time, between what the game said before and after that */
    private Body bodyAt(long time) {
        Body before = null, after = null;
        synchronized (bodies) {
            for (Body one : bodies) {
                if ((one == null) || (Math.abs(one.time - time) > 1000 * MILLISECOND)) {
                    continue; // (a game that says nothing any more: nobody knows)
                }
                if (one.time <= time) {
                    before = ((before == null) || (one.time > before.time)) ? one : before;
                } else {
                    after = ((after == null) || (one.time < after.time)) ? one : after;
                }
            }
        }
        if ((before == null) || (after == null)) {
            return (before != null) ? before : (after != null) ? after : new Body();
        }
        final double part = (double) (time - before.time) / (after.time - before.time);
        final Body now = new Body();
        now.ship = between(before.ship, after.ship, part);
        for (int k = 0; k < now.parts.length; k++) {
            now.parts[k] = between(before.parts[k], after.parts[k], part);
        }
        return now;
    }

    /** Whether this controller lies somewhere: in a hand it's never so still. (Whoever reaches for a ship often puts them down beside
     * it, and then it's not their distance that counts) */
    private boolean lies(int part, double[] place, long time) {
        double moved = 0;
        long first = Long.MAX_VALUE, last = Long.MIN_VALUE;
        synchronized (bodies) {
            for (Body one : bodies) {
                if ((one != null) && (one.parts[part] != null) && (Math.abs(one.time - time) < STILL)) {
                    moved = Math.max(moved, Algebra.far(one.parts[part], place));
                    first = Math.min(first, one.time);
                    last = Math.max(last, one.time);
                }
            }
        }
        return (last - first > STILL * 3 / 4) && (moved < 0.008);
    }

    private static double[] between(double[] a, double[] b, double part) {
        return (a == null) ? b : (b == null) ? a : Algebra.plus(Algebra.times(a, 1 - part), Algebra.times(b, part));
    }

    private void run() {
        Engine engine = null;
        try {
            long lastHand = System.nanoTime();
            since = System.nanoTime();
            while (!stop) {
                synchronized (this) {
                    while (!wanted) {
                        wait();
                    }
                }
                if (engine == null) {
                    listener.onHandsBegin();
                    engine = new Engine();
                }
                final long time;
                synchronized (this) {
                    pictureTime = NONE;
                    waiting = true;
                    for (int i = 0; (i < 10) && (pictureTime == NONE); i++) {
                        wait(100);
                    }
                    waiting = false;
                    time = pictureTime;
                }
                if (time == NONE) {
                    continue;
                }
                final long began = System.nanoTime();
                engine.run();
                final Answer its = look(time);
                final long now = System.nanoTime(), took = now - began;
                listener.onHands(its);
                lastHand = (its.cover != null) ? now : lastHand;
                final byte[] last = colors;
                colors = before;
                before = last;
                beforeTime = time;
                spent += took;
                late += now - time;
                log(engine);
                // (the others need the graphics chip, too)
                final long pause = (now - lastHand > CALM) ? Math.max(SELDOM - took, took / 2) : took / 3;
                Thread.sleep(Math.max(1, pause / MILLISECOND));
            }
        } catch (InterruptedException e) {
            // (that's how it ends)
        } catch (IOException | RuntimeException | LinkageError e) {
            if (!stop) {
                Log.w(TAG, "Hands: the model doesn't work here", e);
                listener.onHandsLost(e.getClass().getSimpleName() + ": " + e.getMessage());
            }
        } finally {
            if (engine != null) {
                engine.close();
            }
        }
    }

    private void log(Engine engine) {
        count++;
        final long now = System.nanoTime();
        if (now - since > 10000 * MILLISECOND) {
            final int heat = context.getSystemService(PowerManager.class).getCurrentThermalStatus();
            Log.i(TAG, String.format(Locale.US,
                                     "Hands: %.1f pictures a second, %.0f ms each on the %s, known %.0f ms after they were taken; "
                                         + "skin in %d of %d, in front in %d (decided by the head or a controller %d times, the "
                                         + "picture's edge %d, its size %d); the device's heat: %d of 6",
                                     count * 1e9 / (now - since), spent * 1e-6 / count, engine.where, late * 1e-6 / count,
                                     some, count, front, byPlace, byEdge, bySize, heat));
            since = now;
            spent = late = 0;
            count = some = front = byPlace = byEdge = bySize = 0;
        }
    }

    // ---- the model

    /** On the graphics chip if it can do that, else on the processor */
    private final class Engine {
        String where = "graphics chip";
        private final MappedByteBuffer model;
        private Interpreter interpreter;
        private GpuDelegate gpu;
        private boolean checked;

        Engine() throws IOException {
            final long began = System.nanoTime();
            try (AssetFileDescriptor file = context.getAssets().openFd(MODEL);
                 FileInputStream in = new FileInputStream(file.getFileDescriptor())) {
                model = in.getChannel().map(FileChannel.MapMode.READ_ONLY, file.getStartOffset(), file.getDeclaredLength());
            }
            try {
                final GpuDelegate.Options how = new GpuDelegate.Options();
                how.setPrecisionLossAllowed(true);
                how.setInferencePreference(GpuDelegate.Options.INFERENCE_PREFERENCE_SUSTAINED_SPEED);
                how.setSerializationParams(context.getCodeCacheDir().getAbsolutePath(), "hands"); // (the next start is quicker)
                gpu = new GpuDelegate(how);
                interpreter = new Interpreter(model, new Interpreter.Options().addDelegate(gpu));
            } catch (RuntimeException | LinkageError e) {
                Log.i(TAG, "Hands: not on the graphics chip: " + e.getMessage());
                onProcessor();
            }
            Log.i(TAG, "Hands: the model is ready in " + (System.nanoTime() - began) / MILLISECOND + " ms, on the " + where);
        }

        private void onProcessor() {
            closeGpu();
            interpreter = processor();
            where = "processor";
            checked = true;
        }

        private Interpreter processor() {
            return new Interpreter(model, new Interpreter.Options().setNumThreads(4));
        }

        void run() {
            try {
                run(interpreter);
            } catch (RuntimeException e) {
                if (gpu == null) {
                    throw e;
                }
                Log.i(TAG, "Hands: the graphics chip has given up: " + e.getMessage());
                onProcessor();
                run(interpreter);
            }
            if (!checked) { // (some chips calculate it wrongly: once, the processor does the same)
                checked = true;
                final float[] its = answer.clone();
                final Interpreter sure = processor();
                run(sure);
                sure.close();
                final double apart = Skin.apart(its, answer);
                Log.i(TAG, String.format(Locale.US, "Hands: graphics chip and processor differ by %.4f", apart));
                if (!(apart < 0.03)) {
                    onProcessor();
                }
            }
        }

        private void run(Interpreter one) {
            input.rewind();
            output.rewind();
            one.run(input, output);
            output.rewind();
            output.asFloatBuffer().get(answer);
        }

        private void closeGpu() {
            if (interpreter != null) {
                interpreter.close();
                interpreter = null;
            }
            if (gpu != null) {
                gpu.close();
                gpu = null;
            }
        }

        void close() {
            closeGpu();
        }
    }

    // ---- the picture, as the model wants it: red, green, blue, from -1 to 1

    private void fill(Image image, int turn) {
        final Image.Plane[] planes = image.getPlanes();
        final int width = image.getWidth(), height = image.getHeight();
        final int[] kind = { width, height, turn, planes[0].getRowStride(), planes[0].getPixelStride(), planes[1].getRowStride(),
                             planes[1].getPixelStride() };
        if (!Arrays.equals(kind, mapped)) {
            mapped = kind;
            for (int i = 0; i < ALL; i++) {
                final float[] at = Upright.toSensor(turn, (i % SIZE + 0.5f) / SIZE, (i / SIZE + 0.5f) / SIZE);
                final int x = Math.min((int) (at[0] * width), width - 1), y = Math.min((int) (at[1] * height), height - 1);
                atBright[i] = y * kind[3] + x * kind[4];
                atColor[i] = y / 2 * kind[5] + x / 2 * kind[6];
            }
        }
        final ByteBuffer bright = planes[0].getBuffer(), blue = planes[1].getBuffer(), red = planes[2].getBuffer();
        input.rewind();
        final FloatBuffer to = input.asFloatBuffer();
        for (int y = 0; y < SIZE; y++) {
            for (int x = 0; x < SIZE; x++) {
                final int i = y * SIZE + x;
                colors[3 * i] = bright.get(atBright[i]);
                colors[3 * i + 1] = blue.get(atColor[i]);
                colors[3 * i + 2] = red.get(atColor[i]);
                final float light = colors[3 * i] & 255, u = (colors[3 * i + 1] & 255) - 128f, v = (colors[3 * i + 2] & 255) - 128f;
                line[3 * x] = scaled(light + 1.402f * v);
                line[3 * x + 1] = scaled(light - 0.344136f * u - 0.714136f * v);
                line[3 * x + 2] = scaled(light + 1.772f * u);
            }
            to.put(line);
        }
    }

    private static float scaled(float value) {
        return Math.max(0, Math.min(255, value)) / 127.5f - 1;
    }

    // ---- what it has found

    private final int[] spot = new int[ALL], queue = new int[ALL];

    /** The hands that belong in front */
    private Answer look(long time) {
        finder.find(answer, colors);
        final float[] skin = finder.skin;
        Camera camera = null;
        synchronized (times) {
            for (int i = 0; i < times.length; i++) {
                camera = (times[i] == time) ? cameras[i] : camera;
            }
        }
        final Body now = bodyAt(time);
        final byte[] cover = new byte[ALL];
        Arrays.fill(spot, 0);
        boolean any = false, inFront = false;
        for (int from = 0, number = 0; from < ALL; from++) {
            if ((skin[from] < Skin.SOME) || (spot[from] != 0)) {
                continue;
            }
            // All of this spot: what hangs together with it
            number++;
            int size = 1;
            queue[0] = from;
            spot[from] = number;
            for (int k = 0; k < size; k++) {
                final int i = queue[k], x = i % SIZE;
                size = add(i - 1, x > 0, number, size);
                size = add(i + 1, x < SIZE - 1, number, size);
                size = add(i - SIZE, i >= SIZE, number, size);
                size = add(i + SIZE, i < ALL - SIZE, number, size);
            }
            if (size < LEAST) {
                continue;
            }
            any = true;
            if (isInFront(size, camera, now, time)) {
                inFront = true;
                for (int k = 0; k < size; k++) {
                    cover[queue[k]] = (byte) Math.round(255 * Math.min(1, skin[queue[k]]));
                }
            }
        }
        some += any ? 1 : 0;
        front += inFront ? 1 : 0;
        final Answer its = new Answer(time);
        if (inFront) {
            its.cover = cover;
            for (int i = 0; i < ALL; i++) {
                if (cover[i] != 0) {
                    its.within[0] = Math.min(its.within[0], (float) (i % SIZE) / SIZE);
                    its.within[1] = Math.min(its.within[1], (float) (i / SIZE) / SIZE);
                    its.within[2] = Math.max(its.within[2], (i % SIZE + 1f) / SIZE);
                    its.within[3] = Math.max(its.within[3], (i / SIZE + 1f) / SIZE);
                }
            }
            follow(its);
        }
        return its;
    }

    /** How fast the hand moves: where was it in the picture before? */
    private void follow(Answer its) {
        final long since = its.time - beforeTime;
        if ((beforeTime == NONE) || (since <= 0) || (since > 400 * MILLISECOND)) {
            return;
        }
        // Some hundred of its points are enough
        int all = 0;
        for (byte one : its.cover) {
            all += ((one & 255) > SURE) ? 1 : 0;
        }
        final int step = Math.max(2, (int) Math.ceil(Math.sqrt(all / 400.0)));
        int count = 0;
        for (int y = step / 2; y < SIZE; y += step) {
            for (int x = step / 2; x < SIZE; x += step) {
                if ((its.cover[y * SIZE + x] & 255) > SURE) {
                    queue[count++] = y * SIZE + x;
                }
            }
        }
        if (count < 12) {
            return;
        }
        // Everywhere up to a fifth of the picture away, and then closely around the best place
        double best = Double.MAX_VALUE;
        int bestX = 0, bestY = 0;
        for (int apart = 4, reach = 12; apart > 0; apart /= 2, reach = 1) {
            final int fromX = bestX, fromY = bestY;
            for (int k = 0; k < (2 * reach + 1) * (2 * reach + 1); k++) {
                final int x = fromX + (k % (2 * reach + 1) - reach) * apart, y = fromY + (k / (2 * reach + 1) - reach) * apart;
                final double off = differs(count, x, y);
                if (off < best) {
                    best = off;
                    bestX = x;
                    bestY = y;
                }
            }
        }
        if (best < UNLIKE) {
            its.right = (float) (bestX * 1e9 / since / SIZE);
            its.down = (float) (bestY * 1e9 / since / SIZE);
        }
    }

    // From this on (0 to 255) it's surely a hand. And pictures of a hand that differ by so much aren't of the same one
    private static final int SURE = 150, UNLIKE = 45;

    /** How much the hand's points (in the queue) differ from those in the picture before that are so far to the left and above. (A
     * little more if that's far) */
    private double differs(int count, int x, int y) {
        int sum = 0, there = 0;
        for (int k = 0; k < count; k++) {
            final int i = queue[k], atX = i % SIZE - x, atY = i / SIZE - y;
            if ((atX < 0) || (atX >= SIZE) || (atY < 0) || (atY >= SIZE)) {
                continue;
            }
            final int a = 3 * i, b = 3 * (atY * SIZE + atX);
            // (colors count more than brightness, as in InFront)
            sum += Math.min(900, 10 * Math.abs((colors[a] & 255) - (before[b] & 255)) +
                                 16 * (Math.abs((colors[a + 1] & 255) - (before[b + 1] & 255)) +
                                       Math.abs((colors[a + 2] & 255) - (before[b + 2] & 255))));
            there++;
        }
        return (2 * there < count) ? Double.MAX_VALUE : 0.1 * sum / there + 0.15 * Math.hypot(x, y);
    }

    private int add(int i, boolean there, int number, int size) {
        if (there && (finder.skin[i] >= Skin.SOME) && (spot[i] == 0)) {
            spot[i] = number;
            queue[size] = i;
            return size + 1;
        }
        return size;
    }

    /** The spot in the queue. camera: from where it's seen */
    private boolean isInFront(int size, Camera camera, Body now, long time) {
        if (camera == null) {
            return true;
        }
        final double width = 2 * camera.middleX, height = 2 * camera.middleY;
        final double ship = (now.ship == null) ? 0.7 : Algebra.far(now.ship, camera.place);
        // Is it the skin of somebody of whom it's known where they are? The nearest one of these, measured by how far that reaches
        double best = 1, far = 0;
        final double[] at = new double[2];
        for (int k = 0; k < now.parts.length; k++) {
            if ((now.parts[k] == null) || !camera.pixel(now.parts[k], at, 0) || ((k > 0) && lies(k, now.parts[k], time))) {
                continue;
            }
            final double away = Algebra.far(now.parts[k], camera.place), reach = camera.focal * REACH[k] / Math.max(away, 0.05);
            double nearest = 1e9;
            for (int i = 0; i < size; i += 3) {
                final double x = (queue[i] % SIZE + 0.5) / SIZE * width - at[0], y = (queue[i] / SIZE + 0.5) / SIZE * height - at[1];
                nearest = Math.min(nearest, x * x + y * y);
            }
            if (Math.sqrt(nearest) / reach < best) {
                best = Math.sqrt(nearest) / reach;
                far = away;
            }
        }
        if (best < 1) {
            byPlace++;
            return far < ship + 0.08; // (touching it counts)
        }
        // Somebody else's, or a hand without a controller. All of a hand is about as large as a disk of 10 cm, and a face of 20. If a
        // hand is cut off by the picture's edge, nobody knows: it reaches in
        int faces = 0;
        for (int i = 0; i < size; i++) {
            faces += finder.face[queue[i]] ? 1 : 0;
        }
        final boolean face = 2 * faces > size;
        for (int i = 0; !face && (i < size); i++) {
            final int x = queue[i] % SIZE, y = queue[i] / SIZE;
            if ((x == 0) || (y == 0) || (x == SIZE - 1) || (y == SIZE - 1)) {
                byEdge++;
                return true;
            }
        }
        bySize++;
        final double radius = Math.sqrt(size * (width / SIZE) * (height / SIZE) / Math.PI);
        return camera.focal * (face ? 0.1 : 0.05) / radius < ship + 0.5;
    }
}
