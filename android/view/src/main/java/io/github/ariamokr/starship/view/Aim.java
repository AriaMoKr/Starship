package io.github.ariamokr.starship.view;

import java.util.Arrays;

/**
 * Knows where this tablet's camera is in the player's room: from the places that the player has shown in the game, and from
 * the markers that the camera sees there. It keeps looking: when the tablet is moved later, it finds out by itself.
 * All places in the picture are for the upright one, in pixels.
 */
final class Aim {
    enum State { NO_PLACES, LOOKING, DOES_NOT_FIT, GOOD }

    // How far the markers may be off, as a share of the picture's width. (With places that were touched to 1 cm, all of
    // them fit to about a tenth of that.) And without the place of the camera, when nothing evens out the errors
    private static final double FITS = 0.008, FITS_ALONE = 0.015;
    // How far the camera may be from where it was touched (m)
    private static final double BESIDE = 0.06;
    // What counts as standing still, and as moved, from one look to the next: again a share of the width
    private static final double STILL = 0.001, MOVED = 0.0016;

    private Solver.Shown[] places;
    private double[] front;
    // (these two can be asked for while it calculates)
    private volatile State state = State.NO_PLACES;
    private volatile Solver.Camera camera;
    private int[] order;     // which marker is at the first place that was touched, the second one, ...
    private double[][] used; // where the markers were seen when that was worked out
    private double[][] last; // and at the last look
    private int moved;

    State state() {
        return state;
    }

    Solver.Camera camera() {
        return camera;
    }

    /** Where the markers' middles are in the room, 1 to 4 (null: not known) */
    synchronized double[][] middles() {
        final double[][] result = new double[4][];
        for (int i = 0; (camera != null) && (i < 4); i++) {
            result[order[i]] = camera.places[i];
        }
        return result;
    }

    /** What the player has shown: the camera, and the four markers in any order. null: nothing (any more) */
    synchronized void places(Solver.Shown[] newPlaces, double[] newFront) {
        places = newPlaces;
        front = newFront;
        forget();
    }

    /** Another camera, or it's turned: all has to be worked out again */
    synchronized void forget() {
        camera = null;
        used = last = null;
        moved = 0;
        state = (places == null) ? State.NO_PLACES : State.LOOKING;
    }

    /** seen: the four markers, null where one isn't seen. True: there's a new camera to tell the headset */
    synchronized boolean look(double[][] seen, double focal, double width, double height) {
        final double[][] before = last;
        last = seen;
        if (places == null) {
            return false;
        }
        if (camera != null) {
            moved = hasMoved(seen, used, MOVED * width) ? moved + 1 : 0;
            if (moved < 2) {
                state = (moved == 0) ? State.GOOD : state;
                return false;
            }
        }
        if (!all(seen)) {
            return false; // (somebody's arm is in front of one, say)
        }
        if ((before == null) || !all(before) || (farthest(seen, before) > STILL * width)) {
            return false; // (it's still being moved)
        }
        final double[][] middle = new double[4][];
        for (int i = 0; i < 4; i++) {
            middle[i] = new double[] { (seen[i][0] + before[i][0]) / 2, (seen[i][1] + before[i][1]) / 2 };
        }
        return (camera != null) ? again(middle, width, height) : first(middle, focal, width, height);
    }

    /** The four points as somebody has set them by hand, in any order. True: they fit, and the headset has to know */
    synchronized boolean byHand(double[][] points, double focal, double width, double height) {
        return (places != null) && first(points, focal, width, height);
    }

    private boolean first(double[][] seen, double focal, double width, double height) {
        // The four can be touched in any order: the one that fits best is right
        Solver.Camera best = null;
        int[] bestOrder = null;
        for (int[] one : likelyOrders(seen, focal, width, height)) {
            final Solver.Camera camera = Solver.solve(places, front, ordered(seen, one), focal, width, height);
            if ((best == null) || (camera.likely < best.likely)) {
                best = camera;
                bestOrder = one;
            }
        }
        if ((best.error > FITS * width) || (best.beside > BESIDE)) {
            // The tablet has been moved since it was touched? Then the four alone have to do. A table looks the same from
            // its other end: it's the order that has the camera nearest to where it was. (Or the first one, 1 to 4, which
            // the player is asked for)
            best = null;
            final double[][] four = new double[4][];
            final double[] there = Solver.front(places[0], front);
            for (int i = 0; i < 4; i++) {
                four[i] = Solver.front(places[i + 1], front);
            }
            for (int[] one : ORDERS) {
                final Solver.Camera camera = Solver.moved(four, focal, ordered(seen, one), width, height);
                if ((camera != null) && (camera.error < FITS_ALONE * width)) {
                    camera.beside = Solver.far(camera.place, there);
                    if ((camera.beside < 1) && ((best == null) || (camera.beside < best.beside))) {
                        best = camera;
                        bestOrder = one;
                    }
                    if ((best == camera) && (one == ORDERS[0])) {
                        break;
                    }
                }
            }
        }
        if (best == null) {
            state = State.DOES_NOT_FIT;
            return false;
        }
        camera = best;
        order = bestOrder;
        used = seen;
        moved = 0;
        state = State.GOOD;
        return true;
    }

    private boolean again(double[][] seen, double width, double height) {
        final Solver.Camera now = Solver.moved(camera.places, camera.focal, ordered(seen, order), width, height);
        if ((now == null) || (now.error > FITS_ALONE * width)) {
            state = State.DOES_NOT_FIT; // (a marker has been moved, too)
            return false;
        }
        now.beside = camera.beside;
        camera = now;
        used = seen;
        moved = 0;
        state = State.GOOD;
        return true;
    }

    /** The six orders that fit best to how far apart the four are, as seen from the camera (that's quick, the rest isn't) */
    private int[][] likelyOrders(double[][] seen, double focal, double width, double height) {
        final double[] there = Solver.front(places[0], front);
        final double[][] real = new double[4][], shown = new double[4][];
        for (int i = 0; i < 4; i++) {
            real[i] = Solver.towards(there, Solver.front(places[i + 1], front));
            shown[i] = Solver.towards(new double[3], new double[] { seen[i][0] - width / 2, height / 2 - seen[i][1], -focal });
        }
        final int[][] orders = ORDERS.clone();
        final double[] off = new double[24];
        for (int n = 0; n < 24; n++) {
            for (int i = 0; i < 4; i++) {
                for (int j = 0; j < i; j++) {
                    off[n] += Math.abs(Solver.far(real[i], real[j]) - Solver.far(shown[ORDERS[n][i]], shown[ORDERS[n][j]]));
                }
            }
        }
        final Integer[] sorted = new Integer[24];
        Arrays.setAll(sorted, n -> n);
        Arrays.sort(sorted, java.util.Comparator.comparingDouble(n -> off[n]));
        Arrays.setAll(orders, n -> ORDERS[sorted[n]]);
        return Arrays.copyOf(orders, 6);
    }

    private static final int[][] ORDERS = new int[24][];

    static {
        int count = 0;
        for (int i = 0; i < 256; i++) { // (0, 1, 2, 3 is the first one)
            final int[] one = { (i >> 6) & 3, (i >> 4) & 3, (i >> 2) & 3, i & 3 };
            if (((1 << one[0]) | (1 << one[1]) | (1 << one[2]) | (1 << one[3])) == 15) {
                ORDERS[count++] = one;
            }
        }
    }

    private static double[][] ordered(double[][] seen, int[] order) {
        return new double[][] { seen[order[0]], seen[order[1]], seen[order[2]], seen[order[3]] };
    }

    private static boolean all(double[][] seen) {
        return !Arrays.asList(seen).contains(null);
    }

    private static double farthest(double[][] a, double[][] b) {
        double most = 0;
        for (int i = 0; i < 4; i++) {
            most = Math.max(most, Math.hypot(a[i][0] - b[i][0], a[i][1] - b[i][1]));
        }
        return most;
    }

    /** All that can be seen are somewhere else in the picture: not just one that somebody has pushed */
    private static boolean hasMoved(double[][] seen, double[][] before, double limit) {
        int count = 0;
        for (int i = 0; i < 4; i++) {
            if (seen[i] != null) {
                if (Math.hypot(seen[i][0] - before[i][0], seen[i][1] - before[i][1]) < limit) {
                    return false;
                }
                count++;
            }
        }
        return count >= 2;
    }
}
