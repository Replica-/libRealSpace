// Decompile functions and everything they call, down to a depth, into one C file.
// Args: <out file> <depth> <linear hex address>...
//@category Strike
import ghidra.app.decompiler.*;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;

import java.io.*;
import java.util.*;

public class DecompileTree extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] a = getScriptArgs();
        int depth = Integer.parseInt(a[1]);
        DecompInterface di = new DecompInterface();
        di.openProgram(currentProgram);
        FunctionManager fm = currentProgram.getFunctionManager();
        Deque<Object[]> todo = new ArrayDeque<>();
        Set<Address> done = new HashSet<>();
        AddressSpace sp = currentProgram.getAddressFactory().getDefaultAddressSpace();
        for (int i = 2; i < a.length; i++) {
            long lin = Long.parseLong(a[i], 16);
            Function f = null;
            for (Function g : fm.getFunctions(true)) {
                if (g.getEntryPoint().getOffset() == lin) { f = g; break; }
            }
            if (f == null) { println("no function at " + a[i]); continue; }
            todo.add(new Object[]{f, 0});
        }
        try (PrintWriter w = new PrintWriter(new FileWriter(a[0]))) {
            while (!todo.isEmpty()) {
                Object[] it = todo.poll();
                Function f = (Function) it[0];
                int d = (Integer) it[1];
                if (!done.add(f.getEntryPoint())) continue;
                w.printf("// ===== %s  linear %X  depth %d%n", f.getName(), f.getEntryPoint().getOffset(), d);
                DecompileResults r = di.decompileFunction(f, 120, monitor);
                if (r.decompileCompleted()) w.println(r.getDecompiledFunction().getC());
                else w.println("// decompile failed: " + r.getErrorMessage());
                if (d < depth) {
                    for (Function c : f.getCalledFunctions(monitor)) todo.add(new Object[]{c, d + 1});
                }
            }
        }
    }
}
