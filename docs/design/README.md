# Design notes

The record behind each feature: the problem, the options weighed, what was
decided and why, what was measured, what is still open. They are written
for whoever develops YANC; the user-facing text is the manual
([../index.md](../index.md)). Each note marks what is a fact (read in the
code), what was measured and what was deduced, and most end with a section
"For the documentation" listing what the manual has to say.

## Rules for `SAPHO/`

- **Pay only for what you use.** Every block exists only when an opcode of
  the program needs it: a `generate` on the opcode parameters, never left
  to the synthesiser to prune (measured: it does not, precision review 2026-09-15).
- **No mux input at don't care (Luciano, 2026-10-16).** Every multiplexer
  is guided by the opcode parameters: each input is a term or a row inside
  the `generate` (or guard) of the operation that uses it, and what is not
  generated is a constant 0. No `x` default, no `x` arm, no `x` on an
  absent operator's output. An unused `x` input still costs logic (Yosys:
  +21 % in a float `ula_mux`, pipeln-and-division.md 4.3).

| note | about |
|---|---|
| [cli-v7.1.md](cli-v7.1.md) | the v7.1 command line, the `yanc` driver and the output folder, against v6.0 |
| [toma-and-cade.md](toma-and-cade.md) | two SAPHOs passing a value: the protocol, the single-link design (v7.0, superseded in part) |
| [toma-and-cade-links.md](toma-and-cade-links.md) | several links per processor: chains, fan-out, fan-in, two clocks; the word from a register on every link (#7) |
| [myfifo.md](myfifo.md) | `myFIFO` fixed, the two-clock `myDCFIFO` |
| [cpp-iostream.md](cpp-iostream.md) | `<iostream>`, `<cstdio>`, `<cstring>` for CPPComp on the keyboard and the screen, and the overload rules they needed (v9.1) |
| [fround1-subtraction.md](fround1-subtraction.md) | `#FROUND 1`: its subtraction is not the exact truncation the manual promised; the fix tried, its cost and accuracy measured, and why the hardware stays (2026-10-22) |
| [vga-text.md](vga-text.md) | `myVGAText`: a VGA text screen written with `toma`, the decisions and what was measured (v9.1; the five modes and the history, #232) |
| [adv7513-text.md](adv7513-text.md) | `myADV7513Text`: the text screen through an ADV7513 HDMI transmitter, the eleven I2C writes, the DE10-Nano example (2026-11-05, not yet on the board) |
| [ps2-keyboard.md](ps2-keyboard.md) | `myKeyPS2`: a PS/2 keyboard read with `cade_sync`, the decisions and what was measured (v9.0) |
| [ip-protection.md](ip-protection.md) | handing SAPHO to Quartus or Vivado without showing its source: IEEE 1735, vendor schemes, a service (notes, parked until a partnership) |
| [burst.md](burst.md) | a whole array through a port, one word per clock, stopping while the FIFO is full (design; the first step, `BOT` from the data memory, implemented 2026-12-17, #242; the burst in, `BIN`, on the same controller, 2026-12-25, #260; the link bursts, `TMB` and `CDB`, 2026-12-25, #262) |
| [array-unit.md](array-unit.md) | a dual-port memory for arrays, a controller and a MAC (`DOT`): decisions, a prototype measured (parked 2026-10-26, its controller taken up 2026-12-17) |
| [dirac-expressions.md](dirac-expressions.md) | the Dirac notation as expressions with shapes, computed in loops, and loops with pointers and `RPT`: decisions, the parser, the loops in software measured (step b, 2026-10-30) and a prototype with pointers |
| [asm-names.md](asm-names.md) | user names that collide in the assembly |
| [unread-variables.md](unread-variables.md) | a variable written and never read leaves the program; `#WAVE` keeps it for the waveform (2026-11-01) |
| [local-arrays.md](local-arrays.md) | `static` and `const` for arrays, and the local arrays of functions that never run at the same time in one area, `__ovl` (#234, 2026-12-16) |
| [inc-in-place.md](inc-in-place.md) | `INC k`, k = k + 1 in one word on the ADD's adder, its write a cycle late: the rule after it, the cycles and the fits measured (2026-11-12) |
| [pipeln-and-division.md](pipeln-and-division.md) | the slow dividers: the pipeline tried and dropped, the register cuts kept (5 and 4 stages since 2026-10-16, section 4.4) |
| [pipeline.md](pipeline.md) | `#PIPELN`: a deeper pipeline where the program's time goes down, the cuts measured on F43's EMB_2 and why option 1 is a short test per producer (#237, 2026-12-17) |
| [counted-step.md](counted-step.md) | `#CKSTEP`: the processor on a clock faster than its logic, one step every N clocks (#270, 2026-12-30) |
| [lean-circuit.md](lean-circuit.md) | `leancomp`: a circuit with no processor that does on the ports what the program does, generated from the processor; the hand-made experiment measured, the decisions, what is open (#266, 2026-12-28) |
| [vhdl.md](vhdl.md) | `vhdlcomp`: the one file of `--single` and `--lean` in VHDL; why a translator of our own, what differs between the two languages, the check (#275, 2026-12-30) |
| [iss.md](iss.md) | an instruction-set simulator written from the instruction table, and random programs run on it and on the RTL, compared cycle by cycle (#32, 2026-11-23) |
| [normalisation-survey.md](normalisation-survey.md) | the known ways to normalise a float on an FPGA: eight built, two fitted, none faster; finished, `pnorm` kept |
| [fadd-survey.md](fadd-survey.md) | the known ways to align the exponents and add; the add as a separate circuit built, not fitted; finished, `pnorm` kept |
| [precision-and-width-review.md](precision-and-width-review.md) | the float and word-width review (2026-09): the evidence behind TODO items 1 to 9 |
| [hdl-architecture-audit.md](hdl-architecture-audit.md) | the HDL audit: the evidence behind issues #32 to #35 |
