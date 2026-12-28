package io.github.ariamokr.starship.markers;

import java.util.ArrayList;
import java.util.List;

/**
 * Finds the four printed markers (android/make_markers.py) in a camera's picture: a black square with 4 x 4 smaller ones in
 * it, some of them white. They may stand or lie, and they may be cut out along the black square: only what's inside counts,
 * the white pattern and the black around it. So it's found on a black table, too.
 *
 * First the bright spots. Whatever a spot's shape is, seen from the side it's squeezed evenly: its extent in all directions
 * tells how the marker would have to lie, and how it's lopsided tells how it would be turned. Whether that's true shows when
 * the pattern is laid over the picture and moved until it fits best.
 */
public final class Markers {
    /** The squares of the four, row by row; 1 is white. (make_markers.py prints them) */
    public static final int[] CODES = { 0b0000010000111111, 0b0000110110100011, 0b0001110010101100, 0b0101010100100101 };

    public static final class Found {
        public int number; // 0 to 3
        /** Of the black square: the upper left one as it's printed, then clockwise. In pixels, from the picture's upper left
         * corner (the middle of the first pixel is at 0.5) */
        public final double[] corners = new double[8];
        public double x, y;  // its middle
        public double size;  // the shortest side
        public double fits;  // how well: 1 is perfect
        // From the marker's squares, counted from its middle, to the picture
        final double[] way = new double[8];
        double middleX, middleY;
        double soft; // how soft its edges are, in squares
    }

    // One of the spots that a pattern can be seen as: all white squares, or those that hang together
    private static final class Shape {
        int number, cells;
        double x, y;         // its middle, in squares from the marker's
        double a, b, c;      // the inverse of its extent: a lower triangle
        double solid;        // its area compared with its extent; from the side it's the same
        double re1, im1, re3, im3; // how it's lopsided, once its extent is made round (turned by an angle, by three times it)
    }

    // A place where a marker could be
    private static final class Guess {
        int number;
        double a, b, c, d, x, y; // from its squares to the picture
        double fits;
    }

    private static final Shape[] SHAPES = shapes();
    private static final double SOLID_LEAST = solid(false), SOLID_MOST = solid(true);
    private static final int LEVELS = 6, TILE = 64;
    private static final int NEAR = 6;      // what's around a pixel: so many squares of 4 x 4 pixels to each side
    private static final int MORE = 10;     // how much brighter than what's around it a spot has to be
    private static final double PART = 0.3; // and that, compared with the brightest near it
    private static final double BLUR = 0.2; // how much wider the blur makes everything (its square)
    private static final int TRIES = 16;    // so many guesses of each level are looked at closely
    private static final double ALIKE = 0.55; // how alike a guess has to be
    private static final int KEPT = 4;      // and so many of each spot
    private static final double LEAST = 13; // the shortest side that a marker may have, in pixels
    private static final double REACH = 2.8; // how far from its middle the pattern is compared, in squares (the edge is at 3)
    /** What fits less than this can be something else. (where a marker is known to be, a bit less is enough) */
    public static final double SURE = 0.965;
    private static final double LIKELY = 0.94;
    private static final double SOFTEST = 0.6; // when edges are softer than this (in squares), nearly any spot fits

    // The picture, and each time half as large. Of the smaller ones only those parts are made that are needed
    private final byte[][] level = new byte[LEVELS][];
    private final int[] width = new int[LEVELS], height = new int[LEVELS], stride = new int[LEVELS];
    private final int[][] made = new int[LEVELS][];
    private final int[] tiles = new int[LEVELS];
    private int now;

    // The bright spots
    // How much light, that times x, y, xx, xy, yy, xxx, xxy, xyy, yyy, and the light's squares
    private static final int SUMS = 11;
    private int[] columns = new int[0], limit = new int[0], mean = new int[0], most = new int[0], tops = new int[0];
    private int[] runStart = new int[0], runEnd = new int[0], runSpot = new int[0];
    private int[] lastStart = new int[0], lastEnd = new int[0], lastSpot = new int[0];
    private int runs, lastRuns, before, spots;
    private int[] parent = new int[4096];
    private double[] sums = new double[4096 * SUMS];
    private final List<Guess> guesses = new ArrayList<>();
    private final double[] offs = new double[36];

    // The picture where the pattern is compared with it
    private final double[] picture = new double[Pattern.MOST * Pattern.MOST], weight = new double[Pattern.MOST * Pattern.MOST];
    private final double[] by = new double[Pattern.ALL];
    private static final double GROWN = 0.4; // how much larger white usually looks than it is, on each side (pixels)
    private static final double GROWN_OFF = 0.3, APART_OFF = 0.2; // how far that's usually off, and how far sideways and up
    private double gain, base, fits, spread;

    /** The picture to look at: a byte for each pixel, rowLength for each row. It has to stay as it is until the last call */
    public void picture(byte[] gray, int w, int h, int rowLength) {
        now++;
        level[0] = gray;
        width[0] = w;
        height[0] = h;
        stride[0] = rowLength;
        for (int i = 1; i < LEVELS; i++) {
            final int pw = width[i - 1] / 2, ph = height[i - 1] / 2;
            width[i] = stride[i] = pw;
            height[i] = ph;
            tiles[i] = (pw + TILE - 1) / TILE;
            final int all = tiles[i] * ((ph + TILE - 1) / TILE);
            if ((level[i] == null) || (level[i].length < pw * ph)) {
                level[i] = new byte[pw * ph];
            }
            if ((made[i] == null) || (made[i].length < all)) {
                made[i] = new int[all];
            }
        }
    }

    /** Makes this part of a smaller picture, if it isn't there yet */
    private void need(int at, int x0, int y0, int x1, int y1) {
        if (at == 0) {
            return;
        }
        final int fromX = Math.max(x0, 0) / TILE, toX = Math.min(x1, width[at] - 1) / TILE;
        final int fromY = Math.max(y0, 0) / TILE, toY = Math.min(y1, height[at] - 1) / TILE;
        for (int ty = fromY; ty <= toY; ty++) {
            for (int tx = fromX; tx <= toX; tx++) {
                if (made[at][ty * tiles[at] + tx] == now) {
                    continue;
                }
                made[at][ty * tiles[at] + tx] = now;
                final int left = tx * TILE, top = ty * TILE;
                final int right = Math.min(left + TILE, width[at]), bottom = Math.min(top + TILE, height[at]);
                need(at - 1, 2 * left, 2 * top, 2 * right - 1, 2 * bottom - 1);
                final byte[] from = level[at - 1], to = level[at];
                final int row = stride[at - 1];
                for (int y = top; y < bottom; y++) {
                    int p = 2 * y * row + 2 * left, q = y * stride[at] + left;
                    for (int x = left; x < right; x++, p += 2) {
                        to[q++] = (byte) (((from[p] & 255) + (from[p + 1] & 255) + (from[p + row] & 255) +
                                           (from[p + row + 1] & 255) + 2) >> 2);
                    }
                }
            }
        }
    }

    /** Looks for them everywhere. small: also for those that are seen very small (that takes three times as long) */
    public List<Found> find(boolean small) {
        final List<Found> all = new ArrayList<>();
        for (int i = 2; i >= (small ? 0 : 1); i--) {
            spots(i);
            guesses.sort((a, b) -> Double.compare(b.fits, a.fits));
            for (int k = 0; k < Math.min(guesses.size(), TRIES); k++) {
                tryOut(guesses.get(k), all);
            }
        }
        return all;
    }


    private void tryOut(Guess guess, List<Found> all) {
        for (Found one : all) { // (it's part of one that has been found already)
            if (inside(one, guess.x, guess.y)) {
                return;
            }
        }
        Found f = new Found();
        f.number = guess.number;
        f.way[0] = guess.a;
        f.way[1] = guess.b;
        f.way[3] = guess.c;
        f.way[4] = guess.d;
        f.middleX = guess.x;
        f.middleY = guess.y;
        if (!fit(f, true)) {
            return;
        }
        if (f.fits < PERFECT) { // (it may lie one square beside)
            final Found start = new Found();
            copy(f, start);
            f = beside(start, f, 1.2 * squares(f));
        }
        if ((f.size < LEAST) || doubtful(f, (f.size < 20) ? SURE + 0.01 : SURE)) { // (small ones look like many things)
            return;
        }
        for (int i = 0; i < all.size(); i++) {
            final Found other = all.get(i);
            if (other.number == f.number) { // (a reflection, say: the better one is right)
                if (f.fits + 0.001 * Math.min(f.size, 40) > other.fits + 0.001 * Math.min(other.size, 40)) {
                    all.set(i, f);
                }
                return;
            }
        }
        all.add(f);
    }

    private static boolean inside(Found f, double x, double y) {
        for (int i = 0; i < 4; i++) {
            final int j = (i + 1) % 4;
            final double ax = f.corners[2 * i], ay = f.corners[2 * i + 1];
            if ((f.corners[2 * j] - ax) * (y - ay) - (f.corners[2 * j + 1] - ay) * (x - ax) < 0) {
                return false;
            }
        }
        return true;
    }

    /** Looks whether it's still about there, and where exactly. null: no */
    public Found follow(Found before, double dx, double dy) {
        final Found guess = new Found();
        guess.number = before.number;
        System.arraycopy(before.way, 0, guess.way, 0, 8);
        guess.middleX = before.middleX + dx;
        guess.middleY = before.middleY + dy;
        return around(guess);
    }

    /** The same, from where it should be: the four corners */
    public Found look(int number, double[] corners) {
        final Found guess = new Found();
        guess.number = number;
        return fromCorners(guess, corners) ? around(guess) : null;
    }

    /** From about there. A pattern of squares also fits a little when it lies one square beside: so unless it fits very well,
     * all places around are tried */
    private Found around(Found guess) {
        Found best = new Found();
        copy(guess, best);
        if (!fit(best, false)) {
            best = null;
        } else if ((best.fits > PERFECT) && (best.soft < SOFTEST)) {
            return best;
        }
        best = beside(guess, best, Math.max(32, 2 * squares(guess)));
        return (best == null) || doubtful(best, LIKELY) ? null : best;
    }

    private static double squares(Found f) { // how long one of its squares is at most, in pixels
        final double[] h = f.way;
        return Math.sqrt(Math.max(h[0] * h[0] + h[3] * h[3], h[1] * h[1] + h[4] * h[4]));
    }

    /** Whether it could as well be something else, or lie one square beside */
    private boolean doubtful(Found f, double least) {
        if ((f.fits < least) || (f.soft > SOFTEST)) {
            return true;
        }
        if (f.fits > PERFECT) {
            return false;
        }
        final double[] h = f.way;
        final int at = levelFor(f, 3);
        final double scale = 1.0 / (1 << at), a = h[0] * scale, b = h[1] * scale, c = h[3] * scale, d = h[4] * scale;
        final double mx = (f.middleX + h[2]) * scale, my = (f.middleY + h[5]) * scale;
        final double own = compare(at, f.number, a, b, c, d, mx, my);
        double other = 0;
        for (int j = -2; j <= 2; j++) {
            for (int i = -2; i <= 2; i++) {
                if (Math.max(Math.abs(i), Math.abs(j)) == 2) {
                    final double x = 0.5 * i, y = 0.5 * j;
                    other = Math.max(other, compare(at, f.number, a, b, c, d, mx + a * x + b * y, my + c * x + d * y));
                }
            }
        }
        return own < other + 0.1;
    }

    private static final double PERFECT = 0.965; // nothing else fits as well as that

    /** The level at which its squares are at most so many pixels large, on the short side */
    private static int levelFor(Found f, double pixels) {
        final double[] h = f.way;
        final double least = Math.abs(h[0] * h[4] - h[1] * h[3]) / Math.max(squares(f), 1e-9);
        int at = 0;
        while ((at < LEVELS - 1) && (least > pixels * (1 << at))) {
            at++;
        }
        return at;
    }


    /** Tries the places around the guess, so many pixels in each direction. best: what has been found so far, or null */
    private Found beside(Found guess, Found best, double reach) {
        final double[] h = guess.way;
        final double det = h[0] * h[4] - h[1] * h[3], ax = Math.sqrt(h[0] * h[0] + h[3] * h[3]);
        final double ay = Math.sqrt(h[1] * h[1] + h[4] * h[4]), least = det / Math.max(Math.max(ax, ay), 1e-9);
        if (!(least > 0.9)) {
            return best;
        }
        final int at = levelFor(guess, 3);
        final double scale = 1.0 / (1 << at), a = h[0] * scale, b = h[1] * scale, c = h[3] * scale, d = h[4] * scale;
        // Half a square at a time, along its own sides
        final int stepsX = (int) Math.min(MOST_STEPS, Math.ceil(2 * reach / ax)), wideX = 2 * stepsX + 1;
        final int stepsY = (int) Math.min(MOST_STEPS, Math.ceil(2 * reach / ay)), wideY = 2 * stepsY + 1;
        if (alikes.length < wideX * wideY) {
            alikes = new double[wideX * wideY];
        }
        final double mx = (guess.middleX + h[2]) * scale, my = (guess.middleY + h[5]) * scale;
        for (int j = 0, k = 0; j < wideY; j++) {
            for (int i = 0; i < wideX; i++, k++) {
                final double x = 0.5 * (i - stepsX), y = 0.5 * (j - stepsY);
                alikes[k] = compare(at, guess.number, a, b, c, d, mx + a * x + b * y, my + c * x + d * y);
            }
        }
        for (int tries = 0; tries < 4; tries++) {
            int top = -1;
            for (int k = 0; k < wideX * wideY; k++) {
                top = (alikes[k] > ((top < 0) ? 0.5 : alikes[top])) ? k : top;
            }
            if (top < 0) {
                break;
            }
            final int i = top % wideX, j = top / wideX;
            for (int y = Math.max(j - 1, 0); y <= Math.min(j + 1, wideY - 1); y++) {
                for (int x = Math.max(i - 1, 0); x <= Math.min(i + 1, wideX - 1); x++) {
                    alikes[y * wideX + x] = 0;
                }
            }
            final double x = 0.5 * (i - stepsX), y = 0.5 * (j - stepsY);
            final Found f = new Found();
            copy(guess, f);
            f.middleX += h[0] * x + h[1] * y;
            f.middleY += h[3] * x + h[4] * y;
            if (fit(f, false) && ((best == null) || (f.fits > best.fits))) {
                best = f;
            }
        }
        return best;
    }

    private static final int MOST_STEPS = 24;
    private double[] alikes = new double[0];

    private static void copy(Found from, Found to) {
        to.number = from.number;
        System.arraycopy(from.way, 0, to.way, 0, 8);
        to.middleX = from.middleX;
        to.middleY = from.middleY;
    }

    // ---- the bright spots

    private void spots(int at) {
        guesses.clear();
        final int w = width[at], h = height[at], row = stride[at], bw = width[at + 2], bh = height[at + 2];
        if ((bw < 2 * NEAR + 2) || (bh < 2 * NEAR + 2)) {
            return;
        }
        need(at + 2, 0, 0, bw - 1, bh - 1);
        final byte[] gray = level[at], coarse = level[at + 2];
        if (columns.length < bw + 1) {
            columns = new int[bw + 1];
            limit = new int[bw + 1];
            mean = new int[bw + 1];
            most = new int[bw + 1];
            tops = new int[bw + 1];
        }
        if (runStart.length < w / 2 + 2) {
            runStart = new int[w / 2 + 2];
            runEnd = new int[w / 2 + 2];
            runSpot = new int[w / 2 + 2];
            lastStart = new int[w / 2 + 2];
            lastEnd = new int[w / 2 + 2];
            lastSpot = new int[w / 2 + 2];
        }
        java.util.Arrays.fill(columns, 0, bw, 0);
        int below = 0, above = 0; // the rows from above to below are in the columns' sums
        spots = lastRuns = 0;
        for (int y = 0; y < h; y++) {
            final int by = y >> 2;
            if (((y & 3) == 0) && (by < bh)) {
                for (; below < Math.min(by + NEAR + 1, bh); below++) {
                    for (int x = 0, p = below * bw; x < bw; x++, p++) {
                        columns[x] += coarse[p] & 255;
                    }
                }
                for (; above < by - NEAR; above++) {
                    for (int x = 0, p = above * bw; x < bw; x++, p++) {
                        columns[x] -= coarse[p] & 255;
                    }
                }
                int sum = 0;
                for (int x = 0; x < NEAR; x++) {
                    sum += columns[x];
                }
                for (int x = 0; x < bw; x++) {
                    if (x + NEAR < bw) {
                        sum += columns[x + NEAR];
                    }
                    if (x - NEAR - 1 >= 0) {
                        sum -= columns[x - NEAR - 1];
                    }
                    final int count = (below - above) * (Math.min(x + NEAR + 1, bw) - Math.max(x - NEAR, 0));
                    mean[x] = sum / count;
                }
                // (the brightest near it: where there's much light, more is needed, or the paper's edges run together)
                brightest(coarse, bw, bh, by);
                for (int x = 0; x < bw; x++) {
                    limit[x] = mean[x] + Math.max(MORE, (int) (PART * (most[x] - mean[x])));
                }
                limit[bw] = limit[bw - 1];
            }
            runs = before = 0;
            int begin = -1;
            final int p = y * row;
            for (int bx = 0, x = 0; x < w; bx++) {
                final int least = limit[bx], end = (bx < bw) ? x + 4 : w;
                for (; x < end; x++) {
                    if ((gray[p + x] & 255) > least) {
                        begin = (begin < 0) ? x : begin;
                    } else if (begin >= 0) {
                        run(gray, p, begin, x, y);
                        begin = -1;
                    }
                }
            }
            if (begin >= 0) {
                run(gray, p, begin, w, y);
            }
            int[] swap = runStart;
            runStart = lastStart;
            lastStart = swap;
            swap = runEnd;
            runEnd = lastEnd;
            lastEnd = swap;
            swap = runSpot;
            runSpot = lastSpot;
            lastSpot = swap;
            lastRuns = runs;
        }
        // (at a finer level only those that the next one can't show well)
        final double largest = (at == 2) ? 0.1 * w * h : 1800;
        for (int i = 0, k = 0; i < spots; i++, k += SUMS) {
            if (parent[i] == i) {
                final double size = sums[k] * sums[k] / sums[k + 10];
                if ((size >= 14) && (size <= largest)) {
                    spot(at, k, size);
                }
            }
        }
    }

    /** The brightest of the squares around each one in this row of them */
    private void brightest(byte[] coarse, int w, int h, int y) {
        java.util.Arrays.fill(tops, 0, w, 0);
        for (int j = Math.max(y - NEAR, 0); j <= Math.min(y + NEAR, h - 1); j++) {
            for (int x = 0, p = j * w; x < w; x++, p++) {
                tops[x] = Math.max(tops[x], coarse[p] & 255);
            }
        }
        for (int x = 0; x < w; x++) {
            int top = 0;
            for (int i = Math.max(x - NEAR, 0); i <= Math.min(x + NEAR, w - 1); i++) {
                top = Math.max(top, tops[i]);
            }
            most[x] = top;
        }
    }

    /** Bright pixels beside each other in a row */
    private void run(byte[] gray, int row, int begin, int end, int y) {
        // Together with those in the row above that touch them, at a corner too
        int spot = -1;
        while ((before < lastRuns) && (lastEnd[before] < begin)) {
            before++;
        }
        for (int i = before; (i < lastRuns) && (lastStart[i] <= end); i++) {
            final int other = root(lastSpot[i]);
            if (spot < 0) {
                spot = other;
            } else if (other != spot) {
                for (int k = 0, a = spot * SUMS, b = other * SUMS; k < SUMS; k++) {
                    sums[a + k] += sums[b + k];
                }
                parent[other] = spot;
            }
        }
        if (spot < 0) {
            if (spots == parent.length) {
                parent = java.util.Arrays.copyOf(parent, 2 * spots);
                sums = java.util.Arrays.copyOf(sums, 2 * spots * SUMS);
            }
            spot = spots++;
            parent[spot] = spot;
            java.util.Arrays.fill(sums, spot * SUMS, spot * SUMS + SUMS, 0);
        }
        runStart[runs] = begin;
        runEnd[runs] = end;
        runSpot[runs++] = spot;
        // Each pixel counts as much as it's brighter than what's around it: at a soft edge less
        double light = 0, squares = 0, x1 = 0, x2 = 0, x3 = 0;
        if (end - begin > 150) {
            // (no pattern is that wide here)
            light = squares = end - begin;
            x1 = light * (light - 1) / 2;
            x2 = light * light * light / 3;
            x3 = light * light * light * light / 4;
        } else {
            for (int x = begin, i = 0; x < end; x++, i++) {
                final int more = (gray[row + x] & 255) - limit[x >> 2] + MORE, m1 = more * i;
                light += more;
                squares += more * more;
                x1 += m1;
                x2 += m1 * i;
                x3 += (double) (m1 * i) * i;
            }
        }
        // (from the run's beginning to the picture's, and to the pixels' middles)
        final double o = begin + 0.5, v = y + 0.5;
        final double xx = x2 + 2 * o * x1 + o * o * light, xs = x1 + o * light;
        final int k = spot * SUMS;
        sums[k] += light;
        sums[k + 1] += xs;
        sums[k + 2] += v * light;
        sums[k + 3] += xx;
        sums[k + 4] += v * xs;
        sums[k + 5] += v * v * light;
        sums[k + 6] += x3 + 3 * o * x2 + 3 * o * o * x1 + o * o * o * light;
        sums[k + 7] += v * xx;
        sums[k + 8] += v * v * xs;
        sums[k + 9] += v * v * v * light;
        sums[k + 10] += squares;
    }

    private int root(int spot) {
        while (parent[spot] != spot) {
            parent[spot] = parent[parent[spot]];
            spot = parent[spot];
        }
        return spot;
    }

    /** Could this spot be one of the patterns? */
    private void spot(int at, int k, double size) {
        final double n = sums[k], mx = sums[k + 1] / n, my = sums[k + 2] / n;
        final double x2 = sums[k + 3] / n, xy1 = sums[k + 4] / n, y2 = sums[k + 5] / n;
        final double xx = x2 - mx * mx - BLUR, xy = xy1 - mx * my, yy = y2 - my * my - BLUR;
        final double det = xx * yy - xy * xy, half = (xx + yy) / 2;
        final double wide = half + Math.sqrt(Math.max(half * half - det, 0));
        if ((xx < 0.1) || (yy < 0.1) || (det < 0.2) || (wide * wide > 150 * det)) {
            return;
        }
        final double solid = size / Math.sqrt(det);
        if ((solid < 0.68 * SOLID_LEAST) || (solid > 1.45 * SOLID_MOST)) {
            return;
        }
        // What a round spot has to be multiplied with to get this one's extent (a lower triangle), and that the other way round
        final double la = Math.sqrt(xx), lb = xy / la, lc = Math.sqrt(det) / la;
        final double ia = 1 / la, ic = 1 / lc, ib = -lb / (la * lc);
        // How it's lopsided, made round
        final double xxx = sums[k + 6] / n - 3 * mx * x2 + 2 * mx * mx * mx;
        final double xxy = sums[k + 7] / n - 2 * mx * xy1 - my * x2 + 2 * mx * mx * my;
        final double xyy = sums[k + 8] / n - 2 * my * xy1 - mx * y2 + 2 * my * my * mx;
        final double yyy = sums[k + 9] / n - 3 * my * y2 + 2 * my * my * my;
        final double e30 = ia * ia * ia * xxx, e21 = ia * ia * (ib * xxx + ic * xxy);
        final double e12 = ia * (ib * ib * xxx + 2 * ib * ic * xxy + ic * ic * xyy);
        final double e03 = ib * ib * ib * xxx + 3 * ib * ib * ic * xxy + 3 * ib * ic * ic * xyy + ic * ic * ic * yyy;
        final double re1 = e30 + e12, im1 = e21 + e03, re3 = e30 - 3 * e12, im3 = 3 * e21 - e03;

        final double allowed = 0.35 + 12 / size;
        int kept = 0; // guesses of this spot
        for (Shape shape : SHAPES) {
            final double much = solid / shape.solid;
            if ((much < 0.68) || (much > 1.45)) {
                continue;
            }
            // The turns that explain it, about. (Some look alike from three sides)
            for (int step = 0; step < STEPS; step++) {
                final double c = COS[step], s = SIN[step], c3 = COS[3 * step % STEPS], s3 = SIN[3 * step % STEPS];
                final double a = re1 - c * shape.re1 + s * shape.im1, b = im1 - s * shape.re1 - c * shape.im1;
                final double d = re3 - c3 * shape.re3 + s3 * shape.im3, e = im3 - s3 * shape.re3 - c3 * shape.im3;
                offs[step] = a * a + b * b + 0.3 * (d * d + e * e);
            }
            for (int step = 0; step < STEPS; step++) {
                final double off = offs[step];
                if ((off > allowed) || (off > offs[(step + 1) % STEPS]) || (off >= offs[(step + STEPS - 1) % STEPS])) {
                    continue;
                }
                // picture = extent * turn * (the shape's extent)^-1
                final double c = COS[step], s = SIN[step];
                final double r0 = la * c, r1 = -la * s, r2 = lb * c + lc * s, r3 = -lb * s + lc * c;
                final double wa = r0 * shape.a + r1 * shape.b, wb = r1 * shape.c, wc = r2 * shape.a + r3 * shape.b;
                final double wd = r3 * shape.c;
                final double x = mx - wa * shape.x - wb * shape.y, y = my - wc * shape.x - wd * shape.y;
                final double alike = compare(at, shape.number, wa, wb, wc, wd, x, y);
                if (alike < ALIKE) {
                    continue;
                }
                // The best few of each spot
                final int first = guesses.size() - kept;
                Guess guess;
                if (kept < KEPT) {
                    guess = new Guess();
                    guesses.add(guess);
                    kept++;
                } else {
                    guess = guesses.get(first);
                    for (int i = first + 1; i < guesses.size(); i++) {
                        guess = (guesses.get(i).fits < guess.fits) ? guesses.get(i) : guess;
                    }
                    if (guess.fits >= alike) {
                        continue;
                    }
                }
                final double scale = 1 << at;
                guess.number = shape.number;
                guess.a = wa * scale;
                guess.b = wb * scale;
                guess.c = wc * scale;
                guess.d = wd * scale;
                guess.x = x * scale;
                guess.y = y * scale;
                guess.fits = alike;
            }
        }
    }

    /** How alike the picture and the pattern are, in the middles of all 36 squares: 1 is perfect, 0 not at all */
    private double compare(int at, int number, double a, double b, double c, double d, double x, double y) {
        // The outermost ones have to be in the picture
        final double reachX = 2.5 * (Math.abs(a) + Math.abs(b)) + 1.5, reachY = 2.5 * (Math.abs(c) + Math.abs(d)) + 1.5;
        if ((x < reachX) || (y < reachY) || (x > width[at] - reachX) || (y > height[at] - reachY)) {
            return 0;
        }
        need(at, (int) (x - reachX), (int) (y - reachY), (int) (x + reachX), (int) (y + reachY));
        double sum = 0, squares = 0, both = 0;
        int white = 0;
        for (int row = 0; row < 6; row++) {
            for (int column = 0; column < 6; column++) {
                final double px = column - 2.5, py = row - 2.5;
                final double value = bright(at, x + a * px + b * py, y + c * px + d * py);
                sum += value;
                squares += value * value;
                if (isWhite(number, row, column)) {
                    both += value;
                    white++;
                }
            }
        }
        final double mean = sum / 36, spread = squares / 36 - mean * mean, part = white / 36.0;
        return (spread < 36) ? 0 : (both / 36 - mean * part) / Math.sqrt(spread * part * (1 - part));
    }

    /** Its squares with the black frame around them: 6 x 6 */
    public static boolean isWhite(int number, int row, int column) {
        return (row > 0) && (row < 5) && (column > 0) && (column < 5) &&
               ((CODES[number] >> (15 - 4 * (row - 1) - (column - 1))) & 1) != 0;
    }

    // ---- moving the pattern until it fits best

    /** How the marker should look: how bright each sample is (0 black, 1 white), and how that changes with each unknown. Those
     * are the eight numbers of where it lies, how far all white has grown (sideways, and up and down) and how soft its edges
     * are (across the marker's sides and its upper and lower ones; as a logarithm). White grows since cameras show dark tones
     * brighter than they are: the middle of a blurred edge seems to lie further out then */
    private static final class Pattern {
        private static final int MOST = 40, ALL = 13; // samples in each direction, unknowns
        int across, down, edgeCount;
        final double[] x = new double[MOST], y = new double[MOST];
        final double[] value = new double[MOST * MOST], slopes = new double[MOST * MOST * ALL];
        final int[] edges = new int[MOST * MOST]; // the samples where it isn't even
        // How much each sample counts: near the marker's outer edge, what's around it shines in, the softer the further
        final double[] trust = new double[MOST * MOST];
        private final double[] trustX = new double[MOST], trustY = new double[MOST];
        final double[] normal = new double[ALL * ALL];
        double pixelX, pixelY; // a pixel of the whole picture, in squares
        double wideX, wideY; // how soft the edges are, in squares
        double lean; // how much the blur goes along both sides at once: 0 if it's round and the marker seen straight
        // For each sample along a side and each of the five borders between the squares, seen as one from black to white and
        // as one from white to black: how bright, and how that changes with the place and with the softness
        private final double[] linesX = new double[MOST * 40], linesY = new double[MOST * 40];
        // The same for the four rows, and from one row to the next. Also how it changes when the white grows
        private final double[] rows = new double[30], step = new double[25];
        private final int[] kind = new int[5];

        /** way: from its squares to the picture. scale: how large a pixel of the level is. softX, softY: in such pixels */
        void prepare(int code, double[] way, double scale, double growX, double growY, double softX, double softY,
                     double softer, double leaning) {
            final double det = way[0] * way[4] - way[1] * way[3];
            final double ax = Math.sqrt(way[0] * way[0] + way[3] * way[3]), ay = Math.sqrt(way[1] * way[1] + way[4] * way[4]);
            pixelX = ay / det;
            pixelY = ax / det;
            across = samples(scale * pixelX);
            down = samples(scale * pixelY);
            wideX = Math.max(softX * scale * pixelX, softer);
            wideY = Math.max(softY * scale * pixelY, softer);
            line(across, wideX, growX * pixelX, x, linesX);
            line(down, wideY, growY * pixelY, y, linesY);
            // The picture's blur is round, but a marker that's seen from the side is slanted: its acute corners lose more by it
            // than the others. (what a blur does obeys the heat equation: so that's how the pattern changes in both directions)
            final double round = -(way[0] * way[1] + way[3] * way[4]) / (ax * ay), much = 0.45 * wideX * wideY;
            lean = Math.max(-0.95, Math.min(0.95, round + leaning));
            final double slant = lean * much;
            // (what's around the marker shines in as far as the edges are soft)
            inside(across, x, softX * scale * pixelX, trustX);
            inside(down, y, softY * scale * pixelY, trustY);
            edgeCount = 0;
            for (int i = 0; i < across; i++) {
                // The four rows here
                java.util.Arrays.fill(rows, 0);
                final int from = 40 * i;
                for (int r = 0; r < 4; r++) {
                    final int bits = (code >> (12 - 4 * r)) & 15;
                    for (int e = 0; e < 5; e++) {
                        final boolean before = (e > 0) && (((bits >> (4 - e)) & 1) != 0);
                        final boolean after = (e < 4) && (((bits >> (3 - e)) & 1) != 0);
                        if (before != after) {
                            final int q = from + 8 * e + (after ? 0 : 4), o = 5 * (r + 1);
                            final double sign = after ? 1 : -1;
                            rows[o] += sign * linesX[q];
                            rows[o + 1] += sign * linesX[q + 1];
                            rows[o + 2] += linesX[q + 1];
                            rows[o + 3] += sign * linesX[q + 2];
                            rows[o + 4] += sign * linesX[q + 3];
                        }
                    }
                }
                boolean even = true;
                for (int e = 0; e < 5; e++) {
                    for (int k = 0; k < 5; k++) {
                        step[5 * e + k] = rows[5 * (e + 1) + k] - rows[5 * e + k];
                    }
                    kind[e] = 8 * e + ((step[5 * e] > 0) ? 0 : 4);
                    even &= rows[5 * e + 7] == 0;
                }
                final double px = x[i];
                for (int j = 0; j < down; j++) {
                    final int to = 40 * j, k = j * across + i;
                    double bright = 0, tx = 0, ty = 0, gx = 0, gy = 0, bx = 0, by = 0, both = 0, twice = 0;
                    for (int e = 0; e < 5; e++) {
                        final int q = to + kind[e], s = 5 * e;
                        final double v = linesY[q], d = step[s], slope = linesY[q + 1];
                        bright += d * v;
                        tx += step[s + 1] * v;
                        gx += step[s + 2] * v;
                        bx += step[s + 3] * v;
                        ty += d * slope;
                        gy += Math.abs(d) * slope;
                        by += d * linesY[q + 2];
                        both += step[s + 1] * slope;
                        twice += step[s + 4] * linesY[q + 3];
                    }
                    value[k] = bright + slant * (both + 0.5 * slant * twice);
                    trust[k] = trustX[i] * trustY[j];
                    if (even && (gy == 0)) {
                        continue;
                    }
                    edges[edgeCount++] = k;
                    final double py = y[j], tilt = -(tx * px + ty * py);
                    final int m = ALL * k;
                    slopes[m] = tx * px;
                    slopes[m + 1] = tx * py;
                    slopes[m + 2] = tx;
                    slopes[m + 3] = ty * px;
                    slopes[m + 4] = ty * py;
                    slopes[m + 5] = ty;
                    slopes[m + 6] = tilt * px;
                    slopes[m + 7] = tilt * py;
                    slopes[m + 8] = gx * pixelX;
                    slopes[m + 9] = gy * pixelY;
                    slopes[m + 10] = bx;
                    slopes[m + 11] = by;
                    slopes[m + 12] = much * (both + slant * twice);
                }
            }
        }

        private static void inside(int n, double[] at, double soft, double[] to) {
            for (int i = 0; i < n; i++) {
                to[i] = Math.max(0, Math.min(1, (3 - Math.abs(at[i])) / soft - 0.8));
            }
        }

        private static int samples(double pixel) { // one for each pixel, about
            return Math.max(18, Math.min(MOST, (int) Math.ceil(2 * REACH / (1.1 * pixel))));
        }

        private static void line(int n, double soft, double grow, double[] at, double[] to) {
            final double back = 1 / soft;
            for (int i = 0, k = 0; i < n; i++) {
                at[i] = REACH * (2 * i + 1 - n) / n;
                for (int e = -2; e <= 2; e++) {
                    for (int way = 1; way >= -1; way -= 2) { // (black to white: it begins earlier)
                        final double u = (at[i] - e + way * grow) * back, t = u / 1.5;
                        final double slope = ((t <= -1) || (t >= 1)) ? 0 : 0.5 * (1 - t * t) * back;
                        to[k++] = (t <= -1) ? 0 : (t >= 1) ? 1 : 0.5 + t * (0.75 - 0.25 * t * t);
                        to[k++] = slope;
                        to[k++] = -u * slope * soft;
                        to[k++] = ((t <= -1) || (t >= 1)) ? 0 : -t * back * back / 1.5;
                    }
                }
            }
        }

        /** The normal equations' left side, for the first n unknowns; only its upper right half */
        void normals(int n) {
            final double[] to = normal, s = slopes;
            java.util.Arrays.fill(to, 0);
            for (int i = 0; i < edgeCount; i++) {
                final int m = ALL * edges[i];
                final double w = trust[edges[i]];
                for (int a = 0; a < n; a++) {
                    final double sa = w * s[m + a];
                    for (int b = a, q = ALL * a + a; b < n; b++, q++) {
                        to[q] += sa * s[m + b];
                    }
                }
            }
        }
    }

    private static final double SOFT = 0.75, SOFT_OFF = 0.5; // how soft edges usually are (pixels), and how far off (its logarithm)
    private static final double LEAN_OFF = 0.4; // how far the blur is from being round (as far as a correlation)
    private final Pattern pattern = new Pattern();

    /** Moves, turns and bends the pattern over the picture until it fits. rough: the guess is. False: it's something else */
    private boolean fit(Found f, boolean rough) {
        final double[] h = f.way;
        growX = growY = GROWN;
        softX = softY = SOFT;
        leaning = 0;
        // First roughly: with small squares, and so with soft edges, it finds its place from further away
        for (int phase = rough ? 0 : 1; phase < 2; phase++) {
            int at = -1;
            for (int round = 0; round < ((phase == 0) ? 8 : 14); round++) {
                final double turned = h[0] * h[4] - h[1] * h[3];
                final double ax = Math.sqrt(h[0] * h[0] + h[3] * h[3]), ay = Math.sqrt(h[1] * h[1] + h[4] * h[4]);
                final double wide = Math.max(ax, ay), least = turned / Math.max(wide, 1e-9);
                if (!(least > 0.9) || (wide > 0.2 * width[0])) {
                    return false; // (too small, too large or a mirror image)
                }
                int wanted = 0;
                while ((wanted < LEVELS - 1) && (least > ((phase == 0) ? 3 : 8) * (1 << wanted))) {
                    wanted++;
                }
                if ((at < 0) || (round < 4) && (wanted != at)) {
                    at = wanted;
                    changed = true;
                }
                final int unknowns = (phase == 0) ? 8 : Pattern.ALL;
                if (changed) {
                    pattern.prepare(CODES[f.number], h, 1 << at, growX, growY, softX, softY, (phase == 0) ? 0.35 : 0, leaning);
                    pattern.normals(unknowns);
                    System.arraycopy(pattern.trust, 0, weight, 0, pattern.across * pattern.down);
                    changed = false;
                }
                final double moved = step(f, at, unknowns);
                if (moved < 0) {
                    return false;
                }
                if ((round > 0) && (fits < ((phase == 0) ? 0.42 + 0.04 * round : 0.6 + 0.03 * round))) {
                    return false;
                }
                if (!changed && (moved < ((phase == 0) ? 0.15 : 0.02) * (1 << at))) {
                    break;
                }
            }
            if (fits < ((phase == 0) ? 0.55 : 0.8)) {
                return false;
            }
            changed = true;
        }
        f.fits = withoutNoise();
        f.soft = Math.max(pattern.wideX, pattern.wideY);
        return finish(f);
    }

    /** How well it fits when the picture's noise isn't counted. Noise is what changes from sample to sample in both directions;
     * something else than a marker differs from the pattern more evenly */
    private double withoutNoise() {
        final int across = pattern.across, down = pattern.down;
        final double[] trust = pattern.trust, value = pattern.value;
        double sum = 0;
        int count = 0;
        for (int j = 1; j < down - 1; j++) {
            for (int i = 1, k = j * across + 1; i < across - 1; i++, k++) {
                if (trust[k] < 0.5) {
                    continue;
                }
                final double off = 4 * rest(value, k) - 2 * (rest(value, k - 1) + rest(value, k + 1) +
                    rest(value, k - across) + rest(value, k + across)) + rest(value, k - across - 1) +
                    rest(value, k - across + 1) + rest(value, k + across - 1) + rest(value, k + across + 1);
                sum += off * off;
                count++;
            }
        }
        final double noise = sum / (36.0 * Math.max(count, 1)), left = (1 - fits * fits) * spread;
        return fits / Math.sqrt(1 - Math.min(noise, 0.8 * left) / spread);
    }

    private double rest(double[] value, int k) {
        return picture[k] - gain * value[k];
    }

    /** One step towards the best fit (Gauss and Newton's way). How far it has moved the corners, in pixels; -1: impossible */
    private double step(Found f, int at, int unknowns) {
        final double[] h = f.way;
        if (!sample(f, at)) {
            return -1;
        }
        // How bright its white and its black are
        final double[] value = pattern.value;
        final int n = pattern.across * pattern.down;
        final double[] trust = pattern.trust;
        double sw = 0, si = 0, st = 0, sit = 0, stt = 0, un = 0, ui = 0, ut = 0, uii = 0, uit = 0, utt = 0;
        for (int k = 0; k < n; k++) {
            final double v = picture[k], t = value[k], w = weight[k], wv = w * v, wt = w * t;
            sw += w;
            si += wv;
            st += wt;
            sit += wv * t;
            stt += wt * t;
            final double u = trust[k], uv = u * v, us = u * t;
            un += u;
            ui += uv;
            ut += us;
            uii += uv * v;
            uit += uv * t;
            utt += us * t;
        }
        final double cii = uii / un - ui / un * ui / un, ctt = utt / un - ut / un * ut / un, cit = uit / un - ui / un * ut / un;
        final double wtt = stt / sw - st / sw * st / sw, wit = sit / sw - si / sw * st / sw;
        if ((cii < 4) || (ctt < 1e-6) || (wtt < 1e-6)) {
            return -1;
        }
        fits = cit / Math.sqrt(cii * ctt);
        spread = cii;
        gain = wit / wtt;
        base = si / sw - gain * st / sw;
        if (gain < 10) {
            return -1;
        }
        // What's far off isn't the marker: a finger, or a lamp in it
        final double back = 1 / gain;
        final double[] slopes = pattern.slopes, right = side;
        java.util.Arrays.fill(right, 0);
        double weights = 0, trusted = 1e-9;
        for (int k = 0; k < n; k++) {
            final double off = (picture[k] - base) * back - value[k];
            weight[k] = trust[k] / (1 + 9 * off * off);
        }
        final int edgeCount = pattern.edgeCount;
        for (int i = 0; i < edgeCount; i++) {
            final int k = pattern.edges[i], m = Pattern.ALL * k;
            final double off = (picture[k] - base) * back - value[k], w = weight[k], wo = w * off;
            weights += w;
            trusted += trust[k];
            for (int a = 0; a < unknowns; a++) {
                right[a] -= wo * slopes[m + a];
            }
        }
        final double part = weights / trusted;

        // How much nearer one side is than the other: that follows from how much it's squeezed, but for the sign
        final double det = h[0] * h[4] - h[1] * h[3], pixels = 4 * REACH * REACH * det / ((double) (1 << at) * (1 << at));
        final double noise = 0.0036 * Math.max(1, n / pixels);
        final double p = h[0] * h[0] + h[3] * h[3], q = h[0] * h[1] + h[3] * h[4], r = h[1] * h[1] + h[4] * h[4];
        final double half = (p + r) / 2, apart = Math.sqrt(Math.max(half * half - det * det, 0));
        final double large = half + apart, small = Math.max(half - apart, 0), focal = 0.6 * Math.max(width[0], height[0]);
        final double most = Math.sqrt(large) / focal, tilt = Math.sqrt(Math.max(1 - small / large, 0));
        // (the direction in which it's squeezed)
        double vx = q, vy = small - p;
        if (Math.abs(vx) + Math.abs(vy) < 1e-9 * large) {
            vx = 1;
            vy = 0;
        }
        final double length = Math.sqrt(vx * vx + vy * vy);
        vx /= length;
        vy /= length;
        double sign = h[6] * vx + h[7] * vy;
        if (Math.abs(sign) < 0.05 * most) {
            sign = -(h[3] * vx + h[4] * vy); // (most lie on a table: what's higher in the picture is further away)
        }
        final double should = Math.copySign(tilt * most, sign);
        final double firm = noise / (0.16 * tilt * tilt * most * most + 0.04 * most * most);

        final double[] m = solving, normal = pattern.normal;
        for (int a = 0; a < unknowns; a++) {
            for (int b = a, k = Pattern.ALL * a + a; b < unknowns; b++, k++) {
                m[k] = part * normal[k];
            }
            m[Pattern.ALL * a + a] *= 1.0001;
        }
        m[Pattern.ALL * 6 + 6] += firm;
        m[Pattern.ALL * 7 + 7] += firm;
        right[6] += firm * (should * vx - h[6]);
        right[7] += firm * (should * vy - h[7]);
        if (unknowns > 8) {
            // White has usually grown by about as much sideways as up and down, and the edges are as soft
            final double sum = noise / (4 * GROWN_OFF * GROWN_OFF), apart2 = noise / (4 * APART_OFF * APART_OFF), own = sum + apart2;
            final double other = sum - apart2, gx = growX - GROWN, gy = growY - GROWN;
            m[Pattern.ALL * 8 + 8] += own;
            m[Pattern.ALL * 9 + 9] += own;
            m[Pattern.ALL * 8 + 9] += other;
            right[8] += own * gx + other * gy;
            right[9] += own * gy + other * gx;
            final double soft = noise / (SOFT_OFF * SOFT_OFF);
            m[Pattern.ALL * 10 + 10] += soft;
            m[Pattern.ALL * 11 + 11] += soft;
            right[10] += soft * Math.log(softX / SOFT);
            right[11] += soft * Math.log(softY / SOFT);
            final double leans = noise / (LEAN_OFF * LEAN_OFF);
            m[Pattern.ALL * 12 + 12] += leans;
            right[12] += leans * leaning;
        }
        if (!cholesky(m, right, by, unknowns)) {
            return -1;
        }
        // Not further than a square at once
        double moved = 0, squares = 0;
        for (int i = 0; i < 4; i++) {
            final double x = ((i == 0) || (i == 3)) ? -3 : 3, y = (i < 2) ? -3 : 3;
            final double dx = by[0] * x + by[1] * y + by[2], dy = by[3] * x + by[4] * y + by[5];
            squares = Math.max(squares, dx * dx + dy * dy);
            final double u = h[0] * dx + h[1] * dy, v = h[3] * dx + h[4] * dy;
            moved = Math.max(moved, u * u + v * v);
        }
        final double much = Math.min(1, 1.2 / Math.sqrt(Math.max(squares, 1e-12)));
        for (int i = 0; i < unknowns; i++) {
            by[i] *= much;
        }
        if (unknowns > 8) {
            // (not worth a new pattern: less than a fiftieth of a pixel, or a thirtieth of the softness)
            final double gx = limited(growX - by[8], 0.35 / pattern.pixelX), gy = limited(growY - by[9], 0.35 / pattern.pixelY);
            final double bx = Math.min(1.4, Math.max(-0.6, Math.log(softX / SOFT) - limit(by[10])));
            final double sy = Math.min(1.4, Math.max(-0.6, Math.log(softY / SOFT) - limit(by[11])));
            final double leant = Math.max(-1, Math.min(1, leaning - limit(by[12])));
            if ((Math.abs(leant - leaning) > 0.05) || (Math.abs(gx - growX) > 0.02) || (Math.abs(gy - growY) > 0.02) ||
                (Math.abs(bx - Math.log(softX / SOFT)) > 0.03) || (Math.abs(sy - Math.log(softY / SOFT)) > 0.03)) {
                growX = gx;
                growY = gy;
                softX = SOFT * Math.exp(bx);
                softY = SOFT * Math.exp(sy);
                leaning = leant;
                changed = true;
            }
        }
        // The pattern is moved within itself first, and then to the picture as before
        final double d0 = 1 + by[0], d1 = by[1], d2 = by[2], d3 = by[3], d4 = 1 + by[4], d5 = by[5], d6 = by[6], d7 = by[7];
        final double w = h[6] * d2 + h[7] * d5 + 1;
        final double n0 = (h[0] * d0 + h[1] * d3 + h[2] * d6) / w, n1 = (h[0] * d1 + h[1] * d4 + h[2] * d7) / w;
        final double n2 = (h[0] * d2 + h[1] * d5 + h[2]) / w;
        final double n3 = (h[3] * d0 + h[4] * d3 + h[5] * d6) / w, n4 = (h[3] * d1 + h[4] * d4 + h[5] * d7) / w;
        final double n5 = (h[3] * d2 + h[4] * d5 + h[5]) / w;
        final double n6 = (h[6] * d0 + h[7] * d3 + d6) / w, n7 = (h[6] * d1 + h[7] * d4 + d7) / w;
        h[0] = n0;
        h[1] = n1;
        h[2] = n2;
        h[3] = n3;
        h[4] = n4;
        h[5] = n5;
        h[6] = n6;
        h[7] = n7;
        return Math.sqrt(moved);
    }

    private static double limited(double grown, double most) {
        return Math.max(-Math.min(0.8, most), Math.min(Math.min(1.6, most), grown));
    }

    private static double limit(double change) {
        return Math.max(-0.4, Math.min(0.4, change));
    }

    private double growX, growY, softX, softY, leaning;
    private boolean changed;
    private final double[] solving = new double[Pattern.ALL * Pattern.ALL], side = new double[Pattern.ALL];

    /** Solves the first n equations; of m only the upper right half counts. False: impossible */
    private static boolean cholesky(double[] m, double[] right, double[] x, int n) {
        final int row = Pattern.ALL;
        for (int i = 0; i < n; i++) {
            double d = m[row * i + i];
            for (int k = 0; k < i; k++) {
                d -= m[row * k + i] * m[row * k + i];
            }
            if (!(d > 1e-12)) {
                return false;
            }
            final double root = Math.sqrt(d), back = 1 / root;
            m[row * i + i] = root;
            for (int j = i + 1; j < n; j++) {
                double s = m[row * i + j];
                for (int k = 0; k < i; k++) {
                    s -= m[row * k + i] * m[row * k + j];
                }
                m[row * i + j] = s * back;
            }
            double s = right[i];
            for (int k = 0; k < i; k++) {
                s -= m[row * k + i] * x[k];
            }
            x[i] = s * back;
        }
        for (int i = n - 1; i >= 0; i--) {
            double s = x[i];
            for (int j = i + 1; j < n; j++) {
                s -= m[row * i + j] * x[j];
            }
            x[i] = s / m[row * i + i];
        }
        return true;
    }

    /** What the picture shows at all samples. False: a part of them is outside */
    private boolean sample(Found f, int at) {
        final double scale = 1.0 / (1 << at);
        final double[] sampleX = pattern.x, sampleY = pattern.y;
        final int across = pattern.across, down = pattern.down;
        final double[] h = f.way;
        double left = 1e9, right = -1e9, top = 1e9, bottom = -1e9;
        for (int i = 0; i < 4; i++) {
            final double x = ((i == 0) || (i == 3)) ? -REACH : REACH, y = (i < 2) ? -REACH : REACH;
            final double w = 1 + h[6] * x + h[7] * y;
            if (!(w > 0.3)) {
                return false;
            }
            final double u = (f.middleX + (h[0] * x + h[1] * y + h[2]) / w) * scale;
            final double v = (f.middleY + (h[3] * x + h[4] * y + h[5]) / w) * scale;
            left = Math.min(left, u);
            right = Math.max(right, u);
            top = Math.min(top, v);
            bottom = Math.max(bottom, v);
        }
        if (!(left > 1) || !(top > 1) || !(right < width[at] - 1) || !(bottom < height[at] - 1)) {
            return false;
        }
        need(at, (int) left - 1, (int) top - 1, (int) right + 1, (int) bottom + 1);
        final byte[] g = level[at];
        final int row = stride[at];
        final double ox = f.middleX * scale - 0.5, oy = f.middleY * scale - 0.5;
        final double h0 = h[0] * scale, h3 = h[3] * scale;
        for (int j = 0, k = 0; j < down; j++) {
            final double y = sampleY[j], u0 = (h[1] * y + h[2]) * scale, v0 = (h[4] * y + h[5]) * scale, w0 = 1 + h[7] * y;
            for (int i = 0; i < across; i++, k++) {
                final double x = sampleX[i], back = 1 / (w0 + h[6] * x);
                final double u = ox + (h0 * x + u0) * back, v = oy + (h3 * x + v0) * back;
                final int iu = (int) u, iv = (int) v, p = iv * row + iu, q = p + row;
                final double a = u - iu, b = v - iv;
                final double upper = (g[p] & 255) * (1 - a) + (g[p + 1] & 255) * a;
                picture[k] = upper + b * ((g[q] & 255) * (1 - a) + (g[q + 1] & 255) * a - upper);
            }
        }
        return true;
    }

    /** All 36 squares have to be as they should. Then the corners */
    private boolean finish(Found f) {
        final double[] h = f.way, values = new double[36], sampleX = pattern.x, sampleY = pattern.y;
        final int across = pattern.across, down = pattern.down;
        final double[] counts = new double[36];
        for (int j = 0, k = 0; j < down; j++) {
            final double y = sampleY[j] + 3;
            final int row = (int) y;
            final boolean inY = Math.abs(y - row - 0.5) < 0.3;
            for (int i = 0; i < across; i++, k++) {
                final double x = sampleX[i] + 3;
                final int column = (int) x;
                if (inY && (Math.abs(x - column - 0.5) < 0.3)) {
                    values[6 * row + column] += (picture[k] - base) / gain;
                    counts[6 * row + column]++;
                }
            }
        }
        if (gain < 14) {
            return false;
        }
        int wrong = 0;
        for (int i = 0; i < 36; i++) {
            final boolean bright = values[i] > 0.5 * counts[i];
            wrong += (bright != isWhite(f.number, i / 6, i % 6)) ? 1 : 0;
        }
        if (wrong > 1) {
            return false;
        }
        for (int i = 0; i < 4; i++) {
            final double x = ((i == 0) || (i == 3)) ? -3 : 3, y = (i < 2) ? -3 : 3, w = 1 + h[6] * x + h[7] * y;
            f.corners[2 * i] = f.middleX + (h[0] * x + h[1] * y + h[2]) / w;
            f.corners[2 * i + 1] = f.middleY + (h[3] * x + h[4] * y + h[5]) / w;
        }
        f.size = Double.MAX_VALUE;
        for (int i = 0; i < 4; i++) {
            final int j = (i + 1) % 4;
            final double dx = f.corners[2 * i] - f.corners[2 * j], dy = f.corners[2 * i + 1] - f.corners[2 * j + 1];
            f.size = Math.min(f.size, Math.sqrt(dx * dx + dy * dy));
        }
        f.x = f.middleX + h[2];
        f.y = f.middleY + h[5];
        return true;
    }

    private static boolean fromCorners(Found f, double[] c) {
        // u = (h0 x + h1 y + h2) / (1 + h6 x + h7 y), for the corners at -3 and 3
        f.middleX = (c[0] + c[2] + c[4] + c[6]) / 4;
        f.middleY = (c[1] + c[3] + c[5] + c[7]) / 4;
        final double[][] m = new double[8][];
        for (int i = 0; i < 4; i++) {
            final double x = ((i == 0) || (i == 3)) ? -3 : 3, y = (i < 2) ? -3 : 3;
            final double u = c[2 * i] - f.middleX, v = c[2 * i + 1] - f.middleY;
            m[2 * i] = new double[] { x, y, 1, 0, 0, 0, -u * x, -u * y, u };
            m[2 * i + 1] = new double[] { 0, 0, 0, x, y, 1, -v * x, -v * y, v };
        }
        final double[] way = Algebra.solve(m);
        if (way == null) {
            return false;
        }
        System.arraycopy(way, 0, f.way, 0, 8);
        return true;
    }

    /**
     * How exactly the corners of a marker are known that's seen like this: the usual errors of all eight numbers, and how they
     * hang together (their covariance, in pixels). Where the pattern has little white, a corner is less sure than elsewhere
     */
    public static double[][] errors(int number, double[] corners) {
        final Found f = new Found();
        final double[][] unknown = new double[8][8];
        if (!fromCorners(f, corners)) {
            for (int i = 0; i < 8; i++) {
                unknown[i][i] = 1e6;
            }
            return unknown;
        }
        final double[] h = f.way;
        final double det = Math.max(h[0] * h[4] - h[1] * h[3], 1e-6);
        final double ax = Math.hypot(h[0], h[3]), ay = Math.hypot(h[1], h[4]), least = det / Math.max(ax, ay);
        final double coarse = Math.max(1, least / 8); // (as fit() chooses the level, about)
        // One pixel, in squares: across the pattern's upright edges, and across the others
        final double[] pixel = { ay / det, ax / det };
        // A sample is as good as a pixel, but fit() doesn't take more than some in each square
        final double weight = Math.min(det / (coarse * coarse), 50) / (0.06 * 0.06);
        // All that's known comes from the edges between black and white. The last one: how much larger all white looks
        final double[][] m = new double[9][9];
        final double[] slope = new double[9];
        for (int upright = 0; upright < 2; upright++) {
            final double sharp = weight / (3 * 0.75 * coarse * pixel[upright]); // (the square of its slope, across it)
            for (int line = 1; line < 6; line++) {
                for (int along = 1; along < 5; along++) {
                    final boolean before = (upright == 0) ? isWhite(number, along, line - 1) : isWhite(number, line - 1, along);
                    final boolean after = (upright == 0) ? isWhite(number, along, line) : isWhite(number, line, along);
                    if (before == after) {
                        continue;
                    }
                    for (int half = 0; half < 2; half++) {
                        final double there = along - 3 + ((half == 0) ? 0.2113 : 0.7887);
                        final double x = (upright == 0) ? line - 3 : there, y = (upright == 0) ? there : line - 3;
                        final double w = 1 + h[6] * x + h[7] * y;
                        final double px = (h[0] * x + h[1] * y + h[2]) / w, py = (h[3] * x + h[4] * y + h[5]) / w;
                        final double gu = ((upright == 0) ? h[4] : -h[3]) / det, gv = ((upright == 0) ? -h[1] : h[0]) / det;
                        slope[0] = gu * x / w;
                        slope[1] = gu * y / w;
                        slope[2] = gu / w;
                        slope[3] = gv * x / w;
                        slope[4] = gv * y / w;
                        slope[5] = gv / w;
                        slope[6] = -(gu * px + gv * py) * x / w;
                        slope[7] = -(gu * px + gv * py) * y / w;
                        slope[8] = after ? pixel[upright] : -pixel[upright];
                        for (int a = 0; a < 9; a++) {
                            for (int b = 0; b < 9; b++) {
                                m[a][b] += 0.5 * sharp * slope[a] * slope[b];
                            }
                        }
                    }
                }
            }
        }
        final double most = Math.max(ax, ay) / 1400;
        m[6][6] += 1 / (most * most);
        m[7][7] += 1 / (most * most);
        m[8][8] += 1 / (GROWN_OFF * GROWN_OFF);
        final double[][] way = Algebra.inverse(m);
        if (way == null) {
            for (int i = 0; i < 8; i++) {
                unknown[i][i] = 1e6;
            }
            return unknown;
        }
        final double[][] to = new double[8][8];
        for (int i = 0; i < 4; i++) {
            final double x = ((i == 0) || (i == 3)) ? -3 : 3, y = (i < 2) ? -3 : 3, w = 1 + h[6] * x + h[7] * y;
            final double px = (h[0] * x + h[1] * y + h[2]) / w, py = (h[3] * x + h[4] * y + h[5]) / w;
            to[2 * i][0] = to[2 * i + 1][3] = x / w;
            to[2 * i][1] = to[2 * i + 1][4] = y / w;
            to[2 * i][2] = to[2 * i + 1][5] = 1 / w;
            to[2 * i][6] = -px * x / w;
            to[2 * i][7] = -px * y / w;
            to[2 * i + 1][6] = -py * x / w;
            to[2 * i + 1][7] = -py * y / w;
        }
        for (int a = 0; a < 8; a++) {
            for (int b = 0; b < 8; b++) {
                double sum = 0;
                for (int i = 0; i < 8; i++) {
                    for (int j = 0; j < 8; j++) {
                        sum += to[a][i] * way[i][j] * to[b][j];
                    }
                }
                unknown[a][b] = sum;
            }
        }
        return unknown;
    }

    /**
     * What to multiply the eight differences with, so that each of the results is usually about 1. together: how far all four
     * corners may be off in the same way (pixels), alone: and each by itself, beside what errors() says
     */
    static double[][] measure(int number, double[] corners, double together, double alone) {
        final double[][] m = errors(number, corners);
        for (int a = 0; a < 8; a++) {
            for (int b = a % 2; b < 8; b += 2) {
                m[a][b] += together * together;
            }
            m[a][a] += alone * alone;
        }
        final double[][] inverse = Algebra.inverse(m);
        if (inverse == null) { // (it tells nothing)
            final double[][] nothing = new double[8][8];
            for (int i = 0; i < 8; i++) {
                nothing[i][i] = 1e-3;
            }
            return nothing;
        }
        return Algebra.lower(inverse);
    }

    private double bright(int at, double px, double py) {
        final double x = px - 0.5, y = py - 0.5;
        final int i = (int) x, j = (int) y, p = j * stride[at] + i, down = p + stride[at];
        final double a = x - i, b = y - j;
        final byte[] g = level[at];
        return ((g[p] & 255) * (1 - a) + (g[p + 1] & 255) * a) * (1 - b) +
               ((g[down] & 255) * (1 - a) + (g[down + 1] & 255) * a) * b;
    }

    // ---- the shapes that the patterns' white squares have

    private static final int STEPS = 36;
    private static final double[] COS = new double[STEPS], SIN = new double[STEPS];

    static {
        for (int i = 0; i < STEPS; i++) {
            COS[i] = Math.cos(i * 2 * Math.PI / STEPS);
            SIN[i] = Math.sin(i * 2 * Math.PI / STEPS);
        }
    }

    private static double solid(boolean most) {
        double result = SHAPES[0].solid;
        for (Shape one : SHAPES) {
            result = most ? Math.max(result, one.solid) : Math.min(result, one.solid);
        }
        return result;
    }

    private static Shape[] shapes() {
        final List<Shape> all = new ArrayList<>();
        for (int number = 0; number < CODES.length; number++) {
            // Squares that touch at a side are one spot. Of those that only touch at a corner, a picture's blur joins some and
            // others not: so every group that hangs together in any such way. And all of them, for a marker that's very small
            final List<Integer> parts = new ArrayList<>(), groups = new ArrayList<>();
            for (int left = CODES[number]; left != 0;) {
                final int part = grown(Integer.highestOneBit(left), left, false);
                parts.add(part);
                left &= ~part;
            }
            for (int which = 1; which < (1 << parts.size()); which++) {
                int group = 0;
                for (int i = 0; i < parts.size(); i++) {
                    group |= (((which >> i) & 1) != 0) ? parts.get(i) : 0;
                }
                if (grown(Integer.highestOneBit(group), group, true) == group) {
                    groups.add(group);
                }
            }
            if (!groups.contains(CODES[number])) {
                groups.add(CODES[number]);
            }
            for (int group : groups) {
                add(all, number, group);
            }
        }
        return all.toArray(new Shape[0]);
    }

    /** All of these squares that hang together with the first ones: at a side, or at a corner, too */
    private static int grown(int first, int of, boolean corners) {
        int part = first;
        for (int before = 0; before != part;) {
            before = part;
            for (int i = 0; i < 16; i++) {
                for (int j = 0; j < 16; j++) {
                    final int across = Math.abs(i % 4 - j % 4), down = Math.abs(i / 4 - j / 4);
                    final boolean touches = corners ? Math.max(across, down) == 1 : across + down == 1;
                    if (touches && (((part >> (15 - i)) & 1) != 0) && (((of >> (15 - j)) & 1) != 0)) {
                        part |= 1 << (15 - j);
                    }
                }
            }
        }
        return part;
    }

    private static void add(List<Shape> all, int number, int part) {
        final Shape shape = new Shape();
        shape.number = number;
        shape.cells = Integer.bitCount(part);
        if (shape.cells < 3) {
            return; // (nearly everything looks like that)
        }
        double n = 0, x = 0, y = 0, xx = 0, xy = 0, yy = 0;
        for (int i = 0; i < 16; i++) {
            if (((part >> (15 - i)) & 1) != 0) {
                final double px = i % 4 - 1.5, py = i / 4 - 1.5;
                n++;
                x += px;
                y += py;
                xx += px * px + 1 / 12.0;
                xy += px * py;
                yy += py * py + 1 / 12.0;
            }
        }
        shape.x = x / n;
        shape.y = y / n;
        xx = xx / n - shape.x * shape.x;
        xy = xy / n - shape.x * shape.y;
        yy = yy / n - shape.y * shape.y;
        final double det = xx * yy - xy * xy, a = Math.sqrt(xx), c = Math.sqrt(det) / a;
        shape.solid = n / Math.sqrt(det);
        shape.a = 1 / a; // the inverse of the lower triangle (a 0 / b c)
        shape.b = -(xy / a) / (a * c);
        shape.c = 1 / c;
        // How it's lopsided when its extent is made round, as two numbers that turn with it (r^2 z and z^3, z = x + iy)
        for (int i = 0; i < 16; i++) {
            if (((part >> (15 - i)) & 1) != 0) {
                for (int s = 0; s < 64; s++) {
                    final double px = i % 4 - 2 + (s % 8 + 0.5) / 8 - shape.x, py = i / 4 - 2 + (s / 8 + 0.5) / 8 - shape.y;
                    final double u = shape.a * px, v = shape.b * px + shape.c * py;
                    shape.re1 += (u * u + v * v) * u / (64 * n);
                    shape.im1 += (u * u + v * v) * v / (64 * n);
                    shape.re3 += (u * u * u - 3 * u * v * v) / (64 * n);
                    shape.im3 += (3 * u * u * v - v * v * v) / (64 * n);
                }
            }
        }
        for (Shape other : all) {
            if ((other.number == number) && (other.cells == shape.cells) && (Math.abs(other.x - shape.x) < 1e-9) &&
                (Math.abs(other.y - shape.y) < 1e-9)) {
                return;
            }
        }
        all.add(shape);
    }
}
