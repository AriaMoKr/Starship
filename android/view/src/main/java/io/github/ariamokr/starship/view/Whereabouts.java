package io.github.ariamokr.starship.view;

import android.media.Image;
import android.util.Log;

import io.github.ariamokr.starship.markers.Algebra;
import io.github.ariamokr.starship.markers.Camera;
import io.github.ariamokr.starship.markers.Markers;
import io.github.ariamokr.starship.markers.Table;
import io.github.ariamokr.starship.markers.Tracker;

import java.nio.ByteBuffer;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.RejectedExecutionException;
import java.util.concurrent.atomic.AtomicBoolean;

/**
 * Works out where this tablet's camera is in the player's room, for each of its pictures: it follows the markers (Tracker),
 * and the headset tells where those are (Table). If the tablet has an AR service, that tells how the camera has moved in
 * between (ArFeed). All places in pictures are for the upright one, as it's on the screen.
 */
final class Whereabouts {
    interface Listener {
        /** Where the markers are in this picture, and how to paint them over (Rims.mark), as shares of the sensor's width and
         * height. Before onPlace, in the same thread */
        void onMarks(List<double[]> marks, long time);

        /** Where the camera was at this picture; null: not known. One after the other, in a thread of its own */
        void onPlace(Camera camera, long time);
    }

    /** A picture's bright part, on its way */
    private static final class Picture {
        byte[] gray = new byte[0];
        int width, height, row;
        long time, arrived;
        boolean skip; // nothing has moved: it's where it was
    }

    /** What the AR service said to a picture */
    private static final class Word {
        final long time;
        final Tracker.Guide guide; // null: it didn't know
        final double[] lens;

        Word(long time, Tracker.Guide guide, double[] lens) {
            this.time = time;
            this.guide = guide;
            this.lens = lens;
        }
    }

    /** Looks for markers everywhere in a picture, beside the rest: that takes too long to do it in between */
    private static final class Everywhere implements Tracker.Search {
        private final ExecutorService thread = Executors.newSingleThreadExecutor(work -> {
            final Thread one = new Thread(work, "everywhere");
            one.setPriority(Thread.NORM_PRIORITY - 1);
            return one;
        });
        private final Markers finder = new Markers();
        private byte[] copy = new byte[0];
        private volatile List<Markers.Found> found;

        @Override
        public void begin(byte[] gray, int width, int height, int rowLength, boolean small) {
            final int size = Math.min(rowLength * height, gray.length);
            if (copy.length < size) {
                copy = new byte[size];
            }
            System.arraycopy(gray, 0, copy, 0, size);
            found = null;
            perform(thread, () -> {
                List<Markers.Found> all = new ArrayList<>();
                try {
                    finder.picture(copy, width, height, rowLength);
                    all = finder.find(small);
                } finally {
                    found = all; // (else the tracker would wait for it forever)
                }
            });
        }

        @Override
        public List<Markers.Found> take() {
            final List<Markers.Found> all = found;
            found = null;
            return all;
        }

        void stop() {
            thread.shutdownNow();
        }
    }

    private static final String TAG = "StarshipView";
    private static final int COUNT = Markers.CODES.length;

    private final Listener listener;
    private final Motion motion;
    private static final int PICTURES = 7; // on their way at most
    private final ArrayBlockingQueue<Picture> free = new ArrayBlockingQueue<>(PICTURES),
                                              full = new ArrayBlockingQueue<>(PICTURES);
    private final Thread thread = new Thread(this::run, "whereabouts");
    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private final AtomicBoolean working = new AtomicBoolean();
    private final Table table = new Table();
    private volatile boolean stop;

    // The camera that's in use
    private Tracker tracker;
    private Everywhere everywhere;
    private double[][] axes;
    private final Rims rims = new Rims();
    private int turn, stillFor;
    private List<double[]> marks = new ArrayList<>();
    private volatile Feed feed;

    // For those who ask
    private volatile List<double[]> outlines = new ArrayList<>();
    private volatile boolean[] seenHere = new boolean[COUNT], seenThere = new boolean[COUNT];
    private volatile boolean placed, strange;
    // Another number each time that the headset's room is another one: now, what the table knows, and the tracker
    private volatile int room, tableRoom;
    private int trackerRoom;
    private static final long USEFUL = 20000000000L;
    private volatile long news = System.nanoTime(); // the last time that the headset has seen something new
    private long lastTime;
    // The AR service. Its word on a picture comes a bit later than that, so a picture waits for it, but not for long: PATIENCE.
    // And not at all when it has said nothing for a while
    private static final long PATIENCE = 150000000L, SILENT = 300000000L, SAME = 3000000L, NEAR = 110000000L;
    private final ArrayDeque<Word> words = new ArrayDeque<>();
    private long lastWord;
    private double focal; // that it said first
    // For the log. (led: with the service's word, paired: with one on this very picture)
    private int count, found, led, paired;
    private long since = System.nanoTime(), spent, waited;

    Whereabouts(Motion motion, Listener listener) {
        this.motion = motion;
        this.listener = listener;
        while (free.offer(new Picture())) {
        }
        thread.start();
    }

    void stop() {
        stop = true;
        thread.interrupt(); // (that stops the search, too)
        worker.shutdownNow();
    }

    /** Another camera, or it's turned */
    void use(Feed newFeed) {
        feed = newFeed;
        synchronized (words) {
            words.clear();
            lastWord = 0;
        }
    }

    /** Where the AR service had the camera at the picture of this time (null: it doesn't know), and how it sees */
    void guide(Tracker.Guide guide, double[] lens, long time) {
        synchronized (words) {
            words.add(new Word(time, guide, lens));
            while (words.size() > 30) {
                words.removeFirst();
            }
            lastWord = System.nanoTime();
            words.notifyAll();
        }
    }

    /** What it said to this picture; null: nothing */
    private Word word(Picture picture) throws InterruptedException {
        synchronized (words) {
            for (;;) {
                Word before = null, after = null;
                for (Word one : words) {
                    if (Math.abs(one.time - picture.time) < SAME) {
                        return one;
                    }
                    if (one.time < picture.time) {
                        before = ((before == null) || (one.time > before.time)) ? one : before;
                    } else {
                        after = ((after == null) || (one.time < after.time)) ? one : after;
                    }
                }
                if (after != null) { // it has left this one out: so in between
                    final boolean both = (before != null) && (before.guide != null) && (after.guide != null) &&
                                         (before.guide.world == after.guide.world) && (after.time - before.time < NEAR);
                    return !both ? null
                                 : new Word(picture.time,
                                            Tracker.between(before.guide, after.guide, (double) (picture.time - before.time) /
                                                                                           (after.time - before.time)),
                                            after.lens);
                }
                final long now = System.nanoTime();
                if ((now - lastWord > SILENT) || (now - picture.arrived > PATIENCE)) {
                    return null;
                }
                words.wait(10);
            }
        }
    }

    /** The camera's next picture. It can be closed when this comes back */
    void picture(Image image, long time) {
        final Picture copy = free.poll();
        if (copy == null) {
            return; // (still busy with those before)
        }
        final Image.Plane plane = image.getPlanes()[0];
        final ByteBuffer from = plane.getBuffer();
        copy.width = image.getWidth();
        copy.height = image.getHeight();
        copy.row = plane.getRowStride();
        copy.time = time;
        copy.arrived = System.nanoTime();
        // (standing still, now and then a look is enough)
        stillFor = motion.still() ? stillFor + 1 : 0;
        copy.skip = (stillFor > 60) && (stillFor % 5 != 0);
        if (!copy.skip) {
            final int size = copy.row * copy.height;
            if (copy.gray.length < size) {
                copy.gray = new byte[size];
            }
            from.position(0);
            from.get(copy.gray, 0, Math.min(from.remaining(), size));
        }
        full.offer(copy);
    }

    /** What the headset's own cameras have seen */
    void seen(Table.View view) {
        final boolean[] all = seenThere.clone();
        for (int i = 0; i < COUNT; i++) {
            all[i] |= view.corners[i] != null;
        }
        seenThere = all;
        work(() -> {
            if (table.add(view)) {
                news = System.nanoTime();
            }
        });
    }

    /** The player has touched the markers' middles with the controller. view: how this tablet's camera has seen them then */
    void shown(Table.View view, double[][] middles) {
        work(() -> table.show(view, middles));
    }

    /** The headset is gone, or another one has come: its room may be another one */
    void forget() {
        seenThere = new boolean[COUNT];
        final int now = ++room;
        work(() -> {
            table.forget();
            tableRoom = now;
        });
    }

    private void work(Runnable what) {
        perform(worker, what);
    }

    /** A mistake in there must not end the app */
    private static void perform(ExecutorService by, Runnable what) {
        try {
            by.execute(() -> {
                try {
                    what.run();
                } catch (RuntimeException e) {
                    Log.e(TAG, "Whereabouts", e);
                }
            });
        } catch (RejectedExecutionException e) {
            // (it's just ending)
        }
    }

    // ---- what others ask for

    /** The markers in the last picture: x and y of the corners, the number (from 1), and whether it's known where it is */
    List<double[]> outlines() {
        return outlines;
    }

    boolean[] seenHere() {
        return seenHere;
    }

    boolean[] seenThere() {
        return seenThere;
    }

    /** Which of them have a place in the room */
    boolean[] known() {
        final Table.Marker[] markers = table.markers();
        final boolean[] result = new boolean[COUNT];
        for (int i = 0; i < COUNT; i++) {
            result[i] = markers[i] != null;
        }
        return result;
    }

    /** Where the miniature is on the table, more or less: in the middle of the markers. null: not known */
    double[] middle() {
        double[] sum = new double[3];
        int count = 0;
        for (Table.Marker one : table.markers()) {
            if (one != null) {
                sum = Algebra.plus(sum, one.place);
                count++;
            }
        }
        return (count == 0) ? null : new double[] { sum[0] / count, sum[1] / count, sum[2] / count };
    }

    /** Whether the headset should go on looking often: until all that have been seen anywhere are known exactly, or as long as
     * it finds out something */
    boolean wantsMore() {
        final Table.Marker[] markers = table.markers();
        int known = 0, good = 0;
        boolean more = false;
        for (int i = 0; i < COUNT; i++) {
            final boolean exact = (markers[i] != null) && (markers[i].views >= 3) && (markers[i].unsure < 0.006);
            known += (markers[i] != null) ? 1 : 0;
            good += exact ? 1 : 0;
            more |= (seenHere[i] || seenThere[i]) && !exact;
        }
        return strange || table.strange() || (known == 0) || ((more || (good < 2)) && (System.nanoTime() - news < USEFUL));
    }

    /** The camera's place was known at the last picture */
    boolean placed() {
        return placed;
    }

    // ---- in the thread

    private void run() {
        try {
            followAll();
        } catch (InterruptedException e) {
            // (that's how it ends)
        }
        if (everywhere != null) {
            everywhere.stop();
        }
    }

    private void followAll() throws InterruptedException {
        Feed used = null;
        Camera last = null;
        while (!stop) {
            final Picture picture = full.take();
            final Feed now = feed;
            // (the last ones of another camera may still come)
            if ((now != null) && (picture.width == now.width) && (picture.height == now.height)) {
                if ((now != used) || (tracker == null)) {
                    used = now;
                    if (everywhere != null) {
                        everywhere.stop();
                    }
                    everywhere = new Everywhere();
                    tracker = new Tracker(new Camera(now.focal, picture.width / 2.0, picture.height / 2.0), everywhere);
                    axes = now.axes;
                    focal = 0;
                    last = null;
                    work(table::forgetCarried);
                }
                if (picture.skip) {
                    last = (turn == now.turn) ? last : null; // (held the other way round now: the next one tells)
                } else {
                    turn = now.turn;
                    try {
                        last = follow(picture, now.guided ? word(picture) : null);
                    } catch (RuntimeException e) {
                        Log.e(TAG, "Whereabouts", e);
                        last = null;
                        tracker = null; // (from the beginning)
                    }
                }
                try {
                    listener.onMarks(marks, picture.time);
                    listener.onPlace(last, picture.time);
                } catch (RuntimeException e) {
                    Log.e(TAG, "Whereabouts: telling", e);
                }
            }
            free.offer(picture);
        }
    }

    private Camera follow(Picture picture, Word word) {
        final long began = System.nanoTime();
        waited += began - picture.arrived;
        if ((word != null) && (word.lens != null)) {
            if (Math.abs(word.lens[0] - focal) > 0.004 * focal) { // (it knows that better than the camera itself)
                Log.i(TAG, String.format(java.util.Locale.US, "Whereabouts: focal %.1f, middle %.1f %.1f, by the AR service",
                                         word.lens[0], word.lens[1], word.lens[2]));
                focal = word.lens[0];
                work(table::forgetCarried);
            }
            tracker.lens(word.lens[0], word.lens[1], word.lens[2]);
        }
        final Tracker.Guide guide = (word == null) ? null : word.guide;
        led += (guide != null) ? 1 : 0;
        paired += (word != null) ? 1 : 0;
        final double[] turned = (axes == null) ? null : motion.turned(lastTime, picture.time, axes);
        final double[] up = (axes == null) ? null : motion.up(picture.time, axes);
        tracker.longer(table.longer());
        if (trackerRoom != room) {
            trackerRoom = room;
            tracker.forget();
        }
        final Table.Marker[] known = (tableRoom == trackerRoom) ? table.markers() : new Table.Marker[COUNT];
        final Camera camera = tracker.look(picture.gray, picture.width, picture.height, picture.row, picture.time, known,
                                           motion.still(), turned, up, guide);
        lastTime = picture.time;
        placed = camera != null;
        strange = tracker.strange();
        final int moved = tracker.moved();
        if (moved >= 0) {
            rims.forget(moved);
            work(() -> table.moved(moved));
        }

        final List<double[]> all = new ArrayList<>();
        final boolean[] here = new boolean[COUNT];
        for (Markers.Found one : tracker.seen()) {
            if (one == null) {
                continue;
            }
            here[one.number] = true;
            if ((count % 3 == 0) && (one.size > 45) && !fast(turned)) {
                rims.look(picture.gray, picture.width, picture.height, picture.row, one.number, one.corners, known);
            }
            final double[] outline = new double[10];
            for (int i = 0; i < 4; i++) {
                final double[] at = Upright.fromSensor(turn, one.corners[2 * i] / picture.width,
                                                       one.corners[2 * i + 1] / picture.height);
                final boolean across = (turn % 180) == 0;
                outline[2 * i] = at[0] * (across ? picture.width : picture.height);
                outline[2 * i + 1] = at[1] * (across ? picture.height : picture.width);
            }
            outline[8] = one.number + 1;
            outline[9] = (known[one.number] != null) ? 1 : 0;
            all.add(outline);
        }
        outlines = all;
        seenHere = here;
        marks = marks(tracker.seen(), known, camera, picture, fast(turned));

        // Does this tell something new about the markers?
        final Table.View view = tracker.view();
        if ((view != null) && !working.get() && table.wants(view) && working.compareAndSet(false, true)) {
            work(() -> {
                table.addCarried(view);
                working.set(false);
            });
        }

        count++;
        found += (camera != null) ? 1 : 0;
        spent += System.nanoTime() - began;
        if (System.nanoTime() - since > 10000000000L) {
            log(known);
        }
        return (camera == null) ? null : upright(camera, turn);
    }

    /** So fast that the pictures are smeared */
    private static boolean fast(double[] turned) {
        return (turned == null) || (Algebra.length(turned) > 0.012);
    }

    /** Those that are found, and those that must be there and can be seen: not those under a hand */
    private List<double[]> marks(Markers.Found[] seen, Table.Marker[] known, Camera camera, Picture picture, boolean fast) {
        final List<double[]> all = new ArrayList<>();
        for (int i = 0; i < COUNT; i++) {
            double[] corners = null;
            double size = 40;
            if (seen[i] != null) {
                corners = seen[i].corners.clone();
                size = seen[i].size;
                rims.shown(i);
            } else if ((camera != null) && (known[i] != null)) {
                corners = new double[8];
                final double[][] real = known[i].corners();
                boolean inside = false;
                for (int k = 0; (corners != null) && (k < 4); k++) {
                    corners = camera.pixel(real[k], corners, 2 * k) ? corners : null;
                    inside |= (corners != null) && (corners[2 * k] > 0) && (corners[2 * k] < picture.width) &&
                              (corners[2 * k + 1] > 0) && (corners[2 * k + 1] < picture.height);
                }
                size = known[i].size * camera.focal / Math.max(Algebra.far(known[i].place, camera.place), 0.1);
                if (!inside) {
                    rims.shown(i);
                } else if (!fast && (corners != null)) {
                    corners = rims.there(picture.gray, picture.width, picture.height, picture.row, i, corners);
                } else if (!rims.isShown(i)) { // (a smeared picture tells nothing: it's as it was)
                    corners = null;
                }
            }
            for (int k = 0; (corners != null) && (k < 8); k++) {
                corners[k] /= (k % 2 == 0) ? picture.width : picture.height;
            }
            if (corners != null) {
                all.add(rims.mark(i, corners, size));
            }
        }
        return all;
    }

    private void log(Table.Marker[] known) {
        final StringBuilder text = new StringBuilder();
        for (int i = 0; i < COUNT; i++) {
            final Table.Marker m = known[i];
            if (m != null) {
                text.append(String.format(java.util.Locale.US, "; marker %d: %d views, off %.1f px, unsure %.0f mm%s", i + 1,
                                          m.views, m.off, m.unsure * 1000, m.flat ? ", flat" : ""));
            }
        }
        Log.i(TAG, String.format(java.util.Locale.US, "Whereabouts: %.1f pictures a second, known in %d of %d, with the AR service "
                                                             + "in %d of %d, %.0f ms each after %.0f, unsure %.0f mm, focal %.0f, "
                                                             + "%s%s",
                                 count * 1e9 / (System.nanoTime() - since), found, count, led, paired,
                                 spent * 1e-6 / Math.max(count, 1),
                                 waited * 1e-6 / Math.max(count, 1), tracker.unsure() * 1000, tracker.focal(), tracker.sensors(),
                                 text));
        count = found = led = paired = 0;
        spent = waited = 0;
        since = System.nanoTime();
    }

    /** The same camera, held so that its picture is upright: turned around its own line of sight */
    static Camera upright(Camera raw, int turn) {
        if (turn == 0) {
            return raw;
        }
        final double c = Math.cos(Math.toRadians(turn)), s = Math.sin(Math.toRadians(turn));
        final Camera result = raw.copy();
        // (its new right and up, as its old ones)
        result.turn = Algebra.times(raw.turn, new double[][] { { c, -s, 0 }, { s, c, 0 }, { 0, 0, 1 } });
        if (turn % 180 != 0) {
            result.middleX = raw.middleY;
            result.middleY = raw.middleX;
        }
        return result;
    }
}
