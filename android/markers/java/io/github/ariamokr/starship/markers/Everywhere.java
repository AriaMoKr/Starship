package io.github.ariamokr.starship.markers;

import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.RejectedExecutionException;

/** Looks for markers everywhere in a picture, in a thread of its own: that takes too long to do it in between (Tracker) */
public final class Everywhere implements Tracker.Search {
    private final ExecutorService thread = Executors.newSingleThreadExecutor(work -> {
        final Thread one = new Thread(work, "everywhere");
        one.setPriority(Thread.NORM_PRIORITY - 1);
        return one;
    });
    private final Markers finder = new Markers();
    private byte[] copy = new byte[0];
    private volatile List<Markers.Found> found;

    @Override
    public void begin(byte[] gray, int width, int height, int rowLength, boolean small) {
        final int size = Math.min(rowLength * height, gray.length);
        if (copy.length < size) {
            copy = new byte[size];
        }
        System.arraycopy(gray, 0, copy, 0, size);
        found = null;
        try {
            thread.execute(() -> {
                List<Markers.Found> all = new ArrayList<>();
                try {
                    finder.picture(copy, width, height, rowLength);
                    all = finder.find(small);
                } catch (RuntimeException e) { // (a mistake in there must not end the app)
                    e.printStackTrace();
                } finally {
                    found = all; // (else the tracker would wait for it forever)
                }
            });
        } catch (RejectedExecutionException e) {
            // (it's just ending)
        }
    }

    @Override
    public List<Markers.Found> take() {
        final List<Markers.Found> all = found;
        found = null;
        return all;
    }

    public void stop() {
        thread.shutdownNow();
    }
}
