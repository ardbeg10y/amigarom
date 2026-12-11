// Bounded static startup probe. Runs inside installed Ghidra; never executes target.
// @category AmigaROM
import ghidra.app.script.GhidraScript;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.Memory;
import java.io.*;

public class AmigaBootProbe extends GhidraScript {
    public void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length != 1) throw new IllegalArgumentException("Output path required");
        Memory memory = currentProgram.getMemory();
        Address base = memory.getMinAddress();
        int opcode = memory.getShort(base.add(2)) & 0xffff;
        if (opcode != 0x4ef9) throw new IllegalArgumentException("No JMP absolute header");
        long target = Integer.toUnsignedLong(memory.getInt(base.add(4)));
        Address entry = base.getAddressSpace().getAddress(target);
        if (!memory.contains(entry)) throw new IllegalArgumentException("Header target outside imported bank");
        AddressSet region = new AddressSet(entry, entry.add(191));
        DisassembleCommand command = new DisassembleCommand(entry, region, true);
        if (!command.applyTo(currentProgram, monitor)) throw new IllegalStateException(command.getStatusMsg());
        try (PrintWriter out = new PrintWriter(new FileWriter(args[0]))) {
            out.println("authority=local-ghidra-static; not REA native Evidence");
            out.println("program=" + currentProgram.getName());
            out.println("language=" + currentProgram.getLanguageID());
            out.println("program_image_base=" + currentProgram.getImageBase());
            out.println("mapped_bank_start=" + base);
            out.println("header_jump=" + entry);
            out.println("coverage=control flow reachable within entry..entry+191; outside branches unexamined");
            InstructionIterator instructions = currentProgram.getListing().getInstructions(region, true);
            while (instructions.hasNext()) {
                Instruction ins = instructions.next();
                out.println(ins.getAddress() + " " + ins.toString());
            }
        }
    }
}
