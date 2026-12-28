package io.github.ariamokr.starship.view;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.ArrayDeque;
import java.util.Arrays;

/**
 * The game's sound for a video, as the headset sends it (src/port/vr/LiveSound.h): part by part, and with each part which of
 * the camera's pictures was drawn last there. The video shows the miniature of a moment together with the camera's picture
 * that it was drawn for, so the sound of that moment belongs there, too. The game makes it in larger portions, not quite
 * evenly: where it lies is found out from several parts, and stays as it is unless it's clearly somewhere else.
 */
final class FilmSound {
    /** Frames a second, each of them for the left ear and the right one */
    static final int RATE = 32000;
    private static final long FRAME = 1000000000L / RATE; // nanoseconds: 31250
    // One that nobody has taken by then is too old
    private static final long OLD = 6000000000L;
    // How long it takes from a camera's picture until the sound that belongs to it is here, when nothing gets in its way
    private static final long USUAL = 90000000L;
    // What was drawn longer ago (frames) says nothing about it: there's no miniature just now, or the network was stuck
    private static final int FRESH = RATE / 5;
    // So far (frames) it may be beside its place before it's moved: moving can be heard
    private static final int SLACK = RATE / 20, SEVERAL = 13;
    private static final int[] STEPS = {
        7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,    28,
        31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,   118,
        130,   143,   157,   173,   190,   209,   230,   253,   279,   307,   337,   371,   408,   449,   494,
        544,   598,   658,   724,   796,   876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,
        2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,
        9493,  10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
    };
    private static final int[] NEXT = { -1, -1, -1, -1, 2, 4, 6, 8 };

    private static final class Part {
        long first;    // the count of its first frame
        long zero;     // when the count was 0, by this part (System.nanoTime)
        boolean fresh; // it knows that by a picture
        long came;     // when the count was 0, if it has come as quickly as it can. (It was later if it has come later)
        boolean follows; // it goes on where the one before it has ended
        short[] samples;

        int frames() {
            return samples.length / 2;
        }
    }

    private final ArrayDeque<Part> parts = new ArrayDeque<>();
    private final ArrayDeque<Long> before = new ArrayDeque<>(); // the zeros of the last fresh ones that have been taken
    private Part last;
    private long place; // when the count was 0, as it's used now
    private boolean placed, begun;

    /** From the headset. time: now */
    void add(byte[] data, long time) {
        final Part part = unpack(data, time);
        if (part == null) {
            return;
        }
        synchronized (this) {
            part.follows = (last != null) && (part.first == last.first + last.frames());
            last = part;
            parts.add(part);
            while (parts.size() > OLD / (part.frames() * FRAME + 1) + 1) {
                parts.poll();
            }
        }
    }

    private static Part unpack(byte[] data, long time) {
        if (data.length <= 32) {
            return null;
        }
        final ByteBuffer from = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
        final Part part = new Part();
        part.first = from.getLong();
        final long picture = from.getLong(), then = from.getLong();
        part.zero = picture - then * FRAME;
        part.fresh = (picture != 0) && (part.first - then < FRESH);
        part.came = time - USUAL - part.first * FRAME;
        final int[] value = new int[2], step = new int[2];
        for (int ear = 0; ear < 2; ear++) {
            value[ear] = from.getShort();
            step[ear] = Math.min(from.get() & 255, STEPS.length - 1);
            from.get();
        }
        part.samples = new short[2 * from.remaining()];
        for (int i = 0; i < part.samples.length; i++) {
            final int ear = i % 2, code = (data[32 + i / 2] >> (4 * ear)) & 15, size = STEPS[step[ear]];
            int change = size >> 3;
            for (int bit = 4, more = size; bit != 0; bit >>= 1, more >>= 1) {
                change += ((code & bit) != 0) ? more : 0;
            }
            value[ear] = Math.max(-32768, Math.min(32767, value[ear] + (((code & 8) != 0) ? -change : change)));
            step[ear] = Math.max(0, Math.min(STEPS.length - 1, step[ear] + NEXT[code & 7]));
            part.samples[i] = (short) value[ear];
        }
        return part;
    }

    /** The sound from this moment on (System.nanoTime), so many frames of it: left, right, left ... Nothing where there's none.
     * What came before that is forgotten */
    synchronized void take(long from, short[] to, int frames) {
        Arrays.fill(to, 0, 2 * frames, (short) 0);
        for (Part part = parts.peek(); part != null; part = parts.peek()) {
            if (!begun) {
                begun = true;
                find(part);
            }
            // (of whole frames, counted from there)
            final long begin = Math.round((double) (place + part.first * FRAME - from) / FRAME);
            if (begin >= frames) {
                return;
            }
            for (long i = Math.max(begin, 0); i < Math.min(begin + part.frames(), frames); i++) {
                to[(int) (2 * i)] = part.samples[(int) (2 * (i - begin))];
                to[(int) (2 * i + 1)] = part.samples[(int) (2 * (i - begin) + 1)];
            }
            if (begin + part.frames() > frames) {
                return; // (the rest of it is for the next time)
            }
            parts.poll();
            if (part.fresh) {
                before.add(part.zero);
                if (before.size() > SEVERAL) {
                    before.poll();
                }
            }
            begun = false;
        }
    }

    /** Where this part belongs: what the next ones say that know it by a picture, itself as the first of them. Or what the last
     * ones have said, if that's from after a break: the count stands still while the game does */
    private void find(Part part) {
        if (!part.follows) {
            before.clear();
        }
        final long[] next = new long[SEVERAL], all = new long[before.size()];
        int n = 0, m = 0;
        long earliest = part.came; // (the network can only make them come later)
        for (Part one : parts) {
            if (((one != part) && !one.follows) || (n == SEVERAL)) {
                break;
            }
            earliest = Math.min(earliest, one.came);
            if (one.fresh) {
                next[n++] = one.zero;
            }
        }
        for (long zero : before) {
            all[m++] = zero;
        }
        long found;
        if ((n > 0) && ((m == 0) || (middle(next, n) < part.came + 6400 * FRAME))) {
            found = middle(next, n);
        } else {
            found = (m > 0) ? middle(all, m) : earliest;
        }
        if (!placed || (Math.abs(found - place) > SLACK * FRAME)) {
            place = found;
            placed = true;
        }
    }

    private static long middle(long[] all, int count) {
        Arrays.sort(all, 0, count);
        return all[count / 2];
    }
}
