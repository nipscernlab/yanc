# Directives

A C± program configures its processor with directives: lines starting with
`#`, at the top of the file, one per line. Each has a default, so a program
writes only what it changes. A C++ program says the same with
`#pragma yanc <setting> <value>` (see [The C++ YANC accepts](language-cpp.md#configuration)).

```c
#NUBITS 32
#NUIOIN 2
#NUIOOU 1
#FROUND 2
```

## Configuration

| directive | default | sets | C++ |
|---|---|---|---|
| `#NUBITS n` | 32 | the word width, in bits: 2 to 64, and at most 32 with float (below) | `nubits` |
| `#NBMANT n` | 23 | the float's mantissa bits | `nbmant` |
| `#NBEXPO n` | 8 | the float's exponent bits | `nbexpo` |
| `#NUIOIN n` | 1 | the number of input ports | `nuioin` |
| `#NUIOOU n` | 1 | the number of output ports | `nuioou` |
| `#FROUND n` | 0 (C++: 2) | how float operations round: 0, 1 or 2 (see [Floating point](floating-point.md)) | always 2 |
| `#NUGAIN n` | 128 | the divisor of `norm(x)`; a power of two | (no effect) |
| `#FFTSIZ n` | 3 | how many low bits of the index `v[k)` reverses: 1 to 30, and no more than the data memory's address bits (an FFT array of 2^n words has to fit) | (C± only) |
| `#PIPELN n` | 0 | the pipeline options, added up: 1, 2, 4 (below) | `pipeln` |
| `#CKSTEP n` | 1 | the clocks a step takes: 1, or 3 to 16 (below) | `ckstep` |
| `#NDSTAC n` | worked out | the data stack depth | `ndstac` |
| `#SDEPTH n` | worked out | the call stack depth | `sdepth` |

- **`#NUBITS = #NBMANT + #NBEXPO + 1`** (the sign bit), **and `#NBMANT`
  below `2^(#NBEXPO-1)`** (the exponent has to reach 1.0, which is
  `2^(NBMANT-1) · 2^-(NBMANT-1)`): the assembler stops when either fails,
  but only for a program that uses float. The defaults give 32 = 23 + 8 + 1;
  a 16-bit processor with float is, for example, `#NUBITS 16`, `#NBMANT 10`,
  `#NBEXPO 5`, and one without float needs only `#NUBITS 16`. YANC is
  used mostly at 32 bits.
- **Past 32 bits a word is for int only.** `#NUBITS 40` or `#NUBITS 64` gives
  `int` that many bits, in literals, initial values, data files, the ports and
  the links. A program with `float` or `comp` in such a word is an error, and
  so are a float literal and a library function that computes in float.
  `--single`, `--lean` and `--vhdl` take these programs.
- **The float multiplier at `#FROUND 2` needs `#NBMANT` of 4 or more, and the
  float divider 2 or more**: the multiplier keeps a guard, a round and a
  sticky bit below the mantissa, the divider halves it, and narrower their
  Verilog does not exist. The assembler stops on a program that has the
  unit and a narrower mantissa (an 8-bit float with 3 mantissa bits is fine
  at `#FROUND` 0 and 1, and without `F_MLT` at 2).
- **`#NUGAIN` must be a power of two.** `norm(x)` is `x / NUGAIN` in
  hardware: a power of two is a shift, any other value would be a divider
  on the processor's critical path, so the compilers refuse it.
- **The stacks are sized from the program** when `#NDSTAC` and `#SDEPTH` are
  left out: exactly as deep as the program goes, with no word to spare,
  which is usually a few words. Give
  them only to reserve more. When the depth cannot be worked out (a C++
  function that calls itself back), the stack keeps 128 words and asmcomp
  says so with a warning: give the depth then, since two stacks of 128 words
  can be most of a small processor. In simulation the waveform shows, for
  each stack, the words it holds, `fl_top` while it is full (as a program
  is at its deepest point) and `fl_overflow` from the first push past full or
  pop of an empty stack, an overflow; the regression fails any run that
  raises `fl_overflow`.
- **`#PIPELN` trades a few cycles for a faster clock** (GitHub issues #237, #240).
  `n` adds up the options the program wants; 0, the default, is the
  processor as it has always been.
  - **1**: a `JIZ`/`JNZ` tests a short signal of the instruction before it
    when that is a load or a compare, and an `LDI`/`ILI` takes its index
    straight from a load or an add; after any other instruction that
    writes the acc, asmcomp puts a `NOP` before the jump or the read, which
    says so ("NOP inserted before a JIZ/JNZ/LDI/ILI whose operand is not
    ready yet"). For a processor whose slowest path is the jump or the read
    index.
  - **2**: the integer multiplier takes its operands a cycle early, and the
    instruction after an `MLT` is a slot: the compiler (asmcomp, for an
    `.asm` written by hand) moves there the `SET`, `SET_V` or `PSH` right
    before the `MLT` when that changes nothing, and puts a `NOP` there
    otherwise. For a processor whose slowest
    path is the integer multiplier.
  - **4**: the float normaliser takes its inputs a cycle early: the
    instruction after one whose result goes through the normaliser
    (`F_ADD`, `F_SU1`, `F_SU2`, `F_MLT`, `F_QUO`, `I2F`, `F_INN` and their
    stack and array forms) is a slot in the same way. For a processor with
    float operations, whose slowest path goes through the normaliser.

  Each part is built only when the program has the instruction it serves,
  and the results are the same with any options: only the clock, the cycle
  count and the program's length change. The tools say how many slots they
  filled and how many `NOP`s they added. On the weights computation of F43
  (integer, Cyclone V), a prototype of option 1 took the clock from about
  67 MHz to 86 to 88 MHz (docs/design/pipeline.md section 3). On
  `sapho_all`, whose slowest path goes through the float adder and its
  normaliser, options 1 and 2 do not change the clock (about 39 MHz). On
  F43's float version of its weights computation, with no float divider,
  `#PIPELN 4` took
  the clock from about 54 MHz to about 68 MHz and `#PIPELN 5` to about
  79 MHz, for 15 % more cycles in its float computation and none in its
  integer part (docs/design/pipeline.md).
  At 0 the circuit is the one before `#PIPELN`: a formal equivalence check
  proves it. The waveform shows the inserted `NOP`s on the source line of
  the instruction they wait for, and an instruction moved into a slot on
  its own line.
- **`#CKSTEP` puts the processor on a clock too fast for it** (GitHub issue
  #270). With `#CKSTEP n` an instruction takes `n` clocks, so the logic inside
  has `n` clocks to settle, and the program, its results and its order stay
  the same. On a 480 MHz clock `#CKSTEP 5` runs 96 million instructions a
  second. It is for a design whose clock is fixed by something else; when the
  processor can have a clock of its own, that is simpler.
  - **The pins do on the fast clock what they do without it**: `req_in`,
    `out_en`, `toma_vld` and `cheguei` last one clock, `in_sig` is read on the
    edge that ends the clock its `req_in` is up, and one clock of `rst` or of
    `itr` is enough. The other side sees the same protocol, with at least `n`
    clocks from one word to the next.
  - **A stream into `cade_sync(k, a)` brings a word every `n` clocks at
    most**, since the processor takes one a step. A partner that offers each
    word by `taqui` and waits for `cade` needs no care. In simulation a word
    that comes too soon is lost with a warning.
  - **The timing constraint goes inside `<name>.sv`**, as an attribute Quartus
    reads; there is no file to add. A tool that does not read it checks every
    path against one clock, and says that the processor does not close.
    `#PIPELN` works together with it.
  - `yanc -c` counts clocks: a simulation needs `n` times as many. In the
    waveform each instruction lasts `n` clocks, and the word of an `out` is on
    the port one step after the instruction.
- **The processor's name** is the source file's: there is no directive for
  it (`#PRNAME` is an error since v7.1).

## Markers

These two go inside a function, as statements, at most once each per
program (`#PRACA` only in `main`); each adds a pin to the processor.

| directive | pin | does |
|---|---|---|
| `#PRACA` | input `itr` | while `itr` is 1 the processor jumps, every clock, to the point marked; when `itr` goes back to 0 it carries on from there |
| `#TOAQUI` | output `cheguei` | `cheguei` is 1 while the processor executes the point marked |

`#PRACA` is a restart point, not an interrupt routine: nothing is saved,
there is no return to where the program was, and holding `itr` at 1 keeps
the processor on that point. The intended use is a processor that runs its
routine to the end and waits for an external pulse to run it again from
that point; a pulse in the middle of the routine is the program's
responsibility.

- **The pulse empties both stacks**, as the reset does: the return
  addresses of the functions it left and the words waiting on the data
  stack are dropped, so the code after `#PRACA` starts with nothing on
  either. Each stack is then as deep as the deeper of the two paths, the
  program's and the one after `#PRACA`, not their sum.
- **`#PRACA` goes in `main`**, the only function no call enters; cmmcomp
  refuses it anywhere else. asmcomp checks that both stacks are empty right
  before the point on every path of the program that reaches it, and
  refuses the program otherwise. That covers a hand-written `.asm`, where
  the point is `#ITRAD`.
- **Variables keep their values**: a global the program counts in goes on
  counting across restarts.
- **A `toma` wait is not undone.** A pulse while the processor waits in
  `toma(k, x)` leaves that offer pending: the first `toma(k, ...)` after the
  restart hands over the word offered before the pulse, and its own word is
  never offered. The simulation prints a warning when this happens. A `cade`
  wait leaves nothing pending. Do not let a pulse arrive during a `toma`.
- **A burst stops.** A pulse during an `out(p, a)` of a whole array stops
  it: the words sent before the pulse have gone out, the rest are not sent.
  A pulse during an `in(p, a)` stops it too: the words read before the
  pulse's cycle are in the array, and the word read in that cycle and the
  rest are not written.
- **A link burst stops.** A pulse during a `cade(k, a)` stops it as
  `in(p, a)`'s. A pulse during a `toma_sync(k, a)` ends the block there: the
  reader takes the words sent before it and stops, and the link stays in
  step. During a `toma(k, a)` on a synchronized link it leaves the word on
  offer pending, as in a `toma(k, x)`: do not let a pulse arrive there.

`#TOAQUI` lets a testbench or other hardware see that the program has
reached a place, for example the end of an initialisation.

## Waveform

A variable the program writes and never reads is not in the processor: its
writes leave the program, it takes no data word, and it is not in the
waveform; the compiler warns of each one. `#WAVE` keeps such variables,
to see them in the waveform:

```c
float y, t, e;
#WAVE t, e          // never read: kept for the waveform
```

It names variables already declared, separated by commas: globals at the
top of the file, locals inside their function. It changes nothing for a
variable the program reads. A value the compiler takes from the accumulator,
without reading the variable back, does not count as a read: in
`t = a[j]; e = t - y;` nothing reads `t`. In C++ such a variable leaves
the program too, without a warning, and there is no `#WAVE` yet.

## Constants

`#define NAME text` replaces the name by the text from that line on:
`#define N 64`. It has no arguments; there is no `#include` and no `#if` in
C± (C++ has the whole preprocessor).
