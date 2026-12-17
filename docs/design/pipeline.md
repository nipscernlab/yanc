# A deeper pipeline where the program's time goes down: `#PIPE` (#237)

GitHub issue #237, 2026-12-16 and 17. SAPHO's clock is set by its slowest
path. This note records the cuts tried on that path, what each one measured,
and why `#PIPE` has the levels it has.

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

And (Luciano, 2026-12-17) the cuts are an option, a directive like `#FROUND`.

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
Timed with the real `#PIPE` (section 6), same device and flow:

| level | seed 1 | seed 2 | seed 3 | ALMs after fit |
|---|---|---|---|---|
| 0 | 39.07 | 39.15 | 38.55 | 2 634 to 2 643 |
| 1 | 37.38 | 39.01 | 39.79 | 2 623 to 2 631 |
| 2 | 37.84 | 38.96 | 38.57 | 2 635 to 2 640 |

No level changes the clock: the means differ by less than the spread between
seeds. The worst path at level 0 (seed 1), 23.4 ns, is data memory -> float denormaliser (7.4 ns)
-> float adder (3.4 ns) -> normaliser (9.2 ns) -> ALU output mux -> acc (the same at levels 1 and 2), and
no cut of `#PIPE` is on it. `#PIPE` raises the clock only of a processor whose
slowest path is the jump, the read index or the integer multiplier; one with
float operations is held by the normaliser first (section 8).

## 4. Why level 1 is a short test and not the registered acc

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

## 5. The multiplier at level 2

The operands are registered at the multiplier's input. In the `MLT`'s own
cycle the ALU keeps the acc; in the next cycle, the slot, the ALU gives the
product whatever instruction is there. The slot can take the instruction
right before the `MLT` when that reads the acc and writes nothing the `MLT`
reads (`SET`, `SET_V`, `PSH`, `OUT`): in the `MLT`'s cycle the acc still
holds what it read, the same trick as the division's first slot (#113). On
EMB_2 a quarter of the `MLT`s have a `SET` there; the rest get a `NOP`
(2.1 % of the cycles instead of 2.8 %). A `JIZ` or `LDI` right after the slot
gets a `NOP` too: the product reaches the registered acc a cycle later.

## 6. The directive

`#PIPE n` (C±), `#pragma yanc pipe n` (C++); 0 without it.

- **The compilers** pass it to the `.asm`; cmmcomp refuses a level other than
  0, 1 or 2.
- **asmcomp** reads the level from the `.asm` line itself: `asm_mltslot`
  (level 2) puts the slots after the `MLT`s, then `asm_normnop` puts the
  `NOP` before a reader after a producer with no short test (level 1 and up;
  at level 0 it does what it did, the float normaliser's rule). It writes
  `.PIPE(n)` into the generated top only when n is not 0, so a program
  without the directive gives the same files as before.
- **`SAPHO/`**: `PIPE` goes from `processor` to `core` and `ula`; the short
  test and index are a `generate` on `PIPE >= 1`, the two-cycle multiplier a
  `generate` on `PIPE >= 2` and the program having `MLT`.
- **The ISS** models level 2 (the product a cycle later); level 1 changes no
  instruction's meaning.
- **The waveform**: an inserted `NOP` takes the source line of the
  instruction it waits for; `wave_map.py` takes an instruction moved into an
  `MLT`'s slot as part of the statement before, as it does for the
  division's slot.

## 7. Checked

- Every C± test of the regression at levels 0, 1 and 2 (`#PIPE` put into its
  `.asm`), simulated on `SAPHO/`, outputs against its golden, and
  `wave_map.py` on its tables and its simulated waveform.
- `cmm_pipe1` and `cmm_pipe2`: one program through every case (a `JIZ` after
  a compare, a load, an `AND`, an `MLT`; an `LDI` after an `ADD`, a `SHR`, an
  `MLT`; a filled slot; an `S_MLT`; a float compare), outputs worked out in
  the header, equal on the RTL and on the ISS.
- `pipe_range`, in NegTests: a level out of range, refused by cmmcomp and by
  asmcomp.
- Level 0 is the circuit from before `#PIPE`: Yosys (`equiv_make`,
  `equiv_simple -seq 2`, `equiv_induct`) proves `sapho_all` (23 183
  equivalence cells) and `cmm_arr_glob` (8 460) built with the `SAPHO/` of
  the commit before and with this one at `PIPE = 0` equivalent.

## 8. Open

- **Writes a cycle late (cut 2b)** gave 1 to 2 % more and needs the waveform's
  mirrors and `wave_map.py` to follow a write a cycle late: not in `#PIPE`.
- **Beyond the multiplier** the worst path is the accumulator loop itself
  (memory -> shifter -> acc, 6.9 ns): not cut without changing the
  architecture.
- **The float operations at level 1** go through the registered acc like any
  other producer (their `NOP` was already there); a short test for a float
  compare is in, a float add's result is not.
- **The normaliser in two cycles**, a further level: the float operations
  that go through the normaliser would take a cycle more, and the clock of a
  float processor would no longer stop at it. Counted on the ISS, those
  operations are 12.5 % of the cycles of `sapho_all` (11.9 % if the cycle
  after them is filled), 49 % in `cmm_cexp` and `cmm_csincos`, 13 to 15 % in
  the float weights computation of F43 (counted by the F43 session, with no
  cycle there fillable). If the clock rose 50 %, that computation would be
  about 1.3 times faster: an estimate, not a fit. On an Agilex 5 the float
  divider is the next path after the normaliser (59.9 MHz with it, about
  63 MHz without, F43 session). Not done.
- **The default** stays 0; whether level 1 should be the default, once more
  programs are measured, is a decision to take.
