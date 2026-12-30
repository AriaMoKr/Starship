package io.github.ariamokr.starship.markers;

import java.util.ArrayList;
import java.util.List;

/**
 * Where the markers are in the player's room. The headset sees them with its own cameras, and knows where it is itself. The
 * tablet sees them too, but only knows where it is by them. From several views of both, all of it is worked out together:
 * where each marker lies, how large they have been printed, and where the tablet was. So a marker that only the tablet sees
 * gets its place as well, if there's another one in the same picture.
 */
public final class Table {
    /** How large the black square is in make_markers.py's file (m). A printer often makes it a few percent smaller */
    public static final double SIZE = 4.1 * 0.0254;
    private static final int COUNT = Markers.CODES.length, VIEWS = 12, CARRIED = 12;
    // How exact things are: a corner in a picture, beside what the finder knows (pixels), and where the headset is by its own
    // account (m); the size of the print (a share); how level a table is (radians), and that all lie on the same one (m)
    // and what the tablet feels as up (radians)
    // and a place that was touched (m)
    private static final double PIXEL = 0.3, HEAD = 0.003, PRINT = 0.03, LEVEL = 0.01, SAME = 0.004, UP = 0.02, TOUCH = 0.004;
    private static final double PRINT_KNOWN = 0.006; // (when an earlier table has found out how large it is)
    // And the focal length that the tablet names for its camera (a share)
    private static final double FOCAL = 0.005;

    public static final class View {
        public Camera camera;    // and where it was (the tablet's: about)
        public double speed;     // how fast it turned (radians a second)
        public double[] up;      // which way is up, around the camera's axes, as the tablet feels it (null: not known)
        public final double[][] corners = new double[COUNT][]; // of the markers, in its picture; null: not seen
        public final double[] sizes = new double[COUNT];

        int seen() {
            int n = 0;
            for (double[] one : corners) {
                n += (one != null) ? 1 : 0;
            }
            return n;
        }
    }

    /** A marker, lying or standing somewhere */
    public static final class Marker {
        public double[] place;       // its middle
        public double[][] turn;      // the columns: to its right, up on the paper, and out of the paper
        public double size = SIZE;
        public int views;            // so many have told where it is
        public double off;           // how far it is off in them, on average (pixels)
        public double unsure;        // how far its middle may be off (m)
        public double unsureTurn;    // and its turn (radians)
        public boolean flat;         // it lies on a table

        /** The four corners in the room, as Markers.Found has them */
        public double[][] corners() {
            final double[][] result = new double[4][];
            for (int i = 0; i < 4; i++) {
                final double x = ((i == 0) || (i == 3)) ? -size / 2 : size / 2, y = (i < 2) ? size / 2 : -size / 2;
                result[i] = Algebra.plus(place, Algebra.times(turn, new double[] { x, y, 0 }));
            }
            return result;
        }
    }

    private final List<List<View>> views = new ArrayList<>(); // the headset's, for each marker
    private final List<View> carried = new ArrayList<>();     // the tablet's
    private final double[][] touched = new double[COUNT][];   // their middles, as the player has shown them (null: they haven't)
    private Marker[] markers = new Marker[COUNT];
    private volatile Marker[] sure = new Marker[COUNT]; // those of them that weren't only seen once: that can be a mistake
    private final int[] times = new int[COUNT];         // how often the headset has seen each there
    private static final int SURE = 3;
    private final double knownPrint; // how large the print is, compared with SIZE, as far as that was known before
    private double print;            // and as it really is
    private volatile double longer = 1; // the tablet's focal length, compared with what it says itself
    private volatile int strange; // views in a row that don't fit at all

    public Table() {
        this(1);
    }

    /** print: how large the markers have been printed, compared with SIZE, as an earlier table has found out (1: not known) */
    public Table(double print) {
        knownPrint = Math.max(0.8, Math.min(1.25, print));
        this.print = knownPrint;
        for (int i = 0; i < COUNT; i++) {
            views.add(new ArrayList<>());
        }
    }

    /** Where they are, as far as that's known (null: not yet). From any thread */
    public Marker[] markers() {
        return sure;
    }

    private void tell() {
        final Marker[] result = new Marker[COUNT];
        for (int i = 0; i < COUNT; i++) {
            // (what the tablet tells it has seen in several pictures already)
            result[i] = ((times[i] >= SURE) || (views.get(i).isEmpty())) ? markers[i] : null;
        }
        sure = result;
    }

    /** The headset has just seen one somewhere else. Has it been moved? Some more looks will tell */
    public boolean strange() {
        return strange > 0;
    }

    /** How large they have been printed, compared with SIZE */
    public synchronized double print() {
        return print;
    }

    /** The tablet's focal length, compared with what it says itself */
    public double longer() {
        return longer;
    }

    public synchronized void forget() {
        for (List<View> one : views) {
            one.clear();
        }
        carried.clear();
        markers = new Marker[COUNT];
        java.util.Arrays.fill(times, 0);
        java.util.Arrays.fill(touched, null);
        print = knownPrint;
        elsewhere = 0;
        tell();
    }

    /** The player has touched their middles with the headset's controller, and this is how the tablet's camera saw them then */
    public synchronized void show(View view, double[][] middles) {
        forget();
        for (int i = 0; i < COUNT; i++) {
            if ((view.corners[i] != null) && (middles[i] != null)) {
                views.get(i).add(view);
                touched[i] = middles[i].clone();
                times[i] = SURE;
            }
        }
        solve();
        tell();
    }

    /** The tablet has seen this one somewhere else for a while: somebody has moved it, so it has to be found anew */
    public synchronized void moved(int number) {
        views.get(number).clear();
        times[number] = 0;
        touched[number] = null;
        final Marker[] left = markers.clone();
        left[number] = null;
        markers = left;
        for (int i = carried.size() - 1; i >= 0; i--) {
            carried.get(i).corners[number] = null;
            if (carried.get(i).seen() < 2) {
                carried.remove(i);
            }
        }
        tell();
    }

    /** Another camera of the tablet's */
    public synchronized void forgetCarried() {
        carried.clear();
        longer = 1;
    }

    /** The headset has seen some. True: that has told something new */
    public synchronized boolean add(View view) {
        if ((view.speed > 0.6) || !onTable(view)) {
            return false; // (else it's not known well enough when exactly the picture was taken)
        }
        // Has somebody moved a marker? Then what was known of it is worth nothing any more
        final List<Integer> moved = new ArrayList<>();
        for (int i = 0; i < COUNT; i++) {
            if ((view.corners[i] != null) && (markers[i] != null) && (markers[i].views >= 3)) {
                final double distance = Algebra.far(markers[i].place, view.camera.place);
                if (off(view.camera, markers[i], view.corners[i]) > 6 + 0.04 / distance * view.camera.focal) {
                    moved.add(i);
                }
            }
        }
        strange = moved.isEmpty() ? 0 : strange + 1;
        if (!moved.isEmpty()) {
            if (strange < 4) {
                return false;
            }
            strange = 0;
            final Marker[] left = markers.clone();
            for (int i : moved) {
                views.get(i).clear();
                left[i] = null;
                times[i] = 0;
                touched[i] = null;
            }
            markers = left;
            carried.clear();
        }
        boolean news = false;
        for (int i = 0; i < COUNT; i++) {
            if (view.corners[i] != null) {
                news |= keep(views.get(i), view, i);
            }
        }
        if (news) {
            solve();
        }
        for (int i = 0; i < COUNT; i++) {
            if ((view.corners[i] != null) && (markers[i] != null)) {
                final double distance = Algebra.far(markers[i].place, view.camera.place);
                if (off(view.camera, markers[i], view.corners[i]) < 6 + 0.03 / distance * view.camera.focal) {
                    times[i]++;
                } else if ((times[i] < SURE) && (--times[i] < 0)) { // (one of both was a mistake, and nobody knows which)
                    views.get(i).clear();
                    markers[i] = null;
                    times[i] = 0;
                }
            }
        }
        tell();
        return news;
    }

    /**
     * The headset may also see markers that aren't on the table: small pictures of them, on a screen. They seem to be much
     * further away then, and so much lower. Takes them out; false: there are no others in this view. But if it goes on for
     * long, and always in the same place, then all of them have been brought there
     */
    private boolean onTable(View view) {
        double height = 0;
        int flat = 0;
        for (int i = 0; i < COUNT; i++) {
            if ((markers[i] != null) && markers[i].flat && (times[i] >= SURE)) {
                height += markers[i].place[1];
                flat++;
            }
        }
        if (flat == 0) {
            return true;
        }
        height /= flat;
        double[] odd = null;
        for (int i = 0; i < COUNT; i++) {
            if (view.corners[i] != null) {
                final Marker there = first(view.camera, i, view.corners[i], SIZE * print);
                if ((there == null) ||
                    (Math.abs(there.place[1] - height) > 0.08 + 0.03 * Algebra.far(there.place, view.camera.place))) {
                    odd = (there == null) ? odd : there.place;
                    view.corners[i] = null;
                }
            }
        }
        if (view.seen() > 0) {
            elsewhere = 0;
            return true;
        }
        elsewhere = ((odd != null) && (last != null) && (Algebra.far(odd, last) < 0.05)) ? elsewhere + 1 : 0;
        last = odd;
        if (elsewhere > 20) {
            forget();
        }
        return false;
    }

    private int elsewhere; // views in a row with markers only in another place, always the same one
    private double[] last; // that place

    /** Would this view of the tablet's tell something new? (Working it out takes a while, looking whether it's needed not) */
    public synchronized boolean wants(View view) {
        if ((view.speed > 0.5) || (view.seen() < 2)) {
            return false;
        }
        int known = 0;
        for (int i = 0; i < COUNT; i++) {
            known += ((view.corners[i] != null) && (markers[i] != null)) ? 1 : 0;
        }
        if (known == 0) {
            return false;
        }
        for (View one : carried) {
            boolean more = false;
            for (int i = 0; i < COUNT; i++) {
                more |= (view.corners[i] != null) && (one.corners[i] == null);
            }
            if (!more && (Algebra.far(one.camera.place, view.camera.place) < 0.2) &&
                (Algebra.between(one.camera.turn, view.camera.turn) < 0.35)) {
                return false;
            }
        }
        return true;
    }

    /** The tablet has seen at least two of them */
    public synchronized void addCarried(View view) {
        if (carried.size() >= CARRIED) {
            // Instead of the one that's most like another one
            int least = 0;
            double nearest = Double.MAX_VALUE;
            for (int i = 0; i < carried.size(); i++) {
                for (int j = 0; j < i; j++) {
                    final double far = Algebra.far(carried.get(i).camera.place, carried.get(j).camera.place) +
                                       0.1 * Math.abs(carried.get(i).seen() - carried.get(j).seen());
                    if (far < nearest) {
                        nearest = far;
                        least = (carried.get(i).seen() < carried.get(j).seen()) ? i : j;
                    }
                }
            }
            carried.remove(least);
        }
        carried.add(view);
        solve();
        tell();
    }

    /** Keeps those from different places: from the same one, a hundred tell no more than one */
    private static boolean keep(List<View> all, View view, int number) {
        View nearest = null;
        double least = Double.MAX_VALUE;
        for (View one : all) {
            final double far = Algebra.far(one.camera.place, view.camera.place);
            if (far < least) {
                least = far;
                nearest = one;
            }
        }
        if ((nearest != null) && (least < 0.05)) {
            // (instead of that one, if it's the better one)
            if (worth(view, number) > 1.15 * worth(nearest, number)) {
                all.set(all.indexOf(nearest), view);
                return true;
            }
            return false;
        }
        if (all.size() < VIEWS) {
            all.add(view);
            return true;
        }
        int worst = 0;
        for (int i = 1; i < all.size(); i++) {
            worst = (worth(all.get(i), number) < worth(all.get(worst), number)) ? i : worst;
        }
        if (worth(all.get(worst), number) < worth(view, number)) {
            all.set(worst, view);
            return true;
        }
        return false;
    }

    private static double worth(View view, int number) {
        return view.sizes[number] / (1 + 10 * view.speed);
    }

    /** How far a marker is off in a picture, on average (pixels) */
    public static double off(Camera camera, Marker marker, double[] corners) {
        final double[] p = new double[2];
        double sum = 0;
        final double[][] real = marker.corners();
        for (int i = 0; i < 4; i++) {
            if (!camera.pixel(real[i], p, 0)) {
                return 1e6;
            }
            sum += Math.hypot(p[0] - corners[2 * i], p[1] - corners[2 * i + 1]) / 4;
        }
        return sum;
    }

    // ---- everything together

    private void solve() {
        // Those that are new: from the view that shows them largest
        final Marker[] start = markers.clone();
        for (int i = 0; i < COUNT; i++) {
            if (start[i] == null) {
                View best = null;
                for (View one : views.get(i)) {
                    best = ((best == null) || (one.sizes[i] > best.sizes[i])) ? one : best;
                }
                for (View one : carried) {
                    if ((one.corners[i] != null) && ((best == null) || !views.get(i).contains(best) &&
                                                                          (one.sizes[i] > best.sizes[i]))) {
                        best = one;
                    }
                }
                start[i] = (best == null) ? null : first(best.camera, i, best.corners[i], SIZE * print);
            }
        }
        final int[] slot = new int[COUNT];
        int markersKnown = 0;
        for (int i = 0; i < COUNT; i++) {
            slot[i] = (start[i] == null) ? -1 : markersKnown++;
        }
        if (markersKnown == 0) {
            return;
        }

        // The unknowns: 6 for each marker, 6 for each of the tablet's places, the print's size, the tablet's focal length
        final int cameras = 6 * markersKnown, printAt = cameras + 6 * carried.size(), focalAt = printAt + 1;
        final double wasPrint = print, wasLonger = longer;
        final List<Algebra.Block> blocks = new ArrayList<>();
        blocks.add(new Algebra.Block(2, printAt, focalAt) {
            @Override
            public void of(double[] x, double[] e) {
                e[0] = (Math.log(wasPrint / knownPrint) + x[printAt]) / ((knownPrint == 1) ? PRINT : PRINT_KNOWN);
                e[1] = (Math.log(wasLonger) + x[focalAt]) / FOCAL;
            }
        });
        final List<Integer> flat = new ArrayList<>();
        for (int i = 0; i < COUNT; i++) {
            if (start[i] == null) {
                continue;
            }
            final int number = i, at = 6 * slot[i];
            if (start[i].flat) {
                flat.add(i);
                blocks.add(new Algebra.Block(2, Algebra.range(at + 3, 3)) {
                    @Override
                    public void of(double[] x, double[] e) {
                        final double[][] turn = Algebra.times(start[number].turn, Algebra.turned(x[at + 3], x[at + 4], x[at + 5]));
                        e[0] = turn[0][2] / LEVEL;
                        e[1] = turn[2][2] / LEVEL;
                    }
                });
            }
            if (touched[i] != null) {
                final double[] there = touched[i];
                blocks.add(new Algebra.Block(3, Algebra.range(at, 3)) {
                    @Override
                    public void of(double[] x, double[] e) {
                        for (int k = 0; k < 3; k++) {
                            e[k] = (start[number].place[k] + x[at + k] - there[k]) / TOUCH;
                        }
                    }
                });
            }
            for (View view : views.get(i)) {
                final double distance = Math.max(Algebra.far(start[i].place, view.camera.place), 0.1);
                // (the headset's own place isn't exact, nor the time of its picture)
                final double together = view.camera.focal * Math.hypot(HEAD / distance, 0.01 * view.speed + 0.001);
                final double[][] measure = Markers.measure(i, view.corners[i], together, PIXEL);
                blocks.add(new Algebra.Block(8, Algebra.join(Algebra.range(at, 6), new int[] { printAt })) {
                    @Override
                    public void of(double[] x, double[] e) {
                        differences(view.camera, moved(start[number], x, at, SIZE * wasPrint * Math.exp(x[printAt])).corners(),
                                    view.corners[number], measure, e, 0);
                    }
                });
            }
        }
        if (flat.size() > 1) {
            final int[] heights = new int[flat.size()];
            for (int i = 0; i < heights.length; i++) {
                heights[i] = 6 * slot[flat.get(i)] + 1;
            }
            blocks.add(new Algebra.Block(heights.length, heights) {
                @Override
                public void of(double[] x, double[] e) {
                    double mean = 0;
                    for (int i = 0; i < heights.length; i++) {
                        e[i] = start[flat.get(i)].place[1] + x[heights[i]];
                        mean += e[i] / heights.length;
                    }
                    for (int i = 0; i < heights.length; i++) {
                        e[i] = (e[i] - mean) / SAME;
                    }
                }
            });
        }
        for (int v = 0; v < carried.size(); v++) {
            final View view = carried.get(v);
            final int at = cameras + 6 * v;
            if (view.up != null) {
                blocks.add(new Algebra.Block(3, Algebra.range(at + 3, 3)) {
                    @Override
                    public void of(double[] x, double[] e) {
                        final double[][] turn =
                            Algebra.times(view.camera.turn, Algebra.turned(x[at + 3], x[at + 4], x[at + 5]));
                        for (int i = 0; i < 3; i++) {
                            e[i] = (turn[1][i] - view.up[i]) / UP;
                        }
                    }
                });
            }
            for (int i = 0; i < COUNT; i++) {
                if ((view.corners[i] == null) || (start[i] == null)) {
                    continue;
                }
                final int number = i, markerAt = 6 * slot[i];
                final double[][] measure = Markers.measure(i, view.corners[i], 0.3, PIXEL);
                blocks.add(new Algebra.Block(8, Algebra.join(Algebra.range(markerAt, 6), Algebra.range(at, 6),
                                                             new int[] { printAt, focalAt })) {
                    @Override
                    public void of(double[] x, double[] e) {
                        final Camera camera = view.camera.moved(x, at);
                        camera.focal = view.camera.focal * Math.exp(x[focalAt]);
                        differences(camera, moved(start[number], x, markerAt, SIZE * wasPrint * Math.exp(x[printAt])).corners(),
                                    view.corners[number], measure, e, 0);
                    }
                });
            }
        }

        final Algebra.Fit fit = Algebra.fit(blocks, focalAt + 1, 4, 15, true);
        print = Math.max(0.8, Math.min(1.25, wasPrint * Math.exp(fit.x[printAt])));
        for (int v = 0; v < carried.size(); v++) {
            final View view = carried.get(v);
            view.camera = view.camera.moved(fit.x, cameras + 6 * v);
            view.camera.focal *= Math.exp(fit.x[focalAt]);
        }
        longer = wasLonger * Math.exp(fit.x[focalAt]);
        final Marker[] result = new Marker[COUNT];
        for (int i = 0; i < COUNT; i++) {
            if (start[i] == null) {
                continue;
            }
            final int at = 6 * slot[i];
            final Marker m = moved(start[i], fit.x, at, SIZE * print);
            m.flat = m.turn[1][2] > 0.966; // (15 degrees)
            for (View view : views.get(i)) {
                m.off += off(view.camera, m, view.corners[i]);
                m.views++;
            }
            for (View view : carried) {
                if (view.corners[i] != null) {
                    m.off += off(view.camera, m, view.corners[i]);
                    m.views++;
                }
            }
            m.off /= Math.max(m.views, 1);
            m.unsure = (fit.errors == null)
                           ? 1
                           : Math.sqrt(Math.max(0, fit.errors[at][at] + fit.errors[at + 1][at + 1] + fit.errors[at + 2][at + 2]));
            m.unsureTurn = (fit.errors == null) ? 1
                                                : Math.sqrt(Math.max(0, fit.errors[at + 3][at + 3] + fit.errors[at + 4][at + 4] +
                                                                            fit.errors[at + 5][at + 5]));
            result[i] = m;
        }
        markers = result;
    }

    /** How far four corners in the room are from where they are seen, by this measure: eight numbers, usually about 1 */
    static void differences(Camera camera, double[][] corners, double[] seen, double[][] measure, double[] to, int at) {
        final double[] d = new double[8];
        for (int i = 0; i < 4; i++) {
            camera.pixel(corners[i], d, 2 * i);
            d[2 * i] -= seen[2 * i];
            d[2 * i + 1] -= seen[2 * i + 1];
        }
        for (int i = 0; i < 8; i++) {
            double sum = 0;
            for (int j = i; j < 8; j++) {
                sum += measure[i][j] * d[j];
            }
            to[at + i] = sum;
        }
    }

    private static Marker moved(Marker from, double[] by, int at, double size) {
        final Marker m = new Marker();
        m.place = Algebra.plus(from.place, new double[] { by[at], by[at + 1], by[at + 2] });
        m.turn = Algebra.times(from.turn, Algebra.turned(by[at + 3], by[at + 4], by[at + 5]));
        m.size = size;
        m.flat = from.flat;
        return m;
    }

    // ---- one marker, from a single picture

    /** Where a marker of this size is, from a single picture. From far away there are two ways that look nearly alike: if it
     * lies flat in one of them, that's the right one */
    static Marker first(Camera camera, int number, double[] corners, double size) {
        final List<Marker> all = both(camera, number, corners, size);
        Marker best = all.isEmpty() ? null : all.get(0);
        if (all.size() > 1) {
            final double a = off(camera, best, corners), b = off(camera, all.get(1), corners);
            final double level = all.get(1).turn[1][2];
            if ((b < 0.5 * a) || ((level > 0.9) && (level > best.turn[1][2]) && (b < 2.5 * a + 1))) {
                best = all.get(1);
            }
        }
        if (best != null) {
            best.flat = best.turn[1][2] > 0.9; // (25 degrees)
        }
        return best;
    }

    /** Both of them */
    static List<Marker> both(Camera camera, int number, double[] corners, double size) {
        final List<Marker> all = new ArrayList<>();
        final double[][] measure = Markers.measure(number, corners, 0, PIXEL);
        final Marker best = alone(camera, corners, size, measure);
        if (best == null) {
            return all;
        }
        all.add(best);
        final double[] normal = { best.turn[0][2], best.turn[1][2], best.turn[2][2] };
        final double[] ray = Algebra.one(Algebra.minus(best.place, camera.place));
        // The other way: tilted to the other side of the line of sight
        final double along = Algebra.dot(normal, ray);
        final double[] other = Algebra.one(new double[] { 2 * along * ray[0] - normal[0], 2 * along * ray[1] - normal[1],
                                                          2 * along * ray[2] - normal[2] });
        final double[] axis = Algebra.cross(normal, other);
        final double sine = Algebra.length(axis);
        if (sine > 1e-3) {
            final double angle = Math.atan2(sine, Algebra.dot(normal, other)) / sine;
            final Marker second = new Marker();
            second.place = best.place;
            second.size = size;
            second.turn = Algebra.times(Algebra.turned(axis[0] * angle, axis[1] * angle, axis[2] * angle), best.turn);
            all.add(improve(camera, corners, second, measure));
        }
        return all;
    }

    /** From the way in which its four corners are seen */
    private static Marker alone(Camera camera, double[] corners, double size, double[][] measure) {
        // direction = a x + b y + c, for the marker's own x and y; up to a factor
        final double[][] m = new double[8][];
        for (int i = 0; i < 4; i++) {
            final double x = ((i == 0) || (i == 3)) ? -size / 2 : size / 2, y = (i < 2) ? size / 2 : -size / 2;
            final double[] d = camera.direction(corners[2 * i], corners[2 * i + 1]);
            m[2 * i] = new double[] { x, y, 1, 0, 0, 0, -d[0] * x, -d[0] * y, d[0] };
            m[2 * i + 1] = new double[] { 0, 0, 0, x, y, 1, -d[1] * x, -d[1] * y, d[1] };
        }
        final double[] h = Algebra.solve(m);
        if (h == null) {
            return null;
        }
        final double[] right = { h[0], h[3], -h[6] }, up = { h[1], h[4], -h[7] }, middle = { h[2], h[5], -1 };
        final double scale = 2 / (Algebra.length(right) + Algebra.length(up));
        final double[] x = Algebra.one(right), z = Algebra.one(Algebra.cross(x, up)), y = Algebra.cross(z, x);
        final Marker marker = new Marker();
        marker.size = size;
        marker.turn = Algebra.times(camera.turn, new double[][] { { x[0], y[0], z[0] }, { x[1], y[1], z[1] }, { x[2], y[2], z[2] } });
        marker.place = Algebra.plus(camera.place, Algebra.times(camera.turn, Algebra.times(middle, scale)));
        return improve(camera, corners, marker, measure);
    }

    private static Marker improve(Camera camera, double[] corners, Marker marker, double[][] measure) {
        final List<Algebra.Block> blocks = new ArrayList<>();
        blocks.add(new Algebra.Block(8, Algebra.range(0, 6)) {
            @Override
            public void of(double[] x, double[] e) {
                differences(camera, moved(marker, x, 0, marker.size).corners(), corners, measure, e, 0);
            }
        });
        return moved(marker, Algebra.fit(blocks, 6, 0, 20, false).x, 0, marker.size);
    }
}
