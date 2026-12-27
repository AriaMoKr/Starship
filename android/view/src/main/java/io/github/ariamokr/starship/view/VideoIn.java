package io.github.ariamokr.starship.view;

import android.media.MediaCodec;
import android.media.MediaFormat;
import android.os.Build;
import android.os.Handler;
import android.os.HandlerThread;
import android.view.Surface;

import java.io.IOException;
import java.nio.ByteBuffer;
import java.util.ArrayDeque;

/** Turns the headset's video back into pictures. They come out at the surface, with their times (in microseconds) */
final class VideoIn {
    private static final class Part {
        final byte[] data;
        final long time;
        final int flags;

        Part(byte[] data, long time, int flags) {
            this.data = data;
            this.time = time;
            this.flags = flags;
        }
    }

    // (after a moment in which the network has hung many come at once: the decoder is quick enough for two seconds' worth)
    private static final int MOST_WAITING = 60;
    private static final long ASK_AGAIN = 500000000L;

    private final HandlerThread thread = new HandlerThread("video");
    private final Handler handler;
    private final Runnable onProblem, onLost;
    private final ArrayDeque<Part> parts = new ArrayDeque<>();
    private final ArrayDeque<Integer> free = new ArrayDeque<>();
    private MediaCodec codec;
    private boolean waitsForKey = true, failed;
    private long lastTime, asked;

    /** onProblem: it doesn't work any more. onLost: it needs a picture that's complete in itself, to go on from there. Both are
     * called in a thread of its own */
    VideoIn(int width, int height, byte[] setup, Surface to, Runnable onProblem, Runnable onLost) throws IOException {
        this.onProblem = onProblem;
        this.onLost = onLost;
        thread.start();
        handler = new Handler(thread.getLooper());
        final MediaFormat format = MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_AVC, width, height);
        format.setInteger(MediaFormat.KEY_PRIORITY, 0);
        if (Build.VERSION.SDK_INT >= 30) {
            format.setInteger(MediaFormat.KEY_LOW_LATENCY, 1);
        }
        // (Qualcomm's: each picture at once, without waiting for others that could belong before it. Others ignore them)
        format.setInteger("vendor.qti-ext-dec-low-latency.enable", 1);
        format.setInteger("vendor.qti-ext-dec-picture-order.enable", 1);
        // (as LiveVideo.h makes them)
        format.setInteger(MediaFormat.KEY_COLOR_STANDARD, MediaFormat.COLOR_STANDARD_BT709);
        format.setInteger(MediaFormat.KEY_COLOR_RANGE, MediaFormat.COLOR_RANGE_LIMITED);
        format.setInteger(MediaFormat.KEY_COLOR_TRANSFER, MediaFormat.COLOR_TRANSFER_SDR_VIDEO);
        codec = MediaCodec.createDecoderByType(MediaFormat.MIMETYPE_VIDEO_AVC);
        codec.setCallback(new MediaCodec.Callback() {
            @Override
            public void onInputBufferAvailable(MediaCodec c, int index) {
                free.add(index);
                feed();
            }

            @Override
            public void onOutputBufferAvailable(MediaCodec c, int index, MediaCodec.BufferInfo info) {
                try {
                    if (codec != null) {
                        codec.releaseOutputBuffer(index, info.size > 0);
                    }
                } catch (IllegalStateException e) { // (Android has taken it away)
                    problem();
                }
            }

            @Override
            public void onError(MediaCodec c, MediaCodec.CodecException e) {
                problem();
            }

            @Override
            public void onOutputFormatChanged(MediaCodec c, MediaFormat f) {
            }
        }, handler);
        parts.add(new Part(setup, 0, MediaCodec.BUFFER_FLAG_CODEC_CONFIG));
        try {
            codec.configure(format, to, null, 0);
            codec.start();
        } catch (IllegalStateException | IllegalArgumentException e) {
            stop();
            throw new IOException(e);
        }
    }

    /** It doesn't work any more, and needs another one in its place. (Only said once) */
    private void problem() {
        if (!failed && (codec != null)) {
            failed = true;
            onProblem.run();
        }
    }

    /** time: nanoseconds */
    void put(byte[] data, long time, boolean key) {
        handler.post(() -> {
            if (parts.size() > MOST_WAITING) { // (too slow just now: better a jump than all of it later and later)
                parts.removeIf(part -> part.flags == 0);
                waitsForKey = true;
            }
            if (waitsForKey && !key) { // (nothing to be seen before the next picture that's complete in itself)
                if ((asked == 0) || (System.nanoTime() - asked > ASK_AGAIN)) {
                    asked = System.nanoTime();
                    onLost.run();
                }
                return;
            }
            waitsForKey = false;
            // (the times have to go up, and the clocks' difference changes a bit)
            lastTime = Math.max(time / 1000, lastTime + 1);
            parts.add(new Part(data, lastTime, 0));
            feed();
        });
    }

    private void feed() {
        try {
            while ((codec != null) && !parts.isEmpty() && !free.isEmpty()) {
                final Part part = parts.poll();
                final int index = free.poll();
                final ByteBuffer buffer = codec.getInputBuffer(index);
                if ((buffer == null) || (buffer.capacity() < part.data.length)) {
                    problem();
                    return;
                }
                buffer.clear();
                buffer.put(part.data);
                codec.queueInputBuffer(index, 0, part.data.length, part.time, part.flags);
            }
        } catch (IllegalStateException e) {
            problem();
        }
    }

    /** When this comes back, the surface is free for the next one */
    void stop() {
        handler.post(() -> {
            if (codec != null) {
                final MediaCodec old = codec;
                codec = null;
                try {
                    old.stop();
                } catch (IllegalStateException ignored) {
                }
                old.release();
            }
            thread.quitSafely();
        });
        if (Thread.currentThread() != thread) {
            try {
                thread.join(2000);
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            }
        }
    }
}
