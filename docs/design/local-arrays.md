# Local arrays that share memory, `static` and `const` (#234, #236)

GitHub issues #234 and #236, 2026-12-16. The local arrays of C± functions
take the same words of data memory when they are never in use at the same
time; `static` and `const` mark the arrays that cannot.

## 1. The problem

Every array of a C± program had words of its own for the whole run.
`asm_share` (`Compilers/common/asm_share.h`, v5.5) already gives one word to
scalars whose lives never overlap, from the liveness of the whole program,
but it leaves out every name touched through an address, so arrays never
shared. A program with scratch arrays in several functions paid for all of
them at once, though only one of those functions runs at a time.

A local array also behaved like a C `static`: it kept, from one call to the
next, what the function wrote into it, and its values between braces or
from a file were loaded once, with the memory (the manual said so, and
cmmcomp warned). That is why the compiler could not overlap arrays on its
own: with a computed index it cannot prove that a call writes every element
before it reads it.

## 2. What was decided

The C meaning of the storage, with two words new to C±:

| array | words |
|---|---|
| global | its own |
| local of `main` | its own (main is never called again) |
| local with `static` | its own, kept between calls |
| `const` | its own, never written; needs its values; no Dirac expression |
| local of another function, with neither | lives only during the call, in `__ovl` |

- A local array of another function, with values and neither word, is an
  error: its values would be loaded once into words other functions reuse.
  The message says to write `static` or `const`.
- `static` and `const` only in front of an array. A scalar already keeps its
  word while it is read before it is written (`asm_share`), so `static`
  would say nothing, and a `const` scalar would be a new feature of its own.
- `main` is out of the rule: its arrays would never
  overlap anything, since every other function runs inside it, and the
  tests and programs with values in `main`'s arrays stay as they are.

## 3. The layout

The first form (#234) reserved a function's arrays for its whole call: a
function's frame started past the frames of every function that can be
running when it is called. In the Wiener online program of F43 `resolve`
runs inside `calcula`, so its six arrays took 156 words for 156. #236
packs the arrays by the time each one is in use instead.

**What is recorded.** Every line the walker writes passes through
`ovl_note` (`data_declar.c`): each read and write of a temporary array (an
`LDI`, `STI`, `ILI`, `ISI` or `_V` form naming it; a write is what
`asm_writes_data` says), each backward jump (a loop: C± has no `goto`, so
its only backward jumps are loops) and each call, by position and function.

**In use.** An array is in use just before instruction p when a write can
reach p (a write before p, or in a loop around p) and a read can follow it
(a read at p or after, or in a loop around p). Writes do not count as
killing the old value: with a computed index a loop rarely writes every
element, so an array is in use until its last read.

**Conflicts.** Two arrays of one function conflict when both are in use
before one instruction. An array of f in use at a call of g conflicts with
every array of g and of the functions g calls, down the chain (`live_at`,
iterated over the calls until it settles; there is no recursion, since
`check_rec` runs first).

**Packing.** The largest array first (the walker's order among equals),
each at the lowest offset clear of the arrays it conflicts with. `__ovl` is
as large as the highest end. #234's rule is the case where every array is
in use for the whole call.

It is safe as long as two functions that can be running at the same time
are on one chain of calls, which holds in C± for two reasons (read in the
code):

- **No recursion**, and no pointer to a function: every call is a `CAL` the
  walker sees.
- **The interrupt does not resume.** `#PRACA` is a restart point in `main`:
  the itr pulse empties both stacks and runs from there (`interrupt.c`,
  #188). A function it interrupts never returns, so the interrupt adds no
  function that runs alongside another.

A function that is never called (asm_reach takes it out) has nothing in
use around it: its arrays may make `__ovl` larger than the program needs,
which no test has.

## 4. In the assembly

```
#array  __ovl 1 7
#arrayo leaf_t 1 3 __ovl 4
#arrayo mid_m  1 4 __ovl 0
```

`#arrayo <name> <type> <size> <base> <offset>` is an array with no words of
its own, from word `<offset>` of `<base>` on. Its lines go right after
`#PRNAME`, as `__dirac_tmp`'s did; that insertion is now one function,
`asm_after_prname` (`global.c`), for both. The code keeps each array's own
name, so the listing reads as written.

- **asmcomp.** The first pass checks that the base is an array declared
  before, that the array ends inside it, and that the name is new
  (NegTests `arrayo_base`, `arrayo_past`, `arrayo_twice`); both passes
  resolve the name to the base's address plus the offset (`var_find`).
- **asm_reach** keeps `__ovl` while one of its `#arrayo` lines stays; an
  array that no kept instruction uses leaves, as an `#array` does.
- **asm_share** pins an `#arrayo` name like any array's.
- **The waveform** (`--wave-arrays`). An array's mirror followed the writes
  to its addresses, so an array in `__ovl` would also show what another
  function wrote to the same words. An `#arrayo`'s mirror also asks for one
  of the stores into it (`hdl.c`), as the scalars `asm_share` puts together
  are followed by the SETs that write them: it shows only its own values.
  `wave_map.py --vcd` checks it: an element of an array changes only in a
  cycle whose instruction stores into that array. `cmm_arr_ovl` is compiled
  with `--wave-arrays` by the regression (its `wave_arrays.txt`); with the
  old mirror, the rule stops at `other_f[0]` changing while `mid` stores
  `m[0]` into the same word (checked by hand, 2026-12-16).

## 5. What was measured

- **The repository's programs.** Of the 215 `.cmm` files, five functions
  other than `main` declared an array: the tables of `ArcTan` and `Seno` and
  the arrays of `cmm_cov_misc` (only read: now `const`), `cmm_braces`'s
  `loc` (it checks the value kept between calls: now `static`), and
  `proc_rls`'s `rls_update`, whose `Px` and `K` are the only arrays that
  live during a call. Their assembly is unchanged except `proc_rls`, whose
  two arrays move into `__ovl`: 8 words for 8, since `Px` is still read
  after `K` is born (the same with #236). A script that read the `.cmm` files of the laboratory's other folders
  (aurora, hits, ensino and the rest of `C:\nipscern`) found no local array
  outside `main`.
  The gain is for programs written from now on.
- **`cmm_arr_ovl`**, the new test: four functions, a chain `main` -> `mid`
  -> `leaf`, a sibling `other` and a `comp` array; `__ovl` has 7 words for
  arrays of 16. Its expected output is worked out in its header, and the
  second call of `mid`, after `other` and `twist` wrote the same words,
  checks that the area is free between calls.
- **`cmm_arr_live`** (#236): in one function, `c` takes the words of `a`,
  which dies before `c` is born, and `g1`'s `t` takes those of `b`, which is
  not in use at either call of `g1`; a loop that reads one array while
  writing another, and an array that goes around a loop, keep them apart.
  8 words for 21. Moving any of five arrays onto words it conflicts with
  (by hand, in the `.asm`) changes an output in the simulation, so the test
  sees each conflict (2026-12-16).
- **The Wiener online program of F43** (EMB_2, M = 26, the work arrays as
  locals of `calcula` and `resolve`): `__ovl` 156 words for 156 with #234,
  104 with #236 (`W0` in `cl`'s words, `W1` in `ys`'s, which is born after
  the last call of `resolve`). Data memory 2 049 words with #234, 1 997 with
  #236; 2 048 with the arrays global; 1 893 in the hand-written variant of
  session F43, which also reuses globals and writes element by element
  (section 6). Its 84 cases in the ISS are for session F43 to run.

## 6. Open

- **Rewrites and globals (#236, phase 2).** The rest of the hand-written
  variant needs to know that a loop writes every element of an array before
  it is read again: a write that kills the old value. Then an array would
  stop being in use at a full rewrite (`br` in the second system), a local
  could take a global's words while the global is dead (`cl` in `PHH`,
  `ys` in `PLL`), and an output written at the index of an input that dies
  there could take its words (`WQA` over `WA`). With computed indices this
  is provable only for a pattern (a `for` from 0 to the size, one
  unconditional store at the index); not started.
- **C++.** cppcomp keeps its own layout; the same overlay there is a second
  step.
- **AURORA** colours `static` and `const` only if its C± highlighting lists
  them (another repository; not checked).

## For the documentation

docs/language-cmm.md, "Variables and arrays" (done with this note): the two
words, which arrays live only during the call, the error, `main` and the
globals, the area `__ovl` and the message that gives its size.
