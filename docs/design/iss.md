# The instruction-set simulator and the random differential test (#32)

The goldens hold what one example happens to exercise, and a golden blessed
with a wrong result holds it as firmly as a right one. The ALU already has a
check that does not depend on any golden: `Scripts/hw/tb_ula.v` drives every
operation and compares the result with a reference derived from what the
operation means. Issue #32 asked for the same for the rest of the processor:
the decoder, the jumps, the calls, the stacks, the memory, the I/O and the
interrupt.

## What was built

Three pieces, in `Scripts/iss/`:

- **`sapho_iss.c`, the instruction-set simulator.** It runs the program
  asmcomp built, from the two memory images and the parameters of the
  generated top (`<proc>.sv`), and prints one line per event, cycle by cycle:
  the instruction address fetched (`F`), every data-memory write (`W`),
  input read (`I`) and output (`O`), and the depth of the data stack (`D`)
  and of the instruction stack (`R`) when it changes.
- **`tb_iss.v`, the RTL side.** A testbench that runs the generated processor
  and prints the same lines from the top's simulation wires (`pc_sim_val`,
  `mem_wr`, `mem_addr_wr`), its I/O and the stacks' counters (`fl_cnt`). Both sides read the input ports from
  the same function of the read count and the port, so a program can read
  any number of words.
- **`rand_asm.py`, the generator.** A seed fixes a whole program: the format
  (32/23/8, 23/16/6 or 16/10/5), `#FROUND`, `#NUGAIN`, the data-stack depth
  (10 words, or 32, where the stack reads its top from a register, #170), and
  a main program of straight-line runs, ifs, if/elses, counted loops, calls
  and divisions, with up to four subroutines.

`iss_diff.sh` puts them together: for each seed it writes the program,
builds it with `yanc`, runs it on the ISS and under Icarus (with `-V`, under
Verilator as well), and compares each RTL trace with the ISS's line by line. Half the seeds are `#ITRAD` programs, run with the
interrupt pin raised in one or two cycles the seed picks; every other one of
those aims its first pulse at a cycle with `INC` in decode or, if there is
none, at one where the data stack holds words, where a pulse shows the most. `iss_mutants.sh`
checks the check: it breaks a copy of `SAPHO/` in one place at a time and
expects `iss_diff.sh` to fail.

## Decisions

**The ISS is written from the instruction table, not from the Verilog.**
What each instruction does comes from the columns of
`Compilers/common/isa.tsv` (accumulator, stack, operand, flow, I/O). What the
ALU computes is the meaning `tb_ula.v` checks the ALU against, its `ref_*`
functions ported to C. Nothing is copied from `instr_dec.sv` or `core.sv`, so a
decoder row or a core that does something else shows up as a difference.
This is also what the table's header asked for: its effect columns were "a
careful reading, not a measurement" until something ran them.

**The comparison is cycle by cycle, not only of the results.** The processor
runs one instruction a cycle, so the ISS can follow its timing: the jump
decided in decode, with no slot after it; the word at address 0 fetched on
the reset edges and run in cycle 0; `OUT` seen a cycle after its decode
(io_ctrl registers it); the write of `INC` a cycle after its decode (#203);
`QUO`, `REM` and `F_QUO` reading the division started STG-1 cycles before
(#113). Comparing the fetch address of every cycle catches a wrong jump at
once, where the results alone would show it many cycles later or not at all.

**What a program does not show, the trace does.** A word left on a stack,
or a stack not emptied by an interrupt, changes nothing a balanced program
reads; so the stacks' depths are in the trace. A result left in the
accumulator at the end of a block is lost to the load that starts the next
one; so the generator stores it there, most of the time.

**The interrupt as core.sv gives it.** In the cycle the pin is high, the
instruction in decode runs, the fetch goes to `ITRADD` and both stacks empty,
with the push or pop of that instruction (#188); an `INC` in decode loses its
write. The ISS does the same, and the generator starts the main program with
a load, so a restart never reads an accumulator the restart left.

**Only where the processor is defined.** The generator types every value, int
or float, and an operation only takes the type it is for, so a float at
`#FROUND` 1 or 2 is always normalized or the canonical zero, the set
`tb_ula.v` checks. An `F_DIV` at `#FROUND` 0 divides by a normalized
constant. Array indices stay inside the arrays, the stacks inside their
depths, and every block leaves the data stack as it found it, so the two
paths of an if meet with the same stack. Each division is written as the
compilers write it, the division, its slots and the read, with random single
instructions in the slots. Where a program breaks one of these, the ISS stops
with an error (a stack overflow, an address past the memory, a read with no
division before it) instead of guessing.

**The simulator is built by the test, not by the Makefile.** It is a test
harness, like cmmcomp's unit test in `Scripts/regress.sh`: `iss_diff.sh`
compiles it with gcc, and it does not ship.

## What was measured (2026-11-23)

- Seeds 1 to 40, the ones `Scripts/regress.sh` runs: all 40 the same on the
  ISS and the RTL, 1 min 42 s for the 40 (a Windows 11 laptop, Icarus under
  MSYS2). Those programs run 297 to 1053 cycles without the interrupt.
- The first 60 seeds use every mnemonic of `isa.tsv` but `TOM` and `CAD`,
  and every format with every `#FROUND` level.
- `iss_mutants.sh`, 13 mutants, 12 seeds each, before the stack depths, the
  stored results and the aimed pulses: 10 caught, 3 survived. "The
  interrupt keeps the data stack" and "the interrupt keeps the INC write"
  changed nothing the trace had (a word left on the stack, never read; a
  pulse that never fell on an INC); "F_SU1 runs as F_SU2" changed results
  the next load threw away. After the three changes above, the three are
  caught: the first two by seed 2 from cycle 65 (its pulse at cycle 64, on
  an INC), the third by seed 4 from cycle 356. The whole battery again
  after the changes: 13 caught, none survived, each by seed 1, 2 or 4.

## Verilator (#223, 2026-12-08)

`iss_diff.sh -V` runs each seed under Verilator as well (`--binary --timing`,
`tb_iss.v` with `+define+YANC_TRACE`), and the regression runs seeds 1 to 8
that way after the 40 under Icarus. The link failure of the first try was
MSYS2's libstdc++ (gcc 16) without the `std::string` move constructor
Verilator's code needs; `-D_GLIBCXX_ASSERTIONS` as `-CFLAGS`, which
`Scripts/env.sh` already sets for every Verilator call (#117), makes the
compiler instantiate it. Seeds 1 to 12 give the same trace on the ISS, Icarus
and Verilator, about 10 seconds a seed under Verilator (its build).

## `TOM` and `CAD` (#222, 2026-12-14)

**A partner modelled on both sides, not a second program.** `TOM k` waits
until the processor on the other end of link k takes the word, and `CAD k`
until it offers one, so the test needs that other end. A second random
program would need its own ISS run in lockstep and its own RTL beside the
first; a model is enough, because what is under test is my side of the link.
The ISS (`sapho_iss.c`, its links section) and `tb_iss.v` model the same
partner on my clock: on a `TOM` link, once it sees my T differ from its C,
it waits some cycles, reads `toma_dado` and flips its C; on a `CAD` link,
once it sees my C equal to its T, it waits some cycles, puts the next word on
`cade_dado` and flips its T. The cycles (none a quarter of the time, 1 to 6
otherwise) and the words are a hash of the transfer's count, the link and a
salt, which `iss_diff.sh` sets to the seed (`-l` on the ISS, `+LS` on the
testbench). The partner never waits on anything but my side, so a program
cannot deadlock.

**My side as `core.sv` builds it.** The ISS keeps, per link, T and the
"offered" bit of a `TOM`, C of a `CAD`, and the two flip-flops that bring the
partner's bit onto my clock, which an `#LKSYNC` link does without. `TOM k`
offers the accumulator and jumps to itself until the partner's C, as I see
it, equals T; `CAD k` jumps to itself until the partner's T, as I see it,
differs from C, and every cycle it runs loads the word on the link into the
accumulator. The trace gets one line more, `<cycle> T <link> <word>`, the word
the partner of a `TOM` link takes, so a wrong `toma_dado` shows; the fetch
addresses show every cycle of a wait.

**A partner from a file, for a program that talks to a circuit.** F43 (the
online Wiener filter on SAPHO) has the processor talk over links to a circuit,
not to another SAPHO, and wants the ISS to stand in for that circuit from a
file its Python model writes (Luciano, 2026-12-14, the issue widened then).
`sapho_iss -p <file>` and `tb_iss.v +P=<file>` read the same file, tokens
separated by blanks or new lines:

| Token | Meaning |
|---|---|
| `tom K LAT` | the partner takes each word offered on TOM link K, LAT cycles after it sees it (0: in that cycle) |
| `cad K` | it offers on CAD link K always (its T is the inverse of my C): the word of the last record or answer, 0 before the first |
| `trig K` | each word taken on TOM link K loads the next record |
| `ask K` | each word taken on TOM link K looks up the answers |
| `rec` | starts a record; the first is record 0 |
| `set J W` | in the record, CAD link J offers W (hexadecimal) |
| `ans K I J W` | a word I taken on link K makes CAD link J offer W (I and W hexadecimal) |

A record or an answer changes the words at the end of the cycle in which the
word is taken. A trigger with no record left keeps the words, with a warning.
A `TOM` or `CAD` on a link the file does not serve would wait for ever: the
ISS stops there and names the instruction, the link and the cycle. The trace
is the log F43 asked for: every word a partner takes (`T`, with its cycle and
link), every output (`O`) and every data-memory write (`W`). The ISS takes up
to 64 links; `tb_iss.v` connects links 0 to 2, enough for the generator.

Measured on the ISS, with a two-line program (`TOM 0`, then `CAD 1` three
times with a `SET` between) and a partner that takes with no latency: on a
plain link `TOM` waits 4 cycles after it offers (the two flip-flops and the
partner's cycle) and goes on in the fifth; a `CAD` read again on a plain link
gives the same word but waits 1 cycle, until my flipped C has come back
through the synchronizer as the partner's T; on an `#LKSYNC` link it does not
wait.

**The generator.** `rand_asm.py --link` draws, from a random stream of its
own, which of links 0 to 2 have `TOM` and which `CAD` (at least one of each)
and which are `#LKSYNC`, uses each once after the variables are set (so the
top has it), and writes blocks of one to three `TOM k` / `CAD k` among the
others. A `CAD`'s word is an int: the partner offers any word, which is not a
float the processor defines. A division's slots never take one, as they take
no jump. Without `--link` a seed writes the same program as before (checked:
seeds 1 to 40, with and without `--itr`, byte for byte). `iss_diff.sh` gives
`--link` to the seeds 3, 7, 11 and on, one in four, and `#ITRAD` to the even
ones as before; the two never go together, because an interrupt while a `TOM`
waits loses a word (#188). Half of those seeds, 7, 15, 23 and on, talk to a
partner file that `rand_asm.py --partner` writes: every `TOM` link takes after
0 to 5 cycles, the first is the trigger of 40 records for the `CAD` links, and
the second, when there is one, asks: a `TOM` on it offers 0 to 4, and 0 to 3
have answers.

**What was measured.** The ten link seeds of 1 to 40, five of them with a
partner file, give the same trace on the ISS and under Icarus; seeds 3, 7 and
39 under Verilator too. In seed 39, words of the records and of the answers
reach the data memory. Among them are `TOM` and `CAD` on one
link and on several, synchronized and `#LKSYNC` links of both kinds, both
kinds on the same link, and a program whose only `TOM` link is `#LKSYNC`
(seed 23), where `toma_dado` is the ALU's output and not a register. Seed 3
hands over 6 words and seed 11 17. Four mutants of the link logic of
`core.sv`, now in `iss_mutants.sh`, were each caught by seed 3: `TOM` going on
before the partner takes the word (from cycle 60), `TOM` or `CAD` seeing the
partner through one flip-flop (from cycles 67 and 352), and `CAD` going on
with no word offered (from cycle 348).

## A program on its files (#226, 2026-12-20)

The ISS was built to be compared with the RTL, so its input ports read a
function of the read count and its trace is the output. Issue #226 asked
for a model that predicts a program's `output_N.txt` from its
`input_N.txt`; the float of the ISS was already that model, and what was
missing was the files. `sapho_iss -d <folder>` now runs a program as the
testbench asmcomp writes (`hdl.c`) runs it:

- `INN` on port N, and each word a `BIN` asks of it (#260), reads the next
  integer of `input_N.txt`; past its end, or with no file, the port keeps
  its last word, 0 before the first, as the testbench's `in_N` does when
  its `$fscanf` fails;
- each word an `OUT` or a `BOT` puts out goes to `output_N.txt` in signed
  decimal, and a port the program writes has its file even when the run
  never writes it, as in the testbench;
- the partner of `CAD` link k offers the next integer of `cade_k.txt` as
  soon as the last word is taken, and the partner of `TOM` link k takes
  each word at once and writes it to `toma_k.txt`, which is what the
  testbench's partners do; a `CAD` that waits after the file ends stops the
  run with status 3, where the testbench waits until its time is up;
- the link bursts, `TMB` and `CDB` (#262), run only this way (2026-12-30):
  the same partners take the stream's words, one a clock, and offer a `CDB`
  a word per handshake; the seeded partner and `tb_iss.v` do not know them;
- the run lasts what the testbench beside the `.sv` lasts. It runs N clocks
  in ten slices of N/10 periods; a word an `OUT` puts out in cycle N-3 or
  before reaches `output_N.txt`, one of cycle N-2 does not. This was
  measured, not derived: on the 31 C± tests that never halt, the last word
  in the golden and the first one past it bound the end to exactly that
  cycle. The testbench also stops at the halt, and so does the run.

A program with no float instruction keeps the default `NBMANT` and
`NBEXPO` whatever its `NUBITS` (`cmm_nofloat`, `sapho_min`); the ISS used to
refuse those, and now refuses the mismatch only when a float instruction is
there to use it.

`Scripts/iss/iss_files.sh`, in the regression under `--no-sim` too, runs
every program the CMM and CPP phases built this way and requires the
simulation's goldens: 109 C± tests (`golden_sim/`) and 117 C++ tests
(`golden.txt`, and `golden_toma_k.txt` for the links), 226 programs in about
a minute and a quarter on the lab machine. Left out: DTW and LINK, several
processors on a top of their own, and ResetCheck, whose golden comes from a
testbench that pulses the reset. The six C++ tests that run under the
Verilator harness get their `testN.in` as `input_0.txt` and are compared on
the lines the harness keeps.

Two mutants of the new code were each caught: every input file read one
word late (18 tests differ) and the run one cycle longer (5 tests differ).

Not done: the ISS stays a file of `Scripts/`, built with gcc, not a tool of
`bin/` and of the release. Shipping it there would need its messages in
English and in Portuguese, as every message a user sees.

## Found on the way

asmcomp drops a line whose mnemonic it does not know, without an error or a
warning. An early version of the generator wrote `P_XPO_M`, which the
instruction set does not have; the program assembled, the line was missing
from `trad_opcode.txt`, and "the processor is good to go". The generator now
checks every mnemonic it writes against `isa.tsv`. asmcomp itself is not
changed here.

## Not done

- **An interrupt during a `TOM` or `CAD` wait.** The ISS leaves the links as
  they are, as `core.sv` does, but the generator never writes `#ITRAD` and
  links together (#188), so that path is not compared.
- **What the processor leaves undefined:** a stack past its depth, an
  address past the memory, a float that is not normalized at `#FROUND` 1 or
  2, an `F_DIV` at level 0 by a divisor that is not normalized. These are
  avoided, not checked.
