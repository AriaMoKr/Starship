package io.github.ariamokr.starship.markers;

/**
 * A camera: how it sees, and where it is in the room. The room: meters, y points up. The camera looks along its own -z, x
 * is to its right and y up. (As OpenXR has it)
 */
public final class Camera {
    /** In pixels: the focal length, and where its axis meets the picture */
    public double focal, middleX, middleY;
    /** How much it bends straight lines: r is longer by 1 + k1 r^2 + k2 r^4 in the picture (r: compared with the focal
     * length) */
    public double k1, k2;
    public double[] place = new double[3];
    public double[][] turn = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }; // the columns: its right, up and back in the room

    public Camera() {
    }

    public Camera(double focal, double middleX, double middleY) {
        this.focal = focal;
        this.middleX = middleX;
        this.middleY = middleY;
    }

    public Camera copy() {
        final Camera c = new Camera(focal, middleX, middleY);
        c.k1 = k1;
        c.k2 = k2;
        c.place = place.clone();
        c.turn = new double[][] { turn[0].clone(), turn[1].clone(), turn[2].clone() };
        return c;
    }

    /** Moved and turned a little: the first three of these are meters, the others a turn around its own axes (radians) */
    public Camera moved(double[] by, int at) {
        final Camera c = copy();
        c.place = Algebra.plus(place, new double[] { by[at], by[at + 1], by[at + 2] });
        c.turn = Algebra.times(turn, Algebra.turned(by[at + 3], by[at + 4], by[at + 5]));
        return c;
    }

    /** Where this point is in the picture. False: it's behind the camera */
    public boolean pixel(double[] point, double[] to, int at) {
        final double dx = point[0] - place[0], dy = point[1] - place[1], dz = point[2] - place[2];
        final double x = dx * turn[0][0] + dy * turn[1][0] + dz * turn[2][0];
        final double y = dx * turn[0][1] + dy * turn[1][1] + dz * turn[2][1];
        final double z = -(dx * turn[0][2] + dy * turn[1][2] + dz * turn[2][2]);
        if (z < 0.02) {
            to[at] = to[at + 1] = 1e5;
            return false;
        }
        final double a = x / z, b = y / z, r2 = a * a + b * b, bent = focal * (1 + r2 * (k1 + r2 * k2));
        to[at] = middleX + bent * a;
        to[at + 1] = middleY - bent * b;
        return true;
    }

    /** What is seen at this pixel: its direction for this camera, with z = -1 */
    public double[] direction(double px, double py) {
        final double a = (px - middleX) / focal, b = (middleY - py) / focal;
        double x = a, y = b;
        for (int i = 0; (i < 8) && ((k1 != 0) || (k2 != 0)); i++) {
            final double r2 = x * x + y * y, bent = 1 + r2 * (k1 + r2 * k2);
            x = a / bent;
            y = b / bent;
        }
        return new double[] { x, y, -1 };
    }
}
