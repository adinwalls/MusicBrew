// MusicBrew for Android - hands a downloaded update (.apk) to Android's own installer.
// Called from Updater.cpp. Android shows its install window; the person confirms there.
// Android only installs it if it is signed with the same key as the copy already on the device.
package org.musicbrew.app;

import android.app.PendingIntent;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageInstaller;
import android.net.Uri;
import android.os.Build;
import android.provider.Settings;
import android.util.Log;

import java.io.File;
import java.io.FileInputStream;
import java.io.InputStream;
import java.io.OutputStream;

public class UpdateInstaller
{
    // 0: Android's install window is on its way. 1: MusicBrew may not install apps yet, so the setting was opened.
    // 2 and up: something went wrong (see the log).
    public static int install(Context context, String path)
    {
        try {
            if (!context.getPackageManager().canRequestPackageInstalls()) {
                Intent allow = new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, Uri.parse("package:" + context.getPackageName()));
                allow.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                context.startActivity(allow);
                return 1;
            }
            File apk = new File(path);
            PackageInstaller installer = context.getPackageManager().getPackageInstaller();
            PackageInstaller.SessionParams params = new PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL);
            params.setAppPackageName(context.getPackageName());
            params.setSize(apk.length());
            int id = installer.createSession(params);
            try (PackageInstaller.Session session = installer.openSession(id)) {
                try (InputStream in = new FileInputStream(apk); OutputStream out = session.openWrite("musicbrew.apk", 0, apk.length())) {
                    byte[] buffer = new byte[1 << 16];
                    int n;
                    while ((n = in.read(buffer)) > 0) out.write(buffer, 0, n);
                    session.fsync(out);
                }
                Intent status = new Intent(context, UpdateStatusReceiver.class);
                int flags = PendingIntent.FLAG_UPDATE_CURRENT;
                if (Build.VERSION.SDK_INT >= 31) flags |= PendingIntent.FLAG_MUTABLE;   // Android adds the result to it
                PendingIntent pending = PendingIntent.getBroadcast(context, id, status, flags);
                session.commit(pending.getIntentSender());
            }
            return 0;
        } catch (Exception e) {
            Log.e("MusicBrew", "The update could not be handed to Android's installer", e);
            return 2;
        }
    }
}
