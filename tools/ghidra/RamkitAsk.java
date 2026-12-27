// The mapping kit's questions to Ghidra (#226), run by tools/ramkit_ghidra.py
// without Ghidra's window on a program already read in. Nothing it does is
// kept: the names are put on afresh each time, from tools/labels/ and the
// public list, so a name is never older than its file.
//
// Arguments: NAMES ASKS OUT, three files.
//   NAMES, a line each: ADDR SIZE COUNT NAME   (SIZE 0: a routine; COUNT 0: one value)
//   ASKS, a line each:  code ADDR c|asm
//                       callers ADDR
//                       uses ADDR LENGTH
//                       routines
//   OUT: the answers, each after a line "== " and its question
import java.io.File;
import java.io.PrintWriter;
import java.math.BigInteger;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.List;
import java.util.TreeMap;

import ghidra.app.decompiler.ClangLine;
import ghidra.app.decompiler.ClangToken;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileOptions;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.decompiler.component.DecompilerUtils;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.address.AddressSet;
import ghidra.program.model.data.ArrayDataType;
import ghidra.program.model.data.ByteDataType;
import ghidra.program.model.data.DataType;
import ghidra.program.model.data.MutabilitySettingsDefinition;
import ghidra.program.model.data.UnsignedIntegerDataType;
import ghidra.program.model.data.UnsignedShortDataType;
import ghidra.program.model.lang.Register;
import ghidra.program.model.listing.Data;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.listing.InstructionIterator;
import ghidra.program.model.listing.Listing;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.symbol.RefType;
import ghidra.program.model.symbol.Reference;
import ghidra.program.model.symbol.ReferenceIterator;
import ghidra.program.model.symbol.SourceType;
import ghidra.program.model.symbol.Symbol;

public class RamkitAsk extends GhidraScript {
	private PrintWriter out;
	private Listing listing;

	@Override
	public void run() throws Exception {
		String[] args = getScriptArgs();
		listing = currentProgram.getListing();
		name(Files.readAllLines(new File(args[0]).toPath()));
		out = new PrintWriter(new File(args[2]), "UTF-8");
		for (String line : Files.readAllLines(new File(args[1]).toPath())) {
			String[] w = line.trim().split(" ");
			if (w[0].isEmpty()) {
				continue;
			}
			out.println("== " + line.trim());
			try {
				if (w[0].equals("code")) {
					code(toAddr(hex(w[1])), w[2].equals("asm"));
				}
				else if (w[0].equals("callers")) {
					callers(toAddr(hex(w[1])));
				}
				else if (w[0].equals("uses")) {
					uses(toAddr(hex(w[1])), hex(w[2]));
				}
				else if (w[0].equals("routines")) {
					routines();
				}
			}
			catch (Exception e) {
				out.println("! " + e);
			}
		}
		out.close();
	}

	private long hex(String s) {
		return Long.parseLong(s, 16);
	}

	private String at(Address a) {
		return String.format("%08X", a.getOffset());
	}

	// ---- the names ----

	private void name(List<String> lines) {
		// the Dreamcast's processor reads the same instruction as one number or
		// two, single or double, by a mode a routine is entered with: as games
		// mostly keep it (single, one at a time), or its C asks at every step
		for (String flag : new String[] { "FPSCR_PR", "FPSCR_SZ" }) {
			Register r = currentProgram.getRegister(flag);
			if (r != null) {
				try {
					currentProgram.getProgramContext().setValue(r, currentProgram.getMemory().getMinAddress(), currentProgram.getMemory().getMaxAddress(), BigInteger.ZERO);
				}
				catch (Exception e) {
					println("RAMKIT no " + flag + ": " + e);
				}
			}
		}
		for (String line : lines) {
			String[] w = line.trim().split(" ");
			if (w.length < 4) {
				continue;
			}
			Address a = toAddr(hex(w[0]));
			int size = Integer.parseInt(w[1]), count = Integer.parseInt(w[2]);
			MemoryBlock b = currentProgram.getMemory().getBlock(a);
			if (b == null) {
				continue;
			}
			try {
				if (size == 0) {
					routine(a, w[3], b);
				}
				else {
					value(a, size, count, w[3]);
				}
			}
			catch (Exception e) {
				println("RAMKIT no name " + w[3] + " at " + at(a) + ": " + e);
			}
		}
	}

	private void routine(Address a, String name, MemoryBlock b) throws Exception {
		Function f = getFunctionAt(a);
		if (f == null && b.isInitialized()) {
			if (getInstructionAt(a) == null && getDataContaining(a) == null) {
				disassemble(a);
			}
			if (getInstructionAt(a) != null && getFunctionContaining(a) == null) {
				f = createFunction(a, null);
			}
		}
		if (f != null) {
			f.setName(name, SourceType.USER_DEFINED);
		}
		else {
			createLabel(a, name, true);
		}
	}

	private void value(Address a, int size, int count, String name) throws Exception {
		createLabel(a, name, true);
		long whole = (long) size * Math.max(count, 1);
		Address end = a.add(whole - 1);
		if (listing.getInstructions(new AddressSet(a, end), true).hasNext()) {
			return;   // (code is there: the name stays, its kind isn't forced)
		}
		DataType one = size == 1 ? ByteDataType.dataType : size == 2 ? UnsignedShortDataType.dataType : size == 4 ? UnsignedIntegerDataType.dataType : null;
		DataType dt = one == null ? new ArrayDataType(ByteDataType.dataType, (int) whole, 1) : count > 1 ? new ArrayDataType(one, count, size) : one;
		clearListing(a, end);
		createData(a, dt);
	}

	private String named(Address a) {
		Symbol s = getSymbolAt(a);
		if (s != null) {
			return s.getName();
		}
		Function f = getFunctionContaining(a);
		if (f != null) {
			return f.getName() + "+" + Long.toHexString(a.subtract(f.getEntryPoint())).toUpperCase();
		}
		Data d = getDataContaining(a);
		if (d != null && getSymbolAt(d.getAddress()) != null) {
			return getSymbolAt(d.getAddress()).getName() + "+" + Long.toHexString(a.subtract(d.getAddress())).toUpperCase();
		}
		return "";
	}

	private String line(Instruction i) {
		StringBuilder s = new StringBuilder(i.toString());
		for (Reference r : i.getReferencesFrom()) {
			if (r.getToAddress().isMemoryAddress()) {
				String n = named(r.getToAddress());
				s.append("   ; ").append(n.isEmpty() ? at(r.getToAddress()) : n + " " + at(r.getToAddress()));
			}
		}
		return s.toString();
	}

	// what, where from, its routine (or the data's name), how far into it, the instruction
	private String place(String what, Address from, Instruction i) {
		Function f = i == null ? null : getFunctionContaining(from);
		return what + "\t" + at(from) + "\t" + (i == null ? named(from) : f == null ? "" : f.getName()) + "\t" +
			(f == null ? "" : Long.toHexString(from.subtract(f.getEntryPoint())).toUpperCase()) + "\t" + (i == null ? "" : i.toString());
	}

	private String kind(RefType t) {
		if (t.isCall()) {
			return "calls";
		}
		if (t.isJump()) {
			return "jumps to";
		}
		if (t.isRead() && t.isWrite()) {
			return "reads and writes";
		}
		if (t.isWrite()) {
			return "writes";
		}
		if (t.isRead()) {
			return "reads";
		}
		return "takes the address of";
	}

	// ---- the questions ----

	private Function routineOf(Address a) {
		Function f = getFunctionContaining(a);
		if (f == null) {
			MemoryBlock b = currentProgram.getMemory().getBlock(a);
			Instruction i = listing.getInstructionContaining(a);
			out.println("! " + at(a) + " is in no routine Ghidra found: " +
				(b == null ? "it isn't in the console's memory" : !b.isInitialized() ? "nothing of the program was loaded there" : i != null ? "code no routine was made of (name its start in the labels, SIZE 0)" : "data, or code nothing led to (name its start in the labels, SIZE 0)"));
		}
		return f;
	}

	private void code(Address a, boolean asm) throws Exception {
		Function f = routineOf(a);
		if (f == null) {
			return;
		}
		int refs = 0;
		ReferenceIterator it = currentProgram.getReferenceManager().getReferencesTo(f.getEntryPoint());
		while (it.hasNext()) {
			it.next();
			refs++;
		}
		out.println("# " + f.getName() + "  " + at(f.getBody().getMinAddress()) + " to " + at(f.getBody().getMaxAddress()) + ", used from " + refs + " place" + (refs == 1 ? "" : "s"));
		if (asm) {
			InstructionIterator ii = listing.getInstructions(f.getBody(), true);
			while (ii.hasNext()) {
				Instruction i = ii.next();
				Symbol s = getSymbolAt(i.getAddress());
				if (s != null && !i.getAddress().equals(f.getEntryPoint())) {
					out.println("         " + s.getName() + ":");
				}
				out.println((i.getAddress().equals(a) || i.contains(a) ? ">" : " ") + at(i.getAddress()) + "  " + line(i));
			}
			return;
		}
		fixed(f);
		DecompInterface ifc = new DecompInterface();
		ifc.setOptions(new DecompileOptions());   // (Ghidra's own choices: without them nothing fixed is read as fixed)
		ifc.toggleCCode(true);
		ifc.toggleSyntaxTree(true);
		ifc.setSimplificationStyle("decompile");
		ifc.openProgram(currentProgram);
		DecompileResults res = ifc.decompileFunction(f, 180, monitor);
		if (!res.decompileCompleted() || res.getCCodeMarkup() == null) {
			out.println("! Ghidra couldn't turn it into C: " + res.getErrorMessage());
			ifc.dispose();
			return;
		}
		// each line with the address of its first instruction; `>` the lines made
		// of the instruction asked about, or failing that the last line before it
		List<String> text = new ArrayList<>();
		List<Address> lows = new ArrayList<>();
		List<Boolean> here = new ArrayList<>();
		boolean inside = !a.equals(f.getEntryPoint()), any = false;
		for (ClangLine l : DecompilerUtils.toLines(res.getCCodeMarkup())) {
			Address low = null;
			boolean hit = false;
			StringBuilder t = new StringBuilder(l.getIndentString());
			for (ClangToken tok : l.getAllTokens()) {
				t.append(tok.getText());
				Address lo = tok.getMinAddress(), hi = tok.getMaxAddress();
				if (lo != null && (low == null || lo.compareTo(low) < 0)) {
					low = lo;
				}
				if (inside && lo != null && hi != null && lo.compareTo(a) <= 0 && a.compareTo(hi) <= 0) {
					hit = true;
				}
			}
			if (!t.toString().trim().isEmpty() && !t.toString().contains("WARNING: Removing unreachable block")) {
				text.add(t.toString());
				lows.add(low);
				here.add(hit);
				any = any || hit;
			}
		}
		if (inside && !any) {
			int best = -1;
			for (int k = 0; k < text.size(); k++) {
				Address low = lows.get(k);
				if (low != null && low.compareTo(a) <= 0 && (best < 0 || low.compareTo(lows.get(best)) > 0)) {
					best = k;
				}
			}
			if (best >= 0) {
				here.set(best, true);
			}
		}
		for (int k = 0; k < text.size(); k++) {
			out.println(((here.get(k) ? ">" : " ") + (lows.get(k) == null ? "        " : at(lows.get(k))) + "  " + text.get(k)).stripTrailing());
		}
		ifc.dispose();
	}

	// The Dreamcast's processor keeps a routine's addresses and big numbers
	// in the code itself, just after it, and loads them from there: read as
	// what they are, fixed, so the C says `lives` and not "what that slot holds"
	private void fixed(Function f) {
		if (!currentProgram.getLanguageID().getIdAsString().startsWith("SuperH")) {
			return;
		}
		Address low = f.getBody().getMinAddress(), high = f.getBody().getMaxAddress();
		InstructionIterator ii = listing.getInstructions(f.getBody(), true);
		while (ii.hasNext()) {
			Instruction i = ii.next();
			if (!i.getMnemonicString().startsWith("mov")) {
				continue;
			}
			for (Reference r : i.getReferencesFrom()) {
				Address to = r.getToAddress();
				if (!to.isMemoryAddress() || to.compareTo(low) < 0 || to.subtract(high) > 0x1000 || listing.getInstructionContaining(to) != null) {
					continue;
				}
				// (only what the instruction itself points at: PC and a distance)
				long pc = i.getAddress().getOffset(), dist = to.getOffset() - (pc & ~3L);
				if (dist < 0 || dist > 0x410) {
					continue;
				}
				Data d = listing.getDataContaining(to);
				if (d != null) {
					MutabilitySettingsDefinition.DEF.setChoice(d, MutabilitySettingsDefinition.CONSTANT);
				}
			}
		}
	}

	private void callers(Address a) throws Exception {
		Function f = routineOf(a);
		if (f == null) {
			return;
		}
		out.println("# " + f.getName() + "  " + at(f.getEntryPoint()));
		TreeMap<Address, String> found = new TreeMap<>();
		ReferenceIterator it = currentProgram.getReferenceManager().getReferencesTo(f.getEntryPoint());
		while (it.hasNext()) {
			Reference r = it.next();
			Address from = r.getFromAddress();
			if (!from.isMemoryAddress()) {
				continue;
			}
			Instruction i = listing.getInstructionContaining(from);
			RefType t = r.getReferenceType();
			found.put(from, place(i == null ? "kept" : t.isCall() ? "call" : t.isJump() ? "jump" : "addr", from, i));
		}
		for (String s : found.values()) {
			out.println(s);
		}
		TreeMap<Address, String> called = new TreeMap<>();
		for (Function g : f.getCalledFunctions(monitor)) {
			called.put(g.getEntryPoint(), g.getName());
		}
		for (Address g : called.keySet()) {
			out.println("calls\t" + at(g) + "\t" + called.get(g));
		}
	}

	private void uses(Address a, long length) throws Exception {
		TreeMap<String, String> found = new TreeMap<>();
		for (long k = 0; k < Math.max(length, 1); k++) {
			Address to = a.add(k);
			ReferenceIterator it = currentProgram.getReferenceManager().getReferencesTo(to);
			while (it.hasNext()) {
				Reference r = it.next();
				Address from = r.getFromAddress();
				if (!from.isMemoryAddress()) {
					continue;
				}
				Instruction i = listing.getInstructionContaining(from);
				found.put(at(from) + k, place(i == null ? "kept" : kind(r.getReferenceType()), from, i) + "\t" + Long.toHexString(k).toUpperCase());
			}
		}
		for (String s : found.values()) {
			out.println(s);
		}
	}

	private void routines() throws Exception {
		FunctionIterator it = currentProgram.getFunctionManager().getFunctions(true);
		while (it.hasNext()) {
			Function f = it.next();
			out.println(at(f.getEntryPoint()) + " " + f.getBody().getNumAddresses() + " " + f.getName());
		}
	}
}
