// Adds STRIKE.EXE's Borland (FBOV) overlays as memory blocks, analyses them, then exports
// every function (entry, file offset, body bytes) and a full ASCII listing.
// Args: <overlays.txt from fbov.py> <exe path> <out dir>
//@category Strike
import ghidra.app.script.GhidraScript;
import ghidra.app.util.exporter.AsciiExporter;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;

import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.regex.*;

public class StrikeOverlays extends GhidraScript {
    // Overlays are placed from segment A000 upwards, one paragraph-aligned block each.
    int OVL_BASE_SEG = 0xA000;
    int EXE_HDR = 0x8200; // MZ header size of the image (STRIKE.EXE 0x8200, OPTTEST.EXE 0x5C00)
    String LISTING = "strike_gog.txt";

    @Override
    public void run() throws Exception {
        String[] a = getScriptArgs();
        List<String> lines = Files.readAllLines(Paths.get(a[0]));
        byte[] exe = Files.readAllBytes(Paths.get(a[1]));
        File out = new File(a[2]);
        // optional: <overlay base segment hex> <header size hex> <listing name> (OPTTEST: 5F00 5C00 opttest.txt)
        if (a.length > 3) OVL_BASE_SEG = Integer.parseInt(a[3], 16);
        if (a.length > 4) EXE_HDR = Integer.parseInt(a[4], 16);
        if (a.length > 5) LISTING = a[5];
        out.mkdirs();

        Memory mem = currentProgram.getMemory();
        long mainStart = mem.getMinAddress().getOffset();
        println("main image starts at linear " + Long.toHexString(mainStart));
        for (MemoryBlock b : mem.getBlocks())
            println("block " + b.getName() + " " + b.getStart() + " - " + b.getEnd());

        Pattern p = Pattern.compile("\\s*(\\d+) stub@img (\\w+) code@file (\\w+) size (\\w+) entries (\\d+)");
        Map<String, long[]> ovl = new LinkedHashMap<>(); // block name -> {linear start, file offset, size}
        int seg = OVL_BASE_SEG;
        List<Address> entries = new ArrayList<>();
        boolean haveBlocks = mem.getBlock("ovr000") != null;
        for (String l : lines) {
            Matcher m = p.matcher(l);
            if (!m.matches()) continue;
            int idx = Integer.parseInt(m.group(1));
            int fileOff = Integer.parseInt(m.group(3), 16);
            int size = Integer.parseInt(m.group(4), 16);
            int stubImg = Integer.parseInt(m.group(2), 16);
            String name = String.format("ovr%03d", idx);
            Address start = toAddr(String.format("%04x:0000", seg));
            if (!haveBlocks) {
                byte[] code = Arrays.copyOfRange(exe, fileOff, fileOff + size);
                MemoryBlock b = createMemoryBlock(name, start, code, false);
                b.setExecute(true);
                b.setComment(String.format("overlay %d, stub at image %05X", idx, stubImg));
            }
            ovl.put(name, new long[]{start.getOffset(), fileOff, size});
            // Entry offsets from the stub's jump table (stub header is 32 bytes, entries 5 bytes).
            int hdr = EXE_HDR;
            int n = Integer.parseInt(m.group(5));
            for (int i = 0; i < n; i++) {
                int e = hdr + stubImg + 32 + i * 5;
                int off = (exe[e + 2] & 0xff) | ((exe[e + 3] & 0xff) << 8);
                Address ea = toAddr(String.format("%04x:%04x", seg, off));
                entries.add(ea);
            }
            seg += (size + 15) / 16;
        }
        for (Address ea : entries) {
            disassemble(ea);
            if (getFunctionAt(ea) == null) createFunction(ea, null);
        }
        analyzeChanges(currentProgram);

        // Export functions: name, seg:off, linear, file offset, body bytes per range.
        try (PrintWriter w = new PrintWriter(new FileWriter(new File(out, "functions.txt")))) {
            FunctionIterator it = currentProgram.getFunctionManager().getFunctions(true);
            while (it.hasNext()) {
                Function f = it.next();
                Address ep = f.getEntryPoint();
                w.printf("FUNC %s %s %s %s%n", f.getName(), ep.toString(),
                        Long.toHexString(ep.getOffset()), fileOffset(ep, mainStart, ovl, mem));
                for (AddressRange r : f.getBody().getAddressRanges()) {
                    long len = r.getLength();
                    if (len > 0x10000) continue;
                    byte[] buf = new byte[(int) len];
                    try { mem.getBytes(r.getMinAddress(), buf); } catch (Exception ex) { continue; }
                    StringBuilder sb = new StringBuilder();
                    for (byte x : buf) sb.append(String.format("%02x", x & 0xff));
                    w.printf("RANGE %s %s %s%n", Long.toHexString(r.getMinAddress().getOffset()),
                            fileOffset(r.getMinAddress(), mainStart, ovl, mem), sb);
                }
            }
        }
        // Memory blocks: Ghidra's function addresses may carry any segment that reaches them,
        // so the block (CODE_n = one main-image segment, ovrNNN = one overlay) is the real segment.
        try (PrintWriter w = new PrintWriter(new FileWriter(new File(out, "blocks.txt")))) {
            for (MemoryBlock b : mem.getBlocks())
                w.printf("%s %x %x%n", b.getName(), b.getStart().getOffset(), b.getEnd().getOffset());
        }
        new AsciiExporter().export(new File(out, LISTING), currentProgram, null, monitor);
        println("functions: " + currentProgram.getFunctionManager().getFunctionCount());
    }

    String fileOffset(Address a, long mainStart, Map<String, long[]> ovl, Memory mem) {
        MemoryBlock b = mem.getBlock(a);
        if (b != null && ovl.containsKey(b.getName())) {
            long[] o = ovl.get(b.getName());
            return Long.toHexString(o[1] + a.getOffset() - o[0]);
        }
        return Long.toHexString(a.getOffset() - mainStart + EXE_HDR);
    }
}
