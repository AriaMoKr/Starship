package io.github.ariamokr.starship.view;

/**
 * Works out where this tablet's camera is in the player's room, and which way it looks. The player has touched the camera
 * and the four markers with the headset's controller, and the camera sees the markers. (android/outside_pictures.py does the
 * same for pictures: find_camera.) Room: meters, to the right, up, and towards the one who looks.
 */
final class Solver {
    /** The controller at one of the five places, as the headset tracks it */
    static final class Shown {
        final double[] place; // x, y, z
        final double[] turn;  // a quaternion: x, y, z, w

        Shown(double[] place, double[] turn) {
            this.place = place;
            this.turn = turn;
        }
    }

    static final class Camera {
        double[] place;    // in the room
        double[][] turn;   // the columns: to its right, up, and back
        double focal;      // in pixels
        double error;      // how far the markers are off, in pixels
        double beside;     // how far the camera is from where it was touched, in meters
        double likely;     // the smaller, the better: how much all errors together are
        double[][] places; // the four markers in the room, as they fit best

        /** x, y, z, w */
        double[] quaternion() {
            final double[][] m = turn;
            final double[] q = new double[4];
            final double trace = m[0][0] + m[1][1] + m[2][2];
            if (trace > 0) {
                final double s = 2 * Math.sqrt(trace + 1);
                q[3] = s / 4;
                q[0] = (m[2][1] - m[1][2]) / s;
                q[1] = (m[0][2] - m[2][0]) / s;
                q[2] = (m[1][0] - m[0][1]) / s;
            } else {
                final int i = (m[0][0] > m[1][1]) ? ((m[0][0] > m[2][2]) ? 0 : 2) : ((m[1][1] > m[2][2]) ? 1 : 2);
                final int j = (i + 1) % 3, k = (i + 2) % 3;
                final double s = 2 * Math.sqrt(1 + m[i][i] - m[j][j] - m[k][k]);
                q[i] = s / 4;
                q[j] = (m[j][i] + m[i][j]) / s;
                q[k] = (m[k][i] + m[i][k]) / s;
                q[3] = (m[k][j] - m[j][k]) / s;
            }
            return q;
        }

        /** Where this point is in the picture (pixels); null: it's behind the camera */
        double[] pixel(double[] point, double width, double height) {
            final double[] s = seen(this, point);
            return (s[2] > -0.01) ? null
                                  : new double[] { width / 2 - focal * s[0] / s[2], height / 2 + focal * s[1] / s[2] };
        }
    }

    // How exact things are: a marker in the picture (pixels), a place that was touched (m), where the controller's front is
    // as seen from the point that the headset tracks (m), and the focal length that the camera names (a share)
    private static final double PIXEL = 1.5, TOUCH = 0.01, FRONT = 0.02, FOCAL = 0.02;
    private static final int UNKNOWNS = 22, RESULTS = 27;

    private final double[][] shown = new double[5][];  // the controller's front, as the headset app assumes it
    private final double[][][] turns = new double[5][][];
    private final double[][] seen;
    private final double focal, width, height;
    private double[][] start;

    private Solver(Shown[] places, double[] front, double[][] seen, double focal, double width, double height) {
        for (int i = 0; i < 5; i++) {
            turns[i] = matrix(places[i].turn);
            shown[i] = front(places[i], front);
        }
        this.seen = seen;
        this.focal = focal;
        this.width = width;
        this.height = height;
    }

    /** The place that was touched, in the room */
    static double[] front(Shown shown, double[] front) {
        return plus(shown.place, times(matrix(shown.turn), front));
    }

    /** seen: the four markers' middles in the picture (pixels), in the order in which they were touched */
    static Camera solve(Shown[] places, double[] front, double[][] seen, double focal, double width, double height) {
        return new Solver(places, front, seen, focal, width, height).solve();
    }

    private Camera solve() {
        // Towards the middle of the markers, and turned so far that it's where it's seen
        final double[] middle = new double[3];
        double x = 0, y = 0;
        for (int i = 0; i < 4; i++) {
            for (int k = 0; k < 3; k++) {
                middle[k] += shown[i + 1][k] / 4;
            }
            x += seen[i][0] / 4;
            y += seen[i][1] / 4;
        }
        start = times(times(looking(shown[0], middle), turned(0, Math.atan((x - width / 2) / focal), 0)),
                      turned(Math.atan((y - height / 2) / focal), 0, 0));

        final double[] at = fit(this::off, new double[UNKNOWNS]), rest = off(at);
        final Camera camera = camera(at);
        camera.places = java.util.Arrays.copyOfRange(places(at), 1, 5);
        camera.error = error(camera, seen, width, height);
        camera.beside = far(camera.place, shown[0]);
        camera.likely = dot(rest, rest);
        return camera;
    }

    /** The largest distance between where a marker should be seen and where it is, in pixels */
    private static double error(Camera camera, double[][] seen, double width, double height) {
        double worst = 0;
        for (int i = 0; i < 4; i++) {
            final double[] p = camera.pixel(camera.places[i], width, height);
            worst = (p == null) ? 1e9 : Math.max(worst, Math.hypot(p[0] - seen[i][0], p[1] - seen[i][1]));
        }
        return worst;
    }

    /** The direction from there to here, one long */
    static double[] towards(double[] there, double[] here) {
        return one(minus(here, there));
    }

    static double far(double[] a, double[] b) {
        return Math.sqrt(dot(minus(a, b), minus(a, b)));
    }

    /**
     * The same camera somewhere else: the tablet has been moved, but the markers are where they were (places), and it still
     * sees them. null: that's impossible
     */
    static Camera moved(double[][] places, double focal, double[][] seen, double width, double height) {
        // All four are on a table, which is level. What is seen of a plane tells where the camera is
        double y = 0;
        for (double[] place : places) {
            y += place[1] / 4;
        }
        final double[][] equations = new double[8][9];
        for (int i = 0; i < 4; i++) {
            final double u = seen[i][0] - width / 2, v = seen[i][1] - height / 2, x = places[i][0], z = places[i][2];
            equations[2 * i] = new double[] { x, z, 1, 0, 0, 0, -u * x, -u * z, u };
            equations[2 * i + 1] = new double[] { 0, 0, 0, x, z, 1, -v * x, -v * z, v };
        }
        final double[] h = gauss(equations);
        if (h == null) {
            return null;
        }
        // (the room's x axis, its z axis and the point below or above its origin, as the camera sees them)
        final double[] right = { h[0] / focal, -h[3] / focal, -h[6] }, near = { h[1] / focal, -h[4] / focal, -h[7] };
        final double[] middle = { h[2] / focal, -h[5] / focal, -1 };
        double scale = 2 / (Math.sqrt(dot(right, right)) + Math.sqrt(dot(near, near))), depth = 0;
        for (double[] place : places) {
            depth += right[2] * place[0] + near[2] * place[2] + middle[2];
        }
        scale = (depth > 0) ? -scale : scale; // (they're in front of it)
        final double[] rx = one(times(right, scale));
        final double[] straight = times(near, scale);
        final double[] rz = one(minus(straight, times(rx, dot(rx, straight))));
        final double[] ry = { rz[1] * rx[2] - rz[2] * rx[1], rz[2] * rx[0] - rz[0] * rx[2], rz[0] * rx[1] - rz[1] * rx[0] };
        final double[][] turn = { rx, ry, rz };
        final double[] place = minus(new double[] { 0, y, 0 }, times(turn, times(middle, scale)));

        // And from there, with the markers' real heights, exactly
        final double[] x = fit(at -> {
            final Camera camera = beside(at, place, turn, focal);
            final double[] result = new double[8];
            for (int i = 0; i < 4; i++) {
                final double[] p = camera.pixel(places[i], width, height);
                result[2 * i] = (p == null) ? 1e6 : p[0] - seen[i][0];
                result[2 * i + 1] = (p == null) ? 1e6 : p[1] - seen[i][1];
            }
            return result;
        }, new double[6]);
        final Camera camera = beside(x, place, turn, focal);
        camera.places = places;
        camera.error = error(camera, seen, width, height);
        return camera;
    }

    private static Camera beside(double[] x, double[] place, double[][] turn, double focal) {
        final Camera camera = new Camera();
        camera.turn = times(turn, turned(x[0], x[1], x[2]));
        camera.place = plus(place, new double[] { x[3], x[4], x[5] });
        camera.focal = focal;
        return camera;
    }

    private interface Errors {
        double[] of(double[] x);
    }

    /** The unknowns with the smallest errors, near these. (Levenberg's and Marquardt's way) */
    private static double[] fit(Errors errors, double[] from) {
        final int unknowns = from.length;
        double[] at = from, now = errors.of(at);
        double worst = 1e-3;
        for (int round = 0; round < 60; round++) {
            final double[][] slope = new double[unknowns][];
            for (int i = 0; i < unknowns; i++) {
                final double[] beside = at.clone();
                beside[i] += 1e-6;
                slope[i] = errors.of(beside);
                for (int k = 0; k < now.length; k++) {
                    slope[i][k] = (slope[i][k] - now[k]) * 1e6;
                }
            }
            final double[][] normal = new double[unknowns][unknowns + 1];
            for (int i = 0; i < unknowns; i++) {
                for (int j = 0; j < unknowns; j++) {
                    normal[i][j] = dot(slope[i], slope[j]) * ((i == j) ? 1 + worst : 1);
                }
                normal[i][unknowns] = -dot(slope[i], now);
            }
            final double[] step = gauss(normal);
            if (step == null) {
                break;
            }
            final double[] next = at.clone();
            for (int i = 0; i < unknowns; i++) {
                next[i] += step[i];
            }
            final double[] then = errors.of(next);
            final double better = dot(now, now) - dot(then, then);
            if (better > 0) {
                at = next;
                now = then;
                worst *= 0.3;
                if (better < 1e-9) {
                    break;
                }
            } else {
                worst *= 5;
                if (worst > 1e12) {
                    break;
                }
            }
        }
        return at;
    }

    // The unknowns: how far it's turned from the start (3), focal length, the controller's front (3), and the errors of the
    // five places (15)
    private Camera camera(double[] x) {
        final Camera camera = new Camera();
        camera.place = places(x)[0];
        camera.turn = times(start, turned(x[0], x[1], x[2]));
        camera.focal = focal * Math.exp(x[3]);
        return camera;
    }

    private double[][] places(double[] x) {
        final double[][] result = new double[5][];
        final double[] front = { x[4], x[5], x[6] };
        for (int i = 0; i < 5; i++) {
            result[i] = plus(plus(shown[i], times(turns[i], front)), new double[] { x[7 + 3 * i], x[8 + 3 * i], x[9 + 3 * i] });
        }
        return result;
    }

    private double[] off(double[] x) {
        final double[] result = new double[RESULTS];
        final Camera camera = camera(x);
        final double[][] places = places(x);
        for (int i = 0; i < 4; i++) {
            final double[] p = camera.pixel(places[i + 1], width, height);
            if (p == null) {
                java.util.Arrays.fill(result, 1e6); // (that camera looks away from the table)
                return result;
            }
            result[2 * i] = (p[0] - seen[i][0]) / PIXEL;
            result[2 * i + 1] = (p[1] - seen[i][1]) / PIXEL;
        }
        result[8] = x[3] / FOCAL;
        for (int i = 0; i < 3; i++) {
            result[9 + i] = x[4 + i] / FRONT;
        }
        for (int i = 0; i < 15; i++) {
            result[12 + i] = x[7 + i] / TOUCH;
        }
        return result;
    }

    // ---- a little algebra

    private static double[] seen(Camera camera, double[] point) {
        final double[] d = minus(point, camera.place);
        final double[] result = new double[3];
        for (int k = 0; k < 3; k++) {
            result[k] = d[0] * camera.turn[0][k] + d[1] * camera.turn[1][k] + d[2] * camera.turn[2][k];
        }
        return result;
    }

    private static double dot(double[] a, double[] b) {
        double sum = 0;
        for (int i = 0; i < a.length; i++) {
            sum += a[i] * b[i];
        }
        return sum;
    }

    private static double[] plus(double[] a, double[] b) {
        return new double[] { a[0] + b[0], a[1] + b[1], a[2] + b[2] };
    }

    private static double[] minus(double[] a, double[] b) {
        return new double[] { a[0] - b[0], a[1] - b[1], a[2] - b[2] };
    }

    private static double[] times(double[] v, double factor) {
        return new double[] { v[0] * factor, v[1] * factor, v[2] * factor };
    }

    private static double[] times(double[][] m, double[] v) {
        return new double[] { dot(m[0], v), dot(m[1], v), dot(m[2], v) };
    }

    private static double[][] times(double[][] a, double[][] b) {
        final double[][] result = new double[3][3];
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 3; j++) {
                result[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j];
            }
        }
        return result;
    }

    /** Turns around this axis, by its length (radians) */
    private static double[][] turned(double x, double y, double z) {
        final double angle = Math.sqrt(x * x + y * y + z * z);
        if (angle < 1e-12) {
            return new double[][] { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
        }
        final double s = Math.sin(angle / 2) / angle;
        return matrix(new double[] { x * s, y * s, z * s, Math.cos(angle / 2) });
    }

    static double[][] matrix(double[] q) {
        final double x = q[0], y = q[1], z = q[2], w = q[3];
        return new double[][] { { 1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w) },
                                { 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w) },
                                { 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y) } };
    }

    /** A camera at this place that looks there, upright */
    private static double[][] looking(double[] place, double[] at) {
        final double[] back = one(minus(place, at));
        final double[] right = one(new double[] { back[2], 0, -back[0] });
        final double[] up = { back[1] * right[2] - back[2] * right[1], back[2] * right[0] - back[0] * right[2],
                              back[0] * right[1] - back[1] * right[0] };
        return new double[][] { { right[0], up[0], back[0] }, { right[1], up[1], back[1] }, { right[2], up[2], back[2] } };
    }

    private static double[] one(double[] v) {
        final double length = Math.max(Math.sqrt(dot(v, v)), 1e-9);
        return new double[] { v[0] / length, v[1] / length, v[2] / length };
    }

    private static double[] gauss(double[][] m) {
        final int n = m.length;
        for (int column = 0; column < n; column++) {
            int best = column;
            for (int row = column + 1; row < n; row++) {
                best = (Math.abs(m[row][column]) > Math.abs(m[best][column])) ? row : best;
            }
            if (Math.abs(m[best][column]) < 1e-300) {
                return null;
            }
            final double[] swap = m[best];
            m[best] = m[column];
            m[column] = swap;
            for (int row = column + 1; row < n; row++) {
                final double factor = m[row][column] / m[column][column];
                for (int k = column; k <= n; k++) {
                    m[row][k] -= factor * m[column][k];
                }
            }
        }
        final double[] result = new double[n];
        for (int row = n - 1; row >= 0; row--) {
            double sum = m[row][n];
            for (int k = row + 1; k < n; k++) {
                sum -= m[row][k] * result[k];
            }
            result[row] = sum / m[row][row];
        }
        return result;
    }
}
