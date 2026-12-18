package io.github.mamesj.pokemonds;

import android.content.Context;
import android.content.Intent;
import android.os.Bundle;
import android.os.Process;
import android.system.Os;
import android.util.Log;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.Enumeration;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;
import org.libsdl.app.SDLActivity;

// Native Pokemon Emerald (widescreen and 3D) on Android: the game code FullDex's Put On My Phone made on
// a PC from the player's own ROM (BPEE.so, which the player copies into a ROM folder), run in a process of
// its own (":emerald") so the launcher's game code and SDL stay as they are behind it.
// BPEE.so is the game's library with a zip of its 3D world (voxel/...) appended: prepare() copies it into
// the app (a ROM folder is no place to load code from) and unpacks the zip beside it, once per new file.
public class EmeraldActivity extends SDLActivity {
    private static final String TAG = "FullDexEmerald";
    static final String EXTRA_SAVE = "save", EXTRA_ROM = "rom", EXTRA_LANG = "lang", EXTRA_TITLE = "title";

    static File home(Context c) { return new File(c.getFilesDir(), "emerald"); }
    static File library(Context c) { return new File(home(c), "libemerald.so"); }

    // Copies and unpacks the code when it is new or changed. null when ready, else what went wrong (for the log).
    static String prepare(Context c, String code) {
        File src = new File(code), dir = home(c), lib = library(c), stamp = new File(dir, "source.txt");
        String want = src.getAbsolutePath() + "\n" + src.length() + "\n" + src.lastModified() + "\n";
        try {
            if (!src.isFile()) return "no " + code;
            if (lib.isFile() && stamp.isFile() && want.equals(read(stamp))) return null;
            if (!dir.isDirectory() && !dir.mkdirs()) return "cannot make " + dir;
            stamp.delete();
            File part = new File(dir, "libemerald.so.part");
            try (InputStream in = new FileInputStream(src); OutputStream out = new FileOutputStream(part)) {
                byte[] buf = new byte[1 << 16];
                for (int n; (n = in.read(buf)) > 0; ) out.write(buf, 0, n);
            }
            if (!part.renameTo(lib)) return "cannot replace " + lib;
            try (ZipFile zip = new ZipFile(lib)) {
                for (Enumeration<? extends ZipEntry> e = zip.entries(); e.hasMoreElements(); ) {
                    ZipEntry z = e.nextElement();
                    String name = z.getName();
                    if (z.isDirectory() || !name.startsWith("voxel/") || name.contains("..")) continue;
                    File to = new File(dir, name);
                    to.getParentFile().mkdirs();
                    try (InputStream in = zip.getInputStream(z); OutputStream out = new FileOutputStream(to)) {
                        byte[] buf = new byte[1 << 16];
                        for (int n; (n = in.read(buf)) > 0; ) out.write(buf, 0, n);
                    }
                }
            }
            try (OutputStream out = new FileOutputStream(stamp)) { out.write(want.getBytes(StandardCharsets.UTF_8)); }
            return null;
        } catch (Exception error) {
            return error.toString();
        }
    }

    private static String read(File f) throws java.io.IOException {
        try (InputStream in = new FileInputStream(f)) {
            byte[] b = new byte[(int) Math.min(f.length(), 4096)];
            int n = in.read(b);
            return n <= 0 ? "" : new String(b, 0, n, StandardCharsets.UTF_8);
        }
    }

    private static void env(String name, String value) {
        try { if (value != null && !value.isEmpty()) Os.setenv(name, value, true); } catch (Exception ignored) { }
    }

    @Override protected void onCreate(Bundle state) {
        Intent i = getIntent();
        env("FULLDEX_HOME", home(this).getAbsolutePath());
        env("FULLDEX_SAVE", i.getStringExtra(EXTRA_SAVE));
        env("FULLDEX_ROM", i.getStringExtra(EXTRA_ROM));
        env("FULLDEX_LANG", i.getStringExtra(EXTRA_LANG));
        env("FULLDEX_TITLE", i.getStringExtra(EXTRA_TITLE));
        super.onCreate(state);
        // (fullscreen from the first frame, as the launcher's own screen)
        if (!mBrokenLibraries) SDLActivity.setWindowStyle(true);
    }

    // SDL itself from the app; the game from the copy prepare() made.
    @Override protected String[] getLibraries() { return new String[] { "SDL2" }; }
    @Override protected String getMainSharedObject() { return library(this).getAbsolutePath(); }

    // The game's statics are not made to start twice in one process: when it ends, so does its process.
    @Override protected void onDestroy() {
        super.onDestroy();
        Log.v(TAG, "ended");
        Process.killProcess(Process.myPid());
    }
}
