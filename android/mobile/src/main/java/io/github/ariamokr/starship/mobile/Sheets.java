package io.github.ariamokr.starship.mobile;

import io.github.ariamokr.starship.markers.Algebra;
import io.github.ariamokr.starship.markers.Camera;
import io.github.ariamokr.starship.markers.Everywhere;
import io.github.ariamokr.starship.markers.Markers;
import io.github.ariamokr.starship.markers.Table;
import io.github.ariamokr.starship.markers.Tracker;

import java.nio.ByteBuffer;
import java.util.Locale;
import java.util.concurrent.Executor;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.RejectedExecutionException;
import java.util.concurrent.atomic.AtomicBoolean;

/**
 * The printed markers on the player's table (android/make_markers.py), if there are any. The AR service knows very well how the device moves,
 * but over a minute or two its world drifts away from the room by some centimeters. A marker in the picture tells to a few millimeters
 * where that is. So this looks for them in the camera's pictures, beside the game, works out how they lie on the table, and tells where each
 * of them is in the service's world just now.
 * That world is seen from a point that the service holds on to (Tracker.Guide). Up is up there, too.
 */
final class Sheets {
    static final int COUNT = Markers.CODES.length;

    /** Where they are */
    static final class Places {
        /** For each: x, y, z of its middle (m), and how far it's turned around the vertical (radians). null: not known, or it doesn't lie flat */
        final float[][] each = new float[COUNT][];
        /** It has been seen from several places, so that's exact */
        final boolean[] good = new boolean[COUNT];
        int world;          // Tracker.Guide.world
        long seen;          // the picture in which one of them was seen last (nanoseconds, as those of its pictures)
        boolean any;
    }

    interface Listener {
        /** For the log */
        void note(String text);
    }

    private static final double SECOND = 1e-9;
    private static final int GOOD = 6; // views from different places
    private static final long NOTHING = 10000000000L, SELDOM = 300000000L; // (without any markers for so long, it looks only so often)

    private final Listener listener;
    private final Executor thread;
    private final Tracker.Search search;
    private final Runnable end;
    private final AtomicBoolean busy = new AtomicBoolean();
    private volatile Places places = new Places();
    private volatile long lastLook, lastSeen;
    private volatile double print;

    // All the rest belongs to the thread
    private byte[] gray = new byte[0];
    private final Table table; // in a world of its own: as the service's was when it saw the first one
    private Tracker tracker;
    private Tracker.Guide before;
    private long time;
    private int pictures;
    // Where the table's world is in the service's: this point of the first is there in the second, and that is turned so far. Without the trembling
    private double[] here, there;
    private double turned;
    private int elsewhere; // pictures in a row that say something else
    private int world;
    // For the log
    private double[] first;
    private double firstTurned;
    private long since;
    private int looks, sure;
    private final int[] seenIn = new int[COUNT];
    private double spent;

    /** print: how large the markers have been printed, as print() has told it the last time (1: not known) */
    Sheets(Listener listener, double print) {
        final ExecutorService own = Executors.newSingleThreadExecutor(work -> {
            final Thread one = new Thread(work, "markers");
            one.setPriority(Thread.NORM_PRIORITY - 1); // (the game comes first)
            return one;
        });
        final Everywhere everywhere = new Everywhere();
        this.listener = listener;
        table = new Table(print);
        thread = own;
        search = everywhere;
        end = () -> {
            own.shutdownNow();
            everywhere.stop();
        };
    }

    /** For tests: everything in this thread */
    Sheets(Listener listener, double print, Executor thread) {
        this.listener = listener;
        table = new Table(print);
        this.thread = thread;
        search = null;
        end = () -> { };
    }

    /** Whether it has time for a picture that was taken then */
    boolean wants(long when) {
        return !busy.get() && ((when - lastSeen < NOTHING) || (when - lastLook > SELDOM));
    }

    /**
     * A picture (its bright part), how the camera sees (focal length and middle, pixels), and where the service had it then. Comes back at once:
     * the picture has been copied
     */
    void look(ByteBuffer from, int width, int height, int row, double[] lens, Tracker.Guide guide, long when) {
        if (!busy.compareAndSet(false, true)) {
            return;
        }
        lastSeen = (lastLook == 0) ? when : lastSeen;
        lastLook = when;
        final int size = row * height;
        if (gray.length < size) {
            gray = new byte[size];
        }
        from.position(0);
        from.get(gray, 0, Math.min(from.remaining(), size));
        try {
            thread.execute(() -> {
                try {
                    follow(width, height, row, lens, guide, when);
                } catch (RuntimeException e) { // (the game goes on without)
                    listener.note("markers: " + e);
                    tracker = null;
                } finally {
                    busy.set(false);
                }
            });
        } catch (RejectedExecutionException e) {
            busy.set(false); // (it's just ending)
        }
    }

    /** From any thread */
    Places places() {
        return places;
    }

    /** How large they have been printed, compared with the file; 0: it hasn't seen them well enough to tell */
    double print() {
        return print;
    }

    void stop() {
        end.run();
    }

    // ---- in the thread

    private void follow(int width, int height, int row, double[] lens, Tracker.Guide guide, long when) {
        final long began = System.nanoTime();
        if (tracker == null) {
            tracker = new Tracker(new Camera(lens[0], lens[1], lens[2]), search);
        }
        tracker.lens(lens[0], lens[1], lens[2]);
        tracker.longer(table.longer());
        final Table.Marker[] known = table.markers();
        final Camera camera = tracker.look(gray, width, height, row, when, known, false, null, null, guide);
        final int moved = tracker.moved();
        if (moved >= 0) {
            table.moved(moved); // (somebody has moved it: it's found anew)
        }

        final Table.View view = new Table.View();
        boolean seesKnown = false;
        for (Markers.Found one : tracker.seen()) {
            if (one == null) {
                continue;
            }
            lastSeen = when;
            seenIn[one.number]++;
            seesKnown |= known[one.number] != null;
            if (one.fits > Markers.SURE) {
                view.corners[one.number] = one.corners.clone();
                view.sizes[one.number] = one.size;
            }
        }
        view.speed = ((before == null) || (before.world != guide.world) || (when <= time)) ? 1
                         : Algebra.between(before.turn, guide.turn) / ((when - time) * SECOND);
        before = guide;
        time = when;
        if ((camera != null) && seesKnown) {
            align(camera, guide, known);
        }
        learn(view, lens, guide, known, camera != null);
        tell(table.markers(), guide);

        looks++;
        sure += (camera != null) ? 1 : 0;
        spent += (System.nanoTime() - began) * 1e-6;
        since = (since == 0) ? when : since;
        if (when - since > 10000000000L) {
            log(when);
        }
    }

    /** Where the table's world is in the service's, by this picture */
    private void align(Camera camera, Tracker.Guide guide, Table.Marker[] known) {
        if (here == null) {
            here = new double[3];
            int n = 0;
            for (Table.Marker one : known) {
                if (one != null) {
                    here = Algebra.plus(here, one.place);
                    n++;
                }
            }
            here = Algebra.times(here, 1.0 / n);
        }
        // (seen from the camera, and from there in the service's world. Both of them have the same up)
        final double[] now = Algebra.plus(guide.place, Algebra.times(guide.turn, Algebra.back(camera.turn, Algebra.minus(here, camera.place))));
        final double[] ahead = Algebra.times(guide.turn, Algebra.back(camera.turn, new double[] { 0, 0, 1 }));
        final double turn = Math.atan2(ahead[0], ahead[2]);
        final boolean anew = (there == null) || (world != guide.world);
        final double off = anew ? 0 : Math.IEEEremainder(turn - turned, 2 * Math.PI);
        // (the service corrects itself now and then, and its world jumps. One odd picture doesn't count)
        elsewhere = (!anew && ((Algebra.far(now, there) > 0.03) || (Math.abs(off) > 0.04))) ? elsewhere + 1 : 0;
        if (anew || (elsewhere > 6)) {
            there = now;
            turned = turn;
            elsewhere = 0;
        } else if (elsewhere == 0) {
            final double part = 0.12;
            there = Algebra.plus(there, Algebra.times(Algebra.minus(now, there), part));
            turned += off * part;
        }
        world = guide.world;
        if (first == null) {
            first = there;
            firstTurned = turned;
        }
    }

    /** What this picture tells about how they lie on the table */
    private void learn(Table.View view, double[] lens, Tracker.Guide guide, Table.Marker[] known, boolean placed) {
        boolean none = true, more = false;
        for (int i = 0; i < COUNT; i++) {
            none &= known[i] == null;
            more |= (view.corners[i] != null) && ((known[i] == null) || (known[i].views < 8));
        }
        pictures++;
        // The service knows how the camera has moved in the last seconds better than anything else does: so its place is taken for that. (At the
        // beginning both worlds are the same)
        if (more && (none || (placed && (pictures % 3 == 0) && (elsewhere == 0)))) {
            view.camera = new Camera(lens[0] * table.longer(), lens[1], lens[2]);
            if (none) {
                here = there = first = null;
                view.camera.place = guide.place.clone();
                view.camera.turn = guide.turn;
            } else {
                final double[][] back = Algebra.turned(0, -turned, 0);
                view.camera.place = Algebra.plus(here, Algebra.times(back, Algebra.minus(guide.place, there)));
                view.camera.turn = Algebra.times(back, guide.turn);
            }
            table.add(view);
            return;
        }
        // And several markers in one picture tell exactly how they lie beside each other
        final Table.View together = (pictures % 5 == 0) ? tracker.view() : null;
        if ((together != null) && table.wants(together)) {
            table.addCarried(together);
        }
    }

    private void tell(Table.Marker[] known, Tracker.Guide guide) {
        final Places now = new Places();
        now.world = world;
        now.seen = lastSeen;
        for (int i = 0; (there != null) && (world == guide.world) && (i < COUNT); i++) {
            if ((known[i] == null) || !known[i].flat) {
                continue;
            }
            final double[][] turn = Algebra.turned(0, turned, 0);
            final double[] at = Algebra.plus(there, Algebra.times(turn, Algebra.minus(known[i].place, here)));
            final double[] right = Algebra.times(turn, new double[] { known[i].turn[0][0], known[i].turn[1][0], known[i].turn[2][0] });
            now.each[i] = new float[] { (float) at[0], (float) at[1], (float) at[2], (float) Math.atan2(-right[2], right[0]) };
            now.good[i] = known[i].views >= GOOD;
            now.any = true;
            print = (known[i].views > GOOD) ? table.print() : print;
        }
        places = now;
    }

    private void log(long when) {
        final StringBuilder text = new StringBuilder(String.format(Locale.US, "markers: %.1f looks a second, %.1f ms each, knew the way in %.0f%%",
                                                                   looks / ((when - since) * SECOND), spent / looks, 100.0 * sure / looks));
        final Table.Marker[] known = table.markers();
        boolean any = false;
        for (int i = 0; i < COUNT; i++) {
            if ((known[i] != null) || (seenIn[i] > 0)) {
                text.append(String.format(Locale.US, "; %d: seen in %.0f%%", i + 1, 100.0 * seenIn[i] / looks));
                text.append((known[i] == null) ? ", not known" : String.format(Locale.US, ", unsure %.0f mm", known[i].unsure * 1000));
                any = true;
            }
            seenIn[i] = 0;
        }
        if ((there != null) && (first != null)) {
            final double[] d = Algebra.minus(there, first);
            text.append(String.format(Locale.US, ". The service's world has drifted by %.1f, %.1f, %.1f cm and %.1f degrees since the first one", d[0] * 100,
                                      d[1] * 100, d[2] * 100, Math.toDegrees(Math.IEEEremainder(turned - firstTurned, 2 * Math.PI))));
        }
        if (any) {
            text.append(String.format(Locale.US, ". They have been printed at %.1f%% of their size", table.print() * 100));
            listener.note(text.toString());
        }
        looks = sure = 0;
        spent = 0;
        since = when;
    }
}
