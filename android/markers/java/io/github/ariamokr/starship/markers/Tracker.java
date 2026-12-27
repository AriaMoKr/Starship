package io.github.ariamokr.starship.markers;

import java.util.ArrayList;
import java.util.List;

/**
 * Knows at each picture of a camera that's carried around where it is: from the markers in the picture, and from where they
 * are in the room (Table). In between, from how it has moved and what the device's sensors feel. It also knows how surely
 * (a Kalman filter): a single small marker tells some things exactly and others hardly, and then those count for more that
 * were known before.
 * If the device has a service that follows it through the room (Guide), that tells how it has moved. Then the markers only
 * have to say where that is, and it goes on while none of them is in the picture.
 * One picture after the other, all in the same thread.
 */
public final class Tracker {
    private static final int COUNT = Markers.CODES.length;
    private static final double SECOND = 1e-9;
    /** With things on the table more than this beside their place (m), it's better to show nothing */
    private static final double MOST_UNSURE = 0.035;
    /** So fast somebody may just be going who carries the device, when nothing is known yet (m/s) */
    private static final double START = 0.35;
    /** A place has to fit so many pictures (or two markers at once) before it's believed */
    private static final int HELD = 4;
    private boolean sure; // it was sure enough at the last picture (then it may be a bit less so before it's nothing)

    /** Looks for markers everywhere in a picture. That takes longer than it does from one picture to the next, so it can be done
     * beside the rest */
    public interface Search {
        /** Looks through this picture, of which it needs a copy. small: also for those that are seen very small */
        void begin(byte[] gray, int width, int height, int rowLength, boolean small);

        /** What was in it; null: it isn't ready yet */
        List<Markers.Found> take();
    }

    /** Where a service of this device had the camera at a picture. It knows very well how the camera has moved, but nothing of
     * the player's room: its world begins somewhere else, and is turned. Only y points up there, too */
    public static final class Guide {
        public final double[] place;
        public final double[][] turn; // (as Camera has them)
        public final int world;       // another number: another world

        public Guide(double[] place, double[][] turn, int world) {
            this.place = place;
            this.turn = turn;
            this.world = world;
        }
    }

    /** Between two pictures. part: 0 at the first, 1 at the second */
    public static Guide between(Guide a, Guide b, double part) {
        final double[] axis = axis(Algebra.times(transposed(a.turn), b.turn));
        return new Guide(Algebra.plus(a.place, Algebra.times(Algebra.minus(b.place, a.place), part)),
                         Algebra.times(a.turn, Algebra.turned(axis[0] * part, axis[1] * part, axis[2] * part)), a.world);
    }

    /** Where both had the camera at a picture, the guide and this */
    private static final class Both {
        Guide guide;
        Camera at;
        double[][] spread;
        long time;
        int held;
    }

    private final Search search; // null: it's done at once
    private boolean searching;
    private int lost;            // pictures in a row for which nothing is shown and nothing was seen
    private Camera searched;     // where the camera was at that picture (null: not known)
    private double[][] turnedSince; // and how far it has turned since then
    private final Markers finder = new Markers();
    private final Markers.Found[] seen = new Markers.Found[COUNT];
    private final double[][] seenBefore = new double[COUNT][]; // their corners in the last picture (null: not seen)
    private final Camera lens; // how this camera sees
    private double said;       // its focal length, as it says itself
    private double longer = 1; // and how long it really is, compared with that

    // Where it is (null: not known), how surely (the usual errors: 3 for the place in the room, 3 for turns around its own
    // axes, and how they hang together), and since when
    private Camera at;
    private double[][] spread;
    private long time;
    private double[] going = new double[3];   // how fast it moves (m/s)
    private double goingOff = START;          // and how far that may be off
    private double[] turning = new double[3]; // and turns, around its own axes (radians/s)
    private double unsure = 1;                // how far things on the table may be off (m)
    private Camera shown;                     // without the trembling
    private int without;                      // pictures in a row without a marker
    private int held;                         // how well it's confirmed: something that only looks like a marker isn't there long
    private int against;                      // pictures in a row whose markers would all be somewhere else
    private Both both;                        // the last time that the guide knew it, too (null: never in this room)

    // Where each marker is in the room, as far as it can be told, how far beside that it was seen last (pixels), and how many
    // pictures ago
    private final double[][][] places = new double[COUNT][][];
    private final double[][] beside = new double[COUNT][];
    private final int[] ago = new int[COUNT];
    private final int[] often = new int[COUNT]; // pictures in a row that it was seen in
    private final int[] odd = new int[COUNT];   // and those in which it was somewhere else than it should be
    private static final int SELDOM = 60;
    private int sinceSearch = 100, pause = 8; // pictures since the last search everywhere, and before the next one
    private boolean searchSmall;

    // Is the device's own feeling for turns right? (How far it and the last speed have been off, on average, in radians)
    private double feltOff = 0.01, spedOff = 0.01;
    private int felt;
    // And for what's up? (How far it has been off, and in how many pictures in a row it has only stood in the way)
    private double upOff = 0.02;
    private int upInTheWay;
    // And the guide? (How far things on the table were from where it led, in pixels, and its turns from those that are felt)
    private double ledOff, ledTurns;
    private double[] up; // around the camera's own axes, one long (null: not known)
    private double upUsual = 0.04; // and how far that's off usually (radians)
    private boolean guided;        // it's from the guide, not from the device's own sensors

    public Tracker(Camera lens) {
        this(lens, null);
    }

    public Tracker(Camera lens, Search search) {
        this.lens = lens.copy();
        this.search = search;
        said = lens.focal;
    }

    /** The markers in the last picture, null for those that weren't seen */
    public Markers.Found[] seen() {
        return seen.clone();
    }

    /** How long its lens is, compared with what it says itself */
    public void longer(double factor) {
        longer = factor;
        lens(said, lens.middleX, lens.middleY);
    }

    /** What the camera says itself about how it sees now: that changes a little when it focuses (pixels) */
    public void lens(double focal, double middleX, double middleY) {
        said = focal;
        for (Camera one : new Camera[] { lens, at, shown, (both == null) ? null : both.at }) {
            if (one != null) {
                one.focal = said * longer;
                one.middleX = middleX;
                one.middleY = middleY;
            }
        }
    }

    public double focal() {
        return lens.focal;
    }

    /** How far the miniature may be off, at the last picture (m) */
    public double unsure() {
        return unsure;
    }

    /** The marker that hasn't been where it should be for a second and a half (-1: none). It's only told once */
    public int moved() {
        for (int i = 0; i < COUNT; i++) {
            if (odd[i] > 45) {
                odd[i] = 0;
                return i;
            }
        }
        return -1;
    }

    /** One of the markers isn't where it should be, compared with others: somebody may have moved it */
    public boolean strange() {
        for (int n : odd) {
            if (n > 10) {
                return true;
            }
        }
        return false;
    }

    /** How far the device's sensors have been off lately, for the log: its turns, against going on as before (degrees a
     * picture), and what's up (degrees); and how far the guide leads beside the markers (pixels a picture), and how far its
     * turns are from those that are felt: if it's always a picture late, that shows here */
    public String sensors() {
        return String.format(java.util.Locale.US, "turns off %.2f (else %.2f), up off %.1f degrees%s, guide off %.1f px and %.2f degrees",
                             Math.toDegrees(feltOff), Math.toDegrees(spedOff), Math.toDegrees(upOff),
                             (upInTheWay > 10) ? ", up is in the way" : "", ledOff, Math.toDegrees(ledTurns));
    }

    /** Another room: nothing of what was known is right any more */
    public void forget() {
        both = null;
        lose();
    }

    /** It could be anywhere now. (But the guide may still know the way from where it was) */
    private void lose() {
        at = shown = null;
        spread = null;
        without = held = against = 0;
        sure = false;
        unsure = 1;
        java.util.Arrays.fill(places, null);
        java.util.Arrays.fill(beside, null);
        java.util.Arrays.fill(odd, 0);
    }

    /** What the last picture tells about the markers' places; null: nothing. (Its camera is where this has found it) */
    public Table.View view() {
        if ((at == null) || (unsure > MOST_UNSURE) || (held < HELD)) {
            return null;
        }
        final Table.View view = new Table.View();
        view.camera = at.copy();
        view.speed = Algebra.length(turning);
        view.up = ((up == null) || (upOff > 0.06)) ? null : up.clone();
        for (int i = 0; i < COUNT; i++) {
            if ((seen[i] != null) && (seen[i].fits > Markers.SURE) && (often[i] >= 4)) {
                view.corners[i] = seen[i].corners.clone();
                view.sizes[i] = seen[i].size;
            }
        }
        return view;
    }

    /**
     * The next picture. known: where the markers are (null: not known yet). still: this device lies or stands still, by its
     * own sensors. turned: how far it has turned since the last picture, by those (around the camera's own axes, in radians;
     * null: that isn't known). up: which way is up, also around the camera's axes and one long (null: not known). guide: where
     * a service of this device had the camera (null: there is none, or it doesn't know).
     * Where the camera was then; null: that can't be told
     */
    public Camera look(byte[] gray, int width, int height, int rowLength, long now, Table.Marker[] known, boolean still,
                       double[] turned, double[] up, Guide guide) {
        // (the guide knows better what's up: it has watched for longer. And it tells how good the sensors are at that)
        guided = guide != null;
        if (guided) {
            this.up = guide.turn[1].clone();
            upUsual = 0.012;
            upOff += (up != null) ? 0.03 * (Algebra.far(up, this.up) - upOff) : 0;
        } else {
            this.up = ((up == null) || (upInTheWay > 10) || (upOff > 0.2)) ? null : up;
            upUsual = still ? 0.015 : 0.04;
        }
        finder.picture(gray, width, height, rowLength);
        for (int i = 0; i < COUNT; i++) {
            seenBefore[i] = (seen[i] == null) ? null : seen[i].corners;
        }
        java.util.Arrays.fill(seen, null);

        // Where it should be by now. With the guide: as that has moved since both knew it, if that was at the last picture, or
        // if there's nothing better
        final double since = (at == null) ? 1 : Math.max((now - time) * SECOND, 1e-3);
        final boolean goesOn = (both != null) && (at != null) && (both.time == time);
        final Way way = ((guide != null) && (both != null) && (guide.world == both.guide.world) && (goesOn || !sure))
                            ? new Way(both.guide, guide)
                            : null;
        if ((since > 0.5) && !((way != null) && goesOn)) {
            lose();
        }
        final Camera likely = (way != null) ? way.from(both.at) : (at == null) ? null : moved(at, since, still, turned);
        final double[][] likelySpread = (way != null)  ? way.spread(both.at, both.spread, (now - both.time) * SECOND)
                                        : (at == null) ? null
                                                       : grown(since, still, turned);
        if ((way != null) && !goesOn) {
            shown = null; // (it's back, and doesn't have to come there slowly)
            held = both.held;
        }

        // And so the markers. The large ones first: with them, the place of the small ones is known better
        Camera guess = likely;
        int missing = 0, count = 0;
        if (guess != null) {
            final List<Integer> order = new ArrayList<>();
            final double[] sizes = new double[COUNT];
            for (int i = 0; i < COUNT; i++) {
                ago[i]++;
                places[i] = (known[i] != null) ? known[i].corners() : (ago[i] < 6) ? places[i] : null;
                final double[] corners = expected(guess, places[i], width, height);
                if (corners != null) {
                    sizes[i] = size(corners);
                    order.add(i);
                }
            }
            order.sort((a, b) -> Double.compare(sizes[b], sizes[a]));
            for (int i : order) {
                final double[] here = expected(guess, places[i], width, height);
                if (here == null) {
                    continue;
                }
                // (what was a bit beside where it should be, will be so now)
                final Markers.Found found =
                    near(i, ((beside[i] != null) && (ago[i] < 5)) ? shifted(here, beside[i][0], beside[i][1]) : here);
                if (found == null) {
                    missing++;
                    continue;
                }
                seen[i] = found;
                count++;
                if (known[i] != null) {
                    guess = place(guess, known, likely, likelySpread, false).at;
                }
            }
        }
        for (int i = 0; (guess == null) && (i < COUNT); i++) {
            // (nobody knows yet where they are in the room. In the picture they can't be far from where they were)
            seen[i] = (seenBefore[i] == null) ? null : near(i, turned(seenBefore[i], turned));
            count += (seen[i] != null) ? 1 : 0;
        }
        // Everywhere: at the beginning, and now and then for those that have come into the picture
        sinceSearch++;
        boolean unknown = false;
        for (int i = 0; i < COUNT; i++) {
            unknown |= (places[i] == null) && (seen[i] == null);
        }
        final boolean everywhere = (count == 0) || (sinceSearch > (((missing > 0) || unknown) ? pause : SELDOM));
        boolean begun = false;
        if (search == null) {
            lost = 0;
            if (everywhere) {
                sinceSearch = 0;
                searchSmall = !searchSmall;
                for (Markers.Found found : finder.find(searchSmall)) {
                    seen[found.number] = (seen[found.number] == null) ? found : seen[found.number];
                }
            }
        } else {
            // While nothing is shown, a moment longer doesn't matter, and what's found in this very picture is worth more. (But
            // not all the time, when there's nothing to be found for long)
            lost = ((count == 0) && !sure) ? lost + 1 : 0;
            if ((lost > 0) && ((lost < 60) || (lost % 4 == 0))) {
                for (Markers.Found found : finder.find(false)) {
                    seen[found.number] = found;
                }
            }
            turnedSince = (turnedSince == null) || (turned == null)
                              ? turnedSince
                              : Algebra.times(turnedSince, Algebra.turned(turned[0], turned[1], turned[2]));
            final List<Markers.Found> all = searching ? search.take() : null;
            if (all != null) {
                // (that was some pictures ago)
                searching = false;
                pause = Math.min(pause + 6, SELDOM); // (less and less often, if there's nothing new to be found)
                for (Markers.Found found : all) {
                    if (seen[found.number] == null) {
                        seen[found.number] = near(found.number, now(found.corners, guess, known));
                        pause = 8;
                    }
                }
            }
            if (everywhere && !searching) {
                sinceSearch = 0;
                searchSmall = !searchSmall || (lost > 0);
                search.begin(gray, width, height, rowLength, searchSmall);
                searching = begun = true;
                turnedSince = Algebra.turned(0, 0, 0);
                searched = null;
            }
        }

        Fitted here = null;
        boolean fresh = false;
        if (likely != null) {
            here = place(guess, known, likely, likelySpread, true);
            if (!agree(here.at, known, true)) {
                // They are all somewhere else. So it isn't where it's thought to be; or these aren't markers
                here = null;
                if (any(known) && (held >= HELD) && (unsure < MOST_UNSURE) && (against++ < 5)) {
                    java.util.Arrays.fill(seen, null);
                }
            } else if (here.errors != null) {
                against = 0;
                // The same marker, seen nearly the same way again and again, is off by nearly the same each time: many looks
                // at it make it less sure than independent ones would
                final double[][] once = place(here.at, known, null, null, true).errors;
                final double part = (way != null) ? ALIKE_LED : ALIKE;
                for (int i = 0; i < 6; i++) {
                    for (int j = 0; j < 6; j++) {
                        here.errors[i][j] += (once == null) ? 0 : part * once[i][j];
                    }
                }
            }
        }
        if ((here == null) && ((here = anew(known)) != null)) {
            fresh = true;
            held = against = 0;
        }
        if ((here == null) || (here.errors == null)) {
            if (likely == null) {
                time = now;
                spread = null;
                at = null;
                return null;
            }
            // None that tells anything. Then it's where it should be, for a while
            java.util.Arrays.fill(seen, null);
            here = new Fitted();
            here.at = likely;
            here.errors = likelySpread;
        }
        if ((way != null) && goesOn && !fresh) {
            ledOff += any(known) ? 0.05 * (apart(likely, here.at, known, true) - ledOff) : 0;
            ledTurns += (turned != null) ? 0.05 * (Algebra.length(Algebra.minus(axis(way.turn), turned)) - ledTurns) : 0;
        }
        final Camera result = take(here, known, now, since, fresh, still, turned, way, (way != null) && goesOn);
        searched = begun ? at : searched;
        if ((guide != null) && (at != null)) {
            both = new Both();
            both.guide = guide;
            both.at = at;
            both.spread = spread;
            both.time = now;
            both.held = held;
        }
        return result;
    }

    /** Where these corners should be in this picture, seen some pictures ago. guess: where the camera is now (null: unknown) */
    private double[] now(double[] corners, Camera guess, Table.Marker[] known) {
        final double[] to = new double[8];
        if ((searched != null) && (guess != null)) {
            final double[][] there = onTable(searched, corners, height(known));
            if ((there != null) && project(guess, there, to)) {
                return to;
            }
        }
        return turned(corners, turnedSince);
    }

    /** The same corners after the camera has turned (null: nobody knows how far) */
    private double[] turned(double[] corners, double[] by) {
        return (by == null) ? corners : turned(corners, Algebra.turned(by[0], by[1], by[2]));
    }

    private double[] turned(double[] corners, double[][] by) {
        final double[] to = new double[8];
        final Camera then = new Camera(lens.focal, lens.middleX, lens.middleY), now = then.copy();
        now.turn = by;
        for (int i = 0; i < 4; i++) {
            if (!now.pixel(then.direction(corners[2 * i], corners[2 * i + 1]), to, 2 * i)) {
                return corners;
            }
        }
        return to;
    }

    /** How high the table is on which they lie (NaN: they don't, or none is known) */
    private static double height(Table.Marker[] known) {
        double height = 0;
        int flat = 0;
        for (Table.Marker one : known) {
            if ((one != null) && one.flat) {
                height += one.place[1];
                flat++;
            }
        }
        return (flat == 0) ? Double.NaN : height / flat;
    }

    private boolean any(Table.Marker[] known) {
        for (int i = 0; i < COUNT; i++) {
            if ((seen[i] != null) && (known[i] != null)) {
                return true;
            }
        }
        return false;
    }

    /** Goes on from here. way: how the guide says that it has come here. goesOn: from the last picture */
    private Camera take(Fitted here, Table.Marker[] known, long now, double since, boolean fresh, boolean still, double[] turned,
                        Way way, boolean goesOn) {
        int agreeing = 0;
        for (int i = 0; i < COUNT; i++) {
            agreeing += ((seen[i] != null) && (known[i] != null)) ? 1 : 0;
        }
        without = (agreeing > 0) ? 0 : without + 1;
        held = Math.min(held + ((agreeing > 1) ? HELD : agreeing), HELD);
        final Camera was = at, shownWas = shown;
        at = here.at;
        spread = here.errors;
        unsure = unsure(at, spread, known);
        if ((way != null) ? (unsure > 5 * MOST_UNSURE) || (against > 45) : (without > 45) && !still) {
            // (with the guide only when it has gone too far without them, or if they all say something else for long)
            lose();
            both = (way != null) ? null : both;
            time = now;
            return null;
        }
        if ((up != null) && !guided) {
            upOff += (agreeing > 1) ? 0.03 * (Algebra.far(up, at.turn[1]) - upOff) : 0;
        }
        if (!fresh && (was != null)) {
            final double[] turn = axis(Algebra.times(transposed(was.turn), at.turn));
            if (agreeing > 0) {
                learn(turn, turned, since);
            }
            // (how fast it goes is only as well known as where it is)
            final double part = still ? 0.5 : 0.5 * 0.00004 / (0.00004 + unsure * unsure);
            goingOff += (agreeing > 0) ? Math.max(part, 0.1) * (0.07 + 0.2 * Algebra.length(going) - goingOff) : 0.8 * since;
            for (int i = 0; i < 3; i++) {
                going[i] = still ? 0 : (going[i] + part * ((at.place[i] - was.place[i]) / since - going[i])) * 0.97;
                turning[i] = turn[i] / since;
            }
        } else {
            going = new double[3];
            turning = new double[3];
            goingOff = START;
        }
        // Trembling by a pixel or two isn't a movement: what's shown goes on as before, and is drawn to where it should be
        Camera next = at;
        if ((shownWas != null) && !fresh) {
            // (the guide doesn't tremble at all, and where it's a bit beside, nobody sees that it comes back slowly)
            final Camera on = goesOn ? way.from(shownWas) : moved(shownWas, since, still, turned);
            final double beside = apart(on, at, known, false);
            final double least = goesOn ? 0.1 : still ? 0.12 : trusted(turned) ? 0.3 : 0.5;
            next = between(on, at, Math.max(least, Math.min(1, goesOn ? (beside - 12) / 30 : (beside - (still ? 3 : 1.5)) / 5)));
        }
        time = now;
        shown = next;

        // Where was what, for the next picture
        final double height = height(known);
        final double[] should = new double[8];
        for (int i = 0; i < COUNT; i++) {
            often[i] = (seen[i] == null) ? 0 : often[i] + 1;
            if (seen[i] == null) {
                continue;
            }
            ago[i] = 0;
            if (known[i] == null) {
                places[i] = onTable(at, seen[i].corners, height);
            } else {
                places[i] = known[i].corners();
            }
            beside[i] = null;
            if ((places[i] != null) && project(at, places[i], should)) {
                beside[i] = new double[] { middle(seen[i].corners, 0) - middle(should, 0),
                                           middle(seen[i].corners, 1) - middle(should, 1) };
            }
        }
        // (while no marker is in the picture for a moment, a bit beside is better than gone)
        sure = (held >= HELD) && (unsure < (sure ? 2.2 * MOST_UNSURE : MOST_UNSURE));
        held = ((without > 0) && !sure) ? 0 : held; // (what's found next has to prove itself again)
        return sure ? shown : null;
    }

    // ---- how it moves

    // How much of what one picture tells about the place is off in the same way in the next ones
    private static final double ALIKE = 0.3, ALIKE_LED = 0.03;

    /** How the guide says that the camera has moved */
    private static final class Way {
        final double[] by;      // around the axes that it had before
        final double[][] turn;
        final double angle;

        Way(Guide then, Guide now) {
            by = Algebra.back(then.turn, Algebra.minus(now.place, then.place));
            turn = Algebra.times(transposed(then.turn), now.turn);
            angle = Algebra.length(axis(turn));
        }

        Camera from(Camera there) {
            final Camera next = there.copy();
            next.place = Algebra.plus(there.place, Algebra.times(there.turn, by));
            next.turn = Algebra.times(there.turn, turn);
            return next;
        }

        /** How sure that is. What was off there in its turn puts the place here off, too, the farther it has gone; and a guide
         * loses its way a bit: with the time, with how far it goes, and with how much it turns */
        double[][] spread(Camera there, double[][] was, double seconds) {
            final double[][] f = new double[6][6];
            for (int k = 0; k < 3; k++) {
                f[k][k] = 1;
                final double[] axis = new double[3];
                axis[k] = 1;
                final double[] aside = Algebra.times(there.turn, Algebra.cross(axis, by));
                for (int i = 0; i < 3; i++) {
                    f[i][3 + k] = aside[i];
                    f[3 + i][3 + k] = turn[k][i];
                }
            }
            final double[][] result = new double[6][6];
            for (int i = 0; i < 6; i++) {
                for (int j = 0; j < 6; j++) {
                    for (int a = 0; a < 6; a++) {
                        for (int b = 0; b < 6; b++) {
                            result[i][j] += f[i][a] * was[a][b] * f[j][b];
                        }
                    }
                }
            }
            final double far = Algebra.length(by), time = Math.max(seconds, 0);
            final double place = 0.0015 * 0.0015 * time + 0.005 * 0.005 * far;
            final double around = 0.0008 * 0.0008 * time + 0.002 * 0.002 * far + 0.003 * 0.003 * angle;
            for (int i = 0; i < 3; i++) {
                result[i][i] += place;
                result[3 + i][3 + i] += around;
            }
            return result;
        }
    }

    private boolean trusted(double[] turned) {
        return (turned != null) && ((felt < 12) || (feltOff < 1.2 * spedOff + 0.0005));
    }

    /** Which of both tells better how it has turned? (The device's sensors may lie, or sit in it the other way round) */
    private void learn(double[] turn, double[] turned, double since) {
        double sped = 0, own = 0;
        for (int i = 0; i < 3; i++) {
            sped += Math.pow(turning[i] * since - turn[i], 2);
            own += (turned == null) ? 0 : Math.pow(turned[i] - turn[i], 2);
        }
        spedOff += 0.05 * (Math.sqrt(sped) - spedOff);
        if (turned != null) {
            feltOff += 0.05 * (Math.sqrt(own) - feltOff);
            felt++;
        }
    }

    private Camera moved(Camera from, double since, boolean still, double[] turned) {
        final Camera next = from.copy();
        if (!still) {
            next.place = Algebra.plus(from.place, Algebra.times(going, since));
            final double[] turn = trusted(turned) ? turned : Algebra.times(turning, 0.8 * since);
            next.turn = Algebra.times(from.turn, Algebra.turned(turn[0], turn[1], turn[2]));
        }
        return next;
    }

    /** How sure that is: less than at the last picture */
    private double[][] grown(double since, boolean still, double[] turned) {
        final double[][] result = new double[6][];
        final double steps = Math.sqrt(since * 30); // (one for a picture that comes a thirtieth of a second later)
        // (that its speed isn't known exactly adds up while no marker is seen)
        final double far = still ? 0.0003 : 0.003, slip = still ? 0 : goingOff * since * Math.sqrt(2 * without + 1);
        final double turn = still             ? 0.0003
                            : trusted(turned) ? 0.0015 + 1.5 * feltOff + 0.03 * Algebra.length(turned)
                                              : 0.01 + 0.4 * Algebra.length(turning) * since;
        for (int i = 0; i < 6; i++) {
            result[i] = spread[i].clone();
            result[i][i] += Math.pow(((i < 3) ? far : turn) * steps, 2) + ((i < 3) ? slip * slip : 0);
        }
        return result;
    }

    // ---- where things should be

    private static boolean project(Camera camera, double[][] corners, double[] to) {
        boolean all = true;
        for (int i = 0; i < 4; i++) {
            all &= camera.pixel(corners[i], to, 2 * i);
        }
        return all;
    }

    /** Where these corners should be seen. null: not in this picture, or too small or from behind */
    private static double[] expected(Camera camera, double[][] corners, int width, int height) {
        final double[] to = new double[8];
        if ((corners == null) || !project(camera, corners, to)) {
            return null;
        }
        for (int i = 0; i < 4; i++) {
            if ((to[2 * i] < 3) || (to[2 * i + 1] < 3) || (to[2 * i] > width - 3) || (to[2 * i + 1] > height - 3)) {
                return null;
            }
        }
        final double area = (to[4] - to[0]) * (to[7] - to[3]) - (to[5] - to[1]) * (to[6] - to[2]);
        return ((area <= 0) || (size(to) < 10)) ? null : to;
    }

    /** Where on a table of this height these corners are (null: nowhere) */
    private static double[][] onTable(Camera camera, double[] corners, double height) {
        final double[][] result = new double[4][];
        for (int i = 0; i < 4; i++) {
            final double[] ray = Algebra.times(camera.turn, camera.direction(corners[2 * i], corners[2 * i + 1]));
            final double far = (height - camera.place[1]) / ray[1];
            if (!(far > 0) || (far > 8)) {
                return null;
            }
            result[i] = Algebra.plus(camera.place, Algebra.times(ray, far));
        }
        return result;
    }

    /** Looks there, and around it */
    private Markers.Found near(int number, double[] corners) {
        final Markers.Found found = finder.look(number, corners);
        return ((found == null) || (far(found.corners, corners) > 0.8 * size(corners) + 40)) ? null : found;
    }

    private static double[] shifted(double[] corners, double x, double y) {
        final double[] result = new double[8];
        for (int i = 0; i < 8; i++) {
            result[i] = corners[i] + ((i % 2 == 0) ? x : y);
        }
        return result;
    }

    private static double middle(double[] corners, int which) {
        return (corners[which] + corners[2 + which] + corners[4 + which] + corners[6 + which]) / 4;
    }

    private static double size(double[] c) { // the shortest distance between two sides that lie opposite
        double least = Double.MAX_VALUE;
        final double area = Math.abs((c[4] - c[0]) * (c[7] - c[3]) - (c[5] - c[1]) * (c[6] - c[2])) / 2;
        for (int i = 0; i < 4; i++) {
            final int j = (i + 1) % 4;
            least = Math.min(least, area / Math.max(Math.hypot(c[2 * i] - c[2 * j], c[2 * i + 1] - c[2 * j + 1]), 1e-6));
        }
        return least;
    }

    private static double far(double[] a, double[] b) {
        double most = 0;
        for (int i = 0; i < 4; i++) {
            most = Math.max(most, Math.hypot(a[2 * i] - b[2 * i], a[2 * i + 1] - b[2 * i + 1]));
        }
        return most;
    }

    // ---- where the camera is

    private static final class Fitted {
        Camera at;
        double[][] errors;
    }

    /** Which of the seen markers are where they should be, for this camera? The others are taken out. False: none */
    private boolean agree(Camera camera, Table.Marker[] known, boolean takeOut) {
        int agree = 0, against = 0;
        final boolean[] wrong = new boolean[COUNT];
        for (int i = 0; i < COUNT; i++) {
            if ((seen[i] != null) && (known[i] != null)) {
                wrong[i] = Table.off(camera, known[i], seen[i].corners) > 4 + 0.06 * seen[i].size + 2 * loose(camera, known[i]);
                agree += wrong[i] ? 0 : 1;
                against += wrong[i] ? 1 : 0;
            }
        }
        if ((agree == 0) && (against > 0)) {
            return false;
        }
        for (int i = 0; takeOut && (i < COUNT); i++) {
            odd[i] = wrong[i] ? odd[i] + 1 : (seen[i] != null) ? 0 : odd[i];
            seen[i] = wrong[i] ? null : seen[i]; // (that isn't one, or somebody has moved it)
        }
        return agree > 0;
    }

    /** So far beside its place it may be seen, because that isn't known well yet (pixels) */
    private static double loose(Camera camera, Table.Marker marker) {
        return Math.min(marker.unsure, 0.1) / Math.max(Algebra.far(marker.place, camera.place), 0.1) * camera.focal;
    }

    private double off(Camera camera, Table.Marker[] known) {
        double sum = 0;
        int count = 0;
        for (int i = 0; i < COUNT; i++) {
            if ((seen[i] != null) && (known[i] != null)) {
                sum += Math.min(Table.off(camera, known[i], seen[i].corners), 30);
                count++;
            }
        }
        return (count == 0) ? Double.MAX_VALUE : sum / count;
    }

    /** From the picture alone, without what was known before. null: it doesn't tell */
    private Fitted anew(Table.Marker[] known) {
        // From each of them alone, and then with all that agree. Two ways look nearly alike when there's only one, seen small
        Camera found = null;
        double foundOff = Double.MAX_VALUE, second = Double.MAX_VALUE;
        boolean refused = false;
        for (int i = 0; i < COUNT; i++) {
            if ((seen[i] == null) || (known[i] == null)) {
                continue;
            }
            for (Camera one : alone(seen[i], known[i])) {
                // (nobody holds a camera upside down, and where up is, its sensors know well enough to choose)
                if ((up != null) ? Algebra.far(up, one.turn[1]) > 0.45 : one.turn[1][1] < 0.3) {
                    refused = true;
                    continue;
                }
                final Camera fitted = place(one, known, null, null, false).at;
                final double off = off(fitted, known);
                final boolean same = (found != null) && (Algebra.far(found.place, fitted.place) < 0.05);
                if (off < foundOff) {
                    second = same ? second : foundOff;
                    foundOff = off;
                    found = fitted;
                } else if (!same) {
                    second = Math.min(second, off);
                }
            }
        }
        // (the right one fits to a pixel or two. What's far off only is the best of those that sensors which lie have left)
        double limit = 0;
        for (int i = 0; (found != null) && (i < COUNT); i++) {
            if ((seen[i] != null) && (known[i] != null)) {
                limit = Math.max(limit, 3 + 0.03 * seen[i].size + 2 * loose(found, known[i]));
            }
        }
        found = (foundOff < limit) ? found : null;
        upInTheWay = guided ? upInTheWay : ((up != null) && refused && (found == null)) ? upInTheWay + 1 : 0;
        if ((found == null) || !(second > 1.3 * foundOff + 0.5) || !agree(found, known, true)) {
            return null;
        }
        final Fitted result = place(found, known, null, null, true);
        return (result.errors == null) ? null : result;
    }

    /** The place that fits best to all that's seen, to what's up, and to where it should be (null: not known) */
    private Fitted place(Camera from, Table.Marker[] known, Camera likely, double[][] likelySpread, boolean sure) {
        final List<Algebra.Block> blocks = new ArrayList<>();
        for (int i = 0; i < COUNT; i++) {
            if ((seen[i] == null) || (known[i] == null)) {
                continue;
            }
            // (its place in the room is known to some millimeters, and its turn to a degree or so)
            final double distance = Math.max(Algebra.far(known[i].place, from.place), 0.1);
            final double turned = Math.min(known[i].unsureTurn, 0.2) * known[i].size / 2 * from.focal / distance;
            final double[][] corners = known[i].corners();
            final double[] here = seen[i].corners;
            final double[][] measure =
                Markers.measure(i, here, Math.min(Math.max(known[i].unsure, 0.002), 0.1) * from.focal / distance, 0.3 + turned);
            blocks.add(new Algebra.Block(8, Algebra.range(0, 6)) {
                @Override
                public void of(double[] x, double[] e) {
                    Table.differences(from.moved(x, 0), corners, here, measure, e, 0);
                }
            });
        }
        if (up != null) {
            final double usual = upUsual;
            blocks.add(new Algebra.Block(3, Algebra.range(3, 3)) {
                @Override
                public void of(double[] x, double[] e) {
                    final double[][] turn = Algebra.times(from.turn, Algebra.turned(x[3], x[4], x[5]));
                    for (int i = 0; i < 3; i++) {
                        e[i] = (turn[1][i] - up[i]) / usual;
                    }
                }
            });
        }
        final double[][] measure = (likely == null) ? null : Algebra.lower(Algebra.inverse(likelySpread));
        if (likely != null) {
            final double[] to = axis(Algebra.times(transposed(from.turn), likely.turn));
            blocks.add(new Algebra.Block(6, Algebra.range(0, 6)) {
                @Override
                public void of(double[] x, double[] e) {
                    final double[] d = new double[6];
                    for (int i = 0; i < 3; i++) {
                        d[i] = from.place[i] + x[i] - likely.place[i];
                        d[3 + i] = x[3 + i] - to[i];
                    }
                    for (int i = 0; i < 6; i++) {
                        e[i] = 0;
                        for (int j = i; j < 6; j++) {
                            e[i] += measure[i][j] * d[j];
                        }
                    }
                }
            });
        }
        final Fitted result = new Fitted();
        result.at = from;
        if (!blocks.isEmpty()) {
            final Algebra.Fit fit = Algebra.fit(blocks, 6, 4, 10, sure);
            result.at = from.moved(fit.x, 0);
            result.errors = fit.errors;
        }
        return result;
    }

    /** The two places from where a single marker looks like that */
    private List<Camera> alone(Markers.Found found, Table.Marker marker) {
        final List<Camera> all = new ArrayList<>();
        final Camera origin = new Camera(lens.focal, lens.middleX, lens.middleY);
        origin.k1 = lens.k1;
        origin.k2 = lens.k2;
        for (Table.Marker there : Table.both(origin, found.number, found.corners, marker.size)) {
            // The marker as seen from the camera, and where it is: so the camera is there
            final Camera c = origin.copy();
            c.turn = Algebra.times(marker.turn, transposed(there.turn));
            c.place = Algebra.minus(marker.place, Algebra.times(c.turn, there.place));
            all.add(c);
        }
        return all;
    }

    /** How far things on the table may be off, as this camera sees them (m): for those that are in its picture, or nearly */
    private static double unsure(Camera camera, double[][] errors, Table.Marker[] known) {
        if (errors == null) {
            return 1;
        }
        double[] middle = new double[3];
        double worst = 0;
        int count = 0;
        for (Table.Marker marker : known) {
            if (marker != null) {
                middle = Algebra.plus(middle, marker.place);
                count++;
                final double[] there = Algebra.back(camera.turn, Algebra.minus(marker.place, camera.place));
                if ((there[2] < -0.05) && (Math.hypot(there[0], there[1]) < -there[2])) {
                    worst = Math.max(worst, aside(camera, errors, marker.place));
                }
            }
        }
        return (count == 0) ? 1 : Math.max(worst, aside(camera, errors, Algebra.times(middle, 1.0 / count)));
    }

    /** How far beside its place something there may appear (m) */
    private static double aside(Camera camera, double[][] errors, double[] point) {
        final double[] away = Algebra.minus(point, camera.place), ray = Algebra.one(away);
        // (moved with the camera, and turned around it)
        final double[][] way = new double[6][];
        for (int k = 0; k < 3; k++) {
            final double[] step = new double[3];
            step[k] = 1;
            way[k] = step;
            way[3 + k] = Algebra.cross(new double[] { camera.turn[0][k], camera.turn[1][k], camera.turn[2][k] }, away);
        }
        double sum = 0;
        for (int a = 0; a < 6; a++) {
            for (int b = 0; b < 6; b++) {
                sum += errors[a][b] * (Algebra.dot(way[a], way[b]) - Algebra.dot(way[a], ray) * Algebra.dot(way[b], ray));
            }
        }
        return Math.sqrt(Math.max(sum, 0));
    }

    // ---- turns, and between two

    private static double[][] transposed(double[][] m) {
        return new double[][] { { m[0][0], m[1][0], m[2][0] }, { m[0][1], m[1][1], m[2][1] }, { m[0][2], m[1][2], m[2][2] } };
    }

    /** A turn as its axis, as long as its angle */
    private static double[] axis(double[][] turn) {
        final double[] q = Algebra.quaternion(turn);
        final double sine = Math.sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
        final double angle = 2 * Math.atan2(sine, Math.abs(q[3])) * Math.signum(q[3] == 0 ? 1 : q[3]);
        final double factor = (sine < 1e-9) ? 2 : angle / sine;
        return new double[] { q[0] * factor, q[1] * factor, q[2] * factor };
    }

    /** How far the markers' middles are apart in both pictures (pixels). inside: only of those that are in the picture. (Far beside it
     * a small turn moves them a lot) */
    private static double apart(Camera a, Camera b, Table.Marker[] known, boolean inside) {
        double most = 0;
        final double[] p = new double[4];
        for (Table.Marker marker : known) {
            if ((marker != null) && a.pixel(marker.place, p, 0) && b.pixel(marker.place, p, 2) &&
                (!inside || ((p[0] > 0) && (p[1] > 0) && (p[0] < 2 * a.middleX) && (p[1] < 2 * a.middleY)))) {
                most = Math.max(most, Math.hypot(p[0] - p[2], p[1] - p[3]));
            }
        }
        return most;
    }

    private static Camera between(Camera a, Camera b, double part) {
        if (part >= 1) {
            return b;
        }
        final Camera c = b.copy();
        c.place = Algebra.plus(a.place, Algebra.times(Algebra.minus(b.place, a.place), part));
        final double[] axis = axis(Algebra.times(transposed(a.turn), b.turn));
        c.turn = Algebra.times(a.turn, Algebra.turned(axis[0] * part, axis[1] * part, axis[2] * part));
        return c;
    }
}
