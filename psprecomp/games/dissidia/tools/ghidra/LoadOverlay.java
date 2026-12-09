// Maps the battle overlay into the EBOOT program and creates every known function. args: overlay.bin funcs.tsv
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.mem.*;
import java.io.*;
import java.nio.file.*;
import java.util.*;

public class LoadOverlay extends GhidraScript {
    @Override public void run() throws Exception {
        String[] a = getScriptArgs();
        byte[] f = Files.readAllBytes(Paths.get(a[0]));
        int len = 1596080;
        AddressSpace sp = currentProgram.getAddressFactory().getDefaultAddressSpace();
        Address base = sp.getAddress(0x089DD4C0L);
        if (currentProgram.getMemory().getBlock("ovl_battle") == null) {
            MemoryBlock b = currentProgram.getMemory().createInitializedBlock("ovl_battle", base,
                new ByteArrayInputStream(f, 0, len), len, monitor, false);
            b.setRead(true); b.setWrite(true); b.setExecute(true);
        }
        int n = 0;
        for (String ln : Files.readAllLines(Paths.get(a[1]))) {
            String[] p = ln.split("\t");
            if (p.length < 3) continue;
            long addr = Long.decode(p[0]);
            if (p[2].equals("B") || addr < 0x089DD3C0L || addr >= 0x08B63170L) {
                Address ad = sp.getAddress(addr);
                disassemble(ad);
                if (getFunctionAt(ad) == null) { createFunction(ad, "FUN_" + String.format("%08x", addr)); n++; }
            } else {
                Address ad = sp.getAddress(addr);
                disassemble(ad);
                if (getFunctionAt(ad) == null) { createFunction(ad, "FUN_" + String.format("%08x", addr)); n++; }
            }
        }
        println("functions created: " + n);
    }
}
