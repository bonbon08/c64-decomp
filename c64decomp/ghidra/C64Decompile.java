// Legt vorgegebenen 6510-Code an und schreibt ihn als Pseudo-C (Aufruf durch decompile.py).
// @category C64
import java.io.PrintWriter;
import java.nio.file.*;
import java.util.*;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.app.decompiler.*;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.Function;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.symbol.SourceType;

public class C64Decompile extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        // Hardware: jeder Zugriff zaehlt, sonst faellt "BORDER = 5" als wirkungslos weg
        MemoryBlock io = currentProgram.getMemory().getBlock(toAddr(0xD000));
        currentProgram.getMemory().split(io, toAddr(0xD000));
        io = currentProgram.getMemory().getBlock(toAddr(0xD000));
        currentProgram.getMemory().split(io, toAddr(0xE000));
        currentProgram.getMemory().getBlock(toAddr(0xD000)).setVolatile(true);
        List<Address> functions = new ArrayList<>();
        AddressSet code = new AddressSet();
        for (String line : Files.readAllLines(Paths.get(args[0]))) {
            String[] p = line.split(" ");
            Address a = toAddr(Long.parseLong(p[1], 16));
            if (p[0].equals("i")) code.add(a);
            else if (p[0].equals("f")) functions.add(a);
            else createLabel(a, p[2], true, SourceType.USER_DEFINED);
        }
        new DisassembleCommand(code, code, false).applyTo(currentProgram, monitor);
        for (Address a : functions) if (getFunctionAt(a) == null) createFunction(a, String.format("sub_%04X", a.getOffset()));
        DecompInterface d = new DecompInterface();
        d.openProgram(currentProgram);
        int good = 0, bad = 0;
        try (PrintWriter out = new PrintWriter(args[1], "UTF-8")) {
            for (Address a : functions) {
                Function f = getFunctionAt(a);
                DecompileResults r = f == null ? null : d.decompileFunction(f, 30, monitor);
                if (r != null && r.getDecompiledFunction() != null) { out.println(String.format("/* $%04X */", a.getOffset()) + r.getDecompiledFunction().getC()); good++; }
                else { out.println(String.format("/* $%04X: nicht uebersetzbar */\n", a.getOffset())); bad++; }
            }
        }
        println("C64DECOMP " + good + " Funktionen, " + bad + " ohne Ergebnis");
    }
}
