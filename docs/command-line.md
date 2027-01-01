# The command line

One command turns a program into a processor:

```
yanc my_program.cmm        (or my_program.cpp)
```

`yanc` is a driver, as `gcc` is: it runs the compiler of the language
(`cmmcomp` for C±, `cppcomp` for C++), which writes the program in SAPHO
assembly, and then the assembler `asmcomp`, which writes the processor's
Verilog, its memories and a testbench. It finds them next to itself, stops
at the first one that fails (with that tool's exit code), and stops at the
Verilog: simulating is a separate step (see [Simulation](simulation.md)).

```
  C±:   prog.cmm  ──►  cmmcomp  ─┐
                                 ▼
                              prog.asm  ──►  asmcomp  ──►  prog.sv + prog_*.mif + prog_tb.sv
                                 ▲
  C++:  prog.cpp  ──►  cppcomp  ─┘
```

## `yanc`

```
yanc [options] <file.cmm | file.cpp | file.asm>
```

| option | does |
|---|---|
| `-o <dir>` | the output folder (default: the source's own folder) |
| `-S` | compile only: stop at `<name>.asm` |
| `-I <dir>` | an extra `#include` folder (C++; repeatable) |
| `--sarif <file>` | also write the errors and warnings of every step to `<file>`, as data (see [Messages](messages.md#errors-and-warnings-as-data)) |
| `-f <MHz>` | the testbench clock (default 100) |
| `-c <n>` | how many clocks the testbench simulates (default 10000) |
| `--wave-arrays` | every array element as its own waveform signal (C±) |
| `--lean` | also write `<name>_lean.sv`, the program's dedicated circuit, with no processor, and say how it compares with the processor (see below) |
| `--lean=size`, `--lean=speed` | the smallest dedicated circuit, or the fastest, which is what `--lean` alone makes |
| `--no-measure` | with `--lean`: do not synthesize the two with Yosys for the comparison |
| `--lean-report <file>` | with `--lean`: also write the comparison to `<file>`, as JSON |
| `--single` | also write `<name>_single.sv`, the processor itself in one file that needs no other (see below) |
| `--vhdl` | with `--single` or `--lean`: also write that one file in VHDL, `<name>_single.vhd` or `<name>_lean.vhd` (see below) |
| `-v` | show each tool's command line before it runs |
| `--lang=en\|pt` | the language of the messages (default English) |
| `-h`, `-V` | help, version |

`yanc call`, `yanc serve --stdio` and `yanc manifest` are for another program:
see [The API](CONTRACT.md).

A `.asm` is only assembled, in its own folder: `yanc -S prog.cmm` and then
`yanc prog.asm` do in two steps what `yanc prog.cmm` does in one (an
IDE shows the two outputs apart that way). The `.asm`'s file name names the
processor, with the same rule as a source file's.

An `.asm` written by hand assembles the same way. Without the compiler's
tables beside it (`prog_log.txt`, `pc_<name>_mem.txt`) there is no source
behind it: the waveform shows the assembly but no source line and no
variable names, and the files the program reads (`input_N.txt`, array
initialisation) are looked for in the `.asm`'s own folder. Code no path
reaches leaves the processor, as it does for a compiled program: a routine
nobody calls brings no hardware, its divider included, and stays in the
file.

The processor takes the source file's name: `filtro.cmm` makes the processor
`filtro`, its Verilog `filtro.sv` and its module `filtro`. The name has to be
a valid Verilog module name (letters, digits and `_`, not starting with a
digit or with `__`, not a Verilog keyword); for another name, rename the
file.

At the end, asmcomp says what processor came out, in one block (here for a
16-bit program without float; the numbers are an example):

```
Processor filtro
  word          16 bits
  float         no
  multiplier    int; divider no
  data stack    3 words (worked out from the program)
  call stack    2 words (worked out from the program)
  memories      152 instructions, 40 data words
```

A stack that says "the default: it could not be worked out" keeps 128 words.
The data stack goes to a block of memory from 32 words, so its cost is
small; the call stack is built in logic and can be most of a small
processor: give its depth with `#SDEPTH` (or the data stack's with
`#NDSTAC`, see [Directives](directives.md)).

## What lands where

The files you write live beside the source: the source itself, the files
that initialise arrays (`int c[3] "coefs.txt";`), and the simulation inputs
(`input_N.txt` feeds input port N, `cade_k.txt` link k). Everything the
tools write goes to the output folder, which is the source's own folder
unless `-o` says otherwise, wherever the command runs: `yanc filtro/filtro.cmm`
writes `filtro/filtro.sv`. For `my_program.cpp`:

| file | written by | what it is |
|---|---|---|
| `my_program.sv` | asmcomp | the processor: SAPHO with this program's parameters |
| `my_program_inst.mif`, `my_program_data.mif` | asmcomp | the instruction and data memory images |
| `my_program_tb.sv` | asmcomp | a testbench that feeds the inputs and records the outputs |
| `my_program.asm` | cppcomp / cmmcomp | the program in SAPHO assembly |
| `prog_log.txt`, `pc_my_program_mem.txt`, `src_lines.txt` | cppcomp / cmmcomp | the variables, the line of source each instruction came from, the source text: what the waveform shows (and where the source is) |
| `app_log.txt`, `trad_opcode.txt` | asmcomp | the address of every label, the sizes, the instruction names for the waveform |
| `data_map.txt` | asmcomp | where each array is in the data memory, which instructions use a pointer, which words have their address taken: what `leancomp` needs and the memories do not say |
| `my_program_lean.sv`, `my_program_lean_tb.sv` | leancomp (`--lean`) | the dedicated circuit, in one file that needs no other, and a testbench for it |
| `my_program_single.sv`, `my_program_single_tb.sv` | leancomp (`--single`) | the processor in one file that needs no other, and a testbench for it |
| `my_program_single.vhd`, `my_program_lean.vhd` | vhdlcomp (`--vhdl`) | the same file in VHDL |
| `output_N.txt`, `toma_k.txt`, `my_program_tb.fst` | the simulation | what the program wrote, and the waveform |

`prog_log.txt`, `src_lines.txt`, `app_log.txt`, `trad_opcode.txt`,
`data_map.txt` and `output_N.txt` do not carry the program's name, so two programs in one
folder overwrite each other's: keep one program per folder, or give each its
own with `-o`.

To synthesize, take `my_program.sv` and the two `.mif` files, and the SAPHO
modules in the `SAPHO/` folder that comes with YANC (`processor.sv`,
`core.sv`, `ula.sv`, `addr_dec.sv`, `instr_dec.sv`), all read as SystemVerilog.

The generated Verilog writes no absolute path: it names its files relative
to the output folder, where the simulation runs (see
[Simulation](simulation.md)). The folder and its source can move together,
and names with accents or spaces are fine on every system.

## The dedicated circuit, `--lean`

SAPHO is a processor sized for the program. With `--lean`, `yanc` also
writes `<name>_lean.sv`: a circuit that is not a processor, a state machine
with the registers, the memories and the operators the program needs. It
has the ports of `<name>.sv` (`clk`, `rst`, `in_sig`, `out_sig`, `req_in`, `out_en`,
and the pins of its links) and puts the same values on them in the same
order, so it takes the processor's place in a project, a link's partner
included; what changes is the
number of clocks between them, which goes down. The processor is still
written: the circuit is made from it.

```
yanc --lean filtro.cmm     filtro.sv and its files, then filtro_lean.sv and filtro_lean_tb.sv
```

`<name>_lean.sv` is the only file the circuit needs: the initial contents of
the arrays and the variables are inside it, and a program with float or a
division carries its own copy of SAPHO's arithmetic unit, with the modules
renamed `<name>_lean_...`, so the file can sit in a project beside a SAPHO
processor. Float results are the processor's bit for bit.

`yanc --lean` ends by putting the two side by side, so that you can choose:

```
Processor or dedicated circuit? (fir8)
                 processor                    dedicated circuit
  program        41 instructions in memory     7 states in logic
  data           22 words in memory            23 register bits, 2 memories (256 bits)
  arithmetic     one unit, one operation a clock    10 operations, each with its own operator
  clocks         1 an instruction              about 12.4 times fewer (estimated: a loop counts as 10 turns)
  logic (Yosys)  296 LUTs, 84 flip-flops          122 LUTs, 164 flip-flops: 0.4 times the processor's
  blocks         2 of memory, 1 multipliers        0 of memory, 1 multipliers
Verdict: worth it. The dedicated circuit is no larger than the processor and should be about 12.4 times faster.
```

The clocks are an estimate: nobody knows there how many turns a loop takes,
so each loop counts as ten. The logic is measured when
[Yosys](https://yosyshq.net/yosys/) is on the PATH: `leancomp` synthesizes
the processor and the circuit for Cyclone V cells and counts them, which
takes from a few seconds to a minute (`--no-measure` skips it). Without
Yosys the line says so and the verdict is a guess from the size of the
circuit. The verdict is one of: worth it (no larger, and faster), it trades
area for speed (larger, and faster by at least as much), little to gain, not
worth it. They are estimates either way: the counts of Yosys and of your
synthesis tool differ, so compare the two there before choosing.

Three things to know:

- **It is not always smaller.** A short program whose time goes in a loop
  over an array comes out smaller and faster than its processor; a long
  one comes out faster and larger, because what the processor keeps in its
  memories becomes registers and multiplexers here. Measured on four
  programs, from half the processor's logic to six times it
  ([the design note](design/lean-circuit.md)). Compare the two in your
  synthesis tool before choosing.

- **An array index has to stay inside its array, and a pointer inside the
  object it points to.** In the processor all the data is one memory, and
  an index past the end of an array reaches the next variable. In the
  dedicated circuit each array is a memory of its own, and what pointers
  reach (C++ objects, references, the stack of a recursive function) is
  another.
- **Not every program has one yet.** `leancomp` stops with a message on a
  program with the interrupt (`#PRACA`). With `#CKSTEP n` the circuit takes a
  step every `n` clocks, as the processor does. `#PIPELN` is the processor's
  alone: `yanc --lean` makes the circuit from the program without it, and
  compares it with the processor without it. An `.asm` with `#PIPELN` has the
  directive's slots in it already, so `leancomp` stops there too.
  The processor, already written, is not affected.

`<name>_lean_tb.sv` reads `input_N.txt` and `cade_k.txt` and writes
`output_N.txt` and `toma_k.txt` in the folder it runs in, as the
processor's testbench does (its links move a word at a time: a burst on a
link needs the partner beside it); `+cycles=<n>` sets
how many clocks it runs (10000 by default). It shows no source line and no
variable in the waveform: for that, simulate the processor.

`leancomp --chain <n>` sets how much logic may sit in one clock, on a rough
scale in adders of the word (6 by default, 5 with `#CKSTEP`; less gives a
faster clock and more states), `--async <n>` up to how many words an array is read with
no register (32 by default, 0 with `--size`; `--async 0` puts every array in a block of
memory, which takes fewer registers and a clock more for each read),
`--no-narrow` gives every variable the whole word (without it, a variable
that only holds 0 to 255 gets 8 bits), and `--no-rotate` keeps a delay line as the
program has it: without it, an array the program shifts whole by one word
in a loop (`x[k] = x[k-1]`) and then writes at the free end is not moved;
a base moves and the loop takes one clock.

### The smallest circuit, `--lean=size`

`--lean` makes the fastest circuit: operations chain in one clock and each has
its own operator. `--lean=size` makes the smallest one, from the same program:

```
yanc --lean=size filtro.cmm
```

- The sums of 16 bits or more share one adder, one a step, as the products
  share the multiplier. A sum of a product, or of a word shifted by a constant,
  is one operation, `base + A x B`.
- Every memory is read through a register, and one of up to 64 words asks for
  the small memories of the chip (`ramstyle = "MLAB"`). An Agilex 5 takes them
  only in this form: without the register each bit is a flip-flop.
- Variables of one size that are never in use together share a register.
- A block that only gives variables constants takes no clock of its own.

The outputs are the same, in the same order. It usually takes more clocks than
`--lean=speed`, and its critical path, a product and a sum in one clock, is
long: for a fast clock add [`#CKSTEP`](directives.md). Say how many bits a port
really brings, since `in()` gives a whole word: `(in(0) << 29) >>> 29` tells the
circuit that a word of 40 bits has a sample of 11, and what depends on it
narrows too. What was measured is in
[the design note](design/lean-circuit.md#the-smallest-circuit---leansize).

## The processor in one file, `--single`

A SAPHO processor is `<name>.sv`, its two `.mif` files and five files of the
`SAPHO/` folder. With `--single`, `yanc` also writes `<name>_single.sv`, the
same processor in one file that needs no other, to drop into any project:

```
yanc --single filtro.cmm     filtro.sv and its files, then filtro_single.sv and filtro_single_tb.sv
```

It is the processor of `<name>.sv`, the same circuit: nothing is optimized.
The modules of `SAPHO/` are in it, renamed `<name>_single_<module>`, so two
such files, or one and a SAPHO processor, can sit in one project with no
module of the same name; the two memories have their contents written in
them, in place of the `.mif`; the module to instantiate is `<name>_single`,
with the ports of `<name>`. What the waveform shows of a simulation (the
source line, the instruction, the variables) is not in it, because that
reads files of the simulation: to look at a program running, simulate
`<name>.sv`. `<name>_single_tb.sv` runs it on `input_N.txt` and writes
`output_N.txt`, as the dedicated circuit's testbench does.

It is what to use when the dedicated circuit is not worth it and one file
is still wanted. `--lean` and `--single` can be given together.

## The one file in VHDL, `--vhdl`

```
yanc --single --vhdl filtro.cmm     filtro_single.sv, and the same circuit in filtro_single.vhd
yanc --lean --vhdl filtro.cmm       filtro_lean.sv, and the same circuit in filtro_lean.vhd
```

Quartus and Vivado take Verilog and VHDL in one project, so a VHDL design
can already instantiate the Verilog file. `--vhdl` is for a project that must
be VHDL only. The file is VHDL-93, needs no other and no library beyond
`ieee.std_logic_1164` and `ieee.numeric_std`; the entity to instantiate is
`<name>_single` or `<name>_lean`, the last in the file:

- the pins are those of the Verilog;
- a pin of one bit is a `std_logic`, a wider one a `std_logic_vector`
  (`out_en` and `req_in` of a program with one port are of one bit). The
  numbers at `in_sig` and `out_sig` are signed, in two's complement, or SAPHO
  floats;
- the comments that explain the circuit are in the Verilog, not here.

How it is made and checked is in [the design note](design/vhdl.md).

## The tools under `yanc`

Each can be run alone; the source file is the argument without an option,
and `-h` lists the options.

```
cmmcomp [-o <dir>] [--wave-arrays] [--no-pipeln] [--sarif <file>] <file.cmm>   the .asm and the tables into <dir> (default: the source's folder)
cppcomp [-o <dir>] [-I <dir>]... [-E] [--no-pipeln] [--sarif <file>] <file.cpp>   the same for C++; -E prints the preprocessed source
asmcomp [-f <MHz>] [-c <clocks>] [--sarif <file>] <file.asm>           the Verilog, memories and testbench beside the .asm
leancomp [--size] [--chain <n>] [--async <n>] [--no-rotate] [--no-narrow] [--no-measure] [--report <file>] [--sarif <file>] <dir>/<name>.sv   the dedicated circuit of the processor asmcomp wrote there
leancomp --single <dir>/<name>.sv                       that processor in one file, with SAPHO's modules and the memories in it
vhdlcomp [--sarif <file>] <dir>/<name>_single.sv                         that file in VHDL, or a dedicated circuit's (<name>_lean.sv)
gen_gtkw <in.fst> <out.gtkw> <base> [<comp2gtkw>]      a formatted GTKWave view of a dump, FST or VCD (see Simulation)
gen_gtkw --vcd <in.fst>                                 the whole FST as text VCD, on stdout
```

`--lang`, `-h`/`--help` and `-V`/`--version` work in the three compilers
and in `leancomp` and `vhdlcomp`;
`gen_gtkw` takes `-h` and `--lang`. In
`cmmcomp`, `cppcomp` and `asmcomp`, `-o`, `-f` and `-c` also have the long
forms `--output`, `--freq`, `--clocks`.

The tools find the folders that come with them (`SAPHO/`, `Macros/` with
the library routines, `Header/` with the C++ headers) next to their own
`bin/` folder: there is no option to name them. In a build of the
repository they find `SAPHO/` and `Compilers/` the same way.

## Messages and their language

The messages are in English. `--lang=pt` switches every tool (`cmmcomp`,
`cppcomp`, `asmcomp`, `gen_gtkw` and `yanc`'s own) to Portuguese; so does
the environment variable `YANC_LANG=pt`, set once for the terminal
(`--lang=en` wins over it). In C++ the word after the file and line
follows: `filter.cpp:12: erro: ...`, `atenção:` for a warning. An error
names the line (for C++, the file and line, a header's too) and stops the
tool; a warning (`Heads up`) does not.
