package io.github.ariamokr.starship.view;

import io.github.ariamokr.starship.markers.Algebra;
import io.github.ariamokr.starship.markers.Markers;
import io.github.ariamokr.starship.markers.Table;

import java.util.Arrays;

/**
 * How far the white paper goes around each marker, and on which of its sides the table goes on. The markers are painted over
 * with the table's colors (Painter): all of the paper, and nothing of what's beside the table. Both stay as they are until
 * somebody cuts or moves a marker, so they are found out little by little, from the camera's pictures.
 * A marker's sides, as it's printed: left, upper, right, lower. Lengths: half of its black square is 1.
 */
final class Rims {
    private static final int COUNT = Markers.CODES.length, LINES = 11, KEPT = 15;
    private static final double USUAL = 1.2, MOST = 2.0, STEP = 0.02;
    // Out of the marker on each side, and along it
    private static final double[][] OUT = { { -1, 0 }, { 0, -1 }, { 1, 0 }, { 0, 1 } };
    private static final double[][] ALONG = { { 0, 1 }, { 1, 0 }, { 0, 1 }, { 1, 0 } };

    private static final class Rim {
        final double[][] ends = new double[4][KEPT]; // where the paper ended on each side, the last times
        final int[] count = new int[4];
        final double[] table = { 1, 1, 1, 1 };       // how much it looks like the table beside it
        double bright = -1, alike; // how bright the table is there (0 to 255; -1: not known), and how much that varies

        double end(int side) {
            if (count[side] < 3) {
                return Double.NaN;
            }
            final double[] all = Arrays.copyOf(ends[side], Math.min(count[side], KEPT));
            Arrays.sort(all);
            return all[all.length / 2];
        }
    }

    private final Rim[] rims = new Rim[COUNT];
    private byte[] gray;
    private int width, height, row;

    void forget(int number) {
        rims[number] = null;
    }

    /** From a square, -1 to 1, to these four corners (x to its right, y down). null: they aren't a square seen from anywhere */
    static double[][] way(double[] c) {
        final double[][] m = new double[8][];
        for (int i = 0; i < 4; i++) {
            final double x = ((i == 0) || (i == 3)) ? -1 : 1, y = (i < 2) ? -1 : 1;
            m[2 * i] = new double[] { x, y, 1, 0, 0, 0, -c[2 * i] * x, -c[2 * i] * y, c[2 * i] };
            m[2 * i + 1] = new double[] { 0, 0, 0, x, y, 1, -c[2 * i + 1] * x, -c[2 * i + 1] * y, c[2 * i + 1] };
        }
        final double[] h = Algebra.solve(m);
        return (h == null) ? null : new double[][] { { h[0], h[1], h[2] }, { h[3], h[4], h[5] }, { h[6], h[7], 1 } };
    }

    /** The next picture: a marker has these corners in it (pixels). known: where all of them are (null: not known) */
    void look(byte[] newGray, int newWidth, int newHeight, int newRow, int number, double[] corners, Table.Marker[] known) {
        gray = newGray;
        width = newWidth;
        height = newHeight;
        row = newRow;
        final double[][] way = way(corners);
        if (way == null) {
            return;
        }
        // Its black and its white: some of its squares are always white
        final double[] inside = new double[4 * LINES * 4];
        int n = 0;
        for (int side = 0; side < 4; side++) {
            for (int line = 0; line < LINES; line++) {
                for (int k = 0; k < 4; k++) {
                    inside[n++] = at(way, side, 0.1 + 0.25 * k, line);
                }
            }
        }
        final double dark = share(inside, n, 0.1), bright = share(inside, n, 0.93), contrast = bright - dark;
        if (!(contrast > 30)) { // (also when some of it isn't in the picture)
            return;
        }
        final Rim rim = (rims[number] == null) ? rims[number] = new Rim() : rims[number];
        final double[] beside = new double[4], uneven = new double[4];
        for (int side = 0; side < 4; side++) {
            final double end = end(way, side, dark, contrast);
            if (!Double.isNaN(end)) {
                rim.ends[side][rim.count[side]++ % KEPT] = end;
            }
            // What comes after the paper there
            final double from = Double.isNaN(rim.end(side)) ? USUAL : rim.end(side);
            final double[] strip = new double[4 * LINES];
            n = 0;
            for (int line = 0; line < LINES; line++) {
                for (int k = 0; k < 4; k++) {
                    strip[n++] = at(way, side, from + 0.15 + 0.08 * k, line);
                }
            }
            beside[side] = share(strip, n, 0.5);
            uneven[side] = share(strip, n, 0.85) - share(strip, n, 0.15);
        }

        // The table goes on there where the other markers are, and where it looks like that
        final boolean[] inner = inner(number, known);
        double table = 0, rough = 0;
        n = 0;
        for (int side = 0; side < 4; side++) {
            if (inner[side] && !Double.isNaN(beside[side]) && !Double.isNaN(uneven[side])) {
                table += beside[side];
                rough += uneven[side];
                n++;
            }
        }
        if (n == 0) { // (it's the only one, or they are just outside: then what most sides look like)
            table = share(beside.clone(), 4, 0.4);
            rough = 0;
            n = 1;
        }
        if (Double.isNaN(table)) {
            return;
        }
        final double alike = Math.max(0.12 * contrast, Math.min(0.7 * rough / n, 0.25 * contrast));
        rim.bright = (rim.bright < 0) ? table / n : rim.bright + 0.3 * (table / n - rim.bright);
        rim.alike = alike;
        for (int side = 0; side < 4; side++) {
            if (inner[side]) {
                rim.table[side] = 1;
            } else if (!Double.isNaN(beside[side])) {
                rim.table[side] += 0.12 * (((Math.abs(beside[side] - table / n) < alike) ? 1 : 0) - rim.table[side]);
            }
        }
    }

    /** Where the paper ends on this side; NaN: that can't be told */
    private double end(double[][] way, int side, double dark, double contrast) {
        final double[] ends = new double[LINES];
        final int steps = (int) ((MOST - 1.02) / STEP);
        int found = 0;
        for (int line = 0; line < LINES; line++) {
            // Outwards: it gets brighter, up to the paper's white, and then darker again. The paper ends where that's over
            double most = -1;
            boolean falls = false, missing = false;
            for (int k = 0; k < steps; k++) {
                final double here = at(way, side, 1.02 + k * STEP, line), next = at(way, side, 1.02 + (k + 2) * STEP, line);
                if (Double.isNaN(next)) {
                    missing = true; // (the picture ends there)
                    break;
                }
                most = Math.max(most, here);
                falls |= most - here > Math.max(0.1 * contrast, 0.25 * (most - dark));
                if (falls && (next > here - 0.03 * contrast)) {
                    ends[found++] = 1.02 + k * STEP;
                    break;
                }
            }
            if (!falls && !missing && (most < dark + 0.25 * contrast)) {
                ends[found++] = 1.03; // (a dark table, and no white at all before it)
            }
        }
        if (found < 6) {
            return Double.NaN;
        }
        Arrays.sort(ends, 0, found);
        // (somebody's finger, or a thing that lies there)
        return (ends[found - 1 - found / 5] - ends[found / 5] > 0.16) ? Double.NaN : ends[Math.min(found - 1, found * 2 / 3)];
    }

    /** On which sides the other markers are */
    private static boolean[] inner(int number, Table.Marker[] known) {
        final boolean[] result = new boolean[4];
        final Table.Marker mine = known[number];
        double[] middle = new double[3];
        int others = 0;
        for (int i = 0; i < COUNT; i++) {
            if ((i != number) && (known[i] != null)) {
                middle = Algebra.plus(middle, known[i].place);
                others++;
            }
        }
        if ((mine == null) || (others == 0)) {
            return result;
        }
        // (on its paper: x to the right, y up)
        final double[] there = Algebra.back(mine.turn, Algebra.minus(Algebra.times(middle, 1.0 / others), mine.place));
        final double far = Math.max(Math.hypot(there[0], there[1]), 1e-6);
        for (int side = 0; side < 4; side++) {
            result[side] = (there[0] * OUT[side][0] - there[1] * OUT[side][1]) / far > 0.4;
        }
        return result;
    }

    /** How bright the picture is so far out on this side, on one of the lines there. NaN: that isn't in it */
    private double at(double[][] way, int side, double far, int line) {
        final double along = -0.8 + 1.6 * line / (LINES - 1);
        final double u = OUT[side][0] * far + ALONG[side][0] * along, v = OUT[side][1] * far + ALONG[side][1] * along;
        final double z = way[2][0] * u + way[2][1] * v + way[2][2];
        final double x = (way[0][0] * u + way[0][1] * v + way[0][2]) / z - 0.5;
        final double y = (way[1][0] * u + way[1][1] * v + way[1][2]) / z - 0.5;
        if (!(z > 0) || !(x >= 0) || !(y >= 0) || (x >= width - 1) || (y >= height - 1)) {
            return Double.NaN;
        }
        final int left = (int) x, top = (int) y, here = top * row + left;
        final double a = x - left, b = y - top;
        return (1 - b) * ((1 - a) * (gray[here] & 255) + a * (gray[here + 1] & 255)) +
               b * ((1 - a) * (gray[here + row] & 255) + a * (gray[here + row + 1] & 255));
    }

    /** The value that this share of them is below. NaN: more than a third of them isn't known */
    private static double share(double[] values, int count, double part) {
        final double[] sorted = Arrays.copyOf(values, count);
        Arrays.sort(sorted); // (NaN comes last)
        int good = count;
        while ((good > 0) && Double.isNaN(sorted[good - 1])) {
            good--;
        }
        return (good * 3 < count * 2) ? Double.NaN : sorted[Math.min(good - 1, (int) (part * good))];
    }

    /** What the painter needs to know of it: its corners in the picture (as shares of its width and height), how far it's
     * painted over on each side, how much of the colors comes from there, how soft the edge is, and how bright the table is
     * and how much that varies (0 to 1; less than 0: not known). size: how large the marker is seen (pixels) */
    double[] mark(int number, double[] corners, double size) {
        final double[] result = Arrays.copyOf(corners, 19);
        final Rim rim = rims[number];
        // (a bit more than the paper, which may be a little curled or blurred)
        final double soft = Math.min(0.2, 0.05 + 3 / Math.max(size, 1));
        double sum = 0, most = 0;
        int n = 0;
        for (int side = 0; (side < 4) && (rim != null); side++) {
            final double end = rim.end(side);
            if (!Double.isNaN(end)) {
                sum += end;
                n++;
            }
            most = Math.max(most, rim.table[side]);
        }
        for (int side = 0; side < 4; side++) {
            final double end = (rim == null) ? Double.NaN : rim.end(side);
            result[8 + side] = (!Double.isNaN(end) ? end : (n > 0) ? sum / n : USUAL) + soft;
            result[12 + side] = ((rim == null) || (most < 0.5)) ? 1 : Math.max(0, Math.min(1, (rim.table[side] - 0.3) / 0.4));
        }
        result[16] = soft;
        result[17] = (rim == null) ? -1 : rim.bright / 255;
        result[18] = (rim == null) ? 1 : rim.alike / 255;
        return result;
    }
}
