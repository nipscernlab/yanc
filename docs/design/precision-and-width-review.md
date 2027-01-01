# Precision and word-width review

Date: 2026-09-14 · Scope: `SAPHO/*.v`, `Compilers/{CMMComp,CPPComp,APPComp,ASMComp}`,
`Scripts/`, the Verilator harness. This is the evidence behind items 1 to 9 of
`TODO.md`, which was removed on 2026-10-27 (it is in the git history); the
work still open is in the GitHub issues, #29 and #31 for this review.

> **A record of 2026-09-14.** File names, `file:line` references and the
> state described below are as they were that day and are not kept up to
> date: lines have moved, the defaults have changed since (the word is 32
> bits, see GitHub issue #29), and APPComp has been asmcomp's first pass since
> v7.1 (2026-10-13; its `app.l` is now `ASMComp/Sources/pass1.l`). Read the
> current code before acting on a reference.

Two questions were asked of the code base:

1. **What is needed to compute with more precision?**
2. **What is needed to let a processor use any `NBMANT` / `NBEXPO`?** Today
   `NUBITS` cannot exceed 32 because of the compilers, not the HDL.

Every claim below points at a file and line. Nothing has been changed yet.

---

## 0. How a number travels through the toolchain

```
source literal ──cmmcomp/cppcomp──▶ .asm (decimal TEXT, unchanged) ──appcomp──▶ asmcomp
                                                                              │
                                              t2t.c:f2mf  (host float, 32-bit int)
                                                                              ▼
                                              .mif  (bit string, itob(int, w))
                                                                              ▼
                                              HDL  (fully parametric in NUBITS/NBMANT/NBEXPO)
```

Neither front end ever builds a target bit pattern: cmmcomp keeps every constant
as its source string (`CMMComp/Headers/variaveis.h:6-16`), cppcomp keeps
`long ival` / `double fval` (`CPPComp/Headers/ast.h:58-59`) and re-prints floats
with `%.20f` (`CPPComp/Sources/codegen.c:825`). The **only** encoder is
`ASMComp/Sources/t2t.c:39 f2mf()`, and it is the 32-bit ceiling of the whole
chain. The HDL itself has no literal 32 on the datapath.

Format reminder (`SAPHO/ula.sv`): value = `m · 2^e`, `m` an explicit `NBMANT`-bit
magnitude normalised to `[2^(NBMANT-1), 2^NBMANT)`, `e` a two's-complement
`NBEXPO`-bit exponent (no bias), sign-magnitude. There is **no hidden bit**, so
the default 23/8 format carries 22 fractional bits where IEEE binary32 carries
23. Zero is `{s, 100…0, 0…0}` (most negative exponent, mantissa 0).

---

## 1. More precision

Ordered by impact. Items 1.1–1.4 are HDL; 1.5–1.7 are toolchain; 1.8 is a
format change.

### 1.1 One mantissa bit is thrown away *before* normalisation (bug, verified)

All three operators pick a fixed slice of a wider result and only then send it
to `ula_norm`, which left-shifts and fills the LSB with 0:

| Op | Where | When the bit is lost |
|---|---|---|
| F_ADD/F_SU1/F_SU2 | `ula.sv:322` `m_out = m[MAN:1]` | whenever the sum has no carry (same-sign add without overflow, every subtraction) |
| F_MLT | `ula.sv:373` `m_out = mult[2*MAN-1:MAN]` | whenever the top bit of the product is 0 (about half the cases) |
| F_DIV | `ula.sv:418` `m_out = div[MAN-1:0]` | whenever `m1 < m2` |

Measured with a testbench on `ula.sv` (MAN=23):

| operation | YANC | exact |
|---|---|---|
| (1+2⁻²²) − 1 | **0** | 2.38e-7 |
| (1+2⁻²²) × 1.0 | **1.0** | 1.00000024 |
| 1 / 1.5 | 0.6666665077 (≈1.3 ULP low) | 0.6666666667 |

Consequences: `x*1.0 != x`; two adjacent floats subtract to zero (Sterbenz's
lemma fails, so a Kahan sum does not work either); the phase accumulator of
`TODO.md` item 2 effectively lives on a
2⁻²¹ grid, which is why the measured drift is ~1 ULP/step instead of the ~0.5
ULP that plain truncation would give.

Fix: keep the full-width intermediate and let the normaliser choose the slice
(a mux per operator, no incrementer, no critical-path cost): F_ADD keeps
`m[MAN+1:0]` and shifts right by `carry ? 1 : 0`; F_MLT keeps `mult[2*MAN-1:0]`
and normalises before slicing; F_DIV computes one extra quotient bit
(`m1 << MAN` instead of `<< MAN-1`). **This changes every float golden.**

### 1.2 Truncation instead of rounding (`TODO.md` item 2)

Even with 1.1 fixed the operators truncate toward zero; the error is biased and
accumulates linearly. Needs guard/round/sticky bits out of `ula_denorm`
(`ula.sv:185-186`), the product low half (`ula.sv:372`) and the division
remainder (`ula.sv:414`), then round-to-nearest-even *after* normalisation,
with carry-out handling (mantissa 1000…0, exponent+1). Do 1.1 first: rounding
on top of a lost bit is still wrong by up to 1 ULP.

**Done** as `#FROUND 2` (`81f5f25`, `755b758`). Unbiased on varying data,
measured 2026-10-18 by the fixture `cmm_fround_mean`: 1024 additions of
pseudo-random `r / 256` (16-bit xorshift) to an accumulator held in
[2^20, 2^21), where each addition rounds away 6 bits. The error is computed
exactly on the processor and printed every 32 additions; `model.py` in the
fixture computes the same lines from the rounding definition, and every
simulated line matched at both levels:

| level | error after 1024 additions | along the way |
|---|---|---|
| `#FROUND 2` (nearest even) | -10 ULP | both signs, between -10.7 and +2.5 ULP |
| `#FROUND 1` (truncation) | -490 ULP | always down, about -0.48 ULP per addition |

A random walk of 1024 errors uniform in ±½ ULP has a standard deviation of
√(1024/12) ≈ 9.2 ULP, so -10 ULP is about one deviation; truncation is the
expected -½ ULP per step. The regress checks the golden against `model.py`
(step 4a2b of `Scripts/regress.sh`), so the golden cannot be blessed from a
wrong run.

### 1.3 Exponent overflow / underflow silently wraps (bug)

Only `ula_scl` saturates (`ula.sv:921-925`). Everywhere else the exponent is
computed modulo 2^NBEXPO:

- `ula_fmlt` `ula.sv:368` `e_out = e1 + e2 + MAN` — two small numbers (e ≈ −120
  each) multiply to e = −217, which wraps to **+39**: a tiny product becomes
  huge.
- `ula_fdiv` `ula.sv:417`, `ula_fadd` `ula.sv:321` (`e_in + 1` at the top of the
  range), `ula_norm` `ula.sv:233` `exp - sh` (a small difference of two small
  numbers wraps upward).
- `ula_f2i` `ula.sv:629` `m_ext << shift` wraps for |x| ≥ 2^(NUBITS−1).

Needed: overflow → saturate to the largest magnitude; underflow → flush to
canonical zero; F2I → saturate. Cheap (a compare on the wide exponent sum, as
`ula_scl` already does). Without this, "more exponent bits" only moves the
cliff; with a short `NBEXPO` (the 16-bit fixtures use 5) the cliff is close.

**Done** as `#FROUND 1`. The format guard that went with it (TODO item 3) is
asmcomp's, closed 2026-10-18: `eval_fp_check` stops on `NUBITS !=
NBMANT+NBEXPO+1` and on `NBMANT >= 2^(NBEXPO-1)` (with no hidden bit 1.0 is
2^(NBMANT-1) x 2^-(NBMANT-1), and that exponent has to fit), but only when the
program uses float: a float opcode in the final assembly (checked in
`eval_finish`, before the `.v` is written) or a float word in data memory
(checked by `f2mf`). A processor without float takes any NBMANT/NBEXPO: a
16-bit integer program with the defaults 23/8 was refused before.

Measured before choosing asmcomp over a guard in the HDL: an integer-only
processor elaborated with the formats 10/5, 23/8, 40/20 and 3/2 under a 16-bit
word gives the same simulation (Icarus) and elaborates in Verilator. Outside
the float `generate` blocks NBMANT/NBEXPO size only three unused wires
(`ula.sv`, `e_out`, `dn_m_big/small`) and the waveform's float view
(`YANC_SIM_VIS`), which selected fields out of the word (Icarus "@* found no
sensitivities", Verilator `SELRANGE`). That view is now generated only when the
format fills the word, and stays at zero otherwise. Fixtures: `cmm_nofloat`
(accepted), `NegTests/fpfmt_sum.cmm` and `fpfmt_expo.cmm` (refused, regress
step 4b2).

### 1.4 `I2F` uses only `NBMANT` bits (`TODO.md` item 2) and rounds nothing

`ula.sv:1195,1201` pass `in[NBMANT-1:0]`; `ula_i2f` (`ula.sv:591-606`) negates and
normalises. Converting the full `NUBITS` range means normalising a
`NUBITS`-bit magnitude and rounding it to `NBMANT` bits — the same
round-after-normalise block as 1.2, so implement them together.

### 1.5 Constant encoding on the host loses bits today

**Fixed (TODO item 5, closed 2026-10-21).** One exact encoder,
`Compilers/common/yanc_num.c`, in asmcomp and cmmcomp (cppcomp writes 17 digits for it): decimal text
to the SAPHO word through big integers, to nearest, ties to even, no host float.
cmmcomp reads every C float literal and splits a complex literal on its text;
asmcomp refuses `NUBITS > 32`. `Scripts/check_yanc_num.py` holds the encoder to
an exact model and `Scripts/check_const_e2e.py` the whole path, source to
`.mif`, in four formats (regress step 4a1). What follows is the state before.

`ASMComp/Sources/t2t.c:39-100 f2mf()` and its copy
`CMMComp/Sources/variaveis.c:164-204` (diagnostics only):

- `t2t.c:41` `float f = atof(va)` — the literal is rounded to a **24-bit**
  host float first. `#NBMANT` above 23 gains nothing; below 23 the value is
  rounded twice (`atof` to 24 bits, then `t2t.c:76-79` to `nbmant`).
- `t2t.c:77-79` rounds half-**up** on a single carry bit, with no sticky bits
  below it — not round-to-nearest-even.
- `t2t.c:45-51` IEEE unpack with hard 31/23/0xFF/127/0x007FFFFF; `t2t.c:70`
  special-cases `nbmant == 23`; `t2t.c:76` `sh = 23-nbmant+sh` goes negative
  (UB) for `nbmant > 23`.
- `t2t.c:39,98-100` the result is an `unsigned int` — the word cannot exceed 32
  bits regardless of anything else.
- `CMMComp/Sources/t2t.c:63-68` — a **complex** literal is split with
  `sscanf("%f %f")` + `sprintf("%f")`: 6 decimal places. `comp c = (1e-8, 2e-8)`
  becomes `(0.000000, 0.000000)` today, at any `NBMANT`. Split the source text
  instead of parsing it.
- `CPPComp/Sources/codegen.c:825` prints floats as `%.20f`: anything below
  ~1e-20 becomes `0.0` (`Includes/limits:24` `min() = 1e-30f` is already 0),
  anything above ~1e75 overflows `buf[96]`.
- `ASMComp/Sources/ASMComp.l:38` and `APPComp/Sources/app.l:10` `FLNUM` do not
  accept an exponent, which is *why* cppcomp prints `%.20f`. Accepting
  `[eE][-+]?[0-9]+` in both lexers (and `CMMComp.l:60`) removes the constraint.

Needed: one shared, correctly rounded (ties-to-even) decimal→target encoder,
independent of host `float`/`double`, used by asmcomp (encoding) and by
cmmcomp/cppcomp (range checks, diagnostics, the `f2mf(0.0)` pattern that
`codegen.c:337-338` hard-codes as `0x40000000`). See §3.

### 1.6 Library accuracy is pinned to ~23 bits

- `CMMComp/Includes/float_{sin,exp,log,atan,tan,sqrt}.asm` — polynomial fits
  with stated errors of 1.6e-6 … 6.5e-7 (≈20 bits), coefficients with 10–12
  significant digits (≈35–40 bits). `stdlib.c:1626,2276,2298` π/2, π with
  10–12 digits.
- `CPPComp/Includes/cmath:12` — `sqrt` = Newton with a fixed **24** iterations;
  no `exp/log/sin/cos/pow` at all in the C++ runtime.

Needed: coefficient tables and iteration counts selected by `nbmant` (or a
second, wider table set), and π/e/ln2 with ≥ 40 digits. Independent of the
HDL work; only matters once 1.1–1.5 are in.

### 1.7 Negative zero is not equal to zero

`EQU` is bitwise (`ula.sv:824`). `F_NEG`/`F_SGN` produce `{1, 100…0, 0}`, so
`-0.0 == 0.0` is false and `x - x` (positive zero) does not compare equal to
`-(x - x)`. Canonicalise zero in `ula_fneg`/`ula_fsgn`, or mask the sign in
`EQU` when the magnitude is zero.

### 1.8 (Optional, format change) hidden bit

A normalised mantissa always has its top bit set; storing it wastes one bit.
IEEE-style implicit-one would give +1 bit for free at every width, but changes
the format everywhere (HDL, `f2mf`, `mf2f`, `comp2gtkw`, the `real` monitors,
all goldens). Worth deciding *now*, before the encoder of §3 is written, and
before anyone generates hardware that other projects store data from.

### 1.9 Diagnostics that keep working

`delta_float`/`delta_int` (`ula.sv:1400-1444`) and the float mirrors emitted by
`hdl.c:311-351` reconstruct values as Verilog `real` (a 53-bit double): exact
up to `NBMANT ≤ 53`, approximate above — acceptable for a waveform aid.
`regress.sh:703` compares decimal text byte-for-byte, so it is width-agnostic.

---

## 2. Generalising `NBMANT` / `NBEXPO` — what breaks, by layer

### 2.1 HDL — parametric, with a handful of scaling issues

Everything on the datapath is sized by `NUBITS`/`NBMANT`/`NBEXPO`
(`processor.sv:115-117` → `core.sv:857-861` → `ula.sv:961-966`). What remains:

| Item | Where | Effect |
|---|---|---|
| Normaliser is a linear mux chain with widening comparators | `ula.sv:236-244` | depth O(MAN), area O(MAN²); at 52 bits it dominates Fmax. Replace with a log-depth leading-zero counter + barrel shifter |
| Combinational divider `(2·MAN−1)/MAN` bits | `ula.sv:413-414` | 103/52-bit combinational division at MAN=52 is not synthesisable at any useful clock; needs a multi-cycle (or pipelined) divider and a `busy` handshake in `core.sv` |
| Combinational multiplier `MAN×MAN` | `ula.sv:372` | fine for DSP blocks up to ~54 bits (several DSPs); check Fmax |
| `NUGAIN` untyped parameter | `processor.sv:129`, `core.sv:490` | a 32-bit `integer`; `ula.sv:966` declares it `signed [NUBITS-1:0]`. Type it in all three |
| Three inconsistent default sets | `processor.sv:115` NUBITS=16, `core.sv:477` 32, `ula.sv:963` 32; asmcomp `eval.c:37-39` 23/16/6; cmmcomp `diretivas.c:21-22` 16/6; cppcomp `config.h:15-22` 32/23/8 | harmless while every flow passes explicit values; unify anyway |
| ~~No invariant check in HDL~~ | — | **done 2026-10-18 in asmcomp instead** (`eval_fp_check`): both conditions, only when the program uses float; the HDL elaborates any format, see 1.3 |
| Verilog `real` monitors | `ula.sv:1400-1402`, `hdl.c:325,351,424` | exact only to 53 bits (see 1.9) |
| `hdl.c:374,447` comp mirror header `{8'd nbmant, 8'd nbexpo, …}` | caps at 255 bits each — fine; `comp2gtkw.c:54-64` reads it |
| `hdl.c:405` `real … = %f` with `mf2f()` | float-array initial values printed with 6 decimals from a host `float`; emit `sm*2.0**e` instead |
| `hdl.c:694` `$fscanf("%d")` into a `[nubits-1:0]` reg | verify with Icarus for > 32 bits (it should work; Verilator path is the harness, §2.6) |
| `ula_scl` `EMAX = (1 <<< (EXP-1)) - 1` | `ula.sv:922` | 32-bit integer shift; only breaks for NBEXPO > 32 — irrelevant |
| Opcode / ALU-op fields | `instr_dec.sv:167,403`, `core.sv:704` 6-bit `ula_op`; `instr_dec.sv:181-342` 7-bit opcode literals | unrelated to word width; noted because 108/128 opcodes and 52/64 ALU ops are used |

### 2.2 ASMComp — the actual ceiling

| Item | Where |
|---|---|
| `itob(int x, int w)` — every `.mif` word passes through a host `int`; `w > 31` only sign-extends | `t2t.c:17-32` (identical copy `CMMComp/Sources/t2t.c:20-38`) |
| `f2mf` — host `float`, `unsigned int` result, IEEE constants, `nbmant==23` special case, negative shift for `nbmant>23`, `1 << (nbmant+nbexpo-1)` UB at ≥ 34 bits | `t2t.c:39-100` |
| `mf2f` — `char exb[64]`, `char mab[64]`, `int m = strtol(mab, 2)`, host `float` result | `t2t.c:104-129` |
| every constant's encoded word stored as `int` | `variaveis.c:21,56-63,87,92-96` |
| int-literal range check `(int)pow(2, nubits-1)` — exact at 32, garbage above | `array.c:48-53` |
| float-literal range check in host `float` — saturates to ±inf once the target exceeds host range (nbexpo ≳ 9) | `array.c:76-78,168-169` |
| format validation (`eval_fp_check`, 2026-10-18): `nubits == nbmant+nbexpo+1` and `NBMANT < 2^(NBEXPO-1)`, when the program uses float; still no maximum | `eval.c` |
| `nbopr = ceil(log2(...))` — fine; `NBITS_OPC 7` — fine | `eval.c:6,254` |
| no exponent notation in `FLNUM` | `ASMComp.l:38`, `app.l:10` |

APPComp itself has **no** width dependence (`app.l:24-26`, `eval.c:86-88` pass
the directives through as strings).

### 2.3 CMMComp

| Item | Where |
|---|---|
| second `f2mf` copy (diagnostics + range check), host `float` | `variaveis.c:164-204,212-227` |
| int-literal max `(int)(pow(2, nbmant+nbexpo)-1)`, `atoi` | `variaveis.c:146-147` |
| constant folder in `long` (32-bit on Windows), `atol`, `(long)1 << (nbmant+nbexpo)` — UB from 31 bits | `ast.c:391-431` |
| `pow(x, n)` unroll driven by host `long` | `stdlib.c:966,988-1001` |
| complex literal through `%f` (6 decimals) | `t2t.c:58-70` |
| `NUBITS` directive value is discarded (`t = 0`); only `nbmant`/`nbexpo` are kept, no validation | `CMMComp.y:179-181`, `diretivas.c:36-44` |
| polynomial tables / π digits | `Includes/float_*.asm`, `stdlib.c:1626,2276,2298` (see 1.6) |
| 20-bit source-line table (`itob(…,20)`) | `global.c:265,320` — unrelated to the word, fine up to 1M lines |

### 2.4 CPPComp

| Item | Where |
|---|---|
| constants are `long ival` / `double fval`; literals via `(long)strtoull` — on Windows `long` is 32-bit, so `0xFFFFFFFF` → `-1` and anything wider is truncated silently | `ast.h:58-59`, `CPPComp.l:233-235`, `CPPComp.y:755-756` |
| emitted with `%ld`; `1L << (g_nubits-1)` for unsigned compare and `udivmod` | `codegen.c:817,1160,1311,1400,1482-1483,2671` |
| `const_eval` and the `#if` evaluator fold in host `long` with host semantics (no wrap to NUBITS, cast ignored, arithmetic `>>` for unsigned) | `CPPComp.y:683-742`, `cpppp.c:350-458` |
| struct/bitfield layout sealed at parse time with fallback **16**, not `CFG_NUBITS` | `CPPComp.y:495,567,604,1012,1040,1073,1351,1378`, `types.c:138` |
| `derive_ieee(w)` already knows 16/32/64 splits; `NBMANT`/`NBEXPO` pragmas are otherwise pure pass-through, unvalidated | `codegen.c:2436-2456`, `CPPComp.l:124-126` |
| `%.20f` float emission | `codegen.c:818-833` (see 1.5) |
| `double`/`long long` silently become one word — fine when the word is wide, but keep it documented | `CPPComp.y:664-677` |
| `Includes/`: `limits` hard-codes 1e30/1e-30/1e-7; `cstdint` all `int`; `cstring` assumes 4 bytes/word (`n >> 2`) while `sizeof` is in words; `cmath` sqrt 24 iterations | `Includes/limits:22-26`, `cstdint:5-12`, `cstring:8,14`, `cmath:12` |
| `NTP_BASE 0x7F000000` sentinel collides with real literals in a wider word | `ast.h:162` |

### 2.5 Scripts, harness, tests

| Item | Where |
|---|---|
| Verilator harness: inputs/outputs are host `int`; `(int)top->out` truncates; `top->in`/`top->out` change C++ type with width (`IData`→`QData`→`VlWide`) | `Tests/Verilator/sim_main.cpp:45-48,55,57,79,102-103` |
| `-Wno-WIDTH` silences every width mismatch — turn it on while widening | `run_verilator_step.ps1:45-51`, `regress.sh:670-680` |
| `comp2gtkw.c`: mantissa in `int` (`strtol`), result in host `float`, `re/im[64]` | `Scripts/comp2gtkw.c:10-34,45-46` |
| `regress.sh` `CFG_NUBITS/NBMANT/NBEXPO` defaults 32/23/8 for the cppcomp build | `Scripts/regress.sh:109-116` |
| fixtures only exercise 16/10/5, 23/16/6, 32/23/8 — nothing above 32 | `Compilers/CMMComp/Tests/*/Software/*.cmm` |
| project top-levels hard-code `[31:0]` (DTW, PulseSim, ResetCheck) — project-specific, leave | `Tests/DTW/TopLevel/*.v`, `Tests/PulseSim/TopLevel/generate_random_32.v` (PulseSim removed since, #108) |

### 2.6 Critical-path depth of the ALU

Measured 2026-09-14 on the shipped `ula.sv` (with `FROUND`), Yosys 0.56
`synth -flatten; abc -lut 4; ltp -noff`, 32/23/8. Depth = longest topological
path in LUT4 levels; a technology-neutral proxy (on an FPGA the dividers map
partly onto carry chains, which are faster per level than the rest).

**Methodology caveat (found 2026-09-15):** Yosys' `synth` runs SAT-based
resource sharing (`share`), which merges mutually exclusive operators — e.g.
`F2I`'s shifters with the normaliser's — into one unit behind input muxes.
That saves area but lengthens the path, and Quartus/Vivado do not do it. The
table below was taken **with** sharing; the whole no-divider ALU at level 0 is
40 levels with `synth -noshare` (not 47), and adding `F2I` to the normalised
operators costs 0 levels instead of +11. Single-operator rows are unaffected
(nothing to share). Re-measured figures without sharing are marked *(ns)*.

| operators instantiated | LUT4 | depth L0 | depth L1 | depth L2 |
|---|---|---|---|---|
| `F_ADD` (+`F_SU1`/`F_SU2`) | 684 / 730 / 907 | 37 | 37 | **51** |
| `F_MLT` | 1708 / 1725 / 1838 | 38 | 40 | **49** |
| `MLT` (int) | 1476 | 23 | | |
| int + float, no divider | 4117 | **47** *(ns: 40)* | 57 | 56 |
| int + float + `DIV`/`MOD` | 6012 | **385** | 385 | |
| `DIV` + `MOD` alone | 1962 | **387** | | |
| `F_DIV` alone | 2700 | **508** | | |
| int + float + every divider | 8531 | **546** | | |

Two conclusions:

- **The combinational dividers set the clock.** 47 levels without them, 385–546
  with them: a processor that uses `DIV`/`MOD`/`F_DIV` runs at roughly a tenth
  of the clock of one that does not (a 5–10× factor once carry chains are
  accounted for). Because the ALU only instantiates the operators a program
  uses, programs without division are unaffected. `ula_out` also drives the
  `JIZ` decision (`if_acc = |ula_out`), the `LDI` address and the `SET`
  data combinationally, so the ALU depth bounds the fetch path too. A
  multi-cycle divider (global stall: enable on `pc`, `ula_op`, `racc`, both
  stacks, `popr`/`stkr`, `req_inr`/`ior`, `en_out`/`addr_out`/`req_in`,
  `mem_wr`, `pc_load`, `isp_push/pop`; interrupt held off during the stall)
  would work architecturally and touch no compiler — the core has exactly one
  instruction in execute and every consumer of `ula_out` is either a register
  or a combinational function re-evaluated each cycle. It is ruled out by
  design (the ALU stays combinational, then without exception; the dividers
  were later cut into stages).
- **Level 2 costs depth, level 1 does not.** The round-to-nearest stage adds
  ~14 levels to `F_ADD` and ~11 to `F_MLT` (+30–38 %): the sticky bit uses a
  second barrel shifter in `ula_denorm` and the incrementer sits after the
  normaliser. Level 1 is free on the isolated operators but the full
  no-divider ALU goes 47 → 57, pointing at the saturation compares of
  `ula_norm` (levels 1 and 2). Area was +5 %, depth is the real price — TODO
  item 8.

### 2.7 ALU efficiency review (area and depth, operator by operator)

Reviewed 2026-09-14 after the depth measurements of §2.6. Everything below
keeps level 0 bit-identical (the ~50 C± goldens are the proof); the gains are
estimates to be confirmed with `ltp`/`stat` and, for Fmax, with Quartus.

**Float add path (`ula_denorm` → `ula_fadd` → `ula_norm`)** — measured per
block at 32/23/8 (LUT4 levels, level 0 / level 2): `ula_denorm` 18 / 22,
`ula_fadd` 16 / 22, `ula_norm` 8 / 18. The depth is in the denormaliser and
the adder — five adders in series where the arithmetic needs one:

| today | better | gain |
|---|---|---|
| `eme = e1-e2`, then `shift = -eme` in series (`ula.sv` `ula_denorm`) | `e1-e2` and `e2-e1` in parallel, pick by sign | −1 adder level |
| two W-bit barrel shifters, only one ever shifts | swap operands by the exponent sign, one shifter (F_SU*/compare fix the sign afterwards) | −15 % F_ADD area, −1 level |
| both operands converted to two's complement (`sm = s ? -m : m`), added, converted back (`m = soma<0 ? -soma : soma`) | sign-magnitude adder: equal signs add magnitudes; different signs compute `a-b` and `b-a` in parallel and keep the positive one (sign from the carry) | −2 adder levels (≈ −8 LUT levels), −2 adders of area |
| `ula_norm` leading-zero count = linear chain of W−1 `ula_nmux` | **measured, not worth it**: `abc` already rebuilds the chain (constant data inputs) into a balanced priority encoder — `ula_norm` alone is 8 levels at 32/23/8. A log-depth tree was implemented and reverted: 32 bits ±0 levels, +1 % (level 0) / +7 % (`F_ADD`, level 2) area; 64 bits −4 levels, ±0 area. Revisit only with the 64-bit work. **Later (2026-10-17): the tree is in** (`ula_lzc`, item 29 step 4): neutral on the `sapho_all` fit (31.54 -> 31.82 MHz, 3,507 -> 3,535 ALMs, one seed each, within noise); kept by Luciano for its log depth | none at 32 bits |
| `F_MLT` / `F_DIV` traverse the shared LZC through `norm_mux` although at levels ≥ 1 they arrive pre-aligned | LZC + shift only on the `F_ADD`/`I2F` branch, before the mux; `F_MLT`/`F_DIV` enter the shared round/saturate stage directly | −10…15 levels on `F_MLT`/`F_DIV` |
| exponent: `e + carry` (fadd), `exp - sh`, `+ rc`, then `> EMAX` / `< EZERO` compares, all in series | one adder with folded operands; overflow/underflow decided from `exp` and `sh` in parallel with the shift | −3…4 levels (this is what the §2.6 47 → 57 step is) |
| level-2 sticky = second barrel shifter (`m_ext << (W-shift)`) | thermometer mask of `shift`, AND, OR-reduce | −5 levels, −W·log W area |
| level-2 increment in series after the shift | `mnt + 1` computed in parallel, carry-select on the rounding decision | −1 adder level |

**Comparisons.** ~~`F_LES`/`F_GRE` go through the denormaliser and a
subtraction.~~ **Done (step 3, below):** the order of canonical (normalised)
operands is lexicographic on `{sign, exponent, mantissa}` — no shifter, no
adder.

**Dividers.** `ula_fdiv` uses `/` on a `2·MAN`-bit dividend, so the synthesiser
builds a 45-row array and a 45-bit quotient — but a normalised divisor
(`m2 ≥ 2^(MAN-1)`) guarantees the quotient fits `MAN+1(+G)` bits, so only
`MAN+1+G` rows are ever non-trivial. An explicit restoring array with exactly
those rows is ≈ half the area (2700 → ~1400 LUT4) and half the depth
(508 → ~260 levels), and its last partial remainder is the exact sticky of
§1.5 / TODO item 2(a) for free. ~~The integer `DIV` and `MOD` are two separate `/` and `%` arrays (1962 LUT4
together); one explicit array yields both quotient and remainder — half the
area, same depth.~~ **Measured 2026-09-17, and the estimate was wrong: they are
not two arrays.** Yosys (no sharing pass) gives `DIV` alone 1796 LUT4 / 373
levels, `MOD` alone 1863 / 385, and both together **1914 / 388** — the marginal
cost of adding `MOD` to a processor that already divides is 118 LUT4 (6 %), not
another array. The synthesiser already derives both from one structure, and
Quartus is expected to do the same (its divider primitive emits quotient and
remainder), though that is unverified. So step 4b buys no area.

What it would still buy is **defined division by zero** (§1.6 of the audit),
and that is not free either: guarding `/` and `%` with a ternary was measured
at **+80 %** (`DIV`+`MOD` 1914 → 3436, the whole integer ALU 3983 → 5452),
because the guard stops the tools from sharing the one divider. A defined
by-zero therefore has to come from the explicit array itself, which yields
quotient and remainder together and can mux both at one place.

Two traps found while measuring, both recorded in `Scripts/hw/tb_alu.v`:
a ternary whose other operand is unsigned (`{NUBITS{1'b1}}`) makes the whole
expression unsigned, so `in1 / in2` silently becomes an UNSIGNED division —
wrong for every negative dividend (`-1e12 / 7` came back as
`(2^64 - 1e12) / 7`). The same measurement first blamed Icarus for miscomputing a
64-bit signed divide in a continuous assign; that was this trap, not Icarus.

The width sweep (Icarus 13.0, Verilator 5.048, Python-bigint oracle, 3000
vectors per width, every integer operator in both a continuous assign and a
procedural block) found what Icarus really gets wrong: **unsigned `/`** from 36
bits up in a continuous assign and from 64 bits up in a procedural one, and
**procedural signed `/`** above 64 bits. Continuous signed `/`, at the time
the only division form the HDL used (`ula_div`, `ula_nrm`; `F_DIV` is an
explicit array), is right at 32/64/128/256, as is every other operator
(since the dividers were cut into stages, `DIV`/`MOD` are an explicit array
too; note of 2026-10-27, issue #29; `ula_nrm` became a shift on 2026-11-08,
issue #160, and the one `/` left is `ula_frot`'s halving of an exponent); procedural `/` is also
the only slow one (~52 ms per 256-bit divide). Verilator is right everywhere
except `INT_MIN / -1` at exactly 32 and 64 bits, which it returns as 0 (a guard
against the host's divide trap) where Icarus returns `INT_MIN`, so the two
simulators already disagree on that `DIV` today.

**Shifters.** ~~`SHL`, `SHR`, `SRS` are three separate 32-bit barrel
shifters; `ula_f2i` has two (`<<` and `>>` selected by the exponent sign);
`ula_denorm` has two.~~ **Done (steps 1 and 5, below):** one right shifter
with bit reversal on the way in and out (free wiring) serves `SHL`/`SHR`/`SRS`,
one serves `F2I`, one the denormaliser. The "≈ 3 × 160" estimate above was
wrong in an instructive way: `abc` was already merging most of `SHR` and
`SRS` and the shared "amount ≥ 32" detect, so the three separate shifters
cost 504 LUT4, not 640, and the saving is −28 %, not −50 %.

**`ula_nrm` (`NRM`, `norm()`): `in / NUGAIN`.** A division by a *parameter*.
~~With any other value the synthesiser infers a full 32-bit divider (≈ 390
levels).~~ **Measured 2026-09-18 (Yosys, no sharing, 32 bits):** 64 → 152 LUT4
/ 12 levels, 128 → 147 / 11; **100 → 406 / 70**, 3 → 264 / 38. Not the full
divider (Yosys turns division by a constant into a reciprocal structure), but
2–3× the depth of the whole no-divider ALU (36 levels), so a stray `#NUGAIN`
would halve the clock. **Done (step 6):** `asmcomp` refuses a `NUGAIN` that is
not a power of two — the one gate every front end passes through — and
`cmmcomp` refuses it with the source line; the defaults are 64 in `asmcomp`
and the HDL and 128 in `cppcomp` and every fixture, still to be unified (item
7).

**Fine as is.** `ula_mux` (a 52-way case per bit; unused inputs are `x` and get
pruned, the synthesiser makes an AND-OR), the integer `ADD`/`MLT`/logic/compare
operators, `LAN`/`LOR`/`LIN` zero detects, `SGN`/`ABS`/`NEG`, `F_SGN`/`F_ABS`/
`F_PST`/`F_NEG`, `F_SCL`, `XPO`, `F_ROT`, the level ≥ 1 `I2F` (a 9-bit priority
encoder), the `ula_fmlt` exponent (`e1+e2+MAN` is one 3-input adder after
synthesis), the sim-only monitor block (never synthesised).

**Step 1 done (2026-09-15, sign-magnitude adder, one shifter, parallel
exponent differences, one comparison unit):** measured without sharing at
32/23/8, level 0: `F_ADD` 684 / 37 → 628 / 35; `F_LES`+`F_GRE` 439 / 22 →
314 / 20; whole no-divider ALU 4297 / 40 → 4209 / 36 (−10 % depth, −2 %
area); level 2 `F_ADD` 902 / 51 → 812 / 50; 64/52/11 `F_ADD` 1636 / 64 →
1519 / 52. Every golden unchanged at every level. The depth gain is smaller
than the adder count suggested because `abc` already merged part of the
two's-complement conversions into the carry logic.

**Quartus confirmation (Prime Lite 24.1, Cyclone V 5CSEMA5F31C6 C6, slow
85 °C model, `HIGH PERFORMANCE EFFORT`, generated `<proc>.v` + `.mif` as the
top):**

| processor (regress build) | operators | before | step 1 |
|---|---|---|---|
| `cmm_cexp` (complex exp: 18 `F_ADD`, 35 `F_MLT`, no divider) | float, no `F_DIV` | 45.09 MHz, 733 ALMs | **50.98 MHz** (+13 %), 713 ALMs |
| `cmm_fround0` (has `one / 1.5`) | level 0 with `F_DIV` | 8.05 MHz, 1733 ALMs | 8.08 MHz, 1743 ALMs |
| `cmm_fround2` | level 2 with `F_DIV` | — | 6.85 MHz, 2059 ALMs |

The divider sets the clock exactly as §2.6 predicted: a processor that
divides runs at ~8 MHz on this device, one that does not at ~50 MHz (5.5×);
the adder work is invisible where `F_DIV` is present. Level 2 costs −15 %
Fmax and +18 % ALMs on the dividing processor (the three extra quotient bits
and the rounding stage are on the divider's path).

**Step 2 done (2026-09-15):** `F_MLT`/`F_DIV` bypass the leading-zero count
at levels ≥ 1, carry-select exponent and range check, thermometer-mask sticky.
Level 0 is untouched by construction (all changes sit in `FROUND >= 1`
branches) and Quartus confirms it: identical 713 ALMs / 50.98 MHz. At levels
≥ 1 the bypass assumes normalised operands (then the product/quotient has at
most one leading zero, which the operator's top-bit mux already removes).
Every value the ALU produces at those levels is normalised or canonical zero;
the only denormals were assembler-encoded constants / initial array data below
the smallest normal number, 2^(NBMANT-1) · 2^(-2^(NBEXPO-1)) — 1.2e-32 at
32/23/8, but **0.0078 at 16/10/5**. The encoder now flushes them to zero at
levels ≥ 1 (and `cmmcomp` warns), so the bypass is correct by construction.
The flush is the constant counterpart of what the ALU already does at those
levels with any result below the smallest normal; at 16/10/5 it means
constants like `0.001` become 0 — the format simply has no normal numbers
below 0.0078 (integer mantissa, unbiased 5-bit exponent).

Found on the way, fixed at every level: the encoder skipped the denormal shift
for 23-bit mantissas (`1e-33` was encoded as `1.6e-32`) and shifted by 32+
bits (undefined in C, garbage instead of 0) far below the range.

**Step 3 done (2026-09-16):** `F_LES`/`F_GRE` compare the raw words
lexicographically — the magnitude key is `{exponent with its sign bit flipped,
mantissa}` (the format has no hidden bit, so every normalised mantissa has its
top bit set and the unsigned order of that key is the order of the
magnitudes), and the sign selects or reverses it. Zeros are handled before the
key: a zero mantissa is the value zero whatever the exponent field carries
(level 0 does not canonicalise zeros), so it is forced to the bottom of the
order with its sign ignored — `+0 == -0`, as with the old subtraction. With no
consumer left, the `swap` output of `ula_denorm` is gone and `F_LES`/`F_GRE`
no longer instantiate the denormaliser at all. Yosys, no sharing, 32/23/8:
comparisons alone 314 / 20 → **132 / 10** at level 0 and 403 / 18 → **132 /
10** at level 2 (below the ≈ 60 LUT4 guess above only because the key compare
is 31 bits wide, not the mantissa's 23); the whole float no-divider ALU pays
+1.8 % (level 0) / +2.3 % (level 2) LUT4 at the same depth, since there the
comparator used to ride on the adder's denormaliser and was never the critical
path. `F_ADD` alone measured 627 → 638 LUT4 for a logically identical netlist,
which sizes the `abc` noise on these numbers. Every golden unchanged
(125/125).

One corner changes, in the right direction: at levels 0 and 1 (no G bits) the
old compare aligned the smaller operand out of existence, so any value more
than `NBMANT` binary orders below the other compared **equal** to it — most
visibly `x < 0.0` was false for `|x| < 2^-NBMANT`. The lexicographic compare
orders them. At level 2 the sticky bit already prevented it.

**What the lexicographic order assumes (2026-09-16).** Every word the machine
holds has a normalised mantissa **or** the minimum exponent: `ula_norm`
normalises every result, and `f2mf` clamps every denormal to the same minimum
exponent ([`t2t.c`](https://github.com/nipscernlab/yanc/blob/main/Compilers/ASMComp/Sources/t2t.c) `while (e < -pow(2,
nbexpo-1))`). That clamp is what keeps the order exact for denormals: sharing
one exponent, they are ordered by mantissa, and any normal number at that
exponent is larger than all of them. An unnormalised mantissa at a larger
exponent would be misordered — the old aligned compare handled those, this one
does not — but only an input port writing raw bits can produce one, and at
`#FROUND >= 1` the same words already break `F_MLT`/`F_DIV`, which assume
normalised operands (step 2). Measured with
[`Scripts/hw/tb_alu.v`](https://github.com/nipscernlab/yanc/blob/main/Scripts/hw/tb_alu.v), 4000 pairs per format against
real-valued arithmetic: **0 errors in every format the machine can hold**
(8/4/3, 16/10/5, 32/23/8, 64/52/11); on arbitrary words, the new compare
disagrees with the true value 3–101 times per 4000 (and the old one 0–130 —
worse than the new one at 8/4/3, where the alignment loses bits).

**Unit testbench (2026-09-16).** [`Scripts/hw/tb_alu.sh`](https://github.com/nipscernlab/yanc/blob/main/Scripts/hw/tb_alu.sh)
runs the shared shifter, `F2I` and the comparison in four formats × three
levels, against references derived in the testbench (`<<`/`>>`/`>>>`, a native
two-direction shift model, real arithmetic) — never blessed output. Five
injected mutants (SRS fill zeroed, output reversal dropped, `F2I` directions
swapped, `-0` sign kept, exponent sign not flipped) are each caught, in the
right block. This is the seed of the ALU testbench (`Scripts/hw/tb_ula.v`, since written); the
operators still covered only by goldens (`F_ADD`, `F_MLT`, `F_ROT`, `F_SGN`,
`I2F`, the `_M` variants) are the work that remains there.

**Step 4 (F_DIV) done (2026-09-15):** explicit restoring array with
`NBMANT+1(+G)` rows instead of `/` (one row per dividend bit). Yosys, no
sharing, 32/23/8: level 0 2678 / 511 → 1825 / 339; level 2 2243 / 396 →
1983 / 384. Less than the "half" estimated: each hand-written row maps a
little deeper than the rows `/` infers, so the depth gain is ~1/3 rather than
1/2 at level 0 and small at level 2 (where the rounding stage after the array
also counts). Quotient identical to `/` at levels 0/1 on 20 000 random
operands (32/23/8 and 16/10/5); at level 2 the remainder gives the exact
sticky, closing TODO item 2(a). Division by zero saturates at levels ≥ 1.
Quartus (Cyclone V C6), `cmm_fround0` (level 0, uses `F_DIV`): 8.08 →
**14.34 MHz** (+77 %), 1743 → 1323 ALMs — on the FPGA the carry chains make
the saved rows count more than the LUT-level proxy suggested.

**Step 5 done (2026-09-16):** one right shifter for `SHL`/`SHR`/`SRS`
(`ula_shift`): `SHL` reverses the word on the way in and out (wiring, two
muxes), `SRS` differs from `SHR` only in the bit that enters from the top
(the sign instead of zero), carried by widening the word by that one bit and
shifting it as a signed value — so an amount ≥ `NUBITS` still gives all zeros
or all sign bits, as `<<`/`>>`/`>>>` do. `ula_f2i`'s `<<`/`>>` pair became one
`>>` with the same reversal, selected by the exponent sign. The selects are
parameter constants whenever a shift is the program's only one, so the muxes
fold and that processor builds exactly the shifter it built before — this was
measured, not assumed: with a live `op == SHL` select an `SHL`-only processor
cost +19 % (252 vs 211 LUT4); with the constant select 209. Yosys, no sharing,
32/23/8, level 0: `SHL`+`SHR`+`SRS` 504 / 9 → **363 / 9**; each shift alone
unchanged (`SHL` 211 → 209, `SHR` 213 → 213, `SRS` 273 → 273); `F2I` 387 / 19 →
350 / 19 (level 2: 388 / 18 → 357 / 19, the input mux is not absorbed into the
first shifter stage there — one level on a block that is 30 below the ALU's
critical path); integer no-divider ALU 2227 / 23 → 2118 / 23; float
no-divider ALU 2615 / 37 → 2541 / 37 (level 2: 3041 / 50 → 3004 / 51); whole
no-divider ALU 4225 / 36 → 4075 / 36 (level 2: 4265 / 50 → 4024 / 51). The
±1 level at level 2 on the full ALU is `abc` scatter, not the `F2I` change:
the same tree with the old two-shifter `F2I` measured 4034 / 51 (and 3051 /
**52** on the float set), i.e. equal or deeper. Every golden unchanged.

**"Pay only for what you use" audit (2026-09-15):** every float block is
behind a `generate` on the program's opcodes — denormaliser, adder, comparator
unit, multiplier, divider, `I2F`, `F_ROT`, the normaliser itself. One gap was
found and closed: the leading-zero counter inside `ula_norm` existed even in
processors whose only normalised operators take the direct path (`F_MLT` /
`F_DIV` at levels ≥ 1), and the synthesiser did **not** prune it through the
`x` inputs: an `F_MLT`-only processor at level 2 measured 1827 → 1658 LUT4,
50 → 38 levels once the counter was gated by a parameter derived from the
opcodes (`LZC`), with a matching `DIR` parameter for the direct path.
Lesson: never rely on `x`-pruning for a block that has real inputs — gate it
structurally. To time
level 2 on a division-free processor, `cmm_cexp`'s generated top was rebuilt
with `.FROUND(2)` (the `.mif` stay valid — `FROUND` does not change the
encoding):

| `cmm_cexp`, Cyclone V C6 | Fmax | ALMs |
|---|---|---|
| level 0 | 50.98 MHz | 713 |
| level 2, step 1 | 35.04 MHz | 903 |
| level 2, step 2 | **40.28 MHz** | 916 |

The level-2 cost on a division-free processor (every C++ processor) went from
−31 % to −21 % Fmax, +28 % ALMs. **Yosys noise:** on the level-0 netlist,
which Quartus proves identical before and after step 2, Yosys reported 4209 vs
3827 LUT4 (−9 %) and `F_MLT` 1681 vs 1775 (+6 %): `abc` varies by up to ~10 %
with the pre-optimisation netlist order. Yosys deltas under ~10 % are not
evidence; Quartus is the reference.

**Expected total** for a typical float processor (F_ADD, F_MLT, I2F, F2I,
comparisons, no divider) after the remaining steps: ≈ 30 levels at every
level; area ≈ −15 %. With `F_DIV`: ≈ half the divider's depth.

---

## 3. Proposed plan

### Decision A — how wide is "any"?

- **Tier 1: up to 64 bits.** `long long`/`uint64_t` for integers everywhere
  (`itob`, `v_val`, `ival`, `const_eval`, range checks, harness), exact
  decimal→binary for floats. Covers 40/48/64-bit words and the
  double-like 52/11 format. Cheap, one afternoon per tool.
- **Tier 2: arbitrary.** A small bignum (bit-string) value type in the
  assembler and both front ends. Only needed beyond 64 bits.

Recommendation: Tier 1 now, with the float encoder written so that its
mantissa width is not tied to a C type (it only ever produces a bit string),
so Tier 2 later is a change in the *integer* paths only.

**Decided (2026-09-18): neither — 32 bits for now.** The width sweep of §2.7
(`Scripts/hw/width_sweep.sh`) showed Icarus miscomputing division above 32
bits. YANC's own division form happens to be the one it gets right, but that
is luck, not a guarantee. Tier 1, Tier 2 and steps 4–6 of the order of work
below are parked until a re-run of the sweep after a simulator upgrade comes
back clean at 64 bits (GitHub issue #29).

**Reopened (Luciano, 2026-12-31): integers up to 64 bits, float up to 32.** The
reason for the ceiling is gone: `DIV` and `MOD` are an explicit array
(`ula_idiv`), with no Verilog `/` for Icarus to get wrong. The integer paths of
the two front ends and of asmcomp are in 64 bits (part of Tier 1); a float in a
word past 32 bits is refused. Programs of 33, 40, 48, 63 and 64 bits in C± and
in C++ gave under Icarus 13.0 the values Python's integers give, division
included; the tests kept are `cmm_nubits40`, `cmm_nubits64`, `test120` (33) and
`test121` (63). Not measured: area and Fmax of a wide word, and a run under
Verilator.

### Decision B — hidden bit (1.8), yes or no, before anything else is touched.

**Decided (2026-09-18): no.** The format keeps its explicit leading one.

### Order of work

1. **HDL correctness, default path** (changes goldens once): 1.1 keep the lost
   bit; 1.3 exponent saturate/flush; 1.7 canonical zero; the invariant
   `$error`. Re-bless goldens, then freeze.
2. **`#FROUND 1`** (1.2 + 1.4 together): GRS bits, round-after-normalise,
   `I2F` on the full word, `F2I` saturation; a fixture that accumulates
   `x = x + c` and checks mean error ≈ 0. Default `#FROUND 0` keeps step-1
   goldens bit-identical.
3. **Shared number encoder** (`Compilers/common/yanc_num.c`, used by asmcomp,
   cmmcomp, cppcomp): exact decimal (with exponent) → `{s, e, m}` with
   ties-to-even, overflow/underflow flags, `mf2f`-style decode to text for
   diagnostics; replaces both `f2mf` copies, the `%f` complex split, the
   `%.20f` emission and the host-`float` range checks. Lexers accept
   exponent notation. Add `NBMANT < 2^(NBEXPO-1)` and the tool ceiling to the
   validation at `eval.c:336`.
4. **Integer widening to 64** (Tier 1): `itob`/`v_val`/`ival`/`const_eval`/
   `#if`/harness/`comp2gtkw`; struct-seal default → `CFG_NUBITS`; `-Wno-WIDTH`
   off during the work.
5. **HDL scaling**: log-depth normaliser; multi-cycle divider behind a
   parameter (keep the combinational one for ≤ 32 to stay golden-identical);
   Fmax check on the 52/11 configuration.
6. **Fixtures at 48/40/7 and 64/52/11** through both front ends, Icarus and
   Verilator; a host-reference comparison like `test50` for the 64-bit case.
7. **Library accuracy** (1.6): tables/iterations keyed on `nbmant`.
8. README: directive list (`#FROUND`), supported widths, cost table.

### Not needed

- APPComp: nothing to change.
- Opcode/ALU-op field widths: unrelated to the word width.
- The 20-bit line table and the 8-bit comp header: ample.
