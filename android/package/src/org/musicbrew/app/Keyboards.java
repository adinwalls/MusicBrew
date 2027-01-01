// MusicBrew for Android - finds MIDI keyboards (USB, or Bluetooth ones already joined in Android's settings), opens every one,
// also those plugged in later, and passes on what they send. Keyboards.cpp has the other half.
package org.musicbrew.app;

import android.content.Context;
import android.content.pm.PackageManager;
import android.media.midi.MidiDevice;
import android.media.midi.MidiDeviceInfo;
import android.media.midi.MidiManager;
import android.media.midi.MidiOutputPort;
import android.media.midi.MidiReceiver;
import android.os.Bundle;
import android.os.Handler;
import android.os.HandlerThread;
import android.util.Log;

import java.io.IOException;
import java.util.LinkedHashMap;
import java.util.Map;

public class Keyboards
{
    private static native void played(int keyboard, byte[] data, int offset, int count);
    private static native void listening(String names);

    private static MidiManager manager;
    private static MidiManager.DeviceCallback watcher;
    private static HandlerThread thread;
    private static final Map<Integer, MidiDevice> open = new LinkedHashMap<>();      // only touched on `thread`
    private static final Map<Integer, String> names = new LinkedHashMap<>();

    public static boolean start(Context context)
    {
        if (!context.getPackageManager().hasSystemFeature(PackageManager.FEATURE_MIDI)) return false;
        manager = (MidiManager) context.getSystemService(Context.MIDI_SERVICE);
        if (manager == null) return false;
        if (thread != null) return true;
        thread = new HandlerThread("MusicBrew keyboards", android.os.Process.THREAD_PRIORITY_URGENT_AUDIO);
        thread.start();
        final Handler on = new Handler(thread.getLooper());
        watcher = new MidiManager.DeviceCallback() {
            @Override public void onDeviceAdded(MidiDeviceInfo info) { listenTo(info, on); }
            @Override public void onDeviceRemoved(MidiDeviceInfo info) { forget(info.getId()); }
        };
        on.post(() -> {
            try {
                manager.registerDeviceCallback(watcher, on);
                for (MidiDeviceInfo info : manager.getDevices()) listenTo(info, on);
            } catch (RuntimeException e) { Log.w("MusicBrew", "Android would not say which keyboards there are", e); }
        });
        return true;
    }

    public static void stop()
    {
        if (thread == null) return;
        manager.unregisterDeviceCallback(watcher);
        final HandlerThread old = thread;
        new Handler(old.getLooper()).post(() -> { for (Integer id : open.keySet().toArray(new Integer[0])) forget(id); old.quitSafely(); });
        thread = null;
    }

    private static void listenTo(MidiDeviceInfo info, Handler on)
    {
        final int id = info.getId();
        // A keyboard has a port that gives notes. Ports of other apps are left alone: some only repeat what they are sent.
        if (info.getOutputPortCount() == 0 || info.getType() == MidiDeviceInfo.TYPE_VIRTUAL || names.containsKey(id)) return;
        names.put(id, nameOf(info));
        try {
            manager.openDevice(info, device -> {
                if (device == null || !names.containsKey(id)) { names.remove(id); closeIt(device); return; }
                open.put(id, device);
                for (int p = 0; p < device.getInfo().getOutputPortCount(); ++p) {
                    MidiOutputPort port = device.openOutputPort(p);
                    final int who = id * 64 + p;
                    if (port != null) port.connect(new MidiReceiver() {
                        @Override public void onSend(byte[] data, int offset, int count, long when) { played(who, data, offset, count); }
                    });
                }
                tell();
            }, on);
        } catch (RuntimeException e) { names.remove(id); Log.w("MusicBrew", "A keyboard could not be opened", e); }
    }

    private static void forget(int id)
    {
        names.remove(id);
        closeIt(open.remove(id));
        tell();
    }

    private static void closeIt(MidiDevice device)
    {
        if (device != null) try { device.close(); } catch (IOException e) { Log.w("MusicBrew", "A keyboard would not close", e); }
    }

    private static void tell()
    {
        StringBuilder all = new StringBuilder();
        for (Integer id : open.keySet()) all.append(names.get(id)).append('\n');
        listening(all.toString());
    }

    private static String nameOf(MidiDeviceInfo info)
    {
        Bundle b = info.getProperties();
        for (String key : new String[] { MidiDeviceInfo.PROPERTY_PRODUCT, MidiDeviceInfo.PROPERTY_NAME, MidiDeviceInfo.PROPERTY_MANUFACTURER }) {
            String s = b.getString(key);
            if (s != null && !s.trim().isEmpty()) return s.trim().replace('\n', ' ');
        }
        return "MIDI keyboard";
    }
}
