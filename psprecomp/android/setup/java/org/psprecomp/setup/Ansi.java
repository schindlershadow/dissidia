package org.psprecomp.setup;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.io.OutputStreamWriter;
import java.io.Writer;
import java.util.ArrayList;

/**
 * ANSI escape sequences in tool output (the recompiler's tracing colours its log): colours and styles become spans of a line, every other
 * escape sequence is dropped, so no stray glyphs remain. No Android classes here: the test (main) runs on the host JDK.
 * A Parser is stateful: the style carries over from one line to the next and a sequence cut in two chunks is completed by the next one.
 */
final class Ansi {
    static final int BOLD = 1, DIM = 2, ITALIC = 4, UNDERLINE = 8;

    /** A line without escapes. runs = flat {start, end, fg, bg, flags} per styled stretch (fg / bg 0 = default colour). */
    static final class Line {
        String text;
        int[] runs = NONE;
    }

    static final int[] NONE = new int[0];

    /** The basic 16 colours, tuned for the dark log panel: normal 0-7 (black, red, green, yellow, blue, magenta, cyan, white), bright 8-15. */
    static final int[] PALETTE = {
        0xFF5C6480, 0xFFE0675A, 0xFF7FD99A, 0xFFE8C36A, 0xFF7AA8F0, 0xFFC792EA, 0xFF6FD6D6, 0xFFC9CFDC,
        0xFF8A93B0, 0xFFFF8A7D, 0xFFA6F0B8, 0xFFFFE08A, 0xFF9CC4FF, 0xFFDDB3FF, 0xFF9AF0F0, 0xFFF4F6FB,
    };

    static boolean has(String s) {
        return s.indexOf('\u001b') >= 0 || s.indexOf('\u009b') >= 0;
    }

    /** Plain text: all escape sequences removed (for sharing, saving, reports). */
    static String strip(String s) {
        if (!has(s)) return s;
        return new Parser().feed(s).text;
    }

    /** Copies a text file without escape sequences, line by line. Returns false when there was nothing to strip (the caller can use the original). */
    static boolean stripFile(File src, File dst) throws IOException {
        boolean any = false;
        try (InputStream in = new FileInputStream(src)) {
            byte[] b = new byte[1 << 16];
            int n;
            while (!any && (n = in.read(b)) > 0) for (int i = 0; i < n; i++) if (b[i] == 0x1b || b[i] == (byte) 0xc2) { any = true; break; }
        }
        if (!any) return false;
        Parser p = new Parser();
        try (BufferedReader r = new BufferedReader(new InputStreamReader(new FileInputStream(src), "UTF-8"));
             OutputStream o = new FileOutputStream(dst); Writer w = new OutputStreamWriter(o, "UTF-8")) {
            String s;
            while ((s = r.readLine()) != null) w.write(p.feed(s).text + "\n");
        }
        return true;
    }

    static final class Parser {
        private int fg, bg, flags;
        private String pending = "";   // the start of an escape sequence cut off by the end of the last chunk

        void reset() {
            fg = bg = flags = 0;
            pending = "";
        }

        /** One chunk (normally one line, without its newline). */
        Line feed(String in) {
            Line out = new Line();
            if (pending.isEmpty() && !has(in) && fg == 0 && bg == 0 && flags == 0) {   // the common case: nothing to do
                out.text = in;
                return out;
            }
            String s = pending.isEmpty() ? in : pending + in;
            pending = "";
            StringBuilder sb = new StringBuilder(s.length());
            ArrayList<Integer> runs = null;
            int runStart = 0, rfg = fg, rbg = bg, rfl = flags;   // the open run's start and style
            int n = s.length();
            for (int i = 0; i < n; i++) {
                char c = s.charAt(i);
                if (c != 0x1b && c != 0x9b) {
                    sb.append(c);
                    continue;
                }
                int j = i + 1;
                boolean csi = c == 0x9b;
                if (!csi) {
                    if (j >= n) { pending = s.substring(i); break; }
                    char k = s.charAt(j);
                    if (k == '[') { csi = true; j++; }
                    else if (k == ']' || k == 'P' || k == '^' || k == '_' || k == 'X') {   // OSC / DCS / PM / APC / SOS: up to BEL or ST (ESC \)
                        int e = j + 1;
                        while (e < n && s.charAt(e) != 7 && !(s.charAt(e) == 0x1b && (e + 1 >= n || s.charAt(e + 1) == '\\')) && s.charAt(e) != 0x9c) e++;
                        if (e >= n || (s.charAt(e) == 0x1b && e + 1 >= n)) { pending = capped(s.substring(i)); break; }
                        i = s.charAt(e) == 0x1b ? e + 1 : e;
                        continue;
                    } else if (k >= 0x20 && k <= 0x2f) {   // nF: intermediates then a final byte
                        int e = j;
                        while (e < n && s.charAt(e) >= 0x20 && s.charAt(e) <= 0x2f) e++;
                        if (e >= n) { pending = capped(s.substring(i)); break; }
                        i = e;
                        continue;
                    } else {   // two-byte sequence (ESC c, ESC 7, ESC M ...)
                        i = j;
                        continue;
                    }
                }
                if (csi) {
                    int e = j;
                    while (e < n && s.charAt(e) >= 0x30 && s.charAt(e) <= 0x3f) e++;   // parameter bytes
                    while (e < n && s.charAt(e) >= 0x20 && s.charAt(e) <= 0x2f) e++;   // intermediates
                    if (e >= n) { pending = capped(s.substring(i)); break; }
                    char fin = s.charAt(e);
                    if (fin >= 0x40 && fin <= 0x7e) {
                        if (fin == 'm') {
                            int ofg = fg, obg = bg, ofl = flags;
                            sgr(s.substring(j, e));
                            if (fg != ofg || bg != obg || flags != ofl) {   // close the run that ended here, open the next
                                int pos = sb.length();
                                if ((rfg | rbg | rfl) != 0 && pos > runStart) {
                                    if (runs == null) runs = new ArrayList<>();
                                    runs.add(runStart); runs.add(pos); runs.add(rfg); runs.add(rbg); runs.add(rfl);
                                }
                                runStart = pos; rfg = fg; rbg = bg; rfl = flags;
                            }
                        }
                        i = e;
                    } else {
                        i = e - 1;   // malformed: drop what was read, go on with the byte that broke it
                    }
                }
            }
            int pos = sb.length();
            if ((rfg | rbg | rfl) != 0 && pos > runStart) {
                if (runs == null) runs = new ArrayList<>();
                runs.add(runStart); runs.add(pos); runs.add(rfg); runs.add(rbg); runs.add(rfl);
            }
            out.text = sb.toString();
            if (runs != null) {
                out.runs = new int[runs.size()];
                for (int i = 0; i < out.runs.length; i++) out.runs[i] = runs.get(i);
            }
            return out;
        }

        private static String capped(String p) {
            return p.length() > 256 ? "" : p;
        }

        private void sgr(String params) {
            if (params.isEmpty()) { fg = bg = flags = 0; return; }
            String[] a = params.split("[;:]", -1);
            for (int i = 0; i < a.length; i++) {
                int v = a[i].isEmpty() ? 0 : num(a[i]);
                if (v == 0) { fg = bg = flags = 0; }
                else if (v == 1) flags |= BOLD;
                else if (v == 2) flags |= DIM;
                else if (v == 3) flags |= ITALIC;
                else if (v == 4) flags |= UNDERLINE;
                else if (v == 22) flags &= ~(BOLD | DIM);
                else if (v == 23) flags &= ~ITALIC;
                else if (v == 24) flags &= ~UNDERLINE;
                else if (v >= 30 && v <= 37) fg = PALETTE[v - 30];
                else if (v >= 90 && v <= 97) fg = PALETTE[v - 90 + 8];
                else if (v == 39) fg = 0;
                else if (v >= 40 && v <= 47) bg = PALETTE[v - 40];
                else if (v >= 100 && v <= 107) bg = PALETTE[v - 100 + 8];
                else if (v == 49) bg = 0;
                else if (v == 38 || v == 48) {
                    int col = 0, used = 0;
                    if (i + 1 < a.length) {
                        int mode = num(a[i + 1]);
                        if (mode == 5 && i + 2 < a.length) { col = color256(num(a[i + 2])); used = 2; }
                        else if (mode == 2 && i + 4 < a.length) {
                            col = 0xFF000000 | (clamp(num(a[i + 2])) << 16) | (clamp(num(a[i + 3])) << 8) | clamp(num(a[i + 4]));
                            used = 4;
                        }
                    }
                    i += used;
                    if (col != 0) { if (v == 38) fg = col; else bg = col; }
                }
            }
        }

        private static int num(String s) {
            int v = 0;
            for (int i = 0; i < s.length() && i < 6; i++) {
                char c = s.charAt(i);
                if (c < '0' || c > '9') break;
                v = v * 10 + (c - '0');
            }
            return v;
        }

        private static int clamp(int v) {
            return Math.min(255, v);
        }

        private static int color256(int n) {
            if (n < 16) return PALETTE[Math.max(0, n)];
            if (n < 232) {
                n -= 16;
                int[] lv = {0, 95, 135, 175, 215, 255};
                return 0xFF000000 | (lv[n / 36] << 16) | (lv[(n / 6) % 6] << 8) | lv[n % 6];
            }
            int g = 8 + 10 * (Math.min(n, 255) - 232);
            return 0xFF000000 | (g << 16) | (g << 8) | g;
        }
    }

    // ---- host test: java Ansi.java (JDK 11+ runs a source file) ----
    private static int fails = 0;

    private static void eq(String what, Object got, Object want) {
        if (!String.valueOf(got).equals(String.valueOf(want))) { fails++; System.out.println("FAIL " + what + ": got <" + got + "> want <" + want + ">"); }
    }

    public static void main(String[] args) {
        String tr = "\u001b[2m2026-11-29T18:43:18Z\u001b[0m \u001b[32m INFO\u001b[0m \u001b[2mpsprecomp::recompile\u001b[0m\u001b[2m:\u001b[0m start";
        Parser p = new Parser();
        Line l = p.feed(tr);
        eq("tracing text", l.text, "2026-11-29T18:43:18Z  INFO psprecomp::recompile: start");
        eq("tracing runs", java.util.Arrays.toString(l.runs), java.util.Arrays.toString(new int[] {0, 20, 0, 0, DIM, 21, 26, PALETTE[2], 0, 0, 27, 47, 0, 0, DIM, 47, 48, 0, 0, DIM}));
        eq("plain", p.feed("hello").text, "hello");
        eq("plain no runs", p.feed("hello").runs.length, 0);
        eq("strip", strip("a\u001b[1;31mb\u001b[0mc"), "abc");
        eq("strip csi non-m", strip("a\u001b[2K\u001b[1Gb\u001b[?25hc"), "abc");
        eq("strip osc bel", strip("a\u001b]0;title\u0007b"), "ab");
        eq("strip osc st", strip("a\u001b]8;;http://x\u001b\\link\u001b]8;;\u001b\\b"), "alinkb");
        eq("strip two-byte", strip("a\u001bcb\u001b7c"), "abc");
        eq("strip nF", strip("a\u001b(Bb"), "ab");
        eq("strip 8-bit csi", strip("a\u009b31mb"), "ab");
        eq("strip lone esc at end", strip("ab\u001b"), "ab");
        // styles
        l = new Parser().feed("\u001b[1;3;4;31mX\u001b[22;23;24;39mY");
        eq("flags", l.runs[4], BOLD | ITALIC | UNDERLINE);
        eq("fg red", l.runs[2], PALETTE[1]);
        eq("only X styled", l.runs.length, 5);
        l = new Parser().feed("\u001b[2mA\u001b[22mB");
        eq("dim", l.runs[4], DIM);
        eq("dim reset", l.runs.length, 5);
        l = new Parser().feed("\u001b[91;104mZ");
        eq("bright fg", l.runs[2], PALETTE[9]);
        eq("bright bg", l.runs[3], PALETTE[12]);
        l = new Parser().feed("\u001b[38;5;196;48;5;21mZ");
        eq("256 fg", l.runs[2], 0xFFFF0000);
        eq("256 bg", l.runs[3], 0xFF0000FF);
        eq("256 gray", Parser.color256(244), 0xFF808080);
        l = new Parser().feed("\u001b[38;2;10;20;30mZ\u001b[0m");
        eq("truecolour", l.runs[2], 0xFF0A141E);
        l = new Parser().feed("\u001b[38:2::1:2:3mZ");
        eq("colon form ignored cleanly", l.text, "Z");
        l = new Parser().feed("\u001b[mQ\u001b[31m\u001b[39mR");
        eq("empty = reset, set+unset", l.runs.length, 0);
        // state across lines and split sequences
        p = new Parser();
        p.feed("\u001b[33mfirst");
        l = p.feed("second");
        eq("state carries", l.runs[2], PALETTE[3]);
        p = new Parser();
        Line a = p.feed("x\u001b[3");
        Line b = p.feed("1mred\u001b[0m");
        eq("split a", a.text, "x");
        eq("split b", b.text, "red");
        eq("split b colour", b.runs[2], PALETTE[1]);
        p = new Parser();
        p.feed("a\u001b");
        eq("split at esc", p.feed("[0mb").text, "b");
        p = new Parser();
        p.feed("a\u001b]0;ti");
        eq("split osc", p.feed("tle\u0007c").text, "c");
        eq("garbage csi", strip("a\u001b[3\u0001b"), "a\u0001b");
        System.out.println(fails == 0 ? "ansi: all tests passed" : "ansi: " + fails + " FAILED");
        if (fails != 0) System.exit(1);
    }
}
