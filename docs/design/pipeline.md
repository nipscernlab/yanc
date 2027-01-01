# A deeper pipeline where the program's time goes down: `#PIPELN` (#237, #240)

GitHub issues #237 and #240, 2026-12-16 and 17. SAPHO's clock is set by its
slowest path. This note records the cuts tried on that path, what each one
measured, and why `#PIPELN` has the options it has.

The directive was called `#PIPE` until 2026-12-17, when it took the six
letters most directives have (Luciano). The same name was used in October for
a different design, the paused pipeline built and dropped in
[pipeln-and-division.md](pipeln-and-division.md) section 2; nothing of that
design is in this one.

## 1. The criterion and the requirements

**The criterion** (Luciano, 2026-12-16): a cut is worth it when the program's
time, clock period times cycles, goes down. The dividers' cuts (#113) are the
model: a division takes five words instead of one, but the whole processor's
clock more than doubled.

**The requirements** (Luciano, 2026-12-17):

1. a slot a cut costs is filled with a useful instruction whenever one can
   move there, a `NOP` only otherwise;
2. pay only for what you use: each cut is built only when the program has the
   instruction that needs it;
3. the waveform unbroken: the source-line and instruction tracks and every
   variable's mirror stay right.

And (Luciano, 2026-12-17) the cuts are an option, a directive like `#FROUND`;
and each cut is an option of its own, not a level that brings the ones below
it (Luciano, 2026-12-17, #240): a float program that needs the normaliser cut
should not pay the multiplier's slot in its integer loops. `#PIPELN n` adds up
1 (the short jump test and read index, section 4), 2 (the two-cycle integer
multiplier, section 5) and 4 (the two-cycle normaliser, section 6).

## 2. Where the time goes

The core runs two overlapping stages: in the cycle the ALU executes
instruction i, its result already feeds the accumulator, the data memory
write of the `SET` of i+1, the data stack push, the `LDI` address and the
`JIZ` decision of i+1, and through it the PC (`pipeln-and-division.md`).
Measured on the EMB_2 program of F43 (the work arrays local, integer only;
Cyclone V 5CSEMA5F31C6, Quartus Lite 23.1, virtual pins, `Scripts/hw/fmax.sh`
with virtual pins added), the worst path, 13.6 ns (66.8 MHz):

| block | ns | share |
|---|---|---|
| data memory read and operand select | 2.9 | 22 % |
| integer multiplier (`MLT`, a DSP block) | 5.6 | 41 % |
| ALU output mux | 1.2 | 9 % |
| the `JIZ` test, the OR of the word | 1.4 | 10 % |
| the next instruction's address | 2.4 | 18 % |

## 3. The cuts, measured

Each variant a modified copy of `SAPHO/` (outside the repository), timed on
the same program; Fmax in MHz, three seeds where three are given.

| variant | Fmax | ALMs after fit | ALMs, synthesis |
|---|---|---|---|
| base | 66.8, 65.7, 68.0 | 1 500 | 1 489 |
| `JIZ` tests the registered acc (cut 1) | 84.5 | 1 493 | 1 440 |
| and the `LDI` index from the registered acc (cut 2a) | 90.6, 86.5, 90.6 | 1 618 | 1 429 |
| and every write a cycle late (cut 2b) | 92.3 | 1 729 | 1 427 |
| and the multiplier's operands registered (cut 5) | 120.2, 119.0, 112.4 | 1 700 | 1 426 |
| `quick`: `JIZ` and `LDI` read the ALU without the multiplier | 75.9, 76.7, 77.2 | 1 633 | |
| `quick` with cuts 2b and 5 | 76.9, 78.0, 78.7 | 1 451 | |
| `flag`: a short test per producer (below) | 85.6, 88.3 | 1 609 | |

The cuts take no logic: synthesis shrinks a little with each one. The ALMs
added after the fit are the fitter duplicating logic to chase the 10 ns asked
of it.

**The cycles.** Counted on the ISS (`Scripts/iss/sapho_iss.c`) running the
weights computation of EMB_2 with the partner file of session F43 (13.3 M
cycles of work): with the registered acc, a `JIZ` right after an instruction
that writes the acc is 3.9 % of the cycles, an `LDI` 1.1 %, a read of a word
written the cycle before 0.003 %, an `MLT` 2.8 %.

**On `sapho_all`.** EMB_2 builds only some of the processor; `sapho_all`
(Compilers/CMMComp/Tests) uses every instruction, so every unit is built.
Timed with the real `#PIPELN` (section 7), same device and flow:

| `#PIPELN` | seed 1 | seed 2 | seed 3 | ALMs after fit |
|---|---|---|---|---|
| 0 | 39.07 | 39.15 | 38.55 | 2 634 to 2 643 |
| 1 | 37.38 | 39.01 | 39.79 | 2 623 to 2 631 |
| 3 | 37.84 | 38.96 | 38.57 | 2 635 to 2 640 |
| 7 | 41.56 | 41.15 | 40.58 | 2 562 to 2 571 |

Options 1 and 2 do not change the clock: the means differ by less than the
spread between seeds. The worst path without `#PIPELN` (seed 1), 23.4 ns, is
data memory -> float denormaliser (7.4 ns) -> float adder (3.4 ns) ->
normaliser (9.2 ns) -> ALU output mux -> acc (the same with options 1 and 2),
and neither cut is on it. Options 1 and 2 raise the clock only of a processor
whose slowest path is the jump, the read index or the integer multiplier; one
with float operations is held by the normaliser first (section 6). With
option 4 too (`#PIPELN 7`, #240) the clock rises 5.6 %, and the worst path, in
all three seeds and in the 3 000 worst, becomes the first stage of the divider
`sapho_all` shares between DIV and F_DIV (memory -> `div_array`, 21.9 ns):
`sapho_all` has every unit, and its divider is the next limit.

## 4. Why option 1 is a short test and not the registered acc

With the registered acc the instruction right before a `JIZ` must not write
the acc. In an accumulator machine almost no instruction can move there
(it must neither read nor write the acc), so requirement 1 cannot be met by
filling: the slot is a `NOP` (1 886 of them over the regression's programs).
Reading the ALU without the multiplier (`quick`) costs no cycle but leaves the
shifter, the 32-bit mux and the OR on the jump's path (+15 %).

What the EMB_2 run shows instead: every `JIZ` follows `LES`, `GRE`, `EQU` or
`LOD`, every `LDI` follows `ADD`, `LOD` or `P_LOD`, none follows an `MLT`. So
the jump reads a short signal of its producer: a load gives the OR of its
operand (`in1`), a compare its one bit; an `LDI` index comes from a load's
operand or from the adder. Any other producer goes through the registered
acc, after a `NOP`. On EMB_2 that is +28 % with no cycle added, and 278 `NOP`s
over the regression's programs.

## 5. The multiplier (option 2)

The operands are registered at the multiplier's input. In the `MLT`'s own
cycle the ALU keeps the acc; in the next cycle, the slot, the ALU gives the
product whatever instruction is there. The slot can take the instruction
right before the `MLT` when that stores the acc and writes nothing the `MLT`
reads (`SET`, `SET_V`, `PSH`): they write the ALU output of the cycle
before their own, and in the `MLT`'s cycle that is still the acc they read,
the same trick as the division's first slot (#113). Not an `OUT`: it puts
out the acc after its own cycle, which in the slot is already the product
(#237 let it in; the regression at `#PIPELN 4` and 7 found it, #240). On
EMB_2 a quarter of the `MLT`s have a `SET` there; the rest get a `NOP`
(2.1 % of the cycles instead of 2.8 %). A `JIZ` or `LDI` right after the slot
gets a `NOP` too: the product reaches the registered acc a cycle later.

## 6. The normaliser (option 4, #240)

The worst path of a float processor runs memory -> denormaliser -> adder ->
normaliser -> acc (section 3). Option 4 puts a register at the normaliser's
input (`norm_mux`), where it cuts that path most evenly: memory, denormaliser
and adder before it (about 14 ns in the timing above), the normaliser, the
output mux and the acc after it (about 12 ns). An instruction whose ALU
operation goes through the normaliser (ops 3, 5, 7, 25, 26, 47, 48: `F_ADD`,
`F_SU1`, `F_SU2`, `F_MLT`, `F_QUO`, `I2F`, `I2F_M`, `F_INN` and their stack
and array forms; not `F_ROT`, #159) keeps the acc in its own cycle, and the
next cycle, a slot, gives its result: the scheme of the multiplier, and the
same pass fills or pads the slot. A `PSH` never moves past an
instruction that pops or pushes the data stack, nothing moves into `F_QUO`'s
slot (the instruction before it is in its division's window, #113), and
nothing moves into the
slot of an input (`F_INN`, `PF_INN`): in its own cycle the ALU gives back its
second operand, which for them is the input port, not the acc (#240, found
by `proc_rls`). Without
option 1 the jump and the read index take the mux's fast output, which
leaves the slot's result out, so the normaliser does not reach the PC; the
`NOP` after a slot that a reader follows gives them the value.

**The cycles** (ISS). The weights computation of F43's EMB_2 in float, with
no float divider (the division in software, as F43 chose on 2026-12-17):
490 463 cycles without `#PIPELN`, 564 559 with `#PIPELN 4` (15.1 % more), the
outputs, the links' words and every memory write the same and in the same
order. The program grows by its `NOP`s: 1 018 to 1 095 instructions in the
version that runs in F43's system, past the 1 024 words of one M20K.

**The clock.** That version of EMB_2 (the processor alone, Cyclone V
5CSEMA5F31C6, Quartus Lite 23.1, virtual pins, two seeds):

| `#PIPELN` | seed 1 | seed 2 | ALMs after fit | worst path |
|---|---|---|---|---|
| 0 | 54.41 | 52.97 | 1 997 to 2 008 | memory -> denormaliser -> adder -> normaliser -> acc, 23.0 ns |
| 4 | 67.26 | 69.34 | 1 872 to 1 876 | memory -> integer multiplier -> mux -> jump test -> PC, 19.4 ns |
| 5 | 76.72 | 80.50 | 1 834 to 1 837 | memory -> integer multiplier -> mux -> acc, 17.6 ns |

With option 4 the clock rises 27 %, with options 1 and 4 (`#PIPELN 5`) 46 %;
option 1 costs this program no cycle and no instruction, so its weights
computation takes 15 % more cycles at either, and the integer capture and
wait, which take most of its time, none. The next path is the integer
multiplier, which option 2 cuts at the cost of a slot after each `MLT` in
those integer loops. The logic shrinks a little at each step.

**The rounding monitor.** The waveform's `delta_int` and `delta_float`
(`ula.sv`, simulation only) compare the ALU's output with the operation's
inputs. With a slot they check the result in the slot's cycle against the
inputs and the operation of the cycle before, and show 0 in the operation's
own cycle; before #240 they compared the `MLT`'s own cycle with option 2 and
showed errors that were not there. On `cmm_cexp`, the values they show with
`#PIPELN 4` are the same as without it, in the same order.

**A slot moved twice.** The float program of F43 found a defect in the slot
pass (and in option 2, merged with #237): `SET m; F_MLT c; F_SU2 d` moved
`SET m` into the `F_MLT`'s slot and then, as the instruction right before
`F_SU2`, again into its slot, which left the `F_MLT` with none. An
instruction already in a slot no longer moves; `cmm_pipe2` and `cmm_pipe4`
have the case.

## 7. The directive

`#PIPELN n` (C±), `#pragma yanc pipeln n` (C++); 0 without it.

- **The compilers** pass it to the `.asm`; cmmcomp and cppcomp refuse a sum
  past 7.
- **The passes** read the options from the `.asm` line itself.
  `asm_mltslot` (options 2 and 4) puts the slots: the compilers run it last
  in `asm_passes`, and asmcomp only on its work copy of an `.asm` written by
  hand, because a second run would take its own `NOP`s for new slots (the
  review of #242 found asmcomp padding the same `.asm` again on each run).
  Then asmcomp's `asm_normnop` puts the `NOP` before a reader after a
  producer with no short test (option 1; without it, it does what it did,
  the float normaliser's rule); a `NOP` it put there makes the operand
  ready, so a second run adds none. It writes `.PIPELN(n)` into the
  generated top only when n is not 0, so a program without the directive
  gives the same files as before.
- **`SAPHO/`**: `PIPELN` goes from `processor` to `core` and `ula`; each option
  is a `generate` on its bit, the multiplier's also on the program having
  `MLT`, the normaliser's on its having a normalised operation.
- **The ISS** models options 2 and 4 (the result a cycle later); option 1
  changes no instruction's meaning.
- **The waveform**: an inserted `NOP` takes the source line of the
  instruction it waits for; `wave_map.py` takes an instruction moved into a
  slot as part of the statement before, as it does for the division's slot.

## 8. Checked

- Every C± test of the regression with `#PIPELN` 1 and 3 (#237), and 4 and 7
  (#240), put into its `.asm`, simulated on `SAPHO/`, outputs against its
  golden, and `wave_map.py` on its tables and its simulated waveform.
- `cmm_pipe1` and `cmm_pipe2`: one program through every case of options 1
  and 2, one option each (a `JIZ` after a compare, a load, an `AND`, an
  `MLT`; an `LDI` after an `ADD`, a `SHR`, an `MLT`; a filled slot; an
  `S_MLT`; a float compare; a `SET` before two `MLT`s); `cmm_pipe4`, option 4
  (every normalised operation, a division, a compare and an indexed read
  after one, a filled slot, a `SET` before two of them, a function that
  returns right after its `F_ADD`, a rounding to int); outputs worked out in
  the headers, equal on the RTL and on the ISS.
- `pipe_range`, in NegTests: a sum out of range, refused by cmmcomp and by
  asmcomp.
- Level 0 is the circuit from before `#PIPELN`: Yosys (`equiv_make`,
  `equiv_simple -seq 2`, `equiv_induct`) proves `sapho_all` (23 183
  equivalence cells) and `cmm_arr_glob` (8 460) built with the `SAPHO/` of
  the commit before and with this one at `PIPELN = 0` equivalent; with #240,
  against the `SAPHO/` of `main`, `sapho_all` (23 349 cells) and `cmm_pipe4`
  without its directive (15 724).

## 9. Open

- **Writes a cycle late (cut 2b)** gave 1 to 2 % more and needs the waveform's
  mirrors and `wave_map.py` to follow a write a cycle late: not in `#PIPELN`.
- **Beyond the multiplier** the worst path is the accumulator loop itself
  (memory -> shifter -> acc, 6.9 ns): not cut without changing the
  architecture.
- **The float operations with option 1** go through the registered acc like any
  other producer (their `NOP` was already there); a short test for a float
  compare is in, a float add's result is not.
- **The program's length with option 4**: its `NOP`s can cost a block of
  instruction memory (F43's EMB_2, section 6). Few slots fill, since a
  normalised operation is mostly followed by another or by an `LDI`.
- **The float divider** is the next path after the normaliser on an Agilex 5
  (59.9 MHz with it, about 63 MHz without, F43 session); F43 dropped it.
- **The default** stays 0; whether an option should be on by default, once
  more programs are measured, is a decision to take.
