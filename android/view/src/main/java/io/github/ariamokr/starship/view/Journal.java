package io.github.ariamokr.starship.view;

import android.content.Context;
import android.os.Process;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.text.SimpleDateFormat;
import java.util.Arrays;
import java.util.Date;
import java.util.Locale;

/**
 * Keeps what this app writes into Android's log in files of its own, because Android soon forgets it: how well it knew its
 * place, how late the miniature was, and what went wrong. No pictures. The last few starts of the app, in
 * Android/data/io.github.ariamokr.starship.view/files/logs.
 */
final class Journal {
    private static final int KEPT = 8;
    private static final long MOST = 4 << 20; // bytes in each

    private static java.lang.Process reader;

    private Journal() {
    }

    static synchronized void begin(Context context) {
        end();
        final File folder = new File(context.getExternalFilesDir(null), "logs");
        if (!folder.isDirectory() && !folder.mkdirs()) {
            return;
        }
        final File[] all = folder.listFiles((dir, name) -> name.endsWith(".log"));
        if (all != null) {
            Arrays.sort(all);
            for (int i = 0; i <= all.length - KEPT; i++) {
                all[i].delete();
            }
        }
        final File file = new File(folder, new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(new Date()) + ".log");
        try {
            // (an app only gets its own messages, those of the AR service's part in it included)
            reader = new ProcessBuilder("logcat", "-v", "time", "--pid=" + Process.myPid()).redirectErrorStream(true).start();
        } catch (IOException e) {
            Log.w("StarshipView", "no journal", e);
            return;
        }
        final InputStream from = reader.getInputStream();
        final Thread writer = new Thread(() -> {
            final byte[] some = new byte[1 << 14];
            long size = 0;
            try (FileOutputStream to = new FileOutputStream(file)) {
                for (int n; (size < MOST) && ((n = from.read(some)) > 0); size += n) {
                    to.write(some, 0, n);
                }
            } catch (IOException e) {
                // (that's how it ends)
            }
        }, "journal");
        writer.setDaemon(true);
        writer.start();
    }

    static synchronized void end() {
        if (reader != null) {
            reader.destroy();
            reader = null;
        }
    }
}
