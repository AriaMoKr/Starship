package io.github.ariamokr.starship.mobile;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.os.Bundle;

import java.io.File;

// The app's front door: straight on to the game if its data is there, and to the question for the ROM if not
public class StartActivity extends Activity {
    // The game reads its files from the same folder (src/port/Engine.cpp)
    static File gameData(Context context) {
        return new File(context.getExternalFilesDir(null), "sf64.o2r");
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        if (isTaskRoot()) { // (if not, the game is running, and comes to the front when this is gone)
            final boolean ready = gameData(this).length() > 0;
            startActivity(new Intent(this, ready ? MobileActivity.class : SetupActivity.class));
        }
        finish();
        overridePendingTransition(0, 0);
    }
}
