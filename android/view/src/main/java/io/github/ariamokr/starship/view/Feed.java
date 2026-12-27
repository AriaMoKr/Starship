package io.github.ariamokr.starship.view;

import android.media.Image;

import io.github.ariamokr.starship.markers.Tracker;

/** Where the pictures of the room come from: the camera (CameraFeed) */
abstract class Feed {
    interface Listener {
        /** time: when it was taken (System.nanoTime). The listener closes the picture. On the camera's thread */
        void onPicture(Image image, long time);

        /** Where the AR service had the camera at the picture of this time (null: it doesn't know), and how that sees, as the
         * service says: the focal length and the middle, in pixels (null: it doesn't say) */
        void onGuide(Tracker.Guide guide, double[] lens, long time);

        void onProblem(String problem);

        /** The camera is gone, and may be there again in a moment */
        void onLost(Feed from);

        /** The AR service doesn't work here. The camera may, without it */
        void onGuideLost(Feed from, String why);
    }

    int width, height;
    /** The focal length in pixels, as the camera names it */
    double focal;
    /** How far a picture has to be turned to the right to be upright on the screen as it's held now: 0, 90, 180 or 270 */
    volatile int turn;
    /** The camera's axes (to its right, up and back) as the device's (to the right, up, out of the screen). null: not known */
    double[][] axes;
    /** An AR service of the device tells where the camera was (onGuide) */
    boolean guided;

    /** What the player should know when the AR service has lost its way (or nothing) */
    String trouble() {
        return "";
    }

    /** The device is held the other way round now. displayTurn: how far the screen is turned from its natural position */
    void turned(int displayTurn) {
    }

    abstract void open();

    abstract void close();
}
