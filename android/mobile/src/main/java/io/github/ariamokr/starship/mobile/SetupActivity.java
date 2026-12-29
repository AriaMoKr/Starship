package io.github.ariamokr.starship.mobile;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.res.AssetManager;
import android.graphics.Color;
import android.net.Uri;
import android.os.Bundle;
import android.os.Process;
import android.util.Log;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.BufferedInputStream;
import java.io.DataInputStream;
import java.io.EOFException;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.Arrays;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipException;
import java.util.zip.ZipInputStream;

// Makes the game data (sf64.o2r) out of the player's own ROM, on the device itself. This screen has a process of its own (see the
// manifest): it leaves nothing behind in the one that the game gets
public class SetupActivity extends Activity {
    private static final String TAG = "Starship";
    private static final int CHOOSE = 1;
    private static final long MOST = 128L << 20; // (the largest ROMs have 64 MB; this one has 12, or 16 when it's unpacked)
    private static final String EXPLANATION =
        "The game's levels, pictures and sounds aren't in this app. They come from your own ROM of the Nintendo 64 game: the US " +
        "version, 1.0 or 1.1 (.z64, .n64 or .v64, also in a .zip).\n\nThe app reads it once, here on your device. Nothing is sent anywhere.";

    // What is wrong with a file, in words for the player
    private static class Problem extends Exception {
        Problem(String words) {
            super(words);
        }
    }

    private TextView words;
    private TextView problem;
    private Button choose;
    private ProgressBar bar;
    private Thread reader;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        final int gap = pixels(16);
        final LinearLayout column = new LinearLayout(this);
        column.setOrientation(LinearLayout.VERTICAL);
        column.setGravity(Gravity.CENTER);
        column.setPadding(gap * 2, gap, gap * 2, gap);

        final ImageView picture = new ImageView(this);
        picture.setImageResource(R.drawable.ic_launcher);
        picture.setAdjustViewBounds(true);
        column.addView(picture, new LinearLayout.LayoutParams(pixels(96), pixels(96)));

        words = text(column, 16, Color.WHITE);
        problem = text(column, 16, 0xFFFFB74D);
        choose = new Button(this);
        choose.setText("Choose your ROM");
        choose.setAllCaps(false);
        choose.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18);
        choose.setPadding(gap * 2, gap, gap * 2, gap);
        choose.setOnClickListener(view -> choose());
        column.addView(choose, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT,
                                                             LinearLayout.LayoutParams.WRAP_CONTENT));
        bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        bar.setMax(100);
        column.addView(bar, new LinearLayout.LayoutParams(Math.min(pixels(420), getResources().getDisplayMetrics().widthPixels - gap * 6),
                                                          LinearLayout.LayoutParams.WRAP_CONTENT));

        final ScrollView all = new ScrollView(this);
        all.setFillViewport(true);
        all.addView(column, new ScrollView.LayoutParams(ScrollView.LayoutParams.MATCH_PARENT, ScrollView.LayoutParams.WRAP_CONTENT));
        setContentView(all);
        ask(null);
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        if (isFinishing()) {
            Process.killProcess(Process.myPid()); // (the ROM and all that was made of it is still in this process's memory)
        }
    }

    private int pixels(float dp) {
        return Math.round(TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, dp, getResources().getDisplayMetrics()));
    }

    private TextView text(LinearLayout column, int size, int colour) {
        final TextView view = new TextView(this);
        view.setTextSize(TypedValue.COMPLEX_UNIT_SP, size);
        view.setTextColor(colour);
        view.setGravity(Gravity.CENTER);
        view.setMaxWidth(pixels(560));
        view.setPadding(0, pixels(10), 0, pixels(10));
        column.addView(view, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT,
                                                           LinearLayout.LayoutParams.WRAP_CONTENT));
        return view;
    }

    private void ask(String whatWasWrong) {
        words.setText(EXPLANATION);
        problem.setText(whatWasWrong);
        problem.setVisibility((whatWasWrong == null) ? View.GONE : View.VISIBLE);
        choose.setText((whatWasWrong == null) ? "Choose your ROM" : "Choose another file");
        choose.setVisibility(View.VISIBLE);
        choose.requestFocus();
        bar.setVisibility(View.GONE);
        getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    }

    private void choose() {
        final Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*"); // (Android knows no type for ROMs)
        try {
            startActivityForResult(intent, CHOOSE);
        } catch (ActivityNotFoundException e) {
            ask("This device has no app to choose a file with.");
        }
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if ((request == CHOOSE) && (result == RESULT_OK) && (data != null) && (data.getData() != null) && (reader == null)) {
            words.setText("Reading your ROM. This can take a minute, but only this once.");
            problem.setVisibility(View.GONE);
            choose.setVisibility(View.GONE);
            bar.setVisibility(View.VISIBLE);
            bar.setProgress(0);
            getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            final Uri file = data.getData();
            reader = new Thread(null, () -> read(file), "RomReader", 16 << 20); // (reading a ROM goes deep)
            reader.start();
            bar.postDelayed(this::showProgress, 200);
        }
    }

    private void showProgress() {
        if (reader != null) {
            bar.setProgress(progress);
            bar.postDelayed(this::showProgress, 200);
        }
    }

    private volatile int progress;

    private void read(Uri chosen) {
        final File folder = new File(getExternalFilesDir(null), "making");
        String wrong = null;
        try {
            progress = 0;
            delete(folder);
            if (!folder.mkdirs()) {
                throw new IOException("no folder to work in");
            }
            final File file = new File(folder, "chosen");
            try (InputStream in = getContentResolver().openInputStream(chosen)) {
                if (in == null) {
                    throw new IOException("the file can't be opened");
                }
                copy(in, file);
            }
            File data = new File(folder, "sf64.o2r");
            if (!isPacked(file)) {
                make(file, folder);
            } else {
                final File rom = new File(folder, "unpacked");
                if (isGameData(file, rom)) {
                    data = file;
                } else {
                    make(rom, folder);
                }
            }
            // (only a file that's complete gets this name)
            if (!data.renameTo(StartActivity.gameData(this))) {
                throw new IOException("the game data can't be put in its place");
            }
        } catch (Problem e) {
            wrong = e.getMessage();
        } catch (IOException | RuntimeException e) { // (another app hands the file over, and may do so badly)
            Log.e(TAG, "The ROM can't be read", e);
            wrong = "That didn't work: " + e.getMessage() + ". Is there enough space on the device?";
        }
        delete(folder);
        final String problem = wrong;
        runOnUiThread(() -> {
            reader = null;
            if (isFinishing() || isDestroyed()) {
                return;
            }
            if (problem != null) {
                ask(problem);
            } else {
                startActivity(new Intent(this, MobileActivity.class));
                finish();
            }
        });
    }

    private static void copy(InputStream in, File to) throws IOException, Problem {
        long all = 0;
        try (OutputStream out = new FileOutputStream(to)) {
            final byte[] buffer = new byte[1 << 16];
            int n;
            while ((n = in.read(buffer)) > 0) {
                all += n;
                if (all > MOST) {
                    throw new Problem("This file is far too large to be the ROM.");
                }
                out.write(buffer, 0, n);
            }
        }
    }

    private static boolean isPacked(File file) throws IOException {
        try (InputStream in = new BufferedInputStream(new FileInputStream(file), 4)) {
            return (in.read() == 'P') && (in.read() == 'K');
        }
    }

    // Looks into a .zip file. The game data that the PC version makes of a ROM is one, too: then the answer is yes. (Its last file is a note
    // of the ROM's checksum. The numbers are the US versions', see src/port/Engine.h: other ones hold no levels, only voices.) Otherwise it
    // has to have a ROM in it, which is unpacked. It's read from front to back, because Android's ZipFile refuses the Windows version's game
    // data: some names are in there twice
    private static boolean isGameData(File file, File rom) throws IOException, Problem {
        int count = 0;
        byte[] version = null;
        try (ZipInputStream zip = new ZipInputStream(new BufferedInputStream(new FileInputStream(file), 1 << 16))) {
            ZipEntry entry;
            while ((entry = zip.getNextEntry()) != null) {
                count++;
                final String name = entry.getName().toLowerCase(Locale.ROOT);
                if (name.equals("version")) {
                    version = new byte[5];
                    new DataInputStream(zip).readFully(version);
                } else if (name.matches(".*\\.(z64|n64|v64|rom|bin)")) {
                    copy(zip, rom);
                    return false;
                }
            }
        } catch (ZipException | EOFException e) {
            throw new Problem("This .zip file is damaged.");
        }
        if (version == null) {
            throw new Problem("There's no ROM in this .zip file.");
        }
        if ((count < 10000) || !Arrays.equals(version, new byte[] { 1, (byte) 0x94, (byte) 0xF1, (byte) 0xD5, (byte) 0xA7 })) {
            throw new Problem("This file belongs to the game, but its levels aren't in it. Choose your ROM.");
        }
        return true;
    }

    private void make(File rom, File folder) throws IOException, Problem {
        // What it takes to read it: lists of where everything is in there
        install("recipes", folder);
        System.loadLibrary("SDL2");
        System.loadLibrary("Starship");
        final String wrong = nativeReadRom(rom.getPath(), new File(folder, "recipes").getPath(), folder.getPath());
        if (wrong == null) {
            return;
        }
        Log.e(TAG, "ROM: " + wrong);
        switch (wrong) {
            case "unknown":
                throw new Problem("The game doesn't know this file. It takes the US version of the ROM, 1.0 or 1.1, exactly as it was on " +
                                  "the cartridge: a changed or damaged copy won't do.");
            case "region":
                throw new Problem("This ROM is from another region. The game needs the US version, 1.0 or 1.1.");
            default:
                throw new IOException(wrong);
        }
    }

    // A folder of the app's own files, with everything in it
    private void install(String name, File into) throws IOException {
        final AssetManager assets = getAssets();
        final String[] inside = assets.list(name);
        final File here = new File(into, name);
        if ((inside == null) || (inside.length == 0)) {
            try (InputStream in = assets.open(name)) {
                copy(in, here);
            } catch (Problem e) {
                throw new IOException(e);
            }
            return;
        }
        if (!here.isDirectory() && !here.mkdirs()) {
            throw new IOException("no folder for " + name);
        }
        for (String each : inside) {
            install(name + "/" + each, into);
        }
    }

    private static void delete(File file) {
        final File[] inside = file.listFiles();
        if (inside != null) {
            for (File each : inside) {
                delete(each);
            }
        }
        if (file.exists() && !file.delete()) {
            Log.w(TAG, "Couldn't delete " + file);
        }
    }

    // Called by the game's code (src/port/handheld/Setup.cpp) from time to time, in percent
    @SuppressWarnings("unused")
    private void progress(int percent) {
        progress = percent;
    }

    // Writes sf64.o2r to that folder. The answer is null when it's there, "unknown" or "region" if the ROM isn't one that the game
    // can use, and otherwise what went wrong
    private native String nativeReadRom(String rom, String recipes, String folder);
}
