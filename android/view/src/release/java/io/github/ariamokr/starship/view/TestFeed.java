package io.github.ariamokr.starship.view;

import android.app.Activity;

/** Only in the version for tests (src/debug): pictures from a file, in place of the camera's */
final class TestFeed extends Feed {
    TestFeed(Activity activity, Listener listener) {
        throw new UnsupportedOperationException();
    }

    static boolean wanted(Activity activity) {
        return false;
    }

    @Override
    void open() {
    }

    @Override
    void close() {
    }
}
