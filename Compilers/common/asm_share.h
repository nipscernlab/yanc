// ****************************************************************************
// asm_share -- scalars whose lives never overlap share one data word ---------
// ****************************************************************************
//
// Reads a finished .asm, works out for every instruction which variables still
// hold a value that will be read later (liveness, on the whole program), and
// gives variables that are never alive at the same time one data word: for
// each name that moves into another's word it writes "#SHARE <name> <home>"
// ahead of the code, and asmcomp gives <name> the address of <home>.
// The code itself is not touched -- every instruction keeps its own names, so
// the listing reads as written, the pc_*_mem.txt line map stays valid, and
// asmcomp still shows each variable in the waveform on its own (it follows a
// shared variable by the instructions that write it, not by its address).
// History: CHANGELOG v5.5 (C+-) and v5.6 (C++).
//
// The program is analysed as one flow graph: a RET returns to the instruction
// after every CAL in the program, and #ITRAD adds an edge from every
// instruction to the interrupt point (the interrupt is a forced jump there).
// Names that are touched through an address (arrays, _V offsets, LEA,
// indirect loads and stores) never share. A variable that is read
// before any write keeps its own initial value: it is the name its group
// keeps (<home>). On anything the pass does not understand (an unknown mnemonic, a
// jump to a label that is not there) it leaves the file untouched.
// ****************************************************************************

#ifndef ASM_SHARE_H
#define ASM_SHARE_H

// Rewrites asm_path in place. Returns the number of data words saved (0 when
// nothing could be shared or the file was left untouched), -1 on an I/O error.
int asm_share(const char *asm_path);

// 1 when name is an instruction of the assembly (the table above, held to
// isa.tsv by check_isa.py): the assembler reads such a word as the
// instruction, so neither compiler lets a user name become one.
int asm_is_mnemonic(const char *name);

// 1 when the instruction writes a data word (SET, STI, INC, ...): what asmcomp
// keeps from the word right after an INC, whose write takes the port (#203).
int asm_writes_data(const char *mn);

// ****************************************************************************
// asm_fuse -- one word where the code wrote two (#38) ------------------------
// ****************************************************************************
//
// P_LOD x followed by a commutative stack operation (S_ADD, S_MLT, S_AND,
// S_ORR, S_XOR, SF_ADD, SF_MLT) is the memory form on x: the pushed value op x
// is the acc's value op x. PSH; LOD x is P_LOD x. Neither when a label lands on
// the second line. The float sum and product of the ALU are symmetric in their two
// operands (SAPHO/ula.v orders them by exponent), so SF_ADD and F_ADD x give
// the same word. On anything the pass does not understand it leaves the file
// untouched.
//
// Run it before asm_reach. Returns how many instructions the pc map covered
// that left (the caller's instruction count drops by that much), -1 on an I/O
// error.
int asm_fuse(const char *asm_path, const char *pc_path);

// ****************************************************************************
// asm_tail -- a call that ends a function is a jump (#38) --------------------
// ****************************************************************************
//
// CAL f followed by a RET that no jump lands on (no label on it) is JMP f:
// f's own RET returns where the RET after the CAL would have, and RET leaves
// the acc as it is, so a value f returns goes through. One word, two cycles
// and one level of the call stack less. On anything the pass does not
// understand it leaves the file untouched.
//
// Run it after asm_callarg: a function a JMP reaches is no longer one that
// only calls reach, and asm_callarg leaves those alone. Returns how many
// instructions the pc map covered that left, -1 on an I/O error.
int asm_tail(const char *asm_path, const char *pc_path);

// ****************************************************************************
// asm_jnz -- JIZ x; JMP y; @x is JNZ y (#78) ---------------------------------
// ****************************************************************************
//
// The bottom of a loop that tests at the bottom, and a test whose true side is
// elsewhere, come out of the compilers as JIZ x; JMP y with x the instruction
// right after the JMP: on zero, go on at x; otherwise go to y. JNZ y does the
// same in one word. Only when the three lines follow one another, no label sits
// on the JMP (nothing jumps to it) and the JMP has no #ITRAD / #TOAQUI mark.
// The JNZ keeps the JIZ's source line in the pc map. On anything the pass does
// not understand it leaves the file untouched.
//
// Run it last among the passes that remove instructions (after asm_tail), so
// that the pairs they leave next to each other are caught too. Returns how
// many instructions the pc map covered that left, -1 on an I/O error.
int asm_jnz(const char *asm_path, const char *pc_path);

// ****************************************************************************
// asm_inc -- LOD k; ADD 1; SET k is INC k (#203) ------------------------------
// ****************************************************************************
//
// k = k + 1 comes out of the compilers as LOD k; ADD 1; SET k (P_LOD k when
// the acc is pushed first). INC k does the same in one word: k + 1 in the
// acc, and in k the cycle after. Only when the three lines follow one
// another, no label sits on the ADD or the SET, k is a name, and the
// instruction right after neither writes a data word nor names k (asmcomp's
// rule: the one write port, and the read of k on the edge that writes it);
// that instruction does not become an INC itself. The INC keeps the LOD's
// source line in the pc map. On anything the pass does not understand it
// leaves the file untouched.
//
// Run it after asm_jnz, so that the instruction after the SET is the one the
// program will run. Returns how many instructions the pc map covered that
// left, -1 on an I/O error.
int asm_inc(const char *asm_path, const char *pc_path);

// ****************************************************************************
// asm_divslot -- the SET or PSH before a division runs in its first slot (#113)
// ****************************************************************************
//
// A division only starts its divider and keeps the accumulator; QUO, REM or
// F_QUO reads the result at the end of the sequence, and the words between
// are free for any instruction that does not jump, wait on a link or divide
// (asm_div_slot, which asmcomp holds every sequence to). The compilers leave
// a SET or a PSH right before many divisions, and either one leaves the
// accumulator as it is, so it does the same one word later: `SET x; F_DIV y;
// NOP; NOP; F_QUO` becomes `F_DIV y; SET x; NOP; F_QUO`, one word and one
// cycle less. Only when the three lines follow one another with no label or
// directive among them, the SET does not write the word the division reads,
// a PSH is not before a stack form (which pops it) and no INC comes right
// before (the division would then read right after it). Each instruction
// keeps its source line in the pc map. Only the first slot is filled: what
// comes after a division reads its result. On anything the pass does not
// understand it leaves the file untouched.
//
// Run it last before asm_share, when no other pass moves an instruction any
// more: asm_unread or asm_inc could otherwise take the SET out of the
// sequence and leave it a word short. Returns how many instructions the pc
// map covered that left, -1 on an I/O error.
int asm_divslot(const char *asm_path, const char *pc_path);

// ****************************************************************************
// asm_reach -- code no path gets to is not in the program, nor its hardware --
// ****************************************************************************
//
// asmcomp builds an operator for every opcode the .asm holds, so a function
// nobody calls (or a library header's inline function) would still pay for
// its divider. This pass walks the program from where the PC can start --
// address 0, the #ITRAD interrupt point, the #TOAQUI mark and @fim -- along
// fall-through, JMP, both ways of JIZ and JNZ, and CAL (then the instruction after
// it), and drops every instruction it never reaches, and every #array /
// #arrays that only those used. The ISA has no indirect jump, so the walk is
// exact: C++'s function pointers and virtual calls are chains of direct CALs.
//
// A front end may put straight-line code that exists only for some routines
// between "#IFLIVE <label> [<label> ...]" and "#ENDLIVE" (cppcomp's heap
// set-up in main, for malloc; its recursion stack, for the recursive
// functions): the block stays only if one of the labels is reached. The
// marker lines always leave the file.
//
// A JMP, JIZ or JNZ to an unconditional JMP first goes straight to where that one
// goes. A JMP whose target is the instruction that follows it anyway (a break
// at the end of a loop body, an if whose else is empty) leaves too. Neither
// goes through or drops a JMP that #ITRAD or #TOAQUI marks.
//
// pc_path (pc_<proc>_mem.txt, one line per instruction of the program part,
// may be NULL) loses the lines of the dropped instructions in lockstep. A
// label that a kept jump needs moves to the next kept instruction. On anything
// the pass does not understand the code stays whole (only the markers leave).
//
// keep_lines (asmcomp, on a hand-written .asm, #175): a line that leaves
// becomes an empty line, so the lines that stay keep their numbers and an
// error message points at the line the user wrote. The compilers pass 0.
//
// Run it BEFORE asm_share, so dead code does not take part in the liveness.
// Returns how many dropped instructions the pc map covered (the caller's
// instruction count drops by that much), -1 on an I/O error.
int asm_reach(const char *asm_path, const char *pc_path, int keep_lines);

// ****************************************************************************
// asm_unread -- a variable written and never read is not in the program ------
// ****************************************************************************
//
// A scalar that some SET or SET_P writes and no instruction reads leaves the
// program: its SETs go (their labels move to the next instruction), a SET_P
// becomes the POP it also is, and with no instruction naming it the variable
// is not in the processor, its memory or the waveform either. A name an
// address touches (an array, a _V offset, LEA, an indirect load or store) or
// a directive names is read. The two halves of a comp, x and x_i, go together
// or not at all: asmcomp joins them into comp_x for the waveform. On anything
// the pass does not understand it leaves the file untouched. keep (may be
// NULL) names the variables the user asked to keep anyway, for the waveform
// (cmmcomp's #WAVE): a name it returns nonzero for counts as read.
//
// Run it after asm_reach and before asm_share. pc_path (pc_<proc>_mem.txt,
// may be NULL) loses the lines of the dropped SETs in lockstep. gone (may be
// NULL) is called with the name of each variable that left, a comp by its
// real half. Returns how many dropped instructions the pc map covered (the
// caller's instruction count drops by that much), -1 on an I/O error.
int asm_unread(const char *asm_path, const char *pc_path, void (*gone)(const char *name),
               int (*keep)(const char *name));

// ****************************************************************************
// asm_callarg -- no argument for a function that never reads it --------------
// ****************************************************************************
//
// A function whose first instruction writes the acc without reading it (LOD,
// a load from memory, ...) never sees the argument its caller left in the
// acc: once asm_unread has taken out the SET of a parameter nothing reads, the
// instructions before each CAL of that function that change only the acc
// compute a value nobody uses, and they leave (their labels move to the next
// instruction). Only for a function no JMP, JIZ or JNZ reaches and nothing runs
// into from the instruction above it. An instruction with any other effect (a
// push, a pop, I/O, a call, a link, a divider) stays, and so does everything
// before it. On a #ITRAD, or on anything the pass does not understand, it
// leaves the file untouched.
//
// The same pass drops a value nobody reads anywhere: the instructions that
// change only the acc, right before one that writes the acc without reading
// it. asm_unread leaves them when it takes out the SET they fed
// (`LOD 1000.0; SET pf; LOD 3` becomes `LOD 1000.0; LOD 3`).
//
// Run it after asm_unread. pc_path (may be NULL) loses the lines of the
// dropped instructions. Returns how many dropped instructions the pc map
// covered, -1 on an I/O error.
int asm_callarg(const char *asm_path, const char *pc_path);

// ****************************************************************************
// asm_divk -- a division by a constant, or the product by its reciprocal ----
// ****************************************************************************
//
// cmmcomp emits a float division by a literal that is not a power of two in
// both forms: the division between #DIVK and #MULK, the product by the
// reciprocal between #MULK and #ENDK. The product is one word and needs no
// divider, but rounds the reciprocal: it is kept only when no float division
// outside the blocks (by a variable, of a comp, in a library routine) puts
// the divider in the processor anyway (Luciano, 2026-10-31, issue #69).
// The markers leave; pc_path loses the lines of the dropped instructions.
// Run it after asm_reach (code no path reaches needs no divider) and before
// asm_divseq. Returns how many dropped instructions the pc map covered, -1
// on an I/O error.
int asm_divk(const char *asm_path, const char *pc_path);

// ****************************************************************************
// asm_divseq -- a division takes as many words as its divider has stages -----
// ****************************************************************************
//
// The dividers (SAPHO/ula.v) are cut by registers into STG stages: the
// result of a division started at cycle t is at the end of the array at
// t+STG-1, while the ALU executes the division's last word. So every DIV /
// S_DIV becomes `DIV x; NOP; NOP; NOP; QUO` (ula_idiv, 5 stages), MOD / S_MOD
// `...; REM` and F_DIV / SF_DIV `F_DIV x; NOP; NOP; F_QUO` (ula_fdiv, 4
// stages), or with a NOP more in a program that also has DIV or MOD, whose
// F_DIV shares the integer array (ula_div_sh, 5 stages, #151). QUO, REM and
// F_QUO have their own opcodes and no operand; the division only starts the
// divider and keeps the accumulator, so the read is what writes the result
// (#113), and asm_divslot later moves a SET or a PSH into the first slot. A
// division already followed by its slots (asm_div_slot) and its read is left
// alone. Labels stay on the line they were on, so a jump still lands on the
// division, never inside the sequence.
//
// pc_path (pc_<proc>_mem.txt, may be NULL) repeats a division's source line
// for its new words. Run it after asm_reach (dead code needs no
// sequence) and before asm_share. Returns how many words were added inside
// the part of the program the pc map covers (the caller's instruction count
// grows by that much), -1 on an I/O error.
int asm_divseq(const char *asm_path, const char *pc_path);

// The words of a division: the STG of its divider in SAPHO/ula.v (IDIV_STG,
// FDIV_ALONE); Scripts/check_isa.py fails when the two disagree (#185). A
// program with an integer division (DIV, S_DIV, MOD, S_MOD) and a float one
// (F_DIV, SF_DIV) has one array for both, and its F_DIV takes the integer's
// words (#151): asm_div_program says which program the words are for.
#define ASM_DIV_WORDS_INT 5                       // DIV / MOD
#define ASM_DIV_WORDS_FLT 4                       // F_DIV, on its own array

const char *asm_div_read (const char *mn);        // QUO / REM / F_QUO, NULL if mn is no division
int         asm_div_kind (const char *mn);        // 1 an integer division, 2 a float one, 0 neither
void        asm_div_program(int has_int, int has_flt);   // what the program divides (default: no sharing)
int         asm_div_words(const char *mn);        // its words in that program, 0 if mn is no division
int         asm_div_slot (const char *mn);        // 1 if mn may stand between a division and its read

// ****************************************************************************
// asm_normnop -- a NOP between a normalised operation and a JIZ/JNZ/LDI/ILI --
// ****************************************************************************
//
// JIZ and JNZ (the jump decision) and LDI/ILI (the read index) take the ALU output of
// the instruction right before them, and read it before the float normaliser
// (SAPHO/ula.v, out_fast): the normaliser is the longest path, and leaving it
// out of the jump and of the read address raises the clock. So a JIZ, JNZ,
// LDI or ILI right after an operation whose ALU result goes through the normaliser
// (asm_is_norm) gets a NOP in between: the NOP's ALU output is the
// accumulator, the normalised result. A label on that line stays there: a
// jump to it comes from a jump, never from the normalised operation.
//
// asmcomp runs it on the .asm it assembles (the compilers' and, on its work
// copy, hand-written ones), before its first pass. It adds no NOP to a file it
// already padded, so a second run leaves the file as it is. pc_path (pc_<proc>_mem.txt, may be
// NULL or missing) repeats the reader's source line for the new word. Returns
// how many NOPs went into the part of the program the map covers (the
// compiler's code, not the assembly macros it appends; all of them when there
// is no map), the count prog_log.txt's num_ins grows by, -1 on an I/O error.
// The .asm is rewritten only when a NOP went in.
int asm_normnop(const char *asm_path, const char *pc_path);
// asm_mltslot -- with #PIPELN option 2 the slot after an MLT (#237), with
// option 4 the slot after a normalised float operation (#240): the SET, SET_V
// or PSH before it when safe, a NOP otherwise. Run it once, before
// asm_normnop: a second run would take its own NOPs for new slots, so the
// compilers run it last in asm_passes and asmcomp only on the work copy of a
// hand-written .asm. Returns the instructions added, counted as asm_normnop
// counts them, -1 on an I/O error.
int asm_mltslot(const char *asm_path, const char *pc_path);
int asm_is_norm(const char *mn);                  // its ALU result goes through the normaliser

// ****************************************************************************
// asm_depth -- each stack as deep as the program goes, not a fixed 128 -------
// ****************************************************************************
//
// Works out from the .asm how deep the data stack (#NDSTAC) and the return-
// address stack (#SDEPTH, one word per CAL) get. A routine is the code a CAL
// target reaches until its RETs, plus address 0 and the #ITRAD point. Each is
// walked once, after the routines it calls: the data-stack depth must be the
// same on every path into an instruction (isa.tsv's stack column: push / pop),
// a callee's net effect is its depth at RET (negative: it pops its
// arguments), and a call adds the callee's peak to the caller's depth there.
// A #PRACA pulse empties both stacks (core.v, #188), so the code after the
// #ITRAD point starts from nothing and each stack is as deep as the deeper of
// the two paths. Each depth written is the peak, at least 1: the
// simulation's overflow flag rises only when a push finds the stack full
// (#145).
//
// *itr_held (when not NULL) tells whether the stacks are empty right before
// the #ITRAD point on the paths of the program that reach it: 0 they are (or
// no path reaches it), N > 0 the data stack holds N words there, -1 it is
// inside a routine a CAL enters (the call stack holds its return address).
// asmcomp refuses the program unless it is 0: the pulse would drop those
// words.
//
// asmcomp calls it for a stack the .asm does not declare (#SDEPTH / #NDSTAC
// left out, in any front end or by hand); a declared depth stays. Recursion,
// an unknown instruction, or two paths that disagree on the depth: no depth,
// *why_out (when not NULL) says why, in the language chosen, and asmcomp
// keeps its default (128) with a warning.
// Returns 1 with *sdepth / *ddepth set, 0 when they could not be worked out
// (both 0), -1 on an I/O error.
int asm_depth(const char *asm_path, int *sdepth, int *ddepth, int *itr_held, const char **why_out);

// ****************************************************************************
// asm_passes -- the passes a compiler runs on its .asm, in their one order ----
// ****************************************************************************
//
// cmmcomp and cppcomp both run, after their code generation: asm_fuse,
// asm_reach, asm_divk, asm_divseq, asm_unread, asm_callarg, asm_reach again,
// asm_tail, asm_jnz, asm_inc, asm_divslot, asm_share and asm_mltslot, each with the order
// its own comment above asks for. asm_reach runs again after asm_callarg: a
// block whose store asm_unread took out and whose value asm_callarg then
// dropped is empty, and the jump over it goes to the instruction right after
// it (the default of a switch, in cmm_names). `which`
// picks the optional ones, ASM_P_FUSE, ASM_P_DIVK and ASM_P_TAIL (cppcomp
// does its own fusion in its peephole, and keeps every division as written
// and every call a call); the others always run. gone and keep go to
// asm_unread (NULL for none). Returns how many instructions the pc map lost,
// net (asm_divseq and asm_mltslot add words): what the caller takes off its count.
enum { ASM_P_FUSE = 1, ASM_P_DIVK = 2, ASM_P_TAIL = 4 };
int asm_passes(const char *asm_path, const char *pc_path, int which,
               void (*gone)(const char *name), int (*keep)(const char *name));

#endif
