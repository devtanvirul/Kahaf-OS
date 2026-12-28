package com.devtanvirul.kahaf;

import android.content.Context;
import android.util.AtomicFile;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;

/** Two small text files that no other app can read. Rust knows their form. */
final class Store {
    static final String SETTINGS = "settings", MEMORY = "memory";

    private Store() {}

    private static AtomicFile file(Context context, String name) {
        return new AtomicFile(new File(context.getNoBackupFilesDir(), name));
    }

    static synchronized String read(Context context, String name) {
        try {
            return new String(file(context, name).readFully(), StandardCharsets.UTF_8);
        } catch (IOException e) {
            return "";
        }
    }

    static synchronized boolean write(Context context, String name, String text) {
        AtomicFile file = file(context, name);
        FileOutputStream out = null;
        try {
            out = file.startWrite();
            out.write(text.getBytes(StandardCharsets.UTF_8));
            file.finishWrite(out);
            return true;
        } catch (IOException e) {
            if (out != null) file.failWrite(out);
            return false;
        }
    }

    static synchronized void clear(Context context) {
        file(context, SETTINGS).delete();
        file(context, MEMORY).delete();
    }
}
