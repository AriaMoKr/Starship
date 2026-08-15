package com.rayrod.starship;

import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.Settings;

import org.libsdl.app.SDLActivity;

/**
 * The game activity. All VR work happens in native code (OpenXR); this class only guards the
 * one Android prerequisite the game cannot recover from mid-boot: all-files access, which the
 * ROM scan and the asset directory both need. Ask, then STOP - booting the engine without it
 * would fail on its data files before the player ever saw the permission toggle.
 */
public class StarshipActivity extends SDLActivity {

    private boolean hasAllFilesAccess() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) {
            return true;
        }
        return Environment.isExternalStorageManager();
    }

    private void requestAllFilesAccess() {
        try {
            Intent intent = new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                    Uri.parse("package:" + getPackageName()));
            startActivity(intent);
        } catch (Exception e) {
            // Some builds lack the per-app screen - fall back to the full list.
            Intent intent = new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION);
            startActivity(intent);
        }
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        if (!hasAllFilesAccess()) {
            requestAllFilesAccess();
            super.onCreate(savedInstanceState);
            finish(); // ask, then stop - relaunch boots the game with access in hand
            return;
        }
        super.onCreate(savedInstanceState);
    }

    // onResume deliberately does NOT re-ask: doing so opened the settings screen twice in a row
    // on the SM64 build. One ask per launch.

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL2", "main" };
    }
}
