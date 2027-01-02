# The dedicated circuit of a program, `leancomp` (#266)

SAPHO builds only the hardware a program uses, but it stays a processor: it
fetches and decodes one instruction a cycle and passes every value through
the accumulator. With the program fixed, a circuit that does the same on
the ports needs none of that. `leancomp` writes that circuit from the
processor `asmcomp` generated; `yanc --lean` runs it.

Asked by Luciano on 2026-12-28. What is a fact read in the code, what was
measured and what is deduced is marked as such.

## The experiment that came first (2026-12-28)

Two programs, each built as the SAPHO `yanc` generates and as a circuit
written by hand from its assembly: `fir8`, an 8-tap integer FIR of 16 bits
written for the experiment, and `proc_sim`, the float filter of
`Compilers/CMMComp/Tests/proc_sim` (23 bits). The same random inputs went to
both, and the outputs were compared line by line under Icarus: 5,000 outputs
for `fir8` and 8,000 for `proc_sim`, equal. The hand-made `proc_sim` used the
float units of `SAPHO/ula.sv` as they are. The hand-made `proc_sim` is
in `Scripts/lean/handmade/`, and the two hand-made `fir8` are there in commit
aa062364; nothing builds or checks them.

Measured: Quartus Prime Lite 25.1, Cyclone V 5CSEMA5F31C6, a 10 ns clock
asked, HIGH PERFORMANCE EFFORT, seeds 1 to 3, the mean of the three (the
method of `Scripts/hw/fmax.sh`).

| circuit | ALMs | Fmax, MHz | block memory bits | cycles per output | time per output |
|---|---|---|---|---|---|
| `fir8`, SAPHO | 197 | 85.0 | 352 | 161 | 1.89 us |
| `fir8`, by hand, one multiplier | 77 | 126.8 | 0 | 10 | 79 ns |
| `fir8`, by hand, all in parallel | 81 | 473.3 | 0 | 2 | 4.2 ns |
| `proc_sim`, SAPHO | 572 | 65.1 | 12,397 | 37.2 | 571 ns |
| `proc_sim`, by hand, one float multiplier and adder | 440 | 69.6 | 11,776 | 17.8 | 257 ns |

The integer program lost 61 % of its ALMs and ran 24 times as many samples
a second. The float one lost 23 % and ran 2.2 times as many: there the float
multiplier, adder and normaliser are most of the logic either way (Yosys
0.66, LUT4, `-noshare`: 1,320 of the SAPHO's 1,537).

What the hand-made circuits did, in the order of what it gained: no fetch
and no decode; the delay line (`r7 = r6; ...; r1 = xl`, and the shift loop
of `fir8`) as a circular buffer; the coefficients as constants at the
operator; operations chained in one cycle.

## Decisions (Luciano, 2026-12-28)

1. **A deterministic tool, as the compilers are.** The same program gives
   the same circuit, and the regression holds it. No model runs at compile
   time: a result that changed from one run to the next would need its own
   proof each time.
2. **Same values, same order.** Each output port receives the same values in
   the same order, and each input port is read the same number of times in
   the same order. The cycles between them change. Equality cycle by cycle
   was set aside: it removes area and almost no time.
3. **One file.** `<name>_lean.sv` needs nothing else: no `SAPHO/` folder and
   no `.mif`. The initial contents of the arrays and the variables are in
   it, and so is whatever it uses of `SAPHO/ula.sv`.
4. **Verilog first, VHDL by a separate tool.** The generator writes Verilog
   in a small fixed subset; a second tool, which only has to read that
   subset, turns the file into VHDL. That tool is `vhdlcomp`
   ([vhdl.md](vhdl.md), #275), and it reads the copy of `ula.sv` too.
5. **The processor is still generated.** It is the reference the circuit is
   checked against, and what `leancomp` reads.

## How it works

`leancomp <folder>/<name>.sv` reads the parameters of the generated top, the
two memory images and `data_map.txt`, a file `asmcomp` now writes beside
them with what the memory images do not say:

- `array <first word> <words> <name>`, one per array: an array's last word
  is not marked in the data memory;
- `pointer <instruction>`, one per instruction that reaches the memory
  through a number for a base (`LDI 0`, how a pointer is dereferenced):
  `STI 0` on a pointer is the same word as `STI g` on an array `g` at
  address 0. Found the hard way: five C++ tests gave wrong outputs before
  this line existed;
- `base <instruction> <first word>`, one per instruction with a constant
  offset (`LDI_V x 3`): the compiler walks an array with an index from -3
  up to 0 and a base past the array's last word, which is the first word of
  the next array. Also found by a wrong output (`cmm_cov_misc`);
- `taken <word>`, one per data word whose address the program takes
  (`LEA`).

What each instruction does is `Scripts/iss/sapho_iss.c`'s reading of
`Compilers/common/isa.tsv`.

1. **Blocks.** The instruction memory is cut at the jumps, the calls and
   their targets, from the instructions the program reaches.
2. **A block run symbolically.** The accumulator, the data stack and the
   variables become a graph of operations. A load, a store, a push and a pop
   leave nothing in the circuit: only the operations, and the block's
   effects (a variable's last value, an array word written, an input read,
   an output) and its jump. Constants fold; a data word no instruction
   writes is a constant.
3. **Steps.** Each operation gets a step of its block. Operations chain in
   one step while their delay, on a rough scale in adders of the word, fits
   `--chain` (6 by default, 5 with `#CKSTEP`: [counted-step.md](counted-step.md),
   section 3). An array has one read and one write a step, the
   multiplier one product a step, and inputs and outputs keep their order,
   one a step. A value read in a later step gets a register, and those
   registers are shared (each is free after its last reader).
4. **The Verilog.** One state per step. A scalar the program writes and
   reads is a register; an array is a memory of its own, read with no
   register up to `--async` words (32 by default) and with one above; the
   data stack exists only in a program whose blocks leave something on it,
   and the return stack, which holds the state to come back to, only in one
   with calls.

**Pointers.** In a program with a `pointer` line, every word whose address
is taken, and the whole array around it, stays in one memory with the
processor's addresses (`p_mem`), where a pointer is an index. C++ objects
and references and the frames of a recursive function live there; the
variables and arrays no pointer reaches are registers and memories of
their own, as in a program without pointers.

**The muxes by state** (a memory's address, the operands of the
multiplier and of the float unit) are an OR of one term a state,
`({w{st == S}} & value)`, the form of SAPHO's own muxes
([README.md](README.md)): a state with no term gives 0, so no input is left
at don't care, and the test of a state is shared by every mux that has it.
Past a dozen terms the OR is cut into wires of a dozen each: one expression
of thousands of terms, or of tests one inside the other, was more than
Icarus would parse on a program of 3,600 states (`cmm_cov_lib`). They were
first trees of `(st < K) ? ... : ...`, which Yosys mapped badly: with the
OR, `proc_sim` went from 1,212 to 788 ALUTs and `cmm_cov_misc` from 4,509
to 2,984, and `cmm_arr_stat`, a small one, from 750 to 859 (Yosys 0.66,
`synth_intel_alm`, 2026-12-28). The fits of the table below were made with
the trees.

**The float operations and the divisions** go to one instance of SAPHO's
arithmetic unit, `ula`, with only their parameters set, copied into the
file with every module renamed `<name>_lean_<module>` (so the file can sit
in a project beside a SAPHO processor). The unit takes one operation a
step, and a division takes the steps its divider has stages. The results
are the processor's bit for bit because the circuit is the same.

**The links and the bursts.** A step that waits has nothing else in it: no
value is computed there and no division is on its way through it, because
the state stays for a number of clocks nobody knows. `TOM k` offers its
word in one step (a register holds it, T flips) and waits in the next until
the partner's C follows; `CAD k` waits until the partner's T differs and
takes the word. The partner's bit comes through two flip-flops unless the
link is `#LKSYNC`, as in `core.sv`. A burst (`BOT`, `BIN`, `TMB`, `CDB`)
loads a pointer and a count in one step and runs in a step of its own: a
word a clock to or from the port, or, on a link, the protocol of
`burst.md` section 11 (each word by T with the last-word bit; on a `_sync`
link the words after the first a clock each with the valid bit; the reader
stops at its count or at the writer's last word). The array of a burst has
to be one the program names: its address a constant.

**The delay line as a circular buffer.** A loop that shifts an array whole
by one word costs a clock a word, and it is what the hand-made `fir8` did
not have. `leancomp` looks for it: one block that jumps back to itself and
does nothing but `x[i] = x[j]` and the update of its variable. It does not
match a shape of code: it RUNS the block, from the constant the variable
has on the way in (the same from every block that leads there), and the
loop has to do exactly `x[n-1] = x[n-2]`, ..., `x[1] = x[0]` (or the other
way round) and leave. Then every access to the array, anywhere in the
program, adds a base register to its index, and the loop becomes one step:
the base moves, and the loop's variable gets the value the loop left in it.

Three conditions keep it the same program. The array's size is a power of
two, so that the index wraps by losing its top bits. No burst walks the
array. And the word the shift does not fill: in the program `x[0]` still
holds the old first word, in the circular buffer it holds the old last
one, so the block that follows the loop has to write that word before it
reads the array (an FIR does: `x[0] = in(0)`). Anything else and the array
stays as the program has it; `--no-rotate` turns the search off.

Measured on `Scripts/lean/fir8` (2026-12-28, Icarus): 12 clocks a sample
with the circular buffer, 18 without, 161 on the processor; the hand-made
circuit took 10. `Scripts/lean/lean_fir.sh` holds it: the circuit's 332
outputs in 4000 clocks are those of `ref.py`, which computes the filter in
Python, and the processor's with the buffer and with `--no-rotate`.

In the smallest circuit the operands' muxes are another form
([below](#the-smallest-circuit---leansize)).

**The bits a variable needs.** A variable that only holds 0 to 255 gets a
register of 8 bits, read with zeros above, and the adders and comparators
it feeds lose in synthesis the bits that are always 0. The range of each
variable is worked out by running the blocks on intervals until nothing
changes: the operations of a block give each value its interval, a jump on
a comparison narrows the variable on each way out (`k < 256` on the way
that stays in the loop), a variable that still grows after 8,192 changes
gets the whole word, and a reset is taken to find the registers with any
value they ever had. Since 2026-12-31 a range with negative values narrows a
register too, with its top bit as the sign, and so do an array's words, the
multiplier's operands and the registers of the values that cross a step. What
nobody reads narrows as well: a word of which only the low bits reach something
keeps those. The words the compiler made two variables share (`#SHARE`) are
taken apart, a register for each life, so that a short one does not take the
width of a long one. `--no-narrow` turns it all off. The first form measured
with Yosys 0.66 (`synth_intel_alm`, Cyclone V cells,
2026-12-28): `fir8` 162 to 122 ALUTs; the 85-classes program below 1,975
to 1,891, where 3 of its 13 variables narrow.

## The smallest circuit, `--lean=size`

Asked for by Luciano on 2026-12-31, after LASP translated one of its programs by
a script into a circuit much smaller than `--lean`'s: every value of the program
is `base + A x B`, one a clock, in a pipeline of nine stages. The script fits
that program and refuses others; `--lean=size` takes from it what holds for any
program, and nothing in it knows the program.

What it does beyond the steps above:

- **One adder.** A sum or a subtraction of 16 bits or more goes to one adder,
  one a step. Nothing may go from the adder to the multiplier, to the arithmetic
  unit or to the adder again in one step: the wires would make a loop.
- **`base + A x B`.** Where the program has a product, a word shifted by a
  constant and then added is a product by a power of two, and subtracted, by its
  negative, while the operands fit the 27 bits of one DSP block.
- **Memories read through a register,** and `ramstyle = "MLAB, no_rw_check"` on
  those of up to 64 words. Quartus Pro left the arrays read with no register as
  flip-flops on Agilex 5 ("uninferred due to asynchronous read logic"), which
  Yosys's count for a Cyclone V does not show. A write is never in the step of a
  read's address, so what a memory gives for the word it is writing is not used.
- **Muxes with no zero.** An operand is read only in its states, so in the others
  its value does not matter; the states that give the same word are one entry.
- **One wire for one operation:** two states that compute the same words from the
  same registers share it.
- **Fewer states:** a block that only gives constants is done by the blocks that
  go to it. A state goes to the next one unless it says another.

Measured on `Scripts/lean/weights` with Quartus Pro 26.3 on the Agilex 5
A5ED065AB32AE1VR0, asked for 480 MHz, one seed (2026-12-31). Each has 1 DSP block:

| Circuit | ALMs | Registers | Block RAMs | Meets 480 MHz |
|---|---|---|---|---|
| the script's | 495 to 501 (three seeds) | 849 to 873 | 0 | yes |
| `--lean=size` | 433 | 273 | 1 | no |
| the same, the coefficients in logic | 550 | 310 | 0 | no |
| `--lean=size`, `#CKSTEP 5` | 474 | 331 | 1 | yes |
| the same, the coefficients in logic | 597 | 346 | 0 | yes |

The script keeps the table of coefficients in logic, so the rows with no block
RAM are the ones to compare with it. It also starts an operation every clock, and
`#CKSTEP 5` one every five: the script's circuit is the faster of the two.

`Scripts/lean/lean_area.sh`, which CI runs, holds the size of this program's
circuits: the LUTs and flip-flops Yosys counts may only go down. The limits are
for one build of Yosys, YoWASP's 0.66: MSYS2's, of the same version, counts about
7% otherwise for the same file (2026-12-31).

## What it assumes

- **An array index stays inside its array.** The processor has one data
  memory, so an index past the end of an array reaches the next variable.
  Here each array is its own memory, and such an index reads or writes
  something else.
- **A pointer stays inside the object whose address was taken.** A pointer
  moved from an array into a variable whose address nobody took would
  reach, here, a word of `p_mem` nothing else reads.

## What it refuses

With a message: the interrupt (`#ITRAD`, `#PRACA`), a processor built with
`#PIPELN` (its program has slots, instructions that run before the result of the
one ahead of them), a division
whose result is read in another block than the one that starts it, and a
burst whose array address is not a constant.

`#CKSTEP` it takes: the circuit steps once every `n` clocks, as the processor
does ([counted-step.md](counted-step.md), section 3). `#PIPELN` in a C± or C++
source is no obstacle since 2026-12-30: `yanc --lean` compiles the program
without it (`--no-pipeln`) for the circuit, and then writes the processor again
as asked. `lean_all.sh` builds the processor alone, so it still counts the
programs with `#PIPELN` as left out.

## The check

`Scripts/lean/lean_check.sh <folder>/<name>.sv` builds the circuit and runs
both sides on the program's own files: the processor's side is
`sapho_iss -d`, which gives the `output_N.txt` the processor's testbench
gives (#226); the circuit's side is `<name>_lean.sv` under Icarus with the
`<name>_lean_tb.sv` that `leancomp` writes, for the same number of clocks.
Each output file must agree line by line as far as the shorter goes, and
the circuit's must not be the shorter one unless it halted.

`Scripts/lean/lean_all.sh` does it for every test program, or for the ones
named, and with `-z` for their smallest circuits. Measured on 2026-12-31, each
with `--lean=speed` and with `--lean=size`, on the 263 programs of
`Compilers/CMMComp/Tests` and `Compilers/CPPComp/Tests` that have a source of
their name: in both, 253 circuits write their processor's outputs, none differs, and
10 are left out: 6 with the interrupt (`cmm_itr`, `ProcDTW`, `ZeroCross`,
`sapho_all`, `sapho_all_a`, `sapho_all_b`) and 4 with `#PIPELN` (`cmm_pipe1`,
`cmm_pipe2`, `cmm_pipe4`, `cmm_ckstep`): the suite gives leancomp the
processor as it is, and `yanc --lean` takes them. The count of 2026-12-28 (246) took an empty output
file for an equal one and left out the three programs of LINKB, whose link
bursts the simulator did not run then. Some of the 253 write nothing
on a port (`Sqrt`, `test50`), and a reader of a link has no `cade_k.txt` in
its folder: for those the check says nothing. None of the 263 has a loop
that shifts an array, so the circular buffer is exercised by
`Scripts/lean/fir8` alone; what the suite shows of it is that it takes
nothing it should not. Words past 32 bits (2026-12-31): `cmm_nubits40`,
`cmm_nubits64`, `test120` (33 bits) and `test121` (63) are in the regression's
list, and nine integer programs of the suite widened to 40 and 64 bits and 20
random integer programs of 33, 40, 48, 63 and 64 bits also gave their
processors' outputs. The whole suite takes about 20
minutes on the lab machine, so `Scripts/regress.sh` runs the programs
of `Scripts/lean/regress_list.txt`, and the whole suite is for a change to
`leancomp` or to `data_map.txt`.

When this was written the simulator had no `TMB` and no `CDB` (it has them
since 2026-12-30, with a partner that offers a word per handshake), so the
link bursts are checked against the processors themselves: `Scripts/lean/lean_linkb.sh` runs the
LINKB project (`lkb_w` writes to `lkb_rs` on its clock and to `lkb_ra` on
another) eight times under Icarus, with each of the three as SAPHO or as
its dedicated circuit, and the two output files must be the all-SAPHO
run's. Measured on 2026-12-28: the seven mixes give the processors' 24 and
26 lines, also with every memory registered (`--async 0`) and with no
chaining (`--chain 1`). `TOM`, `CAD`, `BOT` and `BIN` go through
`lean_check.sh` as the rest (the simulator has them), a reader with a
`cade_k.txt` written for the run.

Three of the errors the suite found were wrong outputs, not refusals: the
pointer taken for an array at address 0, the index from -n up taken for the
next array, and the pointer memory with no write port. Each is a line of
`data_map.txt` or a rule above now.

## The generated circuits, fitted (2026-12-28)

The same method as the experiment (Quartus Prime Lite 25.1, Cyclone V
5CSEMA5F31C6, a 10 ns clock asked, HIGH PERFORMANCE EFFORT). `fir8` and
`proc_sim` are the mean of seeds 1 to 3, the rest one fit, seed 1. The
clocks are counted under Icarus on the program's own run; the processors'
`fir8` and `proc_sim` rows are the experiment's.

| program | circuit | ALMs | registers | Fmax, MHz | clocks | time |
|---|---|---|---|---|---|---|
| `fir8` | SAPHO | 197 | 99 | 85.0 | 161 a sample | 1.89 us |
| | by hand, one multiplier | 77 | 147 | 126.8 | 10 | 79 ns |
| | `leancomp` | 96 | 176 | 127.8 | 12 | 94 ns |
| | `leancomp --no-rotate` | 99 | 180 | 115.6 | 18 | 156 ns |
| | `leancomp --chain 3` | 60 | 73 | 141.2 | not counted | |
| `proc_sim` | SAPHO | 572 | 274 | 65.1 | 37.4 an output | 575 ns |
| | by hand | 440 | 345 | 69.6 | 17.8 | 257 ns |
| | `leancomp` | 555 | 307 | 60.6 | 18.0 | 297 ns |
| `cmm_cov_misc` (floats and integers, 148 states) | SAPHO | 1,034 | 429 | 62.7 | 836 the run | 13.3 us |
| | `leancomp` | 2,503 | 623 | 40.9 | 261 | 6.4 us |
| `test89` (C++, pointers, a recursive function) | SAPHO | 760 | 1,051 | 95.1 | 7,981 the run | 83.9 us |
| | `leancomp` | 4,704 | 4,834 | 115.6 | 1,429 | 12.4 us |

`--chain 3` and `--chain 10` gave `proc_sim` the circuit of the default, and
`--chain 10` gave `fir8` the default's too (the same ALMs, registers and
Fmax, seed 1).

**What this says.** A small program built around a loop over an array comes
out smaller and faster than its processor: `fir8` has half the ALMs and 20
times the samples a second. A float program of one loop (`proc_sim`) comes
out the processor's size and about twice as fast: the float unit is most of
either. **A longer program comes out larger than its processor:** 2.4
times the ALMs for `cmm_cov_misc`, 6.2 times for `test89`, for 2.1 and 6.8
times the speed.

Where the area goes, read in the synthesis reports:

- **`test89`: the stacks are registers.** Of its 4,834 registers, 4,096 are
  the data stack (128 words of 32 bits, the depth of a program whose depth
  cannot be worked out) and 640 the return stack. A block writes several
  stack words in one step and reads another, so Quartus cannot make them a
  memory. The processor keeps its data stack in a block of memory from 32
  words on.
- **`cmm_cov_misc`: the muxes.** The circuit's own logic is 2,727 ALUTs
  beside 726 for the float unit; the whole processor is 1,231. Every
  variable is a register and every constant a literal, so each operand of
  the float unit and of the multiplier is a mux with an input per step that
  uses it, 32 bits wide. In the processor the data memory is that mux: a
  variable or a constant is a word of a block of memory, and the operand
  has two sources. The hand-made `proc_sim` kept that: its values lived in
  a small memory and three registers. That the muxes are where the 2,727
  go is read from the circuit, not measured apart.

So the dedicated circuit, as it is, pays for a short program whose time
is in a loop, and costs area on a long one. `leancomp` does not say which
kind a program is; the numbers it prints (states, register bits) are the
only hint.

## The comparison `leancomp` ends with (Luciano, 2026-12-28)

Since the circuit is not always the better one, `yanc --lean` has to give
the numbers before and after and say whether it was worth it. `leancomp`
prints, for the processor and for the circuit: the program (instructions
in memory, states in logic), the data, the arithmetic, the clocks and the
logic, and a verdict.

- **The clocks are an estimate.** The processor takes one an instruction,
  the circuit one a step; a block counts ten times for each loop it is in,
  since nobody knows there how many turns a loop takes. Against the runs
  measured: `fir8` 12.4 estimated and 13.4 measured, `proc_sim` 2.1 and
  2.1, `cmm_cov_misc` 3.2 and 3.2, `test89` 5.2 and 5.6, `cmm_arr_stat` 4.5
  and 4.8, `for_loop` 6.3 and 4.6.
- **The logic is measured with Yosys** when it is on the PATH (it is not
  part of YANC's installation; `install.sh` offers it): `synth_intel_alm`
  on the processor, its two memories left out as black boxes, and on the
  circuit, and the ALUTs and flip-flops of each. Against the Quartus fits
  above, as the circuit's logic over the processor's: `fir8` 0.4 in Yosys
  and 0.49 fitted, `proc_sim` 1.3 and 0.97, `cmm_cov_misc` 2.3 and 2.4,
  `test89` 15 and 6.2. The order is the same and the numbers are not, which
  is why the text ends by sending the user to their synthesis tool.
- **The verdict** reads those two: no more than 1.1 times the logic and at
  least 1.5 times the speed is "worth it"; larger, and faster by at least
  as much, "it trades area for speed"; no larger and little faster,
  "little to gain"; the rest, "not worth it", which names `yanc --single`.
  Without Yosys it is a guess, said as one: a circuit of up to 32 states
  and 24 operations "should be worth it". That rule comes from the six
  programs above and no more.
- A program that reads its inputs or a link inside a loop gets a line saying
  that the speed may be the data's, as it is for the 85 classes below.

## The processor in one file, `yanc --single` (Luciano, 2026-12-28)

Asked for as what is left when the dedicated circuit is not worth it: one
file with no dependency, to use in any project. `leancomp --single` writes
`<name>_single.sv` from the top `asmcomp` generated and the five files of
`SAPHO/`: every module renamed `<name>_single_<module>`, the conditionals
on `__ICARUS__`, `YANC_TRACE` and `YANC_SIM_VIS` taken as not defined (what
only the waveform needs reads files of the simulation), and in `mem_instr`
and `mem_data` the block that reads the `.mif` replaced by an initial block
with the words. Nothing is optimized: it is the same processor. A dedicated
circuit with float carries its copy of `ula.sv` the same way.

Checked as the dedicated circuit is (`lean_check.sh --single`,
`lean_all.sh -s`), and since it is the same processor the two sides must
write the same number of lines: the 259 test programs do (2026-12-30).

## A real program: the 85 classes (LASP, 2026-12-28)

Luciano asked for the program the LASP firmware session wrote, which reads
ADC windows through a burst on a link and builds a table of 85 classes
(`classes85_continuo.cmm`, phase 87 of the energy reconstruction; 283
instructions, 20-bit words, integers only, no multiplier). It is not in this
repository.

- **It works.** With the phase's own Verilator testbench, which rebuilds
  the table in 64-bit integers and feeds the link through the phase's
  `janela.v`, the processor and the dedicated circuit both give 0 classes
  wrong of 3,564, 16,128 requests and no wrong sample (4 orbits a channel,
  mode 0, seed 1). Clocks for the table: 11,854,293 and 4,097,305.
- **The speed is of no use there.** Each request waits for its window to
  come round in the orbit, and the processor already answers in less than
  an orbit (deduced from the program, not measured).
- **The area is against it.** Quartus Lite 23.1, Cyclone V 5CSEMA5F31C6,
  both clocks at 40 MHz, seeds 1 to 3, with `janela.v`: the processor 234,
  237 and 236 ALMs (189 registers), the dedicated circuit 1,032, 1,040 and
  1,034 (1,174 registers), 4.4 times. That was before the registers were
  narrowed; with every array in a block of memory (`--async 0`) and the
  narrowing, Yosys counts 15 % fewer ALUTs and 59 % fewer registers than
  before, not fitted.

What the literature says of it (read by a search of 2026-12-28; the
numbers are the papers'):

- LegUp (Canis et al., FPGA 2011): the hardware it generates is larger than
  its MIPS soft processor in 9 of 13 programs, 28 % in the geometric mean.
- Hadjis et al., "Impact of FPGA architecture on resource sharing in
  high-level synthesis", FPGA 2012: an adder shared by two operations
  takes 25 ALMs against 32 for two on Stratix IV, and 96 logic elements
  against 64 on Cyclone II; over a whole benchmark sharing saves 8 to 12 %.
- Gort and Anderson, "Range and bitmask analysis for hardware optimization
  in high-level synthesis", ASP-DAC 2013: static range analysis saves 9 %
  of the area.
- What cuts the area most is where the values live and where the control
  lives: variables in a memory, the control in a ROM, one shared
  arithmetic unit. Together that is a microcoded processor, which is what
  SAPHO is.

So for a program of this kind, long, sequential, with its time spent
waiting for data, the processor is the right circuit, and the dedicated
circuit is for the short program whose time goes in a loop.

## Open

- **The stacks as memories:** one write and one read a step, as an array
  has, so that a program with a deep stack does not carry it in registers.
- **Operands from a memory, not from a mux:** constants in a ROM read by
  the state, and the variables of a long program in a memory, as the
  processor has them. Where the line is between a register and a memory
  word is what a fit has to say.
- **A warning** when the circuit is likely to be larger than the processor.

- **What the hand-made circuits did and the generator does not:** the
  coefficients at the operator, and the delay line of scalars
  (`r7 = r6; ...; r1 = xl`), which is already one clock here but stays as
  registers that all load. On `fir8` the generator's circuit takes 12
  clocks a sample, the hand-made one 10: the two left are the blocks that
  set the loop variables, not joined to their neighbours.
- **The circular buffer needs a power of two.** An array of another size
  would wrap by a comparison; not done.
- **A variable that still grows after 8,192 changes** keeps the word's width.
- **Blocks are scheduled one at a time.** A block that only jumps is
  skipped, but two blocks that always run one after the other are not
  joined.
