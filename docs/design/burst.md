# Burst: a whole array through a port, one word per clock

Status: design, 2026-10-14; the first step, `BOT` alone from the data
memory, implemented on 2026-12-17 (section 8, issue #242); the burst in,
`BIN`, on the same controller, on 2026-12-25 (section 10, issue #260); the
link bursts, `TMB` and `CDB`, on it too, on 2026-12-25 (section 11, issue
#262). The design is Luciano's
(the `g_burst` block, a size register, a counter, an instruction that waits in
place); this note adds the refinements discussed on 2026-10-14 and the
timing measured before writing it. Since 2026-10-24 the burst is part of
a larger design, a memory for arrays with its own controller and MAC
([array-unit.md](array-unit.md)): the decisions on its instructions are
taken there. Marks: **fact** (read in the code),
**measured**, **deduced** (reasoned, to be checked in simulation).

## 1. The problem

A program that hands an array to a FIFO writes it word by word. Measured on
the v7.1 compilers, an 8-int array to port 0 (2026-10-14):

| form | instructions per word | code size |
|---|---|---|
| `for (k = 0; k < 8; k++) out(0, a[k]);` | 8 (`LOD k`, `LDI a`, `OUT`, `LOD k`, `ADD 1`, `SET k`, `LES 7`, `JIZ`) | fixed |
| Dirac `out(0, 1\|a⟩);` | 3 (`LOD_V a k`, `MLT 1`, `OUT 0`) | 3 words per element |
| the least the ISA allows (`LOD_V`, `OUT`) | 2 | 2 words per element |

**Fact:** `OUT p` writes the accumulator, so with today's instructions two
are needed per word. Unrolling (the Dirac form) costs program memory in
proportion to the array, which rules it out for large arrays (Luciano). The
Dirac form also has two defects of its own, independent of the burst: it
emits `MLT 1` when the scalar is 1 (a cycle per word, and the multiplier is
synthesized for nothing), and `out(p, |a⟩)` without a scalar is a syntax
error.

The goal: one word per clock, code of fixed size, and the transfer stops
by itself while the FIFO is full, without losing a word.

## 2. The design

A `g_burst` block in the core, generated only when the program uses its
instructions (pay only for what you use):

- a **size** register, written by an instruction of its own;
- a **pointer** (the counter), set to the array's first address by a second
  instruction, which also computes, once, the **end** address
  (first + size);
- a **burst out** instruction that waits in place, as `TOM`/`CAD` do
  (**fact:** `pc_self` in `core.sv` makes the fetch take the same address
  again), sending one word per clock until the pointer reaches the end;
- symmetric, a **burst in** instruction that fills an array from an input
  port, with the same registers.

Assembly, names to be chosen (three letters, as the mnemonic convention):

```
LOD  8          ; acc = size (a constant or a computed value)
BSZ             ; burst: size <- acc
BPT  main_a     ; burst: pointer <- &a[0], end <- &a[0] + size
BOT  0          ; burst out: a[pointer] to port 0 while the port may take it; leaves at the end
```

Refinements over the first sketch, and why:

- **Size from the accumulator** (like `SET` writes memory from it): serves a
  constant and a size computed at run time. The operand field stays free.
- **End computed once, in `BPT`**: during the transfer the hardware only
  increments the pointer and compares it with the end. The adder is out of
  the per-word path.
- **The stop condition from a register**: "the next word is the last"
  registered one clock ahead, so the fetch path (`pc_self`) gets a flip-flop,
  not a comparator. (Deduced; the critical path is measured, item 6.)
- **The port is the operand of `BOT`**, as in `OUT p`; one-hot `out_en[p]`
  as today.

## 3. Timing of today's OUT (measured)

Probe on a program `LOD 5; SET a; OUT 0; LOD 7; OUT 0; LOD 9; OUT 1; LOD 11;
OUT 0`, values sampled at each rising edge (what the generated testbench
and a FIFO see), 2026-10-14:

| edge | PC | decoder `id_out_en` | pin `out_en` | pin `out` |
|---|---|---|---|---|
| 7 | 4 | 1 (the first `OUT 0` in decode) | 00 | 5 |
| 8 | 5 | 0 | 01 | 5 |
| 9 | 6 | 1 | 00 | 7 |
| 10 | 7 | 0 | 01 | 7 |
| 12 | 9 | 0 | 10 | 9 |
| 14 | 11 | 0 | 01 | 11 |

**Facts** behind it (`core.sv`, `processor.sv`): `out_en` is the decoder's
`id_out_en` through one register (`io_ctrl`: `en_out <= out_en`); the data
pin `out` is `io_out = mem_data_out`, the ALU output (`ula_out`), with no
register (as of 2026-10-14; since #242 the core's `io_out` is the ALU output
or, during a burst, the word the data memory gives, section 8). **Measured:** the two are valid in the same clock, the one in
which the `OUT` is in the ALU stage; the consumer writes on the edge that
ends it. The generated testbench recorded 5, 7, 11 on port 0 and 9 on port
1, as written.

The burst must keep exactly this alignment. **Deduced:** it does if every
step of `BOT` does what `LOD` and `OUT` already do: the address `pointer`
goes to the data memory in the decode stage (as `LOD`'s operand does; the
memory is synchronous, the word comes back one clock later), the word
reaches the ALU stage and goes out through `ula_out`, and the decoder's
enable goes through the same `io_ctrl` register. Checked in simulation
before anything else (step 1 of section 7). The input side has its own
alignment (`req_in` is not registered, the processor captures `io_in` at
the edge that ends the `INN`'s decode cycle, `ula_in2_ctrl`); `BIN` has to
be checked against it the same way, never assumed from `BOT`.

## 4. The full FIFO

A new input pin per output port, `out_ok[p]` (name to be chosen),
generated only with `BOT p` in the program. The top level ties it to the
FIFO: `~full` of `myFIFO`, `~wrfull` of `myDCFIFO`. While it is 0, `BOT`
waits in place: no `out_en`, the pointer holds.

**Deduced, the trap:** the decision to send word i+1 is taken in decode
while word i is still on its way (it is written one clock later). With a
plain `~full`, a FIFO with one free place accepts the decision for two
words and the second is lost. Three ways out, to be chosen by measuring:

- the top level gives "at least two free places" (`usedw`/`wrusedw`
  against `LENGTH - 2`): no core logic, but each top level has to know it;
- the burst block counts the word in flight and stops one ahead: the rule
  lives in the core, the pin keeps the plain meaning "not full";
- `myFIFO`/`myDCFIFO` gain an `almost_full` output with that meaning.

`myDCFIFO`'s `wrfull` is computed from a pointer synchronized from the
other clock: it can say full longer than needed (safe), never less
(deduced from the Gray-code design, `docs/design/myfifo.md`).

## 5. Open decisions

1. **The accumulator.** **Fact:** the ALU writes `racc` every clock, so a
   `BOT` built from `LOD` steps leaves the last word in the accumulator. Keep
   it so (document it; the compiler knows) or hold the accumulator during
   the burst (a multiplexer on the accumulator path, in every processor
   that uses the burst).
   **Settled on 2026-12-17** (section 8): neither; the words do not go
   through the ALU but from the memory to the pins by a multiplexer there,
   so the accumulator keeps the address.
2. **Which rule against the full FIFO** (section 4).
3. **Interrupts.** **Fact** (measured with #188, `toma-and-cade.md`
   section 6): a `#PRACA` restart during a `TOM` wait loses that `TOM`'s
   next word (the first `TOM` after the restart hands over the one offered
   before the pulse); during a `CAD` wait it leaves nothing pending. A restart
   during a burst leaves part of the array sent; the same advice (do not
   interrupt during a burst) or a rule.
4. **Several bursts at once.** One size/pointer pair serves one transfer at
   a time; `BOT` ends before the next instruction runs, so one pair is
   enough unless a `BOT` on one port must interleave with another. Assumed
   not needed.
5. **Names and opcodes.** **Fact:** opcodes go up to 107 of 128 (7 bits)
   (on 2026-10-14; `BOT` took 116 on 2026-12-17).
   The new ones fit at the end of the table, so no opcode moves and an
   older `.asm` keeps its meaning; a new SAPHO is still needed for the new
   instructions (SAPHO and asmcomp from the same release, as since v5.5).
6. **The languages.** C±: `out(p, a)` with a whole array, or the Dirac form
   `out(p, |a⟩)` mapped to the burst (cmmcomp: Luciano's code, diff first).
   C++: an `out(p, array)` overload in cppcomp. The size is the declared
   one, or a part of the array (`out(p, a, n)`)?

7. **The old item 17 of TODO.md** (filling and copying arrays faster;
   merged with the burst on 2026-10-18, Luciano: one block for both; its
   analysis is kept in issue #18) proposes an
   index register `X` with post-increment. The burst pointer is that
   register plus an end and a wait in place. If both are built, they should
   be one block: the same pointer would give a fill at one word per clock
   (a burst store of the accumulator: `mem[pointer] <= acc`, waiting in
   place to the end) and the sequential loads of that item. Decide the
   instruction set with both in view, so that `BSZ`/`BPT` are not designed
   twice.

## 5a. Checked, and holes still open (2026-10-14)

**Checked:** one word per clock is possible. A wait in place repeats the
instruction every clock with no bubble: the jump is decided in the cycle
the instruction leaves the instruction memory (`toma-and-cade.md`
section 5), and in the probe of section 3 `@fim JMP fim` shows PC 12 at
every edge.

**Holes, to be closed before implementing:**

1. **The input side has the same one-word trap, reversed.** A FIFO's
   empty flag changes only after the read, so `BIN` can decide to read the
   next word from a FIFO that is already empty and take garbage. `myFIFO`
   already has an `almost_empty` output; the margin rule of section 4
   applies here too.
2. **The element type.** In C++ `out` of a float sends its raw bits (with a
   warning) and `fout` converts it to an int; in C± `out` converts it
   (`F2I`), already on 2026-10-14 (this item said raw bits there too,
   corrected on 2026-12-17). A burst of a float array
   needs the same choice. This item said the word goes through the ALU, so
   that a conversion per word (`F2I`) is possible; in the `BOT` that was
   built (section 8) the word reaches the pins by a multiplexer, not through
   the ALU, so it cannot be converted on the way, and `out(p, a)` refuses a
   float array for now (corrected on 2026-12-19, #242). A `comp` element is
   two words.
3. **Size 0 and size 1.** The registered "next is the last" flag must
   handle both: with size 0, `BOT` sends nothing and does not wait.
4. **The compiler passes that drop and share data.** `asm_reach` removes
   arrays nothing reads, and `asm_share` lets variables whose lives do not
   overlap share a word. Both must count `BPT` as a read of the array (and,
   for `BIN`, a write of all of it), or the array is dropped or overwritten
   by another variable, silently. A small test passes; a large program
   breaks.
5. **`OUT` and `BOT` on one port.** A plain `OUT` ignores `out_ok`, so a
   program mixing both on one port can still overflow the FIFO. Document
   it, or make `OUT` wait on `out_ok` too (a change to today's behaviour,
   with its own pin cost).
6. **Simulation and its consumers.** The generated testbench has to drive
   `out_ok`/`in_ok` (tied to 1, or better a model FIFO that fills, to test
   the stop), and so do the Verilator harness, the mirror block AURORA reads
   (`YANC_SIM_VIS`) and `gen_gtkw` (the new pins in the view).

## 6. Cost, to be measured

**Fact (method):** the critical path is measured on the whole processor,
`Scripts/hw/fmax.sh` on `sapho_all`, never on the block alone. Here:
`sapho_all` without the burst must not change at all (the generate is off),
and a variant with `BOT` gives the new path: the pointer multiplexer into
the data-memory read address, and `out_ok` into the fetch. Area with
`Scripts/hw/area.sh NOSHARE=1`.

## 7. Steps

As planned on 2026-10-14. Step 1 was done differently on 2026-12-17: `BOT`
alone, with N on the stack and the address in the acc, no `BSZ`, `BPT` or
`out_ok` yet (section 8).

1. HDL: the `g_burst` block and `BOT`, `BSZ`, `BPT` behind their generate;
   asmcomp knows the opcodes (`isa.tsv`, `check_isa.py`). A hand-written
   `.asm` test with an 8-word array into `myFIFO`: the timing of section 3
   checked on the waveform, then a FIFO smaller than the array, with a slow
   reader, so that `out_ok` stops the burst; no word lost or repeated.
2. The same into `myDCFIFO` on two clocks.
3. `BIN` and its test (FIFO into an array, waiting on empty).
4. `fmax.sh` and `area.sh` (section 6).
5. C± (the diff to Luciano first), then C++; regress fixtures in both.

## 8. The first step: `BOT` from the data memory (2026-12-17, #242)

Luciano, 2026-12-17: start the array unit slowly, with the controller doing
one thing, a burst from the data memory to an output port; no inner
product, no array memory yet. Decided with him the same day, the
recommended options of sections 4, 5 and of array-unit.md decision 4:

- **The operands in `DOT`'s form**, no register the program sees:
  `LOD N; P_LEA a; BOT p`. N on the stack top, a's address in the acc, the
  port as the operand, as in `OUT p`. The controller copies them in and
  pops N when it ends.
- **No `out_ok` yet**: one word a clock, the peripheral takes every one
  (F43's queue does). The full-FIFO rule of section 4 is the next step.
- **The word goes straight from the data memory to the output pins**, by a
  multiplexer on the ports' data, not through the ALU (Luciano, 2026-12-17:
  the first version passed it through the ALU as a `LOD`; the mux at the pins
  adds nothing inside the core). So the ALU and the acc are not used: the acc
  keeps the address (section 5, decision 1, settled this way).
- **Size 0** sends nothing.
- **Built only with `BOT`** in the program; without it the circuit is
  today's (Yosys).

How it runs, in the two stages of the core (section 3):

| cycle (`BOT` in decode) | the controller | a cycle later |
|---|---|---|
| first | waits in place; pointer <- the ALU output (the `P_LEA`'s, the value the acc takes on that edge); count <- the stack top; registers "send a word" (N > 0) and "the next is the last" | |
| each word | waits, but on the last; the data memory's read address <- pointer; `out_en`; pointer + 1, count - 1 | the word, as the memory gives it, on the ports' data in place of the ALU output, with `out_en`, as an `OUT` of it would be |
| the last word | lets the fetch go on and pops N | |

Every decision comes from a register set the cycle before, while `BOT` is
the instruction in decode (it waits in place, so it is in the next one
too): "send a word" selects the read address and raises `out_en`, "the
next is the last" lets the fetch go on. No comparator is on the read
address or the fetch path, and the read address's select decodes no
opcode: what the burst adds there is the pointer's multiplexer, with its
select from a register. The wait in place compares the opcode, as `TOM`'s
and `CAD`'s already do. A `#PRACA` pulse during a burst stops it; the word
read in that cycle still goes out, with the `out_en` already registered
for it. The pop goes to the stack alone, not to the choice of the ALU's
input in1.

## 9. For the documentation (issue #40)

- The new forms in the language chapters, and the pins `out_ok`/`in_ok` in
  "Several processors" (what to tie them to, the two-free-places rule if
  that is the one chosen).
- The instructions in the instruction reference (generated from
  `isa.tsv`).
- What the accumulator holds after a burst, and that an interrupt during a
  burst leaves the array half sent.

## 10. The burst in: `BIN` on the same controller (2026-12-25, #260)

Some sources give a new word every clock and do not wait, a sampled signal
for instance, and a program that needs consecutive words could not take
them: `INN; SET_V` unrolled takes two clocks a word, so every second word
was lost. `BIN p` reads N words from input port p into the data memory, one
a clock, in `BOT`'s form: `LOD N; P_LEA a; BIN p`. In C±, `in(p, a)` with a
whole int array, and `a # |in(p)⟩` with an int array (Luciano, 2026-12-25:
both forms; a part of the array, `in(p, a, n)`, later).

Luciano's two requirements (2026-12-25): a program with `BIN` and `BOT`
has one burst circuit, not two, and only the circuit a program uses is
built. Both wait in place, so they never run at the same time.

**One controller** (`core.sv`, the `g_burst` block). Pointer, counter,
"a word this cycle" (`b_snd`), its copy a cycle later (`b_out`) and "this
cycle has the last word" (`b_last`) are shared. What the second direction
adds:

- **The mode**, `b_in`: a register set in the first cycle only when the
  program has both instructions, a constant otherwise. It is the first bit
  of the field the array unit's operations will widen (#18,
  [array-unit.md](array-unit.md)): the controller, the pointer, the
  counter, the wait in place and the pop of N are what `DOT` reuses.
- **The data path is `INN`'s.** `b_snd` raises `req_in`; `ior` takes the
  word on that edge; a cycle later the ALU passes it with `INN`'s operation
  (op 0, the decode row of `BIN` being all 0, as `BOT`'s), and it is written
  at the pointer, as `SET` writes the ALU output. No multiplexer on the data:
  the pointer enters the write address's multiplexer, beside `INC`'s
  address, with the write enable `b_out`. The acc ends with the last word,
  with the address when N is 0. **fact**
- **The pointer steps with `b_out`** for `BIN` (with `b_snd` for `BOT`), so
  it holds the address of the word being written, and no delayed copy of
  it is needed. **fact**
- **One more cycle at the end.** `BIN` ends when the last word is written,
  the cycle after the last `b_snd`: the end is `b_run & b_last & ~(b_in &
  b_snd)`, one gate more, no register. The next instruction reads the last
  word (it is read on the edge after the write) and has the write port to
  itself. N + 2 cycles for `BIN`, N + 1 for `BOT`, 2 for either when N is 0.
  **fact**, checked in simulation (`cmm_burst_in` reads `a[4]` right after
  `in(0, a)`, and the `cmm_pipe` tests `v[7]` right after `in(0, v)`).
- **A `#PRACA` pulse** stops the burst; the word asked for in that cycle is
  not written, as `INC`'s write is dropped: the instruction at the restart
  point may write the memory in that cycle.

What each program builds:

| piece | neither | only `BOT` | only `BIN` | both |
|---|---|---|---|---|
| pointer, counter, `b_run`, `b_last`, `b_snd`, `b_out`, wait in place, pop of N | no | yes | yes | yes, once |
| pointer on the read address, memory word on `io_out`, `out_en` | no | yes | no | yes, `BOT`'s selects |
| `req_in` and `ior` (`INN`'s, also with any `INN` in the program) | no | no | yes | yes |
| pointer on the write address, its enable | no | no | yes | yes |
| the mode register | no | no | no | yes |

The mode does not enter the read side: during a `BIN` the word read at the
pointer goes nowhere (the ALU passes `ior`) and so does the word on the
pins (`out_en` is low), so the read address's and the pins' selects are
`BOT`'s, `b_snd` and `b_out` (a reading of the diff in the Wiener session,
2026-12-25). It must enter the write: `b_out` is still high in the cycle
after a `BOT`, when the next instruction may write the memory. With `BOT`
alone the block is the one of section 8: the mode is the
constant 0 and every term it enters folds away (**measured**: Yosys,
below). The prefetch compares the opcode with 116, 117 or both, as the
program has them.

In the compilers: `BIN` is opcode 117, counts as an input instruction
wherever `INN` does (asmcomp's ports and messages), and cannot stand
between a division and its read (`NegTests/div_bin.asm`). The `#236`
analysis of the arrays' lifetimes (`arrlife.c`) counts the `P_LEA` before a
`BIN` as a write of the whole array, not a read: a local array filled by
`in()` may then share words with one that is dead by then. The ISS models
it cycle by cycle, `rand_asm.py` draws it for `iss_diff.sh`, and
`lint.sh` lints `sapho_all` with each burst and with both (since
2026-12-30 `sapho_all` has them, and `lint.sh` takes lines out instead).

Left out of this step: an empty FIFO (no `in_ok` pin: the source must have
a word every clock), float and `comp` arrays, C++, and `in(p, a, n)`.

Checked: `cmm_burst_in` (words 101 to 126 and 201 to 203, hand-computed:
a vector, one word, two words, the Dirac form, a matrix, port 1, `BOT` then
`BIN` and `BIN` then `BOT` with nothing between, an `INN` after, two local
arrays that must not share words, and `|in(0)⟩` inside an expression, which
stays a word at a time) on the RTL and on the ISS with its files;
the `cmm_pipe` tests at `#PIPELN` 1, 2 and 4; the negative fixtures;
`dirac_cases.py`; `check_isa`; `lint.sh`; `iss_diff.sh -n 40`, ISS against
RTL cycle by cycle on 40 random programs with 192 `BIN` among them,
interrupts and links included. Yosys proves the processor of `sapho_all`
(no burst, 23 801 equivalence cells) and of `cmm_burst` (`BOT` alone, 9 012)
built with this `SAPHO/` equivalent to the one of `main` (e9ef900d); with
`BIN` alone the netlist has no mode register and the pointer reaches the
write address only. Not yet: `fmax.sh` and `area.sh`.

## 11. The link bursts: `TMB` and `CDB` on the same controller (2026-12-25, #262)

`toma(k, a)` and `cade(k, a)` pass a whole int or float array between two
SAPHOs, as `toma(k, x)` and `cade(k)` pass a word
([toma-and-cade.md](toma-and-cade.md)). The decisions are Luciano's,
recorded on #262 with the reasons: a last-word bit, the writer marking the
last word on a `#PRACA` pulse, a wire first and a measurement before a
register, and a word per handshake on a synchronized link. They were
adjusted after a reading of the peripherals: a valid bit on a `_sync` link,
the extra words left waiting on a synchronized one, and the `#188` rule for
a pulse on a synchronized writer.

| | `_sync` link (`toma_sync(k, a)`, `cade_sync(k, a)`) | synchronized link (`toma(k, a)`, `cade(k, a)`) |
|---|---|---|
| first word | T and C, as `toma`/`cade` | T and C |
| the rest | a word a clock, with `toma_vld`; no backpressure | T and C, a word each |
| last word | `toma_fim` with it | `toma_fim` with it, held while T is seen |
| reader's N full first | it leaves; the writer's other words are lost | it leaves; the other words wait for the next `cade` |
| writer's block shorter | the reader stops at `toma_fim` | the reader stops at `toma_fim` |
| `#PRACA` on the writer | `toma_fim` with no word: the reader stops | the `#188` rule: the program does not interrupt there |
| `#PRACA` on the reader | its write dropped, as `BIN`'s | the same |

**Instructions.** `TMB k` (118) and `CDB k` (119), of the link class: `LOD
N; P_LEA a; TMB k`, as `BOT`. Both pop N and wait in place. `TMB` keeps the
address in the acc; `CDB` ends with the last word it took, which comes
through `CAD`'s input path (`ior`) and is written at the pointer as `BIN`
writes. Both are rows of zeros in the decoder; the controller does the rest.

**One controller.** `TMB` is `BOT`'s read side, with the word going to
`toma_dado` instead of `io_out`; `CDB` is `BIN`'s write side, with the word
taken from `cade_dado` instead of the port. The mode grows to two bits, each
a register only when the program has bursts that differ in it (whether the
burst writes the memory, whether it is a link's), so a program with
`BOT` and `BIN` alone builds the block of section 10. The controller flips
T or C of the link in its operand, through the per-link logic `TOM` and
`CAD` use, and reads whether the partner took the word (`c_eq`) or offers
one (`t_ne`).

**Pins.** A processor with `TMB` has `toma_vld` and `toma_fim`, one each
for every link, as `toma_dado`; one with `CDB` has `cade_vld_k` and
`cade_fim_k` for each link `k` it reads. The top wires them as `toma_dado`:
`W.toma_vld -> R.cade_vld_j`, `W.toma_fim -> R.cade_fim_j`. A link with no
burst writer ties the reader's two bits to 0, and the reader stops at its N.

**Who can read a `_sync` burst.** Only a reader that takes a word every
clock: a SAPHO in `cade_sync(k, a)`, or a block made for it. A `cade_sync`
reader of a word, or myVGAText, takes the first word and misses the rest.
The keyboard and the text screens keep working, unchanged, with the per-word
form (#263 weighs a FIFO on the screens' input).

**The word.** `toma_dado` is a register when the program has `TMB`, loaded
with the word at the pointer when T flips, with each word of the stream,
and with `TOM`'s word when T flips (#7, [toma-and-cade-links.md](toma-and-cade-links.md)
section 12).

**Timing (measured, Icarus, `LINKB`).** On a `_sync` link, 8 words took the
writer 14 cycles from its first cycle to its last, with the reader waiting.
On a synchronized link, with the reader on a 27.3 ns clock and the writer
on 20 ns, 8 words took the writer 66 cycles, about 8 a word. A `toma_sync`
word in a loop took about 16 cycles (toma-and-cade.md section 5).

**In the compilers.** cmmcomp writes `TMB` for `toma(k, a)` or
`toma_sync(k, a)` with an array named alone, and `CDB` for the statement
`cade(k, a)` or `cade_sync(k, a)`; a comp array, or a name that is not an
array, is refused (`NegTests/link_arr_comp`, `link_arr_scalar`). The
lifetimes of the arrays count `cade(k, a)` as a write of the whole array,
as `in(p, a)`: the words past the last one a short block brings hold no
value the program may read. asmcomp counts `TMB` k and `CDB` k as `TOM` k
and `CAD` k for the link's pins and parameters, and keeps both out of the
slot of a division. C++ has no burst yet, as for `BOT` and `BIN`.

**Checked.** The project pass `LINKB`: `lkb_w` writes on a `_sync` link to
`lkb_rs` and on a synchronized one to `lkb_ra`, with blocks as long as the
reader's array, shorter and longer, a word after a block, a block read as
words and words read as a block; the outputs match the sequences the
programs say. A `#PRACA` pulse on a `_sync` writer in the middle of a block
of 40 (a scratch test, not in the regression): the reader got the first 13
words and stopped, and the block sent after the restart arrived whole.
`lint.sh` lints `sapho_all` with the four bursts on a link of each kind;
`LINK3` passes with `toma_dado` registered. Since 2026-12-30 `sapho_all`
has the four bursts itself, on two links, one of each kind, and the ISS runs
`TMB` and `CDB` with `-d`, beside the testbench's partner: on `sapho_all` it
writes the simulation's `output_N.txt` and `toma_k.txt`, as many lines as it
in the same cycles. That partner takes the stream and offers a word per
handshake, so a stream into `CDB` is checked by `LINKB` alone. Not yet:
`iss_diff` does not draw `TMB` and `CDB`, `fmax.sh` and `area.sh`, a Yosys
equivalence against `main` for programs without the link bursts.
