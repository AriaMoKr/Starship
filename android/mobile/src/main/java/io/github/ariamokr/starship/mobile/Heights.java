package io.github.ariamokr.starship.mobile;

import java.util.Arrays;
import java.util.Locale;

/**
 * How high a table is, from many measured heights. The depth picture gives them (ArCamera). Each one is rough, but a table is level: most of
 * them agree, and several pictures one after the other say it well enough.
 * All of it in meters, in the AR service's own world, where up is up.
 */
final class Heights {
    private static final float CLOSE = 0.03f; // so far apart they still belong to one surface
    private static final int PICTURES = 12, LEAST = 6;

    private final float share; // so much of a picture's heights has to lie on the surface
    private final long fresh;  // (milliseconds: what's older doesn't say anything any more)
    private final float[] found = new float[PICTURES]; // what the last pictures said
    private final long[] when = new long[PICTURES];
    private int count, next;
    private boolean known;
    private float height;

    Heights(float share, long fresh) {
        this.share = share;
        this.fresh = fresh;
    }

    void clear() {
        count = next = 0;
        known = false;
    }

    /** One picture's heights: the first so many of all. (They get sorted.) least: at least so many have to lie on the surface */
    void add(float[] all, int many, int least, long now) {
        final float at = surface(all, many, least);
        if (!Float.isNaN(at)) {
            add(at, now);
        }
    }

    /** How high the surface is that most of them lie on. (They get sorted.) NaN: there's none */
    float surface(float[] all, int many, int least) {
        Arrays.sort(all, 0, many);
        int most = 0, at = 0;
        for (int first = 0, last = 0; last < many; last++) {
            while (all[last] - all[first] > CLOSE) {
                first++;
            }
            if (last - first + 1 > most) {
                most = last - first + 1;
                at = first;
            }
        }
        // (else it sees all kinds of things, or next to nothing)
        return ((most < least) || (most < many * share)) ? Float.NaN : all[at + most / 2];
    }

    /** So high was it in one picture */
    void add(float at, long now) {
        found[next] = at;
        when[next] = now;
        next = (next + 1) % PICTURES;
        count = Math.min(count + 1, PICTURES);
        final float[] sorted = Arrays.copyOf(found, count);
        Arrays.sort(sorted);
        // (the odd one out doesn't count: the middle half of them has to agree)
        known = (count >= LEAST) && (sorted[count * 3 / 4] - sorted[count / 4] < CLOSE);
        if (known) {
            height = sorted[count / 2];
        }
    }

    boolean known(long now) {
        int young = 0;
        for (int i = 0; i < count; i++) {
            young += (now - when[i] < fresh) ? 1 : 0;
        }
        return known && (young >= LEAST);
    }

    float height() {
        return height;
    }

    /**
     * The way from the camera to something that it sees, for each meter that this is away from the camera's plane.
     * eye: the camera's place and turn (x, y, z, and the four numbers of a quaternion). toX, toY: where in its picture (tangents)
     */
    static void way(float[] eye, float toX, float toY, float[] way) {
        final float x = eye[3], y = eye[4], z = eye[5], w = eye[6];
        way[0] = (1 - 2 * (y * y + z * z)) * toX + 2 * (x * y - z * w) * toY - 2 * (x * z + y * w);
        way[1] = 2 * (x * y + z * w) * toX + (1 - 2 * (x * x + z * z)) * toY - 2 * (y * z - x * w);
        way[2] = 2 * (x * z - y * w) * toX + 2 * (y * z + x * w) * toY - (1 - 2 * (x * x + y * y));
    }

    /**
     * How wide what lies at this height is: the standard deviation across its narrower way. (A box of 25 cm: 0.07, a table of 60 cm: 0.17.)
     * x, z: where on the level each of the heights is. (heights: null, and all of them count)
     */
    static float wide(float[] heights, float[] x, float[] z, int many, float at) {
        double n = 0, toX = 0, toZ = 0, xx = 0, zz = 0, xz = 0;
        for (int i = 0; i < many; i++) {
            if ((heights == null) || (Math.abs(heights[i] - at) < CLOSE / 2)) {
                n++;
                toX += x[i];
                toZ += z[i];
                xx += x[i] * x[i];
                zz += z[i] * z[i];
                xz += x[i] * z[i];
            }
        }
        if (n < 2) {
            return 0;
        }
        final double a = xx / n - toX * toX / (n * n), b = zz / n - toZ * toZ / (n * n), c = xz / n - toX * toZ / (n * n);
        return (float) Math.sqrt(Math.max(0, (a + b) / 2 - Math.hypot((a - b) / 2, c)));
    }

    /** At which heights most of them are, for the log: ": 210, at -0.52 80, at -1.24 41" */
    static String most(float[] all, int many) {
        final StringBuilder words = new StringBuilder(": " + many);
        int left = many;
        for (int group = 0; (group < 4) && (left > 0); group++) {
            Arrays.sort(all, 0, left);
            int most = 0, at = 0;
            for (int first = 0, last = 0; last < left; last++) {
                while (all[last] - all[first] > CLOSE) {
                    first++;
                }
                if (last - first + 1 > most) {
                    most = last - first + 1;
                    at = first;
                }
            }
            words.append(String.format(Locale.US, ", at %.2f %d", all[at + most / 2], most));
            System.arraycopy(all, at + most, all, at, left - at - most);
            left -= most;
        }
        return words.toString();
    }
}
