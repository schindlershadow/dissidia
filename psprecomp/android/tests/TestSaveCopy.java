import java.io.File;
import java.nio.file.Files;

import org.psprecomp.setup.SaveCopy;

/** Host test for the setup app's uninstall: the copy of the saves in Download (run_save_copy_test.sh). */
public class TestSaveCopy {
    static int bad = 0;

    static void check(boolean ok, String what) {
        if (!ok) { bad++; System.out.println("FAIL " + what); }
    }

    static void put(File f, String text) throws Exception {
        f.getParentFile().mkdirs();
        Files.write(f.toPath(), text.getBytes("UTF-8"));
    }

    static String get(File f) throws Exception { return new String(Files.readAllBytes(f.toPath()), "UTF-8"); }

    public static void main(String[] a) throws Exception {
        File d = new File(a[0]), ms0 = new File(d, "game/ms0"), down = new File(d, "Download");
        String save = "PSP/SAVEDATA/ULES01505GameData00/DISSIDIA.BIN";
        put(new File(ms0, save), "first");
        File one = SaveCopy.copyOut(ms0, down);
        check(one.getName().equals("Dissidia012-saves") && get(new File(one, save)).equals("first"), "copied");

        put(new File(ms0, save), "second");                 // a later install, uninstalled again: the first copy stays
        File two = SaveCopy.copyOut(ms0, down);
        check(!two.equals(one) && get(new File(two, save)).equals("second") && get(new File(one, save)).equals("first"), "an earlier copy is kept");

        check(SaveCopy.copyOut(new File(d, "none"), down) == null, "no saves: nothing to copy");

        File locked = new File(ms0, "PSP/LOCKED");           // a folder that can't be read is an error, not an empty folder
        put(new File(locked, "x"), "x");
        if (locked.setReadable(false) && locked.list() == null) {
            boolean threw = false;
            try { SaveCopy.copyOut(ms0, down); } catch (java.io.IOException e) { threw = true; }
            check(threw, "an unreadable folder stops it");
            locked.setReadable(true);
        } else System.out.println("skipped: runs as root");
        System.out.println(bad == 0 ? "test_save_copy: ok" : "test_save_copy: " + bad + " FAILURES");
        System.exit(bad == 0 ? 0 : 1);
    }
}
