// MusicBrew for Android - the process the app's window lives in. Android may take a window away and make it anew at any
// moment (another navigation bar, for one). Once Qt is running it restarts the app itself when that happens, but when it
// came while Qt was still starting the app froze for good. Then this begins again, in a fresh process.
package org.musicbrew.app;

import android.app.Activity;
import android.app.Application;
import android.content.Intent;
import android.os.Bundle;
import android.util.Log;

import org.qtproject.qt.android.bindings.QtActivity;
import org.qtproject.qt.android.bindings.QtApplication;

public class MusicBrewApplication extends QtApplication implements Application.ActivityLifecycleCallbacks
{
    private static boolean begun = false;
    private static volatile boolean running = false;

    // main.cpp calls this once MusicBrew is up.
    public static void nowRunning() { running = true; }

    @Override public void onCreate() { super.onCreate(); registerActivityLifecycleCallbacks(this); }

    // Comes from inside the window's own onCreate, before Qt has done anything with the new window.
    @Override public void onActivityCreated(Activity window, Bundle saved)
    {
        if (!(window instanceof QtActivity)) return;
        if (begun && !running) {
            Log.i("MusicBrew", "MusicBrew: beginning again: Android remade the window during the start");
            Intent again = Intent.makeRestartActivityTask(window.getComponentName());
            if (window.getIntent() != null && window.getIntent().getExtras() != null) again.putExtras(window.getIntent().getExtras());
            startActivity(again);
            Runtime.getRuntime().exit(0);
        }
        begun = true;
    }
    @Override public void onActivityStarted(Activity a) {}
    @Override public void onActivityResumed(Activity a) {}
    @Override public void onActivityPaused(Activity a) {}
    @Override public void onActivityStopped(Activity a) {}
    @Override public void onActivitySaveInstanceState(Activity a, Bundle b) {}
    @Override public void onActivityDestroyed(Activity a) {}
}
