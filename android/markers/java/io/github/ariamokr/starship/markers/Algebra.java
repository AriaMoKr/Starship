package io.github.ariamokr.starship.markers;

/** A little algebra: vectors of three, matrices in rows, quaternions as x, y, z, w */
public final class Algebra {
    private Algebra() {
    }

    /** Solves as many equations as there are unknowns: each row has their factors, and then what comes out. null: impossible */
    public static double[] solve(double[][] m) {
        final int n = m.length;
        for (int column = 0; column < n; column++) {
            int best = column;
            for (int row = column + 1; row < n; row++) {
                best = (Math.abs(m[row][column]) > Math.abs(m[best][column])) ? row : best;
            }
            if (!(Math.abs(m[best][column]) > 1e-300)) {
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

    /** Some of the things that have to fit: what doesn't fit yet, each number divided by how large it usually is */
    public abstract static class Block {
        final int[] unknowns; // those that it depends on
        final int count;      // so many numbers

        public Block(int count, int... unknowns) {
            this.count = count;
            this.unknowns = unknowns;
        }

        public abstract void of(double[] x, double[] errors);
    }

    /** All from here on */
    public static int[] range(int from, int count) {
        final int[] result = new int[count];
        for (int i = 0; i < count; i++) {
            result[i] = from + i;
        }
        return result;
    }

    public static int[] join(int[]... parts) {
        int n = 0;
        for (int[] part : parts) {
            n += part.length;
        }
        final int[] result = new int[n];
        n = 0;
        for (int[] part : parts) {
            System.arraycopy(part, 0, result, n, part.length);
            n += part.length;
        }
        return result;
    }

    /** What fit() has found */
    public static final class Fit {
        public double[] x;
        /** How surely: the usual errors of the unknowns, and how they hang together (null: they can't be told apart) */
        public double[][] errors;
        /** How well all of it fits: about 1 is as usual */
        public double off;
    }

    /**
     * The unknowns with the smallest errors, near 0 (Levenberg's and Marquardt's way). limit: a block that's further off than
     * so many times the usual counts less and less (0: everything counts). sure: whether to tell how surely
     */
    public static Fit fit(java.util.List<? extends Block> blocks, int unknowns, double limit, int rounds, boolean sure) {
        final double[][] now = new double[blocks.size()][], then = new double[blocks.size()][];
        int count = 0;
        for (int i = 0; i < blocks.size(); i++) {
            now[i] = new double[blocks.get(i).count];
            then[i] = new double[blocks.get(i).count];
            count += blocks.get(i).count;
        }
        final Fit fit = new Fit();
        double[] at = new double[unknowns];
        double sum = sum(blocks, at, now, limit), damp = 1e-3;
        double[][] normal = null;
        boolean done = false;
        for (int round = 0; !done; round++) {
            normal = new double[unknowns][unknowns + 1];
            for (int b = 0; b < blocks.size(); b++) {
                slopes(blocks.get(b), at, now[b], limit, normal);
            }
            for (int i = 0; i < unknowns; i++) {
                for (int j = 0; j < i; j++) {
                    normal[i][j] = normal[j][i];
                }
            }
            if (round >= rounds) {
                break;
            }
            boolean better = false;
            for (int attempt = 0; (attempt < 8) && !better; attempt++) {
                final double[][] m = new double[unknowns][];
                for (int i = 0; i < unknowns; i++) {
                    m[i] = normal[i].clone();
                    m[i][i] += damp * normal[i][i] + 1e-9;
                }
                final double[] step = solve(m);
                if (step == null) {
                    break;
                }
                final double[] next = plus(at, step, unknowns);
                final double nextSum = sum(blocks, next, then, limit);
                if (nextSum < sum) {
                    better = true;
                    done = sum - nextSum < 1e-6 * sum + 1e-10;
                    at = next;
                    for (int b = 0; b < now.length; b++) {
                        final double[] swap = now[b];
                        now[b] = then[b];
                        then[b] = swap;
                    }
                    sum = nextSum;
                    damp = Math.max(damp * 0.2, 1e-9);
                } else {
                    damp *= 6;
                }
            }
            done |= !better;
        }
        fit.x = at;
        fit.off = Math.sqrt(sum / Math.max(count - unknowns, 1));
        if (sure) {
            final double[][] m = new double[unknowns][];
            for (int i = 0; i < unknowns; i++) {
                m[i] = java.util.Arrays.copyOf(normal[i], unknowns);
                m[i][i] += 1e-9;
            }
            fit.errors = inverse(m);
        }
        return fit;
    }

    private static void slopes(Block block, double[] at, double[] now, double limit, double[][] normal) {
        final int n = block.unknowns.length;
        final double[][] slope = new double[n][block.count];
        for (int i = 0; i < n; i++) {
            final int u = block.unknowns[i];
            final double was = at[u];
            at[u] = was + 1e-6;
            block.of(at, slope[i]);
            at[u] = was;
        }
        double off = 0;
        for (double e : now) {
            off += e * e / now.length;
        }
        final double weight = (limit <= 0) ? 1 : 1 / (1 + off / (limit * limit));
        for (int k = 0; k < block.count; k++) {
            for (int i = 0; i < n; i++) {
                slope[i][k] = (slope[i][k] - now[k]) * 1e6;
            }
        }
        for (int i = 0; i < n; i++) {
            final int u = block.unknowns[i];
            for (int j = 0; j < n; j++) {
                final int v = block.unknowns[j];
                if (v >= u) {
                    normal[u][v] += weight * dot(slope[i], slope[j]);
                }
            }
            normal[u][normal.length] -= weight * dot(slope[i], now);
        }
    }

    private static double sum(java.util.List<? extends Block> blocks, double[] at, double[][] errors, double limit) {
        double sum = 0;
        for (int b = 0; b < errors.length; b++) {
            blocks.get(b).of(at, errors[b]);
            double off = 0;
            for (double e : errors[b]) {
                off += e * e / errors[b].length;
            }
            sum += errors[b].length * ((limit <= 0) ? off : limit * limit * Math.log(1 + off / (limit * limit)));
        }
        return sum;
    }

    private static double[] plus(double[] a, double[] b, int n) {
        final double[] result = new double[n];
        for (int i = 0; i < n; i++) {
            result[i] = a[i] + b[i];
        }
        return result;
    }

    /** null: it has none */
    public static double[][] inverse(double[][] m) {
        final int n = m.length;
        final double[][] result = new double[n][n];
        final double[][] a = new double[n][2 * n];
        for (int i = 0; i < n; i++) {
            System.arraycopy(m[i], 0, a[i], 0, n);
            a[i][n + i] = 1;
        }
        final double[] large = new double[n]; // the largest number in each row, before
        for (int i = 0; i < n; i++) {
            for (int k = 0; k < n; k++) {
                large[i] = Math.max(large[i], Math.abs(m[i][k]));
            }
        }
        for (int c = 0; c < n; c++) {
            int best = c;
            for (int r = c + 1; r < n; r++) {
                best = (Math.abs(a[r][c]) > Math.abs(a[best][c])) ? r : best;
            }
            if (!(Math.abs(a[best][c]) > 1e-13 * large[c])) {
                return null; // (what's left is only rounding)
            }
            final double[] swap = a[best];
            a[best] = a[c];
            a[c] = swap;
            final double by = 1 / a[c][c];
            for (int k = 0; k < 2 * n; k++) {
                a[c][k] *= by;
            }
            for (int r = 0; r < n; r++) {
                final double factor = a[r][c];
                if ((r != c) && (factor != 0)) {
                    for (int k = 0; k < 2 * n; k++) {
                        a[r][k] -= factor * a[c][k];
                    }
                }
            }
        }
        for (int i = 0; i < n; i++) {
            System.arraycopy(a[i], n, result[i], 0, n);
        }
        return result;
    }

    /** A triangle whose product with itself is this matrix (Cholesky), the other way round: multiplied with some errors, the
     * sum of its squares is what the matrix says of them */
    public static double[][] lower(double[][] m) {
        final int n = m.length;
        final double[][] l = new double[n][n];
        for (int i = 0; i < n; i++) {
            for (int j = 0; j <= i; j++) {
                double sum = m[i][j];
                for (int k = 0; k < j; k++) {
                    sum -= l[i][k] * l[j][k];
                }
                l[i][j] = (i == j) ? Math.sqrt(Math.max(sum, 1e-12)) : sum / l[j][j];
            }
        }
        final double[][] result = new double[n][n];
        for (int i = 0; i < n; i++) {
            for (int j = 0; j < n; j++) {
                result[i][j] = l[j][i];
            }
        }
        return result;
    }

    public static double dot(double[] a, double[] b) {
        double sum = 0;
        for (int i = 0; i < a.length; i++) {
            sum += a[i] * b[i];
        }
        return sum;
    }

    public static double[] plus(double[] a, double[] b) {
        return new double[] { a[0] + b[0], a[1] + b[1], a[2] + b[2] };
    }

    public static double[] minus(double[] a, double[] b) {
        return new double[] { a[0] - b[0], a[1] - b[1], a[2] - b[2] };
    }

    public static double[] times(double[] v, double factor) {
        return new double[] { v[0] * factor, v[1] * factor, v[2] * factor };
    }

    public static double[] times(double[][] m, double[] v) {
        return new double[] { dot(m[0], v), dot(m[1], v), dot(m[2], v) };
    }

    /** With the matrix the other way round (its rows as columns): that undoes a turn */
    public static double[] back(double[][] m, double[] v) {
        return new double[] { m[0][0] * v[0] + m[1][0] * v[1] + m[2][0] * v[2], m[0][1] * v[0] + m[1][1] * v[1] + m[2][1] * v[2],
                              m[0][2] * v[0] + m[1][2] * v[1] + m[2][2] * v[2] };
    }

    public static double[][] times(double[][] a, double[][] b) {
        final double[][] result = new double[3][3];
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 3; j++) {
                result[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j];
            }
        }
        return result;
    }

    public static double[] cross(double[] a, double[] b) {
        return new double[] { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
    }

    public static double length(double[] v) {
        return Math.sqrt(dot(v, v));
    }

    public static double far(double[] a, double[] b) {
        return length(minus(a, b));
    }

    public static double[] one(double[] v) {
        return times(v, 1 / Math.max(length(v), 1e-12));
    }

    /** A turn around this axis, by its length (radians) */
    public static double[][] turned(double x, double y, double z) {
        final double angle = Math.sqrt(x * x + y * y + z * z), s = (angle < 1e-9) ? 0.5 : Math.sin(angle / 2) / angle;
        return matrix(new double[] { x * s, y * s, z * s, Math.cos(angle / 2) });
    }

    public static double[][] matrix(double[] q) {
        final double x = q[0], y = q[1], z = q[2], w = q[3];
        return new double[][] { { 1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w) },
                                { 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w) },
                                { 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y) } };
    }

    public static double[] quaternion(double[][] m) {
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

    /** How far apart two turns are (radians) */
    public static double between(double[][] a, double[][] b) {
        final double trace = a[0][0] * b[0][0] + a[1][0] * b[1][0] + a[2][0] * b[2][0] + a[0][1] * b[0][1] + a[1][1] * b[1][1] +
                             a[2][1] * b[2][1] + a[0][2] * b[0][2] + a[1][2] * b[1][2] + a[2][2] * b[2][2];
        return Math.acos(Math.max(-1, Math.min(1, (trace - 1) / 2)));
    }
}
