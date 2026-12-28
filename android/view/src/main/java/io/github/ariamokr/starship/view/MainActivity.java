package io.github.ariamokr.starship.view;

import android.Manifest;
import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.content.res.ColorStateList;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.graphics.Matrix;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.hardware.camera2.CameraAccessException;
import android.hardware.display.DisplayManager;
import android.media.AudioManager;
import android.media.Image;
import android.media.ToneGenerator;
import android.net.wifi.WifiInfo;
import android.net.wifi.WifiManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.text.Html;
import android.text.method.LinkMovementMethod;
import android.util.Log;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;

import com.google.ar.core.ArCoreApk;

import io.github.ariamokr.starship.markers.Camera;
import io.github.ariamokr.starship.markers.Table;
import io.github.ariamokr.starship.markers.Tracker;

import java.io.IOException;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * Starship Live View: this tablet's camera shows the table, the room and the player, and the game's miniature is in the
 * picture, where the player sees it in the headset (see android/README.md). The headset draws it as seen from here, and
 * sends it over the home network.
 */
public final class MainActivity extends Activity
    implements Headset.Listener, Feed.Listener, Whereabouts.Listener, Hands.Listener, SurfaceHolder.Callback {
    private static final String TAG = "StarshipView";
    private static final int ASK_CAMERA = 1;
    private static final long MILLISECOND = 1000000L;

    private final Handler main = new Handler(Looper.getMainLooper());
    private SharedPreferences settings;
    private Overlay overlay;
    private LinearLayout usual, handButtons;
    private Button filmButton, timerButton, handsButton, done;
    private TextView notice;
    private long started;

    private Painter painter;
    private volatile Feed feed;
    private boolean noCamera; // the player doesn't allow it
    // Google's AR service, which follows this device through the room (ArFeed)
    private ArCoreApk.Availability service = ArCoreApk.Availability.UNKNOWN_CHECKING;
    private boolean serviceFailed; // it's there, but doesn't work here
    private int source;            // where the pictures come from now (sources)
    // It's Google's code in this app's own process. If it brought the app down each time, nobody could use the app any more. So
    // the app remembers while it runs: twice in a row, and it's left out until the player chooses it again
    private static final String RUNS = "serviceRuns", FALLS = "serviceFalls";
    private static final int MOST_FALLS = 2;
    private static boolean looked; // in this process
    private volatile String problem;
    // Hands in front of the miniature. The model that finds them is Google's code, too: the same for it
    private volatile Hands hands;
    private boolean handsFailed;
    private static final String HANDS = "hands", HANDS_RUN = "handsRun", HAND_FALLS = "handFalls";
    private WifiManager.MulticastLock hears;
    private WifiManager.WifiLock quick;

    // The connection
    private Headset headset;
    private volatile boolean connected, hasPlaces, tooOld, hasSound; // (hasSound: the game there can send it)
    private volatile boolean worn, miniature;   // the headset, and whether there's a miniature to be seen
    private volatile boolean photo, hidden;     // the game stands still for pictures; and the player has hidden the miniature
    private volatile long photoSince;           // since one of both has changed, by the clock
    private long slowSince;                     // the last time that the miniature stood still because nothing came
    private volatile String eyes = "none";      // whether the game may use its cameras
    private static final int NO_ROOM = -1;
    private int room = NO_ROOM;                 // the number that the headset gives it. (On the network's thread)
    private volatile long lastVideo;            // by the clock; 0: nothing to be seen just now
    private VideoIn decoder;
    private Surface videoSurface;
    private int videoWidth, videoHeight;
    private Boolean askedOften; // what the headset was told last about how often to look (null: nothing yet)
    private String said = "";   // and what its menu shows

    // Where this tablet is
    private Motion motion;
    private Whereabouts whereabouts;
    private volatile boolean placed;
    // The other way, without the headset's cameras or without markers: the player has shown the places with the controller
    private final Aim aim = new Aim();
    private double[][] handPoints;  // set by hand (null: not)
    private Camera handCamera;      // where it is by those, as long as it stands still
    private boolean aimed;          // the markers' places are known by that already

    private volatile Films.Film film; // (the headset's thread brings its sound)
    private boolean filmStarting;
    private long filmSince;

    // The timer for photos: its seconds (0: off), when the next photo is taken (0: none is on its way), what's shown of that
    private static final int[] TIMERS = { 0, 3, 10 };
    private int timer, secondsShown;
    private long photoAt;
    private ToneGenerator tones;

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        settings = getPreferences(Context.MODE_PRIVATE);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);

        final FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(Color.BLACK);
        final SurfaceView surface = new SurfaceView(this);
        surface.getHolder().addCallback(this);
        root.addView(surface);
        overlay = new Overlay(this);
        root.addView(overlay);
        usual = bar(root);
        button(usual, "Photo", v -> shoot());
        timerButton = button(usual, "", v -> nextTimer());
        filmButton = button(usual, "Video", v -> toggleFilm());
        handsButton = button(usual, "", v -> toggleHands());
        button(usual, "Set by\nhand", v -> beginByHand());
        button(usual, "Other\ncamera", v -> nextCamera());
        handButtons = bar(root);
        done = button(handButtons, "Done", v -> endByHand(true));
        button(handButtons, "Cancel", v -> endByHand(false));
        handButtons.setVisibility(View.GONE);
        notice = notice(root);
        setContentView(root);
        timer = settings.getInt("timer", 0);
        tellTimer();
        setVolumeControlStream(AudioManager.STREAM_MUSIC);
        started = System.nanoTime();
        Journal.begin(this);
        if (!looked) {
            looked = true;
            if (settings.getBoolean(HANDS_RUN, false)) { // (it begins later than the service, so that isn't it)
                final int falls = settings.getInt(HAND_FALLS, 0) + 1;
                settings.edit().putBoolean(RUNS, false).putBoolean(HANDS_RUN, false).putInt(HAND_FALLS, falls).apply();
                Log.w(TAG, "the app ended suddenly while it was looking for hands, " + falls + " times in a row");
            } else if (settings.getBoolean(RUNS, false)) {
                final int falls = settings.getInt(FALLS, 0) + 1;
                settings.edit().putBoolean(RUNS, false).putInt(FALLS, falls).apply();
                Log.w(TAG, "the app ended suddenly while the AR service was running, " + falls + " times in a row");
            }
        }
        if (settings.getInt(FALLS, 0) >= MOST_FALLS) {
            serviceFailed = true;
            final String text = "Google's AR service has ended this app twice. It goes on without it. \"Other camera\" tries it again";
            Toast.makeText(this, text, Toast.LENGTH_LONG).show();
        }
        if (settings.getInt(HAND_FALLS, 0) >= MOST_FALLS) {
            handsFailed = true;
            final String text = "Looking for hands has ended this app twice. It goes on without that. \"Hands\" tries it again";
            Toast.makeText(this, text, Toast.LENGTH_LONG).show();
        }
        tellHands();

        getSystemService(DisplayManager.class).registerDisplayListener(turned, main);
    }

    /** Google wants everybody to know that its service is used, and what for */
    private TextView notice(FrameLayout root) {
        final TextView text = new TextView(this);
        text.setText(Html.fromHtml("This application runs on <a href=\"https://play.google.com/store/apps/details?id=com.google.ar.core\">"
                                       + "Google Play Services for AR</a> (ARCore), which is provided by Google and governed by the "
                                       + "<a href=\"https://policies.google.com/privacy\">Google Privacy Policy</a>. It follows how this "
                                       + "tablet moves through the room.",
                                   Html.FROM_HTML_MODE_COMPACT));
        text.setMovementMethod(LinkMovementMethod.getInstance());
        text.setTextColor(Color.WHITE);
        text.setLinkTextColor(0xFF9CC8FF);
        text.setTextSize(14);
        text.setMaxWidth(dp(560));
        text.setPadding(dp(12), dp(8), dp(12), dp(8));
        final GradientDrawable shape = new GradientDrawable();
        shape.setCornerRadius(dp(10));
        shape.setColor(0xB0101418);
        text.setBackground(shape);
        final FrameLayout.LayoutParams at = new FrameLayout.LayoutParams(FrameLayout.LayoutParams.WRAP_CONTENT,
                                                                         FrameLayout.LayoutParams.WRAP_CONTENT,
                                                                         Gravity.START | Gravity.BOTTOM);
        at.setMargins(dp(24), 0, dp(120), dp(24));
        text.setVisibility(View.GONE);
        root.addView(text, at);
        return text;
    }

    private LinearLayout bar(FrameLayout root) {
        final LinearLayout bar = new LinearLayout(this);
        bar.setOrientation(LinearLayout.VERTICAL);
        bar.setGravity(Gravity.CENTER);
        final FrameLayout.LayoutParams at = new FrameLayout.LayoutParams(FrameLayout.LayoutParams.WRAP_CONTENT,
                                                                         FrameLayout.LayoutParams.WRAP_CONTENT,
                                                                         Gravity.END | Gravity.CENTER_VERTICAL);
        at.setMarginEnd(dp(8));
        root.addView(bar, at);
        return bar;
    }

    private Button button(LinearLayout bar, String text, View.OnClickListener click) {
        // (six of them have to fit above each other, on a phone too)
        final int gap = (getResources().getConfiguration().screenHeightDp < 540) ? 3 : 9;
        final int size = Math.min(84, (getResources().getConfiguration().screenHeightDp - 8) / 6 - 2 * gap);
        final Button button = new Button(this);
        button.setText(text);
        button.setAllCaps(false);
        button.setTextSize((size < 75) ? 12 : 15);
        button.setTextColor(Color.WHITE);
        button.setPadding(0, 0, 0, 0);
        button.setStateListAnimator(null);
        final GradientDrawable shape = new GradientDrawable();
        shape.setCornerRadius(dp(42));
        shape.setColor(0xB0202830);
        shape.setStroke(dp(1), 0x60FFFFFF);
        button.setBackground(new RippleDrawable(ColorStateList.valueOf(0x60FFFFFF), shape, null));
        button.setOnClickListener(click);
        final LinearLayout.LayoutParams at = new LinearLayout.LayoutParams(dp(size), dp(size));
        at.setMargins(0, dp(gap), 0, dp(gap));
        bar.addView(button, at);
        return button;
    }

    private int dp(int value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }

    @Override
    protected void onStart() {
        super.onStart();
        if (checkSelfPermission(Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED) {
            noCamera = false;
            begin();
        } else if (!noCamera) {
            noCamera = true;
            requestPermissions(new String[] { Manifest.permission.CAMERA }, ASK_CAMERA);
        }
        tell();
    }

    @Override
    public void onRequestPermissionsResult(int request, String[] permissions, int[] results) {
        noCamera = (results.length == 0) || (results[0] != PackageManager.PERMISSION_GRANTED);
        if (!noCamera && (painter == null)) {
            begin();
        }
        tell();
    }

    private void begin() {
        painter = new Painter();
        if (window != null) {
            painter.setWindow(window, windowWidth, windowHeight);
        }
        motion = new Motion(this);
        whereabouts = new Whereabouts(motion, this);
        startHands();
        startFeed();
        final WifiManager wifi = getApplicationContext().getSystemService(WifiManager.class);
        hears = wifi.createMulticastLock(TAG); // (else a tablet may not listen to calls to everybody)
        hears.acquire();
        quick = wifi.createWifiLock(WifiManager.WIFI_MODE_FULL_LOW_LATENCY, TAG);
        quick.acquire();
        final Intent intent = getIntent();
        headset = new Headset(this, Build.MODEL, intent.getStringExtra("host"), intent.getIntExtra("port", 47291),
                              settings);
        main.post(clock);
    }

    @Override
    protected void onStop() {
        super.onStop();
        main.removeCallbacks(clock);
        stopTimer();
        if (tones != null) {
            tones.release();
            tones = null;
        }
        if (painter == null) {
            return;
        }
        if (overlay.byHand()) {
            endByHand(false);
        }
        stopFilm();
        headset.stop();
        headset = null;
        closeFeed();
        feed = null;
        stopHands();
        whereabouts.stop();
        whereabouts = null;
        motion.stop();
        motion = null;
        synchronized (this) {
            stopVideo();
        }
        synchronized (aim) {
            aim.places(null, null);
            handPoints = null;
            handCamera = null;
        }
        painter.stop();
        painter = null;
        hears.release();
        quick.release();
        connected = hasPlaces = worn = miniature = placed = photo = hidden = false;
    }

    @Override
    protected void onDestroy() {
        getSystemService(DisplayManager.class).unregisterDisplayListener(turned);
        Journal.end();
        super.onDestroy();
    }

    @Override
    public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (!focused) {
            return;
        }
        if (Build.VERSION.SDK_INT >= 30) {
            final WindowInsetsController bars = getWindow().getInsetsController();
            if (bars != null) {
                bars.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                bars.hide(WindowInsets.Type.systemBars());
            }
        } else {
            getWindow().getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION |
                View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN |
                View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        }
    }

    // ---- the window

    private Surface window;
    private int windowWidth, windowHeight;

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        window = holder.getSurface();
        windowWidth = width;
        windowHeight = height;
        if (painter != null) {
            painter.setWindow(window, width, height);
        }
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        window = null;
        if (painter != null) {
            painter.dropWindow();
        }
    }

    // ---- the camera

    private int displayTurn() {
        final int rotation = getWindowManager().getDefaultDisplay().getRotation();
        return (rotation == Surface.ROTATION_90)    ? 90
               : (rotation == Surface.ROTATION_180) ? 180
               : (rotation == Surface.ROTATION_270) ? 270
                                                    : 0;
    }

    private int feedDisplayTurn;

    /** What the pictures can come from: the main camera with the AR service, if there is one (GUIDED); then all cameras without
     * it, each as its number (CameraFeed) */
    private static final int GUIDED = -1;

    private List<Integer> sources() throws CameraAccessException {
        final List<Integer> all = new ArrayList<>();
        if (service == ArCoreApk.Availability.SUPPORTED_INSTALLED) {
            all.add(GUIDED);
        }
        for (int i = 0; i < CameraFeed.all(this).size(); i++) {
            all.add(i);
        }
        return all;
    }

    private static String nameOf(int source) {
        return (source == GUIDED) ? "The main camera, with Google's AR service"
                                  : "Camera " + (source + 1) + ", by the markers alone";
    }

    /** The one that the player has chosen last, if it's there and works */
    private int chosen(List<Integer> all) {
        final int last = settings.getInt("source", GUIDED);
        return (!all.contains(last) || ((last == GUIDED) && serviceFailed)) ? 0 : last;
    }

    private void closeFeed() {
        feed.close();
        if (feed instanceof ArFeed) { // (it has got this far: all is well)
            settings.edit().putBoolean(RUNS, false).putInt(FALLS, serviceFailed ? settings.getInt(FALLS, 0) : 0).apply();
        }
    }

    private void startFeed() {
        problem = null;
        feedDisplayTurn = displayTurn();
        if (!TestFeed.wanted(this)) {
            service = ArFeed.look(this);
            if (service.isTransient()) { // (it's just finding out)
                main.removeCallbacks(lookAgain);
                main.postDelayed(lookAgain, 300);
            }
        }
        try {
            if (TestFeed.wanted(this)) {
                feed = new TestFeed(this, this);
            } else {
                source = chosen(sources());
                feed = (source == GUIDED) ? new ArFeed(this, feedDisplayTurn, this)
                                          : new CameraFeed(this, source, feedDisplayTurn, false, this);
                if (source == GUIDED) {
                    settings.edit().putBoolean(RUNS, true).commit(); // (at once: afterwards it may be too late)
                }
                Log.i(TAG, "pictures: " + nameOf(source) + " (AR service: " + service + (serviceFailed ? ", failed" : "") + ")");
            }
        } catch (CameraAccessException | RuntimeException e) {
            feed = new Feed() {
                @Override
                void open() {
                }

                @Override
                void close() {
                }
            };
            onProblem("The camera can't be used: " + e.getMessage());
            return;
        }
        final boolean across = (feed.turn % 180) == 0;
        overlay.setPictureSize(across ? feed.width : feed.height, across ? feed.height : feed.width);
        Log.i(TAG, "camera: " + feed.width + " x " + feed.height + ", focal length " + Math.round(feed.focal) +
                       " px, turned by " + feed.turn);
        painter.newCamera();
        whereabouts.use(feed);
        feed.open();
        tellNotice();
    }

    private final Runnable lookAgain = new Runnable() {
        @Override
        public void run() {
            if ((painter == null) || serviceFailed) {
                return;
            }
            service = ArFeed.look(MainActivity.this);
            if (service.isTransient()) {
                main.postDelayed(this, 300);
            } else if ((service == ArCoreApk.Availability.SUPPORTED_INSTALLED) && (settings.getInt("source", GUIDED) == GUIDED)) {
                restartFeed();
            }
        }
    };

    @Override
    public void onGuideLost(Feed from, String why) {
        main.post(() -> {
            if (from == feed) {
                serviceFailed = true; // (until the app is started again)
                restartFeed();
            }
        });
    }

    @Override
    public void onLost(Feed from) {
        main.postDelayed(() -> {
            if (from == feed) {
                restartFeed();
            }
        }, 3000);
    }

    /** The main one with the AR service, and without it, one with a wider view if there is one, the one at the front */
    private void nextCamera() {
        if (painter == null) {
            return;
        }
        try {
            final List<Integer> all = sources();
            if (!all.isEmpty()) {
                final int next = all.get((all.indexOf(source) + 1) % all.size());
                settings.edit().putInt("source", next).apply();
                if (next == GUIDED) { // (once more, then)
                    serviceFailed = false;
                    settings.edit().putInt(FALLS, 0).apply();
                }
                Toast.makeText(this, nameOf(next), Toast.LENGTH_SHORT).show();
            }
        } catch (CameraAccessException e) {
            onProblem("The camera can't be used: " + e.getMessage());
            return;
        }
        restartFeed();
    }

    private void restartFeed() {
        if (painter == null) {
            return;
        }
        closeFeed();
        startFeed();
        synchronized (aim) {
            handPoints = null;
            handCamera = null;
            aim.forget();
        }
    }

    /** The tablet lies the other way round now (that's no new layout for the app) */
    private final DisplayManager.DisplayListener turned = new DisplayManager.DisplayListener() {
        @Override
        public void onDisplayAdded(int id) {
        }

        @Override
        public void onDisplayRemoved(int id) {
        }

        @Override
        public void onDisplayChanged(int id) {
            if ((painter == null) || (displayTurn() == feedDisplayTurn)) {
                return;
            }
            feedDisplayTurn = displayTurn();
            feed.turned(feedDisplayTurn); // (the camera goes on, and so does the AR service: a new start would take it a while)
            final boolean across = (feed.turn % 180) == 0;
            overlay.setPictureSize(across ? feed.width : feed.height, across ? feed.height : feed.width);
            painter.newCamera();
            synchronized (aim) {
                handPoints = null;
                handCamera = null;
                aim.forget();
            }
        }
    };

    @Override
    public void onPicture(Image image, long time) {
        final Feed from = feed;
        final Painter to = painter;
        final Whereabouts where = whereabouts;
        if ((from != null) && (to != null) && (where != null)) {
            to.cameraPicture(image, time, from.turn);
            where.picture(image, time);
            final Hands finder = hands;
            if (finder != null) {
                finder.picture(image, time, from.turn);
            }
        }
        image.close();
    }

    @Override
    public void onGuide(Tracker.Guide guide, double[] lens, long time) {
        final Whereabouts where = whereabouts;
        if (where != null) {
            where.guide(guide, lens, time);
        }
    }

    @Override
    public void onProblem(String newProblem) {
        problem = newProblem;
        Log.w(TAG, newProblem);
        main.post(this::tell);
    }

    // ---- hands in front of the miniature

    private void startHands() {
        if (!handsFailed && settings.getBoolean(HANDS, true)) {
            hands = new Hands(this, this);
        }
    }

    private void stopHands() {
        final Hands finder = hands;
        hands = null;
        if (finder != null) {
            finder.stop();
            settings.edit().putBoolean(HANDS_RUN, false).putInt(HAND_FALLS, 0).apply(); // (it has got this far: all is well)
        }
    }

    private void toggleHands() {
        final boolean on = !settings.getBoolean(HANDS, true) || handsFailed;
        settings.edit().putBoolean(HANDS, on).putInt(HAND_FALLS, 0).apply();
        handsFailed = false;
        if (painter != null) {
            stopHands();
            startHands();
        }
        tellHands();
        Toast.makeText(this, on ? "Hands in front of the miniature are shown there" : "The miniature is drawn over everything",
                       Toast.LENGTH_SHORT).show();
    }

    private void tellHands() {
        handsButton.setText((settings.getBoolean(HANDS, true) && !handsFailed) ? "Hands\non" : "Hands\noff");
    }

    @Override
    public void onHandsBegin() {
        settings.edit().putBoolean(HANDS_RUN, true).commit(); // (at once: afterwards it may be too late)
    }

    @Override
    public void onHands(Hands.Answer its) {
        final Painter to = painter;
        if (to != null) {
            to.hands(its);
        }
    }

    @Override
    public void onHandsLost(String why) {
        main.post(() -> {
            handsFailed = true; // (until the app is started again)
            stopHands();
            tellHands();
        });
    }

    @Override
    public void onBody(double[] ship, double[] head, double[] left, double[] right) {
        final Hands finder = hands;
        if (finder != null) {
            finder.body(ship, head, left, right);
        }
    }

    // ---- where this tablet is, in the thread that works it out

    @Override
    public void onMarks(List<double[]> corners, long time) {
        final Painter to = painter;
        if (to != null) {
            to.marks(time, corners);
        }
    }

    @Override
    public void onPlace(Camera camera, long time) {
        final Feed from = feed;
        final Headset to = headset;
        final Whereabouts where = whereabouts;
        if ((from == null) || (to == null) || (where == null)) {
            return;
        }
        final boolean across = (from.turn % 180) == 0;
        final int width = across ? from.width : from.height, height = across ? from.height : from.width;
        if (camera == null) {
            camera = byController(where, from, width, height);
        }
        placed = camera != null;
        main.removeCallbacks(outline);
        main.post(outline);
        final Painter picture = painter;
        if (picture != null) {
            picture.place(time, camera, where.middle());
        }
        final Hands finder = hands;
        if (finder != null) {
            finder.place(camera, time);
            finder.want((camera != null) && (lastVideo != 0));
        }
        if (!connected || (camera == null)) {
            return;
        }
        final double scale = Math.min(1, 1440.0 / Math.max(width, height)) * (1 + 2 * Shift.MARGIN);
        to.sendView(camera, width, height, (int) Math.round(width * scale), (int) Math.round(height * scale), time);
    }

    /** Without the headset's cameras: from the five places that the player has touched with the controller */
    private Camera byController(Whereabouts where, Feed from, int width, int height) {
        synchronized (aim) {
            if (handCamera != null) {
                return handCamera;
            }
            if (!hasPlaces || aimed || (aim.state() == Aim.State.NO_PLACES)) {
                return null;
            }
            final double[][] seen = new double[4][];
            final Table.View view = new Table.View();
            for (double[] one : where.outlines()) {
                final int number = (int) one[8] - 1;
                view.corners[number] = java.util.Arrays.copyOf(one, 8);
                view.sizes[number] = 30;
                seen[number] = crossing(one);
            }
            if (!aim.look(seen, from.focal, width, height)) {
                return null;
            }
            // From here on it's as if the headset had seen the markers: this tablet may be moved, too
            view.camera = camera(aim.camera(), width, height);
            aimed = true;
            where.shown(view, aim.middles());
            return null;
        }
    }

    private static Camera camera(Solver.Camera from, int width, int height) {
        final Camera camera = new Camera(from.focal, width / 2.0, height / 2.0);
        camera.place = from.place;
        camera.turn = from.turn;
        return camera;
    }

    /** Where the lines from corner to corner cross: a marker's middle, also seen from the side */
    private static double[] crossing(double[] c) {
        final double ax = c[4] - c[0], ay = c[5] - c[1], bx = c[6] - c[2], by = c[7] - c[3];
        final double det = ax * by - ay * bx;
        final double t = (Math.abs(det) < 1e-9) ? 0.5 : ((c[2] - c[0]) * by - (c[3] - c[1]) * bx) / det;
        return new double[] { c[0] + t * ax, c[1] + t * ay };
    }

    // ---- the headset, in its thread

    @Override
    public void onConnected(boolean on) {
        connected = on;
        askedOften = null;
        said = "";
        room = NO_ROOM;
        tooOld = hasSound = false;
        final Whereabouts where = whereabouts;
        if (!on) {
            hasPlaces = worn = miniature = photo = hidden = false;
            lastVideo = 0;
            synchronized (this) {
                stopVideo();
            }
            synchronized (aim) {
                aim.places(null, null);
                handCamera = null;
            }
            if (where != null) {
                where.forget(); // (when it comes back, its room may have another middle)
            }
        } else {
            worn = false; // (it will tell in a moment)
            eyes = "off";
        }
        main.post(this::tell);
    }

    @Override
    public void onVersion(int version) {
        tooOld = version < 2;
        hasSound = version >= 4;
        main.post(() -> {
            if ((film != null) && (film.sound != null) && (headset != null)) {
                headset.sendHear(true); // (it's there again: the video goes on)
            }
            tell();
        });
    }

    @Override
    public void onSound(byte[] data) {
        final Films.Film one = film;
        if ((one != null) && (one.sound != null)) {
            one.sound.add(data, System.nanoTime());
        }
    }

    @Override
    public void onSeen(Table.View view) {
        final Whereabouts where = whereabouts;
        if (where != null) {
            where.seen(view);
        }
    }

    @Override
    public void onState(boolean nowWorn, String nowEyes, boolean nowMiniature, boolean nowPhoto, boolean nowHidden, int nowRoom) {
        final Whereabouts where = whereabouts;
        if ((room != NO_ROOM) && (nowRoom != room) && (where != null)) {
            Log.i(TAG, "headset: the room's origin has moved");
            where.forget(); // (all places were told from the old one)
            final Painter picture = painter;
            if (picture != null) {
                picture.forgetMiniatures();
            }
        }
        room = nowRoom;
        if (!eyes.equals(nowEyes) || (worn != nowWorn)) {
            Log.i(TAG, "headset: " + (nowWorn ? "worn" : "not worn") + ", its cameras: " + nowEyes);
        }
        worn = nowWorn;
        eyes = nowEyes;
        miniature = nowMiniature;
        if ((photo != nowPhoto) || (hidden != nowHidden)) {
            photoSince = System.nanoTime();
            Log.i(TAG, "headset: " + (nowPhoto ? "photo pause" : "no photo pause") + (nowHidden ? ", the miniature is hidden" : ""));
        }
        photo = nowPhoto;
        hidden = nowHidden;
        main.post(this::tell);
    }

    @Override
    public void onPlaces(Solver.Shown[] places, double[] front) {
        hasPlaces = places != null;
        synchronized (aim) {
            aim.places(places, front);
            handCamera = null;
            aimed = false;
        }
        setByHand();
        main.post(this::tell);
    }

    @Override
    public void onVideoSetup(int width, int height, byte[] setup) {
        synchronized (this) {
            final Painter to = painter;
            if (to == null) {
                return;
            }
            if (decoder != null) {
                decoder.stop();
                decoder = null;
            }
            if ((width != videoWidth) || (height != videoHeight)) {
                videoSurface = to.videoSurface(width, height);
                videoWidth = width;
                videoHeight = height;
            }
            try {
                final int number = ++decoders;
                decoder = new VideoIn(width * 2, height, setup, videoSurface,
                                      () -> main.postDelayed(() -> newDecoder(number, width, height, setup), 500),
                                      () -> main.post(this::askForWhole));
                Log.i(TAG, "video: " + width + " x " + height);
                problem = NO_DECODER.equals(problem) ? null : problem;
            } catch (IOException e) {
                Log.e(TAG, "no decoder", e);
                onProblem(NO_DECODER);
            }
        }
    }

    private void askForWhole() {
        if (connected && (headset != null)) {
            Log.w(TAG, "the video's decoder needs a whole picture");
            headset.sendLost();
        }
    }

    /** That one has stopped working. (The new one asks the headset for a picture that's complete in itself) */
    private void newDecoder(int instead, int width, int height, byte[] setup) {
        synchronized (this) {
            if ((painter != null) && (decoder != null) && (decoders == instead)) {
                Log.w(TAG, "the decoder has stopped working: another one");
                onVideoSetup(width, height, setup);
            }
        }
    }

    private static final String NO_DECODER = "This device can't decode the headset's video";
    private int decoders; // so many there have been

    @Override
    public void onVideo(byte[] data, long time, boolean key) {
        synchronized (this) {
            if (decoder != null) {
                decoder.put(data, time, key);
            }
        }
        if (lastVideo == 0) {
            final Painter to = painter;
            if (to != null) {
                to.showMiniature(true);
            }
        }
        lastVideo = System.nanoTime();
    }

    @Override
    public void onNothing() {
        lastVideo = 0;
        final Painter to = painter;
        if (to != null) {
            to.showMiniature(false);
        }
        main.post(this::tell);
    }

    @Override
    public void onSnap(long time) {
        main.post(() -> takePhoto(time));
    }

    private void stopVideo() {
        if (decoder != null) {
            decoder.stop();
            decoder = null;
        }
        videoWidth = videoHeight = 0;
        videoSurface = null;
        lastVideo = 0; // (with the next one, the miniature is to be shown again)
        final Painter to = painter;
        if (to != null) {
            to.showMiniature(false);
        }
    }

    // ---- what the player reads

    private final Runnable clock = new Runnable() {
        private int count;

        @Override
        public void run() {
            tell();
            if (count++ % 20 == 0) {
                final WifiInfo wifi = wifi();
                Log.i(TAG, (wifi == null) ? "no Wi-Fi"
                                          : "Wi-Fi: " + wifi.getFrequency() + " MHz, " + wifi.getRssi() + " dBm, " +
                                                wifi.getRxLinkSpeedMbps() + " Mbit/s to here, " + wifi.getTxLinkSpeedMbps() + " from here");
            }
            if (film != null) {
                final long seconds = (System.nanoTime() - filmSince) / 1000 / MILLISECOND;
                filmButton.setText(String.format(Locale.US, "Stop\n%d:%02d", seconds / 60, seconds % 60));
            }
            main.postDelayed(this, 500);
        }
    };

    /** The markers that this tablet sees, until the miniature is there */
    private final Runnable outline = new Runnable() {
        @Override
        public void run() {
            final Whereabouts where = whereabouts;
            final Painter picture = painter;
            final boolean live = (picture != null) && (picture.together() > 0);
            overlay.setOutlines((live || (where == null)) ? new ArrayList<>() : where.outlines());
        }
    };

    private void tell() {
        if (overlay.byHand()) {
            return;
        }
        final Painter picture = painter;
        final long together = (picture == null) ? 0 : picture.together();
        final boolean live = connected && (together > 0);
        final Whereabouts where = whereabouts;
        String forHeadset = "";
        final String text;
        if (noCamera) {
            text = "This app needs the camera: it shows you and your room, with the game's miniature on your table. "
                + "Allow it in the tablet's settings, under Apps, Starship Live View, Permissions";
        } else if (problem != null) {
            text = problem;
        } else if (!connected) {
            text = "Looking for the headset. In Star Fox there, open the menu, AR, and switch on \"Live view on a tablet\". "
                + "Both have to be in the same Wi-Fi";
        } else if (tooOld) {
            text = "Star Fox on the headset is older than this app. Update it there: both have to be of the same version";
        } else if (!worn) {
            text = "Connected. Now put the headset on, with Star Fox running: it only shows something while it's worn";
        } else if (live && (picture.still() > 700 * MILLISECOND)) {
            slowSince = System.nanoTime();
            text = slow();
        } else if (live && (System.nanoTime() - photoSince < 7000 * MILLISECOND) && (photo || hidden)) {
            text = hidden ? "The headset doesn't show the miniature now, so that you can see this tablet there. "
                                + (photo ? "Y goes on like that, X" : "X") + " brings it back"
                          : "The game stands still for pictures. In the headset, X hides the miniature, so that you can see "
                                + "this tablet, also when the game goes on";
        } else if (live) {
            text = (together < 3000 * MILLISECOND)                                              ? "Live"
                   : (slowSince != 0) && (System.nanoTime() - slowSince < 4000 * MILLISECOND) ? slow()
                                                                                                : "";
        } else if (placed) {
            text = miniature ? "Just a moment"
                             : "Ready. The miniature appears here when it's on your table: in Corneria and Meteo, with AR on";
        } else if (where == null) {
            text = "";
        } else {
            final boolean[] here = where.seenHere(), there = where.seenThere(), known = where.known();
            final boolean looks = eyes.equals("on") || eyes.equals("off"); // (off: not yet)
            final boolean[] useful = new boolean[here.length], unknown = new boolean[here.length];
            for (int i = 0; i < here.length; i++) {
                useful[i] = here[i] && known[i];
                unknown[i] = here[i] && !known[i];
            }
            final String mine = list(here), theirs = list(there), both = list(known);
            if (looks && both.isEmpty()) {
                text = "Now look at the markers on your table with the headset, from close by. It hasn't seen any yet"
                    + (mine.isEmpty() ? "" : ". This tablet sees " + mine);
                forHeadset = "Look at the markers on your table, from close by";
            } else if (!both.isEmpty()) {
                if (mine.isEmpty()) {
                    text = "The headset has found " + theirs + ". Now point this tablet at the table: it needs two of them in "
                        + "its picture, or one from close by";
                } else if (list(useful).isEmpty()) {
                    text = "This tablet sees " + mine + ", and the headset has found " + theirs + ". Look at " + mine +
                           " with the headset, too, or show this tablet " + both;
                } else {
                    text = "This tablet sees " + list(useful) + ". It needs two markers in its picture, or one from close by";
                }
                forHeadset = list(unknown).isEmpty() ? "Found " + both + ". The tablet doesn't see enough of them yet"
                                                     : "Found " + both + ". Look at " + list(unknown) + " from close by, too";
            } else if (eyes.equals("asking")) {
                text = "Star Fox asks in the headset whether it may use its cameras. With them it finds the markers by itself";
            } else if (hasPlaces) {
                text = (aim.state() == Aim.State.DOES_NOT_FIT)
                           ? "The markers aren't where you've touched them. Show the five places once more, in the game's menu: "
                                 + "AR, \"Pictures from outside: set up again\""
                           : "You've shown the places. Now this tablet has to see all four markers"
                                 + (mine.isEmpty() ? "" : ". It sees " + mine) + ". Without markers: \"Set by hand\"";
            } else {
                // (only then the menu there has that button)
                text = "Star Fox can't use the headset's cameras, so show it where things are: in its menu, AR, \"Pictures "
                    + "from outside: set up\". Then touch five places with the front of the right controller, and pull the "
                    + "trigger at each: the lens of this tablet's camera, and the middle of each marker";
                forHeadset = "Without the headset's cameras: \"Pictures from outside: set up\", with the tablet and the markers";
            }
        }
        // And in the headset's menu
        final Headset to = headset;
        if (connected && (to != null) && (where != null)) {
            final boolean often = where.wantsMore();
            if ((askedOften == null) || (askedOften != often)) {
                askedOften = often;
                to.sendLook(often);
            }
            if (!forHeadset.equals(said)) {
                said = forHeadset;
                to.sendSays(forHeadset);
            }
        }
        final Feed from = feed;
        final String trouble = (placed || (from == null) || (problem != null)) ? "" : from.trouble();
        overlay.setMessage(trouble.isEmpty() || !worn ? text : text.isEmpty() ? trouble : text + ". " + trouble);
        tellNotice();
    }

    /** The Wi-Fi doesn't bring the miniature quickly enough */
    private String slow() {
        final WifiInfo wifi = wifi();
        final boolean crowded = (wifi != null) && (wifi.getFrequency() > 2000) && (wifi.getFrequency() < 3000);
        return "The Wi-Fi can't keep up: the miniature stands still for a moment" +
            (crowded ? ". This tablet uses the crowded 2.4 GHz band. If your router has a 5 GHz one, that's steadier" : "");
    }

    private WifiInfo wifi() {
        return getApplicationContext().getSystemService(WifiManager.class).getConnectionInfo();
    }

    private void tellNotice() {
        final Feed from = feed;
        final boolean show = (from != null) && from.guided && !overlay.byHand() &&
                             (!connected || (System.nanoTime() - started < 8000 * MILLISECOND));
        notice.setVisibility(show ? View.VISIBLE : View.GONE);
    }

    /** "marker 2", or "markers 1, 3 and 4" */
    private static String list(boolean[] which) {
        final List<String> all = new ArrayList<>();
        for (int i = 0; i < which.length; i++) {
            if (which[i]) {
                all.add(String.valueOf(i + 1));
            }
        }
        if (all.size() < 2) {
            return all.isEmpty() ? "" : "marker " + all.get(0);
        }
        return "markers " + String.join(", ", all.subList(0, all.size() - 1)) + " and " + all.get(all.size() - 1);
    }

    // ---- the buttons

    /** The volume keys take a photo, too, and so do small remote controls for that: they press one of these */
    @Override
    public boolean onKeyDown(int code, KeyEvent event) {
        if (!takesPhoto(code)) {
            return super.onKeyDown(code, event);
        }
        if (event.getRepeatCount() == 0) {
            shoot();
        }
        return true;
    }

    @Override
    public boolean onKeyUp(int code, KeyEvent event) {
        return takesPhoto(code) || super.onKeyUp(code, event);
    }

    private static boolean takesPhoto(int code) {
        return (code == KeyEvent.KEYCODE_VOLUME_UP) || (code == KeyEvent.KEYCODE_VOLUME_DOWN) || (code == KeyEvent.KEYCODE_CAMERA);
    }

    private void nextTimer() {
        stopTimer();
        int at = 0;
        while ((at < TIMERS.length - 1) && (TIMERS[at] != timer)) {
            at++;
        }
        timer = TIMERS[(at + 1) % TIMERS.length];
        settings.edit().putInt("timer", timer).apply();
        tellTimer();
    }

    private void tellTimer() {
        timerButton.setText((timer == 0) ? "Timer\noff" : "Timer\n" + timer + " s");
    }

    /** A photo, at once or with the timer. While that counts, it's stopped */
    private void shoot() {
        if ((painter == null) || overlay.byHand()) {
            return;
        }
        if (photoAt != 0) {
            stopTimer();
        } else if (timer == 0) {
            takePhoto(0);
        } else {
            photoAt = System.nanoTime() + timer * 1000 * MILLISECOND;
            secondsShown = 0;
            if (connected) {
                headset.sendSoon(timer * 1000); // (whoever stands in front of the camera feels it in the controllers)
            }
            count.run();
        }
    }

    private void stopTimer() {
        if (photoAt == 0) {
            return;
        }
        photoAt = 0;
        main.removeCallbacks(count);
        overlay.setCount(0);
        if (connected && (headset != null)) {
            headset.sendSoon(0);
        }
    }

    private final Runnable count = new Runnable() {
        @Override
        public void run() {
            final long left = photoAt - System.nanoTime();
            if (left <= 0) {
                photoAt = 0;
                overlay.setCount(0);
                beep(true);
                takePhoto(System.nanoTime());
                return;
            }
            final int seconds = (int) ((left + 999 * MILLISECOND) / (1000 * MILLISECOND));
            if (seconds != secondsShown) {
                secondsShown = seconds;
                overlay.setCount(seconds);
                beep(false);
            }
            main.postDelayed(this, Math.max(1, Math.min(left / MILLISECOND % 1000 + 1, 100)));
        }
    };

    /** For those in front of the camera, who don't see the screen. As loud as music would be */
    private void beep(boolean now) {
        try {
            if (tones == null) {
                tones = new ToneGenerator(AudioManager.STREAM_MUSIC, 80);
            }
            tones.startTone(now ? ToneGenerator.TONE_PROP_BEEP2 : ToneGenerator.TONE_PROP_BEEP, now ? 300 : 70);
        } catch (RuntimeException e) { // (some devices don't have it)
            Log.w(TAG, "no beep", e);
        }
    }

    /** How far a picture of this time has to be turned to the right so that what's up in the room is up in it: the screen stays
     * across when somebody holds this device upright */
    private int uprightAt(long time) {
        final Feed from = feed;
        final Motion moved = motion;
        final double[] up = ((from == null) || (from.axes == null) || (moved == null)) ? null : moved.up(time, from.axes);
        if (up == null) {
            return 0;
        }
        final double a = Math.toRadians(from.turn), x = up[0] * Math.cos(a) + up[1] * Math.sin(a),
                     y = up[1] * Math.cos(a) - up[0] * Math.sin(a);
        // (looking straight down there's nothing to go by)
        return ((Math.hypot(x, y) < 0.35) || (Math.abs(x) < 1.4 * Math.abs(y))) ? 0 : (x > 0) ? 270 : 90;
    }

    /** time: as the picture was then (0: now) */
    private void takePhoto(long time) {
        if (painter == null) {
            return;
        }
        final Context context = getApplicationContext();
        final int turn = uprightAt(time);
        painter.takePicture(true, time, picture -> new Thread(() -> {
            String text;
            try {
                final Matrix way = new Matrix();
                way.setRotate(turn);
                final Bitmap upright = (turn == 0) ? picture
                                                   : Bitmap.createBitmap(picture, 0, 0, picture.getWidth(), picture.getHeight(), way, true);
                text = "Saved in the gallery: " + Films.savePhoto(context, upright);
            } catch (IOException e) {
                Log.e(TAG, "photo", e);
                text = "The photo could not be saved";
            }
            final String says = text;
            main.post(() -> Toast.makeText(context, says, Toast.LENGTH_SHORT).show());
        }, "photo").start());
    }

    private void toggleFilm() {
        if (film != null) {
            stopFilm();
            return;
        }
        if ((painter == null) || filmStarting) {
            return;
        }
        filmStarting = true;
        final Painter from = painter;
        final boolean across = (feed.turn % 180) == 0;
        final int width = across ? feed.width : feed.height, height = across ? feed.height : feed.width;
        final int turn = uprightAt(0);
        final boolean withSound = hasSound;
        if (withSound) {
            headset.sendHear(true);
        }
        new Thread(() -> {
            Films.Film started = null;
            for (int most : new int[] { 1920, 1440, 960 }) { // (not every device records the largest)
                final double scale = Math.min(1, (double) most / Math.max(width, height));
                try {
                    started = new Films.Film(this, (int) (width * scale) & ~15, (int) (height * scale) & ~7,
                                                 turn, withSound);
                    break;
                } catch (IOException e) {
                    Log.w(TAG, "no video with " + most, e);
                }
            }
            final Films.Film ready = started;
            main.post(() -> {
                filmStarting = false;
                if (ready == null) {
                    Toast.makeText(this, "This device can't record the video", Toast.LENGTH_SHORT).show();
                } else if (painter != from) { // (the app has been left meanwhile)
                    ready.stop();
                } else {
                    film = ready;
                    filmSince = System.nanoTime();
                    painter.setFilm(film.surface, film.width, film.height);
                }
                noSound();
            });
        }, "film").start();
    }

    private void stopFilm() {
        if (film == null) {
            return;
        }
        painter.setFilm(null, 0, 0);
        final Films.Film finished = film;
        film = null;
        filmButton.setText("Video");
        final Context context = getApplicationContext();
        new Thread(() -> {
            final String text =
                finished.stop() ? "Saved in the gallery: " + finished.name : "The video was too short to be saved";
            main.post(() -> {
                Toast.makeText(context, text, Toast.LENGTH_SHORT).show();
                noSound();
            });
        }, "film").start();
    }

    /** The game needn't send its sound any more, if there's no video now */
    private void noSound() {
        if ((film == null) && !filmStarting && hasSound && (headset != null)) {
            headset.sendHear(false);
        }
    }

    private void beginByHand() {
        if ((painter == null) || overlay.byHand()) {
            return;
        }
        painter.takePicture(false, 0, picture -> main.post(() -> beginByHand(picture)));
    }

    private void beginByHand(Bitmap picture) {
        if (painter == null) {
            return;
        }
        overlay.beginByHand(picture, this::tellByHand);
        usual.setVisibility(View.GONE);
        handButtons.setVisibility(View.VISIBLE);
        tellByHand();
    }

    private void tellByHand() {
        final boolean all = overlay.points() != null;
        done.setEnabled(all);
        done.setAlpha(all ? 1 : 0.4f);
        overlay.setMessage(all ? "Correct the points if needed: put the finger on one and move it. Then \"Done\""
                               : "Tap the four points of the table that you've touched with the controller, in any order. "
                                     + "Don't move the tablet from now on");
    }

    private void endByHand(boolean use) {
        final double[][] points = overlay.points();
        overlay.endByHand();
        handButtons.setVisibility(View.GONE);
        usual.setVisibility(View.VISIBLE);
        if (use && (points != null)) {
            synchronized (aim) {
                handPoints = points;
            }
            setByHand();
        }
        tell();
    }

    private void setByHand() {
        final Feed from = feed;
        if (from == null) {
            return;
        }
        final boolean across = (from.turn % 180) == 0;
        final int width = across ? from.width : from.height, height = across ? from.height : from.width;
        synchronized (aim) {
            if ((handPoints != null) && aim.byHand(handPoints, from.focal, width, height)) {
                handCamera = camera(aim.camera(), width, height);
            }
        }
        main.post(this::tell);
    }
}
