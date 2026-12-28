package io.github.ariamokr.starship;

import android.content.pm.PackageManager;
import android.net.wifi.WifiManager;
import android.os.Bundle;
import android.os.Process;
import android.os.SystemClock;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.Map;

// The app's start and end. The game itself is the native library "Starship" (src/), which SDL runs. After RionRage's
// Starship-VR.
public class StarshipActivity extends SDLActivity {
    private static final String TAG = "Starship";
    // The port's own files. The game reads them, like its other files, from getExternalFilesDir(null), so the app puts
    // them there. (The player copies the game data, sf64.o2r, to the same folder; if it's missing the game says so)
    private static final String PORT_FILES = "starship.o2r";

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL2", "Starship" };
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        installPortFiles();
        final Map<String, String> test = prepareTestFlight();
        super.onCreate(savedInstanceState);
        // (Android's emulator translates the game for its own processor. Then the game only sees what is set from within)
        for (Map.Entry<String, String> each : test.entrySet()) {
            nativeSetenv(each.getKey(), each.getValue());
        }
    }

    // The headset's cameras, for the live view on a tablet. The game's thread tells what it wants of them (VREyes.h)
    private Eyes eyes;

    public void eyes(int wish) {
        runOnUiThread(() -> {
            eyes = (eyes == null) ? new Eyes(this) : eyes;
            eyes.want(wish);
        });
    }

    // While the game waits for friends and plays with them (NetSocket.cpp tells). Friends who look for a game call to everybody
    // in the network, and a device's Wi-Fi may not pass on such calls unless an app asks for them. And it naps whenever
    // there's nothing to do, which can hold up the next message for a tenth of a second
    private WifiManager.MulticastLock hears;
    private WifiManager.WifiLock quick;

    public void keepWiFiAwake(boolean on) {
        runOnUiThread(() -> {
            if (hears == null) {
                final WifiManager wifi = getApplicationContext().getSystemService(WifiManager.class);
                if (wifi == null) {
                    return;
                }
                hears = wifi.createMulticastLock(TAG);
                hears.setReferenceCounted(false);
                quick = wifi.createWifiLock(WifiManager.WIFI_MODE_FULL_LOW_LATENCY, TAG);
                quick.setReferenceCounted(false);
            }
            if (on) {
                hears.acquire();
                quick.acquire();
            } else {
                hears.release();
                quick.release();
            }
            Log.i(TAG, "Wi-Fi: " + (on ? "kept awake" : "as usual"));
        });
    }

    @Override
    protected void onPause() {
        super.onPause();
        if (eyes != null) {
            eyes.paused(true);
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (eyes != null) {
            eyes.paused(false);
        }
    }

    @Override
    public void onRequestPermissionsResult(int request, String[] permissions, int[] results) {
        if (request != Eyes.REQUEST) {
            super.onRequestPermissionsResult(request, permissions, results);
        } else if (eyes != null) {
            eyes.answered();
        }
    }

    // Every start of the game gets a new process. Android would keep the old one and start the game a second time in
    // it, with the variables of the first run still set: it crashes then. So the process ends with the game, in both
    // ways that the game can end:

    // 1. By itself (Quit in its menu or in the headset's). Everything is saved, and SDL now closes the app. Android
    // calls onDestroy some time later: too late if the player has already started the game again
    @Override
    public void finish() {
        super.finish();
        if (mSDLThread == null) {
            Process.killProcess(Process.myPid());
        }
    }

    // 2. Android closes the app. SDL tells the game to quit and waits for it, for five seconds at most
    @Override
    protected void onDestroy() {
        new Thread(() -> {
            SystemClock.sleep(5000);
            Process.killProcess(Process.myPid());
        }, "StarshipEnd").start();
        super.onDestroy();
        Process.killProcess(Process.myPid());
    }

    // A test that a PC has asked for (see TestFlight). It has a folder of its own for the save, the settings and the
    // log, so the player's stay as they are
    private Map<String, String> prepareTestFlight() {
        File dir = getExternalFilesDir(null);
        Map<String, String> switches = TestFlight.take(dir);
        if (switches.isEmpty()) {
            return switches;
        }
        File home = new File(dir, "test");
        if (!home.isDirectory() && !home.mkdirs()) {
            Log.e(TAG, "No test flight: couldn't make " + home);
            return Map.of();
        }
        switches.put("SHIP_HOME", home.getPath());
        try {
            for (Map.Entry<String, String> each : switches.entrySet()) {
                Os.setenv(each.getKey(), each.getValue(), true);
            }
            Log.i(TAG, "Test flight " + switches);
        } catch (ErrnoException e) {
            Log.e(TAG, "No test flight", e);
        }
        return switches;
    }

    // Copies the port's files out of the app, once after each installation or update
    private void installPortFiles() {
        File dir = getExternalFilesDir(null);
        if (dir == null) {
            Log.e(TAG, "The app's folder isn't available");
            return;
        }
        File installed = new File(dir, PORT_FILES);
        File copy = new File(dir, PORT_FILES + ".new");
        try {
            long size = getAssets().openFd(PORT_FILES).getLength();
            long updated = getPackageManager().getPackageInfo(getPackageName(), 0).lastUpdateTime;
            if (installed.length() == size && installed.lastModified() >= updated) {
                return;
            }
            try (InputStream in = getAssets().open(PORT_FILES); OutputStream out = new FileOutputStream(copy)) {
                byte[] buffer = new byte[1 << 16];
                int n;
                while ((n = in.read(buffer)) > 0) {
                    out.write(buffer, 0, n);
                }
            }
            if (!copy.renameTo(installed)) {
                throw new IOException("couldn't put it in place");
            }
            Log.i(TAG, "Installed " + installed);
        } catch (IOException | PackageManager.NameNotFoundException e) {
            Log.e(TAG, "Couldn't install " + PORT_FILES, e);
        }
    }
}
