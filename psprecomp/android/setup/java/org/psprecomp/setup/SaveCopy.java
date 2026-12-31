package org.psprecomp.setup;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

/**
 * The copy of the saves an uninstall leaves in Download. They can't stay where they are: Android deletes the game's
 * own folder (Android/media/org.psprecomp.game) together with the game app. Plain Java, tested by android/tests.
 */
public final class SaveCopy {
    private SaveCopy() { }

    /**
     * Copies the saves folder to downloads/Dissidia012-saves, or Dissidia012-saves-2, -3 ... when an earlier uninstall
     * left one there. Returns the new folder, or null when there are no saves. Throws when anything could not be copied.
     */
    public static File copyOut(File saves, File downloads) throws IOException {
        if (!saves.exists()) return null;
        File to = new File(downloads, "Dissidia012-saves");
        for (int n = 2; to.exists(); n++) to = new File(downloads, "Dissidia012-saves-" + n);
        tree(saves, to);
        return to;
    }

    private static void tree(File from, File to) throws IOException {
        if (from.isDirectory()) {
            File[] in = from.listFiles();
            if (in == null) throw new IOException("can't read " + from);
            if (!to.isDirectory() && !to.mkdirs()) throw new IOException("can't create " + to);
            for (File f : in) tree(f, new File(to, f.getName()));
            return;
        }
        try (InputStream i = new FileInputStream(from); OutputStream o = new FileOutputStream(to)) {
            byte[] b = new byte[1 << 16];
            int r;
            while ((r = i.read(b)) > 0) o.write(b, 0, r);
        }
        if (to.length() != from.length()) throw new IOException("incomplete copy of " + from);
    }
}
