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

The analysis is `arrlife.c` (cmmcomp), run after the walker.

**What is recorded.** Every line the walker writes passes through
`ovl_note`: every line that names a temporary or a global array (any
mnemonic: a plain `LOD x`, `SET x` or `F_MLT x` reaches word 0, a `_V`
form the word of its offset, `LDI` and `STI` the word of the index in the
acc), whether it writes (`asm_writes_data`; `INC` also reads), the jumps,
the calls and the RETs, by position and function. A function's last RET is
written after the walker leaves its body; it belongs to that function.

**The loops.** The walker hands each `while` and `for` to
`arrlife_loop_begin` and `arrlife_loop_end`. In `for (k = 0; k < N; k++)`
whose body leaves only at its end (no `break`, `continue` or `return`) and
does not change k (a local, so no callee changes it either), k runs over
0 .. N-1, and three things follow:

- an array the body indexes only by k is touched only at words 0 .. N-1;
- a store `a[k] = e;` at the top of the body, with no read of a in it,
  rewrites words 0 .. N-1 of a: the values a held are dead on entry to the
  loop (a kill on the edge into the loop, not on its back edge). For a
  global, a function the body calls must not read those words first;
- `l[k] = e;` after the body's last read of `g[k]`, with l temporary and
  only written there and g global and only read at k: each word of l is
  written over the word of g the loop has just read for the last time, so
  l may live inside g while the loop runs, if no function the body calls
  touches g and g's words 0 .. N-1 are not needed after the loop.

- `g[k] = e;` at the top of the body after the body's last read of
  `l[k]`, with g global and only written there and l temporary and only
  read at k: the mirror case (#236, step C needed it for `WA` and `WQA`);
  l's words 0 .. N-1 must not be needed after the loop.

Everything else is taken as touching any word of the array. The Dirac
notation, whose loops the walker writes itself, is taken as touching any
word.

**The flow.** The lines, the next line, the jumps, the RETs, and the calls,
each a summary of its callee: what the callee reads first, what it may
write, and what it always rewrites before it returns (for all paths, worked
out forward). The `#PRACA` restart point is reached from any line.

**A status function** (#236, step C, Luciano 2026-12-16). A RET right after
`LOD c`, with no jump landing on it, returns the constant c. A call followed
only by `SET v` (and `LOD v`) and then a JIZ or JNZ, with no label in
between, tests exactly that value, since the acc holds it. So what is
needed after a function's returns of 0 is what its callers need on the
branch they take for 0, and likewise for the other returns; and what a call
needs before it is, on each branch, what follows less what the callee
always rewrites before that kind of return. In the F43 program `calcula`
returns 0 on several paths after `WA` is written and before `WQA` is, and
returns 1 only after rewriting `WQA` whole; main reads `WQA` only under
`if (ok)`. So `WQA` is not in use while `WA` is, and `WA` lives in it.

**In use**, word by word. A word is in use just before a line when a write
of it can reach the line and a read can follow, with no full rewrite in
between. A temporary array's words start unwritten at each call and are
dead after its RET. A global's words hold a value from the start (zero or
their initial values), and what is needed after a function's RET is what
any of its callers needs after the call; this is solved over the whole
program until it settles.

**Conflicts.** Two arrays clash when one is in use where the other is in
use or is written (the second case is an array written and never read: its
stores would land on the other). A temporary array in use across a call
clashes with every temporary array of the callee and of the functions it
calls (`live_at`), and with the words of a global the callee may write.

**Packing.** The largest temporary array first (the walker's order among
equals): inside a global, at its word 0, if no word clashes, line by line in
its function, after leaving out the words of a loop that writes it over that
global index by index; else in `__ovl`, at the lowest offset clear of the
arrays it clashes with. #234's rule is the case where every array is in use
for the whole call and no global is free.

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
- **Globals as hosts.** An array inside a global is declared right before
  `@main`, after the globals' `#array` lines, as `#arrayo t 1 4 G1 0`; the
  global's mirror then follows its own stores too.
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
- **`cmm_arr_glob`** (#236, globals): `t` inside `G1` after its last read,
  `u` inside `G3` index by index, `v` kept out of `G2`, which main reads
  after every call, and `b`, written and never read, kept off `a`; no word of
  its own for 18. Three wrong layouts tried by hand in its `.asm` (`v` in
  `G2`, `t` in `G3`, `b` on `a`) each change an output (2026-12-16).
- **The Wiener online program of F43** (EMB_2, M = 26, the work arrays as
  locals of `calcula` and `resolve`), data memory in words:

  | yanc | `__ovl` | data memory |
  |---|---|---|
  | arrays global | none | 2 048 |
  | #234, whole calls | 156 for 156 | 2 049 |
  | #236, life inside the call | 104 for 156 | 1 997 |
  | #236, with globals and the two loops | 26 for 26 (`WA`) | 1 919 |
  | #236, with the status function | none | 1 893 |
  | the hand-written variant of session F43 | none | 1 893 |

  With globals, `cl` lives in `PLL` (index by index), `br`, `ys` and `W1`
  in `PHH`, `W0` in `PLL`, and with the status function `WA` in `WQA`: `PHH` and `PLL` are last read when `cl` is
  computed and main rewrites them whole at the top of the next block. The
  84 cases of F43 in the ISS were equal with the life inside the call
  (session F43, 2026-12-16); with globals and the status function, not yet
  run.
- **`cmm_arr_stat`** (#236, step C): `calc` returns 0 after its `w` is
  written, and main reads `R` only under `if (ok)`: `w` lives in `R`;
  main reads `S` whatever `calc2` returns: `v` stays out of `S` (and lives
  in `R`, which no one reads while `calc2` runs). `w` or `v` moved into `S`
  by hand changes an output (2026-12-16).

## 6. Open

- **C++.** cppcomp keeps its own layout; the same overlay there is a second
  step.
- **AURORA** colours `static` and `const` only if its C± highlighting lists
  them (another repository; not checked).

## For the documentation

docs/language-cmm.md, "Variables and arrays" (done with this note): the two
words, which arrays live only during the call, the error, `main` and the
globals, the area `__ovl` and the message that gives its size.
