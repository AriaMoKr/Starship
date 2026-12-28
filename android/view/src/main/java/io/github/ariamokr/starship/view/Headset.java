package io.github.ariamokr.starship.view;

import android.content.SharedPreferences;

import io.github.ariamokr.starship.markers.Algebra;
import io.github.ariamokr.starship.markers.Camera;
import io.github.ariamokr.starship.markers.Table;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.DataInputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.net.SocketTimeoutException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.LinkedBlockingDeque;

/**
 * The connection to the game on the headset (src/port/vr/LiveLink.h). It calls once a second that it's there, this tablet
 * answers, and then both send messages: four letters, a length (4 bytes, the lowest first), and that many bytes.
 */
final class Headset {
    interface Listener {
        /** The headset's own cameras have seen some of the markers, and it knows where it was then. (Not on the main
         * thread, as all of these) */
        void onSeen(Table.View view);

        /** What the game there can do (LiveLink.h): this app needs 2, and the sound for a video comes from 4 on */
        void onVersion(int version);

        /** worn: the player wears it, with the game in front of them. eyes: whether the game may use its cameras: "on", "off",
         * "asking", "denied", "none". miniature: there's one to be seen. photo: the game stands still for pictures. hidden: the
         * player has hidden the miniature from themselves. room: another number when the room's origin has moved */
        void onState(boolean worn, String eyes, boolean miniature, boolean photo, boolean hidden, int room);

        /** The player has shown five places with the controller (or not yet: null), if there's no other way */
        void onPlaces(Solver.Shown[] places, double[] front);

        void onVideoSetup(int width, int height, byte[] setup);

        /** time: of the camera's picture that this belongs to (System.nanoTime) */
        void onVideo(byte[] data, long time, boolean key);

        /** There's no miniature to be seen now */
        void onNothing();

        /** The next part of the game's sound (FilmSound), after sendHear */
        void onSound(byte[] data);

        /** Where the player's ship, the headset and both controllers are in the room (null: it doesn't know) */
        void onBody(double[] ship, double[] head, double[] left, double[] right);

        /** The player takes a picture (a click on the left stick). time: of that moment, by this tablet's clock */
        void onSnap(long time);

        void onConnected(boolean connected);
    }

    private static final int CALL_PORT = 47290, MOST = 8 << 20;

    private final Listener listener;
    private final String name;
    private final String fixedHost; // (for tests: no waiting for a call)
    private final int fixedPort;
    private final SharedPreferences settings;
    private final Thread thread;
    private volatile boolean stop;
    private volatile Socket socket;
    private volatile OutputStream out;
    // What still has to be said: a place that isn't the newest any more needn't be
    private final LinkedBlockingDeque<byte[]> outbox = new LinkedBlockingDeque<>();

    // The video since the last line in the log: pictures, their data, when the last one came, and the longest wait for one.
    // And how many have arrived in all (in the connection's thread)
    private int have, pictures;
    private long bytes, lastPicture, longestWait, since;

    // How far the headset's clock is ahead of this one, from the quickest answers of late
    private final long[] trips = new long[16], ahead = new long[16];
    private int answers;

    Headset(Listener listener, String name, String fixedHost, int fixedPort, SharedPreferences settings) {
        this.listener = listener;
        this.name = name;
        this.fixedHost = fixedHost;
        this.fixedPort = fixedPort;
        this.settings = settings;
        thread = new Thread(this::run, "headset");
        thread.start();
    }

    void stop() {
        stop = true;
        close(socket);
        thread.interrupt();
    }

    private static void close(Socket s) {
        try {
            if (s != null) {
                s.close();
            }
        } catch (IOException ignored) {
        }
    }

    private void run() {
        while (!stop) {
            try {
                final InetSocketAddress there = (fixedHost != null) ? new InetSocketAddress(fixedHost, fixedPort) : listen();
                if (there != null) {
                    talk(there);
                }
            } catch (IOException ignored) {
                // (it has gone, or isn't ready yet: listen again)
            }
            if (!stop) {
                try {
                    Thread.sleep(500);
                } catch (InterruptedException ignored) {
                }
            }
        }
    }

    /** Waits for the headset's call. After a while without one: where it was the last time. (Some routers don't pass on what
     * goes to everybody.) null: nothing */
    private InetSocketAddress listen() throws IOException {
        try (DatagramSocket ear = new DatagramSocket(null)) {
            ear.setReuseAddress(true);
            ear.bind(new InetSocketAddress(CALL_PORT));
            ear.setSoTimeout(1000);
            final DatagramPacket packet = new DatagramPacket(new byte[200], 200);
            for (int seconds = 0; !stop; seconds++) {
                final String last = settings.getString("host", null);
                if ((seconds == 4) && (last != null)) {
                    return new InetSocketAddress(last, settings.getInt("port", fixedPort));
                }
                try {
                    packet.setLength(200);
                    ear.receive(packet);
                } catch (SocketTimeoutException e) {
                    continue;
                }
                final String[] words =
                    new String(packet.getData(), 0, packet.getLength(), StandardCharsets.UTF_8).split(" ");
                if ((words.length >= 3) && words[0].equals("StarshipLive") && words[1].equals("1")) {
                    try {
                        final int port = Integer.parseInt(words[2]);
                        final InetAddress from = packet.getAddress();
                        if ((port > 0) && (port < 65536)) {
                            return new InetSocketAddress(from, port);
                        }
                    } catch (NumberFormatException ignored) {
                    }
                }
            }
        }
        return null;
    }

    private void talk(InetSocketAddress there) throws IOException {
        final Socket s = new Socket();
        socket = s;
        Thread clock = null, speaker = null;
        boolean connected = false;
        try {
            s.setTcpNoDelay(true);
            try {
                s.setTrafficClass(0x88); // (as the headset does, LiveLink.cpp: in the Wi-Fi it goes first)
            } catch (IOException ignored) { // (it's only a wish)
            }
            s.connect(there, 3000);
            s.setSoTimeout(5000); // (the clocks' messages come once a second)
            out = s.getOutputStream();
            answers = 0;
            have = pictures = 0;
            bytes = lastPicture = longestWait = since = 0;
            outbox.clear();
            send("HELO", new JSONObject().put("version", 4).put("name", name).toString());
            connected = true;
            settings.edit().putString("host", there.getAddress().getHostAddress()).putInt("port", there.getPort()).apply();
            listener.onConnected(true);
            clock = new Thread(() -> askForTime(s), "clock");
            clock.start();
            speaker = new Thread(() -> speak(s), "speaker");
            speaker.start();
            final DataInputStream in = new DataInputStream(new java.io.BufferedInputStream(s.getInputStream(), 1 << 16));
            final byte[] head = new byte[8];
            while (!stop) {
                in.readFully(head);
                final int size = ByteBuffer.wrap(head, 4, 4).order(ByteOrder.LITTLE_ENDIAN).getInt();
                if ((size < 0) || (size > MOST)) {
                    throw new IOException("that isn't the game");
                }
                final byte[] data = new byte[size];
                in.readFully(data);
                try {
                    take(new String(head, 0, 4, StandardCharsets.US_ASCII), data);
                } catch (IndexOutOfBoundsException | IllegalArgumentException e) { // (cut off, or something else entirely)
                    throw new IOException("that isn't the game", e);
                }
            }
        } catch (JSONException e) {
            throw new IOException(e);
        } finally {
            out = null;
            close(s);
            socket = null;
            if (clock != null) {
                clock.interrupt();
            }
            if (speaker != null) {
                speaker.interrupt();
            }
            if (connected && !stop) { // (whoever stops it knows, and may have another one already)
                listener.onConnected(false);
            }
        }
    }

    private void take(String type, byte[] data) throws JSONException {
        final ByteBuffer bytes = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
        switch (type) {
            case "HELO":
                listener.onVersion(new JSONObject(new String(data, StandardCharsets.UTF_8)).optInt("version", 1));
                break;
            case "SEEN":
                listener.onSeen(view(new JSONObject(new String(data, StandardCharsets.UTF_8))));
                break;
            case "STAT": {
                final JSONObject state = new JSONObject(new String(data, StandardCharsets.UTF_8));
                listener.onState(state.optBoolean("worn", true), state.optString("eyes", "none"),
                                 state.optBoolean("miniature", false), state.optBoolean("photo", false),
                                 state.optBoolean("hidden", false), state.optInt("room", 0));
                break;
            }
            case "ROOM": {
                final JSONObject room = new JSONObject(new String(data, StandardCharsets.UTF_8));
                final JSONArray shown = room.getJSONArray("shown");
                if (shown.length() != 5) {
                    listener.onPlaces(null, null);
                    break;
                }
                final Solver.Shown[] places = new Solver.Shown[5];
                for (int i = 0; i < 5; i++) {
                    places[i] = new Solver.Shown(numbers(shown.getJSONObject(i).getJSONArray("place"), 3),
                                                 numbers(shown.getJSONObject(i).getJSONArray("turn"), 4));
                }
                listener.onPlaces(places, numbers(room.getJSONArray("front"), 3));
                break;
            }
            case "VCFG":
                if (data.length > 4) {
                    listener.onVideoSetup(bytes.getShort(0) & 0xFFFF, bytes.getShort(2) & 0xFFFF,
                                          java.util.Arrays.copyOfRange(data, 4, data.length));
                }
                break;
            case "VIDE":
                // (the headset wants to know at once: by that it finds out how much the network takes)
                outbox.offer(message("HAVE", ByteBuffer.allocate(4).order(ByteOrder.LITTLE_ENDIAN).putInt(++have).array()));
                count(data.length);
                if (data.length > 9) {
                    // (the number says for which picture's place it was drawn)
                    listener.onVideo(java.util.Arrays.copyOfRange(data, 9, data.length), bytes.getLong(0), data[8] != 0);
                }
                break;
            case "NONE":
                lastPicture = 0;
                listener.onNothing();
                break;
            case "SOUN":
                listener.onSound(data);
                break;
            case "BODY": {
                final JSONObject body = new JSONObject(new String(data, StandardCharsets.UTF_8));
                listener.onBody(place(body, "ship"), place(body, "head"), place(body, "left"), place(body, "right"));
                break;
            }
            case "SNAP":
                if (data.length >= 8) {
                    listener.onSnap(here(bytes.getLong(0)));
                }
                break;
            case "TIME":
                if (data.length == 16) {
                    final long now = System.nanoTime(), asked = bytes.getLong(0);
                    synchronized (trips) {
                        trips[answers % trips.length] = now - asked;
                        ahead[answers % trips.length] = bytes.getLong(8) - (asked + now) / 2;
                        answers++;
                    }
                }
                break;
            default: // (a newer game may say more)
                break;
        }
    }

    private static double[] place(JSONObject body, String of) throws JSONException {
        return body.isNull(of) ? null : numbers(body.getJSONArray(of), 3);
    }

    /** How the video comes, for the log */
    private void count(int size) {
        final long now = System.nanoTime();
        longestWait = (lastPicture == 0) ? longestWait : Math.max(longestWait, now - lastPicture);
        lastPicture = now;
        pictures++;
        bytes += size;
        if ((since == 0) || (now - since > 10000000000L)) {
            if ((since != 0) && (now - since < 20000000000L)) {
                android.util.Log.i("StarshipView", String.format(java.util.Locale.US, "video: %.1f pictures a second, %.1f Mbit/s, "
                                                                                           + "at most %.0f ms from one to the next",
                                                                 pictures * 1e9 / (now - since), bytes * 8e3 / (now - since),
                                                                 longestWait * 1e-6));
            }
            since = now;
            pictures = 0;
            bytes = longestWait = 0;
        }
    }

    private static double[] numbers(JSONArray array, int count) throws JSONException {
        final double[] result = new double[count];
        for (int i = 0; i < count; i++) {
            result[i] = array.getDouble(i);
            if (!Double.isFinite(result[i])) {
                throw new JSONException("not a number");
            }
        }
        return result;
    }

    /** A time of the headset's by this tablet's clock */
    private long here(long there) {
        synchronized (trips) {
            final int count = Math.min(answers, trips.length);
            if (count == 0) {
                return System.nanoTime();
            }
            int best = 0;
            for (int i = 1; i < count; i++) {
                best = (trips[i] < trips[best]) ? i : best;
            }
            return there - ahead[best];
        }
    }

    private void askForTime(Socket s) {
        try {
            for (int i = 0; !stop && !s.isClosed(); i++) {
                final byte[] now = ByteBuffer.allocate(8).order(ByteOrder.LITTLE_ENDIAN).putLong(System.nanoTime()).array();
                send("PING", now);
                Thread.sleep((i < 8) ? 100 : 1000);
            }
        } catch (IOException | InterruptedException ignored) {
        }
    }

    private static Table.View view(JSONObject json) throws JSONException {
        final Table.View view = new Table.View();
        final double[] middle = numbers(json.getJSONArray("middle"), 2);
        view.camera = new Camera(json.getDouble("focal"), middle[0], middle[1]);
        view.camera.place = numbers(json.getJSONArray("place"), 3);
        view.camera.turn = Algebra.matrix(numbers(json.getJSONArray("turn"), 4));
        view.speed = json.optDouble("speed", 0);
        final JSONArray markers = json.getJSONArray("markers");
        for (int i = 0; i < markers.length(); i++) {
            final JSONObject one = markers.getJSONObject(i);
            final int number = one.getInt("number");
            final double[] corners = numbers(one.getJSONArray("corners"), 8);
            if ((number >= 0) && (number < view.corners.length)) {
                view.corners[number] = corners;
                view.sizes[number] = one.optDouble("size", 30);
            }
        }
        return view;
    }

    /** Tells the headset where this camera was at the picture of this time, and how it sees. w, h: the size that the
     * miniature's pictures should have. They show a bit more than the camera's, on each side (Shift) */
    void sendView(Camera camera, double width, double height, int w, int h, long time) {
        try {
            final JSONObject view = new JSONObject();
            view.put("id", time);
            view.put("place", array(camera.place));
            view.put("turn", array(Algebra.quaternion(camera.turn)));
            final double more = Shift.MARGIN * width, higher = Shift.MARGIN * height;
            view.put("tangents", array((-camera.middleX - more) / camera.focal, (width - camera.middleX + more) / camera.focal,
                                       (camera.middleY + higher) / camera.focal,
                                       (camera.middleY - height - higher) / camera.focal));
            view.put("size", array(w, h));
            say("VIEW", view.toString(), true);
        } catch (JSONException e) {
            throw new IllegalStateException(e); // (only for numbers that aren't any)
        }
    }

    /** How often the headset's cameras should look for the markers */
    void sendLook(boolean often) {
        say("LOOK", "{\"often\": " + often + "}", false);
    }

    /** The video's decoder needs a picture that's complete in itself */
    void sendLost() {
        say("LOST", "{}", false);
    }

    /** Whether the game's sound is needed */
    void sendHear(boolean on) {
        say("HEAR", "{\"on\": " + on + "}", false);
    }

    /** This device takes a photo in so many milliseconds (0: it doesn't any more) */
    void sendSoon(int milliseconds) {
        say("SOON", "{\"ms\": " + milliseconds + "}", false);
    }

    /** A line for the headset's menu */
    void sendSays(String text) {
        try {
            say("SAYS", new JSONObject().put("text", text).toString(), false);
        } catch (JSONException e) {
            throw new IllegalStateException(e);
        }
    }

    /** It's sent in a thread of its own. newest: it isn't needed any more when there's another one of its kind */
    private void say(String type, String text, boolean newest) {
        if (newest && (outbox.size() > 2)) {
            return;
        }
        outbox.offer(message(type, text.getBytes(StandardCharsets.UTF_8)));
    }

    private void speak(Socket s) {
        try {
            while (!stop && !s.isClosed()) {
                write(outbox.take());
            }
        } catch (IOException | InterruptedException ignored) {
        }
    }

    private static JSONArray array(double... values) throws JSONException {
        final JSONArray result = new JSONArray();
        for (double value : values) {
            result.put(value);
        }
        return result;
    }

    private void send(String type, String text) throws IOException {
        send(type, text.getBytes(StandardCharsets.UTF_8));
    }

    private void send(String type, byte[] data) throws IOException {
        write(message(type, data));
    }

    private static byte[] message(String type, byte[] data) {
        return ByteBuffer.allocate(8 + data.length)
            .order(ByteOrder.LITTLE_ENDIAN)
            .put(type.getBytes(StandardCharsets.US_ASCII))
            .putInt(data.length)
            .put(data)
            .array();
    }

    private void write(byte[] all) throws IOException {
        final OutputStream to = out;
        if (to == null) {
            throw new IOException("not connected");
        }
        synchronized (this) {
            to.write(all);
            to.flush();
        }
    }
}
