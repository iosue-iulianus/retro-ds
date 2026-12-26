// The mapping kit's part inside Ghidra (#226), run by tools/ramkit_ghidra.py
// without Ghidra's window when a game's program is first read in: lays out
// the console's memory around the program before Ghidra analyses it ("pre"),
// and counts what it found afterwards ("post").
//
// Its one argument's file, a line each:
//   first NAME            what to call the piece Ghidra was given
//   block NAME ADDR FILE  another piece, its bytes in FILE
//   ram ADDR LENGTH       memory of the console's: what no piece fills is left empty
//   entry ADDR            where the program starts
//   gp VALUE              the PlayStation's global pointer, when the program uses one
//   routine ADDR          a routine a list of names says is there
import java.io.File;
import java.io.FileInputStream;
import java.math.BigInteger;
import java.nio.file.Files;
import java.util.List;

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.address.AddressRange;
import ghidra.program.model.address.AddressSet;
import ghidra.program.model.lang.Register;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.listing.InstructionIterator;
import ghidra.program.model.mem.Memory;
import ghidra.program.model.mem.MemoryBlock;

public class RamkitLoad extends GhidraScript {
	@Override
	public void run() throws Exception {
		String[] args = getScriptArgs();
		List<String> lines = Files.readAllLines(new File(args[0]).toPath());
		if (args[1].equals("pre")) {
			before(lines);
		}
		else {
			after(lines);
		}
	}

	private long hex(String s) {
		return Long.parseLong(s, 16);
	}

	private void before(List<String> lines) throws Exception {
		Memory mem = currentProgram.getMemory();
		for (String line : lines) {
			String[] w = line.trim().split(" ");
			if (w[0].equals("first")) {
				mem.getBlocks()[0].setName(w[1]);
			}
			else if (w[0].equals("block")) {
				File f = new File(w[3]);
				try (FileInputStream in = new FileInputStream(f)) {
					mem.createInitializedBlock(w[1], toAddr(hex(w[2])), in, f.length(), monitor, false);
				}
			}
		}
		// the rest of the console's memory, empty: what the program keeps there is still somewhere
		int n = 0;
		for (String line : lines) {
			String[] w = line.trim().split(" ");
			if (!w[0].equals("ram")) {
				continue;
			}
			long at = hex(w[1]), end = at + hex(w[2]);
			while (at < end) {
				MemoryBlock b = mem.getBlock(toAddr(at));
				if (b != null) {
					at = b.getEnd().getOffset() + 1;
					continue;
				}
				long stop = end;
				for (MemoryBlock other : mem.getBlocks()) {
					long s = other.getStart().getOffset();
					if (s > at && s < stop) {
						stop = s;
					}
				}
				mem.createUninitializedBlock("memory" + (n == 0 ? "" : "." + n), toAddr(at), stop - at, false);
				n++;
				at = stop;
			}
		}
		for (MemoryBlock b : mem.getBlocks()) {
			b.setPermissions(true, true, true);
		}
		for (String line : lines) {
			String[] w = line.trim().split(" ");
			if (w[0].equals("gp") && hex(w[1]) != 0) {
				Register gp = currentProgram.getRegister("gp");
				if (gp != null) {
					currentProgram.getProgramContext().setValue(gp, mem.getMinAddress(), mem.getMaxAddress(), BigInteger.valueOf(hex(w[1])));
				}
			}
			else if (w[0].equals("entry")) {
				Address a = toAddr(hex(w[1]));
				currentProgram.getSymbolTable().addExternalEntryPoint(a);
				disassemble(a);
				if (getFunctionAt(a) == null) {
					createFunction(a, null);
				}
			}
		}
	}

	private void after(List<String> lines) throws Exception {
		int made = 0;
		for (String line : lines) {
			String[] w = line.trim().split(" ");
			if (!w[0].equals("routine")) {
				continue;
			}
			Address a = toAddr(hex(w[1]));
			MemoryBlock b = currentProgram.getMemory().getBlock(a);
			if (b == null || !b.isInitialized() || getFunctionAt(a) != null) {
				continue;
			}
			if (getInstructionAt(a) == null && getDataContaining(a) == null) {
				disassemble(a);
			}
			if (getInstructionAt(a) != null && getFunctionContaining(a) == null && createFunction(a, null) != null) {
				made++;
			}
		}
		// code Ghidra read and made no routine of (reached only through a table,
		// say): a routine from where each stretch of it starts
		int orphans = 0;
		for (int round = 0; round < 4; round++) {
			AddressSet loose = new AddressSet();
			InstructionIterator ii = currentProgram.getListing().getInstructions(true);
			while (ii.hasNext()) {
				Instruction i = ii.next();
				if (getFunctionContaining(i.getAddress()) == null) {
					loose.add(i.getMinAddress(), i.getMaxAddress());
				}
			}
			int before = orphans;
			for (AddressRange r : loose.getAddressRanges()) {
				Address a = r.getMinAddress();
				if (getFunctionContaining(a) == null && getInstructionAt(a) != null && createFunction(a, null) != null) {
					orphans++;
				}
			}
			if (orphans == before) {
				break;
			}
		}
		if (made + orphans > 0) {
			analyzeChanges(currentProgram);
		}
		int functions = 0;
		long bytes = 0;
		FunctionIterator it = currentProgram.getFunctionManager().getFunctions(true);
		while (it.hasNext()) {
			Function f = it.next();
			functions++;
			bytes += f.getBody().getNumAddresses();
		}
		println("RAMKIT routines " + functions + " bytes " + bytes + " listed " + made + " loose " + orphans);
	}
}
