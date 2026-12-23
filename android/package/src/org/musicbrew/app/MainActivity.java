// MusicBrew for Android - the app's window. Android may take a window away and make it anew at any moment (another font
// size, another navigation bar). Qt copes with that once it is running, but froze for good when it came while it was still
// starting. Then the only safe thing is to begin again, in a fresh process.
package org.musicbrew.app;

import android.content.Intent;
import android.os.Bundle;
import android.util.Log;

import org.qtproject.qt.android.bindings.QtActivity;

public class MainActivity extends QtActivity
{
    private static boolean begun = false;
    private static volatile boolean running = false;

    // main.cpp calls this once MusicBrew is up.
    public static void nowRunning() { running = true; }

    @Override
    public void onCreate(Bundle saved)
    {
        if (begun && !running) {
            Log.i("MusicBrew", "MusicBrew: beginning again: Android remade the window during the start");
            Intent again = Intent.makeRestartActivityTask(getComponentName());
            if (getIntent() != null && getIntent().getExtras() != null) again.putExtras(getIntent().getExtras());
            startActivity(again);
            Runtime.getRuntime().exit(0);
        }
        begun = true;
        super.onCreate(saved);
    }
}
