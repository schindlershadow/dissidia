# Ghidra decompile of the EBOOT + battle overlay (reading aid)

Needs Ghidra 12.2 (JDK 25) + kotcrab's ghidra-allegrex v21.6 unpacked into `Ghidra/Extensions/`.

    analyzeHeadless proj dissidia -import <work>/EBOOT.dec.elf -noanalysis
    # funcs.tsv: address<TAB>name<TAB>E|B<TAB>size from analysis.json / analysis_battle.json
    analyzeHeadless proj dissidia -process EBOOT.dec.elf -noanalysis -scriptPath tools/ghidra \
        -preScript LoadOverlay.java <work>/OVL_BATTLE_APP.bin funcs.tsv      # maps the overlay at 0x089DD4C0
    analyzeHeadless proj dissidia -process EBOOT.dec.elf -scriptPath tools/ghidra -postScript ExportC.java OUTDIR

`ExportC.java` writes `OUTDIR/<addr & ~0xFFFF>.c` (15,146 functions, ~13 MB, ~30 min). Only the battle overlay is mapped (the menu / extra
overlays share its address range). Globals show as `iRam089d6a10` / `DAT_089d6a00` (bs = `*(0x089D6A10)`).
