package io.github.ariamokr.starship.view;

import android.app.Activity;
import android.content.Intent;
import android.graphics.ImageFormat;
import android.media.Image;
import android.media.ImageReader;
import android.media.ImageWriter;
import android.os.Handler;
import android.os.HandlerThread;
import android.util.Log;

import io.github.ariamokr.starship.markers.Algebra;
import io.github.ariamokr.starship.markers.Tracker;

import java.io.File;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.channels.FileChannel;
import java.nio.file.Files;
import java.nio.file.StandardOpenOption;
import java.util.ArrayList;
import java.util.List;
import java.util.Random;

/**
 * For tests without a camera: pictures from the app's own folder, 30 times a second (I420, all of one size). Options at the
 * start (adb shell am start ...):
 * --es picture <name.yuv>: always the same one. The file can be replaced while the app runs. Or
 * --es pictures <folder>: many, as a tablet sees them that's carried around. Its file pictures.txt has their names, one in
 *   each line. They are played forwards and backwards; with --ez swing true slowly at both ends, as a hand moves. With
 *   --ei slow 3 three times as slowly, for an emulator that's too slow for 30 pictures a second. With --ei wait 90 it's the
 *   first one for so many steps: the tablet stands still at first.
 * --ei width, --ei height, --ef focal, [--ei turn]: as a camera would name them
 * [--ez line true]: a white line that needs two seconds from left to right, to see whether the miniature belongs to the same
 *   moment
 * [--ez number true, always with pictures]: the number of the shown picture as black and white blocks in the lower left
 *   corner, so that a screenshot or a video tells which one it is. The log (StarshipTest) has the time of each number.
 * [--ei guide 40]: as if there were an AR service, so many milliseconds behind the pictures. The folder's file places.txt has
 *   for each picture where the camera was: x y z, and its turn as a quaternion (x y z w). The service tells it in a world of its
 *   own, a bit wrong. With --es gone 8-10,15-16 it doesn't know it in these seconds; with --ez newworld true each time it
 *   comes back its world is another one
 */
final class TestFeed extends Feed {
    private final long pause; // from one picture to the next
    private final int wait;
    private static final int BITS = 12; // of the number

    private final File file, folder;
    private final boolean line, number, swing;
    private final Listener listener;
    private final HandlerThread thread = new HandlerThread("test camera");
    private final Handler handler;
    private ImageReader reader;
    private ImageWriter writer;
    private ByteBuffer picture;
    private long read;
    private final List<ByteBuffer> pictures = new ArrayList<>();
    private long start, next;

    private final int guide; // milliseconds (-1: there's none)
    private final String[] gone;
    private final boolean newWorld;
    private final List<double[]> places = new ArrayList<>();
    private final Random random = new Random(1);
    private double[] origin = { 1.3, -0.4, 2.1 }, drift = new double[3];
    private double yaw = 2;
    private int world = 1000;
    private boolean knew;

    TestFeed(Activity activity, Listener listener) {
        this.listener = listener;
        final Intent intent = activity.getIntent();
        final File here = activity.getExternalFilesDir(null);
        file = intent.hasExtra("picture") ? new File(here, intent.getStringExtra("picture")) : null;
        folder = intent.hasExtra("pictures") ? new File(here, intent.getStringExtra("pictures")) : null;
        width = intent.getIntExtra("width", 1920);
        height = intent.getIntExtra("height", 1440);
        focal = intent.getFloatExtra("focal", 1440);
        turn = intent.getIntExtra("turn", 0);
        line = intent.getBooleanExtra("line", false);
        number = intent.getBooleanExtra("number", folder != null);
        swing = intent.getBooleanExtra("swing", false);
        pause = 33333333L * Math.max(1, intent.getIntExtra("slow", 1));
        wait = intent.getIntExtra("wait", 0);
        guide = intent.getIntExtra("guide", -1);
        gone = intent.hasExtra("gone") ? intent.getStringExtra("gone").split(",") : new String[0];
        newWorld = intent.getBooleanExtra("newworld", false);
        guided = guide >= 0;
        thread.start();
        handler = new Handler(thread.getLooper());
    }

    static boolean wanted(Activity activity) {
        return activity.getIntent().hasExtra("picture") || activity.getIntent().hasExtra("pictures");
    }

    @Override
    void open() {
        handler.post(() -> {
            if (folder != null) {
                try {
                    for (String name : Files.readAllLines(new File(folder, "pictures.txt").toPath())) {
                        if (!name.trim().isEmpty()) {
                            pictures.add(map(new File(folder, name.trim())));
                        }
                    }
                    for (String line : guided ? Files.readAllLines(new File(folder, "places.txt").toPath()) : new ArrayList<String>()) {
                        final double[] place = new double[7];
                        final String[] words = line.trim().split(" ");
                        for (int i = 0; i < 7; i++) {
                            place[i] = Double.parseDouble(words[i]);
                        }
                        places.add(place);
                    }
                } catch (IOException e) {
                    Log.w("StarshipTest", "test pictures", e);
                }
                Log.i("StarshipTest", pictures.size() + " pictures");
            }
            reader = ImageReader.newInstance(width, height, ImageFormat.YUV_420_888, 5);
            writer = ImageWriter.newInstance(reader.getSurface(), 3);
            reader.setOnImageAvailableListener(from -> {
                final Image image = from.acquireLatestImage();
                if (image != null) {
                    listener.onPicture(image, image.getTimestamp());
                }
            }, handler);
            start = next = System.nanoTime();
            step();
        });
    }

    private ByteBuffer map(File from) throws IOException {
        try (FileChannel channel = FileChannel.open(from.toPath(), StandardOpenOption.READ)) {
            if (channel.size() != width * height * 3L / 2) {
                throw new IOException(from.getName() + " isn't " + width + " x " + height);
            }
            return channel.map(FileChannel.MapMode.READ_ONLY, 0, channel.size());
        }
    }

    /** The picture for this step; from one to the next is as far as the tablet moved in between */
    private int which(long step) {
        final int last = pictures.size() - 1;
        step = Math.max(0, step - wait);
        if (last < 1) {
            return 0;
        }
        if (swing) { // (in the middle as fast as when it was taken)
            return (int) Math.round(last / 2.0 * (1 - Math.cos(step * 2.0 / last)));
        }
        final int at = (int) (step % (2L * last));
        return (at <= last) ? at : 2 * last - at;
    }

    private void step() {
        if (writer == null) {
            return;
        }
        final long step = Math.round((double) (next - start) / pause);
        int index = 0;
        if (!pictures.isEmpty()) {
            index = which(step);
            picture = pictures.get(index);
        } else if (file != null) {
            try {
                if (file.lastModified() != read) {
                    picture = map(file);
                    read = file.lastModified();
                }
            } catch (IOException e) {
                Log.w("StarshipTest", "test picture", e);
            }
        }
        if (picture != null) {
            final Image image = writer.dequeueInputImage();
            final Image.Plane[] planes = image.getPlanes();
            int from = 0;
            for (int k = 0; k < 3; k++) {
                final int w = (k == 0) ? width : width / 2, h = (k == 0) ? height : height / 2;
                final ByteBuffer to = planes[k].getBuffer();
                copy(from, w, h, to, planes[k].getRowStride(), planes[k].getPixelStride());
                from += w * h;
                if (number) {
                    blocks(k, to, planes[k].getRowStride(), planes[k].getPixelStride(), step);
                }
                if (line && (k == 0)) {
                    final int row = planes[k].getRowStride(), at = (int) (next % 2000000000L * width / 2000000000L);
                    for (int y = 0; y < height / 12; y++) {
                        for (int x = Math.max(at - 2, 0); x < Math.min(at + 3, width); x++) {
                            to.put(y * row + x, (byte) 255);
                        }
                    }
                }
            }
            image.setTimestamp(next);
            writer.queueInputImage(image);
            if (guided && (index < places.size())) {
                final Tracker.Guide says = says(places.get(index), (next - start) * 1e-9);
                final long time = next;
                handler.postDelayed(() -> listener.onGuide(says, new double[] { focal, width / 2.0, height / 2.0 }, time), guide);
            }
            if (number) {
                Log.i("StarshipTest", "picture " + (step & ((1 << BITS) - 1)) + " is " + index + " at " + next);
            }
        }
        // (when this is too slow, some are left out: the tablet moves on)
        next += pause;
        final long late = System.nanoTime() - 100000000L - next;
        next += (late > 0) ? (late / pause + 1) * pause : 0;
        handler.postDelayed(this::step, Math.max(0, (next - System.nanoTime()) / 1000000L));
    }

    /** What an AR service would say to that */
    private Tracker.Guide says(double[] there, double seconds) {
        boolean knows = seconds > 1;
        for (String one : gone) {
            final String[] ends = one.split("-");
            knows &= (seconds < Double.parseDouble(ends[0])) || (seconds > Double.parseDouble(ends[1]));
        }
        if (knows && !knew && newWorld) {
            world++;
            yaw += 1;
            origin = Algebra.plus(origin, new double[] { 0.5, 0.1, -0.7 });
        }
        knew = knows;
        for (int i = 0; i < 3; i++) {
            drift[i] += 0.0004 * random.nextGaussian();
        }
        yaw += 0.0001 * random.nextGaussian();
        final double[][] turn = Algebra.turned(0, yaw, 0);
        final double[] place = Algebra.times(turn, new double[] { there[0], there[1], there[2] });
        for (int i = 0; i < 3; i++) {
            place[i] = place[i] * 1.004 + origin[i] + drift[i] + 0.0002 * random.nextGaussian();
        }
        final double[][] mine = Algebra.matrix(new double[] { there[3], there[4], there[5], there[6] });
        return knows ? new Tracker.Guide(place, Algebra.times(turn, mine), world) : null;
    }

    private void copy(int from, int w, int h, ByteBuffer to, int row, int pixel) {
        final ByteBuffer source = picture.duplicate();
        if ((pixel == 1) && (row == w)) {
            source.limit(from + w * h).position(from);
            to.position(0);
            to.put(source);
            return;
        }
        for (int y = 0; y < h; y++) {
            source.limit(from + (y + 1) * w).position(from + y * w);
            if (pixel == 1) {
                to.position(y * row);
                to.put(source);
            } else {
                for (int x = 0; x < w; x++) {
                    to.put(y * row + x * pixel, source.get());
                }
            }
        }
    }

    /** White, black, the number's bits (the highest first), whether they are odd, black; on black, a 60th of the width each */
    private void blocks(int plane, ByteBuffer to, int row, int pixel, long step) {
        final int half = (plane == 0) ? 1 : 2, size = width / 60 / half, count = BITS + 4;
        final int left = size / 4, top = height / half - size - size / 4;
        final int value = (int) (step & ((1 << BITS) - 1));
        for (int y = top - size / 4; y < top + size + size / 4; y++) {
            for (int x = 0; x < left + count * size + size / 4; x++) {
                final int block = (x < left) ? -1 : (x - left) / size;
                final boolean white = (y >= top) && (y < top + size) &&
                                      ((block == 0) || ((block >= 2) && (block < 2 + BITS) && (((value >> (BITS + 1 - block)) & 1) != 0)) ||
                                       ((block == 2 + BITS) && ((Integer.bitCount(value) & 1) != 0)));
                to.put(y * row + x * pixel, (byte) ((plane != 0) ? 128 : white ? 235 : 16));
            }
        }
    }

    @Override
    void close() {
        handler.post(() -> {
            reader.setOnImageAvailableListener(null, null);
            writer.close();
            writer = null;
            reader.close();
            thread.quitSafely();
        });
    }
}
