# The counted step: `#CKSTEP` (#270)

GitHub issue #270, 2026-12-30. A design whose clock is 480 MHz wants a SAPHO
on that clock. The processor does not reach it: `sapho_all` with `#PIPELN 7`
closes at 104 MHz on the fastest Agilex 5 (`A5ED065AB32AE1VR0`, Quartus Prime
Pro 26.3, seed 1), its slowest path the divider's, 9.59 ns. This note records
how the processor lives on the fast clock at its own pace. A core whose logic
runs at 480 MHz is another design, still to be tried.

## 1. The circuit

`#CKSTEP n` gives every register of the core and of the memories one enable,
`ce`, up in the last clock of each step of `n`. A path that starts and ends
in those registers has `n` clocks. The program does not know: it is the same
instruction words, in the same order.

At the pins the two paces meet. Four small modules of `SAPHO/processor.sv` turn
one into the other, and they exist only with the directive:

| module | what it does |
|---|---|
| `step_fast` | the registers that run every clock: the count, a `#PRACA` pulse and a word of a stream that wait for the end of the step |
| `step_hold` | what comes in, loaded once a step, so that it is still while the core reads it; the reset, kept until a step takes it |
| `step_req` | the request of an input port, taken from the core two clocks before the end of the step |
| `step_out` | the output ports' word, address and pulse, registers loaded at the end of the step |

An input port answers in the clock of its request, as before, so the request
has to go out and the word come back before the step ends: the request leaves
in clock `n - 1` and the word is in a register for clock `n`. That is why `n`
starts at 3: with 2, the decoder would have no clock at all.

A `_sync` link read its partner's bit with no register. Now it has one, and
the word that comes with the bit: the protocol already bears the delay, since
the other links have two. The stream of a `_sync` link goes a word a clock
between two processors; into a stepped one it goes a word a step, and
`toma_vld` leaves as a pulse of one clock a word. Two stepped processors with
the same `n` keep up with each other at any phase.

## 2. The constraint

The paths have `n` clocks only if the timing analyser is told so. In October
the paused pipeline was refused a constraint of this kind ("a fit's Fmax must
stay the global truth, with no constraint file a user can leave out", Luciano,
2026-10-04, [pipeln-and-division.md](pipeln-and-division.md) section 2). Here
nobody can leave it out: asmcomp writes it inside `<name>.sv` (and leancomp
inside `<name>_lean.sv`, both from `Compilers/common/ck_step.c`), as an
`altera_attribute` with `SDC_STATEMENT`, with the clocks of the directive.
And where it is not read, the mistake is on the safe side: every path is
checked against one clock and the fit reports a processor that does not close.

What would be unsafe is a register of the core without the enable, whose path
the constraint would forgive wrongly. `Scripts/hw/lint.sh` refuses any clocked
block of the core, the ALU, the decoder or the memories that does not start
with `if (ce)`.

## 3. The dedicated circuit

`yanc --lean` takes the directive too. The circuit that has no processor
([lean-circuit.md](lean-circuit.md)) becomes a module of its own,
`<name>_lean_core`, with `ce` in each of its registers, memories and in its
copy of the ALU, between copies of the four modules above; outside,
`<name>_lean` keeps its name and its pins. A step of the circuit is a state of
its machine, so it does in fewer clocks what the processor does in more, at the
same `n`.

Three things in the schedule depend on the step:

- The word of an input port is in a register for the last clock of the step
  alone, so it goes straight into another register, and the arithmetic on it
  starts in the next state.
- The states share one arithmetic unit, and a fitter times the path from the
  operands of one state, through the slowest operation of the unit, to the jump
  of a third, a path no state takes. In the first circuit fitted at 480 MHz
  that path had an array read, a float addition and the choice of the next
  state, and was 0.96 ns too long. With the step, every operation of the unit
  counts as the slowest one the program uses, and the test of a jump counts as
  an operation.
- `--chain` is 5 when it is not given, 6 without the step. A float operation
  then has nothing before it nor after it in its state.

A program without `#CKSTEP` gets the circuit it had. The new states cost
clocks: 1.5% in the program of the fit below, 9% in an earlier and longer
version of it.

## 4. What was checked

- `Scripts/hw/tb_ckstep.sh`: a processor with a port of each kind read and
  written by word and by burst, a `_sync` link each way, `#PRACA` and
  `#TOAQUI`, against logic that runs every clock, with noise on `in` and on
  `cade_dado` outside the clocks that count and one clock of `rst` and `itr`.
  At 1, 3, 4, 5, 8 and 16 clocks a step every word is right. The dedicated
  circuit of the same program, with the rounds in a loop instead of `#PRACA`,
  goes through the same bench at the same steps; the script also refuses a
  clocked block of it that has no enable.
- The dedicated circuits of the programs of `Scripts/lean/regress_list.txt` at
  3 and 5 give the processor's words, and `Scripts/lean/lean_linkb.sh` with the
  three programs at 3 and at 5 gives the same words in the 8 mixes of
  processors and circuits.
- `sapho_all` at 5 gives, on its two ports and two links, the words it gives
  at 1; `cmm_pipe4`, `cmm_exp`, `cmm_pow` and `cmm_return` at 3 and 5 too.
- The waveform: `cmm_ckstep` is `cmm_pipe2` with the step, and
  `Scripts/wave_map.py` holds its tracks and mirrors to the program as it
  does any other's. One thing moved: the word of an `OUT` is on the port
  `n + 1` clocks after the instruction, not one, since it leaves by the
  register of `step_out`.
- `Scripts/iss/sapho_iss.c` and `yanc --single` give `cmm_ckstep` the same
  words.
- **The fit.** `sapho_all` with `#CKSTEP 5` and `#PIPELN 7` closes at the
  480 MHz asked, on the `A5ED065AB32AE1VR0` (the fastest speed grade), Quartus
  Prime Pro 26.3, seed 1: Fmax 473.04 MHz, 2,665 ALMs, 1,223 registers, 3
  M20K, 3 DSP; without the step, 2,673 ALMs and 104.26 MHz. The worst path is
  the divider's, 0.158 ns too long for the five clocks it has; the enable's,
  one clock long, has 0.447 ns to spare. Quartus read the constraint from
  `sapho_all.v`. No minimum pulse width fails, memories included. The fit
  before it closed with 0.002 ns (480.08 MHz), on a Verilog where the last-word
  bit of a block did not reach a link that is not `_sync` (a wire that was
  missing, found in simulation): with the divider, five clocks are at the
  limit. A program that divides at 480 MHz is safer with `#CKSTEP 6`, which was
  not fitted.
- **The fit of the dedicated circuit**, same device, clock, Quartus and seed,
  `#CKSTEP 5`. `proc_sim` closes with 0.642 ns to spare: 599 ALMs, 397
  registers, 1 M20K, 1 DSP. A program of 204 instructions with 20-bit floats
  (13 + 6), a burst link and no division closes with 0.608 ns: 1,070 ALMs, 387
  registers, 3 M20K, 1 DSP. Its processor (`#PIPELN 7`, `#FROUND 2`), fitted
  by the program's authors with memories in LUTs, has 986 to 992 ALMs, no M20K,
  1 DSP and 0.853 to 0.944 ns to spare in three seeds. The circuit takes
  21,175 clocks where the processor takes 78,015.
- **Not checked:** other seeds of the fits made here, and the slower speed grades, where the logic
  needs more clocks a step and a memory in LUTs may not take a 480 MHz clock.
- Without the directive, Yosys builds `sapho_all` with the cells it built
  before, the same number of each type (28,325).
