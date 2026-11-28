package com.nexion.launcher.util;

import android.content.Context;
import android.util.Log;

import com.nexion.launcher.api.Api;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

public final class FontInstaller {
    private static final String TAG = "FontInstaller";

    private FontInstaller() {
    }

    // Copies the bundled in-game font over SAMP/fonts/arial_bold.ttf when it differs.
    public static void install(Context context) {
        File target = new File(Api.GAME_CACHE_PATH + "SAMP/fonts/arial_bold.ttf");
        try (InputStream in = context.getAssets().open("fonts/ingame.ttf")) {
            byte[] data = readAll(in);
            if (target.isFile() && target.length() == data.length) {
                return;
            }
            File dir = target.getParentFile();
            if (dir != null && !dir.exists() && !dir.mkdirs()) {
                Log.e(TAG, "Could not create " + dir.getAbsolutePath());
                return;
            }
            try (OutputStream out = new FileOutputStream(target)) {
                out.write(data);
            }
        } catch (Exception e) {
            Log.e(TAG, "Could not install the in-game font", e);
        }
    }

    private static byte[] readAll(InputStream in) throws IOException {
        ByteArrayOutputStream buffer = new ByteArrayOutputStream();
        byte[] chunk = new byte[16 * 1024];
        int count;
        while ((count = in.read(chunk)) != -1) {
            buffer.write(chunk, 0, count);
        }
        return buffer.toByteArray();
    }
}
