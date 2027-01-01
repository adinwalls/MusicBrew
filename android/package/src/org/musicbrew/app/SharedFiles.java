// MusicBrew for Android - hands exports to other apps. Android wants a link rather than a path, and somebody to answer it:
// this does, only for files in Music/MusicBrew/Exports, only to read, and only for the app the person picked.
package org.musicbrew.app;

import android.content.ClipData;
import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.Environment;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import android.util.Log;

import java.io.File;
import java.io.FileNotFoundException;
import java.io.IOException;
import java.util.ArrayList;

public class SharedFiles extends ContentProvider
{
    private static final String NAME = "org.musicbrew.app.share";

    private static File root() throws IOException
    {
        return new File(Environment.getExternalStorageDirectory(), "Music/MusicBrew/Exports").getCanonicalFile();
    }

    private static Uri uriOf(File file) throws IOException
    {
        String base = root().getPath() + File.separator, path = file.getCanonicalPath();
        if (!path.startsWith(base)) throw new IOException("Not an export: " + path);
        Uri.Builder link = new Uri.Builder().scheme("content").authority(NAME);
        for (String part : path.substring(base.length()).split("/")) link.appendPath(part);
        return link.build();
    }

    private static File fileOf(Uri link) throws FileNotFoundException
    {
        try {
            File file = new File(root(), String.valueOf(link.getPath())).getCanonicalFile();
            if (file.getPath().startsWith(root().getPath() + File.separator) && file.isFile()) return file;
        } catch (IOException e) { Log.w("MusicBrew", "A shared file could not be found", e); }
        throw new FileNotFoundException("No such export");
    }

    public static String linkTo(String path)
    {
        try { return uriOf(new File(path)).toString(); } catch (IOException e) { Log.e("MusicBrew", "No link for it", e); return ""; }
    }

    // paths: one on each line.
    public static boolean share(Context context, String paths, String title)
    {
        try {
            ArrayList<Uri> links = new ArrayList<>();
            for (String path : paths.split("\n")) if (!path.isEmpty()) links.add(uriOf(new File(path)));
            if (links.isEmpty()) return false;
            Intent send = new Intent(links.size() == 1 ? Intent.ACTION_SEND : Intent.ACTION_SEND_MULTIPLE);
            send.setType(links.size() == 1 ? typeOf(links.get(0)) : "audio/*");
            if (links.size() == 1) send.putExtra(Intent.EXTRA_STREAM, links.get(0));
            else send.putParcelableArrayListExtra(Intent.EXTRA_STREAM, links);
            send.putExtra(Intent.EXTRA_SUBJECT, title);
            ClipData clip = ClipData.newRawUri(title, links.get(0));       // the leave to read goes with these
            for (int i = 1; i < links.size(); ++i) clip.addItem(new ClipData.Item(links.get(i)));
            send.setClipData(clip);
            send.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            Intent list = Intent.createChooser(send, title);
            list.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_GRANT_READ_URI_PERMISSION);
            context.startActivity(list);
            return true;
        } catch (Exception e) {
            Log.e("MusicBrew", "The export could not be shared", e);
            return false;
        }
    }

    private static String typeOf(Uri link)
    {
        String path = String.valueOf(link.getPath()).toLowerCase();
        return path.endsWith(".m4a") ? "audio/mp4" : path.endsWith(".wav") ? "audio/x-wav" : "application/octet-stream";
    }

    @Override public boolean onCreate() { return true; }
    @Override public String getType(Uri link) { return typeOf(link); }

    @Override public ParcelFileDescriptor openFile(Uri link, String mode) throws FileNotFoundException
    {
        if (!"r".equals(mode)) throw new FileNotFoundException("Exports can only be read");
        return ParcelFileDescriptor.open(fileOf(link), ParcelFileDescriptor.MODE_READ_ONLY);
    }

    @Override public Cursor query(Uri link, String[] wanted, String where, String[] args, String order)
    {
        File file;
        try { file = fileOf(link); } catch (FileNotFoundException e) { return null; }
        if (wanted == null) wanted = new String[] { OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE };
        MatrixCursor told = new MatrixCursor(wanted, 1);
        Object[] row = new Object[wanted.length];
        for (int i = 0; i < wanted.length; ++i)
            row[i] = OpenableColumns.DISPLAY_NAME.equals(wanted[i]) ? file.getName() : OpenableColumns.SIZE.equals(wanted[i]) ? (Object) file.length() : null;
        told.addRow(row);
        return told;
    }

    @Override public Uri insert(Uri link, ContentValues values) { throw new UnsupportedOperationException(); }
    @Override public int delete(Uri link, String where, String[] args) { throw new UnsupportedOperationException(); }
    @Override public int update(Uri link, ContentValues values, String where, String[] args) { throw new UnsupportedOperationException(); }
}
