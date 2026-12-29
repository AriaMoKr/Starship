package io.github.ariamokr.starship;

// The game on the headset itself. What it shares with the app for phones and tablets is in GameActivity (../game)
public class StarshipActivity extends GameActivity {
    // The headset's cameras, for the live view on a tablet. The game's thread tells what it wants of them (VREyes.h)
    private Eyes eyes;

    public void eyes(int wish) {
        runOnUiThread(() -> {
            eyes = (eyes == null) ? new Eyes(this) : eyes;
            eyes.want(wish);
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
}
