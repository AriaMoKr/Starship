package io.github.ariamokr.starship.view;

import java.util.Arrays;

/**
 * Which of what the model (Hands) takes for skin really is some. It was made for pictures that people take of themselves. When it
 * looks down on a table it also finds skin in lamp light on the wood, in wooden floors and in white things. None of these is as red as
 * skin is, compared with how yellow and how bright it is. (Blood makes it so, in all of its shades.) And sometimes a part of a hand is
 * missing, in a shadow or because it could be a face: it's just as red, it hangs together with the rest, and the model has at least a
 * suspicion that this is somebody.
 */
final class Skin {
    // (LOW and HIGH: a point's column and line are the low and the high half of its number)
    private static final int SIZE = Hands.SIZE, ALL = SIZE * SIZE, LOW = SIZE - 1, HIGH = 8;
    // The model's kinds: nothing, hair, skin, face, clothes, other things
    private static final int KINDS = 6;
    // From this share on it may be skin, or at least somebody
    static final float SOME = 0.25f;
    private static final float SOMEBODY = 0.08f;
    // Smaller spots are mistakes (points). What's missing in the middle of one and is smaller than this belongs to it: a ring, a nail
    private static final int LEAST = 120, HOLE = 200;
    // From here on it's so bright that it has no color left. And so much redder than it has to be are the parts that were missing
    private static final int WHITE = 205;
    private static final float SURE = 4;

    /** The result: how surely each point is skin (0: not at all), and whether it's rather that of a face */
    final float[] skin = new float[ALL];
    final boolean[] face = new boolean[ALL];

    private final float[] share = new float[ALL], red = new float[ALL];
    private final boolean[] its = new boolean[ALL], somebody = new boolean[ALL], pale = new boolean[ALL], keep = new boolean[ALL];
    private final int[] queue = new int[ALL], seen = new int[ALL];
    private final long[] value = new long[ALL], line = new long[ALL], column = new long[SIZE];
    private int round; // what "seen" has for the points of this search
    private int left, above, right, below; // all of somebody is between these

    /** answer: the model's numbers, KINDS for each point. colors: brightness, blue, red (128: grey) */
    boolean find(float[] answer, byte[] colors) {
        Arrays.fill(skin, 0);
        Arrays.fill(keep, false);
        left = above = SIZE;
        right = below = -1;
        int count = 0;
        for (int i = 0; i < ALL; i++) {
            shares(answer, i);
            count += its[i] ? 1 : 0;
            if (its[i] || somebody[i]) {
                left = Math.min(left, i & LOW);
                right = Math.max(right, i & LOW);
                above = Math.min(above, i >> HIGH);
                below = i >> HIGH;
            }
        }
        if (count < LEAST) {
            return false;
        }
        look(colors);
        for (int i = first(); i >= 0; i = next(i)) {
            keep[i] = its[i] && ((red[i] > 0) || pale[i]);
        }
        round++;
        for (int i = first(); i >= 0; i = next(i)) {
            if (keep[i] && (seen[i] != round)) { // nearly white: does it hang together with something red?
                final int size = spot(i, keep, true);
                int reds = 0;
                for (int k = 0; k < size; k++) {
                    reds += (red[queue[k]] > 0) ? 1 : 0;
                }
                if (reds < Math.max(LEAST / 2, size / 4)) {
                    for (int k = 0; k < size; k++) {
                        keep[queue[k]] = red[queue[k]] > 0;
                    }
                }
            }
        }
        fill(its);
        round++;
        for (int i = first(); i >= 0; i = next(i)) {
            if (keep[i] && (seen[i] != round)) {
                final int size = spot(i, keep, true);
                double sum = 0;
                for (int k = 0; k < size; k++) {
                    sum += red[queue[k]];
                }
                if ((size < LEAST) || (sum < size)) {
                    for (int k = 0; k < size; k++) {
                        keep[queue[k]] = false;
                    }
                }
            }
        }
        // The parts that are missing
        int end = 0;
        for (int i = first(); i >= 0; i = next(i)) {
            if (keep[i]) {
                queue[end++] = i;
            }
        }
        if (end == 0) {
            return false;
        }
        for (int k = 0; k < end; k++) {
            final int i = queue[k], x = i & LOW;
            end = grow(i - 1, x > 0, end);
            end = grow(i + 1, x < SIZE - 1, end);
            end = grow(i - SIZE, i >= SIZE, end);
            end = grow(i + SIZE, i < ALL - SIZE, end);
        }
        fill(null);
        for (int i = first(); i >= 0; i = next(i)) {
            // (at its edge a point's color is half that of what's behind it: there the model is right)
            skin[i] = keep[i] ? Math.max(share[i], 0.9f) : (its[i] && beside(i, keep, true)) ? share[i] : 0;
        }
        return true;
    }

    // From one point to the next, line by line, where somebody could be
    private int first() {
        return above * SIZE + left;
    }

    private int next(int i) {
        return ((i & LOW) < right) ? i + 1 : ((i >> HIGH) < below) ? ((i >> HIGH) + 1) * SIZE + left : -1;
    }

    private int grow(int i, boolean there, int end) {
        if (there && !keep[i] && somebody[i] && (red[i] > SURE)) {
            keep[i] = true;
            queue[end] = i;
            return end + 1;
        }
        return end;
    }

    // ---- the model's numbers. (It leaves it to others to make shares of them)

    private static final float[] EXP = new float[1025]; // of -i / 64

    static {
        for (int i = 0; i < 1024; i++) {
            EXP[i] = (float) Math.exp(-i / 64.0);
        }
    }

    private static float exp(float below) {
        return EXP[Math.min(1024, (int) (below * 64 + 0.5f))];
    }

    private void shares(float[] answer, int i) {
        final int a = i * KINDS;
        final float nobody = Math.max(answer[a], answer[a + 5]),
                    body = Math.max(Math.max(answer[a + 1], answer[a + 2]), Math.max(answer[a + 3], answer[a + 4]));
        if (nobody - body > 3.83f) { // (then it's less than SOMEBODY in any case. Nearly everywhere it's like that)
            share[i] = 0;
            its[i] = somebody[i] = face[i] = false;
            return;
        }
        final float most = Math.max(nobody, body), hand = exp(most - answer[a + 2]), head = exp(most - answer[a + 3]),
                    person = hand + head + exp(most - answer[a + 1]) + exp(most - answer[a + 4]),
                    all = person + exp(most - answer[a]) + exp(most - answer[a + 5]);
        share[i] = (hand + head) / all;
        its[i] = share[i] >= SOME;
        somebody[i] = person >= SOMEBODY * all;
        face[i] = head > hand;
    }

    /** How much two answers of the model differ about where there's skin: from 0 to 1, on average */
    static double apart(float[] one, float[] other) {
        final Skin a = new Skin(), b = new Skin();
        double sum = 0;
        for (int i = 0; i < ALL; i++) {
            a.shares(one, i);
            b.shares(other, i);
            sum += Math.abs(a.share[i] - b.share[i]);
        }
        return sum / ALL;
    }

    // ---- the colors, on average over 5 x 5 points: single ones are noisy

    private void look(byte[] colors) {
        // Four sums in one number, each has 16 bits: how many, brightness, blue, red
        for (int y = above; y <= below; y++) {
            long sum = 0;
            for (int x = left - 2; x <= right; x++) { // (x + 2 comes in, x - 3 goes out)
                if (x + 2 <= right) {
                    final int i = y * SIZE + x + 2;
                    if (its[i] || somebody[i]) {
                        value[i] = 1 | (colors[3 * i] & 255L) << 16 | (colors[3 * i + 1] & 255L) << 32 | (colors[3 * i + 2] & 255L) << 48;
                        sum += value[i];
                    } else {
                        value[i] = 0;
                    }
                }
                sum -= (x - 3 >= left) ? value[y * SIZE + x - 3] : 0;
                if (x >= left) {
                    line[y * SIZE + x] = sum;
                }
            }
        }
        Arrays.fill(column, 0);
        for (int y = above - 2; y <= below; y++) {
            final int in = (y + 2) * SIZE, at = y * SIZE, out = (y - 3) * SIZE;
            for (int x = left; x <= right; x++) {
                column[x] += ((y + 2 <= below) ? line[in + x] : 0) - ((y - 3 >= above) ? line[out + x] : 0);
                if (y >= above) {
                    judge(at + x, column[x]);
                }
            }
        }
    }

    /** How red is it around this point? */
    private void judge(int i, long sums) {
        pale[i] = false;
        red[i] = -99;
        if (its[i] || somebody[i]) {
            final float n = 1f / (sums & 0xFFFF), bright = (sums >> 16 & 0xFFFF) * n, u = (sums >> 32 & 0xFFFF) * n - 128,
                        v = (sums >> 48) * n - 128;
            // (in the dark all colors are weaker)
            final float light = Math.max(0.5f, Math.min(1, bright / 80));
            red[i] = Math.min(v - 5 * light, v - 0.8f * Math.max(0, -u) - 2.5f * light);
            pale[i] = (red[i] <= 0) && (bright >= WHITE) && (v >= 0);
        }
    }

    // ---- points that hang together

    /** All points that hang together with this one and are "wanted", too. They are in the queue then. How many? */
    private int spot(int from, boolean[] of, boolean wanted) {
        int size = 1;
        queue[0] = from;
        seen[from] = round;
        for (int k = 0; k < size; k++) {
            final int i = queue[k], x = i & LOW;
            size = add(i - 1, x > 0, of, wanted, size);
            size = add(i + 1, x < SIZE - 1, of, wanted, size);
            size = add(i - SIZE, i >= SIZE, of, wanted, size);
            size = add(i + SIZE, i < ALL - SIZE, of, wanted, size);
        }
        return size;
    }

    private int add(int i, boolean there, boolean[] of, boolean wanted, int size) {
        if (there && (of[i] == wanted) && (seen[i] != round)) {
            seen[i] = round;
            queue[size] = i;
            return size + 1;
        }
        return size;
    }

    /** Fills the holes in what's kept. inside: only those that lie in there and nowhere at its edge (null: everywhere) */
    private void fill(boolean[] inside) {
        final boolean[] hole = pale; // (it isn't needed any more)
        Arrays.fill(hole, false);
        for (int i = first(); i >= 0; i = next(i)) {
            hole[i] = !keep[i] && ((inside == null) || inside[i]);
        }
        round++;
        for (int i = first(); i >= 0; i = next(i)) {
            if (hole[i] && (seen[i] != round)) {
                final int size = spot(i, hole, true);
                boolean closed = size < HOLE;
                for (int k = 0; closed && (k < size); k++) {
                    closed = (inside != null) ? !beside(queue[k], inside, false) : !open(queue[k]);
                }
                for (int k = 0; closed && (k < size); k++) {
                    keep[queue[k]] = true;
                }
            }
        }
    }

    /** Does it go on there, outside of where somebody could be? */
    private boolean open(int i) {
        final int x = i & LOW, y = i >> HIGH;
        return ((x == left) && (x > 0)) || ((x == right) && (x < SIZE - 1)) || ((y == above) && (y > 0)) ||
            ((y == below) && (y < SIZE - 1));
    }

    /** Is one of the 8 points around this one like that? */
    private static boolean beside(int i, boolean[] of, boolean wanted) {
        final int x = i & LOW, y = i >> HIGH;
        for (int b = Math.max(0, y - 1); b <= Math.min(SIZE - 1, y + 1); b++) {
            for (int a = Math.max(0, x - 1); a <= Math.min(SIZE - 1, x + 1); a++) {
                if (of[b * SIZE + a] == wanted) {
                    return true;
                }
            }
        }
        return false;
    }
}
