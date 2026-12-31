# Messages

What the tools say, and how to get past the messages that come up most.
The complete list, generated from the compilers' sources, is in
[the message reference](reference/messages.md).

## Reading them

- An **error** stops the tool: `Error on line 12: ...` (C±, C++ adds the
  file: `filter.cpp:12: error: ...`, a header's name when the line is in a
  header). `yanc` stops with it and returns the tool's exit code.
- A **warning** (`Heads up on line 12: ...` in C±, `warning:` in C++) does not
  stop anything; it points at something that compiles but may not do what
  was meant.
- **Info** lines tell what the tools did: the hardware the program needs,
  the library routines added, the constants approximated, the stack depths.
- `cmmcomp`'s messages have a tone of their own ("You're a confused soul!");
  the information is in the first half of the sentence. `--lang=pt` gives
  them in Portuguese (see [The command line](command-line.md)).

## Errors and warnings as data

A program that runs the compiler (an editor, a script) should not search the
text for the line. `--sarif <file>` also writes the errors and the warnings of
every step to a file, in [SARIF 2.1.0](https://docs.oasis-open.org/sarif/sarif/v2.1.0/sarif-v2.1.0.html),
a JSON format for such lists:

```sh
yanc --sarif filter.sarif filter.cpp
```

```json
{"version": "2.1.0", "runs": [{
    "tool": {"driver": {"name": "yanc", "version": "10.0"}},
    "language": "en",
    "results": [
      {"level": "error", "message": {"text": "undefined 'gain'"}, "locations": [{"physicalLocation": {"artifactLocation": {"uri": "file:///C:/work/filter.cpp"}, "region": {"startLine": 12}}}]}
    ]
}]}
```

- `level` is `error` or `warning`. The Info lines are not in the file.
- `uri` is the absolute path, percent-encoded: a header's when the problem is
  in a header, a data file's when it is in the values of an array, and the
  `.asm` when the assembler found it. `region` is left out when the problem has no line, and
  `locations` is empty when it has no file.
- `text` is what the terminal says, in the language of `--lang`, without the
  file, the line and the `error:` or `Heads up` that the other members give. It may change from one version to the next.
- `yanc` stops at the first error, so there is at most one; the
  warnings before it are there too.
- With no error and no warning, `results` is empty. The terminal and the exit
  code are the same with the option and without it.
- An end the compiler could not describe (out of memory) is an error with no
  file, whose text sends the reader to the terminal.
- `cmmcomp`, `cppcomp`, `asmcomp`, `leancomp` and `vhdlcomp` take the option too,
  for one that runs them on their own; the tool named is then the one that ran.
- A command line that the tool refuses (an unknown option, no
  source) writes no file.

## Syntax error

`Syntax error on line N` in C± (or `syntax error` in C++) means the line
uses something the language does not have. The usual causes in C±:

| written | why | instead |
|---|---|---|
| `x ? a : b` | no `?:` | an `if` |
| `y = (a += 2);`, `f(a -= 1)` | a compound assignment is a statement (or the step of a `for`), not an expression | `a += 2; y = a;` |
| `(int) x` | no casts: conversions are automatic | `int a = x;` |
| `#include`, `#if`, `#define F(x) ...` | the C± preprocessor has only `#define NAME text` | write it out, or use C++ |

In C++, a syntax error usually marks a feature outside what YANC accepts:
`enum` values that are not literals, multiple inheritance, free-function
operators, exceptions, variadic functions (see
[The C++ YANC accepts](language-cpp.md#what-does-not-exist)).

## Common errors

- **`the symbol 'i' is reserved for the imaginary part`**: `i` is the
  imaginary unit in C±. Name the counter `k`.
- **`function 'f' calls itself`**: C± has no recursion (locals have fixed
  addresses). Write it as a loop, or in C++.
- **`... is 'f_x' in the assembly, and that name is already ...`**: two names
  become the same word in the assembly (a local `x` of `f` is `f_x`, so a
  global `f_x` collides with it). Rename one; the message says which two.
- **`the file 'begin.cmm' names the processor, and 'begin' is a Verilog
  keyword`**: the processor takes the file's name, which becomes a Verilog
  module's. Rename the file.
- **`#PRNAME is gone`**, **`#pragma yanc prname is gone`**: since v7.1 the
  name is the file's. Delete the line.
- **`sinh(.) doesn't take a comp`** (also `cosh`, `tanh`, `floor`, `ceil`,
  `round`): these take an int or a float only.
- **`there's no output port N`** (or input port): the port number is at or
  above `#NUIOOU` (`#NUIOIN` for inputs). Raise the directive.
- **`INN 5, but #NUIOIN is 2`** (or `OUT` and `#NUIOOU`; asmcomp): the same
  in a hand-written assembly. The ports are numbered from 0, so the highest
  is the directive less one, and `#NUIOIN 0` leaves no port for an `INN`.
- **`you're N lines short in file '...'`** (asmcomp): an array initialised
  from a file has more elements than the file has lines.
- **`local array 'buf' gets its values only once, ... Put static in front
  ... or const`**: a local array of a function other than `main` lives only
  during the call, in words other functions reuse (GitHub issue #234), so
  its values need `static` (kept between calls) or `const` (only read); see
  [Variables and arrays](language-cmm.md#variables-and-arrays).
- **`array 'tab' is const and can't be written`**: a `const` array is only
  read.
- **`floating-point setup doesn't add up`** (asmcomp): a program with float
  needs `#NUBITS` equal to `#NBMANT + #NBEXPO + 1`. A program without float
  never sees it; with float on a narrow word, give the format too
  (`#NUBITS 16`, `#NBMANT 10`, `#NBEXPO 5`).
- **`the exponent is too short for the mantissa`** (asmcomp): `#NBMANT` must
  be below `2^(#NBEXPO-1)`. Widen `#NBEXPO` or narrow `#NBMANT`.

## Common warnings

- **`variable 'x' is float, but getting an int`** (and the other way round):
  a conversion the compiler inserted. Correct when meant; it costs an
  instruction, and at `#FROUND 0` a large int converts wrongly (see
  [Floating point](floating-point.md)).
- **`if you don't want this warning, use 'fout'`** / **`use 'out'`**: an
  output of the other type; `fout` writes a float (converted to int), `out`
  an int.
- **`global variable 'b' is never read, so it's out of the program and the
  waveform`**: its writes left the program, and it takes no data word. To see
  it in the waveform anyway, `#WAVE b` keeps it (see
  [Directives](directives.md#waveform)).
- **`local array 'table' is initialized from file ... only once`** (or
  `gets the values between braces only once`): a local array of `main` gets
  its values once, when the memory is loaded, and a reset does not bring
  them back.
- **`out() sends an integer word; this float is output as its raw bit
  pattern`** (C++): write `out(p, (int)x)`.
- **`'x' asks for 64 bits, but a YANC word has 32`** (C++): `long long` and
  `double` are 32 bits in YANC.

## Information worth reading

- **`the local arrays with neither static nor const share N words of data
  memory (__ovl); each on its own would take M`**: the local arrays of
  functions that never run at the same time take the same words (GitHub
  issue #234).
- **`N words of local arrays live inside global arrays while those are not
  in use: t in G1, ...`**: those arrays take no words of their own (GitHub
  issue #236).
- **`constant 0.1 on line N approximated to 0.099999994039535522 (error =
  -5.96e-09)`**: the nearest value the float format holds, and how far it is.
- **`ULA resource -> ...`** (asmcomp): each piece of the arithmetic unit the
  program needs; a divider or a float divider is the slowest and largest.
- **`N divisions, 5 words each for DIV/MOD and 4 for F_DIV`**: every
  division is written as five instructions (integer) or four (float),
  because the dividers take that many clock cycles. A program with both
  kinds has one divider for the two, and the message says 5 for F_DIV.
- **`N NOP inserted between a float operation and the JIZ/JNZ/LDI/ILI after
  it`** (asmcomp): a hand-written `.asm` tests a float result with `JIZ` or
  `JNZ`, or uses it as the index of `LDI`/`ILI`, right away; the jump and the
  read index take the arithmetic unit before the float normaliser, so a `NOP`
  goes in between (one word and one cycle each).
- **`N JIZ + JMP pairs made one JNZ each`** (cmmcomp, cppcomp): the bottom
  of a loop that tests at the bottom, `JIZ x; JMP y` with `x` right after
  the `JMP`, is written as `JNZ y`, one word less each.
- **`N increments made one INC each`** (cmmcomp, cppcomp): `LOD k; ADD 1;
  SET k` is written as `INC k`, two words less each (docs/design/inc-in-place.md).
- **`N divisions take one word less: the SET or PSH before each runs in its
  first slot`** (cmmcomp, cppcomp): a division only starts the divider and
  keeps the accumulator, so the `SET` or `PSH` right before it is written
  after it, in place of its first `NOP`, one word and one cycle less each
  (docs/design/pipeln-and-division.md, section 4.5).
- **`... stands between ... and the read of its result`** (asmcomp): a
  hand-written `.asm` puts a jump, a call, `TOM`, `CAD` or another division
  between a division and its `QUO`, `REM` or `F_QUO`. Only an instruction
  that lets the read come on time fits there; move the other one out.
- **`stack depths from the program: SDEPTH n, NDSTAC n`**: the stacks are as
  deep as the program needs.
