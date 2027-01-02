# Changelog

All notable changes to YANC are documented here.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and the project adheres to a loose semantic-versioning scheme on the `v*`
tags consumed by Aurora.

## [Unreleased]

### Added
- **The smallest dedicated circuit, `--lean=size`.** The states share one adder,
  every memory is read through a register, and the registers, the operands and
  the states are cut to what the program needs. `--lean` alone, or
  `--lean=speed`, still makes the fastest circuit, and it is smaller than before
  too: an array, a word with negative values and the multiplier's operands now
  have only the bits they use. CI fails when the circuit of a real program grows.
- **Words of up to 64 bits, for int (`#NUBITS`, `#pragma yanc nubits`).** The
  limit was 32. Literals, constant folding, initial values, data files, ports
  and links take the whole word, in C±, C++ and the assembler. With float or
  comp the limit is still 32, and a program that uses one in a wider word gets
  an error. `--single`, `--lean` and `--vhdl` take these programs, and
  `sapho_iss` runs them.
- **`yanc` answers to other programs, by the API standard of the laboratory
  (#269).** `yanc call <method>`, `yanc serve --stdio` and `yanc manifest`
  follow version 1.0.0 of the standard and pass its conformance cases.
  `sapho.compile_source` and `sapho.build_processor` compile a C± or C++
  program and answer with its errors and warnings and the files written, as
  data; they are experimental, in the form nipscernlab/.github#38 proposes.
  `yanc.list_apis`, `yanc.describe` and `yanc.manifest` say what `yanc`
  offers. `docs/CONTRACT.md` has what is specific to `yanc`.
  `sapho.build_processor` also makes the single file, the dedicated circuit and
  their VHDL (#282), and gives the comparison of `--lean` in numbers, which
  `--lean-report <file>` writes on the command line.
- **The errors and warnings as data, `--sarif <file>` (#269).** `yanc` also
  writes what every tool it ran found to one SARIF 2.1.0 file, with the
  severity, the file, the line and the text apart, so that a program does not
  search the terminal's text. `cmmcomp`, `cppcomp`, `asmcomp`, `leancomp` and
  `vhdlcomp` take the option too. The text and the exit codes are the same as
  before.
- **The one file in VHDL, `--vhdl` (#275).** With `--single` or `--lean`,
  `yanc` also writes that file's circuit in VHDL-93 (`<name>_single.vhd`,
  `<name>_lean.vhd`), for a project that must be VHDL only. The new tool
  `vhdlcomp` translates the Verilog YANC generates and refuses what it does
  not know. It also reads SystemVerilog, which `SAPHO/` is written in (#290).
- **`#CKSTEP n`: the processor on a clock faster than its logic (#270).** An
  instruction takes `n` clocks (3 to 16), and the pins, the ports, the links
  and the bursts do on the fast clock what they do without it. The multicycle
  constraint is written inside `<name>.v`, where Quartus reads it. Without the
  directive the circuit is the one before. `#pragma yanc ckstep n` in C++.
  `yanc --lean` takes it too: the dedicated circuit steps once every `n`
  clocks, with the same modules at its pins and the same constraint, and no
  state has the arithmetic unit between an array read and a jump, the path
  that kept a circuit from 480 MHz on an Agilex 5.
- **`yanc --lean` takes a program with `#PIPELN`.** The directive is the
  processor's: the circuit is made from the program without it.
- **`sapho_all` builds the whole SAPHO.** The test program that instantiates
  every block now has the four bursts (`BOT`, `BIN`, `TMB`, `CDB`), `TOM`,
  `CAD` and `P_INC`: 114 of the 116 opcode blocks, the other two (`SF_SCL`,
  `XPO`) having no form in C±. It has a second output port and two links, one
  of each kind, that it runs once before its loop, so on a board it needs
  `Scripts/hw/link_partner.v` on each. `Scripts/hw/fmax.sh` numbers of
  `sapho_all` from before are of a smaller processor.
- **The dedicated circuit of a program, `yanc --lean` (#266).** After the
  processor, `yanc --lean` writes `<name>_lean.sv`: a state machine with the
  registers, the memories and the operators the program needs, and no
  processor. It has the processor's ports and puts the same values on them
  in the same order, in fewer clocks. The file needs no other: the initial
  contents are in it, and a program with float or a division carries a copy
  of SAPHO's arithmetic unit with its modules renamed, so float results are
  the processor's bit for bit. A new tool, `leancomp`, writes it from the
  processor `asmcomp` generated, and `asmcomp` writes `data_map.txt` beside
  the memories (the arrays, the instructions that use a pointer or a
  constant offset, the words whose address is taken). Covered: integers,
  float, divisions, arrays, calls, recursion, pointers, the links and the
  bursts, so the circuit takes its processor's place beside a link's
  partner. Refused with a message: the interrupt (`#PIPELN` is left out, see
  above). An array a
  loop shifts whole by one word becomes a circular buffer: a base moves
  instead of the words (`fir8`: 161 clocks a sample on the processor, 12 in
  the circuit). A variable
  gets the bits its range needs, worked out by interval analysis. An array index
  has to stay inside its array and a pointer inside its object: each array
  is a memory of its own. Checked against the instruction-set simulator on
  the program's own files (`Scripts/lean/lean_check.sh`): of the 258 test
  programs, 249 circuits write their processor's outputs, none differs,
  and 9 are not checked that way (the interrupt and `#PIPELN`; 2026-12-30).
  The LINKB project gives the processors' outputs with any of its three
  replaced by its circuit (`Scripts/lean/lean_linkb.sh`). The
  regression runs the programs of `Scripts/lean/regress_list.txt`, that
  project, and the FIR against a
  reference in Python (`Scripts/lean/lean_fir.sh`). Fitted
  (Quartus 25.1, Cyclone V): a small program around a loop comes out
  smaller and faster than its processor (`fir8`: 96 ALMs against 197, 20
  times the samples a second), a float filter the processor's size and
  twice as fast, and a longer program LARGER than its processor
  (`cmm_cov_misc` 2.4 times the ALMs, `test89` 6.2 times, for 2.1 and 6.8
  times the speed): the stacks are registers and every operand a mux
  ([lean-circuit.md](docs/design/lean-circuit.md)).
- **The processor in one file, `yanc --single`.** `<name>_single.v` is the
  processor of `<name>.v`, the same circuit, in a file that needs neither
  `SAPHO/` nor the `.mif`: SAPHO's modules are in it, renamed
  `<name>_single_<module>`, and the two memories have their contents written
  in them. What only the waveform needs is left out. Written by
  `leancomp --single`; checked against the instruction-set simulator
  (`Scripts/lean/lean_all.sh -s`).
- **`yanc --lean` says whether it was worth it.** It ends with the processor
  and the dedicated circuit side by side (program, data, arithmetic, an
  estimate of the clocks) and a verdict; with Yosys on the PATH it
  synthesizes both and gives the logic of each (`--no-measure` skips it).
  `install.sh` offers Yosys with the other optional programs.
- **The link bursts, `toma(k, a)` and `cade(k, a)` (#262).** A whole int or
  float array between two SAPHOs: `TMB k` (118) and `CDB k` (119), in
  `BOT`'s form, on the controller of `BOT` and `BIN`, which a program builds
  with only the bursts it has. On a `_sync` link (`toma_sync(k, a)`,
  `cade_sync(k, a)`) the first word goes by the handshake and the rest a
  word a clock with a valid bit: 8 words in 14 cycles of the writer,
  measured. On a synchronized link each word goes by the handshake, about 8
  cycles a word between a 20 ns and a 27.3 ns clock, measured. A last-word
  bit ends the reader's block when the writer's is shorter; a `#PRACA` pulse
  on a `_sync` writer ends the block there. New pins `toma_vld`, `toma_fim`,
  `cade_vld_k` and `cade_fim_k`; new project pass `LINKB` (`lkb_w`,
  `lkb_rs`, `lkb_ra`) and negative fixtures `link_arr_comp` and
  `link_arr_scalar`. The instruction-set
  simulator runs them with `-d` (2026-12-30). The instruction set
  has 117 opcode parameters, so the share of it a program uses, in
  asmcomp's messages, can drop a point ([burst.md](docs/design/burst.md)
  section 11).
- **The burst in, `in(p, a)` (#260).** A whole int array from input port
  `p`, one word a clock, `a[0]` first: `BIN p`, opcode 117, in `BOT`'s form
  (`LOD N; P_LEA a; BIN p`). `a # |in(p)⟩` with an int array compiles to it
  too, so a program that has it now needs a source that gives a word every
  clock, where it took four instructions a word before; `|in(p)⟩` inside an
  expression (`|s⟩ + |in(p)⟩`) and with a float array still reads a word at
  a time. The port must give a word every clock: `BIN` does not wait. The next
  instruction already reads the last word (N + 2 cycles). `BIN` and `BOT`
  share one controller, which a program builds only with one of them, and
  the mode register only with both; with `BOT` alone it is the circuit of
  before. The word goes through `INN`'s path, so the acc ends with it. The
  lifetimes of the arrays count `in(p, a)` as a write of the whole array.
  This controller is the one the array unit's MAC for vectors (#18) builds
  on ([burst.md](docs/design/burst.md) section 10). New test
  `cmm_burst_in`; `cmm_pipe1`, `cmm_pipe2` and `cmm_pipe4` also take a burst
  in, so their goldens grow on purpose; negative fixtures `burst_in_float`,
  `burst_in_scalar` and `div_bin`; the ISS, `iss_diff`'s random programs
  and `lint.sh` know it. The instruction set has 115 opcode parameters, so
  the share of it a program uses, in asmcomp's messages, can drop a point.
- **Page Up and Page Down on the PS/2 keyboard** (Dênis Magno's proposal,
  2026-12-20). `myKeyPS2` gives -2 for Page Up (E0 7D) and -3 for Page Down
  (E0 7A), from the range kept for the keyboard's special keys, with or
  without Shift or Ctrl; keypad 9 and 3 still give nothing. While `std::cin`
  or `getchar` reads a line, the C++ line editor writes -126 and -125 for
  them, so the screen shows the lines that left its top (`HIST_LINES`), and
  keeps them out of the line. The keyboard still never gives a screen
  command: a C± program that wants the history writes -126 for -2 and -125
  for -3 itself (`docs/peripherals.md`). New test `test119`, and
  `Scripts/hw/tb_keyps2.v` checks both keys, with Shift, and the keypad.
- **A program runs on the instruction-set simulator with its files
  (#226).** `Scripts/iss/sapho_iss.c -d <folder>` reads `input_N.txt` and
  `cade_k.txt` and writes `output_N.txt` and `toma_k.txt` as the generated
  testbench does, for the testbench's number of cycles: the outputs of the
  simulation, the float bit for bit, without simulating the Verilog.
  `-o` names the output folder, `-q` leaves out the trace. A program with no
  float instruction is no longer refused for a `NUBITS` other than
  `1 + NBEXPO + NBMANT`. `Scripts/iss/iss_files.sh`, in the regression under
  `--no-sim` too, runs the 226 test programs that way and requires the
  simulation's goldens. The manual says how in
  [Simulation](docs/simulation.md#running-on-the-instruction-set-simulator).

### Changed
- **The blocks inside SAPHO's modules have other names.** Each `generate` block
  starts with `g_` (`op_fadd` is `g_op_fadd`, `isp_blk` is `g_isp_blk`), and
  some constants have another case (`OP_JMP` is `OpJmp`), the names the
  laboratory's linter asks for. The circuit is the same. A timing constraint, a
  testbench or a waveform layout that reaches a signal by its path has to follow.
- **The files of `SAPHO/` are `.sv`, no longer `.v` (#290).** SAPHO moves to
  SystemVerilog. A project names the new files, and the tool has to read them as
  SystemVerilog: `iverilog -g2012 -y "$SAPHO" -Y .sv`, `SYSTEMVERILOG_FILE` in
  Quartus, `read_verilog -sv` in Vivado and Yosys. The modules, their ports and
  their parameters have the names of before.
- **The Verilog files YANC writes are `.sv`, no longer `.v` (#290):**
  `<name>.sv`, `<name>_tb.sv`, `<name>_lean.sv`, `<name>_lean_tb.sv`,
  `<name>_single.sv` and `<name>_single_tb.sv`. Each one is read as
  SystemVerilog, like SAPHO's files. `leancomp` and `sapho_iss` take the
  `<name>.sv`. The `.vhd` files of `--vhdl` keep their names. A `<name>.v` an
  earlier version wrote stays in the folder: delete it, since nothing updates it.
- **The data pins of a processor are `in_sig` and `out_sig` (#275).** They
  were `in` and `out`, reserved words in VHDL; now a processor and a
  dedicated circuit have the same pins in Verilog and in VHDL. **A top level
  that connects them by name has to be edited**: `.in(` is `.in_sig(` and
  `.out(` is `.out_sig(`. The other pins, and the programs' `in()` and
  `out()`, do not change.
- **The `toma` and `out` words from a register (#7).** `toma_dado` is a
  register on every link now, `_sync` ones included, and the `out` pins'
  word is the accumulator (or a burst's word from the data memory), so a
  partner or a block that decodes the word no longer lengthens the path
  through the SAPHO's ALU. No cycle changes: the register loads on the edge
  T flips, and in `out_en`'s cycle `OUT` passes the accumulator. No
  flip-flop is added without `#ITRAD` or `TMB` (the accumulator is the
  register). Measured on Cyclone V, three seeds: a 32-bit C++ SAPHO with
  the keyboard and the screen on `_sync` links, the screen without an input
  register, from 39.1 to 44.5 MHz; `sapho_all` alone, 38.4 against 38.2 MHz,
  within the seeds' spread
  ([toma-and-cade-links.md](docs/design/toma-and-cade-links.md) section 12).
- **`myVGAText` decodes the `toma` word as it comes** (Luciano, 2026-12-26,
  #7). Its input register (#6) no longer changed the clock with #7 and cost
  a cycle a word and `NUBITS` + 1 flip-flops; it left. A SAPHO from before
  #7 on a `toma_sync` link to the screen would bring the long path back.
- **`myADV7513Text` gives the ADV7513's own pins** (Dênis Magno's critique,
  2026-12-20). The outputs were `myVGAText`'s, `hs`, `vs`, `ativo` and
  `pixel`, and the board's top mapped them to the chip in five lines. They
  are now `tx_d[23:0]`, `tx_de`, `tx_hs`, `tx_vs` and `tx_clk`, which the top
  wires straight to `HDMI_TX_*`: the block is tied to that chip anyway. The
  circuit is the same wires; a top written for the old ports must change
  (`Boards/DE10-Nano/hdmi_text/de10nano_hdmi.v` did). A program does not.
  `myVGAText` is unchanged. `Scripts/hw/tb_adv7513text.v` checks the five
  outputs against `myVGAText`'s every cycle and the clock at both edges.

### Fixed
- **`INC` no longer writes the data memory at power-up.** The register that
  delays its write had no initial value: a circuit that started with it at 1
  wrote one word of the data memory at the first clock edge, before the reset.
  Since 10.0, in a program that has `INC`.
- **`asmcomp` said "good to go" when it could not write a file**, or crashed.
  Each file it writes is now checked when it is created and when it is closed,
  so a full disk or a file held open by another program is an error (#247).
- **`leancomp` crashed on an empty `<name>_inst.mif`.** It now says so.
- **`comp2gtkw`, the filter GTKWave shows complex numbers with**, wrote past its
  arrays on a word that is not one of ours. It now gives the word back.
- **The release packages carry the license of YANC and those of the code
  `gen_gtkw` is built with** (`LICENSE`, `THIRD-PARTY.md`).
- **`install.sh` asks for libatomic in MSYS2**, which Verilator's simulators
  need since gcc 16.2.0-9 ships it apart.
- **`asmcomp`'s report named the int to float converter twice** when the program
  used it first from `fin()` with a value already in the accumulator (`PF_INN`),
  and counted one ALU block too many. The processor was right.
- **`yanc --lean` did not measure in a folder with an accent in its path, on
  Windows.** Yosys does not open such a path in its script. It now runs in the
  folder, with the names alone.
- **The dedicated circuit asked for an input word under reset.** When the
  program's first state reads a port, `req_in` was up while `rst` was, and the
  word was lost. The testbench `yanc --lean` writes also lost it: it dropped
  `rst` at the very edge at which it reads the file, and now does so before.
- **The testbench `yanc --lean` and `--single` write** left out of
  `toma_k.txt` the words of a burst on a `_sync` link after the first, and
  left the `itr` pin of a program with `#PRACA` open, so its single file wrote
  nothing. `Scripts/lean/lean_check.sh` took an empty file for an equal one,
  and so passed those programs.
- **Verilator on MSYS2 needs `mingw-w64-ucrt-x86_64-libatomic`.** MSYS2's
  gcc 16.2.0-9 (2026-12-24) ships libatomic in a package of its own, which
  it only lists as optional, and Verilator's `--binary` link stopped at
  `cannot find -latomic`. The CI's Windows job, the manual's package list
  and `Scripts/setup.sh` now install it, and `setup.sh` offers it where
  Verilator is installed and the library is not.

## [v10.0] – 2026-12-20

A major version because what was built with v9.2 must be built again:
opcodes 18 and up moved (`JNZ` took 18), the waveform is FST instead of
VCD, and `SAPHO/` changed a lot, so take `SAPHO/` and asmcomp from the
same release. `#PIPELN` adds a deeper pipeline. The ALU shares one unit
wherever two instructions did the same work: one negator, one shifter,
one divider array and one converter each way between int and float.
Each stack is as deep as the program goes. C± gains `static` and
`const` arrays, the compound assignments, `mulh()` and `out(p, a)`, the
burst of an array to a port. An instruction-set simulator models the
float bit for bit and is compared with the RTL on random programs. The
defects listed under Fixed, in asmcomp, cppcomp and `SAPHO/`, are gone.

### Added
- **`out(p, a)`: an int array to a port, a word a clock (#242).** The first
  step of the array unit (docs/design/array-unit.md): its controller, alone,
  doing the burst out of docs/design/burst.md from the data memory. `BOT p`
  (opcode 116) takes N from the stack top and the array's address from the
  acc (`LOD N; P_LEA a; BOT p`, `P_LEA` a new pseudo-instruction), waits in
  place as `TOM` does, and sends one word a clock with the timing of an
  `OUT`, straight from the data memory to the ports' data by a mux at the
  pins, so the ALU and the acc are not used. The waveform's mirrors of the
  variables and arrays now take the word written from a simulation port of
  the processor (`mem_data_wr`), and `Scripts/iss/tb_iss.v` its writes from
  the memory's input: both took it from the output pins, which were the same
  signal until a burst drove them alone. No flow control yet: the port
  takes a word every clock. Built only with `BOT` in the program. In the
  ISS, the random programs of `iss_diff.sh`, `check_isa` and the lint (on
  `sapho_all` with a burst added, which `sapho_all` itself cannot take).
  New test `cmm_burst` and `burst_float` in NegTests.
- **`mulh(x, y)`, the high word of a product (#241).** The product of two
  `int`s is twice as wide as an `int`; `x * y` gives its low word and
  `mulh(x, y)` its high word, so a program keeps a wide product or a sum of
  them exactly. Two new instructions, `MLH x` and `S_MLH` (opcodes 114 and
  115, ALU operation 53), take the high word of the multiplier `MLT` uses,
  which then computes the full product; without them the multiplier is as
  before. With `#PIPELN` option 2 they have the `MLT`'s slot. In the ISS,
  `tb_ula.v`, the random programs of `iss_diff.sh`, `sapho_all` and its
  model. New test `cmm_mulh`, its outputs worked out in Python.
- **`#PIPELN n`, a deeper pipeline as options added up (#237, #240).**
  Option 1: a `JIZ`/`JNZ` tests a short signal of the instruction before it
  when that is a load (the OR of its operand) or a compare (its bit), and an
  `LDI`/`ILI` takes its index from a load or the adder; after any other
  producer asmcomp puts a `NOP` before the reader. Option 2: the integer
  multiplier's operands registered, the product a cycle later, and the slot
  after an `MLT` filled by the `SET`, `SET_V` or `PSH` before it when safe.
  Option 4: the float normaliser's inputs registered, and a slot in the
  same way after each instruction whose result goes through it (`F_ADD`,
  `F_SU1`, `F_SU2`, `F_MLT`, `F_QUO`, `I2F`, `F_INN` and their stack and
  array forms). Each part is built only when the program has the instruction
  it serves (`generate` on `PIPELN` in `processor`, `core`, `ula`); without the
  directive every file is as before, proved equivalent to the circuit
  before. C++: `#pragma yanc pipeln n`. The ISS models options 2 and 4;
  `wave_map.py` takes an instruction moved into a slot as part of the
  statement before. Measured on F43's EMB_2 (Cyclone V): 66.8 MHz without
  the directive, and a prototype of option 1 at 86 to 88 MHz; on
  `sapho_all`, held by the float normaliser, options 1 and 2 change nothing
  (about 39 MHz); on F43's float program with no float divider, `#PIPELN 4`
  took the clock from about 54 to 68 MHz and `#PIPELN 5` to 79 MHz, for 15 %
  more cycles in its float computation (docs/design/pipeline.md). New tests `cmm_pipe1`,
  `cmm_pipe2`, `cmm_pipe4` (one option each, outputs worked out in the
  header, equal on the RTL and the ISS) and `pipe_range` in NegTests
  (cmmcomp and asmcomp).
- **The local arrays share memory by their life inside the call (#236).**
  An array is in use from a write that can reach a point to a read that can
  follow it, a loop with an access counting whole; two arrays take the same
  words when they are never in use at the same time, in one function or
  across a call made while one of them is. cmmcomp records the reads and
  writes, the loops and the calls as the walker emits them (`ovl_note`) and
  packs the arrays by the conflicts, the largest array first. A
  temporary array may also live inside a global array while the global is
  not in use: the analysis builds the program's flow from the lines (jumps,
  calls as summaries of their callees, RETs, the `#PRACA` restart point),
  follows each global word by word across functions and main's loop, and
  knows two loops: `for (k = 0; k < N; k++) g[k] = e;` with no read of g
  rewrites it whole, and `l[k] = e` after the last read of `g[k]` writes l
  over g index by index (and `g[k] = e` after the last read of `l[k]`).
  A status function counts too: a RET right after `LOD c` returns c, and a
  call whose value a JIZ or JNZ tests right away needs, on each branch, only
  what that branch reads, less what the callee always rewrites before that
  kind of return (`ok = calcula(); if (ok) ...`). The work is a new module,
  `arrlife.c`. The Wiener online program of F43 goes from 2 049 to 1 893
  words of data memory, the same as the hand-written variant of session
  F43: its six work arrays live inside `PHH`, `PLL` and `WQA`. New tests
  `cmm_arr_live` (8 words for 21), `cmm_arr_glob` (no word of its own for
  18) and `cmm_arr_stat` (the status function), which ten wrong layouts,
  tried by hand, all break;
  `cmm_arr_ovl` and `proc_rls` keep their layout. Found on the way and
  fixed: a temporary array written and never read could take the words of
  one in use; word 0 of an array reached by a plain `LOD`, `SET` or
  `F_MLT` was not counted; a function's last `RET` was taken as outside
  it. docs/language-cmm.md, docs/design/local-arrays.md.
- **C± has `static` and `const` for arrays, and the local arrays of
  different functions share memory (#234).** A local array of a function
  other than `main`, with neither word, lives only during the call: cmmcomp
  puts all of them in one area, `__ovl`, where a function's arrays start past
  those of every function that can be running when it is called (from the
  calls it records for the recursion check), so the arrays of functions that
  never run at the same time take the same words. The `#PRACA` restart point
  empties both stacks, so an interrupted function never resumes and adds no
  overlap. `static` keeps what the function wrote from one call to the next,
  as every local array did before; `const` is never written (an error
  otherwise) and needs its values. The locals of `main` and the globals keep
  their own words. asmcomp reads the new directive `#arrayo <name> <type>
  <size> <base> <offset>`, an array in the words of another, and checks the
  base, the end and the name; `asm_reach` keeps `__ovl` while one of its
  arrays stays. The insertion after `#PRNAME`, which `__dirac_tmp` already
  did, is one function, `asm_after_prname`. In the waveform (`--wave-arrays`) an array
  in `__ovl` shows only its own writes: its mirror follows the stores into
  it, and `wave_map.py --vcd` checks that an element of any array changes
  only when an instruction stores into that array (`cmm_arr_ovl` is
  compiled with `--wave-arrays` by the regression). In the tests: `cmm_arr_ovl` (7
  words for arrays of 16), `proc_rls`'s `Px` and `K` move into `__ovl`
  (golden.asm, no word saved: they are in one function), and five negative
  fixtures for cmmcomp and three for asmcomp. docs/language-cmm.md.
- **The text screens take five VESA modes and a history (#232).**
  `myVGAText` and `myADV7513Text` have `RESOLUCAO` (480, 600, 768, 960 or
  1024: 640 x 480 to 1280 x 1024, 80 x 30 to 160 x 64 characters; 480 when
  not given, so current users are unchanged) and `HIST_LINES` (0): the lines
  that left the top of the screen are kept, -126 shows one line further
  back and -125 one line forward, and any other word brings the picture
  back to the end of the text. The modes, the dark lines of 800 x 600, the
  history and the HDMI wait per mode are Dênis Magno's (2026-12-08), taken
  in with the outputs left as logic and the scroll codes moved into the
  range kept for screen commands. The scan no longer multiplies a line by
  the columns for every pixel: it steps the memory address of its line, and
  the cursor keeps the address of its own, so a character is written with
  no multiply, and -127 walks to its line one a cycle; at 640 x 480 the
  picture is the same as before, cycle by cycle. A scroll shows from the
  next frame. The block alone on the DE10-Nano's Cyclone V: 207 ALMs and
  174.8 MHz at 640 x 480 (Dênis's 208 and 135.2), 273 ALMs and 152.1 MHz at
  1280 x 960 with 30 lines of history (his 257 and 90.9, under the 108 MHz
  the mode needs). Simulated in every mode, not yet run on a board.
  docs/peripherals.md,
  docs/design/vga-text.md section 6.
- **The random differential test runs `TOM` and `CAD` (#222).** The ISS and
  `Scripts/iss/tb_iss.v` model the same partner on every link: on a `TOM`
  link it takes each word offered, on a `CAD` link it offers word after word,
  each after a number of cycles that the transfer's count, the link and the
  seed fix. The ISS follows the link logic of `core.v`: the jump to itself
  while waiting, and the two flip-flops on the partner's bit unless the link
  is `#LKSYNC`. `rand_asm.py --link` writes `TOM k` and `CAD k` on links 0
  to 2, and `iss_diff.sh` gives it to one seed in four (3, 7, 11, ...); a seed
  without `--link` writes the program it wrote before. The trace has a new
  line, the word the partner of a `TOM` link takes. `iss_mutants.sh` has four
  mutants of the link logic. For a program that talks to a circuit (F43),
  `sapho_iss -p <file>` reads the partner from a file: a latency per `TOM`
  link, records of `CAD` words that a trigger link loads, and answers that a
  word taken on an ask link selects; a `TOM` or `CAD` on a link the file does
  not serve stops the ISS with a message. `tb_iss.v +P` reads the same file,
  and `iss_diff.sh` uses one, written by `rand_asm.py --partner`, on the
  seeds 7, 15, 23 and on. docs/design/iss.md.
- **The random differential test runs under Verilator too (#223).**
  `Scripts/iss/iss_diff.sh -V` builds each program's testbench with
  Verilator as well and compares its trace with the ISS's, as it does for
  Icarus; the regression runs seeds 1 to 8 that way. The link failure that
  had kept it out is MSYS2's libstdc++, which `-D_GLIBCXX_ASSERTIONS`
  (`Scripts/env.sh`, #117) already works around for the other Verilator
  calls.
- **The integer division by zero is checked under Verilator too (#34).**
  `test118` is `test116` with its input as a `.in` file, which sends it to
  the C++ phase's Verilator step: the quotient and remainder of a division
  by zero, defined in the instruction reference, come out the same as under
  Icarus.
- **`Scripts/check_isa.py` holds every field of a decode row to the
  instruction table (#33).** Each row of `SAPHO/instr_dec.v` already had its
  opcode and its ALU operation checked; now its control lines (push, pop,
  memory write, input, output, indirect read and write, FFT order) must be
  what the row's columns in `Compilers/common/isa.tsv` say, so a row that
  pops when the table says it does not fails the regression before any
  program runs.
- **An instruction-set simulator, and random programs that compare it with
  the RTL (#32).** `Scripts/iss/sapho_iss.c` runs a program from its memory
  images, written from `Compilers/common/isa.tsv` and the ALU references of
  `Scripts/hw/tb_ula.v`, not from the Verilog; `Scripts/iss/rand_asm.py`
  writes random programs that keep to where the processor is defined;
  `Scripts/iss/iss_diff.sh` runs each on the ISS and under Icarus and
  compares the fetch address, the data-memory writes, the input reads, the
  outputs and the depth of both stacks, cycle by cycle, half of them with
  interrupts. The regression
  runs seeds 1 to 40; `Scripts/iss/iss_mutants.sh` breaks `core.v` or
  `instr_dec.v` in one place at a time and expects the comparison to fail.
  Verilator (#223) and `TOM` and `CAD` (#222) came after, in the entries
  above. docs/design/iss.md.
- **A division keeps the accumulator, and its first slot takes the SET or
  PSH before it (#113).** `DIV`, `MOD`, `F_DIV` and their stack forms only
  start the divider; `QUO`, `REM` and `F_QUO` get their own opcodes (111 to
  113) and write the result. Both compilers then move the `SET` or `PSH`
  right before a division into its first `NOP` (`asm_divslot`, the last
  pass before `asm_share`): `SET x; F_DIV y; NOP; NOP; F_QUO` is now
  `F_DIV y; SET x; NOP; F_QUO`, one word and one cycle less. In the
  hardware, three decoder rows and the ALU operation 52 for a float
  division's start, which passes the accumulator and tells a divider shared
  with `DIV`/`MOD` that the division is a float one; no register and no
  data path. asmcomp takes in a slot any instruction that does not jump,
  wait on a link or divide, and refuses the others (new error, NegTests
  `div_slot`). The moved `SET` or `PSH` keeps its own source line, so the
  waveform's line view goes back to it for one cycle; `Scripts/wave_map.py`
  holds it to the statement before the division.
  docs/design/pipeln-and-division.md section 4.5.
- **C± has `--`, `++x`, `--x` and the compound assignments (#208).** `x--`
  and the prefix forms on int and float scalars and elements, as a
  statement, inside an expression (the postfix form gives the old value,
  the prefix the new) and as the step of a `for`; `+=` `-=` `*=` `/=` `%=`
  `&=` `|=` `^=` `<<=` `>>=` `>>>=` as a statement or a `for` step, on a
  variable or an element. The compiler only: `x op= e` is written as
  `x = x op (e)`, `x--` as `x++` with -1, so no instruction is new. An
  element's index is computed for the read and for the write, and one
  with a call, a `++` or an input read is refused (new error,
  NegTests `opassign_index`); `--` on a `comp` is refused as `++` is
  (`decr_complex`). New test `cmm_opassign`, every form against the same
  program compiled by gcc. docs/language-cmm.md lists them.
- **`INC k`, k = k + 1 in one word (#203).** A loop counter's `LOD k;
  ADD 1; SET k` is now `INC k` (opcode 109; `P_INC` 110 pushes first), in
  both compilers (`asm_inc`, after `asm_jnz`): two words and two cycles less
  each, 5.3 % of the cycles of the five programs of #91 and 18 % of
  proc_rls's. It runs on the ADD's adder, whose second input takes 1 instead
  of the accumulator the cycle INC executes (a mux on the integer adder only,
  off the float add's path, and a flip-flop that selects it), and writes k a
  cycle late at an address it keeps: MDATAW + 1 flip-flops and an address
  mux, only in a program that uses it. Fitted on sapho_all (Cyclone V, seeds
  1 to 3), the same Fmax within the seeds' spread (38.73 MHz mean with the
  1 loaded into the accumulator instead, 38.29 with this form) and 6 ALMs over
  no INC in synthesis, against that form's 16. The
  instruction right after an INC must not write a data word nor read k:
  asmcomp refuses it (two new errors, NegTests `inc_write` and `inc_read`),
  and a `#PRACA` pulse during an INC drops its write. 54 C± goldens change,
  three lines to one per INC; the golden maps also carry the new share of
  the instruction set; `size_baseline.txt` follows; twelve endless loops
  (dirac_assign, for_loop, sapho_all and nine `cmm_*`) write more lines in
  the simulated time, and their sim references gained those lines at the
  end, none changed. `Scripts/wave_map.py` takes a variable's change
  at the word after an INC of it; the waveform of a variable that shares its
  word follows its INCs too, a cycle late, as it follows its SETs; and `P_INC`, reached only in a Dirac loop,
  is an exception of sapho_all's block check. The table gained the operand
  effect `rw`. docs/design/inc-in-place.md has the record.
- **Values kept in step by hand are now checked (#185).**
  `Scripts/check_isa.py` (step 3 of the regression) fails when the cycles of
  a divider disagree: `IDIV_STG`/`FDIV_STG` in `ula.v`, the `STG` defaults of
  `ula_idiv`/`ula_fdiv` and the words the compilers give a division
  (`ASM_DIV_WORDS_INT`/`_FLT`). A divider one stage longer than the
  compilers think made QUO, REM and F_QUO read a cycle early, silently.
  `ula_fmlt` and `ula_i2f`, whose rounding bits are written for G = 3, stop
  the elaboration at any G other than 0 or 3, and `instr_dec` at any
  `NBOPCO` other than 7, since its rows compare 7-bit constants (#173).
  `core`'s `MDATAW`/`MINSTW` defaults are 6, the `$clog2` of `processor`'s
  64 words, as its one default set says (they were 9; the generated
  processor always passes both, so no processor changes).
- **The ALU operation numbers are checked (#174).** `Scripts/check_isa.py`
  takes the operations' names from `ula.v`'s output muxes and fails when a
  row of `instr_dec.v` runs another operation than its mnemonic names, or
  when a `6'dN` anywhere in `ula.v` does not name operation N on its line;
  the simulation's rounding-error `case` now writes its labels as `6'dN` with
  their names, so it is checked too. `core.v`'s `OP_TOM` and `OP_CAD`, written
  in two modules, are checked in both (only the last copy was).
- **The C++ tests check their waveform's tables and tracks (#87, first
  part).** The CPP phase of `Scripts/regress.sh` runs `Scripts/wave_map.py`
  as the CMM phase does: the tables agree with each other and with the
  `.asm` for every test, and for every Icarus run the source-line and
  instruction tracks show the same address at each change, a variable
  changes only at a `SET` of it or at a store through a pointer, and a
  variable written with `out` is the word that comes out. The rules that
  tie each instruction to a source line that can have produced it stay
  C±'s: on C++ they need rules of their own, which #87 keeps open.
- **asmcomp says what processor came out (#57).** At the end of a run, one
  block: the word, the float's format or none, whether there is a
  multiplier and a divider (int, float or both), each stack's depth and
  where it came from (worked out, set by a directive, or the default of
  128 because it could not be worked out), and the size of the two
  memories. The fallback to 128 is a warning since #54. Something stable
  for AURORA's TASM panel to show.
- **`myADV7513Text`, the text screen through an ADV7513 HDMI transmitter.** `SAPHO/myADV7513Text.v` is
  `myVGAText` (the same words, `toma` link and pins) plus the I2C writes
  that set up an ADV7513 HDMI transmitter after each reset, so a program
  written for the VGA screen runs unchanged. One clock, the pixel clock:
  the I2C is timed by the scan's lines, eleven writes, no state machine.
  `Boards/DE10-Nano/hdmi_text/` is a whole Quartus project for the
  DE10-Nano (top, PLL, `.qsf`, `.sdc`, a C++ program that writes a test
  card). Tested by `Scripts/hw/tb_adv7513text.sh` and the regress pass
  `ADV7513TEXT`; not yet run on the board (docs/design/adv7513-text.md).
- **`JNZ`, jump if the accumulator is not zero (#78).** The bottom of a
  loop tested at the bottom, `JIZ x; JMP y` with `x` right after the
  `JMP`, is now one `JNZ y`: one word less, and one instruction less
  executed on each turn.
  cmmcomp and cppcomp write it as their last pass, and `SAPHO/core.v`
  builds the jump only when the program uses it (parameter `JNZ`). In
  the regression's C± programs, 158 pairs in 16 programs became a `JNZ`
  (95 in `dirac_shapes`).

### Changed
- **A local array with values, of a function other than `main`, needs
  `static` or `const` (#234).** Its values are loaded once, with the memory;
  without either word the array now lives only during the call, in words
  other functions reuse, so cmmcomp refuses it and says which word to write.
  The tests that had one: `ArcTan` and `Seno` (`const`, a table only read),
  `cmm_cov_misc` (`const`, also in `Scripts/cov_tests.py`) and `cmm_braces`
  (`static`, it checks the value kept from the first call); their assembly is
  unchanged, and their golden_map.txt lose the warning the local had.
  NegTests `ini_local` and `file_init_local` check the error now, and
  `ini_main` the warning, which stays for the locals of `main`.
- **A routine nobody calls in a hand-written `.asm` is not in the
  processor (#175).** cmmcomp and cppcomp already dropped the code no path
  reaches; asmcomp now does it too for an `.asm` with no compiler tables
  beside it, so an uncalled routine with `DIV` no longer brings the divider.
  It works on a copy: the routine stays in the user's file, and each
  dropped line is an empty one in the copy, so the line numbers stay the
  user's.
  The `.asm` a compiler wrote is assembled as before.
- **A jump over a block the compilers emptied leaves (#38).** `asm_reach`
  runs a second time, after `asm_callarg`: a block whose store `asm_unread`
  took out and whose value `asm_callarg` then dropped is empty, and the jump
  over it went to the next instruction (the default of a `switch` in
  `cmm_names`, one word less). In C++ the second pass drops arrays only the
  removed code used: `test98` loses 259 (its `__str` strings), `test99`,
  `test112` and `test113` one each; no instruction changes there.
  Goldens changed on purpose: `cmm_names` (`golden.asm`, `golden_map.txt`).
- **`log` no longer brings `F_SU1` (#178).** `float_log.asm` computes
  `m - 1` as `F_ADD -1.0`, the same sum `F_SU1 1.0` gave, on the adder the
  routine uses anyway: a program with `log` and no subtraction of its own
  has one decoder row and one ALU input less (79 gates fewer in `cmm_log`,
  Yosys without abc), the same instructions and cycles, and one data word
  more (the constant -1.0). The integer `NEG` that negates the exponent
  stays: dropping it would cost two words and two cycles a call for a
  negator most programs have anyway. Goldens changed on purpose, the
  `F_SU1 1.0` line and the counts of the map only: `cmm_catan`, `cmm_clog`,
  `cmm_cov_lib`, `cmm_exp`, `cmm_log`, `cmm_pow`, `sapho_all`,
  `sapho_all_a`, `sapho_all_b`.
- **The waveform is FST (#217).** The testbench writes `<name>_tb.fst`, and
  the manual's commands run `vvp -fst` and Verilator `--trace-fst`. On three
  tests the FST was 7 to 34 times smaller than the VCD; both AURORAs already
  simulated to FST. `gen_gtkw` reads FST (and still VCD, told apart by the
  first byte) with GTKWave's libfst, now in `Scripts/libfst/`, so the
  runner scripts no longer make a header-only VCD nor call `fst2vcd`;
  `gen_gtkw --vcd <in.fst>` writes the whole FST as text VCD, which is how
  the regression's `stack_check` and `wave_map.py --vcd` read it. The
  regression simulates to FST (`IVERILOG_DUMPER=fst`). Building now needs
  zlib (with MSYS2's gcc on Windows, linked statically into gen_gtkw.exe;
  `zlib1g-dev` on Debian and Ubuntu).
- **The processor is written beside its source (#199).** `yanc`, `cmmcomp`
  and `cppcomp` wrote by default into `./<name>/`, a folder named after the
  program under the folder the command ran in; a project that keeps each
  processor in its own folder, as AURORA does, got `filtro/filtro/filtro.v`.
  The default is now the source's own folder, wherever the command runs:
  `yanc filtro/filtro.cmm` writes `filtro/filtro.v`, its memories and its
  testbench, which reads `./input_N.txt`. `-o` is as before. The files
  without the program's name (`prog_log.txt`, `src_lines.txt`,
  `app_log.txt`, `trad_opcode.txt`, `output_N.txt`) mean one program per
  folder, or `-o` for each. The README quick start, the manual and the CI
  steps that run them lose their `cd my_program`, and `gen_gtkw` takes `.`
  instead of `..`.
- **A data stack of 32 words or more goes to block RAM (#170).** The stack
  read its top asynchronously, which no block RAM does, so Quartus built it
  in flip-flops and a mux, on the Cyclone V too. From 32 words the top is now
  read at the clock edge before, at the address the pointer is about to take,
  with a bypass for the word a push writes; it is a register in the cycle it
  is used, as before, so STI and ISI keep using it as their address. Quartus
  23.1, a fit of test21 (C++ with recursion, 128 words, seed 1): Cyclone V
  2942 to 893 ALMs, 5353 to 1291 registers, Fmax 71.99 to 73.01 MHz;
  Cyclone IV E 6857 to 2019 logic elements, 52.92 to 52.60 MHz (one seed
  each; the worst path is MLT's). Synthesis of sapho_all with its stack
  forced to 32, 64 and 128 words: Cyclone IV 7148 to 5508, 8878 to 5509,
  12377 to 5516 logic elements. Below 32 words the stack is as it was: there
  its bypass and registers cost more than it saves (sapho_all at 8 words,
  Cyclone IV, 5822 to 5889; two C++ tests at 16 and 20 words grew by 9 and
  17 ALMs). The whole regression passed with the new read on every stack.
- **Each stack exactly as deep as the program goes (#145).** asmcomp gave
  every stack it sized a word more than the program's deepest point: the
  simulation's `fl_full` rose when a stack became full, not when it
  overflowed, and the regression fails a run that raises it. `fl_full` now
  rises on an overflow (a push with the stack full, a pop of an empty one),
  counted in simulation apart from the pointer, which wraps at a full
  power-of-two depth and still reads the right word; the hardware is the
  same. So `asm_depth` returns the peak itself, at least 1, and a stack's
  pointer has at least one bit. Every processor whose depths are worked out
  loses a word of each stack (cmm_depth: 4 and 3 to 3 and 2). The waveform
  shows each stack's words held (`pointeri`, no longer a wrapping pointer),
  a new `fl_top` while it is full, and the overflow under its own name:
  `fl_full` is now `fl_overflow`, an error and never a normal state. A tool
  that reads the old name (AURORA's waveform) has to change with it.
- **One choice of the next instruction's address (#169).** The fetch
  address was chosen in prefetch and instr_fetch, and the PC chose again
  what to load, a second mux that always gave the same address. The PC now
  loads the fetched address + 1; `pc_lval`, `pcl` and prefetch's `pc_l` are
  gone. Yosys: a program with a call, a return and an interrupt point 44 to
  36 LUT4 (8-bit addresses). The smallest processor, sapho_min, went from
  18 to 19 LUT4: the fetched address carries the fetch's reset term, which
  the PC's own reset makes redundant but Yosys keeps; Quartus maps both to
  7 ALMs, and `cells.txt` now holds 19.
- **A link writer offers the accumulator itself, without an interrupt
  (#171).** `toma_dado`'s register loaded the same value as the accumulator
  on the same edge, and the accumulator holds it while TOM waits; only an
  interrupt, which can leave TOM mid-wait, tells them apart. Without
  `#ITRAD` the register is gone: 32 flip-flops fewer in a 32-bit writer
  (link_envia 82 to 50, lk_fan_w 83 to 51, Yosys). The LINK, LINK2 (two
  clocks) and LINK3 projects give their sequences.
- **No reset on the ALU's two input data registers (#172).** `stkr` (the
  popped word) and `ior` (the word read from a port) were reset, though the
  registers that pick them (`popr`, `req_inr`) are, so their value in and
  right after a reset is never read. No area changes in Yosys (a
  synchronous reset is free in its flip-flop); in simulation both show X
  until their first load, which reaches no output.
- **The link number on its own bits (#172).** With two or more links of a
  kind, TOM k and CAD k compared the whole operand with each k and indexed
  by it; asmcomp makes NLINK the highest number + 1, so the low
  `$clog2(NLINK)` bits are the number. Yosys: the fan-out processor of
  LINK3 228 to 224 LUT4, the fan-in one 1664 to 1662; LINK3 simulates to
  its sequences.
- **io_ctrl builds its output side only with OUT (#172).** A program that
  only reads had `en_out` and `addr_out`, the latter loading every
  instruction's operand; they now exist only with OUT, and `addr_out` loads
  in OUT's cycle and holds. No area changes (synthesis already removed them,
  since the generated top leaves them unconnected); the RTL now says what is
  built, and the port number stops toggling between outputs.
- **The normaliser's shift without its dead cap (#163).** The shift was
  the leading-zero count held at W-1, but the count passes W-1 only for a
  zero mantissa, and then the result does not read it. The cap, a compare
  and a mux between the count and the shift on the float add's path, is
  gone; no result changes (I2F on every 16-bit word, 200,000 F_ADD and
  F_SU2 pairs, three levels). The clock is not measured.
- **F_ROT without the normaliser (#159).** `sqrt()`'s first guess built
  the mantissa 1 and let the normaliser shift it up; the result is an exact
  power of two, always in range, so `ula_frot` now writes the final word and
  F_ROT is a term of the output mux. It gives the old results on every
  16-bit word at the three levels. Yosys: F_ROT alone 72 to 66 LUT4 (78 to
  66 at level 0); with F_ADD within noise. Like #158, it takes one leg off
  the leading-zero count, on the float add's path; the clock is not
  measured.
- **F_SCL and XPO at the exponent's width (#161).** F_SCL (`exp()`,
  `ldexp`) added k to the exponent and compared at the word's width; a k
  wider than EXP+1 bits saturates whatever the exponent, so it now adds at
  EXP+2 bits and saturates a wider k by its sign. XPO (`log()`) adds its
  constant at EXP+1 bits and sign-extends. Both give the old results on
  every case tried (1,076,224 F_SCL cases and all 65,536 XPO words at 16
  bits). Yosys (32 bits): F_SCL 175 to 110 LUT4; XPO unchanged, synthesis
  already narrowed it.
- **F2I shifts with the shifter of SHL, SHR and SRS (#156).** F2I shifts
  the mantissa by the exponent with a barrel shifter of its own, the same
  circuit as `ula_shift`'s, and the two never run in the same cycle. When
  a program has both, `ula_shift` does F2I's shift too, as an SHL or an
  SHR, behind muxes on its word and amount. Yosys (LUT4, 32 bits, `#FROUND`
  2): SHL and F2I 561 to 492, SRS and F2I 612 to 534; either alone
  unchanged. A program with F2I and SRS only, simulated against the float
  format's definition, converts 11 values right.
- **One negator for NEG, NEG_M, ABS and ABS_M (#157).** The four were four
  modules, one negator each on the accumulator or the memory word, and one
  runs per cycle. They now share one negator, behind an operand mux only
  when the program has a memory form and an accumulator form; ABS is the
  negator's output or its input by the sign. Yosys (LUT4, 32 bits): NEG and
  NEG_M 200 to 166, the four 223 to 197; one form alone, and NEG with ABS
  (which synthesis already merged), unchanged. `ula_neg` and `ula_abs` are
  gone. The integer divider, which negated its quotient and its remainder
  apart though one is read per cycle (QUO or REM), picks first and negates
  once when the program has DIV and MOD: 2697 to 2663.
- **SGN and I2F share that negator (#193).** SGN negates the accumulator
  and I2F, at `#FROUND` 1 and 2, takes its operand's magnitude: the same
  `-x` as NEG and ABS. When a program needs an operand mux (a memory form
  and an accumulator form, of NEG/ABS or of I2F), SGN, NEG, NEG_M, ABS,
  ABS_M, I2F and I2F_M now read one mux, and synthesis keeps one negator.
  Yosys (32 bits, LUT4, mean of three mappings, since one alone moves by
  about 10 on the same logic): SGN, NEG and NEG_M 210 to 176; I2F, I2F_M,
  ABS and ABS_M 607 to 509 at `#FROUND` 2 and 370 to 339 at level 0; other
  mixes within the mappings' spread. Proved equivalent to the ALU before
  (Yosys SAT, 16 mixes at levels 0 and 2), and `tb_ula` passes. The
  integer divider keeps its own `|in2|`: sharing it saves 41 only with DIV,
  ABS and ABS_M, and would put the mux before the divider's first row.
  Quartus 23.1 on `sapho_all` (Cyclone V 5CSEMA5F31C6, seed 1): 3285 to
  3255 ALMs, Fmax 37.10 to 37.07 MHz, within one seed's noise; the worst
  path is the float add's, which the change does not touch.
- **I2F counts and shifts once (#155).** At `#FROUND` 1 and 2 I2F counted
  the leading zeros of the bits above the mantissa and shifted, and its
  result went through the normaliser's count and shift again. In a program
  with no add (F_ADD, F_SU1, F_SU2), I2F now counts the whole word and its
  result takes the normaliser's direct path, as F_MLT and F_DIV do, so the
  ALU builds one count and one shift, not two. With an add the count is
  built anyway, and I2F stays as it was. Yosys (32 bits, LUT4, mean of
  three mappings): I2F 373 to 302 at level 1 and 442 to 345 at level 2;
  I2F and I2F_M 408 to 335 and 482 to 377; I2F and F_MLT at level 2, 2030
  to 1966; I2F and F_ADD unchanged (1028, 1031). Proved equivalent to the
  ALU before (Yosys SAT, every mix with the new path at levels 1 and 2, the
  rest at level 0); a wrong exponent is caught. `tb_ula` runs once more at
  levels 1 and 2 without the adds, the only ALU that builds the new path.
- **One divider array for DIV/MOD and F_DIV (#151).** The integer array and
  the float one never hold live data at once. In a program with an integer
  division and a float one, F_DIV now runs in the integer array (NUBITS
  rows, the mantissas zero-extended; its quotient is the top rows', its
  sticky the rest), and takes the integer's 5 cycles: the compilers give
  such a program's F_DIV one `NOP` more (`asm_divseq`, `asm_div_program`),
  and asmcomp's first pass tells its second what to expect. A program with
  F_DIV alone keeps its own 4-stage array and its four words. Yosys (32
  bits, LUT4, mean of three mappings): DIV, MOD and F_DIV 3735 to 3105 at
  `#FROUND` 2, 3561 to 3102 at level 0. Quartus 23.1 on `sapho_all`
  (Cyclone V 5CSEMA5F31C6, seed 1): 3255 to 2593 ALMs, 1026 to 832
  registers, 3 DSP blocks before and after, Fmax 37.07 to 38.57 MHz (one
  seed each, within the seeds' spread; the worst path is still the float
  add's). Goldens changed on purpose, each by a `NOP` after every F_DIV and
  the addresses that follow: `cmm_cov_ops` (234 F_DIV), `sapho_all`,
  `sapho_all_a` and `sapho_all_b` (7 each), their `golden_map.txt` and
  size baselines. `tb_ula` now runs every level once more without DIV and
  MOD, so both dividers are simulated.
- **NRM as a shift (#160).** `ula_nrm` was `in/NUGAIN`; NUGAIN is a power
  of two, so it is now `in >>> K` with 1 added back to a negative input that
  has a remainder, which truncates toward zero as the division did. It
  saves nothing: Yosys (107 to 107 LUT4) and Quartus (sapho_all, 3189 to
  3190 ALMs) already turned the division into that; it keeps the datapath
  free of a `/` whose cost depends on the synthesiser.
  `Scripts/hw/tb_nrm.sh`, in the regression, checks it against the division
  for every 8-bit input and NUGAIN 1 to 64.
- **No F_MLT or F_DIV leg before the normaliser's leading-zero count at
  `#FROUND` 1 and 2 (#158).** At those levels both always take the direct
  path, but their legs in front of the count were built and read by
  nothing; they sat on the float add's path, the processor's slowest. Now
  built only at level 0. Area (Yosys, LUT4) moves within its noise, from -36
  to +5; level 0 is unchanged. The clock is not measured yet.
- **One int-to-float converter for I2F and I2F_M (#154).** The same as
  #153 for the other direction: one `ula_i2f` behind an operand mux when a
  program has both forms (I2F also serves F_INN and PF_INN). A program with
  both goes from 667 to 521 LUTs at `#FROUND` 2 and from 322 to 297 at
  level 0 (Yosys, 32 bits, LUT4), the converter being cheap at level 0;
  one form alone is unchanged. `tb_ula` passes at every format and level.
- **One float-to-int converter for F2I and F2I_M (#153).** The ALU built
  two `ula_f2i`, one on the accumulator (F2I) and one on the memory word
  (F2I_M), though one operation runs per cycle. A program with both now
  gets one converter behind a 32-bit operand mux; a program with one form
  is as before, with no mux. Measured with Yosys (32 bits, LUT4): a program
  with both goes from 705 to 423 LUTs at `#FROUND` 2 and from 699 to 417 at
  level 0; one form alone is unchanged. `tb_ula` passes at every format and
  level.
- **SAPHO's Verilog passes Verilator's lint, and the regression keeps it so
  (#35).** `verilator --lint-only -Wall` on sapho_all gave 50 warnings.
  The dead ones are gone: `sw` and `mem_wrb` (processor.v), `rf`, and the
  unused parameters `NBOPCO` of the ALU's input controls and `MDATAW` of
  `instr_dec` (core.v, instr_dec.v), `m_in` of `ula_frot`, and the missing
  newline at the end of three files and of the top asmcomp writes. The rest
  is meant, and `Scripts/hw/lint.vlt` waives each with its reason; the
  regression runs `Scripts/hw/lint.sh`. Two constants that Quartus saw as
  32-bit values cut to 8 bits (the normaliser's shift cap, `F_ROT`'s
  exponent) are written at their width. `mem_instr`'s write that never
  happens stays: without it Quartus 23.1 warns three times that the ROM's
  write port has no driver, with the same memory and area (measured on
  sapho_all), and its comment now says so. No behaviour changed;
  `tb_ula` and `tb_alu` pass.
- **What the processor gives at the edges is written down (#34).** An
  integer division by zero gives -1 for a dividend of 0 or more and 1 for a
  negative one, and the dividend as the remainder, which is what the divider
  already did: it is now the defined result, in C±, in C++ and with
  constants alike, and `Scripts/hw/tb_ula.v` and `tb_alu.v` check it
  instead of skipping a zero divisor. The instruction set page also says
  what a shift by `NUBITS` or more gives, how a data address past the
  memory wraps, and that a numeric jump target is cut, not checked. In C++
  an `unsigned` divided by zero gives the largest `unsigned`.
- **cppcomp pastes small plain functions too, and `cin >>` is shallower
  (#67).** The expansion that took a method whose body is one `return`
  now takes plain functions as well, a `void` function whose body is one
  expression statement, and a body that calls `toma` or `cade`, which are
  one instruction each. `yanc_put` and `yanc_key`, the last level of every
  chain of `<iostream>`, are no longer called, and `yanc_term`'s number and
  word readers read the line in place instead of through `yanc_peek`. A
  `cin >>` of a number goes 5 calls deep instead of 7: test114 needs a call
  stack of 6 instead of 8, test111 of 7 instead of 9. Over the 115 C++
  tests, the `CAL`s fall from 1044 to 894 and the instruction words from
  28090 to 27990; 7 tests grow, by 102 words in all, where a pasted body
  is longer than its call and the function is still called elsewhere.
- **One `fatal()` in asmcomp and in cppcomp (#99).** asmcomp's 49 errors
  written as `fprintf` and `exit` go through one `fatal()`, whose format
  attribute checks every call's arguments; its command-line errors, which
  print the usage after the message, through one `cli_fail()`. cppcomp's
  errors of the run (a table or the `.asm` that cannot be written, a bad
  file name) go through `msg_fatal()`, and `#error` through the
  preprocessor's `pp_fail()`. No message and no exit code changed. The
  unused `MSG_ERR_OUT_OF_MEMORY` of asmcomp is gone (`xstr` says it).
- **cppcomp: enums as C++ has them, and `<limits>` on any float (#134).**
  An enum's name is a type (`Color c = GREEN;`), a value may be any
  constant (`= -1`, `= A + 1`), and an underlying type (`enum class E :
  unsigned`) is read. A variadic function says so instead of "syntax
  error". `numeric_limits<float>::max()` and `min()` are measured, not the
  constants 1e30 and 1e-30, which a 16-bit float cannot hold: with `#pragma
  yanc nubits 16` the header did not even assemble. `max()` and
  `infinity()` are now the largest float, 1.4e45 at the default widths.
  New tests cover what compiled and nothing ran (test108: `goto`,
  `static_assert`, the casts, `##`, `__VA_ARGS__`, `#pragma once`,
  `#warning`; test109: the `#pragma yanc` settings on a 16-bit processor;
  test110: the enums) and eight refusals the manual promises.
- **cppcomp: the forms the manual promises, and the refusals it owes
  (#131).** A class declared first (`class Node;`) and defined later is
  one type; a field may have two or more dimensions; a struct or class may
  be defined inside a function; `"ab" "cd"` is one string; a method may
  return `const char *`; `f(7).x` reads a member of the struct a call
  returns; a struct a call returns initializes a parameter with no copy,
  as C++17 has it; and a typedef inside a function stays there. Refused
  now, each with its message: an array of size 0 or less, a name declared
  twice in one block or named like a parameter in the function's body, a
  bitfield wider than the word, an overloaded virtual method, `&f` of an
  overloaded `f`, a call two overloads fit equally well, and a function
  named like a function template. `cout << float` writes exponents up to
  45 (it stopped at 38). Each `for` has its own scope, as in C++. Tested
  by test112, test111 and nine NegTests.
- **cppcomp tidied (#133).** One helper makes a compiler temporary
  (`new_temp_as`), one ranks how arguments fit an overload (`args_fit`),
  and `new` calls a constructor as every other object creation does. The
  passes both compilers run on their `.asm` are one function,
  `asm_passes` (`Compilers/common/asm_share.c`), so their order cannot
  drift apart. A `switch` tests each `case` with `EQU; JNZ` instead of
  `EQU; LIN; JIZ`: one instruction less per case. Dead code (`type_str`,
  the `fftsiz` and `itradd` fields, a parse-failure message no path
  reached) is gone, and the comments that described the code as it was
  say what it does now.
- **Opcodes 18 and up moved one place.** `JNZ` takes 18, next to `JIZ`
  (17), so the jumps stay together; `CAL` is now 19 and every opcode
  after it is one more than before, up to `S_SRS` at 108. Take
  `SAPHO/` and asmcomp from the same release: a `.mif` assembled by an
  older asmcomp runs as a different program on this `SAPHO/`.
- **Every mnemonic is three letters, with any prefix or suffix after an
  underline** (`F_ADD`, `LDI_V`, `SET_P`). `Scripts/check_isa.py`
  checks it on `Compilers/common/isa.tsv`; the table already followed
  it.
- **cppcomp takes names of up to 1000 characters, as cmmcomp (#66).** A
  longer name stops it with a message that says its length and the limit;
  before, it went through unchecked, and a parameter name over about 250
  characters was cut short without a word, a function template of 140
  crashed cppcomp, a function of 120 that returns a struct gave a wrong
  result, and a `#define` or macro parameter over 127 or 63 was cut.
  cppcomp no longer keeps a name in a buffer of fixed size, in the code
  generator, the parser or the preprocessor, and every allocation goes
  through `Compilers/common/xstr.c`, as in asmcomp and cmmcomp: its own
  copies of `xstrdup` and `xcalloc`, in four files, are gone. The
  preprocessor also reads a line of any length (one over 4095 characters
  counted as two and moved every line number after it) and takes a header
  with no newline at its end (its last line swallowed the next line of the
  file that included it). Test `test97` takes names of 1000 characters
  through the whole chain.
- **cppcomp has no table of fixed size left (#129).** Past 256 string
  literals, 4096 locals, 256 function pointers, 32 nested loops or 64
  nested scopes it stopped with an internal error in English; past 256
  template instances, 64 polymorphic classes, 256 static initializers or
  live objects, 64 parameters, 32 member initializers, 16 nested structs or
  classes, 32 macro parameters or arguments, 64 nested `#if` or 32 `-I`
  folders it dropped the rest without a word, or wrote past the table.
  Each table now grows (`XGROW`, `Compilers/common/xstr.h`). The one limit
  left is a rule of the language with its message: a template has at most
  8 parameters (`CPP_TPARAM_MAX`). An index of more than 16 terms is left
  as written instead of losing terms when its address is hoisted. An
  internal error now removes the outputs before it aborts, as an error
  does. Test `test98` passes each old limit.
- **The name-length message is the same in both compilers**: "that name
  has 1001 characters, and the most a name may have is 1000".

### Fixed
- **The manual on an int divided by zero** (review of the issues,
  2026-12-19). `docs/floating-point.md` still said the result is not
  defined; since #34 it is: -1, or 1 for a negative dividend, with the
  dividend as the remainder, as `docs/reference/instructions.md` and
  `docs/language-cpp.md` say. The same page now points to the ISS as the
  bit-for-bit model of the float (#226). The comment of `processor.v` on
  `$readmemb` under Yosys said Yosys ignores it; checked with Yosys 0.66, it
  reads it, and the guard is there because it would stop on the default
  file name (#179). `docs/design/burst.md` 5a item 2 no longer says the
  burst's word goes through the ALU.
- **asmcomp no longer pads an `.asm` again each time it assembles it**
  (#237, #240). It filled the slots of `#PIPELN` options 2 and 4 in the
  `.asm` it was given, and a second run took those `NOP`s for new slots:
  on `cmm_pipe2` the first run added 8 `NOP`s, the second 7 more. The
  compilers now fill the slots last in `asm_passes`, and asmcomp only on its
  work copy of an `.asm` written by hand, which it no longer rewrites. Found
  by the review of #242. The slots now count in the compiler's `num_ins`:
  `cmm_pipe2` 93 to 101 and `cmm_pipe4` 136 to 156 in `size_baseline.txt`,
  the same program as before.
- **An `OUT` no longer moves into an `MLT`'s slot** (#237, #240). The `OUT`
  puts out the acc after its own cycle, which in the slot is already the
  product, so a program with an `OUT` right before an `MLT` put out the
  product instead of the value before it; found by the regression at
  `#PIPELN 4`, where the same slot follows the normalised operations.
- **The waveform's rounding monitor (`delta_int`, `delta_float`) follows the
  slots** (#237, #240). With `#PIPELN` option 2 it compared an `MLT`'s own
  cycle, where the ALU gives back the acc, with the product, and showed an
  error that was not there; it now checks the result in the slot, against the
  inputs of the cycle before, and shows 0 in the operation's own cycle, for
  the `MLT` and, with option 4, for the normalised operations and `F_QUO`.
- **A `SET` before two `MLT`s in a row moves into the first one's slot only**
  (#237, #240). asmcomp moved it into the first slot and then again into the
  second, which left the first `MLT` with no slot and its product lost; found
  on the float program of F43 with option 4, which has the same slots.
- **`wave_map.py --vcd` no longer checks an output due after the last time
  recorded.** When a simulation stopped one cycle after an `OUT`, the port
  still showed the word before and the check failed; found running the
  regression at `#PIPELN 1` (#237).
- **asmcomp refuses a float too narrow for the multiplier or the divider
  (#191).** At `#FROUND 2` the float multiplier needs 4 mantissa bits and
  the float divider needs 2 at any level; narrower, their Verilog did not
  elaborate, and asmcomp built the processor anyway (an 8-bit float with 3
  mantissa bits and `F_MLT`, a 4-bit one with `F_DIV`). Now it stops with
  the minimum (two new messages, NegTests `fpfmt_fmlt` and `fpfmt_fdiv`),
  and docs/directives.md says so. Checked with `tb_ula.v` at 8/3/4,
  8/4/3, 5/2/2, 6/2/3 and 7/3/3: everything else elaborates and computes.
- **The costs of the mathematical functions in the manual match the
  compiler again (#214).** `docs/library.md` gave the costs of 2026-10-13;
  measured on main they differed (a data word more for every function, and
  `sqrt`, `log`, `tan`, `atan`, `tanh` in instructions). `Scripts/lib_costs.py`
  measures them with a written method and the regression checks the page
  against it, so the table moves with the routines.
- **asmcomp refuses a word that is not an instruction.** The scanner reads
  a mnemonic it does not know (`P_XPO_M`, where the set has `XPO_M`) as an
  operand, and an operand that no instruction or directive waited for was
  dropped: the line vanished from `trad_opcode.txt` and asmcomp said "good
  to go", so a typo in a hand-written assembly ran as another program. The
  first pass now stops on it with the line number, which also catches an
  operand too many (`NOP x`); the directives whose operand only the second
  pass reads (`#NDSTAC`, `#SDEPTH`, `#NUGAIN`, `#FFTSIZ`, `#LKSYNC`) take it
  explicitly. New error, NegTests fixture `unknown_mnemonic`.
- **asmcomp holds the port of an `INN` or an `OUT` to `#NUIOIN` /
  `#NUIOOU` (#177).** Only cmmcomp checked, so a hand-written assembly
  passed with `INN 5` and two input ports (accepted, with an address decoder
  of two ports), with an `INN` and `#NUIOIN 0`, and with a port past 255,
  which wrote past the end of asmcomp's table of used ports. The port is now
  checked at the end of the file, so a directive written after the
  instruction counts, and the table grows to the highest port. An operand
  that is not a non-negative integer is refused too (`INN x` was port 0).
  Three new errors, six NegTests fixtures (`port_*`).
- **asmcomp refuses a one-instruction program (#190).** It said "good to
  go" and wrote a processor whose instruction memory has one word, so its
  address has 0 bits and `core.v` did not elaborate (`operand[-1:0]`). The
  data memory is padded to 2 words in that case; the instruction memory is
  not, since no program the compilers write has one instruction (each
  starts with a NOP at address 0) and a padding word would disagree with
  the waveform's tables. New message `MSG_ERR_ONE_INSTRUCTION`, pt and en;
  NegTests `one_instruction` checks it.
- **F_SCL saturates as the normaliser does (#184).** At `#FROUND` 1 and
  2 the normaliser makes a result below the range the zero and one above
  it the largest float, while F_SCL (`x * 2^k`, used by `exp()`) stopped
  the exponent at its ends and kept the mantissa: `exp()` of a very
  negative x gave about `m * 2^-128`, not 0. F_SCL now follows the
  normaliser at those levels. At every level a zero stays a zero: at
  level 0 adding k to its exponent made a zero with a large exponent, and
  `ldexp(0, 200) + 1.0` gave 0 because F_ADD shifted the 1.0 out. Level 0
  keeps its exponent stopping at the ends, now written in
  `docs/floating-point.md`. `Scripts/hw/tb_scl.sh`, in the regression,
  checks each case at the three levels, and tb_ula's reference follows
  the new rule.
- **The rounding-error monitors show a division's real error (#183).**
  `delta_int` and `delta_float`, simulation only, compared the ALU's
  output with the inputs of the same cycle, but a division's result comes
  out STG-1 cycles after the inputs that started it, and at `QUO`, `REM`
  and `F_QUO` in1 is `mem[0]`: the waveform showed noise for every
  division. The monitor now keeps the inputs of the last cycles and, on
  the word that reads a division, compares with those of the division
  that started it; on the start it shows 0. The dividers' cycle counts
  are in `ula.v` once (`IDIV_STG`, `FDIV_STG`), for the dividers and the
  monitor. `Scripts/hw/tb_div_monitor.sh`, in the regression, checks
  100 / -7, 100 % -7 and 10.0 / 3.0. Nothing changes in hardware.
- **A `#PRACA` pulse empties both stacks (#188).** The pulse only sent
  the fetch to the `#PRACA` point: the return addresses of the functions
  it left and the words on the data stack stayed, so each pulse in the
  middle of a function left them behind. With a stack whose depth is a
  power of two the pointer wrapped over them; with any other depth it
  climbed past the stack, and the return address went X after three
  pulses with `#SDEPTH 3`. `core.v` now empties both stacks while `itr` is
  1, as the reset does, with priority over the push or pop of the
  instruction in decode (only in a processor with `#ITRAD`). The rules
  that go with it: cmmcomp refuses a `#PRACA` outside `main`, and asmcomp
  refuses a program whose stacks are not empty right before the `#ITRAD`
  point (new messages `MSG_ERR_PRACA_NOT_MAIN`, `MSG_ERR_ITRAD_DATA`,
  `MSG_ERR_ITRAD_CALL`, `MSG_WARN_ITRAD_UNCHECKED`, pt and en). asm_depth
  no longer adds the peaks after the point on top of the program's: each
  stack is as deep as the deeper of the two paths, so ProcDTW's data
  stack goes from 3 words to 2. A pulse during a `toma` wait is not
  undone (the first `toma` after the restart hands over the word offered
  before the pulse); the simulation warns of it, and an exception code
  waits for #36. `Scripts/hw/tb_praca_restart.sh`, in the regression,
  pulses six times with both stacks full at depth 3 and checks the `toma`
  case; NegTests `praca_not_main`, `itrad_data` and `itrad_call` check the
  refusals.
- **`cheguei` rises at a `#TOAQUI` point reached through a return
  (#189).** The pin compared the address prefetch chose, and on a `RET`
  the return address is chosen after it, in instr_fetch: a marker right
  after a call, which the program reaches only through the callee's `RET`,
  never raised `cheguei`. It now compares the address the instruction
  memory gets. `Scripts/hw/tb_toaqui_return.sh`, in the regression, checks
  that `cheguei` follows that address cycle by cycle on such a marker; the
  project pass ITR (a marker reached by a jump) still sees it 9 times.
- **The text screens check their limits (#182).** myVGAText and
  myADV7513Text read a character from `w[6:0]` and myADV7513Text counts
  its writes in `c[10:7]`, so a NUBITS below 8 or a WAIT_BITS below 11
  indexed past their words without a sign; both now stop the elaboration
  with the rule in the message. myADV7513Text's write count was in two
  places (NREGS and the `cfg` table, whose default stood for write 10):
  write 10 has its own line now, and a NREGS that does not match the table
  stops the elaboration too. tb_vgatext and tb_adv7513text pass.
- **myKeyPS2 filters `ps2_clk` for the same time at any clock (#182).**
  The filter held a new level for a fixed 8 cycles, 320 ns at 25 MHz but
  only 80 ns at 100 MHz, while the frame timeout already followed
  `CLK_KHZ`. It now holds about 320 ns, never fewer than 8 cycles, so the
  clocks up to 25 MHz are unchanged. tb_keyps2 passes in its 8
  configurations and at 100 MHz.
- **An FFT array that is the whole data memory (#168).** v[k) reverses the
  index's low `#FFTSIZ` bits and keeps the ones above, which a memory of
  exactly 2^FFTSIZ words does not have: a program whose only data was an
  8-word FFT array with `#FFTSIZ 3` stopped Icarus with a reversed
  part-select. `core.v` now reverses the whole index then, and asmcomp
  refuses, with a message, an `#FFTSIZ` wider than the data memory's
  address. `Scripts/hw/tb_fft_size.sh`, in the regression, checks both.
- **myFIFO and myDCFIFO refuse a LENGTH they cannot hold (#180).** The
  pointers have `$clog2(LENGTH)` bits and wrap only at a power of two: a
  myFIFO of LENGTH 100 accepted 127 words and 27 of them read back wrong,
  with full, empty and usedw all coherent. A LENGTH that is not a power of two (or below 2 for
  myFIFO, 4 for myDCFIFO) now stops the elaboration with the rule in the
  message, by naming a module that does not exist (Verilog-2001 has no
  `$error`). `docs/peripherals.md` says the rule for both.
- **SAPHO: a RET in decode no longer wins over a reset or an interrupt
  (#164, #166).** The return address overrode the fetch address that
  prefetch had already chosen, 0 in a reset and the #ITRAD address in an
  interrupt: a reset in the middle of a run with a RET in decode went to
  the return address (from a stack the same edge empties), and an interrupt
  pulse was lost. The RET now takes effect only without either.
  `Scripts/hw/tb_ret_priority.sh`, run by the regression, builds a program
  with a call and an #ITRAD point and checks both: before the fix both went
  to address 4, the return address. Cost, measured with Yosys on that
  program: 5 LUT4 (39 to 44); the fix of #165 cost 2 (33 to 35).
- **SAPHO: no memory write and no input read during a reset (#165).** The
  instruction memory has no reset, so an instruction can sit in decode
  while `rst` is 1, and the decoder drove the data memory's write enable and
  the input FIFO's read from it: a reset in the middle of a run with a SET
  or STI in decode wrote a word, and with an INN popped one that was lost.
  `mem_wr` and `req_in` are now held at 0 in reset, a gate each.
  `Scripts/hw/tb_dec_reset.sh`, run by the regression, checks it: the old
  decoder fails all five cases (SET, SET_P, STI, INN, P_INN in reset).
- **cppcomp: the waveform shows a condition on its own line (#87).** A
  statement took the line the parser was on when it finished it: the test
  of an `if`, a `while` or a `for` showed on the line of its closing brace,
  and an `if` without `else`, finished only on the next token, on the line
  after it. `if`, `switch`, `while`, `do`, `for`, `case`, `default` and a
  label now take the line they start on (the `while` of a `do`). The
  programs do not change; over the 115 C++ tests, the instructions on a
  line that cannot have produced them, by `Scripts/wave_map.py`'s rules for
  C±, fall from 2773 to 1851, and the jumps among them from 281 to 2.
- **The stack depths of a loop of seven `else if` (#54).** The passes on
  the `.asm` read a line as at most 8 words, and the chain ends on one line
  of seven labels and the jump back: the jump lost its target, the walk
  found "the code runs off the end", and both stacks fell back to 128
  words (the issue reports 6,682 of the 7,668 logic elements of a HITS
  SAPHO on a Cyclone IV E taken by the two stacks). The five copies of that split are one function, with no limit, and
  such a loop gets depths of 2. When the depths cannot be worked out
  (recursion), asmcomp now warns, in both languages, instead of an English
  Info line, since the stacks may be most of the processor. Tested by
  test115 (`hardware.txt` checks the depths).
- **`cin >>` of a number too big for the word sets `fail()` (#58).** It
  wrapped: on 16 bits, 70000 read into an `unsigned` came out 4464, a value
  no range check could catch. Now an `int` or `unsigned` that does not fit
  `#NUBITS` sets `fail()`, takes its digits and is left at the nearest
  value the type holds, as C++ gives; a minus sign still wraps an
  `unsigned`, as in C++. The check uses shifts and comparisons only: no
  multiplier and no divider in the processor. Tested by test114, on a
  16-bit processor.
- **The C++ manual says the word is `nubits` bits (#59).** Its types table
  said 32 bits for `int`, `long long` and `double`, whatever `#pragma yanc
  nubits` said, and the page never named the pragma near the top; a reader
  writing for a 16-bit bus kept 32 bits and a processor twice the width.
- **cppcomp: `sizeof` of a string literal (#140).** `sizeof("xyz")` was
  1, the size of a pointer; it is 4 now, the three characters and the 0,
  as in C++ (a char is a word here), in an expression and in a constant
  (`char buf[sizeof("abc")];`, `static_assert`). Tested by test113.
- **cppcomp: a method's default arguments (#134).** A call of a method
  that is neither virtual nor overloaded, with fewer arguments than
  parameters, pushed no default: `q.f(2)` with `int f(int n = 1, int d =
  -1)` gave n a word off the stack, and `cin.ignore(2)` read past the line.
  Every method call now pushes its arguments through one function. Found
  by test111, which runs `<iostream>` and `<cstdio>` on the links
  (`YANC_LINK_SYNC 0`, input from `cade_0.txt`): `cin >>` of int,
  unsigned, float, char and a word, `fail`, `clear`, `peek`, `get`,
  `ignore`, `getchar`, `fgets`, and `cout.put`, `write`, `oct`, `puts`.
  The regression now also compares what a test wrote on link k with its
  `golden_toma_k.txt`.
- **cppcomp: programs that compiled and computed a wrong result (#128).**
  The cppcomp audit of 2026-11-07 found them; each is now right and
  checked by a test (test99 to test104):
  - names: a local of an inner block or of a `for` that hides an outer
    one, a parameter or local that hides a member, a member hidden by a
    global in a method's fast paths, and an inlined method that saw the
    caller's locals;
  - recursion through a method, an operator, a constructor or a
    destructor, a recursive function template, and a struct passed by
    value to a recursive function;
  - a virtual call inside the argument of another, a virtual call with a
    default argument, an object copy that took the source's vtable,
    `delete` of a null pointer, the destructors of an array of objects,
    and a static local reached from a global initializer;
  - `a[k++] += x`, a ternary of an int and a float, `&&` and `||` of a
    float as a value, a `bool` compared with a negative int, the value of
    an assignment to a bitfield, `case -1:`, a local declared after a
    `return` in a `case`, and `~` of an unsigned value;
  - a macro argument with a comma inside a string, an apostrophe in a
    comment that stopped macro expansion, `vector<struct>::resize`,
    `numeric_limits<int>` and `sqrt` of a large or small argument.
- **cppcomp's messages name the right place and say what went wrong
  (#132).** After a multi-line `/* */` comment every message gave a line
  too far (the comment's newlines counted twice). The preprocessor's
  errors (`#include` not found, `#else` without `#if`) now give the file
  and line, as the others do. A program without `main()` no longer says
  line 0. Assigning to a `const`, or `++` on one, says so instead of "not
  an lvalue". Two source files, or `-o` with no folder, say that instead
  of "unknown option". A table that cannot be written ends the run with
  an error instead of 0. The compiler checks every message's arguments
  against its format, in both languages.
- **cppcomp's preprocessor and lexer read C++ as C++ (#130).** A
  `/* */` comment may span lines in a directive too, and an `#include`
  inside one is no longer read. A macro call may go on over several
  lines, and a call with the wrong number of arguments is an error
  instead of an expansion with empty arguments. A macro is not expanded
  again inside its own expansion (`#define x x+1` gave 64 levels of
  `+1`). `#include` takes a macro. An unknown directive (`#defne`), an
  `#if` without `#endif` in its file, a second `#else` and an `#elif`
  after `#else` are errors, and a `#` in a code line no longer eats the
  rest of the line. `#if` computes in 64 bits, reads `010` as 8, as the
  lexer does, and knows `true`; a malformed `#if` is an error. Escapes
  `\x41`, `\101` and `\a` work in a char and in a string, a file that
  starts with the UTF-8 mark is read, an integer literal that does not
  fit the word is an error instead of being cut, and `1uuu` is not a
  number. `#pragma yanc` checks its value: a whole number, `nubits` from
  2 to 32, `nugain` a power of two. An array with a ninth dimension is
  an error instead of losing it (#129). Tested by test105 and fifteen
  NegTests.
- **cppcomp: templates, a full heap and a deep recursion (#129).** A
  string literal inside a template stopped cppcomp with an internal
  error, and a `new` used only in a template left `malloc` without its
  label, so the program hung: the pre-scans that find them skipped the
  templates. They are one walk now, which goes into function templates
  and class-template methods too. A `new` that finds the 2048-word heap
  full ends the program, as an uncaught `std::bad_alloc` does, instead of
  writing the object from address 0; so does a recursive call whose
  frame does not fit the 1024-word call stack, instead of writing over
  the memory next to it. Tested by test106 and test107. A recursion
  deeper than 128 calls still overflows the processor's own return
  stack, which nothing checks (#138).
- **The Verilator tests pass however the MSYS2 shell was opened.** An
  MSYS2 bash started from Git Bash has no `PATHEXT`, and without it the
  PowerShell that `Scripts/regress.sh` starts for them refused to run
  `verilator_bin.exe` ("Cannot run a document in the middle of a
  pipeline"): the six Verilator tests failed. The regression now gives
  that PowerShell Windows' default `PATHEXT` when the variable is
  missing. PowerShell reads it once, at its start, so setting it inside
  `run_verilator_step.ps1` did not help.
- **The regression passes on a fresh Windows clone.** Since #119 a clone
  holds the goldens with LF, while on Windows the compilers and `vvp`
  write their files with CRLF: every comparison failed (217 of 343 in
  the quick regression). A clone made before #119 kept CRLF goldens and
  hid it. `Scripts/regress.sh` now compares ignoring the CR, which is the
  line ending and not part of the result; `Scripts/cmm_cov.sh` already
  did.

## [v9.2] – 2026-11-05

A cmmcomp reorganized (#93) and audited (#108), smaller assembly, and one
way to install on Windows. A variable written and never read leaves the
program, a call that ends a function is a jump (#38), and the defects
listed under Fixed, several of which gave wrong results or stopped
cmmcomp, are gone. C± reads literals, initializers and brace lists as C
does, and `#WAVE` keeps a variable for the waveform. asmcomp writes `LDI`
and `STI` with a constant offset (`LDI_V`, `STI_V`), and `SAPHO/` changed:
take `SAPHO/` and asmcomp from the same release. On Windows everything
comes from MSYS2's UCRT64, with the same commands as on Linux
(`./install.sh`).

### Added
- **Coverage counts every cell of the operator tables** (#108).
  `Scripts/cmm_cov.sh` counted each `add_instr` / `add_sinst` call as one
  site, and since the tables of #93 P10 every cell goes out through the
  one call in `tpl.c`, so a cell no test reached could not show. Each
  non-NULL cell of a `NAME[PL_N][PL_N]` table is now a site of its own
  (237 today, all reached and all verified), held by `cov_baseline.txt`
  like the calls. The append of each float routine of `Includes/` and
  the Dirac temporaries' `#array` line, which wrote assembly without
  `add_instr`, are sites too (all reached). The script also holds `verified.txt` to the part of its
  rule a script can see: a test listed there has a `golden_sim/` and is
  simulated, or is a processor of a project pass.
- **An argument and a returned value are loaded as their type by one
  table** (#108 C2). `par_check` and `declare_ret` each wrote the 18
  conversions (int, float or comp, from each of six places) by hand;
  `load_tpl` in `convert.c` holds them once, and `tpl.c` takes `$F`
  (`F2I_M`, or `P_F2I_M` over a pending value) for it.
- **Coverage counts both states of the accumulator** (#108). A table cell
  whose two operands are in memory loads with `LOD` or `P_LOD` (`I2F_M` or
  `P_I2F_M`) as the acc is free or holds a pending value; each state is a
  site of `Scripts/cmm_cov.sh` now. Four were reached in one state only
  (the int division and remainder, the int/float comparisons in both
  orders); the generated `Tests/cmm_cov_acc` reaches the other. It also
  takes the arms of a choice inside an emitter that a branch measure (gcov)
  found no test taking: a comp by an imaginary constant, `==` with a comp
  and a shift by a float, each with the acc free and busy, a switch from
  `case 0`, and a Dirac store that converts a value in memory. Its 55
  values are computed in Python.
- **The operator tables are checked before a test reaches them** (#108).
  `Scripts/cmm_cov.py` stops on a cell with a `$` that `tpl.c` does not
  expand, a name of an operand where the operand has none (`$a` of a value
  in the acc, `$br` of a scalar), a `$n` past the words its use passes, or
  a `?MSG_` that `tpl_warn` does not know. The unit test calls `tpl.c`
  directly (each `$` form, `$L`/`$C` with the acc free and live, the parts
  of a comp variable and constant, `$1`..`$9`, a warning line) and covers
  the acc's `SET_V`, its element after `STI`/`LDI` and the limit of 32
  names (78 checks).
- **The regression holds the variables the waveform shows.** In every
  simulated C± test (Scripts/wave_map.py --vcd), an int or float variable
  of the waveform changes only in the cycle whose instruction is a `SET` or
  `SET_P` of it (243 331 changes in 95 tests), and where `out(p, x)` or
  `fout(p, x)` writes a variable, the waveform's `x` is the word port `p`
  puts out one cycle later (144 572 outputs), with the conversions and the
  overflow of docs/floating-point.md. The outputs are checked against
  references apart from YANC, so the values the waveform shows are tied to
  proven ones. A mirror moved to another variable's `SET`, and a float
  shown wrong, are both caught; the check found the asmcomp name overflow
  fixed above.
- **The regression holds what the waveform shows.** The source line and the
  instruction the waveform shows at each address, and its variables, come
  from tables cmmcomp writes and asmcomp completes (`trad_opcode.txt`,
  `pc_<name>_mem.txt`, `src_lines.txt`, `prog_log.txt`), not from the .asm:
  a change could keep the .asm byte for byte and move an instruction to
  another source line, and nothing caught it. For every C± test,
  Scripts/wave_map.py checks that the tables agree with each other and
  with the .asm, and that each instruction is on a line that can have
  produced it: in the function that holds it, naming the variable it
  reads or writes, calling the function it calls, in source order in
  straight-line code, with a statement's instructions together, a loop's
  jumps on the loop. The rules hold on every test; breaking the maps the
  way a compiler bug would (a kind of instruction, or the first or last of
  every line, moved one line; the map shifted by one address) trips them
  in every one of 63 kinds tried, and `--selftest` on sapho_all keeps it
  so. In the simulation, the source-line and instruction tracks must show
  the same address at every change. The regression also compares the
  messages, the variables and each source line with its instructions with
  the test's `golden_map.txt`, also under `--no-sim`; `--update-map`
  rewrites only those.
- **Test `cmm_cov_ops2`**, generated by Scripts/cov_tests.py and checked
  against Python: what `cmm_cov_ops` left out, comparisons with the left
  operand equal, smaller and negative, `==` and `!=` with a comp, every
  operator under a pending value, `+ - *` of negatives (1593 values).
- **Test `sapho_min`**, the opposite of `sapho_all`: `out(0, 5)` on an 8-bit
  processor. The regression synthesises its processor with Yosys, flattened
  and with the two memories as black boxes, and holds it to 12 flip-flops
  and 19 LUT4 (`Tests/sapho_min/cells.txt`): a block the program does not
  use must not be generated. Skipped without Yosys or with `--no-sim`.
- **C±: `#WAVE a, b`** keeps variables the program never reads, to see them
  in the waveform. Fixtures `cmm_unread`, NegTests `wave_undeclared` and
  `wave_not_var`. Manual: docs/directives.md.
- **asmcomp: `LDI_V` and `STI_V`**, `LDI` and `STI` with a constant offset
  added to the base (`LDI_V x 4` reads `mem[x + 4 + acc]`), as `LOD_V` is
  `LOD` with one: no new opcode and no hardware. The Dirac loops use them
  to put the base at the end of an array, so that the index runs up to
  zero.
- **C±: an initializer on any name of a declaration list**, as in C: `int
  a = 1, b, c = a + 1;`, global or local, `int`, `float` and `comp`. It was
  a syntax error unless the declaration had a single name (TODO 34).
  Fixture `cmm_decl_list`. Manual: docs/language-cmm.md.
- **C±: float literals in every form C writes them.** `1e-8`, `2.5E+3`,
  `.5`, `5.`, `007.5` and the `f`/`F`/`l`/`L` suffix, in floats, complex
  literals (`1e-8 + 2e-8i`) and brace lists. Fixture `cmm_flit`. Manual:
  docs/language-cmm.md.
- **C±: int literals in every form C writes them.** `0x2A`, `052` (octal:
  as in C, a leading 0 makes it octal, so `010` is now 8, not 10), `0b101010`
  and the `u`/`U`/`l`/`L` suffixes, in expressions, brace lists and case
  labels; `089` stops with a message. A hex, octal or binary literal is a
  bit pattern of the `#NUBITS` word, as in C: `0xFFFFFFFF` is -1 and
  `0x80000000` the most negative int at 32 bits, `0xFF` is -1 at 8 (in
  expressions and brace lists). cmmcomp now reads `#NUBITS` for that.
  Fixtures `cmm_ilit`, `cmm_ilit8`. Manual: docs/language-cmm.md.
- **C++: the `F`, `l` and `L` float suffixes** (only `f` was read; `1.5F`
  was a syntax error). Test test95.
- **The ALU testbench checks every operation** (TODO item 6(a) closed): the
  ones that round (`F_ADD`, `F_SU1`/`F_SU2`, `F_MLT`, `I2F`, `F_ROT`) and the
  divisions (`DIV`, `MOD`, `F_DIV`, through the sequence the processor runs:
  the operands, the NOP cycles, the read), bit for bit at every `#FROUND`
  level in three formats, against exact results; mutation-checked.
  `Scripts/hw/tb_ula.v`.
- **Float constants checked end to end** (TODO item 5 closed): a regress
  step writes C± brace lists of float literals in every form, compiles them
  and compares each word of the data `.mif` with the exact model, at
  32/23/8, 32/25/6, 16/10/5 and 32/23/8 `#FROUND 1` (658 constants).
  `Scripts/check_const_e2e.py`.
- **C±: arrays initialized between braces, as in C.** `int v[5] = {3, -2,
  7};`, `float g[3] = {1.5, -0.25, 4};`, `comp z[2] = {1.5-2i, 3};`, `int
  m[2][3] = {{1, 2}, {4, 5, 6}};`. Constants only; positions left out are
  zero. The values go straight into the data memory, like a file's
  (`#arrays`): no instruction stores them, and a local array keeps its
  values from one call to the next (the compiler warns). Fixture
  `cmm_braces`. Manual: docs/language-cmm.md.
- **asmcomp: `#arrayd <name> <type> <size> <n> <values>`**, an array with
  its initial values on the directive's line (the rest zero), written by
  both compilers.

### Changed
- **On Windows, everything comes from MSYS2's UCRT64.** The README quick
  start, the release's README, `docs/install.md`, `docs/simulation.md` and
  `docs/first-program.md` give the same `sh` commands for Windows and
  Linux, typed on Windows in the UCRT64 terminal; the `cmd` blocks are gone.
  The Windows zip carries `install.sh`, which under MSYS2 writes
  `/etc/profile.d/yanc.sh` (the MSYS2 terminal does not see the Windows
  `PATH` that `install.bat` writes), and on both systems checks for Icarus,
  GTKWave and Verilator and says how to get them; under MSYS2 it installs
  them with `pacman` if asked. GTKWave is MSYS2's package
  (`mingw-w64-ucrt-x86_64-gtkwave`): `setup.bat` and `setup.sh` offer it,
  and `setup.bat` no longer downloads the nipscernlab build. The Verilator
  offers bring `make`, `gcc` and `python` along, which its `--binary`
  needs. `setup.sh` under MSYS2, without a toolchain, downloads the Windows
  release instead of the Linux one. CI and the release build on UCRT64
  instead of MINGW64 (the `.exe` still depend only on Windows and its
  UCRT), and a new CI job, `windows-user`, runs the user's way on Windows
  with MSYS2's newest packages: `install.sh`, the quick start and the
  manual's Verilator command.
- **A call that ends a function is a jump** (#38). `CAL f` followed by a
  `RET` no jump lands on is `JMP f`: `f`'s own `RET` returns where the
  other would, with the value it returns. One word, two cycles and one
  level of the call stack less, each time. A new pass, `asm_tail`, runs
  after `asm_callarg`. `Tests/cmm_tailcall` checks it with values worked
  out by hand; `procBlind` and `procBlindOpt` lose one instruction each.
- **Two words that the ISA writes as one are one** (#38). A new pass of
  cmmcomp, `asm_fuse` (`Compilers/common/asm_share.c`), writes `P_LOD x`
  followed by a commutative stack operation as its memory form
  (`P_LOD x; SF_ADD` is `F_ADD x`; also `S_ADD`, `S_MLT`, `S_AND`, `S_ORR`,
  `S_XOR`, `SF_MLT`) and `PSH; LOD x` as `P_LOD x`. The float sum and
  product are symmetric in their operands (`SAPHO/ula.v`). 21 instructions
  out of 6 tests: `cmm_cov_lib` -9, `cmm_cov_ops` -4, `cmm_cov_rest` -4,
  `cmm_comp_arith` -2, `cmm_clog` -1, `cmm_pplus` -1.

- **The source lists live only in the Makefile.** `Scripts/regress.sh` and
  `Scripts/cmm_cov.sh` build with their own flags but read the lists from
  it (`make -s print-CMMCOMP_C`, `print-CMMCOMP_COMMON`, ...), so a new
  `.c` is added in one place. Step P1 of the restructure (#93).
- **cmmcomp loses its dead code** (#92, step P2 of #93): the if and while
  label stacks nobody read, the expression dumper nobody called, seven
  branches of `oper_subt` it cannot reach, the `EE` macro, `dir_soft`,
  commented-out C± copies of two macros, `itob`'s wide case and a
  self-assignment; comments that described code which no longer exists are
  fixed and the in-file TODO blocks removed. The assembly and the
  waveform's tables are byte-identical.
- **cmmcomp's headers are in order** (step P3 of #93): every header has an
  include guard, every `.c` includes its own header, the functions and
  globals no other file uses are `static`, `()` is `(void)`, and
  `v_count` is declared in variaveis.h instead of inside dirac.c. The
  Makefile and the regression build cmmcomp with `-Wmissing-prototypes
  -Wstrict-prototypes` under `-Werror` (also as C17), so it stays so.
- **cmmcomp stops on an error in one place** (step P4 of #93): `fatal()`
  (diag.c) prints the message on stderr and ends with `EXIT_FAILURE`; it
  replaces 210 hand-written `fprintf(stderr, ...); exit(EXIT_FAILURE)`
  pairs. `warn()` prints the warnings and notes on stdout, in place of 254
  `fprintf(stdout, ...)` and `printf(...)`. Every message keeps its text
  and its stream.
- **cmmcomp's array reads and library loads are written once** (step P10
  of #93, second part). The template engine is a module of its own
  (`tpl.c`), and a template may give a warning where the hand-written
  branch gave it and take up to nine words from its emitter. A 2D
  array's index (`arr_2d_index`) and the read of one of its elements
  (`arr_2d2exp`, for real and for comp arrays) are tables; the 1D array
  functions share `load_index`, and seven float builtins (`sqrt`, `exp`,
  `log`, `atan`, `sin`, `tan`, `cos`) share `load_float`. array_index.c
  goes from 2286 lines to 285, stdlib.c from 2815 to 2584. The tests reach
  every cell of every table, and the assembly, the waveform's tables and
  the warnings are byte-identical.
- **cmmcomp's arithmetic is tables** (step P10 of #93, first part):
  `+`, `-`, `*`, `/`, `%` and the comparisons were one hand-written branch per pair of
  operand places (an int, a float or a comp, in memory or in the
  accumulator). Their template branches are 6 x 6 tables of instructions
  now, expanded by one function (`emit_tpl`, oper.c); a comp constant and
  a comp variable share a cell, since both are a pair of names. What is
  more than a template stays code; a comparison passes its mnemonics to
  the template. oper.c goes from 3103 lines to 1799.
  The tests reach every cell of every table, and the assembly, the
  waveform's tables and the messages are byte-identical.
- **cmmcomp knows its accumulator in one place** (step P9 of #93):
  `acc.c` holds `acc_live` (a value an expression still needs, the old
  `acc_ok`), the values the acc holds, and the two questions `add_instr`
  asks (is this a LOD of what the acc holds; what does it hold after this
  instruction). The Dirac loops kept a record of their own, valid until
  the next instruction; they name the acc through `acc.c` now, a sum of
  loop variables as a key in brackets that the next `SET` drops. The unit
  tests check the model instruction by instruction (52 checks). The
  assembly and the waveform's tables are byte-identical.
- **cmmcomp's state is three structs, and its helpers have unit tests**
  (step P8 of #93). Some twenty globals are the fields of `cfg` (the
  target the directives set), `pctx` (the parse) and `ectx` (the
  emission), in `Headers/context.h`. `Compilers/CMMComp/UnitTest/
  cmm_unit_test.c`, built by the regression with every object of cmmcomp,
  checks `strip_fn`, `strip_fn_prefix`, `fnum_text`, `cnum_split`,
  `mant_pow2`, `int_to_bin` and `lex_id` one by one (40 checks), errors
  included through `fatal_hook`. With defect A of #94 put back, it fails
  two checks; the second shows the read past the end of a name that the
  audit had deduced. The assembly and the waveform's tables are
  byte-identical.
- **cmmcomp's names are in English** (step P7 of #93). Files:
  `saltos` → `control_flow`, `funcoes` → `functions`, `variaveis` →
  `symbols`, `diretivas` → `directives`, `t2t` → `convert`, `itr` →
  `interrupt` (asmcomp's files of the same name stay). Functions:
  `oper_soma`/`subt`/`divi`/`dife`/`greq`/`leeq`/`lanor` →
  `oper_add`/`sub`/`div`/`ne`/`ge`/`le`/`logic`, `ass_*` → `assign_*`,
  `declar_*` → `declare_*`, `dire_*` → `directive_*`, the lexer's
  `exec_*` → `lex_*`, the library's → `builtin_*`, `rem_fname` →
  `strip_fn_prefix`, `itob` → `int_to_bin`. The symbol's fields: `isar`,
  `isco`, `siz2`, `fnid`, `npar`, `ptyp` → `dims`, `is_const`, `cols`,
  `owner`, `n_params`, `param_types`. One rename per commit; the assembly,
  the waveform's tables and the messages are byte-identical. The design
  notes in docs/design keep the names of the code they describe.
- **The regression passes on Linux too.** Its five driver checks ran
  `yanc.exe`, and `cov_tests.py --check` wanted CRLF sources, so a Linux
  run, as a cloud session's, always had six failures that could hide a
  new one.
- **cmmcomp's codes have names** (step P6 of #93): the type of a symbol,
  an expression or a tree node is `TY_INT`, `TY_FLOAT`, `TY_COMP`, ... in
  `types.h` instead of a digit (about 1600 places; the 94 left were named in
  #108 C19), the dimensions of a
  symbol `AR_NONE`, `AR_1D`, `AR_2D`, a directive's code a `dir_code`, and
  `2^NBMANT` comes from `mant_pow2()`. The rest of #92's dead code goes:
  the `-2` line of `src_lines.txt`, two always-true guards, eight
  constructor parameters every caller passed empty, `rem_fname`'s second
  argument, the unused directive codes. The build no longer prints
  bison's two POSIX Yacc warnings (`-Wno-yacc`; the parser is the same).
  The assembly and the waveform's tables are byte-identical.
- **cmmcomp builds a brace list in one pass** (#94 K): the values went in
  with `strcat`, which walks the whole string each time; a list of 60000
  floats compiles in 0.36 s instead of 0.78 s, to the same .asm. The
  switch ladder's last value and the `prname` parameters of `parse_init`
  and `parse_end` no longer shadow other names (#94 L, `-Wshadow`).
- **A C± name has up to 1000 characters** (step P5 of #93, issue #66;
  Luciano, 2026-11-03), from 50. The limit is a rule of the language,
  checked once in the lexer, not the size of a buffer: cmmcomp, the
  library shared with asmcomp and cppcomp (`asm_share.c`) and gen_gtkw keep
  every name, path and source line in a block of its exact size. The value
  comes from the tools after YANC: the longest name built from a user name,
  `me1_f_<function>_v_<name>_e_`, is about 2015 characters, and iverilog
  takes identifiers up to 16382 (measured in #66). Before, a name past the
  buffers was cut short without a message, and two cut names could become
  one: with names of 1000, the accumulator peephole took `c_i` for `c` and
  dropped a load, and gen_gtkw left every variable out of the view. Test
  `cmm_names_1000`: names of 1000 in every kind of declaration and a Dirac
  loop in a function of that name; its assembly, tables, messages and
  GTKWave view were checked equal to those of the same program with names
  of 8. Every C± test through cmmcomp and asmcomp built with
  AddressSanitizer, UBSan and `_FORTIFY_SOURCE` reports nothing (Linux,
  2026-11-03). The other goldens are byte-identical, and gen_gtkw writes
  the same view as before for eight simulated tests.
- **A variable written and never read leaves the program**, in both
  compilers: its `SET`s, its data word and its waveform signal (`asm_unread`,
  issue #69). cmmcomp's warning says so and names `#WAVE`. 46 C± tests lost
  960 words (`sapho_all` 946 → 910, `procBlind` 620 → 605). Fixture
  `cmm_unread`. docs/design/unread-variables.md.
- **The argument of a parameter never read is not computed**, in both
  compilers (`asm_callarg`, issue #69): `procBlind` 605 → 588. Fixture
  `cmm_unread`. docs/design/unread-variables.md.
- **cmmcomp: a float divided by a literal can become a product.** By a
  power of two always (exact); by any other literal only when no other float
  division puts the divider in the processor, and then the result can differ
  in the last bit (`asm_divk`, issue #69). Fixture `cmm_div_const`. Manual:
  docs/language-cmm.md.
- **cmmcomp: a smaller assembly** (issue #69): bitwise operators and
  int/float comparisons with an operand in the acc, an int literal met by a
  float or a comp, a constant matrix index, `ADD 0`, `pow(x, 0)`, and in the
  pass shared with cppcomp a jump to the next instruction and a jump to a
  jump. Then an operation by its identity (`F_ADD 0.0`, `F_MLT 1.0`), a comp
  constant with a zero part, minus a comp constant, `real()`/`imag()` of a
  comp array element or of a product of two comp variables, and a comp
  element stored at a variable index (`proc_fft` 289 → 227 words). Fixtures
  `cmm_comp_zero`, `cmm_comp_part`. Then the variable a `SET` leaves in the
  acc, a comparison with a literal, sums and products of comp variables and
  elements computed part by part, a matrix element with a computed column
  read and stored through one int index, and the read of an element just
  stored (`ProcDTW` 266 → 245, `proc_fft` 227 → 222 words). Then a Dirac
  shift whose value is computed after the vector shifts (`proc_rls` 235 →
  227), and a read at the index a store just computed, pushed with `PSH`
  instead of computed again (`procBlind` 624 → 620). Fixture `cmm_idx_reuse`.
  Then a value the acc keeps through any number of `SET`s, where only two
  were remembered (`ZeroCross` 126 → 117), and an int sum with a constant
  kept in the acc: `a + (b - c)` is `(a + b) - c` and `x - 1` is `ADD -1`
  (`ProcDTW` 245 → 237); then the mirror `(b - c) + a`, `x - (y + 1)` in
  three words, and the acc kept through `OUT`, `PSH` and `SET_V`. Fixture
  `cmm_int_reassoc`. `sapho_all` (and `_a`, `_b`) gained six checked terms
  and a chain of products, so that the push forms of the int unary
  operations and the 7-deep stacks the reductions had folded away are
  still there; its LED table is the same (908 → 997 words).
  Then, before the assembly is frozen for the restructure of cmmcomp: a
  conversion of a value in memory in one word (`F2I_M x` for `LOD x; F2I`)
  for an int parameter, a shift amount and a one-cell Dirac store; a matrix
  index whose column is in the acc pushed by the load of the row instead of
  kept in `__aux_var`; and, in the pass shared with cppcomp, a value nobody
  reads (the load of a `SET` that `asm_unread` took out) and a push a `POP`
  undoes. 140 words fewer over the C± tests, none in the real programs.
  Then, from the second audit of cmmcomp (2026-11-02): a `while` right
  after `k = c;` tests at the bottom as a `for` does, two cycles fewer a
  turn, its `continue` going to the test (`procBlind` 588 → 521); an int
  `+ * & | ^ == && ||` of two variables with the right one in the acc takes
  the left one as the operand instead of loading it (`s = s + t` after
  `SET t` is `ADD s`); an int `!=` in a condition is
  `XOR; JIZ` instead of `EQU; LIN; JIZ`; the acc is kept through an array's
  declaration (ArcTan's `arctan_LUT`), a `TOM` and a `JIZ`; `<<`, `>>`
  and `>>>` of int literals are folded (`Sqrt`); and `main` comes right
  after the globals' initializers, so no `JMP main`. 536 words fewer over
  59 C± tests (`sapho_all` 997 → 904, `ArcTan` 75 → 69, `Sqrt` 91 → 84).
  Then a float `+` or `*` of two floats is swapped the same way (`4.0*y`
  after `SET y` is `F_MLT 4.0`): `F_ADD` and `F_MLT` give the same word
  with their operands swapped, simulated on 3000 random pairs at each
  `#FROUND` level (1517 words, most in the coverage tests); a reversed
  array read at a constant index, `v[k)`, is one `LOD_V` at the index the
  hardware would compute, with cmmcomp now keeping `#FFTSIZ` (`proc_fft`
  219 → 203); and an array element just read stays named in the acc, so
  `out(2, d[k][j]); if (d[k][j] < m)` reads it once (`ProcDTW` 233 → 227).
- **C±: the library routines take fewer cycles, with the same results.**
  `atan`, `tan` and `sin` keep a copy of their polynomial in each branch,
  so that no branch stores a flag and tests it again (`sin` tests the
  parity of k as soon as k is known and negates r before the polynomial,
  which is odd); `log` takes m-1 before m+1, `XPO_M` and `I2F_M`, and has
  its factor 2 in the coefficients (a power of two moves only the
  exponent); every Horner starts with one `F_MLT` (`F_MLT c` instead of
  `LOD c; F_MLT w`). Per call: `atan` 7.9 cycles fewer, `tan` 7.5, `log`
  5.7, `sin` 4, `exp` 1, at a few more instructions (docs/library.md).
  The results are the same words: 300 inputs of each function at
  `#FROUND` 0, 1 and 2, against the old routines. The Horner change rests
  on `F_MLT` (and `F_ADD`) giving the same word with its operands swapped,
  checked on 3000 random pairs at each level (a planted difference is
  caught). The tests that call them write more outputs in the same clocks
  (`cmm_trig` 2826 → 3319); their sim goldens grow only at the end.
- **cmmcomp writes one space between the words of an instruction**, none
  at either end, whatever the padding of the format string: the goldens
  are compared byte for byte, and a restructured emitter would have had to
  copy each spelling. 23 goldens changed in whitespace only.
- **cmmcomp: the unrolled Dirac generators are gone** (step c of
  docs/design/dirac-expressions.md). The eleven `exec_*` routines that
  unrolled each Dirac form, 840 lines of `stdlib.c`, and the twenty messages
  only they used: since the loops of step b, nothing reached them. The
  shift register (`a # c -> |a⟩`) keeps its routine.
- **C±: the Dirac notation is parsed as expressions** (step a of
  docs/design/dirac-expressions.md). A chain between bars (`|a⟩`, `⟨a|`,
  `|M|`, `|M|a⟩`, `⟨a|M|b⟩`) is a term of `exp` and juxtaposition is the
  product, between `+` and `*` in precedence; every term has a shape
  (number, vector, row, matrix), checked with messages that name both
  shapes. The lexer reads a bar followed by the name of an array, without
  an index, as a Dirac bar, so `c | a[k]` stays a bitwise or. The grammar
  has no conflict left (`%expect 0`; the one of `A # c|B|;` is gone), and two
  bars before an array (`|A||B|`) close a matrix and open a chain instead
  of being the logical or. A coefficient that is a sum now needs
  parentheses: `x # (a+c)|b⟩`; a minus in front, `-c|a⟩`, still works.
  Part of issue #18. Negative fixtures `NegTests/dirac_*`, and
  `DiracCases/cases.tsv`, 176 combinations with what each must give (it
  compiles, it is not computed yet, or the message it stops with), run
  by `Scripts/dirac_cases.py` in the regression.
- **C±: the Dirac notation is computed in loops, and any combination of
  shapes that fit works** (step b of docs/design/dirac-expressions.md,
  part of issue #18). Each element of the result is a scalar expression
  computed in a loop whose counter runs up to zero, so the code does not
  grow with the arrays: `proc_rls` (an RLS filter) is 235 words instead of
  335 at N = 4 and 2335 instead of 15 035 at N = 32. It runs about 2.7
  times slower per element than the unrolled code (855 clocks a turn
  instead of 307 at N = 4, 38 067 instead of 13 971 at N = 32; measured).
  New forms: sums and differences of any terms (`|a⟩ + |b⟩`,
  `|M|a⟩ + |b⟩`, `|M| + |N|`), a copy (`v # |a⟩`), `⟨a|M|b⟩` and `⟨a|M|`,
  matrix products (`|A||B|`), chains (`|A|B|x⟩`, computed as `A (B x)`),
  the outer product not square, `out` of any vector, and int with float
  mixed as in a scalar expression (it stopped with "variables gotta be the
  same type!"; `out(p, c|a⟩)` with a float `c` and an int `a`, which went
  out multiplied by the bits of the other type, is now right). When the
  target is read at other elements (`a # |M|a⟩`) or a chain needs its
  middle product, the result goes through `__dirac_tmp`, one area of data
  memory the whole program shares, with an info on the line and a summary
  at the end. `|I|` only on its own or times a number. The `golden.asm` of
  `dirac_assign` and `proc_rls` change (loops); `proc_rls/golden_sim` does
  not, and `dirac_assign/golden_sim` has the same values, fewer of them in
  the same clocks. New fixture `dirac_shapes`, whose output
  `Scripts/dirac_ref.py` computes apart from YANC, and
  `Scripts/rls_ref.py`, which holds `proc_rls` to an RLS filter in double
  precision; both in the regression. Manual: docs/library.md.
- **cppcomp and gen_gtkw speak Portuguese** (issue #24). `--lang=pt` and
  `YANC_LANG=pt` now switch their messages too, as cmmcomp's and asmcomp's:
  each is an `MSG_*` of `M(pt, en)` in `CPPComp/Headers/messages.h`, and the
  word after the file and line follows (`filter.cpp:12: erro: ...`,
  `atenção:` for a warning). English stays the default, so a terminal
  without either setting sees no change; cppcomp's internal errors stay in
  English. The C++ negative tests take an optional language, and `lang_pt`
  checks the Portuguese.
- **The codes of the screen and the keyboard are an int of 8 bits, -128 to
  127.** The screen's clear is `toma_sync(k, -128)` and its cursor command
  `-127`, at every `#NUBITS`; the keyboard's special keys will be -96 to -1.
  At 8 bits the bits on the link are the ones of 128 and 129, but 128 does
  not fit an 8-bit int, and C± will stop on a literal past the word (GitHub
  issue #14). A program that writes 128 or 129 to `myVGAText` must change:
  at 8 bits the new compiler stops on it, and past 8 bits the block ignores
  it. `myVGAText` compares the whole word with the sign-extended command;
  `myKeyPS2` sign-extends its word (it gives no code past 127 yet).
  Manual: docs/peripherals.md; design: docs/design/vga-text.md, decision 18.
- **`TODO.md` is gone: open work is in the GitHub issues.** Each item
  became an issue, was closed or was dropped (2026-10-27); the file stays
  in the git history, and "TODO item N" in a comment or a note is its item
  N. The workarounds for accumulating at `#FROUND 0` moved to
  docs/floating-point.md.
- **C++: string literals and global `const` arrays go into the data
  memory** instead of being stored by code when `main` starts (3
  instructions a word). The `cin`/`cout` demonstration for the DE2-115:
  1,672 -> 1,180 instructions. A global array without `const` is still
  stored by code, so a reset brings its values back. Test test94. Manual:
  docs/language-cpp.md ("Constant data in the data memory").
- **`myVGAText` reads the `toma` word through a register.** The SAPHO puts
  the word straight out of its ALU, and decoding it in the same cycle made
  the SAPHO's longest path longer: a 32-bit C++ SAPHO with `<iostream>` on
  the DE2-115 went from 26.3 to 27.9 MHz (mean of three seeds), from 1.8 to
  about 4.2 ns of margin at 25 MHz. One cycle more per word; +33 registers
  at 32 bits, +9 at 8. Issue #6.
- **cppcomp builds with every `-Wall` warning on**, so CI's `-Werror`
  catches dead code there too. The three `-Wno-unused-*` flags hid four
  functions nothing called (`params_append`, `instantiate_ctmpl`,
  `instantiate_ctmpl_t`, superseded by `instantiate_ctmpl_mixed`, and
  `mk_call1`); they are gone, with the grammar rule `ct_arg_list` that
  bison reported useless, `type_is_scalar` and `type_decay` in cppcomp,
  `opc_cad` in asmcomp, `get_while` in cmmcomp, and the `CFG_NBMANT`,
  `CFG_NBEXPO`, `CFG_NDSTAC`, `CFG_SDEPTH` and `CFG_FFTSIZ` defaults
  nothing read (the float format follows from `CFG_NUBITS`, asmcomp sizes
  the stacks).

### Fixed
- **The runners open any GTKWave.** They called GTKWave with `--zoom-fit`
  and `--left-justify`, which only the nipscernlab build has; MSYS2's and
  the distributions' GTKWave refuse an option they do not know, print their
  usage and open nothing. `gtkwave_opts` in `Scripts/env.sh` and
  `GTKWAVE_OPTS` in `Scripts\env.bat` pass each of `--dark`, `--zoom-fit`
  and `--left-justify` only when the GTKWave's `--help` lists it.
- **Every git checks the text out with LF** (#119). Git for Windows
  installs with `core.autocrlf=true` and MSYS2's git without it, so a
  clone made by one showed every text file as modified in the other.
  `.gitattributes` now starts with `* text=auto eol=lf`; the `.sh` (LF)
  and `.bat`, `.cmd`, `.ps1` (CRLF) rules still win. No stored file
  changed: all were already LF.
- **The `.bat` scripts use MSYS2's UCRT64** (#117). `setup.bat` looked for
  gcc, Icarus and Verilator in `mingw64\bin` and offered the MINGW64
  packages, which no longer include the simulators. It now finds MSYS2 by
  its `pacman.exe`, takes the tools from `ucrt64\bin` and offers
  `mingw-w64-ucrt-x86_64-*`; its g++ probe follows `setup.sh` (gcc 16 and
  `-D_GLIBCXX_ASSERTIONS`) instead of asking for gcc 15, and a `::` comment
  inside a block, which stopped it once Verilator was found ("is was
  unexpected at this time"), moved out. `env.bat` sets `YANC_VL_CFLAGS`
  and the runners pass it to Verilator, as the bash scripts do; they also
  put MSYS2's `usr\bin` on `PATH` after `ucrt64\bin`, since Verilator's
  `--binary` runs `make` from there. `aurora.bat` and the build page name
  `ucrt64\bin`.
- **The waveform of a project simulated with Verilator shows the
  instructions and the source lines.** Verilator does not trace the inside
  of a processor, so `gen_gtkw` named its folder after the instance
  (`DTWv4` for `DTWv4_inst` of `ProcDTW`), found no `trad_opcode.txt` there
  and left the Assembly and C± tracks as numbers. When neither that folder
  nor the base holds the tables, it now takes the processor folder whose
  `<folder>.v` declares every variable of the instance, and says so when
  none or several do.
- **Verilator's FST trace has lz4 on MSYS2.** MSYS2's Verilator package
  does not pull in lz4, and its FST writer includes `lz4.h`, so
  `multi_proc --sim verilator` stopped compiling Verilator's runtime. The
  manual lists `mingw-w64-ucrt-x86_64-lz4`, and `setup.sh` and `setup.bat`
  install it with Verilator or offer it when it is missing.
- **cppcomp removes its partial outputs on Windows** (#117). A refused
  program left its `.asm` and `pc_*_mem.txt`: the error exited with them
  still open, and Windows does not remove an open file. The cleanup closes
  every stream first (`_fcloseall`), as cmmcomp's already did.
- **The Windows setup follows MSYS2 as it is today** (#117). Icarus and
  Verilator are UCRT64 packages now, so the manual names
  `mingw-w64-ucrt-x86_64-*` and the UCRT64 terminal, with `diffutils` and
  Python, which the regression needs. MSYS2's gcc 16 lacks a `std::string`
  constructor Verilator's build needs; the scripts pass
  `-D_GLIBCXX_ASSERTIONS` to every Verilator call under MSYS2
  (`YANC_VL_CFLAGS`, `Scripts/env.sh`) instead of asking for an old gcc, and
  `setup.sh` probes for it. `single_proc.sh` and `multi_proc.sh` simulate
  without GTKWave (they write the waveform and say where); the manual says
  how to put GTKWave on MSYS2's `PATH`. `regress.sh` no longer falls back
  to `/mingw64/bin/verilator`, and `setup.sh` offers MSYS2's package names.
- **`#NUBITS` and `#FFTSIZ` out of range are errors** (#108 A2, A3).
  cmmcomp took any value and shifted by it: `#NUBITS 64` compiled
  `x + (2+3)` to `x - 1`, and `#FFTSIZ 40` indexed a garbage word. A word
  has 2 to 32 bits and `v[k)` reverses 1 to 30; asmcomp checks `#FFTSIZ`
  too.
- **Who owns cmmcomp's memory is written down** (#108 A24), in
  CONTRIBUTING.md: the tables and trees of the run are never freed, on
  purpose, and every allocation goes through `xstr.h`.
- **The shared code of the tools checks every allocation** (#108 A22,
  A23). `asm_share.c` had 58 `malloc`/`calloc`/`realloc`/`strdup` whose
  failure crashed asmcomp or cmmcomp; `exe_dir.c` cut a path at 4096
  characters without a word (a longer `-o` made another folder). They go
  through `xstr.h`, and a path has any length. The tools build with
  `-Werror` at every optimisation level, not only the CI's.
- **A NUL byte in the source is named** (#108 A19), as any other unknown
  character, and the source table reads a line byte by byte, so a NUL no
  longer cuts it and shifts the waveform's source track.
- **An internal error of cmmcomp is a message in both languages** (#108
  A17, A18), naming where it happened. Three were English-only text, and
  the switches of the logic, bitwise and shift operators and of the
  directives had no `default`, so a bad code left the mnemonic unset.
  `MSG_ERR_NUGAIN_POW2` was defined twice.
- **No read of the symbol table races a call that grows it** (#108 A16).
  `v_table[lex_id("__x")].name` let the compiler read `v_table` before
  `lex_id` reallocated it; the 59 such uses read through `sym()`, which
  takes the table after the call.
- **cmmcomp has a 16 MB stack on Windows** (#108 A15). It walks an
  expression's tree one call a level, and Windows gives 1 MB: a sum of
  20000 terms crashed there.
- **Every way cmmcomp stops goes through its error path** (#108 A13,
  A14). flex's own error (a folder given as the program) printed English
  only and left empty outputs; running out of memory left them too; an
  expression nested past the parser's stack was a "Syntax error". Each is
  now a message in both languages, and the run's outputs are removed.
- **A function may have an empty body** (#108 A12): `void f() {}` and an
  empty `main` were a syntax error, though the manual says `{ }` is a
  statement. A non-void one still needs its `return`.
- **A local is reached only by its own name** (#108 A10). A local `y` of
  `f` is `f_y` in the `.asm`, and `main` could read and write it as
  `f_y`; that name is now undeclared, as in C.
- **A repeated `case` and a second `default` are errors** (#108 A9), as
  in C. The second `case 1:` could never run, and of two defaults the
  second won without a word.
- **The lexer no longer loses text** (#108 A7, A8, A11). `#define NAME`
  with no body swallowed the next line and shifted every later line
  number; any character C± does not know (`'a'`) was dropped, so `'a'`
  read the variable `a`; the 257th `#define` on were ignored. An empty
  define is now empty, an unknown character is an error that names it, and
  the defines have no limit. A block comment is counted in one pass.
- **A constant index past the end, and an array of no element, are
  errors** (#108 A5, A6). `int a[4]; a[9] = 1;` wrote another variable's
  word, `int a[0];` compiled, and `int m[65536][65536];` overflowed the
  compiler's int and compiled with size 0. A matrix's row and column are
  each checked, and the imaginary half of a comp array now knows its shape.
- **The port of `|in(p)⟩` is read whole** (#108 A4). It was copied into 64
  characters and cut: port 1 written with 70 leading zeros became port 0.
- **The Dirac loops give the same assembly on every host** (#108 A1).
  The use weights that choose a loop's counter stride were a `long`, 32
  bits on 64-bit Windows: at depth 3 a sum of uses wrapped there, and the
  same program got another stride than on Linux. They are a `long long`.
  `Tests/dirac_weights` holds a program whose assembly differs with 32-bit
  weights, with its values worked out by hand.
- **cmmcomp: a float or comp function never called gets its warning.**
  `check_var` took types 5, 6 and 7 for functions, but they are 6 to 9
  (void, int, float, comp) and 5 is a comp constant: an unused `float` or
  `comp` function went by without the warning a `void` or `int` one gets.
  Found while naming the type codes (#93 P6). `cmm_reach`'s
  `golden_map.txt` gains the warning for its `float fdead`.
- **cmmcomp: a failed compilation leaves no output behind** (#94 N). An
  error found at the end of the parse, such as a program with no `main`,
  left the `.asm`, `prog_log.txt` and `pc_<name>_mem.txt` it had written in
  the output folder, where a later step could take them for the result.
  Every error that stops cmmcomp now removes the files of that run;
  cppcomp, which left them the same way (9 of its NegTests), removes its
  `.asm`, `pc_<name>_mem.txt`, `prog_log.txt` and `src_lines.txt` on any
  exit but a successful one. The regression's negative phases check that a
  rejected program leaves its output folder empty, in C± and in C++.
- **cmmcomp: a global named like the start of a function** (#94 A). A
  global `mainly` read as an array inside `main` was reported as `'y' ain't
  an array`: the function prefix was taken off without checking the `_`
  after it, and a name equal to the function's made the loop read past
  both (deduced from the code). NegTest `name_prefix_global`.
- **cmmcomp: no undefined shift or overflow in the float masks and the
  constant folding** (#94 J). `1L << nbmant` was written at 10 places, and
  the folding of int constants worked in `long`, with its range as
  `(long)1 << (NBMANT + NBEXPO)`, 31 at the defaults. Where `long` has 32
  bits, as on 64-bit Windows, that shift and a product or sum of two large
  constants are undefined, so the same program could fold differently there
  and on Linux (deduced from the code, not run on Windows). The masks now
  come from `mant_pow2()` and the folding works in `long long`; on Linux,
  where `long` has 64 bits, every golden is byte-identical. With `#NBMANT
  70` the old cmmcomp, built with UBSan, reported `shift exponent 70 is too
  large` at ast.c:1766; the new one reports nothing.
- **C±: a program with functions but no `main` is refused.** Any function
  counted as the main question resolved, so such a program compiled; now
  that `main` comes first in the program, the reset fell into the first
  function. NegTest `no_main_funcs` (found by the third cmmcomp audit).
- **asmcomp: a long name no longer overruns a buffer.** The waveform signal
  of each variable (`me1_f_<function>_v_<name>_e_`) was written into a row
  of 64 bytes, so a name of 46 characters or more (cmmcomp takes 50) ran
  into the next variable's row: `cmm_flow_globals`' 50-letter global
  showed in the waveform under the next variable's name, and with names of
  50 in a function of 50 asmcomp aborted (`_FORTIFY_SOURCE`). The tables of
  variables, labels, `#SHARE` names and array names, the offset of `LOD_V`,
  the folders of the command line, the lines of `prog_log.txt`/`app_log.txt`
  and of an array's file now take any length, through a small module
  shared by the tools (Compilers/common/xstr.c); asmcomp has no `strcpy`,
  `strcat` or `sprintf` left. An .asm with no instruction is now refused
  instead of computing `log2(0)`. Found by the waveform's variable check;
  checked with every test built under AddressSanitizer, UBSan and
  `_FORTIFY_SOURCE` (WSL), which report nothing now. Test
  `cmm_long_names`: names of 50 in every kind of declaration.
- **cmmcomp: a name taken from the symbol table survives its growth.**
  About 50 places in the library keep a name and then add a symbol; past
  256, 512, ... symbols the table moved and left those names on freed
  memory. Found by reading; no program was seen to fail from it.
- **C±: `return;` in the middle of `main` ends the simulation** (cmmcomp
  audit, 2026-10-30). It emitted a second `@fim` label: `JMP fim` went to
  the first, while the testbench stops at the last, so the simulation ran to
  its clock limit. Without a `#PRACA`, `return;` in `main` now jumps to the
  one `@fim` at the end of `main`; with one, it still waits in place for the
  interrupt (ZeroCross, ProcDTW). Fixture `cmm_main_return`.
- **C±: comparing `comp` values, as in C** (audit of the complex chains,
  2026-10-30). The compiler compared |z|², so `(1+0i) == (0+1i)` and
  `-5 == 3+4i` held, and with both operands computed into the accumulator
  `mod2` overwrote the operand parked in `__aux_var` (`(z*e) == (u*e)`
  came out wrong). Now `==` and `!=` compare both parts, a real being the
  comp with a zero imaginary part, and `<`, `>`, `<=`, `>=` with a comp
  are an error (`MSG_ERR_CMP_COMP_ORDER`). One routine replaces the 33
  hand-written comp branches of `oper_cmp`. Fixture `cmm_comp_cmp`, NegTest
  `comp_order`.
- **C±: `real()` and `imag()` of a comp literal as a built-in's argument**
  (audit of the complex chains). `fout(0, real(5-7i))` was refused with
  "gotta declare '5.0' first": the part constants were left untyped.
- **C±: a store to a matrix with both indexes computed wrote the wrong
  cell** (cmmcomp audit, 2026-10-30). `m[a+1][b+1] = x` and
  `m[a+1][b+1]++` emitted the second index first, an order C leaves to the
  compiler that built cmmcomp, and wrote `m[b+1][a+1]`; reading was right.
- **C±: a `switch` on a `float` or a `comp` never matched a case**
  (cmmcomp audit, 2026-10-30). The index was converted to int, truncating,
  as the manual says, and then compared as a float. It is now compared as
  the int it is, and with int cases it takes the dispatch of an int switch.
  Fixture `cmm_order_switch`.
- **C±: three statements left the data stack or the accumulator wrong**
  (cmmcomp audit, 2026-10-30). `copy(x + 1, k)` left the accumulator
  marked busy, so the next statement pushed a word nobody popped: in a
  loop the stack filled up. `y = a*b + pow(x, 0)` loaded 1.0 over `a*b`
  and added a word never pushed. A `comp` function called as a statement,
  its value unused, left its real part on the stack at every call. Fixture
  `cmm_stack_balance`, which runs each one 40 times.
- **`myKeyPS2` and `myVGAText` on another clock than the SAPHO** (#64).
  The plain `cade(k)` and `toma(k, w)` synchronize the block's bit on the
  SAPHO's side only; the keyboard took the program's C straight into its
  queue logic (a key could repeat or be lost) and the screen took T and the
  word in the same cycle (a word not yet settled could be written). Both
  blocks have a parameter `LINK_SYNC`, default 0: the program's bit through
  two flip-flops of the block's clock, right on any clock; 1, the SAPHO on
  the block's clock, two cycles less a word, the circuit of before. Found in
  the audit of the HITS menu on the DE2-115; `tb_vgatext.sh` now sends the
  word 10 ns after T, which the old block fails.
- **C±: an imaginary literal, and complex literals with C's precedence**
  (cmmcomp audit, 2026-10-30). The lexer took `3+2i` as one token, so
  `y*3+2i` was `y*(3+2i)`, and `n-1+2i` and `w - 3 + 4i` were syntax
  errors. It now reads an imaginary literal (`2i`, `0.5i`), and `a + bi` is a
  sum: two literals are one constant, as before, and a real expression and
  an imaginary literal are `complex(x, b)`. `2i`, `x + 1i` and `-2i` now
  compile; brace lists take `{1+2i, -3-4i, 2i}` as before. Fixture
  `cmm_cnum_expr`.
- **C±: a global initialized after a function was never set** (cmmcomp
  audit, 2026-10-30). Its initializer landed after that function's `RET`,
  where nothing reached it, and the compiler removed it as unreachable.
  Every global initializer now runs before `main`.
- **C±: a function that is not void could run into the next one** (cmmcomp
  audit, 2026-10-30). The compiler only asked for some `return` in the
  body; `int f(int x) { if (x) return 1; }` with `x == 0` ran the next
  function's code. A path that reaches the end of such a function is now an
  error. NegTest `no_return_path`; fixture `cmm_flow_globals`.
- **C±: a long name crashed cmmcomp** (cmmcomp audit, 2026-10-30). The
  local's assembly name went into a buffer of 64 characters, and asmcomp
  stops at about 120. A name now has at most 50 characters, with a message
  past that (1000 since step P5 of #93, above). NegTest `name_too_long`.
- **C±: three defects of the Dirac notation, which gave wrong results
  without a message** (docs/design/dirac-expressions.md section 2). The
  outer product was transposed: `A # |a⟩⟨b|` gave `b aᵀ`, and
  `A # |B| - |a⟩⟨b|` subtracted `b aᵀ`. `a # |M|a⟩` wrote `a[0]` before
  the next rows read it. `a # k+1 -> |a⟩` with an `int` vector emitted
  nothing. A result computed with these up to v9.1 needs checking; with
  `K = g P x` and `P` symmetric, as in an RLS filter, the transposed outer
  product is the same matrix up to rounding. Fixture `dirac_shapes`.
- **C±: a `for` loop with a literal past the word in an int-only processor
  ran its body once** (#14). A program with no float keeps `#NBMANT` 23 and
  `#NBEXPO` 8, and cmmcomp took the int as 32 bits when it moved a loop's
  test to the bottom: at `#NUBITS 8`, `for (k = 0; k < 200; ...)` (200 is
  -56 in the word) skipped the first test and ran once; the hardware runs it
  0 times. The loop rewrite and the `switch` dispatch now use `#NUBITS`;
  constant folding keeps its range, and a folded value is taken to the word
  as the hardware computes it (`100 + 100` is -56 at 8 bits). A decimal
  literal used as a value must now fit the word: `200` at 8 bits is an
  error, as `3000000000` is at 32. The most negative int is written as in
  C, `-128` at 8 bits and `-2147483648` at 32; `a - 128` is still an error.
  An array size, a port and a directive take any literal; an array longer
  than an int index reaches (`int v[200]` at 8 bits) gives a warning.
  Fixture `cmm_nubits8`; NegTests `int_word8`, `int_minus128`.
- **C++: a float literal is rounded once, as in C±** (#12). cppcomp read it
  into a host `double` and wrote that back with `%.17g`, so the assembler
  rounded a second time, and a literal within 2^-53 of the point halfway
  between two SAPHO floats could come out one unit off. The literal's text
  now goes to the `.asm` as written (`digits.digits[e[-]digits]`, the form
  cmmcomp writes); the `double` stays for what the compiler computes.
  test96: a 72-digit literal just below the halfway point between 1.0 and
  1.0 + 2^-22 is 1.0, as in C±.
- **C±: a function with ten or more parameters compiled to a wrong call.**
  cmmcomp kept the type of each parameter as a decimal digit of one `int`,
  so ten floats (2222222222) or eleven ints overflowed it: the call loaded
  no argument and gave no message, and twelve parameters stopped with
  "parameter list doesn't match the original". The types are a list now,
  and the limit of 16 parameters is gone: a function takes as many as it
  needs (the error "has more than 16 parameters" and its negative test
  `params_17` are removed). Fixture `cmm_params`. Manual:
  docs/language-cmm.md.
- **The size ratchet held only the examples it already knew.** A C±
  example with no line in `size_baseline.txt` passed with "no baseline", so
  `cmm_braces`, `cmm_decl_list`, `cmm_flit`, `cmm_ilit` and `cmm_ilit8`
  could grow unseen. They have their lines now, and `regress.sh` fails an
  example that has none (`--update-size` still writes it).
- **`regress.sh` ran only where MSYS2 is `C:\packs\msys64`.** The temp
  folder and Verilator (through `run_verilator_step.ps1`) were written as
  that path; they now come from MSYS2's own `/tmp` and the Verilator
  `Scripts/env.sh` finds, and off Windows `TMP` is left alone. `est.py`
  takes `$YOSYS` or the `yosys` on the PATH.
- **The CHANGELOG's version links stopped at v7.1** (issue #51): v8.0,
  v9.0 and v9.1 had no link line, and `[Unreleased]` compared from v7.1.
  `Scripts/check_changelog.py`, run by `regress.sh`, now fails a heading
  without its link and an `[Unreleased]` that does not compare from the
  newest version.
- **Contributor documents described an older YANC** (issue #2):
  CONTRIBUTING.md (the CI, `--lang`, the symbol table, how to build), the
  tool options in docs/command-line.md and the package README, where the
  gcc version to avoid is written, the `0.1` message in docs/messages.md
  and the pull request template. The rule against apostrophes in `//`
  comments of `.l`/`.y` files is gone: more than ten such comments build
  with today's bison and flex.
- **`x / 0` gave 0 at `#FROUND 2`** (every C++ program) instead of the
  largest value with the quotient's sign, as level 1 does (now written in
  docs/floating-point.md). The
  divider marks a zero divisor with an exponent above every valid one; it
  was the largest of its field, and level 2's rounding carry wrapped it to
  a negative exponent, which the normaliser flushed to zero. Now it leaves
  room for the carry (`SAPHO/ula.v`, `ula_fdiv`). Found by the ALU
  testbench; `Scripts/hw/tb_fdiv.v` checked the marker, not the result.
- **The manual promised exact truncation at `#FROUND 1`.** Level 1 cuts the
  smaller operand of an addition before adding, so a difference can come
  out a few units of the last bit above the exact result and `a - b` is
  not always exact for `b` between `a/2` and `2a`; in long sums its errors
  cancel and it is close to level 2. The hardware stays (a fix made long
  sums twenty times worse, measured); docs/floating-point.md and the
  `#FROUND` messages say what it does. docs/design/fround1-subtraction.md,
  `Scripts/hw/fadd_acc/`.
- **C±: a brace list of more than about 25 values crashed cmmcomp.** The
  `#arrayd` line went through a 256-character buffer (since the brace lists
  came in); it is now written straight to the file. An instruction with a
  long literal or name had the same problem in a 100-character buffer.
- **C±: `#NBMANT 25` before `#NBEXPO 6` stopped cmmcomp** with "the biggest
  integer this thing can hold is -2147483648": the int-literal limit used
  the width of the directives read so far (34 bits for a moment) in an `int`.
- **asmcomp refuses `#NUBITS` above 32** with a clear message; the words
  are built in a C `int` and were cut without a word.
- **asmcomp: the range of an array file's floats is checked exactly** (the
  encoder, not a host float), and a complex line like `1e-8+2e-8i` splits
  at the right sign.
- **C±: a complex literal kept only 6 decimals.** cmmcomp split it through
  a host float printed with `%f`, so `0.0000001 + 1i` lost its real part.
  The parts are now split on the text. cmmcomp also dropped its own copy of
  the constant encoder: its approximation notes and range errors come from
  the exact encoder asmcomp uses (TODO item 5, step 4), so they report the
  value that goes into the memory (`0.1` -> 0.099999994039535522, not
  0.10000000894070).
- **`norm()` at 8 or 16 bits with the default `#NUGAIN`.** `NUGAIN` is a
  signed `NUBITS`-bit parameter: 128 at 8 bits was -128 and `norm()`
  divided by a negative number. asmcomp now refuses a `#NUGAIN` that does
  not fit the word when the program uses `norm()`, and writes `NUGAIN` 1 in
  a processor that does not (nothing reads it there).
- **A zero replication in the stack** (`core.v`, a 1-bit pointer) that
  Vivado flags and stricter tools refuse; the truncation warnings of five
  constants of the ALU and one of `myVGAText` are gone (same values,
  written at their own width; the logic is identical, Quartus and Vivado
  compared). docs/multiprocessor.md lists the warnings to expect.
- **C++: `char s[] = "..."` (no size) got no words** and the copy of the
  string ran past it; it now has the string's length plus the NUL.
- **The shared assembly passes cut lines longer than 4,096 characters**;
  they read lines of any length now (a long `#arrayd`).

### Removed
- **`Compilers/CMMComp/Tests/PulseSim/`** (#108): a top level of `proc_sim`
  with a random generator, which no script ran and whose testbench had no
  expected output. `proc_sim` itself is still simulated against its
  `golden_sim`.

## [v9.1] – 2026-10-20

A keyboard and a screen, and text on them as on a PC. `myVGAText` joins
`myKeyPS2`, both audited (a filtered PS/2 clock, Ctrl, safe resets), with
one code table for the two; C++ gets `<iostream>`, `<cstdio>` and a
complete `<cstring>` on them, and cppcomp gets the overload rules they
needed. Programs in C+- and C++ need no change: every program of the
regress compiles to the same assembly as in v9.0. `myKeyPS2` has a new
output, `tem_tecla`, which may stay unconnected.

### Added
- **`SAPHO/myVGAText.v`: a VGA text screen written with `toma_sync(k, w)`.**
  640 x 480 at 60 Hz, 80 x 30 characters of 8 x 16, white on black, a
  blinking underline cursor. Words 32-126 are characters; 10, 8 and 9 are
  new line, erasing backspace and tab; 128 clears; 129 with a line and a
  column places the cursor; a new line from the last line scrolls (a
  top-line register, nothing copied). The block answers the `toma` only
  when the word is carried out, so nothing is lost while it clears. One
  clock, the 25 MHz pixel clock; one-bit outputs (`hs`, `vs`, `ativo`,
  `pixel`) that each board maps to its converter. The font is Modern DOS
  8x16 (CC0 1.0), ASCII only, inside the `.v`, written by
  `Scripts/gen_vga_font.py`. 332 logic elements and 33,184 memory bits on
  a Cyclone IV E; works with an 8-bit processor. Testbench
  `Scripts/hw/tb_vgatext.v`; regress pass `VGATEXT` (C± and C++ SAPHOs of
  8 bits with a keyboard and a screen). Manual: docs/peripherals.md.
- **`myKeyPS2`: Ctrl and `tem_tecla`.** Ctrl+A to Ctrl+Z give 1 to 26
  (either Ctrl, Shift or not); Ctrl with any other key gives nothing. A new
  output `tem_tecla`, 1 while a character waits, lets a program wired to an
  input port ask "is there a key?" without blocking in `cade_sync`.
- **C++: `<iostream>`, `<cstdio>` and a complete `<cstring>`.** `std::cout`
  writes on `myVGAText`, `std::cin` reads `myKeyPS2`, as on a PC: `cout <<`
  text, `char`, `bool`, `int`, `unsigned`, `float` (6 significant digits),
  `endl`, `hex`/`dec`/`oct`; `cin >>` `int`, `unsigned`, `float`, `char`,
  a word; `cin.getline`, `get`, `peek`, `ignore`, `fail`. What is typed is
  echoed and Backspace edits it before Enter. `<cstdio>`: `putchar`, `puts`,
  `getchar`, `fgets` and kin. `<cstring>`: `strlen`, `strcmp`, `strncmp`,
  `strcpy`, `strncpy`, `strcat`, `strncat`, `strchr`, `strrchr`, `strstr`,
  `memmove`, `memcmp`, `memchr`. Links set by `#define` (keyboard 0, screen
  1 by default). Printing a number needs no divider. `printf`, `scanf` and
  `std::string`: later (issue #5). Manual: docs/language-cpp.md, section
  "Text on the keyboard and the screen"; tests test92, test93 and a third
  system in the regress pass `VGATEXT`.
- **C++: `operator<<` and `operator>>` can be overloaded**, and an operator
  that returns a reference chains (`s << a << b`).
- **One code table for the keyboard and the screen** (docs/peripherals.md):
  0-127 ASCII, 128-159 screen commands, 160-255 the keyboard's special keys
  (none delivered yet), which the screen always ignores.

### Fixed
- **C++: an overloaded method was called by a label that does not exist**
  (`p.put(3)` with `put(int)` and `put(float)`): the program compiled and
  did not assemble. A method call now picks its overload as a free function
  call does.
- **C++: overloads by `char`, `bool` and `unsigned`.** They were one type
  with `int` (`f(char)` beside `f(int)` was "a redefinition"); `'A'` was an
  `int` and `true` an `int`; a reference parameter (`int&`) never matched an
  overloaded call. The choice now follows C++'s ranking. Every C++ program
  of the regress compiles to the same assembly as before.
- **A link used only by code that is never called** left a `#LKSYNC` behind
  and asmcomp refused the program (C± and C++).
- **`myKeyPS2`: `ps2_clk` filtered.** A slow or ringing edge on the
  open-drain line could count as two edges and lose the frame; a new level
  now counts after 8 cycles of `clk`.
- **`myKeyPS2`: a reset of the block alone gave a phantom character** when
  the program's C bit was 1. On reset T now takes C.
- **`myVGAText`: the first word after reset could be lost.** A word offered
  while the reset clears the screen (2,400 cycles) was answered without
  being carried out; it now waits. On reset C takes the program's T, so the
  block can also be reset alone.
- **`myVGAText`: outputs reset** (syncs at 1, `ativo` and `pixel` at 0) and
  the screen memory no longer read past its end in the blanking.
- **DE2-115 mapping: `VGA_CLK = ~clk`** recommended in the manual, so the
  converter latches in the middle of the pixel (not checked on the board).

## [v9.0] – 2026-10-19

Peripherals: blocks in `SAPHO/` that sit beside a processor, with a manual
chapter of their own. The first new one is a PS/2 keyboard read with
`cade_sync(k)`; a VGA text screen fed by `toma` comes in v9.1. Also: an
integer-only processor needs no float format, two `F_SCL` defects and a
cut port number fixed, a self-checking testbench of the whole ALU.
Programs in C+- and C++ need no change. A hand-written `.asm` may get a
wider operand field (a high port number); `SAPHO/` and asmcomp must come
from the same release.

### Changed
- **A processor without float needs no float format.** asmcomp checks
  `NUBITS = NBMANT + NBEXPO + 1` only when the program uses float (a float
  opcode, or a float constant or variable in memory). A 16-bit integer program
  without `#NBMANT`/`#NBEXPO` was refused, since the defaults 23/8 add up to
  32; it is accepted now (fixture `cmm_nofloat`). The message names the
  three widths.

### Added
- **`SAPHO/myKeyPS2.v`: a PS/2 keyboard read with `cade_sync(k)`.** The
  block hands the program one character per key press, ready: Shift,
  the `E0`/`F0` sequences and the table are in the hardware, `LAYOUT`
  `"ABNT2"` (default) or `"US"`, Enter/Backspace/Tab/Esc as their ASCII codes;
  releases, arrows, F-keys, the keypad and Caps Lock give nothing. A queue
  of `DEPTH` characters (4), read through a register; a 1 ms timeout
  forgets a frame cut in the middle. 233 logic elements and 92 registers
  on a Cyclone IV E. Works with an 8-bit processor. Testbench
  `Scripts/hw/tb_keyps2.v`; regress pass `KEYPS2` (C+- and C++ SAPHOs of
  8 bits). From Dênis's keyboard project, whose program drops from 1,012
  to 59 instructions with it.
- **A manual chapter for the peripherals** (`docs/peripherals.md`): the
  FIFOs (moved from "Several processors") and the keyboard.
- **A self-checking testbench of the whole ALU** (`Scripts/hw/tb_ula.sh`,
  regress step 4a0): 42 operations in three formats at every `#FROUND`
  level, against references derived from what each operation means.
- **Round to nearest is shown unbiased on varying data** (fixture
  `cmm_fround_mean`, TODO item 2 closed): 1,024 pseudo-random additions end
  at -10 ULP (one standard deviation) at `#FROUND 2`, against -490 ULP
  truncating; `model.py` in the fixture computes every line and the regress
  checks the golden against it.
- **asmcomp refuses an exponent too short for the mantissa**,
  `NBMANT >= 2^(NBEXPO-1)` (12/3, say): with no hidden bit 1.0 needs the
  exponent -(NBMANT-1), out of reach. Same rule: only with float.

### Fixed
- **A port number wider than the data address was cut** (hardware and
  asmcomp). `io_ctrl` took the port of `IN`/`OUT` from the operand cut to
  the data-address width, so a program with few variables and more ports
  lost the port number's top bits: `out_en` went `x` in simulation on every
  `OUT`, and on a board `out(2, ...)` could land on port 0. asmcomp also
  sized the operand field from the memories only, so a short program cut a
  high port number in the instruction itself. Now `io_ctrl` reads the whole
  operand and asmcomp widens it to hold the highest port or link number
  (`max_io` in `app_log.txt`). The generated testbench compared `out_en`
  and `req_in` with `2^k` as a C `int`, which went negative at port 31; it
  tests the port's bit now. Found on 2026-10-19 by an 8-bit keyboard echo
  with two variables and three output ports; fixture `cmm_ioports` (ports 31
  and 9, nothing came out on either before).
- **`F_SCL` (`ldexp`, used by `exp()`/`log()`) saturated a huge scale at the
  smallest exponent:** the exponent sum wrapped when k came near `INT_MAX`
  (exp of a huge x, whose k `F2I` saturates); the sum is one bit wider now.
  At `#FROUND` 1 and 2 a zero scaled came out with its exponent moved, so
  `== 0.0` failed; it stays the canonical zero. Found by the new ALU
  testbench. Cost on `sapho_all` (DE10-Nano, seed 1): 3,566 -> 3,554 ALMs,
  33.10 -> 32.17 MHz, within one seed's spread; the critical path is still
  `F_ADD` -> normaliser, `F_SCL` is not among the 10 worst (Yosys: the whole
  ALU 7,638 / 8,425 LUT4 at levels 0 / 2, unchanged).
- The waveform's float view of the ALU (`YANC_SIM_VIS` in `ula.v`) selected
  bits outside the word when the format did not fill it; it is generated only
  when the format fills the word.

## [v8.0] – 2026-10-18

A faster processor and C's answer for a float condition. **Breaks a
hand-written `.asm` with a division** (now five words for `DIV`/`MOD`, four
for `F_DIV`; asmcomp names what is missing), and `SAPHO/` and asmcomp must
come from the same release, as in v6.0. Programs in C+- and C++ need no
change.

### Changed
- **`sapho_all` from 21.8 to 32.4 MHz on the DE10-Nano (+48 %, mean of three
  seeds) and from 23.5 to 37.3 MHz on the ZYBO (+58 %), the same area.** The
  steps below, each timed on one seed; the numbers after each are that
  seed's (docs/design/pipeln-and-division.md 4.4).
- **The dividers take five and four cycles; `sapho_all` from 21.82 to 29.66
  MHz** on the DE10-Nano part (3,558 -> 3,652 ALMs). `DIV`/`MOD` are cut
  into five stages and `F_DIV` into four (`STG` of `ula_idiv`/`ula_fdiv`),
  so the compilers write `DIV x; NOP; NOP; NOP; QUO` (also `MOD`/`REM`) and
  `F_DIV x; NOP; NOP; F_QUO`. A hand-written `.asm` with a division must
  write the longer sequence: asmcomp names what is missing. The float add
  and the `JIZ` after it limit now (docs/design/pipeln-and-division.md 4.4).
- **Every mux of `SAPHO/` guided by the opcode parameters; 29.66 -> 30.90
  MHz** (3,652 -> 3,600 ALMs). `ula_mux` and `norm_mux` are an OR of one
  term per operation the program has, instead of a `case` whose absent
  inputs were don't cares; no `x` is left in the processor. Same ports.
- **`JIZ` reads the arithmetic unit before the float normaliser; 30.90 ->
  32.67 MHz** (3,600 -> 3,541 ALMs). asmcomp puts a `NOP` between an
  operation that goes through the normaliser (`F_ADD`, `F_MLT`, `F_DIV`/
  `F_QUO`, `I2F`, `F_INN`, ...) and a `JIZ` right after it; the compilers
  never write that pattern, a hand-written `.asm` may. The generated top of
  a program without `in()` ties its input wire to 0 (it was undriven).
- **The `LDI`/`ILI` read index also leaves the normaliser out** (31.54 MHz,
  3,507 ALMs; the change against 32.67 is placement noise, one seed each).
  The `NOP` rule covers `JIZ`, `LDI` and `ILI`.
- **The normaliser counts leading zeros with a tree** (`ula_lzc`, log2 of the
  mantissa width in levels) instead of a chain; the same outputs, the same
  clock and area within noise (31.82 MHz, 3,535 ALMs).
- **The instruction decoder in the ALU's form**: each row a term guarded by
  its mnemonic's parameter, OR-ed, instead of a case (the same outputs on
  every opcode; 33.10 MHz, 3,566 ALMs, within noise).

### Fixed
- **A float as a condition gives C's answer in both compilers.** C++ took
  every float condition as true, even zero (SAPHO's zero float is not an
  all-zero word): `if (0.0f)`, a loop on a float that reaches zero, `!x`.
  C+- converted the float to int first, truncating, so every float in
  (-1, 1) was false (`if (0.5)`, `while (err)` with a small error). Both
  now test the mantissa, `AND 2^NBMANT - 1` before the jump: one word and
  one cycle per float condition. In C+- also: `&&` and `||` take floats
  (an error before), a `comp` condition is true when its real or its
  imaginary part is not zero (C99), the warnings of the remaining
  conversions (a float `switch` or array index, a `comp` into an `int`)
  say they truncate (they said "round"), and the four warnings of the
  conditions are gone. `Scripts/fcond` checks every form against the host
  C/C++ compiler at three float formats and three `#FROUND` levels, in the
  regress (TODO 33).
- **`Scripts/hw/fmax.sh` and `vfmax.sh` copy the two `.mif`.** Since v7.1 the
  generated Verilog names its memories by bare name, and the scripts copied
  only the `.v`: a fit would have run with an empty program memory. They now
  copy both `.mif` beside the project and stop if the tool reports one
  missing.

### Added
- **`Scripts/hw/path_groups.py`**: the worst path of each destination block
  in a long timing report. `fmax.sh` and `vfmax.sh` now write the 3000 worst
  paths (`many_paths.txt`), so the block that limits after the worst one is
  no longer hidden behind it.
- **`fmax.sh` and `vfmax.sh` take `HDL=<dir>`** (time a modified copy of
  `SAPHO/`), and `vfmax.sh` a `TAG`. **`Scripts/hw/clock_exp/`** builds the
  clock experiments of 2026-10-15 and checks that the tree leading-zero
  count gives the normaliser's output unchanged; `sapho_all` reached 32.07
  MHz on the DE10-Nano part against 21.82 (experiments only, `SAPHO/`
  unchanged; docs/design/pipeln-and-division.md 4.3).

## [v7.1] – 2026-10-13

There is no v7.0: the links between processors (`toma`/`cade`) were
finished as v7.1 before any release.

### Added
- **The YANC manual (`docs/`).** Installing, a first program in C± and C++,
  the command line, the two languages, the directives, the library and its
  costs, the float format, several processors, simulation and the
  waveform, the messages; a message reference and the instruction set,
  generated from the sources (the regress fails when either falls behind).
  Every claim was checked by compiling or simulating. Built with Sphinx
  (MyST, Furo); the CI builds it on every push with warnings as errors; each
  release attaches it as `yanc-docs-<tag>.zip` and publishes it on GitHub
  Pages, for nipscern.com/library/yanc to serve.
- **`toma` and `cade`: SAPHOs pass values to each other over links.**
  `toma(k, x);` on one processor hands `x` over its link k, `y = cade(k);`
  (int) or `fcade(k)` (float) on the partner takes it: whoever arrives first
  waits, nothing is lost or read twice. A processor can have any number of
  links (numbered from 0, each joining two processors, usable both ways),
  so chains, fan-out and fan-in are written directly. The word goes
  unconverted (a float arrives exact when both processors have the same
  `#NBMANT`/`#NBEXPO`; both need the same `#NUBITS`). Two instructions,
  `TOM k` (20) and `CAD k` (21), the operand being the link number; each
  waits in place (the fetch takes its own address again) until the
  partner's bit lets it through. Per link each side owns one bit (the
  writer T, the reader C, a value waits while T != C) plus the writer's
  waiting flag. Generated only where used: link k only with `TOM k` or
  `CAD k` in the program; the operand compare and the multiplexers only with
  two or more links of a kind (Yosys: `sapho_all`, with no link, cell for
  cell the same; a second TOM link +18 cells, a second CAD link +71). Every
  link is synchronized (two flip-flops on the partner's bit, the offered
  word held in a register), so it works across clocks; the forms
  `toma_sync(k, x)`, `cade_sync(k)`, `fcade_sync(k)` declare the partner on
  the same clock and drop the synchronizer (4 cycles a value faster,
  measured: 8 against 12 back to back); a link used both ways is an error.
  Pins per link `toma_k`, `valeu_k` / `cade_k`, `taqui_k`, `cade_dado_k`,
  and one `toma_dado`; wire `W.toma_i -> R.taqui_j`, `R.cade_j ->
  W.valeu_i`, `W.toma_dado -> R.cade_dado_j`. Simulated alone, a processor
  gets its testbench as the partner of each link (it reads `cade_k.txt`
  beside the source and writes `toma_k.txt` in the output folder). Regress: `LINK` (pairs, C+- and C+-/C++), `LINK2`
  (pairs on 20 / 27.3 ns), `LINKALL` (below), `LINK3` (a chain on two clocks
  with the middle in C+- and in C++, fan-out, fan-in, a float), negative
  fixtures in both languages. `docs/design/toma-and-cade.md`,
  `docs/design/toma-and-cade-links.md`. The board check and the Quartus constraints
  are still to do.
- **The whole processor over `toma`/`cade` (`LINKALL`).** `sapho_all_a`
  hands its result to `sapho_all_b` (each is `sapho_all` plus the lines
  marked `// LINK`; regress fails if they drift from `sapho_all.cmm`), on
  one clock and on two, and `sapho_all` alone runs with its output fed back
  (input = last output XOR 7). Checked against `model.py`: A = 4, B = 10,
  the fed-back cycle 4, 11, 13, 8, 12, 0. The pair is the design for the
  two-processor Fmax and the board check of the synchronized link.
  `docs/design/toma-and-cade.md` 8.6.
- **`sapho_all` takes every 4-bit input.** Inputs 0 to 4 are read as 8 to
  12, so its output can always be fed back; 5 to 15 give what they gave
  (the golden, 7 -> 4, and the board table unchanged). 921 -> 933
  instructions.
- **`SAPHO/myDCFIFO.v`: a FIFO between two SAPHOs on different clocks**,
  ports in the style of the Quartus `dcfifo` (`wrclk`/`wrreq`/`wrfull`/
  `wrusedw`, `rdclk`/`rdreq`/`rdempty`/`q`/`rdusedw`, `aclr`). Gray-code
  pointers through two flip-flops; the same behaviour as `myFIFO` on each
  side (the word of the `wrreq` cycle, show-ahead read); holds LENGTH words
  (a power of two). Regress: the `FIFO` pass adds a SAPHO writer and a C+-
  reader on 20 ns / 27.3 ns clocks both ways, and `Scripts/hw/tb_dcfifo.v`.
  The board check and its Quartus constraints are still to do
  (`docs/design/myfifo.md`).
- **C±: the empty statement `;` and the empty block `{ }`**, as in C: a
  waiting loop is `while (in(1)) ;`. Both emit nothing. Regress:
  `cmm_empty`.

### Changed
- **Opcodes from `ADD` up move by 2** to make room for `TOM`/`CAD` among the
  flow-control opcodes (below 32). An encoding break: SAPHO/ and asmcomp must
  come from the same release (as since v5.5). No `.asm` golden or simulation
  output moved.
- **The compilers' own names in the `.asm` start with `__`** (loop and
  switch labels, `aux_var`, the stdlib's scratch words, the `float_*`
  routines, cppcomp's runtime routines and temporaries), and user names may
  not: C+- refuses a name starting with `__`, C++ any name with `__` in it
  (C++ reserves them). Every C+- `.asm` golden changed by these renames only.
- **The tools install on the PATH and find their own folders.** The release
  package carries `install.bat` / `uninstall.bat` (Windows: `bin\` on the
  user PATH, no administrator rights; an older YANC's `bin\` is taken off)
  and `install.sh` (Linux: a launcher per tool in `~/.local/bin`, or
  `$PREFIX/bin`). The tools look for the folders that come with them next to
  their own executable (`Compilers/common/exe_dir.c`): cmmcomp and asmcomp
  use `Macros/`, asmcomp `SAPHO/`, cppcomp searches `Header/` after any
  `-I`, and the last argument of `gen_gtkw` (the `comp2gtkw` path) is
  optional. In a repository build they find the `Compilers/` and `SAPHO/`
  folders the same way. The options that named those folders are gone: `-m`
  (cmmcomp, asmcomp) and `-d` (asmcomp); a missing folder is an error that
  says to install YANC again. `cppcomp -h` now says C++, and `gen_gtkw -h`
  prints its usage.
- **The command lines and the folders follow the usual conventions.** The
  source file is the argument without an option in every tool (`-i` is
  gone). The files the user writes stay beside the source (the `.cmm` /
  `.cpp`, the files that initialise arrays, the simulation inputs
  `input_N.txt` and `cade_k.txt`); everything generated goes to one output
  folder, `./<name>` unless `-o` says otherwise: `<name>.asm`, the tables,
  `app_log.txt`, `<name>.v`, the `.mif`, `<name>_tb.v`, the simulation
  outputs. There are no `Software/`, `Hardware/`, `Simulation/` or `Temp/`
  folders any more, and no `-p` or `-t`: cmmcomp and cppcomp take `-o`,
  asmcomp writes beside the `.asm` it reads. The compilers record the source
  folder in `prog_log.txt` (`srcdir`), where asmcomp finds the user's files.
  asmcomp's `-f` / `-c` default to 100 MHz and 10000 clocks (0 gave a
  testbench with an infinite clock period); missing folders are created (all
  levels); `gen_gtkw`'s third argument is the folder that holds the output
  folders. The test projects moved to the same layout (`Tests/<p>/<p>.cmm`
  beside its files), and the scripts, the regress and the CI with them.
  AURORA adapts with v7.1. Fixed on the way: cmmcomp re-read the source for
  the waveform's C± track at `<proc>/Software/<name>.cmm`, which failed when
  the file was not named after the processor; asmcomp took garbage for
  `#NUBITS`, `#NBMANT` and `#NBEXPO` when a program left them out, instead of
  the defaults 32/23/8.
- **UTF-8 everywhere, and no absolute path in the generated Verilog.** On
  Windows each tool carries a manifest that makes it work in UTF-8, as on
  Linux and macOS: a folder or file name with accents reaches the tools
  intact (before, they got it in the Windows code page and `srcdir` in
  `prog_log.txt` came out mangled). The generated Verilog names its files
  relative to the output folder: the `.mif` memories, `output_N.txt`,
  `toma_k.txt` by their bare names (the PC table and the waveform already
  were), `input_N.txt` and `cade_k.txt` by the way to the source
  (`../input_0.txt` by default). The simulation runs from the output folder,
  the folder can move with its source, and the simulators never see a
  non-ASCII path. `multi_proc` copies each processor's `.mif` beside the
  run for Verilator too. Regress: `yanc` compiles and simulates a program in
  a folder named with accents and spaces.
- **The processor takes the name of its source file**, as `gcc` names the
  program: `filtro.cmm` makes the processor `filtro` (`filtro.v`, module
  `filtro`, its memories and testbench). `#PRNAME`, `#pragma yanc prname` and
  the `-n` option are gone; the two directives are now errors that say to
  rename the file instead. They could disagree before: `-n` named the `.asm`
  and the pc table, `#PRNAME` the `.v`, the module and the testbench.
  Negative fixtures `prname_gone.cmm`, `prname_gone.cpp`. Since the name
  becomes a Verilog module's, cmmcomp and cppcomp refuse a file whose name
  cannot be one (`my-prog.cmm`, `2fast.cpp`, `begin.cmm`: characters other
  than letters, digits and `_`, a leading digit, a leading `__`, a Verilog
  or SystemVerilog keyword), saying to rename the file; before, the tools
  wrote a module the simulator or the synthesizer refused later
  (`Compilers/common/proc_name.c`; fixtures `begin.cmm`, `bad-name.cmm`,
  `module.cpp`, `2fast.cpp`). The negative regress keeps each fixture's
  file name.
- **`cppcomp` preprocesses the C++ itself, as gcc does: `cpppp` is gone.**
  `cppcomp filtro.cpp` is the whole front end, one call as `cmmcomp
  filtro.cmm`: the preprocessor (`cpppp.c`, now part of cppcomp) works in
  memory, so there is no `pp.cpp` any more.
  `-I <dir>` moved to cppcomp, and `cppcomp -E` prints the preprocessed text,
  as `gcc -E`. The messages point to the file and line written (an error in
  an included header names the header) instead of the line of `pp.cpp`, and
  the waveform's source track (`src_lines.txt`) shows each line as written
  (`x + K`, not the expanded `x + 3`), as for C±; that track is named after
  the language (`C++` or `C+-`, from a `lang` line the compilers write to
  `prog_log.txt`, read by `gen_gtkw`). No
  `.asm` golden moved. `cppcomp -h` exits 0 and writes to stdout, and no
  longer lists the build-time defaults of the compiler.
- **The tables have names that fit both languages:** `cmm_log.txt` is
  `prog_log.txt` (the variables, `num_ins` and `srcdir` asmcomp reads) and
  `trad_cmm.txt` is `src_lines.txt` (the source text the waveform shows). A
  C++ program wrote them under the C± names.
- **`yanc`, the driver: one command from the source to the processor.** As
  gcc runs its own tools, `yanc prog.cmm` (or `prog.cpp`) runs cmmcomp (or
  cppcomp) and then asmcomp, found next to it, and prints `SAPHO processor
  ready: prog/prog.v`; `yanc -S` stops at the assembly, `yanc prog/prog.asm`
  only assembles (so an IDE can show the two steps apart), `-v` shows each
  command. Options: `-o`, `-I` (C++), `-f`, `-c`, `--wave-arrays` (C±),
  `--lang`. It stops at the first tool that fails with that tool's exit code,
  and stops at the Verilog (no simulation). `Compilers/Driver/yanc.c`; the
  release installs it with the others, and the Quick start is one command.
  Regress: a `yanc` phase (C± `.asm` = golden, `-S` then the `.asm`, C++
  `.asm` = cppcomp's, errors stop it).
- **`asmcomp` does both passes: `appcomp` is gone.** Its first pass (the
  appcomp program: `app.l`, `eval.c`, `variaveis.c`) is now
  `ASMComp/Sources/pass1.l` and `pass1.c`, a scanner of its own (prefix
  `app`) that asmcomp runs before the second pass; it still writes
  `app_log.txt` (labels, sizes, parameters) beside the `.asm`, where the
  second pass and AURORA read it. `asmcomp prog/prog.asm` is the whole back
  end. `check_isa.py` checks the first pass's mnemonic list (TODO item 25,
  closed).
- **English by default, `--lang=en|pt` in every tool.** The messages are in
  English unless `--lang=pt` (or `--lang pt`) or the environment variable
  `YANC_LANG=pt` says otherwise; the option wins over the variable, and any
  other value is an error. `-en` and `-pt` are gone. cmmcomp and asmcomp
  speak both languages (cmmcomp keeps its tone in English too);
  cppcomp and gen_gtkw accept `--lang` and stay in English. One
  implementation for all: `Compilers/common/yanc_lang.c`. The regress sets
  `YANC_LANG=en`.
- **cmmcomp's `-A` / `--array` is `--wave-arrays`**, a name that says what it
  does: every array element becomes its own signal in the waveform.
- **The README is short: what YANC is, how to run it, how to develop it.**
  The rest is in the manual (above). The release examples lost the
  directives that have defaults (`#NDSTAC`, `#SDEPTH`, `#NUGAIN`), and
  `my_program.cpp` gained the `#pragma yanc` lines that match
  `my_program.cmm`'s header.
- **The design notes moved to `docs/design/`**, with an index
  (`docs/design/README.md`); `docs/` itself is the manual.

### Fixed
- **An `.asm` written by hand did not assemble.** Without the compiler's
  `prog_log.txt` beside it, asmcomp wrote the `.v` and the memories and then
  stopped with an error before the testbench (exit 1); without a `#PRNAME`
  line it named the processor with whatever followed (`module 5`). Now the
  `.asm`'s file name names the processor, checked as a source's is, and a
  missing `prog_log.txt` means no source: the waveform has no source line
  and no variable names, and the program's files are looked for beside the
  `.asm`. Compiled programs are unchanged (their `.asm` has the source's
  name). Regress: the `yanc` phase assembles and simulates an `.asm` alone
  in a folder (found by AURORA).
- **`gen_gtkw` lost the Assembly and source tracks when the output folder
  was not named after the processor** (`yanc -o build`, an `.asm` in a
  folder of another name): it looked for the translate files only in
  `<base>/<processor>/`. It now also takes `<base>` as the output folder
  itself, and leaves out a translate file that is not there.
- **cmmcomp: four messages that misled.** A function with more than 16
  parameters kept the first 16 and failed later with "parameter list doesn't
  match"; it now says the limit. A comp given to `sinh`, `cosh`, `tanh`,
  `floor`, `ceil` or `round` said complex square roots were not coded; it
  now names the function. The duplicate `#TOAQUI` error and its Info line
  were English only; they follow `--lang`. "aproximated" is "approximated".
  Two messages that could no longer appear are gone ("exp(.)/log(.) of a
  complex number isn't implemented": both take a comp).
  NegTests `params_17`, `sinh_comp`, `toaqui_twice`.
- **cppcomp: four programs that compiled into the wrong thing, and two
  preprocessor gaps** (found writing the manual, 2026-10-13; `test91`,
  NegTests `pp_error.cpp`, `pragma_fftsiz.cpp`):
  - `p + n` and `p - n` on a pointer to a struct of k words added n, not
    n·k (`p++` was right); `p - q` now counts elements too;
  - a range-for over a `std::vector` (any object with `size()` and
    `operator[]`) ran zero times; it now visits every element, and a
    range-for over anything else is an error;
  - `delete[]` ran no destructor: `new T[n]` of a class with a destructor
    now keeps n in a word before the array, and `delete[]` destroys the n
    elements, last first;
  - `010` was ten: a literal starting with 0 is octal, as in C++ (an 8 or 9
    in it is an error);
  - `#error` did not stop the compiler (now it does, with its message;
    `#warning` warns), and a `// comment` after a `#define` became part of
    the macro (comments now leave every directive line first);
  - `#pragma yanc fftsiz` and `itradd` were accepted and did nothing; they
    are errors now. The comments that called the C++ float "IEEE-754
    single" say what it is: the SAPHO format with the field sizes of IEEE.
- **`check_isa.py` holds the assembler's first-pass mnemonic list to
  `ASMComp.l`** (then appcomp's `app.l`, now asmcomp's `pass1.l`).
  A mnemonic missing there is not counted, and the instruction memory comes
  out one word short (seen while adding `TOM`/`CAD`).
- **A user name spelt like an instruction or like a compiler-made name
  compiled into a wrong program, without a word.** Measured: `int ADD;`
  dropped `SET ADD` (C+-) or printed 0 (C++); a global `main_x` and the
  local `x` of `main` were one word in C++; a global `aux_var` or `pow_b`
  was overwritten by the post-increment or by `pow()` in C+-; a global
  `udm_r` took the remainder of every unsigned division in C++. Both
  compilers now refuse a name whose `.asm` spelling is an instruction or
  already belongs to something else (a global, another function's local, a
  function, the imaginary part of a `comp`), with a message naming both
  owners, and a function named `fim`, `global` or `num_ins`. New negative
  fixtures for both languages (C++ gets a negative phase in the regress),
  `cmm_names` and `test90`. `docs/design/asm-names.md`.
- **`SAPHO/myFIFO.v` lost words.** It stored the word on `data` one cycle
  after `wrreq` (a SAPHO writing with back-to-back `out()` filled it with
  `2 3 4 5 5 6 ...` instead of `1 2 3 4 5 6 ...`), let a write into a full
  FIFO through (which emptied it), and let a read right after a write take
  a stale word. Now it writes in the `wrreq` cycle and `full`/`empty` come
  from the pointers. The DTW project's outputs are unchanged. Regress: the
  `FIFO` pass (a C+- writer through `out()`, and `Scripts/hw/tb_fifo.v`).
  `docs/design/myfifo.md`.

## [v6.0] – 2026-10-07

### Changed
- **The dividers take three cycles, and stop setting the clock.** `DIV`,
  `MOD` and `F_DIV` were ~5x the base processor's longest path (the
  `sapho_all` worst path, 91.8 ns, went through `F_DIV`): a program that
  divided ran at ~10-12 MHz. Each divider is now a restoring array cut by
  two registers into three parts of ~30 ns (estimated), under the `F_ADD`
  path; `DIV` and `MOD` share one array (`ula_idiv`). Nothing in the core
  waits: both compilers write every division as `<div> x; NOP; <read>`
  (`asm_divseq`, `Compilers/common/asm_share.c`, after `asm_reach`), and the
  read -- `QUO`, `REM` or `F_QUO`, aliases of the division's own opcode with
  no operand -- finds the result two cycles later. The macros
  (`float_sqrt.asm` and the others) and C++ inline assembly get it too; the
  pc map behind the waveform repeats the division's line. asmcomp rejects a
  division not followed by `NOP` and its read (a hand-written `.asm` must
  write it out). Cost: two more words and two more cycles per division; the
  fixtures that run until the testbench's clock budget ends print fewer
  lines, each new output a prefix of the old one (checked, 17 fixtures).
  `INT_MIN / -1` still wraps; a zero divisor now gives the array's
  all-ones quotient instead of `x` (still undefined, TODO 10.5). Measured
  on `sapho_all`, one fit per board, out of context: **9.43 -> 21.9 MHz** on
  the DE10-Nano (`5CSEBA6U23I7`, Quartus 24.1) and **8.80 -> 23.98 MHz** on
  the ZYBO (`xc7z010clg400-1`, Vivado 2025.2). The limit is now the first
  part of the integer divider (~42 ns, above its estimate), not `F_DIV`.
  Design, history and the numbers: `docs/design/pipeln-and-division.md` section 4.
- **`sapho_all`: one version for the repo and the board tests.** The two
  fixes the students made to the program on the boards are in: `ia[3]`
  zeroed every turn (only inputs 7 and 10 write it) and the array indices
  as `y & 7` (input 14 wrote outside the arrays, over the program's
  constant 0). The two stack-depth terms are now checked, not summed (`s`
  moves only on a wrong value), so the LED table for inputs 5 to 11 stays
  the one the boards were tested against: 0, 11, 4, 7, 11, 8, 0 (`model.py`
  and seven simulations). 998 -> 1017 instructions.

### Added
- `QUO`, `REM`, `F_QUO` in the assembler (the reads above).
- **`size_baseline.txt` covers every C± test** (19 -> 68 programs); 16
  counts went down since the last refresh, none up.

### Fixed
- **`Scripts/hw/fmax.sh` reads the Fmax of an industrial part.** It looked
  only for the 85C slow corner; the DE10-Nano's `5CSEBA6U23I7` reports at
  100C, and the Fmax came out empty.
- **`regress.sh --no-sim` no longer fails `sapho_all-blocks`.** Without the
  simulation phase there is no `.v` to check; the step is skipped, so
  `--update-size --no-sim` can rewrite the baseline.

## [v5.7] – 2026-10-03

### Added
- **Where the clock is lost, and what a paused pipeline would cost.**
  `Scripts/hw/fmax.sh` also writes the 10 worst register-to-register paths
  of the processor and prints the worst one grouped by block
  (`path_blocks.py`); `sapho_all` timed at 10.66 MHz, every worst path from
  the data memory to the PC (TODO item 8). `Scripts/hw/opmix/` counts the
  ALU operation of every cycle in the regress programs and prices an
  optional pipeline with a global pause (TODO item 19). Developer tools,
  not in the package.
- **Code no path reaches is no longer in the program, nor in the hardware.**
  asmcomp builds an operator for every opcode the `.asm` holds, and both
  compilers emitted every function defined: a float division in a function
  nobody calls turned on the divider (the block that sets Fmax), and in C++
  an unused `#include <cmath>` brought float operators, `CAL`, `PSH`, and an
  unused `#include <vector>` the 2048-word heap arena. A new pass,
  `asm_reach` (`Compilers/common/asm_share.c`), walks the `.asm` from the
  entry, the `#ITRAD` interrupt, `#TOAQUI` and `@fim` along fall-through,
  `JMP`, `JIZ` and `CAL`, and drops what it never reaches, with the arrays
  only that code used; `pc_<proc>_mem.txt` and `num_ins` follow, so the
  waveform's source lines stay right. The ISA has no indirect jump, so the
  walk is exact (function pointers and virtual calls are chains of direct
  `CAL`s). cppcomp brackets its heap set-up in `main` with
  `#IFLIVE malloc` / `#ENDLIVE`, kept only when `malloc` is reached. Both
  compilers run it before `asm_share`; the call chain Aurora runs is
  unchanged. Measured: `<cmath>` unused 92 → 17 asm lines, `<vector>` unused
  235 → 17 lines and 2067 → 2 data words. Fixtures `cmm_reach` and `test85`.
- **Each stack as deep as the program goes, in any front end.** Left out of
  the `.asm`, `#SDEPTH` and `#NDSTAC` were 128 in asmcomp, and cppcomp wrote
  128 for every program. Now asmcomp works an undeclared depth out from the
  `.asm` (`asm_depth`, `asm_share.c`): the return-address stack (one word per
  nested `CAL`) and the data stack (isa.tsv's `stack` column), routine by
  routine, the callee first, the depth the same on every path into an
  instruction, a callee's net effect at `RET`, the `#ITRAD` routine's peaks
  on top. Each depth is the peak + 1, at least 2. A declared depth stays (a
  C± directive, a C++ `#pragma yanc sdepth` / `ndstac`; cppcomp now writes the
  directive only then), and recursion keeps 128 with an Info line saying
  why. Over the C++ tests, 84 of 85 get depths of 2 to 8 (test33 recurses);
  every Icarus test was simulated again with both stacks at 128 and no real
  high-water mark passes the depth worked out. The table copy in
  `asm_share.c` gains the stack column, held to isa.tsv by `check_isa.py`.
  Fixtures `cmm_depth` (C±, no directives), `test86` (pragma wins);
  `hardware.txt` of `cmm_reach`, `test33`, `test85` hold the depths.
- **C++: an indirect call tests only the functions it can reach.** The
  dispatch chain of a virtual call or a call through a function pointer
  compared the id with every address-taken function, of any signature, and
  fell through with the arguments still on the stack when none matched. It
  now tests only the functions with the call's parameter count (`this`
  included) and calls the last one without a test: shorter code, and every
  path pops the same words, which `asm_depth` needs. Only a call through an
  invalid pointer behaves differently, and that is undefined in C++.
- **`sapho_all` also fills both stacks.** The fixture that instantiates
  every block now declares `#SDEPTH 8` / `#NDSTAC 8` and uses 7 of each: a
  chain of seven nested calls (`n1` -> ... -> `n7`) and a right-nested chain
  of subtractions that leaves seven words waiting on the data stack (both
  peaks read from the simulation). It is the processor to time the whole
  design on (TODO item 8). The depths are declared because `#PRACA` is the
  top of `main`: asmcomp adds the interrupt's peaks to the program's.
  `model.py` computes the two new terms; `hardware.txt` holds 8/8.
- **The regress holds the stack depths on every simulation.** Each Icarus
  run, C± and C++, now fails when a stack reached its depth (`fl_full` in the
  VCD, `stack_check`), so a stack too small shows up even when the outputs
  happen to match. The C± fixtures no longer declare `#NDSTAC`/`#SDEPTH`
  (66 of them; `cmm_reach` keeps 8/8 for the declared path), so asmcomp
  sizes their stacks: their `golden.asm` lose those two lines and nothing
  else, the outputs are unchanged.
- **`hardware.txt` in the regress.** An optional file next to a test's golden
  lists processor parameters the generated top must have (`F_DIV 0`,
  `MDATAS <64`), in both phases, so a test can say what hardware a program
  must not get.

### Fixed
- **C++: a recursive function nobody calls costs no data memory.** cppcomp
  set up its software call stack (`__cstk`, 1024 words) in `main` whenever a
  function was recursive, even one never called, and asm_reach could not
  drop the set-up. It now sits in `#IFLIVE <the recursive functions>` /
  `#ENDLIVE`; `#IFLIVE` takes a list and keeps its block when any of the
  labels is reached. A dead recursive `fact` now leaves 2 data words, not
  1027. `test88` (dead: no `__cstk`), `test89` (one of two recursive
  functions reached through a pointer: the stack stays; without its set-up
  the frames land on a global array and the test fails).
- **The simulation's stack overflow flag catches a wrapping pointer.**
  `core.v`, `stack`: `fl_full` tested `pointer_nxt >= DEPTH`, which a
  power-of-two DEPTH never reaches (its pointer wraps to 0), and a wrap test
  evaluated at 32 bits that never fired, so a forced NDSTAC 2 gave wrong
  outputs with the flag at 0. It now tests the pointer before the edge: a
  push at DEPTH-1 or a pop at 0. Same flag as before for any other DEPTH;
  `YANC_SIM_VIS` only, the synthesized processor is unchanged.
- **C±: a recursive function is an error, not a wrong program.** C± gives
  every local a fixed data address, so a call to a function still running
  overwrote its values: a recursive factorial compiled without a word and
  printed 1 1 1 for 1!, 3!, 5!. cmmcomp now records every call the walker
  emits and stops on a cycle (`check_rec`, `funcoes.c`): "Error on line N:
  function 'fact' calls itself (fact -> fact). Recursion doesn't fly in C±.
  Really want recursion? Use SAPHO's C++ compiler." (PT and EN).
  NegTests `recursion.cmm`.
- **C++: `<cstring>` compiles, and counts words.** `(const int*)src` in the
  header was a syntax error (a cast took no `const`), and no test included
  it. The grammar takes `(const T*)e` and `static_cast<const T*>(e)` (const
  is cosmetic on this target). The header turned the size into `n / 4`
  words, but `sizeof` is in words here (`sizeof(int) == 1`), so
  `memcpy(b, a, sizeof(a))` copied a quarter of the array: `memcpy` and
  `memset` now take `n` words. `memset` writes `v` to each word, which C
  matches only for `v == 0`. `test87`.
- **C++: `int (*fp)(int) = f;` compiles,** global or local (only the forms
  without an initializer, and `= { ... }` for arrays, were in the grammar).
- **C++: `&f` is the function `f`.** It emitted `LEA f`, taking the
  function's name for a data word, so a call through the pointer gave 0
  (measured: `fp(4)` with `fp = &add3` printed 0, not 7), with no error.
  `test85`.

### Changed
- **The package no longer carries the `HDL/` copy.** Aurora's main pins v5.6
  and reads the processor only from `components/SAPHO` (its commits 766f0498
  and 1ae6f631), so the transition copy goes: `make stage`, the zip and tar
  in `release.yml` and `Scripts/aurora.bat` ship `SAPHO/` alone. v5.6 keeps
  both folders; every older Aurora pins a tag that still has `HDL/`.

## [v5.6] – 2026-09-28

### Changed
- **README: what SAPHO is, what YANC makes, and a Quick start that runs.**
  The opening says SAPHO is the processor (with the IEEE paper) and YANC the
  compiler suite that generates its Verilog, memory images and testbench, and
  names AURORA as the IDE built on it, without requiring it. The standalone
  Quick start ran into two errors on Windows (`%HDL%\*.v`, which `cmd` does
  not expand, and a testbench looked for in `Simulation\` while asmcomp writes
  it to the temp folder) and opened a `.fst` that is not produced; it is
  rewritten for `cmd` and for `sh`, with `-en` and a table of what lands
  where, and both were run end to end from a `make stage` tree (output 55).
  Stale counts fixed (seven binaries, 84 C++ tests).
- **The release package carries a README and an example.** `make stage` adds
  `README.md` (what each folder is, where the commands are) and `example/`
  (the Quick start program in C++ and in C±) from the new `release/` folder;
  `release.yml` puts both in the zip and the tar. `aurora.bat` does not copy
  them.
- **The CI runs the README's Quick start.** The Linux job builds the release
  tree with `make stage`, extracts the `sh` block after the
  `<!-- quickstart-sh -->` marker and runs it as written; the block checks its
  own output, so the documented commands cannot drift again.
- **The processor's folder is `SAPHO/`, not `HDL/`.** It holds the SAPHO
  processor itself, the one the IEEE paper describes, which asmcomp
  instantiates with the parameters each program needs; yanc is the compiler
  suite around it. Every script, the CI and the docs use the new path. The
  release zip and tar, and `Scripts/aurora.bat`, carry `SAPHO/` and, for now,
  the same files as `HDL/` too, so Aurora keeps working until it reads
  `SAPHO/`; the copy then goes (one line in the Makefile's `stage`, the folder
  lists in `release.yml` and `aurora.bat`).
- **C++ scalars never alive together share one data word** (TODO 13).
  cppcomp runs the same `asm_share` pass cmmcomp got in v5.5 on the `.asm` it
  writes, so `#SHARE` lines now come out of both front ends. Over the 84 C++
  tests, 76 need less data memory: 49 375 -> 47 665 words in total (-1 710;
  `test50` -241, `test48` -222, `test46` -170, `test44` 291 -> 143). No
  instruction changes, and the waveform still shows every variable with its
  own values; a pointer shows a different number only because the arrays it
  points into now sit lower.
- **cppcomp drops the stores of `this` that nothing reads.** A method took
  `this` off the stack into `<fn>_this`, and an expanded accessor stored it
  there too, even when the body used it only while it was still in the
  accumulator. When no instruction reads the word, every SET of it goes (a
  new peephole pass), and the word with it: 384 instructions fewer over the
  C++ tests (26 173 -> 25 789, 37 programs). In cycles it is small (`test46`
  49 678 -> 49 661); `this` never showed in the waveform, so nothing there
  changes.

### Fixed
- **The `.bat` runners simulate with Verilator without running setup first.**
  MSYS2's `verilator_bin.exe` has `/mingw64/share/verilator` built in, a path
  only MSYS2 resolves, so from `cmd` it could not find `verilated_std.sv` and
  stopped. `setup.bat` caches the Windows `VERILATOR_ROOT`; `env.bat` now
  derives it from Verilator's own folder when the cache is absent, as the
  README says the runners work with the tools just on `PATH`. All twelve
  runner cases (`single_proc`, `single_proc_cpp`, `multi_proc`; `.sh` and
  `.bat`; Icarus and Verilator) run to the end and hand GTKWave its `.gtkw`.
- **README: the `gen_gtkw` step works with the Quick start's folders.** It
  read the translate files from a `%TMP_BASE%` the Quick start never set, and
  `gen_gtkw` looks for them in `<base>\<processor>\`; the Quick start now uses
  `tmp\<name>\` (what the runner scripts do), step 6 opens the formatted view,
  and the release's own `bin\gen_gtkw` is used instead of compiling it. The
  `sh` block the CI runs now builds the `.gtkw` too.
- **Accents show right on a Windows console.** The Portuguese messages are
  UTF-8, and a Windows console decodes with its own code page (850 or 1252),
  so "instruções" came out as "instruÃ§Ãµes". Every compiler now switches the
  console to UTF-8 at start and puts the old code page back on exit (the
  setting belongs to the console window, and would otherwise stay on for
  whatever runs next in it): `Compilers/common/console_utf8.c`, called from
  the `main` of cmmcomp, appcomp, asmcomp, cppcomp and cpppp. Output to a
  file or a pipe, as in Aurora and the regress, is byte for byte the same.
  No `<windows.h>`: its macros (`IN`, `OUT`, ...) collide with the compilers'
  names, so the two kernel32 calls are declared by hand.
- **A program that only reads, or only writes, with `x[k)` gets the bit
  reversal.** The FFT index reversal is generated per path, and the two
  parameters were swapped: the read path carried it when the program used the
  bit-reversed STORE (`ISI`) and the write path when it used the bit-reversed
  LOAD (`ILI`). `proc_fft` and `sapho_all` use both, so nothing showed; a
  program with `ILI` alone (or `ISI` alone) got the natural order, silently.
  In since `e5d89a1c` (2025-05-14). New fixtures `cmm_fft_rd` and
  `cmm_fft_wr`, whose goldens (0 4 2 6 1 5 3 7) were written by hand, fail on
  the old `core.v` and pass on the new one. `proc_fft` is the same hardware
  (Quartus: 738 ALUTs before and after).
- **The control lines are 0, not X, from the first cycle under Icarus.**
  v5.5's decode table was an `always @ (*)`, which Icarus runs only when a
  signal it reads changes. When a cocotb testbench drives the processor, the
  opcode is already 0 at t=0 and stays 0 through the reset, so the block never
  ran: `req_in`, `out_en`, `push`, `pop`, `mem_wr`, `ldi`, `sti` and `fft` were
  X for the first two or three cycles after reset, and Aurora's cocotb test
  failed reading `req_in`. The table is now a function driven by a continuous
  assignment, which every simulator evaluates at t=0. It is the same function
  (exhaustive comparison over all 128 opcodes and 260 parameter sets) and the
  same hardware (Quartus, sapho_all: 31 ALUTs for the decoder, as before).

## [v5.5] – 2026-09-25

### Changed
- **The ISA loses `LDA`/`STA` and is renumbered by family.** `LDI`/`STI`
  already read and write `base + acc` / `base + stack top`, so a pointer is
  dereferenced with a raw numeric base: `LDI 0` / `STI 0` do what `LDA`/`STA`
  did, and a constant offset rides in the base (`ADD 3; LDA` -> `LDI 3`).
  appcomp and asmcomp take a number as the operand of `LDI`/`ILI`/`STI`/`ISI`
  (no data word behind it); cppcomp emits it and folds `ADD k` into the base:
  720 fewer instructions over the C++ tests (2.7 %; `test50` -128, `test48`
  -106). The opcodes now run by family -- NOP 0, memory and stack 1-10, I/O
  11-15, flow control 16-19, int and float arithmetic, int and float unary,
  conversions, logic, comparisons, shifts -- 106 of them, 0..105. `core.v`
  names the flow-control opcodes in opcode-wide localparams (the 5-bit
  literals would have silently truncated any opcode above 31). `instr_dec.v`
  is now the decode table itself, one guarded row per opcode, replacing the
  six hand-expanded OR lists (same function: exhaustive comparison over all
  128 opcodes; Quartus, sapho_all: decoder 76 -> 31 ALUTs, no RAM inferred),
  and `check_isa.py` holds its rows to `isa.tsv` (rule 8). The `.asm` of every
  program is unchanged and no simulated output moved; only the encoding
  changed, so an HDL and an asmcomp from different sides of this change do
  not mix.
- **Shorter hand-written templates in cmmcomp, complex math above all.**
  Same values, fewer instructions: 154 fewer over the C± tests (1.5 %;
  `proc_fft` -36, `cmm_csincos` -38, `cmm_ctan` -30). A float or comp literal
  is negated at compile time (`x - (3+4i)` adds `-3-4i` instead of negating
  both parts at run time; never an int literal, which the compiler keeps
  non-negative, and never a zero part, whose sign F_NEG would set); `I2F_M` of
  an int literal below 2^NBMANT becomes a float literal (no I2F block needed
  for it); the constant-index `LOD_V`/`SET_V` path now covers float and comp
  arrays (reading `ca[2]` 4 -> 2 instructions, storing 7 -> 4); complex
  `exp`/`sin`/`cos`/`tan`/`atan` build their result without temporaries
  (`sin(z)` 31 -> 23) and `cos(x)` is `F_SU2 pi/2` (one instruction less).
  Checked by simulating 137 changed templates against the old compiler on
  random inputs (outputs and every user variable's value sequence equal);
  the seven C± sim goldens that grew only gained lines at the end, because
  their `while (1)` loops fit more iterations in the same clock budget.

### Added
- **Scalars that are never alive at the same time share one data word**
  (TODO 13, C± first). cmmcomp runs a whole-program liveness pass on the
  finished `.asm` (`Compilers/common/asm_share.c`: a RET returns to every
  call site, `#ITRAD` is an edge from every instruction, anything touched
  through an address is left alone) and writes `#SHARE <name> <home>` ahead
  of the code; appcomp and asmcomp give `<name>` the address of `<home>`.
  The code keeps every name, so the listing reads as written, and the
  waveform still shows each variable on its own: asmcomp follows a shared
  variable by the SETs that write it (`pc_sim_val`, one past the SET while
  the write registers) instead of by its address. 302 data words fewer over
  39 of the C± tests (`sapho_all` 79 -> 58, `cmm_comp_func` 44 -> 21); no
  simulated output moved, and the user-variable traces of the same `.asm`
  with and without `#SHARE` are identical, change by change, under Icarus
  and Verilator. `check_isa.py` now also holds the pass's instruction table
  to `isa.tsv`.

### Fixed
- **asmcomp's usage report divides by the real totals.** "using N % of the
  Assembly Instruction Set / of the ULA operations" divided by 102 and by 34,
  numbers written by hand long ago, so a program using every ALU block read
  105 %. The totals are now named in `opcodes.c` (103 opcode parameters, 36
  ALU blocks) and `check_isa.py` (rule 9) holds them to the lexer and to
  `opc_add`, so the next opcode or block cannot leave them stale.
- **Float constants far from 1 reach the assembler** (TODO 5, step 3 of 5).
  cppcomp printed float constants with `%.20f` because the asmcomp and
  appcomp lexers rejected an exponent: `1e-25f` became 0, and anything above
  ~1e75 overflowed the buffer. Both lexers now read `[eE][-+]?[0-9]+`, and
  cppcomp prints `%.17g` (the double exactly), which `yanc_num` rounds once.
  `test84` checks 1e-25, 1e30 and small products by robust results.
- **asmcomp encodes float constants exactly** (TODO 5, step 2 of 5). `f2mf`
  now calls `yanc_num` instead of `atof`: one rounding, to nearest, ties to
  even, from the decimal text, where the old path rounded to a 24-bit host
  float and then half-up once more -- one unit high in the last mantissa bit
  for 45 of the 264 constants in the test programs (pi/2, 0.001, 0.2, 1/3,
  the library polynomial coefficients...). A constant that is not a number,
  or too large for the format, is now an error (it used to become 0, or
  garbage bits). Outputs that moved, each checked: `cmm_tan`
  `tan(0.7853982)` 999 -> 1000 (the argument is 3.4e-8 above pi/4, and the
  test's own comment expects ~1000); `test63` 2000 1000 4000 500 1999 ->
  1999 999 4000 499 1999 (each decimal rounded once, straight to the 23-bit
  mantissa, e.g. 1.99999988 is nearer 2 - 2^-22 than 2); `test68` 4000000 ->
  3999999 (`0.001f`'s nearest value is just below 0.001, and `(int)`
  truncates); one value of the DTW project 4993 -> 4994; four library tests
  keep their values and fit a few more turns. Also removes asmcomp's second,
  identical `MSG_ERR_NUGAIN_POW2`, and puts back the `make install` line of
  the Makefile header (and `install` in `.PHONY`), which `c5b09f5` removed
  on the false premise that the target did not exist -- it does.

### Added
- **An exact constant encoder, `Compilers/common/yanc_num.c`** (TODO 5,
  step 1 of 5; not wired into any compiler yet). It reads decimal text (with
  an exponent: `1e-8`, `.5`, `-2.5e-3`) as a ratio of big integers and
  encodes it into the SAPHO word `{s, e, m}` rounded to nearest, ties to
  even, with no host `float`/`double` on the way and no C integer ceiling
  (the word comes out as a bit string); it flags overflow, underflow,
  denormals and the `#FROUND >= 1` flush. `Scripts/check_yanc_num.py` holds
  it to an exact Python model (3 750 cases over 32/23/8, 32/25/6, 16/10/5
  and two narrow formats, including constructed ties and the denormal and
  overflow edges); `regress.sh` runs it. Measured on the constants of the
  test programs: 45 of 264 come out one unit lower in the last mantissa bit
  than today's `f2mf`, which rounds twice (to a host float, then half-up) --
  e.g. pi/2 at 23 bits is 6 588 397.33 * 2^-22, and `f2mf` gives 6 588 398.

### Fixed
- **The regress tells a real failure from a simulation that died**
  (`Scripts/regress.sh`, TODO 15). On a machine short of memory vvp can die
  mid-run with no message, and a different 3-8 heavy tests failed each run.
  A simulation that died -- vvp exiting non-zero, or in the C++ phase an
  empty or truncated output (a strict prefix of the golden) -- is now run
  again, up to twice, and every retried test is listed in the summary; a
  wrong but complete output fails at once. Tested with a fake `VVP` that dies
  once (the test passes and is listed) or always (it fails). Also: the
  summary's `failed:` list printed one name per line (a global `IFS`); both
  lists are one line now. The cause (memory pressure) is not fixed.
- **`aurora.bat` deploys exactly what a release ships** (`Makefile`,
  `release.yml`, `Scripts/aurora.bat`). The release built every binary and
  copied HDL/, Macros/ and Header/ whole; `aurora.bat` copied a fixed list of
  six executables (leaving `gen_gtkw` out, which the Aurora Intelligence
  lists) and the folders without their subfolders. Both now use one recipe,
  `make stage STAGE=<dir>`: every binary the Makefile builds plus the three
  folders with `cp -r`, rebuilt from empty. `aurora.bat` copies that tree
  whole (`xcopy /E`), and only wipes Aurora's folders after the build
  succeeded (a failed build used to leave Aurora with no YANC). The Makefile
  header documents `stage` too. Checked: 27 files, the same set as `yanc-bin-v5.4.zip`.
- **A C++ reference operand gives its referent's value** (`cppcomp`,
  `codegen.c`). The memory-operand shortcuts for a binary op and for
  `++`/`--` took a reference variable's word as the value, but that word
  holds the referent's address: with `int& r = x;` (x = 5), `z + r` gave
  104 for 105, `z * r` 400 for 500, and `++r` stepped the stored address,
  leaving `x` alone and the reference pointing elsewhere. Those paths now
  skip references, as the store path already did. `test79`.
- **A program with 2 or fewer data words compiles** (`appcomp`, `asmcomp`).
  appcomp refused any program whose data memory had 2 words or fewer ("this
  processor is totally useless"), which caught the smallest real program, a
  button-to-LED loop (`main_x` and the constant `1`), on a new student's
  first task. The limit was off by one and in the wrong tool: 2 words work
  in hardware; what breaks is 1 or 0, where the data address,
  `$clog2(MDATAS)` bits, would be 0 bits wide (`[-1:0]`, refused by Icarus).
  asmcomp now pads the data memory to 2 words with zeros the program never
  addresses, so every size compiles, and the check and its message are
  gone. New `cmm_tiny2` (the reported program), `cmm_tiny1` and `cmm_tiny0`
  (no data word at all), checked by value. Found by Sabrina Amaral and
  Pedro Henrique. Also: asmcomp ran the `#NUGAIN` power-of-two check twice.
- **A value-initialized local is zeroed on every call** (`cppcomp`,
  `CPPComp.y` + `codegen.c`, TODO 16). `int a[8] = {};`, `P q = {};`,
  `P p{};`, `int x{};` and `float f{};` as locals emitted nothing: the grammar
  left them to the `.mif`'s zero, which a local, with its fixed storage, only
  has on the first call. The declaration is now marked value-initialized; a
  type that is constructed (a constructor, or a vtable) is zeroed and then
  constructed, so a user default constructor still runs; any other type goes
  through the empty braced list (zeros plus default member initializers).
- **A float zeroed by a brace initializer equals `0.0f`** (`cppcomp`,
  `emit_zero_words`). The zero-fill stored the integer word 0, which is zero
  in arithmetic but not the `0.0` constant (the encoder gives it the most
  negative exponent, and `EQU` compares words): in `float a[6] = {1.0f};`,
  `a[3] == 0.0f` was false. The fill now picks the zero the way the `.mif`
  of a global does (`agg_fill_code`), so a local and a global agree.
- **A class template's constructor runs for a local** (`cppcomp`,
  `resolve_ctor`). Its constructors are clones in `g_inst`, which the lookup
  did not search: `TC<int> t;` and `TA<int> u(5);` ran no constructor at all.
  `test78` covers the three.
- **A mid-run reset now restarts the program in every case** (`HDL/core.v`,
  `prefetch`). Instruction memory reads synchronously, so the word fetched on
  the reset edge is the first one executed after it -- and during `rst` the
  fetch address was the old PC. When that word was a `JMP` / taken `JIZ` /
  `CAL` / `RET`, it ran right after the reset and sent the program back where
  it was (typically into its `while (1)`). The fetch address is now 0 while
  `rst` is high, so every reset behaves like the boot one. Measured before the
  fix: `ResetCheck` failed in 3 of the 5 phases of its spin loop and passed
  only because its single reset happened to land on a good one. Its
  testbench now resets five times, one cycle later each time, and the regress
  requires all six bursts equal. Fmax not re-measured (one extra term on the
  instruction-address mux).
- **A call with no argument no longer overwrites a partial result**
  (`cmmcomp`, `EXPR_FUNC_CALL` in `ast.c`). An argument's load pushes a live
  accumulator (`P_LOD`); with no argument nothing did, so `(x+5) - f()` lost
  `x+5` and popped garbage: -100 instead of -95. A `PSH` now goes before the
  `CAL` when the accumulator is live. Older than the optimisations below.
- **The Sethi-Ullman reorder no longer moves a call across its sibling**
  (`cmmcomp`, `ast.c`, from `75d18d2`). `f(1) + (f(2)+1)*(f(3)+1)` ran the
  calls as f(2), f(3), f(1), so a callee with a side effect gave 303 instead
  of 1613; and moving a call after a heavy subtree ran it with a live
  accumulator (the bug above). Operands are no longer swapped when either
  side has a call, a `++` or an `in()`/`fin()`. A plain variable next to a
  call is still read as the op's memory operand, after the call: `g + f(1)`
  sees f's write to g, as gcc does (C leaves that order unspecified).
  `cmm_callseq` checks both by value.
- **`m[1] = 5` on a 2D array is refused** with a constant index too
  (`ass_array_const`, the store half of the entry below).
- **`cos()` wrote two instructions on one asm line** (`exec_cos` in
  `stdlib.c`: `F_ADD 1.570796327CAL float_sin`, four missing `\n`; the
  assembler's lexer happened to split them, so the result was right). Also a
  stray space after a `\n` in `oper.c`.
- **An array read only through constant indices is no longer reported as
  unused, and a constant index is checked like a variable one** (`cmmcomp`,
  `arr_1d2exp_const` in `array_index.c`, `ass_array_const` in
  `data_assign.c`). The direct-addressing fast path (`LOD_V`/`SET_V`, commit
  `d4d9f06`) copied only the emit of the general path: it never set
  `v_table[].used`, so `out(0, a[0])` warned that `a` was unused, and it
  skipped the checks, so `x[0]` on a scalar and `m[1]` on a 2D array compiled
  silently where `x[k]` and `m[k]` are refused. The assembly of a valid program
  is unchanged. The CMM negative phase of `regress.sh` gains three rejected
  fixtures and a second manifest, `NegTests/nowarn.txt`: valid programs that
  must compile without a given message.

### Added
- **`sapho_all`: one program that instantiates every SAPHO block**
  (`Compilers/CMMComp/Tests/sapho_all/`). At 32/23/8, `#FROUND 2`, it makes
  the processor generate 100 of the 104 opcode blocks (every int and float
  operator in its memory, stack and push+memory forms, the conversions, both
  input reads), the data and instruction stacks, FFT addressing, the
  `#PRACA` interrupt entry (pin tied to 0 in simulation) and the `#TOAQUI`
  pin. Inside a `while (1)` it reads a constant (7) from port 0, folds every
  result into a 32-bit sum and outputs it reduced to 4 bits (XOR of its
  nibbles), for a board with four LEDs: `4` every turn. The expected value
  comes from `model.py`, written from the operator definitions in
  `HDL/ula.v`, not from a run. `Scripts/check_blocks.py` checks the
  generated `.v`: every opcode parameter set except the four with no C±
  form (`SF_SCL`, `XPO_M`, `LDA`, `STA`, listed in `blocks_except.txt`), and
  it also fails if one of those becomes instantiated. `regress.sh` step 4a
  runs it and requires every sim-golden line to equal the model's value.
- **cmmcomp warns when a local array is initialized from a file**
  (`int t[4] "t.txt";` inside a function, `main` included). The file is
  `.mif` content, loaded once, so the array keeps what the function wrote
  into it from one call to the next, like a C `static`. A global array
  gives no warning. `NegTests/nowarn.txt` now also takes `|+<text>`: a
  valid program that must print that text (two fixtures, local and global).

### Changed
- **Integer constant expressions are folded** (`cppcomp`, `cfold`). An int
  expression of literals only -- a `constexpr` like `L >> 1` or `FL - 1`
  arrives as literals -- is computed at compile time in the word's
  arithmetic (32-bit two's complement, wrapping; `/` `%` truncate; signed
  `>>` arithmetic) and becomes one literal, so a compare against it takes
  the memory form too (`k < FL - 1` is `GRE 28`). Left to the ALU: division
  by zero, `INT_MIN / -1`, shifts out of range, unsigned literals. `test46`
  1 667 -> 1 628 instructions. `test83` checks the edges against host gcc.
- **The loop-invariant hoist sees more loops** (`cppcomp`, `lih_*`). A
  variable passed to a function whose parameter is by value can no longer be
  written by it, so it does not block the hoist (only a reference parameter,
  or an unknown callee, does); and a lone invariant variable next to a
  varying part is hoisted too (`h[k + d]` -> `t[k]`). `test46`: 51 540 ->
  49 710 cycles, 3.5 % fewer (the Toeplitz build and the autocorrelation).
  `test80` gains a by-value call in the loop and a lone-variable index.
- **Zeroing a large local brace initializer stores four words a turn**
  (`cppcomp`, `emit_zero_words`). From 16 words up, the `n % 4` lowest words
  are stored singly and the loop covers groups of four top-down, paying its
  control once per four stores: 5 instructions a word where one a turn took 7.
  `test46` (`float scratch[2400] = {0.0f}`): **56 345 -> 51 540 cycles, 8.5 %
  fewer**, for 22 more instructions. `test82` covers the four remainders,
  several start words, int and float, and the words next to the run.
- **A C± `for` with a literal start and bound tests only at the bottom**
  (`cmmcomp`, `for_bottom_test` in `ast.c`). For `for (k = c0; k OP c1; ...)`
  with int literals and `c0 OP c1` true, the entry test is known to pass, so
  the loop drops it and tests right after the step, jumping back while the
  condition holds: `k < 10` is `LES 9; JIZ top`, with the `LOD k` dropped by
  the peephole. Smaller AND faster, and only then: any other loop keeps its
  top test, so no program grows (a rotation of every loop would have cost
  one instruction each). 8 examples shrink, 42 instructions in all
  (`for_loop` 88 -> 78, `cmm_break` 110 -> 100), 2 cycles fewer per turn;
  7 sim goldens grew because more turns fit the cycle budget (each checked
  to start with the whole old output). New `cmm_forbottom`, values by hand.
- **A C++ `for` tests its condition at the bottom** (`cppcomp`, `S_FOR` +
  `gen_jump_true`). The condition is checked once on entry and then right
  after the step, jumping back while it holds: no `JMP` per turn, and with
  no label between the step and the test the peephole drops the reload of
  the stepped variable. The ISA only has `JIZ`, so the bottom test is the
  inverted comparison (`k < 10` tests `k >= 10`, i.e. `LES 9`). An int
  literal operand also takes the memory form now (`k < 24` was
  `P_LOD 24; S_LES`), and `a <= c` / `a >= c` become `a < c+1` / `a > c-1`
  with a literal, one instruction each. `test46`: **60 890 -> 56 415 cycles,
  7.3 % fewer**, and smaller (1 682 -> 1 653 instructions). When the init
  gives the variable a literal that already satisfies a literal bound
  (`for (int k = 0; k < 10; ...)`), the entry test is dropped too, as in
  cmmcomp: test46 1 653 -> 1 635 instructions, 56 345 cycles. `test81` covers
  the loop shapes (every comparison, `continue`, `break`, `&&`/`||`, a call
  in the condition, float, nested, zero trips, a bound at `INT_MAX`),
  against host gcc.
- **A loop-invariant address is computed once, before the `for`** (`cppcomp`,
  `lih_*` in `codegen.c`). In `for (...) s -= a[i*n + k] * a[j*n + k];` the
  part `a + i*n` does not change while `k` runs; it is now hoisted into a
  pointer temporary and the access becomes `t[k]`. Only when provably safe:
  a plain pointer local or parameter, an invariant part of int locals /
  parameters and literals with `+ - *` (and at least one operator), none of
  them written in the loop (assignment, `++`, declared inside, passed to a
  call, address taken) or escaping the function; never in a recursive
  function or one with `goto` / labels / inline asm. And a one-word element
  indexed by a literal or a plain int variable is now `base; ADD idx`
  instead of the push / load / `S_ADD` path. `test46` (blind deconvolution):
  **64 184 -> 60 890 cycles, 5.1 % fewer**; its Cholesky inner loop 7 280
  -> 4 550. `test80` covers the cases that must NOT be hoisted (the variable
  written in the loop, through a pointer, through a reference call, the base
  pointer moved), plus a zero-trip and a nested loop, against host gcc.
- **A 2D array index multiplies by the row size as a constant** (`cmmcomp`,
  `array_index.c`, `data_declar.c`). Each 2D array had a data word
  `<name>_arr_size`, filled at run time where the array was declared
  (`LOD 75; SET dtw_arr_size`), and every index read it (`MLT dtw_arr_size`).
  The row size is a constant of the declaration, so the index now multiplies
  by it directly (`MLT 75`): two instructions and one data word fewer per 2D
  array, no cycle more per access. In `dirac_assign` and `proc_rls` the word
  was filled and never read.
- **cmmcomp emits 209 fewer instructions over 53 examples, about 6.5 % of
  its own output** (`ast.c`, `oper.c`; C±'s point is lean code):
  - `while (1)` / `do ... while (1)` no longer test the constant (2
    instructions, and 2 cycles a turn);
  - an int `switch` dispatches on the differences between its cases with the
    value kept in the accumulator (`ADD d; JIZ body` per case, taken modulo
    2^NUBITS), with no copy in `switch_exp`: `cmm_switch` 88 -> 68;
  - `if (a == b) break;`, `if (a != b) continue;` and the like, when the body
    is only a jump, are one `JIZ` straight to its target (`acc = a ^ b`, or
    `acc = (a == b)`);
  - a comparison with one operand in the accumulator uses the memory form
    (`X op acc`, the relation reversed when the acc holds the left operand):
    `GRE b` for `P_LOD b; S_LES`, and a float against a float in the acc is
    one instruction where it was four;
  - the first parameter is not reloaded at the top of the function body.
  Every simulated output is unchanged; 42 sim goldens grew because the loops
  now fit more turns into the same number of cycles (checked: each new
  output starts with the whole old one). New `cmm_cmpforms` (every operand
  shape of the comparison, <, = and >) and `cmm_ctlforms` (the loops, the
  jump-only ifs, switch cases out of order, a far case value at 32 bits).
- **Zeroing what a local brace initializer leaves out takes 7 instructions a
  word instead of 12** (`cppcomp`, `emit_zero_words` in `codegen.c`). The loop
  kept two counters, an index going up and a count going down; it now keeps
  one index walking down to the first word, entering the loop in the
  accumulator (`SET`, `STI` and `JIZ` leave it alone): 7 instructions a word
  when the run starts at word 0 or 1, 8 otherwise. Found by a cycle profile
  of `test46`, where `float scratch[2400] = {0.0f}` was 38 % of the run:
  **76 261 -> 64 184 cycles, 15.8 % fewer**, same output, 14 instructions
  smaller. `test77` covers the three shapes of the exit test.
- **The inliner also expands a class template's `operator[]`, and the write
  side `a[i] = x`** (`cppcomp`, `codegen.c`). A class template's methods are
  clones kept in `g_inst[]`, not in the unit's function list, so the lookup
  never found them: identical code was expanded for a plain class and called
  for a template, which is the form real C++ uses. The address path
  (`gen_addr`) had its own subscript call site; a reference-returning
  accessor's expanded body yields the element's address, which is the
  lvalue's. On a template benchmark: 78 991 -> 59 791 cycles. On `test46`
  (the blind deconvolution): all five `operator[]` calls are gone for +2
  instructions, but **76 360 -> 76 261 cycles, only 0.13 %** -- that program
  spends its time in float arithmetic, the linear solve and the convolution,
  not in element access. Kept for the consistency; a cycle profile of
  `test46` is the next step (`TODO.md` item 14).
- **A tiny accessor is pasted at the call site instead of called** (`cppcomp`,
  `codegen.c`). A call to a small function costs far more than the work it
  does: `a[i]` through a class `operator[]` was four instructions at the call
  site plus six in the callee. A non-virtual, non-recursive, non-template
  function whose body is exactly one `return <expr>;` -- scalar parameters, no
  call inside -- is now expanded in place, on the method-call path and on the
  overloaded-subscript path. With **copy propagation**: an argument that is
  already a plain scalar variable of exactly the parameter's type is not
  copied, the parameter is bound to that variable's own word (only when the
  body writes nothing). `this` is computed last, so the existing peephole
  drops the body's reload of it. The access is now five instructions where
  the call was ten. Measured on a loop of 3232 accesses, same output:
  **79 003 -> 59 799 cycles, 24.3 % fewer, 1.32x**, closing 59 % of the gap
  to a native array (46 703). The price is size where a call site runs once:
  +19 instructions over eight C++ tests (0.34 %), all in `test21` and
  `test23`; the other six are unchanged. Not yet expanded: `operator[]` of a
  class template, and the write path `a[i] = x`. `TODO.md` item 14.
- **A label rides on the next instruction, and unreachable code is gone**
  (`cppcomp`, `codegen.c`). Two passes at the end of the peephole. A label
  used to be carried by a `NOP` of its own (`@Cnt__ctor NOP`), which cost
  one instruction -- one cycle, the ALU being combinational -- per label; it
  now rides on the instruction that follows (`@Cnt__ctor POP`), which is how
  `cmmcomp` has always written labels and what the assembler expects. And an
  instruction that follows an unconditional `JMP` or a `RET` without carrying
  a label cannot be reached, so it is dropped. Measured over eight C++ tests:
  6307 -> 5577 instructions, **11.6 % fewer**, from 7.2 % (`test70`) to
  13.0 % (`test46`). No output changes -- the same 141 tests pass. The new
  passes run last, because the older ones match on a bare mnemonic that a
  label in front would hide. C± assembly is unaffected: it never had either
  pattern. `TODO.md` item 13 records what is left, which needs a separate
  whole-program tool.
- **`real()` / `imag()` hand back a memory operand** (cmmcomp `stdlib.c`): for
  a `comp` variable or constant, the half is returned as the variable's own
  word (`c` / `c_i`) instead of being loaded into the accumulator, so the
  consumer fuses it (`F2I_M c`, `F_NEG_M c_i`, `F_ADD c_i`, `F_MLT c`, ...).
  `real(c*c)` (comp already in the accumulator) is unchanged. No output value
  changes; a 45-context probe shrinks 350 → 325 instructions, and seven
  fixtures shrink (`cmm_comp_arith` 109 → 103, `cmm_comp_div` 107 → 104,
  `cmm_comp_func` 126 → 117, `cmm_comp_mix` 269 → 245, `cmm_comp_sqrt`
  180 → 175, `cmm_conj` 65 → 60, `func_combos` 68 → 66), so their `golden.asm`
  and `golden_sim` (more iterations in the same clock budget) were re-blessed.
  One shape grows by two: `complex(real(d), expr)` now spills `expr` to
  `aux_var` before loading `real(d)`.
- **Float comparisons without the denormaliser** (`ula_fcmp`): `F_LES` and
  `F_GRE` now compare the raw words lexicographically — the magnitude key is
  the exponent with its sign bit flipped followed by the mantissa, and the
  sign selects or reverses that order — instead of aligning both operands and
  comparing the aligned magnitudes. A zero mantissa is still the value zero
  whatever the exponent carries, so `+0 == -0` as before. A processor that
  only compares floats no longer builds the alignment shifter: 314 → 132 LUT4
  and 20 → 10 LUT4 levels at `#FROUND 0`, 403 → 132 / 18 → 10 at level 2
  (Yosys, no resource sharing, 32/23/8). One that also adds floats pays ~2 %
  more LUT4 at the same depth, because there the comparator used to ride on
  the adder's denormaliser. Step 3 of the ALU restructuring (`TODO.md` item 8).
  The order assumes what every word the machine holds satisfies — a normalised
  mantissa, or the minimum exponent, which is what `ula_norm` produces and what
  the constant encoder clamps denormals to; a raw unnormalised word from an
  input port can be misordered, as it already breaks `F_MLT`/`F_DIV` at
  `#FROUND >= 1`.
- **One shifter for `SHL`/`SHR`/`SRS`, one for `F2I`** (`ula_shift`,
  `ula_f2i`): only one shift executes per cycle, so the three barrel shifters
  are folded into one right shifter — a left shift is a right shift of the
  bit-reversed word (the reversal is wiring), and the arithmetic shift only
  changes the bit that enters from the top. `F2I`'s `<<`/`>>` pair is one
  `>>` the same way. Same results bit for bit, including amounts beyond the
  word width. A processor that uses the three shifts: 504 → 363 LUT4 at the
  same depth; `F2I` 387 → 350; the whole division-free ALU −3.5 % (level 0) /
  −5.6 % (level 2) LUT4 (Yosys, no resource sharing, 32/23/8). A processor
  with a single shift opcode builds exactly what it built before. Step 5 of
  the ALU restructuring.

- **One default parameter set, everywhere** (audit 1.7). The defaults in
  `processor.v`, `core.v`, `ula.v`, `asmcomp` and `cmmcomp` had drifted apart
  — `processor.v` said `NUBITS 16` next to `NBMANT 23` + `NBEXPO 8`, a format
  that does not add up, and `asmcomp`/`cmmcomp` carried a second float format
  (23/16/6) that nothing reached. They now all carry `cppcomp`'s set, which is
  the one actually exercised (every C++ test omits the `#pragma` lines and
  runs on it): `NUBITS 32 = NBMANT 23 + NBEXPO 8 + 1`, `NUGAIN 128`,
  `SDEPTH`/`DDEPTH` 128, `FFTSIZ 3`, `FROUND 0`, named in one comment block at
  the top of `processor.v`. No generated processor changes: the `<proc>.v` the
  assembler writes passes every parameter explicitly. What changes is a hand
  instantiation, and a directive a program forgot to write. The unused
  `NBOPCO` parameter of `ula` (and the connection feeding it) is gone.

- **`#NUGAIN` must be a power of two.** `norm(x)` is `x / NUGAIN` in hardware;
  a power of two is a shift, anything else infers a constant divider that
  becomes the ALU's critical path (measured at 32 bits: 100 → 70 LUT4 levels,
  3 → 38, against 12 for 64 — the clock halved). `asmcomp` now refuses any
  other value, so every front end is covered, and `cmmcomp` refuses it with
  the source line. Every shipped example uses 128. `NUGAIN` is typed
  `signed [NUBITS-1:0]` in `processor.v`, `core.v` and `ula_nrm` as it already
  was at the ALU top. Step 6, the last of the ALU restructuring (`TODO.md`
  item 8).

### Added
- **The instruction set in one file** (`Compilers/common/isa.tsv`,
  `Scripts/check_isa.py`, a regress phase). The ISA was written out in four
  places that nothing kept in step -- `ASMComp.l`, `instr_dec.v`, `ula.v` and
  `core.v` -- where a disagreement is silent: a program assembles and then
  runs as a different program. The table lists all 116 mnemonics with their
  opcode, operand class, and what each does to the accumulator, the stack,
  the data word its operand names, the control flow and the ports. The
  regress now holds `ASMComp.l` and `core.v` to it, and re-derives the effect
  columns from the naming convention so a typo cannot survive. It
  deliberately does not parse `instr_dec.v` or `ula.v` line by line: a regex
  over Verilog breaks on innocuous edits, and generating all four copies from
  the table is the real answer (the rest of `TODO.md` item 10.2). The effect
  columns are a careful reading of the naming convention and of `ASMComp.l`'s
  own comments, not a measurement -- the simulator of item 10.1 is what will
  validate them. They are what a whole-program optimiser reads to know
  whether an instruction can be removed.
- **`cppcomp` warns when a variable asks for more than a word.** YANC stays at
  32 bits, so `long long`, `unsigned long long`, `int64_t`, `uint64_t`,
  `double` and `long double` are one 32-bit word, as they always were — but
  now each variable declared with one (global, local, loop variable,
  parameter, field, array, static member, or through a `typedef`) gets
  `warning: 'x' asks for 64 bits, but a YANC word has 32: the requested size
  is ignored and 'x' is a 32-bit integer` (or `float`). Pointers, typedefs,
  casts and `sizeof` do not warn, nor does `long`, whose 32 bits are what C++
  requires. `<cstdint>` defines `int64_t`/`uint64_t` through `long long` so
  they warn too. New fixture `test67`, and `regress.sh` now checks compiler
  warnings: a C++ test with a `warnings.txt` must produce exactly the warnings
  listed there.
- **`Scripts/hw/width_sweep.sh`** — checks whether Icarus and Verilator
  compute every integer operator right at a given word width, in continuous
  assigns and in procedural blocks, against a Python-bigint oracle. Its first
  run (Icarus 13.0, Verilator 5.048) decided that YANC **stays at 32 bits**:
  Icarus miscomputes unsigned `/` from 36 bits up and procedural signed `/`
  above 64, so work beyond 32 bits is parked until a simulator upgrade passes
  the sweep (`TODO.md` item 6(b)). At 32 bits it found one real inconsistency:
  `DIV` of `INT_MIN` by `-1` is `INT_MIN` under Icarus and `0` under Verilator
  (`TODO.md` item 11).
- **`Scripts/hw/tb_alu.sh`** — a self-checking unit testbench for the shared
  shifter, `F2I` and the float comparison, in four formats (8/4/3 to 64/52/11)
  and at every `#FROUND` level, with the expected values derived in the
  testbench (`<<`/`>>`/`>>>`, a native two-direction shift model, real-valued
  arithmetic) rather than blessed. Five injected bugs are each caught. It is
  the seed of the ALU testbench `TODO.md` item 6 asks for. `elab.sh` now also
  elaborates the shifts and both dividers, which its opcode list had never
  covered. It also covers the integer `DIV`/`MOD` at the signed edges
  (`INT_MIN`, `INT_MIN / -1`, division by one), where it caught a Verilog trap
  worth knowing: a ternary with an unsigned operand turns a signed division
  unsigned. `area.sh` gains `div` and `mod` configurations.

### Fixed
- **A `static` local is built the first time control reaches it**
  (`cppcomp`, `codegen.c`). Every static local used to be initialised at
  program start together with the globals, so a function that was never
  called still ran its static's constructor, an initialiser that reads a
  global saw the value it had before `main` did anything, and the
  construction order did not match C++. Each static now carries a `__once`
  word, zeroed at `main` entry (so a reset starts over) and set after the
  initialiser, which is emitted at the declaration instead. A static with
  nothing to run keeps costing nothing. `test76` runs the timing cases —
  never-called, first call, second call, a static inside a branch, an
  initialiser reading a global, a brace-initialised array — against a `g++`
  run of the same program. `test70` is unchanged: it compares how many
  objects were built, which this timing does not alter. `TODO.md` item
  11(d), the last one, so item 11 is closed.
- **An input word at or above 2^31 keeps its bits under Verilator**
  (`Compilers/CPPComp/Tests/Verilator/sim_main.cpp`). The harness read the
  input file with `fscanf("%d")` into an `int`, which saturates at
  `INT_MAX` on overflow: `3000000000`, `2^31` and `4294967295` all reached
  the processor as `0x7fffffff`, three different words collapsed into one.
  Icarus's `$fscanf` takes the low 32 bits instead, so the same input file
  drove the two simulators differently. The harness now reads wide and
  truncates to the word, matching Icarus. `cmm_bigin` (Icarus) and `test75`
  (Verilator) feed the same six words and expect the same six results.
  `TODO.md` item 11(b).
- **The signed rendering of an output word is now written down** (not a
  behaviour change): a port carries `NUBITS` raw bits and has no type, so
  both testbenches print it as signed decimal and `out(0, 3000000000u)`
  reads back as `-1294967296` — the same bits, the other rendering. The two
  simulators always agreed here; what bites is comparing against a host run
  printed with `%u`. The note sits where the value is written, in
  `ASMComp/hdl.c` and in the Verilator harness. Giving the port a signedness
  was considered and rejected: the same port can carry both kinds in one
  program, so the information does not belong to it.
- **`T x(N::v);` declares an object instead of failing to parse**
  (`cppcomp`, `CPPComp.l`/`CPPComp.y`). With a namespace-qualified first
  argument the declaration was a syntax error: after `T x(` the parser has
  one token of lookahead, and a qualified name could still begin a parameter
  *type* (`Filter f(std::uint8_t v)` is a prototype), so it took the
  prototype path. The lexer now classifies the **last** component of a
  qualified chain and hands the first name a token that already says which
  it is — a chain ending in a type keeps `NS_IDENT`, one ending in a value
  gets the new `NS_VIDENT` — so `Filter f(geo::scale)` and
  `Filter f(outer::inner::k)` declare objects. A chain whose first name is
  itself a type (`Color::Red`, `Filter::apply`) is untouched, and the
  grammar keeps its 16 shift/reduce conflicts. `test74` covers the cases
  against a `g++` run of the same program. `TODO.md` item 11(e); the plain
  `T x(v);` form landed earlier as `test71`.
- **`INT_MIN / -1` now gives the same answer under both simulators**
  (`HDL/ula.v`, `ula_div`). It is the one signed quotient that does not fit
  in a word: Verilog defines it as the wrapped result (`INT_MIN`), which is
  what Icarus computed and what every other YANC integer operator does on
  overflow, while Verilator's runtime guards the host divide trap and
  returned `0`. The same program therefore printed different numbers
  depending on which simulator ran it. `ula_div` now names the case and
  returns the wrapped quotient, so both simulators — and synthesis — agree.
  Costs 8 LUT4 on a `DIV`-only processor (1796 → 1804) with the critical
  path unchanged at depth 373 (Yosys, no resource sharing, 32/23/8); a
  processor without `DIV` is untouched. `test72` (Icarus) and `test73`
  (Verilator) run the same nine divisions and share a golden. `TODO.md`
  item 11(a). Division **by zero** is still undefined and still differs
  (`x` under Icarus, `0` under Verilator) — that is item 10.5.
- **C± `++` on floats, on array elements, and inside expressions**
  (`cmmcomp`, `data_use.c`). Three faults in one operator, found by a probe
  of every conversion, arithmetic and I/O form against the same program
  compiled by gcc (everything else matched):
  - `x++` on a float added the *int* literal `1` (`F_ADD 1`): the assembler
    encodes it as an integer, whose bits the float adder reads as an
    unnormalised number, so `1.5` became `2.0`. The literal is now `1.0`.
  - `a[i]++` and `m[i][j]++` reloaded the index into the accumulator *after*
    the sum, but `STI` takes the index from the stack: the incremented value
    was thrown away and a stray word was stored at whatever the stack held
    (an `x` in simulation). A `hist[k]++` histogram stayed all zeros. The
    index now goes to the acc and onto the stack (`PSH` keeps the acc) before
    `LDI`, and `STI` finds it there — same length in 1-D, two instructions
    shorter in 2-D, since the index is no longer computed twice. The
    `pplus_arr` fixture had this frozen in its goldens (`0 0 0 …` where
    `1 2 3 …` was due); they are re-blessed.
  - `x++` inside an expression yielded the *new* value: `buf[n++] = v` wrote
    one slot too far and `while (k++ < 3)` ran twice. It is now C's old
    value, only in expression form: a scalar keeps a copy on the stack and
    `SET_P` (SET + POP) brings it back (+1 instruction, int or float), an
    int element re-subtracts (`ADD -1`, exact modulo 2^NUBITS, +1), a float
    element keeps a copy in `aux_var` (+2). The statement form `x++;` — every
    `++` the examples use — generates exactly what it did: the other 53 C±
    goldens are byte-identical. New fixture `cmm_pplus`, expected values
    from gcc.
- **C++ exact-width 8- and 16-bit integers wrap like on a PC** (`cppcomp`).
  `int8_t`, `uint8_t`, `int16_t` and `uint16_t` were plain 32-bit words, so
  `uint8_t b = 255; b++;` gave 256 and a `uint8_t` checksum never wrapped.
  They are now types of their own (`<cstdint>` spells them with the builtin
  `__yanc_int8` ... `__yanc_uint16`): a value stored in one — assignment,
  initializer, argument, return, cast, `++`/`--`, `+=` — wraps to its width
  (`AND 255`; a signed one is also sign-extended), a literal is wrapped at
  compile time, and a value that already fits (from a narrower type) costs
  nothing. In arithmetic they are ints, as C++ promotes them, so
  `uint8_t x = 5; x > -1` is true, as on the host. `char` and `short` stay one
  32-bit word, which C++ allows (a `CHAR_BIT == 32` target, like several
  DSPs). Also fixed: `++`/`--` on a bitfield stepped the whole word that holds
  it, carrying into the neighbouring fields (`x.b++` on a field above bit 0
  changed `x.a`); it now steps the field. `test66` grows to 93 lines, against
  host g++.
- **`T x(v);` parses when the first argument starts with a variable**
  (`cppcomp`): `Filter f(k);`, `Filter f(k + 1);` and `Filter g_f(g);` were
  syntax errors, while a literal argument worked. After `T x(` an identifier
  could still have begun a namespace-qualified parameter type
  (`std::uint8_t`), so the parser took the function-prototype path. The
  lexer now returns a name followed by `::` as a token of its own
  (`NS_IDENT`), so a plain identifier there starts the arguments; qualified
  names, chains like `blind::dsp::f` included, parse as before. A type name
  as the first argument still reads as a prototype, as in C++; a
  namespace-qualified variable there (`T x(N::v);`) does too, which C++
  would not (`TODO.md` 11(e)). New fixture `test71`.
- **Every C++ object is constructed** (`cppcomp`). A constructor ran only for
  a plain local object and `new T`; a global object (`Filter g_f;`,
  `G g2(9);`), a static local, an array element, `new T[n]` and a member
  object all stayed zero — including a global polymorphic object, whose vptr
  was never set. And a class without a constructor got no implicit one, so
  its default member initializers (`struct Cfg { int gain = 5; };`) were
  never applied. Now the implicit default constructor is synthesized when it
  has something to run; every constructor first builds its base (unless its
  member-init list does) and its member objects — one the member-init list
  names with the list's arguments (`: inner(5)` lowered to `inner = 5`,
  which copied the object at address 5); arrays and `new T[n]`
  construct each element in a loop; globals are constructed at program
  start, after every global value, in declaration order; static locals there
  too. A braced initializer gives what it leaves out its default member
  initializer or zero — also on a second call: a local keeps fixed storage,
  so `float buf[8] = {0};` used to zero only `buf[0]` from the second call
  on. New fixture `test70`, against host g++, counts constructions so a
  missing or doubled one shows.
- **A C++ `struct` is a class** (`cppcomp`): a tagged `struct` accepted
  nothing but fields, so a method, a constructor, a base class or an access
  label in it was a syntax error, and a `struct` template was never
  instantiated. It now takes the same body as a `class` (C++ tells the two
  apart only by the default access, which is not enforced); a struct defined
  inside a class restores the enclosing class when it closes. Anonymous and
  C-style structs are unchanged. New fixture `test69`, against host g++.
- **C++ bitfields laid out and masked at the 32-bit word** (`cppcomp`). Without
  `#pragma yanc nubits`, struct layout packed bitfields into 16-bit words
  while everything else ran at 32: four 8-bit fields took two words, so a
  `union` of them with an `unsigned` read `513` where the host reads
  `67305985`. Layout now falls back to the target width, like the rest of the
  compiler. And a field as wide as the word (`unsigned w : 32`) always read
  and stored 0: its mask was `(1L << 32) - 1`, undefined with Windows' 32-bit
  `long`, which came out as 0; masks are now computed in 64 bits. Programs
  whose bitfields fit in 16 bits get the same code as before. New fixture
  `test65`, against host g++ values (the old compiler got 8 of its 11 lines
  wrong).
- **Signed C++ bitfields keep their sign** (`cppcomp`): a read shifted and
  masked the field but never sign-extended it, so `int s : 4` holding `-1`
  read `15` and `-8` read `8`, and the error carried into arithmetic. A read
  of a signed field narrower than the word now ends with `(v ^ s) - s`, `s`
  the field's sign bit (two instructions, only on such fields). New fixture
  `test66`, the first test dedicated to signed/unsigned on the signed-only
  ALU: besides the bitfields it pins the compensations cppcomp already made
  for `unsigned` and had no test for (bit-31-flipped comparisons, the
  software divider behind `/` and `%`, `SHR` vs `SRS`, C's int/unsigned
  mixing). Expected values from host g++; the old compiler gets 10 of its 34
  lines wrong. What still differs from the host is listed in `TODO.md`
  item 11.
- **C++ values are converted to the type they are stored in** (`cppcomp`).
  Every destination — assignment, initializer, argument, `return`, cast,
  aggregate slot, bitfield — now converts to its own type, where before only
  int/float was converted and only at some of them:
  - **arguments were never converted**: a float passed to an `int` parameter
    arrived as its raw bits (`plus1(2.9f)` gave 1977404622, not 3); an int
    passed to a `float` one only worked for small positive values, which
    happen to read the same in the YANC float format;
  - **`unsigned` ↔ `float`** went through the signed `I2F`/`F2I`, so
    `float f = 3000000000u` gave `-1294967296.0` and `unsigned u = 4e9f`
    saturated to `2147483647`. Two helpers, emitted only when used, fix it:
    `u2f` halves a word with bit 31 set (keeping its low bit as a sticky bit,
    so the rounding stays exact) and doubles the result; `f2u` takes 2^31 off
    a value at or above it and puts bit 31 back;
  - **`bool`** held whatever was stored in it (`bool b = 5` held 5,
    `bool b = 0.25f` held 0); a conversion to `bool` is now `!= 0` — two
    instructions for an integer, a mantissa test for a float — and none when
    the value is already 0 or 1 (a comparison, `&&`, `!`, a literal);
  - integer literals with a `u` suffix, or too big for `int`, are `unsigned`,
    as in C++ (they were `int`, so `float f = 4294967295u` gave `-1.0`).

  The runtime helpers (`udivmod`, the heap, `u2f`, `f2u`) are now emitted
  after the template instances: an unsigned division used only inside a
  template left `CAL udivmod` without its helper, and the program printed
  nothing. `test66` grows to 62 lines (the old compiler gets 31 wrong); new
  `test68` covers the helpers used only in templates.
- **Comparison of a very small value against a much larger one** at `#FROUND`
  0 and 1: the alignment shifted the smaller operand out of existence, so
  anything more than `#NBMANT` binary orders below the other operand compared
  **equal** to it — most visibly `x < 0.0` was false for `|x| < 2^-NBMANT`.
  The lexicographic compare orders them. Level 2 was already correct (the
  sticky bit kept the shifted-out operand visible).

## [v5.4] – 2026-09-15

The floating-point datapath of the ALU, reworked. A new `#FROUND` directive
picks how precise the float operators are (0 = the v5.3 datapath, bit for
bit; 1 = no bit lost, saturation, canonical zero; 2 = round to nearest even),
and `cppcomp` always asks for level 2, so every C++ processor now rounds
correctly. Along the way the adder, the comparators, the divider and the
normaliser were restructured — same results, fewer LUTs, higher Fmax (a
division-free float processor goes 45 → 51 MHz on a Cyclone V; one that
divides, 8 → 14 MHz) — two old bugs in the constant encoder were fixed, and
every float block is now gated by the opcodes the program uses.

### Changed
- **Float adder restructured** (`ula_denorm`, `ula_fadd`): the operands are
  ordered by exponent with both differences computed in parallel (no negation
  in series), only the smaller mantissa goes through a barrel shifter (one
  shifter instead of two), and the addition is done in sign-magnitude form —
  equal signs add the magnitudes, different signs subtract both ways in
  parallel and keep the non-negative one — instead of converting both operands
  to two's complement, adding, and converting back. Same results bit for bit
  at every `#FROUND` level (all goldens unchanged). `F_LES`/`F_GRE` now share
  one comparison unit (`ula_fcmp`) working on the aligned sign-magnitude
  operands instead of a subtraction each. Yosys LUT4 (32/23/8): `F_ADD`
  684 → 628 (level 0), 907 → 812 (level 2); `F_LES`+`F_GRE` 439 → 314;
  depth `F_ADD` 37 → 35 levels at 32 bits, 64 → 52 at 64/52/11. Quartus
  (Cyclone V C6): a division-free float processor (`cmm_cexp`) goes from
  45.1 to 51.0 MHz (+13 %) with 3 % fewer ALMs; processors that use
  `F_DIV` stay at ~8 MHz, where the combinational divider sets the clock.
- **Shorter rounding path at `#FROUND 1/2`** (`norm_mux`, `ula_norm`,
  `ula_denorm`): `F_MLT` and `F_DIV`, which their operators already align to
  the top bit, bypass the leading-zero count and enter the rounding/range
  stage directly; the exponent and the overflow/underflow checks are
  evaluated for both outcomes of the rounding carry in parallel with the
  increment (carry-select); the level-2 sticky bit of the denormaliser comes
  from a thermometer mask instead of a second barrel shifter. Level 0 is
  untouched (Quartus produces the identical netlist). At levels 1/2 the results
  are the same bit for bit for normalised operands, which is everything the
  ALU produces there; denormal constants no longer exist at those levels (see
  the encoder entry below). Quartus (Cyclone V C6), `cmm_cexp` built at level 2:
  35.0 → 40.3 MHz (+15 %), 903 → 916 ALMs. The level-2 Fmax cost on a
  division-free processor drops from −31 % to −21 % of level 0 (51.0 MHz).
- **`F_DIV` is an explicit restoring divider array** instead of the `/`
  operator. With a normalised divisor the quotient has only `NBMANT+1(+G)`
  bits, so the array keeps that many rows (23 / 24 / 26 at levels 0 / 1 / 2)
  where `/` built one per dividend bit (45 / 46 / 49). Same quotient bit for
  bit at levels 0 and 1 (20 000 random operands checked against `/`, at
  32/23/8 and 16/10/5). At level 2 the array exposes the remainder, so the
  sticky bit is exact (`remainder != 0`) and every division is correctly
  rounded — the approximate third quotient bit is gone (goldens of level-2
  divisions may move by 1 ULP, toward the exact value). Division by zero:
  levels ≥ 1 saturate to ±max (the ALU's ±∞); level 0 gives a defined
  all-ones quotient where `/` gave `x`. Quartus (Cyclone V C6), a processor
  that divides (`cmm_fround0`): **8.1 → 14.3 MHz (+77 %)**, 1743 → 1323 ALMs
  (−24 %). Yosys (32/23/8, no sharing): `F_DIV` 2678 / 511 → 1825 / 339 LUT4 /
  levels at level 0, 2243 / 396 → 1983 / 384 at level 2.
- **The normaliser only builds the paths some opcode needs.** The
  leading-zero counter exists only if `F_ADD`/`F_SU*`/`I2F`/`F_ROT` (or, at
  level 0, `F_MLT`/`F_DIV`) is instantiated, and the direct path only if
  `F_MLT`/`F_DIV` at level ≥ 1 is. Before, an `F_MLT`-only processor at level
  2 carried an unused counter the synthesiser did not prune: 1827 → 1658 LUT4,
  50 → 38 levels (Yosys). Every float block of the ALU is now behind a
  `generate` keyed on the opcodes of the program, as the integer ones always
  were.

### Fixed
- **Constants below the smallest normal float were mis-encoded by the
  assembler** (`asmcomp` `f2mf`, and the `cmmcomp` copy used for its
  diagnostics). At 23-bit mantissas the denormal shift was skipped, so a
  constant between 2.9e-39 and 1.2e-32 kept its full mantissa at the clamped
  exponent (`1e-33` was encoded as `1.6e-32`, `1e-34` as `1.28e-32`); at any
  width a constant far below the range needed a shift of 32+ bits, undefined in
  C (`1e-32` at 16/10/5 came out as `7.6e-5` instead of 0). Normal constants
  are encoded exactly as before.

### Changed
- **At `#FROUND >= 1` constants below the smallest normal float are encoded as
  zero** (flush-to-zero, the constant counterpart of the ALU flushing any
  result that small at those levels), and `cmmcomp` warns when a nonzero
  literal is flushed. The bound depends on the format: 2^(NBMANT-1) ·
  2^(-2^(NBEXPO-1)), i.e. 1.2e-32 at 32/23/8 but **0.0078 at 16/10/5** —
  where `0.001` becomes 0; use `#FROUND 0` or a wider `#NBEXPO` there.
  `appcomp` now records `#FROUND` in `app_log.txt` so `asmcomp` knows the
  level before it encodes the first constant.

### Added
- **`#FROUND` directive — float rounding level (0/1/2) of the ALU**, a
  `FROUND` parameter of `processor.v`/`core.v`/`ula.v`. Level `0` (default)
  is the legacy datapath, bit-identical to previous releases. Level `1`
  keeps the mantissa bit that `F_ADD`/`F_MLT`/`F_DIV` used to drop before
  normalization (so `(1+2^-22) - 1` is no longer 0 and `x * 1.0 == x`),
  saturates the exponent on overflow instead of wrapping, flushes to zero
  on underflow, and keeps zero canonical (`-0.0 == 0.0`). Level `2` adds
  round to nearest, ties to even, with guard/round/sticky bits carried from
  the denormalizer and the operators to a single rounding stage after the
  normalizer. Each level only adds logic to the float operators the program
  instantiates (Yosys LUT4, 32/23/8, int + float without `F_DIV`: level 1
  ≈ +1.5 %, level 2 ≈ +5 %). `cmmcomp`, `appcomp` and `asmcomp` accept
  `#FROUND` (0..2, validated); **`cppcomp` always emits `#FROUND 2`**, so
  the C++ goldens moved to the rounded datapath. Fixtures
  `cmm_fround0/1/2` run one program at each level (lost bit, tie cases,
  1000-step accumulation drift, overflow/underflow/negative zero, int/float
  conversions out of range).
- **`I2F` converts the whole word and `F2I` saturates at `#FROUND >= 1`.**
  `I2F` (also behind `fin()`/`F_INN`) used to take only the low `NBMANT`
  bits of the `int`, so `5000000` became `-3388608.0` and `2^24` became
  `0.0`; it now pre-aligns the full magnitude (a leading-zero count on the
  `NBEXPO+1` bits above the mantissa) and lets `ula_norm` truncate (level 1)
  or round (level 2) it. `F2I` returns `INT_MAX`/`INT_MIN` instead of
  wrapping for |x| >= 2^(NUBITS-1). Level 0 keeps both legacy behaviours.
- `docs/design/precision-and-width-review.md` — review of the float datapath and of
  every 32-bit assumption in the toolchain: what limits precision today (a
  mantissa bit lost before normalisation, truncation, exponent wrap, the
  host-`float` constant encoder) and what is needed to run any
  `NBMANT`/`NBEXPO`. `TODO.md` is now the short list that points into it.

### Removed
- `docs/aurora-verilator-migration.md` — the v4.3 migration guide for Aurora.
  Aurora adopted both changes (`+define+YANC_TRACE`, no `$finish` strip) and
  the `go_proc_vl.bat`/`go_proj_vl.bat` scripts it referenced were folded into
  `Scripts/single_proc.bat --sim verilator`. Still in git history.

## [v5.3] – 2026-07-24

### Changed
- **Synchronous global reset across the whole HDL library** — FPGA-recommended
  reset style: the async resets (`pc`, stack pointers, `racc`) became
  synchronous, and every state register that had no reset at all is now linked
  to the global `rst` — `ula_in1_ctrl` (`popr`/`stkr`), `ula_in2_ctrl`
  (`req_inr`/`ior`), `io_ctrl` (`en_out`/`addr_out`, killing any spurious boot
  `out_en` pulse) and `instr_dec`'s `ula_op` (its `rst` port was unused).
  `myFIFO`'s delayed write strobe `wr` now clears on `sclr`. Deliberately left
  without reset: memory arrays and their read-data registers (a reset there
  blocks block-RAM inference) and the sim-only stack stats (`fl_full`/`fl_max`).
  Testbenches already hold `rst` across a clock edge, so nothing changes on the
  simulation side — all sim goldens are bit-identical.

### Added
- **C++ object-model features (`cppcomp`)** — out-of-class destructor
  definition (`Class::~Class() { body }`), destructors running on early
  `return`/`break`/`continue` (RAII), static data member access through an
  instance or pointer (`obj.s`, `p->s`), array-of-function-pointers as a
  struct field, zero-fill aggregate `= {}` default member initializers,
  using-declaration (`using N::name;`), and lambda IIFE as a global
  initializer (`[](){...}()`). Realistic fixtures test58–test61 (CRC-16/CCITT
  telemetry link, debounced-input function-local statics, POD struct by-value
  semantics, lambda-IIFE global init).
- **Directed reset regression pass (`ResetCheck`)** — a fixture that emits a
  deterministic output burst, parks in `while(1)`, gets a single-cycle `rst`
  pulse mid-run from a dedicated testbench, and must repeat the burst
  bit-identically (data memory is NOT reset, so the program re-assigns
  everything it outputs). `regress.sh` grew pass 3b with a golden-independent
  anchor: the first half of `output_reset.txt` must equal the second half, so
  a blind `--update` cannot bless a broken reset.

### Fixed
- **`cur_base` clobbered by array-dimension size expressions (`cppcomp`)** —
  a `base_type` reduction inside an array-size expression retyped the
  declarator being built (the v5.2 `cur_base` bug class, now closed:
  `array_suffix` saves/restores `cur_base`; locked by test64).
- **`std::array<float>` zero-fill used int-0 bits (`cppcomp`)** — aggregate
  zero-fill of a float array now emits float `0.0` in the YANC format instead
  of an all-zeros integer word.
- **`f2mf` rounding carry at power-of-two boundaries (`asmcomp`)** — the
  float-to-mini-float conversion renormalizes the mantissa when the rounding
  carry crosses a power of two, instead of shipping a doubled mantissa.
- **`config.h` defaulted to a non-YANC target (`cppcomp`)** — the bundled
  header now defaults to the fixed 32-bit/IEEE-sizes/4K YANC target.
- **UTF-8 comment dashes mangled by an ASCII rewrite (`cppcomp`)** — restored
  after the lambda-IIFE commit accidentally transcoded them.

## [v5.2] – 2026-06-08

### Added
- **C++ simulation/GTKWave pipeline parity (`cppcomp`)** — a cppcomp-generated
  design now tracks its variables and source lines in the waveform exactly like a
  C±-generated one. cppcomp emits the two GTKWave-support files cmmcomp always
  produced: `pc_<proc>_mem.txt` (one 20-bit two's-complement source line per
  instruction, written in lockstep with the instruction count; program scaffolding
  tagged −1/−3) and `trad_cmm.txt` (the numbered preprocessed source those line
  numbers index into). `cmm_log.txt` is now restricted to genuine scalar statics —
  `int → 1`, `float → 2`, and anything else (pointer/struct/…) is no longer
  published, so asmcomp never builds a wrong integer mirror at a fixed address; a
  function parameter is logged under its asm label so overloaded-function params
  still reconstruct to the `<func>_<var>` operand asmcomp matches. All of this is
  simulation-only (behind `` `ifdef YANC_SIM_VIS `` in the generated core), so it
  costs nothing in synthesis.
- **`single_proc_cpp.bat`** — end-to-end C++ runner mirroring `single_proc.bat`
  (cpppp → cppcomp → appcomp → asmcomp → iverilog/verilator → GTKWave), with
  `--sim iverilog|verilator` and `--no-view`, plus a minimal `proc_cpp` demo.
- **`out()` warns on a float value (`cppcomp`)** — the hardware OUT port is an
  integer word; `out(port, x)` with a float `x` ships its raw bit pattern (a
  wrong number). cppcomp now emits a compile *warning* pointing at the cast
  (`out(port, (int)x)`) but still compiles and does **not** convert — the
  convention every existing test already follows is the explicit cast. (C±
  warns and truncates via `F2I` and offers `fout`; cppcomp warns without
  converting.)

### Changed
- **Runner scripts moved under `Scripts/`** — the single/multi-proc runners
  (`single_proc.bat`/`.sh`, `multi_proc.bat`/`.sh`, `single_proc_cpp.bat`) now
  live in `Scripts/` next to `env`/`setup` instead of the repo root, and a new
  `Scripts/single_proc_cpp.sh` gives the C++ pipeline a Linux runner to match the
  `.bat`. Aurora's deploy step (`Scripts/aurora.bat`) was trimmed to copy only the
  binaries Aurora actually consumes (no `gen_gtkw`); the release archives are
  unchanged.

### Fixed
- **Runner scripts trusted phantom tool paths (`Scripts/env.bat`)** — an
  IDE/launcher (the VS Code integrated terminal under Aurora) can pre-set
  `IVERILOG`/`VVP`/`GTKWAVE`/`MINGW_BIN` to bundled tools that are not actually
  installed. env.bat only filled a tool *if not defined*, so it trusted those
  non-existent paths and never reached its PATH fallback — every runner died at
  `iverilog` with *"The system cannot find the path specified"* and never built the
  `.vvp`. env.bat now drops any inherited tool path that does not exist (so the
  PATH lookup finds the real MSYS2 tool while a present nipscernlab GTKWave is
  kept), and derives `MINGW_BIN` from a resolved tool when setup's cache is absent.
- **`--version` printed `5.0`** — `yanc_version.h` was left at `5.0` after the v5.1
  release; bumped to match the tag and CHANGELOG.
- **Dead / double-evaluated left operand on `-` `/` `%` `<<` `>>` (`cppcomp`)** —
  the memory-operand fast path evaluated the left operand and only then found
  these non-commutative ops aren't handled there, falling through to the stack
  path which re-evaluated it: a dead `LOD` for a plain variable, and a genuine
  double-evaluation for a side-effecting left operand (`f() - b` called `f()`
  twice). Now gated on the operator, so the left operand is emitted exactly once.
- **Constant-index array access uses the `_V` (base+offset) opcodes (`cppcomp`)** —
  `arr[k]` with a compile-time integer `k` now bakes the offset into the
  instruction instead of computing the index and going through the indirect
  `STI` / `LDI` path: a store `SET_V arr k` (4 → 2 instructions), a load
  `LOD_V arr k` (2 → 1), and when `arr[k]` is the right operand of `+`/`*` the
  fused `ADD_V` / `MLT_V` (and float `F_ADD_V` / `F_MLT_V`) collapses load+op too
  (`g[0] + g[1]` → `LOD_V g 0; ADD_V g 1`, 6 → 2). Non-constant indices keep the
  indirect path. Same opcodes cmmcomp's constant-index path emits. Regress: 51/51 cpp.
- **Unary ops / int↔float casts of a plain variable use the `_M` form (`cppcomp`)** —
  `-x`, `~x`, `!x` and `(int)x` / `(float)x` on a simple scalar memory variable
  now read the operand straight from memory (`NEG_M` / `F_NEG_M` / `INV_M` /
  `LIN_M` / `F2I_M` / `I2F_M`) instead of `LOD x; <op>`, one instruction less
  each. Operands that aren't a plain memory variable (members, references, frame
  locals, expressions) keep the `LOD; <op>` path. Regress: 51/51 cpp.
- **Post-emit peephole (`cppcomp`)** — cppcomp now buffers emitted instructions
  and runs a peephole before writing them (the instruction-selection layer it
  lacked; cmmcomp tracks the accumulator inline). Two passes, no fusion across a
  label or into verbatim inline asm, and the `pc_<proc>_mem.txt` line table is
  regenerated from the fused stream so `num_ins` stays exact:
    1. `LOD <var>; <unary>` → `<unary>_M <var>` — a unary acc op (NEG/ABS/PST/
       NRM/I2F/F2I/INV/LIN and `F_` variants) after loading a *named* variable
       reads it straight from memory. Literal loads (`LOD 5`) are left alone.
    2. bare `PSH` + a load-class op → the op's `P_` / `PF_` variant that pushes
       the accumulator as part of the same instruction (`PSH; LOD x` → `P_LOD x`,
       `PSH; NEG_M x` → `P_NEG_M x`, ...); and a plain `SET x; POP` →
       `SET_P x` (store-then-pop fused), which collapses the argument-unpacking
       in a function prologue (`POP; SET c; POP; SET b; POP; SET a` →
       `POP; SET_P c; SET_P b; SET a`).
  Together they collapse e.g. `a - b` to `LOD a; P_NEG_M b; S_ADD` (3 instrs).
  Regress: 51/51 cpp.
- **Redundant store-then-reload elimination (`cppcomp`)** — a `LOD x` (or
  `LOD_V a k`) immediately after a `SET x` (or `SET_V a k`) of the *same* cell
  is dropped: `SET` leaves the value in the accumulator, so reloading it is a
  no-op. This was pervasive — `int x = e; <use x>` emitted `<e>; SET x; LOD x;
  <use>` — and removing it shed ~470 instructions across the test suite (test50
  alone ~60). New peephole pass 0. Regress: 51/51 cpp.
- **Dead `JMP` to the next line dropped (`cppcomp`)** — a bare `JMP L`
  immediately followed by `@L` (exact label, not a prefix) just falls through,
  so it is removed — e.g. the `JMP main` a helper-function-less program emits
  right before `@main`. Regress: 51/51 cpp.

## [v5.1] – 2026-06-07

### Added
- **Math-library built-ins (`cmmcomp`)** — `pow(x, y)` (an integer-constant
  exponent expands to exact square-and-multiply, an integer variable to a runtime
  multiply loop, otherwise `exp(y·ln x)`); `tan(x)` (a dedicated degree-11 minimax
  fit, range-reduced mod π with a cotangent fold for the pole — *not* `sin/cos`);
  `floor` / `ceil` / `round` (inline via `F2I`, returning an integral float, ties
  away from zero like C `round()`); and the hyperbolics `cosh` / `sinh` / `tanh`
  (composed from the real exponential, `tanh` via the one-`exp` `(e^2x−1)/(e^2x+1)`
  identity). Each is validated by value with a new fixture. No new hardware.
- **Complex arguments across the transcendentals (`cmmcomp`)** — `exp`, `sin`,
  `cos`, `tan`, `log` and `atan` now accept a `comp` argument and return a `comp`
  (joining `sqrt`), composed from real ops via the canonical library identities:
  `exp(a+bi)=eᵃ(cos b+i·sin b)`, `sin(a+bi)=sin a·cosh b+i·cos a·sinh b`,
  `log(a+bi)=½·ln|z|²+i·arg z`, `tan` via the real-denominator closed form
  `(sin 2a+i·sinh 2b)/(cos 2a+cosh 2b)`, and `atan` via
  `½·atan2(2a,1−a²−b²)+i·¼·ln(…)`. The `cosh`/`sinh` of the imaginary part come
  from a single `exp` + reciprocal. Also adds **`conj(z)`** (complex conjugate
  `a−bi`; a real `x` becomes `x+0i`; always returns a `comp`). New `cmm_cexp` /
  `cmm_csincos` / `cmm_clog` / `cmm_catan` / `cmm_ctan` / `cmm_conj` fixtures
  validate every form (const / memory / accumulator) by value.

### Fixed
- **`fase()` / `atan2` returned the wrong quadrant (`cmmcomp`)** — all five `F_LES`
  sign tests in `exec_fase` had been written assuming `F_LES X` is true when
  `acc < X`, but the hardware semantics are `acc > X`, so the routine silently
  computed `fase(−z)` (every quadrant off by ±π). It went unnoticed for a long
  time because the `cmm_comp_fase` golden had been blessed with the wrong output
  (the fixture's own comment had the right values). Fixed by swapping the operand
  on each test; `cmm_comp_fase` now matches the true `atan2`
  (`fase(1+2i)=1107`, `fase(2+0i)=0`, …), and complex `log` / `atan`, which build
  on it, are correct.

### Changed
- **`comp` argument → `comp` result is now explicit in the type pass (`cmmcomp`)** —
  the typecheck annotates `sqrt`/`exp`/`sin`/`cos`/`tan`/`log`/`atan` as `comp`
  when the argument is `comp` (it always said `float` before). Cosmetic — codegen
  already used the function's runtime return type, so no emitted code changed — but
  it makes the rule "real argument → `float`, `comp` argument → `comp`" explicit.
- **Codegen now uses the fused load+op instructions (`cmmcomp`)** — after a full
  audit of the assembler ISA, wasteful `(P_)LOD`/`PSH` + op pairs were collapsed
  into the single-cycle fused forms (`F_NEG_M`, `F_ABS_M`, `PF_NEG_M`, `P_LOD`,
  `I2F_M`, …), shaving an instruction off `cosh`/`sinh`, the `pow` loop, and the
  complex `sqrt`/`log` branches. Values are unchanged (the affected goldens only
  grow — shorter code loops more times in the fixed sim window).

### Changed
- **`float_atan` now uses a minimax polynomial instead of a LUT** — the arctangent
  macro drops the 49-entry table for a degree-11 odd minimax polynomial
  (least-squares fit on `[0,1]`, max abs error ~4.9e-6, ~6 digits vs the table's
  ~4e-5). `|x|` is still folded into `[0,1]` with the `1/x` identity
  (`atan(|x|)=π/2−atan(1/|x|)`), but now a single shared polynomial serves both
  branches instead of duplicating the lookup — so the macro is actually *smaller*
  in code (34 vs 39 instructions) while freeing ~98 words of data memory
  (`Arctan_LUT.txt` removed). A few more instructions execute per call (a Horner
  poly vs a table lookup), negligible on the single-cycle ULA. No new hardware.
  `cmm_trig` gains `atan(1)=π/4`, `atan(2)` (the 1/x branch) and `atan(-1)` (sign);
  `cmm_comp_fase` (atan via `fase`) is unchanged in value. With this, **no
  transcendental macro uses a lookup table anymore**.
- **`float_sin` / `float_cos` now use a minimax polynomial instead of a LUT** — the
  sine macro drops the 152-entry lookup table for a degree-7 odd minimax
  polynomial (least-squares fit on `[0, π/2]`, max abs error ~1.6e-6, ~6 digits
  vs the table's ~3). Range reduction folds to `[-π/2, π/2]` (`k = round(x/π)`,
  `r = x - k·π`) and the `(-1)^k` sign is applied from the parity of `k`. Costs
  just +3 instructions over the LUT version (31 vs 28) while freeing ~152 words
  of data memory (`Sin_LUT.txt` removed), and uses only existing instructions (no
  new HW). `cos` reuses it. `cmm_trig` golden updated (`cos(0)` now 999 — the
  polynomial's uniform 0.9999975 vs the table's lucky-exact node).
- **`float_sin` / `float_cos` range reduction is now O(1)** — the sine macro no
  longer subtracts `2π` in a loop to bring the argument into range; it computes
  `k = round(x/2π)` and does `x -= k·2π` in one shot (round-to-nearest via a
  sign-half bias, since `F2I` truncates), landing in `[-π, π]` before the usual
  table lookup. `cos` reuses it (`sin(x+π/2)`), so both are now fixed-cost
  regardless of argument magnitude — `sin(100 rad)` no longer loops ~16 times.
  Same table, same ~3–4 digit precision; uses only existing instructions (no new
  HW). First by-value sin/cos coverage added as the `cmm_trig` fixture
  (`sin(0)=0`, `sin(π/2)≈1`, `cos(0)=1`, `sin(100)≈-0.506`, `cos(π)≈-1`).
- **`float_exp` / `float_log` range reduction is now O(1) via `F_SCL`/`XPO`** — the
  exp and log macros no longer reduce the argument with a value loop (subtract
  `ln2` / halve repeatedly). `float_exp` computes `n = round(x/ln2)` directly and
  scales `exp(r)` by `2^n` with one `F_SCL`; `float_log` gets the exponent with
  `XPO` and the mantissa `m = x·2^-e` with one `F_SCL`. Both are now fixed-cost
  (~25–33 instructions) regardless of argument magnitude, and the reduction is
  exact (no bit loss from repeated halving), so the inverse round-trips land
  cleaner — `exp(log(8))` now hits 8.000 exactly (was 7.999). `float_sqrt` keeps
  its `F_ROT` estimate. Same values, regenerated `cmm_exp`/`cmm_log` goldens.

### Added
- **ISA: `F_SCL`/`SF_SCL` and `XPO`/`XPO_M` — float exponent surgery (HW + assemblers)** —
  four new ULA operations. `F_SCL X` / `SF_SCL` scale a float by a power of two
  (`acc·2^k`, k a signed int from memory or the stack) by adding k to the
  exponent field (saturating); `XPO` / `XPO_M` extract the base-2 exponent of a
  float as an int (`floor(log2|x|)`, from the accumulator or memory). They are
  the `ldexp`/`frexp` primitives for O(1), exact range reduction in the
  transcendental macros (the value-loop reductions in `float_exp`/`float_log` and
  the `F_ROT` estimate in `float_sqrt` are being migrated to them). Implemented as
  `ula_scl`/`ula_xpo` in `HDL/ula.v` (mux/params/decode in `instr_dec.v`,
  `core.v`, `processor.v`; `F_ROT` kept for now), and taught to the assemblers
  (`ASMComp.l`, `app.l`, with resource-report messages in `opcodes.c`). Verified
  by value through the sim: `F_SCL(1,3)=8`, `F_SCL(8,-3)=1`, `XPO(8)=3`,
  `XPO(16)=4`, `SF_SCL(1,3)=8`, `XPO_M(32)=5`. The exponent field is signed two's
  complement (not IEEE-biased), which makes both ops a thin exponent-field add /
  read.
- **Real `exp(x)` and `log(x)` (cmmcomp)** — two new built-ins: `exp` is e^x and
  `log` is the natural logarithm (ln). Both are backed by new assembly macros
  (`Includes/float_exp.asm`, `Includes/float_log.asm`) auto-included on demand
  through the same `find_opc`/`mac_add` hook as `float_sqrt`/`float_sin`. The
  macros use **no new hardware and no lookup table**: range reduction is done by
  value with a loop (like `float_sin`), independent of the non-IEEE float layout,
  and the reduced interval is evaluated with a Horner polynomial — `exp(r)` a
  degree-8 Taylor series on `[0, ln2)`, `log(m)` the atanh series
  `2u(1+u²/3+u⁴/5+…)` with `u=(m-1)/(m+1)` on `[1, 2)`. `log` guards `x<=0`
  (returns 0). Complex arguments are rejected for now (a later step). Wired
  through the lexer (`exp`/`log` keywords), grammar (`std_exp`/`std_log`),
  AST (`OP_STD_EXP`/`OP_STD_LOG`) and `exec_exp`/`exec_log` in stdlib. Validated
  by value with the new `cmm_exp`/`cmm_log` fixtures (scaled ×1000 since `fout`
  truncates to int): `exp(0)=1`, `exp(1)=e`, `exp(2)=e²`, `exp(-1)=1/e`,
  `log(2)=ln2`, `log(10)=ln10`, and the inverse round-trips `log(exp(3))` and
  `exp(log(8))`.
- **Complex `sqrt(z)` (cmmcomp)** — `sqrt` now accepts a `comp` argument and
  returns the principal complex square root, instead of rejecting it as an error.
  The `comp` branch of `exec_sqrt` is composed entirely from existing real ops
  (no new assembly instructions): with `z = a + b i` and `r = |z| = sqrt(a²+b²)`,
  it emits `sqrt(z) = sqrt((r+a)/2) + sign(b)·sqrt((r-a)/2) i` (`F_SU1` for the
  subtraction, `F_MLT 0.5` for the halving, `F_SGN` for the sign transfer). All
  three argument forms are handled — `comp` constant, `comp` in memory, and a
  `comp` already in the accumulator (spilled to temps with `SET_P`/`SET`, like
  `exec_fase`). The accumulator peephole drops the redundant `LOD csqrt_r` /
  `LOD csqrt_a` after each `SET`, so the live half stays in the acc. Locked down
  by the new `cmm_comp_sqrt` fixture (by-value): `sqrt(3+4i)=2+1i`,
  `sqrt(-3+4i)=1+2i`, `sqrt(z+w)=sqrt(3+4i)=2+1i` (acc path), and the real-axis
  edges `sqrt(4)=2`, `sqrt(-4)=2i` (principal root; `F_SGN(0)` yields `+`).
- **Accumulator-aware redundant-load elimination (cmmcomp codegen)** — the
  streaming peephole in `add_instr` now tracks which operand is in the
  accumulator (`acc_name`, set by a plain `LOD`/`P_LOD`/`SET`, cleared by every
  other op) and drops a `LOD x` whenever the accumulator already holds `x`. This
  generalises the old "`LOD x` right after `SET x`" drop to any basic-block
  position; `acc_name` is reset at every control-flow boundary
  (`emit_peephole_reset`), so a drop never crosses a label. Value-preserving and
  byte-identical on the suite (the existing codegen had no extra redundant loads
  to drop). To turn the new capability into a real win, every `c²+d²` the codegen
  builds — the denominator of all complex divisions (`oper_divi`: comp÷comp,
  scalar÷comp and the acc variants) and the `|comp|²` in `mod2`/`abs`
  (`exec_mod2`) — now goes through one `emit_sq_sum(er, ei)` helper that squares
  the half the accumulator already holds first. `c²+d²` is commutative, so when
  `d` is live (e.g. `r = x / y` or `mod2(x)` right after `x = …`) squaring `d²`
  first lets the peephole drop its `LOD`. So `r = x / y` right after `y = …` is
  21 instructions instead of 22. Value-preserving and byte-identical on the suite
  (no existing test has the divisor/operand live in the acc at the operation).
  Locked down by the new `cmm_comp_div` fixture, which also adds the first
  by-value coverage of `comp_var / comp_var` ((4+2i)/(1+1i)=3-1i,
  (8+6i)/(1-1i)=1+7i, (6+8i)/(2+0i)=3+4i).

### Fixed
- **Walker-time diagnostics report the right line and variable name (cmmcomp)** —
  every warning / info message emitted during the deferred-AST walk (comp/float
  conversions, complex array index, comp-in-condition, comp/float `RECV`, the
  function-call parameter conversions, …) printed the **EOF line** and the
  **mangled `<fn>_<var>`** name (e.g. `line 21: variable 'main_c' …` instead of
  `line 15: variable 'c' …`). Both come from globals that are stale during the
  walk: `line_num` (the lexer line) has run to EOF, and `fname` (the current
  function, used by `rem_fname` to strip the prefix) was reset to `""` at each
  function's end. Fix: the walker wrappers (`stmt_emit` / `ast_emit_expr`) now
  keep `line_num` in sync with the node's source line (mirroring `emit_line`,
  with save/restore so parse-time diagnostics are untouched), and the
  `STMT_FUNC` walker sets a new display-only global `emit_fname` to the
  function's name for `rem_fname`. `emit_fname` is display-only — `exec_id` still
  keys off the global `fname`, so temp-variable names and the **assembly are
  byte-identical**. Messages stay correctly bilingual (`-pt` / `-en`). Verified
  byte-identical on the suite and by a probe in both languages (warnings now read
  the real line and the bare local name).
- **Arithmetic between two `comp` literals is no longer dropped (cmmcomp)** —
  `(1+2i)*(3+4i)` returned `3+4i` (and `(4+2i)/(1+1i)` returned `4+2i`, and
  `(0+2i)+(3+4i)` returned `3+4i`) instead of computing the operation. The
  algebraic-identity folder (`x*1→x`, `x/1→x`, `x+0→x`) used `is_const_value`,
  which only compared the literal's *real-part* cell against the scalar 0/1 — so
  a comp literal like `1+2i` (real part 1) was mistaken for the constant 1 and
  the operation was folded away. `is_const_value` now rejects non-scalar
  literals (`n->type > 2`), so only a genuine int/float literal can be the
  algebraic 0/1; comp literals go through the normal `oper_mult`/`oper_divi`/
  `oper_soma` path. Scalar folding is unchanged (every existing test stays
  byte-identical). Locked down by the new `cmm_comp_arith` fixture (`×`/`÷`/`+`/
  `−` between comp literals, the `0+x`/`1*x` decoy cases, and a comp-variable
  regression — output values checked against hand computation).
- **`fase()` (complex phase) is now a real `atan2` (cmmcomp)** — it previously
  computed just `atan(imag/real)`, a 2-quadrant angle that was wrong for
  `real < 0` (off by ±π) and **divided by zero when `real == 0`** (the sim
  produced no output). `exec_fase` now emits proper `atan2(imag, real)`: it
  branches on the signs of real and imag, computes `atan(imag/real)` only when
  `real ≠ 0` (with the ±π quadrant correction for `real < 0`), and returns ±π/2
  on the imaginary axis and 0 at the origin — correct in all four quadrants and
  on the axes, no division by zero. Uses only existing opcodes (`F_LES`/`F_DIV`/
  `F_ADD`/`CAL float_atan`/`LOD`/`JIZ`/`JMP`), no hardware change. `fase` was
  unused by any test/example, so no golden changed. Locked down by the new
  `cmm_comp_fase` sim fixture (all four quadrants, all four axes and the origin,
  checked as `atan2×1000` against hand computation — e.g. `-2+0i → π`,
  `0±2i → ±π/2`).

### Added
- **`do { } while ()` loop (cmmcomp)** — C± gains the third C loop. The body runs
  first and the condition is tested at the bottom, so it always executes at least
  once. STMT_DO shares the `while` label namespace (`push_while`), so `break`
  (-> `Lwh<n>end`) and `continue` (-> `Lwh<n>cont`, the bottom test) ride the
  same break/continue stacks as while/for — a do-while continue re-evaluates the
  condition. Uses only `JIZ`/`JMP`, no hardware change. Locked down by the
  `cmm_dowhile` sim fixture (body-runs-once, normal loop, break, continue, and a
  nested do-while). `goto` is now the only C control-flow keyword still missing
  from C±.
- **`continue` statement (cmmcomp)** — C± gains `continue`, binding to the
  innermost enclosing loop (a `switch` does not catch it, matching C). It rides
  the same machinery as `break`: a **continue-target stack** in `saltos.c` that
  only loops push to. A `while`-continue jumps to the loop top (re-test the
  condition); a `for`-continue jumps to a step label (`Lwh<n>cont`) placed just
  before the step, so the step still runs and the index advances — a top jump
  would hang the loop. The `for` step now lives on the while node's `else_body`
  and is emitted after the body (instead of glued into it), and the
  `Lwh<n>cont` label is emitted only when a `continue` actually targets that
  loop, so **every existing test stays byte-identical**. Uses only `JMP` — no
  hardware change. Locked down by the `cmm_continue` sim fixture (continue in
  while, in for with the step-runs check, nested inner-only, and inside a switch
  inside a for). `goto` and `do/while` remain unimplemented in C±.
- **Real C `switch` fall-through (cmmcomp)** — a `case` without `break` now falls
  through into the next case body, and empty cases stack onto the following one
  (`case 1: case 2: case 3: foo();` runs `foo` for all three) — standard C
  semantics. The old codegen re-tested `switch_exp` at every case label, so a
  no-break case was *skipped* instead of falling through, and an empty case was
  a syntax error. The `STMT_SWITCH` walker now emits a **dispatch block** (one
  compare per case, jump to that case's body) followed by the **case bodies laid
  out contiguously**, so control falls from one body into the next with no
  re-test. The grammar's switch body became a flat `sw_body` (labels and
  statements interleaved, the C model), which also allows the empty-case stack.
  Uses only existing opcodes (`LOD`/`EQU`/`JIZ`/`JMP`) — no hardware change. Cost
  is about one extra `JMP` per switch; the assembly is no longer byte-identical,
  so the switch goldens and `size_baseline` were regenerated. Locked down by the
  `cmm_switch_fall` sim fixture (cascade, empty-case stacking and partial
  fall-through, output values checked against hand computation). Note: a jump
  table (O(1) dispatch for large dense switches) would need an indirect jump,
  which the ISA does not have — but that is an optimisation, not correctness.
- **Nested `switch` and correct `break` binding (cmmcomp)** — a `switch` can now
  appear inside a `case`, and `break` binds to the innermost enclosing loop *or*
  switch (the standard C rule). Previously the grammar had a separate
  "statements allowed in a case" tier (`stmt_case`) that omitted `switch`, so a
  nested switch was a syntax error; worse, a `break` inside an `if` inside a
  `case` was emitted as a loop break (`JMP Lwh<n>end`) and jumped out of the
  enclosing `while` instead of the switch. The fix replaces the grammar tier
  with a semantic **break-target stack** in `saltos.c`: every loop and switch
  pushes one entry, and `exec_break` resolves to the top, so a case body is now
  an ordinary statement list (blocks and nested switches included). Per-switch
  case numbering moved onto the switch's `stmt_node` so nested switches no longer
  share a global counter. **Byte-identical assembly** for every existing test
  (flat switches, loops and breaks emit exactly as before — verified by a
  zero-diff `--update` and the `size_baseline` ratchet); the new behaviour is
  locked down by the `cmm_switch_nest` sim fixture (nested switch + a
  break-in-if-in-case, output values checked against hand computation).
  (Fall-through was a limitation at this point; it is fixed by the
  fall-through entry above.)
- **Object-like `#define` in `cmmcomp`** — the C± lexer now handles
  `#define NAME body` directly, with no separate preprocessor stage: a later use
  of `NAME` is replaced by re-lexing its body (flex `yy_scan_string` + a buffer
  stack), so `#define LIMIT 256` lets you write `LIMIT` anywhere the literal
  would go. Nested defines expand; a self-referential define is expanded once
  and then left alone (a per-macro active flag prevents an infinite loop).
  Function-like macros, `#ifdef` and `#include` are out of scope. Locked down by
  a positive asm-golden fixture (`cmm_define`) and a recursion-guard negative
  test.
- **CMM negative phase in `regress.sh`** — malformed programs (syntax error,
  missing `main()`, undeclared variable, garbage, recursive `#define`) are now
  asserted to be rejected with a clean non-zero exit and the right diagnostic,
  never a crash or silent accept. Fixtures live in `Compilers/CMMComp/NegTests/`.
- **Sethi-Ullman operand ordering (cmmcomp codegen)** — when a commutative
  integer `+` / `*` has two complex operands, the AST walker now evaluates the
  heavier subtree first, so its result spends less time pushed on the shallow
  NDSTAC hardware stack (fewer pushes / spills). The reorder is value-identical
  (`S_ADD` / `S_MLT` are symmetric) and the AST is what makes it possible — the
  old parse-order emit was locked left-to-right. Validated functionally by the
  `cmm_reorder` sim fixture (output values checked against hand computation, not
  golden.asm). Scoped to int `+`/`*` for now; float is excluded (reassociation
  would change rounding).
- **Direct access for constant array indices (cmmcomp codegen)** — `arr[k]` with
  a compile-time-constant index into an int array now uses the `SET_V` (store)
  and `LOD_V` / `P_LOD_V` (read) pseudo-instructions: the assembler bakes the
  offset into a plain `SET`/`LOD` at `arr_base + k`, so there is no index to
  materialise, no stack push, and no indirect `STI`/`LDI` -- one fewer
  instruction per access, no stack slot, no indirect addressing. The deferred
  AST makes it clean: the index subtree is inspected before the access is
  emitted. Scoped to 1D-forward int arrays (int RHS for stores); 2D / reversed /
  float / comp fall back to the indirect path. Validated by the `cmm_arridx` sim
  fixture, which writes distinct values to distinct constant indices via `SET_V`
  and reads them back via `LOD_V` -- the readback values are checked against
  hand computation, so a wrong offset on either side would be caught.
- **Integer constant folding (cmmcomp codegen)** — a fully-constant int
  subexpression (`+ - * & | ^` of int literals) is evaluated at compile time and
  emitted as a single literal, folding deeply through nesting (`(2+3)*4` -> 20).
  Only when every intermediate stays within the signed NUBITS range, so the
  compile-time arithmetic matches the hardware. A non-negative result becomes a
  literal; a negative one has no literal form, so it is emitted as a `NEG_M` of
  its magnitude (`3-5` -> `NEG_M 2`) -- negatives compose too (`(3-5)+10` folds
  to `8`). An out-of-range/overflowing result falls back to the runtime op
  (which does the NUBITS wraparound), e.g. `30000+30000` is left to the runtime.
  Float is never folded (the YANC float is not IEEE-bit-compatible); bitwise
  ops fold only on non-negative operands. Composes with the constant-index array
  opt (`arr[2+3]` folds to `arr[5]`, then uses `LOD_V` / `SET_V`). Validated by
  the `cmm_cfold` sim fixture (folded output values checked against hand
  computation: 5 20 63 10 35 -7 8).

### Fixed
- **Memory-safety pass over the older compilers** — every `fopen` in
  cmmcomp/asmcomp/appcomp is now NULL-checked (a missing input file is a clean
  error instead of a segfault), and the path-building `sprintf`s became
  bounds-checked `snprintf`.

## [v5.0] – 2026-06-03

YANC v5.0 is the **first cross-platform release** — a big milestone. The whole
toolchain now builds and runs on both **Linux** (native `gcc`) and **Windows**
(MSYS2 / MinGW-w64) from one shared top-level `Makefile`, verified on every push
by CI on Ubuntu *and* Windows, with prebuilt binaries published for both
platforms. It also lands the `gen_gtkw` wave-view generator (replacing the
runtime Tcl formatters), named HDL generate blocks, and a batch of
cross-platform build hardening.

### Added
- **Cross-platform build from a single `Makefile`** — one top-level `Makefile`
  is now the single source of truth for every binary (cmmcomp, appcomp, asmcomp,
  cpppp, cppcomp, comp2gtkw, gen_gtkw). It emits `.exe` under Windows
  (`$(OS)=Windows_NT`) and bare binaries on Linux, and CI builds + smoke-tests
  the full pipeline on **both** Ubuntu and Windows/MSYS2 with `-Werror`.
- **Per-OS setup + runners** — `Scripts/setup.sh` (Linux) and `Scripts/setup.bat`
  (Windows) resolve the build / simulation / GTKWave tools and cache them via
  `env.sh` / `env.bat`; the example runners ship as both `single_proc.{sh,bat}`
  and `multi_proc.{sh,bat}` and pick the simulator with `--sim`. No hardcoded
  tool paths anywhere.
- **Prebuilt Linux binaries** — the release workflow now also builds on Ubuntu
  and publishes `yanc-bin-linux-vX.tar.gz` alongside the Windows
  `yanc-bin-vX.zip`.
- **`.gitattributes`** pins the shell scripts to LF (and the Windows scripts to
  CRLF), so a fresh checkout runs under MSYS2 / git-bash regardless of the
  cloning machine's `core.autocrlf` setting.
- **`Scripts/gen_gtkw.c`** — a C tool that parses a
  VCD header and emits a pre-formatted GTKWave `.gtkw` save file, porting the
  proven logic of Aurora's wave pipeline. It classifies the harness signals by
  name (I/O mirrors, the `valr2` Assembly / `linetabs` C+- tracks with their
  translate files, int/float/comp variables and arrays, the Stack/ALU flag
  groups) and writes the exact `.gtkw` opcodes. Handles **single and multiple
  processors**: every VCD scope owning both `valr2` and `linetabs` is a proc
  instance and gets its own section, with the type derived from the `p_<type>.core`
  sub-scope (so per-type `trad_opcode.txt`/`trad_cmm.txt` resolve) — single-proc
  is the N=1 case. Replaces the runtime `gtk_proc_init.tcl`/`gtk_proj_init.tcl`
  and lets us move to the nipscern GTKWave v4 (which ignores `--script`), opened
  as `gtkwave <vcd> -a <out.gtkw>`.
- **`+HEADER_ONLY` testbench instrumentation** — both the generated `<proc>_tb.v`
  (hdl.c) and the DTW project `top_level_tb.v` now respond to a `+HEADER_ONLY`
  plusarg: they dump, advance one tick, `$dumpflush` and `$finish`, producing a
  VCD that carries only the header (the signal list `gen_gtkw` needs) without the
  multi-gigabyte body. On the DTW project this is 109 KB in 130 ms instead of a
  641 MB full dump, and the resulting `.gtkw` is byte-identical to the one built
  from the full trace. Plusarg-gated, so normal and regression runs are
  unaffected (regress 71/71).

### Changed
- **Runners reorganised** — `go_proc` / `go_proj` are renamed to `single_proc` /
  `multi_proc`, the per-simulator variants are merged behind a
  `--sim {icarus,verilator}` flag, and each ships as both `.bat` and `.sh`. The
  runners now copy only the inputs (the `.cmm` / project inputs), not the whole
  project tree.
- **Build hardening** — `make` is invoked with bare `BISON=bison FLEX=flex` so an
  inherited backslash Windows path can't reach MSYS2's `/bin/sh`; `setup` probes
  for the broken MSYS2 gcc 16.1.0-5 libstdc++ (which kills Verilator) and warns;
  `regress.sh` resolves its tools through `env.sh` and links with `-lm` instead
  of hardcoded paths.
- **Named HDL generate blocks** — `core.v` and `instr_dec.v` name every
  `generate` block, so the simulation hierarchy shows meaningful names instead of
  `genblk2` / `genblkN`.
- **The runner wave flows now use gen_gtkw + the nipscern GTKWave v4.** Each
  builds `gen_gtkw.exe`, writes the `.gtkw` layout from the (header-only) VCD, and
  opens the waveform with `gtkwave --dark --zoom-fit --left-justify <vcd> -a
  <gtkw>` (no `--script`, no `fix.vcd` tab hack, no `--rcvar` — the nipscern fork
  hides the SST pane and reports that rcvar as not found). FST flows
  (the Icarus `single_proc`/`multi_proc` runs and the Verilator `multi_proc
  --sim verilator` run) add a quick `+HEADER_ONLY` pass — Icarus writes the
  header VCD directly; Verilator's tiny header FST is converted with
  `fst2vcd -f`. The `--zoom-fit` restores the whole-wave view the
  Tcl flow did via `Zoom_Best_Fit`.
- **`multi_proc.bat` sets `TMP`/`TEMP`** to its own Temp dir, so it no longer
  inherits a stale temp path from a previous bat run in the same cmd window
  (which broke gcc/iverilog with "cannot create temporary file").

### Fixed
- **`cpppp` realpath buffer overflow** — `path_canon`'s POSIX branch could
  overflow its buffer while canonicalising paths; fixed so the preprocessor is
  safe on Linux.
- **`racc` declared before use in the HDL** — `racc` is now declared ahead of the
  `uic_in2` generate block that references it, so iverilog v13 (which rejects
  forward references) builds the generated Verilog.

### Removed
- **The runtime GTKWave Tcl formatters and their props** — `gtk_proc_init.tcl`,
  `gtk_proj_init.tcl`, `gtk_almost_proj.tcl`, `pos_gtkw.tcl` and `fix.vcd` (the
  empty-tab crash workaround) are gone, replaced by `gen_gtkw.c`. Also removed the
  long-unused `proc2rtl.ys` Yosys script.
- **The old `go_*.bat` runners** (`go_proc` / `go_proj` / `go_proc_vl` /
  `go_proj_vl`) — replaced by `single_proc` / `multi_proc` (`.bat` + `.sh`,
  `--sim`-selected).
- **`HANDOFF.md`** — the merged branch's working notes.

## [v4.4.1] – 2026-06-01

A maintenance release on top of v4.4: a flaky-test fix and a clutter pass over
the Verilator harness in the generated `<proc>.v`. No simulation behaviour
changes (Icarus and Verilator traces are identical to v4.4).

### Fixed
- **Flaky DTW regression** — the multi-proc project pass dumped every signal of
  the heavy `top_level_tb` sim through the FST writer, which intermittently
  crashed `vvp` on Windows (exit 1, empty stderr) even though the design output
  was correct and the regression never reads the waveform. The tb's `$dumpvars`
  is now gated behind a `+WAVE` plusarg: `regress.sh` runs without it (no dump →
  stable and faster), while `go_proj.bat` / `go_proj_vl.bat` pass `+WAVE` to
  keep the GTKWave trace. Verified 0/25 sim failures and 3/3 green regress runs
  (previously ~13% DTW failure rate).

### Changed
- **Less Verilator clutter in the generated `<proc>.v`** — the per-signal
  `/* verilator tracing_off */ … /* verilator tracing_on */` wrappers on the
  `valr` PC-delay registers are now one block fence (valr2 traced, valr1+valr3..10
  fenced together), and the `sm_me2`/`e_me2` float decode helpers are emitted once
  in a single fenced block instead of inline-fenced and duplicated across the
  variable and array loops. The raw `comp` real/imag halves (joined into the
  shown `comp_<name>` wire) are likewise emitted as one fenced block instead of
  fencing each half inline. Pure codegen tidy-up, identical behaviour: regress
  71/71 and the Verilator trace still carries `valr2` (not `valr1/3..10`) with the
  ULA monitors still dead-code-eliminated.
- **`/* verilator public_flat */` only where it's needed** — it was stamped on
  every mirror declaration; now it's dropped from the *traced* signals (the
  waveform dump keeps those on its own) and kept only on the ones fenced out of
  the trace and the hierarchically-referenced `valr10` (the `_tb.v` `$finish`).
  Cuts the attribute roughly in half in the generated `<proc>.v`. Validated by a
  byte-identical Verilator VCD signal diff (same 19 signals on proc_fft) and the
  `$finish` still resolving `proc.valr10`.

## [v4.4] – 2026-05-31

Verilator polish on top of v4.3: a clean lint pass, simulation progress on the
terminal instead of a file, and the visibility/performance trade-off spelled
out.

### Fixed
- **Clean Verilator lint on the sim-visibility code** — the `YANC_SIM_VIS`
  helper signals were assigned across mismatched widths, so Verilator flagged
  `WIDTHEXPAND` (and `REALCVT` on a real `%`). Sized them explicitly with no
  behaviour change (the traced values are identical): `core.v` stack
  `pointeri`; `ula.v` signed mantissa/exponent helpers and the integer-remainder
  `val_mod` (now an integer `%` instead of a real one); and in the generated
  `<proc>.v` the `me2` float decode helpers, the `valr1 <= pc_sim_val` PC tap
  (now zero-extended), and an off-by-one in the `me3` complex `'dx` initialiser.
  The remaining warnings on a project come from user-side HDL (top level,
  wrappers, hand-written testbench), not YANC.

### Changed
- The auto-generated `<proc>_tb.v` now reports progress to the **terminal**
  (`$display "Progress: N% complete"` … `Simulation Complete!`, each in-loop
  line flushed) instead of writing a `progress.txt` file. Tools that drove a
  progress overlay off `progress.txt` (Aurora's `VVPProgressManager`) should
  parse the terminal lines instead — see `docs/aurora-verilator-migration.md`
  (removed after Aurora adopted it; in git history).
- **The stack/ULA monitor signals are intentionally not in the Verilator VCD.**
  The stack-pointer flags and the ULA rounding-error taps (`fl_max`, `fl_full`,
  `pointeri`, `delta_int`, `delta_float`) sit below the
  `/* verilator tracing_off */` fence, so Verilator drops them — keeping them
  alive would force it to evaluate the costly real-valued ULA monitoring logic
  every cycle, defeating the speed that is the whole point of the Verilator
  backend. They stay available under Icarus (the GTKWave Stack/ALU groups are an
  Icarus-only feature). Documented in the README and the Aurora migration guide.
- Dropped the redundant `YANC_SIM_VIS` guards from the generated testbench — the
  tb is a sim-visibility artifact by definition, so those guards never changed
  anything. No behaviour change.

## [v4.3] – 2026-05-31

The Verilator waveform path now works end-to-end: the same
variables/arrays/PC-line view the Icarus flow always had now appears under
Verilator too. Downstream (Aurora) adopts it with two small changes — see
`docs/aurora-verilator-migration.md` (removed after Aurora adopted it; in git
history).

### Added
- **`go_proc_vl.bat` / `go_proj_vl.bat`** — Verilator siblings of
  `go_proc.bat` / `go_proj.bat`. They feed the generated `<proc>_tb.v` (or the
  project's `top_level_tb`) to Verilator (`--binary --timing --trace[-fst]
  +define+YANC_TRACE`), then open GTKWave the same way the Icarus scripts do,
  keeping each processor's user variables in the waveform.
- `docs/aurora-verilator-migration.md` — migration guide for the Aurora repo
  (pass `+define+YANC_TRACE`; drop the `$finish`-strip workaround).
- A **Simulating with Verilator** section in the README, plus the Verilator 5.x
  MSYS2 install and the `+define+YANC_TRACE` rationale.

### Fixed
- **Waveform visibility under Verilator (GTKWave)** — the sim-visibility
  harness (user variable/array mirrors, the PC→C± line table, the assembly
  opcode tap, the I/O port mirrors) was gated behind `` `ifdef __ICARUS__ ``,
  so Verilator never compiled it and the signals vanished from the trace. The
  harness — and the `pc_sim_val`/`mem_wr`/`mem_addr_wr` plumbing it needs in
  `HDL/processor.v` and `HDL/core.v` — now also compiles under
  `+define+YANC_TRACE` (the new `YANC_SIM_VIS` guard folds `__ICARUS__` *or*
  `YANC_TRACE`). Every mirrored declaration is tagged
  `/* verilator public_flat */`, so Verilator keeps it and the `_tb.v` can
  reach `proc.valr10` hierarchically — which means the **end-of-program
  `$finish` now works under Verilator** (no more running the full cycle budget
  on short programs).
- The **stack-pointer flags** (`core.v`) and the **ULA rounding-error** signals
  (`ula.v`) are no longer Icarus-only — the "Verilator rejects them" premise was
  wrong. They are re-gated to `YANC_SIM_VIS`, so the Stack/ALU waveform groups
  populate under Verilator too.
- **Latch-free under Verilator** — signals that were modelled as
  self-referential `always @(*)` (the `fl_max`/`fl_full` stack high-water marks
  and the `in_sim_*`/`out_sig_*` capture mirrors) are now the clocked
  accumulators / registers they actually are, so Verilator no longer infers
  latches or combinational loops. `fl_max`/`fl_full` evaluate on the pointer's
  next value, so the tracked values are bit-for-bit the same as before, on both
  Icarus and Verilator.

### Changed
- **The Verilator trace now carries only the curated `$dumpvars` set.**
  `--trace` would otherwise dump the whole hierarchy; the generated `<proc>.v`
  and `_tb.v` now fence the CPU internals, the PC-delay intermediates
  (`valr1`, `valr3..valr10`), the raw `comp` halves (`me3_*`), the float decode
  helpers, `linetab`, and the testbench plumbing out of the trace with
  `/* verilator tracing_off */` (no-op comments for Icarus). A `proc_fft` trace
  drops from 1124 signals to 19 — the user variables, `valr2` (Assembly track),
  `comp_*`, `linetabs` and the I/O mirrors. Synthesis and the Icarus flow are
  unchanged.
- Documentation: the language is referred to consistently as **C±** (was a mix
  of "CMM" and "C+-"); the `CMMComp`/`cmmcomp`/`.cmm` names are untouched.

## [v4.2] – 2026-05-28

### Fixed
- **Verilator cleanliness across the HDL** — silence the warning
  storm Verilator emits when running yanc HDL through `--lint-only`
  or the FISTA / Aurora Verilator harness. Each fix is value-
  preserving; iverilog regress stays 71/71 byte-identical.
  - **WIDTHTRUNC in every `generate if`**: Verilog parameters
    default to 32-bit integers, and the HDL uses dozens of
    opcode-enable flags (`ADD`, `F_ADD`, `MLT`, `INN`, `JIZ`, ...)
    as `generate if (FLAG)` conditions. Verilator's GENIF expects
    1 bit. Rewrote every such site (and OR'd combinations like
    `F_ADD | F_SU1 | F_SU2`) to `generate if ((EXPR) != 0)` —
    `HDL/ula.v` (47), `HDL/core.v` (6), `HDL/instr_dec.v` (107).
    Comparison-result conditions (`ITRADD > 0`, `TOAQUIADDR > 0`)
    already produce 1 bit and were left alone.
  - **`HDL/addr_dec.v`**: slice the integer loop variable to the
    index width (`index == i[$clog2(NPORT)-1:0]`) so the EQ no
    longer requires a 32-bit expand on the index side.
  - **`HDL/ula.v` comparison modules** (`ula_les`, `ula_fles`,
    `ula_gre`, `ula_fgre`, `ula_equ`): explicitly zero-extend the
    1-bit comparison result to `NUBITS` (`{{(NUBITS-1){1'b0}}, cmp}`)
    instead of letting an implicit ASSIGNW expand fire.
  - **`ula_denorm`**: zero-pad the MAN-bit mantissas in the COND's
    "false" branch so both ternary arms match the MAN+1-bit signed
    target.
  - **`ula_f2i`**: introduce `m_ext = {{(EXP+1){1'b0}}, m}` so the
    shift operand has the same width as `mag` (MAN+EXP+1).
  - **`su1` / `su2`**: cast the 32-bit `F_SU1` / `F_SU2` parameters
    with `!= 0` so the AND with the 1-bit op-equality stays 1 bit
    and matches the 1-bit LHS.

- **COMBDLY + LATCH on the auto-generated testbench's output
  decoder** — `Compilers/ASMComp/Sources/hdl.c` (`hdl_tb_file`)
  used to emit
  ```
  always @ (*) begin
      if (proc_out_en == N) out_sig_N <= proc_io_out;
      out_en_N = proc_out_en == N;
  end
  ```
  which Verilator flagged twice: `<=` inside a combinational always
  (COMBDLY), and the conditional with no `else` inferred a latch on
  `out_sig_N`. Switched to an unconditional combinational
  `out_sig_N = proc_io_out;` — the file-write block below already
  gates on `out_en_N`, so the captured per-cycle value is
  byte-identical to before, just without the warnings.
  The corresponding proc-side sim block in `hdl_vv_file` is left
  alone: it sits inside `\`ifdef __ICARUS__`, so Verilator never
  sees it, and switching it to the unconditional form broke the
  multi-proc DTW project (its top-level testbench depends on the
  latched per-port semantics of those signals).

### Changed
- The early-`@fim` `$finish` handler and the `integer progress, chrys;`
  declaration now sit AFTER the `// signal registration, progress
  bar and finish` comment in the generated `_tb.v`, grouped with
  the rest of the sim harness. No behavior change — purely a
  layout move so all the simulation-only constructs live in one
  block.

### Release packaging
- `YANC_VERSION` bumped to `"4.2"`.
- Zip content unchanged from v4.1 (25 files, no `Scripts/`).

## [v4.1] – 2026-05-28

### Fixed
- `asmcomp`-generated testbench now closes `progress.txt` on the
  early-`@fim` `$finish` path. The testbench has two `$finish` paths
  — an `always @(posedge clk)` block that fires when the program
  reaches `@fim`, and an `initial` block that runs the cycle-budget
  loop — and only the second one was closing the file handle. On
  programs that actually reach `@fim` (the common case) the
  simulation exited with the file still open. The `integer progress,
  chrys;` declaration was moved above the `@fim` always block so the
  handler can `$fclose` it.

### Changed
- `Scripts/` is no longer copied from yanc into Aurora. Neither the
  local `aurora.bat` deploy nor the release zip ship anything under
  `Scripts/` anymore. Aurora manages its own scripts (`proc2rtl.ys`,
  `copy-components.js`, `download-*.js`, ...), and the GTKWave Tcl
  init / `fix.vcd` path was replaced by `gen_gtkw` emitting a
  static `.gtkw`.
- `aurora.bat` hardened: the cleanup phase now `rmdir` + `del` +
  `mkdir`s each yanc-managed folder (`bin`, `HDL`, `Macros`,
  `Header`), so an interrupted previous run that left a stray FILE
  named `bin` (where the directory should be) is auto-repaired on
  the next invocation. All `move` commands got `/Y` and all `xcopy`
  commands got `/I` so the script never prompts.

### Docs
- README dropped two stale `#USEMAC` references. `appcomp` never had
  a `#USEMAC` directive — that was the CMM user-macro feature
  removed in v4. The `appcomp` row now reads "first pass over the
  `.asm`: records processor params + resolves variable/label
  addresses for `asmcomp`", which is what it actually does.

### Release packaging
- `YANC_VERSION` bumped to `"4.1"`.
- Release zip content shrinks from 31 to 25 entries: `bin/` (6) +
  `HDL/` (6) + `Macros/` (5) + `Header/` (8). No `Scripts/`.

## [v4] – 2026-05-28

### Added
- **CPPComp** — new C++ compiler (`cppcomp`) and preprocessor (`cpppp`)
  targeting YANC's 32-bit / IEEE-754 / 4 K core. Implements tiers 1-3:
  classes, single inheritance, virtual functions + vtables, function
  and class templates with real monomorphization (non-type template
  parameters, mixed type/value args), namespaces and `::` qualified
  names, references, `new`/`delete` over a 4 K heap, RAII (stack
  ctor/dtor), operator overloading (binary / unary / compound /
  subscript / call), `enum class`, `using` aliases, C++ casts,
  range-for, default arguments, in-class method declarations with
  out-of-class definitions, static data members, `static` methods,
  `Class<T>::static`, member-init lists, mini-STL written in the
  language (`Vector<T>`, `unique_ptr<T>`, `std::vector`), and
  `<array>` / `<cstddef>` / `<cstdint>` / `<cstring>` / `<cmath>` /
  `<limits>` / `<bit>` shims under `Compilers/CPPComp/Includes/`.
  End-to-end milestone: FISTA `blind_deconvolve` runs on YANC
  (`Compilers/CPPComp/Tests/test48`, `test49`), validated against a
  reference ARM build (`test50`).
- Single shared `YANC_VERSION` (`Compilers/yanc_version.h`) — bumped
  to `"4.0"`. All five binaries (`cmmcomp`, `cppcomp`, `asmcomp`,
  `cpppp`, `appcomp`) read it for `--version`.
- `cppcomp` long-form aliases for every CLI option.
- CMM `#TOAQUI` directive plus a new `cheguei` processor output pin
  that asserts when PC reaches the marked address. The Verilator
  harness terminates the simulation on that pin (replacement for
  manual `$finish` plumbing in heavy sims).
- CMM `for` loop, desugaring to `while` plus an init / step pair.
- ISA: `LDA` / `STA` base-less indirect addressing and a `LEA`
  pseudo-op.
- Verilator runner for the heavy FISTA tests
  (`Compilers/CPPComp/.work/verilator/`), ~seconds instead of minutes
  on iverilog.
- `regress.sh` now drives the full toolchain end-to-end (cmmcomp →
  appcomp → asmcomp → sim) and diffs the produced output files
  against goldens; multi-proc DTW project covered; `num_ins` ratchet
  prevents future refactors from growing the `.asm`.

### Changed
- **Repo layout** — all compilers now live under `Compilers/`
  (`APPComp/`, `ASMComp/`, `CMMComp/`, `CPPComp/`). `Macros/` and
  `include/` consolidated into a single `Includes/` per compiler.
  `Exemplos/` + `Testes/` folded into `CMMComp/Tests/`. `APP/` and
  `ASM/` renamed to `APPComp/` / `ASMComp/`. `build.bat` (repo root)
  renamed to `Scripts/aurora.bat` with relative paths and no
  hardcoded MSYS2 install root.
- **CMMComp** — expression and statement codegen migrated to a real
  AST: POD `expr` is gone, every expression builds an `expr_node`
  tree that the emit walker traverses; `if` / `while` / `switch` /
  function bodies emit through statement-AST walkers; `emit.c`
  (capture-buffer indirection) retired; symbol table moved to
  `struct symbol` + `v_table`, retiring the SoA parallel storage.
  Added a typecheck pass that annotates `BINOP` / `UNOP` /
  `STDLIB_CALL` / `INNER`, plus algebraic identity folding (`x+/-0`,
  `x*1`, `x/1`).
- **CMMComp** — `#INTERPOINT` keyword renamed to `#PRACA`.
- **CLI** — `cmmcomp` / `asmcomp` `-P` / `--project` renamed to
  `-A` / `--array`; `asmcomp`'s `--array` flag dropped entirely;
  `cppcomp` `-p <proc_dir>` is now the only output mode (the old
  `-o` was removed).
- **HW (breaking)** — `JIZ` now tests the whole accumulator word
  (`if_acc = |ula_out`) instead of just bit 0; counting loops
  (`i++` until zero) now terminate correctly.
- **HDL** — combinational `always` blocks use blocking assignments;
  `asmcomp`-generated testbench flushes output on each write
  (kills regress flakiness from buffered tb output).
- `@fim $finish` moved from the generated processor `.v` to the
  auto-testbench.
- README rewritten to reflect the current toolchain shape;
  GTKWave source-trace screenshot added.

### Removed
- Standalone CNIPS C compiler (added during v4 development, then
  removed once CPPComp covered the C++ — and by extension the C —
  use case).
- CMM `#USEMAC` / `#ENDMAC` user-macro feature (unused).
- `cpppp` `-D NAME[=val]` CLI flag.
- `CPPComp/build.bat` and `CPPComp/regress.sh` shim.

### Release packaging
- `release.yml` now builds and ships `cpppp` + `cppcomp` and ships
  `Header/` (CPPComp `Includes/`) alongside `bin/` / `HDL/` /
  `Macros/`. `Macros/` is sourced from `Compilers/CMMComp/Includes/`
  (the old root `Macros/` no longer exists). `Scripts/` in the zip
  is now a single file (`proc2rtl.ys`) — the gtkwave init Tcls and
  `fix.vcd` are no longer bundled, since `gen_gtkw` emits a static
  `.gtkw` from the VCD.

## [v3] – 2026-05-14

### Added
- MIT `LICENSE` file (was previously "all rights reserved" by default).
- `CONTRIBUTING.md` documenting code, commit, and bilingual-message
  conventions.
- Per-push CI workflow (`.github/workflows/ci.yml`) that builds all four
  binaries (`cmmcomp`, `appcomp`, `asmcomp`, `comp2gtkw`) with
  `-O2 -Wall` on Windows + MSYS2, then smoke-tests the full
  `cmmcomp → appcomp → asmcomp` pipeline against every example in
  `Exemplos/`.
- `MSG_ERR_OUT_OF_MEMORY` bilingual diagnostic (replaces
  `MSG_ERR_TOO_MANY_VARS` / `MSG_ERR_TOO_MANY_LABELS`).
- `-h` / `--help` and `-V` / `--version` on all three compilers, plus
  bilingual `MSG_CLI_*` / `MSG_ERR_CLI_*` diagnostics for malformed
  command lines.

### Changed
- All three compilers now take **named command-line options** instead of
  bare positional arguments (`cmmcomp -i file.cmm -n name -p ... -m ... -t ...`,
  `appcomp -i ... -t ...`,
  `asmcomp -i ... -p ... -d ... -m ... -t ... -f ... -c ...`, with
  `-P` / `--project` for project mode). Each compiler validates that every
  required option is present — and `asmcomp` that `-f` / `-c` are integers —
  printing a usage message and exiting instead of dereferencing a missing
  `argv[]` slot. Parsing lives in a new per-compiler `args.c` / `args.h`.
  `go_proc.bat`, `go_proj.bat`, `build.bat`, and the CI invocations were
  updated to the new flag form.
- Symbol and label tables in all three compilers are now grow-on-demand
  via `realloc` (starting at 256 entries, 128 for the label-nesting
  stack), instead of fixed `NVARMAX=999999` / `NLABMAX=99999` BSS
  arrays. Per-process resident memory drops from ~500 MB of zeroed BSS
  to ~128 KB initial.
- All in-source comments translated from Portuguese to English across
  `APP/`, `ASM/`, `CMMComp/`, `HDL/`, `Scripts/`, `Macros/`, the build
  `.bat` files, and the runnable examples in `Exemplos/`.
- README expanded with pipeline diagram, component table, build
  instructions, CLI usage, a runnable CMM example, and project layout.
- `release.yml` now links the new `args.c` into every compiler build
  (was missing it, which would break the release link step); inline
  comments translated to English.
- `.gitignore` comments translated to English; added `/.smoke/` and
  `.vscode/`.

### Removed
- `.vscode/c_cpp_properties.json` is no longer tracked (IDE-specific
  config with hard-coded MSYS2 paths from the original machine).

## [v2] – 2026-05-13

### Added
- Release workflow now bundles `HDL/` and `Macros/` into the release zip
  alongside `bin/`, so Aurora can extract `components/{bin,HDL,Macros}/`
  in one shot.

## [v1] – 2026-05-13

### Added
- Initial release artifact: tag-driven GitHub Actions workflow that
  builds `cmmcomp`, `appcomp`, `asmcomp`, and `comp2gtkw` with MSYS2 +
  MinGW-w64, packages them in `yanc-bin-vN.zip`, and publishes the zip
  as a release asset.

[Unreleased]: https://github.com/nipscernlab/yanc/compare/v10.0...HEAD
[v10.0]: https://github.com/nipscernlab/yanc/releases/tag/v10.0
[v9.2]: https://github.com/nipscernlab/yanc/releases/tag/v9.2
[v9.1]: https://github.com/nipscernlab/yanc/releases/tag/v9.1
[v9.0]: https://github.com/nipscernlab/yanc/releases/tag/v9.0
[v8.0]: https://github.com/nipscernlab/yanc/releases/tag/v8.0
[v7.1]: https://github.com/nipscernlab/yanc/releases/tag/v7.1
[v6.0]: https://github.com/nipscernlab/yanc/releases/tag/v6.0
[v5.7]: https://github.com/nipscernlab/yanc/releases/tag/v5.7
[v5.6]: https://github.com/nipscernlab/yanc/releases/tag/v5.6
[v5.5]: https://github.com/nipscernlab/yanc/releases/tag/v5.5
[v5.4]: https://github.com/nipscernlab/yanc/releases/tag/v5.4
[v5.3]: https://github.com/nipscernlab/yanc/releases/tag/v5.3
[v5.2]: https://github.com/nipscernlab/yanc/releases/tag/v5.2
[v5.1]: https://github.com/nipscernlab/yanc/releases/tag/v5.1
[v5.0]: https://github.com/nipscernlab/yanc/releases/tag/v5.0
[v4.4.1]: https://github.com/nipscernlab/yanc/releases/tag/v4.4.1
[v4.4]: https://github.com/nipscernlab/yanc/releases/tag/v4.4
[v4.3]: https://github.com/nipscernlab/yanc/releases/tag/v4.3
[v4.2]: https://github.com/nipscernlab/yanc/releases/tag/v4.2
[v4.1]: https://github.com/nipscernlab/yanc/releases/tag/v4.1
[v4]: https://github.com/nipscernlab/yanc/releases/tag/v4
[v3]: https://github.com/nipscernlab/yanc/releases/tag/v3
[v2]: https://github.com/nipscernlab/yanc/releases/tag/v2
[v1]: https://github.com/nipscernlab/yanc/releases/tag/v1
