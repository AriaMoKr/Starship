package io.github.ariamokr.starship.view;

import android.opengl.GLES30;

import java.nio.ByteBuffer;

/**
 * Where a hand is in front of the miniature, for each of the camera's pictures. The model that finds hands (Hands) only gets some of
 * them, and its answer comes later. So each point of the other ones asks the points around it in the nearest one of those: do you look
 * like me, and were you a hand? What's still is looked for where it is, a hand also where it must have come from. And a second one of
 * those pictures is asked, too: what the hand hid in one of them can be seen in the other. All of that in small pictures. The
 * painter's own program then lets the outline run along the edges in the large one (SHARP). (In the painter's thread only)
 */
final class InFront {
    // The longer side of the small pictures. How many of the model's answers are kept, and how far from a picture one can be of use
    private static final int LONG = 320, KEPT = 12, LEVELS = 3;
    private static final long FAR = 500000000L;
    // While the model works, its next answer isn't longer away than this
    private static final long WORKS = 700000000L;
    // Each point asks 15 x 15 others, every third one. And a hand isn't followed farther than this (points)
    private static final int AROUND = 21, FOLLOWED = 40;

    /** For the painter's program: how much of this point is a hand in front of the miniature. p: the point in the upright picture,
     * here: its colors (Y, U, V). hand: what this class has found, and now: the picture in small */
    static final String SHARP = "uniform sampler2D hand, now;\n"
        + "uniform vec2 grain;\n" // one point of the small pictures
        + "uniform float hands;\n"
        + "float inFront(vec2 p, vec3 here) {\n"
        + "    float rough = (hands > 0.5) ? textureLod(hand, p, 2.0).r : 0.0;\n"
        + "    if ((rough < 0.01) || (rough > 0.99)) {\n" // (nearly everywhere)
        + "        return step(0.5, rough);\n"
        + "    }\n"
        + "    vec2 first = (floor(p / grain - 0.5) - 0.5) * grain;\n"
        + "    float sum = 0.0, all = 0.00001;\n"
        + "    for (int n = 0; n < 16; n++) {\n"
        + "        vec2 q = first + grain * vec2(float(n % 4), float(n / 4)), d = (q - p) / grain;\n"
        + "        vec3 c = (textureLod(now, q, 0.0).rgb - here) * vec3(1.0, 1.6, 1.6);\n"
        + "        float w = exp(-dot(c, c) * 278.0 - dot(d, d) * 0.35);\n"
        + "        sum += w * textureLod(hand, q, 0.0).r;\n"
        + "        all += w;\n"
        + "    }\n"
        + "    return smoothstep(0.35, 0.65, sum / all);\n"
        + "}\n";

    private static final class Known {
        int texture, frame; // the picture in small, and in its alpha where the hand is
        long time = Long.MIN_VALUE;
        Hands.Answer its;
    }

    private final int small, carry, mask;
    private final Known[] known = new Known[KEPT];
    private int next, width, height;
    private int nowTexture, nowFrame, handTexture, handFrame;
    private long latest = Long.MIN_VALUE, came = Long.MIN_VALUE;
    /** How far the nearest answer was from the picture that find was for (nanoseconds). Only when it has found something */
    long apart;

    /** program: makes one of a fragment shader's text */
    InFront(java.util.function.ToIntFunction<String> program) {
        // One of the camera's pictures, upright and in small: means of 6 x 6 points
        small = program.applyAsInt("#version 300 es\n"
            + "precision highp float;\n"
            + "uniform sampler2D y, u, v, mask;\n"
            + "uniform mat3 sensor;\n"
            + "uniform vec2 grain;\n"
            + "uniform float masked;\n"
            + "in vec2 at;\n"
            + "out vec4 color;\n"
            + "void main() {\n"
            + "    vec3 sum = vec3(0.0);\n"
            + "    for (int n = 0; n < 9; n++) {\n"
            + "        vec2 p = at + grain * (vec2(float(n % 3), float(n / 3)) - 1.0) / 3.0, q = (sensor * vec3(p, 1.0)).xy;\n"
            + "        sum += vec3(textureLod(y, q, 0.0).r, textureLod(u, q, 0.0).r, textureLod(v, q, 0.0).r);\n"
            + "    }\n"
            + "    color = vec4(sum / 9.0, (masked > 0.5) ? textureLod(mask, at, 0.0).r : 0.0);\n"
            + "}\n");
        // (Colors count more than brightness: shadows change that. And small surroundings more than single points)
        carry = program.applyAsInt("#version 300 es\n"
            + "precision highp float;\n"
            + "uniform sampler2D one, two, now;\n"
            + "uniform vec2 grain, movedOne, movedTwo;\n" // (how far the hand has come since then, in points)
            + "uniform float worth;\n" // what the second one counts
            + "in vec2 at;\n"
            + "out vec4 color;\n"
            + "const vec3 MUCH = vec3(1.0, 1.6, 1.6);\n"
            + "void ask(sampler2D known, vec2 moved, float counts, vec3 here, vec3 around, inout float sum, inout float all) {\n"
            + "    for (int n = 0; n < 225; n++) {\n"
            + "        vec2 still = vec2(float(n % 15) - 7.0, float(n / 15) - 7.0) * 3.0 - moved * 0.5, hand = still + moved;\n"
            + "        vec2 q = at + still * grain;\n"
            + "        vec4 its = textureLod(known, q, 0.0);\n"
            + "        vec3 a = (its.rgb - here) * MUCH, b = (textureLod(known, q, 1.6).rgb - around) * MUCH;\n"
            + "        float far = min(dot(still, still), dot(hand, hand));\n"
            + "        float w = counts * exp(-(dot(a, a) * 0.5 + dot(b, b)) * 204.0 - far * 0.0031);\n"
            + "        sum += w * smoothstep(0.45, 0.75, its.a);\n"
            + "        all += w;\n"
            + "    }\n"
            + "}\n"
            + "void main() {\n"
            + "    vec3 here = textureLod(now, at, 0.0).rgb, around = textureLod(now, at, 1.6).rgb;\n"
            + "    float sum = 0.0, all = 0.00001;\n"
            + "    ask(one, movedOne, 1.0, here, around, sum, all);\n"
            + "    if (worth > 0.0) {\n"
            + "        ask(two, movedTwo, worth, here, around, sum, all);\n"
            + "    }\n"
            + "    color = vec4(sum / all, 0.0, 0.0, 1.0);\n"
            + "}\n");
        final int[] name = new int[1];
        GLES30.glGenTextures(1, name, 0);
        mask = name[0];
        GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, mask);
        GLES30.glTexStorage2D(GLES30.GL_TEXTURE_2D, 1, GLES30.GL_R8, Hands.SIZE, Hands.SIZE);
        parameters(GLES30.GL_LINEAR);
        for (int i = 0; i < KEPT; i++) {
            known[i] = new Known();
        }
    }

    private static void parameters(int smaller) {
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_MIN_FILTER, smaller);
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_MAG_FILTER, GLES30.GL_LINEAR);
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_WRAP_S, GLES30.GL_CLAMP_TO_EDGE);
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_WRAP_T, GLES30.GL_CLAMP_TO_EDGE);
    }

    /** From here on the pictures are of this size (upright), or another camera's */
    void begin(int pictureWidth, int pictureHeight) {
        final double scale = (double) LONG / Math.max(pictureWidth, pictureHeight);
        final int w = (int) Math.round(pictureWidth * scale / 4) * 4, h = (int) Math.round(pictureHeight * scale / 4) * 4;
        for (Known one : known) {
            one.time = Long.MIN_VALUE;
        }
        latest = came = Long.MIN_VALUE;
        if ((w == width) && (h == height)) {
            return;
        }
        final int[] all = { nowTexture, handTexture }, frames = { nowFrame, handFrame };
        GLES30.glDeleteTextures(2, all, 0);
        GLES30.glDeleteFramebuffers(2, frames, 0);
        width = w;
        height = h;
        nowTexture = texture();
        nowFrame = frame(nowTexture);
        handTexture = texture();
        handFrame = frame(handTexture);
        for (Known one : known) {
            GLES30.glDeleteTextures(1, new int[] { one.texture }, 0);
            GLES30.glDeleteFramebuffers(1, new int[] { one.frame }, 0);
            one.texture = texture();
            one.frame = frame(one.texture);
        }
    }

    private int texture() {
        final int[] name = new int[1];
        GLES30.glGenTextures(1, name, 0);
        GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, name[0]);
        GLES30.glTexStorage2D(GLES30.GL_TEXTURE_2D, LEVELS, GLES30.GL_RGBA8, width, height);
        parameters(GLES30.GL_LINEAR_MIPMAP_LINEAR);
        return name[0];
    }

    private static int frame(int texture) {
        final int[] name = new int[1];
        GLES30.glGenFramebuffers(1, name, 0);
        GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, name[0]);
        GLES30.glFramebufferTexture2D(GLES30.GL_FRAMEBUFFER, GLES30.GL_COLOR_ATTACHMENT0, GLES30.GL_TEXTURE_2D, texture, 0);
        GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, 0);
        return name[0];
    }

    /** The model's answer. picture: the one it's for (Y, U, V). sensor: from the upright picture to those */
    void add(Hands.Answer its, int[] picture, float[] sensor) {
        if (width == 0) {
            return;
        }
        final Known to = known[next];
        next = (next + 1) % KEPT;
        to.time = its.time;
        to.its = its;
        latest = Math.max(latest, its.time);
        came = System.nanoTime();
        if (its.cover != null) {
            GLES30.glActiveTexture(GLES30.GL_TEXTURE3);
            GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, mask);
            GLES30.glTexSubImage2D(GLES30.GL_TEXTURE_2D, 0, 0, 0, Hands.SIZE, Hands.SIZE, GLES30.GL_RED, GLES30.GL_UNSIGNED_BYTE,
                                   ByteBuffer.wrap(its.cover));
        }
        // (without a hand it's good to know, too: that's how it looks behind it)
        shrink(picture, sensor, to.frame, to.texture, its.cover != null);
        its.cover = null; // (it's in the texture now; "within" says whether there's one)
    }

    /** Whether it's worth to wait for the model's next answer: it's for a picture nearer to this one */
    boolean isComing(long time) {
        return (latest < time) && (came != Long.MIN_VALUE) && (System.nanoTime() - came < WORKS);
    }

    /** Finds out where the hand is in this picture, for SHARP. False: there's none. program: the painter's own, to which it's told */
    boolean find(long time, int[] picture, float[] sensor) {
        // The nearest one on each side. If there isn't a later one yet: the two before
        final Known before = nearest(time, Long.MIN_VALUE, time), after = nearest(time, time + 1, Long.MAX_VALUE);
        final boolean between = (before != null) && (after != null);
        final Known one = !between ? (before != null) ? before : after : (time - before.time <= after.time - time) ? before : after;
        if (one == null) {
            return false;
        }
        final Known two = between ? (one == before) ? after : before : nearest(time, Long.MIN_VALUE, one.time - 1);
        final boolean hand = hasHand(one), another = (two != null) && hasHand(two);
        if (!hand && !(another && between)) {
            return false;
        }
        apart = Math.abs(time - one.time);
        // The later one knows how fast the hand has moved since the other one
        final Hands.Answer last = (another && (!hand || (two.time > one.time))) ? two.its : one.its;
        final float[] moved = moved(last, time - one.time), movedToo = (two == null) ? moved : moved(last, time - two.time);
        shrink(picture, sensor, nowFrame, nowTexture, false);
        GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, handFrame);
        GLES30.glClearColor(0, 0, 0, 1);
        GLES30.glClear(GLES30.GL_COLOR_BUFFER_BIT);
        // Only where it can be: that's a small part of the picture
        final float[] within = { width, height, 0, 0 };
        reach(within, one, hand, moved);
        reach(within, two, another, movedToo);
        final int left = Math.max(0, (int) within[0]), above = Math.max(0, (int) within[1]),
                  right = Math.min(width, (int) within[2] + 1), below = Math.min(height, (int) within[3] + 1);
        GLES30.glEnable(GLES30.GL_SCISSOR_TEST);
        GLES30.glScissor(left, above, Math.max(0, right - left), Math.max(0, below - above));
        GLES30.glUseProgram(carry);
        bind(carry, "one", 0, one.texture);
        bind(carry, "now", 1, nowTexture);
        bind(carry, "two", 2, (two == null) ? one.texture : two.texture);
        GLES30.glUniform2f(GLES30.glGetUniformLocation(carry, "movedOne"), moved[0], moved[1]);
        GLES30.glUniform2f(GLES30.glGetUniformLocation(carry, "movedTwo"), movedToo[0], movedToo[1]);
        // (an older one mostly knows what's behind the hand)
        GLES30.glUniform1f(GLES30.glGetUniformLocation(carry, "worth"), (two == null) ? 0 : between ? 1 : 0.25f);
        finish(carry, handTexture);
        return true;
    }

    /** The nearest answer to this time, from one time to another. null: none that's near enough */
    private Known nearest(long time, long from, long to) {
        Known best = null;
        for (Known one : known) {
            if ((one.time != Long.MIN_VALUE) && (one.time >= from) && (one.time <= to) && (Math.abs(one.time - time) < FAR) &&
                ((best == null) || (Math.abs(one.time - time) < Math.abs(best.time - time)))) {
                best = one;
            }
        }
        return best;
    }

    private static boolean hasHand(Known one) {
        return one.its.within[2] > one.its.within[0];
    }

    /** How far the hand moves in this time (nanoseconds), in points of the small pictures */
    private float[] moved(Hands.Answer its, long time) {
        final float x = its.right * time * 1e-9f * width, y = its.down * time * 1e-9f * height, far = (float) Math.hypot(x, y),
                    part = (far > FOLLOWED) ? FOLLOWED / far : 1;
        return new float[] { x * part, y * part };
    }

    /** All the points that find this hand among those that they ask */
    private void reach(float[] within, Known one, boolean hand, float[] moved) {
        if (hand) {
            final float[] its = one.its.within;
            within[0] = Math.min(within[0], its[0] * width + moved[0] / 2 - AROUND - 2);
            within[1] = Math.min(within[1], its[1] * height + moved[1] / 2 - AROUND - 2);
            within[2] = Math.max(within[2], its[2] * width + moved[0] / 2 + AROUND + 2);
            within[3] = Math.max(within[3], its[3] * height + moved[1] / 2 + AROUND + 2);
        }
    }

    /** To the painter's program, when a hand has been found (else only that there's none) */
    void tell(int program, boolean found) {
        GLES30.glUniform1f(GLES30.glGetUniformLocation(program, "hands"), found ? 1 : 0);
        // (each sampler needs a place of its own, also when there's nothing)
        bind(program, "hand", 4, found ? handTexture : 0);
        bind(program, "now", 5, found ? nowTexture : 0);
        if (found) {
            GLES30.glUniform2f(GLES30.glGetUniformLocation(program, "grain"), 1.0f / width, 1.0f / height);
        }
    }

    private void shrink(int[] picture, float[] sensor, int frame, int texture, boolean masked) {
        GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, frame);
        GLES30.glUseProgram(small);
        bind(small, "y", 0, picture[0]);
        bind(small, "u", 1, picture[1]);
        bind(small, "v", 2, picture[2]);
        bind(small, "mask", 3, mask);
        GLES30.glUniformMatrix3fv(GLES30.glGetUniformLocation(small, "sensor"), 1, false, sensor, 0);
        GLES30.glUniform1f(GLES30.glGetUniformLocation(small, "masked"), masked ? 1 : 0);
        finish(small, texture);
    }

    private static void bind(int program, String name, int unit, int texture) {
        GLES30.glActiveTexture(GLES30.GL_TEXTURE0 + unit);
        GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, texture);
        GLES30.glUniform1i(GLES30.glGetUniformLocation(program, name), unit);
    }

    private void finish(int program, int texture) {
        GLES30.glViewport(0, 0, width, height);
        GLES30.glUniform2f(GLES30.glGetUniformLocation(program, "grain"), 1.0f / width, 1.0f / height);
        GLES30.glUniform1f(GLES30.glGetUniformLocation(program, "up"), -1);
        GLES30.glDrawArrays(GLES30.GL_TRIANGLE_STRIP, 0, 4);
        GLES30.glDisable(GLES30.GL_SCISSOR_TEST);
        GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, 0);
        GLES30.glActiveTexture(GLES30.GL_TEXTURE0);
        GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, texture);
        GLES30.glGenerateMipmap(GLES30.GL_TEXTURE_2D);
    }
}
