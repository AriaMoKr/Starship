package io.github.ariamokr.starship.view;

import io.github.ariamokr.starship.markers.Algebra;
import io.github.ariamokr.starship.markers.Camera;

/**
 * The miniature's picture always comes a bit later than the room's of the same moment. So on the screen the room's newest one
 * gets the miniature's last one, moved to where that belongs in it. For this, the miniature is taken for a picture that lies
 * on the table, and stands upright at its far end. So the ground stays exactly where it is. What flies above it is a bit off:
 * by 2 to 4 pixels for each centimeter that the tablet has been moved since then, which mostly was a tenth of a second ago.
 */
final class Shift {
    /** The miniature's picture shows this much more than the camera's, as a share of that, on each side. When the tablet turns,
     * there has to be something at the edge, too */
    static final double MARGIN = 0.05;

    // How far behind the middle it stands upright, in meters: with less, the ground at the back would move, and with more, what
    // flies. From high above, that's mostly seen against the ground, but not in a flat view. (Tried with ground, buildings, ships
    // and Meteo's rocks, seen from everywhere)
    private static final double LEAST_BEHIND = 0.2, MOST_BEHIND = 0.7, FLAT = 0.2, STEEP = 0.55; // (these two: the sine of how steep)
    // How much the view may have changed: the direction to the miniature (cosine), and the distance
    private static final double SAME_SIDE = Math.cos(Math.toRadians(20)), NEARER = 1.4;

    private Shift() {
    }

    /**
     * From places in the camera's picture to those in the miniature's. Both pictures go from (0, 0) at the upper left to (1, 1).
     *
     * @param then where the camera was when it saw what the miniature was drawn for (upright, as now)
     * @param now where it was at the picture on the screen
     * @param width of the upright picture in pixels, for both
     * @param middle the miniature's, on the table
     * @return two matrices for p = (x, y, 1), each column by column: for the ground, and for what stands upright. And a vector w:
     * where w . p is above 0, it's the second one. null: the tablet has been moved too far since then
     */
    static float[] way(Camera then, Camera now, double width, double height, double[] middle) {
        final double[][] same = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
        final float[] result = new float[21];
        if (then == now) {
            put(same, result, 0);
            put(same, result, 9);
            return result;
        }
        final double[] from = Algebra.minus(then.place, middle), to = Algebra.minus(now.place, middle);
        final double far = Algebra.length(from), near = Algebra.length(to);
        if ((far < 0.05) || (near < 0.05) || (Algebra.dot(from, to) < SAME_SIDE * far * near) || (far > near * NEARER) ||
            (near > far * NEARER)) {
            return null;
        }
        // A line of sight of the camera now: now.turn * sight * p. And where a direction of the camera then is in its picture
        final double[][] sight = Algebra.times(now.turn, new double[][] { { width / now.focal, 0, -now.middleX / now.focal },
                                                                          { 0, -height / now.focal, now.middleY / now.focal },
                                                                          { 0, 0, -1 } });
        final double[][] t = then.turn;
        final double[][] pixel = Algebra.times(new double[][] { { then.focal / width, 0, -then.middleX / width },
                                                                { 0, -then.focal / height, -then.middleY / height },
                                                                { 0, 0, -1 } },
                                               new double[][] { { t[0][0], t[1][0], t[2][0] },
                                                                { t[0][1], t[1][1], t[2][1] },
                                                                { t[0][2], t[1][2], t[2][2] } });
        final double[] moved = Algebra.minus(now.place, then.place), up = { 0, 1, 0 };
        final double aside = Math.hypot(to[0], to[2]);
        final double[] front = (aside < 0.1) ? up : new double[] { to[0] / aside, 0, to[2] / aside };
        // How far the camera is from the ground, and from the upright part
        final double steep = Math.max(0, Math.min(1, (to[1] / near - FLAT) / (STEEP - FLAT)));
        final double above = to[1], before = aside + LEAST_BEHIND + steep * (MOST_BEHIND - LEAST_BEHIND);
        final boolean ground = above > 0.03, upright = aside >= 0.1;
        put(Algebra.times(pixel, Algebra.times(board(ground ? up : front, ground ? above : before, moved), sight)), result, 0);
        put(Algebra.times(pixel, Algebra.times(board(upright ? front : up, upright ? before : above, moved), sight)), result, 9);
        // Whichever of both a line of sight meets first
        for (int j = 0; (j < 3) && ground && upright; j++) {
            for (int i = 0; i < 3; i++) {
                result[18 + j] += (float) ((before * up[i] - above * front[i]) * sight[i][j]);
            }
        }
        return result;
    }

    /** Where a line of sight q meets a board, seen from where the camera was then: in the direction of this * q. The board: which way
     * it looks, and how far the camera is before it now */
    private static double[][] board(double[] looks, double before, double[] moved) {
        final double[][] result = new double[3][3];
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 3; j++) {
                result[i][j] = ((i == j) ? before : 0) - moved[i] * looks[j];
            }
        }
        return result;
    }

    private static void put(double[][] way, float[] to, int at) {
        for (int j = 0; j < 3; j++) {
            to[at + 3 * j] = (float) ((way[0][j] + MARGIN * way[2][j]) / (1 + 2 * MARGIN));
            to[at + 3 * j + 1] = (float) ((way[1][j] + MARGIN * way[2][j]) / (1 + 2 * MARGIN));
            to[at + 3 * j + 2] = (float) way[2][j];
        }
    }
}
