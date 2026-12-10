// Decompiles every function (or those in a range) and writes one big C file per 0x10000 address bucket. args: outdir [lo hi]
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import java.io.*;
import java.util.*;

public class ExportC extends GhidraScript {
    @Override public void run() throws Exception {
        String[] a = getScriptArgs();
        File out = new File(a[0]); out.mkdirs();
        long lo = a.length > 2 ? Long.decode(a[1]) : 0, hi = a.length > 2 ? Long.decode(a[2]) : Long.MAX_VALUE;
        DecompInterface di = new DecompInterface();
        di.openProgram(currentProgram);
        Map<Long, PrintWriter> w = new HashMap<>();
        int n = 0, bad = 0;
        for (Function fn : currentProgram.getFunctionManager().getFunctions(true)) {
            long ad = fn.getEntryPoint().getOffset();
            if (ad < lo || ad >= hi) continue;
            long bucket = ad & ~0xFFFFL;
            PrintWriter pw = w.get(bucket);
            if (pw == null) { pw = new PrintWriter(new BufferedWriter(new FileWriter(new File(out, String.format("%08x.c", bucket)))));
                w.put(bucket, pw); }
            DecompileResults r = di.decompileFunction(fn, 60, monitor);
            pw.println(String.format("// ===== %08x %s size=%d", ad, fn.getName(), fn.getBody().getNumAddresses()));
            if (r != null && r.decompileCompleted()) pw.println(r.getDecompiledFunction().getC()); else { pw.println("// decompile failed"); bad++; }
            n++;
            if (n % 500 == 0) { println("done " + n); for (PrintWriter p : w.values()) p.flush(); }
        }
        for (PrintWriter p : w.values()) p.close();
        println("exported " + n + " failed " + bad);
    }
}
