# The single file in VHDL, `vhdlcomp` (#275)

`yanc --single` and `yanc --lean` each write one Verilog file that needs no
other. With `--vhdl`, `vhdlcomp` writes the same circuit in VHDL, beside it.
Asked by Luciano on 2026-12-30.

Quartus and Vivado take Verilog and VHDL in one project, so a VHDL design
can instantiate the Verilog file as it is. The option is for a project that
must be VHDL only.

## What was tried first

The VHDL target of Icarus Verilog 13.0 (`iverilog -tvhdl`), on 2026-12-30.
On the `--single` file it does not finish. After Yosys 0.66 flattens the
circuit it does, and with three repairs to its text GHDL runs the result:
five integer programs gave the right values, and the two with float
(`cmm_exp`, `cmm_fround2`) wrong ones, with no message. Signed comparisons
came out unsigned. The numbers are in issue #275.

That is the reason for the rule below: a converter that guesses gives a
circuit that compiles and computes wrong.

## Decisions

1. **A translator of our own, for our Verilog only.** The Verilog of
   `SAPHO/` and of `leancomp` is a small, regular subset: one clock, no
   latch, no `casez`, constant functions only. `vhdlcomp` reads that subset
   and **stops with the line** at anything else. It is not a general
   converter and is not meant to become one. If a change to `SAPHO/` brings
   a construct it does not know, `vhdl_all.sh` fails and the translator
   learns it. Since 2027-01-01 the subset has the SystemVerilog `SAPHO/` is
   moving to (#290), in the section below.
2. **It reads the generated file, not the program.** One tool serves
   `--single` and `--lean`, the arithmetic unit included, and Yosys is not
   needed. `SAPHO/` stays written once, in Verilog.
3. **Everything that can be resolved is resolved.** An entity is a module
   with its parameters' values (named in the comment above it): there is no
   generic, no generate and no loop in the VHDL. It is longer than the
   Verilog would suggest, and each line is plain.
4. **VHDL-93**, with `ieee.std_logic_1164` and `ieee.numeric_std` alone, so
   that any tool takes it. Hence the sensitivity lists, and a signal behind
   each output (VHDL-93 does not read an output).

## How it works

1. The file is read into a tree a module.
2. From the top, each instance's parameters are evaluated and its module is
   elaborated with them: generates chosen and repeated, constant functions
   run, names of generate blocks flattened (`lv[2].cnt` is `lv_2_cnt`).
   Modules asked for twice with the same values are one entity.
3. Each expression is written at the width and with the sign that Verilog
   gives it (IEEE 1364-2005, 5.4 and 5.5): the context's width goes down to
   the operands, an expression is signed only when all its operands are, and
   VHDL is told each extension (`zx`, `sx`) and each signed operation.

A net of one bit is a `std_logic`, a wider one an `unsigned`. A small package
at the start of the file (`<name>_pkg`) has the functions the expressions use.

What Verilog and VHDL do differently, and what is written:

| in Verilog | in the VHDL |
|---|---|
| a memory read past its end gives `x` | the memory keeps its number of words, and the function `word` reads word 0 there, in a simulation only (see below) |
| a memory write past its end is dropped | the write is under a condition, which a synthesis sees only for an address wider than the memory needs |
| a bit read past the end of a net gives `x` | 0 |
| `initial` gives a register its first value | the value is in the signal's declaration (a second process would be a second driver) |
| a block with `=` and no clock | a process with variables, which start at 0 at each run |
| a name may be a word VHDL reserves | `_sig` is added to it, as `next_sig` |

**The memory keeps its number of words** (2026-12-31). VHDL stops a simulation
at an index past the end, so the first version gave each memory a word for
every address, the next power of two. In LUTs each word costs area. Now the
test of the end is between `synthesis translate_off` and `translate_on`: a
synthesis sees the address alone, and recognizes the memory as it did.

**No variable gets its first value in its declaration.** Quartus Prime Lite
23.1 made latches of the variable of `shl` and `shr`, which had its first
value there and was then changed under an `if`: 55 of them on `proc_sim`. The
value is now given in the body. GHDL synthesized both forms without a latch,
and so did Quartus Prime Pro 26.3 on another program, by the word of its
authors.

Measured on `proc_sim` (`yanc --single`), the synthesis of Quartus Prime Lite
23.1 for the Cyclone V 5CSEMA5F31C6, no fit:

| | ALMs (estimate) | ALUTs | registers | memory bits | latches |
|---|---|---|---|---|---|
| Verilog | 476 | 723 | 147 | 12,397 | 0 |
| VHDL, first version | 518 | 819 | 147 | 23,552 | 55 |
| VHDL, exact memories | 518 | 819 | 147 | 12,397 | 55 |
| VHDL, and no latch | 453 | 701 | 147 | 12,397 | 0 |

With `yanc --lean` the same program takes 614 ALMs and 339 registers from the
Verilog, 491 and 307 from the VHDL: Quartus finds the state machine in the
Verilog and gives it one register a state, and in the VHDL keeps the state in
binary.

**Fitted** by the authors of another program, with the processor
(`yanc --single`, `#CKSTEP 5`) inside their design: Quartus Prime Pro 26.3,
Agilex 5 `A5ED065AB32AE1VR0`, 480 MHz asked, seeds 1, 2 and 3 (2026-12-31).
The numbers are theirs:

| the processor alone | ALMs | of them memory |
|---|---|---|
| Verilog | 954.0 / 947.9 / 954.8 | 200 |
| VHDL, first version | 1004.6 / 1009.9 / 997.7 | 230 |
| VHDL as it is now | 965.2 / 964.5 / 957.5 | 200 |

Every fit closes. Quartus takes the two `set_multicycle_path` of `#CKSTEP`
from the architecture: the paths inside the core have 10.4 ns, five clocks,
and the worst of the three seeds has 4.419 ns to spare.

**The pins have one name in the two languages** (Luciano, 2026-12-30). A
processor's data pins were `in` and `out`, which VHDL reserves. Instead of
other names in the VHDL alone, every processor and every dedicated circuit
now has `in_sig` and `out_sig`, in Verilog too, so that a top level is the
same whichever file it takes. The modules of `SAPHO/` do not change: inside,
the two are `io_in` and `io_out`. A top level that connects the pins by name
has to be edited once.

The timing constraint of `#CKSTEP` (an `altera_attribute` on the top module)
goes to the architecture of the top. The instances it names have the same
names in the VHDL.

## The SystemVerilog it takes

`SAPHO/` and the files YANC writes are to become SystemVerilog (#290), so the
translator learned it first. It reads a `.sv` file as it does a `.v` one, and
besides the Verilog above it takes:

- `logic`, `bit`, `int` and `int unsigned`, typed parameters, `'0` and `'1`, a
  memory declared `[words]`, and the casts `8'(x)` and `type'(x)`;
- `always_ff @(posedge clk)` and `always_comb`;
- a package with constants, types and functions, each used by its full name
  (`pkg::NAME`); a `typedef` of a vector or an `enum`;
- `unique`, `unique0` and `priority`, which change nothing in the circuit;
- a loop that declares its variable, `i++` and `i += n`, `return`, a generate
  with no `generate`, the port `.clk` for `.clk(clk)`, and the name after an
  `end`.

An `always_comb` that can leave a bit with no value is an error: VHDL would
get a 0 where the SystemVerilog holds a value. So are `always_latch`,
`import`, `struct`, an interface, a packed array of more than one dimension
and a cast to a signed type.

The Verilog of before gives the VHDL of before, letter for letter: compared on
2027-01-01 on the test programs, in the processor and in both forms of
`--lean`.

## The check

`Scripts/vhdl/vhdl_all.sh`, for each test program, the processor and the
dedicated circuit:

1. GHDL compiles the VHDL as VHDL-93 and as VHDL-2008;
2. `ghdl --synth` turns it back into Verilog, and that and the file it came
   from run under Icarus on the same testbench and files for 10,000 clocks:
   the outputs must be the same files, and since the bench answers each
   request when it comes, a value at another clock shows;
3. a program with no input and no link also runs in GHDL itself, for 2,000
   clocks.

Before the programs, `sv1.sv` uses each construct of the section above: its VHDL
and Icarus must give the same 3,000 values, and six modules that the translator
must refuse are refused.

Step 3 is not a repetition: it found a one-word stack read outside its array,
which stops a simulation and which synthesis does not see.

Measured on 2026-12-30, on the 259 test programs (10 have no dedicated
circuit), before the pins were renamed:

- 252 give the same outputs in VHDL. Of these, 13 write nothing in 10,000
  clocks (most wait on a link nobody feeds), so nothing was compared for
  them; `Seno`, `Sqrt` and `ArcTan`, which pass since the script cuts the long
  lines Icarus did not read, write nothing either.
- The dedicated circuits of `cmm_cov_lib`, `cmm_cov_ops` and `cmm_cov_ops2`
  came back from GHDL as more than 300 MB of Verilog each, because a memory
  written in several places becomes gates. They are compared in GHDL's own
  simulation alone (`ghdl only`).
- `test50` is not compared: its processor writes nothing in that time, and
  its dedicated circuit takes too long to simulate after GHDL.
- With `#CKSTEP 5`, `cmm_exp`, `proc_sim`, `lk_count`, `cmm_burst_in` and
  `sapho_all` pass; with `#PIPELN 7`, `cmm_exp`, `cmm_fround2` and
  `sapho_all`.

With the pins renamed, 16 programs were run again and pass: `ArcTan`,
`Seno`, `Sqrt`, the three above, `cmm_exp`, `for_loop`, `test10`, `proc_sim`,
`cmm_burst_in`, `link_recebe`, `lk_count`, `lkb_w`, `sapho_min` and `test89`.

`Scripts/regress.sh` runs 18 of the programs.

## Open

- **Vivado has not read it.**
- **The comments of `SAPHO/` are not carried.** The header sends the reader to
  the Verilog.
- No testbench in VHDL is written: the one of the Verilog file serves for it.
