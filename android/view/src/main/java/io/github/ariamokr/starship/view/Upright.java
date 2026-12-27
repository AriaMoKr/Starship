package io.github.ariamokr.starship.view;

/** The camera's sensor is often built in turned: its pictures have to be turned to the right by 0, 90, 180 or 270 degrees.
 * Places in both, from the upper left (0, 0) to the lower right (1, 1) */
final class Upright {
    private Upright() {
    }

    static float[] toSensor(int turn, float x, float y) {
        switch (turn) {
            case 90:
                return new float[] { y, 1 - x };
            case 180:
                return new float[] { 1 - x, 1 - y };
            case 270:
                return new float[] { 1 - y, x };
            default:
                return new float[] { x, y };
        }
    }

    static double[] fromSensor(int turn, double x, double y) {
        switch (turn) {
            case 90:
                return new double[] { 1 - y, x };
            case 180:
                return new double[] { 1 - x, 1 - y };
            case 270:
                return new double[] { y, 1 - x };
            default:
                return new double[] { x, y };
        }
    }
}
